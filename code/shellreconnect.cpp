/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellreconnect.h"

#include "netshare.h"
#include "shelldraw.h"
#include "shellscreen.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using namespace ReconnectView;


namespace {

enum {
	HIT_LEAVE = 1,
	HIT_VOTE
};

constexpr int ITEM_LEAVE = -1;


std::string Join_Names(std::vector<std::string> const & names)
{
	std::string text;
	for (size_t index = 0; index < names.size(); index++) {
		if (index > 0) {
			text += index + 1 == names.size() ? " AND " : ", ";
		}
		text += names[index];
	}
	return(text);
}


std::string Row_Name(Row const & row)
{
	return(Shell_Upper(Shell_From_Ansi(row.Name.c_str()).c_str()));
}


class ReconnectScreenClass : public ShellScreenClass
{
	public:
		ReconnectScreenClass(void) {Use_Backdrop(170);}

		void Update(View const & view)
		{
			Model = view;
			if (Focus >= 0 && !Can_Focus(Focus)) {
				Focus = ITEM_NONE;
			}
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
		virtual int Abandoned(void) override {return(SHELL_RECONNECT_LEAVE);}
		virtual float Box_Width(void) const override {return(WIDTH);}
		virtual float Box_Height(void) const override {return(HEIGHT);}

	private:
		static constexpr float WIDTH = 2400.0f;
		static constexpr float HEIGHT = 1500.0f;
		static constexpr int ITEM_NONE = -2;

		bool Can_Focus(int item) const
		{
			return(item == ITEM_LEAVE || (item >= 0 && item < (int)Model.Rows.size() && Model.Rows[(size_t)item].CanVote));
		}
		std::vector<int> Items(void) const;
		float Paragraph(ShellCanvasClass & canvas, float x, float y, float w, std::string const & text, unsigned ink, float size = 30.0f);
		void Draw_Signal(ShellCanvasClass & canvas, float x, float y, int bars, unsigned ink);
		std::string Headline_Text(ShellCanvasClass & canvas) const;
		std::string Subline_Text(void) const;
		std::string Outcome_Text(void) const;

		ReconnectView::View Model;
		int Focus = ITEM_NONE;
		DWORD LastDraw = 0;
};


std::vector<int> ReconnectScreenClass::Items(void) const
{
	std::vector<int> items;
	for (size_t index = 0; index < Model.Rows.size(); index++) {
		if (Model.Rows[index].CanVote) {
			items.push_back((int)index);
		}
	}
	items.push_back(ITEM_LEAVE);
	return(items);
}


float ReconnectScreenClass::Paragraph(ShellCanvasClass & canvas, float x, float y, float w, std::string const & text, unsigned ink, float size)
{
	for (std::string const & line : Shell_Wrap(canvas, text.c_str(), SHELL_FONT_BODY, size, w)) {
		canvas.Text(x, y, line.c_str(), SHELL_FONT_BODY, size, ink);
		y += size * 1.45f;
	}
	return(y);
}


void ReconnectScreenClass::Draw_Signal(ShellCanvasClass & canvas, float x, float y, int bars, unsigned ink)
{
	for (int bar = 0; bar < MAX_BARS; bar++) {
		float h = 12.0f + bar * 9.0f;
		canvas.Fill(x + bar * 18.0f, y + 40.0f - h, 12.0f, h, bar < bars ? ink : SHELL_RULE);
	}
}


std::string ReconnectScreenClass::Headline_Text(ShellCanvasClass &) const
{
	std::vector<std::string> names;
	for (int index : Model.Culprits) {
		if (index >= 0 && index < (int)Model.Rows.size()) {
			names.push_back(Row_Name(Model.Rows[(size_t)index]));
		}
	}
	std::string const who = Join_Names(names);
	switch (Model.Kind) {
		case Headline::StartWaiting:
			return(who.empty() ? "WAITING FOR THE MATCH TO START" : "WAITING FOR " + who);
		case Headline::Behind:
			return(who + " IS FALLING BEHIND");
		case Headline::NotResponding:
			return(who + (names.size() > 1 ? " ARE NOT RESPONDING" : " IS NOT RESPONDING"));
		case Headline::YouOffline:
			return("YOUR CONNECTION IS NOT RESPONDING");
		case Headline::Settling:
			return("WAITING FOR THE PLAYERS TO AGREE");
	}
	return(std::string());
}


std::string ReconnectScreenClass::Subline_Text(void) const
{
	switch (Model.Kind) {
		case Headline::StartWaiting:
			return("The match starts when every player has answered.");
		case Headline::Behind:
			return("The game is paused until they catch up.");
		case Headline::NotResponding:
			return("The game is paused until they answer.");
		case Headline::YouOffline:
			return("No other player has been heard from. The game is paused.");
		case Headline::Settling:
			return("The game is paused while the machines settle who leaves.");
	}
	return(std::string());
}


std::string ReconnectScreenClass::Outcome_Text(void) const
{
	if (Model.Stage == Phase::Settling) {
		char line[96];
		std::snprintf(line, sizeof(line), "%d of %d players have answered.", Model.Answered, Model.Needed);
		return(line);
	}
	switch (Model.Result) {
		case Outcome::CancelMatch:
			return("At zero the match is cancelled and you return to the menu.");
		case Outcome::WaitAgain:
			return("At zero the wait starts over.");
		case Outcome::DropPlayer:
			break;
	}
	if (Model.DropRow < 0 || Model.DropRow >= (int)Model.Rows.size()) {
		return("At zero the player furthest behind is dropped.");
	}
	Row const & row = Model.Rows[(size_t)Model.DropRow];
	std::string const name = Shell_From_Ansi(row.Name.c_str());
	switch (Model.Fate) {
		case BaseFate::Computer:
			return("At zero " + name + " is dropped and the computer takes over their base.");
		case BaseFate::Destroyed:
			return("At zero " + name + " is dropped and their base is destroyed.");
		case BaseFate::None:
			break;
	}
	return("At zero " + name + " is removed from the match.");
}


void ReconnectScreenClass::Render(ShellCanvasClass & canvas)
{
	bool const settling = Model.Stage == Phase::Settling;
	bool const bad = Model.Kind == Headline::NotResponding || Model.Kind == Headline::YouOffline;

	Panel(canvas, 0.0f, 0.0f, WIDTH, HEIGHT);
	Panel_Head(canvas, 0.0f, 0.0f, WIDTH, "NET", Model.Where == Situation::Start ? "WAITING FOR PLAYERS" : "CONNECTION PROBLEM", bad ? SHELL_RED : SHELL_AMBER);

	float const lx = 60.0f;
	float const lw = WIDTH - 120.0f;

	// What is wrong, in one line.
	float y = 104.0f;
	for (std::string const & line : Shell_Wrap(canvas, Headline_Text(canvas).c_str(), SHELL_FONT_DISPLAY, 54.0f, lw)) {
		canvas.Text(lx, y, line.c_str(), SHELL_FONT_DISPLAY, 54.0f, bad ? SHELL_RED : SHELL_AMBER, SHELL_ALIGN_LEFT, 0.04f);
		y += 72.0f;
	}
	Paragraph(canvas, lx, y + 4.0f, lw, Subline_Text(), SHELL_SOFT);

	// The players.
	float const listtop = 360.0f;
	float const rowh = 78.0f;
	float const xname = lx + 112.0f;
	float const xstate = lx + 860.0f;
	float const xheard = lx + 1120.0f;
	float const xsignal = lx + 1420.0f;
	float const xvotes = lx + 1560.0f;
	float const xact = lx + lw - 300.0f;
	canvas.Text(xname, listtop, "PLAYER", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(xstate, listtop, "STATE", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(xheard, listtop, "LAST HEARD", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(xsignal, listtop, "SIGNAL", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(xvotes, listtop, "REMOVE VOTES", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);

	float const listy = listtop + 36.0f;
	float const listh = rowh * 8.0f;
	canvas.Fill(lx, listy, lw, listh, SHELL_BLACK, 160);
	canvas.Frame(lx, listy, lw, listh, 2.0f, SHELL_RULE);

	for (size_t index = 0; index < Model.Rows.size() && index < 8; index++) {
		Row const & row = Model.Rows[index];
		float const ry = listy + index * rowh;
		if (row.NextToDrop && !settling) {
			canvas.Fill(lx + 2.0f, ry + 2.0f, lw - 4.0f, rowh - 4.0f, SHELL_RED, 36);
		}
		if (index > 0) {
			canvas.Fill(lx + 2.0f, ry, lw - 4.0f, 1.0f, SHELL_RULE);
		}

		unsigned ink = SHELL_GREEN;
		char const * state = "OK";
		int icon = SHELL_ICON_ONLINE;
		switch (row.State) {
			case Link::Self: state = "YOU"; break;
			case Link::Ready: state = "READY"; break;
			case Link::Waiting: state = "WAITING"; ink = SHELL_AMBER; icon = SHELL_ICON_BUSY; break;
			case Link::Good: break;
			case Link::Slow: state = "SLOW"; ink = SHELL_AMBER; icon = SHELL_ICON_WARNING; break;
			case Link::Silent: state = "NO ANSWER"; ink = SHELL_RED; icon = SHELL_ICON_OFFLINE; break;
		}

		unsigned swatch = SHELL_MUTED;
		if (row.Color >= 0 && row.Color < MAX_PLAYERS) {
			swatch = Shell_Colorref_To_RGB(PlayerColorTable[row.Color]);
		}
		canvas.Fill(lx + 24.0f, ry + rowh / 2.0f - 15.0f, 30.0f, 30.0f, swatch);
		Icon(canvas, icon, lx + 84.0f, ry + rowh / 2.0f, 13.0f, ink);

		std::string name = Fit(canvas, Shell_From_Ansi(row.Name.c_str()).c_str(), SHELL_FONT_BODY, 32.0f, 700.0f);
		canvas.Text(xname, ry + 8.0f, name.c_str(), SHELL_FONT_BODY, 32.0f, SHELL_WHITE);

		std::string tags;
		auto add_tag = [&](char const * tag) {
			if (!tags.empty()) tags += "  " SHELL_DOT "  ";
			tags += tag;
		};
		if (row.Host) add_tag("HOST");
		if (row.Observer) add_tag("OBSERVER");
		if (row.NextToDrop && !settling) add_tag("NEXT TO BE DROPPED");
		if (row.Local && row.Votes > 0) add_tag("VOTES AGAINST YOU");
		if (!tags.empty()) {
			canvas.Text(xname, ry + 48.0f, tags.c_str(), SHELL_FONT_MONO, 17.0f, row.NextToDrop ? SHELL_RED : SHELL_AMBER, SHELL_ALIGN_LEFT, 0.12f);
		}

		canvas.Text(xstate, ry + 26.0f, state, SHELL_FONT_MONO, 22.0f, ink, SHELL_ALIGN_LEFT, 0.14f);

		if (!row.Local) {
			char heard[32] = "NO SIGNAL";
			if (row.HeardSeconds == 0) {
				std::snprintf(heard, sizeof(heard), "JUST NOW");
			} else if (row.HeardSeconds > 0) {
				std::snprintf(heard, sizeof(heard), "%d S AGO", row.HeardSeconds);
			}
			canvas.Text(xheard, ry + 26.0f, heard, SHELL_FONT_MONO, 22.0f, ink, SHELL_ALIGN_LEFT, 0.14f);
		}
		Draw_Signal(canvas, xsignal, ry + 18.0f, row.Bars, ink);

		if (row.Votes > 0) {
			char votes[32];
			std::snprintf(votes, sizeof(votes), "%d OF %d", row.Votes, row.VotesNeeded);
			canvas.Text(xvotes, ry + 12.0f, votes, SHELL_FONT_MONO, 22.0f, SHELL_AMBER, SHELL_ALIGN_LEFT, 0.14f);
			std::string who;
			for (size_t voter = 0; voter < row.Voters.size(); voter++) {
				if (voter > 0) who += ", ";
				who += Shell_From_Ansi(row.Voters[voter].c_str());
			}
			std::string fitted = Fit(canvas, who.c_str(), SHELL_FONT_BODY, 22.0f, 400.0f);
			canvas.Text(xvotes, ry + 42.0f, fitted.c_str(), SHELL_FONT_BODY, 22.0f, SHELL_MUTED);
		}

		if (row.CanVote) {
			float const bx = xact;
			float const by = ry + 12.0f;
			Button(canvas, bx, by, 280.0f, rowh - 24.0f, "REMOVE", HIT_VOTE, (int)index, false);
			if (Focus == (int)index) {
				canvas.Frame(bx - 4.0f, by - 4.0f, 288.0f, rowh - 16.0f, 4.0f, SHELL_GREEN);
			}
		} else if (row.VotedByMe) {
			canvas.Text(xact + 280.0f, ry + 26.0f, "YOU VOTED", SHELL_FONT_MONO, 22.0f, SHELL_GREEN, SHELL_ALIGN_RIGHT, 0.14f);
		}
	}

	// The countdown to the automatic drop.
	float const cy = listy + listh + 36.0f;
	char label[96];
	if (settling) {
		std::snprintf(label, sizeof(label), "AGREEMENT TIMES OUT IN %d S", Model.SecondsLeft);
	} else if (Model.Result == Outcome::CancelMatch) {
		std::snprintf(label, sizeof(label), "GIVING UP IN %d S", Model.SecondsLeft);
	} else if (Model.Result == Outcome::WaitAgain) {
		std::snprintf(label, sizeof(label), "WAITS AGAIN IN %d S", Model.SecondsLeft);
	} else {
		std::snprintf(label, sizeof(label), "AUTOMATIC DROP IN %d S", Model.SecondsLeft);
	}
	canvas.Text(lx, cy, label, SHELL_FONT_MONO, 26.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.12f);
	float const bx = lx + 820.0f;
	float const bw = lw - 820.0f;
	float const left = std::clamp(Model.Left, 0.0f, 1.0f);
	canvas.Fill(bx, cy + 2.0f, bw, 24.0f, SHELL_RULE);
	canvas.Fill(bx, cy + 2.0f, std::max(6.0f, bw * left), 24.0f, left > 0.6f ? SHELL_GREEN : (left > 0.2f ? SHELL_AMBER : SHELL_RED));

	float py = Paragraph(canvas, lx, cy + 52.0f, lw, Outcome_Text(), SHELL_SOFT);

	if (Model.NobodyAnswers && Model.Stage == Phase::Waiting) {
		float const hy = py + 8.0f;
		canvas.Fill(lx, hy, lw, 92.0f, SHELL_AMBER, 28);
		canvas.Frame(lx, hy, lw, 92.0f, 2.0f, SHELL_AMBER);
		Icon(canvas, SHELL_ICON_WARNING, lx + 44.0f, hy + 46.0f, 17.0f, SHELL_AMBER);
		Paragraph(canvas, lx + 90.0f, hy + 12.0f, lw - 120.0f, Model.Where == Situation::Start
			? "Nobody has answered yet. If it stays like this, check your own connection first."
			: "Nobody is answering. Check your own connection first: it may be the one that dropped.", SHELL_WHITE, 28.0f);
	}

	// The way out.
	float const bh = 96.0f;
	float const by = HEIGHT - 44.0f - bh;
	Button(canvas, lx, by, 520.0f, bh, "LEAVE THE MATCH", HIT_LEAVE, 0, false);
	if (Focus == ITEM_LEAVE) {
		canvas.Frame(lx - 5.0f, by - 5.0f, 530.0f, bh + 10.0f, 4.0f, SHELL_GREEN);
	}
	bool voting = false;
	for (Row const & row : Model.Rows) {
		voting = voting || row.CanVote;
	}
	char const * help = voting
		? "Press REMOVE beside a player to vote to remove them. A player goes when every other player has voted for it."
		: (Model.Rows.size() > 1 ? "Votes to remove a player are not offered in this game." : "");
	Paragraph(canvas, lx + 580.0f, by + 4.0f, lw - 580.0f, help, SHELL_MUTED, 26.0f);
}


int ReconnectScreenClass::Click(int id, int arg, int)
{
	if (ClickButton != VK_LBUTTON) {
		return(-1);
	}
	if (id == HIT_LEAVE) {
		return(SHELL_RECONNECT_LEAVE);
	}
	if (id == HIT_VOTE && Can_Focus(arg)) {
		return(SHELL_RECONNECT_VOTE + arg);
	}
	return(-1);
}


int ReconnectScreenClass::Key(int code, int)
{
	std::vector<int> const items = Items();
	auto at = std::find(items.begin(), items.end(), Focus);
	switch (code) {
		case VK_DOWN:
		case VK_TAB:
			Focus = at == items.end() || at + 1 == items.end() ? items.front() : *(at + 1);
			break;
		case VK_UP:
			Focus = at == items.end() || at == items.begin() ? items.back() : *(at - 1);
			break;
		case VK_ESCAPE:
			Focus = ITEM_LEAVE;
			break;
		case VK_RETURN:
		case VK_SPACE:
			if (Focus == ITEM_LEAVE) {
				return(SHELL_RECONNECT_LEAVE);
			}
			if (Can_Focus(Focus)) {
				return(SHELL_RECONNECT_VOTE + Focus);
			}
			break;
	}
	return(-1);
}


ReconnectScreenClass * Screen = nullptr;

}	// namespace


bool Shell_Reconnect_Begin(void)
{
	if (Screen != nullptr) {
		return(true);
	}
	if (!Shell_Dialogs_Available()) {
		return(false);
	}
	Screen = new ReconnectScreenClass;
	Screen->Begin();
	return(true);
}


bool Shell_Reconnect_Is_Open(void)
{
	return(Screen != nullptr);
}


int Shell_Reconnect_Step(View const & view)
{
	if (Screen == nullptr) {
		return(SHELL_RECONNECT_NONE);
	}
	Screen->Update(view);
	int result = Screen->Step();
	return(result > 0 ? result : SHELL_RECONNECT_NONE);
}


void Shell_Reconnect_End(void)
{
	if (Screen == nullptr) {
		return;
	}
	Screen->End();
	delete Screen;
	Screen = nullptr;
}
