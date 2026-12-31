/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellcloud.h"

#include "commander.h"
#include "conquer.h"
#include "globals.h"
#include "msgloop.h"
#include "profile.h"
#include "shellscreen.h"
#include "shellscroll.h"
#include "spawner.h"
#include "win.h"

#include <algorithm>
#include <ctime>
#include <memory>
#include <utility>
#include <vector>


namespace {

using Commander::Phase;
using NoteKind = Commander::BackupNote::Kind;

enum CloudHitType {
	HIT_CLOUD_BUTTON = 1,
	HIT_CLOUD_ROW,
	HIT_CLOUD_LIST,
	HIT_CLOUD_SCROLL
};

enum CloudButtonType {
	CLOUD_CLOSE,
	CLOUD_ACT,
	CLOUD_ALL
};


std::string Format_Size(unsigned long long bytes)
{
	char text[32];
	if (bytes >= 1024ULL * 1024ULL) snprintf(text, sizeof(text), "%.1f MB", (double)bytes / (1024.0 * 1024.0));
	else snprintf(text, sizeof(text), "%llu KB", (bytes + 1023ULL) / 1024ULL);
	return(text);
}


// "2026-12-29 14:03:11" as "today 14:03", or with its date.
std::string Format_When(std::string const & when)
{
	char today[16] = "";
	time_t const now = time(nullptr);
	tm local;
	if (localtime_s(&local, &now) == 0) strftime(today, sizeof(today), "%Y-%m-%d", &local);
	if (when.size() < 16) return(when);
	std::string const day = when.substr(0, 10) == today ? std::string("today") : Shell_Short_Date(when);
	return(day + when.substr(10, 6));
}


std::string Format_File_Time(std::uint64_t ticks)
{
	FILETIME const utc = {(DWORD)ticks, (DWORD)(ticks >> 32)};
	FILETIME ft;
	SYSTEMTIME time;
	char clock[48] = {};
	if (!FileTimeToLocalFileTime(&utc, &ft) || !FileTimeToSystemTime(&ft, &time)) return(std::string());
	std::string const date = Shell_Short_Date(time);
	if (date.empty() || !GetTimeFormatA(LOCALE_USER_DEFAULT, TIME_NOSECONDS, &time, nullptr, clock, sizeof(clock))) return(std::string());
	return(date + "  " + Shell_From_Ansi(clock));
}


class RestoreScreenClass : public ShellScreenClass
{
	public:
		RestoreScreenClass(void)
		{
			Use_Backdrop(170);
			Use_MenuStudio_Skin();
			Commander::Auto_Backup_Hold(true);
			Connect();
		}

		virtual ~RestoreScreenClass(void) override
		{
			Online.reset();
			Commander::Auto_Backup_Hold(false);
		}

		bool Changed(void) const {return(Wrote);}

	protected:
		virtual float Box_Width(void) const override {return(1700.0f);}
		virtual float Box_Height(void) const override {return(1120.0f);}
		virtual HoloRectType Navigation_Region(void) const override {return {60.0f, LIST_Y, Box_Width() - 120.0f, ROWS * ROW_H};}

		virtual void Render(ShellCanvasClass & canvas) override
		{
			float const w = Box_Width();
			float const h = Box_Height();
			unsigned const trim = Shell_Highlight(canvas);
			Panel(canvas, 0.0f, 0.0f, w, h);
			canvas.Fill(0.0f, 0.0f, w, 3.0f, trim);
			canvas.Fill(0.0f, h - 3.0f, w, 3.0f, trim);
			Panel_Head(canvas, 0.0f, 0.0f, w, "SAV", "RESTORE SAVES", trim);

			Phase const phase = Online->State();
			Shown = Online->Message();
			float const by = h - 152.0f;
			float const bw = 440.0f;
			bool const listing = phase == Phase::REVIEW && !Saves.empty();
			if (listing) {
				Fit_Line(canvas, LIST_X, 100.0f, w - 120.0f, "These saves are in Epic Cloud and missing or older on this PC. Pick the ones to bring back.", SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
				Render_List(canvas);
				int const picked = Count();
				Button(canvas, LIST_X + bw + 24.0f, by, bw, 104.0f, picked == (int)Saves.size() ? "SELECT NONE" : "SELECT ALL", HIT_CLOUD_BUTTON, CLOUD_ALL, false);
				std::string const act = picked > 0 ? "RESTORE " + std::to_string(picked) : std::string("RESTORE");
				Button(canvas, w - 60.0f - bw, by, bw, 104.0f, act.c_str(), HIT_CLOUD_BUTTON, CLOUD_ACT, true, picked > 0);
			} else {
				char const * text = phase == Phase::REVIEW ? "Every save in Epic Cloud is already on this PC." : Shown.c_str();
				unsigned const ink = phase == Phase::FAILED ? SHELL_RED : phase == Phase::DONE ? SHELL_GREEN : SHELL_WHITE;
				float y = 420.0f;
				for (std::string const & line : Shell_Wrap(canvas, text, SHELL_FONT_BODY, 34.0f, w - 240.0f)) {
					canvas.Text(w * 0.5f, y, line.c_str(), SHELL_FONT_BODY, 34.0f, ink, SHELL_ALIGN_CENTER);
					y += 52.0f;
				}
				if (Busy()) Icon(canvas, SHELL_ICON_BUSY, w * 0.5f, 340.0f, 30.0f, SHELL_AMBER);
				if (phase == Phase::FAILED) Button(canvas, w - 60.0f - bw, by, bw, 104.0f, "TRY AGAIN", HIT_CLOUD_BUTTON, CLOUD_ACT, true);
			}
			Button(canvas, LIST_X, by, bw, 104.0f, phase == Phase::REVIEW || Busy() ? "CANCEL" : "CLOSE", HIT_CLOUD_BUTTON, CLOUD_CLOSE, false);
		}

		virtual bool Tick(DWORD) override
		{
			if (Online->State() == Phase::REVIEW && Saves.empty()) return(false);
			Phase const before = Online->State();
			Online->Tick();
			// Epic drops a connection that waits too long for the player, so the list is read again with its picks.
			if (before == Phase::REVIEW && Online->State() == Phase::FAILED) {
				Kept = Picked_Names();
				Connect();
				return(true);
			}
			if (before == Phase::READING && Online->State() == Phase::REVIEW) {
				Saves = Online->Restorable();
				Picked.assign(Saves.size(), false);
				for (std::size_t i = 0; i < Saves.size(); i++) Picked[i] = std::ranges::find(Kept, Saves[i].Name) != Kept.end();
				Kept.clear();
				Cursor = std::clamp(Cursor, 0, std::max(0, (int)Saves.size() - 1));
			}
			return(before != Online->State() || Shown != Online->Message());
		}

		virtual int Click(int id, int arg, int direction) override
		{
			if (direction <= 0) return(-1);
			if (id == HIT_CLOUD_ROW) Toggle_Row(arg);
			if (id != HIT_CLOUD_BUTTON) return(-1);
			switch (arg) {
				case CLOUD_CLOSE:
					return(0);
				case CLOUD_ALL:
					Picked.assign(Saves.size(), Count() != (int)Saves.size());
					break;
				case CLOUD_ACT:
					Act();
					break;
			}
			return(-1);
		}

		virtual int Key(int code, int) override
		{
			if (code == VK_ESCAPE) return(0);
			if (code == VK_RETURN) {
				if (Online->State() == Phase::DONE || (Online->State() == Phase::REVIEW && Saves.empty())) return(0);
				Act();
				return(-1);
			}
			if (Online->State() != Phase::REVIEW || Saves.empty()) return(-1);
			if (code == VK_SPACE) Toggle_Row(Cursor);
			if (code == VK_UP || code == VK_DOWN) {
				Cursor = std::clamp(Cursor + (code == VK_UP ? -1 : 1), 0, (int)Saves.size() - 1);
				Scroll = std::clamp(Scroll, Cursor - ROWS + 1, Cursor);
			}
			return(-1);
		}

		virtual void Wheel(int, int, int steps) override {Scroll -= steps;}
		virtual void Drag(int id, int, float fraction) override {if (id == HIT_CLOUD_SCROLL) Scroll = ScrollBar.Drag(fraction);}
		virtual void Release(int, int) override {ScrollBar.Release();}

	private:
		static constexpr float LIST_X = 60.0f;
		static constexpr float LIST_Y = 156.0f;
		static constexpr float ROW_H = 98.0f;
		static constexpr int ROWS = 8;

		bool Busy(void) const {return(Online->State() == Phase::READING || Online->State() == Phase::SAVING);}
		int Count(void) const {return((int)std::count(Picked.begin(), Picked.end(), true));}

		void Connect(void)
		{
			Saves.clear();
			Picked.clear();
			Online = std::make_unique<Commander::Session>();
			Online->Read();
		}

		std::vector<std::string> Picked_Names(void) const
		{
			std::vector<std::string> names;
			for (std::size_t i = 0; i < Saves.size(); i++) if (Picked[i]) names.push_back(Saves[i].Name);
			return(names);
		}

		void Toggle_Row(int index)
		{
			if (Online->State() != Phase::REVIEW || index < 0 || index >= (int)Saves.size()) return;
			Cursor = index;
			Picked[index] = !Picked[index];
		}

		void Act(void)
		{
			if (Online->State() == Phase::FAILED) return(Connect());
			if (Online->State() != Phase::REVIEW || Count() == 0) return;
			Wrote = true;
			Kept = Picked_Names();
			Online->Restore(Kept);
		}

		void Render_List(ShellCanvasClass & canvas)
		{
			float const w = Box_Width() - LIST_X * 2.0f;
			int const count = (int)Saves.size();
			float const roww = w - (count > ROWS ? 34.0f : 0.0f);
			Scroll = std::clamp(Scroll, 0, std::max(0, count - ROWS));
			Motion_Panel(LIST_X, LIST_Y, w, ROWS * ROW_H);
			canvas.Fill(LIST_X, LIST_Y, w, ROWS * ROW_H, SHELL_BLACK, 160);
			Hit(LIST_X, LIST_Y, w, ROWS * ROW_H, HIT_CLOUD_LIST);
			for (int row = 0; row < ROWS && Scroll + row < count; row++) {
				int const index = Scroll + row;
				auto const & save = Saves[index];
				float const y = LIST_Y + row * ROW_H;
				if (Is_Hover(HIT_CLOUD_ROW, index)) Shell_Quiet_Ground(canvas, LIST_X, y, roww, ROW_H, true);
				if (index == Cursor) Shell_Key_Bar(canvas, LIST_X, y, ROW_H);
				if (row > 0) Shell_Row_Rule(canvas, LIST_X + 28.0f, y, roww - 56.0f);
				std::string const title = save.Title.empty() ? save.Name : save.Title;
				Checkbox(canvas, LIST_X + 28.0f, y + 8.0f, roww - 56.0f,
					Fit(canvas, Shell_From_Ansi(title.c_str()).c_str(), SHELL_FONT_BODY, 28.0f, roww - 140.0f).c_str(), Picked[index], HIT_CLOUD_ROW, index);
				std::string detail = Format_File_Time(save.Time) + "  " SHELL_DOT "  " + Format_Size(save.Size);
				if (save.Replaces) detail += "  " SHELL_DOT "  replaces the older copy on this PC";
				Fit_Line(canvas, LIST_X + 92.0f, y + 56.0f, roww - 120.0f, detail.c_str(), SHELL_FONT_BODY, 24.0f,
					save.Replaces ? SHELL_AMBER : SHELL_MUTED);
				Hit(LIST_X, y, roww, ROW_H, HIT_CLOUD_ROW, index);
			}
			if (ScrollBar.Draw(canvas, LIST_X + w, LIST_Y, ROWS * ROW_H, count, ROWS, Scroll, Is_Hover_Id(HIT_CLOUD_SCROLL))) {
				Hit(LIST_X + w - ScrollBar.WIDTH, LIST_Y, ScrollBar.WIDTH, ROWS * ROW_H, HIT_CLOUD_SCROLL, 0, SHELL_HIT_DRAG);
			}
		}

		std::unique_ptr<Commander::Session> Online;
		std::vector<Commander::CloudSave> Saves;
		std::vector<bool> Picked;
		std::vector<std::string> Kept;
		std::string Shown;
		ShellRowScrollClass ScrollBar;
		int Cursor = 0;
		int Scroll = 0;
		bool Wrote = false;
};


class FinishScreenClass : public ShellScreenClass
{
	public:
		FinishScreenClass(void)
		{
			Use_Backdrop(170);
			Use_MenuStudio_Skin();
		}

		// 1 once the backup is done, or -1 while it runs or its failure waits for the player.
		int Outcome(void)
		{
			auto const note = Commander::Auto_Backup_Note();
			std::string const error = note.State == NoteKind::RUNNING ? std::string() : Commander::Auto_Backup_Error();
			if (note.State != NoteKind::RUNNING && error.empty()) return(1);
			Failed = !error.empty();
			std::string const text = Failed ? error : note.Text;
			if (text != Text) {
				Text = text;
				TextNew = true;
			}
			return(-1);
		}

	protected:
		virtual float Box_Width(void) const override {return(1500.0f);}
		virtual float Box_Height(void) const override {return(470.0f);}

		virtual void Render(ShellCanvasClass & canvas) override
		{
			float const w = Box_Width();
			float const h = Box_Height();
			Panel(canvas, 0.0f, 0.0f, w, h);
			Panel_Head(canvas, 0.0f, 0.0f, w, "SAV", Failed ? "CLOUD BACKUP FAILED" : "FINISHING CLOUD BACKUP", Failed ? SHELL_RED : SHELL_AMBER);
			if (Failed) Icon(canvas, SHELL_ICON_WARNING, 100.0f, 146.0f, 22.0f, SHELL_RED);
			else Icon(canvas, SHELL_ICON_BUSY, 100.0f, 146.0f, 22.0f, SHELL_AMBER);
			Fit_Line(canvas, 150.0f, 126.0f, w - 230.0f, Text.c_str(), SHELL_FONT_BODY_BOLD, 36.0f, SHELL_WHITE);
			Fit_Line(canvas, 80.0f, 204.0f, w - 160.0f, Failed ? "Your saves are safe on this PC."
				: "The game closes when this is done. Your saves stay on this PC either way.", SHELL_FONT_BODY, 30.0f, SHELL_SOFT);
			float const by = h - 152.0f;
			Button(canvas, 80.0f, by, 440.0f, 104.0f, "QUIT NOW", HIT_CLOUD_BUTTON, 1, false);
			Button(canvas, w - 520.0f, by, 440.0f, 104.0f, "STAY", HIT_CLOUD_BUTTON, 0, Failed);
		}

		virtual bool Tick(DWORD) override {return(std::exchange(TextNew, false));}
		virtual int Click(int id, int arg, int direction) override {return(id == HIT_CLOUD_BUTTON && direction > 0 ? arg : -1);}
		virtual int Key(int code, int) override {return(code == VK_ESCAPE ? 0 : -1);}

	private:
		std::string Text;
		bool Failed = false;
		bool TextNew = false;
};

}


void ShellCloudStatusClass::Refresh(void)
{
	Shown = Shell_Backup_Note_Key();
	Available = Commander::Available();
	Linked = Available && Commander::Backup_Linked();
	On = Linked && Profiles.Auto_Backup();
	Ink = SHELL_SOFT;
	if (!Linked) {
		Line = Spawner_Is_Active() ? "Not available in a launched game." : "To use it, link this profile to Epic in Player Profiles.";
		return;
	}
	bool const account = Profiles.Cloud_Account();
	auto const note = Commander::Auto_Backup_Note();
	std::string const error = Commander::Auto_Backup_Error();
	auto const last = Profiles.Last_Backup();
	if (note.State == NoteKind::RUNNING) {
		Line = note.Text;
		Ink = SHELL_AMBER;
	} else if (!error.empty()) {
		Line = "Last backup failed: " + error;
		if (On) Line += " The game will try again.";
		Ink = SHELL_RED;
	} else if (last.When.empty()) {
		Line = account ? "Not backed up yet." : "Not backed up yet. Sign in to Epic in Player Profiles first.";
	} else {
		Line = "Backed up " + Format_When(last.When);
		if (last.Bytes) Line += ", " + std::to_string(last.Saves) + (last.Saves == 1 ? " save, " : " saves, ") + Format_Size(last.Bytes);
		if (last.LeftOut) {
			Line += ". Cloud full: " + std::to_string(last.LeftOut) + " older files are on this PC only.";
			Ink = SHELL_AMBER;
		} else if (!account) {
			Line += ". For this PC only until you sign in to Epic in Player Profiles.";
			Ink = SHELL_AMBER;
		}
	}
}


bool ShellCloudStatusClass::Update(void)
{
	if (!Linked || Shown == Shell_Backup_Note_Key()) return(false);
	Refresh();
	return(true);
}


std::string Shell_Backup_Note_Key(void)
{
	auto const note = Commander::Auto_Backup_Note();
	return(note.State == NoteKind::NONE ? std::string() : std::to_string((int)note.State) + note.Text);
}


void Shell_Draw_Backup_Note(ShellCanvasClass & canvas, float x, float y, ShellAlignType align)
{
	auto const note = Commander::Auto_Backup_Note();
	if (note.State == NoteKind::NONE) return;
	unsigned const ink = note.State == NoteKind::FAILED ? SHELL_RED : note.State == NoteKind::DONE ? SHELL_GREEN : SHELL_AMBER;
	char const * const label = note.State == NoteKind::FAILED ? "CLOUD BACKUP FAILED" : "CLOUD BACKUP";
	float const lw = canvas.Measure(label, SHELL_FONT_MONO, 24.0f, 0.12f);
	float const tw = canvas.Measure(note.Text.c_str(), SHELL_FONT_BODY, 26.0f);
	if (align == SHELL_ALIGN_RIGHT) x -= 28.0f + lw + 24.0f + tw;
	canvas.Ellipse(x + 8.0f, y + 15.0f, 8.0f, 8.0f, ink);
	canvas.Text(x + 28.0f, y, label, SHELL_FONT_MONO, 24.0f, ink, SHELL_ALIGN_LEFT, 0.12f);
	canvas.Text(x + 28.0f + lw + 24.0f, y - 2.0f, note.Text.c_str(), SHELL_FONT_BODY, 26.0f, SHELL_SOFT);
}


bool Shell_Restore_Saves(void)
{
	if (!Commander::Backup_Linked()) return(false);
	RestoreScreenClass screen;
	screen.Run();
	return(screen.Changed());
}


bool Shell_Finish_Backup(void)
{
	if (!Shell_Dialogs_Available() || !Commander::Auto_Backup_Flush()) return(true);
	FinishScreenClass screen;
	screen.Outcome();
	screen.Begin();
	int result = -1;
	// Its own loop, so that the game also closes while another window has the focus.
	while (result == -1) {
		Commander::Auto_Backup_Service();
		Call_Back();
		Windows_Message_Handler();
		result = screen.Outcome();
		if (result == -1) result = screen.Step();
		Sleep(GameInFocus ? 1 : 50);
	}
	screen.End();
	return(result == 1);
}
