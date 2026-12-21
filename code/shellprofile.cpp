/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellprofile.h"

#include "_keyboar.h"
#include "_rules.h"
#include "ccfile.h"
#include "ccini.h"
#include "dbgprint.h"
#include "globals.h"
#include "goptions.h"
#include "init.h"
#include "keyboard.h"
#include "options.h"
#include "profile.h"
#include "savemgr.h"
#include "session.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "shellholo.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>


namespace {

/// <summary>
/// Makes a profile the one in use, and brings the settings that follow the player across.
/// The shared file stays as it is; only the player's own sections are laid over it. The
/// profile's key bindings are read from its own folder, and the saved games the menu offers
/// are the ones in its saves folder from here on.
/// </summary>
/// <returns>bool; Was the profile opened?</returns>
bool Switch_To(char const * name)
{
	if (!Profiles.Select(name)) {
		return(false);
	}

	Options.Load_Settings();
	Session.Read_MultiPlayer_Settings();
	Init_Hotkeys();
	SaveManager.Autosave.Set_Interval(Options.AutoSaveInterval);
	return(true);
}


class ProfileScreenClass : public ShellScreenClass
{
	public:
		ProfileScreenClass(void) :
			Names(Profiles.List()),
			Selected(0),
			Scroll(0),
			Rows(6),
			Text(),
			Message()
		{
			Use_Backdrop(170);
			Use_MenuStudio_Skin();

			std::sort(Names.begin(), Names.end(), [](std::string const & a, std::string const & b) {
				return(_stricmp(a.c_str(), b.c_str()) < 0);
			});

			for (int index = 0; index < (int)Names.size(); index++) {
				if (_stricmp(Names[index].c_str(), Profiles.Name().c_str()) == 0) {
					Selected = index;
				}
			}
		}

	protected:
		virtual float Box_Width(void) const override {return(1500.0f);}
		virtual float Box_Height(void) const override {return(1240.0f);}
		virtual int Abandoned(void) override {return(0);}

		virtual void Render(ShellCanvasClass & canvas) override
		{
			float w = Box_Width();
			float h = Box_Height();
			Panel(canvas, 0.0f, 0.0f, w, h);
			unsigned const trim = Holo_Page_Nod() ? 0xFF371Eu : 0xFFAD55u;
			canvas.Fill(0.0f, 0.0f, w, 3.0f, trim);
			canvas.Fill(0.0f, h - 3.0f, w, 3.0f, trim);
			Panel_Head(canvas, 0.0f, 0.0f, w, "PRF", "PLAYER PROFILES", SHELL_AMBER);

			float listx = 60.0f;
			float listy = 150.0f;
			float listw = w - 120.0f;
			float rowh = 76.0f;
			int count = (int)Names.size();
			Scroll = std::clamp(Scroll, 0, std::max(0, count - Rows));

			canvas.Fill(listx, listy, listw, Rows * rowh, SHELL_BLACK, 160);
			Hit(listx, listy, listw, Rows * rowh, 3, 0);

			for (int row = 0; row < Rows && Scroll + row < count; row++) {
				int index = Scroll + row;
				float ry = listy + row * rowh;
				bool selected = index == Selected;
				bool hover = Is_Hover(2, index);
				bool active = _stricmp(Names[index].c_str(), Profiles.Name().c_str()) == 0;
				unsigned ink = SHELL_WHITE;
				if (selected) {
					// The chosen profile's block is the focus mark (item 9).
					ink = Shell_Focus(canvas, listx + 4.0f, ry + 4.0f, listw - 8.0f, rowh - 8.0f).Ink;
				} else if (hover) {
					canvas.Fill(listx + 4.0f, ry + 4.0f, listw - 8.0f, rowh - 8.0f, SHELL_PANEL2);
				}
				if (row + 1 < Rows && index + 1 < count) Shell_Row_Rule(canvas, listx + 32.0f, ry + rowh - 1.0f, listw - 64.0f);
				Fit_Line(canvas, listx + 32.0f, ry + 18.0f, listw - 360.0f, Shell_From_Ansi(Names[index].c_str()).c_str(), SHELL_FONT_BODY, 32.0f, ink);
				if (active) {
					canvas.Text(listx + listw - 32.0f, ry + 24.0f, "ACTIVE", SHELL_FONT_MONO, 22.0f, selected ? ink : SHELL_GREEN, SHELL_ALIGN_RIGHT, 0.14f);
				}
				Hit(listx + 4.0f, ry + 4.0f, listw - 8.0f, rowh - 8.0f, 2, index);
			}
			if (count > Rows) {
				float const trackh = Rows * rowh;
				float const thumb = std::max(48.0f, trackh * Rows / (float)count);
				float const ty = listy + (trackh - thumb) * (Scroll / (float)std::max(1, count - Rows));
				canvas.Fill(listx + listw - 16.0f, listy, 8.0f, trackh, SHELL_RULE);
				canvas.Fill(listx + listw - 16.0f, ty, 8.0f, thumb, SHELL_SOFT);
			}

			float ey = listy + Rows * rowh + 40.0f;
			canvas.Text(listx, ey, "NEW PROFILE", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			Shell_Entry_Ground(canvas, listx, ey + 32.0f, listw, 80.0f, true, false);
			// On the holotable the name being typed is fitted to its field (never cut; its end shows); flat as before.
			std::string const typed = Shell_From_Ansi(Text.c_str());
			float tw = Holo_Drawing(canvas) ? Fit_Field(canvas, listx + 28.0f, ey + 52.0f, listw - 64.0f, typed.c_str(), SHELL_FONT_BODY_BOLD, 32.0f, SHELL_WHITE)
				: canvas.Text(listx + 28.0f, ey + 52.0f, typed.c_str(), SHELL_FONT_BODY_BOLD, 32.0f, SHELL_WHITE);
			if ((GetTickCount() / 500) % 2 == 0) {
				canvas.Fill(listx + 32.0f + tw, ey + 50.0f, 3.0f, 44.0f, SHELL_GREEN);
			}
			if (Text.empty()) {
				canvas.Text(listx + 28.0f, ey + 52.0f, "TYPE A NAME, THEN CREATE", SHELL_FONT_BODY, 32.0f, SHELL_MUTED);
			}
			if (!Message.empty()) {
				canvas.Text(listx, ey + 128.0f, Message.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_RED, SHELL_ALIGN_LEFT, 0.1f);
			}

			// Inline MenuStudio theme / faction switcher (AUTO / UNASSIGNED / GDI / NOD).
			float const th_y = ey + 174.0f;
			canvas.Text(listx, th_y, "MENU THEME", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			static char const * const _tnames[4] = {"AUTO", "NEUTRAL", "GDI", "NOD"};
			float const tw_btn = (listw - 36.0f) * 0.25f;
			for (int t = 0; t < 4; t++) {
				float const bx = listx + (float)t * (tw_btn + 12.0f);
				bool const on = (std::clamp(Options.ShellTheme, 0, 3) == t);
				bool const hv = Is_Hover(4, t);
				unsigned const col = (t == 3) ? 0xFF371Eu : (t == 2 ? 0xFFAD55u : SHELL_GREEN);
				canvas.Fill(bx, th_y + 32.0f, tw_btn, 64.0f, on ? col : SHELL_PANEL2, on ? 68 : (hv ? 160 : 120));
				canvas.Fill(bx, th_y + 32.0f, tw_btn, 2.0f, on ? col : (hv ? SHELL_WHITE : SHELL_RULE));
				canvas.Text(bx + tw_btn * 0.5f, th_y + 48.0f, _tnames[t], SHELL_FONT_MONO, 22.0f, on ? SHELL_WHITE : SHELL_SOFT, SHELL_ALIGN_CENTER, 0.12f);
				Hit(bx, th_y + 32.0f, tw_btn, 64.0f, 4, t, SHELL_HIT_BUTTON);
			}

			float bw = 440.0f;
			float by = h - 48.0f - 104.0f;
			bool can_select = Selected >= 0 && Selected < count;
			Button(canvas, w - 60.0f - bw, by, bw, 104.0f, "SWITCH", 1, 0, Text.empty(), can_select);
			Button(canvas, w - 60.0f - bw * 2.0f - 24.0f, by, bw, 104.0f, "CREATE", 1, 1, !Text.empty(), !Text.empty());
			Button(canvas, w - 60.0f - bw * 3.0f - 48.0f, by, bw, 104.0f, "CANCEL", 1, 2, false);
		}

		virtual bool Tick(DWORD now) override
		{
			// The caret blinks in the name field.
			return((now / 500) % 2 != ((now - 20) / 500) % 2);
		}

		virtual void Wheel(int id, int arg, int steps) override
		{
			Scroll = std::clamp(Scroll - steps, 0, std::max(0, (int)Names.size() - Rows));
		}

		virtual int Click(int id, int arg, int direction) override
		{
			if (id == 4 && arg >= 0 && arg <= 3) {
				Options.ShellTheme = arg;
				Options.Save_Settings();
				HoloShellClass::Get().Set_Scheme_Theme(Shell_Resolve_Theme_Option(Options.ShellTheme, 0));
				return(-1);
			}
			if (id == 2) {
				Selected = arg;
				Message.clear();
				return(-1);
			}
			if (id == 1) {
				switch (arg) {
					case 0: return(Act_Switch());
					case 1: return(Act_Create());
					default: return(0);
				}
			}
			return(-1);
		}

		// The name field is always open for typing, so held keys repeat.
		virtual bool Text_Active(void) const override {return(true);}

		virtual int Key(int code, int key) override
		{
			switch (code) {
				case VK_ESCAPE:
					return(0);
				case VK_RETURN:
					return(Text.empty() ? Act_Switch() : Act_Create());
				case VK_UP:
					Pick(std::max(0, Selected - 1));
					return(-1);
				case VK_DOWN:
					Pick(std::min((int)Names.size() - 1, Selected + 1));
					return(-1);
				case VK_BACK:
					if (!Text.empty()) Text.pop_back();
					Message.clear();
					return(-1);
			}

			char ch = Keyboard->To_ASCII((KeyNumType)key);
			if ((std::isalnum((unsigned char)ch) || ch == ' ' || ch == '_' || ch == '-') && Text.size() < 32) {
				Text.push_back(ch);
				Message.clear();
			}
			return(-1);
		}

	private:
		void Pick(int index)
		{
			if (index < 0 || index >= (int)Names.size()) return;
			Selected = index;
			Message.clear();
			if (Selected < Scroll) Scroll = Selected;
			if (Selected >= Scroll + Rows) Scroll = Selected - Rows + 1;
		}

		int Act_Switch(void)
		{
			if (Selected < 0 || Selected >= (int)Names.size()) return(-1);

			// Switching to the profile already in use is nothing to do.
			if (_stricmp(Names[Selected].c_str(), Profiles.Name().c_str()) == 0) {
				return(0);
			}
			if (!Switch_To(Names[Selected].c_str())) {
				Message = "COULD NOT OPEN THAT PROFILE";
				return(-1);
			}
			return(1);
		}

		int Act_Create(void)
		{
			if (Text.empty()) {
				Message = "ENTER A NAME FIRST";
				return(-1);
			}
			if (!ProfileClass::Is_Valid_Name(Text.c_str())) {
				Message = "USE LETTERS, NUMBERS, SPACE, - AND _ ; NO SPACE AT THE ENDS";
				return(-1);
			}
			for (std::string const & name : Names) {
				if (_stricmp(name.c_str(), Text.c_str()) == 0) {
					Message = "A PROFILE WITH THAT NAME ALREADY EXISTS";
					return(-1);
				}
			}
			if (!Profiles.Create(Text.c_str()) || !Switch_To(Text.c_str())) {
				Message = "COULD NOT CREATE THAT PROFILE";
				return(-1);
			}
			return(1);
		}

		std::vector<std::string> Names;
		int Selected;
		int Scroll;
		int Rows;
		std::string Text;
		std::string Message;
};

}


int Shell_Profile_Picker(void)
{
	if (!Shell_Dialogs_Available() || !Shell_Menu_Available()) {
		return(-1);
	}

	ProfileScreenClass screen;
	return(screen.Run() == 1 ? 1 : 0);
}


void Shell_Profile_Holo_Shoot(void (*shoot)(void *, char const *), void * context)
{
	ProfileScreenClass screen;
	screen.Begin();
	screen.Shot_Modal_Frame();
	shoot(context, "open");
	for (int vk : {(int)'C', (int)'O', (int)'M', (int)'M', (int)'A', (int)'N', (int)'D', (int)'E', (int)'R'}) {
		screen.Shot_Key(vk);
	}
	screen.Shot_Modal_Frame();
	shoot(context, "typing");
	screen.End();
	// The same window drawn flat (the holotable off), as it always was.
	char const * const folder = Holo_Shot_Folder();
	if (folder != nullptr) {
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/p2_profile_%s_flat_1920x1080.bmp", folder, HoloShellClass::Get().Scheme_Nod() ? "nod" : "gdi");
		screen.Snapshot(path, 1920, 1080);
	}
}
