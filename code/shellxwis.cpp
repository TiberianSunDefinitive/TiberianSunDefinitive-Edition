/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "shellxwis.h"

#include "_keyboar.h"
#include "_rules.h"
#include "addon.h"
#include "ccfile.h"
#include "ccini.h"
#include "dbgprint.h"
#include "globals.h"
#include "houstype.h"
#include "keyboard.h"
#include "modemaps.h"
#include "profile.h"
#include "session.h"
#include "shellscreen.h"
#include "xwisclient.h"
#include "xwissecret.h"
#include "xwisspawn.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <deque>
#include <functional>
#include <cstring>
#include <string>
#include <vector>

#pragma comment(lib, "shell32.lib")


namespace {

using namespace Xwis;

char const * const SETTINGS_SECTION = "XWIS";
char const * const LOGIN_SERVICE_NAME = "XWIS";
int const ROOM_MAX_PLAYERS = 8;
DWORD const LIST_REFRESH_MS = 15000;


std::string Game_Directory(void)
{
	char path[MAX_PATH] = "";
	GetModuleFileNameA(NULL, path, sizeof(path));
	char * slash = strrchr(path, '\\');
	if (slash != nullptr) slash[1] = '\0';
	return(path);
}


enum PageType {
	PAGE_SIGNIN,
	PAGE_CREATE,
	PAGE_LOBBY,
};

enum FieldType {
	FIELD_NICK,
	FIELD_PASSWORD,
	FIELD_CHAT,
	FIELD_GAME_NAME,
	FIELD_GAME_PASSWORD,
	FIELD_JOIN_KEY,
};

enum OverlayType {
	OVERLAY_NONE,
	OVERLAY_HOST,
	OVERLAY_KEY,
};

enum HitType {
	XH_BACK,
	XH_NICK_FIELD,
	XH_PASSWORD_FIELD,
	XH_SAVED,
	XH_REMEMBER,
	XH_SIGN_IN,
	XH_CANCEL,
	XH_CREATE,
	XH_FORGET,
	XH_OPEN_PAGE,
	XH_CREATE_BACK,
	XH_LOBBY,
	XH_GAME,
	XH_CHAT_FIELD,
	XH_HOST,
	XH_JOIN,
	XH_LEAVE,
	XH_START,
	XH_REFRESH,
	XH_SIGN_OUT,
	XH_MAP,
	XH_BLOCK,
	XH_HOST_NAME,
	XH_HOST_PASSWORD,
	XH_HOST_PLAYERS,
	XH_HOST_GO,
	XH_HOST_CANCEL,
	XH_KEY_FIELD,
	XH_KEY_GO,
	XH_KEY_CANCEL,
};


void Load_Into(XwisSettingsType & settings)
{
	char text[512] = "";
	ConfigINI.Get_String(SETTINGS_SECTION, "ServerListHost", "", text, sizeof(text));
	settings.ServerListHost = text;
	settings.ServerListPort = std::clamp((int)ConfigINI.Get_Int(SETTINGS_SECTION, "ServerListPort", 0), 0, 65535);
	ConfigINI.Get_String(SETTINGS_SECTION, "ChatHost", "", text, sizeof(text));
	settings.ChatHost = text;
	settings.ChatPort = std::clamp((int)ConfigINI.Get_Int(SETTINGS_SECTION, "ChatPort", 0), 0, 65535);
	ConfigINI.Get_String(SETTINGS_SECTION, "RegisterUrl", "", text, sizeof(text));
	settings.RegisterUrl = text;
	settings.Remember = ConfigINI.Get_Int(SETTINGS_SECTION, "RememberSignIn", 0) != 0;
	settings.AllowUnfinished = ConfigINI.Get_Int(SETTINGS_SECTION, "AllowUnfinishedSteps", 0) != 0;
}


bool Read_Scenario(char const * file_name, std::string & data)
{
	CCFileClass file(file_name);
	if (!file.Is_Available() || !file.Open()) return(false);
	int size = file.Size();
	data.assign(std::max(size, 0), '\0');
	int got = size > 0 ? file.Read(&data[0], size) : 0;
	file.Close();
	data.resize(std::max(got, 0));
	return(!data.empty());
}


int Find_Scenario(std::string const & file_name)
{
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		if (_stricmp(Session.Scenarios[index]->Get_Filename(), file_name.c_str()) == 0) return(index);
	}
	return(-1);
}


class XwisScreenClass : public ShellScreenClass
{
	public:
		XwisScreenClass(void);
		~XwisScreenClass(void);
		// Test only (HoloShot, HoloShotSet=p2a): the sign-in page with a made-up name (no saved sign-in shown), then
		// the account page. Nothing connects.
		void Holo_Shoot(char const * folder, char const * scheme);

	protected:
		void Render(ShellCanvasClass & canvas) override;
		int Click(int id, int arg, int direction) override;
		int Key(int code, int key) override;
		bool Tick(DWORD now) override;
		int Poll(void) override {return(Launched ? 2 : -1);}
		bool Text_Active(void) const override {return(true);}
		void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_RELAYS, Holo_Page_Theme(), 0.48f);
			holo.Add_Page();
			PageMarquees.Pass();
		}

	private:
		void Render_Sign_In(ShellCanvasClass & canvas);
		void Render_Create(ShellCanvasClass & canvas);
		void Render_Lobby(ShellCanvasClass & canvas);
		void Render_Overlay(ShellCanvasClass & canvas);
		void Field_Box(ShellCanvasClass & canvas, float x, float y, float w, char const * label, std::string const & text, bool secret, FieldType which, int id);
		void Header_Tiles(ShellCanvasClass & canvas, char const * code, char const * title);
		std::string & Field_Text(void);
		void Begin_Sign_In(void);
		void Cancel_Sign_In(void);
		void Reload_Saved(void);
		void Pick_Lobby(LobbyModelType const & lobby);
		void Launch(GameStartType const & start, bool owner);
		void Start_Game(void);
		std::string Server_Line(void) const;

		PageType Page = PAGE_SIGNIN;
		FieldType Field = FIELD_NICK;
		OverlayType Overlay = OVERLAY_NONE;
		ClientType Client;
		SavedLoginsType Saved;
		std::vector<std::string> SavedNicks;
		int SavedAt = -1;
		std::string Nick;
		std::string Password;
		std::string Chat;
		std::string HostName;
		std::string HostPassword;
		std::string JoinKey;
		std::string JoinChannel;
		int HostPlayers = 4;
		int MapIndex = 0;
		std::string Message;
		unsigned MessageColor = SHELL_MUTED;
		bool Busy = false;
		bool Launched = false;
		bool AutoJoined = false;
		std::string RoomMap;
		std::string SelectedGame;
		DWORD LastList = 0;
		DWORD LastTick = 0;
		ErrorType LastError = XE_NONE;
};


XwisScreenClass::XwisScreenClass(void) :
	Saved(Dpapi_Protector(), Registry_Store())
{
	Xwis_Load_Settings();
	Reload_Saved();
	if (!SavedNicks.empty()) {
		SavedAt = 0;
		Nick = SavedNicks[0];
	}
	Field = Nick.empty() ? FIELD_NICK : FIELD_PASSWORD;
	if (Session.Scenarios.Count() == 0) Session.Read_Scenario_Descriptions();
	// Opened from the holotable menu, it is drawn on the holotable (queue/w2/holopages-2520.md, part 2).
	Use_Holotable();
}


XwisScreenClass::~XwisScreenClass(void)
{
	Wipe(Password);
	Wipe(HostPassword);
	Wipe(JoinKey);
	Client.Stop();
}


void XwisScreenClass::Reload_Saved(void)
{
	SavedNicks = Saved.Nicks();
	if (SavedAt >= (int)SavedNicks.size()) SavedAt = SavedNicks.empty() ? -1 : 0;
}


std::string XwisScreenClass::Server_Line(void) const
{
	XwisSettingsType const & settings = Xwis_Settings();
	if (settings.ChatHost.empty() || settings.ChatPort <= 0) return(std::string());
	return(settings.ChatHost + ":" + std::to_string(settings.ChatPort));
}


std::string & XwisScreenClass::Field_Text(void)
{
	switch (Field) {
		case FIELD_NICK: return(Nick);
		case FIELD_PASSWORD: return(Password);
		case FIELD_GAME_NAME: return(HostName);
		case FIELD_GAME_PASSWORD: return(HostPassword);
		case FIELD_JOIN_KEY: return(JoinKey);
		default: return(Chat);
	}
}


void XwisScreenClass::Begin_Sign_In(void)
{
	Message.clear();
	if (!Is_Valid_Nick(Nick)) {
		Message = "Enter a nickname of up to 9 letters and numbers, with no spaces.";
		MessageColor = SHELL_AMBER;
		Field = FIELD_NICK;
		return;
	}
	XwisSettingsType & settings = Xwis_Settings();

	// A saved password is opened only here, at the moment it is sent.
	std::string secret = Password;
	bool used_saved = false;
	if (secret.empty()) {
		if (Saved.Recall(Nick, secret)) used_saved = true;
	}
	if (!Is_Valid_Password(secret)) {
		Wipe(secret);
		Message = "Enter a password of up to 8 characters.";
		MessageColor = SHELL_AMBER;
		Field = FIELD_PASSWORD;
		return;
	}
	if (settings.Remember) Saved.Remember(Nick, secret);
	Wipe(Password);
	(void)used_saved;

	Busy = true;
	LastError = XE_NONE;
	AutoJoined = false;
	Message = "Signing in" SHELL_ELLIPSIS;
	MessageColor = SHELL_AMBER;
	DebugString("XWIS: signing in\n");
	if (!Client.Start(settings.ChatHost, settings.ChatPort, Nick, secret)) {
		Busy = false;
		Message = Error_Message(Client.Error());
		MessageColor = SHELL_RED;
	}
	Wipe(secret);
	Reload_Saved();
}


void XwisScreenClass::Cancel_Sign_In(void)
{
	Client.Stop();
	Busy = false;
	Message.clear();
}


void XwisScreenClass::Pick_Lobby(LobbyModelType const & lobby)
{
	std::string best;
	for (ChannelEntryType const & channel : lobby.Channels()) {
		if (channel.Lobby && channel.Users <= 25) {
			best = channel.Name;
			break;
		}
	}
	if (best.empty()) {
		for (ChannelEntryType const & channel : lobby.Channels()) {
			if (channel.Lobby) {best = channel.Name; break;}
		}
	}
	if (!best.empty()) {
		Client.Join(best, "");
		AutoJoined = true;
	}
}


bool XwisScreenClass::Tick(DWORD now)
{
	bool changed = false;
	if (Busy || Page == PAGE_LOBBY) {
		Xwis::StateType state = Client.State();
		if (Busy && state == XS_SIGNED_IN) {
			Busy = false;
			Page = PAGE_LOBBY;
			Message.clear();
			Field = FIELD_CHAT;
			Client.Refresh_List();
			LastList = now;
			changed = true;
			DebugString("XWIS: signed in\n");
		} else if (state == XS_FAILED || (state == XS_SIGNED_OUT && Client.Error() != XE_NONE)) {
			LastError = Client.Error();
			if (LastError == XE_BAD_PASSWORD) Saved.Forget(Nick);
			std::string detail = Client.Server_Text();
			Message = Error_Message(LastError);
			if (!detail.empty() && LastError == XE_REFUSED) Message += " The service said: " + detail.substr(0, 120);
			MessageColor = SHELL_RED;
			Busy = false;
			Page = PAGE_SIGNIN;
			Reload_Saved();
			Client.Stop();
			DebugString("XWIS: sign-in ended, error %d\n", (int)LastError);
			changed = true;
		}
	}

	if (Page == PAGE_LOBBY) {
		LobbyModelType lobby = Client.Lobby();
		if (!AutoJoined && !lobby.Channels().empty() && lobby.Joined().empty()) {
			Pick_Lobby(lobby);
			changed = true;
		}
		if (now - LastList >= LIST_REFRESH_MS) {
			LastList = now;
			Client.Refresh_List();
		}
		// The start message is a stand-in form, so it launches nothing unless the player allowed the unfinished steps.
		GameStartType start;
		bool owner = false;
		if (Client.Take_Game_Start(start, owner) && Xwis_Settings().AllowUnfinished) Launch(start, owner);
		changed = true;
	}

	if (now - LastTick >= 500) {
		LastTick = now;
		changed = true;
	}
	return(changed);
}


void XwisScreenClass::Header_Tiles(ShellCanvasClass & canvas, char const * code, char const * title)
{
	Xwis::StateType state = Client.State();
	bool online = state == XS_SIGNED_IN;
	unsigned color = online ? SHELL_GREEN : (Busy ? SHELL_AMBER : SHELL_MUTED);
	int icon = online ? SHELL_ICON_ONLINE : (Busy ? SHELL_ICON_BUSY : SHELL_ICON_OFFLINE);
	std::string value = online ? "SIGNED IN" : (Busy ? "SIGNING IN" : "SIGNED OUT");
	std::string server = Server_Line();
	std::vector<ShellTileType> tiles = {
		{"SERVER", server.empty() ? std::string("NOT SET") : Shell_Upper(server.c_str()), server.empty() ? SHELL_AMBER : SHELL_WHITE, SHELL_BLACK},
		{"XWIS", value, color, SHELL_BLACK, icon},
	};
	Header(canvas, "XWIS", title, tiles);
	(void)code;
}


void XwisScreenClass::Field_Box(ShellCanvasClass & canvas, float x, float y, float w, char const * label, std::string const & text, bool secret, FieldType which, int id)
{
	canvas.Text(x, y, label, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	bool active = Field == which;
	Shell_Entry_Ground(canvas, x, y + 32.0f, w, 80.0f, active, Is_Hover(id, 0));
	std::string shown = secret ? std::string(text.size(), '*') : text;
	float tw = Holo_Drawing(canvas) ? Fit_Field(canvas, x + 28.0f, y + 52.0f, w - 56.0f, shown.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, SHELL_WHITE)
		: canvas.Text(x + 28.0f, y + 52.0f, shown.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, SHELL_WHITE);
	if (active && (GetTickCount() / 500) % 2 == 0) {
		canvas.Fill(x + 32.0f + tw, y + 48.0f, 3.0f, 48.0f, SHELL_GREEN);
	}
	Hit(x, y + 32.0f, w, 80.0f, id, 0);
}


void XwisScreenClass::Render(ShellCanvasClass & canvas)
{
	switch (Page) {
		case PAGE_SIGNIN: Render_Sign_In(canvas); break;
		case PAGE_CREATE: Render_Create(canvas); break;
		case PAGE_LOBBY: Render_Lobby(canvas); break;
	}
	if (Overlay != OVERLAY_NONE) Render_Overlay(canvas);
}


void XwisScreenClass::Render_Sign_In(ShellCanvasClass & canvas)
{
	Header_Tiles(canvas, "XWS", "XWIS 01 " SHELL_DOT " SIGN IN");
	XwisSettingsType const & settings = Xwis_Settings();

	float pw = 1700.0f;
	float px = (SHELL_DESIGN_WIDTH - pw) / 2.0f;
	float py = SHELL_BODY_Y + 20.0f;
	float ph = 1400.0f;
	Panel(canvas, px, py, pw, ph);
	float y = Panel_Head(canvas, px, py, pw, "ID", "SIGN IN TO XWIS", SHELL_BLUE) + 24.0f;
	float fx = px + 70.0f;
	float fw = pw - 140.0f;

	std::string server = Server_Line();
	canvas.Text(fx, y, "SERVICE", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	std::string service = server.empty() ? std::string("XWIS  " SHELL_DOT "  NO SERVER SET") : std::string("XWIS  " SHELL_DOT "  ") + Shell_Upper(server.c_str());
	canvas.Text(fx, y + 30.0f, service.c_str(), SHELL_FONT_BODY_BOLD, 28.0f, server.empty() ? SHELL_AMBER : SHELL_WHITE);
	y += 100.0f;

	Field_Box(canvas, fx, y, fw, "NICKNAME", Nick, false, FIELD_NICK, XH_NICK_FIELD);
	y += 140.0f;

	if (!SavedNicks.empty()) {
		canvas.Text(fx, y, "SAVED SIGN-INS", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		std::string value = SavedAt >= 0 ? SavedNicks[SavedAt] : std::string("NONE CHOSEN");
		Cycler(canvas, fx, y + 32.0f, fw, 72.0f, value.c_str(), XH_SAVED, 0, !Busy);
		y += 130.0f;
	}

	bool has_saved = false;
	for (std::string const & nick : SavedNicks) if (Same_Nick(nick, Nick)) has_saved = true;
	Field_Box(canvas, fx, y, fw, "PASSWORD", Password, true, FIELD_PASSWORD, XH_PASSWORD_FIELD);
	if (Password.empty() && has_saved) {
		canvas.Text(fx + fw - 28.0f, y + 56.0f, "THE SAVED PASSWORD WILL BE USED", SHELL_FONT_MONO, 18.0f, SHELL_GREEN, SHELL_ALIGN_RIGHT, 0.12f);
	}
	y += 140.0f;

	Checkbox(canvas, fx, y, fw, "Remember me on this Windows account", settings.Remember, XH_REMEMBER, 0, !Busy);
	canvas.Text(fx + 62.0f, y + 48.0f, "The password is sealed for you alone and can be cleared here.", SHELL_FONT_BODY, 22.0f, SHELL_MUTED);
	canvas.Text(fx + 62.0f, y + 78.0f, "This game sends the password to the server unencrypted.", SHELL_FONT_BODY, 22.0f, SHELL_MUTED);
	y += 120.0f;

	// The result of the last attempt, in plain words.
	if (!Message.empty()) {
		std::vector<std::string> lines = Shell_Wrap(canvas, Message.c_str(), SHELL_FONT_BODY, 26.0f, fw - 60.0f);
		float my = y;
		if (MessageColor == SHELL_RED || MessageColor == SHELL_AMBER) Icon(canvas, SHELL_ICON_WARNING, fx + 20.0f, my + 18.0f, 14.0f, MessageColor);
		for (std::string const & line : lines) {
			canvas.Text(fx + 54.0f, my, line.c_str(), SHELL_FONT_BODY, 26.0f, MessageColor);
			my += 38.0f;
		}
		y = std::max(y + 120.0f, my + 20.0f);
	}

	int unfinished = 0;
	for (WireStepType const & step : Wire_Steps()) if (Is_Unfinished(step.Status)) unfinished++;
	std::string note = "UNVERIFIED: " + std::to_string(unfinished) + " STEPS OF THIS SERVICE ARE NOT CONFIRMED YET";
	canvas.Text(fx, py + ph - 270.0f, note.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_AMBER, SHELL_ALIGN_LEFT, 0.12f);
	canvas.Text(fx, py + ph - 240.0f, "SEE THE MANUAL PAGE FOR THE LIST.", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);

	float by = py + ph - 190.0f;
	if (Busy) {
		Button(canvas, fx, by, 520.0f, 104.0f, "CANCEL", XH_CANCEL, 0, false);
	} else {
		Button(canvas, fx, by, 520.0f, 104.0f, "SIGN IN", XH_SIGN_IN, 0, true, !server.empty());
		Button(canvas, fx + 560.0f, by, 520.0f, 104.0f, "CREATE ACCOUNT", XH_CREATE, 0, LastError == XE_NICK_UNKNOWN);
		Button(canvas, fx + 1120.0f, by, 460.0f, 104.0f, "FORGET SAVED", XH_FORGET, 0, false, !SavedNicks.empty());
	}
	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "MAIN MENU", XH_BACK, 0, false);
}


void XwisScreenClass::Render_Create(ShellCanvasClass & canvas)
{
	Header_Tiles(canvas, "XWS", "XWIS 02 " SHELL_DOT " CREATE AN ACCOUNT");
	XwisSettingsType const & settings = Xwis_Settings();
	float pw = 1900.0f;
	float px = (SHELL_DESIGN_WIDTH - pw) / 2.0f;
	float py = SHELL_BODY_Y + 20.0f;
	float ph = 1200.0f;
	Panel(canvas, px, py, pw, ph);
	float y = Panel_Head(canvas, px, py, pw, "NEW", "HOW AN XWIS ACCOUNT IS MADE", SHELL_AMBER) + 30.0f;
	float fx = px + 70.0f;
	float fw = pw - 140.0f;

	char const * const paragraphs[] = {
		"An XWIS account is a nickname with a password. Westwood Online asked for a birth date and an e-mail address, then for the nickname and its password typed twice. XWIS keeps that nickname system.",
		"This game does not create the account itself yet: the message the old client used to do it is not known for XWIS, so the step is not built rather than guessed.",
		"Make the account on the service's registration page, then come back and sign in with the nickname and password you chose. A nickname has up to 9 characters and a password up to 8.",
		"The game opens the page in your browser only when you press the button below. It sends nothing to the page.",
	};
	for (char const * text : paragraphs) {
		for (std::string const & line : Shell_Wrap(canvas, text, SHELL_FONT_BODY, 28.0f, fw)) {
			canvas.Text(fx, y, line.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
			y += 42.0f;
		}
		y += 26.0f;
	}

	bool have_page = Is_Web_Address(settings.RegisterUrl);
	if (have_page) {
		canvas.Text(fx, y, "REGISTRATION PAGE", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		Fit_Line(canvas, fx, y + 30.0f, fw, settings.RegisterUrl.c_str(), SHELL_FONT_BODY_BOLD, 28.0f, SHELL_WHITE);
	} else {
		Icon(canvas, SHELL_ICON_WARNING, fx + 20.0f, y + 18.0f, 14.0f, SHELL_AMBER);
		canvas.Text(fx + 54.0f, y, "No registration page is set. Add RegisterUrl= to the [XWIS] section of SUN.INI.", SHELL_FONT_BODY, 26.0f, SHELL_AMBER);
	}

	float by = py + ph - 190.0f;
	Button(canvas, fx, by, 640.0f, 104.0f, "OPEN REGISTRATION PAGE", XH_OPEN_PAGE, 0, true, have_page);
	Button(canvas, fx + 680.0f, by, 640.0f, 104.0f, "CREATE IN THE GAME", XH_BLOCK, 0, false, false);
	canvas.Text(fx + 680.0f, by + 118.0f, "NOT FINISHED: THE SERVICE'S REGISTRATION MESSAGE IS NOT KNOWN", SHELL_FONT_MONO, 16.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "BACK", XH_CREATE_BACK, 0, false);
}


void XwisScreenClass::Render_Lobby(ShellCanvasClass & canvas)
{
	LobbyModelType lobby = Client.Lobby();
	bool in_game = lobby.Is_In_Game();
	std::string where = lobby.Joined().empty() ? std::string("NO CHANNEL") : Shell_Upper(lobby.Joined().c_str());
	Header_Tiles(canvas, "XWS", in_game ? "XWIS 04 " SHELL_DOT " GAME" : "XWIS 03 " SHELL_DOT " LOBBY");
	XwisSettingsType const & settings = Xwis_Settings();

	float top = SHELL_BODY_Y;
	float height = SHELL_FOOT_Y - 40.0f - top;
	float lx = SHELL_MARGIN;
	float lw = 1100.0f;
	float cx = lx + lw + 40.0f;
	float cw = 1500.0f;
	float ux = cx + cw + 40.0f;
	float uw = SHELL_MARGIN + SHELL_CONTENT_W - ux;

	// Left: lobbies, and the open games.
	Panel(canvas, lx, top, lw, height);
	float y = Panel_Head(canvas, lx, top, lw, "LOB", "LOBBIES AND GAMES", SHELL_AMBER) + 12.0f;
	int shown_rows = 0;
	for (int pass = 0; pass < 2; pass++) {
		canvas.Text(lx + 32.0f, y, pass == 0 ? "LOBBIES" : "OPEN GAMES", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		y += 34.0f;
		int count = 0;
		for (ChannelEntryType const & channel : lobby.Channels()) {
			if (channel.Lobby != (pass == 0)) continue;
			count++;
			if (y + 56.0f > top + height - 12.0f) break;
			int key = (int)(std::hash<std::string>()(channel.Name) & 0x7FFFFFFF);
			bool joined = channel.Name == lobby.Joined();
			bool selected = channel.Name == SelectedGame;
			bool hover = Is_Hover(pass == 0 ? XH_LOBBY : XH_GAME, key);
			// The joined or chosen channel wears the focus mark (queue/w2/holopages-2520.md item 9).
			ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
			if (selected || joined) {
				mark = Shell_Focus(canvas, lx + 12.0f, y - 6.0f, lw - 24.0f, 56.0f);
			} else if (hover) {
				Shell_Quiet_Ground(canvas, lx + 12.0f, y - 6.0f, lw - 24.0f, 56.0f, false);
			}
			if (count > 1) Shell_Row_Rule(canvas, lx + 40.0f, y - 9.0f, lw - 80.0f);
			unsigned ink = (selected || joined) ? mark.Ink : SHELL_WHITE;
			std::string name = channel.Name;
			if (pass == 0 && name.compare(0, 1, "#") == 0) name.erase(0, 1);
			Fit_Line(canvas, lx + 40.0f, y, lw - 220.0f, name.c_str(), SHELL_FONT_BODY_BOLD, 26.0f, ink);
			std::string users = std::to_string(channel.Users);
			canvas.Text(lx + lw - 40.0f, y + 4.0f, users.c_str(), SHELL_FONT_MONO, 22.0f, ink, SHELL_ALIGN_RIGHT, 0.1f);
			Hit(lx + 12.0f, y - 6.0f, lw - 24.0f, 56.0f, pass == 0 ? XH_LOBBY : XH_GAME, key);
			y += 60.0f;
			shown_rows++;
		}
		if (count == 0) {
			canvas.Text(lx + 40.0f, y, lobby.Listing() ? "ASKING THE SERVER" SHELL_ELLIPSIS : "NONE", SHELL_FONT_MONO, 20.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
			y += 50.0f;
		}
		y += 24.0f;
	}
	(void)shown_rows;

	// Middle: chat.
	Panel(canvas, cx, top, cw, height);
	float cy = Panel_Head(canvas, cx, top, cw, "CHT", where.c_str(), SHELL_GREEN) + 12.0f;
	float line_h = 40.0f;
	float chat_bottom = top + height - 150.0f;
	int rows = std::max(1, (int)((chat_bottom - cy) / line_h));
	std::deque<ChatEntryType> const & chat = lobby.Chat();
	size_t first = chat.size() > (size_t)rows ? chat.size() - (size_t)rows : 0;
	for (size_t index = first; index < chat.size(); index++) {
		ChatEntryType const & entry = chat[index];
		std::string text = entry.Action ? "* " + entry.From + " " + entry.Text : entry.From + ": " + entry.Text;
		unsigned ink = entry.Private ? SHELL_AMBER : (entry.Notice ? SHELL_MUTED : (Same_Nick(entry.From, lobby.Self()) ? SHELL_GREEN : SHELL_WHITE));
		Fit_Line(canvas, cx + 32.0f, cy, cw - 64.0f, text.c_str(), SHELL_FONT_BODY, 26.0f, ink);
		cy += line_h;
	}
	Field_Box(canvas, cx + 24.0f, top + height - 140.0f, cw - 48.0f, "SAY", Chat, false, FIELD_CHAT, XH_CHAT_FIELD);

	// Right: the people in the channel.
	Panel(canvas, ux, top, uw, height);
	std::string heading = in_game ? "PLAYERS" : "IN THIS LOBBY";
	heading += "  " SHELL_DOT "  " + std::to_string(lobby.Users().size());
	float uy = Panel_Head(canvas, ux, top, uw, "USR", heading.c_str(), SHELL_BLUE) + 20.0f;
	for (UserEntryType const & user : lobby.Users()) {
		if (uy + 46.0f > top + height - 12.0f) break;
		bool me = Same_Nick(user.Nick, lobby.Self());
		Icon(canvas, user.Owner ? SHELL_ICON_HOST : SHELL_ICON_PERSON, ux + 46.0f, uy + 17.0f, 13.0f, me ? SHELL_GREEN : SHELL_WHITE);
		Fit_Line(canvas, ux + 72.0f, uy, uw - 112.0f, user.Nick.c_str(), SHELL_FONT_BODY, 26.0f, me ? SHELL_GREEN : SHELL_WHITE);
		uy += 46.0f;
	}

	// Footer.
	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "SIGN OUT", XH_SIGN_OUT, 0, false);
	float bx = SHELL_MARGIN + 464.0f;
	Button(canvas, bx, SHELL_FOOT_Y, 400.0f, SHELL_FOOT_H, "REFRESH", XH_REFRESH, 0, false);
	float right = SHELL_MARGIN + SHELL_CONTENT_W;
	if (in_game) {
		bool owner = lobby.Is_Owner();
		bool ready = owner && lobby.Users().size() >= 2 && settings.AllowUnfinished;
		Button(canvas, right - 480.0f, SHELL_FOOT_Y, 480.0f, SHELL_FOOT_H, "START", XH_START, 0, true, ready);
		Button(canvas, right - 984.0f, SHELL_FOOT_Y, 480.0f, SHELL_FOOT_H, "LEAVE GAME", XH_LEAVE, 0, false);
		if (!settings.AllowUnfinished) {
			canvas.Text(right - 1000.0f, SHELL_FOOT_Y + 40.0f, "STARTING NEEDS THE UNFINISHED STEPS: OPTIONS, ONLINE, XWIS", SHELL_FONT_MONO, 18.0f, SHELL_AMBER, SHELL_ALIGN_RIGHT, 0.1f);
		}
	} else {
		Button(canvas, right - 480.0f, SHELL_FOOT_Y, 480.0f, SHELL_FOOT_H, "JOIN", XH_JOIN, 0, true, !SelectedGame.empty());
		Button(canvas, right - 984.0f, SHELL_FOOT_Y, 480.0f, SHELL_FOOT_H, "HOST GAME", XH_HOST, 0, false);
	}
}


void XwisScreenClass::Render_Overlay(ShellCanvasClass & canvas)
{
	Darken_Page(canvas, 170);
	Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, XH_BLOCK, 0);
	float bw = 1400.0f;
	float bh = Overlay == OVERLAY_HOST ? 860.0f : 520.0f;
	float bx = (SHELL_DESIGN_WIDTH - bw) / 2.0f;
	float by = (SHELL_DESIGN_HEIGHT - bh) / 2.0f;
	Shell_Modal_Backing(canvas, bx, by, bw, bh);
	Panel(canvas, bx, by, bw, bh);
	Panel_Head(canvas, bx, by, bw, "NEW", Overlay == OVERLAY_HOST ? "HOST A GAME" : "GAME PASSWORD", SHELL_AMBER);
	if (Overlay == OVERLAY_HOST) {
		Field_Box(canvas, bx + 60.0f, by + 110.0f, bw - 120.0f, "GAME NAME", HostName, false, FIELD_GAME_NAME, XH_HOST_NAME);
		Field_Box(canvas, bx + 60.0f, by + 260.0f, bw - 120.0f, "PASSWORD (OPTIONAL)", HostPassword, true, FIELD_GAME_PASSWORD, XH_HOST_PASSWORD);
		canvas.Text(bx + 60.0f, by + 410.0f, "PLAYERS", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		std::string most = std::to_string(HostPlayers);
		Cycler(canvas, bx + 60.0f, by + 442.0f, 420.0f, 72.0f, most.c_str(), XH_HOST_PLAYERS, 0);
		canvas.Text(bx + 540.0f, by + 410.0f, "MAP", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		std::string map = Session.Scenarios.Count() > 0 ? Shell_From_Ansi(Session.Scenarios[std::clamp(MapIndex, 0, Session.Scenarios.Count() - 1)]->Description()) : std::string("NO MAPS");
		// On the holotable the cycler fits then scrolls its value itself (Marquee); flat, it is cut first as always.
		if (!Holo_Drawing(canvas)) map = Fit(canvas, map.c_str(), SHELL_FONT_BODY_BOLD, 26.0f, bw - 700.0f);
		Cycler(canvas, bx + 540.0f, by + 442.0f, bw - 600.0f, 72.0f, map.c_str(), XH_MAP, 0, Session.Scenarios.Count() > 0);
		canvas.Text(bx + 60.0f, by + 560.0f, "The old Westwood Online limit was 4 players; the limit of this service is not known.", SHELL_FONT_BODY, 22.0f, SHELL_MUTED);
		Button(canvas, bx + 60.0f, by + bh - 150.0f, 440.0f, 104.0f, "CANCEL", XH_HOST_CANCEL, 0, false);
		Button(canvas, bx + bw - 500.0f, by + bh - 150.0f, 440.0f, 104.0f, "CREATE", XH_HOST_GO, 0, true, !HostName.empty() && Session.Scenarios.Count() > 0);
	} else {
		Field_Box(canvas, bx + 60.0f, by + 120.0f, bw - 120.0f, "THIS GAME NEEDS A PASSWORD", JoinKey, true, FIELD_JOIN_KEY, XH_KEY_FIELD);
		Button(canvas, bx + 60.0f, by + bh - 150.0f, 440.0f, 104.0f, "CANCEL", XH_KEY_CANCEL, 0, false);
		Button(canvas, bx + bw - 500.0f, by + bh - 150.0f, 440.0f, 104.0f, "JOIN", XH_KEY_GO, 0, true, !JoinKey.empty());
	}
}


void XwisScreenClass::Launch(GameStartType const & start, bool owner)
{
	std::string fault;
	int map = Find_Scenario(RoomMap);
	std::string data;
	if (map < 0 || !Read_Scenario(Session.Scenarios[map]->Get_Filename(), data)) {
		Message = "The game could not be started: the map is missing on this machine.";
		MessageColor = SHELL_RED;
		return;
	}

	std::vector<int> houses;
	for (int index = 0; index < HouseTypes.Count(); index++) {
		if (HouseTypes[index]->IsMultiplay) houses.push_back(index);
	}
	if (houses.empty()) houses.push_back(0);

	SpawnRoomType room;
	room.Self = Client.Nick();
	room.Host = owner;
	// The host is named when the channel has one owner.
	LobbyModelType const lobby = Client.Lobby();
	int owners = 0;
	for (UserEntryType const & user : lobby.Users()) {
		if (user.Owner && Is_Valid_Nick(user.Nick)) {
			room.HostName = user.Nick;
			owners++;
		}
	}
	if (owners != 1) room.HostName.clear();
	room.GameID = start.GameID;
	room.Seed = start.GameID;
	room.MapName = Session.Scenarios[map]->Description();
	room.Firestorm = Addon_Enabled(ADDON_FIRESTORM);
	int index = 0;
	for (StartPlayerType const & player : start.Players) {
		SpawnPlayerType seat;
		seat.Name = player.Nick;
		seat.Address = player.Address;
		seat.Port = 1234;
		seat.Color = index % 8;
		seat.Side = (int)HouseTypes[houses[(unsigned)(start.GameID * 31 + index * 17) % houses.size()]]->House;
		room.Players.push_back(seat);
		index++;
	}
	std::string ini;
	if (!Build_Spawn_Ini(room, ini, fault)) {
		Message = "The game could not be started: " + fault;
		MessageColor = SHELL_RED;
		return;
	}

	std::string directory = Game_Directory();
	FILE * file = fopen((directory + "spawnmap.ini").c_str(), "wb");
	if (file == nullptr) {
		Message = "The game could not be started: spawnmap.ini could not be written.";
		MessageColor = SHELL_RED;
		return;
	}
	fwrite(data.data(), 1, data.size(), file);
	fclose(file);
	file = fopen((directory + "SPAWN.INI").c_str(), "wb");
	if (file == nullptr) {
		Message = "The game could not be started: SPAWN.INI could not be written.";
		MessageColor = SHELL_RED;
		return;
	}
	fwrite(ini.data(), 1, ini.size(), file);
	fclose(file);
	DebugString("XWIS: match %d written for the spawner\n", start.GameID);
	Client.Stop();
	Launched = true;
}


void XwisScreenClass::Start_Game(void)
{
	XwisSettingsType const & settings = Xwis_Settings();
	if (!settings.AllowUnfinished) return;
	Client.Send_Game_Options(RoomMap);
	Client.Start_Game();
}


int XwisScreenClass::Click(int id, int arg, int direction)
{
	XwisSettingsType & settings = Xwis_Settings();

	if (Overlay != OVERLAY_NONE) {
		switch (id) {
			case XH_HOST_NAME: Field = FIELD_GAME_NAME; break;
			case XH_HOST_PASSWORD: Field = FIELD_GAME_PASSWORD; break;
			case XH_KEY_FIELD: Field = FIELD_JOIN_KEY; break;
			case XH_HOST_PLAYERS:
				HostPlayers += direction < 0 ? -1 : 1;
				if (HostPlayers < 2) HostPlayers = ROOM_MAX_PLAYERS;
				if (HostPlayers > ROOM_MAX_PLAYERS) HostPlayers = 2;
				break;
			case XH_MAP:
				if (Session.Scenarios.Count() > 0) MapIndex = (MapIndex + (direction < 0 ? Session.Scenarios.Count() - 1 : 1)) % Session.Scenarios.Count();
				break;
			case XH_HOST_GO: {
				std::string name = "#";
				for (char c : HostName) if (std::isalnum((unsigned char)c) || c == '_' || c == '-') name += c;
				if (name.size() > 1 && Session.Scenarios.Count() > 0) {
					RoomMap = Session.Scenarios[std::clamp(MapIndex, 0, Session.Scenarios.Count() - 1)]->Get_Filename();
					Client.Create_Game(name.substr(0, 16), HostPlayers, HostPassword);
					if (settings.AllowUnfinished) Client.Send_Game_Options(RoomMap);
					Overlay = OVERLAY_NONE;
					Field = FIELD_CHAT;
					Wipe(HostPassword);
				}
				break;
			}
			case XH_HOST_CANCEL:
				Overlay = OVERLAY_NONE;
				Field = FIELD_CHAT;
				Wipe(HostPassword);
				break;
			case XH_KEY_GO:
				if (!JoinKey.empty()) {
					Client.Join(JoinChannel, JoinKey);
					Wipe(JoinKey);
					Overlay = OVERLAY_NONE;
					Field = FIELD_CHAT;
				}
				break;
			case XH_KEY_CANCEL:
				Wipe(JoinKey);
				Overlay = OVERLAY_NONE;
				Field = FIELD_CHAT;
				break;
			default: break;
		}
		return(-1);
	}

	switch (id) {
		case XH_BACK:
			return(0);
		case XH_NICK_FIELD: Field = FIELD_NICK; break;
		case XH_PASSWORD_FIELD: Field = FIELD_PASSWORD; break;
		case XH_SAVED:
			if (!SavedNicks.empty()) {
				int count = (int)SavedNicks.size();
				SavedAt = SavedAt < 0 ? 0 : (SavedAt + (direction < 0 ? count - 1 : 1)) % count;
				Nick = SavedNicks[SavedAt];
				Wipe(Password);
				Field = FIELD_PASSWORD;
			}
			break;
		case XH_REMEMBER:
			settings.Remember = !settings.Remember;
			Xwis_Save_Settings();
			break;
		case XH_SIGN_IN:
			if (!Busy) Begin_Sign_In();
			break;
		case XH_CANCEL:
			Cancel_Sign_In();
			break;
		case XH_CREATE:
			Page = PAGE_CREATE;
			Message.clear();
			break;
		case XH_CREATE_BACK:
			Page = PAGE_SIGNIN;
			break;
		case XH_FORGET:
			Saved.Forget_All();
			Reload_Saved();
			SavedAt = -1;
			Message = "Saved sign-ins cleared.";
			MessageColor = SHELL_GREEN;
			break;
		case XH_OPEN_PAGE:
			if (Is_Web_Address(settings.RegisterUrl)) {
				ShellExecuteA(NULL, "open", settings.RegisterUrl.c_str(), NULL, NULL, SW_SHOWNORMAL);
			}
			break;
		case XH_CHAT_FIELD: Field = FIELD_CHAT; break;
		case XH_LOBBY: {
			LobbyModelType lobby = Client.Lobby();
			for (ChannelEntryType const & channel : lobby.Channels()) {
				if (channel.Lobby && (int)(std::hash<std::string>()(channel.Name) & 0x7FFFFFFF) == arg) {
					if (!lobby.Joined().empty()) Client.Leave();
					Client.Join(channel.Name, "");
					SelectedGame.clear();
				}
			}
			break;
		}
		case XH_GAME: {
			LobbyModelType lobby = Client.Lobby();
			for (ChannelEntryType const & channel : lobby.Channels()) {
				if (!channel.Lobby && (int)(std::hash<std::string>()(channel.Name) & 0x7FFFFFFF) == arg) {
					SelectedGame = channel.Name;
					RoomMap = channel.Topic;
				}
			}
			break;
		}
		case XH_HOST:
			Overlay = OVERLAY_HOST;
			Field = FIELD_GAME_NAME;
			break;
		case XH_JOIN:
			if (!SelectedGame.empty()) {
				JoinChannel = SelectedGame;
				Overlay = OVERLAY_KEY;
				Field = FIELD_JOIN_KEY;
			}
			break;
		case XH_LEAVE:
			Client.Leave();
			break;
		case XH_START:
			Start_Game();
			break;
		case XH_REFRESH:
			Client.Refresh_List();
			break;
		case XH_SIGN_OUT:
			Client.Stop();
			Page = PAGE_SIGNIN;
			Busy = false;
			Message.clear();
			Field = FIELD_PASSWORD;
			break;
		default:
			break;
	}
	return(-1);
}


int XwisScreenClass::Key(int code, int key)
{
	std::string & text = Field_Text();
	switch (code) {
		case VK_ESCAPE:
			if (Overlay != OVERLAY_NONE) {
				Overlay = OVERLAY_NONE;
				Field = FIELD_CHAT;
				return(-1);
			}
			if (Page == PAGE_CREATE) {
				Page = PAGE_SIGNIN;
				return(-1);
			}
			if (Page == PAGE_SIGNIN && Busy) {
				Cancel_Sign_In();
				return(-1);
			}
			return(Page == PAGE_LOBBY ? -1 : 0);

		case VK_TAB:
			if (Page == PAGE_SIGNIN) Field = Field == FIELD_NICK ? FIELD_PASSWORD : FIELD_NICK;
			if (Overlay == OVERLAY_HOST) Field = Field == FIELD_GAME_NAME ? FIELD_GAME_PASSWORD : FIELD_GAME_NAME;
			return(-1);

		case VK_RETURN:
			if (Overlay == OVERLAY_HOST) return(Click(XH_HOST_GO, 0, 1));
			if (Overlay == OVERLAY_KEY) return(Click(XH_KEY_GO, 0, 1));
			if (Page == PAGE_SIGNIN && !Busy) {
				if (Field == FIELD_NICK) Field = FIELD_PASSWORD;
				else Begin_Sign_In();
			} else if (Page == PAGE_LOBBY && !Chat.empty()) {
				bool action = Chat.compare(0, 4, "/me ") == 0;
				Client.Say(action ? Chat.substr(4) : Chat, action);
				Chat.clear();
			}
			return(-1);

		case VK_BACK:
			if (!text.empty()) text.pop_back();
			return(-1);
	}

	char ch = Keyboard->To_ASCII((KeyNumType)key);
	size_t limit = 300;
	bool allowed = (unsigned char)ch >= 32 && ch != 127;
	switch (Field) {
		case FIELD_NICK: limit = NICK_MAX; allowed = allowed && Is_Valid_Nick(std::string(1, ch)); break;
		case FIELD_PASSWORD: limit = PASSWORD_MAX; break;
		case FIELD_GAME_NAME: limit = 15; break;
		case FIELD_GAME_PASSWORD: limit = PASSWORD_MAX; break;
		case FIELD_JOIN_KEY: limit = PASSWORD_MAX; break;
		default: break;
	}
	if (allowed && text.size() < limit) text.push_back(ch);
	return(-1);
}

}


XwisSettingsType & Xwis_Settings(void)
{
	static XwisSettingsType _settings;
	return(_settings);
}


void Xwis_Load_Settings(void)
{
	Load_Into(Xwis_Settings());
}


void Xwis_Save_Settings(void)
{
	XwisSettingsType const & settings = Xwis_Settings();
	auto put = [&](char const * key, std::string const & value) {ConfigINI.Put_String(SETTINGS_SECTION, key, value.c_str());};
	put("ServerListHost", settings.ServerListHost);
	put("ServerListPort", std::to_string(settings.ServerListPort));
	put("ChatHost", settings.ChatHost);
	put("ChatPort", std::to_string(settings.ChatPort));
	put("RegisterUrl", settings.RegisterUrl);
	put("RememberSignIn", settings.Remember ? "1" : "0");
	put("AllowUnfinishedSteps", settings.AllowUnfinished ? "1" : "0");

	// The options screen keeps its own copy of the settings file; saving it with theirs avoids undoing their changes.
	Profiles.Store_Options(ConfigINI);
	CCFileClass file(CONFIG_FILE_NAME);
	ConfigINI.Save_Host_Preserving_Directives(file, false);
}


void XwisScreenClass::Holo_Shoot(char const * folder, char const * scheme)
{
	SavedNicks.clear();
	SavedAt = -1;
	Nick = "Cmdr1";
	Field = FIELD_PASSWORD;
	Holo_Shot_Page(folder, "xwis", scheme, [](ShellScreenClass & screen, void *) {
		static_cast<XwisScreenClass &>(screen).Page = PAGE_CREATE;
	}, nullptr, "account");
	Page = PAGE_LOBBY;
	Holo_Shot_Page(folder, "xwis_lobby", scheme, [](ShellScreenClass & screen, void *) {
		XwisScreenClass & self = static_cast<XwisScreenClass &>(screen);
		self.Overlay = OVERLAY_HOST;
		self.Field = FIELD_GAME_NAME;
		self.HostName = "Cmdr1's game";
	}, nullptr, "host");
	Overlay = OVERLAY_NONE;
}


void Shell_Xwis_Holo_Shoot(char const * folder, char const * scheme)
{
	XwisScreenClass screen;
	screen.Holo_Shoot(folder, scheme);
}


int Shell_Xwis_Lobby(void)
{
	if (!Shell_Dialogs_Available()) {
		return(-1);
	}
	Session.Read_MultiPlayer_Settings();
	XwisScreenClass screen;
	return(screen.Run());
}
