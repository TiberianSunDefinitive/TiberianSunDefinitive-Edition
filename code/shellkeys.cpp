/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 hotkey editor. It edits the same command table the keyboard dialog does and saves
// it to the same file.

#include "always.h"

#include "shellsetup.h"

#include "_command.h"
#include "ccfile.h"
#include "ccini.h"
#include "cdfile.h"
#include "command.h"
#include "gamemode.h"
#include "globals.h"
#include "goptions.h"
#include "horde.h"
#include "hotkeyhelp.h"
#include "house.h"
#include "init.h"
#include "keyboard.h"
#include "language/language.h"
#include "modkeys.h"
#include "msgbox.h"
#include "ownrdraw.h"
#include "scenario.h"
#include "session.h"
#include "shellscreen.h"
#include "video.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace {

enum KeyHitType {
	KH_CATEGORY,
	KH_COMMAND,
	KH_SCROLL,
	KH_SET,
	KH_CLEAR,
	KH_CANCEL,
	KH_RESET,
	KH_SAVE,
};

int const MODIFIER_BITS = WWKEY_SHIFT_BIT | WWKEY_CTRL_BIT | WWKEY_ALT_BIT;

struct ModifierRowType {
	char const * Name;
	char const * Description;
	KeyNumType * Key1;
	KeyNumType * Key2;
};

ModifierRowType const _Modifiers[] = {
	{"Force Move", "Hold while clicking to force selected units to move instead of attacking or entering.", &Options.KeyForceMove1, &Options.KeyForceMove2},
	{"Force Attack", "Hold while clicking to force selected units to attack terrain, friendly units or neutral objects.", &Options.KeyForceAttack1, &Options.KeyForceAttack2},
	{"Add to Selection", "Hold while clicking or boxing to add units to or toggle units in the selection.", &Options.KeySelect1, &Options.KeySelect2},
	{"Queue Move", "Hold while issuing move orders to queue a path of waypoints.", &Options.KeyQueueMove1, &Options.KeyQueueMove2},
};

int const MODIFIER_ROW_COUNT = (int)(sizeof(_Modifiers) / sizeof(_Modifiers[0]));
char const * const MODIFIER_CATEGORY = "Modifiers";

struct KeyEntryType {
	CommandClass const * Command;
	int ModifierIndex;
	std::string Name;
	std::string Description;
};


class HotkeyScreenClass : public ShellScreenClass
{
	public:
		HotkeyScreenClass(void);

		// Test only: picks the named command in its category and draws the screen into a BMP.
		void Shoot(char const * command, char const * path);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual bool Modal_Backdrop_Rect(int & x, int & y, int & w, int & h) const override
		{
			if (!GameActive || Video_Shell_Presenting()) return(ShellScreenClass::Modal_Backdrop_Rect(x, y, w, h));
			return(Design_Rect_To_Backdrop(SHELL_MARGIN - 24.0f, 72.0f, SHELL_CONTENT_W + 48.0f, SHELL_FOOT_Y + SHELL_FOOT_H - 48.0f, x, y, w, h));
		}
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual bool Tick(DWORD now) override;
		virtual int Abandoned(void) override {Init_Hotkeys(); Restore_Modifiers(); return(0);}
		virtual void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Chip_Theme(dt, Holo_Page_Theme(), true, 1.0f);
			holo.Add_Page();
			PageMarquees.Pass();
		}

	private:
		void Fill_Commands(void);
		int Key_Of(KeyEntryType const & entry) const;
		void Unbind(KeyEntryType const & entry);
		void Assign(KeyEntryType const & entry, int key);
		void Restore_Modifiers(void);
		void Keep_Visible(void);
		std::string Key_Name(int key) const;
		KeyEntryType const * Current(void) const;

		std::vector<std::string> Categories;
		int Category;
		std::vector<KeyEntryType> Entries;
		KeyNumType SavedModifiers[MODIFIER_ROW_COUNT];
		int Selected;
		int Scroll;
		int Rows;
		bool Capturing;
		std::string Status;
		bool Changed;
};


HotkeyScreenClass::HotkeyScreenClass(void) :
	Categories(),
	Category(0),
	Entries(),
	SavedModifiers(),
	Selected(0),
	Scroll(0),
	Rows(18),
	Capturing(false),
	Status(),
	Changed(false)
{
	if (Video_Shell_Presenting()) {
		// Opened from the Options page on the holotable, it is a page on the holotable too (queue/w2/holopages-2520.md,
		// part 2). GameActive is set from the first scenario's preparation on, so it cannot tell the front end from a
		// game; the holotable presents only on the front end.
		Use_Holotable();
	} else if (GameActive) {
		Use_Backdrop(165);
		Use_MenuStudio_Skin();
	}
	for (int i = 0; i < MODIFIER_ROW_COUNT; i++) {
		SavedModifiers[i] = *_Modifiers[i].Key1;
	}
	for (int index = 0; index < AllCommands.Count(); index++) {
		char const * name = AllCommands[index]->Get_Category();
		if (name == nullptr) continue;
		bool known = false;
		for (std::string const & category : Categories) {
			if (stricmp(category.c_str(), name) == 0) known = true;
		}
		if (!known) Categories.push_back(name);
	}
	Categories.push_back(MODIFIER_CATEGORY);
	Fill_Commands();
}


void HotkeyScreenClass::Fill_Commands(void)
{
	Entries.clear();
	if (Category < 0 || Category >= (int)Categories.size()) {
		return;
	}
	if (stricmp(Categories[Category].c_str(), MODIFIER_CATEGORY) == 0) {
		for (int i = 0; i < MODIFIER_ROW_COUNT; i++) {
			Entries.push_back({nullptr, i, _Modifiers[i].Name, _Modifiers[i].Description});
		}
	} else {
		for (int index = 0; index < AllCommands.Count(); index++) {
			CommandClass const * command = AllCommands[index];
			char const * name = command->Get_Category();
			if (name != nullptr && stricmp(name, Categories[Category].c_str()) == 0) {
				char const * raw_name = command->Get_Display_Name();
				std::string display_name = (raw_name != nullptr) ? raw_name : "";
				char const * raw_desc = command->Get_Description();
				std::string desc = (raw_desc != nullptr) ? raw_desc : "";
				Entries.push_back({command, -1, std::move(display_name), std::move(desc)});
			}
		}
	}
	Selected = 0;
	Scroll = 0;
	Capturing = false;
}


void HotkeyScreenClass::Shoot(char const * command, char const * path)
{
	for (int category = 0; category < (int)Categories.size(); category++) {
		Category = category;
		Fill_Commands();
		for (int index = 0; index < (int)Entries.size(); index++) {
			if (Entries[index].Command != nullptr && strcmp(Entries[index].Command->Get_Unique_Name(), command) == 0) {
				Selected = index;
				Scroll = std::max(0, index - 3);
				Snapshot(path, 1920, 1080);
				return;
			}
		}
	}
}


KeyEntryType const * HotkeyScreenClass::Current(void) const
{
	if (Selected < 0 || Selected >= (int)Entries.size()) return(nullptr);
	return(&Entries[Selected]);
}


int HotkeyScreenClass::Key_Of(KeyEntryType const & entry) const
{
	if (entry.ModifierIndex >= 0) {
		return((int)*_Modifiers[entry.ModifierIndex].Key1);
	}
	for (int index = 0; index < HotkeyCommands.Count(); index++) {
		if (HotkeyCommands.Fetch_By_Position(index) == entry.Command) {
			return(HotkeyCommands.Fetch_ID_By_Position(index));
		}
	}
	return(0);
}


void HotkeyScreenClass::Unbind(KeyEntryType const & entry)
{
	if (entry.ModifierIndex >= 0) {
		*_Modifiers[entry.ModifierIndex].Key1 = KN_NONE;
		*_Modifiers[entry.ModifierIndex].Key2 = KN_NONE;
		return;
	}
	for (int key = Key_Of(entry); key != 0; key = Key_Of(entry)) {
		HotkeyCommands.Remove_Index(key);
	}
}


void HotkeyScreenClass::Restore_Modifiers(void)
{
	for (int i = 0; i < MODIFIER_ROW_COUNT; i++) {
		*_Modifiers[i].Key1 = SavedModifiers[i];
		*_Modifiers[i].Key2 = SavedModifiers[i];
	}
}


/// <summary>
/// Gives the command or held modifier the key, taking the key off whatever command held it before.
/// </summary>
void HotkeyScreenClass::Assign(KeyEntryType const & entry, int key)
{
	Status.clear();
	if (entry.ModifierIndex >= 0) {
		*_Modifiers[entry.ModifierIndex].Key1 = (KeyNumType)key;
		*_Modifiers[entry.ModifierIndex].Key2 = (KeyNumType)key;
		Changed = true;
		return;
	}
	if (HotkeyCommands.Is_Present(key)) {
		CommandClass const * previous = HotkeyCommands[key];
		if (previous != nullptr && previous != entry.Command) {
			Status = "TOOK " + Shell_Upper(Key_Name(key).c_str()) + " FROM " + Shell_Upper(previous->Get_Display_Name());
		}
	}
	Unbind(entry);
	HotkeyCommands.Remove_Index(key);
	HotkeyCommands.Add_Index(key, entry.Command);
	Changed = true;
}


std::string HotkeyScreenClass::Key_Name(int key) const
{
	if (key == 0) {
		return(std::string());
	}
	char buffer[128];
	buffer[0] = '\0';
	Build_Hotkey_String((KeyNumType)key, buffer);
	return(std::string(buffer));
}


void HotkeyScreenClass::Keep_Visible(void)
{
	if (Selected < Scroll) Scroll = Selected;
	if (Selected >= Scroll + Rows) Scroll = Selected - Rows + 1;
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)Entries.size() - Rows));
}


bool HotkeyScreenClass::Tick(DWORD now)
{
	// The capture prompt pulses while it waits for a key.
	return(Capturing);
}


void HotkeyScreenClass::Render(ShellCanvasClass & canvas)
{
	if (GameActive && !Video_Shell_Presenting()) {
		float const fx = SHELL_MARGIN - 24.0f, fy = 72.0f, fw = SHELL_CONTENT_W + 48.0f, fh = SHELL_FOOT_Y + SHELL_FOOT_H - 48.0f;
		Shell_Modal_Backing(canvas, fx, fy, fw, fh);
		unsigned const trim = Holo_Page_Nod() ? 0xFF371Eu : 0xFFAD55u;
		canvas.Fill(fx, fy, fw, 3.0f, trim);
		canvas.Fill(fx, fy + fh - 3.0f, fw, 3.0f, trim);
	}
	std::vector<ShellTileType> tiles = {
		{"COMMANDS", std::to_string(AllCommands.Count() + MODIFIER_ROW_COUNT), SHELL_WHITE, SHELL_BLACK},
		{"STATUS", Changed ? "UNSAVED" : "SAVED", Changed ? SHELL_AMBER : SHELL_GREEN, SHELL_BLACK},
	};
	Header(canvas, "HOTKEYS", "", tiles);

	// Categories.
	float navx = SHELL_MARGIN;
	float navw = 600.0f;
	float ny = SHELL_BODY_Y;
	for (int index = 0; index < (int)Categories.size() && ny + 92.0f < SHELL_FOOT_Y - 40.0f; index++) {
		bool on = index == Category;
		bool hover = Is_Hover(KH_CATEGORY, index);
		// The open category is the focus mark (item 9); the list is one column.
		bool const end = index + 1 == (int)Categories.size() || ny + 102.0f + 92.0f >= SHELL_FOOT_Y - 40.0f;
		unsigned const ink = Shell_Open_Cell(canvas, navx, ny, navw, 92.0f, 10.0f, index == 0, end, on, hover).Ink;
		Fit_Line(canvas, navx + 32.0f, ny + 28.0f, navw - 64.0f, Shell_Upper(Categories[index].c_str()).c_str(), SHELL_FONT_DISPLAY, 28.0f, ink, SHELL_ALIGN_LEFT, 0.08f);
		Hit(navx, ny, navw, 92.0f, KH_CATEGORY, index);
		ny += 102.0f;
	}

	// Commands.
	float listx = navx + navw + 40.0f;
	float listw = 1640.0f;
	float listy = SHELL_BODY_Y;
	float listh = SHELL_FOOT_Y - 40.0f - listy;
	float rowh = 72.0f;
	Panel(canvas, listx, listy, listw, listh);
	canvas.Text(listx + 32.0f, listy + 22.0f, "COMMAND", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(listx + listw - 64.0f, listy + 22.0f, "KEY", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	float rowsy = listy + 78.0f;
	Rows = std::max(1, (int)((listh - 86.0f) / rowh));
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)Entries.size() - Rows));
	Hit(listx, rowsy, listw, Rows * rowh, KH_COMMAND, -1);
	for (int row = 0; row < Rows && Scroll + row < (int)Entries.size(); row++) {
		int index = Scroll + row;
		KeyEntryType const & entry = Entries[index];
		float ry = rowsy + row * rowh;
		bool selected = index == Selected;
		bool hover = Is_Hover(KH_COMMAND, index);
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (selected) {
			// The chosen command's block is the focus mark (item 9).
			mark = Shell_Focus(canvas, listx + 8.0f, ry, listw - 48.0f, rowh - 6.0f);
		} else if (hover) {
			canvas.Fill(listx + 8.0f, ry, listw - 48.0f, rowh - 6.0f, SHELL_PANEL2);
		}
		if (row + 1 < Rows && index + 1 < (int)Entries.size()) Shell_Row_Rule(canvas, listx + 32.0f, ry + rowh - 4.0f, listw - 96.0f);
		Fit_Line(canvas, listx + 32.0f, ry + 16.0f, listw - 620.0f, entry.Name.c_str(), SHELL_FONT_BODY, 30.0f, selected ? mark.Ink : SHELL_WHITE);
		std::string key = Key_Name(Key_Of(entry));
		if (!key.empty()) {
			float kw = canvas.Measure(key.c_str(), SHELL_FONT_MONO, 24.0f) + 32.0f;
			float kx = listx + listw - 64.0f - kw;
			canvas.Text(kx + 16.0f, ry + 20.0f, key.c_str(), SHELL_FONT_MONO, 24.0f, selected ? mark.Ink : SHELL_SOFT);
		} else {
			canvas.Text(listx + listw - 64.0f, ry + 20.0f, SHELL_EN_DASH, SHELL_FONT_MONO, 24.0f, selected ? mark.InkSoft : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		}
		Hit(listx + 8.0f, ry, listw - 48.0f, rowh - 6.0f, KH_COMMAND, index);
	}
	if ((int)Entries.size() > Rows) {
		float trackh = Rows * rowh;
		float thumb = std::max(60.0f, trackh * Rows / Entries.size());
		float ty = rowsy + (trackh - thumb) * (Scroll / (float)(Entries.size() - Rows));
		canvas.Fill(listx + listw - 24.0f, rowsy, 8.0f, trackh, SHELL_RULE);
		canvas.Fill(listx + listw - 24.0f, ty, 8.0f, thumb, Is_Hover_Id(KH_SCROLL) ? SHELL_WHITE : SHELL_SOFT);
		Hit(listx + listw - 36.0f, rowsy, 32.0f, trackh, KH_SCROLL, 0, SHELL_HIT_DRAG);
	}

	// The command or modifier picked, its key, and the capture.
	float px = listx + listw + 40.0f;
	float pw = SHELL_MARGIN + SHELL_CONTENT_W - px;
	Panel(canvas, px, listy, pw, listh);
	float y = Panel_Head(canvas, px, listy, pw, "CMD", "ASSIGNMENT", SHELL_BLUE) + 40.0f;
	KeyEntryType const * entry = Current();
	if (entry != nullptr) {
		std::vector<std::string> title = Shell_Wrap(canvas, entry->Name.c_str(), SHELL_FONT_DISPLAY, 36.0f, pw - 80.0f);
		for (std::string const & line : title) {
			canvas.Text(px + 40.0f, y, line.c_str(), SHELL_FONT_DISPLAY, 36.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.04f);
			y += 52.0f;
		}
		y += 16.0f;
		std::vector<std::string> lines = Shell_Wrap(canvas, entry->Description.c_str(), SHELL_FONT_BODY, 28.0f, pw - 80.0f);
		for (std::string const & line : lines) {
			canvas.Text(px + 40.0f, y, line.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
			y += 42.0f;
		}

		y = std::max(y + 40.0f, listy + 620.0f);
		canvas.Text(px + 40.0f, y, "CURRENT KEY", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		float boxy = y + 34.0f;
		float boxh = 150.0f;
		if (Capturing) {
			int pulse = 120 + (int)(100.0f * (0.5f + 0.5f * std::sin(GetTickCount() / 160.0f)));
			canvas.Fill(px + 40.0f, boxy, pw - 80.0f, boxh, SHELL_AMBER, pulse);
			canvas.Text(px + pw / 2.0f, boxy + 36.0f, "PRESS A KEY", SHELL_FONT_DISPLAY, 40.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);
			char const * hint = (entry->ModifierIndex >= 0) ? ("PRESS ANY KEY OR MODIFIER " SHELL_DOT " ESC TO CANCEL") : ("WITH SHIFT, CTRL OR ALT IF YOU LIKE " SHELL_DOT " ESC TO CANCEL");
			canvas.Text(px + pw / 2.0f, boxy + 96.0f, hint, SHELL_FONT_MONO, 20.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);
		} else {
			std::string key = Key_Name(Key_Of(*entry));
			canvas.Fill(px + 40.0f, boxy, pw - 80.0f, boxh, SHELL_BLACK);
			canvas.Text(px + pw / 2.0f, boxy + 46.0f, key.empty() ? "NOT ASSIGNED" : key.c_str(), SHELL_FONT_DISPLAY, 44.0f, key.empty() ? SHELL_MUTED : SHELL_WHITE, SHELL_ALIGN_CENTER, 0.08f);
		}

		float by = boxy + boxh + 32.0f;
		float bw = (pw - 80.0f - 24.0f) / 2.0f;
		Button(canvas, px + 40.0f, by, bw, 96.0f, Capturing ? "WAITING" SHELL_ELLIPSIS : "SET KEY", KH_SET, 0, true, !Capturing);
		Button(canvas, px + 40.0f + bw + 24.0f, by, bw, 96.0f, "CLEAR", KH_CLEAR, 0, false, Key_Of(*entry) != 0);

		if (!Status.empty()) {
			std::vector<std::string> notes = Shell_Wrap(canvas, Status.c_str(), SHELL_FONT_MONO, 22.0f, pw - 80.0f);
			float ny2 = by + 130.0f;
			for (std::string const & line : notes) {
				canvas.Text(px + 40.0f, ny2, line.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_AMBER, SHELL_ALIGN_LEFT, 0.1f);
				ny2 += 34.0f;
			}
		}
	}

	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "CANCEL", KH_CANCEL, 0, false);
	Button(canvas, SHELL_MARGIN + 464.0f, SHELL_FOOT_Y, 520.0f, SHELL_FOOT_H, "RESET ALL", KH_RESET, 0, false);
	Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - 560.0f, SHELL_FOOT_Y, 560.0f, SHELL_FOOT_H, "SAVE", KH_SAVE, 0, true);
}


void HotkeyScreenClass::Drag(int id, int arg, float fraction)
{
	if (id == KH_SCROLL) {
		Scroll = (int)(fraction * std::max(0, (int)Entries.size() - Rows) + 0.5f);
	}
}


void HotkeyScreenClass::Wheel(int id, int arg, int steps)
{
	if (id == KH_COMMAND || id == KH_SCROLL) {
		Scroll = std::clamp(Scroll - steps * 3, 0, std::max(0, (int)Entries.size() - Rows));
	} else if (id == KH_CATEGORY) {
		Category = std::clamp(Category - steps, 0, std::max(0, (int)Categories.size() - 1));
		Fill_Commands();
	}
}


int HotkeyScreenClass::Click(int id, int arg, int direction)
{
	if (Capturing && id != KH_SET) {
		Capturing = false;
	}

	switch (id) {
		case KH_CATEGORY:
			if (arg != Category) {
				Category = arg;
				Fill_Commands();
				Status.clear();
			}
			break;

		case KH_COMMAND:
			if (arg >= 0) {
				Selected = arg;
				Status.clear();
			}
			break;

		case KH_SET:
			if (Current() != nullptr) {
				Capturing = true;
				Status.clear();
			}
			break;

		case KH_CLEAR:
			if (Current() != nullptr) {
				Unbind(*Current());
				Changed = true;
				Status.clear();
			}
			break;

		case KH_CANCEL:
			Init_Hotkeys();
			Restore_Modifiers();
			return(0);

		case KH_RESET:
			if (WWMessageBox()._Process(TXT_RESET_HOTKEYS, 1, TXT_YES, TXT_NO, TXT_NONE, false) == 0) {
				// Only the player's own file goes; the defaults a deployment ships remain.
				CCFileClass file("KEYBOARD.INI");
				file.Delete();
				Options.Reset_Modifier_Keys();
				Init_Hotkeys();
				for (int i = 0; i < MODIFIER_ROW_COUNT; i++) {
					SavedModifiers[i] = *_Modifiers[i].Key1;
				}
				Options.Save_Settings();
				Changed = false;
				Status = "KEYS RESET TO THE DEFAULTS";
			}
			break;

		case KH_SAVE: {
			CCINIClass ini;
			ini.Clear();
			for (int index = 0; index < AllCommands.Count(); index++) {
				CommandClass const * command = AllCommands[index];
				int bound = 0;
				for (int h = 0; h < HotkeyCommands.Count(); h++) {
					if (HotkeyCommands.Fetch_By_Position(h) == command) {
						bound = HotkeyCommands.Fetch_ID_By_Position(h);
						break;
					}
				}
				ini.Put_Int("Hotkey", command->Get_Unique_Name(), bound);
			}
			ini.Put_Int("Hotkey", ModKeys::KEY_FORCE_MOVE, static_cast<int>(Options.KeyForceMove1));
			ini.Put_Int("Hotkey", ModKeys::KEY_FORCE_ATTACK, static_cast<int>(Options.KeyForceAttack1));
			ini.Put_Int("Hotkey", ModKeys::KEY_SELECT, static_cast<int>(Options.KeySelect1));
			ini.Put_Int("Hotkey", ModKeys::KEY_QUEUE_MOVE, static_cast<int>(Options.KeyQueueMove1));
			CCINIClass::Save_Host_Edits_To_File("KEYBOARD.INI", ini);
			Options.Save_Settings();
			return(1);
		}
	}
	return(-1);
}


int HotkeyScreenClass::Key(int code, int key)
{
	if (Capturing) {
		if (code == VK_LWIN || code == VK_RWIN) {
			return(-1);
		}
		bool const is_mod = (code == VK_SHIFT || code == VK_CONTROL || code == VK_MENU || code == VK_LSHIFT || code == VK_RSHIFT ||
			code == VK_LCONTROL || code == VK_RCONTROL || code == VK_LMENU || code == VK_RMENU);
		KeyEntryType const * entry = Current();
		if (entry != nullptr && entry->ModifierIndex >= 0) {
			if (code == VK_ESCAPE && (key & MODIFIER_BITS) == 0) {
				Capturing = false;
				return(-1);
			}
			int norm = code;
			if (norm == VK_LSHIFT || norm == VK_RSHIFT) norm = VK_SHIFT;
			if (norm == VK_LCONTROL || norm == VK_RCONTROL) norm = VK_CONTROL;
			if (norm == VK_LMENU || norm == VK_RMENU) norm = VK_MENU;
			Capturing = false;
			Assign(*entry, norm);
			return(-1);
		}
		// The modifiers alone are not a command key; the capture waits for what they go with.
		if (is_mod) {
			return(-1);
		}
		if (code == VK_ESCAPE && (key & MODIFIER_BITS) == 0) {
			Capturing = false;
			return(-1);
		}
		Capturing = false;
		if (entry != nullptr) {
			Assign(*entry, code | (key & MODIFIER_BITS));
		}
		return(-1);
	}

	switch (code) {
		case VK_ESCAPE:
			Init_Hotkeys();
			Restore_Modifiers();
			return(0);
		case VK_RETURN:
			if (Current() != nullptr) Capturing = true;
			break;
		case VK_DELETE:
		case VK_BACK:
			if (Current() != nullptr) {
				Unbind(*Current());
				Changed = true;
			}
			break;
		case VK_UP:
			Selected = std::max(0, Selected - 1);
			Keep_Visible();
			break;
		case VK_DOWN:
			Selected = std::min((int)Entries.size() - 1, Selected + 1);
			Keep_Visible();
			break;
		case VK_LEFT:
		case VK_RIGHT:
			if (!Categories.empty()) {
				int count = (int)Categories.size();
				Category = (Category + (code == VK_LEFT ? count - 1 : 1)) % count;
				Fill_Commands();
			}
			break;
	}
	return(-1);
}


enum HelpHitType {
	HH_CATEGORY,
	HH_ROW,
	HH_SCROLL,
	HH_CLOSE,
};

std::string Format_Key_Label(int key)
{
	if (key == 0) {
		return(std::string());
	}
	char buffer[128];
	buffer[0] = '\0';
	Build_Hotkey_String((KeyNumType)key, buffer);
	return(std::string(buffer));
}

struct CommandBindings {
	int PrimaryKeyCode = 0;
	std::string Label;
};

CommandBindings Collect_Bindings_For(CommandClass const * command)
{
	CommandBindings result;
	for (int index = 0; index < HotkeyCommands.Count(); index++) {
		if (HotkeyCommands.Fetch_By_Position(index) == command) {
			int const code = HotkeyCommands.Fetch_ID_By_Position(index);
			if (result.PrimaryKeyCode == 0) {
				result.PrimaryKeyCode = code;
			}
			std::string const formatted = Format_Key_Label(code);
			if (!formatted.empty()) {
				if (!result.Label.empty()) {
					result.Label += ", ";
				}
				result.Label += formatted;
			}
		}
	}
	return(result);
}

HotkeyHelp::SessionContext Build_Help_Context(void)
{
	HotkeyHelp::SessionContext ctx;
	ctx.InScenario = ScenarioActive;
	ctx.IsCampaign = (Session.Type == GAME_NORMAL);
	ctx.IsSkirmish = (Session.Type == GAME_SKIRMISH);
	ctx.IsMultiplayer = (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH);
	ctx.IsReplay = Session.Play != 0;
	ctx.IsObserver = (PlayerPtr != NULL && PlayerPtr->IsObserver);
	ctx.AlliesAllowed = Session.Options.AlliesAllowed;
	ctx.AllianceFixed = (Scen != NULL && Scen->Special.IsAllianceFixed);
	ctx.IsHordeMode = Horde::Is_Active();
	ctx.IsDropMode = (GameModes::Active().DropZones > 0);
#ifdef _DEBUG
	ctx.IsDebugBuild = true;
#endif
	ctx.DeveloperAllowed = !ctx.IsMultiplayer && (ctx.IsDebugBuild || Debug_Flag);
	return(ctx);
}

class HotkeyHelpScreenClass : public ShellScreenClass
{
	public:
		HotkeyHelpScreenClass(void);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Wheel(int id, int arg, int steps) override;

	private:
		void Filter_Category(void);
		void Keep_Visible(void);
		HotkeyHelp::HelpRow const * Current(void) const;

		std::vector<HotkeyHelp::HelpRow> AllRows;
		std::vector<HotkeyHelp::HelpRow const *> VisibleRows;
		std::vector<std::string> Categories;
		int Category;
		int Selected;
		int Scroll;
		int Rows;
};

HotkeyHelpScreenClass::HotkeyHelpScreenClass(void) :
	AllRows(),
	VisibleRows(),
	Categories(),
	Category(0),
	Selected(0),
	Scroll(0),
	Rows(18)
{
	if (Video_Shell_Presenting()) {
		Use_Holotable();
	} else if (GameActive) {
		Use_Backdrop(215);
	}

	std::vector<HotkeyHelp::CommandInput> inputs;
	inputs.reserve((size_t)AllCommands.Count() + (size_t)MODIFIER_ROW_COUNT);
	for (int index = 0; index < AllCommands.Count(); index++) {
		CommandClass const * command = AllCommands[index];
		CommandBindings const bindings = Collect_Bindings_For(command);
		char const * raw_unique = command->Get_Unique_Name();
		char const * raw_name = command->Get_Display_Name();
		char const * raw_cat = command->Get_Category();
		char const * raw_desc = command->Get_Description();
		inputs.push_back({
			raw_unique != nullptr ? raw_unique : "",
			raw_name != nullptr ? raw_name : "",
			raw_cat != nullptr ? raw_cat : "",
			raw_desc != nullptr ? raw_desc : "",
			bindings.Label,
			bindings.PrimaryKeyCode,
			false
		});
	}
	for (int i = 0; i < MODIFIER_ROW_COUNT; i++) {
		int const key_code = (int)*_Modifiers[i].Key1;
		inputs.push_back({
			_Modifiers[i].Name,
			_Modifiers[i].Name,
			MODIFIER_CATEGORY,
			_Modifiers[i].Description,
			Format_Key_Label(key_code),
			key_code,
			true
		});
	}

	AllRows = HotkeyHelp::Build_Rows(inputs, Build_Help_Context());
	Categories.push_back("ALL");
	for (HotkeyHelp::HelpRow const & row : AllRows) {
		bool known = false;
		for (std::string const & existing : Categories) {
			if (stricmp(existing.c_str(), row.Category.c_str()) == 0) {
				known = true;
				break;
			}
		}
		if (!known) {
			Categories.push_back(row.Category);
		}
	}
	Filter_Category();
}

void HotkeyHelpScreenClass::Filter_Category(void)
{
	VisibleRows.clear();
	if (Category <= 0 || Category >= (int)Categories.size()) {
		for (HotkeyHelp::HelpRow const & row : AllRows) {
			VisibleRows.push_back(&row);
		}
	} else {
		std::string const & wanted = Categories[Category];
		for (HotkeyHelp::HelpRow const & row : AllRows) {
			if (stricmp(row.Category.c_str(), wanted.c_str()) == 0) {
				VisibleRows.push_back(&row);
			}
		}
	}
	Selected = 0;
	Scroll = 0;
}

void HotkeyHelpScreenClass::Keep_Visible(void)
{
	if (Selected < Scroll) Scroll = Selected;
	if (Selected >= Scroll + Rows) Scroll = Selected - Rows + 1;
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)VisibleRows.size() - Rows));
}

HotkeyHelp::HelpRow const * HotkeyHelpScreenClass::Current(void) const
{
	if (Selected < 0 || Selected >= (int)VisibleRows.size()) return(nullptr);
	return(VisibleRows[Selected]);
}

void HotkeyHelpScreenClass::Render(ShellCanvasClass & canvas)
{
	int unavailable_count = 0;
	int conflict_count = 0;
	for (HotkeyHelp::HelpRow const & row : AllRows) {
		if (!row.Available) unavailable_count++;
		if (row.Conflict) conflict_count++;
	}
	std::vector<ShellTileType> tiles = {
		{"VISIBLE", std::to_string(AllRows.size()), SHELL_WHITE, SHELL_BLACK},
		{"CONFLICTS", std::to_string(conflict_count), conflict_count > 0 ? SHELL_AMBER : SHELL_GREEN, SHELL_BLACK},
		{"LOCKED", std::to_string(unavailable_count), unavailable_count > 0 ? SHELL_MUTED : SHELL_GREEN, SHELL_BLACK},
	};
	Header(canvas, "HOTKEY HELP", "READ-ONLY " SHELL_DOT " CURRENT COMMANDS AND BINDINGS", tiles);

	float navx = SHELL_MARGIN;
	float navw = 600.0f;
	float ny = SHELL_BODY_Y;
	for (int index = 0; index < (int)Categories.size() && ny + 92.0f < SHELL_FOOT_Y - 40.0f; index++) {
		bool const on = index == Category;
		bool const hover = Is_Hover(HH_CATEGORY, index);
		bool const end = index + 1 == (int)Categories.size() || ny + 102.0f + 92.0f >= SHELL_FOOT_Y - 40.0f;
		unsigned const ink = Shell_Open_Cell(canvas, navx, ny, navw, 92.0f, 10.0f, index == 0, end, on, hover).Ink;
		Fit_Line(canvas, navx + 32.0f, ny + 28.0f, navw - 64.0f, Shell_Upper(Categories[index].c_str()).c_str(), SHELL_FONT_DISPLAY, 28.0f, ink, SHELL_ALIGN_LEFT, 0.08f);
		Hit(navx, ny, navw, 92.0f, HH_CATEGORY, index);
		ny += 102.0f;
	}

	float listx = navx + navw + 40.0f;
	float listw = SHELL_MARGIN + SHELL_CONTENT_W - listx;
	float listy = SHELL_BODY_Y;
	float desc_h = 220.0f;
	float listh = SHELL_FOOT_Y - 40.0f - listy - desc_h - 24.0f;
	float rowh = 68.0f;
	Panel(canvas, listx, listy, listw, listh);
	canvas.Text(listx + 32.0f, listy + 22.0f, "COMMAND", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(listx + listw - 660.0f, listy + 22.0f, "CATEGORY / STATE", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	canvas.Text(listx + listw - 64.0f, listy + 22.0f, "KEY", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
	float rowsy = listy + 76.0f;
	Rows = std::max(1, (int)((listh - 86.0f) / rowh));
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)VisibleRows.size() - Rows));
	Hit(listx, rowsy, listw, Rows * rowh, HH_ROW, -1);

	for (int row_i = 0; row_i < Rows && Scroll + row_i < (int)VisibleRows.size(); row_i++) {
		int const index = Scroll + row_i;
		HotkeyHelp::HelpRow const & entry = *VisibleRows[index];
		float const ry = rowsy + row_i * rowh;
		bool const selected = index == Selected;
		bool const hover = Is_Hover(HH_ROW, index);
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (selected) {
			mark = Shell_Focus(canvas, listx + 8.0f, ry, listw - 48.0f, rowh - 6.0f);
		} else if (hover) {
			canvas.Fill(listx + 8.0f, ry, listw - 48.0f, rowh - 6.0f, SHELL_PANEL2);
		}
		if (row_i + 1 < Rows && index + 1 < (int)VisibleRows.size()) {
			Shell_Row_Rule(canvas, listx + 32.0f, ry + rowh - 4.0f, listw - 96.0f);
		}

		unsigned const name_ink = selected ? mark.Ink : (entry.Available ? SHELL_WHITE : SHELL_MUTED);
		Fit_Line(canvas, listx + 32.0f, ry + 16.0f, listw - 720.0f, entry.DisplayName.c_str(), SHELL_FONT_BODY, 28.0f, name_ink);

		std::string state_text = entry.Category;
		unsigned state_ink = selected ? mark.InkSoft : SHELL_MUTED;
		if (!entry.Available) {
			state_text = "UNAVAILABLE";
			state_ink = selected ? mark.InkSoft : SHELL_AMBER;
		} else if (entry.Conflict) {
			state_text = "[CONFLICT] " + entry.Category;
			state_ink = selected ? mark.Ink : SHELL_AMBER;
		}
		Fit_Line(canvas, listx + listw - 660.0f, ry + 18.0f, 340.0f, Shell_Upper(state_text.c_str()).c_str(), SHELL_FONT_MONO, 20.0f, state_ink);

		if (!entry.Unbound) {
			unsigned const key_ink = selected ? mark.Ink : (entry.Conflict ? SHELL_AMBER : (entry.Available ? SHELL_SOFT : SHELL_MUTED));
			canvas.Text(listx + listw - 64.0f, ry + 18.0f, entry.KeyLabel.c_str(), SHELL_FONT_MONO, 24.0f, key_ink, SHELL_ALIGN_RIGHT);
		} else {
			canvas.Text(listx + listw - 64.0f, ry + 18.0f, SHELL_EN_DASH, SHELL_FONT_MONO, 24.0f, selected ? mark.InkSoft : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		}
		Hit(listx + 8.0f, ry, listw - 48.0f, rowh - 6.0f, HH_ROW, index);
	}

	if ((int)VisibleRows.size() > Rows) {
		float const trackh = Rows * rowh;
		float const thumb = std::max(60.0f, trackh * Rows / VisibleRows.size());
		float const ty = rowsy + (trackh - thumb) * (Scroll / (float)(VisibleRows.size() - Rows));
		canvas.Fill(listx + listw - 24.0f, rowsy, 8.0f, trackh, SHELL_RULE);
		canvas.Fill(listx + listw - 24.0f, ty, 8.0f, thumb, Is_Hover_Id(HH_SCROLL) ? SHELL_WHITE : SHELL_SOFT);
		Hit(listx + listw - 36.0f, rowsy, 32.0f, trackh, HH_SCROLL, 0, SHELL_HIT_DRAG);
	}

	float const descy = listy + listh + 24.0f;
	Panel(canvas, listx, descy, listw, desc_h);
	float const body_y = Panel_Head(canvas, listx, descy, listw, "INFO", "DESCRIPTION", SHELL_BLUE) + 24.0f;
	HotkeyHelp::HelpRow const * current = Current();
	if (current != nullptr) {
		std::string summary = current->Description;
		if (!current->Available && !current->UnavailableReason.empty()) {
			summary += " (" + current->UnavailableReason + ")";
		} else if (current->Conflict) {
			summary += " (Conflicting key binding)";
		}
		std::vector<std::string> lines = Shell_Wrap(canvas, summary.c_str(), SHELL_FONT_BODY, 26.0f, listw - 64.0f);
		float ly = body_y;
		for (size_t i = 0; i < lines.size() && i < 3; i++) {
			canvas.Text(listx + 32.0f, ly, lines[i].c_str(), SHELL_FONT_BODY, 26.0f, current->Available ? SHELL_SOFT : SHELL_AMBER);
			ly += 38.0f;
		}
	}

	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "CLOSE", HH_CLOSE, 0, true);
}

void HotkeyHelpScreenClass::Drag(int id, int arg, float fraction)
{
	(void)arg;
	if (id == HH_SCROLL) {
		Scroll = (int)(fraction * std::max(0, (int)VisibleRows.size() - Rows) + 0.5f);
	}
}

void HotkeyHelpScreenClass::Wheel(int id, int arg, int steps)
{
	(void)arg;
	if (id == HH_ROW || id == HH_SCROLL) {
		Scroll = std::clamp(Scroll - steps * 3, 0, std::max(0, (int)VisibleRows.size() - Rows));
	} else if (id == HH_CATEGORY) {
		Category = std::clamp(Category - steps, 0, (int)Categories.size() - 1);
		Filter_Category();
	}
}

int HotkeyHelpScreenClass::Click(int id, int arg, int direction)
{
	(void)direction;
	if (id == HH_CATEGORY && arg != Category) {
		Category = arg;
		Filter_Category();
	} else if (id == HH_ROW && arg >= 0) {
		Selected = arg;
	} else if (id == HH_CLOSE) {
		return(0);
	}
	return(-1);
}

int HotkeyHelpScreenClass::Key(int code, int key)
{
	(void)key;
	switch (code) {
		case VK_ESCAPE:
			return(0);
		case VK_UP:
			Selected = std::max(0, Selected - 1);
			Keep_Visible();
			break;
		case VK_DOWN:
			Selected = std::min(std::max(0, (int)VisibleRows.size() - 1), Selected + 1);
			Keep_Visible();
			break;
		case VK_PRIOR:
			Selected = std::max(0, Selected - Rows);
			Keep_Visible();
			break;
		case VK_NEXT:
			Selected = std::min(std::max(0, (int)VisibleRows.size() - 1), Selected + Rows);
			Keep_Visible();
			break;
		case VK_HOME:
			Selected = 0;
			Keep_Visible();
			break;
		case VK_END:
			Selected = std::max(0, (int)VisibleRows.size() - 1);
			Keep_Visible();
			break;
		case VK_LEFT:
		case VK_RIGHT:
			if (!Categories.empty()) {
				int const count = (int)Categories.size();
				Category = (Category + (code == VK_LEFT ? count - 1 : 1)) % count;
				Filter_Category();
			}
			break;
	}
	return(-1);
}

}


/// <summary>
/// Runs the read-only hotkey help sheet.
/// </summary>
bool Shell_Hotkey_Help(void)
{
	if (!Shell_Dialogs_Available()) {
		return(false);
	}
	HotkeyHelpScreenClass screen;
	screen.Run();
	return(true);
}


/// <summary>
/// Runs the v2 hotkey editor in place of the keyboard dialog.
/// </summary>
/// <returns>bool; Did the editor run? If not, the dialog should be used.</returns>
bool Shell_Hotkey_Editor(void)
{
	if (!Shell_Dialogs_Available()) {
		return(false);
	}
	HotkeyScreenClass screen;
	screen.Run();
	return(true);
}


void Shell_Hotkeys_Shoot(char const * folder)
{
	if (folder == nullptr || folder[0] == '\0') {
		return;
	}
	HotkeyScreenClass screen;
	char path[MAX_PATH];
	std::snprintf(path, sizeof(path), "%s/hotkeys_quicksave.bmp", folder);
	screen.Shoot("QuickSave", path);
	std::snprintf(path, sizeof(path), "%s/hotkeys_quickload.bmp", folder);
	screen.Shoot("QuickLoad", path);
	// The other rows that hold function keys.
	static char const * const fkeyrows[] = {"Taunt1", "View1", "SetView1", "Superweapon1", "VisualMode"};
	for (char const * row : fkeyrows) {
		std::snprintf(path, sizeof(path), "%s/hotkeys_%s.bmp", folder, row);
		screen.Shoot(row, path);
	}
}


void Shell_Hotkeys_Holo_Shoot(char const * folder, char const * scheme)
{
	HotkeyScreenClass screen;
	screen.Holo_Shot_Page(folder, "hotkeys", scheme, [](ShellScreenClass & shown, void *) {
		shown.Shot_Key(VK_DOWN);
		shown.Shot_Hover(KH_COMMAND, 3);
	}, nullptr, "row");
	// The same page drawn flat (the holotable off), as it always was.
	{
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/p2_hotkeys_%s_flat_1920x1080.bmp", folder, scheme);
		screen.Snapshot(path, 1920, 1080);
	}
}
