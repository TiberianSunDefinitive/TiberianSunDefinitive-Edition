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
#include "commander.h"
#include "commanderbinding.h"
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
#include "shellscroll.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <string>
#include <vector>


namespace {

enum RecordHitType {
	HIT_RECORD = 5,
	HIT_LINK,
	HIT_LINK_BACK,
	HIT_PROFILE_SCROLL,
	HIT_TYPE
};


/// <summary>
/// Makes a profile the one in use, and brings the settings that follow the player across.
/// The shared file stays as it is; only the player's own sections are laid over it. The
/// profile's key bindings are read from its own folder, and the saved games the menu offers
/// are the ones in its saves folder from here on.
/// </summary>
/// <returns>bool; Was the profile opened?</returns>
bool Switch_To(char const * name)
{
	Commander::Auto_Backup_Forget();
	if (!Profiles.Select(name)) {
		return(false);
	}

	Options.Load_Settings();
	Session.Read_MultiPlayer_Settings();
	Init_Hotkeys();
	SaveManager.Autosave.Set_Interval(Options.AutoSaveInterval);
	return(true);
}


using RecordState = Commander::Binding::State;
char const * const LOCAL_TIP = "Stored on this PC only.";
char const * const EPIC_TIP = "Backs up campaign ranks, achievements, career totals and saved games to your Epic account.";
char const * const SIGN_IN_TIP = "This backup can only be restored on this PC. Sign in to Epic to reach it from any PC.";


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

			Read_Records();
			if (Names.empty()) Start_Create();
			for (int index = 0; index < (int)Names.size(); index++) {
				if (_stricmp(Names[index].c_str(), Profiles.Name().c_str()) == 0) {
					Pick(index);
					break;
				}
			}
		}

		virtual ~ProfileScreenClass(void) override
		{
			if (Linking) End_Link();
		}

	protected:
		virtual float Box_Width(void) const override {return(1500.0f);}
		virtual float Box_Height(void) const override {return(1056.0f);}
		virtual int Abandoned(void) override {return(0);}
		virtual int Navigation_Page(void) const override {return(Linking ? 2 : Creating ? 1 : 0);}
		HoloRectType Navigation_Region(void) const override
		{
			float const top = 84.0f;
			return {60.0f, top, Box_Width() - 120.0f, Box_Height() - 176.0f - top};
		}

		virtual void Render(ShellCanvasClass & canvas) override
		{
			float w = Box_Width();
			float h = Box_Height();
			Panel(canvas, 0.0f, 0.0f, w, h);
			unsigned const trim = Shell_Highlight(canvas);
			canvas.Fill(0.0f, 0.0f, w, 3.0f, trim);
			canvas.Fill(0.0f, h - 3.0f, w, 3.0f, trim);
			if (Linking) {
				Render_Link(canvas);
				return;
			}
			Panel_Head(canvas, 0.0f, 0.0f, w, "PRF", Creating ? "NEW PROFILE" : "PLAYER PROFILES", trim);
			if (Creating) Render_Create(canvas);
			else Render_List(canvas);
			Render_Themes(canvas);

			if (!Message.empty()) Fit_Line(canvas, 60.0f, 850.0f, w - 120.0f, Message.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_RED);
			float const by = h - 152.0f;
			Button(canvas, 60, by, 440, 104, "CANCEL", 1, 2, false);
			if (Creating) {
				Button(canvas, w - 500, by, 440, 104, "CREATE", 1, 1, true, !Text.empty());
			} else {
				Button(canvas, 530, by, 440, 104, "NEW PROFILE", 1, 1, false);
				Button(canvas, w - 500, by, 440, 104, Active_Selected() ? "APPLY" : "SWITCH", 1, 0, true, !Names.empty());
			}
		}

		void Render_List(ShellCanvasClass & canvas)
		{
			float const w = Box_Width();

			float listx = 60.0f;
			float listy = 112.0f;
			float listw = w - 120.0f;
			float rowh = 76.0f;
			Motion_Panel(listx, listy, listw, Rows * rowh);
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
				ShellFocusInkType mark{};
				if (selected) {
					mark = Shell_Focus(canvas, listx + 4.0f, ry + 4.0f, listw - 8.0f, rowh - 8.0f);
				} else if (hover) {
					canvas.Fill(listx + 4.0f, ry + 4.0f, listw - 8.0f, rowh - 8.0f, SHELL_PANEL2);
				}
				if (row + 1 < Rows && index + 1 < count) Shell_Row_Rule(canvas, listx + 32.0f, ry + rowh - 1.0f, listw - 64.0f);
				Fit_Line(canvas, listx + 32.0f, ry + 18.0f, listw - 560.0f, Shell_From_Ansi(Names[index].c_str()).c_str(), SHELL_FONT_BODY, 32.0f, selected ? mark.Ink : SHELL_WHITE);
				if (active) {
					canvas.Text(listx + listw - 380.0f, ry + 24.0f, "ACTIVE", SHELL_FONT_MONO, 22.0f, selected ? mark.Accent : SHELL_GREEN, SHELL_ALIGN_RIGHT, 0.14f);
				}
				bool const linked = Records[index] == RecordState::Linked;
				bool const upgrade = Needs_Account(index);
				bool const manage = upgrade || Can_Link(index);
				float const type_x = listx + listw - 320.0f;
				Hit(listx + 4.0f, ry + 4.0f, listw - (manage ? 328.0f : 8.0f), rowh - 8.0f, 2, index);
				if (manage) {
					Button(canvas, type_x, ry + 6.0f, 282, 64, upgrade ? "SIGN IN" : "LINK EPIC", HIT_RECORD, index, false);
				} else {
					canvas.Text(type_x + 250.0f, ry + 24.0f, linked ? "EPIC" : "LOCAL", SHELL_FONT_MONO, 22.0f,
						selected ? mark.Ink : SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.12f);
				}
				Tip(type_x, ry + 4.0f, 282, 68, upgrade ? SIGN_IN_TIP : linked ? "Linked to Epic. Cloud backup is under Options, Online." : manage ? EPIC_TIP : LOCAL_TIP);
			}
			if (ScrollBar.Draw(canvas, listx + listw, listy, Rows * rowh, count, Rows, Scroll, Is_Hover_Id(HIT_PROFILE_SCROLL))) {
				Hit(listx + listw - ScrollBar.WIDTH, listy, ScrollBar.WIDTH, Rows * rowh, HIT_PROFILE_SCROLL, 0, SHELL_HIT_DRAG);
			}
		}

		void Render_Create(ShellCanvasClass & canvas)
		{
			float const x = 60.0f;
			float const width = Box_Width() - 120.0f;
			Motion_Panel(x, 136, width, 386);
			canvas.Text(x, 152, "NAME", SHELL_FONT_MONO, 22, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			Shell_Entry_Ground(canvas, x, 196, width, 100, true, false);
			float const tw = Fit_Field(canvas, x + 28, 224, width - 64, Shell_From_Ansi(Text.c_str()).c_str(),
				SHELL_FONT_BODY_BOLD, 32, SHELL_WHITE);
			if ((GetTickCount() / 500) % 2 == 0) canvas.Fill(x + 28 + tw, 222, 3, 44, Shell_Highlight(canvas));

			canvas.Text(x, 376, "PROFILE TYPE", SHELL_FONT_MONO, 22, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			float const bw = (width - 16.0f) * 0.5f;
			for (int i = 0; i < 2; ++i) {
				float const left = x + i * (bw + 16.0f);
				bool const on = NewEpic == (i == 1);
				bool const enabled = i == 0 || Can_Link_New();
				bool const hover = enabled && Is_Hover(HIT_TYPE, i);
				auto const mark = Shell_Open_Tab(canvas, left, 420, bw, 102, on, hover);
				unsigned const ink = on ? mark.Ink : !enabled ? SHELL_MUTED : hover ? SHELL_WHITE : SHELL_SOFT;
				if (!enabled) Icon(canvas, SHELL_ICON_LOCK, left + 56, 471, 20, ink);
				canvas.Text(left + bw * 0.5f, 451, i == 0 ? "LOCAL" : "EPIC", SHELL_FONT_DISPLAY, 32, ink, SHELL_ALIGN_CENTER);
				if (enabled) Hit(left, 420, bw, 102, HIT_TYPE, i, SHELL_HIT_BUTTON);
				Tip(left, 420, bw, 102, i == 0 ? LOCAL_TIP : enabled ? EPIC_TIP : !ShowRecord
					? "Cloud backup requires the Epic profile helper." : "Only one profile can link to Epic on this device.");
			}
		}

		void Render_Themes(ShellCanvasClass & canvas)
		{
			float const x = 60.0f;
			float const width = Box_Width() - 120.0f;
			Motion_Panel(x, 614, width, 218);
			canvas.Text(x, 614, "MENU THEME", SHELL_FONT_MONO, 22, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			static char const * const labels[] = {"AUTO", "NEUTRAL", "GDI", "NOD"};
			static char const * const tips[] = {"Follow your faction in the World Domination Tour.", "Neutral theme", "GDI theme", "Nod theme"};
			float const bw = (width - 48.0f) * 0.25f;
			for (int t = 0; t < 4; t++) {
				float const left = x + t * (bw + 16.0f);
				float const cx = left + bw * 0.5f;
				bool const on = (Creating ? NewTheme : SelectedTheme) == t;
				bool const hover = Is_Hover(4, t);
				auto const mark = Shell_Open_Tab(canvas, left, 656, bw, 172, on, hover);
				int const alpha = on || hover ? 255 : 175;
				if (t == 0) {
					PageLogos.Add(canvas, 0, SPIN_GDI, cx - 86, 682, 90, on || hover, alpha);
					PageLogos.Add(canvas, 1, SPIN_NOD, cx - 4, 682, 90, on || hover, alpha);
				} else if (t == 1 && !PageLogos.Add(canvas, 2, SPIN_EVA, cx - 94, 629, 188, on || hover, alpha)) {
					int iw = 0, ih = 0;
					if (Shell_Image_Size("EVA.PNG", iw, ih) && iw > 0 && ih > 0) {
						float const scale = std::min(168.0f / iw, 104.0f / ih);
						canvas.Draw_Image("EVA.PNG", cx - iw * scale * 0.5f, 723 - ih * scale * 0.5f, iw * scale, ih * scale, alpha);
					}
				} else if (t > 1 && !PageLogos.Add(canvas, 1 + t, Holo_Side_Spin(t == 3), cx - 54, 669, 108, on || hover, alpha)) {
					canvas.Draw_Image(t == 3 ? "NOD.PNG" : "GDI.PNG", cx - 52, 671, 104, 104, alpha);
				}
				canvas.Text(cx, 783, labels[t], SHELL_FONT_MONO, 22, on ? mark.Ink : hover ? SHELL_WHITE : SHELL_SOFT, SHELL_ALIGN_CENTER, 0.12f);
				Hit(left, 656, bw, 172, 4, t, SHELL_HIT_BUTTON);
				Tip(left, 656, bw, 172, tips[t]);
			}
		}

		virtual bool Tick(DWORD now) override
		{
			if (Linking) {
				if (!Online) return(false);
				auto const phase = Online->State();
				Online->Tick();
				if (Online->State() == Commander::Phase::REVIEW) {
					Online->Back_Up(true);
				} else if (phase != Online->State() && Online->State() == Commander::Phase::DONE) {
					auto const saves = Online->Remote_Saves();
					Profiles.Note_Backup({"", saves.Count, saves.Bytes, Online->Left_Out()});
					Profiles.Set_Auto_Backup(true);
				}
				return(phase != Online->State() || ShownStatus != Online->Message());
			}
			// The caret blinks in the name field.
			return(Creating && (now / 500) % 2 != ((now - 20) / 500) % 2);
		}

		virtual void Drag(int id, int, float fraction) override
		{
			if (!Linking && !Creating && id == HIT_PROFILE_SCROLL) Scroll = ScrollBar.Drag(fraction);
		}

		virtual void Release(int, int) override {ScrollBar.Release();}

		virtual void Wheel(int id, int arg, int steps) override
		{
			if (Linking || Creating) return;
			Scroll = std::clamp(Scroll - steps, 0, std::max(0, (int)Names.size() - Rows));
		}

		virtual int Click(int id, int arg, int direction) override
		{
			if (direction <= 0) return(-1);
			if (Linking) {
				if (id == HIT_LINK_BACK) return(Close_Link());
				if (id == HIT_LINK) Start_Link();
				return(-1);
			}
			if (id == HIT_RECORD && !Creating && arg >= 0 && arg < (int)Names.size() && (Can_Link(arg) || Needs_Account(arg))) {
				Pick(arg);
				Open_Link();
				return(-1);
			}
			if (id == 4 && arg >= 0 && arg <= 3) {
				(Creating ? NewTheme : SelectedTheme) = arg;
				return(-1);
			}
			if (Creating && id == HIT_TYPE) {
				NewEpic = arg == 1 && Can_Link_New();
				return(-1);
			}
			if (!Creating && id == 2) {
				Pick(arg);
				return(-1);
			}
			if (id == 1) {
				if (arg == 2) return(Cancel());
				if (arg == 0 && !Creating) return(Act_Switch());
				if (arg == 1) {
					if (Creating) return(Act_Create());
					Start_Create();
				}
			}
			return(-1);
		}

		virtual bool Text_Active(void) const override {return(Creating);}

		virtual int Key(int code, int key) override
		{
			if (code == VK_ESCAPE) return(Linking ? Close_Link() : Cancel());
			if (Linking) {
				if (code != VK_RETURN) return(-1);
				if (Online && Online->State() == Commander::Phase::DONE) return(Close_Link());
				Start_Link();
				return(-1);
			}
			if (code == VK_RETURN) return(Creating ? Act_Create() : Act_Switch());
			if (!Creating) {
				if (code == VK_UP) Pick(std::max(0, Selected - 1));
				if (code == VK_DOWN) Pick(std::min((int)Names.size() - 1, Selected + 1));
				if (code == 'N') Start_Create();
				if (code == VK_LEFT || code == VK_RIGHT) SelectedTheme = (SelectedTheme + (code == VK_LEFT ? 3 : 1)) % 4;
				return(-1);
			}

			switch (code) {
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
		void Read_Records(void)
		{
			Records.clear();
			for (auto const & name : Names) Records.push_back(Commander::Binding::Inspect(Profiles.Root(), name));
			Account = Profiles.Cloud_Account();
		}

		bool Is_Active(int index) const {return(_stricmp(Names[index].c_str(), Profiles.Name().c_str()) == 0);}

		bool Can_Link(int index) const {return(Is_Active(index) && Can_Link_New());}

		// Linked before Epic sign-in existed, or signed out since.
		bool Needs_Account(int index) const
		{
			return(ShowRecord && !Account && Records[index] == RecordState::Linked && Is_Active(index));
		}

		bool Can_Link_New(void) const
		{
			return(ShowRecord && std::none_of(Records.begin(), Records.end(), [](RecordState state) {return(state == RecordState::Linked);}));
		}

		void Start_Create(void)
		{
			Creating = true;
			NewEpic = false;
			NewTheme = SelectedTheme;
			Text.clear();
			Message.clear();
		}

		int Cancel(void)
		{
			if (!Creating || Names.empty()) return(RefreshOnClose ? 1 : 0);
			Creating = false;
			Message.clear();
			return(-1);
		}

		void Open_Link(void)
		{
			Linking = true;
			WasLinked = Records[Selected] == RecordState::Linked;
			Message.clear();
			Commander::Auto_Backup_Hold(true);
		}

		// Does nothing while the profile is being linked, or once it is.
		void Start_Link(void)
		{
			if (Online && Online->State() != Commander::Phase::FAILED) return;
			Online = std::make_unique<Commander::Session>();
			// Lets the browser come to the front of the game.
			AllowSetForegroundWindow(ASFW_ANY);
			Online->Read(true);
			RefreshOnClose = true;
		}

		void End_Link(void)
		{
			// The link holds from its first write on, so what did not go through is left to the automatic backup.
			if (Online && !WasLinked && Commander::Backup_Linked()) Profiles.Set_Auto_Backup(true);
			Online.reset();
			Linking = false;
			Commander::Auto_Backup_Hold(false);
		}

		int Close_Link(void)
		{
			End_Link();
			if (Created) return(1);
			Read_Records();
			return(-1);
		}

		void Save_Theme(int theme)
		{
			Options.ShellTheme = theme;
			Options.Save_Settings();
			auto & holo = HoloShellClass::Get();
			holo.Set_Scheme_Theme(Shell_Resolve_Theme(holo.Tour_Side()));
		}

		bool Active_Selected(void) const
		{
			return(!ScenarioActive && Selected >= 0 && Selected < (int)Names.size()
				&& _stricmp(Names[Selected].c_str(), Profiles.Name().c_str()) == 0);
		}

		void Render_Link(ShellCanvasClass & canvas)
		{
			using Commander::Phase;
			float const x = 60.0f;
			float const w = Box_Width() - x * 2.0f;
			Phase const phase = Online ? Online->State() : Phase::IDLE;
			bool const busy = phase == Phase::READING || phase == Phase::REVIEW || phase == Phase::SAVING;
			auto const content = Navigation_Region();
			Motion_Panel(x, content.Y, w, content.H);
			Panel_Head(canvas, 0.0f, 0.0f, Box_Width(), "PRF", "LINK EPIC", Shell_Highlight(canvas));
			canvas.Text(x, 122.0f, "PROFILE", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			Fit_Line(canvas, x + 168.0f, 112.0f, w - 168.0f, Shell_From_Ansi(Profiles.Name().c_str()).c_str(), SHELL_FONT_BODY_BOLD, 36.0f, SHELL_WHITE);

			float y = 210.0f;
			for (char const * text : {
				"You sign in to Epic in your web browser. This turns on cloud backup: while you are in the menus, the game sends your saved games, campaign ranks, achievements and career totals to your Epic account.",
				"On a new PC, link a profile to the same Epic account. Then open the saved games list and choose Restore Saves.",
				"You can switch the backup off at any time under Options, Online."}) {
				for (std::string const & line : Shell_Wrap(canvas, text, SHELL_FONT_BODY, 32.0f, w)) {
					canvas.Text(x, y, line.c_str(), SHELL_FONT_BODY, 32.0f, SHELL_SOFT);
					y += 48.0f;
				}
				y += 28.0f;
			}

			ShownStatus = Online ? Online->Message() : "";
			std::string status = ShownStatus;
			if (phase == Phase::DONE) {
				auto const waiting = Online->Restorable().size();
				status = waiting ? "Linked. Epic Cloud has " + std::to_string(waiting) + (waiting == 1 ? " file" : " files")
					+ " to restore from the saved games list." : "Linked. Cloud backup is on. " + ShownStatus;
			}
			if (busy) Icon(canvas, SHELL_ICON_BUSY, x + 22.0f, 760.0f, 22.0f, SHELL_AMBER);
			Fit_Line(canvas, busy ? x + 68.0f : x, 742.0f, busy ? w - 68.0f : w, status.c_str(), SHELL_FONT_BODY, 32.0f,
				phase == Phase::FAILED ? SHELL_RED : phase == Phase::DONE ? SHELL_GREEN : SHELL_WHITE);

			float const by = Box_Height() - 152.0f;
			Button(canvas, x, by, 440.0f, 104.0f, phase == Phase::DONE ? "DONE" : busy ? "CANCEL" : "NOT NOW", HIT_LINK_BACK, 0, phase == Phase::DONE);
			if (!busy && phase != Phase::DONE) {
				Button(canvas, x + w - 440.0f, by, 440.0f, 104.0f, phase == Phase::FAILED ? "TRY AGAIN" : "SIGN IN", HIT_LINK, 0, true);
			}
		}

		void Pick(int index)
		{
			if (index < 0 || index >= (int)Names.size()) return;
			Selected = index;
			SelectedTheme = Active_Selected() ? Options.ShellTheme : std::clamp(Profiles.Menu_Theme(Names[index].c_str(), Options.ShellTheme), 0, 3);
			Message.clear();
			if (Selected < Scroll) Scroll = Selected;
			if (Selected >= Scroll + Rows) Scroll = Selected - Rows + 1;
		}

		int Act_Switch(void)
		{
			if (Selected < 0 || Selected >= (int)Names.size()) return(-1);

			bool const change = !Active_Selected();
			if (change && !Switch_To(Names[Selected].c_str())) {
				Message = "Could not open that profile.";
				return(-1);
			}
			if (SelectedTheme != Options.ShellTheme) Save_Theme(SelectedTheme);
			return(change || RefreshOnClose ? 1 : 0);
		}

		int Act_Create(void)
		{
			if (Text.empty()) {
				Message = "Enter a name.";
				return(-1);
			}
			if (!ProfileClass::Is_Valid_Name(Text.c_str())) {
				Message = "Choose a different name. Use letters, numbers, spaces, - or _.";
				return(-1);
			}
			for (std::string const & name : Names) {
				if (_stricmp(name.c_str(), Text.c_str()) == 0) {
					Message = "That name is already in use.";
					return(-1);
				}
			}
			if (!Profiles.Create(Text.c_str()) || !Switch_To(Text.c_str())) {
				Message = "Could not create the profile.";
				return(-1);
			}
			Save_Theme(NewTheme);
			if (!NewEpic || !Can_Link_New()) return(1);
			Creating = false;
			Created = true;
			RefreshOnClose = true;
			Selected = (int)Names.size();
			Names.push_back(Text);
			Records.push_back(RecordState::Local);
			Open_Link();
			return(-1);
		}

		std::vector<std::string> Names;
		std::vector<RecordState> Records;
		bool Creating = false;
		bool Created = false;
		bool NewEpic = false;
		int NewTheme = 0;
		int SelectedTheme = 0;
		int Selected;
		int Scroll;
		ShellRowScrollClass ScrollBar;
		int Rows;
		std::string Text;
		std::string Message;
		bool const ShowRecord = !ScenarioActive && Commander::Available();
		bool Linking = false;
		bool Account = false;
		bool WasLinked = false;
		bool RefreshOnClose = false;
		std::unique_ptr<Commander::Session> Online;
		std::string ShownStatus;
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
	screen.Shot_Key('N');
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
