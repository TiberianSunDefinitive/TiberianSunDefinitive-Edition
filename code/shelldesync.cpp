/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shelldesync.h"

#include "_keyboar.h"
#include "keyboard.h"
#include "msglist.h"
#include "shelldraw.h"
#include "shellscreen.h"

#include <shellapi.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>


namespace {

enum {
	HIT_BUTTON = 1,
	HIT_CHAT
};

enum {
	BUTTON_LEAVE,
	BUTTON_FOLDER,
	BUTTON_LOAD,
	BUTTON_CONTINUE
};

constexpr int CHAT_ROWS = 6;
constexpr int CHAT_INPUT_MAX = MAX_MESSAGE_LENGTH - 2;


std::string Join_Names(std::vector<std::string> const & names)
{
	std::string text;
	for (size_t index = 0; index < names.size(); index++) {
		if (index > 0) {
			text += index + 1 == names.size() ? " and " : ", ";
		}
		text += names[index];
	}
	return(text);
}


std::vector<std::string> Out_Of_Step_Names(ShellDesyncViewType const & view)
{
	std::vector<std::string> names;
	for (ShellDesyncPlayerType const & player : view.Players) {
		if (player.State == SHELL_DESYNC_OUT_OF_STEP) {
			names.push_back(player.Name);
		}
	}
	return(names);
}


class DesyncScreenClass : public ShellScreenClass
{
	public:
		DesyncScreenClass(void) {Use_Backdrop(170);}

		void Update(ShellDesyncViewType const & view) {View = view;}
		void Take_Chat(std::vector<std::string> & chat)
		{
			chat.insert(chat.end(), Outgoing.begin(), Outgoing.end());
			Outgoing.clear();
		}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual bool Tick(DWORD now) override
		{
			bool redraw = now - LastDraw >= 100;
			if (redraw) LastDraw = now;
			return(redraw);
		}
		virtual bool Text_Active(void) const override {return(true);}
		virtual int Abandoned(void) override {return(SHELL_DESYNC_QUIT);}
		virtual float Box_Width(void) const override {return(WIDTH);}
		virtual float Box_Height(void) const override {return(HEIGHT);}

	private:
		static constexpr float WIDTH = 2600.0f;
		static constexpr float HEIGHT = 1560.0f;

		float Paragraph(ShellCanvasClass & canvas, float x, float y, float w, std::string const & text, unsigned ink);
		void Open_Report_Folder(void) const;

		ShellDesyncViewType View;
		std::string Input;
		std::vector<std::string> Outgoing;
		DWORD LastDraw = 0;
};


float DesyncScreenClass::Paragraph(ShellCanvasClass & canvas, float x, float y, float w, std::string const & text, unsigned ink)
{
	for (std::string const & line : Shell_Wrap(canvas, text.c_str(), SHELL_FONT_BODY, 30.0f, w)) {
		canvas.Text(x, y, line.c_str(), SHELL_FONT_BODY, 30.0f, ink);
		y += 44.0f;
	}
	return(y);
}


void DesyncScreenClass::Render(ShellCanvasClass & canvas)
{
	Panel(canvas, 0.0f, 0.0f, WIDTH, HEIGHT);
	Panel_Head(canvas, 0.0f, 0.0f, WIDTH, "SYN", "OUT OF SYNC", SHELL_RED);

	float const top = 110.0f;

	// The players.
	float const lx = 60.0f;
	float const lw = 900.0f;
	canvas.Text(lx, top, "PLAYERS", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	// Eight rows of 80 fill the list; a match of more shares the same height out in thinner rows.
	float const listh = 80.0f * 8.0f;
	bool const compact = View.Players.size() > 8;
	float const rowh = compact ? listh / (float)View.Players.size() : 80.0f;
	float const listy = top + 40.0f;
	canvas.Fill(lx, listy, lw, listh, SHELL_BLACK, 160);
	canvas.Frame(lx, listy, lw, listh, 2.0f, SHELL_RULE);
	float const namesize = compact ? std::min(32.0f, rowh * 0.6f) : 32.0f;
	float const statesize = compact ? std::min(22.0f, rowh * 0.45f) : 22.0f;
	for (size_t index = 0; index < View.Players.size(); index++) {
		ShellDesyncPlayerType const & player = View.Players[index];
		float ry = listy + index * rowh;
		unsigned ink = SHELL_GREEN;
		char const * state = "IN STEP";
		int icon = SHELL_ICON_ONLINE;
		if (player.State == SHELL_DESYNC_OUT_OF_STEP) {
			ink = SHELL_RED;
			state = "OUT OF SYNC";
			icon = SHELL_ICON_WARNING;
		} else if (player.State == SHELL_DESYNC_LEFT) {
			ink = SHELL_MUTED;
			state = "LEFT";
			icon = SHELL_ICON_OFFLINE;
		}
		Icon(canvas, icon, lx + 44.0f, ry + rowh / 2.0f, compact ? 11.0f : 15.0f, ink);
		std::string name = Fit(canvas, player.Name.c_str(), SHELL_FONT_BODY, namesize, lw - 520.0f);
		float nw = canvas.Text(lx + 90.0f, ry + (rowh - namesize * 1.25f) / 2.0f, name.c_str(), SHELL_FONT_BODY, namesize, SHELL_WHITE);
		if (player.Host) {
			float const hostsize = compact ? statesize * 0.9f : 20.0f;
			canvas.Text(lx + 90.0f + nw + 20.0f, ry + (rowh - hostsize * 1.2f) / 2.0f, "HOST", SHELL_FONT_MONO, hostsize, SHELL_AMBER, SHELL_ALIGN_LEFT, 0.14f);
		}
		canvas.Text(lx + lw - 30.0f, (compact ? ry + (rowh - statesize * 1.25f) / 2.0f : ry + 26.0f), state, SHELL_FONT_MONO, statesize, ink, SHELL_ALIGN_RIGHT, 0.14f);
	}

	// What happened, where the report is, and what can be done.
	float const rx = 1000.0f;
	float const rw = WIDTH - rx - 60.0f;
	float y = top;
	canvas.Text(rx, y, "WHAT HAPPENED", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	y = Paragraph(canvas, rx, y + 40.0f, rw, Shell_Desync_Summary(View), SHELL_WHITE) + 24.0f;

	canvas.Text(rx, y, "SYNC REPORT", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	y += 40.0f;
	if (View.ReportPath.empty()) {
		y = Paragraph(canvas, rx, y, rw, "No report file was written for this match.", SHELL_SOFT);
	} else {
		y = Paragraph(canvas, rx, y, rw, "A report was saved. Each player's report holds what that machine saw; tools/syncdiff/syncdiff.py compares them and names the first difference.", SHELL_SOFT);
		for (std::string const & line : Shell_Wrap(canvas, View.ReportPath.c_str(), SHELL_FONT_MONO, 22.0f, rw)) {
			canvas.Text(rx, y + 4.0f, line.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_AMBER);
			y += 34.0f;
		}
	}
	y += 24.0f;

	canvas.Text(rx, y, View.Host ? "YOUR CHOICE" : "WHAT HAPPENS NEXT", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	y += 40.0f;
	if (View.Host) {
		Paragraph(canvas, rx, y, rw, "Load Game loads a saved game of this match on every machine, which brings them back into step. Continue plays on without the players that are out of sync; they play on in a game of their own. Leave goes to the main menu.", SHELL_SOFT);
	} else {
		Paragraph(canvas, rx, y, rw, "The host decides: load a saved game of this match on every machine, or continue without the players that are out of sync. You can leave to the main menu instead.", SHELL_SOFT);
	}

	// Chat.
	float const cy = 900.0f;
	float const cw = WIDTH - 120.0f;
	canvas.Text(lx, cy, "CHAT", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	float const logy = cy + 36.0f;
	float const logrow = 40.0f;
	canvas.Fill(lx, logy, cw, logrow * CHAT_ROWS + 16.0f, SHELL_BLACK, 160);
	canvas.Frame(lx, logy, cw, logrow * CHAT_ROWS + 16.0f, 2.0f, SHELL_RULE);
	std::vector<std::string> lines;
	for (std::string const & entry : View.Chat) {
		for (std::string const & line : Shell_Wrap(canvas, Shell_From_Ansi(entry.c_str()).c_str(), SHELL_FONT_BODY, 28.0f, cw - 60.0f)) {
			lines.push_back(line);
		}
	}
	int first = std::max(0, (int)lines.size() - CHAT_ROWS);
	for (int row = 0; first + row < (int)lines.size(); row++) {
		canvas.Text(lx + 28.0f, logy + 12.0f + row * logrow, lines[first + row].c_str(), SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
	}

	float const iy = logy + logrow * CHAT_ROWS + 16.0f + 20.0f;
	canvas.Fill(lx, iy, cw, 76.0f, SHELL_PANEL2);
	canvas.Frame(lx, iy, cw, 76.0f, 2.0f, SHELL_GREEN);
	Hit(lx, iy, cw, 76.0f, HIT_CHAT, 0);
	if (Input.empty()) {
		canvas.Text(lx + 28.0f, iy + 20.0f, "TYPE A MESSAGE AND PRESS ENTER", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	}
	float tw = canvas.Text(lx + 28.0f, iy + 18.0f, Shell_From_Ansi(Input.c_str()).c_str(), SHELL_FONT_BODY_BOLD, 32.0f, SHELL_WHITE);
	if ((GetTickCount() / 500) % 2 == 0) {
		canvas.Fill(lx + 32.0f + tw, iy + 16.0f, 3.0f, 44.0f, SHELL_GREEN);
	}

	// The countdown to an agreed load.
	float const ky = iy + 76.0f + 28.0f;
	if (View.Counting) {
		canvas.Text(lx, ky, View.Countdown.c_str(), SHELL_FONT_MONO, 24.0f, SHELL_AMBER, SHELL_ALIGN_LEFT, 0.12f);
		float bx = lx + 900.0f;
		float bw = cw - 900.0f;
		float left = std::clamp(View.CountdownLeft, 0.0f, 1.0f);
		canvas.Fill(bx, ky + 4.0f, bw, 20.0f, SHELL_RULE);
		canvas.Fill(bx, ky + 4.0f, std::max(6.0f, bw * left), 20.0f, left > 0.6f ? SHELL_GREEN : (left > 0.2f ? SHELL_AMBER : SHELL_RED));
	}

	// The way out.
	float const bh = 104.0f;
	float const by = HEIGHT - 48.0f - bh;
	float x = lx;
	char leave[64] = "LEAVE TO MENU";
	if (!View.Host && !View.QuitReady) {
		snprintf(leave, sizeof(leave), "LEAVE TO MENU (%d)", std::max(View.QuitSeconds, 1));
	}
	Button(canvas, x, by, 500.0f, bh, leave, HIT_BUTTON, BUTTON_LEAVE, false, View.Host || View.QuitReady);
	x += 524.0f;
	Button(canvas, x, by, 560.0f, bh, "SHOW REPORT FOLDER", HIT_BUTTON, BUTTON_FOLDER, false, !View.ReportPath.empty());
	if (View.Host) {
		float cwid = 520.0f;
		float lwid = 440.0f;
		Button(canvas, WIDTH - 60.0f - cwid, by, cwid, bh, "CONTINUE", HIT_BUTTON, BUTTON_CONTINUE, false, !View.Counting);
		Button(canvas, WIDTH - 60.0f - cwid - 24.0f - lwid, by, lwid, bh, "LOAD GAME", HIT_BUTTON, BUTTON_LOAD, true, View.CanLoad && !View.Counting);
	} else {
		canvas.Text(WIDTH - 60.0f, by + 36.0f, View.Counting ? "LOADING THE SAVED GAME" : "WAITING FOR THE HOST", SHELL_FONT_MONO, 24.0f, SHELL_AMBER, SHELL_ALIGN_RIGHT, 0.14f);
	}
}


int DesyncScreenClass::Click(int id, int arg, int)
{
	if (id != HIT_BUTTON) {
		return(-1);
	}
	switch (arg) {
		case BUTTON_LEAVE:
			if (View.Host || View.QuitReady) return(SHELL_DESYNC_QUIT);
			break;
		case BUTTON_FOLDER:
			Open_Report_Folder();
			break;
		case BUTTON_LOAD:
			if (View.Host && View.CanLoad && !View.Counting) return(SHELL_DESYNC_LOAD);
			break;
		case BUTTON_CONTINUE:
			if (View.Host && !View.Counting) return(SHELL_DESYNC_CONTINUE);
			break;
	}
	return(-1);
}


int DesyncScreenClass::Key(int code, int key)
{
	switch (code) {
		case VK_RETURN:
			if (!Input.empty()) {
				Outgoing.push_back(Input);
				Input.clear();
			}
			return(-1);
		case VK_BACK:
			if (!Input.empty()) Input.pop_back();
			return(-1);
		case VK_ESCAPE:
			return(-1);
	}
	char ch = Keyboard->To_ASCII((KeyNumType)key);
	if ((unsigned char)ch >= 32 && ch != 127 && (int)Input.size() < CHAT_INPUT_MAX) {
		Input.push_back(ch);
	}
	return(-1);
}


void DesyncScreenClass::Open_Report_Folder(void) const
{
	if (View.ReportPath.empty()) {
		return;
	}
	std::string args = "/select,\"" + View.ReportPath + "\"";
	ShellExecuteA(nullptr, "open", "explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
}


DesyncScreenClass * Screen = nullptr;

}	// namespace


std::string Shell_Desync_Summary(ShellDesyncViewType const & view)
{
	std::vector<std::string> const names = Out_Of_Step_Names(view);
	char frame[32];
	snprintf(frame, sizeof(frame), "%d", view.Frame);
	std::string text;
	if (names.empty()) {
		text = "A player's game no longer matches the others (frame " + std::string(frame) + ").";
	} else if (names.size() == 1) {
		text = Join_Names(names) + "'s game no longer matches the others (frame " + frame + ").";
	} else {
		text = "The games of " + Join_Names(names) + " no longer match the others (frame " + frame + ").";
	}
	if (!view.Diverged.empty()) {
		text += " It first differed in: " + view.Diverged + ".";
	}
	text += " Every machine has to play the same game step for step, so the match cannot go on as it is.";
	return(text);
}


// Test only (-SHELLSHOT=): the screen for a match of eight and of sixteen players, two of them
// out of sync and one gone, at 3840x2160 and 1920x1080.
void Shell_Desync_Shoot(char const * folder)
{
	for (int const players : {8, 16}) {
		ShellDesyncViewType view;
		view.Host = true;
		view.CanLoad = true;
		view.Frame = 4321;
		view.ReportPath = "Debug/SYNC_REPORT_4321.TXT";
		view.Diverged = "units";
		for (int seat = 0; seat < players; seat++) {
			ShellDesyncPlayerType player;
			char name[16];
			std::snprintf(name, sizeof(name), "Commander%d", seat + 1);
			player.Name = name;
			player.Host = seat == 0;
			if (seat == players - 1 || seat == players - 5) {
				player.State = SHELL_DESYNC_OUT_OF_STEP;
			} else if (seat == players - 3) {
				player.State = SHELL_DESYNC_LEFT;
			}
			view.Players.push_back(player);
		}
		view.Chat.push_back("Commander2: again?");
		DesyncScreenClass screen;
		screen.Update(view);
		int const sizes[2][2] = {{3840, 2160}, {1920, 1080}};
		for (auto const & size : sizes) {
			char path[MAX_PATH];
			std::snprintf(path, sizeof(path), "%s/desync_%d_%dx%d.bmp", folder, players, size[0], size[1]);
			screen.Snapshot(path, size[0], size[1]);
		}
	}
}


bool Shell_Desync_Begin(void)
{
	if (Screen != nullptr) {
		return(true);
	}
	if (!Shell_Dialogs_Available()) {
		return(false);
	}
	Screen = new DesyncScreenClass;
	Screen->Begin();
	return(true);
}


int Shell_Desync_Step(ShellDesyncViewType const & view, std::vector<std::string> & chat)
{
	if (Screen == nullptr) {
		return(SHELL_DESYNC_NONE);
	}
	Screen->Update(view);
	int result = Screen->Step();
	Screen->Take_Chat(chat);
	return(result > 0 ? result : SHELL_DESYNC_NONE);
}


void Shell_Desync_End(void)
{
	if (Screen == nullptr) {
		return;
	}
	Screen->End();
	delete Screen;
	Screen = nullptr;
}
