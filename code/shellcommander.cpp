/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellcommander.h"

#include "_rules.h"
#include "aiprofile.h"
#include "aiprofilectl.h"
#include "globals.h"
#include "goptions.h"
#include "options.h"
#include "profile.h"
#include "rules.h"
#include "shelldialogs.h"
#include "shelldraw.h"
#include "shellholo.h"
#include "shellmenu.h"
#include "shellscreen.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>


namespace {

unsigned const FACTION_GDI = SHELL_AMBER;
unsigned const FACTION_NOD = SHELL_RED;

enum DossierHitType {
	HIT_BACK = 1,
	HIT_TAB,
	HIT_CMD_ROW,
	HIT_CMD_LIST,
	HIT_RESET_OPEN,
	HIT_RESET_CONFIRM,
	HIT_RESET_CANCEL,
	HIT_MODAL_BLOCK
};

enum DossierTabType {
	TAB_OVERALL = 0,
	TAB_AS_GDI = 1,
	TAB_AS_NOD = 2,
	TAB_COUNT = 3
};


char const * Tab_Name(int tab)
{
	switch (tab) {
		case TAB_AS_GDI: return("PLAYING AS GDI");
		case TAB_AS_NOD: return("PLAYING AS NOD");
		default: return("ALL SKIRMISHES");
	}
}


class CommanderDossierScreenClass : public ShellScreenClass
{
	public:
		CommanderDossierScreenClass(void);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Wheel(int id, int arg, int steps) override;

	protected:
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
		struct RosterItem
		{
			int Side = 0;
			int Index = 0;
		};

		void Reload(void);
		AIProfile::HabitRecord const & Active_Habits(std::string & title_out, unsigned & accent_out) const;
		int Render_Tabs(ShellCanvasClass & canvas, float y);
		void Render_Habits_Panel(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Mix_Panel(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Roster_Panel(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Reset_Prompt(ShellCanvasClass & canvas);

		AIProfile::Dossier Data;
		std::vector<RosterItem> Roster;
		int Tab;
		int SelectedCommander;	// -1 when viewing the tab's pooled record; 0..N-1 when inspecting one commander
		int RosterScroll;
		int RosterRows;
		bool ConfirmReset;
};


CommanderDossierScreenClass::CommanderDossierScreenClass(void) :
	Data(),
	Roster(),
	Tab(TAB_OVERALL),
	SelectedCommander(-1),
	RosterScroll(0),
	RosterRows(8),
	ConfirmReset(false)
{
	Reload();
	Use_Holotable();
}


void CommanderDossierScreenClass::Reload(void)
{
	AIProfileControl::Load_Dossier(Data);
	Roster.clear();
	for (int side = 0; side < AIProfile::SIDES; side++) {
		for (int idx = 0; idx < Data.CommanderCount[side]; idx++) {
			Roster.push_back({ side, idx });
		}
	}
	if (SelectedCommander >= (int)Roster.size()) {
		SelectedCommander = -1;
	}
	RosterScroll = std::clamp(RosterScroll, 0, std::max(0, (int)Roster.size() - RosterRows));
}


AIProfile::HabitRecord const & CommanderDossierScreenClass::Active_Habits(std::string & title_out, unsigned & accent_out) const
{
	if (SelectedCommander >= 0 && SelectedCommander < (int)Roster.size()) {
		RosterItem const & item = Roster[(size_t)SelectedCommander];
		AIProfile::CommanderRecord const & cmd = Data.Commanders[item.Side][item.Index];
		title_out = Shell_Upper(Shell_From_Ansi(cmd.Name.c_str()).c_str()) + " " SHELL_DOT " NOTED HABITS";
		accent_out = item.Side == AIProfile::SIDE_NOD_IDX ? FACTION_NOD : FACTION_GDI;
		return(cmd.Habits);
	}
	if (Tab == TAB_AS_GDI) {
		title_out = "NOTED HABITS " SHELL_DOT " PLAYING AS GDI";
		accent_out = FACTION_GDI;
		return(Data.BySide[AIProfile::SIDE_GDI_IDX]);
	}
	if (Tab == TAB_AS_NOD) {
		title_out = "NOTED HABITS " SHELL_DOT " PLAYING AS NOD";
		accent_out = FACTION_NOD;
		return(Data.BySide[AIProfile::SIDE_NOD_IDX]);
	}
	title_out = "NOTED HABITS " SHELL_DOT " ALL SKIRMISHES";
	accent_out = SHELL_GREEN;
	return(Data.Overall);
}


int CommanderDossierScreenClass::Click(int id, int arg, int)
{
	if (ConfirmReset) {
		if (id == HIT_RESET_CONFIRM) {
			AIProfileControl::Reset_Dossier();
			SelectedCommander = -1;
			ConfirmReset = false;
			Reload();
		} else if (id == HIT_RESET_CANCEL) {
			ConfirmReset = false;
		}
		return(-1);
	}

	switch (id) {
		case HIT_BACK:
			return(0);
		case HIT_TAB:
			Tab = std::clamp(arg, 0, TAB_COUNT - 1);
			SelectedCommander = -1;
			break;
		case HIT_CMD_ROW:
			if (arg >= 0 && arg < (int)Roster.size()) {
				SelectedCommander = (SelectedCommander == arg) ? -1 : arg;
			}
			break;
		case HIT_RESET_OPEN:
			ConfirmReset = true;
			break;
	}
	return(-1);
}


int CommanderDossierScreenClass::Key(int code, int)
{
	if (ConfirmReset) {
		if (code == VK_ESCAPE) {
			ConfirmReset = false;
		} else if (code == VK_RETURN) {
			Shell_Play_Sound(SHELL_SFX_SELECT);
			AIProfileControl::Reset_Dossier();
			SelectedCommander = -1;
			ConfirmReset = false;
			Reload();
		}
		return(-1);
	}

	switch (code) {
		case VK_ESCAPE:
			if (SelectedCommander >= 0) {
				SelectedCommander = -1;
				return(-1);
			}
			return(0);
		case VK_LEFT:
			Tab = (Tab + TAB_COUNT - 1) % TAB_COUNT;
			SelectedCommander = -1;
			return(-1);
		case VK_RIGHT:
		case VK_TAB:
			Tab = (Tab + 1) % TAB_COUNT;
			SelectedCommander = -1;
			return(-1);
		case VK_UP:
			RosterScroll = std::max(0, RosterScroll - 1);
			return(-1);
		case VK_DOWN:
			RosterScroll = std::min(std::max(0, (int)Roster.size() - RosterRows), RosterScroll + 1);
			return(-1);
		case 'R':
			ConfirmReset = true;
			return(-1);
	}
	if (code >= '1' && code < '1' + TAB_COUNT) {
		Tab = code - '1';
		SelectedCommander = -1;
	}
	return(-1);
}


void CommanderDossierScreenClass::Wheel(int id, int, int steps)
{
	if (!ConfirmReset && (id == HIT_CMD_LIST || id == HIT_CMD_ROW)) {
		RosterScroll = std::clamp(RosterScroll - steps, 0, std::max(0, (int)Roster.size() - RosterRows));
	}
}


int CommanderDossierScreenClass::Render_Tabs(ShellCanvasClass & canvas, float y)
{
	float const gap = 12.0f;
	float const h = 104.0f;
	float const w = (SHELL_CONTENT_W - gap * (TAB_COUNT - 1)) / TAB_COUNT;
	int const counts[TAB_COUNT] = {
		Data.Overall.Matches,
		Data.BySide[AIProfile::SIDE_GDI_IDX].Matches,
		Data.BySide[AIProfile::SIDE_NOD_IDX].Matches
	};

	int hovered = -1;
	for (int tab = 0; tab < TAB_COUNT; tab++) {
		float const x = SHELL_MARGIN + tab * (w + gap);
		bool const selected = (SelectedCommander < 0 && tab == Tab);
		bool const hover = Is_Hover(HIT_TAB, tab);
		if (hover) {
			hovered = tab;
		}
		unsigned ink = SHELL_WHITE;
		unsigned soft = SHELL_MUTED;
		if (selected) {
			ShellFocusInkType const mark = Shell_Focus(canvas, x, y, w, h);
			ink = mark.Ink;
			soft = mark.InkSoft;
		} else {
			Shell_Quiet_Ground(canvas, x, y, w, h, hover);
		}

		canvas.Text(x + 28.0f, y + 50.0f, Tab_Name(tab), SHELL_FONT_DISPLAY, 32.0f, ink, SHELL_ALIGN_LEFT, 0.1f);

		char matches[48];
		std::snprintf(matches, sizeof(matches), "%d %s", counts[tab], counts[tab] == 1 ? "MATCH" : "MATCHES");
		canvas.Text(x + w - 28.0f, y + 20.0f, matches, SHELL_FONT_MONO, 22.0f, soft, SHELL_ALIGN_RIGHT, 0.1f);
		Hit(x, y, w, h, HIT_TAB, tab, SHELL_HIT_BUTTON);
	}
	return(hovered);
}


void CommanderDossierScreenClass::Render_Habits_Panel(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	std::string title;
	unsigned accent = SHELL_GREEN;
	AIProfile::HabitRecord const & habits = Active_Habits(title, accent);

	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "HAB", title.c_str(), accent);

	char badge[64];
	std::snprintf(badge, sizeof(badge), "%d %s OBSERVED",
		habits.Matches, habits.Matches == 1 ? "SKIRMISH" : "SKIRMISHES");
	canvas.Text(x + w - 32.0f, y + 24.0f, badge, SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.1f);

	std::vector<std::string> lines;
	AIProfile::Format_Dossier_Lines(habits, lines);

	float ry = top + 28.0f;
	for (size_t i = 0; i < lines.size(); i++) {
		if (ry + 54.0f > y + h - 84.0f) {
			break;
		}
		canvas.Fill(x + 32.0f, ry + 12.0f, 10.0f, 10.0f, habits.Matches > 0 ? accent : SHELL_RULE2);
		Fit_Line(canvas, x + 60.0f, ry, w - 92.0f, lines[i].c_str(), SHELL_FONT_BODY, 28.0f,
			habits.Matches > 0 ? SHELL_WHITE : SHELL_MUTED);
		ry += 62.0f;
	}

	AIProfile::Values const values = Rule != nullptr ? Rule->Profile : AIProfile::Values{};
	AIProfile::Expectations const exp = AIProfile::Derive_Expectations(habits, 2, values);
	std::string const note = AIProfile::Format_Setup_Line(exp, Options.RememberHabits, values.ShowExpects, SelectedCommander >= 0);
	Shell_Row_Rule(canvas, x + 32.0f, y + h - 78.0f, w - 64.0f);
	Fit_Line(canvas, x + 32.0f, y + h - 54.0f, w - 64.0f, note.c_str(), SHELL_FONT_MONO, 21.0f,
		Options.RememberHabits ? SHELL_SOFT : SHELL_AMBER, SHELL_ALIGN_LEFT, 0.06f);
}


void CommanderDossierScreenClass::Render_Mix_Panel(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	std::string title;
	unsigned accent = SHELL_GREEN;
	AIProfile::HabitRecord const & habits = Active_Habits(title, accent);

	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "MIX", "SEEN FORCE MIX & APPROACHES", SHELL_BLUE);

	if (habits.Matches <= 0) {
		canvas.Text(x + w / 2.0f, y + h / 2.0f - 10.0f, "NO OBSERVATIONS RECORDED YET",
			SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
		return;
	}

	struct GaugeRow {
		char const * Label;
		int Pct;
		unsigned Color;
	};
	GaugeRow const left_rows[5] = {
		{ "INFANTRY", habits.InfantryPct, SHELL_GREEN },
		{ "VEHICLES", habits.VehiclePct, SHELL_AMBER },
		{ "AIRCRAFT", habits.AircraftPct, SHELL_BLUE },
		{ "ARTILLERY", habits.ArtilleryPct, SHELL_SOFT },
		{ "STEALTH", habits.StealthPct, FACTION_NOD },
	};
	GaugeRow const right_rows[5] = {
		{ "FRONT PUSH", habits.ApproachPct[AIProfile::APPROACH_FRONT], SHELL_WHITE },
		{ "LEFT FLANK", habits.ApproachPct[AIProfile::APPROACH_LEFT], SHELL_GREEN },
		{ "RIGHT FLANK", habits.ApproachPct[AIProfile::APPROACH_RIGHT], SHELL_GREEN },
		{ "REAR FLANK", habits.ApproachPct[AIProfile::APPROACH_BEHIND], SHELL_AMBER },
		{ "AIR STRIKE", habits.ApproachPct[AIProfile::APPROACH_AIR], SHELL_BLUE },
	};

	float const colw = (w - 96.0f) / 2.0f;
	float const lx = x + 32.0f;
	float const rx = lx + colw + 32.0f;
	float const pitch = 84.0f;

	for (int i = 0; i < 5; i++) {
		float const gy = top + 28.0f + i * pitch;
		char pct[16];

		canvas.Text(lx, gy, left_rows[i].Label, SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.1f);
		std::snprintf(pct, sizeof(pct), "%d%%", left_rows[i].Pct);
		canvas.Text(lx + colw, gy, pct, SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		canvas.Fill(lx, gy + 34.0f, colw, 12.0f, SHELL_BLACK);
		canvas.Fill(lx, gy + 34.0f, colw * std::clamp(left_rows[i].Pct, 0, 100) / 100.0f, 12.0f, left_rows[i].Color);

		canvas.Text(rx, gy, right_rows[i].Label, SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.1f);
		std::snprintf(pct, sizeof(pct), "%d%%", right_rows[i].Pct);
		canvas.Text(rx + colw, gy, pct, SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		canvas.Fill(rx, gy + 34.0f, colw, 12.0f, SHELL_BLACK);
		canvas.Fill(rx, gy + 34.0f, colw * std::clamp(right_rows[i].Pct, 0, 100) / 100.0f, 12.0f, right_rows[i].Color);
	}
}


void CommanderDossierScreenClass::Render_Roster_Panel(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "ROS", "NAMED COMMANDERS", SHELL_WHITE);

	bool const names_on = Rule == nullptr || Rule->Profile.CommanderNames;
	if (!names_on) {
		canvas.Text(x + w / 2.0f, y + h / 2.0f - 10.0f, "NAMED COMMANDERS DISABLED BY RULES (POOLED MEMORY ACTIVE)",
			SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
		return;
	}

	float const hy = top + 18.0f;
	float const lx = x + 32.0f;
	float const cname = lx + 96.0f;
	float const cmatches = x + w - 580.0f;
	float const crecord = x + w - 380.0f;
	float const clast = x + w - 32.0f;

	canvas.Text(lx, hy, "SIDE", SHELL_FONT_MONO, 19.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
	canvas.Text(cname, hy, "COMMANDER (CLICK TO INSPECT)", SHELL_FONT_MONO, 19.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
	canvas.Text(cmatches, hy, "SEEN", SHELL_FONT_MONO, 19.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
	canvas.Text(crecord, hy, "AI W" SHELL_EN_DASH "L", SHELL_FONT_MONO, 19.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
	canvas.Text(clast, hy, "LAST FACED", SHELL_FONT_MONO, 19.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);

	float const listy = hy + 40.0f;
	float const rowh = 104.0f;
	RosterRows = std::max(1, (int)((y + h - 20.0f - listy) / rowh));
	RosterScroll = std::clamp(RosterScroll, 0, std::max(0, (int)Roster.size() - RosterRows));
	Hit(x, listy, w, RosterRows * rowh, HIT_CMD_LIST, 0);

	AIProfile::Values const values = Rule != nullptr ? Rule->Profile : AIProfile::Values{};
	for (int row = 0; row < RosterRows && RosterScroll + row < (int)Roster.size(); row++) {
		int const idx = RosterScroll + row;
		RosterItem const & item = Roster[(size_t)idx];
		AIProfile::CommanderRecord const & cmd = Data.Commanders[item.Side][item.Index];
		bool const nod = item.Side == AIProfile::SIDE_NOD_IDX;
		bool const selected = SelectedCommander == idx;
		bool const hover = Is_Hover(HIT_CMD_ROW, idx);
		float const ry = listy + row * rowh;

		if (selected || hover) {
			Shell_Quiet_Ground(canvas, x + 12.0f, ry + 2.0f, w - 24.0f, rowh - 4.0f, selected);
			if (selected) canvas.Fill(x + 12.0f, ry + 2.0f, ShellSkin::FOCUS_BAR, rowh - 4.0f, nod ? FACTION_NOD : FACTION_GDI);
		} else if (row > 0) {
			Shell_Row_Rule(canvas, x + 24.0f, ry, w - 48.0f);
		}

		canvas.Fill(lx, ry + 18.0f, 70.0f, 30.0f, nod ? FACTION_NOD : FACTION_GDI);
		canvas.Text(lx + 35.0f, ry + 22.0f, nod ? "NOD" : "GDI", SHELL_FONT_MONO, 18.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.1f);

		Fit_Line(canvas, cname, ry + 14.0f, cmatches - cname - 90.0f,
			Shell_Upper(Shell_From_Ansi(cmd.Name.c_str()).c_str()).c_str(),
			SHELL_FONT_BODY_BOLD, 28.0f, cmd.Habits.Matches > 0 ? SHELL_WHITE : SHELL_SOFT);

		char buf[48];
		std::snprintf(buf, sizeof(buf), "%d", cmd.Habits.Matches);
		canvas.Text(cmatches, ry + 16.0f, buf, SHELL_FONT_MONO, 26.0f, cmd.Habits.Matches > 0 ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_RIGHT);

		std::snprintf(buf, sizeof(buf), "%d" SHELL_EN_DASH "%d", cmd.Wins, cmd.Losses);
		canvas.Text(crecord, ry + 16.0f, buf, SHELL_FONT_MONO, 26.0f, (cmd.Wins + cmd.Losses) > 0 ? SHELL_SOFT : SHELL_RULE2, SHELL_ALIGN_RIGHT);

		std::string const last = cmd.LastPlayed.empty() ? std::string(SHELL_EN_DASH) : cmd.LastPlayed.substr(0, 10);
		canvas.Text(clast, ry + 16.0f, last.c_str(), SHELL_FONT_MONO, 24.0f, cmd.LastPlayed.empty() ? SHELL_RULE2 : SHELL_MUTED, SHELL_ALIGN_RIGHT);

		AIProfile::Expectations const exp = AIProfile::Derive_Expectations(cmd.Habits, 2, values);
		std::string const sub = AIProfile::Format_Setup_Line(exp, Options.RememberHabits, values.ShowExpects, true);
		Fit_Line(canvas, cname, ry + 58.0f, w - (cname - x) - 36.0f, sub.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.04f);

		Hit(x + 12.0f, ry + 2.0f, w - 24.0f, rowh - 4.0f, HIT_CMD_ROW, idx, SHELL_HIT_BUTTON);
	}

	if ((int)Roster.size() > RosterRows) {
		char more[48];
		std::snprintf(more, sizeof(more), "%d" SHELL_EN_DASH "%d OF %d",
			RosterScroll + 1, std::min(RosterScroll + RosterRows, (int)Roster.size()), (int)Roster.size());
		canvas.Text(x + w - 28.0f, y + 24.0f, more, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
	}
}


void CommanderDossierScreenClass::Render_Reset_Prompt(ShellCanvasClass & canvas)
{
	Darken_Page(canvas, 180);
	Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, HIT_MODAL_BLOCK, 0);

	float const bw = 1520.0f;
	float const bh = 540.0f;
	float const bx = (SHELL_DESIGN_WIDTH - bw) / 2.0f;
	float const by = (SHELL_DESIGN_HEIGHT - bh) / 2.0f;
	Shell_Modal_Backing(canvas, bx, by, bw, bh);
	Panel(canvas, bx, by, bw, bh);
	Panel_Head(canvas, bx, by, bw, "RST", "RESET COMMANDER MEMORY?", SHELL_AMBER);

	canvas.Text(bx + bw / 2.0f, by + 150.0f, "Clear all remembered skirmish habits and commander records?",
		SHELL_FONT_BODY_BOLD, 34.0f, SHELL_WHITE, SHELL_ALIGN_CENTER);
	canvas.Text(bx + bw / 2.0f, by + 216.0f, "This removes COMMANDERS.INI for the active profile. Service Record stats are untouched.",
		SHELL_FONT_BODY, 26.0f, SHELL_SOFT, SHELL_ALIGN_CENTER);

	Button(canvas, bx + 80.0f, by + bh - 156.0f, 620.0f, 100.0f, "CANCEL", HIT_RESET_CANCEL, 0, false);
	Button(canvas, bx + bw - 700.0f, by + bh - 156.0f, 620.0f, 100.0f, "RESET MEMORY", HIT_RESET_CONFIRM, 0, true);
}


void CommanderDossierScreenClass::Render(ShellCanvasClass & canvas)
{
	std::string const profile = Shell_Upper(Shell_From_Ansi(Profiles.Name().c_str()).c_str());
	char matches[32];
	std::snprintf(matches, sizeof(matches), "%d", Data.Overall.Matches);

	Header(canvas, "COMMANDER DOSSIER", "", {
		{"PROFILE", profile, SHELL_WHITE, SHELL_BLACK, SHELL_ICON_PERSON},
		{"MEMORY", Options.RememberHabits ? "ACTIVE" : "OFF IN OPTIONS", Options.RememberHabits ? SHELL_GREEN : SHELL_AMBER, SHELL_BLACK},
		{"SKIRMISHES", matches, SHELL_PANEL2, SHELL_WHITE},
	});

	Render_Tabs(canvas, 320.0f);

	float const top = 448.0f;
	float const bottom = 1900.0f;
	float const gap = 24.0f;
	float const left_w = 1660.0f;
	float const right_x = SHELL_MARGIN + left_w + gap;
	float const right_w = SHELL_CONTENT_W - left_w - gap;
	float const upper_h = 840.0f;
	float const lower_h = bottom - top - upper_h - gap;

	Render_Habits_Panel(canvas, SHELL_MARGIN, top, left_w, upper_h);
	Render_Mix_Panel(canvas, SHELL_MARGIN, top + upper_h + gap, left_w, lower_h);
	Render_Roster_Panel(canvas, right_x, top, right_w, bottom - top);

	bool const holo = Holo_Drawing(canvas);
	float const by = SHELL_FOOT_Y;
	float const rightx = SHELL_MARGIN + SHELL_CONTENT_W - 560.0f;
	Button(canvas, holo ? SHELL_MARGIN : rightx, by, 560.0f, SHELL_FOOT_H, "BACK", HIT_BACK, 0, !holo);
	Button(canvas, holo ? rightx : SHELL_MARGIN, by, 560.0f, SHELL_FOOT_H, holo ? "RESET MEMORY" : "RESET MEMORY [R]", HIT_RESET_OPEN, 0, false);
	if (!holo) {
		canvas.Text(SHELL_MARGIN + 600.0f, by + 34.0f,
			"COMMANDERS.INI " SHELL_DOT " SINGLE-PLAYER SKIRMISH ONLY " SHELL_DOT " SEEN HABITS ONLY",
			SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.12f);
	}

	if (ConfirmReset) {
		Render_Reset_Prompt(canvas);
	}
}

}


bool Shell_Commander_Dossier_Screen(void)
{
	if (!Shell_Dialogs_Available() || !Shell_Menu_Available()) {
		return(false);
	}

	CommanderDossierScreenClass screen;
	screen.Run();
	return(true);
}


void Shell_Commander_Holo_Shoot(char const * folder, char const * scheme)
{
	CommanderDossierScreenClass screen;
	screen.Holo_Shot_Page(folder, "commander", scheme, [](ShellScreenClass & shown, void *) {
		shown.Shot_Click(HIT_CMD_ROW, 1, VK_LBUTTON);
		shown.Shot_Hover(HIT_CMD_ROW, 3);
	}, nullptr, "chosen");
	char path[MAX_PATH];
	snprintf(path, sizeof(path), "%s/p2_commander_%s_flat_1920x1080.bmp", folder, scheme);
	screen.Snapshot(path, 1920, 1080);
}
