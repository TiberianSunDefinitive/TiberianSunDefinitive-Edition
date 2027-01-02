/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellmenu.h"
#include "shellscreen.h"
#include "shellcncnet.h"
#include "shellxwis.h"
#include "shellduel.h"
#include "shelldesync.h"
#include "shelllobby.h"
#include "shellreconnect.h"
#include "shellp2p.h"
#include "spawner.h"
#include "steamfriendsopents.h"
#include "epicfriendsopents.h"

#include "accessoptions.h"

#include "_keyboar.h"
#include "_rules.h"
#include "_surface.h"
#include "_xmouse.h"
#include "addon.h"
#include "bgfxbackend.h"
#include "ccfile.h"
#include "commander.h"
#include "conquer.h"
#include "cutscenepath.h"
#include "data.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "discordrpc.h"
#include "epicpipe.h"
#include "epicroom.h"
#include "gamedirs.h"
#include "gamedlg.h"
#include "gamewindow.h"
#include "profile.h"
#include "shellcloud.h"
#include "shellprofile.h"
#include "shellmapsel.h"
#include "wdttour.h"
#include "shellsetup.h"
#include "shellvideo.h"
#include "shellupdate.h"
#include "updater/update_service.h"
#include "campaign.h"
#include "globals.h"
#include "goptions.h"
#include "gscreen.h"
#include "init.h"
#include "intro.h"
#include "keyboard.h"
#include "lastgame.h"
#include "mapgen.h"
#include "modemaps.h"
#include "playstats.h"
#include "shellstats.h"
#include "shellcommander.h"
#include "achievements.h"
#include "shellachieve.h"
#include "shellcredits.h"
#include "houstype.h"
#include "loaddlg.h"
#include "preview.h"
#include "saveload.h"
#include "savethumb.h"
#include "savever.h"
#include "movies.h"
#include "movieskip.h"
#include "mp4movie.h"
#include "overlayhost.h"
#include "dsurface.h"
#include "msgloop.h"
#include "newmenu.h"
#include "opents_build.h"
#include "opents_version.h"
#include "ownrdraw.h"
#include "packetseal.h"
#include "rect.h"
#include "session.h"
#include "shelldraw.h"
#include "shellholo.h"
#include "hdrencode.h"
#include "options.h"
#include "video.h"
#include "shelldialogs.h"
#include "holodome.h"
#include "holorelays.h"
#include "holocampaignmap.h"
#include "holoanim.h"
#include "holocolumn.h"
#include "menuduel.h"

#include <filesystem>
#include <functional>
#include "shellmissions.h"
#include "holoquick.h"
#include "holonews.h"
#include "holotour.h"
#include "holotext.h"
#include "shellcutscenes.h"
#include "surface.h"
#include "theme.h"
#include "vqa.h"
#include "vqoption.h"
#include "win.h"
#include "worldmap.h"
#include "worlddom.h"
#include "xsurface.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <memory>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "taunt.h"

// From shellscreen.h, whose tile type clashes with this file's own.
void Shell_Mark_Transition(char const * label);
void Shell_Transition_Shown(char const * screen);

// From worlddom.h, which brings in the whole tour front end.
bool WDT_Read_Progress(char const * handle, int & side, int & map_id, int & gdi, int & nod, int & contested);


#define DOT "\xC2\xB7"
#define TIMES "\xC3\x97"
#define EN_DASH "\xE2\x80\x93"
#define ELLIPSIS "\xE2\x80\xA6"
#define DEGREE "\xC2\xB0"


// Set when the campaign page opens the save list, so a cancelled load comes back to that page.
static bool _CampaignLoadReturn = false;

void Shell_Menu_Return_To_Campaign(bool on)
{
	_CampaignLoadReturn = on;
}

static std::atomic<uint64_t> _VideoFeedGeneration{0};

void Shell_Menu_Reset_Video_Feeds(void)
{
	_VideoFeedGeneration.fetch_add(1, std::memory_order_acq_rel);
}

// Set when the menu leaves for the tour, so the menu it comes back to has the WDT row focused and the W3N ticker
// where it was (menu stage 2, X5).
static bool _TourReturn = false;
static HoloNews::TickerType _TourTicker;


namespace {

float const PI = 3.14159265f;

// Layout, in design units. One unit is one pixel at 3840 x 2160.
float const MARGIN_X = 160.0f;
float const NAV_X = 160.0f;
float const NAV_Y = 340.0f;
float const NAV_W = 1120.0f;
float const NAV_ROW_H = 152.0f;
float const NAV_GAP = 12.0f;
float const NAV_STRIP_H = 96.0f;
float const NAV_LOGO = 104.0f;
// The holotable's Campaign and Multiplayer pages (menu stage 2): rows closed up without their description lines,
// the campaign emblems in an 88 x 80 box.
float const NAV_ROW_H_HOLO = 112.0f;
float const NAV_LOGO_W_HOLO = 88.0f;
float const NAV_LOGO_H_HOLO = 80.0f;
float const VIEW_X = 1440.0f;
float const VIEW_Y = 340.0f;
float const VIEW_W = 2240.0f;
float const VIEW_H = 1260.0f;
float const STRIP_Y = 1660.0f;
float const STRIP_H = 404.0f;

// The campaign feed cuts between the GDI and Nod openers at this interval, with a fade.
DWORD const SEGMENT_MS = 8000;


// The tour view's chrome lines: the theatres by name while three fit on the line, else their number; the territories of each.
std::string Tour_Theatres_Line(void)
{
	if (WDT_TOUR_CONTINENTS > 3) return(std::to_string(WDT_TOUR_CONTINENTS) + " THEATRES");
	std::string line;
	for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) line += std::string(part ? " " DOT " " : "") + WDT_Theatre(part).Upper;
	return(line);
}


std::string Tour_Slice_Line(void)
{
	return(std::to_string(WDT_TOUR_SLICE) + " TERRITORIES EACH");
}

// The feeds cut, as in changing channels, from one stretch to the next after a time in this
// range, and a burst of noise covers the cut for a time in the range after it.
DWORD const SHELL_FEED_CUT_MIN_MS = 4000;
DWORD const SHELL_FEED_CUT_MAX_MS = 9000;
DWORD const SHELL_FEED_NOISE_MIN_MS = 120;
DWORD const SHELL_FEED_NOISE_MAX_MS = 200;
int const SHELL_FEED_NOISE_ROWS = 160;		// rows of the cached noise the burst draws from
int const SHELL_FEED_NOISE_CELL = 2;		// width of a grain of noise, in pixels
int const SHELL_FEED_NOISE_TEARS = 3;		// bands torn sideways across the burst
DWORD const SHELL_FEED_WAIT_STATIC_MS = 1500;	// the most static shown while the next stretch has no picture yet
DWORD const SHELL_FEED_DIP_MS = 400;			// Menu video static: Reduced dims the cut and fades back over this long
int const SHELL_FEED_DIP_FLOOR = 90;			// ... from this brightness, out of 256
int const SHELL_FEED_DULL_FRAMES = 10;		// black frames in a row that cut a stretch short
int const SHELL_FEED_DULL_MAX_CUTS = 6;		// cuts for black in a row before black is put up with

// The scanlines over the video feeds: one dark line in every SHELL_FEED_SCAN_PITCH rows of the
// feed's pixels at a 2160 pixel high screen (the pitch scales with the screen, as a whole
// number of pixels), darkening by SHELL_FEED_SCAN_ALPHA out of 256, with a faint vertical
// swell of brightness over the height of the feed.
int const SHELL_FEED_SCAN_PITCH = 3;
int const SHELL_FEED_SCAN_ALPHA = 56;
int const SHELL_FEED_SCAN_SWELL = 14;


enum ShellPageType {
	PAGE_MAIN,
	PAGE_CAMPAIGN,
	PAGE_MULTIPLAYER
};

enum ShellActionType {
	ACT_SKIRMISH,
	ACT_CAMPAIGN_PAGE,
	ACT_LAN,
	ACT_LOAD,
	ACT_OPTIONS,
	ACT_QUIT,
	ACT_CAMPAIGN,
	ACT_MP_PAGE,
	ACT_CNCNET,
	ACT_XWIS,
	ACT_BACK,
	ACT_INTRO,
	ACT_CREDITS,
	ACT_VERSION,
	ACT_WDT,
	ACT_RULES,
	ACT_PROFILE,
	ACT_STATS,
	ACT_MISSIONS,
	ACT_LOGO,
	ACT_ACHIEVEMENTS,
	ACT_DISCORD_JOIN,
	ACT_CAMPAIGN_LOAD,
	ACT_CUTSCENES,
	ACT_HOLO_TILE,			// a strip tile of the holotable menu; Arg is the tile
	ACT_THEME_GDI,			// MenuStudio header theme toggle (display-only)
	ACT_THEME_NOD,
	ACT_ORDER,				// Floating globe-anchored #order callout
	ACT_P2P,
	ACT_EPIC_ROOM,
	ACT_EPIC_LOBBY,
	ACT_CNCNET_INVITE,
	ACT_LIVE_PLAY,
	ACT_UPDATE_BADGE
};

ShellActionType _MenuReturn = ACT_BACK;


enum ShellPreviewType {
	PREVIEW_SKIRMISH,
	PREVIEW_CAMPAIGN_TS,
	PREVIEW_CAMPAIGN_FS,
	PREVIEW_NETWORK,
	PREVIEW_ARCHIVE,
	PREVIEW_STATS,
	PREVIEW_OPTIONS,
	PREVIEW_QUIT,
	PREVIEW_WDT,
	PREVIEW_ACHIEVEMENTS,

	PREVIEW_COUNT
};

struct ShellItemType
{
	char const * Code;
	char const * Label;
	char const * Sub;
	char Key;
	ShellActionType Action;
	ShellPreviewType Preview;
	bool Enabled;

	// The campaign an ACT_CAMPAIGN entry starts, and its side: 0 for GDI, 1 for Nod.
	int Campaign = -1;
	int Faction = -1;
};

struct ShellHitType
{
	float X;
	float Y;
	float W;
	float H;
	int Item;
	ShellActionType Action;

	// For an action that belongs to one entry of the page, that entry; -1 otherwise.
	int Arg = -1;
};

struct ShellTileType
{
	std::string Key;
	std::string Value;
	unsigned Background;
	unsigned Ink;
};

struct SaveEntryType
{
	std::string Name;
	FILETIME Time = {};
	bool Unrated = false;	// Made in a match that used cheats; read only for the entries the Archive preview shows.
	bool IsWDT = false;		// Made during a World Domination Tour battle.
	bool HasInfo = false;
	bool Compatible = true;
	std::string Description;
	std::string House;
	SaveArtType Art;
	int GameKind = 0;
};


void Format_Date(FILETIME const & filetime, char * buffer, int size)
{
	FILETIME local;
	SYSTEMTIME system;
	FileTimeToLocalFileTime(&filetime, &local);
	FileTimeToSystemTime(&local, &system);
	snprintf(buffer, size, "%s  %02d:%02d", Shell_Short_Date(system).c_str(), system.wHour, system.wMinute);
}


void Format_Duration(int seconds, char * buffer, int size)
{
	snprintf(buffer, size, "%d:%02d", seconds / 60, seconds % 60);
}


void Upper(std::string & text)
{
	for (char & ch : text) {
		ch = (char)toupper((unsigned char)ch);
	}
}


std::string Fit_Text(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float width, float tracking = 0.0f)
{
	std::string source = text != nullptr ? text : "";
	if (canvas.Measure(source.c_str(), font, size, tracking) <= width) {
		return(source);
	}

	std::vector<size_t> cuts;
	for (size_t at = 0; at < source.size(); at++) {
		if (((unsigned char)source[at] & 0xC0) != 0x80) cuts.push_back(at);
	}
	int low = 0;
	int high = (int)cuts.size() - 1;
	std::string best = ELLIPSIS;
	while (low <= high) {
		int middle = (low + high) / 2;
		std::string trial = source.substr(0, cuts[middle]) + ELLIPSIS;
		if (canvas.Measure(trial.c_str(), font, size, tracking) <= width) {
			best = trial;
			low = middle + 1;
		} else {
			high = middle - 1;
		}
	}
	return(best);
}


std::string Save_File_Stem(std::string name)
{
	size_t dot = name.rfind('.');
	if (dot != std::string::npos) name.resize(dot);
	Upper(name);
	return(name);
}


	// MenuStudio design helpers: soft gradient wash, fading top/bottom hairlines, optional left bar.
	void Draw_Studio_Wash(ShellCanvasClass & canvas, float x, float y, float w, float h, unsigned wash_rgb, int wash_alpha, unsigned signal, bool accent_bar = true, unsigned hairline_rgb = 0, int hairline_alpha = 210)
	{
		unsigned const hl = (hairline_rgb != 0) ? hairline_rgb : signal;
		canvas.Fill_Linear_Gradient(x, y, w, h, wash_rgb, wash_alpha, wash_rgb, 0, false, 1.45f);
		canvas.Fill_Linear_Gradient(x, y, w, 2.0f, hl, hairline_alpha, hl, 0, false, 1.0f);
		canvas.Fill_Linear_Gradient(x, y + h - 2.0f, w, 2.0f, hl, hairline_alpha, hl, 0, false, 1.0f);
		if (accent_bar) canvas.Fill(x, y, 6.0f, h, signal);
	}

	void Draw_Focus_Caret(ShellCanvasClass & canvas, float cx, float cy, unsigned rgb)
	{
		float const pts[6] = {cx - 7.0f, cy - 13.0f, cx + 11.0f, cy, cx - 7.0f, cy + 13.0f};
		canvas.Polygon_Any(pts, 3, rgb);
	}


std::string Game_Path(char const * name)
{
	char path[MAX_PATH];
	GetModuleFileNameA(NULL, path, MAX_PATH);
	char * slash = strrchr(path, '\\');
	if (slash != nullptr) {
		slash[1] = '\0';
	} else {
		path[0] = '\0';
	}
	return(std::string(path) + name);
}


// Ground-plane projection for the isometric previews: x runs down-right, y down-left, z up.
struct IsoType
{
	float X;
	float Y;
	float Unit;

	void At(float gx, float gy, float gz, float * out) const
	{
		out[0] = X + (gx - gy) * 0.8660254f * Unit;
		out[1] = Y + (gx + gy) * 0.5f * Unit - gz * Unit;
	}
};


// The one-line logo, as wide as the menu column and centred on the header boxes' middle line. False without its image.
bool Draw_Brand_Line(ShellCanvasClass & canvas)
{
	int width = 0;
	int height = 0;
	if (!Shell_Image_Size("TSDEFLINE.PNG", width, height) || width <= 0) return(false);
	float const w = 1120.0f;
	float const h = w * height / width;
	canvas.Draw_Image("TSDEFLINE.PNG", MARGIN_X, 150.0f - h / 2.0f, w, h);
	return(true);
}


// The game logo at the top left of every shell screen.
void Draw_Brand(ShellCanvasClass & canvas, char const *)
{
	if (Draw_Brand_Line(canvas)) return;
	int width = 0;
	int height = 0;
	if (Shell_Image_Size("TSDEF.PNG", width, height) && height > 0) {
		float h = 180.0f;
		canvas.Draw_Image("TSDEF.PNG", MARGIN_X, 48.0f, h * width / height, h);
	} else {
		canvas.Text(MARGIN_X, 96.0f, "TIBERIAN SUN", SHELL_FONT_DISPLAY, 60.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.14f);
	}
}


class ShellMenuClass
{
	public:
		ShellMenuClass(int & gamemode);
		~ShellMenuClass(void);

		int Run(bool play_intro);

	private:
		void Build_Items(void);
		std::string DiscordSub;
		DiscordJoin::JoinStage DiscordStage = DiscordJoin::JoinStage::None;
		void Refresh_Achievement_Item(void);
		void Apply_Rules(void);
		void Refresh_Data(void);
		bool Is_Firestorm(void) const {return(Firestorm);}

		int Handle_Input(DWORD now);
		void Hover_Dwell(bool moved, DWORD now);
		int Activate(ShellActionType action, HoloRectType origin = {});
		void Set_Focus(int item, bool from_mouse);
		int Next_Enabled(int from, int step) const;
		ShellPreviewType Current_Preview(void) const;

		void Render_Static(void);
		void Render_Header(ShellCanvasClass & canvas);
		void Render_Nav(ShellCanvasClass & canvas);
		void Render_Footer(ShellCanvasClass & canvas);
		void Render_Strip(ShellCanvasClass & canvas);
		void Render_Tooltip(ShellCanvasClass & canvas);
		std::vector<ShellTileType> Strip_Tiles(ShellPreviewType preview, std::string & code, std::string & title, unsigned & bar) const;

		void Render_View(void);
		void View_Chrome(ShellCanvasClass & canvas, char const * title, char const * right1, char const * right2);
		void Build_Preview_Base(ShellPreviewType preview);
		void Draw_Skirmish_Base(ShellCanvasClass & canvas);
		void Draw_Skirmish_Frame(ShellCanvasClass & canvas, float t);
		void Draw_Network_Base(ShellCanvasClass & canvas);
		void Draw_Network_Frame(ShellCanvasClass & canvas, float t);
		void Draw_Tour_Frame(ShellCanvasClass & canvas, float t, bool over_video = false);
		void Draw_Archive_Base(ShellCanvasClass & canvas);
		void Draw_Archive_Frame(ShellCanvasClass & canvas, float t);
		void Draw_Options_Base(ShellCanvasClass & canvas);
		void Draw_Options_Frame(ShellCanvasClass & canvas, float t);
		void Draw_Campaign_Frame(ShellCanvasClass & canvas, float t);
		void Draw_Movie_Feed(ShellCanvasClass & canvas, float t, char const * const * names, char const * const * logos, int count, char const * title, bool middle = false);
		bool Draw_Upscaled_Feed(ShellCanvasClass & canvas, float t, char const * title, bool tour = false);
		void Feed_Finish(ShellCanvasClass & canvas, float t, char const * title, char const * logo, int seconds, char const * name, bool unavailable);
		void Feed_Transmission_Overlay(ShellCanvasClass & canvas, float t, char const * channel_label);
		void Video_Stop(void);
		void Draw_World(ShellCanvasClass & canvas);
		void Draw_Quit_Frame(ShellCanvasClass & canvas, float t);
		void Draw_Stats_Base(ShellCanvasClass & canvas);
		void Draw_Stats_Frame(ShellCanvasClass & canvas, float t);
		void Draw_Achievements_Base(ShellCanvasClass & canvas);
		void Draw_Achievements_Frame(ShellCanvasClass & canvas, float t);
		void Shoot_Views(char const * folder);
		void Draw_Iso_Box(ShellCanvasClass & canvas, IsoType const & iso, float gx, float gy, float w, float d, float h, unsigned top, unsigned left, unsigned right);
		void Draw_Iso_Field(ShellCanvasClass & canvas, float t);

		void Movie_Ensure(char const * name, double seek = -1.0);
		void Movie_Stop(bool keep_frame = false);
		void Movie_Advance(void);

		float To_Design_X(int x) const {return((x - OffX) / Scale);}
		float To_Design_Y(int y) const {return((y - OffY) / Scale);}

	private:
		int & GameMode;
		ShellPageType Page;
		std::vector<ShellItemType> Items;
		std::vector<ShellHitType> Hits;
		int Focus;
		int MouseItem;
		ShellActionType MouseAction;
		int MouseArg;
		bool MouseOnAction;
		DWORD FocusTime;
		DWORD LastHoverSfx;
		bool TooltipShown;
		bool StaticDirty;
		int ClockMinute;
		CnCNetMenuStatusType Network;

		bool Firestorm;
		bool FirestormInstalled;
		bool SavesPresent;			// Has the saves page anything to load or restore?
		std::string BackupShown;
		uint64_t UpdateRevision = 0;
		bool MenuPresentedOnce = false;
		// Backs the sub-line of the main page's achievements entry, which carries the earned count.
		std::string AchievementSub;

		int ScreenWidth;
		int ScreenHeight;
		float Scale;
		float OffX;
		float OffY;
		int ViewX;
		int ViewY;

		ShellCanvasClass StaticCanvas;
		std::vector<uint16_t> Static16;
		std::vector<uint16_t> Frame16;
		ShellCanvasClass ViewCanvas;
		std::vector<uint32_t> BaseCache;
		int BaseCacheFor;
		int LogoClicks = 0;
		DWORD LogoLastClick = 0;
		DWORD PreviewStart;
		ShellPreviewType LastPreview;

		LastGameType Game;
		PlayStatsType Record;
		std::vector<uint32_t> Snapshot;
		int SnapshotWidth;
		int SnapshotHeight;
		std::vector<SaveEntryType> Saves;
		int FlatPreviewIndex = -1;
		std::vector<uint32_t> FlatPreview;
		int FlatPreviewW = 0;
		int FlatPreviewH = 0;
		// The campaign page's own count of campaign saves and the newest one's time.
		int CampaignSaves = 0;
		// The cutscene archive's count, once its mission files have been read this session.
		bool CutscenesKnown = false;
		int CutscenesOpen = 0;
		int CutscenesTotal = 0;
		FILETIME CampaignNewest = {};
		std::string Handle;
		int NetSocket;

		// Where the recorded World Domination Tour stands: the side last fought for (2 GDI,
		// 3 Nod), the continent, and how the territories are held.
		bool TourValid = false;
		int TourSide = 0;
		int TourMap = 0;
		int TourGDI = 0;
		int TourNod = 0;
		int TourFront = 0;

		VQHandle * Movie;
		std::string MovieName;
		int MovieFrames;
		std::vector<uint32_t> MovieFrame;
		bool MovieHasFrame;
		DWORD MovieLastFrame;
		std::map<std::string, int> MoviePositions;
		std::map<std::string, DWORD> MovieShownAt;
		// The campaign feed keeps all four openers until the player moves onto a campaign entry.
		bool CampaignPicked = false;
		int SegmentIndex;
		DWORD SegmentStart;
		DWORD SegmentLength;

		// The cut from one segment to the next is covered by a burst of noise, from a buffer made once.
		DWORD NoiseUntil;
		DWORD NoiseStart;
		bool FeedWaiting;
		std::vector<uint32_t> NoiseBuffer;
		int NoiseWidth;
		void Feed_Noise(ShellCanvasClass & canvas);
		void Feed_Dip(ShellCanvasClass & canvas, DWORD elapsed);
		void Feed_Start_Noise(DWORD now);

		// Black pictures are not put up with: this many frames in a row cut the stretch short.
		int DullRun;
		int DullCuts;
		bool CutNow;
		void Feed_Watch(std::vector<uint32_t> const & frame, int width, int height);

		// The upscaled cutscenes the skirmish feed plays segments of, and the one playing now.
		ShellVideoClass * Video;
		std::vector<std::wstring> UpscaleFiles;
		bool UpscaleScanned;
		int UpscaleLast;
		std::vector<std::wstring> TourFiles;
		bool TourScanned;
		int TourLast;
		uint64_t VideoFeedGen;
		bool VideoActive;
		DWORD VideoStart;
		DWORD VideoLength;

		// The scanlines, as the scale of each row of the feed out of 256, made again when the size changes.
		std::vector<uint16_t> ScanRows;
		int ScanHeight;
		int ScanPitch;
		void Feed_Scanlines(ShellCanvasClass & canvas);
		ShellPageType ReturnFocusPage;

		// Each campaign's missions won and medals held, by campaign, read with the page.
		std::map<int, ShellCampaignTallyType> Tallies;

		// Where each campaign goes on, read with them. Nothing for one not begun or with no mission left to win.
		std::map<int, ShellCampaignNextType> Nexts;
		ShellCampaignNextType const * Under_Way(int campaign) const;

		// Where each entry of the page was last drawn, for the hotkey tip that sits on it.
		std::vector<float> RowTops;
		float Tooltip_Width(ShellCanvasClass & canvas);

		// Set when the menu comes back from a replayed mission, to reopen the mission record.
		bool ReopenMissions;

		// The holotable (shellholo.h): the menu drawn on the GPU when it can be, the flat menu otherwise.
		bool Holo = false;
		int HoloSchemeNod = -1;			// legacy tracking
		int HoloSchemeTheme = -1;		// last ShellThemeMode drawn, -1 none yet
		bool HoloSchemeFade = false;	// the next page crossfades .5 s (a scheme change)
		int HoloSchemeShot = -1;		// test only (HoloShot): 0=GDI, 1=Nod, 2=Unassigned
		bool RulesLoaded = false;
		bool RulesFirestorm = false;
		bool WordmarkPresent = false;
		int HoverPendingItem = -1;
		DWORD HoverPendingSince = 0;
		HoloRectType HoloOrderRect = {};
		int HoloOrderQuick = 0;
		int ArchiveIndex = 0;
		std::vector<HoloArchiveItemType> ArchiveItems;
		bool ArchiveDirty = true;
		bool ArchiveCampaign = false;
		bool ArchiveManual = false;
		int ArchiveHover = -1;
		double ArchiveSeconds = 0;
		HoloAnim::ArchiveTurn ArchiveTurn;
		int ArchiveSlots[HoloArchive::VISIBLE] = {-1, -1, -1};
		unsigned ArchiveGeneration = 0;
		HoloSkirmishPreviewType SkirmishPreview;
		bool SkirmishPreviewLoaded = false;
		bool HoloShotInvite = false;	// test only (HoloShot): a Discord invitation on offer, no network
		bool HoloShotNoW3n = false;		// test only (HoloShot): the W3N box and its lines left out, its blur kept
		bool HoloShotNoBlur = false;	// test only (HoloShot): no backdrop blur under the W3N box
		char const * HoloShotProfile = nullptr;	// test only (HoloShot): the profile name shown in the status box
		DiscordJoin::JoinStage Holo_Invite_Stage(void) const {return(HoloShotInvite ? DiscordJoin::JoinStage::Offer : Discord_Joiner().Stage());}
		int HoloSecond = -1;
		HoloRectType HoloTime;
		HoloRectType HoloAnnouncer;
		// The WDT row's spotlight: every 9 s the next front territory (template.html:645-647).
		std::vector<int> HoloFront;
		double HoloSpotTime = 0.0;
		int HoloSpotIndex = 0;
		int HoloSpot = -1;
		enum {LOGO_ADVISOR, LOGO_THEME_GDI, LOGO_THEME_NOD, LOGO_ROWS};
		HoloLogosClass HoloLogos;
		std::vector<uint32_t> HoloMainBackdrop;
		int HoloBackdropW = 0;
		int HoloBackdropH = 0;
		int HoloBackdropTheme = -1;
		bool HoloBackdropWordmark = false;
		float HoloBackdropScale = 0.0f;
		float HoloBackdropOffX = 0.0f;
		float HoloBackdropOffY = 0.0f;
		void Load_Holo_Tour(void);
		int HoloTourDifficulty = 1;
		int HoloTourCycle = 1;
		int HoloTourSide = 0;
		std::vector<HoloTour::LogEntryType> HoloTourLog;
		std::string HoloTourNames[HOLO_TERRITORIES];
		bool HoloTourMet[HOLO_TERRITORIES] = {};	// The territory's challenge was met this cycle.
		// The strip tiles (decision 16, brief 3.3): an act tile runs its quick action on Space or a
		// click, a go tile opens its page on a click, the rest are read-outs.
		struct HoloTileType {
			std::string K, V, M;
			bool Act = false;
			bool Go = false;
			float Bar = -1.0f;
			int Quick = 0;
			bool Number = false;		// the value ticks (SESSION): its digits sit in cells of one width
		};
		std::vector<HoloTileType> HoloTiles;
		std::string HoloTileKey;
		int HoloTileHover = -1;
		// How far each tile's key, value and meta overflow their room at their floors (0: it fits), and the device-pixel
		// shift each was last drawn at: a tile with a scrolling line is drawn again when one of them moves (decision 31).
		float HoloTileLines[4][3] = {};
		int HoloTileShown[4][3] = {};
		float HoloTileOverflow[4] = {};	// the value's overflow (the r5 stills read it)
		void Draw_Holo_Tile(HoloPaletteType const & pal, int i);
		bool Holo_Tile_Moved(int i) const;
		int HoloContinue = -2;			// the campaign the CONTINUE tile carries on, -1 none, -2 not yet looked for
		bool HoloContinueNod = false;
		bool HoloContinueFS = false;
		HoloNews::OrbitStatus Orbit;
		ShellCampaignNextType HoloContinueNext;
		int HoloMissionsDone = 0;
		int HoloMissionsTotal = 0;
		int HoloGold = 0;
		int HoloSilver = 0;
		int HoloBronze = 0;
		std::vector<HoloTileType> Holo_Tiles(ShellItemType const & item);
		void Render_Holo_Tiles(HoloPaletteType const & pal);
		int Holo_Tile_Quick(int tile) const;
		int Holo_Quick(int quick, HoloRectType origin);
		// The W3N bar (decision 14): live lines interleaved with the ambient ones, 6.5 s each.
		HoloNews::TickerType HoloTicker;
		float HoloNewsWidth = 0.0f;
		std::vector<HoloNews::ItemType> Holo_News_Pool(void);
		void Render_Holo_News(HoloPaletteType const & pal);
		std::string HoloNewsKey;
		std::string HoloNewsLine;
		std::string HoloNewsCounter;
		// The key's and the line's overflow (0: it fits) and the device-pixel shift each was last drawn at (decision 31).
		float HoloNewsKeyOverflow = 0.0f;
		float HoloNewsLineOverflow = 0.0f;
		// The W3N bar under the planet, over the card strip (menu stage 2).
		HoloRectType Holo_News_Rect(void) const {HoloColumn::RectType const r = HoloColumn::News_Rect(); return(HoloRectType{r.X, r.Y, r.W, r.H});}
		int HoloNewsKeyShown = 0;
		int HoloNewsLineShown = 0;
		void Draw_Holo_News_Box(HoloPaletteType const & pal);
		void Draw_Holo_News_Line(HoloPaletteType const & pal);
		// Lines of the page that scroll (decision 31): sprites 17-23, drawn again as they move a device pixel;
		// should there be more, the page itself is drawn again as they move.
		HoloMarqueesClass HoloMarquees;
		float Holo_Page_Line(ShellCanvasClass & canvas, float x, float y, float room, char const * text, ShellFontType font, float size, float floor,
			unsigned rgb, float tracking, ShellAlignType align = SHELL_ALIGN_LEFT, int alpha = 255);
		// The three video windows around the dome (decision 8): campaign, skirmish, options.
		bool HoloFeedMode = false;		// Feed_Finish draws the picture only: the holotable draws the chrome
		// What the feed picture drawn by the last Render_View shows: valid only for a movie frame with no noise
		// or dip over it, which stays the same until the next frame. The grown window is uploaded only when it
		// changes (the feed's own pass draws a picture that can change on every pass, so it is always uploaded).
		struct HoloPictureType {
			bool Noise = false;		// the cut's static is over the picture this pass
			int Dip = 256;			// the Reduced cut's dimming, out of 256
			char const * Logo = nullptr;
			bool Canvas = false;	// no movie to play: ViewCanvas holds the feed's stand-in picture (FEED UNAVAILABLE, or
									// the drawn preview), drawn only while the window can be seen (HoloWindowSeen)
		};
		HoloPictureType HoloPicture;
		// Keep the campaign window decoder separate from full-screen playback.
		struct FeedStateType {
			DWORD PreviewStart = 0;
			ShellPreviewType LastPreview = PREVIEW_COUNT;
			VQHandle * Movie = nullptr;
			std::string MovieName;
			int MovieFrames = 0;
			std::vector<uint32_t> MovieFrame;
			bool MovieHasFrame = false;
			DWORD MovieLastFrame = 0;
			std::map<std::string, int> MoviePositions;
			std::map<std::string, DWORD> MovieShownAt;
			int SegmentIndex = 0;
			DWORD SegmentStart = 0;
			DWORD SegmentLength = 0;
			DWORD NoiseUntil = 0;
			DWORD NoiseStart = 0;
			bool FeedWaiting = false;
			int DullRun = 0;
			int DullCuts = 0;
			bool CutNow = false;
			ShellVideoClass * Video = nullptr;
			int UpscaleLast = -1;
			bool VideoActive = false;
			DWORD VideoStart = 0;
			DWORD VideoLength = 0;
			Surface * FeedSurface = nullptr;
			std::vector<uint16_t> Native16;
			std::vector<uint8_t> NativePlanes;
			int NativeWidth = 0;
			int NativeHeight = 0;
			bool NativeIs16 = false;
			bool NativeBt709 = true;
			bool NativeFull = false;
		};
		FeedStateType HoloFeed;
		bool HoloNative = false;		// the feed code keeps its frames as decoded (a window's feed is swapped in)
		Surface * FeedSurface = nullptr;
		std::vector<uint16_t> Native16;	// a VQA frame as decoded, NativeWidth x NativeHeight, 16 bit
		std::vector<uint8_t> NativePlanes;	// an MP4 frame as decoded, NV12 (ShellVideoClass::Fetch_Nv12)
		int NativeWidth = 0;
		int NativeHeight = 0;
		bool NativeIs16 = false;		// the newest frame is Native16 (VQA), else NativePlanes (MP4)
		bool NativeBt709 = true;
		bool NativeFull = false;
		bool HoloWindowSeen = false;	// the window whose feed is swapped in can be seen this pass
		// Test only (HoloShot motion): the feeds' clock. Feed_Now is GetTickCount less the time the feeds were
		// held (Holo_Feeds_Hold) while a capture was written, so they advance with the shot's stepped clock.
		DWORD FeedHeldMs = 0;
		DWORD FeedHeldAt = 0;
		bool FeedHeld = false;
		DWORD Feed_Now(void) const {return(GetTickCount() - FeedHeldMs);}
		void Holo_Feeds_Hold(bool hold);
		int HoloSlotFrames = -1;
		unsigned HoloSlotGeneration = 0;
		char const * HoloSlotLogo = nullptr;
		int HoloSlotDip = 256;
		ShellCanvasClass HoloNoise;		// the cut's static at a fixed small size, scaled by the GPU
		void Feed_Swap(FeedStateType & state);
		void Holo_Feeds_Stop(void);
		HoloRectType HoloParentCallout = {};
		HoloRectType Holo_Top_Row(int index) const;
		HoloRectType Holo_Action_Rect(ShellActionType action, int arg = -1) const;
		void Holo_Set_Origin(HoloRectType origin) const;
		void Holo_Take_Page_Cover(HoloRectType origin = {});
		void Holo_Back_From_Page(void);
		void Feed_Note_Dull(bool dull);
		void Render_View(ShellPreviewType preview);
		HoloTweenType HoloGrow;
		HoloTweenType HoloShow;
		void Holo_Feeds(HoloPaletteType const & pal);
		bool Holo_Skirmish_Feed(HoloPaletteType const & pal, float opacity);
		void Render_Holo_Page(void);
		void Render_Holo_Nav(ShellCanvasClass & canvas, HoloPaletteType const & pal);
		void Render_Holo_Status(ShellCanvasClass & canvas, HoloPaletteType const & pal);
		void Play_Menu_Intro(void);
		void Draw_Menu_Intro(HoloFrameType & frame, double seconds);
		void Holo_Pass(LARGE_INTEGER * t_page = nullptr, LARGE_INTEGER * t_scene = nullptr, double intro_time = -1.0);
		void Holo_Shoot(char const * folder);
		bool Holo_Nod(void) const;
		ShellThemeMode Holo_Theme(void) const;
		void Ensure_Archive_Items(double dt);
		void Step_Archive(int delta);
		void Ensure_Skirmish_Preview(void);
		int Holo_Tier(ShellItemType const & item) const;
		std::string Holo_Value(ShellItemType const & item) const;
};


ShellMenuClass::ShellMenuClass(int & gamemode) :
	GameMode(gamemode),
	Page(PAGE_MAIN),
	Items(),
	Hits(),
	Focus(0),
	MouseItem(-1),
	MouseAction(ACT_SKIRMISH),
	MouseArg(-1),
	MouseOnAction(false),
	FocusTime(0),
	LastHoverSfx(0),
	TooltipShown(false),
	StaticDirty(true),
	ClockMinute(-1),
	Firestorm(false),
	FirestormInstalled(false),
	SavesPresent(false),
	ScreenWidth(0),
	ScreenHeight(0),
	Scale(1.0f),
	OffX(0.0f),
	OffY(0.0f),
	ViewX(0),
	ViewY(0),
	StaticCanvas(),
	Static16(),
	Frame16(),
	ViewCanvas(),
	BaseCache(),
	BaseCacheFor(-1),
	PreviewStart(0),
	LastPreview(PREVIEW_COUNT),
	Game(),
	Snapshot(),
	SnapshotWidth(0),
	SnapshotHeight(0),
	Saves(),
	Handle("Commander"),
	NetSocket(0),
	Movie(nullptr),
	MovieName(),
	MovieFrames(0),
	MovieFrame(),
	MovieHasFrame(false),
	MovieLastFrame(0),
	MoviePositions(),
	SegmentIndex(0),
	SegmentStart(0),
	SegmentLength(0),
	NoiseUntil(0),
	NoiseStart(0),
	FeedWaiting(false),
	NoiseBuffer(),
	NoiseWidth(0),
	DullRun(0),
	DullCuts(0),
	CutNow(false),
	Video(nullptr),
	UpscaleFiles(),
	UpscaleScanned(false),
	UpscaleLast(-1),
	TourFiles(),
	TourScanned(false),
	TourLast(-1),
	VideoFeedGen(_VideoFeedGeneration.load(std::memory_order_acquire)),
	VideoActive(false),
	VideoStart(0),
	VideoLength(0),
	ScanRows(),
	ScanHeight(0),
	ScanPitch(0),
	ReturnFocusPage(PAGE_MAIN),
	Tallies(),
	RowTops(),
	ReopenMissions(false)
{
	Shell_Prefetch_Display_Modes();
	ScreenWidth = HiddenSurface->Get_Width();
	ScreenHeight = HiddenSurface->Get_Height();
	Scale = std::min(ScreenWidth / (float)SHELL_DESIGN_WIDTH, ScreenHeight / (float)SHELL_DESIGN_HEIGHT);
	OffX = (ScreenWidth - SHELL_DESIGN_WIDTH * Scale) / 2.0f;
	OffY = (ScreenHeight - SHELL_DESIGN_HEIGHT * Scale) / 2.0f;

	ViewX = (int)std::lround(OffX + (VIEW_X + 2.0f) * Scale);
	ViewY = (int)std::lround(OffY + (VIEW_Y + 2.0f) * Scale);
	int viewwidth = (int)std::lround((VIEW_W - 4.0f) * Scale);
	int viewheight = (int)std::lround((VIEW_H - 4.0f) * Scale);

	Holo = Shell_Holo_Available();
	if (!Holo) {
		StaticCanvas.Resize(ScreenWidth, ScreenHeight);
		StaticCanvas.Set_Transform(Scale, OffX, OffY);
		Static16.assign((size_t)ScreenWidth * ScreenHeight, 0);
		Frame16.assign((size_t)ScreenWidth * ScreenHeight, 0);
		ViewCanvas.Resize(viewwidth, viewheight);
		ViewCanvas.Set_Transform(Scale, OffX - ViewX, OffY - ViewY);
	}

	FirestormInstalled = Addon_Installed(ADDON_FIRESTORM);
	Firestorm = FirestormInstalled && GameMode != 0;

	char buffer[64];
	ConfigINI.Get_String("MultiPlayer", "Handle", "Commander", buffer, sizeof(buffer));
	Handle = buffer[0] != '\0' ? buffer : "Commander";
	NetSocket = ConfigINI.Get_Int("Network", "Socket", 0);

	if (Holo) {
		HoloShellClass::Get().Start_Globe();
		Load_Holo_Tour();
		TourSide = HoloTourSide;
		TourGDI = 0;
		TourNod = 0;
		TourFront = (int)HoloFront.size();
		for (int x = 0; x < HOLO_TERRITORIES; x++) {
			int const c = HoloShellClass::Get().Territory(x).Code;
			if (c == 1) TourGDI++;
			else if (c == 2) TourNod++;
		}
		TourValid = FirestormInstalled && TourSide != 0;
		WordmarkPresent = []() {
			wchar_t wp[MAX_PATH * 2];
			return(Shell_Resolve_File(L"Shell\\TITLE_CAST.PNG", wp, MAX_PATH * 2));
		}();
	} else {
		TourValid = FirestormInstalled && WDT_Read_Progress(buffer, TourSide, TourMap, TourGDI, TourNod, TourFront);
	}

	Apply_Rules();
	Refresh_Data();
	Build_Items();

	// A replayed mission ends back where it was started from: the campaign page, on the
	// mission record of its campaign.
	int replayed = -1;
	if (Mission_Replay_Returned(replayed)) {
		Page = PAGE_CAMPAIGN;
		Build_Items();
		for (int index = 0; index < (int)Items.size(); index++) {
			if (Items[index].Action == ACT_CAMPAIGN && Items[index].Enabled && Items[index].Campaign == replayed) {
				Set_Focus(index, false);
				ReopenMissions = true;
			}
		}
	} else if (_CampaignLoadReturn) {
		_CampaignLoadReturn = false;
		Page = PAGE_CAMPAIGN;
		Build_Items();
		for (int index = 0; index < (int)Items.size(); index++) {
			if (Items[index].Action == ACT_CAMPAIGN_LOAD) {
				Set_Focus(index, false);
			}
		}
	} else if (_TourReturn && Holo) {
		for (int index = 0; index < (int)Items.size(); index++) {
			if (Items[index].Action == ACT_WDT && Items[index].Enabled) {
				Set_Focus(index, false);
			}
		}
		HoloTicker = _TourTicker;
	} else if (Holo && _MenuReturn != ACT_BACK) {
		for (int i = 0; i < (int)Items.size(); ++i) {
			if (Items[i].Action == _MenuReturn) Set_Focus(i, false);
		}
	}
	_MenuReturn = ACT_BACK;
	_TourReturn = false;
}


ShellMenuClass::~ShellMenuClass(void)
{
	Movie_Stop();
	Video_Stop();
	Holo_Feeds_Stop();
	delete HoloFeed.FeedSurface;
}


void ShellMenuClass::Feed_Swap(FeedStateType & s)
{
	std::swap(PreviewStart, s.PreviewStart);
	std::swap(LastPreview, s.LastPreview);
	std::swap(Movie, s.Movie);
	std::swap(MovieName, s.MovieName);
	std::swap(MovieFrames, s.MovieFrames);
	std::swap(MovieFrame, s.MovieFrame);
	std::swap(MovieHasFrame, s.MovieHasFrame);
	std::swap(MovieLastFrame, s.MovieLastFrame);
	std::swap(MoviePositions, s.MoviePositions);
	std::swap(MovieShownAt, s.MovieShownAt);
	std::swap(SegmentIndex, s.SegmentIndex);
	std::swap(SegmentStart, s.SegmentStart);
	std::swap(SegmentLength, s.SegmentLength);
	std::swap(NoiseUntil, s.NoiseUntil);
	std::swap(NoiseStart, s.NoiseStart);
	std::swap(FeedWaiting, s.FeedWaiting);
	std::swap(DullRun, s.DullRun);
	std::swap(DullCuts, s.DullCuts);
	std::swap(CutNow, s.CutNow);
	std::swap(Video, s.Video);
	std::swap(UpscaleLast, s.UpscaleLast);
	std::swap(VideoActive, s.VideoActive);
	std::swap(VideoStart, s.VideoStart);
	std::swap(VideoLength, s.VideoLength);
	std::swap(FeedSurface, s.FeedSurface);
	std::swap(Native16, s.Native16);
	std::swap(NativeWidth, s.NativeWidth);
	std::swap(NativeHeight, s.NativeHeight);
	std::swap(NativeIs16, s.NativeIs16);
	std::swap(NativePlanes, s.NativePlanes);
	std::swap(NativeBt709, s.NativeBt709);
	std::swap(NativeFull, s.NativeFull);
}


HoloRectType ShellMenuClass::Holo_Action_Rect(ShellActionType action, int arg) const
{
	for (ShellHitType const & hit : Hits) {
		if (hit.Action != action || hit.Arg != arg) continue;
		if (action == ACT_CAMPAIGN && hit.Item != Focus) continue;
		return {hit.X, hit.Y, hit.W, hit.H};
	}
	return {};
}


void ShellMenuClass::Holo_Set_Origin(HoloRectType origin) const
{
	if (Holo) HoloShellClass::Get().Set_Navigation_Origin(origin.X, origin.Y, origin.W, origin.H);
}


void ShellMenuClass::Holo_Take_Page_Cover(HoloRectType origin)
{
	if (Holo && Shell_Holo_Available()) {
		if (origin.W <= 0 && Focus >= 0 && Focus < (int)Items.size()) origin = Holo_Action_Rect(Items[Focus].Action);
		Holo_Set_Origin(origin);
		HoloShellClass::Get().Take_Cover();
	}
}


void ShellMenuClass::Holo_Back_From_Page(void)
{
	if (!Holo) return;
	HoloShellClass & holo = HoloShellClass::Get();
	// The page drew into the holotable's page and sprite layers: the menu's are drawn again.
	for (int slot = 0; slot < HOLO_SPRITE_COUNT; slot++) {
		holo.Drop_Sprite(slot);
	}
	holo.Set_Scheme_Theme(Holo_Theme());
	holo.Start_Cover();
	StaticDirty = true;
}


void ShellMenuClass::Holo_Feeds_Stop(void)
{
	HoloGrow.Snap(0);
	HoloShow.Snap(0);
	if (HoloFeed.Movie != nullptr || HoloFeed.Video != nullptr) {
		Feed_Swap(HoloFeed);
		Movie_Stop();
		Video_Stop();
		LastPreview = PREVIEW_COUNT;
		Feed_Swap(HoloFeed);
	}
	HoloSlotFrames = -1;
	GpuShell_Drop_Layer(HOLO_FEED_0);
}


// Test only (HoloShot motion): pause the campaign feed while writing a capture.
// A VQA's own clock stands from its pause until it next advances; an MP4 stretch's clock is held by its
// decoder; the feed code's cut timers read Feed_Now.
void ShellMenuClass::Holo_Feeds_Hold(bool hold)
{
	if (hold == FeedHeld) return;
	FeedHeld = hold;
	DWORD const now = GetTickCount();
	if (hold) {
		FeedHeldAt = now;
	} else {
		FeedHeldMs += now - FeedHeldAt;
	}
	if (hold && HoloFeed.Movie != nullptr) Movie_Pause(HoloFeed.Movie);
	if (HoloFeed.Video != nullptr) HoloFeed.Video->Pause(hold);
}


void ShellMenuClass::Apply_Rules(void)
{
	Disable_Addon(ADDON_ANY);
	if (Firestorm) {
		Enable_Addon(ADDON_FIRESTORM);
		Set_Required_Addon(ADDON_FIRESTORM);
	} else {
		Set_Required_Addon(ADDON_BASE_GAME);
	}
	GameMode = Firestorm ? 1 : 0;
	if (!RulesLoaded || RulesFirestorm != Firestorm || Session.Scenarios.Count() == 0) {
		Session.Read_Scenario_Descriptions();
		RulesLoaded = true;
		RulesFirestorm = Firestorm;
	}
	if (!Holo) {
		SavesPresent = LoadOptionsClass().Files_Present() || Commander::Backup_Linked();
	}
}


void ShellMenuClass::Refresh_Data(void)
{
	Last_Game_Load(Game);
	Play_Stats_Load(Record);
	BaseCacheFor = -1;
	SkirmishPreviewLoaded = false;
	ArchiveDirty = true;
	ArchiveItems.clear();
	ArchiveIndex = 0;
	ArchiveSeconds = 0;
	if (!Holo) {
		if (!Last_Game_Load_Snapshot(Snapshot, SnapshotWidth, SnapshotHeight)) {
			Snapshot.clear();
			SnapshotWidth = SnapshotHeight = 0;
		}
	} else {
		Snapshot.clear();
		SnapshotWidth = SnapshotHeight = 0;
	}

	Saves.clear();
	WIN32_FIND_DATAA find;
	std::string pattern = Saved_Game_Name("*.SAV");
	HANDLE handle = FindFirstFileA(pattern.c_str(), &find);
	if (handle != INVALID_HANDLE_VALUE) {
		do {
			if ((find.dwFileAttributes & (FILE_ATTRIBUTE_TEMPORARY | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_HIDDEN)) == 0) {
				Saves.push_back({find.cFileName, find.ftLastWriteTime});
			}
		} while (FindNextFileA(handle, &find));
		FindClose(handle);
	}
	std::sort(Saves.begin(), Saves.end(), [](SaveEntryType const & a, SaveEntryType const & b) {
		return(CompareFileTime(&a.Time, &b.Time) > 0);
	});
	// With none here, the list is still the way to those in the cloud.
	SavesPresent = !Saves.empty() || Commander::Backup_Linked();
	FlatPreviewIndex = -1;
	FlatPreview.clear();
}


void ShellMenuClass::Build_Items(void)
{
	Items.clear();
	auto add_discord_invite = [this]() {
		using Stage = DiscordJoin::JoinStage;
		Stage const stage = Holo_Invite_Stage();
		if (stage == Stage::None || stage == Stage::Opening) return;
		bool const review = stage == Stage::Invitation;
		DiscordSub = HoloShotInvite ? "Review a private game over Epic." : Discord_Joiner().Message();
		Items.push_back({"DC", review ? "REVIEW INVITE" : "JOIN A FRIEND", DiscordSub.c_str(), 'J',
			ACT_DISCORD_JOIN, PREVIEW_NETWORK, review || stage == Stage::Offer});
	};

	if (Page == PAGE_MAIN && Holo) {
		// The holotable's order: six tall rows, the record group of three short rows, then Quit. JOIN A FRIEND
		// (as in 26.12.13) follows OPTIONS while an invitation is on offer or refused.
		Items.push_back({"01", "CAMPAIGNS", FirestormInstalled ? "Tiberian Sun and Firestorm" : "Tiberian Sun story missions", 'C', ACT_CAMPAIGN_PAGE, PREVIEW_CAMPAIGN_TS, true});
		Items.push_back({"02", "WORLD DOMINATION TOUR", FirestormInstalled ? "Fight for the world, territory by territory" : "Needs Firestorm", 'W', ACT_WDT, PREVIEW_WDT, FirestormInstalled});
		Items.push_back({"03", "SKIRMISH", "Versus AI on any map", 'S', ACT_SKIRMISH, PREVIEW_SKIRMISH, true});
		Items.push_back({"04", "MAP EDITOR", "Set up a battle and play it live", 'E', ACT_LIVE_PLAY, PREVIEW_SKIRMISH, true});
		Items.push_back({"05", "MULTIPLAYER", "Local network and online", 'M', ACT_MP_PAGE, PREVIEW_NETWORK, true});
		Items.push_back({"06", "OPTIONS", "Video, audio, controls, interface", 'O', ACT_OPTIONS, PREVIEW_OPTIONS, true});
		add_discord_invite();
		Items.push_back({"07", "SAVES", !Saves.empty() ? "Saved games and autosaves" : SavesPresent ? "Restore saves from Epic Cloud" : "No saved games yet", 'A', ACT_LOAD, PREVIEW_ARCHIVE, SavesPresent});
		Items.push_back({"08", "STATISTICS", "Service record across every mode", 'T', ACT_STATS, PREVIEW_STATS, true});
		Items.push_back({"09", "ACHIEVEMENTS", "Medals earned by this profile", 'V', ACT_ACHIEVEMENTS, PREVIEW_ACHIEVEMENTS, true});
		Items.push_back({"10", "QUIT", "Exit to desktop", 'Q', ACT_QUIT, PREVIEW_QUIT, true});
		Refresh_Achievement_Item();
	} else if (Page == PAGE_MAIN) {
		Items.push_back({"01", "CAMPAIGN", FirestormInstalled ? "Tiberian Sun and Firestorm" : "Tiberian Sun story missions", 'C', ACT_CAMPAIGN_PAGE, PREVIEW_CAMPAIGN_TS, true});
		Items.push_back({"02", "WORLD DOMINATION TOUR", FirestormInstalled ? "Fight for the world, territory by territory" : "Needs Firestorm", 'W', ACT_WDT, PREVIEW_WDT, FirestormInstalled});
		Items.push_back({"03", "SKIRMISH", "Versus AI on any map", 'S', ACT_SKIRMISH, PREVIEW_SKIRMISH, true});
		Items.push_back({"04", "MAP EDITOR", "Set up a battle and play it live", 'E', ACT_LIVE_PLAY, PREVIEW_SKIRMISH, true});
		Items.push_back({"05", "MULTIPLAYER", "Local network and online", 'M', ACT_MP_PAGE, PREVIEW_NETWORK, true});
		Items.push_back({"06", "ARCHIVE", !Saves.empty() ? "Saved games and autosaves" : SavesPresent ? "Restore saves from Epic Cloud" : "No saved games yet", 'A', ACT_LOAD, PREVIEW_ARCHIVE, SavesPresent});
		Items.push_back({"07", "STATISTICS", "Service record across every mode", 'T', ACT_STATS, PREVIEW_STATS, true});
		Items.push_back({"08", "ACHIEVEMENTS", "Medals earned by this profile", 'V', ACT_ACHIEVEMENTS, PREVIEW_ACHIEVEMENTS, true});
		Items.push_back({"09", "OPTIONS", "Video, audio, controls, interface", 'O', ACT_OPTIONS, PREVIEW_OPTIONS, true});
		add_discord_invite();
		Items.push_back({"10", "QUIT", "Exit to desktop", 'Q', ACT_QUIT, PREVIEW_QUIT, true});
		Refresh_Achievement_Item();
	} else if (Page == PAGE_CAMPAIGN) {
		if (Campaigns.Count() == 0) {
			Init_Campaigns();
		}
		struct {
			char const * Code;
			char const * Fallback;
			char Key;
			char const * Name;
			int Faction;
			bool Expansion;
		} const entries[] = {
			{"01", "GDI Campaign - Evolutionary Response", 'G', "GDI1", 0, false},
			{"02", "Brotherhood of Nod Campaign - Deus ex Kane", 'N', "NOD1", 1, false},
			{"03", "Act 1: GDI Campaign - Desperate Measures", 'F', "GDIFS", 0, true},
			{"04", "Act 2: Brotherhood of Nod Campaign - From the Ashes", 'R', "NODFS", 1, true},
		};
		for (auto const & entry : entries) {
			CampaignType campaign = CampaignClass::From_Name(entry.Name);
			bool enabled = campaign != CAMPAIGN_NONE && (!entry.Expansion || FirestormInstalled);
			char const * desc = (campaign != CAMPAIGN_NONE && Campaigns[campaign] != nullptr && Campaigns[campaign]->Description[0] != '\0')
				? Campaigns[campaign]->Description
				: entry.Fallback;
			ShellItemType item = {entry.Code, desc, enabled ? "" : "Not installed", entry.Key, ACT_CAMPAIGN,
				entry.Expansion ? PREVIEW_CAMPAIGN_FS : PREVIEW_CAMPAIGN_TS, enabled};
			item.Campaign = (int)campaign;
			item.Faction = entry.Faction;
			Items.push_back(item);

			if (enabled) {
				Shell_Campaign_Summary(item.Campaign, Nexts[item.Campaign], Tallies[item.Campaign]);
			}
		}
		CampaignSaves = LoadOptionsClass().Count_Files(SaveListKind::Campaign, &CampaignNewest);
		bool const saved = CampaignSaves > 0;
		Items.push_back({"05", "SAVED CAMPAIGNS", saved ? "Load a campaign save or autosave" : "No campaign saves yet", 'L', ACT_CAMPAIGN_LOAD, PREVIEW_CAMPAIGN_TS, saved});
		Items.push_back({"06", "CUTSCENES", "Movies of the missions you have completed", 'C', ACT_CUTSCENES, PREVIEW_CAMPAIGN_TS, true});
		CutscenesKnown = Shell_Cutscenes_Count(CutscenesOpen, CutscenesTotal);
		Items.push_back({"07", "BACK", "Return to the main menu", 'B', ACT_BACK, PREVIEW_CAMPAIGN_TS, true});
	} else {
		static char const * const codes[] = {"01", "02", "03", "04", "05", "06"};
		int next = 0;
		auto add = [&](char const * title, char const * sub, char key, ShellActionType action) {
			Items.push_back({codes[next++], title, sub, key, action, PREVIEW_NETWORK, true});
		};
		add("LOCAL NETWORK", "Host or join a LAN game", 'L', ACT_LAN);
		add("ONLINE " DOT " CNCNET", "Chat, host and join games on CnCNet", 'N', ACT_CNCNET);
		if (Dev_Epic_Lobby_Enabled()) {
			add("ONLINE " DOT " EPIC", "Test feature, requires legal clearance", 'O', ACT_EPIC_LOBBY);
		}
		add("INVITE A FRIEND", "Discord, Epic Games, Steam or a room code", 'Q', ACT_CNCNET_INVITE);
		add("EPIC PRIVATE GAME", "Play one friend over an Epic relay", 'E', ACT_P2P);
		add("BACK", "Return to the main menu", 'B', ACT_BACK);
	}

	Focus = Next_Enabled(-1, 1);
	FocusTime = GetTickCount();
	TooltipShown = false;
	StaticDirty = true;
	CampaignPicked = false;
}


void ShellMenuClass::Refresh_Achievement_Item(void)
{
	Achievements_Refresh();
	AchievementSub = "Medals earned by this profile";
	if (Achievements_Count() > 0) {
		AchievementSub += "  " DOT "  " + std::to_string(Achievements_Unlocked_Count()) + "/" + std::to_string(Achievements_Count());
	}
	for (ShellItemType & item : Items) {
		if (item.Action == ACT_ACHIEVEMENTS) {
			item.Sub = AchievementSub.c_str();
		}
	}
}


ShellCampaignNextType const * ShellMenuClass::Under_Way(int campaign) const
{
	auto const next = Nexts.find(campaign);
	return(next != Nexts.end() && next->second.Valid && next->second.UnderWay ? &next->second : nullptr);
}


int ShellMenuClass::Next_Enabled(int from, int step) const
{
	int count = (int)Items.size();
	for (int tries = 0; tries < count; tries++) {
		from = (from + step + count) % count;
		if (Items[from].Enabled) {
			return(from);
		}
	}
	return(0);
}


void ShellMenuClass::Set_Focus(int item, bool from_mouse)
{
	if (item == Focus || item < 0 || item >= (int)Items.size() || !Items[item].Enabled) {
		return;
	}
	Focus = item;
	FocusTime = GetTickCount();
	TooltipShown = false;
	StaticDirty = true;
	CampaignPicked = true;
	(void)from_mouse;
}


ShellPreviewType ShellMenuClass::Current_Preview(void) const
{
	if (Focus < 0 || Focus >= (int)Items.size()) {
		return(PREVIEW_QUIT);
	}
	ShellPreviewType preview = Items[Focus].Preview;
	if (Page == PAGE_CAMPAIGN && (Items[Focus].Action == ACT_BACK || Items[Focus].Action == ACT_CAMPAIGN_LOAD || Items[Focus].Action == ACT_CUTSCENES)) {
		preview = Firestorm ? PREVIEW_CAMPAIGN_FS : PREVIEW_CAMPAIGN_TS;
	}
	if (Page == PAGE_MAIN && Items[Focus].Action == ACT_CAMPAIGN_PAGE && Firestorm) {
		preview = PREVIEW_CAMPAIGN_FS;
	}
	return(preview);
}


/// <returns>The NSEL_ code to hand back, or -1 to keep the shell running.</returns>
int ShellMenuClass::Activate(ShellActionType action, HoloRectType origin)
{
	if (Holo && origin.W <= 0) origin = Holo_Action_Rect(action, action == ACT_MISSIONS ? Focus : -1);
	switch (action) {
		case ACT_SKIRMISH:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Set_Origin(origin);
			return(NSEL_SKIRMISH);

		case ACT_LIVE_PLAY:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Set_Origin(origin);
			return(NSEL_LIVE_PLAY);

		case ACT_DISCORD_JOIN:
		{
			using Stage = DiscordJoin::JoinStage;
			auto & joiner = Discord_Joiner();
			if (!Discord_Invites_Enabled()) {
				joiner.Cancel();
				return(-1);
			}
			if (joiner.Stage() != Stage::Offer && joiner.Stage() != Stage::Invitation) return(-1);
			StaticDirty = true;
			if (!joiner.Is_CnCNet() && !P2P::Epic_Relay_Available()) {
				joiner.Cancel();
				Holo_Set_Origin(origin);
				Shell_Message_Box("This invitation needs the Epic relay helper.", "OK", nullptr, nullptr, 0);
				return(-1);
			}
			if (joiner.Stage() == Stage::Invitation) {
				auto const key = joiner.Invite_Key();
				Holo_Set_Origin(origin);
				int const choice = Shell_Message_Box(joiner.Is_CnCNet() ? "Review this CnCNet invitation?" :
					"Review this Discord invitation to a private game over Epic?", "REVIEW", "DECLINE", nullptr, 0);
				if (joiner.Stage() != Stage::Invitation || key != joiner.Invite_Key()) return(-1);
				if (choice != 0) joiner.Cancel();
				else if (!Discord_Review_Invite()) {
					Holo_Set_Origin(origin);
					Shell_Message_Box("Discord could not retrieve the invite. Ask your friend for a new one.", "OK", nullptr, nullptr, 0);
				}
			} else if (joiner.Accept_Offer(GetTickCount64())) {
				if (joiner.Is_CnCNet()) {
					std::string const code = joiner.Take_CnCNet_Invite(GetTickCount64());
					if (code.empty()) return(-1);
					Shell_CnCNet_Invite(true, code);
					int const result = Activate(ACT_CNCNET, origin);
					Shell_CnCNet_Invite(false);
					return(result);
				}
				Shell_Play_Sound(SHELL_SFX_SELECT);
				Holo_Set_Origin(origin);
				if (Shell_P2P_Screen(true) == 2) return(Activate(ACT_EPIC_ROOM, origin));
			}
			return(-1);
		}

		case ACT_LAN:
		case ACT_CNCNET:
		case ACT_XWIS:
		case ACT_EPIC_ROOM:
		case ACT_EPIC_LOBBY:
		{
			Shell_Play_Sound(SHELL_SFX_SELECT);
			bool const epic = action == ACT_EPIC_ROOM || action == ACT_EPIC_LOBBY;
			// Both lobbies run over the menu, so the menu's movie is put away first; a match a
			// lobby starts is handed to a fresh copy of the game through the spawner.
			Holo_Take_Page_Cover(origin);
			Movie_Stop();
			Video_Stop();
			Holo_Feeds_Stop();
			int lobby = action == ACT_XWIS ? Shell_Xwis_Lobby() : action == ACT_EPIC_LOBBY ? Shell_Epic_Lobby() : epic ? Shell_Epic_Room()
				: Shell_Network_Lobby(action == ACT_LAN);
			if (lobby == -1 && action == ACT_LAN) {
				return(NSEL_LAN);
			}
			auto const leave_epic = [&](std::string const & why) {
				Shell_Epic_Close();
				Holo_Back_From_Page();
				StaticDirty = true;
				if (!why.empty()) Shell_Message_Box(why.c_str(), "OK", nullptr, nullptr, 0);
				return(-1);
			};
			if (lobby != 2) {
				if (epic) return(leave_epic(EpicRoom ? std::string(EpicRoom->Ended) : std::string()));
				Holo_Back_From_Page();
				StaticDirty = true;
				return(-1);
			}
			char path[MAX_PATH] = "";
			GetModuleFileNameA(NULL, path, sizeof(path));
			std::string exe = path;
			std::string arguments = "\"" + exe + "\" -SPAWN";
			std::string directory = Game_Path("");
			STARTUPINFOA startup = {};
			startup.cb = sizeof(startup);
			PROCESS_INFORMATION process = {};
			ModeMaps::Stop_Worker();
			if (CreateProcessA(exe.c_str(), &arguments[0], NULL, NULL, FALSE, epic ? CREATE_SUSPENDED : 0, NULL, directory.c_str(), &startup, &process)) {
				// The relay helper closes with this game until it follows the match, so the match waits for that.
				bool const carried = !epic || EpicRoom->Hand_Over(process.dwProcessId);
				if (epic && carried) ResumeThread(process.hThread);
				if (!carried) TerminateProcess(process.hProcess, 1);
				CloseHandle(process.hThread);
				CloseHandle(process.hProcess);
				if (carried) return(NSEL_EXIT);
				DebugString("Lobby: the relay helper did not take the match\n");
			} else {
				DebugString("Lobby: could not start the spawned game (%lu)\n", GetLastError());
			}
			PacketSeal::Withdraw();
			if (epic) return(leave_epic(action == ACT_EPIC_LOBBY ? "The match could not be started over the Epic relay."
				: "The match could not be started over the Epic relay. Make a new invitation."));
			return(-1);
		}

		case ACT_CNCNET_INVITE:
		{
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Set_Origin(origin);
			StaticDirty = true;
			if (!Shell_Pick_Invite()) return(-1);
			int const result = Activate(ACT_CNCNET, origin);
			Shell_CnCNet_Invite(false);
			return(result);
		}

		case ACT_P2P:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Set_Origin(origin);
			StaticDirty = true;
			if (Shell_P2P_Screen() == 2) return(Activate(ACT_EPIC_ROOM, origin));
			return(-1);

		case ACT_LOAD:
			if (!SavesPresent) return(-1);
			if (Holo && !ArchiveCampaign && !ArchiveItems.empty()) LoadOptionsClass::Request_Selection(ArchiveItems[ArchiveIndex].File);
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Set_Origin(origin);
			return(NSEL_LOAD_MISSION);

		case ACT_CAMPAIGN_LOAD:
			if (!LoadOptionsClass().Files_Present(SaveListKind::Campaign)) return(-1);
			Shell_Play_Sound(SHELL_SFX_SELECT);
			LoadOptionsClass::Request_List(SaveListKind::Campaign, true);
			if (Holo && ArchiveCampaign && !ArchiveItems.empty()) LoadOptionsClass::Request_Selection(ArchiveItems[ArchiveIndex].File);
			_CampaignLoadReturn = true;
			Holo_Set_Origin(origin);
			return(NSEL_LOAD_MISSION);

		case ACT_CUTSCENES:
			if (Page != PAGE_CAMPAIGN) return(-1);
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Take_Page_Cover(origin);
			Movie_Stop();
			Video_Stop();
			Holo_Feeds_Stop();
			Shell_Cutscenes_Screen((int)CampaignClass::From_Name(Firestorm ? "GDIFS" : "GDI1"));
			Holo_Back_From_Page();
			CutscenesKnown = Shell_Cutscenes_Count(CutscenesOpen, CutscenesTotal);
			StaticDirty = true;
			return(-1);

		case ACT_OPTIONS:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Set_Origin(origin);
			return(NSEL_OPTIONS);

		case ACT_QUIT:
			Shell_Play_Sound(SHELL_SFX_BACK);
			if (!Shell_Finish_Backup()) {
				StaticDirty = true;
				return(-1);
			}
			return(NSEL_EXIT);

		case ACT_INTRO:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			return(NSEL_INTRO);

		case ACT_CREDITS:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Set_Origin(origin);
			return(NSEL_VIEW_CREDITS);

		case ACT_VERSION:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			// On the holotable the version box is a window over the menu (its modal layer), as the profile list is
			// (queue/w2/holopages-2520.md, part 2); the flat menu still leaves for it.
			if (Holo && Shell_Holo_Available()) {
				Holo_Set_Origin(origin);
				Shell_Version_Dialog();
				if (UpdateService::Instance().Is_Exit_Requested()) {
					return(NSEL_EXIT);
				}
				UpdateRevision = UpdateService::Instance().Revision();
				StaticDirty = true;
				return(-1);
			}
			return(NSEL_VERSION);

		case ACT_UPDATE_BADGE:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Set_Origin(origin);
			if (Shell_Update_Run_Available() || UpdateService::Instance().Is_Exit_Requested()) {
				return(NSEL_EXIT);
			}
			UpdateRevision = UpdateService::Instance().Revision();
			StaticDirty = true;
			return(-1);

		case ACT_WDT:
			if (!FirestormInstalled) return(-1);
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Firestorm = true;
			Apply_Rules();
			_TourReturn = true;
			_TourTicker = HoloTicker;
			Holo_Set_Origin(origin);
			return(NSEL_WDT);

		case ACT_CAMPAIGN_PAGE:
		case ACT_MP_PAGE:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Take_Page_Cover(origin);
			Page = action == ACT_CAMPAIGN_PAGE ? PAGE_CAMPAIGN : PAGE_MULTIPLAYER;
			Build_Items();
			if (Page == PAGE_CAMPAIGN && Firestorm) Set_Focus(2, false);
			CampaignPicked = false;
			return(-1);

		case ACT_BACK:
		{
			Shell_Play_Sound(SHELL_SFX_BACK);
			ShellPageType from = Page;
			Page = PAGE_MAIN;
			Build_Items();
			ShellActionType const parent = from == PAGE_MULTIPLAYER ? ACT_MP_PAGE : ACT_CAMPAIGN_PAGE;
			for (int i = 0; i < (int)Items.size(); i++) {
				if (Items[i].Action == parent) Set_Focus(i, false);
			}
			if (Holo) {
				Holo_Set_Origin(HoloParentCallout.W > 0 ? HoloParentCallout : Holo_Top_Row(Focus));
				HoloParentCallout = {};
				HoloShellClass::Get().Take_Cover(HoloAnim::Navigation::Back);
			}
			return(-1);
		}

		case ACT_CAMPAIGN:
		{
			ShellItemType const & item = Items[Focus];
			if (!item.Enabled || item.Campaign < 0) return(-1);
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Set_Origin(origin);
			ShellCampaignNextType const * const next = Under_Way(item.Campaign);
			int const difficulty = Shell_Choose_Difficulty(next != nullptr ? next->Difficulty : Options.Difficulty);
			StaticDirty = true;
			if (difficulty < 0) return(-1);
			Options.Difficulty = difficulty;
			Options.Save_Settings();
			Firestorm = (item.Preview == PREVIEW_CAMPAIGN_FS);
			Apply_Rules();
			// One under way goes on where it stands; its mission record can start it over.
			if (next == nullptr || Shell_Campaign_Continue(item.Campaign, item.Faction == 1, difficulty) != 1) {
				Preselect_Campaign(item.Campaign);
			}
			return(NSEL_START_NEW_GAME);
		}

		case ACT_MISSIONS:
		{
			// The mission record of the campaign in focus. A mission picked there starts the way
			// a campaign does, with the mission already chosen. The campaign's own rules are put
			// in force first, since its mission names and its campaign map are read under them,
			// and put back if the player only looked.
			if (Page != PAGE_CAMPAIGN || Focus < 0 || Focus >= (int)Items.size()) return(-1);
			ShellItemType const & item = Items[Focus];
			if (item.Action != ACT_CAMPAIGN || !item.Enabled || item.Campaign < 0) return(-1);
			Shell_Play_Sound(SHELL_SFX_SELECT);

			// On the holotable the mission record is a page of its own, as the lobbies are.
			Holo_Take_Page_Cover(origin);
			Movie_Stop();
			Video_Stop();
			Holo_Feeds_Stop();
			std::string title = std::string(item.Preview == PREVIEW_CAMPAIGN_FS ? "FIRESTORM " : "TIBERIAN SUN ") + (item.Faction == 1 ? "NOD" : "GDI");
			bool const was = Firestorm;
			bool const wanted = (item.Preview == PREVIEW_CAMPAIGN_FS);
			if (wanted != was) {
				Firestorm = wanted;
				Apply_Rules();
			}
			if (Shell_Missions_Screen(item.Campaign, item.Faction == 1, title.c_str()) == 1) {
				return(NSEL_START_NEW_GAME);
			}
			if (wanted != was) {
				Firestorm = was;
				Apply_Rules();
			}
			Holo_Back_From_Page();
			StaticDirty = true;
			return(-1);
		}

		// The game a match is played as, Tiberian Sun or Firestorm, is picked in the skirmish
		// setup and in each lobby's room; the menu no longer switches it.
		case ACT_RULES:
			return(-1);

		case ACT_LOGO:
		{
			// Match the logo drawn by the current menu.
			bool nod = Holo ? Holo_Nod() : Page == PAGE_CAMPAIGN && Focus >= 0 && Focus < (int)Items.size() && Items[Focus].Faction == 1;
			// Ten clicks in a row, each within 1.5 seconds of the last, open the menu duel.
			DWORD now = GetTickCount();
			LogoClicks = MenuDuel::Count_Click(LogoClicks, LogoLastClick, now);
			LogoLastClick = now;
			if (LogoClicks >= MenuDuel::OPEN_CLICKS) {
				LogoClicks = 0;
				Holo_Take_Page_Cover(origin);
				Movie_Stop();
				Video_Stop();
				Holo_Feeds_Stop();
				Shell_Menu_Duel();
				Holo_Back_From_Page();
				Keyboard->Clear();
				StaticDirty = true;
				return(-1);
			}
			Shell_Logo_Click(nod);
			StaticDirty = true;
			return(-1);
		}

		case ACT_STATS:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			// The record is read again on the way back, so the preview matches what was shown.
			// On the holotable it is a page of its own, as the lobbies are (queue/w2/holopages-2520.md, part 2).
			Holo_Take_Page_Cover(origin);
			Movie_Stop();
			Video_Stop();
			Holo_Feeds_Stop();
			Shell_Stats_Screen();
			Holo_Back_From_Page();
			Refresh_Data();
			StaticDirty = true;
			return(-1);

		case ACT_ACHIEVEMENTS:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Take_Page_Cover(origin);
			Movie_Stop();
			Video_Stop();
			Holo_Feeds_Stop();
			Shell_Achievements_Screen();
			Holo_Back_From_Page();
			Refresh_Achievement_Item();
			BaseCacheFor = -1;
			StaticDirty = true;
			return(-1);

		case ACT_PROFILE:
			// A new profile has its own saved games, campaigns, and tour front, so reload them all.
			if (Page == PAGE_MAIN || Page == PAGE_CAMPAIGN || Page == PAGE_MULTIPLAYER) {
				Shell_Play_Sound(SHELL_SFX_SELECT);
				Holo_Set_Origin(origin);
				if (Shell_Profile_Picker() == 1) {
					CnCNet_Menu_Close();
					Network = {};
					HoloContinue = -2;
					ArchiveDirty = true;
					ArchiveItems.clear();
					Load_Holo_Tour();
					Refresh_Data();
					Build_Items();
					StaticDirty = true;
				}
			}
			return(-1);

		case ACT_THEME_GDI:
		case ACT_THEME_NOD:
		{
			Shell_Play_Sound(SHELL_SFX_TOGGLE, action == ACT_THEME_NOD ? 940 : 1050);
			ShellThemeMode const cur = Holo_Theme();
			bool const want_nod = (action == ACT_THEME_NOD);
			if ((want_nod && cur == SHELL_THEME_NOD) || (!want_nod && cur == SHELL_THEME_GDI)) {
				Options.ShellTheme = 1;
			} else {
				Options.ShellTheme = want_nod ? 3 : 2;
			}
			Options.Save_Settings();
			HoloSchemeFade = true;
			StaticDirty = true;
			return(-1);
		}

		case ACT_ORDER:
			if (HoloOrderQuick != 0) {
				return(Holo_Quick(HoloOrderQuick, HoloOrderRect));
			}
			if (Focus >= 0 && Focus < (int)Items.size() && Items[Focus].Enabled) {
				if (Items[Focus].Action == ACT_CAMPAIGN_PAGE) HoloParentCallout = HoloOrderRect;
				return(Activate(Items[Focus].Action, HoloOrderRect));
			}
			return(-1);

	}
	return(-1);
}


/// <summary>
/// MenuStudio 100 ms pointer hover dwell on Home rows so fast sweeps do not flicker previews. Only a pointer that has
/// moved starts one: at rest on a row it leaves the choice to the keyboard.
/// </summary>
void ShellMenuClass::Hover_Dwell(bool moved, DWORD now)
{
	if (MouseItem < 0 || !Items[MouseItem].Enabled || MouseItem == Focus) {
		HoverPendingItem = -1;
	} else if (MouseItem != HoverPendingItem) {
		HoverPendingItem = moved ? MouseItem : -1;
		HoverPendingSince = now;
	} else if (now - HoverPendingSince >= 100 && !HoloShellClass::Get().Cover_Active()) {
		int const prev = Focus;
		Set_Focus(HoverPendingItem, true);
		HoverPendingItem = -1;
		if (Focus != prev && now - LastHoverSfx >= 35) {
			Shell_Play_Sound(SHELL_SFX_ROLLOVER);
			LastHoverSfx = now;
		}
	}
}


int ShellMenuClass::Handle_Input(DWORD now)
{
	int mousex = Get_Mouse_X();
	int mousey = Get_Mouse_Y();
	float dx = To_Design_X(mousex);
	float dy = To_Design_Y(mousey);

	bool wason = MouseOnAction;
	ShellActionType wasaction = MouseAction;
	int wasarg = MouseArg;

	MouseItem = -1;
	MouseArg = -1;
	MouseOnAction = false;
	for (ShellHitType const & hit : Hits) {
		if (dx >= hit.X && dx < hit.X + hit.W && dy >= hit.Y && dy < hit.Y + hit.H) {
			if (hit.Item >= 0) {
				MouseItem = hit.Item;
			} else {
				MouseOnAction = true;
				MouseAction = hit.Action;
				MouseArg = hit.Arg;
			}
			break;
		}
	}
	if (!MouseOnAction && MouseItem < 0 && Holo && HoloOrderRect.W > 0.0f
		&& dx >= HoloOrderRect.X && dx < HoloOrderRect.X + HoloOrderRect.W
		&& dy >= HoloOrderRect.Y && dy < HoloOrderRect.Y + HoloOrderRect.H) {
		MouseOnAction = true;
		MouseAction = ACT_ORDER;
		MouseArg = 0;
	}

	if (MouseOnAction != wason || (MouseOnAction && (MouseAction != wasaction || MouseArg != wasarg))) {
		StaticDirty = true;
		if (MouseOnAction && MouseAction != ACT_LOGO && now - LastHoverSfx >= 35) {
			Shell_Play_Sound(SHELL_SFX_ROLLOVER);
			LastHoverSfx = now;
		}
	}

	static int _lastx = -1;
	static int _lasty = -1;
	// Where it went while another page was open is no move on this one.
	static DWORD _lastpass = 0;
	bool const pointer_moved = now - _lastpass < 250 && (mousex != _lastx || mousey != _lasty);
	_lastpass = now;
	if (Holo && Page == PAGE_MAIN) {
		Hover_Dwell(pointer_moved, now);
	} else if (pointer_moved && MouseItem >= 0) {
		int const prev = Focus;
		Set_Focus(MouseItem, true);
		if (Focus != prev && now - LastHoverSfx >= 35) {
			Shell_Play_Sound(SHELL_SFX_ROLLOVER);
			LastHoverSfx = now;
		}
	}
	_lastx = mousex;
	_lasty = mousey;
	auto in_archive = [&]() {
		return(Holo && Focus >= 0 && Focus < (int)Items.size() && !ArchiveItems.empty()
			&& (Items[Focus].Action == ACT_LOAD || Items[Focus].Action == ACT_CAMPAIGN_LOAD)
			&& ArchiveCampaign == (Page == PAGE_CAMPAIGN));
	};
	ArchiveHover = in_archive() && !MouseOnAction && MouseItem < 0 ? HoloArchive::Hit(dx, dy, (int)ArchiveItems.size()) : -1;
	int const wheel = Holo ? Game_Window_Take_Wheel() : 0;
	if (wheel && in_archive() && (MouseItem == Focus || ArchiveHover >= 0)) {
		Step_Archive(wheel > 0 ? -1 : 1);
	}

	while (Keyboard->Check() != KN_NONE) {
		int key = Keyboard->Get();
		if (key & KN_RLSE_BIT) {
			continue;
		}
		int code = key & 0xFF;

		if (code != VK_LBUTTON && code != VK_RBUTTON && code != VK_MBUTTON && ScreenCapture_Try_Hotkey(key)) {
			continue;
		}

		if (code == VK_RBUTTON) {
			LogoClicks = 0;
		}
		if (code == VK_LBUTTON) {
			if (in_archive() && ArchiveHover >= 0) {
				if (ArchiveHover == HoloArchive::MAIN_CARD) return(Activate(Items[Focus].Action, HoloArchive::Cards[ArchiveHover]));
				Step_Archive(HoloArchive::Step[ArchiveHover]);
				continue;
			}
			if (MouseItem >= 0 || !MouseOnAction || MouseAction != ACT_LOGO) {
				LogoClicks = 0;
			}
			if (MouseItem >= 0 && Items[MouseItem].Enabled) {
				Set_Focus(MouseItem, true);
				return(Activate(Items[MouseItem].Action));
			}
			if (MouseOnAction && MouseAction == ACT_HOLO_TILE) {
				int const quick = Holo_Tile_Quick(MouseArg);
				if (quick != 0) return(Holo_Quick(quick, Holo_Action_Rect(ACT_HOLO_TILE, MouseArg)));
				continue;
			}
			if (MouseOnAction) {
				if (MouseArg >= 0) {
					Set_Focus(MouseArg, true);
				}
				return(Activate(MouseAction));
			}
			continue;
		}

		HoverPendingItem = -1;	// a key takes over from the pointer
		switch (code) {
			case VK_UP:
			{
				int const prev = Focus;
				Set_Focus(Next_Enabled(Focus, -1), false);
				if (Focus != prev && now - LastHoverSfx >= 35) {
					Shell_Play_Sound(SHELL_SFX_ROLLOVER);
					LastHoverSfx = now;
				}
				break;
			}

			case VK_DOWN:
			{
				int const prev = Focus;
				Set_Focus(Next_Enabled(Focus, 1), false);
				if (Focus != prev && now - LastHoverSfx >= 35) {
					Shell_Play_Sound(SHELL_SFX_ROLLOVER);
					LastHoverSfx = now;
				}
				break;
			}

			case VK_RETURN:
				if (Items[Focus].Enabled) {
					return(Activate(Items[Focus].Action));
				}
				break;

			// The holotable's quick action: the focused row's white tile (decision 16).
			case VK_SPACE:
				if (Holo && Page == PAGE_MAIN && !HoloTiles.empty() && HoloTiles[0].Act) {
					return(Holo_Quick(HoloTiles[0].Quick, Holo_Action_Rect(ACT_HOLO_TILE, 0)));
				}
				break;

			case VK_ESCAPE:
				if (Page != PAGE_MAIN) {
					return(Activate(ACT_BACK));
				}
				// Escape moves to Quit first, so a stray press never closes the game.
				if (Items[Focus].Action == ACT_QUIT) {
					return(Activate(ACT_QUIT));
				}
				{
					int const prev = Focus;
					Set_Focus((int)Items.size() - 1, false);
					if (Focus != prev && now - LastHoverSfx >= 35) {
						Shell_Play_Sound(SHELL_SFX_ROLLOVER);
						LastHoverSfx = now;
					}
				}
				break;

			case 'P':
				if (Page == PAGE_MAIN || Page == PAGE_CAMPAIGN || Page == PAGE_MULTIPLAYER) {
					return(Activate(ACT_PROFILE));
				}
				break;

			case 'M':
			case VK_RIGHT:
			case VK_LEFT:
				if (code != 'M' && in_archive()) {
					Step_Archive(code == VK_RIGHT ? 1 : -1);
					break;
				}
				// On the campaign page M / Right open the mission record of the campaign in focus;
				// on the main page M stays the Multiplayer hotkey.
				if (Page == PAGE_CAMPAIGN && (code == 'M' || code == VK_RIGHT)) {
					return(Activate(ACT_MISSIONS));
				}
				if (Holo && (code == VK_LEFT || code == VK_RIGHT)) {
					int const delta = code == VK_RIGHT ? 1 : -1;
					if (Page == PAGE_MULTIPLAYER || (Page == PAGE_MAIN && Focus >= 0 && Focus < (int)Items.size() && Items[Focus].Action == ACT_MP_PAGE)) {
						HoloShellClass::Get().Step_Relays(delta);
						Shell_Play_Sound(SHELL_SFX_ROLLOVER);
						break;
					}
					break;
				}
				if (code == VK_RIGHT || code == VK_LEFT) {
					break;
				}
				[[fallthrough]];

			default:
				for (int index = 0; index < (int)Items.size(); index++) {
					if (Items[index].Key == code && Items[index].Enabled) {
						Set_Focus(index, false);
						return(Activate(Items[index].Action));
					}
				}
				break;
		}
	}

	return(-1);
}


void ShellMenuClass::Play_Menu_Intro(void)
{
	ShellThemeMode const theme = Holo_Theme();
	Mp4MoviePlayer movie;
	std::string name;
	auto open = [&](bool hd) {
		name = Shell_Intro_Stem(theme);
		if (hd) name += "-1080p";
		std::wstring const path = Mp4Movie_Find_Path(name.c_str());
		return(!path.empty() && movie.Open_Nv12(path, int(Options.SoundVolume * 255.0), true));
	};
	bool const hd = Scale <= 0.5f;
	if (!open(hd) && !open(!hd)) {
		DebugString("Shell intro: no playable %s movie. Opening the menu.\n", Shell_Intro_Stem(theme));
		return;
	}

	DebugString("Shell intro: %s.mp4 (%dx%d @ %d fps, theme %d, tour %d)\n",
		name.c_str(), movie.Width(), movie.Height(), movie.Frame_Rate(), Options.ShellTheme, HoloTourSide);
	// Warm the live page and shaders under black before starting the movie clock.
	GpuShell_Drop_Layer(HOLO_STARTUP);
	for (int i = 0; i < 3; ++i) {
		Windows_Message_Handler();
		Holo_Pass(nullptr, nullptr, 0.0);
	}

	Mp4MoviePlayer::Nv12Frame picture;
	MovieSkip::Playback playback(name.c_str());
	bool finished = false;
	int shown = 0;
	while (!finished && VQA_Message_Handler()) {
		if (Overlay_Is_Active() || Overlay_Foreground_Is_Discord()) {
			Keyboard->Clear();
		} else if (MovieSkip::Idle()) {
			break;
		}
		if (!GameInFocus || Overlay_Wants_Pause()) {
			movie.Pause();
			Sleep(16);
			continue;
		}
		movie.Resume();
		if (!movie.Walk_Nv12(picture, finished)) {
			if (!finished) Sleep(1);
			continue;
		}
		GpuShell_Upload_Nv12(HOLO_STARTUP, picture.Planes.data(), picture.Width, picture.Height, picture.Bt709, picture.FullRange);
		if (!GpuShell_Has_Layer(HOLO_STARTUP)) break;
		Holo_Pass(nullptr, nullptr, picture.Seconds);
		++shown;
	}
	DebugString("Shell intro: %s, %d of %d frames shown, last picture %.3f s\n",
		finished ? "complete" : "interrupted", shown, movie.Current_Frame(), picture.Seconds);
	movie.Close();
	GpuShell_Drop_Layer(HOLO_STARTUP);
	Keyboard->Clear();
}


void ShellMenuClass::Draw_Menu_Intro(HoloFrameType & frame, double seconds)
{
	HoloShellClass & holo = HoloShellClass::Get();
	HoloRectType const screen = holo.Screen_Rect();
	if (!GpuShell_Has_Layer(HOLO_STARTUP)) {
		holo.Add_Fill(screen.X, screen.Y, screen.W, screen.H, 0xFF000000u);
		return;
	}
	float const opacity = (float)HoloAnim::Intro_Opacity(seconds);
	if (opacity <= 0.0f) return;
	if (opacity >= 1.0f) {
		// Keep the menu animation running, but omit the hidden draws until the dissolve.
		frame.DrawBackdrop = false;
		frame.PageStart = -1;
		frame.DrawCount = 0;
	}

	// Keep the 16:9 film registered to the menu's design space on wider or taller displays.
	if (screen.X < 0.0f) {
		holo.Add_Fill(screen.X, screen.Y, -screen.X, screen.H, 0xFF000000u, opacity);
		holo.Add_Fill(SHELL_DESIGN_WIDTH, screen.Y, -screen.X, screen.H, 0xFF000000u, opacity);
	}
	if (screen.Y < 0.0f) {
		holo.Add_Fill(screen.X, screen.Y, screen.W, -screen.Y, 0xFF000000u, opacity);
		holo.Add_Fill(screen.X, SHELL_DESIGN_HEIGHT, screen.W, -screen.Y, 0xFF000000u, opacity);
	}
	HoloDrawType film;
	film.Kind = HOLO_DRAW_FEED;
	film.Layer = HOLO_STARTUP;
	film.Rect = {0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT};
	film.Opacity = opacity;
	holo.Add_Draw(film);
}


int ShellMenuClass::Run(bool play_intro)
{
	if (!Holo_Shot_Folder() && !Shell_Shot_Folder()) ModeMaps::Start_Worker();
	OwnerDraw::Capture_Mouse();
	Keyboard->Clear();

	int result = -1;

	// Dialogs opened from the holotable (profile, version, prompts) draw as its modal layer and run
	// this pass under them.
	if (Holo) {
		HoloShellClass & holo = HoloShellClass::Get();
		holo.Wait_Globe_Briefly(450);
		holo.Set_Under([](void * self) {static_cast<ShellMenuClass *>(self)->Holo_Pass();}, this);
		holo.Start_Cover();
		if (play_intro && Page == PAGE_MAIN && !Holo_Shot_Folder() && !Shell_Shot_Folder()
			&& AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL) {
			Play_Menu_Intro();
		}
	}

	// Moving between menu pages and screens leaves the music alone; it only starts if silent.
	ThemeType theme = Fetch_Main_Menu_Theme();
	if (!Theme.Still_Playing() && !Theme.Is_Player_Paused()) {
		Theme.Play_Song(theme);
	}

	if (ReopenMissions) {
		ReopenMissions = false;
		result = Activate(ACT_MISSIONS);
		Keyboard->Clear();
	}

	if (Holo_Shot_Folder() != nullptr) {
		if (!Holo) {
			DebugString("HoloShot: the holotable is not available (option off or no GPU pass); nothing taken\n");
			ExitProcess(3);
		}
		if (Holo_Shot_Match()) {
			// The match hand-over (queue/w2/holopages-2520.md, part 2): the menu settles, then opens the skirmish setup
			// as SKIRMISH does; the setup clicks START itself (Shell_Skirmish_Setup).
			for (int pass = 0; pass < 120; pass++) {
				Windows_Message_Handler();
				Holo_Pass();
				Sleep(10);
			}
			if (Holo_Shot_Live_Play()) {	// A still of the menu with its row chosen.
				for (int i = 0; i < (int)Items.size(); i++) {
					if (Items[i].Action == ACT_LIVE_PLAY) Set_Focus(i, false);
				}
				std::string const path = std::string(Holo_Shot_Folder()) + "\\live-00-menu.png";
				for (int pass = 0; pass < 70; pass++) {
					if (pass == 60) Backend_Request_Screenshot_Report(path.c_str(), "live-00-menu");
					Windows_Message_Handler();
					Holo_Pass();
					Sleep(10);
				}
				Backend_Wait_Screenshots(5000);
			}
			DebugString("HoloShot: match: the menu opens the %s setup\n", Holo_Shot_Live_Play() ? "map editor" : "skirmish");
			result = Activate(Holo_Shot_Live_Play() ? ACT_LIVE_PLAY : ACT_SKIRMISH);
		} else if (Holo_Shot_World_Battle()) {
			// Wave 3300, part V: one tour battle as the player starts it; the tour screen deploys by itself
			// (WdtScreenClass::Shot_Deploy).
			for (int pass = 0; pass < 120; pass++) {
				Windows_Message_Handler();
				Holo_Pass();
				Sleep(10);
			}
			DebugString("HoloShot: tour battle: the menu opens the tour\n");
			result = Activate(ACT_WDT);
		} else {
			Holo_Shoot(Holo_Shot_Folder());
			ExitProcess(0);
		}
	}

	if (Shell_Shot_Folder() != nullptr) {
		Shoot_Views(Shell_Shot_Folder());
		Shell_Cutscenes_Shoot(Shell_Shot_Folder());
		if (FirestormInstalled) {
			Firestorm = !Firestorm;
			Apply_Rules();
			Shell_Cutscenes_Shoot(Shell_Shot_Folder());
			Firestorm = !Firestorm;
			Apply_Rules();
		}
		if (ConfigINI.Get_Bool("Debug", "CutscenesOnly", false)) ExitProcess(0);
		Shell_Options_Shoot(Shell_Shot_Folder());
		Shell_Reconnect_Shoot(Shell_Shot_Folder());
		Shell_Desync_Shoot(Shell_Shot_Folder());
		Shell_Lobby_Shoot(Shell_Shot_Folder());
		Shell_CnCNet_Shoot(Shell_Shot_Folder());
		LoadOptionsClass::Shoot_Lists(Shell_Shot_Folder());
		Shell_Hotkeys_Shoot(Shell_Shot_Folder());
		Shell_WDT_Shoot(Shell_Shot_Folder());
		result = Activate(ACT_SKIRMISH);
	}

	bool const network_menu = !Holo_Shot_Folder() && !Shell_Shot_Folder();
	ULONGLONG next_network = 0;
	while (result == -1) {
		if (UpdateService::Instance().Is_Exit_Requested()) {
			result = NSEL_EXIT;
			break;
		}
		Call_Back();
		Commander::Auto_Backup_Service();
		Windows_Message_Handler();
		Discord_Menus();
		{
			uint64_t const upd_rev = UpdateService::Instance().Revision();
			if (upd_rev != UpdateRevision) {
				UpdateRevision = upd_rev;
				StaticDirty = true;
			}
		}
		if (network_menu && MenuPresentedOnce && Page == PAGE_MAIN && !Spawner_Background() && !Spawner_Is_Active()) {
			UpdateSnapshot const upd = UpdateService::Instance().Snapshot();
			if (upd.should_auto_show_modal) {
				UpdateService::Instance().Mark_Auto_Modal_Shown();
				if (Shell_Update_Run_Available() || UpdateService::Instance().Is_Exit_Requested()) {
					result = NSEL_EXIT;
					break;
				}
				UpdateRevision = UpdateService::Instance().Revision();
				StaticDirty = true;
				continue;
			}
		}
		if (network_menu && GetTickCount64() >= next_network) {
			CnCNetMenuStatusType const state = CnCNet_Menu_Update();
			if (!Spawner_Background() && !Spawner_Is_Active()) {
				auto code = OpenTSSteam::Poll_Invite();
				bool const epic = code.empty();
				if (epic) code = OpenTSEpic::Poll_Invite();
				if (!code.empty()) {
					bool const join = Shell_Message_Box(epic ? "Join your friend's CnCNet room from Epic Games?" :
						"Join your friend's CnCNet room from Steam?", "JOIN", "DECLINE", nullptr, 0) == 0;
					bool const valid = !epic || OpenTSEpic::Respond(code, join);
					if (join && !valid) Shell_Message_Box("Epic could not confirm this invitation.", "OK", nullptr, nullptr, 0);
					if (join && valid) {
						Shell_CnCNet_Invite(true, code);
						result = Activate(ACT_CNCNET, Holo_Action_Rect(ACT_MP_PAGE));
						Shell_CnCNet_Invite(false);
						continue;
					}
				}
			}
			next_network = GetTickCount64() + 100;
			if (Network != state) {
				Network = state;
				StaticDirty = true;
			}
		}
		if (Discord_Joiner().Stage() != DiscordStage) {
			DiscordStage = Discord_Joiner().Stage();
			if (Page == PAGE_MAIN) {
				Build_Items();
				for (int index = 0; index < (int)Items.size(); index++) {
					if (Items[index].Action == ACT_DISCORD_JOIN && Items[index].Enabled) Set_Focus(index, false);
				}
			}
		}

		if (!GameInFocus) {
			Sleep(50);
			continue;
		}

		LARGE_INTEGER frequency, t0, t1, t2, t3, t4;
		QueryPerformanceFrequency(&frequency);
		QueryPerformanceCounter(&t0);
		DWORD now = GetTickCount();
		result = Handle_Input(now);
		if (result != -1) {
			break;
		}
		QueryPerformanceCounter(&t1);

		// The holotable shows the hotkey on the focused row at once.
		if (!Holo && !TooltipShown && now - FocusTime > 300) {
			TooltipShown = true;
			StaticDirty = true;
		}

		time_t clock = time(nullptr);
		int minute = localtime(&clock)->tm_min;
		if (minute != ClockMinute) {
			ClockMinute = minute;
			StaticDirty = true;
		}

		if (Holo) {
			t2 = t1;
			t3 = t1;
			Holo_Pass(&t2, &t3);
		} else {
			if (StaticDirty || BackupShown != Shell_Backup_Note_Key()) {
				Render_Static();
			}
			QueryPerformanceCounter(&t2);

			Render_View();
			QueryPerformanceCounter(&t3);

			float scroll_x = 0.0f;
			float scroll_y = 0.0f;
			Shell_Grid_Scroll_At(t0.QuadPart, frequency.QuadPart, scroll_x, scroll_y);
			if (Frame16.size() != Static16.size()) {
				Frame16.resize(Static16.size());
			}
			std::memcpy(Frame16.data(), Static16.data(), Static16.size() * sizeof(uint16_t));
			Shell_Draw_Grid_Masked_16(
				Frame16.data(),
				ScreenWidth,
				StaticCanvas.Get_Pixels(),
				ShellGrid::MASK_SENTINEL,
				ScreenWidth,
				ScreenHeight,
				scroll_x,
				scroll_y
			);

			Shell_Copy_16(*HiddenSurface, Frame16.data(), ScreenWidth, ScreenHeight);
			ViewCanvas.Copy_To_Surface(*HiddenSurface, ViewX, ViewY);
			Update_Visible_Surface(HiddenSurface);
		}
		Shell_Transition_Shown("the main menu");
		MenuPresentedOnce = true;
		QueryPerformanceCounter(&t4);

		// A slow pass of the menu is reported by part, so a stall can be traced to its cause.
		auto ms = [&](LARGE_INTEGER a, LARGE_INTEGER b) {return((double)(b.QuadPart - a.QuadPart) * 1000.0 / frequency.QuadPart);};
		if (ms(t0, t4) > 60.0) {
			DebugString("Shell menu: slow pass %.0f ms (input %.0f, page %.0f, preview %.0f, present %.0f)\n",
				ms(t0, t4), ms(t0, t1), ms(t1, t2), ms(t2, t3), ms(t3, t4));
		}

		// Pace fast passes lightly so the menu loop does not starve the video decoder thread.
		if (ms(t0, t4) < 12.0) {
			Sleep(1);
		}
	}

	// The next menu instance restores the invoking row only on an immediate return.
	if (Holo && (result == NSEL_OPTIONS || result == NSEL_SKIRMISH || result == NSEL_LIVE_PLAY || result == NSEL_LOAD_MISSION || result == NSEL_VIEW_CREDITS)
		&& Shell_Holo_Available()) {
		if (result == NSEL_OPTIONS) _MenuReturn = ACT_OPTIONS;
		if (result == NSEL_SKIRMISH) _MenuReturn = ACT_SKIRMISH;
		if (result == NSEL_LIVE_PLAY) _MenuReturn = ACT_LIVE_PLAY;
		if (result == NSEL_LOAD_MISSION && Page == PAGE_MAIN) _MenuReturn = ACT_LOAD;
		HoloShellClass::Get().Take_Cover();
	}
	HoloShellClass::Get().Set_Under(nullptr, nullptr);
	Movie_Stop();
	Video_Stop();
	Holo_Feeds_Stop();
	OwnerDraw::Release_Mouse();
	Keyboard->Clear();
	return(result);
}


//---------------------------------------------------------------------------------------
// Static layer
//---------------------------------------------------------------------------------------

void ShellMenuClass::Render_Static(void)
{
	ShellCanvasClass & canvas = StaticCanvas;
	Hits.clear();

	canvas.Clear(ShellGrid::MASK_SENTINEL);

	Render_Header(canvas);
	Render_Nav(canvas);
	Render_Footer(canvas);
	BackupShown = Shell_Backup_Note_Key();
	Shell_Draw_Backup_Note(canvas, SHELL_DESIGN_WIDTH - MARGIN_X, SHELL_DESIGN_HEIGHT - 120.0f, SHELL_ALIGN_RIGHT);

	canvas.Fill(VIEW_X, VIEW_Y, VIEW_W, VIEW_H, SHELL_PANEL);
	canvas.Frame(VIEW_X, VIEW_Y, VIEW_W, VIEW_H, 2.0f, SHELL_RULE);

	Render_Strip(canvas);
	Render_Tooltip(canvas);

	canvas.Sync();
	canvas.Copy_To_16(Static16.data(), ScreenWidth, ScreenWidth, ScreenHeight, 0, 0);
	StaticDirty = false;
}


std::string Network_Summary(CnCNetMenuStatusType const & network)
{
	if (network.State == CnCNetMenuStatusType::OFFLINE) return("OFFLINE");
	if (network.State == CnCNetMenuStatusType::CONNECTING) return("CONNECTING");
	return(std::to_string(network.OpenGames) + (network.OpenGames == 1 ? " OPEN GAME" : " OPEN GAMES"));
}


void Draw_Network_Status(ShellCanvasClass & canvas, HoloPaletteType const & pal, CnCNetMenuStatusType const & network, float right, float center, bool title)
{
	bool const online = network.State == CnCNetMenuStatusType::ONLINE;
	unsigned const ink = online ? pal.Green : (network.State == CnCNetMenuStatusType::CONNECTING ? pal.Amber : pal.Muted);
	if (title) canvas.Text(right, center - 34.0f, "CNCNET", SHELL_FONT_MONO, 22.0f, pal.Soft, SHELL_ALIGN_RIGHT, 0.14f);
	float const y = title ? center + 2.0f : center - 14.0f;
	float const w = canvas.Text(right, y, Network_Summary(network).c_str(), SHELL_FONT_MONO, 26.0f, ink, SHELL_ALIGN_RIGHT, 0.08f);
	for (int bar = 0; bar < 3; bar++) {
		float const h = 10.0f + bar * 7.0f;
		canvas.Fill(right - w - 48.0f + bar * 10.0f, y + 25.0f - h, 6.0f, h, ink, online || bar == 0 ? 255 : 96);
	}
}


void ShellMenuClass::Render_Header(ShellCanvasClass & canvas)
{
	char const * section = Page == PAGE_MAIN ? "" : (Page == PAGE_CAMPAIGN ? "CAMPAIGNS" : "MULTIPLAYER");
	Draw_Brand(canvas, section);

	char clock[16];
	time_t now = time(nullptr);
	strftime(clock, sizeof(clock), "%H:%M", localtime(&now));

	std::string profile = Profiles.Name();
	Upper(profile);
	if (profile.size() > 12) profile.resize(12);

	struct {
		char const * Code;
		std::string Value;
		unsigned Background;
		unsigned Ink;
		bool Clickable;
		ShellActionType Action;
	} tiles[] = {
		{Network.State == CnCNetMenuStatusType::ONLINE ? "CNCNET OPEN" : "CNCNET",
			Network.State == CnCNetMenuStatusType::ONLINE ? std::to_string(Network.OpenGames) : Network_Summary(Network),
			Network.State == CnCNetMenuStatusType::ONLINE ? SHELL_GREEN : SHELL_PANEL2,
			Network.State == CnCNetMenuStatusType::ONLINE ? SHELL_BLACK : SHELL_WHITE, true, ACT_CNCNET},
		{Page == PAGE_MAIN ? "PROFILE" : "PROFILE", profile, SHELL_WHITE, SHELL_BLACK, Page == PAGE_MAIN, ACT_PROFILE},
		{"LOCAL", clock, SHELL_PANEL2, SHELL_WHITE, false, ACT_RULES},
	};

	float width = 300.0f;
	float x = SHELL_DESIGN_WIDTH - MARGIN_X - (width * 3 + 12.0f * 2);
	bool nod = Holo ? Holo_Nod() : Page == PAGE_CAMPAIGN && Focus >= 0 && Focus < (int)Items.size() && Items[Focus].Faction == 1;
	Shell_Draw_EVA_Tile(canvas, x - 12.0f, nod);
	Hits.push_back({x - 12.0f - 300.0f, 96.0f, 300.0f, 104.0f, -1, ACT_LOGO});
	if (Shell_Logo_Speaking()) StaticDirty = true;
	for (auto const & tile : tiles) {
		canvas.Fill(x, 96.0f, width, 104.0f, tile.Background);
		canvas.Text(x + 18.0f, 110.0f, tile.Code, SHELL_FONT_MONO, 20.0f, tile.Ink, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(x + 18.0f, 152.0f, tile.Value.c_str(), SHELL_FONT_DISPLAY, 26.0f, tile.Ink);
		if (tile.Clickable) {
			Hits.push_back({x, 96.0f, width, 104.0f, -1, tile.Action});
		}
		x += width + 12.0f;
	}
}


void ShellMenuClass::Render_Nav(ShellCanvasClass & canvas)
{
	int count = (int)Items.size();
	// On the holotable, PAGE_CAMPAIGN and PAGE_MULTIPLAYER adopt MenuStudio's #deck column.
	float const nav_x = Holo ? 198.0f : NAV_X;
	float const nav_w = Holo ? 1206.0f : NAV_W;
	float y = Holo ? 540.0f : NAV_Y;
	RowTops.assign(count, y);
	float const main_row_h = (Page == PAGE_MAIN && count > 9)
		? std::floor((1448.0f - (count - 1) * NAV_GAP - 112.0f - 54.0f) / (float)(count - 1))
		: (Holo ? (Page == PAGE_CAMPAIGN ? 104.0f : 126.0f) : NAV_ROW_H);

	ShellThemeMode const theme = Holo ? Holo_Theme() : SHELL_THEME_GDI;
	HoloPaletteType const & hpal = Holo_Palette_For(theme);

	if (Holo && Page != PAGE_MAIN) {
		char const * heading = Page == PAGE_CAMPAIGN ? "CAMPAIGNS" : "MULTIPLAYER";
		canvas.Text(nav_x + 8.0f, 472.0f, heading, SHELL_FONT_MONO, 24.0f, hpal.Signal, SHELL_ALIGN_LEFT, 0.22f);
		canvas.Fill(nav_x, 514.0f, nav_w, 2.0f, hpal.Hair);
	}

	// The open look (unbox-3608) is the campaign page's only: one column of open rows, no row numbers and no key hints.
	bool const open = Page == PAGE_CAMPAIGN;
	// The holotable's Campaign and Multiplayer pages stack rows cleanly with hairline dividers.
	bool const stacked = Holo;
	auto open_ground = [&](float top, float h) {
		canvas.Fill(nav_x, top, nav_w, h, Holo ? hpal.RowBg : SHELL_GRID, Holo ? hpal.RowBgAlpha : 255);
	};
	auto quiet_ground = [&](float x, float top, float w, float h, int strength) {
		canvas.Fill(x, top, w, h, Holo ? hpal.Rule : SHELL_RULE, strength);
	};

	for (int index = 0; index < count; index++) {
		ShellItemType const & item = Items[index];
		bool last = (index == count - 1);
		float height = last ? (Holo ? 104.0f : 112.0f) : main_row_h;

		// The last entry (Quit or Back) sits apart, below a rule.
		if (last) {
			if (!stacked) {
				y += 20.0f;
				if (!open) canvas.Fill(nav_x, y, nav_w, 2.0f, SHELL_RULE);
				y += 34.0f;
			} else {
				y += 20.0f;
				canvas.Fill(nav_x, y, nav_w, 2.0f, hpal.Rule);
				y += 18.0f;
			}
		}

		bool focus = (index == Focus);
		ShellFocusPaletteType const focuspal = Holo ? Holo_Focus_Palette(hpal) : ShellFocusPaletteType();
		unsigned ink = focus ? (Holo ? hpal.White : focuspal.Ink) : (item.Enabled ? (Holo ? hpal.White : SHELL_WHITE) : SHELL_RULE2);
		unsigned codeink = focus ? (Holo ? hpal.Signal : focuspal.Ink) : (item.Enabled ? (Holo ? hpal.Muted : SHELL_MUTED) : SHELL_RULE2);
		unsigned subink = focus ? (Holo ? hpal.Soft : focuspal.InkSoft) : (item.Enabled ? (Holo ? hpal.Muted : SHELL_MUTED) : SHELL_RULE2);
		int alpha = 255;
		if (Holo && !focus && !item.Enabled) {
			ink = codeink = subink = hpal.Muted;
			alpha = HOLO_DISABLED_ALPHA;
		}

		bool const strip = item.Action == ACT_CAMPAIGN && item.Enabled && Tallies.count(item.Campaign) != 0;
		float const cell_top = index == 0 || last ? y : y - (stacked ? 0.0f : NAV_GAP / 2.0f);
		float const cell_bottom = y + height + (strip ? (Holo ? 68.0f : NAV_STRIP_H) : 0.0f) + (stacked || last || index == count - 2 ? 0.0f : NAV_GAP / 2.0f);
		ShellFocusInkType mark = {ink, subink, Holo ? hpal.Hair : SHELL_RULE};
		if (Holo) {
			if (focus) {
				float const mh = (open ? cell_bottom : y + height) - cell_top;
				Draw_Studio_Wash(canvas, nav_x, cell_top, nav_w, mh, hpal.WashInk, hpal.WashAlpha, hpal.Signal, false, hpal.WashInk, 209);
				mark.Border = hpal.Signal;
			} else {
				bool const hover = (MouseItem == index);
				canvas.Fill(nav_x, cell_top, nav_w, cell_bottom - cell_top, hover ? hpal.RowHover : hpal.RowBg, hover ? hpal.RowHoverAlpha : hpal.RowBgAlpha);
				canvas.Fill(nav_x, cell_bottom - 2.0f, nav_w, 2.0f, hpal.Hair);
			}
		} else {
			if (open && !focus) {
				open_ground(cell_top, cell_bottom - cell_top);
				if (MouseItem == index) quiet_ground(nav_x, cell_top, nav_w, cell_bottom - cell_top, SHELL_QUIET_REST);
			}
			if (focus) {
				float const mark_top = open ? cell_top : y;
				mark = Shell_Focus(canvas, nav_x, mark_top, nav_w, y + height - mark_top, focuspal);
				ink = mark.Ink;
				codeink = mark.Accent;
				subink = mark.InkSoft;
			}
			if (!open) {
				Shell_Focus_Frame(canvas, nav_x, y, nav_w, height, 2.0f, mark);
				canvas.Text(nav_x + 32.0f, y + height / 2.0f - 16.0f, item.Code, SHELL_FONT_MONO, 30.0f, codeink, SHELL_ALIGN_LEFT, 0.0f, alpha);
			} else if (!last && index < count - 2) {
				quiet_ground(nav_x, cell_bottom - 2.0f, nav_w, 2.0f, 150);
			}
		}

		if (Holo && item.Action == ACT_CAMPAIGN) {
			float const x = nav_x + 136.0f;
			float const room = nav_w - 136.0f - 36.0f - 24.0f;
			float const line_y = Holo_Css_Text(y + (height - 2.0f - 34.0f * 1.33f) / 2.0f, 34.0f);
			if (focus) {
				Draw_Focus_Caret(canvas, nav_x + 116.0f, line_y + 18.0f, hpal.Signal);
			}
			if (item.Enabled) {
				Holo_Page_Line(canvas, x, line_y, room, item.Label, SHELL_FONT_DISPLAY, 34.0f, 22.0f, ink, 0.03f, SHELL_ALIGN_LEFT, alpha);
			} else {
				Holo_Page_Line(canvas, x, y + height * 0.5f - 40.0f, room, item.Label, SHELL_FONT_DISPLAY, 32.0f, 22.0f, ink, 0.03f, SHELL_ALIGN_LEFT, alpha);
				canvas.Text(x, y + height * 0.5f + 8.0f, item.Sub, SHELL_FONT_MONO, 22.0f, subink, SHELL_ALIGN_LEFT, 0.1f, alpha);
			}
		} else if (Holo) {
			float const x = nav_x + 68.0f;
			float const line_y = Holo_Css_Text(y + (height - 2.0f - 38.0f * 1.33f) / 2.0f, 38.0f);
			if (focus) {
				Draw_Focus_Caret(canvas, nav_x + 36.0f, line_y + 21.0f, hpal.Signal);
			}
			float const status = item.Action == ACT_CNCNET ? 336.0f : 0.0f;
			Holo_Page_Line(canvas, x, line_y, nav_w - 104.0f - status, item.Label,
				SHELL_FONT_DISPLAY, 38.0f, 24.0f, ink, 0.04f, SHELL_ALIGN_LEFT, alpha);
			if (status > 0.0f) Draw_Network_Status(canvas, hpal, Network, nav_x + nav_w - 32.0f, y + height * 0.5f, false);
		} else if (last) {
			canvas.Text(nav_x + 136.0f, y + height / 2.0f - 20.0f, item.Label, SHELL_FONT_DISPLAY, 36.0f, ink, SHELL_ALIGN_LEFT, 0.08f);
		} else {
			float room = nav_w - 136.0f - 32.0f;
			if (item.Faction >= 0 && !open) {
				room = nav_w - 136.0f - 40.0f - NAV_LOGO - 24.0f - Tooltip_Width(canvas) - 24.0f;
			}
			float size = 44.0f;
			while (size > 20.0f && canvas.Measure(item.Label, SHELL_FONT_DISPLAY, size, 0.08f) > room) {
				size -= 2.0f;
			}
			float const scale_y = height / NAV_ROW_H;
			canvas.Text(nav_x + 136.0f, y + 34.0f * scale_y + (44.0f - size) * 0.5f, item.Label, SHELL_FONT_DISPLAY, size, ink, SHELL_ALIGN_LEFT, 0.08f);
			size = 26.0f;
			while (size > 16.0f && canvas.Measure(item.Sub, SHELL_FONT_BODY, size) > room) {
				size -= 1.0f;
			}
			canvas.Text(nav_x + 136.0f, y + 94.0f * scale_y + (26.0f - size) * 0.5f, item.Sub, SHELL_FONT_BODY, size, subink);
		}

		if (item.Faction >= 0) {
			bool const row_nod = (item.Faction == 1);
			int const kind = item.Preview != PREVIEW_CAMPAIGN_FS ? Holo_Side_Spin(row_nod) : row_nod ? SPIN_NOD_FS : SPIN_GDI_FS;
			int const logo = Shell_Has_Spin(kind) || Shell_Spin_Pending(kind) ? kind : Holo_Side_Spin(row_nod);
			float const box = Holo ? NAV_LOGO_W_HOLO : NAV_LOGO;
			float const left = open ? nav_x + (Holo ? 20.0f : 14.0f) : nav_x + nav_w - 40.0f - box;
			float const middle = y + height / 2.0f + (open && !Holo ? 10.0f : 0.0f);
			float const side = Holo ? 84.0f : NAV_LOGO;
			if (!HoloLogos.Add(canvas, LOGO_ROWS + index, logo, left + (box - side) / 2.0f, middle - side / 2.0f, side,
				focus && item.Enabled, item.Enabled ? 255 : 70)) {
				char const * picture = row_nod ? "NOD.PNG" : "GDI.PNG";
				int width = 0;
				int height_px = 0;
				if (Shell_Image_Size(picture, width, height_px) && width > 0 && height_px > 0) {
					float scale = std::min(box / width, (Holo ? NAV_LOGO_H_HOLO : NAV_LOGO) / height_px);
					float w = width * scale;
					float h = height_px * scale;
					canvas.Draw_Image(picture, left + (box - w) / 2.0f, middle - h / 2.0f, w, h, item.Enabled ? 255 : 70);
				}
			}
		}

		// The tally strip's content and click area start this far inside the foot of its row.
		float const lift = strip ? 12.0f : 0.0f;
		Hits.push_back({nav_x, y, nav_w, height - lift, index, item.Action});
		RowTops[index] = y;
		y += height;

		if (strip) {
			ShellCampaignTallyType const & tally = Tallies[item.Campaign];
			float const sh = Holo ? 68.0f : NAV_STRIP_H;
			float const right = nav_x + nav_w - 28.0f;
			bool const hover = MouseOnAction && MouseAction == ACT_MISSIONS && MouseArg == index;

			if (!open) {
				canvas.Fill(nav_x, y, nav_w, sh, hover ? SHELL_PANEL2 : SHELL_PANEL);
				canvas.Frame(nav_x, y, nav_w, sh, hover ? 4.0f : 2.0f, (focus || hover) ? SHELL_WHITE : SHELL_RULE);
			} else if (hover) {
				quiet_ground(nav_x, y - lift, nav_w, cell_bottom - y, SHELL_QUIET_HOVER);
			}

			char text[64];
			float const ty = y - lift + sh / 2.0f;
			float mx = nav_x + (Holo ? 136.0f : 32.0f);
			mx += canvas.Text(mx, ty - 11.0f, open ? "MISSIONS" : "MISSIONS", SHELL_FONT_MONO, 20.0f, hover ? (Holo ? hpal.Signal : SHELL_WHITE) : (Holo ? hpal.Muted : SHELL_MUTED), SHELL_ALIGN_LEFT, 0.12f) + 28.0f;
			snprintf(text, sizeof(text), "%d / %d", tally.Done, tally.Total);
			mx += canvas.Text(mx, ty - 16.0f, text, SHELL_FONT_DISPLAY, 26.0f, Holo ? hpal.White : SHELL_WHITE) + 40.0f;

			int const medals = tally.Medals[SHELL_RANK_GOLD] + tally.Medals[SHELL_RANK_SILVER] + tally.Medals[SHELL_RANK_BRONZE];
			if (medals > 0) {
				float need = 0.0f;
				for (int rank = SHELL_RANK_BRONZE; rank <= SHELL_RANK_GOLD; rank++) {
					snprintf(text, sizeof(text), "%d", tally.Medals[rank]);
					need += 52.0f + canvas.Measure(text, SHELL_FONT_MONO, 24.0f) + 12.0f + canvas.Measure(Shell_Rank_Difficulty(rank), SHELL_FONT_MONO, 18.0f, 0.08f) + 32.0f;
				}
				bool const names = mx + need - 32.0f <= right;
				for (int rank = SHELL_RANK_BRONZE; rank <= SHELL_RANK_GOLD; rank++) {
					Shell_Draw_Medal(canvas, mx + 21.0f, ty, 22.0f, rank);
					snprintf(text, sizeof(text), "%d", tally.Medals[rank]);
					mx += 52.0f + canvas.Text(mx + 52.0f, ty - 14.0f, text, SHELL_FONT_MONO, 24.0f, Holo ? hpal.White : SHELL_WHITE) + 10.0f;
					if (names) {
						mx += canvas.Text(mx, ty - 9.0f, Shell_Rank_Difficulty(rank), SHELL_FONT_MONO, 18.0f, Holo ? hpal.Muted : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.08f);
					}
					mx += 28.0f;
				}
			}

			ShellHitType box = {nav_x, y - lift, nav_w, sh, -1, ACT_MISSIONS};
			box.Arg = index;
			Hits.push_back(box);
			y += sh;
		}

		if (!stacked) y += NAV_GAP;
	}
}


void ShellMenuClass::Render_Footer(ShellCanvasClass & canvas)
{
	if (Page != PAGE_MAIN) {
		return;
	}

	struct {
		char const * Label;
		ShellActionType Action;
		bool Show;
	} links[] = {
		{"INTRO", ACT_INTRO, true},
		{"CREDITS", ACT_CREDITS, true},
		{"VERSION", ACT_VERSION, true},
	};

	float x = MARGIN_X;
	float y = SHELL_DESIGN_HEIGHT - 96.0f - 26.0f;
	for (auto const & link : links) {
		if (!link.Show) continue;
		bool hover = MouseOnAction && MouseAction == link.Action;
		float width = canvas.Text(x, y, link.Label, SHELL_FONT_MONO, 24.0f, hover ? SHELL_WHITE : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		float hit_w = width;
		if (link.Action == ACT_VERSION) {
			UpdateSnapshot const upd = UpdateService::Instance().Snapshot();
			std::string const ver_tag = "v" + (!upd.current_release_id.empty() ? upd.current_release_id : std::string(OPENTS_VERSION));
			float const vw = canvas.Text(x + width + 16.0f, y + 2.0f, ver_tag.c_str(), SHELL_FONT_MONO, 20.0f, hover ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.08f);
			hit_w += 16.0f + vw;
		}
		Hits.push_back({x - 12.0f, y - 14.0f, hit_w + 24.0f, 52.0f, -1, link.Action});
		x += hit_w + 48.0f;
	}
	{
		bool const badge_hover = MouseOnAction && MouseAction == ACT_UPDATE_BADGE;
		float hx = 0.0f, hy = 0.0f, hw = 0.0f, hh = 0.0f;
		float const max_w = std::max(0.0f, (VIEW_X - 40.0f) - x);
		if (Shell_Update_Draw_Badge(canvas, x, y - 12.0f, 46.0f, max_w, false, nullptr, badge_hover, &hx, &hy, &hw, &hh) > 0.0f) {
			Hits.push_back({hx, hy, hw, hh, -1, ACT_UPDATE_BADGE});
		}
	}
}


void ShellMenuClass::Render_Tooltip(ShellCanvasClass & canvas)
{
	if (Page == PAGE_CAMPAIGN) {
		return;
	}
	if (!TooltipShown || Focus < 0 || Focus >= (int)Items.size() || !Items[Focus].Enabled) {
		return;
	}

	if (Focus >= (int)RowTops.size()) {
		return;
	}

	bool const last = Focus == (int)Items.size() - 1;
	int const count = (int)Items.size();
	float const row_h = (Page == PAGE_MAIN && count > 9)
		? std::floor((1448.0f - (count - 1) * NAV_GAP - 112.0f - 54.0f) / (float)(count - 1))
		: NAV_ROW_H;
	char key[2] = {Items[Focus].Key, '\0'};
	float label = canvas.Measure("HOTKEY", SHELL_FONT_MONO, 22.0f, 0.12f);
	float width = Tooltip_Width(canvas);
	float top = RowTops[Focus] + ((last ? 112.0f : row_h) - 64.0f) / 2.0f;

	// On a side's entry the tip sits in the room kept for it left of the logo, so it covers
	// neither the logo nor the title; elsewhere it hangs off the entry's right end.
	float x = NAV_X + NAV_W - 120.0f;
	if (Items[Focus].Faction >= 0) {
		x = NAV_X + NAV_W - 40.0f - NAV_LOGO - 24.0f - width;
	}

	canvas.Fill(x, top, width, 64.0f, SHELL_PANEL2);
	canvas.Frame(x, top, width, 64.0f, 2.0f, SHELL_WHITE);
	canvas.Text(x + 18.0f, top + 20.0f, "HOTKEY", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
	canvas.Frame(x + 18.0f + label + 16.0f, top + 10.0f, 52.0f, 44.0f, 2.0f, SHELL_WHITE);
	canvas.Text(x + 18.0f + label + 16.0f + 26.0f, top + 18.0f, key, SHELL_FONT_MONO, 24.0f, SHELL_WHITE, SHELL_ALIGN_CENTER);
}


float ShellMenuClass::Tooltip_Width(ShellCanvasClass & canvas)
{
	return(18.0f + canvas.Measure("HOTKEY", SHELL_FONT_MONO, 22.0f, 0.12f) + 16.0f + 52.0f + 18.0f);
}


std::vector<ShellTileType> ShellMenuClass::Strip_Tiles(ShellPreviewType preview, std::string & code, std::string & title, unsigned & bar) const
{
	std::vector<ShellTileType> tiles;
	char buffer[64];

	switch (preview) {
		case PREVIEW_SKIRMISH:
		{
			code = "SKR 03";
			title = "LAST SKIRMISH";
			bar = SHELL_BLUE;
			if (Game.IsValid) {
				bool gdi = true;
				for (int index = 0; index < Game.PlayerCount; index++) {
					if (Game.Players[index].IsLocal) gdi = Game.Players[index].IsGDI;
				}
				tiles.push_back({"RESULT", Game.Won ? "VICTORY" : "DEFEAT", gdi ? SHELL_AMBER : SHELL_RED, SHELL_BLACK});
				Format_Duration(Game.Seconds, buffer, sizeof(buffer));
				tiles.push_back({"DURATION", buffer, SHELL_PANEL2, SHELL_WHITE});
			} else {
				tiles.push_back({"RESULT", "NO RECORD", SHELL_PANEL2, SHELL_MUTED});
				tiles.push_back({"DURATION", EN_DASH, SHELL_PANEL2, SHELL_MUTED});
			}
			snprintf(buffer, sizeof(buffer), "%d " EN_DASH " %d", Game.Wins, Game.Losses);
			tiles.push_back({"RECORD W " EN_DASH " L", buffer, SHELL_PANEL2, SHELL_WHITE});
			if (Game.Streak != 0) {
				snprintf(buffer, sizeof(buffer), "%c%d", Game.Streak > 0 ? 'W' : 'L', std::abs(Game.Streak));
			} else {
				strcpy(buffer, EN_DASH);
			}
			tiles.push_back({"STREAK", buffer, Game.Streak > 0 ? SHELL_GREEN : SHELL_PANEL2, Game.Streak > 0 ? SHELL_BLACK : SHELL_WHITE});
			break;
		}

		case PREVIEW_CAMPAIGN_TS:
		case PREVIEW_CAMPAIGN_FS:
		{
			code = "CAM 02";
			title = preview == PREVIEW_CAMPAIGN_FS ? "FIRESTORM CAMPAIGN" : "TIBERIAN SUN CAMPAIGN";
			bar = SHELL_AMBER;

			// With one campaign in focus the strip is its mission record: missions won out of
			// all, then the medals held, named as well as coloured.
			if (Page == PAGE_CAMPAIGN && Focus >= 0 && Focus < (int)Items.size() && Items[Focus].Action == ACT_CAMPAIGN && Tallies.count(Items[Focus].Campaign) != 0) {
				ShellCampaignTallyType const & tally = Tallies.at(Items[Focus].Campaign);
				title = std::string(preview == PREVIEW_CAMPAIGN_FS ? "FIRESTORM " : "TIBERIAN SUN ") + (Items[Focus].Faction == 1 ? "NOD" : "GDI") + " " DOT " MISSION RECORD";
				bar = Items[Focus].Faction == 1 ? SHELL_RED : SHELL_AMBER;
				snprintf(buffer, sizeof(buffer), "%d / %d", tally.Done, tally.Total);
				tiles.push_back({"MISSIONS WON", buffer, tally.Done > 0 ? SHELL_WHITE : SHELL_PANEL2, tally.Done > 0 ? SHELL_BLACK : SHELL_MUTED});
				for (int rank = SHELL_RANK_BRONZE; rank <= SHELL_RANK_GOLD; rank++) {
					snprintf(buffer, sizeof(buffer), "%d", tally.Medals[rank]);
					bool const held = tally.Medals[rank] > 0;
					tiles.push_back({Shell_Rank_Difficulty(rank), buffer, held ? Shell_Rank_Color(rank) : SHELL_PANEL2, held ? SHELL_BLACK : SHELL_MUTED});
				}
				break;
			}

			// The cutscene archive's count is known once it has read the mission files this session.
			if (Page == PAGE_CAMPAIGN && Focus >= 0 && Focus < (int)Items.size() && Items[Focus].Action == ACT_CUTSCENES) {
				title = "CAMPAIGN CUTSCENES";
				if (CutscenesKnown) {
					snprintf(buffer, sizeof(buffer), "%d / %d", CutscenesOpen, CutscenesTotal);
				} else {
					strcpy(buffer, EN_DASH);
				}
				bool const open = CutscenesKnown && CutscenesOpen > 0;
				tiles.push_back({"OPEN", buffer, open ? SHELL_WHITE : SHELL_PANEL2, open ? SHELL_BLACK : SHELL_WHITE});
				break;
			}

			// On the campaign page the saves counted are the campaign's own.
			bool const own = Page == PAGE_CAMPAIGN;
			snprintf(buffer, sizeof(buffer), "%d", own ? CampaignSaves : (int)Saves.size());
			tiles.push_back({"SAVES", buffer, SHELL_PANEL2, SHELL_WHITE});
			if (own ? CampaignSaves > 0 : !Saves.empty()) {
				Format_Date(own ? CampaignNewest : Saves.front().Time, buffer, sizeof(buffer));
				buffer[10] = '\0';
			} else {
				strcpy(buffer, EN_DASH);
			}
			tiles.push_back({"LATEST SAVE", buffer, SHELL_PANEL2, SHELL_WHITE});
			break;
		}

		case PREVIEW_NETWORK:
		{
			code = "NET 04";
			title = "MULTIPLAYER";
			bar = SHELL_GREEN;
			std::string handle = CnCNet_Profile_Nick();
			Upper(handle);
			tiles.push_back({"PROFILE", handle, SHELL_WHITE, SHELL_BLACK});
			tiles.push_back({"CNCNET", Network_Summary(Network), SHELL_PANEL2, SHELL_WHITE});
			tiles.push_back({"EPIC RELAYS", "AUTOMATIC", SHELL_PANEL2, HoloRelays::EPIC_INK});
			break;
		}

		case PREVIEW_ARCHIVE:
		{
			code = "ARC 05";
			title = "SAVES";
			bar = SHELL_WHITE;
			snprintf(buffer, sizeof(buffer), "%d", (int)Saves.size());
			tiles.push_back({"FILES", buffer, SHELL_WHITE, SHELL_BLACK});
			if (!Saves.empty()) {
				Format_Date(Saves.front().Time, buffer, sizeof(buffer));
				tiles.push_back({"NEWEST", buffer, SHELL_PANEL2, SHELL_WHITE});
				std::string name = Saves.front().Name;
				size_t dot = name.rfind('.');
				if (dot != std::string::npos) name.resize(dot);
				Upper(name);
				if (name.size() > 14) name.resize(14);
				tiles.push_back({"LATEST FILE", name, SHELL_PANEL2, SHELL_WHITE});
			} else {
				tiles.push_back({"NEWEST", EN_DASH, SHELL_PANEL2, SHELL_MUTED});
				tiles.push_back({"LATEST FILE", EN_DASH, SHELL_PANEL2, SHELL_MUTED});
			}
			tiles.push_back({"AUTOSAVE", Options.AutoSaveInterval > 0 ? "ON" : "OFF", Options.AutoSaveInterval > 0 ? SHELL_GREEN : SHELL_PANEL2, Options.AutoSaveInterval > 0 ? SHELL_BLACK : SHELL_WHITE});
			break;
		}

		case PREVIEW_STATS:
		{
			code = "STA 06";
			title = "STATISTICS";
			bar = SHELL_GREEN;
			PlayStatsTotalsType const & all = Record.Totals[STATS_ALL];
			snprintf(buffer, sizeof(buffer), "%d", all.Played);
			tiles.push_back({"GAMES", buffer, all.Played > 0 ? SHELL_WHITE : SHELL_PANEL2, all.Played > 0 ? SHELL_BLACK : SHELL_MUTED});
			if (all.Win_Rate() >= 0) {
				snprintf(buffer, sizeof(buffer), "%d%%", all.Win_Rate());
			} else {
				strcpy(buffer, EN_DASH);
			}
			tiles.push_back({"WIN RATE", buffer, SHELL_PANEL2, SHELL_WHITE});
			if (all.Played > 0) {
				snprintf(buffer, sizeof(buffer), "%dH %02dM", all.Seconds / 3600, all.Seconds / 60 % 60);
			} else {
				strcpy(buffer, EN_DASH);
			}
			tiles.push_back({"TIME PLAYED", buffer, SHELL_PANEL2, SHELL_WHITE});
			if (all.Streak != 0) {
				snprintf(buffer, sizeof(buffer), "%c%d", all.Streak > 0 ? 'W' : 'L', std::abs(all.Streak));
			} else {
				strcpy(buffer, EN_DASH);
			}
			tiles.push_back({"STREAK", buffer, all.Streak > 0 ? SHELL_GREEN : SHELL_PANEL2, all.Streak > 0 ? SHELL_BLACK : SHELL_WHITE});
			break;
		}

		case PREVIEW_OPTIONS:
		{
			code = "OPT 08";
			title = "OPTIONS";
			bar = SHELL_AMBER;
			snprintf(buffer, sizeof(buffer), "%d" TIMES "%d", ScreenWidth, ScreenHeight);
			tiles.push_back({"OUTPUT", buffer, SHELL_WHITE, SHELL_BLACK});
			std::string renderer = Backend_Renderer_Name() != nullptr ? Backend_Renderer_Name() : "AUTO";
			Upper(renderer);
			if (renderer.size() > 12) renderer.resize(12);
			tiles.push_back({"RENDERER", renderer, SHELL_PANEL2, SHELL_WHITE});
			tiles.push_back({"VSYNC", Options.VSync ? "ON" : "OFF", SHELL_PANEL2, SHELL_WHITE});
			if (Options.RenderFPS > 0) {
				snprintf(buffer, sizeof(buffer), "%d", Options.RenderFPS);
			} else {
				strcpy(buffer, "UNLIMITED");
			}
			tiles.push_back({"FRAME CAP", buffer, SHELL_PANEL2, SHELL_WHITE});
			break;
		}

		case PREVIEW_WDT:
		{
			code = "WDT 02";
			title = "WORLD DOMINATION TOUR";
			bar = TourValid && TourSide == 3 ? SHELL_RED : SHELL_AMBER;
			if (TourValid) {
				bool const nod = (TourSide == 3);
				tiles.push_back({"SIDE", TourSide >= 2 ? (nod ? "NOD" : "GDI") : "NOT CHOSEN", TourSide >= 2 ? (nod ? SHELL_RED : SHELL_AMBER) : SHELL_PANEL2, TourSide >= 2 ? SHELL_BLACK : SHELL_MUTED});
				tiles.push_back({"TERRITORIES", std::to_string(WDT_TOUR_SLOTS), SHELL_PANEL2, SHELL_WHITE});
				snprintf(buffer, sizeof(buffer), "%d " EN_DASH " %d", TourGDI, TourNod);
				tiles.push_back({"HELD GDI " EN_DASH " NOD", buffer, SHELL_PANEL2, SHELL_WHITE});
				snprintf(buffer, sizeof(buffer), "%d", TourFront);
				tiles.push_back({"CONTESTED", buffer, TourFront > 0 ? SHELL_WHITE : SHELL_PANEL2, TourFront > 0 ? SHELL_BLACK : SHELL_MUTED});
			} else {
				tiles.push_back({"SIDE", "GDI " DOT " NOD", SHELL_AMBER, SHELL_BLACK});
				tiles.push_back({"THEATRES", std::to_string(WDT_TOUR_CONTINENTS), SHELL_PANEL2, SHELL_WHITE});
				tiles.push_back({"TERRITORIES", std::to_string(WDT_TOUR_SLOTS), SHELL_PANEL2, SHELL_WHITE});
				tiles.push_back({"TOUR", FirestormInstalled ? "NOT STARTED" : "NO FIRESTORM", SHELL_PANEL2, SHELL_MUTED});
			}
			break;
		}

		case PREVIEW_ACHIEVEMENTS:
		{
			code = "ACH 07";
			title = "ACHIEVEMENTS";
			bar = SHELL_GREEN;
			int const total = Achievements_Count();
			int const unlocked = Achievements_Unlocked_Count();
			snprintf(buffer, sizeof(buffer), "%d / %d", unlocked, total);
			tiles.push_back({"UNLOCKED", buffer, unlocked > 0 ? SHELL_WHITE : SHELL_PANEL2, unlocked > 0 ? SHELL_BLACK : SHELL_MUTED});
			snprintf(buffer, sizeof(buffer), "%d%%", total > 0 ? (unlocked * 100 + total / 2) / total : 0);
			tiles.push_back({"COMPLETE", buffer, SHELL_PANEL2, SHELL_WHITE});
			int gold = 0;
			int golds = Achievements_Tier_Count(ACH_TIER_GOLD, &gold);
			snprintf(buffer, sizeof(buffer), "%d / %d", gold, golds);
			tiles.push_back({"GOLD", buffer, gold > 0 ? Shell_Rank_Color(SHELL_RANK_GOLD) : SHELL_PANEL2, gold > 0 ? SHELL_BLACK : SHELL_MUTED});
			std::string latest;
			for (int index = 0; index < total; index++) {
				AchievementProgressType const progress = Achievements_Progress(index);
				if (progress.Unlocked && progress.Date.size() >= 10 && progress.Date > latest) latest = progress.Date;
			}
			tiles.push_back({"LAST EARNED", latest.empty() ? std::string(EN_DASH) : Shell_Short_Date(latest), SHELL_PANEL2, latest.empty() ? SHELL_MUTED : SHELL_WHITE});
			break;
		}

		case PREVIEW_QUIT:
		default:
			code = "END 09";
			title = "QUIT";
			bar = SHELL_RED;
			break;
	}

	return(tiles);
}


void ShellMenuClass::Render_Strip(ShellCanvasClass & canvas)
{
	std::string code;
	std::string title;
	unsigned bar = SHELL_WHITE;
	std::vector<ShellTileType> tiles = Strip_Tiles(Current_Preview(), code, title, bar);

	canvas.Fill(VIEW_X, STRIP_Y, VIEW_W, STRIP_H, SHELL_PANEL);
	canvas.Frame(VIEW_X, STRIP_Y, VIEW_W, STRIP_H, 2.0f, SHELL_RULE);

	canvas.Fill(VIEW_X, STRIP_Y, 12.0f, 72.0f, bar);
	canvas.Text(VIEW_X + 40.0f, STRIP_Y + 15.0f, title.c_str(), SHELL_FONT_DISPLAY, 26.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.08f);
	canvas.Fill(VIEW_X, STRIP_Y + 72.0f, VIEW_W, 2.0f, SHELL_RULE);

	float gap = 24.0f;
	float tilewidth = (VIEW_W - 64.0f - gap * 3) / 4.0f;
	float x = VIEW_X + 32.0f;
	float y = STRIP_Y + 72.0f + 32.0f;
	float height = STRIP_H - 72.0f - 64.0f;
	for (ShellTileType const & tile : tiles) {
		canvas.Fill(x, y, tilewidth, height, tile.Background);
		if (tile.Background == SHELL_PANEL2) {
			canvas.Frame(x, y, tilewidth, height, 2.0f, SHELL_RULE);
		}
		canvas.Text(x + 28.0f, y + 26.0f, tile.Key.c_str(), SHELL_FONT_MONO, 22.0f, tile.Ink, SHELL_ALIGN_LEFT, 0.14f);
		float size = 46.0f;
		while (size > 22.0f && canvas.Measure(tile.Value.c_str(), SHELL_FONT_DISPLAY, size) > tilewidth - 56.0f) {
			size -= 2.0f;
		}
		canvas.Text(x + 28.0f, y + height - 28.0f - size * 1.15f, tile.Value.c_str(), SHELL_FONT_DISPLAY, size, tile.Ink);
		x += tilewidth + gap;
	}
}


//---------------------------------------------------------------------------------------
// Viewport
//---------------------------------------------------------------------------------------

void ShellMenuClass::View_Chrome(ShellCanvasClass & canvas, char const * title, char const * right1, char const * right2)
{
	float left = VIEW_X;
	float top = VIEW_Y;
	float right = VIEW_X + VIEW_W;
	float bottom = VIEW_Y + VIEW_H;

	float marks[] = {
		left + 60.0f, top + 40.0f, left + 40.0f, top + 40.0f, left + 40.0f, top + 60.0f,
		right - 60.0f, top + 40.0f, right - 40.0f, top + 40.0f, right - 40.0f, top + 60.0f,
		left + 60.0f, bottom - 40.0f, left + 40.0f, bottom - 40.0f, left + 40.0f, bottom - 60.0f,
		right - 60.0f, bottom - 40.0f, right - 40.0f, bottom - 40.0f, right - 40.0f, bottom - 60.0f,
	};
	for (int index = 0; index < 4; index++) {
		canvas.Polyline(&marks[index * 6], 3, 3.0f, SHELL_WHITE);
	}

	canvas.Fill(left + 72.0f, top + 68.0f, 18.0f, 18.0f, SHELL_RED);
	canvas.Text(left + 110.0f, top + 64.0f, title, SHELL_FONT_MONO, 24.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.16f);
	if (right1 != nullptr) canvas.Text(right - 72.0f, top + 64.0f, right1, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
	if (right2 != nullptr) canvas.Text(right - 72.0f, top + 100.0f, right2, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
}


void ShellMenuClass::Render_View(void)
{
	Render_View(Current_Preview());
}


void ShellMenuClass::Render_View(ShellPreviewType preview)
{
	DWORD now = Feed_Now();

	if (preview != LastPreview) {
		LastPreview = preview;
		PreviewStart = now;
		if (preview != PREVIEW_CAMPAIGN_TS && preview != PREVIEW_CAMPAIGN_FS && preview != PREVIEW_OPTIONS) {
			Movie_Stop();
		}
		Video_Stop();
	}

	float t = (now - PreviewStart) / 1000.0f;

	if (preview == PREVIEW_CAMPAIGN_TS || preview == PREVIEW_CAMPAIGN_FS) {
		Draw_Campaign_Frame(ViewCanvas, t);
		return;
	}

	// The skirmish feed cuts between stretches of the upscaled cutscenes, where they are installed.
	if (preview == PREVIEW_SKIRMISH && Draw_Upscaled_Feed(ViewCanvas, t, "SKIRMISH " DOT " COMBAT FEED")) {
		return;
	}

	// The tour page cuts between its two starlight movies the same way.
	if (preview == PREVIEW_WDT && Draw_Upscaled_Feed(ViewCanvas, t, "WORLD DOMINATION TOUR", true)) {
		Draw_Tour_Frame(ViewCanvas, t, true);
		return;
	}

	if (preview == PREVIEW_WDT && (CCFileClass("GDI_FLAG.VQA").Is_Available() || CCFileClass("GENWIN01.VQA").Is_Available())) {
		static char const * const _tour[] = {"GDI_FLAG.VQA", "GENWIN01.VQA"};
		static char const * const _nologo[] = {nullptr, nullptr};
		Draw_Movie_Feed(ViewCanvas, t, _tour, _nologo, 2, "WORLD DOMINATION TOUR", true);
		Draw_Tour_Frame(ViewCanvas, t, true);
		return;
	}

	if (preview == PREVIEW_SKIRMISH && (CCFileClass("MECHATAK.VQA").Is_Available() || CCFileClass("KILLMECH.VQA").Is_Available())) {
		static char const * const _skirmish_vqa[] = {"MECHATAK.VQA", "KILLMECH.VQA"};
		static char const * const _nologo[] = {nullptr, nullptr};
		Draw_Movie_Feed(ViewCanvas, t, _skirmish_vqa, _nologo, 2, "SKIRMISH " DOT " COMBAT FEED", true);
		return;
	}

	if (preview == PREVIEW_OPTIONS) {
		static char const * const _eva[] = {"EVA.VQA"};
		static char const * const _nologo[] = {nullptr};
		Draw_Movie_Feed(ViewCanvas, t, _eva, _nologo, 1, "EVA " DOT " SYSTEM CONFIGURATION");
		return;
	}

	// A holotable window with no movie to play shows the drawn preview, as the grown window did before the
	// windows went live (b485bfd1); it is drawn only while the window can be seen.
	if (HoloNative) {
		HoloPicture.Canvas = true;
		if (!HoloWindowSeen) return;
	}

	if (BaseCacheFor != (int)preview) {
		Build_Preview_Base(preview);
	}
	memcpy(ViewCanvas.Get_Pixels(), BaseCache.data(), BaseCache.size() * sizeof(uint32_t));

	switch (preview) {
		case PREVIEW_SKIRMISH: Draw_Skirmish_Frame(ViewCanvas, t); break;
		case PREVIEW_NETWORK:
			Draw_Network_Frame(ViewCanvas, t);
			Feed_Transmission_Overlay(ViewCanvas, t, "CH 04  " DOT "  UPLINK MONITOR");
			break;
		case PREVIEW_WDT: Draw_Tour_Frame(ViewCanvas, t); break;
		case PREVIEW_ARCHIVE:
			Draw_Archive_Frame(ViewCanvas, t);
			Feed_Transmission_Overlay(ViewCanvas, t, "CH 05  " DOT "  ARCHIVE FEED");
			break;
		case PREVIEW_STATS:
			Draw_Stats_Frame(ViewCanvas, t);
			Feed_Transmission_Overlay(ViewCanvas, t, "CH 06  " DOT "  TELEMETRY FEED");
			break;
		case PREVIEW_ACHIEVEMENTS:
			Draw_Achievements_Frame(ViewCanvas, t);
			Feed_Transmission_Overlay(ViewCanvas, t, "CH 07  " DOT "  SERVICE FEED");
			break;
		case PREVIEW_OPTIONS: Draw_Options_Frame(ViewCanvas, t); break;
		default: Draw_Quit_Frame(ViewCanvas, t); break;
	}
}


void ShellMenuClass::Shoot_Views(char const * folder)
{
	if (folder == nullptr || folder[0] == '\0') {
		return;
	}
	auto render_and_write = [&](char const * file_name, ShellPreviewType preview, float t, int width = 1920, int height = 1080) {
		ShellCanvasClass canvas;
		if (!canvas.Resize(width, height)) {
			return;
		}
		float const scale = std::min(width / (float)SHELL_DESIGN_WIDTH, height / (float)SHELL_DESIGN_HEIGHT);
		float const off_x = (width - SHELL_DESIGN_WIDTH * scale) / 2.0f;
		float const off_y = (height - SHELL_DESIGN_HEIGHT * scale) / 2.0f;
		canvas.Set_Transform(scale, off_x, off_y);
		canvas.Clear(SHELL_BLACK);

		Render_Header(canvas);
		Render_Nav(canvas);
		Render_Footer(canvas);
		canvas.Fill(VIEW_X, VIEW_Y, VIEW_W, VIEW_H, SHELL_PANEL);
		Render_Strip(canvas);

		canvas.Set_Clip(VIEW_X + 2.0f, VIEW_Y + 2.0f, VIEW_W - 4.0f, VIEW_H - 4.0f);
		if (preview == PREVIEW_NETWORK) {
			Draw_Network_Base(canvas);
			View_Chrome(canvas, "GLOBAL NETWORK", "LAN " DOT " CNCNET " DOT " EPIC", nullptr);
			Draw_Network_Frame(canvas, t);
		} else if (preview == PREVIEW_ARCHIVE) {
			Draw_Archive_Base(canvas);
			Draw_Archive_Frame(canvas, t);
		} else if (preview == PREVIEW_WDT) {
			// The map tile as drawn without the tour movies: a reticle on each theatre.
			Draw_World(canvas);
			View_Chrome(canvas, "WORLD DOMINATION TOUR", Tour_Theatres_Line().c_str(), Tour_Slice_Line().c_str());
			Draw_Tour_Frame(canvas, t, false);
		}
		canvas.Clear_Clip();
		canvas.Frame(VIEW_X, VIEW_Y, VIEW_W, VIEW_H, 2.0f, SHELL_RULE);
		canvas.Sync();

		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/%s", folder, file_name);
		FILE * file = fopen(path, "wb");
		if (file == nullptr) {
			return;
		}
		uint32_t const image = (uint32_t)width * (uint32_t)height * 4u;
		uint8_t header[54] = {'B', 'M'};
		auto put32 = [&header](int at, uint32_t value) {
			for (int byte = 0; byte < 4; byte++) header[at + byte] = (uint8_t)(value >> (8 * byte));
		};
		put32(2, 54u + image);
		put32(10, 54u);
		put32(14, 40u);
		put32(18, (uint32_t)width);
		put32(22, (uint32_t)-height);
		header[26] = 1;
		header[28] = 32;
		put32(34, image);
		fwrite(header, 1, sizeof(header), file);
		fwrite(canvas.Get_Pixels(), 4, (size_t)width * height, file);
		fclose(file);
		DebugString("[SHELLSHOT] %s %dx%d\n", path, width, height);
	};

	ShellPageType const saved_page = Page;
	int const saved_focus = Focus;

	Page = PAGE_MULTIPLAYER;
	Build_Items();
	for (int i = 0; i < (int)Items.size(); i++) {
		if (Items[i].Preview == PREVIEW_NETWORK) {
			Focus = i;
			break;
		}
	}
	render_and_write("menu_network_1920x1080.bmp", PREVIEW_NETWORK, 4.5f);

	Page = PAGE_MAIN;
	Build_Items();
	for (int i = 0; i < (int)Items.size(); i++) {
		if (Items[i].Action == ACT_LOAD || Items[i].Preview == PREVIEW_ARCHIVE) {
			Focus = i;
			break;
		}
	}
	render_and_write("menu_archive_1920x1080.bmp", PREVIEW_ARCHIVE, 3.8f);

	Page = PAGE_CAMPAIGN;
	Build_Items();
	Focus = (int)Items.size() - 2;
	render_and_write("menu_campaign_1920x1080.bmp", PREVIEW_CAMPAIGN_TS, 0.0f);

	Page = PAGE_MAIN;
	Build_Items();
	for (int i = 0; i < (int)Items.size(); i++) {
		if (Items[i].Preview == PREVIEW_WDT) {
			Focus = i;
			break;
		}
	}
	render_and_write("menu_wdt_3840x2160.bmp", PREVIEW_WDT, 2.0f, 3840, 2160);
	render_and_write("menu_wdt_1920x1080.bmp", PREVIEW_WDT, 2.0f, 1920, 1080);

	Page = saved_page;
	Build_Items();
	Focus = std::clamp(saved_focus, 0, std::max(0, (int)Items.size() - 1));
	BaseCacheFor = -1;
}


void ShellMenuClass::Build_Preview_Base(ShellPreviewType preview)
{
	ShellCanvasClass & canvas = ViewCanvas;
	canvas.Clear(SHELL_PANEL);

	switch (preview) {
		case PREVIEW_SKIRMISH:
			Draw_Skirmish_Base(canvas);
			break;

		case PREVIEW_NETWORK:
		{
			Draw_Network_Base(canvas);
			View_Chrome(canvas, "GLOBAL NETWORK", "LAN " DOT " CNCNET " DOT " EPIC", nullptr);
			break;
		}

		case PREVIEW_WDT:
			Draw_World(canvas);
			View_Chrome(canvas, "WORLD DOMINATION TOUR", Tour_Theatres_Line().c_str(), Tour_Slice_Line().c_str());
			break;

		case PREVIEW_ARCHIVE:
			Draw_Archive_Base(canvas);
			break;

		case PREVIEW_STATS:
			Draw_Stats_Base(canvas);
			break;

		case PREVIEW_ACHIEVEMENTS:
			Draw_Achievements_Base(canvas);
			break;

		case PREVIEW_OPTIONS:
			Draw_Options_Base(canvas);
			break;

		default:
			View_Chrome(canvas, "SESSION", nullptr, nullptr);
			break;
	}

	BaseCache.assign(canvas.Get_Pixels(), canvas.Get_Pixels() + (size_t)canvas.Get_Width() * canvas.Get_Height());
	BaseCacheFor = (int)preview;
}


void ShellMenuClass::Draw_Iso_Box(ShellCanvasClass & canvas, IsoType const & iso, float gx, float gy, float w, float d, float h, unsigned top, unsigned left, unsigned right)
{
	float p[8][2];
	iso.At(gx, gy, 0.0f, p[0]);
	iso.At(gx + w, gy, 0.0f, p[1]);
	iso.At(gx + w, gy + d, 0.0f, p[2]);
	iso.At(gx, gy + d, 0.0f, p[3]);
	iso.At(gx, gy, h, p[4]);
	iso.At(gx + w, gy, h, p[5]);
	iso.At(gx + w, gy + d, h, p[6]);
	iso.At(gx, gy + d, h, p[7]);

	float leftface[] = {p[3][0], p[3][1], p[2][0], p[2][1], p[6][0], p[6][1], p[7][0], p[7][1]};
	float rightface[] = {p[1][0], p[1][1], p[2][0], p[2][1], p[6][0], p[6][1], p[5][0], p[5][1]};
	float topface[] = {p[4][0], p[4][1], p[5][0], p[5][1], p[6][0], p[6][1], p[7][0], p[7][1]};

	canvas.Polygon(leftface, 4, left);
	canvas.Polygon(rightface, 4, right);
	canvas.Polygon(topface, 4, top);
	canvas.Polyline(topface, 4, 2.0f, SHELL_BLACK, 160, true);
}


void ShellMenuClass::Draw_Iso_Field(ShellCanvasClass & canvas, float)
{
	IsoType iso = {VIEW_X + VIEW_W / 2.0f, VIEW_Y + 260.0f, 80.0f};
	for (int line = -8; line <= 8; line++) {
		float a[2];
		float b[2];
		iso.At((float)line, -8.0f, 0.0f, a);
		iso.At((float)line, 8.0f, 0.0f, b);
		canvas.Line(a[0], a[1], b[0], b[1], 2.0f, 0x1A1F24);
		iso.At(-8.0f, (float)line, 0.0f, a);
		iso.At(8.0f, (float)line, 0.0f, b);
		canvas.Line(a[0], a[1], b[0], b[1], 2.0f, 0x1A1F24);
	}
}


//---------------------------------------------------------------------------------------
// Skirmish: the still and outcome of the last game
//---------------------------------------------------------------------------------------

void ShellMenuClass::Draw_Skirmish_Base(ShellCanvasClass & canvas)
{
	if (!Snapshot.empty()) {
		float aspect = (float)SnapshotWidth / SnapshotHeight;
		float width = VIEW_W;
		float height = width / aspect;
		if (height < VIEW_H) {
			height = VIEW_H;
			width = height * aspect;
		}
		canvas.Draw_Pixels(Snapshot.data(), SnapshotWidth, SnapshotHeight,
			VIEW_X + (VIEW_W - width) / 2.0f, VIEW_Y + (VIEW_H - height) / 2.0f, width, height);
		canvas.Fill(VIEW_X, VIEW_Y, VIEW_W, VIEW_H, SHELL_BLACK, 110);
	} else {
		Draw_Iso_Field(canvas, 0.0f);
		IsoType iso = {VIEW_X + VIEW_W / 2.0f, VIEW_Y + 260.0f, 80.0f};
		Draw_Iso_Box(canvas, iso, -5.0f, -2.0f, 2.0f, 2.0f, 1.0f, 0x2A3036, 0x1C2025, 0x15181C);
		Draw_Iso_Box(canvas, iso, 3.0f, 1.0f, 1.5f, 1.5f, 0.8f, 0x2A3036, 0x1C2025, 0x15181C);
		Draw_Iso_Box(canvas, iso, -1.0f, 4.0f, 1.0f, 1.0f, 0.6f, 0x2A3036, 0x1C2025, 0x15181C);
		for (int index = 0; index < 5; index++) {
			float c[2];
			iso.At(0.5f + index * 0.4f, -1.0f + (index % 2) * 0.6f, 0.0f, c);
			float gem[] = {c[0], c[1] - 18.0f, c[0] + 30.0f, c[1], c[0], c[1] + 18.0f, c[0] - 30.0f, c[1]};
			canvas.Polygon(gem, 4, SHELL_TIBERIUM, 80);
			canvas.Polyline(gem, 4, 2.0f, SHELL_TIBERIUM, 160, true);
		}
	}

	char rightline[64] = "";
	if (Game.IsValid && Game.When[0] != '\0') {
		snprintf(rightline, sizeof(rightline), "LOGGED %s", Game.When);
	}
	std::string map = Game.IsValid ? Game.Map : "";
	Upper(map);
	std::string title = Game.IsValid ? "LAST SKIRMISH " DOT " " + map : std::string("LAST SKIRMISH");
	View_Chrome(canvas, title.c_str(), rightline[0] != '\0' ? rightline : nullptr, Game.IsValid ? (Game.Firestorm ? "RULES FIRESTORM" : "RULES TIBERIAN SUN") : nullptr);

	if (!Game.IsValid) {
		canvas.Text(VIEW_X + VIEW_W / 2.0f, VIEW_Y + VIEW_H - 220.0f, "NO SKIRMISH YET", SHELL_FONT_DISPLAY, 40.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.1f);
		return;
	}

	// Result block, in the local player's faction colour.
	bool gdi = true;
	for (int index = 0; index < Game.PlayerCount; index++) {
		if (Game.Players[index].IsLocal) gdi = Game.Players[index].IsGDI;
	}
	unsigned faction = gdi ? SHELL_AMBER : SHELL_RED;
	float bx = VIEW_X + 72.0f;
	float by = VIEW_Y + VIEW_H - 72.0f - 220.0f;
	canvas.Fill(bx, by, 760.0f, 220.0f, faction);
	canvas.Text(bx + 32.0f, by + 26.0f, gdi ? "RES 01 " DOT " GDI" : "RES 01 " DOT " NOD", SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.16f);
	canvas.Text(bx + 32.0f, by + 90.0f, Game.Won ? "VICTORY" : "DEFEAT", SHELL_FONT_DISPLAY, 80.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.12f);

	// Player table. More than eight players take shorter rows.
	float const rowh = Game.PlayerCount > 8 ? std::max(52.0f, 76.0f * 8.0f / Game.PlayerCount) : 76.0f;
	float const k = rowh / 76.0f;
	float tx = VIEW_X + VIEW_W - 72.0f - 1100.0f;
	float ty = VIEW_Y + VIEW_H - 72.0f - (72.0f + Game.PlayerCount * rowh);
	canvas.Fill(tx, ty, 1100.0f, 72.0f + Game.PlayerCount * rowh, SHELL_BLACK, 210);
	canvas.Frame(tx, ty, 1100.0f, 72.0f + Game.PlayerCount * rowh, 2.0f, SHELL_RULE);
	float columns[] = {tx + 32.0f, tx + 160.0f, tx + 560.0f, tx + 740.0f, tx + 920.0f};
	char const * headings[] = {"SIDE", "PLAYER", "KILLS", "LOST", "HARVEST"};
	for (int index = 0; index < 5; index++) {
		canvas.Text(columns[index], ty + 24.0f, headings[index], SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	}
	for (int index = 0; index < Game.PlayerCount; index++) {
		LastGamePlayerType const & player = Game.Players[index];
		float rowy = ty + 72.0f + index * rowh;
		canvas.Fill(tx, rowy, 1100.0f, 2.0f, SHELL_RULE);
		canvas.Fill(columns[0], rowy + 18.0f * k, 96.0f, 40.0f * k, player.IsGDI ? SHELL_AMBER : SHELL_RED);
		canvas.Text(columns[0] + 48.0f, rowy + 26.0f * k, player.IsGDI ? "GDI" : "NOD", SHELL_FONT_MONO, 22.0f * std::max(k, 0.8f), SHELL_BLACK, SHELL_ALIGN_CENTER);
		canvas.Fill(columns[1], rowy + 26.0f * k, 24.0f * k, 24.0f * k, player.Color);
		std::string name = player.Name;
		if (name.size() > 16) name.resize(16);
		canvas.Text(columns[1] + 40.0f, rowy + 20.0f * k, name.c_str(), player.IsLocal ? SHELL_FONT_BODY_BOLD : SHELL_FONT_BODY, 30.0f * k, player.Survived ? SHELL_WHITE : SHELL_MUTED);
		char value[32];
		snprintf(value, sizeof(value), "%d", player.Kills);
		canvas.Text(columns[2], rowy + 22.0f * k, value, SHELL_FONT_MONO, 28.0f * k, SHELL_WHITE);
		snprintf(value, sizeof(value), "%d", player.Lost);
		canvas.Text(columns[3], rowy + 22.0f * k, value, SHELL_FONT_MONO, 28.0f * k, SHELL_WHITE);
		snprintf(value, sizeof(value), "%d", player.Harvested);
		canvas.Text(columns[4], rowy + 22.0f * k, value, SHELL_FONT_MONO, 28.0f * k, SHELL_WHITE);
	}
}


void ShellMenuClass::Draw_Skirmish_Frame(ShellCanvasClass & canvas, float t)
{
	// A slow scan line and a drifting reticle keep the archived still reading as a live feed.
	float scan = VIEW_Y + std::fmod(t * 160.0f, VIEW_H);
	canvas.Fill(VIEW_X, scan, VIEW_W, 3.0f, SHELL_WHITE, 40);

	float cx = VIEW_X + VIEW_W * (0.5f + 0.18f * std::sin(t * 0.35f));
	float cy = VIEW_Y + VIEW_H * (0.42f + 0.12f * std::sin(t * 0.23f + 1.0f));
	canvas.Ellipse_Outline(cx, cy, 44.0f, 44.0f, 3.0f, SHELL_WHITE, 200);
	canvas.Line(cx, cy - 84.0f, cx, cy - 56.0f, 3.0f, SHELL_WHITE, 200);
	canvas.Line(cx, cy + 56.0f, cx, cy + 84.0f, 3.0f, SHELL_WHITE, 200);
	canvas.Line(cx - 84.0f, cy, cx - 56.0f, cy, 3.0f, SHELL_WHITE, 200);
	canvas.Line(cx + 56.0f, cy, cx + 84.0f, cy, 3.0f, SHELL_WHITE, 200);

	if (std::fmod(t, 1.2f) < 0.7f) {
		canvas.Ellipse(VIEW_X + VIEW_W - 92.0f, VIEW_Y + 160.0f, 10.0f, 10.0f, SHELL_RED);
	}
	canvas.Text(VIEW_X + VIEW_W - 118.0f, VIEW_Y + 146.0f, "ARCHIVE", SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT, 0.14f);
}


//---------------------------------------------------------------------------------------
// Multiplayer: WDT/DEFCON/EVA global network link map
//---------------------------------------------------------------------------------------

namespace {

IsoType const WORLD_ISO = {VIEW_X + VIEW_W / 2.0f, VIEW_Y + VIEW_H / 2.0f + 40.0f, 76.0f};

void World_Point(float longitude, float latitude, float lift, float * out)
{
	WORLD_ISO.At(longitude / 18.0f, -latitude / 18.0f, lift, out);
}


float const NET_MAP_X = VIEW_X + 72.0f;
float const NET_MAP_Y = VIEW_Y + 148.0f;
float const NET_MAP_W = VIEW_W - 144.0f;
float const NET_MAP_H = VIEW_H - 284.0f;
float const NET_LAT_MIN = -58.0f;
float const NET_LAT_MAX = 82.0f;

void Net_Point(float longitude, float latitude, float * out)
{
	out[0] = NET_MAP_X + (longitude + 180.0f) * (NET_MAP_W / 360.0f);
	out[1] = NET_MAP_Y + (NET_LAT_MAX - latitude) * (NET_MAP_H / (NET_LAT_MAX - NET_LAT_MIN));
}

struct WorldNodeType
{
	char const * Code;
	float Longitude;
	float Latitude;
	float LabelDx;
	float LabelDy;
	ShellAlignType Align;
};

WorldNodeType const WORLD_NODES[] = {
	{"VAN", -123.1f, 49.3f, -14.0f, -10.0f, SHELL_ALIGN_RIGHT},
	{"NYC",  -74.0f, 40.7f,  14.0f,   4.0f, SHELL_ALIGN_LEFT},
	{"SAO",  -46.6f,-23.5f,  14.0f, -10.0f, SHELL_ALIGN_LEFT},
	{"LON",   -0.1f, 51.5f, -14.0f, -10.0f, SHELL_ALIGN_RIGHT},
	{"BER",   13.4f, 52.5f,  14.0f, -12.0f, SHELL_ALIGN_LEFT},
	{"CAI",   31.2f, 30.0f,  14.0f,   4.0f, SHELL_ALIGN_LEFT},
	{"MOS",   37.6f, 55.8f,  14.0f, -14.0f, SHELL_ALIGN_LEFT},
	{"JNB",   28.0f,-26.2f,  14.0f, -10.0f, SHELL_ALIGN_LEFT},
	{"BOM",   72.8f, 19.1f, -14.0f,   2.0f, SHELL_ALIGN_RIGHT},
	{"PEK",  116.4f, 39.9f, -14.0f, -14.0f, SHELL_ALIGN_RIGHT},
	{"TYO",  139.7f, 35.7f,  14.0f, -10.0f, SHELL_ALIGN_LEFT},
	{"SYD",  151.2f,-33.9f,  14.0f, -10.0f, SHELL_ALIGN_LEFT},
};

int const WORLD_LINKS[][2] = {
	{0, 1}, {1, 3}, {1, 2}, {3, 4}, {4, 6}, {3, 5}, {5, 7}, {5, 8}, {8, 9}, {9, 10}, {10, 11}, {6, 9}, {0, 10}, {2, 7},
};

void Net_Slerp(float lat0, float lon0, float lat1, float lon1, float u, float & out_lat, float & out_lon)
{
	float const rad = PI / 180.0f;
	float const clat0 = std::cos(lat0 * rad);
	float const clat1 = std::cos(lat1 * rad);
	float const ax = clat0 * std::cos(lon0 * rad);
	float const ay = clat0 * std::sin(lon0 * rad);
	float const az = std::sin(lat0 * rad);
	float const bx = clat1 * std::cos(lon1 * rad);
	float const by = clat1 * std::sin(lon1 * rad);
	float const bz = std::sin(lat1 * rad);

	float const dot = std::clamp(ax * bx + ay * by + az * bz, -1.0f, 1.0f);
	float const omega = std::acos(dot);
	if (omega < 1e-4f) {
		out_lat = lat0 + (lat1 - lat0) * u;
		out_lon = lon0 + (lon1 - lon0) * u;
		return;
	}
	float const s = std::sin(omega);
	float const wa = std::sin((1.0f - u) * omega) / s;
	float const wb = std::sin(u * omega) / s;
	float const vx = ax * wa + bx * wb;
	float const vy = ay * wa + by * wb;
	float const vz = az * wa + bz * wb;
	float const len = std::sqrt(vx * vx + vy * vy + vz * vz);
	if (len < 1e-6f) {
		out_lat = lat0;
		out_lon = lon0;
		return;
	}
	out_lat = std::asin(std::clamp(vz / len, -1.0f, 1.0f)) / rad;
	out_lon = std::atan2(vy, vx) / rad;
}

void Net_Draw_Arc(ShellCanvasClass & canvas, int from, int to, float max_u, float thickness, unsigned rgb, int alpha, float * out_end = nullptr)
{
	if (max_u <= 0.01f) {
		return;
	}
	WorldNodeType const & a = WORLD_NODES[from];
	WorldNodeType const & b = WORLD_NODES[to];
	int const steps = 32;
	std::vector<float> points;
	float prev_lat = a.Latitude;
	float prev_lon = a.Longitude;
	float end_pt[2] = {0.0f, 0.0f};

	for (int step = 0; step <= steps; step++) {
		float const u = max_u * step / (float)steps;
		float lat = 0.0f;
		float lon = 0.0f;
		Net_Slerp(a.Latitude, a.Longitude, b.Latitude, b.Longitude, u, lat, lon);

		if (step > 0 && std::fabs(lon - prev_lon) > 180.0f) {
			float edge_lon_a = 180.0f;
			float edge_lon_b = -180.0f;
			float unwrap = lon + 360.0f;
			if (lon - prev_lon > 180.0f) {
				edge_lon_a = -180.0f;
				edge_lon_b = 180.0f;
				unwrap = lon - 360.0f;
			}
			float const denom = unwrap - prev_lon;
			float const frac = std::fabs(denom) > 1e-4f ? std::clamp((edge_lon_a - prev_lon) / denom, 0.0f, 1.0f) : 0.5f;
			float const edge_lat = prev_lat + (lat - prev_lat) * frac;
			float edge_pt[2];
			Net_Point(edge_lon_a, edge_lat, edge_pt);
			points.push_back(edge_pt[0]);
			points.push_back(edge_pt[1]);
			if (points.size() >= 4) {
				canvas.Polyline(points.data(), (int)points.size() / 2, thickness, rgb, alpha);
			}
			points.clear();
			Net_Point(edge_lon_b, edge_lat, edge_pt);
			points.push_back(edge_pt[0]);
			points.push_back(edge_pt[1]);
		}

		float pt[2];
		Net_Point(lon, lat, pt);
		points.push_back(pt[0]);
		points.push_back(pt[1]);
		end_pt[0] = pt[0];
		end_pt[1] = pt[1];
		prev_lat = lat;
		prev_lon = lon;
	}
	if (points.size() >= 4) {
		canvas.Polyline(points.data(), (int)points.size() / 2, thickness, rgb, alpha);
	}
	if (out_end != nullptr) {
		out_end[0] = end_pt[0];
		out_end[1] = end_pt[1];
	}
}

struct NetVecItemType
{
	uint32_t First = 0;
	uint32_t Count = 0;
};

struct NetVecLayerType
{
	uint8_t Kind = 1;
	uint8_t Ink = 255;
	std::vector<NetVecItemType> Items;
};

struct NetVecEarthType
{
	bool Loaded = false;
	bool Available = false;
	std::vector<NetVecLayerType> Layers;
	std::vector<float> Points;	// Stored as (lat, lon) pairs from the coarsest LOD of Shell\EARTHVEC.BIN.
};

NetVecEarthType & Get_Net_Vec_Earth(void)
{
	static NetVecEarthType _earth;
	if (_earth.Loaded) {
		return(_earth);
	}
	_earth.Loaded = true;

	wchar_t path[MAX_PATH * 2];
	GetModuleFileNameW(NULL, path, MAX_PATH);
	wchar_t * slash = wcsrchr(path, L'\\');
	if (slash != nullptr) slash[1] = L'\0'; else path[0] = L'\0';
	wcscat_s(path, sizeof(path) / sizeof(path[0]), L"Shell\\EARTHVEC.BIN");
	FILE * file = nullptr;
	_wfopen_s(&file, path, L"rb");
	if (file == nullptr) {
		return(_earth);
	}
	fseek(file, 0, SEEK_END);
	long size = ftell(file);
	fseek(file, 0, SEEK_SET);
	std::vector<uint8_t> bytes((size_t)std::max(0L, size));
	bool const read = size > 16 && fread(bytes.data(), 1, bytes.size(), file) == bytes.size();
	fclose(file);
	if (!read || memcmp(bytes.data(), "EVEC", 4) != 0) {
		return(_earth);
	}

	size_t at = 4;
	auto take = [&](void * out, size_t length) {
		if (at + length > bytes.size()) return(false);
		memcpy(out, bytes.data() + at, length);
		at += length;
		return(true);
	};

	uint32_t version = 0;
	uint32_t lods = 0;
	if (!take(&version, 4) || !take(&lods, 4) || version != 1 || lods == 0 || lods > 16) {
		return(_earth);
	}
	at += (size_t)lods * 4;
	if (at > bytes.size()) {
		return(_earth);
	}

	// Only the coarsest LOD (0.1 deg tolerance) is needed for the full-globe overview, keeping load instant.
	for (uint32_t lod = 0; lod < lods; lod++) {
		uint32_t layers = 0;
		if (!take(&layers, 4) || layers > 64) {
			_earth.Layers.clear();
			_earth.Points.clear();
			return(_earth);
		}
		bool const keep = (lod + 1 == lods);
		if (keep) {
			_earth.Layers.resize(layers);
		}
		for (uint32_t l = 0; l < layers; l++) {
			uint8_t head[4] = {};
			uint32_t items = 0;
			if (!take(head, 4) || !take(&items, 4)) {
				_earth.Layers.clear();
				_earth.Points.clear();
				return(_earth);
			}
			if (keep) {
				_earth.Layers[l].Kind = head[0];
				_earth.Layers[l].Ink = head[1];
				_earth.Layers[l].Items.resize(items);
			}
			for (uint32_t i = 0; i < items; i++) {
				uint32_t count = 0;
				float box[4] = {};
				if (!take(&count, 4) || !take(box, 16)) {
					_earth.Layers.clear();
					_earth.Points.clear();
					return(_earth);
				}
				size_t const byte_len = (size_t)count * 8;
				if (at + byte_len > bytes.size()) {
					_earth.Layers.clear();
					_earth.Points.clear();
					return(_earth);
				}
				if (keep) {
					NetVecItemType & item = _earth.Layers[l].Items[i];
					item.Count = count;
					item.First = (uint32_t)(_earth.Points.size() / 2);
					size_t const base = _earth.Points.size();
					_earth.Points.resize(base + (size_t)count * 2);
					memcpy(_earth.Points.data() + base, bytes.data() + at, byte_len);
				}
				at += byte_len;
			}
		}
	}

	_earth.Points.shrink_to_fit();
	_earth.Available = !_earth.Layers.empty();
	return(_earth);
}

struct NetEdgeType
{
	float X0, Y0, X1, Y1;
};

struct NetSegType
{
	float X0, Y0, X1, Y1;
	float YMin, YMax;
	uint8_t Ink;
};

void Net_Fill_Rows(std::vector<NetEdgeType> const & edges, int width, int height, uint8_t * coverage)
{
	std::fill(coverage, coverage + (size_t)width * height, 0);
	std::vector<NetEdgeType const *> local;
	local.reserve(edges.size());
	for (NetEdgeType const & edge : edges) {
		if (edge.Y1 > 0.0f && edge.Y0 < (float)height) {
			local.push_back(&edge);
		}
	}
	std::sort(local.begin(), local.end(), [](NetEdgeType const * a, NetEdgeType const * b) {return(a->Y0 < b->Y0);});

	std::vector<int> run((size_t)width + 2);
	std::vector<int> part((size_t)width + 2);
	std::vector<NetEdgeType const *> active;
	std::vector<float> cross;
	size_t next = 0;

	for (int row = 0; row < height; row++) {
		std::fill(run.begin(), run.end(), 0);
		std::fill(part.begin(), part.end(), 0);
		for (int sub = 0; sub < 4; sub++) {
			float const y = row + (sub + 0.5f) * 0.25f;
			while (next < local.size() && local[next]->Y0 <= y) {
				if (local[next]->Y1 > y) active.push_back(local[next]);
				next++;
			}
			cross.clear();
			for (size_t i = 0; i < active.size(); ) {
				NetEdgeType const * edge = active[i];
				if (edge->Y1 <= y) {
					active[i] = active.back();
					active.pop_back();
					continue;
				}
				cross.push_back(edge->X0 + (y - edge->Y0) * (edge->X1 - edge->X0) / (edge->Y1 - edge->Y0));
				i++;
			}
			std::sort(cross.begin(), cross.end());
			for (size_t i = 0; i + 1 < cross.size(); i += 2) {
				float const xa = std::max(cross[i], 0.0f);
				float const xb = std::min(cross[i + 1], (float)width);
				if (xb <= xa) continue;
				int const ia = (int)xa;
				int const ib = (int)xb;
				if (ia == ib) {
					part[ia] += (int)((xb - xa) * 64.0f + 0.5f);
					continue;
				}
				part[ia] += (int)((ia + 1 - xa) * 64.0f + 0.5f);
				run[ia + 1] += 64;
				run[ib] -= 64;
				if (ib < width) part[ib] += (int)((xb - ib) * 64.0f + 0.5f);
			}
		}
		uint8_t * out = coverage + (size_t)row * width;
		int level = 0;
		for (int x = 0; x < width; x++) {
			level += run[x];
			out[x] = (uint8_t)std::min(255, level + part[x]);
		}
	}
}

void Net_Stroke_Rows(std::vector<NetSegType> const & segs, int width, int height, float half_width, uint8_t * ink)
{
	std::fill(ink, ink + (size_t)width * height, 0);
	float const reach = half_width + 1.0f;
	for (NetSegType const & seg : segs) {
		if (seg.YMax + reach < 0.0f || seg.YMin - reach >= (float)height) continue;
		float const dx = seg.X1 - seg.X0;
		float const dy = seg.Y1 - seg.Y0;
		float const length2 = dx * dx + dy * dy;
		int const r0 = std::max(0, (int)std::floor(seg.YMin - reach));
		int const r1 = std::min(height - 1, (int)std::ceil(seg.YMax + reach));
		for (int row = r0; row <= r1; row++) {
			float const yc = row + 0.5f;
			float ta = 0.0f;
			float tb = 1.0f;
			if (std::fabs(dy) > 1e-4f) {
				ta = (yc - reach - seg.Y0) / dy;
				tb = (yc + reach - seg.Y0) / dy;
				if (ta > tb) std::swap(ta, tb);
				ta = std::max(ta, 0.0f);
				tb = std::min(tb, 1.0f);
				if (ta > tb) continue;
			} else if (std::fabs(seg.Y0 - yc) > reach) {
				continue;
			}
			float xa = seg.X0 + dx * ta;
			float xb = seg.X0 + dx * tb;
			if (xa > xb) std::swap(xa, xb);
			int const c0 = std::max(0, (int)std::floor(xa - reach));
			int const c1 = std::min(width - 1, (int)std::ceil(xb + reach));
			uint8_t * out = ink + (size_t)row * width;
			for (int col = c0; col <= c1; col++) {
				float const px = col + 0.5f - seg.X0;
				float const py = yc - seg.Y0;
				float const u = length2 > 0.0f ? std::clamp((px * dx + py * dy) / length2, 0.0f, 1.0f) : 0.0f;
				float const ex = px - dx * u;
				float const ey = py - dy * u;
				float const cover = half_width + 0.5f - std::sqrt(ex * ex + ey * ey);
				if (cover <= 0.0f) continue;
				int const value = (int)(std::min(cover, 1.0f) * seg.Ink + 0.5f);
				if (value > out[col]) out[col] = (uint8_t)value;
			}
		}
	}
}

inline void Net_Blend_Coverage(uint32_t * pixels, int stride, int left, int top, int bw, int bh, uint8_t const * cov, unsigned rgb)
{
	unsigned const sr = (rgb >> 16) & 0xFFu;
	unsigned const sg = (rgb >> 8) & 0xFFu;
	unsigned const sb = rgb & 0xFFu;
	for (int row = 0; row < bh; row++) {
		uint8_t const * c = cov + (size_t)row * bw;
		uint32_t * dst = pixels + (size_t)(top + row) * stride + left;
		for (int col = 0; col < bw; col++) {
			unsigned const a = c[col];
			if (a == 0) continue;
			if (a >= 255) {
				dst[col] = 0xFF000000u | (sr << 16) | (sg << 8) | sb;
				continue;
			}
			unsigned const keep = 255u - a;
			uint32_t const px = dst[col];
			unsigned const r = (sr * a + ((px >> 16) & 0xFFu) * keep + 127u) / 255u;
			unsigned const g = (sg * a + ((px >> 8) & 0xFFu) * keep + 127u) / 255u;
			unsigned const b = (sb * a + (px & 0xFFu) * keep + 127u) / 255u;
			dst[col] = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
}

void Draw_Net_Vec_Earth(ShellCanvasClass & canvas, NetVecEarthType const & earth)
{
	canvas.Sync();
	float scale = 1.0f;
	float offx = 0.0f;
	float offy = 0.0f;
	canvas.Get_Transform(scale, offx, offy);

	int const cw = canvas.Get_Width();
	int const ch = canvas.Get_Height();
	int const left = std::clamp((int)std::floor(offx + NET_MAP_X * scale + 0.5f), 0, cw);
	int const top = std::clamp((int)std::floor(offy + NET_MAP_Y * scale + 0.5f), 0, ch);
	int const right = std::clamp((int)std::floor(offx + (NET_MAP_X + NET_MAP_W) * scale + 0.5f), 0, cw);
	int const bottom = std::clamp((int)std::floor(offy + (NET_MAP_Y + NET_MAP_H) * scale + 0.5f), 0, ch);
	int const bw = right - left;
	int const bh = bottom - top;
	if (bw <= 0 || bh <= 0) {
		return;
	}

	std::vector<NetEdgeType> edges;
	std::vector<NetSegType> offshore_segs;
	std::vector<NetSegType> border_segs;
	std::vector<NetSegType> coast_segs;

	float const sx = (NET_MAP_W / 360.0f) * scale;
	float const sy = (NET_MAP_H / (NET_LAT_MAX - NET_LAT_MIN)) * scale;
	float const origin_x = offx + NET_MAP_X * scale - (float)left;
	float const origin_y = offy + NET_MAP_Y * scale - (float)top;
	float const reach = std::max(1.0f, 1.35f * scale) * 0.5f + 2.0f;
	float const * points = earth.Points.data();

	for (NetVecLayerType const & layer : earth.Layers) {
		bool const fill = layer.Kind == 0;
		for (NetVecItemType const & item : layer.Items) {
			float const * p = points + (size_t)item.First * 2;
			uint32_t const count = item.Count;
			if (count < 2) continue;

			float px = 0.0f;
			float py = 0.0f;
			float plon = 0.0f;
			for (uint32_t i = 0; i <= count; i++) {
				if (i == count && !fill) break;
				uint32_t const k = (i == count) ? 0u : i;
				float const lat = p[k * 2];
				float const lon = p[k * 2 + 1];
				float const x = origin_x + (lon + 180.0f) * sx;
				float const y = origin_y + (NET_LAT_MAX - lat) * sy;
				if (i > 0 && std::fabs(lon - plon) <= 180.0f) {
					bool const vis_y = !((py < -reach && y < -reach) || (py > (float)bh + reach && y > (float)bh + reach));
					if (fill && vis_y && py != y) {
						edges.push_back(py < y ? NetEdgeType{px, py, x, y} : NetEdgeType{x, y, px, py});
					}
					if (vis_y && !((px < -reach && x < -reach) || (px > (float)bw + reach && x > (float)bw + reach))) {
						NetSegType seg = {px, py, x, y, std::min(py, y), std::max(py, y), layer.Ink};
						if (fill) {
							coast_segs.push_back(seg);
						} else if (layer.Ink <= 45) {
							seg.Ink = (uint8_t)std::min(255, (int)layer.Ink * 5);
							offshore_segs.push_back(seg);
						} else {
							seg.Ink = (uint8_t)std::min(255, (int)layer.Ink * 2);
							border_segs.push_back(seg);
						}
					}
				}
				px = x;
				py = y;
				plon = lon;
			}
		}
	}

	uint32_t * pixels = canvas.Get_Pixels();
	std::vector<uint8_t> buf((size_t)bw * bh, 0);

	// Offshore depth contours glow faintly over the ocean before landmasses are filled over them.
	if (!offshore_segs.empty()) {
		Net_Stroke_Rows(offshore_segs, bw, bh, std::max(0.55f, 0.75f * scale), buf.data());
		Net_Blend_Coverage(pixels, cw, left, top, bw, bh, buf.data(), 0x1A3548);
	}
	if (!edges.empty()) {
		Net_Fill_Rows(edges, bw, bh, buf.data());
		Net_Blend_Coverage(pixels, cw, left, top, bw, bh, buf.data(), 0x131A22);
	}
	if (!border_segs.empty()) {
		Net_Stroke_Rows(border_segs, bw, bh, std::max(0.5f, 0.65f * scale), buf.data());
		Net_Blend_Coverage(pixels, cw, left, top, bw, bh, buf.data(), 0x2C3D4E);
	}
	if (!coast_segs.empty()) {
		Net_Stroke_Rows(coast_segs, bw, bh, std::max(0.75f, 0.95f * scale), buf.data());
		Net_Blend_Coverage(pixels, cw, left, top, bw, bh, buf.data(), 0x527894);
	}
}

void Draw_EVA_Corner_Brackets(ShellCanvasClass & canvas, float x, float y, float w, float h, float len, float thick, unsigned rgb, int alpha = 255)
{
	float const segs[8][4] = {
		{x, y, x + len, y}, {x, y, x, y + len},
		{x + w - len, y, x + w, y}, {x + w, y, x + w, y + len},
		{x, y + h, x + len, y + h}, {x, y + h - len, x, y + h},
		{x + w - len, y + h, x + w, y + h}, {x + w, y + h - len, x + w, y + h},
	};
	for (auto const & s : segs) {
		canvas.Line(s[0], s[1], s[2], s[3], thick, rgb, alpha);
	}
}

}


void ShellMenuClass::Draw_World(ShellCanvasClass & canvas)
{
	for (int longitude = -180; longitude <= 180; longitude += 30) {
		float a[2];
		float b[2];
		World_Point((float)longitude, -60.0f, 0.0f, a);
		World_Point((float)longitude, 80.0f, 0.0f, b);
		canvas.Line(a[0], a[1], b[0], b[1], 2.0f, 0x13171B);
	}
	for (int latitude = -60; latitude <= 80; latitude += 20) {
		float a[2];
		float b[2];
		World_Point(-180.0f, (float)latitude, 0.0f, a);
		World_Point(180.0f, (float)latitude, 0.0f, b);
		canvas.Line(a[0], a[1], b[0], b[1], 2.0f, 0x13171B);
	}

	// Land is drawn twice: a dark plinth a little lower, then the surface, so it reads as a slab.
	for (int pass = 0; pass < 2; pass++) {
		int16_t const * data = WORLD_MAP_DATA;
		while (*data != 0) {
			int count = *data++;
			std::vector<float> xy((size_t)count * 2);
			for (int index = 0; index < count; index++) {
				World_Point(data[index * 2] / 10.0f, data[index * 2 + 1] / 10.0f, pass == 0 ? -0.2f : 0.0f, &xy[index * 2]);
			}
			data += count * 2;
			if (pass == 0) {
				canvas.Polygon_Any(xy.data(), count, 0x0B0D10);
			} else {
				canvas.Polygon_Any(xy.data(), count, 0x1A1F25);
				canvas.Polyline(xy.data(), count, 2.0f, 0x3A424C, 255, true);
			}
		}
	}
}


void ShellMenuClass::Draw_Network_Base(ShellCanvasClass & canvas)
{
	canvas.Fill(NET_MAP_X, NET_MAP_Y, NET_MAP_W, NET_MAP_H, 0x06090D);

	NetVecEarthType const & earth = Get_Net_Vec_Earth();
	if (earth.Available) {
		Draw_Net_Vec_Earth(canvas, earth);
	} else {
		canvas.Set_Clip(NET_MAP_X, NET_MAP_Y, NET_MAP_W, NET_MAP_H);
		int16_t const * data = WORLD_MAP_DATA;
		while (*data != 0) {
			int count = *data++;
			std::vector<float> xy((size_t)count * 2);
			for (int index = 0; index < count; index++) {
				Net_Point(data[index * 2] / 10.0f, data[index * 2 + 1] / 10.0f, &xy[index * 2]);
			}
			data += count * 2;
			canvas.Polygon_Any(xy.data(), count, 0x131A22);
			canvas.Polyline(xy.data(), count, 2.0f, 0x527894, 230, true);
		}
		canvas.Clear_Clip();
	}

	// Tactical lat/lon graticule and intersection crosshairs over the flat projection.
	canvas.Set_Clip(NET_MAP_X, NET_MAP_Y, NET_MAP_W, NET_MAP_H);
	for (int lon = -150; lon <= 150; lon += 30) {
		float pt[2];
		Net_Point((float)lon, 0.0f, pt);
		bool const zero = (lon == 0);
		canvas.Line(pt[0], NET_MAP_Y, pt[0], NET_MAP_Y + NET_MAP_H, 1.5f, zero ? 0x223240 : 0x151E28, zero ? 160 : 105);
	}
	for (int lat = -40; lat <= 60; lat += 20) {
		float pt[2];
		Net_Point(0.0f, (float)lat, pt);
		bool const zero = (lat == 0);
		canvas.Line(NET_MAP_X, pt[1], NET_MAP_X + NET_MAP_W, pt[1], 1.5f, zero ? 0x223240 : 0x151E28, zero ? 160 : 105);
	}
	for (int lon = -120; lon <= 120; lon += 60) {
		for (int lat = -40; lat <= 60; lat += 20) {
			float pt[2];
			Net_Point((float)lon, (float)lat, pt);
			canvas.Line(pt[0] - 6.0f, pt[1], pt[0] + 6.0f, pt[1], 1.5f, 0x2E4354, 150);
			canvas.Line(pt[0], pt[1] - 6.0f, pt[0], pt[1] + 6.0f, 1.5f, 0x2E4354, 150);
		}
	}

	// Subtle horizontal EVA scanlines over the map glass without dimming labels or chrome.
	if (Options.MenuScanlines) {
		canvas.Sync();
		float scale = 1.0f;
		float offx = 0.0f;
		float offy = 0.0f;
		canvas.Get_Transform(scale, offx, offy);
		int const cw = canvas.Get_Width();
		int const ch = canvas.Get_Height();
		int const left = std::clamp((int)std::floor(offx + NET_MAP_X * scale + 0.5f), 0, cw);
		int const top = std::clamp((int)std::floor(offy + NET_MAP_Y * scale + 0.5f), 0, ch);
		int const right = std::clamp((int)std::floor(offx + (NET_MAP_X + NET_MAP_W) * scale + 0.5f), 0, cw);
		int const bottom = std::clamp((int)std::floor(offy + (NET_MAP_Y + NET_MAP_H) * scale + 0.5f), 0, ch);
		int const pitch = std::max(2, (int)(3.0f * ScreenHeight / 2160.0f + 0.5f));
		uint32_t * pixels = canvas.Get_Pixels();
		for (int y = top; y < bottom; y += pitch) {
			uint32_t * row = pixels + (size_t)y * cw;
			for (int x = left; x < right; x++) {
				uint32_t const px = row[x];
				uint32_t const rb = (((px & 0x00FF00FFu) * 224u) >> 8) & 0x00FF00FFu;
				uint32_t const g = (((px & 0x0000FF00u) * 224u) >> 8) & 0x0000FF00u;
				row[x] = 0xFF000000u | rb | g;
			}
		}
	}
	canvas.Clear_Clip();

	// Map bezel, degree ticks, and EVA coordinate markers.
	canvas.Frame(NET_MAP_X, NET_MAP_Y, NET_MAP_W, NET_MAP_H, 2.0f, SHELL_RULE);
	Draw_EVA_Corner_Brackets(canvas, NET_MAP_X - 8.0f, NET_MAP_Y - 8.0f, NET_MAP_W + 16.0f, NET_MAP_H + 16.0f, 22.0f, 2.5f, SHELL_SOFT, 190);

	for (int lon = -165; lon <= 165; lon += 15) {
		float pt[2];
		Net_Point((float)lon, 0.0f, pt);
		bool const major = (lon % 30 == 0);
		float const tick = major ? 9.0f : 5.0f;
		canvas.Line(pt[0], NET_MAP_Y, pt[0], NET_MAP_Y + tick, 1.5f, major ? SHELL_RULE2 : SHELL_RULE);
		canvas.Line(pt[0], NET_MAP_Y + NET_MAP_H - tick, pt[0], NET_MAP_Y + NET_MAP_H, 1.5f, major ? SHELL_RULE2 : SHELL_RULE);
		if (lon % 60 == 0) {
			char label[16];
			if (lon == 0) snprintf(label, sizeof(label), "0" DEGREE);
			else snprintf(label, sizeof(label), "%d" DEGREE "%c", std::abs(lon), lon > 0 ? 'E' : 'W');
			float const tw = canvas.Measure(label, SHELL_FONT_MONO, 15.0f, 0.08f);
			canvas.Fill(pt[0] - tw * 0.5f - 6.0f, NET_MAP_Y + NET_MAP_H - 34.0f, tw + 12.0f, 22.0f, 0x06090D, 210);
			canvas.Text(pt[0], NET_MAP_Y + NET_MAP_H - 31.0f, label, SHELL_FONT_MONO, 15.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.08f, 185);
		}
	}
	for (int lat = -40; lat <= 60; lat += 20) {
		float pt[2];
		Net_Point(-180.0f, (float)lat, pt);
		canvas.Line(NET_MAP_X, pt[1], NET_MAP_X + 9.0f, pt[1], 1.5f, SHELL_RULE2);
		canvas.Line(NET_MAP_X + NET_MAP_W - 9.0f, pt[1], NET_MAP_X + NET_MAP_W, pt[1], 1.5f, SHELL_RULE2);
		char label[16];
		if (lat == 0) snprintf(label, sizeof(label), "EQ");
		else snprintf(label, sizeof(label), "%d" DEGREE "%c", std::abs(lat), lat > 0 ? 'N' : 'S');
		float const tw = canvas.Measure(label, SHELL_FONT_MONO, 15.0f, 0.08f);
		canvas.Fill(NET_MAP_X + 14.0f, pt[1] - 11.0f, tw + 10.0f, 22.0f, 0x06090D, 210);
		canvas.Text(NET_MAP_X + 19.0f, pt[1] - 8.0f, label, SHELL_FONT_MONO, 15.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.08f, 185);
	}
}


void ShellMenuClass::Draw_Network_Frame(ShellCanvasClass & canvas, float t)
{
	int const links = (int)(sizeof(WORLD_LINKS) / sizeof(WORLD_LINKS[0]));
	int const nodes = (int)(sizeof(WORLD_NODES) / sizeof(WORLD_NODES[0]));
	int node_state[sizeof(WORLD_NODES) / sizeof(WORLD_NODES[0])] = {};

	canvas.Set_Clip(NET_MAP_X + 1.0f, NET_MAP_Y + 1.0f, NET_MAP_W - 2.0f, NET_MAP_H - 2.0f);

	// Sweeping EVA meridian scan beam across the tactical projection.
	float const scan_u = std::fmod(t / 11.0f, 1.0f);
	float const scan_lon = -180.0f + scan_u * 360.0f;
	float const scan_x = NET_MAP_X + scan_u * NET_MAP_W;
	canvas.Fill(scan_x - 28.0f, NET_MAP_Y, 28.0f, NET_MAP_H, SHELL_GREEN, 12);
	canvas.Fill(scan_x - 10.0f, NET_MAP_Y, 10.0f, NET_MAP_H, SHELL_GREEN, 26);
	canvas.Line(scan_x, NET_MAP_Y, scan_x, NET_MAP_Y + NET_MAP_H, 2.0f, SHELL_GREEN, 105);

	// Great-circle strategic arcs cycling through standby, amber handshake, and live emerald sync.
	for (int index = 0; index < links; index++) {
		int const from = WORLD_LINKS[index][0];
		int const to = WORLD_LINKS[index][1];
		float const cycle = std::fmod(t + index * 1.13f, 9.0f);
		int const state = cycle < 1.8f ? 0 : (cycle < 3.8f ? 1 : 2);
		node_state[from] = std::max(node_state[from], state);
		node_state[to] = std::max(node_state[to], state);

		if (state == 0) {
			Net_Draw_Arc(canvas, from, to, 1.0f, 1.5f, 0x263544, 95);
			continue;
		}
		if (state == 1) {
			float const trace = (cycle - 1.8f) / 2.0f;
			Net_Draw_Arc(canvas, from, to, 1.0f, 1.5f, 0x263544, 75);
			float head[2] = {};
			Net_Draw_Arc(canvas, from, to, trace, 2.5f, SHELL_AMBER, 220, head);
			if (head[0] > 0.0f) {
				canvas.Fill(head[0] - 5.0f, head[1] - 5.0f, 10.0f, 10.0f, SHELL_WHITE);
			}
			continue;
		}

		Net_Draw_Arc(canvas, from, to, 1.0f, 6.0f, SHELL_GREEN, 28);
		Net_Draw_Arc(canvas, from, to, 1.0f, 2.5f, SHELL_GREEN, 180);

		for (int packet = 0; packet < 2; packet++) {
			float u = std::fmod(t * 0.42f + packet * 0.5f + index * 0.07f, 1.0f);
			if (packet == 1) u = 1.0f - u;
			float lat = 0.0f;
			float lon = 0.0f;
			Net_Slerp(WORLD_NODES[from].Latitude, WORLD_NODES[from].Longitude, WORLD_NODES[to].Latitude, WORLD_NODES[to].Longitude, u, lat, lon);
			float pt[2];
			Net_Point(lon, lat, pt);
			canvas.Fill(pt[0] - 5.5f, pt[1] - 5.5f, 11.0f, 11.0f, packet == 0 ? SHELL_WHITE : SHELL_GREEN);
		}
	}

	// Global relay hubs with circular DEFCON ping rings and clean non-overlapping labels.
	for (int index = 0; index < nodes; index++) {
		WorldNodeType const & node = WORLD_NODES[index];
		float pt[2];
		Net_Point(node.Longitude, node.Latitude, pt);
		int const nstate = node_state[index];
		unsigned const ring_col = nstate == 2 ? SHELL_GREEN : (nstate == 1 ? SHELL_AMBER : SHELL_RULE2);

		float const sweep_dist = std::fabs(scan_lon - node.Longitude);
		float const sweep_boost = sweep_dist < 10.0f ? (1.0f - sweep_dist / 10.0f) : 0.0f;
		if (nstate > 0 || sweep_boost > 0.0f) {
			float const ping = std::fmod(t * 0.65f + index * 0.21f, 1.0f);
			float const radius = 12.0f + ping * 24.0f;
			int const alpha = (int)((1.0f - ping) * (nstate == 2 ? 150.0f : 115.0f));
			if (alpha > 8) {
				canvas.Ellipse_Outline(pt[0], pt[1], radius, radius, 2.0f, ring_col, alpha);
			}
			if (sweep_boost > 0.05f) {
				canvas.Ellipse_Outline(pt[0], pt[1], 14.0f + (1.0f - sweep_boost) * 26.0f, 14.0f + (1.0f - sweep_boost) * 26.0f, 2.0f, SHELL_WHITE, (int)(170.0f * sweep_boost));
			}
		}

		canvas.Fill(pt[0] - 7.0f, pt[1] - 7.0f, 14.0f, 14.0f, 0x06090D);
		canvas.Frame(pt[0] - 7.0f, pt[1] - 7.0f, 14.0f, 14.0f, 2.0f, ring_col);
		canvas.Fill(pt[0] - 3.0f, pt[1] - 3.0f, 6.0f, 6.0f, nstate == 2 ? SHELL_WHITE : SHELL_SOFT);

		float const lx = pt[0] + node.LabelDx;
		float const ly = pt[1] + node.LabelDy;
		float const lw = canvas.Measure(node.Code, SHELL_FONT_MONO, 19.0f, 0.12f);
		float const bx = (node.Align == SHELL_ALIGN_RIGHT) ? (lx - lw - 10.0f) : (lx - 4.0f);
		canvas.Fill(bx, ly - 3.0f, lw + 14.0f, 26.0f, 0x06090D, 195);
		canvas.Text(lx, ly, node.Code, SHELL_FONT_MONO, 19.0f, nstate == 2 ? SHELL_WHITE : SHELL_SOFT, node.Align, 0.12f);
	}
	for (auto const & region : HoloRelays::EPIC_REGIONS) {
		float point[2];
		Net_Point((float)region.Lon, (float)region.Lat, point);
		Holo_Draw_Epic_Region(canvas, point[0], point[1], 14.0f);
	}

	canvas.Clear_Clip();

	// Scan meridian coordinate marker tucked cleanly inside the top bezel of the map.
	int const scan_deg = (int)std::round(std::fabs(scan_lon));
	char scan_tag[24];
	if (scan_deg == 0 || scan_deg == 180) {
		snprintf(scan_tag, sizeof(scan_tag), "%d" DEGREE, scan_deg);
	} else {
		snprintf(scan_tag, sizeof(scan_tag), "%d" DEGREE "%c", scan_deg, scan_lon >= 0.0f ? 'E' : 'W');
	}
	float const scan_tw = canvas.Measure(scan_tag, SHELL_FONT_MONO, 16.0f, 0.1f);
	float const clamped_x = std::clamp(scan_x, NET_MAP_X + scan_tw * 0.5f + 16.0f, NET_MAP_X + NET_MAP_W - scan_tw * 0.5f - 16.0f);
	canvas.Fill(scan_x - 2.0f, NET_MAP_Y, 4.0f, 12.0f, SHELL_GREEN);
	canvas.Fill(clamped_x - scan_tw * 0.5f - 8.0f, NET_MAP_Y + 14.0f, scan_tw + 16.0f, 24.0f, 0x06090D, 215);
	canvas.Text(clamped_x, NET_MAP_Y + 17.0f, scan_tag, SHELL_FONT_MONO, 16.0f, SHELL_GREEN, SHELL_ALIGN_CENTER, 0.1f, 220);
}


//---------------------------------------------------------------------------------------
// Archive: EVA cycling dossier and battlefield recon showcase of current saves
//---------------------------------------------------------------------------------------

namespace {

float const ARC_MON_X = VIEW_X + 72.0f;
float const ARC_MON_Y = VIEW_Y + 150.0f;
float const ARC_MON_W = 1220.0f;
float const ARC_MON_H = 820.0f;
float const ARC_LIST_X = ARC_MON_X + ARC_MON_W + 40.0f;
float const ARC_LIST_Y = VIEW_Y + 150.0f;
float const ARC_LIST_W = VIEW_X + VIEW_W - 72.0f - ARC_LIST_X;
float const ARC_BAR_X = VIEW_X + 72.0f;
float const ARC_BAR_Y = VIEW_Y + 1018.0f;
float const ARC_BAR_W = VIEW_W - 144.0f;
float const ARC_BAR_H = 12.0f;

unsigned Save_Accent_Color(SaveEntryType const & entry)
{
	if (entry.Art.Side == 1) return(SHELL_RED);
	if (entry.Art.Side == 0) return(SHELL_AMBER);
	return(SHELL_BLUE);
}

}


void ShellMenuClass::Draw_Archive_Base(ShellCanvasClass & canvas)
{
	char count[32];
	snprintf(count, sizeof(count), Saves.size() == 1 ? "%d FILE" : "%d FILES", (int)Saves.size());
	View_Chrome(canvas, "SAVES", count, nullptr);

	// Left tactical recon monitor frame and drafting grid.
	canvas.Fill(ARC_MON_X, ARC_MON_Y, ARC_MON_W, ARC_MON_H, SHELL_BLACK);
	for (float gx = ARC_MON_X + 100.0f; gx < ARC_MON_X + ARC_MON_W; gx += 100.0f) {
		canvas.Line(gx, ARC_MON_Y, gx, ARC_MON_Y + ARC_MON_H, 1.5f, 0x0F1318);
	}
	for (float gy = ARC_MON_Y + 100.0f; gy < ARC_MON_Y + ARC_MON_H; gy += 100.0f) {
		canvas.Line(ARC_MON_X, gy, ARC_MON_X + ARC_MON_W, gy, 1.5f, 0x0F1318);
	}
	canvas.Frame(ARC_MON_X, ARC_MON_Y, ARC_MON_W, ARC_MON_H, 2.0f, SHELL_RULE);
	Draw_EVA_Corner_Brackets(canvas, ARC_MON_X - 6.0f, ARC_MON_Y - 6.0f, ARC_MON_W + 12.0f, ARC_MON_H + 12.0f, 20.0f, 2.5f, SHELL_SOFT, 180);

	// Right dossier queue header and non-interactive slot backing.

	float const slot_y0 = ARC_LIST_Y + 38.0f;
	float const slot_h = 120.0f;
	float const slot_gap = 12.0f;
	for (int slot = 0; slot < 6; slot++) {
		float const y = slot_y0 + slot * (slot_h + slot_gap);
		canvas.Fill(ARC_LIST_X, y, ARC_LIST_W, slot_h, SHELL_BLACK, 120);
		canvas.Fill(ARC_LIST_X, y + slot_h - 1.5f, ARC_LIST_W, 1.5f, SHELL_RULE, 150);
	}

	canvas.Fill(ARC_BAR_X, ARC_BAR_Y, ARC_BAR_W, ARC_BAR_H, SHELL_BLACK);
	canvas.Frame(ARC_BAR_X, ARC_BAR_Y, ARC_BAR_W, ARC_BAR_H, 2.0f, SHELL_RULE);
}


void ShellMenuClass::Draw_Archive_Frame(ShellCanvasClass & canvas, float t)
{
	float const slot_y0 = ARC_LIST_Y + 38.0f;
	float const slot_h = 120.0f;
	float const slot_gap = 12.0f;

	if (Saves.empty()) {
		float const cx = ARC_MON_X + ARC_MON_W * 0.5f;
		float const cy = ARC_MON_Y + ARC_MON_H * 0.5f - 28.0f;
		canvas.Ellipse_Outline(cx, cy, 170.0f, 170.0f, 2.0f, SHELL_RULE2);
		canvas.Ellipse_Outline(cx, cy, 96.0f, 96.0f, 2.0f, SHELL_RULE);
		canvas.Line(cx - 210.0f, cy, cx - 120.0f, cy, 2.0f, SHELL_RULE2);
		canvas.Line(cx + 120.0f, cy, cx + 210.0f, cy, 2.0f, SHELL_RULE2);
		canvas.Line(cx, cy - 210.0f, cx, cy - 120.0f, 2.0f, SHELL_RULE2);
		canvas.Line(cx, cy + 120.0f, cx, cy + 210.0f, 2.0f, SHELL_RULE2);
		float const sweep = std::fmod(t * 50.0f, 360.0f);
		canvas.Arc(cx, cy, 170.0f, 170.0f, sweep - 90.0f, 24.0f, 4.0f, SHELL_BLUE, 180);

		float const scan_y = ARC_MON_Y + 4.0f + std::fmod(t * 140.0f, ARC_MON_H - 8.0f);
		canvas.Fill(ARC_MON_X + 2.0f, scan_y, ARC_MON_W - 4.0f, 2.0f, SHELL_BLUE, 60);

		canvas.Text(cx, cy + 216.0f, "NO SAVES", SHELL_FONT_DISPLAY, 36.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.1f);

		return;
	}

	int const count = (int)Saves.size();
	int const shown = std::min(count, 6);
	float const cycle_pos = AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL ? t / 7.0f : 0.0f;
	int const active = ((int)std::floor(cycle_pos)) % count;
	int const first = std::clamp(active - 2, 0, count - shown);
	float const phase = cycle_pos - std::floor(cycle_pos);

	SaveEntryType const & cur = Saves[active];
	if (FlatPreviewIndex != active) {
		FlatPreviewIndex = active;
		for (int i = first; i < first + shown; ++i) {
			SaveEntryType & entry = Saves[i];
			if (!entry.Description.empty()) continue;
			entry.Unrated = Savefile_Is_Unrated(entry.Name.c_str());
			entry.IsWDT = Savefile_Is_WDT(entry.Name.c_str());
			SaveVersionInfo info;
			if (Get_Savefile_Info(entry.Name.c_str(), &info)) {
				entry.HasInfo = true;
				entry.Compatible = Is_Compatible_Save_Version(info.Get_Internal_Version());
				entry.Description = Save_Display_Title(Shell_From_Ansi(info.Get_Scenario_Description()));
				entry.House = Shell_From_Ansi(info.Get_Player_House());
				entry.Art = Save_Art(info.Get_Game_Type(), entry.IsWDT, info.Get_Player_House(), info.Get_Campaign_Number(),
					info.Get_Scenario_Number(), entry.Time.dwLowDateTime);
				entry.GameKind = info.Get_Game_Type();
			}
			if (entry.Description.empty()) entry.Description = Save_File_Stem(entry.Name);
		}
		Save_Archive_Pixels(cur.Name.c_str(), FlatPreview, FlatPreviewW, FlatPreviewH, cur.Art, cur.Description);
	}
	if (count > 1) {
		char index_info[32];
		snprintf(index_info, sizeof(index_info), "%d / %d", active + 1, count);
		canvas.Text(ARC_LIST_X + ARC_LIST_W, ARC_LIST_Y, index_info, SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.12f);
	}
	unsigned const accent = Save_Accent_Color(cur);
	char const * mode_str = cur.HasInfo ? Save_Kind_Label(cur.GameKind, cur.IsWDT) : "ARCHIVE";
	std::string house_str = cur.House;
	Upper(house_str);
	std::string file_stem = Save_File_Stem(cur.Name);
	char date[32];
	Format_Date(cur.Time, date, sizeof(date));

	// Left Recon Monitor: header bar, battlefield preview or EVA schematic, and dossier plate.
	float const head_h = 58.0f;
	float const plate_h = 134.0f;
	float const feed_x = ARC_MON_X + 16.0f;
	float const feed_y = ARC_MON_Y + head_h + 10.0f;
	float const feed_w = ARC_MON_W - 32.0f;
	float const feed_h = ARC_MON_H - head_h - plate_h - 20.0f;

	canvas.Fill(ARC_MON_X, ARC_MON_Y, ARC_MON_W, head_h, SHELL_PANEL2);
	canvas.Fill(ARC_MON_X, ARC_MON_Y + head_h - 2.0f, ARC_MON_W, 2.0f, accent);
	char rec_tag[16];
	snprintf(rec_tag, sizeof(rec_tag), "REC %02d", active + 1);
	float const tag_w = canvas.Measure(rec_tag, SHELL_FONT_MONO, 22.0f, 0.14f) + 36.0f;
	canvas.Fill(ARC_MON_X, ARC_MON_Y, tag_w, head_h, accent);
	canvas.Text(ARC_MON_X + 18.0f, ARC_MON_Y + 17.0f, rec_tag, SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.14f);

	std::string feed_meta = mode_str;
	if (!house_str.empty()) {
		feed_meta += "  " DOT "  " + house_str;
	}
	float const name_w = canvas.Measure(cur.Name.c_str(), SHELL_FONT_MONO, 20.0f, 0.08f);
	float const meta_max_w = std::max(120.0f, ARC_MON_W - tag_w - name_w - 110.0f);
	feed_meta = Fit_Text(canvas, feed_meta.c_str(), SHELL_FONT_MONO, 22.0f, meta_max_w, 0.12f);
	canvas.Text(ARC_MON_X + tag_w + 24.0f, ARC_MON_Y + 17.0f, feed_meta.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.12f);

	bool const blink = std::fmod(t, 1.0f) < 0.6f;
	canvas.Ellipse(ARC_MON_X + ARC_MON_W - 32.0f, ARC_MON_Y + head_h * 0.5f, 8.0f, 8.0f, blink ? accent : SHELL_RULE2);
	canvas.Text(ARC_MON_X + ARC_MON_W - 56.0f, ARC_MON_Y + 17.0f, cur.Name.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.08f);

	canvas.Set_Clip(feed_x, feed_y, feed_w, feed_h);
	if (!FlatPreview.empty() && FlatPreviewW > 0 && FlatPreviewH > 0) {
		float const fit = std::min(feed_w / (float)FlatPreviewW, feed_h / (float)FlatPreviewH);
		float const dw = FlatPreviewW * fit;
		float const dh = FlatPreviewH * fit;
		float const dx = feed_x + (feed_w - dw) * 0.5f;
		float const dy = feed_y + (feed_h - dh) * 0.5f;
		canvas.Draw_Pixels(FlatPreview.data(), FlatPreviewW, FlatPreviewH, dx, dy, dw, dh);
		canvas.Fill(feed_x, feed_y, feed_w, feed_h, SHELL_BLACK, 45);
		canvas.Frame(dx, dy, dw, dh, 2.0f, SHELL_RULE2, 180);

		// Drifting EVA recon reticle over the archived battlefield still.
		float const rx = feed_x + feed_w * (0.5f + 0.16f * std::sin(t * 0.42f + active));
		float const ry = feed_y + feed_h * (0.5f + 0.12f * std::cos(t * 0.31f + active));
		canvas.Ellipse_Outline(rx, ry, 42.0f, 42.0f, 2.5f, accent, 200);
		canvas.Line(rx - 68.0f, ry, rx - 48.0f, ry, 2.5f, accent, 200);
		canvas.Line(rx + 48.0f, ry, rx + 68.0f, ry, 2.5f, accent, 200);
		canvas.Line(rx, ry - 68.0f, rx, ry - 48.0f, 2.5f, accent, 200);
		canvas.Line(rx, ry + 48.0f, rx, ry + 68.0f, 2.5f, accent, 200);
	} else {
		float const cx = feed_x + feed_w * 0.5f;
		float const cy = feed_y + feed_h * 0.5f - 16.0f;
		canvas.Ellipse_Outline(cx, cy, 180.0f, 180.0f, 2.0f, accent, 95);
		canvas.Ellipse_Outline(cx, cy, 110.0f, 110.0f, 2.0f, SHELL_RULE2, 130);
		canvas.Line(cx - 220.0f, cy, cx + 220.0f, cy, 1.5f, SHELL_RULE, 130);
		canvas.Line(cx, cy - 220.0f, cx, cy + 220.0f, 1.5f, SHELL_RULE, 130);
		float const angle = std::fmod(t * 75.0f, 360.0f);
		canvas.Arc(cx, cy, 180.0f, 180.0f, angle - 90.0f, 32.0f, 4.0f, accent, 200);

		char const * watermark = cur.Art.Side == 1 ? "NOD.PNG" : (cur.Art.Side == 0 ? "GDI.PNG" : "EVA.PNG");
		int iw = 0;
		int ih = 0;
		if (Shell_Image_Size(watermark, iw, ih) && iw > 0 && ih > 0) {
			float const box = 160.0f;
			float const s = std::min(box / iw, box / ih);
			canvas.Draw_Image(watermark, cx - iw * s * 0.5f, cy - ih * s * 0.5f, iw * s, ih * s, 90);
		}
		canvas.Text(cx, feed_y + feed_h - 68.0f, cur.HasInfo ? "HEADER VERIFIED " DOT " NO MAP THUMBNAIL" : "ARCHIVE FILE INDEXED", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
	}

	float const scan_y = feed_y + std::fmod(t * 170.0f, feed_h);
	canvas.Fill(feed_x, scan_y, feed_w, 3.0f, SHELL_WHITE, 36);
	if (shown > 1 && phase < 0.07f && !AccessOptions.MenuStaticReduced) {
		float const wipe = phase / 0.07f;
		float const wy = feed_y + wipe * feed_h;
		canvas.Fill(feed_x, feed_y, feed_w, feed_h, SHELL_BLACK, (int)((1.0f - wipe) * 140.0f));
		canvas.Fill(feed_x, wy - 4.0f, feed_w, 8.0f, accent, 210);
	}
	canvas.Clear_Clip();

	// Dossier footer inside the Recon Monitor.
	float const plate_y = ARC_MON_Y + ARC_MON_H - plate_h;
	canvas.Fill(ARC_MON_X, plate_y, ARC_MON_W, plate_h, 0x07090C);
	canvas.Fill(ARC_MON_X, plate_y, ARC_MON_W, 2.0f, accent);
	std::string const title = Fit_Text(canvas, cur.Description.c_str(), SHELL_FONT_DISPLAY, 34.0f, ARC_MON_W - 64.0f, 0.06f);
	canvas.Text(ARC_MON_X + 28.0f, plate_y + 22.0f, title.c_str(), SHELL_FONT_DISPLAY, 34.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);

	char dossier_sub[96];
	snprintf(dossier_sub, sizeof(dossier_sub), "FILE %s  " DOT "  LOGGED %s", file_stem.c_str(), date);
	canvas.Text(ARC_MON_X + 28.0f, plate_y + 82.0f, dossier_sub, SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.08f);

	if (cur.Unrated) {
		char const * badge = "CHEATS " DOT " UNRATED";
		float const bw = canvas.Measure(badge, SHELL_FONT_MONO, 18.0f, 0.12f) + 28.0f;
		canvas.Fill(ARC_MON_X + ARC_MON_W - 28.0f - bw, plate_y + 76.0f, bw, 34.0f, SHELL_RED);
		canvas.Text(ARC_MON_X + ARC_MON_W - 28.0f - bw * 0.5f, plate_y + 84.0f, badge, SHELL_FONT_MONO, 18.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);
	} else if (!cur.Compatible) {
		char const * badge = "LEGACY FORMAT";
		float const bw = canvas.Measure(badge, SHELL_FONT_MONO, 18.0f, 0.12f) + 28.0f;
		canvas.Fill(ARC_MON_X + ARC_MON_W - 28.0f - bw, plate_y + 76.0f, bw, 34.0f, SHELL_AMBER);
		canvas.Text(ARC_MON_X + ARC_MON_W - 28.0f - bw * 0.5f, plate_y + 84.0f, badge, SHELL_FONT_MONO, 18.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);
	} else {
		canvas.Text(ARC_MON_X + ARC_MON_W - 28.0f, plate_y + 82.0f, "RECORD VERIFIED", SHELL_FONT_MONO, 20.0f, SHELL_GREEN, SHELL_ALIGN_RIGHT, 0.12f);
	}

	// Right Dossier Stack: highlights the currently indexed record and links it to the monitor.
	for (int index = first; index < first + shown; index++) {
		SaveEntryType const & item = Saves[index];
		float const y = slot_y0 + (index - first) * (slot_h + slot_gap);
		bool const is_active = (index == active);
		unsigned const item_accent = Save_Accent_Color(item);

		if (is_active) {
			canvas.Fill(ARC_LIST_X, y, ARC_LIST_W, slot_h, SHELL_PANEL2, 185);
			canvas.Fill(ARC_LIST_X, y, 8.0f, slot_h, accent);
			canvas.Fill(ARC_MON_X + ARC_MON_W, y + slot_h * 0.5f - 2.0f, ARC_LIST_X - (ARC_MON_X + ARC_MON_W), 4.0f, accent, 200);
		} else {
			canvas.Fill(ARC_LIST_X, y, 4.0f, slot_h, item_accent, 90);
		}

		char num[8];
		snprintf(num, sizeof(num), "%02d", index + 1);
		canvas.Text(ARC_LIST_X + 26.0f, y + 20.0f, num, SHELL_FONT_MONO, 22.0f, is_active ? accent : SHELL_MUTED);

		std::string const row_title = Fit_Text(canvas, item.Description.c_str(), is_active ? SHELL_FONT_BODY_BOLD : SHELL_FONT_BODY, 28.0f, ARC_LIST_W - 110.0f);
		canvas.Text(ARC_LIST_X + 76.0f, y + 16.0f, row_title.c_str(), is_active ? SHELL_FONT_BODY_BOLD : SHELL_FONT_BODY, 28.0f, is_active ? SHELL_WHITE : SHELL_SOFT);

		char item_date[32];
		Format_Date(item.Time, item_date, sizeof(item_date));
		float const dw = canvas.Measure(item_date, SHELL_FONT_MONO, 18.0f);
		float const unrated_w = item.Unrated ? (canvas.Measure("UNRATED", SHELL_FONT_MONO, 18.0f, 0.1f) + 24.0f) : 0.0f;
		float const sub_max_w = std::max(80.0f, ARC_LIST_W - 116.0f - dw - unrated_w);
		std::string sub = item.HasInfo ? std::string(Save_Kind_Label(item.GameKind, item.IsWDT)) : Save_File_Stem(item.Name);
		if (item.HasInfo && !item.House.empty()) {
			std::string h = item.House;
			Upper(h);
			sub += " " DOT " " + h;
		}
		sub = Fit_Text(canvas, sub.c_str(), SHELL_FONT_MONO, 18.0f, sub_max_w, 0.1f);
		canvas.Text(ARC_LIST_X + 76.0f, y + 72.0f, sub.c_str(), SHELL_FONT_MONO, 18.0f, is_active ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
		canvas.Text(ARC_LIST_X + ARC_LIST_W - 24.0f, y + 72.0f, item_date, SHELL_FONT_MONO, 18.0f, is_active ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_RIGHT);
		if (item.Unrated) {
			canvas.Text(ARC_LIST_X + ARC_LIST_W - 24.0f - dw - 18.0f, y + 72.0f, "UNRATED", SHELL_FONT_MONO, 18.0f, SHELL_RED, SHELL_ALIGN_RIGHT, 0.1f);
		}
	}

	// Segmented EVA timeline scrubber across the indexed saves.
	float const seg_gap = 10.0f;
	float const seg_w = (ARC_BAR_W - seg_gap * (shown - 1)) / (float)shown;
	for (int index = first; index < first + shown; index++) {
		float const sx = ARC_BAR_X + (index - first) * (seg_w + seg_gap);
		if (index < active) {
			canvas.Fill(sx, ARC_BAR_Y, seg_w, ARC_BAR_H, accent, 100);
		} else if (index == active) {
			canvas.Fill(sx, ARC_BAR_Y, seg_w * phase, ARC_BAR_H, accent);
		} else {
			canvas.Fill(sx, ARC_BAR_Y, seg_w, ARC_BAR_H, SHELL_PANEL2);
		}
		canvas.Frame(sx, ARC_BAR_Y, seg_w, ARC_BAR_H, 1.5f, index == active ? accent : SHELL_RULE);
	}

	char status[64];
	if (shown > 1) {
		snprintf(status, sizeof(status), "EVA ARCHIVE  //  RECORD %02d OF %02d", active + 1, count);
	} else {
		snprintf(status, sizeof(status), "EVA ARCHIVE  //  RECORD 01 OF 01");
	}
	canvas.Text(VIEW_X + 72.0f, VIEW_Y + VIEW_H - 112.0f, status, SHELL_FONT_MONO, 24.0f, accent, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(VIEW_X + VIEW_W - 72.0f, VIEW_Y + VIEW_H - 112.0f, "LIVE MONITOR  //  OPEN ARCHIVE TO LOAD", SHELL_FONT_MONO, 21.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
}


//---------------------------------------------------------------------------------------
// Options: the current configuration as an isometric board
//---------------------------------------------------------------------------------------

void ShellMenuClass::Draw_Options_Base(ShellCanvasClass & canvas)
{
	Draw_Iso_Field(canvas, 0.0f);
	View_Chrome(canvas, "OPTIONS", nullptr, nullptr);
}


void ShellMenuClass::Draw_Options_Frame(ShellCanvasClass & canvas, float t)
{
	IsoType iso = {VIEW_X + VIEW_W / 2.0f, VIEW_Y + 330.0f, 80.0f};
	unsigned const left = 0x1C2025;
	unsigned const right = 0x15181C;

	struct BlockType {
		float GX;
		float GY;
		char const * Code;
		std::string Value;
	};

	char buffer[64];
	std::vector<BlockType> blocks;

	// Display: a wide slab carrying the output resolution.
	snprintf(buffer, sizeof(buffer), "%d " TIMES " %d", ScreenWidth, ScreenHeight);
	blocks.push_back({-6.0f, -6.0f, "SCREEN", buffer});
	Draw_Iso_Box(canvas, iso, -6.5f, -6.5f, 3.6f, 2.4f, 0.35f, SHELL_WHITE, left, right);

	// Audio: one column per channel, as tall as its volume.
	float volumes[3] = {Options.SoundVolume, Options.VoiceVolume, Options.ScoreVolume};
	unsigned tops[3] = {SHELL_BLUE, SHELL_GREEN, SHELL_AMBER};
	for (int index = 0; index < 3; index++) {
		float bob = 0.04f * std::sin(t * 3.0f + index);
		float height = std::max(0.1f, (std::clamp(volumes[index], 0.0f, 1.0f) + bob) * 3.0f);
		Draw_Iso_Box(canvas, iso, -1.2f + index * 0.9f, -6.5f, 0.6f, 0.6f, height, tops[index], left, right);
	}
	snprintf(buffer, sizeof(buffer), "EFFECTS %d " DOT " VOICE %d " DOT " MUSIC %d", (int)(volumes[0] * 100), (int)(volumes[1] * 100), (int)(volumes[2] * 100));
	blocks.push_back({-0.6f, -6.2f, "SOUND", buffer});

	// Speed: a stack of plates, one per notch faster than the slowest setting.
	static char const * const _speeds[] = {"FASTEST", "FASTER", "FAST", "MODERATE", "SLOW", "SLOWER", "SLOWEST"};
	int speed = std::clamp(Options_Own_Game_Speed(), 0, 6);
	for (int plate = 0; plate < 7 - speed; plate++) {
		Draw_Iso_Box(canvas, iso, 3.0f, -6.5f, 1.6f, 1.6f, 0.22f + plate * 0.3f, plate == 6 - speed ? SHELL_GREEN : 0x2A3036, left, right);
	}
	blocks.push_back({3.8f, -5.7f, "SPEED", _speeds[speed]});

	// Scroll rate.
	int rate = std::clamp(Options.ScrollRate, 0, 9);
	for (int step = 0; step <= rate; step++) {
		Draw_Iso_Box(canvas, iso, -6.5f + step * 0.38f, -1.5f, 0.28f, 1.2f, 0.25f + step * 0.12f, step == rate ? SHELL_BLUE : 0x2A3036, left, right);
	}
	snprintf(buffer, sizeof(buffer), "RATE %d " DOT " EDGE %s", rate, Options.DisableEdgeScrolling ? "OFF" : "ON");
	blocks.push_back({-5.0f, -0.9f, "SCROLL", buffer});

	// Detail: one layer per detail level.
	static char const * const _details[] = {"LOW", "MEDIUM", "HIGH"};
	int detail = std::clamp(Options.DetailLevel, 0, 2);
	for (int layer = 0; layer <= detail; layer++) {
		Draw_Iso_Box(canvas, iso, -0.8f + layer * 0.2f, -1.5f + layer * 0.2f, 1.8f - layer * 0.4f, 1.8f - layer * 0.4f, 0.3f + layer * 0.4f, layer == detail ? SHELL_AMBER : 0x2A3036, left, right);
	}
	blocks.push_back({0.1f, -0.6f, "DETAIL", _details[detail]});

	// Interface switches: lit cubes for the ones that are on.
	bool switches[3] = {Options.ToolTips, Options.ActionLines, Options.SidebarCameoText};
	for (int index = 0; index < 3; index++) {
		Draw_Iso_Box(canvas, iso, 3.0f + index * 0.9f, -1.5f, 0.6f, 0.6f, 0.6f, switches[index] ? SHELL_GREEN : 0x2A3036, left, right);
	}
	snprintf(buffer, sizeof(buffer), "TIPS %s " DOT " LINES %s " DOT " CAMEO %s",
		switches[0] ? "ON" : "OFF", switches[1] ? "ON" : "OFF", switches[2] ? "ON" : "OFF");
	blocks.push_back({4.0f, -1.2f, "HUD", buffer});

	// Labels hang off each block on a leader line; the highlight walks through them in turn.
	int active = (int)(t / 1.6f) % (int)blocks.size();
	for (int index = 0; index < (int)blocks.size(); index++) {
		BlockType const & block = blocks[index];
		float anchor[2];
		iso.At(block.GX, block.GY, 0.0f, anchor);
		float lx = anchor[0];
		float ly = anchor[1] + 150.0f;
		bool lit = (index == active);
		canvas.Line(anchor[0], anchor[1], lx, ly, 2.0f, lit ? SHELL_WHITE : SHELL_RULE2);
		float codewidth = canvas.Measure(block.Code, SHELL_FONT_MONO, 22.0f, 0.14f) + 28.0f;
		canvas.Fill(lx - 4.0f, ly, codewidth, 40.0f, lit ? SHELL_WHITE : SHELL_PANEL2);
		canvas.Text(lx + 10.0f, ly + 9.0f, block.Code, SHELL_FONT_MONO, 22.0f, lit ? SHELL_BLACK : SHELL_SOFT, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(lx + codewidth + 8.0f, ly + 8.0f, block.Value.c_str(), SHELL_FONT_MONO, 22.0f, lit ? SHELL_WHITE : SHELL_MUTED);
	}
}


//---------------------------------------------------------------------------------------
// Campaign: an excerpt of the intro movie
//---------------------------------------------------------------------------------------

/*
**	Puts a movie's picture at its own size in the middle of the shared drawing surface, and clears the
**	surface first. The movie draws only as much as it is large, so a movie smaller than the area this
**	took before left the corner it did not cover as the last movie had it: a second picture on show.
*/
void Shell_Movie_Place(VQHandle * movie)
{
	Surface * surface = movie->DrawSurface != nullptr ? movie->DrawSurface : AlternateSurface;
	int width = 640;
	int height = 400;
	if (movie->VQA != nullptr) {
		width = movie->VQA->Get_VQA_Width();
		height = movie->VQA->Get_VQA_Height();
	}
	width = std::clamp(width, 8, surface->Get_Width());
	height = std::clamp(height, 8, surface->Get_Height());
	movie->InitialRect = Rect((surface->Get_Width() - width) / 2, (surface->Get_Height() - height) / 2, width, height);
	movie->StretchRect = movie->InitialRect;

	uint8_t * base = (uint8_t *)surface->Lock();
	if (base != nullptr) {
		int stride = surface->Stride();
		for (int y = 0; y < surface->Get_Height(); y++) {
			memset(base + (size_t)y * stride, 0, (size_t)surface->Get_Width() * surface->Bytes_Per_Pixel());
		}
		surface->Unlock();
	}
}


void ShellMenuClass::Movie_Ensure(char const * name, double seek)
{
	if (Movie != nullptr && MovieName == name) {
		return;
	}

	if (Movie != nullptr) {
		MoviePositions[MovieName] = MovieFrames;
	}
	Movie_Stop();
	MovieName = name;
	MovieLastFrame = 0;

	// A holotable window's feed draws into a surface of its own, so three movies can run at once.
	Surface * const surface = FeedSurface != nullptr ? FeedSurface : AlternateSurface;
	if (!CCFileClass(name).Is_Available() || surface == nullptr) {
		return;
	}

	// A movie with a sound track reformats the primary sound buffer, which cuts the menu music.
	bool muted = Get_Option(OPTION_NO_AUDIO);
	Set_Option(OPTION_NO_AUDIO);
	Movie = Movie_Create(name, surface, Rect(0, 0, 0, 0), Rect(0, 0, 0, 0), 0, false);
	if (!muted) {
		Clear_Option(OPTION_NO_AUDIO);
	}
	if (Movie != nullptr) {
		Shell_Movie_Place(Movie);
	}
	MovieFrames = 0;

	// Each movie resumes where it was cut away from, so the feed plays on rather than restarting.
	// A segment taken from the middle of a movie starts there; otherwise it resumes where it was.
	if (Movie != nullptr && Movie->VQA != nullptr && seek >= 0.0 && Movie->VQA->Get_Total_Frames() > 8) {
		int frame = (int)(Movie->VQA->Get_Total_Frames() * seek);
		Movie->VQA->Seek_To_Frame(frame);
		MovieFrames = frame;
		return;
	}
	auto found = MoviePositions.find(MovieName);
	if (Movie != nullptr && Movie->VQA != nullptr && found != MoviePositions.end() && found->second > 0) {
		Movie->VQA->Seek_To_Frame(found->second);
		MovieFrames = found->second;
	}
}


/*
**	Puts the movie away. With keep_frame the last picture stays, for a feed that goes straight on
**	to another segment or starts the same one again, so there is no empty frame in between.
*/
void ShellMenuClass::Movie_Stop(bool keep_frame)
{
	if (Movie != nullptr) {
		Movie_Destroy(Movie);
		delete Movie;
		Movie = nullptr;
	}
	MovieName.clear();
	if (!keep_frame) {
		MovieHasFrame = false;
		FeedWaiting = false;
	}
}


void ShellMenuClass::Movie_Advance(void)
{
	if (Movie == nullptr) {
		return;
	}

	bool finished = false;
	DWORD now = Feed_Now();
	if (MovieLastFrame == 0) MovieLastFrame = now;

	// A movie that has shown every frame starts again at once, rather than waiting to be noticed
	// standing still on its last one.
	if (Movie->VQA != nullptr && Movie->VQA->Get_Total_Frames() > 0 && MovieFrames >= Movie->VQA->Get_Total_Frames()) {
		std::string name = MovieName;
		Movie_Stop(true);
		MoviePositions[name] = 0;
		Movie_Ensure(name.c_str());
		return;
	}
	if (!Movie_Advance_Frame(Movie, finished)) {
		// The player can stop at the last frame without saying the movie is over, so a feed
		// that has sat still for a second and a half is taken to have ended too.
		if (!finished && GameInFocus && now - MovieLastFrame > 1500) {
			finished = true;
		}
		if (finished) {
			MovieLastFrame = 0;
			std::string name = MovieName;
			Movie_Stop(true);
			MoviePositions[name] = 0;
			Movie_Ensure(name.c_str());
		}
		return;
	}

	MovieFrames++;
	MovieLastFrame = now;

	// A holotable window keeps the frame as decoded, 16 bit: the GPU converts and scales it (decision 18).
	if (HoloNative) {
		Surface * const surface = Movie->DrawSurface != nullptr ? Movie->DrawSurface : AlternateSurface;
		Rect const source = Movie->InitialRect;
		uint8_t const * base = (uint8_t const *)surface->Lock();
		if (base != nullptr && source.Width > 0 && source.Height > 0) {
			int const stride = surface->Stride();
			Native16.resize((size_t)source.Width * source.Height);
			for (int y = 0; y < source.Height; y++) {
				memcpy(Native16.data() + (size_t)y * source.Width, base + (size_t)(source.Y + y) * stride + (size_t)source.X * 2, (size_t)source.Width * 2);
			}
			NativeWidth = source.Width;
			NativeHeight = source.Height;
			NativeIs16 = true;
			MovieHasFrame = true;
		}
		if (base != nullptr) surface->Unlock();
		return;
	}

	// Scale the decoded frame to cover the viewport, the overflow cropped evenly, with bilinear filtering.
	Rect source = Movie->InitialRect;
	int dstwidth = ViewCanvas.Get_Width();
	int dstheight = ViewCanvas.Get_Height();
	MovieFrame.assign((size_t)dstwidth * dstheight, 0xFF000000u | SHELL_BLACK);

	float fit = std::max((float)dstwidth / source.Width, (float)dstheight / source.Height);
	int outwidth = dstwidth;
	int outheight = dstheight;
	int outx = 0;
	int outy = 0;
	float cropx = (source.Width * fit - dstwidth) / 2.0f;
	float cropy = (source.Height * fit - dstheight) / 2.0f;

	uint8_t const * base = (uint8_t const *)AlternateSurface->Lock();
	if (base != nullptr) {
		int stride = AlternateSurface->Stride();
		bool is565 = Shell_Surface_Is_565();
		auto rgb = [is565](uint16_t pixel, int & r, int & g, int & b) {
			if (is565) {
				r = ((pixel >> 11) & 0x1F) << 3; g = ((pixel >> 5) & 0x3F) << 2; b = (pixel & 0x1F) << 3;
			} else {
				r = ((pixel >> 10) & 0x1F) << 3; g = ((pixel >> 5) & 0x1F) << 3; b = (pixel & 0x1F) << 3;
			}
		};

		for (int y = 0; y < outheight; y++) {
			float sy = (y + 0.5f + cropy) / fit - 0.5f;
			int y0 = std::clamp((int)sy, 0, source.Height - 1);
			int y1 = std::min(y0 + 1, source.Height - 1);
			int fy = (int)((sy - y0) * 256.0f);
			fy = std::clamp(fy, 0, 256);
			uint16_t const * row0 = (uint16_t const *)(base + (size_t)(source.Y + y0) * stride) + source.X;
			uint16_t const * row1 = (uint16_t const *)(base + (size_t)(source.Y + y1) * stride) + source.X;
			uint32_t * target = MovieFrame.data() + (size_t)(outy + y) * dstwidth + outx;

			for (int x = 0; x < outwidth; x++) {
				float sx = (x + 0.5f + cropx) / fit - 0.5f;
				int x0 = std::clamp((int)sx, 0, source.Width - 1);
				int x1 = std::min(x0 + 1, source.Width - 1);
				int fx = std::clamp((int)((sx - x0) * 256.0f), 0, 256);

				int r[4], g[4], b[4];
				rgb(row0[x0], r[0], g[0], b[0]);
				rgb(row0[x1], r[1], g[1], b[1]);
				rgb(row1[x0], r[2], g[2], b[2]);
				rgb(row1[x1], r[3], g[3], b[3]);
				auto mix = [fx, fy](int const * c) {
					int top = c[0] * (256 - fx) + c[1] * fx;
					int bottom = c[2] * (256 - fx) + c[3] * fx;
					return((top * (256 - fy) + bottom * fy) >> 16);
				};
				target[x] = 0xFF000000u | (mix(r) << 16) | (mix(g) << 8) | mix(b);
			}
		}
		AlternateSurface->Unlock();
		MovieHasFrame = true;
	}

}


namespace {

unsigned Feed_Random(void)
{
	static std::mt19937 _random((unsigned)GetTickCount());
	return((unsigned)_random());
}

// Every MP4 under a folder, subfolders included.
void Scan_Videos(std::wstring const & folder, std::vector<std::wstring> & found)
{
	WIN32_FIND_DATAW data;
	HANDLE handle = FindFirstFileW((folder + L"\\*").c_str(), &data);
	if (handle == INVALID_HANDLE_VALUE) return;
	do {
		std::wstring name = data.cFileName;
		if (name == L"." || name == L"..") continue;
		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			Scan_Videos(folder + L"\\" + name, found);
		} else if (name.size() > 4 && _wcsicmp(name.c_str() + name.size() - 4, L".mp4") == 0 && (data.nFileSizeHigh != 0 || data.nFileSizeLow > 0)) {
			found.push_back(folder + L"\\" + name);
		}
	} while (FindNextFileW(handle, &data));
	FindClose(handle);
}

}


// The campaign tile's and page's feed: stretches from the middle of the four campaign openers
// (Tiberian Sun GDI, Tiberian Sun Nod, Firestorm GDI, Firestorm Nod), a few seconds each, in
// turn. Once the player moves onto a campaign entry the feed shows only that campaign's opener;
// the focus the page opens with does not count. The openers play from the VQA files.
void ShellMenuClass::Draw_Campaign_Frame(ShellCanvasClass & canvas, float t)
{
	ShellItemType const * focused = nullptr;
	if (Page == PAGE_CAMPAIGN && CampaignPicked && Focus >= 0 && Focus < (int)Items.size() && Items[Focus].Action == ACT_CAMPAIGN) {
		focused = &Items[Focus];
	}
	char const * title = "CAMPAIGN " DOT " INTRO FEED";
	if (focused != nullptr) {
		title = focused->Preview == PREVIEW_CAMPAIGN_FS ? "INTRO FEED " DOT " FIRESTORM" : "INTRO FEED " DOT " TIBERIAN SUN";
	}

	std::vector<std::string> names;
	std::vector<char const *> logos;
	auto add = [&](int faction, bool expansion, char const * name, char const * logo) {
		if (focused != nullptr && (focused->Faction != faction || (focused->Preview == PREVIEW_CAMPAIGN_FS) != expansion)) {
			return;
		}
		if (name != nullptr && name[0] != '\0') {
			names.push_back(name);
			logos.push_back(logo);
		}
	};
	// Only the campaigns' main openers are used. The mission briefing movies (the *_SB clips, the
	// Core Defender one among them) are low in resolution and belong on the briefing screen.
	add(0, false, Side_Intro(0), "GDI.PNG");
	add(1, false, Side_Intro(1), "NOD.PNG");
	add(0, true, "FSGDIINT.VQA", "GDI.PNG");
	// Firestorm's Nod campaign has no intro of its own: its first movie opens it.
	add(1, true, "FSNODM01.VQA", "NOD.PNG");

	std::vector<char const *> pointers;
	for (std::string const & name : names) pointers.push_back(name.c_str());
	Draw_Movie_Feed(canvas, t, pointers.data(), logos.data(), (int)pointers.size(), title, true);
}


void ShellMenuClass::Draw_Movie_Feed(ShellCanvasClass & canvas, float t, char const * const * names, char const * const * logos, int count, char const * title, bool middle)
{
	DWORD now = Feed_Now();

	// Movies missing from this install drop out of the rotation.
	std::vector<int> available;
	for (int index = 0; index < count; index++) {
		if (names[index] != nullptr && CCFileClass(names[index]).Is_Available()) {
			available.push_back(index);
		}
	}
	bool cycle = available.size() > 1 || (middle && !available.empty());

	int active = -1;
	for (int index : available) {
		if (!MovieName.empty() && stricmp(MovieName.c_str(), names[index]) == 0) active = index;
	}

	if (available.empty()) {
		active = 0;
		Movie_Ensure(names[0]);
	} else if (active < 0 || (cycle && SegmentStart != 0 && (now - SegmentStart >= SegmentLength || CutNow))) {
		// The next segment is from another movie than the last one where there is another.
		std::vector<int> choices;
		for (int index : available) {
			if (index != active || available.size() == 1) choices.push_back(index);
		}
		// The movie shown longest ago comes next so each gets its turn; those not shown yet go in random order.
		auto age = [&](int index) -> DWORD {
			auto found = MovieShownAt.find(names[index]);
			return(found == MovieShownAt.end() ? 0xFFFFFFFFu : now - found->second);
		};
		DWORD oldest = 0;
		for (int index : choices) oldest = std::max(oldest, age(index));
		std::erase_if(choices, [&](int index) {return(age(index) != oldest);});
		int pick = choices[Feed_Random() % choices.size()];
		MovieShownAt[names[pick]] = now;
		if (MovieHasFrame) {
			Feed_Start_Noise(now);
			FeedWaiting = true;
		}
		CutNow = false;
		DullRun = 0;
		Movie_Stop(true);
		active = pick;
		Movie_Ensure(names[pick], -1.0);
		SegmentStart = now;
		SegmentLength = cycle ? SHELL_FEED_CUT_MIN_MS + Feed_Random() % (SHELL_FEED_CUT_MAX_MS - SHELL_FEED_CUT_MIN_MS + 1) : 0;
	}
	int framesbefore = MovieFrames;
	Movie_Advance();
	if (MovieFrames != framesbefore) {
		FeedWaiting = false;
		if (cycle && HoloNative && !HoloFeedMode) {
			Feed_Note_Dull(Shell_Frame_Is_Dull_16(Native16.data(), NativeWidth, NativeWidth, NativeHeight, !Shell_Surface_Is_565()));
		} else if (cycle && !HoloFeedMode) {
			Feed_Watch(MovieFrame, canvas.Get_Width(), canvas.Get_Height());
		}
	}

	Feed_Finish(canvas, t, title, logos != nullptr && active >= 0 ? logos[active] : nullptr, MovieFrames / 15, names[active >= 0 ? active : 0], Movie == nullptr);
}


/*
**	The skirmish feed: stretches of eight to fifteen seconds from random places in the upscaled
**	cutscenes, one file after another and never the same file twice running. The decoding is on
**	a thread of its own. Returns false when there is nothing to play, so the caller can use
**	the movie it had before.
*/
bool ShellMenuClass::Draw_Upscaled_Feed(ShellCanvasClass & canvas, float t, char const * title, bool tour)
{
	uint64_t const feed_gen = _VideoFeedGeneration.load(std::memory_order_acquire);
	if (VideoFeedGen != feed_gen) {
		VideoFeedGen = feed_gen;
		this->UpscaleFiles.clear();
		UpscaleScanned = false;
		this->UpscaleLast = -1;
		TourFiles.clear();
		TourScanned = false;
		TourLast = -1;
		VideoActive = false;
		MovieHasFrame = false;
		Video_Stop();
	}
	std::vector<std::wstring> & UpscaleFiles = tour ? TourFiles : this->UpscaleFiles;
	int & UpscaleLast = tour ? TourLast : this->UpscaleLast;
	if (tour && !TourScanned) {
		TourScanned = true;
		static char const * const names[] = {"GDI_FLAG_starlight.mp4", "GENWIN01_starlight.mp4"};
		auto try_folder = [&](std::string const & folder) {
			for (char const * name : names) {
				std::string path = folder + "\\" + name;
				int length = MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, nullptr, 0);
				if (length <= 1) continue;
				std::wstring wide((size_t)length, L'\0');
				MultiByteToWideChar(CP_ACP, 0, path.c_str(), -1, &wide[0], length);
				wide.resize((size_t)length - 1);
				DWORD attributes = GetFileAttributesW(wide.c_str());
				if (attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY)) TourFiles.push_back(wide);
			}
		};
		try_folder(Game_Path("cutscenes\\_Upscale"));
		if (TourFiles.empty() && !Data_Directory_Name().empty()) {
			try_folder(Data_Directory_Name() + "cutscenes\\_Upscale");
		}
		if (TourFiles.empty()) {
			std::string const ext_dir = CutscenePath::Active_External_Dir();
			if (!ext_dir.empty()) {
				for (std::string const & dir : CutscenePath::External_Upscale_Dirs(ext_dir)) {
					try_folder(dir);
					if (!TourFiles.empty()) break;
				}
			}
		}
		DebugString("Shell menu: %d tour feed movies\n", (int)TourFiles.size());
	}
	if (!tour && !UpscaleScanned) {
		UpscaleScanned = true;
		auto scan_folder = [&](std::string const & folder) {
			int length = MultiByteToWideChar(CP_ACP, 0, folder.c_str(), -1, nullptr, 0);
			if (length <= 1) return;
			std::wstring wide((size_t)length, L'\0');
			MultiByteToWideChar(CP_ACP, 0, folder.c_str(), -1, &wide[0], length);
			wide.resize((size_t)length - 1);
			Scan_Videos(wide, UpscaleFiles);
		};
		scan_folder(Game_Path("cutscenes\\_Upscale"));
		if (UpscaleFiles.empty() && !Data_Directory_Name().empty()) {
			scan_folder(Data_Directory_Name() + "cutscenes\\_Upscale");
		}
		if (UpscaleFiles.empty()) {
			std::string const ext_dir = CutscenePath::Active_External_Dir();
			if (!ext_dir.empty()) {
				for (std::string const & dir : CutscenePath::External_Upscale_Dirs(ext_dir)) {
					scan_folder(dir);
					if (!UpscaleFiles.empty()) break;
				}
			}
		}
		if (!UpscaleFiles.empty()) {
			// The tour page's two movies sit in the same folder and belong to that page alone, as
			// would upscaled copies of the campaign page's four openers.
			static wchar_t const * const tour_only[] = {L"\\GDI_FLAG_starlight.mp4", L"\\GENWIN01_starlight.mp4",
				L"\\INTRO_starlight.mp4", L"\\INTR0_starlight.mp4", L"\\INTR1_starlight.mp4", L"\\FSGDIINT_starlight.mp4", L"\\FSNODM01_starlight.mp4"};
			std::erase_if(UpscaleFiles, [](std::wstring const & file) {
				for (wchar_t const * name : tour_only) {
					size_t const length = wcslen(name);
					if (file.size() >= length && _wcsicmp(file.c_str() + file.size() - length, name) == 0) {
						return(true);
					}
				}
				return(false);
			});
		}
		DebugString("Shell menu: %d upscaled cutscenes for the skirmish feed\n", (int)UpscaleFiles.size());
	}
	if (UpscaleFiles.empty() || (!HoloNative && (canvas.Get_Width() <= 0 || canvas.Get_Height() <= 0))) {
		return(false);
	}
	if (Video == nullptr) {
		Video = new ShellVideoClass;
	}

	DWORD now = Feed_Now();
	bool broken = VideoActive && (Video->Failed() || (!Video->Started() && now - VideoStart > 6000));
	if (broken) {
		// A file that will not open or decode is left out for good.
		if (UpscaleLast >= 0 && UpscaleLast < (int)UpscaleFiles.size()) {
			UpscaleFiles.erase(UpscaleFiles.begin() + UpscaleLast);
		}
		UpscaleLast = -1;
		VideoActive = false;
		if (UpscaleFiles.empty()) {
			Video_Stop();
			return(false);
		}
	}

	if (!VideoActive || now - VideoStart >= VideoLength || CutNow) {
		int pick = (int)(Feed_Random() % UpscaleFiles.size());
		if (UpscaleFiles.size() > 1) {
			while (pick == UpscaleLast) pick = (int)(Feed_Random() % UpscaleFiles.size());
		}
		if (MovieHasFrame) {
			Feed_Start_Noise(now);
			FeedWaiting = true;
		}
		CutNow = false;
		DullRun = 0;
		UpscaleLast = pick;
		VideoActive = true;
		VideoStart = now;
		VideoLength = SHELL_FEED_CUT_MIN_MS + Feed_Random() % (SHELL_FEED_CUT_MAX_MS - SHELL_FEED_CUT_MIN_MS + 1);
		// A holotable window takes the file's own size and lets the GPU crop and scale it; start at 0 with no seek probe.
		Video->Play(UpscaleFiles[pick], 0.0, 0.0, VideoLength / 1000.0, HoloNative ? 0 : canvas.Get_Width(), HoloNative ? 0 : canvas.Get_Height());
	}

	if (HoloNative) {
		int width = 0;
		int height = 0;
		bool bt709 = true;
		bool full = false;
		if (Video->Fetch_Nv12(NativePlanes, width, height, bt709, full) && width > 0 && height > 0 && NativePlanes.size() == (size_t)width * height * 3 / 2) {
			MovieHasFrame = true;
			FeedWaiting = false;
			MovieFrames++;
			NativeWidth = width;
			NativeHeight = height;
			NativeIs16 = false;
			NativeBt709 = bt709;
			NativeFull = full;
			Feed_Note_Dull(Shell_Frame_Is_Dull_Luma(NativePlanes.data(), width, width, height, full));
		}
	} else if (Video->Fetch(MovieFrame)) {
		MovieHasFrame = true;
		FeedWaiting = false;
		MovieFrames++;
		Feed_Watch(MovieFrame, canvas.Get_Width(), canvas.Get_Height());
	}
	Feed_Finish(canvas, t, title, nullptr, (int)((now - VideoStart) / 1000), "", false);
	return(true);
}


void ShellMenuClass::Video_Stop(void)
{
	if (Video != nullptr) {
		delete Video;
		Video = nullptr;
		MovieHasFrame = false;
	}
	FeedWaiting = false;
	VideoActive = false;
}


void ShellMenuClass::Feed_Start_Noise(DWORD now)
{
	NoiseStart = now;
	NoiseUntil =now + SHELL_FEED_NOISE_MIN_MS + Feed_Random() % (SHELL_FEED_NOISE_MAX_MS - SHELL_FEED_NOISE_MIN_MS + 1);
}


/*
**	Black pictures are not kept: a stretch that has been black for a number of frames in a row is
**	cut short, to another place. After a few cuts in a row for black the feed lets it be.
*/
void ShellMenuClass::Feed_Watch(std::vector<uint32_t> const & frame, int width, int height)
{
	if (frame.size() != (size_t)width * height) return;
	Feed_Note_Dull(Shell_Frame_Is_Dull(frame.data(), width, height));
}


void ShellMenuClass::Feed_Note_Dull(bool dull)
{
	if (!dull) {
		DullRun = 0;
		DullCuts = 0;
		return;
	}
	DullRun++;
	if (DullRun >= SHELL_FEED_DULL_FRAMES && DullCuts < SHELL_FEED_DULL_MAX_CUTS) {
		DullCuts++;
		CutNow = true;
	}
}


/*
**	A burst of analog static over the whole feed, grains of a few pixels, with bands torn sideways
**	across it. It is taken from a buffer made once, a different place in it every frame.
*/
void ShellMenuClass::Feed_Noise(ShellCanvasClass & canvas)
{
	int width = canvas.Get_Width();
	int height = canvas.Get_Height();
	if (width <= 0 || height <= 0) return;
	if (NoiseWidth != width || NoiseBuffer.empty()) {
		NoiseWidth = width;
		NoiseBuffer.assign((size_t)width * SHELL_FEED_NOISE_ROWS, 0xFF000000u);
		uint32_t state = 0x9E3779B9u ^ GetTickCount();
		for (int y = 0; y < SHELL_FEED_NOISE_ROWS; y++) {
			uint32_t * row = NoiseBuffer.data() + (size_t)y * width;
			for (int x = 0; x < width; x += SHELL_FEED_NOISE_CELL) {
				state ^= state << 13;
				state ^= state >> 17;
				state ^= state << 5;
				uint32_t grey = (state >> 8) & 0xFF;
				grey = 24 + grey * 200 / 255;
				uint32_t pixel = 0xFF000000u | (grey << 16) | (grey << 8) | grey;
				for (int cell = 0; cell < SHELL_FEED_NOISE_CELL && x + cell < width; cell++) row[x + cell] = pixel;
			}
		}
	}

	uint32_t * pixels = canvas.Get_Pixels();
	unsigned seed = Feed_Random();
	int rowstart = (int)(seed % SHELL_FEED_NOISE_ROWS);
	int shift = (int)((seed >> 8) % (unsigned)width);
	for (int y = 0; y < height; y++) {
		uint32_t const * source = NoiseBuffer.data() + (size_t)((y + rowstart) % SHELL_FEED_NOISE_ROWS) * width;
		uint32_t * target = pixels + (size_t)y * width;
		memcpy(target, source + shift, (size_t)(width - shift) * sizeof(uint32_t));
		if (shift > 0) memcpy(target + (width - shift), source, (size_t)shift * sizeof(uint32_t));
	}

	// The tears: a few bands pushed sideways and brightened.
	for (int tear = 0; tear < SHELL_FEED_NOISE_TEARS; tear++) {
		int top = (int)(Feed_Random() % (unsigned)height);
		int band = 3 + (int)(Feed_Random() % 22);
		int offset = 1 + (int)(Feed_Random() % (unsigned)(width / 3 + 1));
		for (int y = top; y < top + band && y < height; y++) {
			uint32_t * row = pixels + (size_t)y * width;
			std::rotate(row, row + offset % width, row + width);
			for (int x = 0; x < width; x++) {
				uint32_t pixel = row[x];
				uint32_t r = std::min(255u, ((pixel >> 16) & 0xFF) + 70u);
				uint32_t g = std::min(255u, ((pixel >> 8) & 0xFF) + 70u);
				uint32_t b = std::min(255u, (pixel & 0xFF) + 70u);
				row[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
			}
		}
	}
}


/*
**	The cut for a player who has Menu video static on Reduced: the picture is dimmed and brought
**	back to full over SHELL_FEED_DIP_MS, one steady fade with no flicker.
*/
void ShellMenuClass::Feed_Dip(ShellCanvasClass & canvas, DWORD elapsed)
{
	int const width = canvas.Get_Width();
	int const height = canvas.Get_Height();
	if (width <= 0 || height <= 0) return;
	uint32_t const scale = (uint32_t)(SHELL_FEED_DIP_FLOOR + (256 - SHELL_FEED_DIP_FLOOR) * (int)std::min(elapsed, SHELL_FEED_DIP_MS) / (int)SHELL_FEED_DIP_MS);
	uint32_t * pixels = canvas.Get_Pixels();
	for (size_t index = 0, count = (size_t)width * height; index < count; index++) {
		uint32_t const pixel = pixels[index];
		uint32_t const rb = (((pixel & 0x00FF00FFu) * scale) >> 8) & 0x00FF00FFu;
		uint32_t const g = (((pixel & 0x0000FF00u) * scale) >> 8) & 0x0000FF00u;
		pixels[index] = 0xFF000000u | rb | g;
	}
}


} // namespace

/// <summary>
/// Works out the scanline scale of every row (out of 256) of a picture height rows tall on a
/// screen screenheight rows tall. Shared by the menu feeds and the in-mission transmission.
/// </summary>
void Shell_Scanline_Rows(std::vector<uint16_t> & rows, int height, int screenheight)
{
	int pitch = std::max(2, (int)((float)SHELL_FEED_SCAN_PITCH * (screenheight > 0 ? screenheight : 2160) / 2160.0f + 0.5f));
	rows.assign((size_t)std::max(height, 0), 256);
	for (int y = 0; y < height; y++) {
		float edge = (float)y / (height > 1 ? height - 1 : 1);
		float swell = 0.5f - 0.5f * cosf(edge * 6.2831853f);
		int scale = 256 - (int)((1.0f - swell) * SHELL_FEED_SCAN_SWELL);
		if (y % pitch == 0) scale = scale * (256 - SHELL_FEED_SCAN_ALPHA) / 256;
		rows[(size_t)y] = (uint16_t)scale;
	}
}

namespace {


/*
**	Thin dark lines across the picture, one in every few rows, hide what a small movie looks like
**	made large. The scale of every row is worked out once for the size of the feed.
*/
void ShellMenuClass::Feed_Scanlines(ShellCanvasClass & canvas)
{
	if (!Options.MenuScanlines) {
		return;
	}
	int width = canvas.Get_Width();
	int height = canvas.Get_Height();
	if (width <= 0 || height <= 0) {
		return;
	}
	if (ScanHeight != height || ScanPitch == 0) {
		ScanHeight = height;
		ScanPitch = 1;
		Shell_Scanline_Rows(ScanRows, height, ScreenHeight);
	}
	uint32_t * pixels = canvas.Get_Pixels();
	for (int y = 0; y < height; y++) {
		uint32_t scale = ScanRows[(size_t)y];
		if (scale >= 256) continue;
		uint32_t * row = pixels + (size_t)y * width;
		for (int x = 0; x < width; x++) {
			uint32_t pixel = row[x];
			uint32_t rb = (((pixel & 0x00FF00FFu) * scale) >> 8) & 0x00FF00FFu;
			uint32_t g = (((pixel & 0x0000FF00u) * scale) >> 8) & 0x0000FF00u;
			row[x] = 0xFF000000u | rb | g;
		}
	}
}


/*
**	The part of a feed every kind shares: the newest picture, with the noise of a cut over it for
**	a moment after one, and the logo and the readouts over that.
*/
void ShellMenuClass::Feed_Finish(ShellCanvasClass & canvas, float t, char const * title, char const * logo, int seconds, char const * name, bool unavailable)
{
	DWORD now = Feed_Now();
	// A holotable window: the picture stays as decoded and the GPU draws it; only the cut's effect and the
	// logo are noted here (Holo_Feeds draws them over the window).
	if (HoloNative) {
		HoloPicture = HoloPictureType();
		HoloPicture.Logo = logo;
		// The movie is not on this install: the stand-in picture with FEED UNAVAILABLE and its name, as before.
		if (!MovieHasFrame && unavailable) {
			HoloPicture.Canvas = true;
			if (HoloWindowSeen) {
				canvas.Clear(SHELL_PANEL);
				Draw_Iso_Field(canvas, t);
				canvas.Text(VIEW_X + VIEW_W / 2.0f, VIEW_Y + VIEW_H / 2.0f - 40.0f, "FEED UNAVAILABLE", SHELL_FONT_DISPLAY, 40.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.1f);
				canvas.Text(VIEW_X + VIEW_W / 2.0f, VIEW_Y + VIEW_H / 2.0f + 30.0f, name, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
			}
			return;
		}
		if (MovieHasFrame && Options.MenuNoise) {
			DWORD const elapsed = now - NoiseStart;
			if (AccessOptions.MenuStaticReduced) {
				if (elapsed < SHELL_FEED_DIP_MS) {
					HoloPicture.Dip = SHELL_FEED_DIP_FLOOR + (256 - SHELL_FEED_DIP_FLOOR) * (int)std::min(elapsed, SHELL_FEED_DIP_MS) / (int)SHELL_FEED_DIP_MS;
				}
			} else if ((int)(NoiseUntil - now) > 0 || (FeedWaiting && elapsed < SHELL_FEED_WAIT_STATIC_MS)) {
				HoloPicture.Noise = true;
			}
		}
		return;
	}
	size_t pixels = (size_t)canvas.Get_Width() * canvas.Get_Height();
	if (MovieHasFrame && MovieFrame.size() == pixels) {
		memcpy(canvas.Get_Pixels(), MovieFrame.data(), pixels * sizeof(uint32_t));

		bool effects = false;
		if (Options.MenuNoise) {
			DWORD const elapsed = now - NoiseStart;
			if (AccessOptions.MenuStaticReduced) {
				if (elapsed < SHELL_FEED_DIP_MS) {
					Feed_Dip(canvas, elapsed);
					effects = true;
				}
			} else if ((int)(NoiseUntil - now) > 0 || (FeedWaiting && elapsed < SHELL_FEED_WAIT_STATIC_MS)) {
				Feed_Noise(canvas);
				effects = true;
			}
		}
		(void)effects;
		if (!HoloFeedMode) Feed_Scanlines(canvas);
	} else {
		canvas.Clear(SHELL_PANEL);
		Draw_Iso_Field(canvas, t);
		if (unavailable) {
			canvas.Text(VIEW_X + VIEW_W / 2.0f, VIEW_Y + VIEW_H / 2.0f - 40.0f, "FEED UNAVAILABLE", SHELL_FONT_DISPLAY, 40.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.1f);
			canvas.Text(VIEW_X + VIEW_W / 2.0f, VIEW_Y + VIEW_H / 2.0f + 30.0f, name, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
		}
	}

	if (logo != nullptr) {
		int width = 0;
		int height = 0;
		if (Shell_Image_Size(logo, width, height) && width > 0 && height > 0) {
			float box = 150.0f;
			float scale = std::min(box / width, box / height);
			canvas.Draw_Image(logo, VIEW_X + VIEW_W - 72.0f - width * scale, VIEW_Y + 140.0f, width * scale, height * scale, 220);
		}
	}

	// On the holotable the viewport's label, timecode and chips are the page's own.
	(void)seconds;
	if (HoloFeedMode) return;
	View_Chrome(canvas, title, nullptr, nullptr);
}


/*
**	Applies the same CRT transmission monitor feel (scanlines, rolling phosphor sweep, subtle
**	channel-lock static on switch, edge vignette, and broadcast telemetry stamp) to the
**	non-video preview panes (options 04..07) so they read cohesively as live passive feeds
**	alongside the rotating video transmissions on options 01..03 and 08.
*/
void ShellMenuClass::Feed_Transmission_Overlay(ShellCanvasClass & canvas, float t, char const * channel_label)
{
	canvas.Set_Clip(VIEW_X, VIEW_Y, VIEW_W, VIEW_H);

	// Subtle CRT phosphor edge shading & corner bezel framing.
	canvas.Fill(VIEW_X, VIEW_Y, VIEW_W, 40.0f, SHELL_BLACK, 48);
	canvas.Fill(VIEW_X, VIEW_Y + VIEW_H - 44.0f, VIEW_W, 44.0f, SHELL_BLACK, 56);
	canvas.Fill(VIEW_X, VIEW_Y, 28.0f, VIEW_H, SHELL_BLACK, 38);
	canvas.Fill(VIEW_X + VIEW_W - 28.0f, VIEW_Y, 28.0f, VIEW_H, SHELL_BLACK, 38);

	// Slow rolling monitor refresh bar + faint secondary trace.
	float const sweep_y = VIEW_Y + std::fmod(t * 165.0f, VIEW_H);
	canvas.Fill(VIEW_X, sweep_y - 14.0f, VIEW_W, 28.0f, 0x8CE0FF, 8);
	canvas.Fill(VIEW_X, sweep_y, VIEW_W, 2.5f, SHELL_WHITE, 26);

	// Brief channel-lock horizontal static bars right after switching to this menu item.
	if (!AccessOptions.MenuStaticReduced && t >= 0.0f && t < 0.22f) {
		float const fade = 1.0f - (t / 0.22f);
		unsigned seed = (unsigned)(t * 120.0f) * 2654435761u + 0x51A7u;
		for (int b = 0; b < 7; b++) {
			seed = seed * 1664525u + 1013904223u;
			float const by = VIEW_Y + (float)(seed % (unsigned)VIEW_H);
			float const bh = 3.0f + (float)((seed >> 16) % 10u);
			canvas.Fill(VIEW_X, by, VIEW_W, bh, SHELL_WHITE, (int)(52.0f * fade));
		}
		canvas.Fill(VIEW_X, VIEW_Y, VIEW_W, VIEW_H, 0x0A1016, (int)(65.0f * fade));
	}

	// Passive broadcast badge at bottom-center so monitor feeds clearly read as non-interactive.
	int const secs = std::max(0, (int)t);
	char stamp[96];
	snprintf(stamp, sizeof(stamp), "%s  " DOT "  LIVE FEED  T+%02d:%02d", channel_label, secs / 60, secs % 60);
	float const sw = canvas.Measure(stamp, SHELL_FONT_MONO, 18.0f, 0.14f) + 40.0f;
	float const sx = VIEW_X + (VIEW_W - sw) * 0.5f;
	float const sy = VIEW_Y + VIEW_H - 46.0f;
	canvas.Fill(sx, sy, sw, 30.0f, SHELL_BLACK, 185);
	canvas.Frame(sx, sy, sw, 30.0f, 1.5f, SHELL_RULE2, 160);
	bool const blink = std::fmod(t, 1.4f) < 0.9f;
	canvas.Ellipse(sx + 16.0f, sy + 15.0f, 4.5f, 4.5f, blink ? SHELL_RED : SHELL_RULE2);
	canvas.Text(sx + 30.0f, sy + 6.0f, stamp, SHELL_FONT_MONO, 18.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.12f);

	canvas.Clear_Clip();
	canvas.Sync();

	// Apply the exact same CRT scanlines used by the rotating video feeds.
	Feed_Scanlines(canvas);
}


//---------------------------------------------------------------------------------------
// Statistics: the active profile's service record at a glance
//---------------------------------------------------------------------------------------

namespace {

unsigned Stats_Result_Color(int result)
{
	switch (result) {
		case STATS_WIN: return(SHELL_GREEN);
		case STATS_LOSS: return(SHELL_RED);
		case STATS_ABORT: return(SHELL_MUTED);
	}
	return(SHELL_BLUE);
}

}


void ShellMenuClass::Draw_Stats_Base(ShellCanvasClass & canvas)
{
	std::string profile = Profiles.Name();
	Upper(profile);
	if (profile.size() > 24) profile.resize(24);
	View_Chrome(canvas, "STATISTICS", profile.c_str(), nullptr);

	PlayStatsTotalsType const & all = Record.Totals[STATS_ALL];
	bool any = all.Played > 0;

	// The win rate as a ring, the figure at its centre.
	float cx = VIEW_X + 560.0f;
	float cy = VIEW_Y + 600.0f;
	float r = 300.0f;
	canvas.Ellipse_Outline(cx, cy, r, r, 3.0f, SHELL_RULE2);
	canvas.Ellipse_Outline(cx, cy, r - 40.0f, r - 40.0f, 2.0f, SHELL_RULE);
	int rate = all.Win_Rate();
	if (rate > 0) {
		canvas.Arc(cx, cy, r - 20.0f, r - 20.0f, -90.0f, 360.0f * rate / 100.0f, 28.0f, SHELL_GREEN);
	}
	char text[64];
	if (rate >= 0) {
		snprintf(text, sizeof(text), "%d%%", rate);
	} else {
		strcpy(text, EN_DASH);
	}
	canvas.Text(cx, cy - 70.0f, text, SHELL_FONT_DISPLAY, 96.0f, any ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_CENTER);
	canvas.Text(cx, cy + 58.0f, "WIN RATE", SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.16f);
	if (any) {
		snprintf(text, sizeof(text), "%d GAMES " DOT " %d " EN_DASH " %d", all.Played, all.Wins, all.Losses);
	} else {
		strcpy(text, "NO ENGAGEMENTS ON RECORD");
	}
	canvas.Text(cx, cy + r + 50.0f, text, SHELL_FONT_MONO, 24.0f, any ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);

	// Each kind of play, with its results as one bar.
	float rx = VIEW_X + 1100.0f;
	float rw = VIEW_W - 1100.0f - 72.0f;
	float ry = VIEW_Y + 200.0f;
	for (int category = STATS_CAMPAIGN; category < STATS_CATEGORY_COUNT; category++) {
		PlayStatsTotalsType const & totals = Record.Totals[category];
		canvas.Fill(rx, ry, rw, 2.0f, SHELL_RULE);
		canvas.Text(rx, ry + 26.0f, Play_Stats_Category_Name(category), SHELL_FONT_DISPLAY, 34.0f, totals.Played > 0 ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_LEFT, 0.08f);
		snprintf(text, sizeof(text), totals.Played == 1 ? "%d GAME" : "%d GAMES", totals.Played);
		canvas.Text(rx + rw, ry + 32.0f, text, SHELL_FONT_MONO, 24.0f, totals.Played > 0 ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);

		float by = ry + 92.0f;
		canvas.Fill(rx, by, rw, 14.0f, SHELL_BLACK);
		if (totals.Played > 0) {
			int counts[STATS_RESULT_COUNT] = {totals.Wins, totals.Losses, totals.Aborts, totals.Disconnects};
			float at = rx;
			for (int result = 0; result < STATS_RESULT_COUNT; result++) {
				float part = rw * counts[result] / totals.Played;
				canvas.Fill(at, by, part, 14.0f, Stats_Result_Color(result));
				at += part;
			}
			int hours = totals.Seconds / 3600;
			snprintf(text, sizeof(text), "W %d " DOT " L %d " DOT " %dH %02dM", totals.Wins, totals.Losses, hours, totals.Seconds / 60 % 60);
		} else {
			strcpy(text, "NO GAMES YET");
		}
		canvas.Text(rx, by + 30.0f, text, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
		ry += 196.0f;
	}

	// The last twenty results, oldest first.
	float sy = VIEW_Y + VIEW_H - 150.0f;
	canvas.Text(VIEW_X + 72.0f, sy + 6.0f, "LAST 20", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.16f);
	int shown = std::min((int)Record.History.size(), 20);
	for (int index = 0; index < 20; index++) {
		float x = VIEW_X + 260.0f + index * 52.0f;
		int at = shown - 20 + index;
		if (at >= 0) {
			canvas.Fill(x, sy, 36.0f, 36.0f, Stats_Result_Color(Record.History[shown - 1 - at].Result));
		} else {
			canvas.Frame(x, sy, 36.0f, 36.0f, 2.0f, SHELL_RULE);
		}
	}
}


void ShellMenuClass::Draw_Stats_Frame(ShellCanvasClass & canvas, float t)
{
	// A sweep circles the ring, as a readout taking its measure.
	float cx = VIEW_X + 560.0f;
	float cy = VIEW_Y + 600.0f;
	float angle = std::fmod(t * 60.0f, 360.0f);
	canvas.Arc(cx, cy, 300.0f, 300.0f, angle - 90.0f, 14.0f, 8.0f, SHELL_WHITE);

	// The newest result pulses.
	if (!Record.History.empty()) {
		int shown = std::min((int)Record.History.size(), 20);
		float x = VIEW_X + 260.0f + (20 - 1) * 52.0f;
		float sy = VIEW_Y + VIEW_H - 150.0f;
		float pulse = 0.5f + 0.5f * std::sin(t * 4.0f);
		canvas.Frame(x - 6.0f, sy - 6.0f, 48.0f, 48.0f, 3.0f, SHELL_WHITE, (int)(80 + 175 * pulse));
		(void)shown;
	}
}


void ShellMenuClass::Draw_Achievements_Base(ShellCanvasClass & canvas)
{
	std::string profile = Profiles.Name();
	Upper(profile);
	if (profile.size() > 24) profile.resize(24);
	View_Chrome(canvas, "ACHIEVEMENTS", profile.c_str(), nullptr);

	Achievements_Refresh();
	int const total = Achievements_Count();
	int const unlocked = Achievements_Unlocked_Count();
	char text[64];

	// The whole catalog as a ring, the count at its centre.
	float const cx = VIEW_X + 560.0f;
	float const cy = VIEW_Y + 500.0f;
	float const r = 260.0f;
	canvas.Ellipse_Outline(cx, cy, r, r, 3.0f, SHELL_RULE2);
	canvas.Ellipse_Outline(cx, cy, r - 40.0f, r - 40.0f, 2.0f, SHELL_RULE);
	if (unlocked > 0 && total > 0) {
		canvas.Arc(cx, cy, r - 20.0f, r - 20.0f, -90.0f, 360.0f * unlocked / total, 28.0f, SHELL_GREEN);
	}
	snprintf(text, sizeof(text), "%d / %d", unlocked, total);
	canvas.Text(cx, cy - 60.0f, text, SHELL_FONT_DISPLAY, 80.0f, unlocked > 0 ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_CENTER);
	canvas.Text(cx, cy + 48.0f, total > 0 ? "UNLOCKED" : "NO CATALOG", SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.16f);

	// The three earned most recently, newest first.
	std::vector<int> earned;
	for (int index = 0; index < total; index++) {
		if (Achievements_Progress(index).Unlocked) earned.push_back(index);
	}
	std::stable_sort(earned.begin(), earned.end(), [](int a, int b) {
		return(Achievements_Progress(a).Date > Achievements_Progress(b).Date);
	});
	float const lx = VIEW_X + 72.0f;
	float const lw = 1040.0f - 72.0f;
	float ly = VIEW_Y + 830.0f;
	canvas.Text(lx, ly, "LATEST", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.16f);
	ly += 50.0f;
	if (earned.empty()) {
		canvas.Text(lx, ly + 20.0f, "NOTHING EARNED YET", SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.12f);
	}
	for (int row = 0; row < (int)earned.size() && row < 3; row++) {
		AchievementDefType const * def = Achievements_Def(earned[row]);
		if (def == nullptr) continue;
		Shell_Draw_Achievement_Badge(canvas, earned[row], lx + 32.0f, ly + 40.0f, 32.0f);
		float size = 30.0f;
		std::string name = Shell_Achievement_Fit(canvas, def->Name.c_str(), SHELL_FONT_DISPLAY, size, 20.0f, lw - 88.0f);
		canvas.Text(lx + 88.0f, ly + 4.0f, name.c_str(), SHELL_FONT_DISPLAY, size, SHELL_WHITE);
		std::string date = Achievements_Progress(earned[row]).Date;
		std::string line = std::string(Achievements_Tier_Name(def->Tier)) + "  " DOT "  " + (date.size() >= 10 ? Shell_Short_Date(date) : std::string(EN_DASH));
		canvas.Text(lx + 88.0f, ly + 48.0f, line.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
		ly += 100.0f;
	}

	// Each category, with how much of it is held as one bar.
	float const rx = VIEW_X + 1100.0f;
	float const rw = VIEW_W - 1100.0f - 72.0f;
	float ry = VIEW_Y + 180.0f;
	for (int category = 0; category < ACH_CAT_COUNT; category++) {
		int done = 0;
		int count = Achievements_Category_Count(category, &done);
		canvas.Fill(rx, ry, rw, 2.0f, SHELL_RULE);
		canvas.Text(rx, ry + 20.0f, Achievements_Category_Name(category), SHELL_FONT_DISPLAY, 30.0f, done > 0 ? SHELL_WHITE : SHELL_SOFT, SHELL_ALIGN_LEFT, 0.08f);
		snprintf(text, sizeof(text), "%d / %d", done, count);
		canvas.Text(rx + rw, ry + 24.0f, text, SHELL_FONT_MONO, 24.0f, done > 0 ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
		canvas.Fill(rx, ry + 70.0f, rw, 12.0f, SHELL_BLACK);
		if (count > 0 && done > 0) {
			canvas.Fill(rx, ry + 70.0f, rw * done / count, 12.0f, SHELL_GREEN);
		}
		ry += 100.0f;
	}
}


void ShellMenuClass::Draw_Achievements_Frame(ShellCanvasClass & canvas, float t)
{
	// A sweep circles the ring, as on the service record.
	float const angle = std::fmod(t * 60.0f, 360.0f);
	canvas.Arc(VIEW_X + 560.0f, VIEW_Y + 500.0f, 260.0f, 260.0f, angle - 90.0f, 14.0f, 8.0f, SHELL_WHITE);
}


void ShellMenuClass::Draw_Tour_Frame(ShellCanvasClass & canvas, float t, bool over_video)
{
	// The theatres of the one tour, each under a reticle (WDT_THEATRES' mark). All wear the side's colour and
	// pulse once a tour is on record; the tiles above carry its combined counts. More than three theatres
	// take small reticles labelled with their codes, so neighbours do not cover one another.
	bool const compact = WDT_TOUR_CONTINENTS > 3;
	float const scale = compact ? 0.4f : 1.0f;

	// Over a movie the map reticles would point at nothing, so only the status line is drawn.
	for (int index = 0; index < WDT_TOUR_CONTINENTS && !over_video; index++) {
		WDTTheatreType const & theatre = WDT_Theatre(index);
		float point[2];
		World_Point(theatre.MarkLon, theatre.MarkLat, 0.0f, point);
		bool const active = TourValid;
		unsigned const color = active ? (TourSide == 3 ? SHELL_RED : SHELL_AMBER) : SHELL_SOFT;
		float const pulse = active ? 10.0f * std::sin(t * 3.0f) : 0.0f;
		float const rx = (150.0f + pulse) * scale;
		float const ry = (75.0f + pulse * 0.5f) * scale;

		canvas.Ellipse_Outline(point[0], point[1], rx, ry, active ? 4.0f : 2.0f, color, active ? 230 : 130);
		canvas.Ellipse_Outline(point[0], point[1], rx * 0.55f, ry * 0.55f, 2.0f, color, active ? 150 : 80);
		canvas.Line(point[0] - rx - 30.0f * scale, point[1], point[0] - rx * 0.55f, point[1], 2.0f, color);
		canvas.Line(point[0] + rx * 0.55f, point[1], point[0] + rx + 30.0f * scale, point[1], 2.0f, color);
		canvas.Line(point[0], point[1] - ry - 20.0f * scale, point[0], point[1] - ry * 0.55f, 2.0f, color);
		canvas.Line(point[0], point[1] + ry * 0.55f, point[0], point[1] + ry + 20.0f * scale, 2.0f, color);
		canvas.Text(point[0], point[1] - ry - (compact ? 20.0f * scale + 34.0f : 64.0f), compact ? theatre.Code : theatre.Upper, SHELL_FONT_MONO, 22.0f,
			active ? SHELL_WHITE : SHELL_SOFT, SHELL_ALIGN_CENTER, 0.14f);
	}

	char const * status = "NO TOUR STARTED";
	if (!FirestormInstalled) {
		status = "FIRESTORM NOT INSTALLED";
	} else if (TourValid) {
		status = TourFront > 0 ? "TOUR IN PROGRESS" : "TOUR DECIDED";
	}
	canvas.Text(VIEW_X + 72.0f, VIEW_Y + VIEW_H - 112.0f, status, SHELL_FONT_MONO, 26.0f, FirestormInstalled ? SHELL_GREEN : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.16f);
}


void ShellMenuClass::Draw_Quit_Frame(ShellCanvasClass & canvas, float t)
{
	float cx = VIEW_X + VIEW_W / 2.0f;
	float cy = VIEW_Y + VIEW_H / 2.0f - 40.0f;
	float fade = 0.5f + 0.5f * std::cos(t * 1.5f);
	canvas.Ellipse_Outline(cx, cy, 220.0f, 220.0f, 3.0f, SHELL_RULE2);
	canvas.Arc(cx, cy, 220.0f, 220.0f, -90.0f, 360.0f * std::fmod(t / 4.0f, 1.0f), 6.0f, SHELL_RED);
	canvas.Text(cx, cy - 30.0f, "STANDBY", SHELL_FONT_DISPLAY, 48.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.14f, (int)(120 + 135 * fade));
}

}


/// <summary>
/// Should the front end use the vector shell? It does whenever the play resolution is larger
/// than the 640 x 400 the old menu art was drawn for.
/// </summary>
bool Shell_Menu_Wanted(void)
{
	return(Options.ScreenWidth > 640 || Options.ScreenHeight > 400);
}


/// <summary>
/// Can the vector shell run on the current display? It needs hicolor surfaces larger than
/// 640 x 400, so the caller switches to the play resolution first.
/// </summary>
bool Shell_Menu_Available(void)
{
	return(HiddenSurface != nullptr && AlternateSurface != nullptr
		&& HiddenSurface->Bytes_Per_Pixel() == 2
		&& (HiddenSurface->Get_Width() > 640 || HiddenSurface->Get_Height() > 400)
		&& Shell_Graphics_Startup());
}


/// <summary>
/// Runs the v2 main menu until the player picks something.
/// </summary>
/// <param name="gamemode">The rules in force: 0 for Tiberian Sun, 1 for Firestorm, -1 for
/// not chosen yet. Updated to the player's choice, and the addon state set to match.</param>
/// <returns>The NSEL_ selection the player made.</returns>
//---------------------------------------------------------------------------------------
// Holotable (shellholo.h): the page as the approved preview draws it, in design units
// (preview CSS pixels x 2), over the GPU backdrop and dome.
//---------------------------------------------------------------------------------------

namespace {

float Css_Text(float top, float size)
{
	return(Holo_Css_Text(top, size));
}


// MenuStudio contextual #message strip along the lower right under the live globe.
HoloRectType Holo_Tile_Rect(int index, int count)
{
	float const left = 1460.0f;
	float const right = 3680.0f;
	int const columns = std::max(1, std::min(4, count));
	if (columns == 1) {
		float const w = 540.0f;
		return(HoloRectType{right - w, 1996.0f, w, 110.0f});
	}
	float const w = (right - left) / (float)columns;
	return(HoloRectType{left + index * w, 1996.0f, w, 110.0f});
}

bool Resolve_Campaign_Map_Stage(char const * preferred_code, bool fs, bool nod, std::string & stage_out, int & target_key_out, double & lat_out, double & lon_out)
{
	target_key_out = -1;
	if (preferred_code != nullptr && preferred_code[0] != '\0') {
		HoloCampaignMap::StageType const * st = HoloCampaignMap::Find_Stage(preferred_code);
		if (st != nullptr) {
			stage_out = st->Label;
			if (!st->Targets.empty()) {
				target_key_out = st->Targets[0].Key;
				lat_out = st->Targets[0].Lat;
				lon_out = st->Targets[0].Lon;
				return(true);
			}
		}
		char const * prefix = fs ? (nod ? "FSNOD" : "FSGDI") : (nod ? "NOD" : "GDI");
		size_t const plen = strlen(prefix);
		for (HoloCampaignMap::StageType const & s : HoloCampaignMap::Load_Cached()) {
			if (_strnicmp(s.Label.c_str(), prefix, plen) != 0) continue;
			for (HoloCampaignMap::TargetType const & tgt : s.Targets) {
				if (!tgt.Leads.empty() && _stricmp(tgt.Leads.c_str(), preferred_code) == 0) {
					stage_out = s.Label;
					target_key_out = tgt.Key;
					lat_out = tgt.Lat;
					lon_out = tgt.Lon;
					return(true);
				}
			}
		}
	}
	char const * fallback = fs ? (nod ? "FSNOD01" : "FSGDI01") : (nod ? "NOD00" : "GDI00");
	stage_out = fallback;
	HoloCampaignMap::StageType const * st = HoloCampaignMap::Find_Stage(stage_out);
	if (st != nullptr && !st->Targets.empty()) {
		target_key_out = st->Targets[0].Key;
		lat_out = st->Targets[0].Lat;
		lon_out = st->Targets[0].Lon;
		return(true);
	}
	lat_out = fs ? 50.06 : (nod ? 29.294 : 32.601);
	lon_out = fs ? 9.0 : (nod ? 18.376 : -111.623);
	return(st != nullptr);
}


}


ShellThemeMode ShellMenuClass::Holo_Theme(void) const
{
	if (HoloSchemeShot == 0) return(SHELL_THEME_GDI);
	if (HoloSchemeShot == 1) return(SHELL_THEME_NOD);
	if (HoloSchemeShot == 2) return(SHELL_THEME_UNASSIGNED);
	return(Shell_Resolve_Theme(HoloTourSide));
}


bool ShellMenuClass::Holo_Nod(void) const
{
	return(Holo_Theme() == SHELL_THEME_NOD);
}


void ShellMenuClass::Step_Archive(int delta)
{
	int const count = (int)ArchiveItems.size();
	if (count <= 1) return;
	int const next = (ArchiveIndex + count + delta) % count;
	ArchiveTurn.Start(ArchiveIndex, next, count, AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
	ArchiveIndex = next;
	ArchiveManual = true;
	ArchiveSeconds = 0;
	if (delta && !Holo_Shot_Folder()) Shell_Play_Sound(SHELL_SFX_ROLLOVER);
}


void ShellMenuClass::Ensure_Archive_Items(double dt)
{
	using namespace HoloArchive;
	bool const campaign = Page == PAGE_CAMPAIGN;
	if (ArchiveDirty || campaign != ArchiveCampaign) {
		ArchiveDirty = false;
		ArchiveCampaign = campaign;
		ArchiveManual = false;
		ArchiveHover = -1;
		ArchiveIndex = 0;
		ArchiveSeconds = 0;
		ArchiveTurn = {};
		ArchiveItems.clear();
		std::fill(std::begin(ArchiveSlots), std::end(ArchiveSlots), -1);
		LoadOptionsClass loader;
		for (auto const & save : Saves) {
			WIN32_FIND_DATAA find = {};
			std::snprintf(find.cFileName, sizeof(find.cFileName), "%s", save.Name.c_str());
			find.ftLastWriteTime = save.Time;
			FileEntryClass entry;
			if (!loader.Read_File(&entry, &find)) continue;
			if (campaign && !Save_List_Shows(SaveListKind::Campaign, entry.Type == GAME_NORMAL, entry.IsWDT)) continue;
			auto & item = ArchiveItems.emplace_back();
			item.File = save.Name;
			item.Title = Save_Display_Title(Shell_From_Ansi(entry.Descr));
			if (item.Title.empty()) item.Title = Save_File_Stem(save.Name);
			item.Kind = Save_Kind_Label(entry.Type, entry.IsWDT);
			item.Art = Save_Art(entry);
			FILETIME local;
			SYSTEMTIME when;
			if (FileTimeToLocalFileTime(&save.Time, &local) && FileTimeToSystemTime(&local, &when)) {
				char day[32] = {};
				GetDateFormatA(LOCALE_INVARIANT, 0, &when, "dd-MMM-yy", day, sizeof(day));
				char date[64];
				std::snprintf(date, sizeof(date), "%s   %02d:%02d", day, when.wHour, when.wMinute);
				item.Date = date;
			}
		}
	}

	int const count = (int)ArchiveItems.size();
	if (!count) return;
	if (count > 1 && !ArchiveManual && ArchiveHover < 0 && AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL) {
		ArchiveSeconds += dt;
		if (ArchiveSeconds >= 7.0) {
			ArchiveSeconds = 0;
			ArchiveTurn.Start(ArchiveIndex, (ArchiveIndex + 1) % count, count, true);
			ArchiveIndex = (ArchiveIndex + 1) % count;
		}
	}

	ArchiveTurn.Advance(dt);

	// Only the three visible pictures occupy GPU memory. A scroll reuses their common neighbours.
	if (ArchiveGeneration != GpuShell_Generation()) {
		ArchiveGeneration = GpuShell_Generation();
		std::fill(std::begin(ArchiveSlots), std::end(ArchiveSlots), -1);
	}
	int const shown = std::min(count, VISIBLE);
	int visible[VISIBLE];
	for (int card = 0; card < shown; ++card) visible[card] = Index(ArchiveIndex, count, card);
	for (int card = 0; card < shown; ++card) {
		int const index = visible[card];
		auto & item = ArchiveItems[index];
		int slot = 0;
		while (slot < VISIBLE && ArchiveSlots[slot] != index) ++slot;
		if (slot < VISIBLE) {
			if (item.Width == 0 || GpuShell_Has_Layer(item.Layer)) continue;
		} else {
			slot = 0;
			while (slot < VISIBLE && std::find(visible, visible + shown, ArchiveSlots[slot]) != visible + shown) ++slot;
			if (slot == VISIBLE) continue;
			if (ArchiveSlots[slot] >= 0) std::string().swap(ArchiveItems[ArchiveSlots[slot]].Hex);
			ArchiveSlots[slot] = index;
		}
		item.Layer = HOLO_ARCHIVE_THUMB_0 + slot;
		std::vector<uint32_t> pixels;
		if (Save_Archive_Pixels(item.File.c_str(), pixels, item.Width, item.Height, item.Art, item.Title)) {
			item.Hex = Hex_Sample(pixels);
			GpuShell_Upload(item.Layer, pixels.data(), item.Width, item.Height);
		} else {
			item.Hex.clear();
			item.Width = item.Height = 0;
		}
	}
}


void ShellMenuClass::Ensure_Skirmish_Preview(void)
{
	if (SkirmishPreviewLoaded) return;
	SkirmishPreviewLoaded = true;
	SkirmishPreview = HoloSkirmishPreviewType();
	std::string map;
	int credits = 0;
	bool const has_setup = Shell_Skirmish_Saved_Setup(map, credits);
	if (has_setup && !map.empty()) {
		SkirmishPreview.MapName = map;
		size_t const dot = SkirmishPreview.MapName.rfind('.');
		if (dot != std::string::npos) SkirmishPreview.MapName.resize(dot);
		char buf[64];
		snprintf(buf, sizeof(buf), "%d CREDITS", credits);
		SkirmishPreview.OpponentText = buf;
		MapPreviewClass preview;
		if (stricmp(map.c_str(), RANDOM_MAP_FILE_NAME) == 0) {
			preview.Read_PCX_Preview("RandMap.img");
		} else {
			preview.Read_INI_Preview(map.c_str());
		}
		Preview_Pixels(preview, SkirmishPreview.Thumb, SkirmishPreview.ThumbW, SkirmishPreview.ThumbH);
		static unsigned const cols[8] = {0xFFBE5E, 0xFF533B, 0x63D297, 0x5CC7FF, 0xB9A0FF, 0xFFDA54, 0xE685FF, 0x9BB7C9};
		int added = 0;
		for (int i = 0; i < MapPreviewClass::MAX_PREVIEW_WAYPOINTS && added < 8; i++) {
			if (!preview.Waypoints[i].Valid) continue;
			SkirmishPreview.Starts.push_back({preview.Waypoints[i].NormX, preview.Waypoints[i].NormY});
			SkirmishPreview.StartColors.push_back(cols[added % 8]);
			SkirmishPreview.ActiveStarts.push_back(added < 2);
			added++;
		}
	}
	if (SkirmishPreview.Thumb.empty()) {
		if (Snapshot.empty()) {
			Last_Game_Load_Snapshot(Snapshot, SnapshotWidth, SnapshotHeight);
		}
		if (!Snapshot.empty()) {
			SkirmishPreview.Thumb = Snapshot;
			SkirmishPreview.ThumbW = SnapshotWidth;
			SkirmishPreview.ThumbH = SnapshotHeight;
			SkirmishPreview.MapName = Game.IsValid ? Game.Map : "LAST BATTLEFIELD";
			SkirmishPreview.OpponentText = Game.IsValid ? (Game.Won ? "VICTORY" : "DEFEAT") : "SKIRMISH";
		} else {
			MapPreviewClass preview;
			preview.Read_INI_Preview("G_CANYON.MAP");
			if (Preview_Pixels(preview, SkirmishPreview.Thumb, SkirmishPreview.ThumbW, SkirmishPreview.ThumbH)) {
				SkirmishPreview.MapName = "GRAND CANYON";
				SkirmishPreview.OpponentText = "SKIRMISH";
				static unsigned const cols[8] = {0xFFBE5E, 0xFF533B, 0x63D297, 0x5CC7FF, 0xB9A0FF, 0xFFDA54, 0xE685FF, 0x9BB7C9};
				int added = 0;
				for (int i = 0; i < MapPreviewClass::MAX_PREVIEW_WAYPOINTS && added < 8; i++) {
					if (!preview.Waypoints[i].Valid) continue;
					SkirmishPreview.Starts.push_back({preview.Waypoints[i].NormX, preview.Waypoints[i].NormY});
					SkirmishPreview.StartColors.push_back(cols[added % 8]);
					SkirmishPreview.ActiveStarts.push_back(added < 2);
					added++;
				}
			}
		}
	}
}


int ShellMenuClass::Holo_Tier(ShellItemType const & item) const
{
	if (item.Action == ACT_QUIT) return(3);
	if (item.Action == ACT_LOAD || item.Action == ACT_STATS || item.Action == ACT_ACHIEVEMENTS) return(2);
	return(1);
}


std::string ShellMenuClass::Holo_Value(ShellItemType const & item) const
{
	char buffer[64] = "";
	if (item.Action == ACT_LOAD) {
		snprintf(buffer, sizeof(buffer), Saves.size() == 1 ? "%d save" : "%d saves", (int)Saves.size());
	} else if (item.Action == ACT_STATS) {
		PlayStatsTotalsType const & all = Record.Totals[STATS_ALL];
		if (all.Played > 0 && all.Win_Rate() >= 0) {
			snprintf(buffer, sizeof(buffer), "%d%% " DOT " %d %s", all.Win_Rate(), all.Played, all.Played == 1 ? "game" : "games");
		} else {
			snprintf(buffer, sizeof(buffer), "No games yet");
		}
	} else if (item.Action == ACT_ACHIEVEMENTS && Achievements_Count() > 0) {
		snprintf(buffer, sizeof(buffer), "%d / %d", Achievements_Unlocked_Count(), Achievements_Count());
	}
	std::string value = buffer;
	Upper(value);
	return(value);
}


void ShellMenuClass::Render_Holo_Page(void)
{
	HoloShellClass & holo = HoloShellClass::Get();
	ShellThemeMode const theme = Holo_Theme();
	HoloPaletteType const & pal = Holo_Palette_For(theme);
	bool const is_nod = (theme == SHELL_THEME_NOD);
	bool const backdrop_ok = (Page == PAGE_MAIN
		&& HoloMainBackdrop.size() == (size_t)ScreenWidth * (size_t)ScreenHeight
		&& HoloBackdropW == ScreenWidth && HoloBackdropH == ScreenHeight
		&& HoloBackdropTheme == (int)theme
		&& HoloBackdropWordmark == WordmarkPresent
		&& HoloBackdropScale == Scale && HoloBackdropOffX == OffX && HoloBackdropOffY == OffY);
	bool const partial = (Page == PAGE_MAIN && backdrop_ok && !HoloSchemeFade
		&& !HoloMarquees.Overflowed && !holo.Layers_Lost()
		&& holo.Can_Reuse_Page(ScreenWidth, ScreenHeight, this));

	static HoloRectType const dirty_rects[4] = {
		{1700.0f, 32.0f, 2140.0f, 210.0f},		// #head strip + feathered radial halo
		{150.0f, 500.0f, 1320.0f, 1620.0f},		// #deck + bottom-left links
		{1750.0f, 1900.0f, 1970.0f, 115.0f},	// bottom-right contextual #message
		{1480.0f, 2020.0f, 2240.0f, 70.0f},		// the cloud backup's line
	};

	ShellCanvasClass & canvas = partial
		? holo.Reuse_Page(ScreenWidth, ScreenHeight, Scale, OffX, OffY)
		: holo.Begin_Page(ScreenWidth, ScreenHeight, Scale, OffX, OffY);
	Hits.clear();
	HoloMarquees.Begin(holo.Now());
	HoloLogos.Begin(holo.Now());

	if (partial) {
		uint32_t * dst = canvas.Get_Pixels();
		uint32_t const * src = HoloMainBackdrop.data();
		for (HoloRectType const & r : dirty_rects) {
			int const x0 = std::max(0, (int)std::floor(OffX + r.X * Scale));
			int const y0 = std::max(0, (int)std::floor(OffY + r.Y * Scale));
			int const x1 = std::min(ScreenWidth, (int)std::ceil(OffX + (r.X + r.W) * Scale));
			int const y1 = std::min(ScreenHeight, (int)std::ceil(OffY + (r.Y + r.H) * Scale));
			for (int row = y0; row < y1; ++row) {
				size_t const off = (size_t)row * (size_t)ScreenWidth + (size_t)x0;
				std::memcpy(dst + off, src + off, (size_t)(x1 - x0) * sizeof(uint32_t));
			}
		}
	} else {
		// MenuStudio #shell:before left and bottom gradient scrims for crisp legibility over the globe.
		// Both reach the screen's edge, where the page does not on a wide or a tall screen.
		float const bandx = std::max(0.0f, OffX / Scale);
		float const bandy = std::max(0.0f, OffY / Scale);
		canvas.Fill_Linear_Gradient(-bandx, -bandy, 1728.0f + bandx, 2160.0f + 2.0f * bandy, is_nod ? 0x100805 : 0x040806, is_nod ? 196 : 174, is_nod ? 0x100805 : 0x040806, 0, false, 1.0f);
		canvas.Fill_Linear_Gradient(-bandx, 1836.0f, 3840.0f + 2.0f * bandx, 324.0f + bandy, 0x000000, 0, 0x000000, 115, true, 1.0f);

		// Wordmark renders on GPU layer HOLO_WORDMARK in Holo_Pass(); fallback logo only if absent.
		if (!WordmarkPresent) {
			int width = 0;
			int height = 0;
			if (!Draw_Brand_Line(canvas) && Shell_Image_Size("TSDEF.PNG", width, height) && height > 0) {
				canvas.Draw_Image("TSDEF.PNG", 186.0f, 62.0f, 176.0f * width / height, 176.0f);
			}
		}
		if (Page == PAGE_MAIN) {
			canvas.Sync();
			size_t const px_count = (size_t)ScreenWidth * (size_t)ScreenHeight;
			HoloMainBackdrop.resize(px_count);
			std::memcpy(HoloMainBackdrop.data(), canvas.Get_Pixels(), px_count * sizeof(uint32_t));
			HoloBackdropW = ScreenWidth;
			HoloBackdropH = ScreenHeight;
			HoloBackdropTheme = (int)theme;
			HoloBackdropWordmark = WordmarkPresent;
			HoloBackdropScale = Scale;
			HoloBackdropOffX = OffX;
			HoloBackdropOffY = OffY;
		}
	}

	Render_Holo_Status(canvas, pal);
	BackupShown = Shell_Backup_Note_Key();
	Shell_Draw_Backup_Note(canvas, 3675.0f, 2036.0f, SHELL_ALIGN_RIGHT);

	if (Page == PAGE_MAIN) {
		Render_Holo_Nav(canvas, pal);
		struct {
			char const * Label;
			ShellActionType Action;
		} const links[] = {{"INTRO", ACT_INTRO}, {"CREDITS", ACT_CREDITS}, {"VERSION", ACT_VERSION}};
		float x = 198.0f;
		for (auto const & link : links) {
			bool const hover = MouseOnAction && MouseAction == link.Action;
			float const w = canvas.Text(x, Css_Text(2030.0f, 30.0f), link.Label, SHELL_FONT_MONO, 30.0f, hover ? pal.Signal : 0xB0BBB6, SHELL_ALIGN_LEFT, 0.11f);
			float hit_w = w;
			if (link.Action == ACT_VERSION) {
				UpdateSnapshot const upd = UpdateService::Instance().Snapshot();
				std::string const ver_tag = "v" + (!upd.current_release_id.empty() ? upd.current_release_id : std::string(OPENTS_VERSION));
				float const vw = canvas.Text(x + w + 18.0f, Css_Text(2034.0f, 24.0f), ver_tag.c_str(), SHELL_FONT_MONO, 24.0f, hover ? pal.White : 0x8A9892, SHELL_ALIGN_LEFT, 0.08f);
				hit_w += 18.0f + vw;
			}
			Hits.push_back({x - 14.0f, 2016.0f, hit_w + 28.0f, 64.0f, -1, link.Action});
			x += hit_w + 56.0f;
		}
		{
			bool const badge_hover = MouseOnAction && MouseAction == ACT_UPDATE_BADGE;
			float hx = 0.0f, hy = 0.0f, hw = 0.0f, hh = 0.0f;
			// Keep the badge inside dirty_rects[1] (x <= 1470) and clear of the #message strip (x >= 1460).
			float const max_w = std::max(0.0f, 1446.0f - x);
			if (Shell_Update_Draw_Badge(canvas, x - 20.0f, 2020.0f, 52.0f, max_w + 20.0f, true, &pal, badge_hover, &hx, &hy, &hw, &hh) > 0.0f) {
				Hits.push_back({hx, hy, hw, hh, -1, ACT_UPDATE_BADGE});
			}
		}
		UpdateRevision = UpdateService::Instance().Revision();
	} else {
		Render_Nav(canvas);
	}

	Render_Holo_Tiles(pal);
	HoloMarquees.End();
	HoloLogos.End();
	if (partial) {
		holo.Commit_Page_Rects(dirty_rects, 4);
	} else {
		holo.Commit_Page(HoloSchemeFade ? 0.5 : 0.0);
		if (Page == PAGE_MAIN) holo.Claim_Page(this);
	}
	HoloSchemeFade = false;
	StaticDirty = false;
}


void ShellMenuClass::Render_Holo_Status(ShellCanvasClass & canvas, HoloPaletteType const & pal)
{
	ShellThemeMode const theme = Holo_Theme();
	bool const nod = (theme == SHELL_THEME_NOD);
	bool const gdi = (theme == SHELL_THEME_GDI);
	std::string profile = HoloShotProfile != nullptr ? std::string(HoloShotProfile) : std::string(Profiles.Name());
	Upper(profile);

	// MenuStudio borderless floating #head strip: top 82 D, right 3675 D, height 115 D.
	float const hy = 82.0f;
	float const hh = 115.0f;
	float const right = 3675.0f;
	float const btn_h = 90.0f;
	float const icon_sz = 65.0f;
	float const btn_gap = 26.0f;
	float const label_gap = 16.0f;
	float const gdi_lw = canvas.Measure("GDI", SHELL_FONT_DISPLAY, 34.0f, 0.04f);
	float const nod_lw = canvas.Measure("NOD", SHELL_FONT_DISPLAY, 34.0f, 0.04f);
	float const gdi_w = icon_sz + label_gap + gdi_lw + 16.0f;
	float const nod_w = icon_sz + label_gap + nod_lw + 16.0f;
	float const sep_gap = 34.0f;
	float const prof_name_w = canvas.Measure(profile.c_str(), SHELL_FONT_MONO, 32.0f, 0.11f);
	float const profile_w = std::clamp(prof_name_w + 16.0f, 120.0f, 480.0f);
	float adv_w = 0.0f;
	bool const use_eva_spin = !nod && Shell_Has_Spin(SPIN_EVA);
	int eva_iw = 0, eva_ih = 0;
	bool const has_eva = Shell_Image_Size("EVA.PNG", eva_iw, eva_ih) && eva_iw > 0 && eva_ih > 0;
	int cabal_iw = 0, cabal_ih = 0;
	bool const has_cabal = Shell_Image_Size("CABAL.PNG", cabal_iw, cabal_ih) && cabal_iw > 0 && cabal_ih > 0;
	if (nod && has_cabal) {
		float const sc = std::min(84.0f / (float)cabal_ih, 163.0f / (float)cabal_iw);
		adv_w = (float)cabal_iw * sc;
	} else if (nod) {
		adv_w = Holo_Mark_Width(HOLO_MARK_CABAL, 84.0f);
	} else if (use_eva_spin) {
		adv_w = 166.0f;
	} else if (has_eva) {
		float const sc = std::min(84.0f / (float)eva_ih, 163.0f / (float)eva_iw);
		adv_w = (float)eva_iw * sc;
	} else {
		adv_w = canvas.Measure("EVA", SHELL_FONT_DISPLAY, 34.0f, 0.14f) + 16.0f;
	}
	float const total_w = nod_w + btn_gap + gdi_w + sep_gap * 2.0f + 1.5f + profile_w + (adv_w > 0.0f ? adv_w + 30.0f : 0.0f);
	float const left = right - total_w;

	// Feathered radial shadow halo behind floating controls (no opaque box or bottom hairline).
	canvas.Fill_Radial_Gradient(left + total_w * 0.52f, hy + hh * 0.50f, total_w * 0.68f + 110.0f, hh * 1.15f + 42.0f, 0x010405, 220, 108, 0.52f, 0);

	// Right-to-left: NOD | GDI | .sep | Profile | Advisor emblem
	auto draw_side_btn = [&](float px, float pw, ShellActionType act, bool is_nod, bool active) {
		bool const hover = MouseOnAction && MouseAction == act;
		bool const lit = active || hover;
		unsigned const ink = lit ? (is_nod ? Holo_Palette(true).Signal : 0xFFAD55) : 0xAAAAAA;
		float const by = hy + (hh - btn_h) * 0.5f;
		float const iy = by + (btn_h - icon_sz) * 0.5f;
		char const * img = is_nod ? "NOD.PNG" : "GDI.PNG";
		int iw = 0, ih = 0;
		// In colour the logo is the one that turns; grey, it is the still picture of the same badge.
		int const key = is_nod ? LOGO_THEME_NOD : LOGO_THEME_GDI;
		float const logo_sz = icon_sz * 1.02f;
		bool const placed = (lit || HoloLogos.Turning(key)) && HoloLogos.Add(canvas, key, Holo_Side_Spin(is_nod),
			px + 8.0f + (icon_sz - logo_sz) * 0.5f, iy + (icon_sz - logo_sz) * 0.5f, logo_sz, hover);
		if (placed) {
			// Drawn by the pass.
		} else if (Shell_Image_Size(img, iw, ih) && iw > 0 && ih > 0) {
			float const sc = std::min(icon_sz / (float)iw, icon_sz / (float)ih);
			float const dw = (float)iw * sc, dh = (float)ih * sc;
			canvas.Draw_Image(img, px + 8.0f + (icon_sz - dw) * 0.5f, iy + (icon_sz - dh) * 0.5f, dw, dh, lit ? 255 : 186, 0xFFFFFFFFu, !lit);
		} else {
			HoloMarkType const mk = is_nod ? HOLO_MARK_NOD : HOLO_MARK_GDI;
			Holo_Draw_Mark(canvas, mk, px + 8.0f, iy + (icon_sz - 46.0f) * 0.5f, 46.0f, lit ? ink : 0x999999, lit ? 255 : 186);
		}
		char const * label = is_nod ? "NOD" : "GDI";
		float const ty = Css_Text(by + (btn_h - 34.0f * 1.25f) * 0.5f, 34.0f);
		canvas.Text(px + 8.0f + icon_sz + label_gap + 2.0f, ty + 2.0f, label, SHELL_FONT_DISPLAY, 34.0f, 0x000000, SHELL_ALIGN_LEFT, 0.04f, 185);
		canvas.Text(px + 8.0f + icon_sz + label_gap, ty, label, SHELL_FONT_DISPLAY, 34.0f, ink, SHELL_ALIGN_LEFT, 0.04f);
		Hits.push_back({px, hy, pw, hh, -1, act});
	};

	float cx = right - nod_w;
	draw_side_btn(cx, nod_w, ACT_THEME_NOD, true, nod);
	cx -= btn_gap + gdi_w;
	draw_side_btn(cx, gdi_w, ACT_THEME_GDI, false, gdi);

	// Single .sep divider (1.5 x 60 D, white alpha 56).
	cx -= sep_gap + 1.5f;
	canvas.Fill(cx, hy + (hh - 60.0f) * 0.5f, 1.5f, 60.0f, 0xFFFFFF, 56);

	cx -= sep_gap + profile_w;
	bool const profile_enabled = (Page == PAGE_MAIN || Page == PAGE_CAMPAIGN || Page == PAGE_MULTIPLAYER);
	bool const phov = profile_enabled && MouseOnAction && MouseAction == ACT_PROFILE;
	unsigned const p_ink = phov ? pal.Signal : 0xDCE1DFu;
	float const p_ty = Css_Text(hy + (hh - 32.0f * 1.25f) * 0.5f, 32.0f);
	Holo_Page_Line(canvas, cx + 8.0f + 1.5f, p_ty + 1.5f, profile_w - 8.0f, profile.c_str(), SHELL_FONT_MONO, 32.0f, HoloText::FLOOR_NAME, 0x000000, 0.11f, SHELL_ALIGN_LEFT, 185);
	Holo_Page_Line(canvas, cx + 8.0f, p_ty, profile_w - 8.0f, profile.c_str(), SHELL_FONT_MONO, 32.0f, HoloText::FLOOR_NAME, p_ink, 0.11f, SHELL_ALIGN_LEFT);
	if (profile_enabled) {
		Hits.push_back({cx, hy, profile_w, hh, -1, ACT_PROFILE});
	}

	if (adv_w > 0.0f) {
		cx -= 30.0f + adv_w;
		HoloAnnouncer = {cx - 8.0f, hy, adv_w + 16.0f, hh};
		float const logo_sz = nod ? 86.6f : 188.0f;
		bool const turn = MouseOnAction && MouseAction == ACT_LOGO;
		if (HoloLogos.Add(canvas, LOGO_ADVISOR, nod ? SPIN_CABAL : SPIN_EVA, cx + (adv_w - logo_sz) * 0.5f, hy + (hh - logo_sz) * 0.5f, logo_sz, turn)) {
			// Drawn by the pass.
		} else if (nod && has_cabal) {
			float const sc = std::min(84.0f / (float)cabal_ih, 163.0f / (float)cabal_iw);
			float const dw = (float)cabal_iw * sc, dh = (float)cabal_ih * sc;
			canvas.Draw_Image("CABAL.PNG", cx + (adv_w - dw) * 0.5f, hy + (hh - dh) * 0.5f, dw, dh);
		} else if (nod) {
			Holo_Draw_Mark(canvas, HOLO_MARK_CABAL, cx, hy + (hh - 84.0f) * 0.5f, 84.0f, 0xFFFFFF);
		} else if (has_eva) {
			float const sc = std::min(84.0f / (float)eva_ih, 163.0f / (float)eva_iw);
			float const dw = (float)eva_iw * sc, dh = (float)eva_ih * sc;
			canvas.Draw_Image("EVA.PNG", cx + (adv_w - dw) * 0.5f, hy + (hh - dh) * 0.5f, dw, dh);
		} else {
			canvas.Text(cx + adv_w * 0.5f, Css_Text(hy + (hh - 34.0f * 1.25f) * 0.5f, 34.0f), "EVA", SHELL_FONT_DISPLAY, 34.0f, pal.White, SHELL_ALIGN_CENTER, 0.14f);
		}
		Hits.push_back({cx - 8.0f, hy, adv_w + 16.0f, hh, -1, ACT_LOGO});
	} else {
		HoloAnnouncer = {};
	}
}


HoloRectType ShellMenuClass::Holo_Top_Row(int index) const
{
	// A pending invite changes the height of every row in the first group.
	int count = 0;
	for (ShellItemType const & item : Items) {
		if (Holo_Tier(item) == 1) ++count;
	}
	float const h = count > 5 ? std::floor(740.0f / (float)count) : 148.0f;
	return {198.0f, 522.0f + index * h, 1206.0f, h};
}


void ShellMenuClass::Render_Holo_Nav(ShellCanvasClass & canvas, HoloPaletteType const & pal)
{
	HoloRectType const first = Holo_Top_Row(0);
	float const deck_x = first.X;
	float const deck_w = first.W;
	float y = first.Y;
	float const t1_h = first.H;
	float const t2_h = 108.0f;
	float const t3_h = 114.0f;
	RowTops.assign(Items.size(), y);

	for (int index = 0; index < (int)Items.size(); index++) {
		ShellItemType const & item = Items[index];
		int const tier = Holo_Tier(item);
		bool const group_start = (index == 0) || (tier != Holo_Tier(Items[index - 1]));
		if (tier == 2 && group_start) {
			y += 44.0f;
		} else if (tier == 3 && group_start) {
			y += 44.0f;
		}

		float const h = tier == 1 ? t1_h : (tier == 2 ? t2_h : t3_h);
		RowTops[index] = y;
		bool const focus = (index == Focus);
		bool const pending = (index == HoverPendingItem);
		bool const enabled = item.Enabled;
		unsigned const bar_col = pal.Signal;
		if (focus) {
			Draw_Studio_Wash(canvas, deck_x, y, deck_w, h, pal.WashInk, pal.WashAlpha, bar_col, false, pal.WashInk, 209);
		} else {
			if (pending && enabled) {
				canvas.Fill_Linear_Gradient(deck_x, y, deck_w, h, pal.RowHover, pal.RowHoverAlpha, pal.RowHover, 0, false, 1.3f);
			}
			if (!group_start) {
				canvas.Fill(deck_x, y, deck_w, 1.0f, 0x879E96, 31);
			}
		}

		unsigned const ink = focus ? bar_col : (enabled ? pal.White : pal.Muted);
		int const alpha = focus || enabled ? 255 : HOLO_DISABLED_ALPHA;
		float const size = tier == 1 ? 46.0f : 38.0f;
		float const label_floor = tier == 1 ? 26.0f : HoloText::FLOOR_NAME;
		float const text_x = deck_x + 68.0f;
		float const right = deck_x + deck_w - 32.0f;
		float const label_room = right - text_x - 16.0f - (item.Action == ACT_MP_PAGE ? 336.0f : 0.0f);

		if (focus) {
			Draw_Focus_Caret(canvas, deck_x + 34.0f, y + h * 0.5f, bar_col);
		}
		Holo_Page_Line(canvas, text_x + 2.0f, Css_Text(y + (h - size * 1.33f) * 0.5f, size) + 2.0f, label_room, item.Label, SHELL_FONT_DISPLAY, size, label_floor, 0x000000, 0.04f,
			SHELL_ALIGN_LEFT, focus || enabled ? 180 : 90);
		Holo_Page_Line(canvas, text_x, Css_Text(y + (h - size * 1.33f) * 0.5f, size), label_room, item.Label, SHELL_FONT_DISPLAY, size, label_floor, ink, 0.04f,
			SHELL_ALIGN_LEFT, alpha);
		if (item.Action == ACT_MP_PAGE) Draw_Network_Status(canvas, pal, Network, right, y + h * 0.5f, true);

		Hits.push_back({deck_x, y, deck_w, h, index, item.Action});
		y += h;
	}
}


// The Campaign page owns the only video window.
void ShellMenuClass::Holo_Feeds(HoloPaletteType const & pal)
{
	HoloShellClass & holo = HoloShellClass::Get();
	double const now = holo.Now();
	HoloGrow.Target(1.0, now, 0.5, true);
	HoloShow.Target(1.0, now, 0.3, false);
	unsigned const generation = GpuShell_Generation();
	{
		FeedStateType & state = HoloFeed;
		if (state.FeedSurface == nullptr) state.FeedSurface = new DSurface(1024, 768);
		Feed_Swap(state);
		int const layer = HOLO_FEED_0;
		bool const visible = HoloShow.Value(now) > 0.001;
		HoloNative = true;
		HoloFeedMode = true;
		HoloWindowSeen = visible;
		HoloPicture = HoloPictureType();
		Render_View(Firestorm ? PREVIEW_CAMPAIGN_FS : PREVIEW_CAMPAIGN_TS);
		HoloFeedMode = false;
		HoloNative = false;
		HoloWindowSeen = false;

		if (visible && HoloPicture.Canvas) {
			// No movie: the stand-in picture drawn into ViewCanvas, at the viewport's size, every pass it is seen.
			ViewCanvas.Sync();
			GpuShell_Upload(layer, ViewCanvas.Get_Pixels(), ViewCanvas.Get_Width(), ViewCanvas.Get_Height());
			HoloSlotFrames = -1;
		} else if (visible && MovieHasFrame && NativeWidth > 0 && NativeHeight > 0) {
			if (HoloPicture.Noise) {
				// The cut's static, made at a small fixed size each pass while it lasts.
				if (HoloNoise.Get_Width() != 640) HoloNoise.Resize(640, 360);
				Feed_Noise(HoloNoise);
				GpuShell_Upload(layer, HoloNoise.Get_Pixels(), HoloNoise.Get_Width(), HoloNoise.Get_Height());
				HoloSlotFrames = -1;
			} else if (MovieFrames != HoloSlotFrames || HoloSlotGeneration != generation || !GpuShell_Has_Layer(layer)) {
				if (NativeIs16 && Native16.size() >= (size_t)NativeWidth * NativeHeight) {
					GpuShell_Upload_16(layer, Native16.data(), NativeWidth, NativeWidth, NativeHeight, !Shell_Surface_Is_565());
				} else if (!NativeIs16 && NativePlanes.size() == (size_t)NativeWidth * NativeHeight * 3 / 2) {
					GpuShell_Upload_Nv12(layer, NativePlanes.data(), NativeWidth, NativeHeight, NativeBt709, NativeFull);
				}
				HoloSlotFrames = MovieFrames;
				HoloSlotGeneration = generation;
			}
		}
		HoloSlotDip = HoloPicture.Dip;
		if (HoloPicture.Logo != HoloSlotLogo) {
			HoloSlotLogo = HoloPicture.Logo;
			holo.Drop_Sprite(14);
		}
		Feed_Swap(state);
	}

	float const vx = 1312.0f, vy = 340.0f, vw = 1536.0f, vh = 864.0f;
	float const top = Focus >= 0 && Focus < (int)RowTops.size() ? RowTops[Focus] : NAV_Y;
	HoloRectType const rest = {NAV_X + NAV_W, top, 0.0f, NAV_ROW_H_HOLO};
	{
		double const g = HoloGrow.Value(now);
		double const show = HoloShow.Value(now);
		if (show <= 0.001 || g <= 0.001) return;
		HoloRectType const & r = rest;
		HoloRectType const w = {(float)(r.X + (vx - r.X) * g), (float)(r.Y + (vy - r.Y) * g), (float)(r.W + (vw - r.W) * g), (float)(r.H + (vh - r.H) * g)};
		int tw = 0;
		int th = 0;
		bool const picture = GpuShell_Layer_Size(HOLO_FEED_0, &tw, &th) && tw > 0 && th > 0;
		if (picture) {
			// The frame covers the window, its overflow cropped evenly (the window keeps the viewport's shape).
			HoloDrawType draw;
			draw.Kind = HOLO_DRAW_FEED;
			draw.Layer = HOLO_FEED_0;
			draw.Rect = w;
			double const want = (double)vw / vh;
			double const have = (double)tw / th;
			if (have > want) {
				draw.U0 = (float)((1.0 - want / have) * 0.5);
				draw.U1 = 1.0f - draw.U0;
			} else {
				draw.V0 = (float)((1.0 - have / want) * 0.5);
				draw.V1 = 1.0f - draw.V0;
			}
			draw.Opacity = (float)show;
			holo.Add_Draw(draw);
			// The Reduced cut: the picture dimmed and brought back.
			if (HoloSlotDip < 256) holo.Add_Fill(w.X, w.Y, w.W, w.H, 0xFF000000u, (float)(show * (256 - HoloSlotDip) / 256.0));
			// The campaign feed's logo, placed in the viewport as before and carried with the window.
			if (HoloSlotLogo != nullptr) {
				if (!holo.Has_Sprite(14)) {
					int iw = 0;
					int ih = 0;
					if (Shell_Image_Size(HoloSlotLogo, iw, ih) && iw > 0 && ih > 0) {
						float const box = 150.0f;
						float const s = std::min(box / iw, box / ih);
						HoloRectType const lr = {vx + vw - 72.0f - iw * s, vy + 140.0f, iw * s, ih * s};
						ShellCanvasClass & lc = holo.Begin_Sprite(14, lr);
						lc.Draw_Image(HoloSlotLogo, lr.X, lr.Y, lr.W, lr.H, 220);
						holo.Commit_Sprite(14);
					}
				}
				if (holo.Has_Sprite(14)) {
					HoloRectType const sr = holo.Sprite_Rect(14);
					HoloDrawType logo;
					logo.Kind = HOLO_DRAW_TEXTURE;
					logo.Layer = HOLO_SPRITE_0 + 14;
					logo.Rect = {(float)(w.X + (sr.X - vx) * w.W / vw), (float)(w.Y + (sr.Y - vy) * w.H / vh), (float)(sr.W * w.W / vw), (float)(sr.H * w.H / vh)};
					logo.Opacity = (float)show;
					holo.Add_Draw(logo);
				}
			}
		} else {
			holo.Add_Fill(w.X, w.Y, w.W, w.H, 0xFF000000u | 0x10151A, (float)show);
		}
		// The border fades as the window opens.
		float const bo = (float)(show * (1.0 - g));
		uint32_t const border = 0xFF000000u | pal.Rule2;
		holo.Add_Fill(w.X, w.Y, w.W, 2.0f, border, bo);
		holo.Add_Fill(w.X, w.Y + w.H - 2.0f, w.W, 2.0f, border, bo);
		holo.Add_Fill(w.X, w.Y, 2.0f, w.H, border, bo);
		holo.Add_Fill(w.X + w.W - 2.0f, w.Y, 2.0f, w.H, border, bo);

		if (Options.MenuScanlines) {
			HoloDrawType scan;
			scan.Kind = HOLO_DRAW_SCAN;
			scan.Rect = w;
			holo.Add_Draw(scan);
		}
	}
}


enum HoloQuickType {
	QUICK_NONE,
	QUICK_CONTINUE,
	QUICK_WDT,
	QUICK_SKIRMISH,
	QUICK_CNCNET,
	QUICK_LAN,
	QUICK_CUTSCENES,
	QUICK_LOAD_LIST,
	QUICK_LOAD_LATEST
};


// Build the focused row from the current profile and match history.
std::vector<ShellMenuClass::HoloTileType> ShellMenuClass::Holo_Tiles(ShellItemType const & item)
{
	std::vector<HoloTileType> tiles;
	char buffer[160];
	auto tile = [&](std::string k, std::string v, std::string m) -> HoloTileType & {
		HoloTileType t;
		t.K = k;
		t.V = v;
		t.M = m;
		tiles.push_back(t);
		return(tiles.back());
	};
	static char const * const ai[3] = {"EASY", "MEDIUM", "HARD"};

	switch (item.Action) {
		case ACT_CAMPAIGN_PAGE:
		{
			// The campaign the player was last at, among those with a mission still to win.
			if (HoloContinue == -2) {
				if (Campaigns.Count() == 0) Init_Campaigns();
				struct {char const * Name; bool Nod; bool FS;} const all[] = {{"GDI1", false, false}, {"NOD1", true, false}, {"GDIFS", false, true}, {"NODFS", true, true}};
				std::vector<HoloQuick::CampaignCandidateType> candidates;
				std::vector<ShellCampaignNextType> nexts;
				std::vector<int> ids;
				HoloMissionsDone = HoloMissionsTotal = HoloGold = HoloSilver = HoloBronze = 0;
				for (auto const & entry : all) {
					int const id = (int)CampaignClass::From_Name(entry.Name);
					bool const usable = id != CAMPAIGN_NONE && (!entry.FS || FirestormInstalled);
					ShellCampaignNextType next;
					if (usable) {
						ShellCampaignTallyType tally;
						Shell_Campaign_Summary(id, next, tally);
						HoloMissionsDone += next.Done;
						HoloMissionsTotal += next.Total;
						HoloGold += tally.Medals[SHELL_RANK_GOLD];
						HoloSilver += tally.Medals[SHELL_RANK_SILVER];
						HoloBronze += tally.Medals[SHELL_RANK_BRONZE];
					}
					Orbit.Record(next.Last, entry.FS, next.Valid);
					candidates.push_back({usable && next.Valid && next.UnderWay, next.Last});
					nexts.push_back(next);
					ids.push_back(id);
				}
				int const pick = HoloQuick::Continue_Target(candidates);
				HoloContinue = pick >= 0 ? ids[(size_t)pick] : -1;
				if (pick >= 0) {
					HoloContinueNod = all[pick].Nod;
					HoloContinueFS = all[pick].FS;
					HoloContinueNext = nexts[(size_t)pick];
				}
			}
			if (HoloContinue >= 0) {
				ShellCampaignNextType const & n = HoloContinueNext;
				std::string side = std::string(HoloContinueNod ? "NOD " : "GDI ") + n.Code;
				HoloTileType & t = tile("CONTINUE", side + " " DOT " " + n.Name, "");
				t.Act = item.Enabled;
				t.Quick = QUICK_CONTINUE;
				t.Bar = n.Total > 0 ? (float)n.Done / (float)n.Total : 0.0f;
			} else {
				tile("CONTINUE", EN_DASH, "NO CAMPAIGN UNDER WAY");
			}
			snprintf(buffer, sizeof(buffer), "%d / %d", HoloMissionsDone, HoloMissionsTotal);
			std::string medals = std::to_string(HoloBronze) + " EASY " DOT " " + std::to_string(HoloSilver) + " MEDIUM " DOT " " + std::to_string(HoloGold) + " HARD";
			tile("MISSIONS", buffer, medals);
			int open = 0;
			int total = 0;
			if (Shell_Cutscenes_Count(open, total)) {
				snprintf(buffer, sizeof(buffer), "%d / %d OPEN", open, total);
			} else {
				strcpy(buffer, "ARCHIVE");
			}
			HoloTileType & cut = tile("CUTSCENES", buffer, "");
			cut.Go = item.Enabled;
			cut.Quick = QUICK_CUTSCENES;
			if (!Saves.empty()) {
				Format_Date(Saves.front().Time, buffer, sizeof(buffer));
				buffer[10] = '\0';
				std::string name = Saves.front().Name;
				size_t const dot = name.rfind('.');
				if (dot != std::string::npos) name.resize(dot);
				HoloTileType & save = tile("LATEST SAVE", buffer, name);
				save.Go = true;
				save.Quick = QUICK_LOAD_LIST;
			} else {
				tile("LATEST SAVE", EN_DASH, "NO SAVED GAMES");
			}
			break;
		}

		case ACT_WDT:
		{
			HoloShellClass const & holo = HoloShellClass::Get();
			int gdi = 0;
			int nod = 0;
			for (int x = 0; x < HOLO_TERRITORIES; x++) {
				int const code = holo.Territory(x).Code;
				gdi += code == 1 ? 1 : 0;
				nod += code == 2 ? 1 : 0;
			}
			if (!HoloFront.empty()) {
				HoloTerritoryType const & first = holo.Territory(HoloFront.front());
				std::string meta = first.Tag + " " DOT " " + first.Profile + " " DOT " AI " + ai[std::clamp(HoloTourDifficulty, 0, 2)];
				HoloTileType & t = tile(HoloTourSide == 0 ? "START TOUR" : "VIEW FRONT", first.Name, meta);
				t.Act = item.Enabled;
				t.Quick = QUICK_WDT;
			} else {
				HoloTileType & t = tile("WORLD DOMINATION", "OPEN TOUR", "");
				t.Act = item.Enabled;
				t.Quick = QUICK_WDT;
			}
			snprintf(buffer, sizeof(buffer), "GDI %d " DOT " NOD %d", gdi, nod);
			snprintf(buffer + 80, 80, "OF %d TERRITORIES", HOLO_TERRITORIES);
			tile("HELD", buffer, buffer + 80);
			snprintf(buffer, sizeof(buffer), "%d CONTESTED", (int)HoloFront.size());
			tile("FRONT", buffer, "");
			tile("CYCLE", std::to_string(HoloTourCycle), std::string("SIDE ") + (HoloTourSide == 0 ? "NOT CHOSEN" : (HoloTourSide == 3 || HoloTourSide == 5) ? "NOD" : "GDI"));
			break;
		}

		case ACT_SKIRMISH:
		{
			std::string map;
			int credits = 0;
			if (Shell_Skirmish_Saved_Setup(map, credits)) {
				size_t const dot = map.rfind('.');
				if (dot != std::string::npos) map.resize(dot);
				snprintf(buffer, sizeof(buffer), "%d CR", credits);
				HoloTileType & t = tile("PLAY LAST SETUP", map.empty() ? std::string("SAVED SETUP") : map, buffer);
				t.Act = item.Enabled;
				t.Quick = QUICK_SKIRMISH;
			} else {
				tile("PLAY LAST SETUP", "NO SETUP YET", "");
			}
			if (Game.IsValid) {
				char duration[32];
				Format_Duration(Game.Seconds, duration, sizeof(duration));
				tile("LAST RESULT", std::string(Game.Won ? "VICTORY" : "DEFEAT") + " " DOT " " + duration, "");
			} else {
				tile("LAST RESULT", EN_DASH, "");
			}
			snprintf(buffer, sizeof(buffer), "%d " EN_DASH " %d", Game.Wins, Game.Losses);
			tile("RECORD", buffer, "WINS " EN_DASH " LOSSES");
			if (Game.Streak != 0) {
				snprintf(buffer, sizeof(buffer), "%d %s", std::abs(Game.Streak), Game.Streak > 0 ? (Game.Streak == 1 ? "WIN" : "WINS") : (Game.Streak == -1 ? "LOSS" : "LOSSES"));
			} else {
				strcpy(buffer, EN_DASH);
			}
			tile("STREAK", buffer, "");
			break;
		}

		case ACT_MP_PAGE:
		{
			HoloTileType & online = tile("ONLINE", "OPEN CNCNET", "");
			online.Act = item.Enabled;
			online.Quick = QUICK_CNCNET;
			HoloTileType & lan = tile("LOCAL NETWORK", "OPEN LOBBY", "");
			lan.Go = item.Enabled;
			lan.Quick = QUICK_LAN;
			tile("BUILD", OPENTS_VERSION_DISPLAY, "");
			bool const invite = Holo_Invite_Stage() == DiscordJoin::JoinStage::Offer;
			bool const review = Holo_Invite_Stage() == DiscordJoin::JoinStage::Invitation;
			tile("DISCORD", invite || review ? "INVITE OPEN" : "NO INVITE", review ? "REVIEW INVITE" : (invite ? "JOIN A FRIEND" : ""));
			break;
		}

		case ACT_OPTIONS:
		{
			snprintf(buffer, sizeof(buffer), "%d " TIMES " %d", ScreenWidth, ScreenHeight);
			tile("OUTPUT", buffer, "");
			std::string renderer = Backend_Renderer_Name() != nullptr ? Backend_Renderer_Name() : "GPU";
			tile("RENDERER", renderer, "");
			tile("VSYNC", Options.VSync ? "ON" : "OFF", "");
			if (Options.RenderFPS > 0) {
				snprintf(buffer, sizeof(buffer), "%d", Options.RenderFPS);
			} else {
				strcpy(buffer, "DISPLAY");
			}
			tile("FRAME CAP", buffer, "");
			break;
		}

		case ACT_LOAD:
		{
			if (!Saves.empty()) {
				std::string name = Saves.front().Name;
				size_t const dot = name.rfind('.');
				if (dot != std::string::npos) name.resize(dot);
				Format_Date(Saves.front().Time, buffer, sizeof(buffer));
				HoloTileType & t = tile("LOAD LATEST", name, buffer);
				t.Act = item.Enabled;
				t.Quick = QUICK_LOAD_LATEST;
			} else {
				tile("LOAD LATEST", EN_DASH, "NO SAVED GAMES");
			}
			tile("SAVES", std::to_string(Saves.size()), "");
			tile("AUTOSAVE", Options.AutoSaveInterval > 0 ? "ON" : "OFF", "");
			break;
		}

		case ACT_STATS:
		{
			PlayStatsTotalsType const & all = Record.Totals[STATS_ALL];
			tile("GAMES", std::to_string(all.Played), "ALL MODES");
			if (all.Win_Rate() >= 0) {
				snprintf(buffer, sizeof(buffer), "%d%%", all.Win_Rate());
			} else {
				strcpy(buffer, EN_DASH);
			}
			tile("WIN RATE", buffer, "");
			if (all.Played > 0) {
				snprintf(buffer, sizeof(buffer), "%d H %02d", all.Seconds / 3600, all.Seconds / 60 % 60);
			} else {
				strcpy(buffer, EN_DASH);
			}
			tile("TIME PLAYED", buffer, "");
			if (all.Streak != 0) {
				snprintf(buffer, sizeof(buffer), "%c%d", all.Streak > 0 ? 'W' : 'L', std::abs(all.Streak));
			} else {
				strcpy(buffer, EN_DASH);
			}
			tile("STREAK", buffer, "");
			break;
		}

		case ACT_ACHIEVEMENTS:
		{
			int const total = Achievements_Count();
			int const unlocked = Achievements_Unlocked_Count();
			snprintf(buffer, sizeof(buffer), "%d / %d", unlocked, total);
			tile("UNLOCKED", buffer, "");
			snprintf(buffer, sizeof(buffer), "%d%%", total > 0 ? (unlocked * 100 + total / 2) / total : 0);
			tile("COMPLETE", buffer, "");
			int gold = 0;
			Achievements_Tier_Count(ACH_TIER_GOLD, &gold);
			tile("GOLD", std::to_string(gold), "");
			std::string latest;
			for (int index = 0; index < total; index++) {
				AchievementProgressType const progress = Achievements_Progress(index);
				if (progress.Unlocked && progress.Date.size() >= 10 && progress.Date > latest) latest = progress.Date;
			}
			tile("LATEST", latest.empty() ? std::string(EN_DASH) : Shell_Short_Date(latest), "");
			break;
		}

		case ACT_QUIT:
			break;

		default:
			break;
	}
	if (!item.Enabled) {
		for (HoloTileType & t : tiles) t.Act = t.Go = false;
	}
	return(tiles);
}


int ShellMenuClass::Holo_Tile_Quick(int tile) const
{
	if (tile < 0 || tile >= (int)HoloTiles.size()) return(QUICK_NONE);
	HoloTileType const & t = HoloTiles[(size_t)tile];
	return(t.Act || t.Go ? t.Quick : QUICK_NONE);
}


/*
**	Each quick action leaves the menu the way the row's own action does (brief 3.3, Routes), with
**	a request the next screen reads.
*/
int ShellMenuClass::Holo_Quick(int quick, HoloRectType origin)
{
	switch (quick) {
		case QUICK_CONTINUE:
		{
			if (HoloContinue < 0) return(-1);
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Set_Origin(origin);
			int const difficulty = Shell_Choose_Difficulty(HoloContinueNext.Difficulty);
			StaticDirty = true;
			if (difficulty < 0) return(-1);
			Movie_Stop();
			Video_Stop();
			Holo_Feeds_Stop();
			bool const was = Firestorm;
			if (Firestorm != HoloContinueFS) {
				Firestorm = HoloContinueFS;
				Apply_Rules();
			}
			if (Shell_Campaign_Continue(HoloContinue, HoloContinueNod, difficulty) == 1) {
				return(NSEL_START_NEW_GAME);
			}
			if (Firestorm != was) {
				Firestorm = was;
				Apply_Rules();
			}
			return(-1);
		}

		case QUICK_WDT:
			Shell_WDT_Request_Front_Select();
			return(Activate(ACT_WDT, origin));

		case QUICK_SKIRMISH:
			Shell_Skirmish_Request_Quick_Start();
			return(Activate(ACT_SKIRMISH, origin));

		case QUICK_CNCNET:
			return(Activate(ACT_CNCNET, origin));

		case QUICK_LAN:
			return(Activate(ACT_LAN, origin));

		case QUICK_CUTSCENES:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Take_Page_Cover(origin);
			Movie_Stop();
			Video_Stop();
			Holo_Feeds_Stop();
			Shell_Cutscenes_Screen((int)CampaignClass::From_Name(Firestorm ? "GDIFS" : "GDI1"));
			Holo_Back_From_Page();
			HoloTileKey.clear();
			StaticDirty = true;
			return(-1);

		case QUICK_LOAD_LIST:
			return(Activate(ACT_LOAD, origin));

		case QUICK_LOAD_LATEST:
			if (Saves.empty()) return(-1);
			LoadOptionsClass::Request_Latest();
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Holo_Set_Origin(origin);
			return(NSEL_LOAD_MISSION);

		default:
			return(-1);
	}
}


/*
**	The tiles as sprites 8-11 (.tile, template.html:114-123): drawn when the row or its values change;
**	their hits go to the page's list.
*/
void ShellMenuClass::Render_Holo_Tiles(HoloPaletteType const & pal)
{
	HoloShellClass & holo = HoloShellClass::Get();
	ShellItemType const * item = (Page == PAGE_MAIN && Focus >= 0 && Focus < (int)Items.size()) ? &Items[Focus] : nullptr;
	std::vector<HoloTileType> tiles;
	// Campaigns and the tour use the callout on the globe.
	if (item != nullptr && item->Action != ACT_CAMPAIGN_PAGE && item->Action != ACT_WDT) tiles = Holo_Tiles(*item);

	std::string key = item != nullptr ? std::to_string((int)item->Action) : std::string("-");
	int const hover = (MouseOnAction && MouseAction == ACT_HOLO_TILE) ? MouseArg : -1;
	for (HoloTileType const & t : tiles) key += "|" + t.K + "|" + t.V + "|" + t.M;
	ShellThemeMode const cur_theme = Holo_Theme();
	key += "|" + std::to_string(hover) + (cur_theme == SHELL_THEME_NOD ? "|N" : (cur_theme == SHELL_THEME_UNASSIGNED ? "|U" : "|G"));
	if (key == HoloTileKey && (tiles.empty() || holo.Has_Sprite(8))) {
		for (int i = 0; i < (int)HoloTiles.size(); i++) {
			HoloRectType const r = Holo_Tile_Rect(i, (int)HoloTiles.size());
			Hits.push_back({r.X, r.Y, r.W, r.H, -1, ACT_HOLO_TILE, i});
		}
		return;
	}
	HoloTileKey = key;
	HoloTiles = tiles;
	HoloTileHover = hover;
	for (int i = 0; i < 4; i++) {
		for (int k = 0; k < 3; k++) HoloTileLines[i][k] = 0.0f;
	}
	for (int i = 0; i < (int)tiles.size() && i < 4; i++) {
		HoloRectType const r = Holo_Tile_Rect(i, (int)HoloTiles.size());
		Hits.push_back({r.X, r.Y, r.W, r.H, -1, ACT_HOLO_TILE, i});
		Draw_Holo_Tile(pal, i);
	}
}


// Whether a scrolling line of a tile has moved a device pixel since the tile was drawn.
bool ShellMenuClass::Holo_Tile_Moved(int i) const
{
	HoloShellClass & holo = HoloShellClass::Get();
	for (int k = 0; k < 3; k++) {
		if (HoloTileLines[i][k] > 0.0f && HoloText::Marquee_Step(holo.Now(), HoloTileLines[i][k], holo.Frame_Scale()) != HoloTileShown[i][k]) return(true);
	}
	return(false);
}


// One MenuStudio #message contextual strip slot into its sprite.
void ShellMenuClass::Draw_Holo_Tile(HoloPaletteType const & pal, int i)
{
	if (i < 0 || i >= (int)HoloTiles.size() || i >= 4) return;
	HoloShellClass & holo = HoloShellClass::Get();
	double const now = holo.Now();
	HoloTileType const & t = HoloTiles[(size_t)i];
	HoloRectType const r = Holo_Tile_Rect(i, (int)HoloTiles.size());
	ShellCanvasClass & c = holo.Begin_Sprite(8 + i, r);
	bool const hovered = (HoloTileHover == i);
	bool const interactive = (t.Act || t.Go);
	c.Fill(r.X, r.Y, r.W, r.H, hovered && interactive ? pal.RowHover : pal.GroundIn, hovered && interactive ? 228 : 196);
	c.Fill(r.X, r.Y, r.W, t.Act ? 3.0f : 2.0f, t.Act || (hovered && t.Go) ? pal.Signal : pal.Hair);
	if (i > 0) c.Fill(r.X, r.Y + 20.0f, 2.0f, r.H - 40.0f, pal.Hair);

	unsigned const keyink = t.Act ? pal.Signal : pal.Muted;
	unsigned const ink = t.Act ? pal.White : (hovered && t.Go ? pal.Signal : pal.Soft);
	unsigned const metaink = pal.Muted;
	float const inner = r.W - 44.0f;
	float const scale = holo.Frame_Scale();
	HoloLineFitType fit;
	auto keep = [&](int line) {
		HoloTileLines[i][line] = fit.Overflow;
		HoloTileShown[i][line] = HoloText::Marquee_Step(now, fit.Overflow, scale);
		fit = HoloLineFitType();
	};
	std::string k = t.K;
	Upper(k);
	Holo_Line(c, r.X + 22.0f, Css_Text(r.Y + 10.0f, 17.0f), inner, k.c_str(), SHELL_FONT_MONO, 17.0f, HoloText::FLOOR_MONO, keyink, 0.16f, now,
		SHELL_ALIGN_LEFT, 255, &fit);
	keep(0);
	std::string v = t.V;
	Upper(v);
	HoloTileOverflow[i] = 0.0f;
	Holo_Line(c, r.X + 22.0f, Css_Text(r.Y + 40.0f, 28.0f), inner, v.c_str(), SHELL_FONT_DISPLAY, 28.0f, 18.0f, ink, 0.04f, now, SHELL_ALIGN_LEFT, 255, &fit, t.Number);
	HoloTileOverflow[i] = fit.Overflow;
	keep(1);
	std::string m = t.M;
	Upper(m);
	Holo_Line(c, r.X + 22.0f, Css_Text(r.Y + 82.0f, 16.0f), inner, m.c_str(), SHELL_FONT_MONO, 16.0f, 14.0f, metaink, 0.10f, now,
		SHELL_ALIGN_LEFT, 255, &fit);
	keep(2);
	holo.Commit_Sprite(8 + i);
}


// The tour as the globe shows it: holders, the front and its lean, names for the callout. A profile
// with no tour on record shows the opening front.
void ShellMenuClass::Load_Holo_Tour(void)
{
	HoloShellClass & holo = HoloShellClass::Get();
	HoloTerritoryType * terr = holo.Territories();
	HoloFront.clear();
	for (int x = 0; x < HOLO_TERRITORIES; x++) {
		terr[x].Code = 0;
	}
	if (!FirestormInstalled) return;
	std::unique_ptr<WDTTourType> tour(new WDTTourType);
	WDT_Tour_Read_Handle(Handle.c_str(), *tour);
	HoloTourDifficulty = tour->Difficulty;
	HoloTourCycle = tour->CycleID;
	HoloTourSide = tour->Side;
	holo.Set_Tour_Side(HoloTourSide);
	HoloTourLog = HoloTour::Decode_Log(tour->Log);
	Holo_Load_Territories(*tour, HoloTourLog, terr);
	for (int x = 0; x < HOLO_TERRITORIES; x++) {
		if (terr[x].Code >= 3) HoloFront.push_back(x);
	}
	for (int x = 0; x < HOLO_TERRITORIES; x++) HoloTourNames[x] = terr[x].Name;
	for (int x = 0; x < HOLO_TERRITORIES && x < WDT_TOUR_SLOTS; x++) HoloTourMet[x] = tour->Territory[x].ChallengeMet;
}


// The W3N pool (template.html:638-642): the first three front territories, then one line per row
// from live data, interleaved with the ambient lines. The tour's newest log line joins with the
// battle log (brief item 15).
std::vector<HoloNews::ItemType> ShellMenuClass::Holo_News_Pool(void)
{
	HoloShellClass const & holo = HoloShellClass::Get();
	std::vector<HoloNews::ItemType> live;
	// The last battle of the tour first (the tour log): who took it and where the front opens.
	if (!HoloTourLog.empty() && HoloTourLog[0].Slot >= 0 && HoloTourLog[0].Slot < HOLO_TERRITORIES) {
		HoloTour::LogEntryType const & e = HoloTourLog[0];
		std::string text = HoloTourNames[e.Slot] + " taken by " + (e.Winner == HoloTour::GDI ? "GDI" : "Nod");
		for (size_t i = 0; i < e.Opened.size(); i++) {
			text += (i == 0 ? " " DOT " Front opens on " : ", ") + HoloTourNames[std::clamp(e.Opened[i], 0, HOLO_TERRITORIES - 1)];
		}
		if (HoloTourMet[e.Slot] && e.Winner == ((HoloTourSide == 3 || HoloTourSide == 5) ? HoloTour::NOD : HoloTour::GDI)) {
			text += " " DOT " Challenge met";
		}
		live.push_back({"TOUR", text});
	}
	for (size_t i = 0; i < HoloFront.size() && i < 3; i++) {
		int const x = HoloFront[i];
		HoloTerritoryType const & t = holo.Territory(x);
		live.push_back(HoloNews::Front_Line(WDT_Slot_Theatre(x).Name, t.Name, t.Code == 3 ? "GDI" : "Nod"));
	}
	for (ShellItemType const & item : Items) {
		if (!item.Enabled) continue;
		if (item.Action == ACT_CAMPAIGN_PAGE) {
			if (HoloContinue == -2) Holo_Tiles(item);
			if (HoloContinue >= 0 && HoloContinueNext.Valid) {
				ShellCampaignNextType const & n = HoloContinueNext;
				std::string const side = HoloContinueNod ? "Nod" : "GDI";
				std::string text = n.LastName.empty() ? side + " campaign" : side + " wins " + n.LastName;
				text += " " DOT " Next order: " + n.Name;
				live.push_back({"CAMPAIGN", text});
			}
		} else if (item.Action == ACT_SKIRMISH && Game.IsValid) {
			char duration[32];
			Format_Duration(Game.Seconds, duration, sizeof(duration));
			std::string text = Handle + (Game.Won ? " takes " : " loses ") + std::string(Game.Map) + " in " + duration;
			if (Game.Streak >= 2) text += " " DOT " " + std::to_string(Game.Streak) + " wins running";
			live.push_back({item.Label, text});
		} else if (item.Action == ACT_MP_PAGE) {
			live.push_back({item.Label, "CnCNet " DOT " " + Network_Summary(Network)});
		}
	}
	return(HoloNews::Interleave(live, HoloNews::Ambient(Orbit.Down)));
}


void ShellMenuClass::Render_Holo_News(HoloPaletteType const & pal)
{
	std::vector<HoloNews::ItemType> const pool = Holo_News_Pool();
	int const n = HoloTicker.Index((int)pool.size());
	if (n < 0) return;
	HoloNews::ItemType const & q = pool[(size_t)n];
	HoloNewsKey = q.Key;
	Upper(HoloNewsKey);
	HoloNewsLine = q.Text;
	HoloNewsCounter.clear();
	Draw_Holo_News_Box(pal);
	Draw_Holo_News_Line(pal);
}


// The W3N box frame and left-aligned W3N mark (sprite 12).
void ShellMenuClass::Draw_Holo_News_Box(HoloPaletteType const & pal)
{
	HoloShellClass & holo = HoloShellClass::Get();
	HoloRectType const box = Holo_News_Rect();
	ShellCanvasClass & c = holo.Begin_Sprite(12, box);
	bool const nod = Holo_Nod();
	// The menu column's look (stage 2 reading 16): the rows' soft fill (the blur kept) and a hairline under it, no
	// frame and no rule beside the mark.
	c.Fill(box.X, box.Y, box.W, box.H, pal.RowBg, pal.RowBgAlpha);
	c.Fill(box.X, box.Y + box.H - 2.0f, box.W, 2.0f, pal.Hair);
	float const mark_h = 48.0f;
	float const mark_w = Holo_Mark_Width(Holo_W3N_Mark(nod), mark_h);
	float const left_w = mark_w + 68.0f;
	Holo_Draw_Mark(c, Holo_W3N_Mark(nod), box.X + 2.0f + (left_w - mark_w) * 0.5f, box.Y + (box.H - mark_h) * 0.5f, mark_h);
	HoloNewsKeyOverflow = 0.0f;
	HoloNewsKeyShown = 0;
	holo.Commit_Sprite(12);
}


// The item's one-line "CONTEXT - headline" (sprite 13).
void ShellMenuClass::Draw_Holo_News_Line(HoloPaletteType const & pal)
{
	HoloShellClass & holo = HoloShellClass::Get();
	HoloRectType const box = Holo_News_Rect();
	bool const nod = Holo_Nod();
	float const mark_w = Holo_Mark_Width(Holo_W3N_Mark(nod), 48.0f);
	float const left_w = mark_w + 68.0f;
	float const pad_left = box.X + 2.0f + left_w + 2.0f;
	HoloRectType const line{pad_left, box.Y + 2.0f, std::max(8.0f, box.W - 4.0f - left_w - 2.0f), box.H - 6.0f};
	float const lx = pad_left + 36.0f;
	float const right = box.X + box.W - 2.0f - 36.0f;
	float const room = std::max(0.0f, right - lx);
	std::string const tail = " - " + HoloNewsLine;

	ShellCanvasClass & l = holo.Begin_Sprite(13, line);
	auto measure_pair = [&](float s) {
		float const kw = HoloNewsKey.empty() ? 0.0f : l.Measure(HoloNewsKey.c_str(), SHELL_FONT_BODY_BOLD, s, 0.04f);
		float const tw = l.Measure(tail.c_str(), SHELL_FONT_BODY, s, 0.01f);
		return(kw + tw);
	};
	float const fitted = HoloText::Fit_Size(measure_pair, 32.0f, 24.0f, room);
	float const kw = HoloNewsKey.empty() ? 0.0f : l.Measure(HoloNewsKey.c_str(), SHELL_FONT_BODY_BOLD, fitted, 0.04f);
	float const total_w = kw + l.Measure(tail.c_str(), SHELL_FONT_BODY, fitted, 0.01f);
	float const overflow = std::max(0.0f, total_w - room);
	float const shift = overflow > 0.0f ? HoloText::Marquee_Offset(holo.Now(), overflow) : 0.0f;
	float const ty = Css_Text(box.Y + (box.H - fitted * 1.3f) * 0.5f, fitted);
	l.Set_Clip(lx, box.Y + 4.0f, room, box.H - 10.0f);
	if (!HoloNewsKey.empty()) {
		l.Text(lx - shift, ty, HoloNewsKey.c_str(), SHELL_FONT_BODY_BOLD, fitted, pal.White, SHELL_ALIGN_LEFT, 0.04f);
	}
	l.Text(lx - shift + kw, ty, tail.c_str(), SHELL_FONT_BODY, fitted, pal.Soft, SHELL_ALIGN_LEFT, 0.01f);
	l.Clear_Clip();
	HoloNewsWidth = std::min(total_w, room);
	HoloNewsLineOverflow = overflow;
	HoloNewsLineShown = HoloText::Marquee_Step(holo.Now(), overflow, holo.Frame_Scale());
	holo.Commit_Sprite(13);
}


// A line of the page that is never cut (decision 31): one that scrolls goes to a sprite of its own (HoloMarquees).
float ShellMenuClass::Holo_Page_Line(ShellCanvasClass & canvas, float x, float y, float room, char const * text, ShellFontType font, float size, float floor,
	unsigned rgb, float tracking, ShellAlignType align, int alpha)
{
	return(HoloMarquees.Line(canvas, x, y, room, text, font, size, floor, rgb, tracking, align, alpha));
}


void ShellMenuClass::Holo_Pass(LARGE_INTEGER * t_page, LARGE_INTEGER * t_scene, double intro_time)
{
	HoloShellClass & holo = HoloShellClass::Get();
	double const dt = holo.Tick(intro_time >= 0.0 ? intro_time + 1.0 / 60.0 : -1.0);
	ShellThemeMode const theme = Holo_Theme();
	bool const nod = (theme == SHELL_THEME_NOD);
	bool const neutral = (theme == SHELL_THEME_UNASSIGNED);
	HoloPaletteType const & pal = Holo_Palette_For(theme);
	HoloFrameType & frame = holo.Begin_Frame(Scale, OffX, OffY);
	if (holo.Layers_Lost()) {
		StaticDirty = true;
		HoloSecond = -1;
	}
	if ((int)theme != HoloSchemeTheme) {
		HoloSchemeFade = HoloSchemeTheme >= 0 && !holo.Layers_Lost();
		HoloSchemeTheme = (int)theme;
		HoloSchemeNod = (int)nod;
		StaticDirty = true;
		HoloSecond = -1;
	}
	if (HoloMarquees.Page_Due(holo.Now()) || HoloLogos.Page_Due(holo.Now()) || BackupShown != Shell_Backup_Note_Key()) StaticDirty = true;
	if (StaticDirty) {
		Render_Holo_Page();
	}
	if (t_page != nullptr) {
		QueryPerformanceCounter(t_page);
	}

	holo.Set_Scheme_Theme(theme);
	for (auto const & hit : Hits) {
		auto & layout = frame.Layout;
		if (hit.Item < 0 || hit.Item >= (int)Items.size()) continue;
		if (layout.Count < HoloLayoutType::MaxItems) {
			layout.Items[layout.Count++] = {hit.X, hit.Y, hit.W, hit.H};
		}
		if (hit.Item == (int)Items.size() - 1) {
			float const top = Page == PAGE_MAIN ? Holo_Top_Row(0).Y : 454.0f;
			layout.Deck = {hit.X, top, hit.W, hit.Y + hit.H - top};
			break;
		}
	}

	// MenuStudio globe reactivity: every page and Home row drives the live viewport.
	ShellItemType const * item = (Focus >= 0 && Focus < (int)Items.size()) ? &Items[Focus] : nullptr;
	HoloViewMode view_mode = HOLO_VIEW_EARTH;
	std::string camp_stage;
	int camp_target_key = -1;
	bool camp_nod = nod;
	bool has_pin = false;
	double pin_lat = 0.0;
	double pin_lon = 0.0;
	bool hold_aim = false;
	bool mono_globe = true;
	bool use_map_theme = false;
	bool map_nod = nod;
	bool map_neutral = neutral;
	float dim = 1.0f;
	int spot = -1;
	HoloOrderCalloutType order;
	HoloOrderQuick = QUICK_NONE;
	HoloOrderRect = {};

	if (Page == PAGE_CAMPAIGN && item != nullptr && item->Action == ACT_CAMPAIGN) {
		view_mode = HOLO_VIEW_EARTH;
		camp_nod = item->Faction == 1;
		bool const fs = (item->Preview == PREVIEW_CAMPAIGN_FS);
		Resolve_Campaign_Map_Stage(nullptr, fs, camp_nod, camp_stage, camp_target_key, pin_lat, pin_lon);
		has_pin = true;
		hold_aim = true;
		mono_globe = true;
		use_map_theme = true;
		map_nod = camp_nod;
		map_neutral = false;
		double const aim_lat = std::min(30.0 + 0.72 * std::max(0.0, pin_lat - 40.0), pin_lat + 3.0);
		holo.Aim(std::min(aim_lat, 60.0), pin_lon + (pin_lat > 58.0 ? 48.0 : 35.0));
		order.Active = true;
		order.Nod = camp_nod;
		order.Lat = pin_lat;
		order.Lon = pin_lon;
		// The selected row already identifies the act and faction.
		order.Operation = Shell_From_Ansi(item->Label);
		size_t const title = order.Operation.find(" - ");
		if (title != std::string::npos) {
			order.Operation.erase(0, title + 3);
		}
		order.Verb = Under_Way(item->Campaign) != nullptr ? "CONTINUE" : "LAUNCH CAMPAIGN";
	} else if (Page == PAGE_CAMPAIGN && item != nullptr && item->Action == ACT_CAMPAIGN_LOAD && !Saves.empty()) {
		view_mode = HOLO_VIEW_ARCHIVE;
		Ensure_Archive_Items(dt);
		dim = 0.72f;
	} else if (Page == PAGE_MULTIPLAYER || (Page == PAGE_MAIN && item != nullptr && item->Action == ACT_MP_PAGE)) {
		view_mode = HOLO_VIEW_RELAYS;
		mono_globe = true;
	} else if (Page == PAGE_MAIN && item != nullptr && item->Action == ACT_OPTIONS) {
		view_mode = HOLO_VIEW_CHIP;
		hold_aim = true;
	} else if (Page == PAGE_MAIN && item != nullptr && item->Action == ACT_SKIRMISH) {
		view_mode = HOLO_VIEW_SKIRMISH;
		Ensure_Skirmish_Preview();
		dim = 0.52f;
	} else if (Page == PAGE_MAIN && item != nullptr && item->Action == ACT_LOAD && !Saves.empty()) {
		view_mode = HOLO_VIEW_ARCHIVE;
		Ensure_Archive_Items(dt);
		dim = 0.72f;
	} else if (Page == PAGE_MAIN && item != nullptr && item->Action == ACT_WDT) {
		view_mode = HOLO_VIEW_TOUR;
		mono_globe = false;
		HoloSpotTime += dt;
		if (HoloSpotTime > 9.0) {
			HoloSpotTime = 0.0;
			HoloSpotIndex++;
		}
		if (!HoloFront.empty() && holo.Globe_Ready()) {
			spot = HoloFront[(size_t)HoloSpotIndex % HoloFront.size()];
			HoloTerritoryType const & ter = holo.Territory(spot);
			if (ter.Placed) {
				if (spot != HoloSpot) holo.Aim(ter.Lat, ter.Lon);
				order.Active = true;
				order.Tour = true;
				order.Nod = (ter.Code == 4);
				order.Lat = ter.Lat;
				order.Lon = ter.Lon;
				order.Origin = HoloTour::Front_Label(order.Nod ? HoloTour::NOD : HoloTour::GDI);
				order.Operation = ter.Name;
				order.Verb = HoloTourSide == 0 ? "START TOUR" : "VIEW FRONT";
				HoloOrderQuick = QUICK_WDT;
			}
		}
		hold_aim = spot >= 0;
	} else if (Page == PAGE_MAIN && item != nullptr && item->Action == ACT_CAMPAIGN_PAGE) {
		view_mode = HOLO_VIEW_EARTH;
		mono_globe = true;
		use_map_theme = false;
		if (HoloContinue == -2) Holo_Tiles(*item);
		bool const featured_nod = neutral ? (HoloContinue >= 0 ? HoloContinueNod : false) : nod;
		camp_nod = featured_nod;
		bool const cont_match = (HoloContinue >= 0 && HoloContinueNod == camp_nod);
		bool const fs = cont_match ? HoloContinueFS : false;
		char const * code = (cont_match && HoloContinueNext.Valid) ? HoloContinueNext.Code.c_str() : (camp_nod ? "NOD00" : "GDI00");
		Resolve_Campaign_Map_Stage(code, fs, camp_nod, camp_stage, camp_target_key, pin_lat, pin_lon);
		has_pin = true;
		hold_aim = true;
		double const aim_lat = std::min(30.0 + 0.72 * std::max(0.0, pin_lat - 40.0), pin_lat + 3.0);
		holo.Aim(std::min(aim_lat, 60.0), pin_lon + (pin_lat > 58.0 ? 48.0 : 35.0));
		order.Active = true;
		order.Nod = camp_nod;
		order.Lat = pin_lat;
		order.Lon = pin_lon;
		order.Operation = (cont_match && HoloContinueNext.Valid) ? HoloContinueNext.Name : (camp_nod ? "BROTHERHOOD CAMPAIGN" : "GDI CAMPAIGN");
		order.Verb = (cont_match && HoloContinueNext.Valid) ? "CONTINUE" : "OPEN CAMPAIGNS";
		HoloOrderQuick = (cont_match && HoloContinueNext.Valid) ? QUICK_CONTINUE : QUICK_NONE;
	} else {
		view_mode = HOLO_VIEW_EARTH;
		mono_globe = true;
	}

	HoloSpot = spot;
	holo.Set_View_Mode(view_mode);
	holo.Set_Highlight(-1, spot);
	if (intro_time >= 0.0) {
		// Hold the opening camera through the dissolve, then ease to the profile's current campaign.
		holo.Aim(30.0, nod ? 53.325 : -76.623);
		hold_aim = true;
	} else {
		holo.Set_Pointer(To_Design_X(Get_Mouse_X()), To_Design_Y(Get_Mouse_Y()));
	}
	holo.Step_Globe(dt, HoloDome::Layout_Studio(), mono_globe, use_map_theme ? map_nod : nod, hold_aim, use_map_theme ? map_neutral : neutral);

	float const chip_w = holo.View_Weight(HOLO_VIEW_CHIP);
	float const arch_w = holo.View_Weight(HOLO_VIEW_ARCHIVE);
	float const skir_w = holo.View_Weight(HOLO_VIEW_SKIRMISH);
	float const globe_dim = std::lerp(dim, 0.32f, skir_w);
	if (chip_w < 0.99f) {
		holo.Fill_Globe(spot, globe_dim, map_nod, map_neutral, use_map_theme);
		HoloHudType hud;
		hud.Menu = true;
		hud.Nod = use_map_theme ? map_nod : nod;
		hud.Neutral = use_map_theme ? map_neutral : neutral;
		hud.Spot = spot;
		hud.ContactDown = Orbit.Down;
		hud.CampaignStage = camp_stage;
		hud.CampaignTargetKey = camp_target_key;
		hud.CampaignNod = camp_nod;
		hud.HasTargetPin = has_pin;
		hud.TargetLat = pin_lat;
		hud.TargetLon = pin_lon;
		hud.Order = order;
		hud.OutOrderHit = &HoloOrderRect;
		hud.HideOrbits = (view_mode == HOLO_VIEW_ARCHIVE || view_mode == HOLO_VIEW_SKIRMISH);
		hud.ShowRelayRegions = (view_mode == HOLO_VIEW_RELAYS);
		hud.HudOpacity = (1.0f - std::max(arch_w, skir_w) * 0.65f) * (1.0f - skir_w);
		if (hud.HudOpacity > 0.01f) holo.Draw_Hud(hud);
	}
	if (chip_w > 0.01f) {
		holo.Fill_Chip_Theme(dt, theme, false, chip_w);
	}
	if (arch_w > 0.01f && !ArchiveItems.empty()) {
		holo.Draw_Archive_View(ArchiveItems, ArchiveIndex, ArchiveHover, theme, arch_w, ArchiveTurn);
	}
	if (skir_w > 0.01f) {
		bool const drew_video = Holo_Skirmish_Feed(pal, skir_w);
		if (!drew_video) {
			holo.Draw_Skirmish_Preview(SkirmishPreview, theme, skir_w);
		}
	}
	if (skir_w <= 0.01f && view_mode != HOLO_VIEW_SKIRMISH) {
		if (HoloFeed.Video != nullptr || HoloFeed.Movie != nullptr || GpuShell_Has_Layer(HOLO_FEED_0)) {
			Holo_Feeds_Stop();
		}
	}

	holo.Add_Page();
	if (WordmarkPresent) {
		holo.Add_Title_Wordmark(186.0f, 62.0f, 656.0f, true);
	}
	HoloLogos.Pass();
	HoloMarquees.Pass();

	// Retired W3N bar on Home: no blur region under it.
	frame.Blur = {0.0f, 0.0f, 0.0f, 0.0f};
	frame.BlurSigma = 0.0f;

	for (int i = 0; i < (int)HoloTiles.size() && i < 4; i++) {
		if (Holo_Tile_Moved(i)) Draw_Holo_Tile(pal, i);
	}
	for (int i = 0; i < (int)HoloTiles.size() && i < 4; i++) {
		holo.Add_Sprite(8 + i);
		if (HoloTiles[i].Bar >= 0.0f) {
			HoloRectType const r = Holo_Tile_Rect(i, (int)HoloTiles.size());
			holo.Add_Fill(r.X + 22.0f, r.Y + r.H - 12.0f, r.W - 44.0f, 4.0f, 0x2E000000u | pal.White);
			holo.Add_Fill(r.X + 22.0f, r.Y + r.H - 12.0f, (r.W - 44.0f) * HoloTiles[i].Bar, 4.0f, 0xFF000000u | pal.Signal);
		}
	}
	if (Shell_Logo_Speaking() && HoloAnnouncer.W > 0.0f) {
		uint32_t const glow = 0xFF000000u | pal.Signal;
		HoloRectType const & a = HoloAnnouncer;
		holo.Add_Fill(a.X, a.Y + a.H - 4.0f, a.W, 4.0f, glow);
	}
	if (intro_time >= 0.0) Draw_Menu_Intro(frame, intro_time);
	if (t_scene != nullptr) {
		QueryPerformanceCounter(t_scene);
	}
	holo.Present();
}


bool ShellMenuClass::Holo_Skirmish_Feed(HoloPaletteType const & pal, float opacity)
{
	(void)pal;
	if (AccessOptions.ReduceFlashes != ACCESS_FLASHES_FULL || opacity <= 0.01f) {
		return(false);
	}
	HoloShellClass & holo = HoloShellClass::Get();
	unsigned const generation = GpuShell_Generation();
	int const layer = HOLO_FEED_0;
	float elapsed = 0.0f;
	{
		FeedStateType & state = HoloFeed;
		if (state.FeedSurface == nullptr) state.FeedSurface = new DSurface(1024, 768);
		Feed_Swap(state);
		HoloNative = true;
		HoloFeedMode = true;
		HoloWindowSeen = true;
		HoloPicture = HoloPictureType();
		Render_View(PREVIEW_SKIRMISH);
		HoloFeedMode = false;
		HoloNative = false;
		HoloWindowSeen = false;

		if (!HoloPicture.Canvas && MovieHasFrame && NativeWidth > 0 && NativeHeight > 0) {
			if (HoloPicture.Noise) {
				// Keep existing steady video frame in Skirmish viewfinder rather than snapping aspect to 640x360 CRT noise.
			} else if (MovieFrames != HoloSlotFrames || HoloSlotGeneration != generation || !GpuShell_Has_Layer(layer)) {
				if (NativeIs16 && Native16.size() >= (size_t)NativeWidth * NativeHeight) {
					GpuShell_Upload_16(layer, Native16.data(), NativeWidth, NativeWidth, NativeHeight, !Shell_Surface_Is_565());
				} else if (!NativeIs16 && NativePlanes.size() == (size_t)NativeWidth * NativeHeight * 3 / 2) {
					GpuShell_Upload_Nv12(layer, NativePlanes.data(), NativeWidth, NativeHeight, NativeBt709, NativeFull);
				}
				HoloSlotFrames = MovieFrames;
				HoloSlotGeneration = generation;
			}
		}
		HoloSlotDip = HoloPicture.Dip;
		DWORD const now = Feed_Now();
		if (VideoActive && VideoLength > 0) {
			elapsed = std::clamp((float)(now - VideoStart) / (float)VideoLength, 0.0f, 1.0f);
		} else if (SegmentLength > 0) {
			elapsed = std::clamp((float)(now - SegmentStart) / (float)SegmentLength, 0.0f, 1.0f);
		} else {
			elapsed = (float)(std::fmod(holo.Now(), 10.0) / 10.0);
		}
		Feed_Swap(state);
	}

	int tw = 0, th = 0;
	if (!GpuShell_Layer_Size(layer, &tw, &th) || tw <= 0 || th <= 0) {
		return(false);
	}

	holo.Draw_Skirmish_Scrim(opacity);

	// MenuStudio pop-up viewfinder rect (skirmish.js:65-72 x2).
	float const base_w = 2120.0f;
	float const aspect = (float)th / (float)tw;
	float const base_h = std::clamp(base_w * aspect, 880.0f, 1260.0f);
	float const pop = 0.92f + 0.08f * opacity;
	float const vw = base_w * pop;
	float const vh = base_h * pop;
	float const vx = 2624.0f - vw * 0.5f;
	float const vy = 1040.0f - vh * 0.5f;

	HoloDrawType draw;
	draw.Kind = HOLO_DRAW_FEED;
	draw.Layer = layer;
	draw.Rect = {vx, vy, vw, vh};
	double const want = (double)vw / vh;
	double const have = (double)tw / th;
	if (have > want) {
		draw.U0 = (float)((1.0 - want / have) * 0.5);
		draw.U1 = 1.0f - draw.U0;
	} else {
		draw.V0 = (float)((1.0 - have / want) * 0.5);
		draw.V1 = 1.0f - draw.V0;
	}
	draw.Opacity = opacity * std::clamp(HoloSlotDip / 256.0f, 0.0f, 1.0f);
	holo.Add_Draw(draw);
	if (Options.MenuScanlines) {
		HoloDrawType scan;
		scan.Kind = HOLO_DRAW_SCAN;
		scan.Rect = {vx, vy, vw, vh};
		scan.Opacity = opacity * 0.85f;
		holo.Add_Draw(scan);
	}

	// Four crisp corner viewfinder L-brackets (#E5E9CE).
	float const off = 14.0f;
	float const bw = 5.2f;
	float const arm_x = 78.0f;
	float const arm_y = 50.0f;
	uint32_t const bracket_col = 0xFFE5E9CEu;
	// Top-left
	holo.Add_Fill(vx - off, vy - off, arm_x, bw, bracket_col, opacity);
	holo.Add_Fill(vx - off, vy - off, bw, arm_y, bracket_col, opacity);
	// Top-right
	holo.Add_Fill(vx + vw + off - arm_x, vy - off, arm_x, bw, bracket_col, opacity);
	holo.Add_Fill(vx + vw + off - bw, vy - off, bw, arm_y, bracket_col, opacity);
	// Bottom-left
	holo.Add_Fill(vx - off, vy + vh + off - bw, arm_x, bw, bracket_col, opacity);
	holo.Add_Fill(vx - off, vy + vh + off - arm_y, bw, arm_y, bracket_col, opacity);
	// Bottom-right
	holo.Add_Fill(vx + vw + off - arm_x, vy + vh + off - bw, arm_x, bw, bracket_col, opacity);
	holo.Add_Fill(vx + vw + off - bw, vy + vh + off - arm_y, bw, arm_y, bracket_col, opacity);

	// Playback progress bar below the viewfinder.
	float const py = vy + vh + 48.0f;
	holo.Add_Fill(vx + 6.0f, py, vw - 12.0f, 4.0f, 0x4A000000u | pal.Signal, opacity);
	unsigned const ink = 0xFF000000u | pal.Signal;
	holo.Add_Fill(vx + 6.0f, py - 1.0f, (vw - 12.0f) * elapsed, 6.0f, ink, opacity);
	return(true);
}


// Test only (HoloShot): a still of each state of the menu at a fixed clock.
void ShellMenuClass::Holo_Shoot(char const * folder)
{
	std::error_code ec;
	std::filesystem::create_directories(folder, ec);
	HoloShellClass & holo = HoloShellClass::Get();

	auto shoot = [&](char const * name, int passes = 123, std::function<bool()> ready = nullptr) {
		StaticDirty = true;
		HoloSecond = -1;
		// Two seconds of 1/60 s steps before the still, so the dome, corona and pulses have settled.
		holo.Freeze(Holo_Shot_Clock() - passes / 60.0);
		LARGE_INTEGER t0, t1, freq;
		QueryPerformanceFrequency(&freq);
		QueryPerformanceCounter(&t0);
		for (int pass = 0; pass < passes; pass++) {
			Windows_Message_Handler();
			Holo_Pass();
		}
		QueryPerformanceCounter(&t1);
		DebugString("HoloShot: %s passes %.2f ms each\n", name, (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)freq.QuadPart / passes);
		if (ready) {
			int extra = 0;
			for (; extra < 1000 && !ready(); extra++) {
				Windows_Message_Handler();
				Holo_Pass();
				Sleep(10);
			}
			DebugString("HoloShot: %s waited %d passes for its picture (%s)\n", name, extra, ready() ? "ready" : "NOT READY");
		}
		std::string const path = std::string(folder) + "\\" + name + ".png";
		bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
		for (int pass = 0; pass < 3; pass++) {
			Windows_Message_Handler();
			Holo_Pass();
		}
		bool const written = Backend_Wait_Screenshots(5000);
		DebugString("HoloShot: %s %s\n", name, asked && written ? "saved" : "FAILED");
	};
	auto find = [&](ShellActionType action) {
		for (int index = 0; index < (int)Items.size(); index++) {
			if (Items[index].Action == action) return(index);
		}
		return(-1);
	};

	Page = PAGE_MAIN;
	Build_Items();
	// The globe's rasters are built on a worker thread; the stills wait for them (at most 20 s).
	for (int wait = 0; wait < 2000 && !holo.Globe_Ready(); wait++) {
		Windows_Message_Handler();
		Holo_Pass();
		Sleep(10);
	}
	{
		char shot_set[64] = "";
		ConfigINI.Get_String("Benchmark", "HoloShotSet", "", shot_set, sizeof(shot_set));
		if (_stricmp(shot_set, "updater") == 0) {
			// Wait for the live UpdateService background check against the configured feed URL.
			{
				UpdateSnapshot const initial = UpdateService::Instance().Snapshot();
				if (!initial.update_checked && !initial.Is_Busy()) {
					UpdateService::Instance().Check_For_Updates();
				}
			}
			for (int wait = 0; wait < 600; ++wait) {
				UpdateSnapshot const snap = UpdateService::Instance().Snapshot();
				if (snap.update_checked && !snap.Is_Busy()) break;
				Windows_Message_Handler();
				Holo_Pass();
				Sleep(20);
			}
			struct UpdaterModalShot { decltype(shoot) * Shoot; char const * Scheme; };
			auto umodal = [](void * context, char const * state) {
				UpdaterModalShot const & m = *static_cast<UpdaterModalShot *>(context);
				char still[64];
				snprintf(still, sizeof(still), "updater_%s_%s", state, m.Scheme);
				(*m.Shoot)(still, 24, nullptr);
			};
			UpdateSnapshot const live = UpdateService::Instance().Snapshot();

			// GDI theme: main menu with persistent update badge + Update Available + Patch Notes + live Download Progress.
			HoloSchemeShot = 0;
			Page = PAGE_MAIN;
			Build_Items();
			Focus = std::max(0, find(ACT_CAMPAIGN_PAGE));
			shoot("updater_main_badge_gdi", 45);

			UpdateSnapshot prog_sample = live;
			prog_sample.phase = UpdatePhase::Downloading;
			prog_sample.stage_label = "Downloading update...";
			prog_sample.can_cancel = true;
			prog_sample.bytes_total = live.download_bytes > 0 ? live.download_bytes : 96259276ull;
			prog_sample.bytes_done = (prog_sample.bytes_total * 46ull) / 100ull;
			prog_sample.files_total = live.files_to_update > 0 ? live.files_to_update : 40ull;
			prog_sample.files_done = (prog_sample.files_total * 45ull) / 100ull;
			prog_sample.current_file = "HD/Terrain/Temperate/T_CLIFF01.DDS";
			UpdaterModalShot gdi_ctx = {&shoot, "gdi"};
			Shell_Update_Holo_Shoot(umodal, &gdi_ctx, &prog_sample);

			// Also capture Verify & Repair integrity report modal in GDI theme.
			UpdateSnapshot verify_sample = live;
			verify_sample.phase = UpdatePhase::VerifyNeedsRepair;
			verify_sample.verify_checked_count = live.unchanged_files + live.files_to_update;
			if (verify_sample.verify_checked_count == 0) verify_sample.verify_checked_count = 450;
			verify_sample.verify_missing_count = 1;
			verify_sample.verify_corrupted_count = 1;
			verify_sample.repair_file_count = 2;
			verify_sample.repair_download_bytes = live.download_bytes > 0 ? live.download_bytes : 1482048ull;
			verify_sample.verify_affected_files = {"Game.exe", "EXPAND99.MIX"};
			verify_sample.is_offline_only = false;
			UpdateSnapshot const * verify_ptr = &verify_sample;
			// Capture just the verify view by passing a small helper via Shell_Update_Holo_Shoot on Nod + GDI.
			// Nod theme: main menu with persistent badge + Update Available modal + Verify & Repair modal.
			HoloSchemeShot = 1;
			holo.Set_Scheme_Theme(Holo_Theme());
			shoot("updater_main_badge_nod", 45);
			UpdaterModalShot nod_ctx = {&shoot, "nod"};
			Shell_Update_Holo_Shoot(umodal, &nod_ctx, verify_ptr);

			// Version modal showing UPDATES status row + Check for Updates / Verify & Repair buttons (GDI).
			HoloSchemeShot = 0;
			holo.Set_Scheme_Theme(Holo_Theme());
			for (int pass = 0; pass < 3; ++pass) { Windows_Message_Handler(); Holo_Pass(); }
			UpdaterModalShot ver_ctx = {&shoot, "version_gdi"};
			Shell_Version_Holo_Shoot(umodal, &ver_ctx);

			// Options GAME tab showing native GAME UPDATES group (GDI theme).
			Holo_Take_Page_Cover();
			Shell_Options_Updater_Holo_Shoot(folder);
			Holo_Back_From_Page();

			HoloSchemeShot = -1;
			return;
		}
	}
	// The logos that turn (HoloShotSet=logos): at rest, part way through a turn and at rest again, on every page that
	// has them, and six seconds of the campaign page at 15 frames a second.
	if (Holo_Shot_Logos()) {
		char const * const schemes[2] = {"gdi", "nod"};
		auto point = [&](bool on, ShellActionType action) {
			MouseOnAction = on;
			MouseAction = action;
			MouseArg = 0;
			StaticDirty = true;
		};
		auto still = [&](std::string const & name, int passes) {shoot(name.c_str(), passes);};
		for (int nod = 0; nod < 2; nod++) {
			HoloSchemeShot = nod;
			std::string const base = std::string("logos_") + schemes[nod];
			Page = PAGE_MAIN;
			Build_Items();
			// In the run's own profile: GDI at the fork after its second mission with the first branch passed over, then
			// Firestorm Nod two missions in.
			int const played = (int)CampaignClass::From_Name(nod ? "NODFS" : "GDI1");
			for (char const * map : {nod ? "FSNOD01.MAP" : "GDI1A.MAP", nod ? "FSNOD02.MAP" : "GDI2A.MAP"}) {
				Profiles.Record_Mission_Won(played, map, 120, DIFF_NORMAL, DIFF_NORMAL);
			}
			if (!nod) Profiles.Record_Resume(played, 3, "GDI3B.MAP");
			HoloContinue = -2;
			Focus = std::max(0, find(ACT_CAMPAIGN_PAGE));
			point(false, ACT_LOGO);
			still(base + "_menu", 60);
			point(true, ACT_LOGO);
			still(base + "_menu_advisor", 24);
			bool const turned = HoloLogos.Turning(LOGO_ADVISOR);
			ShellActionType const other = nod ? ACT_THEME_GDI : ACT_THEME_NOD;
			int const key = nod ? LOGO_THEME_GDI : LOGO_THEME_NOD;
			point(true, other);
			still(base + "_menu_theme", 24);
			bool const both = turned && HoloLogos.Turning(key);	// each still sets the clock back, which ends the first turn
			point(false, other);
			still(base + "_menu_rest", 260);
			DebugString("HoloInput: logos: %s menu logos turn, finish and rest: %s\n", schemes[nod],
				both && !HoloLogos.Turning(LOGO_ADVISOR) && !HoloLogos.Turning(key) ? "ok" : "FAILED");
			int const row = find(ACT_SKIRMISH);
			MouseItem = row;
			Hover_Dwell(false, 1000);
			Hover_Dwell(false, 2000);
			bool const rested = row >= 0 && Focus != row;
			Hover_Dwell(true, 3000);
			Hover_Dwell(false, 4000);
			DebugString("HoloInput: logos %s: only a pointer that moved takes the focus: %s\n", schemes[nod], rested && Focus == row ? "ok" : "FAILED");
			MouseItem = -1;
			LastHoverSfx = 0;
			Page = PAGE_CAMPAIGN;
			Build_Items();
			for (ShellItemType const & item : Items) {
				if (item.Action != ACT_CAMPAIGN || !item.Enabled) continue;
				ShellCampaignNextType const * const next = Under_Way(item.Campaign);
				DebugString("HoloShot: campaign %d %s: %s %s\n", item.Campaign, item.Label, next != nullptr ? "goes on at" : "starts",
					next != nullptr ? next->Name.c_str() : "");
				if (nod == 0) Shell_Missions_Start_Probe(item.Campaign, item.Faction == 1);
			}
			for (int index = 0; index < (int)Items.size(); index++) {
				if (Items[index].Action == ACT_CAMPAIGN && Items[index].Faction == nod && Items[index].Preview == PREVIEW_CAMPAIGN_FS) Focus = index;
			}
			still(base + "_campaigns", 24);
			Holo_Take_Page_Cover();
			Shell_Pages_Holo_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
		}
		Holo_Take_Page_Cover();
		Shell_WDT_Holo_Shoot(folder);
		Holo_Back_From_Page();
		auto const modal = [](void * context, char const * state) {
			(*static_cast<decltype(shoot) *>(context))((std::string("logos_profile_") + state).c_str(), 24, nullptr);
		};
		Shell_Profile_Holo_Shoot(modal, &shoot);
		Holo_Take_Page_Cover();
		LoadOptionsClass::Holo_Shoot(folder, "nod", LoadOptionsClass::LOAD);
		Holo_Back_From_Page();
		Page = PAGE_CAMPAIGN;
		Build_Items();
		still("logos_seq_start", 60);
		int saved = 0;
		for (int frame = 0; frame < 90; frame++) {
			if (frame == 0 || frame == 24) {
				Focus = frame == 0 ? 2 : 3;
				StaticDirty = true;
			}
			if (frame == 40) point(true, ACT_LOGO);
			if (frame == 52) point(true, ACT_THEME_GDI);
			if (frame == 60) point(false, ACT_LOGO);
			char name[48];
			snprintf(name, sizeof(name), "logos_seq_%03d", frame);
			std::string const path = std::string(folder) + "\\" + name + ".png";
			bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
			for (int pass = 0; pass < 4; pass++) {
				Windows_Message_Handler();
				Holo_Pass();
			}
			if (asked && Backend_Wait_Screenshots(5000)) saved++;
		}
		DebugString("HoloShot: logos_seq %d of 90 frames saved\n", saved);
		Shell_CnCNet_Holo_Shoot(folder, "nod");
		int const fork = (int)CampaignClass::From_Name("GDI1");
		DebugString("HoloInput: logos: the campaign goes on at %s: %s\n", Shell_Campaign_Next(fork).Code.c_str(),
			Shell_Campaign_Next(fork).Code == "3B" && Shell_Campaign_Continue(fork, false, DIFF_NORMAL) == 1 ? "ok" : "FAILED");
		HoloSchemeShot = -1;
		return;
	}
	if (Holo_Shot_Archive()) {
		HoloSchemeShot = 1;
		Focus = std::max(0, find(ACT_CAMPAIGN_PAGE));
		shoot("archive_globe");
		Focus = std::max(0, find(ACT_LOAD));
		shoot("archive_first", 60);
		Step_Archive(1);
		shoot("archive_next", 36);
		Holo_Take_Page_Cover();
		if (!ArchiveItems.empty()) LoadOptionsClass::Request_Selection(ArchiveItems[ArchiveIndex].File);
		LoadOptionsClass::Holo_Shoot(folder, "nod", LoadOptionsClass::LOAD);
		Holo_Back_From_Page();
		HoloSchemeShot = -1;
		return;
	}
	// Coming back (HoloShotSet=back): in each scheme the menu before, then again after every page opened from it, all at
	// the same clock. Each back_* still must match its scheme's back_*_before.
	if (Holo_Shot_Back()) {
		struct ContextType {char const * Folder; char const * Scheme; bool Nod;};
		struct PageType {char const * Name; void (*Shoot)(ContextType const & c);};
		PageType const pages[] = {
			{"achievements", [](ContextType const & c) {Shell_Achievements_Holo_Shoot(c.Folder, c.Scheme);}},
			{"stats", [](ContextType const & c) {Shell_Stats_Holo_Shoot(c.Folder, c.Scheme);}},
			{"cncnet", [](ContextType const & c) {Shell_CnCNet_Holo_Shoot(c.Folder, c.Scheme);}},
			{"cutscenes", [](ContextType const & c) {Shell_Cutscenes_Holo_Shoot(c.Folder, c.Scheme, c.Nod);}},
			{"duel", [](ContextType const & c) {Shell_Duel_Holo_Shoot(c.Folder, c.Scheme);}},
			{"load", [](ContextType const & c) {LoadOptionsClass::Holo_Shoot(c.Folder, c.Scheme, LoadOptionsClass::LOAD);}},
			{"credits", [](ContextType const & c) {Shell_Credits_Holo_Shoot(c.Folder, c.Scheme);}},
			{"pages", [](ContextType const & c) {Shell_Pages_Holo_Shoot(c.Folder, c.Scheme);}},
			{"wdt", [](ContextType const & c) {Shell_WDT_Holo_Shoot(c.Folder);}},
		};
		for (int nod = 0; nod < 2; nod++) {
			ContextType const context = {folder, nod ? "nod" : "gdi", nod == 1};
			std::string const stem = std::string("back_") + context.Scheme + "_";
			auto still = [&](char const * name) {
				HoloSchemeShot = nod;
				Focus = std::max(0, find(ACT_CAMPAIGN_PAGE));
				shoot((stem + name).c_str());
			};
			still("before");
			for (PageType const & page : pages) {
				Holo_Take_Page_Cover();
				page.Shoot(context);
				Holo_Back_From_Page();
				still(page.Name);
			}
			// The menu's own pages, left as the player leaves them.
			for (ShellPageType sub : {PAGE_CAMPAIGN, PAGE_MULTIPLAYER}) {
				Page = sub;
				Build_Items();
				shoot((stem + (sub == PAGE_CAMPAIGN ? "page_campaign" : "page_multiplayer")).c_str(), 60);
				Page = PAGE_MAIN;
				Build_Items();
				still(sub == PAGE_CAMPAIGN ? "from_campaign" : "from_multiplayer");
			}
		}
		HoloSchemeShot = -1;
		return;
	}
	// MenuStudio/Globe full verification set (HoloShotSet=studio).
	if (Holo_Shot_Studio()) {
		struct { int Shot; char const * Name; } const themes[] = {
			{2, "unassigned"},
			{0, "gdi"},
			{1, "nod"},
		};
		for (auto const & th : themes) {
			HoloSchemeShot = th.Shot;
			Page = PAGE_MAIN;
			Build_Items();
			Focus = std::max(0, find(ACT_CAMPAIGN_PAGE));
			std::string nm = std::string("studio_main_") + th.Name;
			shoot(nm.c_str(), 45);
		}
		// Mission select screens (GDI and Nod) on the holotable.
		{
			if (Campaigns.Count() == 0) Init_Campaigns();
			int const gdi_camp = (int)CampaignClass::From_Name("GDI1");
			int const nod_camp = (int)CampaignClass::From_Name("NOD1");
			if (gdi_camp >= 0) {
				HoloSchemeShot = 0;
				Holo_Take_Page_Cover();
				Shell_Missions_Holo_Shoot(folder, "studio_gdi", gdi_camp, false, "GDI CAMPAIGN");
				Holo_Back_From_Page();
			}
			if (nod_camp >= 0) {
				HoloSchemeShot = 1;
				Holo_Take_Page_Cover();
				Shell_Missions_Holo_Shoot(folder, "studio_nod", nod_camp, true, "NOD CAMPAIGN");
				Holo_Back_From_Page();
			}
		}
		// Every Home row preview in GDI theme.
		HoloSchemeShot = 0;
		Page = PAGE_MAIN;
		Build_Items();
		struct { ShellActionType Act; char const * Name; } const rows[] = {
			{ACT_CAMPAIGN_PAGE, "studio_row_campaigns"},
			{ACT_WDT, "studio_row_wdt"},
			{ACT_SKIRMISH, "studio_row_skirmish"},
			{ACT_MP_PAGE, "studio_row_mp"},
			{ACT_OPTIONS, "studio_row_options"},
			{ACT_LOAD, "studio_row_saves"},
			{ACT_STATS, "studio_row_stats"},
			{ACT_ACHIEVEMENTS, "studio_row_achieve"},
			{ACT_QUIT, "studio_row_quit"},
		};
		for (auto const & rw : rows) {
			int const idx = find(rw.Act);
			if (idx >= 0) {
				Focus = idx;
				if (rw.Act == ACT_SKIRMISH) {
					shoot(rw.Name, 55, []() {
						int tw = 0, th = 0;
						return(GpuShell_Layer_Size(HOLO_FEED_0, &tw, &th) && tw > 0 && th > 0);
					});
				} else {
					shoot(rw.Name, 55);
				}
			}
		}
		// Nod campaign preview + PAGE_CAMPAIGN + PAGE_MULTIPLAYER.
		HoloSchemeShot = 1;
		int const camp_idx = find(ACT_CAMPAIGN_PAGE);
		if (camp_idx >= 0) { Focus = camp_idx; shoot("studio_row_campaigns_nod", 55); }
		Page = PAGE_CAMPAIGN;
		Build_Items();
		Focus = 0;
		HoloSchemeShot = 0;
		shoot("studio_campaign_page_gdi", 55);
		Focus = std::min(1, (int)Items.size() - 1);
		HoloSchemeShot = 1;
		shoot("studio_campaign_page_nod", 55);
		if (Items.size() > 2 && Items[2].Enabled) {
			Focus = 2;
			HoloSchemeShot = 0;
			shoot("studio_campaign_page_fs", 55);
		}
		Page = PAGE_MULTIPLAYER;
		Build_Items();
		HoloSchemeShot = 0;
		shoot("studio_mp_page", 55);

		// Subpages & modals in GDI theme (plus Options in Nod for silicon die palette check).
		Page = PAGE_MAIN;
		Build_Items();
		HoloSchemeShot = 0;
		for (int pass = 0; pass < 3; pass++) { Windows_Message_Handler(); Holo_Pass(); }
		Holo_Take_Page_Cover(); Shell_Pages_Holo_Shoot(folder, "studio_gdi"); Holo_Back_From_Page();
		Holo_Take_Page_Cover(); Shell_Hotkeys_Holo_Shoot(folder, "studio_gdi"); Holo_Back_From_Page();
		Holo_Take_Page_Cover(); Shell_CnCNet_Holo_Shoot(folder, "studio_gdi"); Holo_Back_From_Page();
		Holo_Take_Page_Cover(); Shell_Stats_Holo_Shoot(folder, "studio_gdi"); Holo_Back_From_Page();
		Holo_Take_Page_Cover(); Shell_Commander_Holo_Shoot(folder, "studio_gdi"); Holo_Back_From_Page();
		Holo_Take_Page_Cover(); Shell_Achievements_Holo_Shoot(folder, "studio_gdi"); Holo_Back_From_Page();
		Holo_Take_Page_Cover(); Shell_Credits_Holo_Shoot(folder, "studio_gdi"); Holo_Back_From_Page();
		Holo_Take_Page_Cover(); Shell_Cutscenes_Holo_Shoot(folder, "studio_gdi", false); Holo_Back_From_Page();
		Holo_Take_Page_Cover(); LoadOptionsClass::Holo_Shoot(folder, "studio_gdi", LoadOptionsClass::LOAD); Holo_Back_From_Page();
		Holo_Take_Page_Cover(); Shell_WDT_Holo_Shoot(folder); Holo_Back_From_Page();
		// Profile & Version modals over the MenuStudio menu (restore GDI theme explicitly).
		HoloSchemeShot = 0;
		holo.Set_Scheme_Theme(Holo_Theme());
		for (int pass = 0; pass < 3; pass++) { Windows_Message_Handler(); Holo_Pass(); }
		struct StudioModalShot { decltype(shoot) * Shoot; char const * Window; };
		auto smodal = [](void * context, char const * state) {
			StudioModalShot const & m = *static_cast<StudioModalShot *>(context);
			char still[64];
			snprintf(still, sizeof(still), "studio_%s_%s", m.Window, state);
			(*m.Shoot)(still, 30, nullptr);
		};
		StudioModalShot prof = {&shoot, "profile"};
		Shell_Profile_Holo_Shoot(smodal, &prof);
		StudioModalShot ver = {&shoot, "version"};
		Shell_Version_Holo_Shoot(smodal, &ver);

		// Also shoot Options in Nod theme to verify red/copper silicon die.
		HoloSchemeShot = 1;
		for (int pass = 0; pass < 3; pass++) { Windows_Message_Handler(); Holo_Pass(); }
		Holo_Take_Page_Cover(); Shell_Options_Holo_Shoot(folder); Holo_Back_From_Page();
		HoloSchemeShot = -1;
		return;
	}
	// Test only (queue/w2/wave-3000.md, hdrmenu-3002): the menu with each row focused, then 4 s at 15 frames a second
	// (four 1/60 s passes a frame) with the focus moved to the next row every sixth frame (Set_Focus), then the HDR
	// output row stepped to Off and back to Auto as the options page does it. With [Debug] HdrProbeDump=yes each HDR10 still also
	// dumps the back buffer it was read from.
	if (Holo_Shot_Hdr()) {
		HoloSchemeShot = 0;
		std::vector<int> rows;
		for (int index = 0; index < (int)Items.size(); index++) {
			if (Items[index].Enabled) rows.push_back(index);
		}
		auto log_hdr = [](char const * when) {
			VideoHdrStatus const hdr = Video_Hdr_Status();
			DebugString("HoloShot: hdr %s: setting %d, output %s, display %s, Windows white %.0f, display peak %.0f\n", when,
				Options.HdrOutput, hdr.Active ? "HDR10" : "SDR", hdr.DisplayHdr ? "HDR" : "SDR", hdr.SystemWhite, hdr.DisplayPeak);
		};
		log_hdr("start");
		char name[48];
		for (int row = 0; row < (int)rows.size(); row++) {
			Focus = rows[row];
			snprintf(name, sizeof(name), "hdr_row_%02d", row);
			shoot(name, 30);
		}
		if (!rows.empty()) {
			Focus = rows[0];
			shoot("hdr_seq_start", 30);
			int saved = 0;
			for (int frame = 0; frame < 60; frame++) {
				if (frame % 6 == 5) Set_Focus(rows[(frame / 6 + 1) % rows.size()], false);
				snprintf(name, sizeof(name), "hdr_seq_%03d", frame);
				std::string const path = std::string(folder) + "\\" + name + ".png";
				Holo_Feeds_Hold(false);
				bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
				for (int pass = 0; pass < 4; pass++) {
					Windows_Message_Handler();
					Holo_Pass();
				}
				Holo_Feeds_Hold(true);
				if (asked && Backend_Wait_Screenshots(5000)) saved++;
			}
			Holo_Feeds_Hold(false);
			DebugString("HoloShot: hdr_seq %d of 60 frames saved\n", saved);
			Focus = rows[0];
		}
		int const setting = Options.HdrOutput;
		shoot("hdr_toggle_before", 30);
		Options.HdrOutput = HdrEncode::MODE_OFF;
		Video_Apply_Display_Options();
		shoot("hdr_toggle_off", 30);
		log_hdr("after Off");
		Options.HdrOutput = HdrEncode::MODE_AUTO;
		Video_Apply_Display_Options();
		shoot("hdr_toggle_auto", 30);
		log_hdr("after Auto");
		Options.HdrOutput = setting;
		Video_Apply_Display_Options();
		HoloSchemeShot = -1;
		return;
	}
	// Test only (queue/w2/achicons-2541.md): in each scheme the menu with its achievements preview (the LATEST list), then
	// the achievements page with the badges, the toast and flat stills (Shell_Achievements_Badge_Shoot).
	if (Holo_Shot_Ach_Badges()) {
		char const * const schemes[2] = {"gdi", "nod"};
		for (int nod = 0; nod < 2; nod++) {
			HoloSchemeShot = nod;
			char name[64];
			Page = PAGE_MAIN;
			Build_Items();
			int const item = find(ACT_ACHIEVEMENTS);
			Focus = std::max(0, item);
			snprintf(name, sizeof(name), "ach_menu_%s", schemes[nod]);
			if (item >= 0) {
				shoot(name, 60);
			} else {
				DebugString("HoloShot: no achievements entry on the menu; %s not shot\n", name);
			}
			Holo_Take_Page_Cover();
			Shell_Achievements_Badge_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
		}
		HoloSchemeShot = -1;
		return;
	}
	// Part 2, group C (queue/w2/holopages-2520.md): in each scheme the pages still flat before this step, opened from the
	// menu as the player opens them (service record, achievements, credits; the key editor, which opens from Options), each
	// as opened and in its secondary state with its pass times, and the windows over the menu (profile list, version
	// box, a message box) as its modal layer.
	// The part 2 review (queue/w2/review-holopages-2520-part2.md): in each scheme a prompt over the achievements opened
	// from the service record (a window over a page opened from a page), and the credits opened from the menu.
	if (Holo_Shot_Pages_R()) {
		char const * const schemes[2] = {"gdi", "nod"};
		for (int nod = 0; nod < 2; nod++) {
			HoloSchemeShot = nod;
			Page = PAGE_MAIN;
			Build_Items();
			Focus = std::max(0, find(ACT_CAMPAIGN_PAGE));
			for (int pass = 0; pass < 3; pass++) {
				Windows_Message_Handler();
				Holo_Pass();
			}
			Holo_Take_Page_Cover();
			Shell_Stats_Nested_Holo_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
			// The same prompt over a page opened from the menu (one page, no nesting), for comparison.
			Holo_Take_Page_Cover();
			holo.Freeze(Holo_Shot_Clock());
			Shell_Achievements_Nested_Holo_Shoot(folder, nod ? "nod_single" : "gdi_single");
			Holo_Back_From_Page();
			Holo_Take_Page_Cover();
			Shell_Credits_Holo_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
		}
		HoloSchemeShot = -1;
		return;
	}
	if (Holo_Shot_Pages_C()) {
		char const * const schemes[2] = {"gdi", "nod"};
		for (int nod = 0; nod < 2; nod++) {
			HoloSchemeShot = nod;
			char name[64];
			Page = PAGE_MAIN;
			Build_Items();
			Focus = std::max(0, find(ACT_CAMPAIGN_PAGE));
			// The menu's passes set the holotable's scheme, which the pages and windows wear (decision 17).
			for (int pass = 0; pass < 3; pass++) {
				Windows_Message_Handler();
				Holo_Pass();
			}
			Holo_Take_Page_Cover();
			Shell_Stats_Holo_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
			Holo_Take_Page_Cover();
			Shell_Commander_Holo_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
			Holo_Take_Page_Cover();
			Shell_Achievements_Holo_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
			Holo_Take_Page_Cover();
			Shell_Credits_Holo_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
			Holo_Take_Page_Cover();
			Shell_Hotkeys_Holo_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
			if (ScreenHeight <= 1080) {
				snprintf(name, sizeof(name), "p2_menu_%s_back_c", schemes[nod]);
				shoot(name, 12);
			}
			// The windows: each still is the menu's pass with the window as its modal layer (the pass time logged).
			struct ModalShotType {
				decltype(shoot) * Shoot;
				char const * Window;
				char const * Scheme;
			};
			auto modal = [](void * context, char const * state) {
				ModalShotType const & m = *static_cast<ModalShotType *>(context);
				char still[64];
				snprintf(still, sizeof(still), "p2_%s_%s_%s", m.Window, m.Scheme, state);
				(*m.Shoot)(still, 60, nullptr);
			};
			ModalShotType profile = {&shoot, "profile", schemes[nod]};
			Shell_Profile_Holo_Shoot(modal, &profile);
			ModalShotType version = {&shoot, "version", schemes[nod]};
			Shell_Version_Holo_Shoot(modal, &version);
			snprintf(name, sizeof(name), "p2_prompt_%s_open", schemes[nod]);
			std::string const prompt = name;
			auto shoot_prompt = [&]() {shoot(prompt.c_str(), 60);};
			Shell_Holo_Shot_Prompt("Modal layer test: the holotable keeps running under this box.",
				[](void * context) {(*static_cast<decltype(shoot_prompt) *>(context))();}, &shoot_prompt);
		}
		HoloSchemeShot = -1;
		return;
	}
	// Part 2, group B (queue/w2/holopages-2520.md): in each scheme the main menu with its top bar (P5), with a long
	// profile name too, then the campaign page and the pages opened from it (mission record, cutscene archive, load
	// list), each as opened and in its secondary state, with their pass times, and the campaign page coming back.
	if (Holo_Shot_Pages_B()) {
		char const * const schemes[2] = {"gdi", "nod"};
		for (int nod = 0; nod < 2; nod++) {
			HoloSchemeShot = nod;
			char name[64];
			Page = PAGE_MAIN;
			Build_Items();
			Focus = std::max(0, find(ACT_CAMPAIGN_PAGE));
			if (ScreenHeight <= 1080) {
				snprintf(name, sizeof(name), "p2_menu_%s", schemes[nod]);
				shoot(name);
				HoloShotProfile = "COMMANDER OF THE SECOND TIBERIUM WAR";
				snprintf(name, sizeof(name), "p2_menu_%s_longname", schemes[nod]);
				shoot(name, 12);
				HoloShotProfile = nullptr;
			}
			Page = PAGE_CAMPAIGN;
			Build_Items();
			int campaign = -1;
			for (int index = 0; index < (int)Items.size(); index++) {
				if (Items[index].Action == ACT_CAMPAIGN && Items[index].Enabled && Items[index].Campaign >= 0 && Items[index].Faction == nod
					&& Items[index].Preview == PREVIEW_CAMPAIGN_TS) {
					Focus = index;
					campaign = Items[index].Campaign;
					break;
				}
			}
			snprintf(name, sizeof(name), "p2_campaign_%s", schemes[nod]);
			shoot(name, ScreenHeight <= 1080 ? 123 : 60);
			if (campaign >= 0) {
				Holo_Take_Page_Cover();
				Shell_Missions_Holo_Shoot(folder, schemes[nod], campaign, nod == 1, nod == 1 ? "TIBERIAN SUN NOD" : "TIBERIAN SUN GDI");
				Holo_Back_From_Page();
			} else {
				DebugString("HoloShot: no %s campaign entry on the campaign page; mission record not shot\n", schemes[nod]);
			}
			int fs_campaign = -1;
			for (int index = 0; index < (int)Items.size(); index++) {
				if (Items[index].Action == ACT_CAMPAIGN && Items[index].Enabled && Items[index].Campaign >= 0 && Items[index].Faction == nod
					&& Items[index].Preview == PREVIEW_CAMPAIGN_FS) {
					Focus = index;
					fs_campaign = Items[index].Campaign;
					break;
				}
			}
			if (fs_campaign >= 0) {
				snprintf(name, sizeof(name), "p2_campaign_fs_%s", schemes[nod]);
				shoot(name, 100);
				bool const prev_fs = Firestorm;
				if (!prev_fs) {
					Firestorm = true;
					Apply_Rules();
				}
				Holo_Take_Page_Cover();
				Shell_Missions_Holo_Shoot(folder, schemes[nod], fs_campaign, nod == 1, nod == 1 ? "FIRESTORM NOD" : "FIRESTORM GDI");
				Holo_Back_From_Page();
				if (!prev_fs) {
					Firestorm = prev_fs;
					Apply_Rules();
				}
			}
			Holo_Take_Page_Cover();
			Shell_Cutscenes_Holo_Shoot(folder, schemes[nod], nod == 1);
			Holo_Back_From_Page();
			for (LoadOptionsClass::LoadStyleType style : {LoadOptionsClass::LOAD, LoadOptionsClass::SAVE}) {
				Holo_Take_Page_Cover();
				LoadOptionsClass::Holo_Shoot(folder, schemes[nod], style);
				Holo_Back_From_Page();
			}
			if (ScreenHeight <= 1080) {
				snprintf(name, sizeof(name), "p2_campaign_%s_back", schemes[nod]);
				shoot(name, 12);
			}
		}
		HoloSchemeShot = -1;
		return;
	}
	// Part 2, group A (queue/w2/holopages-2520.md): the backdrop's streaks and pulses under the interface (P1), 4 s of
	// the menu at 15 frames a second (frames p2_menu_seq_NNN, each four 1/60 s passes); then in each scheme the menu
	// and the online pages opened from it, each as opened and in its secondary state, with their pass times.
	if (Holo_Shot_Multiplayer()) {
		HoloSchemeShot = 1;
		Network = {CnCNetMenuStatusType::ONLINE, 3}; // The same sample rooms as the offline CnCNet capture.
		Focus = std::max(0, find(ACT_MP_PAGE));
		shoot("mp_main", 90);
		Page = PAGE_MULTIPLAYER;
		Build_Items();
		Focus = std::max(0, find(ACT_P2P));
		shoot("mp_globe", 60);
		auto const modal_shot = [](void * context, char const * name) {
			(*static_cast<decltype(shoot) *>(context))(name, 30, nullptr);
		};
		Shell_P2P_Holo_Shoot(modal_shot, &shoot);
		Focus = std::max(0, find(ACT_CNCNET_INVITE));
		Shell_Invite_Holo_Shoot(modal_shot, &shoot);
		Holo_Take_Page_Cover();
		Shell_CnCNet_Holo_Shoot(folder, "nod");
		Holo_Back_From_Page();
		HoloSchemeShot = -1;
		return;
	}
	if (Holo_Shot_Pages_A()) {
		char const * const schemes[2] = {"gdi", "nod"};
		if (ScreenHeight <= 1080) {
			HoloSchemeShot = 0;
			Focus = std::max(0, find(ACT_MP_PAGE));
			shoot("p2_menu_seq_start", 123);
			int saved = 0;
			for (int frame = 0; frame < 60; frame++) {
				char name[48];
				snprintf(name, sizeof(name), "p2_menu_seq_%03d", frame);
				std::string const path = std::string(folder) + "\\" + name + ".png";
				Holo_Feeds_Hold(false);
				bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
				for (int pass = 0; pass < 4; pass++) {
					Windows_Message_Handler();
					Holo_Pass();
				}
				Holo_Feeds_Hold(true);
				if (asked && Backend_Wait_Screenshots(5000)) saved++;
			}
			Holo_Feeds_Hold(false);
			DebugString("HoloShot: p2_menu_seq %d of 60 frames saved\n", saved);
		}
		for (int nod = 0; nod < 2; nod++) {
			HoloSchemeShot = nod;
			char name[48];
			snprintf(name, sizeof(name), "p2_menu_%s", schemes[nod]);
			shoot(name, ScreenHeight <= 1080 ? 123 : 60);
			Holo_Take_Page_Cover();
			Shell_CnCNet_Holo_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
			Holo_Take_Page_Cover();
			Shell_Xwis_Holo_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
			Holo_Take_Page_Cover();
			Shell_Duel_Holo_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
			if (ScreenHeight <= 1080) {
				snprintf(name, sizeof(name), "p2_menu_%s_back", schemes[nod]);
				shoot(name, 12);
			}
		}
		HoloSchemeShot = -1;
		return;
	}
	// The open look (queue/w2/wave-3600.md, unbox-3608): Options and Skirmish, Skirmish in the Nod scheme, and the campaign
	// page with its first campaign in focus.
	if (Holo_Shot_Open()) {
		for (int nod = 0; nod < 2; nod++) {
			HoloSchemeShot = nod;
			for (int pass = 0; pass < 3; pass++) {
				Windows_Message_Handler();
				Holo_Pass();
			}
			Holo_Take_Page_Cover();
			Shell_Pages_Open_Shoot(folder, nod ? "nod" : "gdi", nod == 0);
			Holo_Back_From_Page();
		}
		HoloSchemeShot = 0;
		Page = PAGE_CAMPAIGN;
		Build_Items();
		Focus = std::max(0, find(ACT_CAMPAIGN));
		shoot("campaign_gdi", 123);
		Page = PAGE_MAIN;
		Build_Items();
		HoloSchemeShot = -1;
		return;
	}
	if (Holo_Shot_Options()) {
		HoloSchemeShot = 0;
		Shell_Options_Holo_Shoot(folder);
		HoloSchemeShot = -1;
		return;
	}
	if (Holo_Shot_Options_Preview()) {
		HoloSchemeShot = 0;
		Shell_Options_Preview_Shoot(folder);
		HoloSchemeShot = -1;
		return;
	}
	// The pilot pages (queue/w2/holopages-2520.md, step 3): in each scheme the menu, Options and Skirmish opened
	// from it, and the menu coming back from Skirmish (mid-transition).
	if (Holo_Shot_Pages()) {
		char const * const schemes[2] = {"gdi", "nod"};
		for (int nod = 0; nod < 2; nod++) {
			HoloSchemeShot = nod;
			char name[48];
			snprintf(name, sizeof(name), "p1_menu_%s", schemes[nod]);
			shoot(name, ScreenHeight <= 1080 ? 123 : 60);
			Shell_Pages_Holo_Shoot(folder, schemes[nod]);
			holo.Start_Cover();
			if (ScreenHeight <= 1080) {
				snprintf(name, sizeof(name), "p1_menu_%s_back", schemes[nod]);
				shoot(name, 12);
			}
		}
		HoloSchemeShot = -1;
		// Last, as it releases the holotable: Options with the holotable turned off on it.
		if (ScreenHeight <= 1080) {
			Shell_Pages_Holo_Off_Shoot(folder);
		}
		return;
	}
	// Round 6 (queue/w2/holoshell-2500-r6.md, Captures): the focus mark, style A, in both schemes: the menu with the
	// MULTIPLAYER row focused, Options (a section and a control focused) and Skirmish (a map row selected) opened from it,
	// then the tour with a territory selected.
	if (Holo_Shot_Round6()) {
		char const * const schemes[2] = {"gdi", "nod"};
		for (int nod = 0; nod < 2; nod++) {
			HoloSchemeShot = nod;
			Focus = std::max(0, find(ACT_MP_PAGE));
			char name[48];
			snprintf(name, sizeof(name), "r6_%s_menu", schemes[nod]);
			shoot(name, ScreenHeight <= 1080 ? 123 : 60);
			Holo_Take_Page_Cover();
			Shell_Pages_Round6_Shoot(folder, schemes[nod]);
			Holo_Back_From_Page();
		}
		HoloSchemeShot = -1;
		int const wdt = find(ACT_WDT);
		if (wdt >= 0) Focus = wdt;
		Shell_WDT_Holo_Shoot(folder);
		return;
	}
	// Round 5 (queue/w2/holoshell-2500-r5.md, Captures): the menu in both schemes, the longest profile name with the
	// CONTINUE tile's long mission name scrolling (a still mid-travel and 4 s of motion), then the tour in Nod.
	if (Holo_Shot_Round5()) {
		int const net = find(ACT_MP_PAGE);
		if (net >= 0) {
			Focus = net;
			HoloSchemeShot = 1;
			shoot("r5_menu_nod");
			HoloSchemeShot = 0;
			shoot("r5_menu_gdi");
			HoloSchemeShot = -1;
		}
		int const cam = find(ACT_CAMPAIGN_PAGE);
		if (cam >= 0) {
			Focus = cam;
			HoloShotProfile = "WWWWWWWWWWWW";
			// A few passes draw the tiles, so the value's overflow is known; the clock is then set so the still
			// falls half way along its glide, and the motion starts 1.5 s before the glide's end (the glide, the
			// rest at the end, the jump back and the rest at the start).
			StaticDirty = true;
			holo.Freeze(Holo_Shot_Clock());
			for (int pass = 0; pass < 5; pass++) {
				Windows_Message_Handler();
				Holo_Pass();
			}
			int tile = -1;
			for (int i = 0; i < (int)HoloTiles.size() && i < 4; i++) {
				if (tile < 0 && HoloTileOverflow[i] > 0.0f) tile = i;
			}
			float const overflow = tile >= 0 ? HoloTileOverflow[tile] : 0.0f;
			double const glide = overflow / HoloText::MARQUEE_SPEED;
			double const period = glide + 2.0 * HoloText::MARQUEE_REST;
			double const base = period * std::ceil(12.0 / period);
			DebugString("HoloShot: r5_fit_long tile %d (%s) overflow %.1f, glide %.2f s, period %.2f s\n", tile,
				tile >= 0 ? HoloTiles[(size_t)tile].V.c_str() : "-", overflow, glide, period);
			auto settle = [&](double t) {
				StaticDirty = true;
				HoloSecond = -1;
				holo.Freeze(t - 123.0 / 60.0);
				for (int pass = 0; pass < 123; pass++) {
					Windows_Message_Handler();
					Holo_Pass();
				}
			};
			settle(base + HoloText::MARQUEE_REST + glide / 2.0);
			{
				std::string const path = std::string(folder) + "\\r5_fit_long.png";
				bool const asked = Backend_Request_Screenshot_Report(path.c_str(), "r5_fit_long");
				for (int pass = 0; pass < 3; pass++) {
					Windows_Message_Handler();
					Holo_Pass();
				}
				bool const written = Backend_Wait_Screenshots(5000);
				DebugString("HoloShot: r5_fit_long %s\n", asked && written ? "saved" : "FAILED");
			}
			// 4 s at 30 frames a second, the clock stepped 1/30 s a frame (two passes), the video windows held while
			// each capture is written, as r3_motion_nod was made.
			if (ScreenHeight <= 1080) {
				settle(base + HoloText::MARQUEE_REST + std::max(0.0, glide - 1.5));
				int saved = 0;
				for (int frame = 0; frame < 120; frame++) {
					Holo_Feeds_Hold(false);
					LARGE_INTEGER f0, f1, freq;
					QueryPerformanceFrequency(&freq);
					QueryPerformanceCounter(&f0);
					char name[48];
					snprintf(name, sizeof(name), "r5_fit_long_%03d", frame);
					std::string const path = std::string(folder) + "\\" + name + ".png";
					bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
					Windows_Message_Handler();
					Holo_Pass();
					Windows_Message_Handler();
					Holo_Pass();
					for (;;) {
						QueryPerformanceCounter(&f1);
						double const ms = (double)(f1.QuadPart - f0.QuadPart) * 1000.0 / (double)freq.QuadPart;
						if (ms >= 1000.0 / 30.0) break;
						Sleep(ms < 1000.0 / 30.0 - 2.0 ? 1 : 0);
					}
					Holo_Feeds_Hold(true);
					if (asked && Backend_Wait_Screenshots(5000)) saved++;
				}
				Holo_Feeds_Hold(false);
				DebugString("HoloShot: r5_fit_long %d of 120 frames saved\n", saved);
			}
			HoloShotProfile = nullptr;
		}
		int const wdt = find(ACT_WDT);
		if (wdt >= 0) Focus = wdt;
		Shell_WDT_Holo_Shoot(folder);
		return;
	}
	if (Holo_Shot_World()) {
		int const wdt = find(ACT_WDT);
		if (wdt >= 0) {
			Focus = wdt;
			HoloSchemeShot = 0;
			shoot("w3300_menu_wrow_gdi");
			HoloSchemeShot = 1;
			shoot("w3300_menu_wrow_nod");
		}
		HoloSchemeShot = -1;
		Shell_WDT_Holo_Shoot(folder);
		return;
	}
	if (Holo_Shot_Globe()) {
		int const net = find(ACT_MP_PAGE);
		int const wdt = find(ACT_WDT);
		if (net >= 0) {
			Focus = net;
			HoloSchemeShot = 0;
			shoot("s3001_globe_gdi_menu");
			HoloSchemeShot = 1;
			shoot("s3001_globe_nod_menu");
		}
		if (wdt >= 0) {
			Focus = wdt;
			HoloSchemeShot = 0;
			shoot("s3001_globe_gdi_wrow");
			HoloSchemeShot = 1;
			shoot("s3001_globe_nod_wrow");
		}
		HoloSchemeShot = -1;
		Shell_WDT_Holo_Shoot(folder);
		return;
	}
	// Round 4 (queue/w2/holoshell-2500-r4.md, Captures): the menu in both schemes (the W3N box, the build line on
	// the footer), then the tour in both.
	if (Holo_Shot_Round4()) {
		int const net = find(ACT_MP_PAGE);
		if (net >= 0) {
			Focus = net;
			HoloSchemeShot = 0;
			shoot("r4_menu_gdi");
			HoloSchemeShot = 1;
			shoot("r4_menu_nod");
			HoloSchemeShot = -1;
		}
		int const wdt = find(ACT_WDT);
		if (wdt >= 0) Focus = wdt;
		Shell_WDT_Holo_Shoot(folder);
		return;
	}
	// Round 3 (queue/w2/holoshell-2500-r3.md, Captures): the marks and the Nod scheme's orange, the motion of
	// the Nod menu, then the tour in Nod.
	if (Holo_Shot_Round3()) {
		int const net = find(ACT_MP_PAGE);
		if (net >= 0) {
			Focus = net;
			shoot("r3_menu_gdi");
			HoloSchemeShot = 1;
			shoot("r3_menu_nod_strong");
			// The same, the pointer held on the LAN tile (a hover border) and the act tile given a progress bar
			// at 60 % (only a campaign under way has one; the isolated profile has none), so both are seen.
			MouseOnAction = true;
			MouseAction = ACT_HOLO_TILE;
			MouseArg = 1;
			// The bar is set once the hover has rebuilt the tiles, then two more passes are drawn before the still.
			int bar_passes = 0;
			shoot("r3_menu_nod_strong_hover", 123, [&]() {
				for (HoloTileType & t : HoloTiles) if (t.Act) t.Bar = 0.6f;
				return(++bar_passes > 2);
			});
			MouseOnAction = false;
			MouseArg = -1;
			// The longest profile name (12 wide letters) in both schemes: the status box stays clear of the
			// W3N box.
			HoloShotProfile = "WWWWWWWWWWWW";
			shoot("r3_menu_nod_long_profile");
			HoloSchemeShot = 0;
			shoot("r3_menu_gdi_long_profile");
			HoloSchemeShot = 1;
			HoloShotProfile = nullptr;
			// 4 s at 30 frames a second, the clock stepped 1/30 s a frame (two passes), the video windows held
			// while each capture is written, as r2_motion was made.
			if (ScreenHeight <= 1080) {
				StaticDirty = true;
				holo.Freeze(Holo_Shot_Clock() - 2.0);
				for (int pass = 0; pass < 120; pass++) {
					Windows_Message_Handler();
					Holo_Pass();
				}
				int saved = 0;
				for (int frame = 0; frame < 120; frame++) {
					Holo_Feeds_Hold(false);
					LARGE_INTEGER f0, f1, freq;
					QueryPerformanceFrequency(&freq);
					QueryPerformanceCounter(&f0);
					char name[48];
					snprintf(name, sizeof(name), "r3_motion_nod_%03d", frame);
					std::string const path = std::string(folder) + "\\" + name + ".png";
					bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
					Windows_Message_Handler();
					Holo_Pass();
					Windows_Message_Handler();
					Holo_Pass();
					for (;;) {
						QueryPerformanceCounter(&f1);
						double const ms = (double)(f1.QuadPart - f0.QuadPart) * 1000.0 / (double)freq.QuadPart;
						if (ms >= 1000.0 / 30.0) break;
						Sleep(ms < 1000.0 / 30.0 - 2.0 ? 1 : 0);
					}
					Holo_Feeds_Hold(true);
					if (asked && Backend_Wait_Screenshots(5000)) saved++;
				}
				Holo_Feeds_Hold(false);
				DebugString("HoloShot: r3_motion_nod %d of 120 frames saved\n", saved);
			}
			HoloSchemeShot = -1;
		}
		int const wdt = find(ACT_WDT);
		if (wdt >= 0) Focus = wdt;
		Shell_WDT_Holo_Shoot(folder);
		return;
	}
	shoot("holo_menu_default");
	struct {
		ShellActionType Action;
		char const * Name;
	} const rows[] = {
		{ACT_MP_PAGE, "holo_menu_net"}, {ACT_WDT, "holo_menu_wrow"}, {ACT_CAMPAIGN_PAGE, "holo_menu_cam"},
		{ACT_SKIRMISH, "holo_menu_skr"}, {ACT_OPTIONS, "holo_menu_opt"}, {ACT_LOAD, "holo_menu_saves"},
		{ACT_QUIT, "holo_menu_quit"},
	};
	for (auto const & row : rows) {
		int const index = find(row.Action);
		// A row a player cannot focus (SAVES with no saved game) is not shot.
		if (index >= 0 && Items[index].Enabled) {
			Focus = index;
			shoot(row.Name);
		}
	}
	// The Nod scheme on the multiplayer row, as the preview's m7_nod.
	int const net = find(ACT_MP_PAGE);
	if (net >= 0) {
		Focus = net;
		HoloSchemeShot = 1;
		shoot("holo_menu_nod");
		HoloSchemeShot = -1;
		// A message box over the running holotable: the modal layer (darkened surround, the box on top).
		auto shoot_prompt = [&]() {shoot("holo_menu_prompt");};
		Shell_Holo_Shot_Prompt("Modal layer test: the holotable keeps running under this box.",
			[](void * context) {(*static_cast<decltype(shoot_prompt) *>(context))();}, &shoot_prompt);
	}
	// Round 2 stills (queue/w2/holoshell-2500-r2.md, Captures).
	{
		// The campaign feed grown, at a lit frame: the feed's picture follows the movie's own time, not the frozen
		// shot clock, so after the settling passes the still waits (at most 10 s) for a frame that is not dark
		// or flat (the feed's own test, Shell_Frame_Is_Dull) and is not under the cut's static.
		int const cam = find(ACT_CAMPAIGN_PAGE);
		if (cam >= 0) {
			Focus = cam;
			auto lit = [&]() {
				FeedStateType const & s = HoloFeed;
				if (!s.MovieHasFrame || HoloSlotFrames < 0 || s.NativeWidth <= 0) return(false);
				if (s.NativeIs16) return(!Shell_Frame_Is_Dull_16(s.Native16.data(), s.NativeWidth, s.NativeWidth, s.NativeHeight, !Shell_Surface_Is_565()));
				return(!Shell_Frame_Is_Dull_Luma(s.NativePlanes.data(), s.NativeWidth, s.NativeWidth, s.NativeHeight, s.NativeFull));
			};
			shoot("r2_menu_cam", 123, lit);
		}
		// JOIN A FRIEND with an invitation on offer (faked here: no network, no Discord).
		HoloShotInvite = true;
		Build_Items();
		int const join = find(ACT_DISCORD_JOIN);
		if (join >= 0) {
			Focus = join;
			shoot("r2_menu_join");
		}
		HoloShotInvite = false;
		Build_Items();
		// The W3N box's backdrop blur, seen: the box and its lines left out so the blurred lattice under it shows,
		// then the same without the blur (test-only switches).
		if (net >= 0) {
			Focus = net;
			HoloShotNoW3n = true;
			shoot("r2_blur_probe");
			HoloShotNoBlur = true;
			shoot("r2_blur_probe_off");
			HoloShotNoBlur = false;
			HoloShotNoW3n = false;
		}
		// The lattice's lean towards the mouse (Gemini's bgMouse): the pointer held at the left and the right edge
		// while the frozen clock runs its settling passes; the lines shift by 2 x 16 x tan 28 css px between them.
		if (net >= 0) {
			Focus = net;
			holo.Shot_Pointer(-1.0, 0.0);
			shoot("r2_lean_left");
			holo.Shot_Pointer(1.0, 0.0);
			shoot("r2_lean_right");
			holo.Shot_Pointer(0.0, 0.0);
		}
		// Sequences at 30 frames a second, the holotable clock stepped 1/30 s a frame (two passes) and the three
		// video windows held while each capture is written, so they too advance 1/30 s of their own time a frame.
		auto sequence = [&](char const * prefix, int frames, std::function<void(int)> before) {
			int saved = 0;
			for (int frame = 0; frame < frames; frame++) {
				if (before) before(frame);
				Holo_Feeds_Hold(false);
				LARGE_INTEGER f0, f1, freq;
				QueryPerformanceFrequency(&freq);
				QueryPerformanceCounter(&f0);
				char name[48];
				snprintf(name, sizeof(name), "%s_%03d", prefix, frame);
				std::string const path = std::string(folder) + "\\" + name + ".png";
				bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
				Windows_Message_Handler();
				Holo_Pass();
				Windows_Message_Handler();
				Holo_Pass();
				// The feeds run 1/30 s of wall time a frame, then stand while the capture is written.
				for (;;) {
					QueryPerformanceCounter(&f1);
					double const ms = (double)(f1.QuadPart - f0.QuadPart) * 1000.0 / (double)freq.QuadPart;
					if (ms >= 1000.0 / 30.0) break;
					Sleep(ms < 1000.0 / 30.0 - 2.0 ? 1 : 0);
				}
				Holo_Feeds_Hold(true);
				if (asked && Backend_Wait_Screenshots(5000)) saved++;
			}
			Holo_Feeds_Hold(false);
			DebugString("HoloShot: %s %d of %d frames saved\n", prefix, saved, frames);
		};
		// Motion: MULTIPLAYER, 5 s at 30 frames a second.
		if (net >= 0 && ScreenHeight <= 1080) {
			Focus = net;
			StaticDirty = true;
			holo.Freeze(Holo_Shot_Clock() - 2.0);
			for (int pass = 0; pass < 120; pass++) {
				Windows_Message_Handler();
				Holo_Pass();
			}
			sequence("r2_motion", 150, nullptr);
			// The cut of the two windows that cut (campaign, skirmish), forced at frame 3, 1.5 s at 30 frames a
			// second: first with static (the default), then as the Reduced option's dip.
			auto cut = [&](int frame) {
				if (frame != 3) return;
				HoloFeed.CutNow = true;
			};
			bool const reduced = AccessOptions.MenuStaticReduced;
			bool const noise = Options.MenuNoise;
			Options.MenuNoise = true;
			AccessOptions.MenuStaticReduced = false;
			sequence("r2_cut_noise", 45, cut);
			AccessOptions.MenuStaticReduced = true;
			sequence("r2_cut_dip", 45, cut);
			AccessOptions.MenuStaticReduced = reduced;
			Options.MenuNoise = noise;
		}
	}

	// The tour on the holotable and the return to the menu.
	Page = PAGE_MAIN;
	Build_Items();
	int const wdt = find(ACT_WDT);
	if (wdt >= 0) Focus = wdt;
	Shell_WDT_Holo_Shoot(folder);
	Load_Holo_Tour();
	Page = PAGE_MAIN;
	Build_Items();
	if (wdt >= 0) Focus = wdt;
	shoot("holo_menu_return", 12);
	shoot("holo_menu_back");
	Page = PAGE_CAMPAIGN;
	Build_Items();
	shoot("holo_menu_campaign_page");

	// The hand-over to a 16-bit screen: once the exit fade is over, the 16-bit surface must show the
	// campaign page just shot (the backdrop the next screen darkens), the right way up.
	Shell_Holo_Hand_Over();
	for (int wait = 0; wait < 40; wait++) {
		Windows_Message_Handler();
		Sleep(10);
	}
	std::string const path = std::string(folder) + "\\holo_menu_handover.png";
	bool const asked = Backend_Request_Screenshot_Report(path.c_str(), "holo_menu_handover");
	Update_Visible_Surface(HiddenSurface);
	bool const written = Backend_Wait_Screenshots(5000);
	DebugString("HoloShot: holo_menu_handover %s (fading %d)\n", asked && written ? "saved" : "FAILED", (int)GpuShell_Fading());
}


int Shell_Menu_Run(int & gamemode, bool play_intro)
{
	if (UpdateService::Instance().Is_Exit_Requested()) {
		return(NSEL_EXIT);
	}
	UpdateService::Instance().Set_In_Main_Menu(true);
	DebugString("Shell menu: %dx%d\n", HiddenSurface->Get_Width(), HiddenSurface->Get_Height());
	// A quick action's request that its screen never took (the tour not allowed, the shell unavailable)
	// does not carry over to a later visit.
	Shell_WDT_Request_Front_Select(false);
	Shell_Skirmish_Request_Quick_Start(false);
	ShellMenuClass menu(gamemode);
	int result = menu.Run(play_intro);
	UpdateService::Instance().Set_In_Main_Menu(false);
	if (result != NSEL_OPTIONS && result != NSEL_VIEW_CREDITS) CnCNet_Menu_Close();
	if (result == NSEL_EXIT || result == NSEL_START_NEW_GAME || result == NSEL_LOAD_MISSION) ModeMaps::Stop_Worker();
	DebugString("Shell menu: selection %d\n", result);
	// The menu hands over to a game or the old menu: its last frame fades out over what comes next,
	// and the holotable's GPU layers, rasters and canvases go (about 200 MB at 4K); the next menu
	// builds them again.
	// The tour stays on the holotable until deployment.
	// Options, the skirmish setup, the load list and the credits are drawn on the holotable as well and hand over
	// themselves (queue/w2/holopages-2520.md).
	if ((result != NSEL_WDT && result != NSEL_OPTIONS && result != NSEL_SKIRMISH && result != NSEL_LIVE_PLAY && result != NSEL_LOAD_MISSION
		&& result != NSEL_VIEW_CREDITS) || !Shell_Holo_Available()) {
		Shell_Holo_Hand_Over();
		Shell_Holo_Release();
	}
	Shell_Mark_Transition("leaving the main menu");
	return(result);
}


/// <summary>
/// Paints the shell's backdrop, for the setup screens that open over it.
/// </summary>
/// <returns>bool; Was the backdrop drawn? It needs a hicolor surface.</returns>
bool Shell_Draw_Backdrop(Surface & surface)
{
	if (surface.Bytes_Per_Pixel() != 2) {
		return(false);
	}

	static std::vector<uint16_t> _cache;
	static int _width = 0;
	static int _height = 0;

	int width = surface.Get_Width();
	int height = surface.Get_Height();

	if (_cache.empty() || width != _width || height != _height) {
		ShellCanvasClass canvas;
		if (!canvas.Resize(width, height)) {
			return(false);
		}
		float scale = std::min(width / (float)SHELL_DESIGN_WIDTH, height / (float)SHELL_DESIGN_HEIGHT);
		float offx = (width - SHELL_DESIGN_WIDTH * scale) / 2.0f;
		float offy = (height - SHELL_DESIGN_HEIGHT * scale) / 2.0f;
		canvas.Set_Transform(scale, offx, offy);
		canvas.Clear(SHELL_BLACK);
		Shell_Draw_Grid(canvas);
		// In the 640 x 400 dialog mode the title would be a few pixels high, so it is left out.
		if (scale >= 0.5f) {
			Draw_Brand(canvas, "COMMAND INTERFACE");
		}

		_cache.assign((size_t)width * height, 0);
		canvas.Copy_To_16(_cache.data(), width, width, height, 0, 0);
		_width = width;
		_height = height;
	}

	Shell_Copy_16(surface, _cache.data(), _width, _height);
	return(true);
}


/// <summary>
/// Draws the game logo at the top left of a shell screen.
/// </summary>
void Shell_Draw_Brand(ShellCanvasClass & canvas)
{
	Draw_Brand(canvas, nullptr);
}


/// <summary>
/// Draws EVA's tile in the header row, ending at the given design x.
/// </summary>
static DWORD _LogoSpeakUntil = 0;

/// <summary>
/// The logo was clicked: a random line of its side's voice is played, and the logo shows it
/// speaking for a few seconds. A click while one is playing starts the next.
/// </summary>
void Shell_Logo_Click(bool nod)
{
	_LogoSpeakUntil = GetTickCount() + 2800;
	Taunt_Play_Random_Voice(nod);
	Achievements_Report("SHELL_LOGO_CLICK");
}


bool Shell_Logo_Speaking(void)
{
	return((int)(_LogoSpeakUntil - GetTickCount()) > 0);
}


void Shell_Draw_EVA_Tile(ShellCanvasClass & canvas, float right, bool nod)
{
	char const * logo = nod ? "CABAL.PNG" : "EVA.PNG";
	float width = 300.0f;
	float x = right - width;
	bool speaking = Shell_Logo_Speaking();
	unsigned glow = nod ? Holo_Palette(true).Hot : SHELL_GREEN;
	canvas.Fill(x, 96.0f, width, 104.0f, speaking ? SHELL_PANEL2 : SHELL_PANEL);
	if (speaking) {
		canvas.Fill(x, 96.0f, ShellSkin::FOCUS_BAR, 104.0f, glow);
	}

	int imagewidth = 0;
	int imageheight = 0;
	if (Shell_Image_Size(logo, imagewidth, imageheight) && imageheight > 0) {
		float h = nod ? 80.0f : 60.0f;
		float w = h * imagewidth / imageheight;
		canvas.Draw_Image(logo, x + (width - w) / 2.0f, 96.0f + (104.0f - h) / 2.0f, w, h);
	} else {
		canvas.Text(x + width / 2.0f, 128.0f, nod ? "CABAL" : "EVA", SHELL_FONT_DISPLAY, 34.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.16f);
	}
}


/// <summary>
/// Draws the build version under the header row, at the right margin.
/// </summary>
void Shell_Draw_Version(ShellCanvasClass & canvas)
{
	if (canvas.Get_Skin() != nullptr) {
		// A flat page on the holotable follows the menu's rule (decision 28): the menu's footer-link style, right-aligned
		// to the page's right edge, in the bottom margin under the page's footer buttons (as on the tour).
		float const foot = SHELL_FOOT_Y + SHELL_FOOT_H;
		float const top = foot + (2160.0f - foot - 20.0f * 1.25f) / 2.0f;
		canvas.Text(SHELL_DESIGN_WIDTH - MARGIN_X, Holo_Css_Text(top, 20.0f), "BUILD " OPENTS_VERSION_DISPLAY, SHELL_FONT_MONO, 20.0f, SHELL_MUTED,
			SHELL_ALIGN_RIGHT, 0.2f);
		return;
	}
	canvas.Text(SHELL_DESIGN_WIDTH - MARGIN_X, 222.0f, "BUILD " OPENTS_VERSION_DISPLAY, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
}
