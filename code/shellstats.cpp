/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellstats.h"

#include "achievements.h"
#include "aiprofilectl.h"
#include "playstats.h"
#include "profile.h"
#include "shellachieve.h"
#include "shellcommander.h"
#include "shellmenu.h"
#include "shellholo.h"
#include "shellscreen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>


namespace {

unsigned const FACTION_GDI = SHELL_AMBER;
unsigned const FACTION_NOD = SHELL_RED;
unsigned const SHELL_SEPARATOR = 0x15181C;

// What a click or the wheel lands on.
enum StatsHitType {
	HIT_BACK = 1,
	HIT_TAB,
	HIT_MAPS,
	HIT_RECENT,
	HIT_ACHIEVEMENTS,
	HIT_COMMANDERS
};

// Each result has its own colour; the factions keep amber and red for themselves elsewhere,
// so a dropped connection is shown in blue rather than amber.
unsigned Result_Color(int result)
{
	switch (result) {
		case STATS_WIN: return(SHELL_GREEN);
		case STATS_LOSS: return(SHELL_RED);
		case STATS_ABORT: return(SHELL_MUTED);
	}
	return(SHELL_BLUE);
}


char const * Result_Label(int result)
{
	switch (result) {
		case STATS_WIN: return("WIN");
		case STATS_LOSS: return("LOSS");
		case STATS_ABORT: return("LEFT");
	}
	return("DROPPED");
}


std::string Number(long value)
{
	char digits[32];
	snprintf(digits, sizeof(digits), "%ld", value < 0 ? -value : value);
	std::string text = digits;
	for (int at = (int)text.size() - 3; at > 0; at -= 3) {
		text.insert((size_t)at, ",");
	}
	return(value < 0 ? "-" + text : text);
}


std::string Clock(int seconds)
{
	char text[32];
	if (seconds >= 3600) {
		snprintf(text, sizeof(text), "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
	} else {
		snprintf(text, sizeof(text), "%d:%02d", seconds / 60, seconds % 60);
	}
	return(text);
}


// A long span of play, in hours and minutes.
std::string Hours(int seconds)
{
	char text[32];
	if (seconds >= 3600) {
		snprintf(text, sizeof(text), "%dH %02dM", seconds / 3600, seconds / 60 % 60);
	} else {
		snprintf(text, sizeof(text), "%dM %02dS", seconds / 60, seconds % 60);
	}
	return(text);
}


std::string Percent(int rate)
{
	if (rate < 0) return(SHELL_EN_DASH);
	char text[16];
	snprintf(text, sizeof(text), "%d%%", rate);
	return(text);
}


std::string Streak(int streak)
{
	if (streak == 0) return(SHELL_EN_DASH);
	char text[16];
	snprintf(text, sizeof(text), "%c%d", streak > 0 ? 'W' : 'L', std::abs(streak));
	return(text);
}


class StatsScreenClass : public ShellScreenClass
{
	public:
		StatsScreenClass(void) :
			Stats(),
			HasData(false),
			Tab(STATS_ALL),
			MapScroll(0),
			RecentScroll(0),
			MapRows(1),
			RecentRows(1)
		{
			HasData = Play_Stats_Load(Stats);
			// Opened from the holotable menu, it is drawn on the holotable (queue/w2/holopages-2520.md, part 2).
			Use_Holotable();
		}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual int Abandoned(void) override {return(0);}
		virtual void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_EARTH, Holo_Page_Theme(), 0.48f);
			holo.Add_Page();
			PageMarquees.Pass();
		}

	private:
		void Select_Tab(int tab);
		std::vector<PlayStatsMatchType> Matches(void) const;

		int Render_Tabs(ShellCanvasClass & canvas, float y);
		void Render_Readouts(ShellCanvasClass & canvas, float y, float h);
		void Render_Results(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Ledger(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Chart(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Maps(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Campaigns(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Recent(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Tooltip(ShellCanvasClass & canvas, float x, float y, char const * key);
		void Empty(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * text);

		PlayStatsType Stats;
		bool HasData;
		int Tab;
		int MapScroll;
		int RecentScroll;
		int MapRows;
		int RecentRows;
};


void StatsScreenClass::Select_Tab(int tab)
{
	tab = std::clamp(tab, 0, STATS_CATEGORY_COUNT - 1);
	if (tab != Tab) {
		Tab = tab;
		MapScroll = 0;
		RecentScroll = 0;
	}
}


std::vector<PlayStatsMatchType> StatsScreenClass::Matches(void) const
{
	std::vector<PlayStatsMatchType> matches;
	for (PlayStatsMatchType const & match : Stats.History) {
		if (Tab == STATS_ALL || match.Category == Tab) matches.push_back(match);
	}
	return(matches);
}


int StatsScreenClass::Click(int id, int arg, int)
{
	switch (id) {
		case HIT_BACK:
			return(0);
		case HIT_TAB:
			Select_Tab(arg);
			return(-1);
		case HIT_ACHIEVEMENTS:
			Shell_Achievements_Screen();
			Redraw();
			return(-1);
		case HIT_COMMANDERS:
			Shell_Commander_Dossier_Screen();
			Redraw();
			return(-1);
	}
	return(-1);
}


int StatsScreenClass::Key(int code, int)
{
	switch (code) {
		case VK_ESCAPE:
		case VK_BACK:
			return(0);
		case VK_LEFT:
			Select_Tab(Tab == 0 ? STATS_CATEGORY_COUNT - 1 : Tab - 1);
			return(-1);
		case VK_RIGHT:
		case VK_TAB:
			Select_Tab((Tab + 1) % STATS_CATEGORY_COUNT);
			return(-1);
		case VK_UP:
			RecentScroll = std::max(0, RecentScroll - 1);
			return(-1);
		case VK_DOWN:
			RecentScroll = std::min(std::max(0, (int)Matches().size() - RecentRows), RecentScroll + 1);
			return(-1);
		case 'A':
			Shell_Achievements_Screen();
			Redraw();
			return(-1);
		case 'C':
			Shell_Commander_Dossier_Screen();
			Redraw();
			return(-1);
	}
	if (code >= '1' && code < '1' + STATS_CATEGORY_COUNT) {
		Select_Tab(code - '1');
	}
	return(-1);
}


void StatsScreenClass::Wheel(int id, int, int steps)
{
	if (id == HIT_MAPS) {
		int count = (int)Stats.Maps[Tab].size();
		MapScroll = std::clamp(MapScroll - steps, 0, std::max(0, count - MapRows));
	} else if (id == HIT_RECENT) {
		int count = (int)Matches().size();
		RecentScroll = std::clamp(RecentScroll - steps, 0, std::max(0, count - RecentRows));
	}
}


void StatsScreenClass::Empty(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * text)
{
	canvas.Text(x + w / 2.0f, y + h / 2.0f - 14.0f, text, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
}


void StatsScreenClass::Render_Tooltip(ShellCanvasClass & canvas, float x, float y, char const * key)
{
	float label = canvas.Measure("HOTKEY", SHELL_FONT_MONO, 22.0f, 0.12f);
	float keyw = std::max(52.0f, canvas.Measure(key, SHELL_FONT_MONO, 24.0f) + 28.0f);
	float width = 18.0f + label + 16.0f + keyw + 18.0f;
	x = std::min(x, SHELL_DESIGN_WIDTH - SHELL_MARGIN - width);
	Shell_Popup_Ground(canvas, x, y, width, 64.0f);
	canvas.Text(x + 18.0f, y + 20.0f, "HOTKEY", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
	canvas.Text(x + 18.0f + label + 16.0f + keyw / 2.0f, y + 18.0f, key, SHELL_FONT_MONO, 24.0f, SHELL_WHITE, SHELL_ALIGN_CENTER);
}


void StatsScreenClass::Render(ShellCanvasClass & canvas)
{
	PlayStatsTotalsType const & all = Stats.Totals[STATS_ALL];
	std::string profile = Shell_Upper(Shell_From_Ansi(Profiles.Name().c_str()).c_str());
	std::string last = all.LastPlayed.empty() ? std::string(SHELL_EN_DASH) : all.LastPlayed.substr(0, 10);
	Achievements_Refresh();
	char medals[32];
	snprintf(medals, sizeof(medals), "%d / %d", Achievements_Unlocked_Count(), Achievements_Count());
	AIProfile::Dossier dossier;
	AIProfileControl::Load_Dossier(dossier);
	char cmd_count[32];
	snprintf(cmd_count, sizeof(cmd_count), "%d SEEN", dossier.Overall.Matches);
	Header(canvas, "SERVICE RECORD", "", {
		{"PROFILE", profile, SHELL_WHITE, SHELL_BLACK, SHELL_ICON_PERSON},
		{"LAST ACTIVE", last, SHELL_PANEL2, SHELL_WHITE},
		{"COMMANDERS", cmd_count, SHELL_PANEL2, SHELL_WHITE, SHELL_ICON_NONE, HIT_COMMANDERS},
		{"ACHIEVEMENTS", medals, SHELL_PANEL2, SHELL_WHITE, SHELL_ICON_NONE, HIT_ACHIEVEMENTS},
	});

	int hovered = Render_Tabs(canvas, 320.0f);
	Render_Readouts(canvas, 454.0f, 230.0f);

	float top = 708.0f;
	float bottom = 1900.0f;
	float gap = 24.0f;
	float ax = SHELL_MARGIN;
	float aw = 1080.0f;
	float bx = ax + aw + gap;
	float bw = 1260.0f;
	float cx = bx + bw + gap;
	float cw = SHELL_MARGIN + SHELL_CONTENT_W - cx;
	float upper = 560.0f;
	float lower = bottom - top - upper - gap;

	Render_Results(canvas, ax, top, aw, upper);
	Render_Ledger(canvas, ax, top + upper + gap, aw, lower);
	Render_Chart(canvas, bx, top, bw, upper);
	if (Tab == STATS_CAMPAIGN) {
		Render_Campaigns(canvas, bx, top + upper + gap, bw, lower);
	} else {
		Render_Maps(canvas, bx, top + upper + gap, bw, lower);
	}
	Render_Recent(canvas, cx, top, cw, bottom - top);

	// The way out.
	bool const holo = Holo_Drawing(canvas);
	float const by = SHELL_FOOT_Y;
	float const rightx = SHELL_MARGIN + SHELL_CONTENT_W - 560.0f;
	float const backx = holo ? SHELL_MARGIN : rightx;
	Button(canvas, backx, by, 560.0f, SHELL_FOOT_H, "BACK", HIT_BACK, 0, !holo);
	if (holo) {
		Button(canvas, rightx, by, 560.0f, SHELL_FOOT_H, "ACHIEVEMENTS", HIT_ACHIEVEMENTS, 0, false);
		Button(canvas, rightx - 584.0f, by, 560.0f, SHELL_FOOT_H, "COMMANDERS", HIT_COMMANDERS, 0, false);
	} else {
		Button(canvas, rightx - 584.0f, by, 560.0f, SHELL_FOOT_H, "ACHIEVEMENTS [A]", HIT_ACHIEVEMENTS, 0, false);
		Button(canvas, rightx - 1168.0f, by, 560.0f, SHELL_FOOT_H, "COMMANDERS [C]", HIT_COMMANDERS, 0, false);
		canvas.Text(SHELL_MARGIN, by + 34.0f, "RECORD.INI " SHELL_DOT " SAVED AT THE END OF EVERY GAME",
			SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.12f);
	}

	// Hotkeys are shown as tooltips, drawn last so nothing covers them.
	if (hovered >= 0) {
		float gap = 12.0f;
		float w = (SHELL_CONTENT_W - gap * (STATS_CATEGORY_COUNT - 1)) / STATS_CATEGORY_COUNT;
		char key[2] = {(char)('1' + hovered), '\0'};
		Render_Tooltip(canvas, SHELL_MARGIN + hovered * (w + gap) + w - 340.0f, 320.0f + 110.0f - 20.0f, key);
	}
	if (Is_Hover(HIT_BACK, 0)) {
		Render_Tooltip(canvas, backx + 120.0f, by - 76.0f, "ESC");
	}
}


/// <returns>The tab under the mouse, or -1.</returns>
int StatsScreenClass::Render_Tabs(ShellCanvasClass & canvas, float y)
{
	float gap = 12.0f;
	float h = 110.0f;
	float w = (SHELL_CONTENT_W - gap * (STATS_CATEGORY_COUNT - 1)) / STATS_CATEGORY_COUNT;
	int hovered = -1;
	for (int tab = 0; tab < STATS_CATEGORY_COUNT; tab++) {
		float x = SHELL_MARGIN + tab * (w + gap);
		bool selected = tab == Tab;
		bool hover = Is_Hover(HIT_TAB, tab);
		if (hover) hovered = tab;
		unsigned ink = SHELL_WHITE;
		unsigned soft = SHELL_MUTED;
		if (selected) {
			// The chosen tab's block is the focus mark (item 9).
			ShellFocusInkType const mark = Shell_Focus(canvas, x, y, w, h);
			ink = mark.Ink;
			soft = mark.InkSoft;
		} else {
			Shell_Quiet_Ground(canvas, x, y, w, h, hover);
		}

		if (Holo_Drawing(canvas)) {
			static int const _inst[5] = {5, 4, 17, 18, 6};	// record, crest, lan, world, laurel
			int const slot = _inst[std::clamp(tab, 0, 4)];
			float const sx = (float)((slot % 8) * 128);
			float const sy = (float)((slot / 8) * 128);
			canvas.Draw_Image_Slice_Mask("MENU_INSTRUMENTS.PNG", sx, sy, 128.0f, 128.0f, x + 22.0f, y + 48.0f, 36.0f, 36.0f, selected ? SHELL_WHITE : (hover ? SHELL_SOFT : SHELL_MUTED), 235);
			canvas.Text(x + 68.0f, y + 54.0f, Play_Stats_Category_Name(tab), SHELL_FONT_DISPLAY, 32.0f, ink, SHELL_ALIGN_LEFT, 0.08f);
		} else {
			canvas.Text(x + 28.0f, y + 54.0f, Play_Stats_Category_Name(tab), SHELL_FONT_DISPLAY, 34.0f, ink, SHELL_ALIGN_LEFT, 0.1f);
		}

		PlayStatsTotalsType const & totals = Stats.Totals[tab];
		std::string games = totals.Played == 1 ? std::string("1 GAME") : Number(totals.Played) + " GAMES";
		canvas.Text(x + w - 28.0f, y + 22.0f, games.c_str(), SHELL_FONT_MONO, 22.0f, soft, SHELL_ALIGN_RIGHT, 0.1f);
		if (totals.Played > 0) {
			// A thin gauge of the category's wins along the foot of the tab.
			float share = (float)totals.Wins / totals.Played;
			Shell_Quiet_Ground(canvas, x, y + h - 8.0f, w, 8.0f, true);
			canvas.Fill(x, y + h - 8.0f, w * share, 8.0f, SHELL_GREEN);
		}
		Hit(x, y, w, h, HIT_TAB, tab);
	}
	return(hovered);
}


void StatsScreenClass::Render_Readouts(ShellCanvasClass & canvas, float y, float h)
{
	PlayStatsTotalsType const & totals = Stats.Totals[Tab];
	bool any = totals.Played > 0;
	int decided = totals.Wins + totals.Losses;

	char line[96];
	struct ReadoutType {
		char const * Label;
		std::string Value;
		std::string Sub;
		unsigned Accent;
	};
	std::vector<ReadoutType> readouts;

	readouts.push_back({"GAMES PLAYED", Number(totals.Played), any ? std::string("LAST ") + totals.LastPlayed.substr(0, 10) : std::string("NONE ON RECORD"), SHELL_WHITE});

	snprintf(line, sizeof(line), "OF %d DECIDED", decided);
	readouts.push_back({"WIN RATE", Percent(totals.Win_Rate()), decided > 0 ? std::string(line) : std::string("NO RESULTS YET"), SHELL_GREEN});

	snprintf(line, sizeof(line), "%d " SHELL_EN_DASH " %d", totals.Wins, totals.Losses);
	std::string record = line;
	snprintf(line, sizeof(line), "%d LEFT " SHELL_DOT " %d DROPPED", totals.Aborts, totals.Disconnects);
	readouts.push_back({"WINS " SHELL_EN_DASH " LOSSES", record, line, SHELL_WHITE});

	std::string average = any ? "AVERAGE " + Clock(totals.Seconds / totals.Played) : std::string(SHELL_EN_DASH);
	readouts.push_back({"TIME IN COMMAND", any ? Hours(totals.Seconds) : std::string(SHELL_EN_DASH), average, SHELL_WHITE});

	readouts.push_back({"LONGEST GAME", any ? Clock(totals.Longest) : std::string(SHELL_EN_DASH), any ? std::string("HOURS:MINUTES:SECONDS") : std::string(SHELL_EN_DASH), SHELL_WHITE});

	snprintf(line, sizeof(line), "BEST W%d " SHELL_DOT " WORST L%d", totals.BestStreak, totals.WorstStreak);
	readouts.push_back({"CURRENT STREAK", Streak(totals.Streak), any ? std::string(line) : std::string(SHELL_EN_DASH),
		totals.Streak > 0 ? SHELL_GREEN : (totals.Streak < 0 ? SHELL_RED : SHELL_WHITE)});

	float gap = 12.0f;
	float w = (SHELL_CONTENT_W - gap * (readouts.size() - 1)) / readouts.size();
	float x = SHELL_MARGIN;
	for (ReadoutType const & readout : readouts) {
		Panel(canvas, x, y, w, h);
		canvas.Fill(x, y, 6.0f, h, any ? readout.Accent : SHELL_RULE);
		canvas.Text(x + 32.0f, y + 26.0f, readout.Label, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		float size = 64.0f;
		while (size > 30.0f && canvas.Measure(readout.Value.c_str(), SHELL_FONT_DISPLAY, size) > w - 64.0f) size -= 2.0f;
		canvas.Text(x + 32.0f, y + 74.0f, readout.Value.c_str(), SHELL_FONT_DISPLAY, size, any ? SHELL_WHITE : SHELL_RULE2);
		Fit_Line(canvas, x + 32.0f, y + h - 50.0f, w - 64.0f, readout.Sub.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
		x += w + gap;
	}
}


void StatsScreenClass::Render_Results(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "RES", "RESULTS", SHELL_GREEN);
	PlayStatsTotalsType const & totals = Stats.Totals[Tab];

	// Every game as one bar, split by how it ended.
	float bx = x + 32.0f;
	float bw = w - 64.0f;
	float by = top + 36.0f;
	float bh = 48.0f;
	int counts[STATS_RESULT_COUNT] = {totals.Wins, totals.Losses, totals.Aborts, totals.Disconnects};
	int total = std::max(totals.Played, 1);
	canvas.Fill(bx, by, bw, bh, SHELL_BLACK);
	if (totals.Played > 0) {
		float at = bx;
		for (int result = 0; result < STATS_RESULT_COUNT; result++) {
			float part = bw * counts[result] / total;
			if (part > 0.0f) {
				canvas.Fill(at, by, part, bh, Result_Color(result));
				at += part;
			}
		}
	} else {
		canvas.Text(bx + bw / 2.0f, by + 12.0f, "NO GAMES RECORDED", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
	}

	static char const * const _labels[STATS_RESULT_COUNT] = {"VICTORIES", "DEFEATS", "LEFT THE GAME", "CONNECTION LOST"};
	float ry = top + 112.0f;
	for (int result = 0; result < STATS_RESULT_COUNT; result++) {
		canvas.Fill(bx, ry + 8.0f, 20.0f, 20.0f, Result_Color(result));
		canvas.Text(bx + 44.0f, ry + 2.0f, _labels[result], SHELL_FONT_MONO, 24.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.1f);
		canvas.Text(bx + bw - 140.0f, ry, Number(counts[result]).c_str(), SHELL_FONT_DISPLAY, 30.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		canvas.Text(bx + bw, ry + 2.0f, totals.Played > 0 ? Percent((counts[result] * 100 + total / 2) / total).c_str() : SHELL_EN_DASH,
			SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT);
		ry += 50.0f;
	}

	// The side split: the only place the faction colours appear.
	float sy = top + 322.0f;
	Shell_Row_Rule(canvas, bx, sy - 12.0f, bw);
	canvas.Text(bx, sy, "SIDE PLAYED", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	struct {
		char const * Name;
		int Played;
		int Wins;
		unsigned Color;
	} sides[] = {
		{"GDI", totals.AsGDI, totals.WinsGDI, FACTION_GDI},
		{"NOD", totals.AsNod, totals.WinsNod, FACTION_NOD},
	};
	float lane = bw - 140.0f - 420.0f;
	sy += 38.0f;
	for (auto const & side : sides) {
		canvas.Text(bx, sy, side.Name, SHELL_FONT_DISPLAY, 28.0f, side.Played > 0 ? side.Color : SHELL_RULE2, SHELL_ALIGN_LEFT, 0.1f);
		float lx = bx + 140.0f;
		canvas.Fill(lx, sy + 12.0f, lane, 18.0f, SHELL_BLACK);
		if (totals.Played > 0) {
			canvas.Fill(lx, sy + 12.0f, lane * side.Played / total, 18.0f, side.Color, 110);
			canvas.Fill(lx, sy + 12.0f, lane * side.Wins / total, 18.0f, side.Color);
		}
		char text[64];
		if (side.Played > 0) {
			snprintf(text, sizeof(text), "%d GAMES " SHELL_DOT " %d%% WON", side.Played, (side.Wins * 100 + side.Played / 2) / side.Played);
		} else {
			snprintf(text, sizeof(text), "NOT PLAYED");
		}
		canvas.Text(bx + bw, sy + 4.0f, text, SHELL_FONT_MONO, 22.0f, side.Played > 0 ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.08f);
		sy += 58.0f;
	}
}


void StatsScreenClass::Render_Ledger(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "LDG", "COMBAT LEDGER", SHELL_WHITE);
	PlayStatsTotalsType const & totals = Stats.Totals[Tab];
	bool any = totals.Played > 0;
	bool built = totals.Tracked > 0;

	float lx = x + 32.0f;
	float c1 = x + 470.0f;
	float c2 = x + 730.0f;
	float c3 = x + w - 32.0f;
	float ry = top + 28.0f;
	canvas.Text(c1, ry, "BUILT", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	canvas.Text(c2, ry, "DESTROYED", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	canvas.Text(c3, ry, "LOST", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	ry += 44.0f;

	auto value = [&](int number, bool known) -> std::string {
		return(any && known ? Number(number) : std::string(SHELL_EN_DASH));
	};
	struct {
		char const * Label;
		int Built;
		int Destroyed;
		int Lost;
	} rows[] = {
		{"UNITS", totals.UnitsBuilt, totals.UnitsKilled, totals.UnitsLost},
		{"STRUCTURES", totals.StructuresBuilt, totals.StructuresDestroyed, totals.StructuresLost},
	};
	for (auto const & row : rows) {
		if (&row != &rows[0]) Shell_Row_Rule(canvas, lx, ry - 4.0f, w - 64.0f);
		canvas.Text(lx, ry + 16.0f, row.Label, SHELL_FONT_MONO, 24.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(c1, ry + 10.0f, value(row.Built, built).c_str(), SHELL_FONT_DISPLAY, 36.0f, any && built ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		canvas.Text(c2, ry + 10.0f, value(row.Destroyed, true).c_str(), SHELL_FONT_DISPLAY, 36.0f, any ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		canvas.Text(c3, ry + 10.0f, value(row.Lost, true).c_str(), SHELL_FONT_DISPLAY, 36.0f, any ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		ry += 84.0f;
	}

	Shell_Row_Rule(canvas, lx, ry - 4.0f, w - 64.0f);
	ry += 20.0f;

	char ratio[32];
	int losses = totals.UnitsLost + totals.StructuresLost;
	int kills = totals.UnitsKilled + totals.StructuresDestroyed;
	if (!any) {
		snprintf(ratio, sizeof(ratio), SHELL_EN_DASH);
	} else if (losses > 0) {
		snprintf(ratio, sizeof(ratio), "%.2f", kills / (double)losses);
	} else {
		snprintf(ratio, sizeof(ratio), "%d : 0", kills);
	}
	struct {
		char const * Label;
		std::string Value;
	} figures[] = {
		{"CREDITS HARVESTED", any ? Number(totals.Harvested) : std::string(SHELL_EN_DASH)},
		{"CREDITS SPENT", any ? Number(totals.Spent) : std::string(SHELL_EN_DASH)},
		{"DESTROYED PER LOSS", ratio},
	};
	for (auto const & figure : figures) {
		canvas.Text(lx, ry + 6.0f, figure.Label, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(c3, ry, figure.Value.c_str(), SHELL_FONT_MONO, 30.0f, any ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		ry += 54.0f;
	}

	if (any && totals.Tracked < totals.Played) {
		char note[96];
		snprintf(note, sizeof(note), "UNITS AND STRUCTURES BUILT COUNTED IN %d OF %d GAMES", totals.Tracked, totals.Played);
		Fit_Line(canvas, lx, y + h - 50.0f, w - 64.0f, note, SHELL_FONT_MONO, 20.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.1f);
	}
}


/// <summary>
/// The recent games of the category, oldest at the left: a bar for each, as long as the game
/// ran and in the colour of its result, under a line of the running win rate.
/// </summary>
void StatsScreenClass::Render_Chart(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	Panel_Head(canvas, x, y, w, "TRD", "RESULTS OVER TIME", SHELL_BLUE);

	// The key, right-aligned in the head.
	float kx = x + w - 28.0f;
	kx -= canvas.Text(kx, y + 24.0f, "WIN RATE", SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT) + 12.0f;
	canvas.Fill(kx - 28.0f, y + 33.0f, 28.0f, 4.0f, SHELL_WHITE);
	kx -= 28.0f + 32.0f;
	for (int result = STATS_RESULT_COUNT - 1; result >= 0; result--) {
		kx -= canvas.Text(kx, y + 24.0f, Result_Label(result), SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT) + 10.0f;
		canvas.Fill(kx - 16.0f, y + 28.0f, 16.0f, 16.0f, Result_Color(result));
		kx -= 16.0f + 26.0f;
	}

	float gx = x + 120.0f;
	float gw = w - 120.0f - 110.0f;
	float gy = y + 70.0f + 50.0f;
	float gh = h - 70.0f - 50.0f - 80.0f;

	std::vector<PlayStatsMatchType> matches = Matches();
	int const shown = std::min((int)matches.size(), 30);

	int longest = 60;
	for (int index = 0; index < shown; index++) longest = std::max(longest, matches[index].Seconds);
	// A round top for the time scale, in minutes: 1, 2 or 5 times a power of ten, split in four.
	int minutes = (longest + 59) / 60;
	int step = 1;
	while (step * 4 < minutes) {
		if (step * 2 * 4 >= minutes) { step *= 2; break; }
		if (step * 5 * 4 >= minutes) { step *= 5; break; }
		step *= 10;
	}
	float topminutes = step * 4.0f;

	for (int line = 0; line <= 4; line++) {
		float ly = gy + gh - gh * line / 4.0f;
		canvas.Fill(gx, ly - 1.0f, gw, 2.0f, 0x1A1E23);
		char text[16];
		snprintf(text, sizeof(text), "%dM", step * line);
		canvas.Text(gx - 22.0f, ly - 14.0f, text, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT);
		snprintf(text, sizeof(text), "%d%%", line * 25);
		canvas.Text(gx + gw + 22.0f, ly - 14.0f, text, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT);
	}
	canvas.Text(gx, gy + gh + 22.0f, "OLDER", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(gx + gw, gy + gh + 22.0f, "LATEST", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);

	if (shown == 0) {
		Empty(canvas, gx, gy, gw, gh, "NO GAMES RECORDED IN THIS CATEGORY");
		return;
	}
	char count[48];
	snprintf(count, sizeof(count), "LAST %d GAMES", shown);
	canvas.Text(gx + gw / 2.0f, gy + gh + 22.0f, count, SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_CENTER, 0.14f);

	float slot = gw / 30.0f;
	float barw = std::max(slot * 0.62f, 6.0f);
	float start = gx + gw - slot * shown;
	std::vector<float> points;
	int wins = 0;
	int decided = 0;
	int hover_idx = -1;
	float hover_cx = 0.0f;
	float hover_top = 0.0f;
	for (int index = 0; index < shown; index++) {
		PlayStatsMatchType const & match = matches[shown - 1 - index];
		float cx = start + slot * index + slot / 2.0f;
		float bar = std::max(gh * std::min(1.0f, match.Seconds / 60.0f / topminutes), 4.0f);
		float const bx0 = cx - barw / 2.0f;
		float const by0 = gy + gh - bar;
		bool const over = (MouseX >= bx0 - 4.0f && MouseX <= bx0 + barw + 4.0f && MouseY >= gy && MouseY <= gy + gh);
		if (over) {
			hover_idx = index;
			hover_cx = cx;
			hover_top = by0;
		}
		canvas.Fill(bx0, by0, barw, bar, Result_Color(match.Result), over ? 255 : (match.Result == STATS_ABORT ? 160 : 225));
		if (match.Result == STATS_WIN || match.Result == STATS_LOSS) {
			decided++;
			if (match.Result == STATS_WIN) wins++;
		}
		if (decided > 0) {
			points.push_back(cx);
			points.push_back(gy + gh - gh * wins / (float)decided);
		}
	}
	if (points.size() >= 4) {
		canvas.Polyline(points.data(), (int)points.size() / 2, 4.0f, SHELL_WHITE);
	}
	if (points.size() >= 2) {
		canvas.Ellipse(points[points.size() - 2], points.back(), 9.0f, 9.0f, SHELL_WHITE);
	}
	if (hover_idx >= 0) {
		PlayStatsMatchType const & hm = matches[shown - 1 - hover_idx];
		char tip[96];
		snprintf(tip, sizeof(tip), "%s " SHELL_DOT " %s", Result_Label(hm.Result), Clock(hm.Seconds).c_str());
		float const tw = canvas.Measure(tip, SHELL_FONT_MONO, 20.0f, 0.08f) + 28.0f;
		float const tx = std::clamp(hover_cx - tw * 0.5f, gx, gx + gw - tw);
		float const ty = std::max(gy - 48.0f, hover_top - 52.0f);
		Shell_Popup_Ground(canvas, tx, ty, tw, 40.0f);
		canvas.Text(tx + tw * 0.5f, ty + 9.0f, tip, SHELL_FONT_MONO, 20.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.08f);
	}
}


void StatsScreenClass::Render_Maps(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "MAP", "BY MAP", SHELL_SOFT);
	std::vector<PlayStatsMapType> const & maps = Stats.Maps[Tab];

	float lx = x + 32.0f;
	float cplayed = x + w - 520.0f;
	float crecord = x + w - 330.0f;
	float crate = x + w - 190.0f;
	float ctime = x + w - 32.0f;
	float hy = top + 22.0f;
	canvas.Text(lx, hy, "MAP", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(cplayed, hy, "PLAYED", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	canvas.Text(crecord, hy, "W" SHELL_EN_DASH "L", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	canvas.Text(crate, hy, "WIN", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	canvas.Text(ctime, hy, "TIME", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);

	float listy = hy + 44.0f;
	float rowh = 62.0f;
	MapRows = std::max(1, (int)((y + h - 20.0f - listy) / rowh));
	MapScroll = std::clamp(MapScroll, 0, std::max(0, (int)maps.size() - MapRows));
	Hit(x, listy, w, MapRows * rowh, HIT_MAPS, 0);

	if (maps.empty()) {
		Empty(canvas, x, listy, w, MapRows * rowh, "NO MAPS PLAYED YET");
		return;
	}

	for (int row = 0; row < MapRows && MapScroll + row < (int)maps.size(); row++) {
		int index = MapScroll + row;
		PlayStatsMapType const & map = maps[index];
		float ry = listy + row * rowh;
		if (row > 0) Shell_Row_Rule(canvas, lx, ry, w - 64.0f);
		bool favourite = index == 0 && map.Played > 1;
		float namew = cplayed - 140.0f - lx;
		float tagw = 0.0f;
		if (favourite) {
			tagw = canvas.Measure("FAVOURITE", SHELL_FONT_MONO, 18.0f, 0.12f) + 24.0f;
			namew -= tagw + 16.0f;
		}
		float tw = Fit_Line(canvas, lx, ry + 14.0f, namew, Shell_Upper(Shell_From_Ansi(map.Name.c_str()).c_str()).c_str(), SHELL_FONT_BODY_BOLD, 28.0f, SHELL_WHITE);
		if (favourite) {
			canvas.Fill(lx + tw + 16.0f, ry + 14.0f, tagw, 34.0f, SHELL_WHITE);
			canvas.Text(lx + tw + 16.0f + tagw / 2.0f, ry + 20.0f, "FAVOURITE", SHELL_FONT_MONO, 18.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);
		}
		char text[32];
		canvas.Text(cplayed, ry + 16.0f, Number(map.Played).c_str(), SHELL_FONT_MONO, 26.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		snprintf(text, sizeof(text), "%d" SHELL_EN_DASH "%d", map.Wins, map.Losses);
		canvas.Text(crecord, ry + 16.0f, text, SHELL_FONT_MONO, 26.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT);
		int decided = map.Wins + map.Losses;
		canvas.Text(crate, ry + 16.0f, Percent(decided > 0 ? (map.Wins * 100 + decided / 2) / decided : -1).c_str(), SHELL_FONT_MONO, 26.0f,
			decided > 0 && map.Wins * 2 >= decided ? SHELL_GREEN : SHELL_SOFT, SHELL_ALIGN_RIGHT);
		canvas.Text(ctime, ry + 16.0f, Hours(map.Seconds).c_str(), SHELL_FONT_MONO, 26.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT);
	}

	if ((int)maps.size() > MapRows) {
		char more[48];
		snprintf(more, sizeof(more), "%d" SHELL_EN_DASH "%d OF %d", MapScroll + 1, std::min(MapScroll + MapRows, (int)maps.size()), (int)maps.size());
		canvas.Text(x + w - 28.0f, y + 24.0f, more, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
	}
}


void StatsScreenClass::Render_Campaigns(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "CAM", "CAMPAIGNS", SHELL_SOFT);

	float lx = x + 32.0f;
	float cwon = x + 560.0f;
	float clost = x + 700.0f;
	float ctime = x + 900.0f;
	float cbest = x + w - 32.0f;
	float hy = top + 22.0f;
	canvas.Text(lx, hy, "CAMPAIGN", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(cwon, hy, "WON", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	canvas.Text(clost, hy, "LOST", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	canvas.Text(ctime, hy, "TIME", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	canvas.Text(cbest, hy, "BEST MISSION", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);

	float ry = hy + 44.0f;
	float rowh = 84.0f;
	for (int campaign = 0; campaign < STATS_CAMPAIGN_COUNT; campaign++) {
		PlayStatsCampaignRecordType const & record = Stats.Campaigns[campaign];
		bool nod = campaign == STATS_CAMPAIGN_NOD || campaign == STATS_CAMPAIGN_FS_NOD;
		bool played = record.Won + record.Lost > 0 || record.Seconds > 0;
		if (campaign > 0) Shell_Row_Rule(canvas, lx, ry, w - 64.0f);
		canvas.Fill(lx, ry + 20.0f, 10.0f, rowh - 40.0f, played ? (nod ? FACTION_NOD : FACTION_GDI) : SHELL_RULE);
		canvas.Text(lx + 30.0f, ry + 16.0f, Play_Stats_Campaign_Name(campaign), SHELL_FONT_DISPLAY, 28.0f, played ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_LEFT, 0.08f);
		std::string detail = record.LastDifficulty >= 0 ? std::string("LAST ON ") + Play_Stats_Difficulty_Name(record.LastDifficulty) : std::string(played ? "" : "NOT PLAYED");
		canvas.Text(lx + 30.0f, ry + 52.0f, detail.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(cwon, ry + 24.0f, played ? Number(record.Won).c_str() : SHELL_EN_DASH, SHELL_FONT_MONO, 28.0f, played ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		canvas.Text(clost, ry + 24.0f, played ? Number(record.Lost).c_str() : SHELL_EN_DASH, SHELL_FONT_MONO, 28.0f, played ? SHELL_SOFT : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		canvas.Text(ctime, ry + 24.0f, played ? Hours(record.Seconds).c_str() : SHELL_EN_DASH, SHELL_FONT_MONO, 28.0f, played ? SHELL_SOFT : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		if (record.BestSeconds > 0) {
			canvas.Text(cbest, ry + 12.0f, Clock(record.BestSeconds).c_str(), SHELL_FONT_MONO, 28.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
			Fit_Line(canvas, cbest, ry + 50.0f, cbest - ctime - 60.0f, Shell_Upper(Shell_From_Ansi(record.BestMission.c_str()).c_str()).c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.08f);
		} else {
			canvas.Text(cbest, ry + 24.0f, SHELL_EN_DASH, SHELL_FONT_MONO, 28.0f, SHELL_RULE2, SHELL_ALIGN_RIGHT);
		}
		ry += rowh;
	}

	Shell_Row_Rule(canvas, lx, ry, w - 64.0f);
	ry += 26.0f;
	canvas.Text(lx, ry, "MISSIONS WON BY DIFFICULTY", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	ry += 40.0f;
	int most = std::max({Stats.CampaignWinsByDifficulty[0], Stats.CampaignWinsByDifficulty[1], Stats.CampaignWinsByDifficulty[2], 1});
	float colw = (w - 64.0f - 48.0f) / 3.0f;
	for (int difficulty = 0; difficulty < 3; difficulty++) {
		float dx = lx + difficulty * (colw + 24.0f);
		int wins = Stats.CampaignWinsByDifficulty[difficulty];
		canvas.Text(dx, ry, Play_Stats_Difficulty_Name(difficulty), SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(dx + colw, ry - 4.0f, Number(wins).c_str(), SHELL_FONT_DISPLAY, 30.0f, wins > 0 ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		canvas.Fill(dx, ry + 44.0f, colw, 10.0f, SHELL_BLACK);
		canvas.Fill(dx, ry + 44.0f, colw * wins / most, 10.0f, SHELL_GREEN);
	}
}


void StatsScreenClass::Render_Recent(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "LOG", "RECENT GAMES", SHELL_WHITE);
	std::vector<PlayStatsMatchType> matches = Matches();

	float listy = top + 12.0f;
	float rowh = 144.0f;
	RecentRows = std::max(1, (int)((y + h - 16.0f - listy) / rowh));
	RecentScroll = std::clamp(RecentScroll, 0, std::max(0, (int)matches.size() - RecentRows));
	Hit(x, listy, w, RecentRows * rowh, HIT_RECENT, 0);

	if (matches.empty()) {
		Empty(canvas, x, listy, w, RecentRows * rowh, HasData ? "NO GAMES IN THIS CATEGORY YET" : "PLAY A GAME TO START THE RECORD");
		return;
	}

	if ((int)matches.size() > RecentRows) {
		char more[48];
		snprintf(more, sizeof(more), "%d" SHELL_EN_DASH "%d OF %d", RecentScroll + 1, std::min(RecentScroll + RecentRows, (int)matches.size()), (int)matches.size());
		canvas.Text(x + w - 28.0f, y + 24.0f, more, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
	}

	float lx = x + 32.0f;
	for (int row = 0; row < RecentRows && RecentScroll + row < (int)matches.size(); row++) {
		PlayStatsMatchType const & match = matches[RecentScroll + row];
		float ry = listy + row * rowh;
		if (row > 0) Shell_Row_Rule(canvas, lx, ry, w - 64.0f);

		// The result as a block, then the map and the duration.
		float tagw = 170.0f;
		unsigned color = Result_Color(match.Result);
		canvas.Fill(lx, ry + 18.0f, tagw, 40.0f, color);
		canvas.Text(lx + tagw / 2.0f, ry + 24.0f, Result_Label(match.Result), SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.14f);
		std::string clock = Clock(match.Seconds);
		float clockw = canvas.Text(x + w - 32.0f, ry + 18.0f, clock.c_str(), SHELL_FONT_MONO, 28.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		std::string map = Shell_Upper(Shell_From_Ansi(match.Map.c_str()).c_str());
		Marquee(canvas, lx + tagw + 24.0f, ry + 18.0f, w - 64.0f - tagw - 24.0f - clockw - 24.0f, map.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, SHELL_WHITE);

		// What kind of game, the side, and who it was against.
		float dy = ry + 66.0f;
		float dx = lx;
		canvas.Fill(dx, dy + 2.0f, 54.0f, 24.0f, match.Nod ? FACTION_NOD : FACTION_GDI);
		canvas.Text(dx + 27.0f, dy + 2.0f, match.Nod ? "NOD" : "GDI", SHELL_FONT_MONO, 16.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.08f);
		dx += 70.0f;
		std::string detail = match.When + "  " SHELL_DOT "  " + Play_Stats_Category_Name(match.Category);
		if (match.Category != STATS_CAMPAIGN) {
			char opponents[32];
			snprintf(opponents, sizeof(opponents), "  " SHELL_DOT "  %d %s", match.Opponents, match.Opponents == 1 ? "OPPONENT" : "OPPONENTS");
			detail += opponents;
		}
		if (match.Difficulty >= 0) {
			detail += std::string("  " SHELL_DOT "  ") + (match.Category == STATS_CAMPAIGN ? "" : "AI ") + Play_Stats_Difficulty_Name(match.Difficulty);
		}
		Fit_Line(canvas, dx, dy, x + w - 32.0f - dx, detail.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.06f);

		// The match statistics: actions per minute with its curve, then units, structures and credits.
		float sy = ry + 104.0f;
		if (match.Apm < 0) {
			canvas.Text(lx, sy, "NO MATCH STATISTICS", SHELL_FONT_MONO, 18.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.1f);
			continue;
		}
		char apm[24];
		snprintf(apm, sizeof(apm), "APM %d", match.Apm);
		float sx = lx + canvas.Text(lx, sy - 2.0f, apm, SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.08f) + 16.0f;
		float const sparkw = 150.0f;
		if (match.ApmCurve.size() >= 2) {
			int most = 1;
			for (int value : match.ApmCurve) most = std::max(most, value);
			std::vector<float> line;
			for (size_t at = 0; at < match.ApmCurve.size(); at++) {
				line.push_back(sx + sparkw * at / (float)(match.ApmCurve.size() - 1));
				line.push_back(sy + 24.0f - 22.0f * match.ApmCurve[at] / (float)most);
			}
			canvas.Fill(sx, sy + 25.0f, sparkw, 2.0f, SHELL_SEPARATOR);
			canvas.Polyline(line.data(), (int)line.size() / 2, 3.0f, SHELL_GREEN);
		}
		sx += sparkw + 24.0f;
		auto known = [](int value) { return(value < 0 ? std::string(SHELL_EN_DASH) : Number(value)); };
		std::string figures = "UNITS B" + known(match.UnitsBuilt) + " L" + known(match.UnitsLost) + " K" + known(match.UnitsKilled)
			+ "  " SHELL_DOT "  STRUCT B" + known(match.StructuresBuilt) + " L" + known(match.StructuresLost) + " K" + known(match.StructuresKilled)
			+ "  " SHELL_DOT "  CR " + known(match.Earned) + " IN / " + known(match.Spent) + " OUT"
			+ "  " SHELL_DOT "  ARMY " + known(match.PeakArmy);
		Fit_Line(canvas, sx, sy, x + w - 32.0f - sx, figures.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.04f);
	}
}

}


bool Shell_Stats_Screen(void)
{
	if (!Shell_Dialogs_Available() || !Shell_Menu_Available()) {
		return(false);
	}

	StatsScreenClass screen;
	screen.Run();
	return(true);
}


void Shell_Stats_Holo_Shoot(char const * folder, char const * scheme)
{
	StatsScreenClass screen;
	screen.Holo_Shot_Page(folder, "stats", scheme, [](ShellScreenClass & shown, void *) {
		shown.Shot_Key(VK_RIGHT);
	}, nullptr, "tab");
	// The same page drawn flat (the holotable off), as it always was.
	{
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/p2_stats_%s_flat_1920x1080.bmp", folder, scheme);
		screen.Snapshot(path, 1920, 1080);
	}
}


void Shell_Stats_Nested_Holo_Shoot(char const * folder, char const * scheme)
{
	StatsScreenClass screen;
	// The shot clock (1/60 s a pass), as Holo_Shot_Page sets it.
	HoloShellClass::Get().Freeze(Holo_Shot_Clock());
	screen.Begin();
	screen.Holo_Shot_Passes(60);
	Shell_Achievements_Nested_Holo_Shoot(folder, scheme);
	screen.Holo_Shot_Passes(20);
	screen.End();
}
