/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellload.h"

#include "_keyboar.h"
#include "_surface.h"
#include "ccfile.h"
#include "ccini.h"
#include "house.h"
#include "movie.h"
#include "movies.h"
#include "vqa.h"
#include "vqoption.h"
#include "moviestill.h"
#include "scenario.h"
#include "spawner.h"
#include "dbgprint.h"
#include "data.h"
#include "globals.h"
#include "goptions.h"
#include "houstype.h"
#include "keyboard.h"
#include "language/language.h"
#include "modemaps.h"
#include "netshare.h"
#include "playercolors.h"
#include "preview.h"
#include "session.h"
#include "theme.h"
#include "shelldraw.h"
#include "shellholo.h"
#include "shellscreen.h"
#include "xsurface.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>


namespace {

bool _BriefingNext = false;
std::string _BackLabel;				// Shell_Load_Screen_Back, for the next briefing.
std::string _BackHint;
bool _BriefGDI = true;
std::string _IntroMovie;
std::string _BriefMovie;
std::vector<std::string> _Watched;
std::string _WatchedFor;			// The scenario the watched movies led into.

std::string _BatchTitle;			// Shell_Load_Screen_Batch.
std::string _BatchLine;
double _BatchFrom = 0.0;
double _BatchTo = 1.0;


// A still from the most recent of the watched movies that has one.
bool Watched_Still(std::vector<uint32_t> & pixels, int & width, int & height)
{
	for (auto it = _Watched.rbegin(); it != _Watched.rend(); ++it) {
		if (Movie_Still_Get(it->c_str(), pixels, width, height)) return(true);
	}
	return(false);
}


// How the briefing is dressed for each side: GDI's orders come as a military briefing from
// EVA, Nod's as a directive relayed by CABAL.
struct BriefThemeType
{
	unsigned Accent;
	char const * Side;
	char const * Logo;
	char const * Title;
	char const * Source;
	char const * OrdersCode;
	char const * Orders;
	char const * NoOrders;
	char const * Receiving;
	char const * MapCode;
	char const * Map;
	char const * TipCode;
	char const * Tip;
	char const * Loading;
	char const * Ready;
	char const * Begin;
};

BriefThemeType const _Themes[2] = {
	{SHELL_AMBER, "GDI", "GDI.PNG", "MISSION BRIEFING", "GDI COMMAND " SHELL_DOT " EVA UPLINK",
		"OBJ", "OBJECTIVES", "NO BRIEFING FOR THIS MISSION", "RECEIVING ORDERS" SHELL_ELLIPSIS,
		"MAP", "AREA OF OPERATIONS", "TIP", "FIELD MANUAL",
		"ESTABLISHING BATTLEFIELD CONTROL", "BATTLEFIELD CONTROL ESTABLISHED", "BEGIN MISSION"},
	{SHELL_RED, "NOD", "NOD.PNG", "MISSION DIRECTIVE", "BROTHERHOOD OF NOD " SHELL_DOT " CABAL RELAY",
		"DIR", "DIRECTIVES", "NO DIRECTIVE FOR THIS MISSION", "AWAITING THE WORD OF KANE" SHELL_ELLIPSIS,
		"TGT", "TARGET ZONE", "DOC", "TACTICAL DOCTRINE",
		"OPENING THE LINK TO CABAL", "CABAL LINK ESTABLISHED", "EXECUTE"},
};


// A random tip for the briefing screen, picked without touching the game's own random numbers.
std::string Shell_Load_Tip(void)
{
	static char const * const _tips[] = {
		"Harvesters are your income. Escort them, and build a second refinery early.",
		"Silos store what your refineries cannot. Credits stop climbing when storage is full.",
		"Engineers capture enemy and neutral buildings. Tech buildings grant their bonus to the owner.",
		"Veins damage units that cross them, and a vein hole spawns visceroids. Burn them out.",
		"Tiberium hurts infantry standing in it. Cyborgs walk through it unharmed.",
		"Ion storms ground aircraft and knock out radar until they pass.",
		"Firestorm walls and laser fences stop units cold. Look for the generator behind them.",
		"Units in the shadow of the shroud are not gone. Scout before you commit.",
		"Subterranean units surface under your base. A sensor array shows them coming.",
		"Hover units cross water. Use them to flank an enemy that guards only the land.",
		"Repair pads and service depots fix vehicles for credits. Damaged units lose speed and firepower.",
		"Selling a building returns part of its cost. Sell what you no longer need when money is short.",
		"Hold Ctrl to force-fire at the ground, a bridge or your own units.",
		"Double-click a unit to select every unit of its type on screen.",
		"Ctrl and a number key make a team; press the number again to select it, twice to center on it.",
		"Power plants keep defenses running. Low power slows production and shuts down base defenses.",
		"Walls are cheap. A wall line funnels attackers into your defenses.",
		"Bridges can be destroyed and repaired. An engineer at the hut on its end rebuilds it.",
		"Veterans fight harder. Keep wounded units alive and send them for repair.",
		"Mobile sensor arrays and stealth detectors uncover cloaked units nearby.",
		"Crates hold money, upgrades and the occasional surprise.",
		"Rocky ground and cliffs block vehicles. Infantry and jump jets go where tanks cannot.",
		"Deploy the MCV where Tiberium is near and the approaches are few.",
		"The EMP knocks out vehicles and buildings for a while. Strike when it lands.",
		"Press the restate key in the mission to read these objectives again.",
	};
	unsigned seed = GetTickCount() ^ (GetCurrentProcessId() << 8);
	return(_tips[seed % (sizeof(_tips) / sizeof(_tips[0]))]);
}


class LoadScreenClass : public ShellScreenClass
{
	public:
		// holo: a briefing drawn on the holotable when it is available (the one before a mission; the one restated
		// during it stays flat).
		LoadScreenClass(char const * filename, bool briefing, bool holo = false);

		void Update(double const * progress, int count, char const * stage);
		void Animate(void);
		int Wait_Ready(void);
		void Feed_Stop(void);

		// Shown again during the mission from the game menu: already loaded, and Resume
		// returns to the battle.
		bool Restate = false;
		void Enable_Restate(void)
		{
			Restate = true;
			Use_Backdrop(165);
			Use_MenuStudio_Skin();
		}

		// A loaded briefing that can be left for where the player came from: the footer button's
		// label, what Esc is said to do, and whether the player left that way.
		std::string BackLabel;
		std::string BackHint;
		bool WentBack = false;

		bool const Briefing;

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual bool Modal_Backdrop_Rect(int & x, int & y, int & w, int & h) const override
		{
			if (!Restate) return(ShellScreenClass::Modal_Backdrop_Rect(x, y, w, h));
			return(Design_Rect_To_Backdrop(SHELL_MARGIN - 24.0f, 72.0f, SHELL_CONTENT_W + 48.0f, SHELL_FOOT_Y + SHELL_FOOT_H - 48.0f, x, y, w, h));
		}
		virtual int Click(int id, int, int) override;
		virtual int Key(int code, int) override;
		virtual bool Tick(DWORD now) override;
		virtual int Abandoned(void) override {return(BRIEF_BEGIN);}
		virtual int Poll(void) override;
		virtual bool Header_Nod(void) const override {return(Briefing && !GDI);}
		// The briefing is about a side and wears its scheme on the holotable, as the mission record does.
		virtual ShellThemeMode Holo_Page_Theme(void) const override {return(Briefing ? (GDI ? SHELL_THEME_GDI : SHELL_THEME_NOD) : HoloShellClass::Get().Scheme_Theme());}
		virtual bool Holo_Page_Nod(void) const override {return(Briefing && !GDI);}
		virtual void Holo_Frame(double dt) override
		{
			ShellScreenClass::Holo_Frame(dt);
			if (Holo_Page() && Briefing && BriefingSpinActive) {
				HoloShellClass::Get().Add_Spinning_Emblem(15, !GDI, BriefingSpinX, BriefingSpinY, BriefingSpinSize, true, 0.92f);
			}
		}

	private:
		enum {BRIEF_BEGIN = 1, BRIEF_REPLAY = 2, BRIEF_BACK = 3};

		// Puts the screen up with what is known now: the first time as Show_Once does, after that (on the
		// holotable) one pass, so the loader is not held up by Show_Once's fade each time.
		void Present(void);
		bool Shown = false;
		// Test only (HoloShotSet=s3001): the stills taken so far.
		bool LoadingShot = false;
		void Shot_Ready(void);

		void Read_Preview(char const * filename);
		void Preview_From_Surface(XSurface * surface);
		void Render_Briefing(ShellCanvasClass & canvas, double overall, char const * percent);
		void Refresh_Briefing(void);
		void Feed_Start(void);
		bool Feed_Advance(void);
		static bool Is_Blank(std::vector<uint32_t> const & pixels);

		// The briefing movie, looping silently behind the mission's name once it is loaded.
		VQHandle * Feed;
		std::string FeedName;
		DWORD FeedLast;

		bool Loaded;
		bool GDI;
		bool BriefingSpinActive = false;
		float BriefingSpinX = 0.0f;
		float BriefingSpinY = 0.0f;
		float BriefingSpinSize = 0.0f;
		std::string FileName;
		std::string Objectives;
		std::vector<uint32_t> StillPixels;
		int StillWidth;
		int StillHeight;
		std::string Tip;
		std::string Difficulty;
		int TechLevel;

		DWORD HoldSince = 0;
		std::string MapName;
		std::string Mode;
		std::vector<uint32_t> PreviewPixels;
		int PreviewWidth;
		int PreviewHeight;
		std::vector<double> Progress;
		std::string Stage;
		DWORD LastDraw;
};


LoadScreenClass::LoadScreenClass(char const * filename, bool briefing, bool holo) :
	Briefing(briefing),
	Loaded(false),
	GDI(_BriefGDI),
	Feed(nullptr),
	FeedName(),
	FeedLast(0),
	FileName(),
	Objectives(),
	StillPixels(),
	StillWidth(0),
	StillHeight(0),
	Tip(),
	Difficulty(),
	TechLevel(-1),
	MapName(),
	Mode(),
	PreviewPixels(),
	PreviewWidth(0),
	PreviewHeight(0),
	Progress(),
	Stage(),
	LastDraw(0)
{
	// The map's own name, where the scenario list knows it; otherwise its file name.
	char const * slash = strrchr(filename, '\\');
	std::string file = slash != nullptr ? slash + 1 : filename;
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		if (_stricmp(Session.Scenarios[index]->Get_Filename(), file.c_str()) == 0) {
			MapName = Shell_From_Ansi(Session.Scenarios[index]->Description());
			break;
		}
	}
	if (MapName.empty()) {
		size_t dot = file.find_last_of('.');
		MapName = Shell_Upper(file.substr(0, dot).c_str());
	}

	switch (Session.Type) {
		case GAME_NORMAL: Mode = "CAMPAIGN"; break;
		case GAME_SKIRMISH: Mode = "SKIRMISH"; break;
		default: Mode = "MULTIPLAYER"; break;
	}

	FileName = file;
	Read_Preview(file.c_str());

	if (Briefing) {
		Tip = Shell_Load_Tip();
		Watched_Still(StillPixels, StillWidth, StillHeight)
			|| Movie_Still_Get(_BriefMovie.c_str(), StillPixels, StillWidth, StillHeight)
			|| Movie_Still_Get(_IntroMovie.c_str(), StillPixels, StillWidth, StillHeight);
	}
	if (holo) {
		Use_Holotable();
	}
}


void LoadScreenClass::Present(void)
{
	if (Shown && Holo_Page()) {
		Dirty = true;
		Redraw_Holo_Screen(true);
		return;
	}
	Shown = true;
	Show_Once();
}


void LoadScreenClass::Read_Preview(char const * filename)
{
	MapPreviewClass preview;
	if (Session.Type == GAME_NORMAL || !ModeMaps::Read_Preview(preview, filename, Session.Options.GameMode)) {
		preview.Read_INI_Preview(filename);
	}
	if (preview.Get_Preview_Surface() == nullptr && Briefing) {
		// A campaign map carries no preview of its own; one made when it was last played will do.
		preview.Read_Cache(filename);
	}
	Preview_From_Surface(preview.Get_Preview_Surface());
	if (Is_Blank(PreviewPixels)) {
		// Some campaign maps carry an empty preview; the loaded map is drawn instead.
		PreviewPixels.clear();
		PreviewWidth = PreviewHeight = 0;
	}
}


bool LoadScreenClass::Is_Blank(std::vector<uint32_t> const & pixels)
{
	if (pixels.empty()) return(true);
	size_t lit = 0;
	for (uint32_t pixel : pixels) {
		if (((pixel >> 16) & 0xFF) + ((pixel >> 8) & 0xFF) + (pixel & 0xFF) > 24) lit++;
	}
	return(lit * 50 < pixels.size());
}


void LoadScreenClass::Preview_From_Surface(XSurface * surface)
{
	if (surface == nullptr || surface->Bytes_Per_Pixel() != 2 || surface->Get_Width() <= 0 || surface->Get_Height() <= 0) return;
	uint8_t const * base = (uint8_t const *)surface->Lock();
	if (base == nullptr) return;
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


/// <summary>
/// Takes the latest progress and redraws. Loading runs flat out on this thread, so the
/// screen is drawn at most ten times a second, and always when a stage or the end arrives.
/// </summary>
void LoadScreenClass::Update(double const * progress, int count, char const * stage)
{
	Progress.assign(progress, progress + std::max(count, 0));
	bool newstage = stage != nullptr && Stage != stage;
	if (stage != nullptr) Stage = stage;

	double overall = 0.0;
	for (double value : Progress) overall += value;
	overall = Progress.empty() ? 0.0 : overall / Progress.size();

	DWORD now = GetTickCount();
	if (!newstage && overall < 0.999 && now - LastDraw < 100 && LastDraw != 0) {
		return;
	}
	LastDraw = now;
	Present();
	// Test only (HoloShotSet=s3001): the briefing part way through loading.
	if (Briefing && !LoadingShot && overall >= 0.25 && Holo_Shot_Briefing()) {
		LoadingShot = true;
		std::string const name = std::string("s3001_brief_") + (_BriefGDI ? "gdi_" : "nod_") + FileName + "_loading";
		Holo_Shot_Page_Still(*this, Holo_Page(), name.c_str());
	}
}


/// <summary>
/// Redraws with the progress already known, so the spinner and the bar keep moving while the
/// loader works between its milestones.
/// </summary>
void LoadScreenClass::Animate(void)
{
	DWORD now = GetTickCount();
	if (now - LastDraw < 50) {
		return;
	}
	LastDraw = now;
	Present();
}


void LoadScreenClass::Render(ShellCanvasClass & canvas)
{
	double overall = 0.0;
	for (double value : Progress) overall += value;
	overall = Progress.empty() ? 0.0 : std::clamp(overall / Progress.size(), 0.0, 1.0);
	if (Loaded) overall = 1.0;
	bool const batch = !_BatchTitle.empty() && !Briefing;
	if (batch) overall = _BatchFrom + (_BatchTo - _BatchFrom) * overall;

	char percent[16];
	snprintf(percent, sizeof(percent), "%d%%", (int)(overall * 100.0 + 0.5));
	if (Briefing) {
		Render_Briefing(canvas, overall, percent);
		return;
	}
	std::vector<ShellTileType> tiles = {
		{"MODE", Mode, SHELL_WHITE, SHELL_BLACK},
		{"LOADED", percent, overall >= 0.999 ? SHELL_GREEN : SHELL_AMBER, SHELL_BLACK, overall >= 0.999 ? SHELL_ICON_ONLINE : SHELL_ICON_BUSY},
	};
	std::string code = batch ? _BatchTitle : "LOAD 01 " SHELL_DOT " " + Shell_Upper(MapName.c_str());
	Header(canvas, "STANDBY", code.c_str(), tiles);

	float top = SHELL_BODY_Y;
	float bottom = SHELL_FOOT_Y + SHELL_FOOT_H;
	float mapw = 2340.0f;
	float barh = 150.0f;
	float maph = bottom - top - barh - 24.0f;

	// The battlefield.
	Panel(canvas, SHELL_MARGIN, top, mapw, maph);
	float infoh = 120.0f;
	float ax = SHELL_MARGIN + 32.0f;
	float ay = top + 32.0f;
	float aw = mapw - 64.0f;
	float ah = maph - infoh - 64.0f;
	if (!PreviewPixels.empty()) {
		float scale = std::min(aw / PreviewWidth, ah / PreviewHeight);
		float dw = PreviewWidth * scale;
		float dh = PreviewHeight * scale;
		canvas.Draw_Pixels(PreviewPixels.data(), PreviewWidth, PreviewHeight, ax + (aw - dw) / 2.0f, ay + (ah - dh) / 2.0f, dw, dh);
	} else {
		canvas.Text(ax + aw / 2.0f, ay + ah / 2.0f - 24.0f, "NO PREVIEW FOR THIS MAP", SHELL_FONT_DISPLAY, 30.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.1f);
	}
	canvas.Fill(SHELL_MARGIN, top + maph - infoh, mapw, 2.0f, SHELL_RULE);
	canvas.Text(SHELL_MARGIN + 40.0f, top + maph - infoh + 22.0f, "BATTLEFIELD", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	Marquee(canvas, SHELL_MARGIN + 40.0f, top + maph - infoh + 54.0f, mapw - 80.0f, MapName.c_str(), SHELL_FONT_DISPLAY, 34.0f, SHELL_WHITE, 0.06f);

	// The players, each with how far along their machine is in a network game.
	float px = SHELL_MARGIN + mapw + 24.0f;
	float pw = SHELL_MARGIN + SHELL_CONTENT_W - px;
	Panel(canvas, px, top, pw, maph);
	float y = Panel_Head(canvas, px, top, pw, "PLY", "COMMANDERS", SHELL_WHITE) + 24.0f;
	bool network = Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH;
	// More than eight commanders (Sole Survivor) take shorter rows so all of them fit.
	bool const crowded = Session.Players.Count() > 8;
	float const k = crowded ? 0.6f : 1.0f;
	for (int index = 0; !batch && index < Session.Players.Count() && y + 110.0f * k < top + maph; index++) {
		NodeNameType const * node = Session.Players[index];
		int color = node->Player.Color;
		unsigned swatch = PlayerColors::Is_Valid(color) ? Shell_Colorref_To_RGB(PlayerColorTable[color]) : SHELL_MUTED;
		canvas.Fill(px + 32.0f, y + 6.0f * k, 36.0f * k, 36.0f * k, swatch);
		Marquee(canvas, px + 92.0f, y, pw - 300.0f, Shell_From_Ansi(node->Name).c_str(), SHELL_FONT_BODY_BOLD, crowded ? 24.0f : 30.0f, SHELL_WHITE);
		int house = node->Player.House;
		if (house >= 0 && house < HouseTypes.Count()) {
			canvas.Text(px + pw - 32.0f, y + 6.0f * k, Shell_Upper(HouseTypes[house]->GivenName).c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
		}
		if (network) {
			double value = index < (int)Progress.size() ? std::clamp(Progress[index], 0.0, 1.0) : 0.0;
			canvas.Fill(px + 92.0f, y + 56.0f * k, pw - 124.0f, 8.0f, SHELL_RULE);
			canvas.Fill(px + 92.0f, y + 56.0f * k, (pw - 124.0f) * (float)value, 8.0f, value >= 0.999 ? SHELL_GREEN : swatch);
			y += 100.0f * k;
		} else {
			y += 76.0f * k;
		}
	}
	if (!batch && Session.Type == GAME_SKIRMISH && Session.Players.Count() <= 1 && Session.Options.AIPlayers > 0) {
		Icon(canvas, SHELL_ICON_COMPUTER, px + 50.0f, y + 24.0f, 16.0f, SHELL_MUTED);
		char line[64];
		snprintf(line, sizeof(line), "%d COMPUTER OPPONENT%s", Session.Options.AIPlayers, Session.Options.AIPlayers == 1 ? "" : "S");
		canvas.Text(px + 92.0f, y + 6.0f, line, SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.12f);
	}

	// The overall bar and what the loader is doing.
	float by = top + maph + 24.0f;
	Panel(canvas, SHELL_MARGIN, by, SHELL_CONTENT_W, barh);
	std::string stage = batch ? _BatchLine : Stage.empty() ? std::string("ESTABLISHING BATTLEFIELD CONTROL") : Shell_Upper(Stage.c_str());
	Icon(canvas, overall >= 0.999 ? SHELL_ICON_ONLINE : SHELL_ICON_BUSY, SHELL_MARGIN + 54.0f, by + 46.0f, 16.0f, overall >= 0.999 ? SHELL_GREEN : SHELL_AMBER);
	Marquee(canvas, SHELL_MARGIN + 90.0f, by + 30.0f, SHELL_CONTENT_W - 360.0f, stage.c_str(), SHELL_FONT_MONO, 24.0f, SHELL_SOFT, 0.14f);
	canvas.Text(SHELL_MARGIN + SHELL_CONTENT_W - 32.0f, by + 24.0f, percent, SHELL_FONT_DISPLAY, 34.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
	float track = SHELL_CONTENT_W - 64.0f;
	canvas.Fill(SHELL_MARGIN + 32.0f, by + barh - 52.0f, track, 16.0f, SHELL_RULE);
	canvas.Fill(SHELL_MARGIN + 32.0f, by + barh - 52.0f, track * (float)overall, 16.0f, overall >= 0.999 ? SHELL_GREEN : SHELL_AMBER);

	// A light runs along the part still to load, to show the loader is alive.
	if (overall < 0.999) {
		float rest = track * (1.0f - (float)overall);
		float sweep = std::min(240.0f, rest);
		float phase = (GetTickCount() % 1400) / 1400.0f;
		float sx = SHELL_MARGIN + 32.0f + track * (float)overall + (rest - sweep) * phase;
		canvas.Fill(sx, by + barh - 52.0f, sweep, 16.0f, SHELL_AMBER, 70);
	}
}


int LoadScreenClass::Key(int code, int)
{
	if (Loaded && (code == VK_RETURN || code == VK_SPACE)) {
		return(BRIEF_BEGIN);
	}
	if (Loaded && code == VK_ESCAPE && !BackLabel.empty()) {
		return(BRIEF_BACK);
	}
	return(-1);
}


int LoadScreenClass::Click(int id, int, int)
{
	if (!Loaded) {
		return(-1);
	}
	if (!BackLabel.empty() && (id == BRIEF_BACK || ClickButton == VK_RBUTTON)) {
		return(BRIEF_BACK);
	}
	return(id == BRIEF_BEGIN || id == BRIEF_REPLAY ? id : -1);
}


/// <summary>
/// Takes up what the scenario has made known so far: its name, its objectives, the player's
/// tech level and how hard the mission is.
/// </summary>
void LoadScreenClass::Refresh_Briefing(void)
{
	if (Scen == nullptr) return;
	if (Scen->Description[0] != '\0') {
		MapName = Shell_From_Ansi(Scen->Description);
	}

	if (Objectives.empty()) {
		std::string text = Scen->BriefingText;
		if (text.empty() && Scen->ScenarioName[0] != '\0') {
			// The original missions keep their briefings in the mission database instead.
			char const * const books[] = {"MISSION.INI", "MISSION1.INI", "MISSION2.INI"};
			for (char const * book : books) {
				CCFileClass file(book);
				if (!file.Is_Available()) continue;
				CCINIClass ini;
				ini.Load(file, false);
				char key[32] = "";
				ini.Get_String(Scen->ScenarioName, "Briefing", "", key, sizeof(key));
				if (key[0] == '\0') continue;
				static char block[2048];
				block[0] = '\0';
				ini.Get_TextBlock(key, block, sizeof(block));
				text = block;
				if (!text.empty()) break;
			}
		}
		for (char & ch : text) {
			if (ch == '@') ch = '\n';
		}
		Objectives = Shell_From_Ansi(text.c_str());
	}

	if (PlayerPtr != nullptr) {
		TechLevel = PlayerPtr->Control.TechLevel;
		GDI = Scen->IsGDI;
	}
	if (Session.DifficultyName[0] != '\0') {
		Difficulty = Shell_Upper(Session.DifficultyName);
	} else {
		static int const _names[3] = {TXT_HARD, TXT_MEDIUM, TXT_EASY};
		Difficulty = Shell_Upper(Shell_From_Ansi(Fetch_String(_names[std::clamp((int)Scen->CDifficulty, 0, 2)])).c_str());
	}
}


/// <summary>
/// Holds the briefing up once the mission is loaded, until the player says they are ready.
/// </summary>
/// <returns>BRIEF_BEGIN to start the mission, or BRIEF_REPLAY to see the briefing movie again
/// and come back.</returns>
int LoadScreenClass::Wait_Ready(void)
{
	Loaded = true;
	Refresh_Briefing();

	// The map as loaded, which is truer than any preview stored with it. Cache campaign briefings on disk.
	{
		std::vector<uint32_t> stored;
		stored.swap(PreviewPixels);
		int storedw = PreviewWidth;
		int storedh = PreviewHeight;
		PreviewWidth = PreviewHeight = 0;
		bool const use_cache = !Restate && Scen != nullptr && !Scen->IsRandom && Scen->ScenarioName[0] != '\0';
		MapPreviewClass preview;
		if (!use_cache || !preview.Read_Cache(Scen->ScenarioName)) {
			preview.Create_Preview();
			if (use_cache && preview.Get_Preview_Surface() != NULL) {
				preview.Write_Cache(Scen->ScenarioName);
			}
		}
		Preview_From_Surface(preview.Get_Preview_Surface());
		if (Is_Blank(PreviewPixels) && !stored.empty()) {
			PreviewPixels.swap(stored);
			PreviewWidth = storedw;
			PreviewHeight = storedh;
		}
	}
	if (StillPixels.empty()) {
		Watched_Still(StillPixels, StillWidth, StillHeight)
			|| Movie_Still_Get(_BriefMovie.c_str(), StillPixels, StillWidth, StillHeight)
			|| Movie_Still_Get(_IntroMovie.c_str(), StillPixels, StillWidth, StillHeight);
	}
	Shell_Mark_Transition("mission loaded");
	Feed_Start();
	int result = Run();
	Feed_Stop();
	WentBack = result == BRIEF_BACK;
	return(result);
}


/// <summary>
/// Starts the briefing movie (or the intro, when there is no briefing) playing silently in the
/// still's place, the way the main menu plays its feeds.
/// </summary>
void LoadScreenClass::Feed_Start(void)
{
	FeedLast = 0;
	if (Feed != nullptr || AlternateSurface == nullptr) return;
	FeedName = !_Watched.empty() ? _Watched.back() : (!_BriefMovie.empty() ? _BriefMovie : _IntroMovie);
	if (FeedName.empty() || !CCFileClass(FeedName.c_str()).Is_Available()) return;

	// A movie with a sound track reformats the primary sound buffer, which would cut the music.
	bool muted = Get_Option(OPTION_NO_AUDIO);
	Set_Option(OPTION_NO_AUDIO);
	Feed = Movie_Create(FeedName.c_str(), AlternateSurface, Rect(0, 0, 0, 0), Rect(0, 0, 0, 0), 0, false);
	if (!muted) Clear_Option(OPTION_NO_AUDIO);
	if (Feed != nullptr) {
		// The movie's own size, on a cleared surface: a movie smaller than 640 by 400 would leave
		// the rest of that area as the last movie had it.
		int width = std::clamp(Feed->VQA != nullptr ? Feed->VQA->Get_VQA_Width() : 640, 8, AlternateSurface->Get_Width());
		int height = std::clamp(Feed->VQA != nullptr ? Feed->VQA->Get_VQA_Height() : 400, 8, AlternateSurface->Get_Height());
		Feed->InitialRect = Rect((AlternateSurface->Get_Width() - width) / 2, (AlternateSurface->Get_Height() - height) / 2, width, height);
		Feed->StretchRect = Feed->InitialRect;
		uint8_t * clear = (uint8_t *)AlternateSurface->Lock();
		if (clear != nullptr) {
			for (int y = 0; y < AlternateSurface->Get_Height(); y++) {
				memset(clear + (size_t)y * AlternateSurface->Stride(), 0, (size_t)AlternateSurface->Get_Width() * AlternateSurface->Bytes_Per_Pixel());
			}
			AlternateSurface->Unlock();
		}
	}
}


void LoadScreenClass::Feed_Stop(void)
{
	if (Feed != nullptr) {
		Movie_Destroy(Feed);
		delete Feed;
		Feed = nullptr;
	}
}


/// <summary>
/// Moves the feed on a frame when one is due and takes the frame for the still. At the end
/// the movie starts again from the top.
/// </summary>
bool LoadScreenClass::Feed_Advance(void)
{
	if (Feed == nullptr) return(false);
	bool finished = false;
	DWORD now = GetTickCount();
	if (FeedLast == 0) FeedLast = now;
	if (!Movie_Advance_Frame(Feed, finished)) {
		// A movie can rest on its last frame without saying it is over.
		if (!finished && GameInFocus && now - FeedLast > 1500) finished = true;
		if (finished) {
			FeedLast = 0;
			Feed_Stop();
			Feed_Start();
		}
		return(false);
	}

	FeedLast = now;
	Rect source = Feed->InitialRect;
	uint8_t const * base = (uint8_t const *)AlternateSurface->Lock();
	if (base == nullptr) return(false);
	int stride = AlternateSurface->Stride();
	bool is565 = Shell_Surface_Is_565();
	StillWidth = source.Width;
	StillHeight = source.Height;
	StillPixels.resize((size_t)StillWidth * StillHeight);
	for (int y = 0; y < StillHeight; y++) {
		uint16_t const * row = (uint16_t const *)(base + (size_t)(source.Y + y) * stride) + source.X;
		uint32_t * out = &StillPixels[(size_t)y * StillWidth];
		for (int x = 0; x < StillWidth; x++) {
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
	AlternateSurface->Unlock();
	return(true);
}


/// <summary>
/// A background test run (SPAWN.INI [Benchmark] Background=yes) has nobody to press Begin: the
/// briefing, with its intro still playing, is left on its own after a short hold.
/// </summary>
int LoadScreenClass::Poll(void)
{
	if (Spawner_Background() && Briefing && Loaded) {
		DWORD const now = GetTickCount();
		if (HoldSince == 0) {
			HoldSince = now;
		}
		if (now - HoldSince >= 1500) {
			if (Holo_Shot_Briefing()) {
				Shot_Ready();
			}
			DebugString("Background mode: briefing accepted\n");
			return(BRIEF_BEGIN);
		}
	}
	return(-1);
}


// Test only (HoloShotSet=s3001): the loaded briefing, its pass time, and the begin button under the mouse.
void LoadScreenClass::Shot_Ready(void)
{
	std::string const name = std::string("s3001_brief_") + (GDI ? "gdi_" : "nod_") + FileName;
	Holo_Shot_Page_Still(*this, Holo_Page(), name.c_str());
	if (Holo_Page()) {
		double const steady = Holo_Shot_Passes(30);
		double const drawn = Holo_Shot_Passes(20, true);
		DebugString("HoloShot: %s pass %.2f ms steady, %.2f ms with the page drawn again (holotable page)\n", name.c_str(), steady, drawn);
	}
	Shot_Hover(BRIEF_BEGIN, 0);
	if (!Holo_Page()) {
		Redraw();
	}
	Holo_Shot_Page_Still(*this, Holo_Page(), (name + "_hover").c_str());
}


bool LoadScreenClass::Tick(DWORD)
{
	return(Feed_Advance());
}


void LoadScreenClass::Render_Briefing(ShellCanvasClass & canvas, double overall, char const * percent)
{
	BriefingSpinActive = false;
	if (!Loaded) Refresh_Briefing();
	BriefThemeType const & theme = _Themes[GDI ? 0 : 1];
	unsigned accent = theme.Accent;
	if (Restate) {
		float const fx = SHELL_MARGIN - 24.0f, fy = 72.0f, fw = SHELL_CONTENT_W + 48.0f, fh = SHELL_FOOT_Y + SHELL_FOOT_H - 48.0f;
		Shell_Modal_Backing(canvas, fx, fy, fw, fh);
		unsigned const trim = GDI ? 0xFFAD55u : 0xFF371Eu;
		canvas.Fill(fx, fy, fw, 3.0f, trim);
		canvas.Fill(fx, fy + fh - 3.0f, fw, 3.0f, trim);
	}

	char tech[16] = SHELL_EN_DASH;
	if (TechLevel >= 0) snprintf(tech, sizeof(tech), "%d", TechLevel);
	std::vector<ShellTileType> tiles = {
		{"SIDE", theme.Side, accent, SHELL_BLACK},
		{"TECH LEVEL", tech, SHELL_WHITE, SHELL_BLACK},
		{"DIFFICULTY", Difficulty.empty() ? std::string(SHELL_EN_DASH) : Difficulty, SHELL_WHITE, SHELL_BLACK},
		{Loaded ? "STATUS" : "LOADED", Loaded ? std::string("READY") : std::string(percent), Loaded ? SHELL_GREEN : accent, SHELL_BLACK, Loaded ? SHELL_ICON_ONLINE : SHELL_ICON_BUSY},
	};
	char number[16];
	snprintf(number, sizeof(number), "MSN %02d", Scen != nullptr ? std::max(Scen->Scenario, 1) : 1);
	std::string code = std::string(theme.Side) + " " + number + " " SHELL_DOT " " + Shell_Upper(MapName.c_str());
	Header(canvas, theme.Title, code.c_str(), tiles);

	float top = SHELL_BODY_Y;
	float bottom = SHELL_FOOT_Y - 24.0f;
	float lw = 1960.0f;
	float rx = SHELL_MARGIN + lw + 24.0f;
	float rw = SHELL_MARGIN + SHELL_CONTENT_W - rx;

	// The still from the briefing movie, or the mission's name where there is none.
	float sh = 900.0f;
	Panel(canvas, SHELL_MARGIN, top, lw, sh);
	float sx = SHELL_MARGIN + 2.0f;
	float sy = top + 2.0f;
	float sw = lw - 4.0f;
	float sah = sh - 4.0f;
	if (!StillPixels.empty()) {
		float scale = std::max(sw / StillWidth, sah / StillHeight);
		float dw = StillWidth * scale;
		float dh = StillHeight * scale;
		canvas.Set_Clip(sx, sy, sw, sah);
		canvas.Draw_Pixels(StillPixels.data(), StillWidth, StillHeight, sx + (sw - dw) / 2.0f, sy + (sah - dh) / 2.0f, dw, dh);
		if (Holo_Drawing(canvas) && Options.MenuScanlines) {
			for (float j = sy; j < sy + sah; j += 8.0f) canvas.Fill(sx, j, sw, 2.5f, 0x000000u, 40);
		}
		canvas.Clear_Clip();
		canvas.Fill_Linear_Gradient(sx, sy + sah - 210.0f, sw, 210.0f, 0x020506u, 0, 0x020506u, 224, true, 1.25f);
	} else {
		canvas.Fill(sx, sy, sw, sah, SHELL_PANEL);
		canvas.Text(sx + sw / 2.0f, sy + sah / 2.0f - 60.0f, "NO BRIEFING FOOTAGE", SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_CENTER, 0.16f);
	}

	// The side's dress: its colour along the top and down the caption, where the feed comes
	// from, and its emblem in the corner.
	canvas.Fill(sx, sy, sw, 8.0f, accent);
	canvas.Fill(sx, sy + 8.0f, sw, 64.0f, SHELL_BLACK, 150);
	canvas.Text(sx + 40.0f, sy + 26.0f, theme.Source, SHELL_FONT_MONO, 20.0f, accent, SHELL_ALIGN_LEFT, 0.16f);
	if (Shell_Has_Spin_Emblem(!GDI)) {
		float const side = 200.0f;
		float const ex = sx + sw - 40.0f - side;
		float const ey = sy + 104.0f;
		if (Holo_Drawing(canvas)) {
			BriefingSpinActive = true;
			BriefingSpinX = ex;
			BriefingSpinY = ey;
			BriefingSpinSize = side;
		} else {
			Shell_Draw_Spin_Emblem(canvas, !GDI, ex, ey, side, 0.0, false, 220);
		}
	} else {
		int logow = 0;
		int logoh = 0;
		if (Shell_Image_Size(theme.Logo, logow, logoh) && logow > 0 && logoh > 0) {
			float box = 200.0f;
			float scale = std::min(box / logow, box / logoh);
			canvas.Draw_Image(theme.Logo, sx + sw - 40.0f - logow * scale, sy + 104.0f, logow * scale, logoh * scale, 220);
		}
	}
	canvas.Fill(sx, sy + sah - 150.0f, 12.0f, 150.0f, accent);
	canvas.Text(sx + 40.0f, sy + sah - 132.0f, "OPERATION", SHELL_FONT_MONO, 20.0f, accent, SHELL_ALIGN_LEFT, 0.16f);
	Marquee(canvas, sx + 40.0f, sy + sah - 92.0f, sw - 80.0f, Shell_Upper(MapName.c_str()).c_str(), SHELL_FONT_DISPLAY, 48.0f, SHELL_WHITE, 0.08f);

	// The objectives.
	float oy = top + sh + 24.0f;
	float oh = bottom - oy;
	Panel(canvas, SHELL_MARGIN, oy, lw, oh);
	float ty = Panel_Head(canvas, SHELL_MARGIN, oy, lw, theme.OrdersCode, theme.Orders, accent) + 24.0f;
	if (Objectives.empty()) {
		canvas.Text(SHELL_MARGIN + 40.0f, ty + 10.0f, Loaded ? theme.NoOrders : theme.Receiving, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	} else {
		float size = 30.0f;
		float lineh = 44.0f;
		std::vector<std::string> lines = Shell_Wrap(canvas, Objectives.c_str(), SHELL_FONT_BODY, size, lw - 80.0f);
		int fit = (int)((oy + oh - 20.0f - ty) / lineh);
		if ((int)lines.size() > fit) {
			size = 25.0f;
			lineh = 36.0f;
			lines = Shell_Wrap(canvas, Objectives.c_str(), SHELL_FONT_BODY, size, lw - 80.0f);
			fit = (int)((oy + oh - 20.0f - ty) / lineh);
		}
		for (int index = 0; index < (int)lines.size() && index < fit; index++) {
			canvas.Text(SHELL_MARGIN + 40.0f, ty + index * lineh, lines[index].c_str(), SHELL_FONT_BODY, size, SHELL_WHITE);
		}
	}

	// The battlefield.
	float mh = 1100.0f;
	Panel(canvas, rx, top, rw, mh);
	float my = Panel_Head(canvas, rx, top, rw, theme.MapCode, theme.Map, accent) + 24.0f;
	float aw = rw - 64.0f;
	float ah = top + mh - 32.0f - my;
	if (!PreviewPixels.empty()) {
		float scale = std::min(aw / PreviewWidth, ah / PreviewHeight);
		float dw = PreviewWidth * scale;
		float dh = PreviewHeight * scale;
		canvas.Draw_Pixels(PreviewPixels.data(), PreviewWidth, PreviewHeight, rx + 32.0f + (aw - dw) / 2.0f, my + (ah - dh) / 2.0f, dw, dh);
	} else {
		canvas.Text(rx + rw / 2.0f, my + ah / 2.0f - 14.0f, Loaded ? "NO MAP PREVIEW" : "SURVEYING" SHELL_ELLIPSIS, SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_CENTER, 0.16f);
	}

	// A tip.
	float tipy = top + mh + 24.0f;
	float tiph = bottom - tipy;
	Panel(canvas, rx, tipy, rw, tiph);
	float tipty = Panel_Head(canvas, rx, tipy, rw, theme.TipCode, theme.Tip, accent) + 24.0f;
	std::vector<std::string> tiplines = Shell_Wrap(canvas, Tip.c_str(), SHELL_FONT_BODY, 30.0f, rw - 80.0f);
	for (int index = 0; index < (int)tiplines.size() && tipty + index * 46.0f + 46.0f < tipy + tiph; index++) {
		canvas.Text(rx + 40.0f, tipty + index * 46.0f, tiplines[index].c_str(), SHELL_FONT_BODY, 30.0f, SHELL_SOFT);
	}

	// Loading, then the go-ahead.
	// The way back, when there is one, takes the footer's left end like the tour screen's.
	float const backw = 440.0f;
	bool const canback = !BackLabel.empty();
	float const fx = SHELL_MARGIN + (canback ? backw + 24.0f : 0.0f);
	float bw = SHELL_CONTENT_W - 760.0f - 24.0f - (fx - SHELL_MARGIN);
	if (canback) {
		Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, backw, SHELL_FOOT_H, BackLabel.c_str(), BRIEF_BACK, 0, false, Loaded);
	}
	Panel(canvas, fx, SHELL_FOOT_Y, bw, SHELL_FOOT_H);
	if (!Loaded) {
		std::string stage = Stage.empty() ? std::string(theme.Loading) : Shell_Upper(Stage.c_str());
		Icon(canvas, SHELL_ICON_BUSY, fx + 50.0f, SHELL_FOOT_Y + 38.0f, 15.0f, accent);
		Marquee(canvas, fx + 86.0f, SHELL_FOOT_Y + 22.0f, bw - 300.0f, stage.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_SOFT, 0.14f);
		canvas.Text(fx + bw - 32.0f, SHELL_FOOT_Y + 18.0f, percent, SHELL_FONT_DISPLAY, 30.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		float track = bw - 64.0f;
		float by = SHELL_FOOT_Y + SHELL_FOOT_H - 34.0f;
		canvas.Fill(fx + 32.0f, by, track, 12.0f, SHELL_RULE);
		canvas.Fill(fx + 32.0f, by, track * (float)overall, 12.0f, accent);
		float rest = track * (1.0f - (float)overall);
		float sweep = std::min(240.0f, rest);
		float phase = (GetTickCount() % 1400) / 1400.0f;
		canvas.Fill(fx + 32.0f + track * (float)overall + (rest - sweep) * phase, by, sweep, 12.0f, accent, 70);
	} else {
		Icon(canvas, SHELL_ICON_ONLINE, fx + 50.0f, SHELL_FOOT_Y + SHELL_FOOT_H / 2.0f, 15.0f, SHELL_GREEN);
		std::string ready = Restate ? std::string("MISSION IN PROGRESS " SHELL_DOT " PRESS ENTER TO RESUME") : std::string(theme.Ready) + " " SHELL_DOT " PRESS ENTER WHEN READY";
		if (canback) {
			ready += " " SHELL_DOT " ESC " + BackHint;
		}
		Marquee(canvas, fx + 86.0f, SHELL_FOOT_Y + 40.0f, bw - 110.0f, ready.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_SOFT, 0.14f);
	}
	float bx = SHELL_MARGIN + SHELL_CONTENT_W - 760.0f;
	bool replay = !_Watched.empty() || !_BriefMovie.empty() || !_IntroMovie.empty();
	Button(canvas, bx, SHELL_FOOT_Y, 300.0f, SHELL_FOOT_H, "REPLAY", BRIEF_REPLAY, 0, false, Loaded && replay);
	Button(canvas, bx + 324.0f, SHELL_FOOT_Y, 436.0f, SHELL_FOOT_H, Restate ? "RESUME" : theme.Begin, BRIEF_BEGIN, 0, true, Loaded);
}


std::unique_ptr<LoadScreenClass> Screen;

}


bool Shell_Load_Screen_Begin(char const * filename)
{
	Screen.reset();
	if (filename == nullptr || !Shell_Dialogs_Available() || HiddenSurface->Get_Width() <= 640) {
		return(false);
	}
	bool briefing = _BriefingNext && Session.Type == GAME_NORMAL;
	_BriefingNext = false;
	Screen.reset(new LoadScreenClass(filename, briefing, briefing || Shell_Holo_Available()));
	if (briefing) {
		Screen->BackLabel = _BackLabel;
		Screen->BackHint = _BackHint;
	}
	_BackLabel.clear();
	_BackHint.clear();
	double none = 0.0;
	Screen->Update(&none, 1, nullptr);
	return(true);
}


void Shell_Load_Screen_Draw(double const * progress, int count, char const * stage)
{
	if (Screen) {
		Screen->Update(progress, count, stage);
	}
}


void Shell_Load_Screen_End(void)
{
	// A briefing on the holotable lets it go, so nothing of it is kept into the mission.
	if (Screen) {
		Screen->Leave_Holotable();
	}
	Screen.reset();
}


void Shell_Load_Screen_Animate(void)
{
	if (Screen) {
		Screen->Animate();
	}
}


bool Shell_Load_Screen_Active(void)
{
	return(Screen.get() != nullptr);
}


void Shell_Load_Screen_Batch(char const * title, char const * line, double from, double to)
{
	_BatchTitle = title != nullptr ? title : "";
	_BatchLine = line != nullptr ? line : "";
	_BatchFrom = std::clamp(from, 0.0, 1.0);
	_BatchTo = std::clamp(to, _BatchFrom, 1.0);
}


void Shell_Load_Screen_Briefing(char const * intro, char const * brief, bool gdi)
{
	_BriefingNext = true;
	_BriefGDI = gdi;
	_IntroMovie = intro != nullptr ? intro : "";
	_BriefMovie = brief != nullptr ? brief : "";
	_Watched.clear();
}


void Shell_Load_Screen_Back(char const * label, char const * hint)
{
	_BackLabel = label != nullptr ? label : "";
	_BackHint = hint != nullptr ? hint : "";
}


void Shell_Load_Screen_Movies(std::vector<std::string> const & watched)
{
	_Watched = watched;
	_WatchedFor = Scen != nullptr ? Scen->ScenarioName : "";
}


/// <summary>
/// Shows the mission briefing again during the mission, from the game menu, in place of the
/// old restatement screen. The movies are the ones watched on the way into this mission when
/// they are known, otherwise the ones the mission names.
/// </summary>
/// <returns>bool; Did the screen run? If not, the old screen should be used.</returns>
bool Shell_Restate_Mission(void)
{
	if (Scen == nullptr || !Shell_Dialogs_Available()) {
		return(false);
	}

	if (_stricmp(_WatchedFor.c_str(), Scen->ScenarioName) != 0) {
		_Watched.clear();
		_IntroMovie = Scen->IntroMovie != VQ_NONE ? std::string(Movies[Scen->IntroMovie]) + ".VQA" : std::string();
		_BriefMovie = Scen->BriefMovie != VQ_NONE ? std::string(Movies[Scen->BriefMovie]) + ".VQA" : std::string();
	}
	_BriefGDI = Scen->IsGDI;

	bool save_started = ScenarioActive;
	ScenarioActive = false;
	{
		LoadScreenClass screen(Scen->ScenarioName, true);
		screen.Enable_Restate();
		while (screen.Wait_Ready() == 2) {
			screen.Feed_Stop();
			ThemeType theme = Theme.What_Is_Playing();
			Theme.Stop();
			std::vector<std::string> const replay = !_Watched.empty() ? _Watched : std::vector<std::string>{_IntroMovie, _BriefMovie};
			for (std::string const & movie : replay) {
				if (!movie.empty()) Play_Movie(movie.c_str(), THEME_NONE, true, true, true);
			}
			Theme.Play_Song(theme);
		}
	}
	ScenarioActive = save_started;
	Keyboard->Clear();
	return(true);
}


bool Shell_Load_Screen_Holds(void)
{
	return(Screen.get() != nullptr && Screen->Briefing);
}


bool Shell_Load_Screen_Ready(void)
{
	if (!Shell_Load_Screen_Holds()) {
		return(true);
	}
	// Replay shows again what played on the way in: the intro, then the briefing.
	while (Screen->Wait_Ready() == 2) {
		Screen->Feed_Stop();
		// The movies are 16-bit frames: the holotable hands its frame over first and is built again after them.
		Screen->Leave_Holotable();
		std::vector<std::string> const replay = !_Watched.empty() ? _Watched : std::vector<std::string>{_IntroMovie, _BriefMovie};
		for (std::string const & movie : replay) {
			if (!movie.empty()) Play_Movie(movie.c_str(), THEME_NONE, true, true, true);
		}
	}
	return(!Screen->WentBack);
}


namespace {

// The standby screen shown on the way out of a match, while the menus are brought back.
class TransitionScreenClass : public ShellScreenClass
{
	public:
		TransitionScreenClass(char const * line) : Line(line != nullptr ? line : "")
		{
			if (Shell_Holo_Available()) {
				Use_Holotable();
			}
		}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override
		{
			if (Holo_Drawing(canvas)) {
				float cx = SHELL_DESIGN_WIDTH / 2.0f;
				float cy = SHELL_DESIGN_HEIGHT / 2.0f;
				Icon(canvas, SHELL_ICON_BUSY, cx, cy - 52.0f, 26.0f, SHELL_AMBER);
				canvas.Text(cx, cy + 16.0f, Line.c_str(), SHELL_FONT_MONO, 24.0f, SHELL_SOFT, SHELL_ALIGN_CENTER, 0.22f);
				return;
			}
			std::vector<ShellTileType> tiles = {
				{"STATUS", "STANDBY", SHELL_AMBER, SHELL_BLACK, SHELL_ICON_BUSY},
			};
			Header(canvas, "STANDBY", Line.c_str(), tiles);
			float cx = SHELL_DESIGN_WIDTH / 2.0f;
			float cy = SHELL_DESIGN_HEIGHT / 2.0f;
			Icon(canvas, SHELL_ICON_BUSY, cx, cy - 60.0f, 28.0f, SHELL_AMBER);
			canvas.Text(cx, cy + 10.0f, Line.c_str(), SHELL_FONT_MONO, 28.0f, SHELL_SOFT, SHELL_ALIGN_CENTER, 0.16f);
		}
		virtual int Click(int, int, int) override {return(-1);}

	private:
		std::string Line;
};

}


bool Shell_Transition_Screen(char const * line)
{
	if (!Shell_Dialogs_Available() || HiddenSurface == nullptr || HiddenSurface->Get_Width() <= 640) {
		return(false);
	}
	TransitionScreenClass screen(line);
	screen.Show_Once();
	return(true);
}
