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
#include "gamemode.h"
#include "horde.h"
#include "hudicon.h"
#include "shellruletips.h"

#include "shelllobby.h"

#include "_keyboar.h"
#include "data.h"
#include "discordrpc.h"
#include "gamedlg.h"
#include "globals.h"
#include "houstype.h"
#include "init.h"
#include "keyboard.h"
#include "language/language.h"
#include "mainopt.h"
#include "netdlg.h"
#include "netdlg2.h"
#include "netshare.h"
#include "playercolors.h"
#include "preview.h"
#include "session.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "timelimit.h"
#include "xsurface.h"
#include "zonemode.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <vector>


namespace {

struct LogLineType
{
	int Color;
	std::string Text;
};

std::deque<LogLineType> Log;
size_t const LOG_LIMIT = 200;

enum LobbyHitType {
	LH_GAME,
	LH_BACK,
	LH_HOST,
	LH_JOIN,
	LH_NAME,
	LH_COLOR,
	LH_CHAT,
	LH_START,
	LH_READY,
	LH_SIDE,
	LH_MYCOLOR,
	LH_MAP,
	LH_MAPSCROLL,
	LH_SLIDER,
	LH_CHECK,
	LH_AISTYLE,
	LH_KICK,
	LH_MODE,
	LH_RULESET,
	LH_TIMELIMIT,
	LH_HORDE,		// Horde Defence's rows; arg is Horde::SetupFieldType.
	LH_IONSTORMS,
	LH_ZONE,		// Sole Survivor: the shrinking zone row.
};

struct RuleSliderType
{
	int Control;
	char const * Label;
	char const * Tip;
};

RuleSliderType const RuleSliders[] = {
	{IDC_AIPLAYERS, "AI players", "Sets how many computer players join the match."},
	{IDC_AILEVEL_SLIDER, "AI level", "Sets the difficulty of the computer players."},
	{IDC_CREDITS, "Credits", ShellRuleTips::CREDITS},
	{IDC_UNITCOUNT, "Units", ShellRuleTips::UNITS},
	{IDC_TECHLEVEL, "Tech level", ShellRuleTips::TECH},
	{IDC_GAME_SPEED_SLIDER, "Speed", ShellRuleTips::SPEED},
};

struct RuleCheckType
{
	int Control;
	char const * Label;
	int Rule;		// The ModeRuleType a game mode knows this rule by.
};

RuleCheckType const RuleChecks[] = {
	{IDC_BASES, "Bases", MODERULE_BASES},
	{IDC_CRATES, "Crates", MODERULE_CRATES},
	{IDC_SHORT_GAME, "Short game", MODERULE_SHORT},
	{IDC_FOG_OF_WAR, "Fog of war", MODERULE_FOG},
	{IDC_SHROUD, "Shroud", MODERULE_SHROUD},
	{IDC_BRIDGE_DESTROY, "Destroyable bridges", MODERULE_BRIDGES},
	{IDC_REDEPLOY_MCV, "MCV redeploy", MODERULE_REDEPLOY},
	{IDC_MULTI_ENGINEER, "Multi-engineer", MODERULE_ENGINEER},
	{IDC_ALLIES, "Alliances", MODERULE_ALLIES},
	{IDC_HARVTRUCE, "Harvester truce", MODERULE_TRUCE},
	{IDC_WEATHER, "Active weather", MODERULE_WEATHER},
	{IDC_SUPPORT_POWERS, "Support powers", MODERULE_SUPPORTPOWERS},
	{IDC_MULTIPLE_QUEUES, "Multiple build queues", MODERULE_BUILDQUEUES},
	{IDC_FRIENDLY_FIRE, "Friendly fire", MODERULE_FRIENDLYFIRE},
	{IDC_SHARED_CREDITS, "Shared credits", MODERULE_SHAREDCREDITS},
};


// The "Ion storms" rule as the match will play it. Only the Definitive rules with Active weather on
// take the host's choice (sent with the other options); otherwise it shows what the map itself does.
bool Lobby_Ion_Storms(bool weather, bool & enabled)
{
	bool const map = Map_Has_Ion_Storms(Session.ScenarioFileName, Session.ScenarioDigest, Session.Options.Ruleset == RULESET_DEFINITIVE);
	enabled = weather && Session.Options.Ruleset == RULESET_DEFINITIVE;
	if (!enabled) {
		return(weather && map);
	}
	return(Session.Options.IonStorms < 0 ? map : Session.Options.IonStorms > 0);
}


// This lobby seats players without teams and does not limit how many join, so it offers
// only the modes that need neither; Horde Defence's seat limit is applied at start (netdlg2.cpp).
bool Lobby_Offers_Mode(int index)
{
	GameModeType const & mode = GameModes::At(index);
	return(mode.Teams != MODETEAMS_FIXED && (mode.MaxPlayers >= DEFAULT_MAX_PLAYERS || mode.Horde) && mode.MapMaxPlayers == 0);
}


// The scenario indices of the maps the session's mode offers, in list order.
std::vector<int> Offered_Maps(void)
{
	std::vector<int> offered;
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		if (GameModes::Offers_Map(Session.Options.GameMode, Session.Scenarios[index])) offered.push_back(index);
	}
	return(offered);
}


char const * House_Name(int house)
{
	if (house == LOBBY_OBSERVER_HOUSE) return("Observer");
	for (int index = 0; index < HouseTypes.Count(); index++) {
		if (HouseTypes[index]->House == house) return(HouseTypes[index]->GivenName);
	}
	return("?");
}


// The house the host's mode seats every player on (Orbital Drop: GDI), or -1. Every machine has
// the host's mode, so all of them show the same.
int Forced_House(void)
{
	int const type = GameModes::Forced_House_Type(Session.Options.GameMode);
	return(type >= 0 && type < HouseTypes.Count() ? (int)HouseTypes[type]->House : -1);
}


// The side a seat plays: its own choice unless the mode fixes it. Watching stays watching.
int Shown_House(int house)
{
	int const forced = Forced_House();
	return(forced >= 0 && house != LOBBY_OBSERVER_HOUSE ? forced : house);
}


// The side list entry picked before a fixed-side mode moved the player to watch, to go back to.
int PlayedSideEntry = -1;


unsigned House_Color(int house)
{
	if (house == LOBBY_OBSERVER_HOUSE) return(SHELL_SOFT);
	char const * name = House_Name(house);
	if (strnicmp(name, "GDI", 3) == 0) return(SHELL_AMBER);
	if (strnicmp(name, "Nod", 3) == 0) return(SHELL_RED);
	return(SHELL_BLUE);
}


/*
**	The lobby, in three states that follow the dialog underneath: the list of games on the
**	network, the room of a game being hosted, and the room of a game joined.
*/
class LobbyScreenClass : public ShellScreenClass
{
	public:
		LobbyScreenClass(void);

		// Test only (-SHELLSHOT=): pictures of the game list and of a hosted and a joined room.
		void Shoot(char const * folder);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual bool Text_Active(void) const override {return(true);}
		virtual int Navigation_Page(void) const override
		{
			int const dialog = ShotDialog != 0 ? ShotDialog : Net2_Shell_Dialog();
			return(dialog == IDD_MPLAYER_HOST || dialog == IDD_MPLAYER_GUEST ? 1 : 0);
		}
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Release(int id, int arg) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual void Select_Dropdown(int id, int arg, int value) override;
		virtual bool Tick(DWORD now) override;
		virtual void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_RELAYS, Holo_Page_Theme(), 0.48f);
			holo.Add_Page();
			PageMarquees.Pass();
		}

	private:
		void Cycle_Color(int direction);
		void Render_Browser(ShellCanvasClass & canvas);
		void Render_Room(ShellCanvasClass & canvas, bool host);
		void Render_Chat(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Preview(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Players(ShellCanvasClass & canvas, float x, float y, float w, float h, bool host);
		void Render_Rules(ShellCanvasClass & canvas, float x, float y, float w, float h, bool host);
		void Render_Maps(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Refresh_Preview(void);

		int ShotDialog = 0;		// Test only: the dialog the pictures stand for (no dialog is open then).
		std::string Chat;
		bool EditingName;
		std::string Name;
		int LastClickGame;
		DWORD LastClickTime;
		DWORD LastTick;
		int MapScroll;
		int MapRows;
		int SliderPending[sizeof(RuleSliders) / sizeof(RuleSliders[0])];

		XSurface * PreviewSurface;
		int PreviewScenario;
		int PreviewMode;
		std::vector<uint32_t> PreviewPixels;
		int PreviewWidth;
		int PreviewHeight;
};


LobbyScreenClass::LobbyScreenClass(void) :
	Chat(),
	EditingName(false),
	Name(),
	LastClickGame(-1),
	LastClickTime(0),
	LastTick(0),
	MapScroll(0),
	MapRows(10),
	PreviewSurface(nullptr),
	PreviewScenario(-1),
	PreviewMode(-1),
	PreviewPixels(),
	PreviewWidth(0),
	PreviewHeight(0)
{
	for (int & pending : SliderPending) pending = -1;
	Session.Options.IonStorms = -1;
	Session.Options.ShrinkingZone = true;
	Session.Options.FriendlyFire = true;
	Session.Options.SharedCredits = false;
	Use_Holotable();
}


bool LobbyScreenClass::Tick(DWORD now)
{
	Discord_Presence("In a network game lobby", nullptr);

	// The other machines change what is shown at any moment, so the lobby looks again a few
	// times a second.
	if (now - LastTick >= 250) {
		LastTick = now;
		return(true);
	}
	return(false);
}


void LobbyScreenClass::Refresh_Preview(void)
{
	XSurface * surface = MultiplayerMapPreview != NULL ? MultiplayerMapPreview->Get_Preview_Surface() : nullptr;
	if (surface == PreviewSurface && PreviewScenario == Session.Options.ScenarioIndex && PreviewMode == Session.Options.GameMode) {
		return;
	}
	PreviewSurface = surface;
	PreviewScenario = Session.Options.ScenarioIndex;
	PreviewMode = Session.Options.GameMode;
	PreviewPixels.clear();
	PreviewWidth = PreviewHeight = 0;
	if (surface == nullptr || surface->Bytes_Per_Pixel() != 2) {
		return;
	}

	PreviewWidth = surface->Get_Width();
	PreviewHeight = surface->Get_Height();
	PreviewPixels.assign((size_t)PreviewWidth * PreviewHeight, 0xFF000000u);
	bool is565 = Shell_Surface_Is_565();
	uint8_t const * base = (uint8_t const *)surface->Lock();
	if (base == nullptr) {
		PreviewPixels.clear();
		return;
	}
	int stride = surface->Stride();
	for (int y = 0; y < PreviewHeight; y++) {
		uint16_t const * row = (uint16_t const *)(base + y * stride);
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
			PreviewPixels[(size_t)y * PreviewWidth + x] = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
	surface->Unlock();
}


void LobbyScreenClass::Render(ShellCanvasClass & canvas)
{
	int dialog = ShotDialog != 0 ? ShotDialog : Net2_Shell_Dialog();
	if (dialog == IDD_MPLAYER_HOST) {
		Render_Room(canvas, true);
	} else if (dialog == IDD_MPLAYER_GUEST) {
		Render_Room(canvas, false);
	} else {
		Render_Browser(canvas);
	}
}


void LobbyScreenClass::Render_Chat(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "MSG", "CHAT", SHELL_GREEN);

	float inputh = 84.0f;
	float inputy = y + h - 24.0f - inputh;
	float logbottom = inputy - 24.0f;
	float lineh = 44.0f;

	// The newest lines that fit, wrapped, from the bottom up.
	std::vector<std::pair<unsigned, std::string>> lines;
	float room = logbottom - (top + 20.0f);
	int fit = std::max(1, (int)(room / lineh));
	for (auto it = Log.rbegin(); it != Log.rend() && (int)lines.size() < fit; ++it) {
		unsigned ink = it->Color == -1 ? SHELL_SOFT : Shell_Colorref_To_RGB((COLORREF)it->Color);
		std::vector<std::string> wrapped = Shell_Wrap(canvas, Shell_From_Ansi(it->Text.c_str()).c_str(), SHELL_FONT_BODY, 28.0f, w - 80.0f);
		for (auto line = wrapped.rbegin(); line != wrapped.rend() && (int)lines.size() < fit; ++line) {
			lines.push_back({ink, *line});
		}
	}
	float ly = logbottom - lineh;
	for (auto const & line : lines) {
		canvas.Text(x + 40.0f, ly, line.second.c_str(), SHELL_FONT_BODY, 28.0f, line.first);
		ly -= lineh;
	}
	if (Log.empty()) {
		canvas.Text(x + w / 2.0f, top + 60.0f, "NO MESSAGES YET", SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_CENTER, 0.14f);
	}

	bool active = !EditingName;
	Shell_Entry_Ground(canvas, x + 24.0f, inputy, w - 48.0f, inputh, active, Is_Hover(LH_CHAT, 0));
	if (Chat.empty()) {
		canvas.Text(x + 52.0f, inputy + 24.0f, "MESSAGE", SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
	}
	float const tw = Fit_Field(canvas, x + 52.0f, inputy + 22.0f, w - 140.0f, Chat.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_WHITE);
	if (active && (GetTickCount() / 500) % 2 == 0) {
		canvas.Fill(x + 56.0f + tw, inputy + 18.0f, 3.0f, inputh - 36.0f, Shell_Highlight(canvas));
	}
	Hit(x + 24.0f, inputy, w - 48.0f, inputh, LH_CHAT, 0);
	Tip(x + 24.0f, inputy, w - 48.0f, inputh, "Press Enter to send.");
}


void LobbyScreenClass::Render_Browser(ShellCanvasClass & canvas)
{
	int current = Net2_Shell_Current_Game();
	// A refused request leaves nothing pending.
	int join = std::max(Net2_Shell_Join_State(), (int)JOIN_NOTHING);

	char online[16];
	snprintf(online, sizeof(online), "%d", Session.Chat.Count());
	std::vector<ShellTileType> tiles = {
		{"ONLINE", online, SHELL_WHITE, SHELL_BLACK, SHELL_ICON_PERSON},
		{"STATUS", join == JOIN_WAIT_CONFIRM ? "JOINING" : "BROWSING", join == JOIN_WAIT_CONFIRM ? SHELL_AMBER : SHELL_GREEN, SHELL_BLACK},
	};
	Header(canvas, "LAN", "", tiles);

	float top = SHELL_BODY_Y;
	float height = SHELL_FOOT_Y - 40.0f - top;

	// Games.
	float gx = SHELL_MARGIN;
	float gw = 1080.0f;
	Panel(canvas, gx, top, gw, height);
	float y = Panel_Head(canvas, gx, top, gw, "GMS", "GAMES", SHELL_AMBER) + 12.0f;
	for (int index = 0; index < Session.Games.Count() && y + 96.0f < top + height; index++) {
		NodeNameType const * game = Session.Games[index];
		bool selected = index == current;
		bool hover = Is_Hover(LH_GAME, index);
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (selected) {
			mark = Shell_Focus(canvas, gx + 12.0f, y, gw - 24.0f, 90.0f);
		} else if (hover) {
			Shell_Quiet_Ground(canvas, gx + 12.0f, y, gw - 24.0f, 90.0f, false);
		}
		if (index + 1 < Session.Games.Count()) Shell_Row_Rule(canvas, gx + 40.0f, y + 93.0f, gw - 80.0f);
		unsigned ink = selected ? mark.Ink : SHELL_WHITE;
		unsigned sub = selected ? mark.InkSoft : SHELL_MUTED;
		if (index == 0) {
			canvas.Text(gx + 40.0f, y + 14.0f, "Lobby", SHELL_FONT_BODY_BOLD, 30.0f, ink);
			canvas.Text(gx + 40.0f, y + 54.0f, "EVERYONE ON THE NETWORK", SHELL_FONT_MONO, 20.0f, sub, SHELL_ALIGN_LEFT, 0.12f);
		} else {
			std::string name = Shell_From_Ansi(game->Name) + "'s game";
			std::string fitted = Fit(canvas, name.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, gw - 320.0f);
			canvas.Text(gx + 40.0f, y + 14.0f, fitted.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, ink);
			std::string detail = game->Game.IsOpen ? "OPEN" : "IN PROGRESS";
			if (game->Game.Addon) detail += "  " SHELL_DOT "  FIRESTORM";
			canvas.Text(gx + 40.0f, y + 54.0f, detail.c_str(), SHELL_FONT_MONO, 20.0f, game->Game.IsOpen ? (selected ? mark.Ink : SHELL_GREEN) : sub, SHELL_ALIGN_LEFT, 0.12f);
		}
		Hit(gx + 12.0f, y, gw - 24.0f, 90.0f, LH_GAME, index);
		y += 98.0f;
	}
	if (Session.Games.Count() <= 1) {
		canvas.Text(gx + gw / 2.0f, y + 60.0f, "NO GAMES HOSTED YET", SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_CENTER, 0.14f);
	}

	// Chat.
	Render_Chat(canvas, gx + gw + 24.0f, top, 1560.0f, height);

	// You, and who is around.
	float px = gx + gw + 24.0f + 1560.0f + 24.0f;
	float pw = SHELL_MARGIN + SHELL_CONTENT_W - px;
	Panel(canvas, px, top, pw, height);
	y = Panel_Head(canvas, px, top, pw, "YOU", "COMMANDER", SHELL_BLUE) + 24.0f;

	canvas.Text(px + 32.0f, y, "NAME", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	bool hover = Is_Hover(LH_NAME, 0);
	Shell_Entry_Ground(canvas, px + 32.0f, y + 30.0f, pw - 64.0f, 76.0f, EditingName, hover);
	std::string shown = EditingName ? Name : Shell_From_Ansi(Session.Handle);
	float tw = canvas.Text(px + 56.0f, y + 50.0f, shown.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, SHELL_WHITE);
	if (EditingName && (GetTickCount() / 500) % 2 == 0) {
		canvas.Fill(px + 60.0f + tw, y + 46.0f, 3.0f, 44.0f, Shell_Highlight(canvas));
	}
	Hit(px + 32.0f, y + 30.0f, pw - 64.0f, 76.0f, LH_NAME, 0);
	y += 136.0f;

	canvas.Text(px + 32.0f, y, "COLOR", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	// Two rows of eight: the game's colours, then the added ones.
	float sw = (pw - 64.0f - 7 * 12.0f) / 8.0f;
	for (int color = 0; color < PlayerColors::COUNT; color++) {
		float sx = px + 32.0f + (color % 8) * (sw + 12.0f);
		float sy = y + 30.0f + (color / 8) * (sw + 16.0f);
		canvas.Fill(sx, sy, sw, sw, Shell_Colorref_To_RGB(PlayerColorTable[color]));
		// The chosen colour, and the one under the pointer, has a bar beneath it.
		if (color == Session.ColorIdx || Is_Hover(LH_COLOR, color)) {
			canvas.Fill(sx, sy + sw + 4.0f, sw, 8.0f, color == Session.ColorIdx ? Shell_Highlight(canvas) : SHELL_MUTED);
		}
		Hit(sx, sy, sw, sw, LH_COLOR, color);
		Tip(sx, sy, sw, sw, Player_Color_Name(color));
	}
	y += 2.0f * sw + 16.0f + 70.0f;

	Shell_Row_Rule(canvas, px + 32.0f, y, pw - 64.0f);
	y += 24.0f;
	canvas.Text(px + 32.0f, y, current == 0 ? "IN THE LOBBY" : "IN THIS GAME", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	y += 44.0f;
	if (current == 0) {
		for (int index = 0; index < Session.Chat.Count() && y + 52.0f < top + height; index++) {
			char const * name = index == 0 ? Session.Handle : Session.Chat[index]->Name;
			Icon(canvas, SHELL_ICON_PERSON, px + 40.0f, y + 17.0f, 13.0f, index == 0 ? Shell_Highlight(canvas) : SHELL_MUTED);
			canvas.Text(px + 64.0f, y, Shell_From_Ansi(name).c_str(), SHELL_FONT_BODY, 28.0f, index == 0 ? SHELL_WHITE : SHELL_SOFT);
			y += 52.0f;
		}
	} else {
		for (int index = 0; index < Session.Players.Count() && y + 52.0f < top + height; index++) {
			NodeNameType const * player = Session.Players[index];
			int color = std::clamp((int)player->Player.Color, 0, PlayerColors::COUNT - 1);
			if (player->Player.House == LOBBY_OBSERVER_HOUSE) {
				Hud_Icon_Draw(canvas, HudIcon::Find("eye"), px + 43.0f, y + 21.0f, 1.1f, SHELL_WHITE);
			} else {
				canvas.Fill(px + 32.0f, y + 10.0f, 22.0f, 22.0f, Shell_Colorref_To_RGB(PlayerColorTable[color]));
			}
			canvas.Text(px + 72.0f, y, Shell_From_Ansi(player->Name).c_str(), SHELL_FONT_BODY, 28.0f, SHELL_WHITE);
			canvas.Text(px + pw - 32.0f, y + 6.0f, Shell_Upper(House_Name(player->Player.House)).c_str(), SHELL_FONT_MONO, 20.0f, House_Color(player->Player.House), SHELL_ALIGN_RIGHT, 0.12f);
			y += 52.0f;
		}
	}

	bool can_join = current > 0 && current < Session.Games.Count() && join == JOIN_NOTHING && Session.Games[current]->Game.IsOpen;
	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "MAIN MENU", LH_BACK, 0, false, join != JOIN_WAIT_CONFIRM);
	Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - SHELL_MAIN_W - 24.0f - SHELL_SECOND_W, SHELL_FOOT_Y, SHELL_SECOND_W, SHELL_FOOT_H, "HOST GAME", LH_HOST, 0, false, join == JOIN_NOTHING, SHELL_ICON_HOST);
	Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - 560.0f, SHELL_FOOT_Y, 560.0f, SHELL_FOOT_H, join == JOIN_WAIT_CONFIRM ? "JOINING" SHELL_ELLIPSIS : "JOIN", LH_JOIN, 0, true, can_join);
}


void LobbyScreenClass::Render_Preview(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	Refresh_Preview();

	float infoh = 100.0f;
	float ax = x + 24.0f;
	float ay = y + 24.0f;
	float aw = w - 48.0f;
	float ah = h - infoh - 48.0f;
	if (!PreviewPixels.empty()) {
		float scale = std::min(aw / PreviewWidth, ah / PreviewHeight);
		float dw = PreviewWidth * scale;
		float dh = PreviewHeight * scale;
		float dx = ax + (aw - dw) / 2.0f;
		float dy = ay + (ah - dh) / 2.0f;
		canvas.Draw_Pixels(PreviewPixels.data(), PreviewWidth, PreviewHeight, dx, dy, dw, dh);
		if (MultiplayerMapPreview != NULL) {
			for (int index = 0; index < MapPreviewClass::MAX_PREVIEW_WAYPOINTS; index++) {
				if (!MultiplayerMapPreview->Waypoints[index].Valid) continue;
				float wx = dx + MultiplayerMapPreview->Waypoints[index].NormX * dw;
				float wy = dy + MultiplayerMapPreview->Waypoints[index].NormY * dh;
				canvas.Fill(wx - 14.0f, wy - 14.0f, 28.0f, 28.0f, SHELL_BLACK, 200);
				char label[8];
				snprintf(label, sizeof(label), "%d", index + 1);
				canvas.Text(wx, wy - 12.0f, label, SHELL_FONT_MONO, 18.0f, SHELL_WHITE, SHELL_ALIGN_CENTER);
			}
		}
	} else {
		canvas.Text(ax + aw / 2.0f, ay + ah / 2.0f - 20.0f, "NO PREVIEW", SHELL_FONT_DISPLAY, 30.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
	}
	std::string const name = Shell_From_Ansi(Session.Options.ScenarioDescription);
	if (name.empty()) {
		canvas.Text(x + 32.0f, y + h - infoh + 34.0f, "WAITING FOR THE HOST'S MAP", SHELL_FONT_DISPLAY, 28.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.06f);
	} else {
		Marquee(canvas, x + 32.0f, y + h - infoh + 34.0f, w - 64.0f, name.c_str(), SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE, 0.06f);
	}
}


void LobbyScreenClass::Render_Maps(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "MAP", "MAPS", SHELL_AMBER) + 8.0f;
	float rowh = 60.0f;
	float listh = y + h - 12.0f - top;
	MapRows = std::max(1, (int)(listh / rowh));
	std::vector<int> const offered = Offered_Maps();
	int count = (int)offered.size();
	MapScroll = std::clamp(MapScroll, 0, std::max(0, count - MapRows));
	Hit(x, top, w, listh, LH_MAPSCROLL, -1);
	for (int row = 0; row < MapRows && MapScroll + row < count; row++) {
		int index = offered[MapScroll + row];
		float ry = top + row * rowh;
		bool selected = index == Session.Options.ScenarioIndex;
		bool hover = Is_Hover(LH_MAP, index);
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (selected) {
			mark = Shell_Focus(canvas, x + 12.0f, ry, w - 48.0f, rowh - 4.0f);
		} else if (hover) {
			Shell_Quiet_Ground(canvas, x + 12.0f, ry, w - 48.0f, rowh - 4.0f, false);
		}
		if (row + 1 < MapRows && MapScroll + row + 1 < count) Shell_Row_Rule(canvas, x + 24.0f, ry + rowh - 3.0f, w - 72.0f);
		Fit_Line(canvas, x + 32.0f, ry + 12.0f, w - 100.0f, Shell_From_Ansi(Session.Scenarios[index]->Description()).c_str(),
			SHELL_FONT_BODY, 26.0f, selected ? mark.Ink : SHELL_WHITE);
		Hit(x + 12.0f, ry, w - 48.0f, rowh - 4.0f, LH_MAP, index);
	}
	if (count > MapRows) {
		float trackh = MapRows * rowh;
		float thumb = std::max(48.0f, trackh * MapRows / count);
		float ty = top + (trackh - thumb) * (MapScroll / (float)(count - MapRows));
		canvas.Fill(x + w - 24.0f, top, 8.0f, trackh, SHELL_RULE);
		canvas.Fill(x + w - 24.0f, ty, 8.0f, thumb, Is_Hover(LH_MAPSCROLL, 0) ? Shell_Highlight(canvas) : SHELL_SOFT);
		Hit(x + w - 36.0f, top, 32.0f, trackh, LH_MAPSCROLL, 0, SHELL_HIT_DRAG);
	}
}


void LobbyScreenClass::Render_Players(ShellCanvasClass & canvas, float x, float y, float w, float h, bool host)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "PLY", "PLAYERS", SHELL_WHITE) + 8.0f;

	// Eight rows fit; more players are listed in two columns of shorter rows, the side as a
	// coloured mark and the full name, side and state in the row's hover text.
	int const count = Session.Players.Count();
	bool const two = count > 8;
	int const per = two ? (count + 1) / 2 : 8;
	float const rowh = two ? 72.0f * 8.0f / per : 72.0f;
	float const colw = two ? (w - 24.0f) / 2.0f : w;
	for (int index = 0; index < count; index++) {
		NodeNameType const * player = Session.Players[index];
		float const cx = x + (two ? (index / per) * (colw + 24.0f) : 0.0f);
		float const cy = top + (two ? index % per : index) * rowh;
		if (cy + rowh > y + h) break;
		bool is_host = strcmp(player->Name, Session.GameName) == 0;
		bool is_me = strcmp(player->Name, Session.Handle) == 0;
		int color = std::clamp((int)player->Player.Color, 0, PlayerColors::COUNT - 1);
		int const house = Shown_House(player->Player.House);
		char const * state = is_host ? "HOST" : (player->Player.Status != 0 ? "READY" : "NOT READY");
		unsigned stateink = is_host ? SHELL_BLUE : (player->Player.Status != 0 ? SHELL_GREEN : SHELL_MUTED);
		std::string name = Shell_From_Ansi(player->Name);
		if (is_me) name += "  (you)";
		if (!two) {
			if (house == LOBBY_OBSERVER_HOUSE) {
				Hud_Icon_Draw(canvas, HudIcon::Find("eye"), cx + 48.0f, cy + 34.0f, 1.4f, SHELL_WHITE);
			} else {
				canvas.Fill(cx + 32.0f, cy + 18.0f, 32.0f, 32.0f, Shell_Colorref_To_RGB(PlayerColorTable[color]));
			}
			canvas.Text(cx + 90.0f, cy + 14.0f, name.c_str(), SHELL_FONT_BODY_BOLD, 28.0f, SHELL_WHITE);
			canvas.Text(cx + w * 0.55f, cy + 20.0f, Shell_Upper(House_Name(house)).c_str(), SHELL_FONT_MONO, 22.0f, House_Color(house), SHELL_ALIGN_LEFT, 0.12f);
			float statex = cx + w - (host && !is_host ? 220.0f : 40.0f);
			canvas.Text(statex, cy + 20.0f, state, SHELL_FONT_MONO, 22.0f, stateink, SHELL_ALIGN_RIGHT, 0.12f);
			if (host && !is_host && !is_me) {
				Button(canvas, cx + w - 200.0f, cy + 10.0f, 160.0f, 52.0f, "KICK", LH_KICK, index, false);
			}
			if (index + 1 < count) Shell_Row_Rule(canvas, cx + 24.0f, cy + rowh - 2.0f, w - 48.0f);
			continue;
		}

		float const mid = cy + rowh / 2.0f;
		if (house == LOBBY_OBSERVER_HOUSE) {
			Hud_Icon_Draw(canvas, HudIcon::Find("eye"), cx + 43.0f, mid, 1.4f, SHELL_WHITE);
		} else {
			canvas.Fill(cx + 24.0f, mid - 13.0f, 26.0f, 26.0f, Shell_Colorref_To_RGB(PlayerColorTable[color]));
			canvas.Fill(cx + 56.0f, mid - 13.0f, 6.0f, 26.0f, House_Color(house));
		}
		float const kickw = host && !is_host && !is_me ? 110.0f : 0.0f;
		float const statew = 150.0f;
		std::string const shown = Fit(canvas, name.c_str(), SHELL_FONT_BODY_BOLD, 24.0f, colw - 90.0f - statew - kickw - 24.0f);
		canvas.Text(cx + 76.0f, mid - 15.0f, shown.c_str(), SHELL_FONT_BODY_BOLD, 24.0f, SHELL_WHITE);
		canvas.Text(cx + colw - 16.0f - kickw, mid - 11.0f, state, SHELL_FONT_MONO, 18.0f, stateink, SHELL_ALIGN_RIGHT, 0.12f);
		if (kickw > 0.0f) {
			Button(canvas, cx + colw - kickw, mid - 22.0f, kickw - 12.0f, 44.0f, "KICK", LH_KICK, index, false);
		}
		std::string const tip = Shell_From_Ansi(player->Name) + " " SHELL_DOT " " + House_Name(house) + " " SHELL_DOT " " + Player_Color_Name(color);
		Tip(cx + 16.0f, cy, colw - 32.0f - kickw, rowh, tip.c_str());
		if (index % per + 1 < per && index + 1 < count) Shell_Row_Rule(canvas, cx + 16.0f, cy + rowh - 2.0f, colw - 32.0f);
	}
}


void LobbyScreenClass::Render_Rules(ShellCanvasClass & canvas, float x, float y, float w, float h, bool host)
{
	Panel(canvas, x, y, w, h);
	int const forced = Forced_House();
	std::string const head = forced >= 0 ? "SIDE AND COLOR " SHELL_DOT " " + Shell_Upper(House_Name(forced)) + " ONLY" : std::string("SIDE AND COLOR");
	float top = Panel_Head(canvas, x, y, w, "YOU", head.c_str(), forced >= 0 ? SHELL_AMBER : SHELL_BLUE) + 20.0f;

	// A mode that fixes the side leaves only the choice to watch instead.
	int sides = Net2_Shell_Combo_Count(IDC_YOURSIDE);
	int side = Net2_Shell_Get_Combo(IDC_YOURSIDE);
	bool can_watch = false;
	for (int entry = 0; entry < sides; entry++) {
		if (Net2_Shell_Combo_Data(IDC_YOURSIDE, entry) == LOBBY_OBSERVER_HOUSE) can_watch = true;
	}
	int const shown_h = side >= 0 && side < sides ? Shown_House(Net2_Shell_Combo_Data(IDC_YOURSIDE, side)) : -1;
	char const * sidename = side >= 0 && side < sides ? House_Name(shown_h) : "?";
	int const logo = shown_h == HOUSE_GOOD ? SPIN_GDI : (shown_h == HOUSE_BAD ? SPIN_NOD : -1);
	Cycler(canvas, x + 32.0f, top, w - 64.0f, 64.0f, sidename, LH_SIDE, 0, (forced >= 0 ? can_watch : sides > 1) && !Net2_Shell_Game_Started(), shown_h == LOBBY_OBSERVER_HOUSE ? SHELL_PANEL2 : 0xFFFFFFFF, logo);
	if (shown_h == LOBBY_OBSERVER_HOUSE) {
		Hud_Icon_Draw(canvas, HudIcon::Find("eye"), x + 32.0f + SHELL_CYCLER_ARROW + 18.0f, top + 32.0f, 1.4f, SHELL_WHITE);
	}
	top += 80.0f;
	int color = std::clamp(Net2_Shell_Get_Combo(IDC_YOURCOLOR), 0, PlayerColors::COUNT - 1);
	Dropdown(canvas, x + 32.0f, top, w - 64.0f, 64.0f, Player_Color_Name(color), LH_MYCOLOR, 0, !Net2_Shell_Game_Started(), Shell_Colorref_To_RGB(PlayerColorTable[color]));
	top += 100.0f;

	top = Panel_Head(canvas, x, top, w, "RUL", host ? "RULES" : "HOST'S RULES", SHELL_AMBER) + 20.0f;

	// The host works the rule controls of the dialog underneath; a guest reads what the host
	// sent.
	for (int index = 0; index < (int)(sizeof(RuleSliders) / sizeof(RuleSliders[0])); index++) {
		RuleSliderType const & rule = RuleSliders[index];
		int low = 0;
		int high = 0;
		int pos = 0;
		char value[48];
		if (host) {
			if (!Net2_Shell_Get_Slider(rule.Control, low, high, pos)) continue;
			if (SliderPending[index] >= 0) pos = SliderPending[index];
		} else {
			low = 0; high = 1;
			switch (rule.Control) {
				case IDC_AIPLAYERS: pos = Session.Options.AIPlayers; break;
				case IDC_AILEVEL_SLIDER: pos = Session.Options.AIDifficulty; break;
				case IDC_CREDITS: pos = Session.Options.Credits; break;
				case IDC_UNITCOUNT: pos = Session.Options.UnitCount; break;
				case IDC_TECHLEVEL: pos = BuildLevel; break;
				case IDC_GAME_SPEED_SLIDER: pos = 6 - Session.Options.GameSpeed; break;
			}
		}
		if (rule.Control == IDC_AILEVEL_SLIDER) {
			char const * const levels[3] = {"EASY", "MEDIUM", "HARD"};
			snprintf(value, sizeof(value), "%s", levels[std::clamp(pos, 0, 2)]);
		} else if (rule.Control == IDC_GAME_SPEED_SLIDER) {
			snprintf(value, sizeof(value), "%s", Shell_Upper(Fetch_String(GameSpeedNames[std::clamp(pos, 0, 6)])).c_str());
		} else if (rule.Control == IDC_CREDITS && GameModes::Start_Credits_Cap(Session.Options.GameMode) > 0 && pos > GameModes::Start_Credits_Cap(Session.Options.GameMode)) {
			snprintf(value, sizeof(value), "%d CAP", GameModes::Start_Credits_Cap(Session.Options.GameMode));
		} else {
			snprintf(value, sizeof(value), "%d", pos);
		}
		canvas.Text(x + 32.0f, top + 4.0f, rule.Label, SHELL_FONT_BODY, 26.0f, SHELL_WHITE);
		if (host) {
			float fraction = high > low ? (pos - low) / (float)(high - low) : 0.0f;
			Slider(canvas, x + 260.0f, top + 22.0f, w - 260.0f - 200.0f, fraction, LH_SLIDER, index, Net2_Shell_Enabled(rule.Control) && !Net2_Shell_Game_Started());
		}
		canvas.Text(x + w - 32.0f, top + 6.0f, value, SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		Tip(x + 32.0f, top, w - 64.0f, 64.0f, rule.Tip);
		Shell_Row_Rule(canvas, x + 32.0f, top + 53.0f, w - 64.0f);
		top += 64.0f;
	}

	top += 8.0f;
	{
		// The computers' style and the time limit share a row, as the mode and the ruleset do.
		int style = std::clamp(Session.Options.AIStyle, 0, (int)AIP_RANDOM);
		bool const timed = GameModes::Takes_Time_Limit(Session.Options.GameMode);
		std::string aitext = std::string("AI: ") + AIPersonality::Name(style);
		std::string timetext = std::string("Time limit: ") + (timed ? TimeLimit::Label(GameModes::Time_Limit(Session.Options.GameMode, Session.Options.TimeLimit)) : std::string("Mode's own"));
		float half = (w - 64.0f - 16.0f) / 2.0f;
		Tip(x + 32.0f, top, half, 64.0f, AIPersonality::Summary(style));
		Tip(x + 32.0f + half + 16.0f, top, half, 64.0f, ShellRuleTips::Time_Limit(timed));
		if (host) {
			Cycler(canvas, x + 32.0f, top, half, 64.0f, aitext.c_str(), LH_AISTYLE, 0, !Net2_Shell_Game_Started());
			Cycler(canvas, x + 32.0f + half + 16.0f, top, half, 64.0f, timetext.c_str(), LH_TIMELIMIT, 0, timed && !Net2_Shell_Game_Started());
		} else {
			canvas.Text(x + 32.0f, top + 20.0f, Shell_Upper(aitext.c_str()).c_str(), SHELL_FONT_MONO, 22.0f, SHELL_WHITE);
			canvas.Text(x + w - 32.0f, top + 20.0f, Shell_Upper(timetext.c_str()).c_str(), SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		}
		top += 70.0f;
	}
	if (GameModes::At(Session.Options.GameMode).Horde) {
		// Horde Defence's own rows: its difficulty, how many levels, and co-op or Versus (this lobby has no teams, so Versus is everyone for themselves).
		char const * const labels[3] = {"Horde: ", "Levels: ", "Teams: "};
		float third = (w - 64.0f - 32.0f) / 3.0f;
		for (int field = Horde::SETUP_DIFFICULTY; field <= Horde::SETUP_TEAMS; field++) {
			std::string text = std::string(labels[field]) + Horde::Setup_Text(Session.Options.GameMode, Session.Options.HordeSetup, field);
			float fx = x + 32.0f + field * (third + 16.0f);
			Tip(fx, top, third, 64.0f, ShellRuleTips::HORDE[field]);
			if (host) {
				Cycler(canvas, fx, top, third, 64.0f, text.c_str(), LH_HORDE, field, !Net2_Shell_Game_Started());
			} else {
				canvas.Text(fx, top + 20.0f, Shell_Upper(text.c_str()).c_str(), SHELL_FONT_MONO, 22.0f, SHELL_WHITE);
			}
		}
		top += 70.0f;
	}
	{
		GameModeType const & mode = GameModes::At(Session.Options.GameMode);
		Tip(x + 32.0f, top, w - 64.0f, 64.0f, ShellRuleTips::Mode(mode));
		std::string modetext = std::string("Mode: ") + mode.Name;
		if (host) {
			Cycler(canvas, x + 32.0f, top, w - 64.0f, 64.0f, modetext.c_str(), LH_MODE, 0, !Net2_Shell_Game_Started());
		} else {
			canvas.Text(x + 32.0f, top + 20.0f, Shell_Upper(modetext.c_str()).c_str(), SHELL_FONT_MONO, 22.0f, SHELL_WHITE);
		}
		top += 76.0f;
	}
	if (ZoneMode::Offered(Session.Options.GameMode)) {
		Tip(x + 32.0f, top, w - 64.0f, 56.0f, ShellRuleTips::ZONE);
		if (host) {
			Checkbox(canvas, x + 32.0f, top, w - 64.0f, "Shrinking zone", Session.Options.ShrinkingZone, LH_ZONE, 0, !Net2_Shell_Game_Started());
		} else {
			canvas.Text(x + 32.0f, top + 4.0f, "Shrinking zone", SHELL_FONT_BODY, 26.0f, SHELL_SOFT);
			canvas.Text(x + w - 32.0f, top + 6.0f, Session.Options.ShrinkingZone ? "ON" : "OFF", SHELL_FONT_MONO, 22.0f, Session.Options.ShrinkingZone ? Shell_Highlight(canvas) : SHELL_MUTED, SHELL_ALIGN_RIGHT);
		}
		top += 58.0f;
	}

	// Every rule keeps a place on the panel: the rows move closer together when they would not fit at the usual pitch.
	int rows = 0;
	for (RuleCheckType const & rule : RuleChecks) {
		if (!host || Net2_Shell_Has(rule.Control)) rows++;
	}
	float pitch = 58.0f;
	float const room = y + h - 12.0f - top;
	if (rows > 1 && rows * pitch > room) pitch = std::clamp((room - 44.0f) / (rows - 1), 46.0f, 58.0f);
	for (int index = 0; index < (int)(sizeof(RuleChecks) / sizeof(RuleChecks[0])); index++) {
		RuleCheckType const & rule = RuleChecks[index];
		bool on = false;
		bool fixed_value = false;
		bool fixed = GameModes::Is_Forced(Session.Options.GameMode, rule.Rule, fixed_value);
		if (host) {
			if (!Net2_Shell_Has(rule.Control)) continue;
			on = fixed ? fixed_value : Net2_Shell_Get_Check(rule.Control);
		} else {
			switch (rule.Control) {
				case IDC_BASES: on = Session.Options.Bases; break;
				case IDC_CRATES: on = Session.Options.Goodies; break;
				case IDC_SHORT_GAME: on = Session.Options.ShortGame; break;
				case IDC_FOG_OF_WAR: on = Session.Options.FogOfWar; break;
				case IDC_SHROUD: on = Session.Options.Shroud; break;
				case IDC_BRIDGE_DESTROY: on = Session.Options.BridgeDestruction; break;
				case IDC_REDEPLOY_MCV: on = Session.Options.MCVRedeploy; break;
				case IDC_MULTI_ENGINEER: on = Session.Options.CrapEngineers; break;
				case IDC_ALLIES: on = Session.Options.AlliesAllowed; break;
				case IDC_HARVTRUCE: on = Session.Options.HarvTruce; break;
				case IDC_WEATHER: on = Session.Options.Weather; break;
				case IDC_SUPPORT_POWERS: on = Session.Options.SupportPowers; break;
				case IDC_MULTIPLE_QUEUES: on = Session.Options.MultipleQueues; break;
				case IDC_FRIENDLY_FIRE: on = Session.Options.FriendlyFire; break;
				case IDC_SHARED_CREDITS: on = Session.Options.SharedCredits; break;
			}
		}
		if (top + 44.0f > y + h) break;
		// Ion storms shares Active weather's row, so the list keeps its length.
		bool const paired = rule.Control == IDC_WEATHER;
		float const cw = paired ? (w - 64.0f - 16.0f) / 2.0f : w - 64.0f;
		Tip(x + 32.0f, top, cw, pitch, ShellRuleTips::Rule(rule.Rule, fixed).c_str());
		if (host) {
			Checkbox(canvas, x + 32.0f, top, cw, rule.Label, on, LH_CHECK, index, !fixed);
		} else {
			canvas.Text(x + 32.0f, top + 4.0f, rule.Label, SHELL_FONT_BODY, 26.0f, SHELL_SOFT);
			canvas.Text(x + 32.0f + cw, top + 6.0f, on ? "ON" : "OFF", SHELL_FONT_MONO, 22.0f, on ? Shell_Highlight(canvas) : SHELL_MUTED, SHELL_ALIGN_RIGHT);
		}
		if (paired) {
			bool enabled = false;
			bool const ion = Lobby_Ion_Storms(on, enabled);
			float const ix = x + 32.0f + cw + 16.0f;
			Tip(ix, top, cw, pitch, ShellRuleTips::ION);
			if (host) {
				Checkbox(canvas, ix, top, cw, "Ion storms", ion, LH_IONSTORMS, 0, enabled && !Net2_Shell_Game_Started());
			} else {
				canvas.Text(ix, top + 4.0f, "Ion storms", SHELL_FONT_BODY, 26.0f, SHELL_SOFT);
				canvas.Text(x + w - 32.0f, top + 6.0f, ion ? "ON" : "OFF", SHELL_FONT_MONO, 22.0f, ion ? Shell_Highlight(canvas) : SHELL_MUTED, SHELL_ALIGN_RIGHT);
			}
		}
		top += pitch;
	}
}


void LobbyScreenClass::Render_Room(ShellCanvasClass & canvas, bool host)
{
	int ready = 0;
	for (int index = 0; index < Session.Players.Count(); index++) {
		if (Session.Players[index]->Player.Status != 0) ready++;
	}
	char players[16];
	snprintf(players, sizeof(players), "%d / %d", ready, Session.Players.Count());
	std::vector<ShellTileType> tiles = {
		{"READY", players, SHELL_WHITE, SHELL_BLACK, SHELL_ICON_READY},
	};
	std::string const code = Shell_Upper(Shell_From_Ansi(Session.GameName).c_str()) + "'S GAME";
	Header(canvas, host ? "HOSTING" : "JOINED", code.c_str(), tiles);

	float top = SHELL_BODY_Y;
	float height = SHELL_FOOT_Y - 40.0f - top;
	float lx = SHELL_MARGIN;
	float lw = 1080.0f;
	float mx = lx + lw + 24.0f;
	float mw = 1560.0f;
	float rx = mx + mw + 24.0f;
	float rw = SHELL_MARGIN + SHELL_CONTENT_W - rx;

	float previewh = host ? 760.0f : height;
	Render_Preview(canvas, lx, top, lw, previewh);
	if (host) {
		Render_Maps(canvas, lx, top + previewh + 24.0f, lw, height - previewh - 24.0f);
	}

	float playersh = 70.0f + 8.0f + 72.0f * 8.0f + 12.0f;
	Render_Players(canvas, mx, top, mw, playersh, host);
	Render_Chat(canvas, mx, top + playersh + 24.0f, mw, height - playersh - 24.0f);

	Render_Rules(canvas, rx, top, rw, height, host);

	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "LEAVE", LH_BACK, 0, false, !Net2_Shell_Game_Started());
	if (host) {
		Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - 560.0f, SHELL_FOOT_Y, 560.0f, SHELL_FOOT_H, Net2_Shell_Game_Started() ? "STARTING" SHELL_ELLIPSIS : "START GAME", LH_START, 0, true, Net2_Shell_Enabled(IDC_GO));
	} else {
		bool can_ready = Net2_Shell_Enabled(IDC_ACCEPT);
		Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - 560.0f, SHELL_FOOT_Y, 560.0f, SHELL_FOOT_H, can_ready ? "READY" : "WAITING FOR HOST", LH_READY, 0, true, can_ready);
	}
}


void LobbyScreenClass::Drag(int id, int arg, float fraction)
{
	if (id == LH_MAPSCROLL && arg == 0) {
		MapScroll = (int)(fraction * std::max(0, (int)Offered_Maps().size() - MapRows) + 0.5f);
		return;
	}
	if (id == LH_SLIDER) {
		int low = 0;
		int high = 0;
		int pos = 0;
		if (Net2_Shell_Get_Slider(RuleSliders[arg].Control, low, high, pos)) {
			SliderPending[arg] = low + (int)(fraction * (high - low) + 0.5f);
		}
	}
}


void LobbyScreenClass::Release(int id, int arg)
{
	// The value goes to the dialog once the thumb is let go, so a drag sends one update.
	if (id == LH_SLIDER && SliderPending[arg] >= 0) {
		Net2_Shell_Set_Slider(RuleSliders[arg].Control, SliderPending[arg]);
		SliderPending[arg] = -1;
	}
}


void LobbyScreenClass::Wheel(int id, int arg, int steps)
{
	if (id == LH_MAP || id == LH_MAPSCROLL) {
		MapScroll = std::clamp(MapScroll - steps * 3, 0, std::max(0, (int)Offered_Maps().size() - MapRows));
	} else if (id == LH_SLIDER) {
		int low = 0;
		int high = 0;
		int pos = 0;
		if (Net2_Shell_Get_Slider(RuleSliders[arg].Control, low, high, pos)) {
			Net2_Shell_Set_Slider(RuleSliders[arg].Control, std::clamp(pos + steps, low, high));
		}
	} else if (id == LH_SIDE) {
		Click(id, arg, -steps);
	} else if (id == LH_MYCOLOR) {
		Cycle_Color(-steps);
	}
}


void LobbyScreenClass::Cycle_Color(int direction)
{
	if (Net2_Shell_Game_Started()) {
		return;
	}
	int at = std::max(0, Net2_Shell_Get_Combo(IDC_YOURCOLOR));
	Net2_Shell_Set_Combo(IDC_YOURCOLOR, (at + direction + PlayerColors::COUNT) % PlayerColors::COUNT);
}


void LobbyScreenClass::Select_Dropdown(int id, int, int value)
{
	if (id == LH_MYCOLOR && !Net2_Shell_Game_Started() && PlayerColors::Is_Valid(value)) {
		Net2_Shell_Set_Combo(IDC_YOURCOLOR, value);
	}
}


int LobbyScreenClass::Click(int id, int arg, int direction)
{
	if (EditingName && id != LH_NAME) {
		EditingName = false;
	}

	switch (id) {
		case LH_GAME: {
			DWORD now = GetTickCount();
			bool twice = arg == LastClickGame && now - LastClickTime < 400;
			LastClickGame = arg;
			LastClickTime = now;
			Net2_Shell_Select_Game(arg, twice);
			break;
		}

		case LH_BACK:
			Net2_Shell_Respond(IDCANCEL);
			break;

		case LH_HOST:
			Net2_Shell_Respond(IDC_GAMELIST_NEW);
			break;

		case LH_JOIN:
			Net2_Shell_Respond(IDC_GAMELIST_JOIN);
			break;

		case LH_NAME:
			if (!EditingName) {
				EditingName = true;
				Name = Session.Handle;
			} else {
				EditingName = false;
				Net2_Shell_Set_Name(Name.c_str());
			}
			break;

		case LH_COLOR:
			Net2_Shell_Set_Lobby_Color(arg);
			break;

		case LH_START:
			Net2_Shell_Start();
			break;

		case LH_READY:
			Net2_Shell_Command(IDC_ACCEPT);
			break;

		case LH_SIDE: {
			int count = Net2_Shell_Combo_Count(IDC_YOURSIDE);
			if (count <= 0) break;
			int at = std::max(0, Net2_Shell_Get_Combo(IDC_YOURSIDE));
			if (Forced_House() < 0) {
				Net2_Shell_Set_Combo(IDC_YOURSIDE, (at + direction + count) % count);
				break;
			}

			// The side is fixed: switch between watching and the side picked before, which the
			// match replaces with the fixed one.
			int watch = -1;
			for (int entry = 0; entry < count; entry++) {
				if (Net2_Shell_Combo_Data(IDC_YOURSIDE, entry) == LOBBY_OBSERVER_HOUSE) watch = entry;
			}
			if (watch < 0) break;
			if (at != watch) {
				PlayedSideEntry = at;
				Net2_Shell_Set_Combo(IDC_YOURSIDE, watch);
			} else {
				int back = PlayedSideEntry >= 0 && PlayedSideEntry < count && PlayedSideEntry != watch ? PlayedSideEntry : (watch == 0 ? 1 : 0);
				if (back < count) Net2_Shell_Set_Combo(IDC_YOURSIDE, back);
			}
			break;
		}

		case LH_MYCOLOR: {
			if (direction > 0) {
				if (!Net2_Shell_Game_Started()) {
					int const current = std::clamp(Net2_Shell_Get_Combo(IDC_YOURCOLOR), 0, PlayerColors::COUNT - 1);
					unsigned mask = 0;
					for (int index = 0; index < Session.Players.Count(); ++index) {
						NodeNameType const * other = Session.Players[index];
						if (other != nullptr && strcmp(other->Name, Session.Handle) != 0 && PlayerColors::Is_Valid((int)other->Player.Color)) {
							mask |= (1u << (int)other->Player.Color);
						}
					}
					Open_Dropdown(LH_MYCOLOR, 0, current,
						Shell_Color_Dropdown_Options(false, -1, 0, mask, current));
				}
			} else {
				Cycle_Color(direction);
			}
			break;
		}

		case LH_MAP:
			Net2_Shell_Set_Scenario(arg);
			break;

		case LH_AISTYLE:
			Session.Options.AIStyle = (std::clamp(Session.Options.AIStyle, 0, (int)AIP_RANDOM) + (direction < 0 ? -1 : 1) + AIP_RANDOM + 1) % (AIP_RANDOM + 1);
			break;
		case LH_MODE: {
			int count = GameModes::Count();
			int mode = std::clamp(Session.Options.GameMode, 0, count - 1);
			for (int tries = 0; tries < count; tries++) {
				mode = (mode + (direction < 0 ? -1 : 1) + count) % count;
				if (Lobby_Offers_Mode(mode)) break;
			}
			Session.Options.GameMode = Lobby_Offers_Mode(mode) ? mode : 0;
			Session.Options.TimeLimit = -1;
			Session.Options.HordeSetup = -1;

			// A mode with a short list of maps (Horde Defence) moves off a map it does not offer.
			int const current = Session.Options.ScenarioIndex;
			if (current < 0 || current >= Session.Scenarios.Count() || !GameModes::Offers_Map(Session.Options.GameMode, Session.Scenarios[current])) {
				std::vector<int> const offered = Offered_Maps();
				if (!offered.empty()) Net2_Shell_Set_Scenario(offered[0]);
			} else {
				Net2_Shell_Set_Scenario(current);
			}

			// The dialog underneath holds the rules, so the ones the mode fixes are set there.
			for (RuleCheckType const & rule : RuleChecks) {
				bool value = false;
				if (GameModes::Is_Forced(Session.Options.GameMode, rule.Rule, value) && Net2_Shell_Has(rule.Control)
					&& Net2_Shell_Get_Check(rule.Control) != value) {
					Net2_Shell_Set_Check(rule.Control, value);
				}
			}
			break;
		}

		case LH_RULESET: {
			int ruleset = std::clamp(Session.Options.Ruleset, 0, RULESET_COUNT - 1);
			for (int tries = 0; tries < RULESET_COUNT; tries++) {
				ruleset = (ruleset + (direction < 0 ? -1 : 1) + RULESET_COUNT) % RULESET_COUNT;
				if (Rulesets::Available(ruleset)) break;
			}
			Session.Options.Ruleset = ruleset;
			break;
		}

		case LH_HORDE:
			if (!GameModes::At(Session.Options.GameMode).Horde) break;
			Session.Options.HordeSetup = Horde::Next_Setup(Session.Options.GameMode, Session.Options.HordeSetup, arg, direction);
			break;

		case LH_TIMELIMIT:
			if (!GameModes::Takes_Time_Limit(Session.Options.GameMode)) break;
			Session.Options.TimeLimit = TimeLimit::Next(GameModes::Time_Limit(Session.Options.GameMode, Session.Options.TimeLimit), direction < 0 ? -1 : 1);
			break;

		case LH_CHECK: {
			bool value = false;
			if (GameModes::Is_Forced(Session.Options.GameMode, RuleChecks[arg].Rule, value)) break;
			Net2_Shell_Set_Check(RuleChecks[arg].Control, !Net2_Shell_Get_Check(RuleChecks[arg].Control));
			break;
		}

		case LH_ZONE:
			if (ZoneMode::Offered(Session.Options.GameMode)) Session.Options.ShrinkingZone = !Session.Options.ShrinkingZone;
			break;

		case LH_IONSTORMS: {
			bool value = false;
			bool const forced = GameModes::Is_Forced(Session.Options.GameMode, MODERULE_WEATHER, value);
			bool enabled = false;
			bool const on = Lobby_Ion_Storms(forced ? value : Net2_Shell_Get_Check(IDC_WEATHER), enabled);
			if (enabled) Session.Options.IonStorms = on ? 0 : 1;
			break;
		}

		case LH_KICK:
			Net2_Shell_Kick(arg);
			break;
	}
	return(-1);
}


int LobbyScreenClass::Key(int code, int key)
{
	std::string & text = EditingName ? Name : Chat;

	switch (code) {
		case VK_ESCAPE:
			if (EditingName) {
				EditingName = false;
			} else if (!Net2_Shell_Game_Started()) {
				Net2_Shell_Respond(IDCANCEL);
			}
			return(-1);

		case VK_RETURN:
			if (EditingName) {
				EditingName = false;
				Net2_Shell_Set_Name(Name.c_str());
			} else if (!Chat.empty()) {
				Net2_Shell_Send_Chat(Chat.c_str());
				Chat.clear();
			}
			return(-1);

		case VK_BACK:
			if (!text.empty()) text.pop_back();
			return(-1);
	}

	char ch = Keyboard->To_ASCII((KeyNumType)key);
	size_t limit = EditingName ? 16 : 120;
	if ((unsigned char)ch >= 32 && ch != 127 && text.size() < limit) {
		text.push_back(ch);
	}
	return(-1);
}


LobbyScreenClass * Screen = nullptr;

}


void Shell_Lobby_Log(int color, char const * text)
{
	if (text == nullptr) {
		return;
	}
	Log.push_back({color, text});
	while (Log.size() > LOG_LIMIT) {
		Log.pop_front();
	}
}


// Test only (-SHELLSHOT=): the network lobby with no network: the game list with the sixteen
// colour swatches, and the room of a Sole Survivor game hosted and joined, with eight and with
// sixteen players, at 3840x2160 and 1920x1080. The dialogs underneath are not open, so the
// side, colour and rule controls read as empty.
void LobbyScreenClass::Shoot(char const * folder)
{
	int const mode = GameModes::Find("SoleSurvivor");
	Session.Options.GameMode = std::max(0, mode);
	strcpy(Session.Options.ScenarioDescription, "Ice Cliffs");
	strcpy(Session.GameName, "Commander1");
	std::vector<int> sides;
	for (int index = 0; index < HouseTypes.Count(); index++) {
		if (HouseTypes[index]->IsMultiplay) sides.push_back(index);
	}
	struct {
		char const * Name;
		int Dialog;
		int Players;
		char const * Handle;
	} const shots[] = {
		{"browser", -1, 16, "Commander1"},
		{"host_8", IDD_MPLAYER_HOST, 8, "Commander1"},
		{"host_16", IDD_MPLAYER_HOST, 16, "Commander1"},
		{"guest_16", IDD_MPLAYER_GUEST, 16, "Commander9"},
	};
	for (auto const & shot : shots) {
		while (Session.Players.Count() > 0) {
			delete Session.Players[0];
			Session.Players.Delete_Index(0);
		}
		for (int seat = 0; seat < shot.Players; seat++) {
			NodeNameType * node = new NodeNameType;
			snprintf(node->Name, sizeof(node->Name), "Commander%d", seat + 1);
			node->Player.House = sides.empty() ? 0 : sides[(size_t)seat % sides.size()];
			node->Player.Color = seat;
			node->Player.Status = (seat % 3 == 1) ? 0 : 1;
			Session.Players.Add(node);
		}
		strcpy(Session.Handle, shot.Handle);
		Session.ColorIdx = 11;
		ShotDialog = shot.Dialog;
		int const sizes[2][2] = {{3840, 2160}, {1920, 1080}};
		for (auto const & size : sizes) {
			char path[MAX_PATH];
			snprintf(path, sizeof(path), "%s/lobby_%s_%dx%d.bmp", folder, shot.Name, size[0], size[1]);
			Snapshot(path, size[0], size[1]);
		}
	}
	ShotDialog = 0;
}


void Shell_Lobby_Shoot(char const * folder)
{
	LobbyScreenClass screen;
	screen.Shoot(folder);
}


bool Shell_Lobby_Active(void)
{
	return(Screen != nullptr);
}


/// <summary>
/// Puts the v2 lobby up, if the shell is in use and can draw at the play resolution.
/// </summary>
void Shell_Lobby_Begin(void)
{
	if (Screen != nullptr || !Shell_Menu_Wanted()) {
		return;
	}
	Enter_Play_Display_Mode();
	if (!Shell_Menu_Available()) {
		Enter_Menu_Display_Mode();
		return;
	}
	Log.clear();
	Screen = new LobbyScreenClass;
	Screen->Begin();
}


/// <summary>
/// Gives the lobby its turn in the lobby loop: the dialogs are kept out of sight, and the
/// lobby takes the input and draws.
/// </summary>
void Shell_Lobby_Frame(void)
{
	if (Screen == nullptr) {
		return;
	}
	Net2_Shell_Hide_Dialogs();
	Screen->Step();
}


/// <summary>
/// Takes the lobby down. The display stays at the play resolution if a game is starting.
/// </summary>
void Shell_Lobby_End(bool starting)
{
	if (Screen == nullptr) {
		return;
	}
	Screen->End();
	delete Screen;
	Screen = nullptr;
	if (!starting) {
		Enter_Menu_Display_Mode();
	}
}
