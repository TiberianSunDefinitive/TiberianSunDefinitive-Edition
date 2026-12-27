/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shelldialogs.h"

#include "_keyboar.h"
#include "addon.h"
#include "bgfxbackend.h"
#include "conquer.h"
#include "data.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "getcpu.h"
#include "globals.h"
#include "goptions.h"
#include "house.h"
#include "houstype.h"
#include "init.h"
#include "keyboard.h"
#include "language/language.h"
#include "loaddlg.h"
#include "mainopt.h"
#include "msgbox.h"
#include "opents_build.h"
#include "ownrdraw.h"
#include "preview.h"
#include "queue.h"
#include "savemgr.h"
#include "savethumb.h"
#include "shelldraw.h"
#include "xsurface.h"
#include "scenario.h"
#include "session.h"
#include "shellmenu.h"
#include "shellholo.h"
#include "shellscreen.h"
#include "video.h"
#include "_surface.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace {

// Game text is in the system code page; the shell draws UTF-8.
std::string From_Ansi(char const * text)
{
	if (text == nullptr || text[0] == '\0') {
		return(std::string());
	}
	int wide = MultiByteToWideChar(CP_ACP, 0, text, -1, nullptr, 0);
	if (wide <= 0) {
		return(std::string(text));
	}
	std::wstring buffer(wide, L'\0');
	MultiByteToWideChar(CP_ACP, 0, text, -1, &buffer[0], wide);
	int bytes = WideCharToMultiByte(CP_UTF8, 0, buffer.c_str(), -1, nullptr, 0, nullptr, nullptr);
	std::string out(bytes, '\0');
	WideCharToMultiByte(CP_UTF8, 0, buffer.c_str(), -1, &out[0], bytes, nullptr, nullptr);
	if (!out.empty() && out.back() == '\0') {
		out.pop_back();
	}
	return(out);
}


/// <summary>
/// Loads the picture kept beside a saved game as pixels the shell can draw.
/// </summary>
/// <param name="filename">The save game the picture belongs to.</param>
/// <returns>bool; Was there a picture?</returns>
bool Load_Save_Thumbnail(char const * filename, std::vector<uint32_t> & pixels, int & width, int & height)
{
	MapPreviewClass preview;
	if (!Save_Thumbnail_Read(filename, preview)) {
		return(false);
	}

	XSurface * surface = preview.Get_Preview_Surface();
	if (surface == nullptr || surface->Bytes_Per_Pixel() != 2 || surface->Get_Width() <= 0 || surface->Get_Height() <= 0) {
		return(false);
	}

	uint8_t const * base = (uint8_t const *)surface->Lock();
	if (base == nullptr) {
		return(false);
	}

	width = surface->Get_Width();
	height = surface->Get_Height();
	pixels.assign((size_t)width * height, 0xFF000000u);
	bool is565 = Shell_Surface_Is_565();
	int stride = surface->Stride();
	for (int y = 0; y < height; y++) {
		uint16_t const * row = (uint16_t const *)(base + y * stride);
		uint32_t * out = &pixels[(size_t)y * width];
		for (int x = 0; x < width; x++) {
			unsigned p = row[x];
			unsigned r, g, b;
			if (is565) {
				r = (p >> 11) & 0x1F; g = (p >> 5) & 0x3F; b = p & 0x1F;
				r = (r << 3) | (r >> 2); g = (g << 2) | (g >> 4); b = (b << 3) | (b >> 2);
			} else {
				r = (p >> 10) & 0x1F; g = (p >> 5) & 0x1F; b = p & 0x1F;
				r = (r << 3) | (r >> 2); g = (g << 3) | (g >> 2); b = (b << 3) | (b >> 2);
			}
			out[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
	surface->Unlock();
	return(true);
}


struct ChoiceType
{
	std::string Label;
	int Result;
	bool Enabled;
};


/*
**	A box of text with a row of choices under it, drawn over whatever is on screen. It stands
**	in for the message box and for the other small prompts that are only a question and its
**	answers.
*/
class PromptClass : public ShellScreenClass
{
	public:
		PromptClass(char const * code, char const * title, char const * message, std::vector<ChoiceType> const & choices, int defresult, int cancelresult);
		// Test only (HoloShot): draws the prompt into the modal layer once; the caller presents.
		void Shot_Frame(void) {Redraw_Holo(false);}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual int Abandoned(void) override {return(DefaultResult);}
		virtual float Box_Width(void) const override {return(WIDTH);}
		virtual float Box_Height(void) const override {return(Height);}

	private:
		static constexpr float WIDTH = 1560.0f;

		std::string Code;
		std::string Title;
		std::vector<std::string> Lines;
		std::vector<ChoiceType> Choices;
		int DefaultResult;
		int CancelResult;
		float Height;
};


PromptClass::PromptClass(char const * code, char const * title, char const * message, std::vector<ChoiceType> const & choices, int defresult, int cancelresult) :
	Code(code),
	Title(title),
	Lines(),
	Choices(choices),
	DefaultResult(defresult),
	CancelResult(cancelresult),
	Height(0.0f)
{
	Use_Backdrop(150);
	Use_MenuStudio_Skin();

	ShellCanvasClass measure;
	measure.Resize(8, 8);
	Lines = Shell_Wrap(measure, From_Ansi(message).c_str(), SHELL_FONT_BODY, 36.0f, WIDTH - 160.0f);
	while (!Lines.empty() && Lines.back().empty()) {
		Lines.pop_back();
	}
	Height = 70.0f + 60.0f + Lines.size() * 56.0f + 40.0f + (Choices.empty() ? 0.0f : 104.0f + 48.0f);
}


void PromptClass::Render(ShellCanvasClass & canvas)
{
	Panel(canvas, 0.0f, 0.0f, WIDTH, Height);
	Panel_Head(canvas, 0.0f, 0.0f, WIDTH, Code.c_str(), Title.c_str(), SHELL_AMBER);

	float y = 70.0f + 60.0f;
	for (std::string const & line : Lines) {
		canvas.Text(80.0f, y, line.c_str(), SHELL_FONT_BODY, 36.0f, SHELL_WHITE);
		y += 56.0f;
	}

	if (Choices.empty()) {
		return;
	}

	int count = (int)Choices.size();
	float gap = 24.0f;
	float bw = std::min(440.0f, (WIDTH - 160.0f - gap * (count - 1)) / count);
	float bx = WIDTH - 80.0f - (bw * count + gap * (count - 1));
	float by = Height - 48.0f - 104.0f;
	for (int index = 0; index < count; index++) {
		ChoiceType const & choice = Choices[index];
		Button(canvas, bx, by, bw, 104.0f, choice.Label.c_str(), 1, index, choice.Result == DefaultResult, choice.Enabled);
		bx += bw + gap;
	}
}


int PromptClass::Click(int id, int arg, int direction)
{
	if (id == 1 && arg >= 0 && arg < (int)Choices.size() && Choices[arg].Enabled) {
		return(Choices[arg].Result);
	}
	return(-1);
}


int PromptClass::Key(int code, int key)
{
	if (code == VK_RETURN) {
		return(DefaultResult);
	}
	if (code == VK_ESCAPE) {
		return(CancelResult);
	}
	return(-1);
}


//---------------------------------------------------------------------------------------
// In-game options menu
//---------------------------------------------------------------------------------------

enum GameMenuChoiceType {
	GM_RESUME,
	GM_SAVE,
	GM_LOAD,
	GM_DELETE,
	GM_BRIEFING,
	GM_SETTINGS,
	GM_ABORT,

	GM_COUNT
};


class GameMenuClass : public ShellScreenClass
{
	public:
		GameMenuClass(void);
		void Force_Redraw(void) {Redraw();}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual int Abandoned(void) override {return(IDOK);}
		virtual float Box_Width(void) const override {return(1200.0f);}
		virtual float Box_Height(void) const override {return(Height);}

	private:
		void Refresh(void);

		bool Single;
		bool Shown[GM_COUNT];
		bool Enabled[GM_COUNT];
		float Height;
};


GameMenuClass::GameMenuClass(void) :
	Single(Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH),
	Height(0.0f)
{
	Use_Backdrop(150);
	Use_MenuStudio_Skin();
	Refresh();
	int shown = 0;
	for (int index = 0; index < GM_COUNT; index++) {
		if (Shown[index]) shown++;
	}
	Height = 70.0f + 100.0f + shown * 108.0f + 40.0f;
}


/// <summary>
/// Works out which choices the kind of game allows, and which have anything to act on.
/// </summary>
void GameMenuClass::Refresh(void)
{
	for (int index = 0; index < GM_COUNT; index++) {
		Shown[index] = true;
		Enabled[index] = true;
	}

	if (Single) {
		bool present = LoadOptionsClass().Files_Present();
		Enabled[GM_LOAD] = present;
		Enabled[GM_DELETE] = present;
		Enabled[GM_BRIEFING] = Session.Type != GAME_SKIRMISH;
	} else {
		Shown[GM_DELETE] = false;
		Shown[GM_BRIEFING] = false;
		Enabled[GM_SAVE] = SaveManager.Is_Multiplayer_Saving_Allowed();
		Enabled[GM_LOAD] = SaveManager.Multiplayer_Load_Is_Allowed() && MultiplayerLoadOptionsClass().Files_Present();
	}
}


void GameMenuClass::Render(ShellCanvasClass & canvas)
{
	float const w = Box_Width();
	float const h = Height;
	unsigned const trim = Single ? 0xFFAD55u : 0x5CC7FFu;
	// Subtle 2:1 dimetric grid + MenuStudio gold border-block over Shell_Modal_Backing (no double opaque fill).
	canvas.Set_Clip(0.0f, 0.0f, w, h);
	for (float gy = -w; gy < h + w; gy += 96.0f) {
		canvas.Line(0.0f, gy, w, gy + w * 0.5f, 1.0f, 0xA3B99Au, 18);
		canvas.Line(0.0f, gy + w * 0.5f, w, gy, 1.0f, 0xA3B99Au, 18);
	}
	canvas.Clear_Clip();
	canvas.Fill(0.0f, 0.0f, w, 3.0f, trim);
	canvas.Fill(0.0f, h - 3.0f, w, 3.0f, trim);
	Panel_Head(canvas, 0.0f, 0.0f, w, "MSN", "MISSION PAUSED", Single ? SHELL_AMBER : SHELL_BLUE);

	std::string name = Fit(canvas, From_Ansi(Scen->Description).c_str(), SHELL_FONT_MONO, 24.0f, w - 120.0f, 0.1f);
	canvas.Text(60.0f, 70.0f + 30.0f, Shell_Upper(name.c_str()).c_str(), SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);

	char const * const labels[GM_COUNT] = {"RESUME", "SAVE GAME", "LOAD GAME", "DELETE SAVES", "BRIEFING", "SETTINGS", "ABORT MISSION"};
	float y = 70.0f + 100.0f;
	for (int index = 0; index < GM_COUNT; index++) {
		if (!Shown[index]) continue;
		bool const hot = (index == GM_RESUME || Is_Hover(1, index));
		bool const enabled = Enabled[index];
		float const bx = 60.0f, bw = w - 120.0f, bh = 92.0f;
		if (hot && enabled) {
			canvas.Fill_Linear_Gradient(bx, y, bw, bh, trim, 68, trim, 0, false, 1.4f);
			canvas.Fill_Linear_Gradient(bx, y, bw, 2.0f, trim, 210, trim, 0, false, 1.0f);
			canvas.Fill_Linear_Gradient(bx, y + bh - 2.0f, bw, 2.0f, trim, 210, trim, 0, false, 1.0f);
			float const tri[6] = {bx + 24.0f, y + bh * 0.5f - 10.0f, bx + 40.0f, y + bh * 0.5f, bx + 24.0f, y + bh * 0.5f + 10.0f};
			canvas.Polygon_Any(tri, 3, trim);
		} else {
			canvas.Fill(bx, y, bw, 1.0f, 0x879E96u, 38);
		}
		canvas.Text(bx + 62.0f, y + 26.0f, labels[index], SHELL_FONT_DISPLAY, 32.0f, enabled ? (hot ? trim : SHELL_WHITE) : SHELL_RULE2, SHELL_ALIGN_LEFT, 0.06f);
		if (enabled) Hit(bx, y, bw, bh, 1, index, SHELL_HIT_BUTTON);
		y += 108.0f;
	}
}


int GameMenuClass::Click(int id, int arg, int direction)
{
	if (id != 1 || arg < 0 || arg >= GM_COUNT || !Enabled[arg]) {
		return(-1);
	}

	switch (arg) {
		case GM_RESUME:
			return(IDOK);

		case GM_SAVE:
			if (Single) {
				char description[512];
				strncpy(description, Scen->Description, sizeof(description) - 1);
				description[sizeof(description) - 1] = '\0';
				LoadOptionsClass().Save(description);
				Refresh();
				return(-1);
			}
			OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::SAVEGAME));
			return(IDC_SAVE_GAME);

		case GM_LOAD:
			if (Single) {
				LoadOptionsClass::Request_List(Session.Type == GAME_NORMAL ? SaveListKind::Campaign : (Session.IsWDT ? SaveListKind::Wdt : SaveListKind::Skirmish), false);
				if (LoadOptionsClass().Load() || PlayerPtr == NULL) {
					return(IDC_LOAD_GAME);
				}
				Refresh();
				return(-1);
			}
			// A list opened from in here would sit inside the main loop and stall the match;
			// the menu loop opens it between frames instead.
			SpecialDialog = SDLG_LOAD;
			return(IDC_LOAD_GAME);

		case GM_DELETE:
			LoadOptionsClass::Request_List(Session.Type == GAME_NORMAL ? SaveListKind::Campaign : (Session.IsWDT ? SaveListKind::Wdt : SaveListKind::Skirmish), false);
			LoadOptionsClass().Delete();
			Refresh();
			return(-1);

		case GM_BRIEFING:
			return(IDC_BRIEFING);

		case GM_SETTINGS:
			SpecialDialog = SDLG_SETTINGS;
			return(IDOK);

		case GM_ABORT:
			SpecialDialog = SDLG_ABORT;
			return(IDCANCEL);
	}
	return(-1);
}


int GameMenuClass::Key(int code, int key)
{
	if (code == VK_ESCAPE || code == VK_RETURN) {
		return(IDOK);
	}
	return(-1);
}

}


/*
**	Outside a game the menus leave the display in the old 640 x 400 mode, where a v2 screen
**	would be drawn tiny and stretched. A screen opened there switches to the full display for
**	as long as it is up, as the skirmish and options screens do.
*/
struct FullDisplayGuard
{
	FullDisplayGuard(void) : Switched(false), Keep(false)
	{
		// The surface size alone decides: GameActive can still be set at the main menu, and a
		// game in progress is never in the 640 x 400 mode.
		if (HiddenSurface != nullptr && HiddenSurface->Get_Width() <= 640) {
			Enter_Play_Display_Mode();
			Switched = true;
		}
	}
	~FullDisplayGuard(void)
	{
		if (Switched && !Keep) {
			Enter_Menu_Display_Mode();
		}
	}
	bool Switched;
	bool Keep;		// A game is starting, which wants the full display anyway.
};


/// <summary>
/// Shows a message box in the v2 style.
/// </summary>
/// <returns>Returns with the button picked (0 for the first), or -1 if the shell cannot
/// draw right now.</returns>
int Shell_Message_Box(char const * message, char const * b1, char const * b2, char const * b3, int defresponse)
{
	if (!Shell_Dialogs_Available()) {
		return(-1);
	}
	// A notice with nothing to press stays up while the caller works, so it is not given a
	// display of its own to switch back from.
	bool notice = (b1 == nullptr || *b1 == '\0') && (b2 == nullptr || *b2 == '\0') && (b3 == nullptr || *b3 == '\0');
	if (notice && !GameActive && HiddenSurface->Get_Width() <= 640) {
		return(-1);
	}
	FullDisplayGuard display;
	if (!Shell_Menu_Available()) {
		return(-1);
	}

	std::vector<ChoiceType> choices;
	char const * const labels[3] = {b1, b2, b3};
	for (int index = 0; index < 3; index++) {
		if (labels[index] != nullptr && labels[index][0] != '\0') {
			choices.push_back({Shell_Upper(From_Ansi(labels[index]).c_str()), (int)choices.size(), true});
		}
	}

	int count = (int)choices.size();
	int defresult = std::clamp(defresponse, 0, std::max(count - 1, 0));
	int cancel = count > 1 ? 1 : 0;
	PromptClass prompt("EVA", "MESSAGE", message, choices, defresult, cancel);

	// A box with nothing to press is a notice that stays up while the caller works.
	if (count == 0) {
		prompt.Show_Once();
		return(0);
	}
	return(prompt.Run());
}


// Test only (HoloShot): a two-button message box over the holotable while shoot runs, then gone.
void Shell_Holo_Shot_Prompt(char const * message, void (*shoot)(void *), void * context)
{
	std::vector<ChoiceType> choices;
	choices.push_back({"OK", 0, true});
	choices.push_back({"CANCEL", 1, true});
	PromptClass prompt("EVA", "MESSAGE", message, choices, 0, 1);
	prompt.Begin();
	prompt.Shot_Frame();
	shoot(context);
	prompt.End();
}


/// <summary>
/// Shows the options menu over a game in progress.
/// </summary>
/// <returns>Returns with the dialog result the options dialog would have given, or -1 if the
/// shell cannot be used for this game.</returns>
int Shell_Game_Options(void)
{
	if (Session.Type == GAME_INTERNET || !Shell_Dialogs_Available()) {
		return(-1);
	}
	GameMenuClass menu;
	return(menu.Run());
}


void Shell_Game_Menu_Shoot(char const * name)
{
	if (!Shell_Dialogs_Available()) {
		return;
	}
	bool const focus = GameInFocus;
	GameInFocus = true;
	GameMenuClass menu;
	menu.Begin();
	if (Holo_Shot_Hud_Trial() && Holo_Shot_Folder() != nullptr) {
		Video_Hold_Cloud_Overlay(true);
		for (int step = 0; step < 4; step++) {
			menu.Force_Redraw();
			menu.Step();
			Sleep(17);
		}
		std::string const path = std::string(Holo_Shot_Folder()) + "\\" + name + ".png";
		bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
		for (int step = 0; step < 8; step++) {
			menu.Force_Redraw();
			menu.Step();
			Sleep(17);
		}
		bool const written = Backend_Wait_Screenshots(5000);
		Video_Hold_Cloud_Overlay(false);
		DebugString("HoloShot: %s %s (gpu-modal)\n", name, asked && written ? "saved" : "FAILED");
	} else {
		menu.Step();
		Holo_Shot_Page_Still(menu, false, name);
	}
	menu.End();
	GameInFocus = focus;
}


/// <summary>
/// Asks whether to leave the mission, restart it, or carry on.
/// </summary>
/// <returns>Returns with IDOK to quit, IDABORT to restart or surrender, IDCANCEL to carry on,
/// or -1 if the shell cannot draw right now.</returns>
int Shell_Abort_Dialog(void)
{
	if (!Shell_Dialogs_Available()) {
		return(-1);
	}

	bool campaign = Session.Type == GAME_NORMAL;
	bool spectating = !campaign && PlayerPtr != NULL && (PlayerPtr->IsDefeated || PlayerPtr->IsObserver);
	bool can_restart = true;
	if (!campaign && PlayerPtr != NULL && (PlayerPtr->IsDefeated || PlayerPtr->IsObserver || PlayerPtr->IsToWin || PlayerPtr->IsToLose || PlayerPtr->IsToDie)) {
		can_restart = false;
	}

	std::vector<ChoiceType> choices = {
		{"QUIT", IDOK, true},
		{campaign ? "RESTART" : Shell_Upper(From_Ansi(Fetch_String(TXT_SURRENDER)).c_str()), IDABORT, can_restart},
		{"CARRY ON", IDCANCEL, true},
	};
	char const * message = campaign
		? "Leave this mission? Quitting returns you to the main menu; restarting begins it again from the start."
		: (spectating
			? "You are spectating this battle. Quitting returns you to the main menu; carry on to keep watching."
			: "Leave this battle? Quitting takes you out of the game; surrendering hands the win to your opponents.");
	PromptClass prompt("ABT", "ABORT MISSION", message, choices, IDCANCEL, IDCANCEL);
	return(prompt.Run());
}


//---------------------------------------------------------------------------------------
// Save, load and delete
//---------------------------------------------------------------------------------------

/// <summary>
/// Runs the save, load or delete game list in the v2 style. It works over the same file list
/// as the dialog and carries out the choice through the same routines.
/// </summary>
/// <param name="result">Set to whether the operation went through.</param>
/// <returns>bool; Did the shell run the list? If not, the dialog should be used.</returns>
bool LoadOptionsClass::Native_Dialog(bool & result)
{
	if (!Shell_Dialogs_Available()) {
		return(false);
	}

	/*
	**	The screen is a local class so that it shares this routine's access to the list.
	*/
	class FileScreenClass : public ShellScreenClass
	{
		public:
			FileScreenClass(LoadOptionsClass * owner) :
				Owner(owner),
				Selected(0),
				Scroll(0),
				Rows(10),
				Text(),
				ThumbFile(),
				ThumbPixels(),
				ThumbW(0),
				ThumbH(0)
			{
				Use_Backdrop(170);
				// Loading from the holotable menu, which stays up for it, expands into a full-screen MenuStudio page.
				if (Owner->Style == LoadOptionsClass::LOAD && Video_Shell_Presenting()) {
					FullScreenStudio = true;
					Use_Holotable();
				} else {
					Use_MenuStudio_Skin();
				}
				for (int index = 0; index < Owner->Files.Count(); index++) {
					if (Owner->Style != LoadOptionsClass::LOAD || Owner->Files[index]->Valid) {
						Selected = index;
						break;
					}
				}
				if (FullScreenStudio) {
					Rebuild_Archive_Items();
				}
				if (Owner->Style == LoadOptionsClass::SAVE) {
					Text = Owner->Description != NULL ? Owner->Description : "";
				}
			}

			bool On_Holotable(void) const {return(Holo_Page());}

		protected:
			virtual float Box_Width(void) const override {return(FullScreenStudio ? 0.0f : 2200.0f);}
			virtual float Box_Height(void) const override {return(FullScreenStudio ? 0.0f : 1400.0f);}
			virtual int Abandoned(void) override {return(0);}
			virtual void Holo_Frame(double dt) override
			{
				if (!Holo_Page()) return;
				HoloShellClass & holo = HoloShellClass::Get();
				holo.Set_Pointer(MouseX, MouseY);
				if (FullScreenStudio) {
					ShellThemeMode const theme = Holo_Page_Theme();
					bool const nod = (theme == SHELL_THEME_NOD);
					bool const neutral = (theme == SHELL_THEME_UNASSIGNED);
					holo.Set_Scheme_Theme(theme);
					holo.Set_View_Mode(HOLO_VIEW_ARCHIVE);
					holo.Set_Highlight(-1, -1);
					holo.Step_Globe(dt, HoloDome::Layout_Studio(), true, nod, false, neutral);
					holo.Fill_Globe(-1, 0.72f, nod, neutral, true);
					HoloHudType hud;
					hud.Menu = true;
					hud.Nod = nod;
					hud.Neutral = neutral;
					hud.HideOrbits = true;
					hud.HudOpacity = 0.45f;
					holo.Draw_Hud(hud);
					unsigned const scrim = nod ? 0x0C0605u : 0x04090Eu;
					holo.Add_Radial(760.0f, 1080.0f, 1280.0f, 1650.0f, scrim, 178, 96, 0.56f, 0, 1.0f);
					if (!ArchiveItems.empty()) {
						int active_idx = 0;
						if (Selected >= 0 && Selected < (int)FileToArchive.size() && FileToArchive[(size_t)Selected] >= 0) {
							active_idx = FileToArchive[(size_t)Selected];
						}
						holo.Draw_Archive_View(ArchiveItems, active_idx, theme, 1.0f);
					}
				} else {
					holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_EARTH, Holo_Page_Theme(), 0.46f);
				}
				holo.Add_Page();
				PageMarquees.Pass();
			}

			virtual void Render(ShellCanvasClass & canvas) override
			{
				float const w = FullScreenStudio ? (float)SHELL_DESIGN_WIDTH : Box_Width();
				float const h = FullScreenStudio ? (float)SHELL_DESIGN_HEIGHT : Box_Height();
				char const * title = "LOAD GAME";
				char const * action = "LOAD";
				if (Owner->Style == LoadOptionsClass::SAVE) {
					title = "SAVE GAME";
					action = "SAVE";
				} else if (Owner->Style == LoadOptionsClass::WWDELETE) {
					title = "DELETE SAVED GAMES";
					action = "DELETE";
				}
				float listx = 60.0f;
				float listy = 70.0f + 40.0f;
				if (FullScreenStudio) {
					Header(canvas, "SAVES", "ARCHIVE", {});
					listx = SHELL_MARGIN;
					listy = SHELL_BODY_Y;
				} else {
					Panel(canvas, 0.0f, 0.0f, w, h);
					Panel_Head(canvas, 0.0f, 0.0f, w, "SAV", title, Owner->Style == LoadOptionsClass::WWDELETE ? SHELL_RED : SHELL_AMBER);
				}

				// Campaign, skirmish, and WDT saves are listed apart, one tab each.
				if (Owner->ListKind != SaveListKind::All) {
					float const tabw = 340.0f;
					float const tabh = 76.0f;
					char const * const names[3] = {"CAMPAIGN", "SKIRMISH", "WDT"};
					for (int tab = 0; tab < 3; tab++) {
						bool const on = Owner->ListKind == Tab_Kind(tab);
						bool const usable = on || !Owner->ListLocked;
						bool const hover = usable && !on && Is_Hover(5, tab);
						float const tx = listx + tab * (tabw + 16.0f);
						ShellFocusInkType const mark = Shell_Open_Tab(canvas, tx, listy, tabw, tabh, on, hover);
						unsigned const ink = on ? mark.Ink : (usable ? SHELL_WHITE : SHELL_RULE2);
						canvas.Text(tx + 28.0f, listy + 22.0f, names[tab], SHELL_FONT_MONO, 26.0f, ink, SHELL_ALIGN_LEFT, 0.14f);
						char count[16];
						snprintf(count, sizeof(count), "%d", Owner->ListCounts[tab]);
						canvas.Text(tx + tabw - 28.0f, listy + 22.0f, count, SHELL_FONT_MONO, 26.0f, on ? mark.Ink : (usable ? SHELL_MUTED : SHELL_RULE2), SHELL_ALIGN_RIGHT);
						if (usable && !on) {
							Hit(tx, listy, tabw, tabh, 5, tab);
						}
					}
					listy += tabh + 20.0f;
				}
				// The list leaves room on the right for the selected save picture (or open floating B&W archive on FullScreenStudio).
				float const thumbw = FullScreenStudio ? 0.0f : 696.0f;
				float listw = FullScreenStudio ? 1360.0f : (w - 120.0f - thumbw - 24.0f);
				float bottom = FullScreenStudio ? (SHELL_FOOT_Y - 36.0f) : (h - 48.0f - 104.0f - 40.0f - (Owner->Style == LoadOptionsClass::SAVE ? 140.0f : 0.0f));
				float rowh = 76.0f;
				Rows = std::max(1, (int)((bottom - listy) / rowh));
				int count = Owner->Files.Count();
				Scroll = std::clamp(Scroll, 0, std::max(0, count - Rows));

				canvas.Fill(listx, listy, listw, Rows * rowh, SHELL_BLACK, 160);
				Hit(listx, listy, listw, Rows * rowh, 3, 0);

				for (int row = 0; row < Rows && Scroll + row < count; row++) {
					int index = Scroll + row;
					FileEntryClass const * entry = Owner->Files[index];
					float ry = listy + row * rowh;
					bool selected = index == Selected;
					bool hover = Is_Hover(2, index);
					ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
					if (selected) {
						mark = Shell_Focus(canvas, listx + 4.0f, ry + 4.0f, listw - 40.0f, rowh - 8.0f);
					} else if (hover) {
						canvas.Fill(listx + 4.0f, ry + 4.0f, listw - 40.0f, rowh - 8.0f, SHELL_PANEL2);
					}
					if (row + 1 < Rows && index + 1 < count) Shell_Row_Rule(canvas, listx + 32.0f, ry + rowh - 1.0f, listw - 92.0f);
					unsigned ink = selected ? mark.Ink : (entry->Valid ? SHELL_WHITE : SHELL_MUTED);
					unsigned sub = selected ? mark.InkSoft : SHELL_MUTED;

					char const * kind = "CAMPAIGN";
					unsigned kind_color = SHELL_AMBER;
					if (entry->Type == GAME_SKIRMISH) {
						kind = entry->IsWDT ? "WDT" : "SKIRMISH";
						kind_color = entry->IsWDT ? SHELL_GREEN : SHELL_BLUE;
					} else if (entry->Type != GAME_NORMAL) {
						kind = "MULTIPLAYER";
						kind_color = SHELL_BLUE;
					}
					if (!entry->Valid) {
						kind = "NEW";
						kind_color = SHELL_BLUE;
					}

					char when[96] = "";
					if (entry->Valid && entry->DateTime.dwHighDateTime != (DWORD)-1) {
						FILETIME ft;
						SYSTEMTIME time;
						char date[48];
						char clock[48];
						FileTimeToLocalFileTime(&entry->DateTime, &ft);
						FileTimeToSystemTime(&ft, &time);
						GetDateFormat(LANG_USER_DEFAULT, DATE_SHORTDATE, &time, NULL, date, sizeof(date));
						GetTimeFormat(LANG_USER_DEFAULT, TIME_NOSECONDS, &time, NULL, clock, sizeof(clock));
						snprintf(when, sizeof(when), "%s  %s", date, clock);
					}

					float right = listx + listw - (FullScreenStudio ? 52.0f : 60.0f);
					canvas.Text(right, ry + 24.0f, when, SHELL_FONT_MONO, 24.0f, sub, SHELL_ALIGN_RIGHT);
					float const kind_right = right - (FullScreenStudio ? 340.0f : 420.0f);
					canvas.Text(kind_right, ry + 24.0f, kind, SHELL_FONT_MONO, 22.0f, selected ? mark.Ink : kind_color, SHELL_ALIGN_RIGHT, 0.14f);
					// A save from a match that used cheats loads as an unrated match (cheats.h).
					if (entry->Valid && entry->Unrated) {
						float const kindw = canvas.Measure(kind, SHELL_FONT_MONO, 22.0f, 0.14f);
						canvas.Text(kind_right - kindw - 28.0f, ry + 24.0f, "CHEATS " "\xC2\xB7" " UNRATED", SHELL_FONT_MONO, 22.0f, selected ? mark.Ink : SHELL_RED, SHELL_ALIGN_RIGHT, 0.14f);
					}
					float const title_pad = FullScreenStudio ? (entry->Unrated ? 920.0f : 620.0f) : (entry->Unrated ? 1260.0f : 900.0f);
					Fit_Line(canvas, listx + 32.0f, ry + 18.0f, listw - title_pad, From_Ansi(entry->Descr).c_str(), SHELL_FONT_BODY, 32.0f, ink);
					Hit(listx + 4.0f, ry + 4.0f, listw - 40.0f, rowh - 8.0f, 2, index);
				}

				if (count == 0) {
					char const * empty = "NO SAVED GAMES";
					if (Owner->ListKind == SaveListKind::Campaign) empty = "NO CAMPAIGN SAVES";
					if (Owner->ListKind == SaveListKind::Skirmish) empty = "NO SKIRMISH SAVES";
					if (Owner->ListKind == SaveListKind::Wdt) empty = "NO WDT SAVES";
					canvas.Text(listx + listw / 2.0f, listy + 80.0f, empty, SHELL_FONT_MONO, 26.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
				}

				if (count > Rows) {
					float trackh = Rows * rowh;
					float thumb = std::max(60.0f, trackh * Rows / count);
					float ty = listy + (trackh - thumb) * (Scroll / (float)(count - Rows));
					canvas.Fill(listx + listw - 24.0f, listy, 8.0f, trackh, SHELL_RULE);
					canvas.Fill(listx + listw - 24.0f, ty, 8.0f, thumb, Is_Hover_Id(4) ? SHELL_WHITE : SHELL_SOFT);
					Hit(listx + listw - 36.0f, listy, 32.0f, trackh, 4, 0, SHELL_HIT_DRAG);
				}

				// The battlefield the selected save was made on (FullScreenStudio renders the floating B&W archive on the holotable layer).
				if (!FullScreenStudio) {
					float tx = listx + listw + 24.0f;
					float th = Rows * rowh;
					canvas.Fill(tx, listy, thumbw, th, SHELL_BLACK, 160);
					canvas.Text(tx + 28.0f, listy + 20.0f, "BATTLEFIELD", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);

					std::string wanted;
					if (count > 0 && Selected >= 0 && Selected < count && Owner->Files[Selected]->Valid) {
						wanted = Owner->Files[Selected]->Filename;
					}
					if (wanted != ThumbFile) {
						ThumbFile = wanted;
						ThumbPixels.clear();
						ThumbW = ThumbH = 0;
						if (!wanted.empty()) {
							Load_Save_Thumbnail(wanted.c_str(), ThumbPixels, ThumbW, ThumbH);
						}
					}

					float ix = tx + 28.0f;
					float iy = listy + 70.0f;
					float iw = thumbw - 56.0f;
					float ih = th - 98.0f;
					if (!ThumbPixels.empty()) {
						// B&W desaturated archival save preview with subtle scanlines.
						std::vector<uint32_t> bw(ThumbPixels.size());
						for (size_t pi = 0; pi < ThumbPixels.size(); pi++) {
							uint32_t const p = ThumbPixels[pi];
							uint32_t const r = (p >> 16) & 255u, g = (p >> 8) & 255u, b = p & 255u;
							uint32_t const l = (r * 77u + g * 150u + b * 29u) >> 8;
							uint32_t const t = std::min(255u, (l * 235u) / 255u + 10u);
							bw[pi] = 0xFF000000u | (t << 16) | (t << 8) | t;
						}
						float scale = std::min(iw / ThumbW, ih / ThumbH);
						float dw = ThumbW * scale;
						float dh = ThumbH * scale;
						float dx = ix + (iw - dw) / 2.0f;
						float dy = iy + (ih - dh) / 2.0f;
						canvas.Draw_Pixels(bw.data(), ThumbW, ThumbH, dx, dy, dw, dh);
						for (float sy = dy; sy < dy + dh; sy += 6.0f) {
							canvas.Fill(dx, sy, dw, 2.0f, 0x000000u, 46);
						}
						canvas.Frame(dx, dy, dw, dh, 2.0f, SHELL_RULE);
					} else {
						canvas.Text(ix + iw / 2.0f, iy + ih / 2.0f - 16.0f, wanted.empty() ? "NO SAVE SELECTED" : "NO PICTURE FOR THIS SAVE", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
					}
				}

				if (Owner->Style == LoadOptionsClass::SAVE) {
					float ey = bottom + 20.0f;
					canvas.Text(listx, ey, "DESCRIPTION", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
					Shell_Entry_Ground(canvas, listx, ey + 32.0f, listw, 80.0f, true, false);
					float tw = canvas.Text(listx + 28.0f, ey + 52.0f, From_Ansi(Text.c_str()).c_str(), SHELL_FONT_BODY_BOLD, 32.0f, SHELL_WHITE);
					if ((GetTickCount() / 500) % 2 == 0) {
						canvas.Fill(listx + 32.0f + tw, ey + 50.0f, 3.0f, 44.0f, SHELL_GREEN);
					}
				}

				float bw = 440.0f;
				float by = FullScreenStudio ? SHELL_FOOT_Y : (h - 48.0f - 104.0f);
				float bh = FullScreenStudio ? SHELL_FOOT_H : 104.0f;
				bool can_act = count > 0 && Selected >= 0 && Selected < count && (Owner->Style == LoadOptionsClass::SAVE || Owner->Files[Selected]->Valid);
				if (FullScreenStudio) {
					Button(canvas, SHELL_MARGIN, by, bw, bh, "BACK", 1, 1, false);
					if (Owner->Style != LoadOptionsClass::WWDELETE) {
						bool can_delete = count > 0 && Selected >= 0 && Selected < count && Owner->Files[Selected]->Valid;
						Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - bw * 2.0f - 24.0f, by, bw, bh, "DELETE", 1, 2, false, can_delete);
					}
					Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - bw, by, bw, bh, action, 1, 0, true, can_act);
				} else {
					if (Owner->Style != LoadOptionsClass::WWDELETE) {
						bool can_delete = count > 0 && Selected >= 0 && Selected < count && Owner->Files[Selected]->Valid;
						Button(canvas, 60.0f, by, bw, bh, "DELETE", 1, 2, false, can_delete);
					}
					Button(canvas, w - 60.0f - bw, by, bw, bh, action, 1, 0, true, can_act);
					Button(canvas, w - 60.0f - bw * 2.0f - 24.0f, by, bw, bh, "CANCEL", 1, 1, false);
				}
			}

			virtual bool Tick(DWORD now) override
			{
				// The caret blinks in the description field.
				return(Owner->Style == LoadOptionsClass::SAVE && (now / 500) % 2 != ((now - 20) / 500) % 2);
			}

			virtual void Drag(int id, int arg, float fraction) override
			{
				if (id == 4) {
					Scroll = (int)(fraction * std::max(0, Owner->Files.Count() - Rows) + 0.5f);
				}
			}

			virtual void Wheel(int id, int arg, int steps) override
			{
				Scroll = std::clamp(Scroll - steps * 3, 0, std::max(0, Owner->Files.Count() - Rows));
			}

			virtual int Click(int id, int arg, int direction) override
			{
				if (id == 2) {
					Pick(arg);
					return(-1);
				}
				if (id == 5) {
					Switch_List(Tab_Kind(arg));
					return(-1);
				}
				if (id == 1) {
					if (arg == 0) return(Act());
					if (arg == 2) return(Delete_Selected());
					return(0);
				}
				return(-1);
			}

			// Saving types a description, so held keys repeat there.
			virtual bool Text_Active(void) const override {return(Owner->Style == LoadOptionsClass::SAVE);}

			virtual int Key(int code, int key) override
			{
				switch (code) {
					case VK_ESCAPE:
						return(0);
					case VK_RETURN:
						return(Act());
					case VK_TAB:
						if (Owner->ListKind != SaveListKind::All) {
							SaveListKind const next = Owner->ListKind == SaveListKind::Campaign ? SaveListKind::Skirmish
								: (Owner->ListKind == SaveListKind::Skirmish ? SaveListKind::Wdt : SaveListKind::Campaign);
							Switch_List(next);
						}
						return(-1);
					case VK_UP:
						Pick(std::max(0, Selected - 1));
						Keep_Visible();
						return(-1);
					case VK_DOWN:
						Pick(std::min(Owner->Files.Count() - 1, Selected + 1));
						Keep_Visible();
						return(-1);
					case VK_DELETE:
						if (Owner->Style == LoadOptionsClass::WWDELETE) return(Act());
						if (Owner->Style != LoadOptionsClass::SAVE) return(Delete_Selected());
						return(-1);
				}
				if (Owner->Style == LoadOptionsClass::SAVE) {
					if (code == VK_BACK) {
						if (!Text.empty()) Text.pop_back();
						return(-1);
					}
					char ch = Keyboard->To_ASCII((KeyNumType)key);
					if ((unsigned char)ch >= 32 && ch != 127 && (int)Text.size() < DESCRIP_MAX) {
						Text.push_back(ch);
					}
				}
				return(-1);
			}

		private:
			static SaveListKind Tab_Kind(int tab)
			{
				if (tab == 0) return(SaveListKind::Campaign);
				if (tab == 1) return(SaveListKind::Skirmish);
				return(SaveListKind::Wdt);
			}

			// Shows the other kind of save, unless the menu was opened on one kind alone.
			void Switch_List(SaveListKind kind)
			{
				if (Owner->ListLocked || Owner->ListKind == SaveListKind::All || kind == Owner->ListKind) {
					return;
				}
				Owner->ListKind = kind;
				Owner->Fill_List(NULL);
				Selected = 0;
				for (int index = 0; index < Owner->Files.Count(); index++) {
					if (Owner->Style != LoadOptionsClass::LOAD || Owner->Files[index]->Valid) {
						Selected = index;
						break;
					}
				}
				Scroll = 0;
				ThumbFile.clear();
				ThumbPixels.clear();
				ThumbW = 0;
				ThumbH = 0;
				if (FullScreenStudio) {
					Rebuild_Archive_Items();
				}
				if (Owner->Style == LoadOptionsClass::SAVE) {
					Pick(Selected);
				}
				Dirty = true;
			}

			// A save taken off the list comes off its tab's count too.
			void Count_Removed(FileEntryClass const * entry)
			{
				int & count = Owner->ListCounts[entry->Type == GAME_NORMAL ? 0 : (entry->IsWDT ? 2 : 1)];
				count = std::max(0, count - 1);
			}

			void Keep_Visible(void)
			{
				if (Selected < Scroll) Scroll = Selected;
				if (Selected >= Scroll + Rows) Scroll = Selected - Rows + 1;
			}

			void Pick(int index)
			{
				if (index < 0 || index >= Owner->Files.Count()) return;
				Selected = index;
				// Picking a saved game names the new save after it; the empty slot puts back
				// the suggestion the save was opened with.
				if (Owner->Style == LoadOptionsClass::SAVE) {
					FileEntryClass const * entry = Owner->Files[index];
					if (entry->Valid) {
						Text = entry->Descr;
					} else if (Owner->Description != NULL) {
						Text = Owner->Description;
					}
				}
			}

			static std::string Format_Save_When(FileEntryClass const * entry)
			{
				if (entry == nullptr || !entry->Valid || entry->DateTime.dwHighDateTime == (DWORD)-1) {
					return(std::string());
				}
				FILETIME ft;
				SYSTEMTIME time;
				char date[48];
				char clock[48];
				FileTimeToLocalFileTime(&entry->DateTime, &ft);
				FileTimeToSystemTime(&ft, &time);
				GetDateFormat(LANG_USER_DEFAULT, DATE_SHORTDATE, &time, NULL, date, sizeof(date));
				GetTimeFormat(LANG_USER_DEFAULT, TIME_NOSECONDS, &time, NULL, clock, sizeof(clock));
				char when[96];
				snprintf(when, sizeof(when), "%s  %s", date, clock);
				return(std::string(when));
			}

			int Delete_Selected(void)
			{
				int count = Owner->Files.Count();
				if (count == 0 || Selected < 0 || Selected >= count) {
					return(-1);
				}
				FileEntryClass * entry = Owner->Files[Selected];
				if (entry == nullptr || !entry->Valid) {
					return(-1);
				}
				std::string msg = "Permanently delete this saved game?\n\n";
				msg += entry->Descr;
				std::string const when = Format_Save_When(entry);
				if (!when.empty()) {
					msg += "\n";
					msg += when;
				}
				std::vector<ChoiceType> choices = {
					{"DELETE", 1, true},
					{"CANCEL", 0, true}
				};
				PromptClass confirm("DEL", "DELETE SAVED GAME", msg.c_str(), choices, 0, 0);
				int const answer = confirm.Run();
				Dirty = true;
				if (answer != 1) {
					return(-1);
				}
				if (!Owner->Delete_File(entry->Filename)) {
					return(-1);
				}
				Count_Removed(entry);
				delete entry;
				Owner->Files.Delete_Index(Selected);
				ThumbFile.clear();
				ThumbPixels.clear();
				ThumbW = 0;
				ThumbH = 0;
				int const remaining = Owner->Files.Count();
				if (remaining == 0) {
					Selected = 0;
					Scroll = 0;
				} else {
					Selected = std::clamp(Selected, 0, remaining - 1);
					Scroll = std::clamp(Scroll, 0, std::max(0, remaining - Rows));
					Keep_Visible();
					if (Owner->Style == LoadOptionsClass::SAVE) {
						Pick(Selected);
					}
				}
				if (FullScreenStudio) {
					Rebuild_Archive_Items();
				}
				return(-1);
			}

			/*
			**	Carries the choice out as the dialog does: a load that fails says so and stays,
			**	a save asks before writing over a game, and a delete stays open for more.
			*/
			int Act(void)
			{
				int count = Owner->Files.Count();
				if (count == 0 || Selected < 0 || Selected >= count) {
					return(-1);
				}
				FileEntryClass * entry = Owner->Files[Selected];

				switch (Owner->Style) {
					case LoadOptionsClass::LOAD:
						if (!entry->Valid) return(-1);
						if (entry->Num != -1) {
							Init_Campaigns();
						}
						// On the holotable the list's frame goes to the 16-bit surface before the game loads; a load
						// that fails says so there, and the list takes the holotable back.
						if (Holo_Page()) {
							Shell_Holo_Hand_Over();
						}
						if (!Owner->Load_File(entry->Filename)) {
							WWMessageBox().Process(TXT_ERROR_LOADING_GAME, TXT_OK, TXT_NONE, TXT_NONE);
							Dirty = true;
							return(-1);
						}
						return(1);

					case LoadOptionsClass::SAVE: {
						if (Text.empty()) {
							WWMessageBox().Process(TXT_MUSTENTER_DESCRIPTION, TXT_OK, TXT_NONE, TXT_NONE);
							return(-1);
						}
						char filename[256];
						if (entry->Valid) {
							strncpy(filename, entry->Filename, sizeof(filename) - 1);
							filename[sizeof(filename) - 1] = '\0';
						} else {
							Owner->Pick_Filename(filename);
						}
						bool exists = GetFileAttributes(Saved_Game_Name(filename).c_str()) != INVALID_FILE_ATTRIBUTES;
						if (exists && WWMessageBox()._Process(TXT_CONFIRM_SAVE, 1, TXT_YES, TXT_NO, TXT_NONE)) {
							return(-1);
						}
						if (!Owner->Save_File(filename, Text.c_str())) {
							WWMessageBox().Process(TXT_ERROR_SAVING_GAME, TXT_OK, TXT_NONE, TXT_NONE);
							return(-1);
						}
						WWMessageBox().Process(TXT_GAME_WAS_SAVED, TXT_OK, TXT_NONE, TXT_NONE);
						if (Owner->Description != NULL) {
							strcpy(Owner->Description, Text.c_str());
						}
						return(1);
					}

					case LoadOptionsClass::WWDELETE: {
						if (!entry->Valid) return(-1);
						char buffer[256];
						snprintf(buffer, sizeof(buffer), "%s\n%s", Fetch_String(TXT_DELETE_FILE_QUERY), entry->Descr);
						if (WWMessageBox()._Process(buffer, 1, TXT_YES, TXT_NO, TXT_NONE) != 0) {
							return(-1);
						}
						Owner->Delete_File(entry->Filename);
						Count_Removed(entry);
						delete entry;
						Owner->Files.Delete_Index(Selected);
						if (Owner->Files.Count() == 0 && Owner->ListCounts[0] + Owner->ListCounts[1] + Owner->ListCounts[2] == 0) {
							return(1);
						}
						Selected = std::clamp(Selected, 0, std::max(0, Owner->Files.Count() - 1));
						return(-1);
					}

					default:
						return(0);
				}
			}

			LoadOptionsClass * Owner;
			int Selected;
			int Scroll;
			int Rows;
			std::string Text;

			// The picture of the save that is selected, loaded when the selection moves.
			std::string ThumbFile;
			std::vector<uint32_t> ThumbPixels;
			void Rebuild_Archive_Items(void)
			{
				ArchiveItems.clear();
				FileToArchive.assign((size_t)std::max(0, Owner->Files.Count()), -1);
				int total_valid = 0;
				for (int i = 0; i < Owner->Files.Count(); i++) {
					if (Owner->Files[i]->Valid) total_valid++;
				}
				int const shown_total = std::min(total_valid, 24);
				int slot_num = 0;
				for (int i = 0; i < Owner->Files.Count() && slot_num < 24; i++) {
					FileEntryClass const * entry = Owner->Files[i];
					if (!entry->Valid) continue;
					HoloArchiveItemType a;
					a.Title = From_Ansi(entry->Descr);
					if (a.Title.empty()) a.Title = entry->Filename;
					a.Kind = (entry->Type == GAME_SKIRMISH) ? (entry->IsWDT ? "WORLD DOMINATION" : "SKIRMISH") : ((entry->Type == GAME_NORMAL) ? "CAMPAIGN" : "MULTIPLAYER");
					a.Side = "";
					if (entry->House >= 0 && entry->House < HouseTypes.Count() && HouseTypes[entry->House] != nullptr) {
						char const * name = HouseTypes[entry->House]->GivenName;
						if (name == nullptr || name[0] == '\0') name = HouseTypes[entry->House]->IniName;
						if (name != nullptr) a.Side = name;
					}
					a.Slot = std::to_string(slot_num + 1) + " / " + std::to_string(std::max(1, shown_total));
					a.Date = Format_Save_When(entry);
					Load_Save_Thumbnail(entry->Filename, a.Thumb, a.ThumbW, a.ThumbH);
					a.Hex = Save_Thumbnail_Read_Hex(entry->Filename);
					if (a.Hex.empty()) {
						static char const HEX[] = "0123456789ABCDEF";
						std::string seed = std::string(entry->Filename) + a.Date;
						uint32_t h = 2166136261u;
						for (unsigned char ch : seed) h = (h ^ ch) * 16777619u;
						for (int k = 0; k < 128; k++) {
							h = h * 1664525u + 1013904223u;
							unsigned const b = (h >> 16) & 0xFFu;
							a.Hex.push_back(HEX[(b >> 4) & 0x0F]);
							a.Hex.push_back(HEX[b & 0x0F]);
						}
					}
					FileToArchive[(size_t)i] = (int)ArchiveItems.size();
					ArchiveItems.push_back(std::move(a));
					slot_num++;
				}
			}

			int ThumbW;
			int ThumbH;
			bool FullScreenStudio = false;
			std::vector<HoloArchiveItemType> ArchiveItems;
			std::vector<int> FileToArchive;
	};

	/*
	 * Single-player saves are listed as two lists, the campaign's and the rest; a network match's
	 * numbered saves are one list. The list opens on the one asked for, on the kind being played
	 * when saving, or else on the kind of the newest save.
	 */
	SaveListKind const asked = RequestedKind;
	bool const locked = RequestedLocked;
	RequestedKind = SaveListKind::All;
	RequestedLocked = false;
	ListKind = SaveListKind::All;
	ListLocked = false;
	Fill_List(NULL);
	if (_stricmp(Extension, "SAV") == 0) {
		bool have_newest = false;
		bool newest_campaign = false;
		bool newest_wdt = false;
		for (int index = 0; index < Files.Count(); index++) {
			if (Files[index]->Valid) {
				have_newest = true;
				newest_campaign = Files[index]->Type == GAME_NORMAL;
				newest_wdt = Files[index]->IsWDT;
				break;
			}
		}
		ListKind = Save_List_Opening(asked, Style == SAVE, Session.Type == GAME_NORMAL, have_newest, newest_campaign, Session.IsWDT, newest_wdt);
		ListLocked = locked || Style == SAVE;
		Fill_List(NULL);
	}

	if (ShotFolder != NULL) {
		char const * style = Style == SAVE ? "save" : (Style == WWDELETE ? "delete" : "load");
		char path[MAX_PATH];
		{
			FileScreenClass screen(this);
			snprintf(path, sizeof(path), "%s/saves_%s%s.bmp", ShotFolder, style, ListLocked ? "_locked" : "");
			screen.Snapshot(path, 1920, 1080);
		}
		static char const * const tab_names[3] = {"campaign", "skirmish", "wdt"};
		for (int tab = 0; tab < 3 && ListKind != SaveListKind::All && !ListLocked; tab++) {
			ListKind = tab == 0 ? SaveListKind::Campaign : (tab == 1 ? SaveListKind::Skirmish : SaveListKind::Wdt);
			Fill_List(NULL);
			FileScreenClass screen(this);
			snprintf(path, sizeof(path), "%s/saves_%s_%s.bmp", ShotFolder, style, tab_names[tab]);
			screen.Snapshot(path, 1920, 1080);
		}
		Clear_List();
		ListKind = SaveListKind::All;
		result = false;
		return(true);
	}

	if (HoloShotFolder != NULL) {
		FileScreenClass screen(this);
		screen.Holo_Shot_Page(HoloShotFolder, Style == SAVE ? "save" : "load", HoloShotScheme, [](ShellScreenClass & shown, void *) {
			shown.Shot_Key(VK_TAB);
		}, nullptr, "tab");
		Clear_List();
		ListKind = SaveListKind::All;
		result = false;
		return(true);
	}

	if (Style == SAVE && Disk_Space_Available() < MinSpaceRequired) {
		Clear_List();
		WWMessageBox().Process(TXT_DISKFULL, TXT_OK, TXT_NONE, TXT_NONE);
		result = false;
		return(true);
	}

	FullDisplayGuard display;
	if (!Shell_Menu_Available()) {
		// The dialog that stands in lists every save.
		Clear_List();
		ListKind = SaveListKind::All;
		return(false);
	}

	int outcome = 0;
	bool holo = false;
	{
		FileScreenClass screen(this);
		holo = screen.On_Holotable();
		outcome = screen.Run();
	}
	// A game loaded from the list on the holotable: the holotable's GPU layers go, as for any game started from the menu.
	if (holo && outcome == 1) {
		Shell_Holo_Release();
	}
	Clear_List();
	display.Keep = outcome == 1 && Style == LOAD;

	State = outcome == 1 ? STATE_OK : STATE_CLOSE;
	result = outcome == 1;
	return(true);
}


void LoadOptionsClass::Shoot_Lists(char const * folder)
{
	if (folder == NULL || folder[0] == '\0') {
		return;
	}
	LoadOptionsClass list;
	list.Style = LOAD;
	list.ShotFolder = folder;
	bool result = false;
	list.Native_Dialog(result);

	// As the campaign page opens it.
	LoadOptionsClass campaign;
	campaign.Style = LOAD;
	campaign.ShotFolder = folder;
	Request_List(SaveListKind::Campaign, true);
	campaign.Native_Dialog(result);
}


void LoadOptionsClass::Holo_Shoot(char const * folder, char const * scheme, LoadStyleType style)
{
	LoadOptionsClass list;
	list.Style = style;
	list.HoloShotFolder = folder;
	list.HoloShotScheme = scheme;
	bool result = false;
	list.Native_Dialog(result);
}


namespace {

class VersionDialogClass : public ShellScreenClass
{
	public:
		VersionDialogClass(void);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual int Abandoned(void) override {return(1);}
		virtual float Box_Width(void) const override {return(WIDTH);}
		virtual float Box_Height(void) const override {return(HEIGHT);}

	private:
		static constexpr float WIDTH = 1760.0f;
		static constexpr float HEIGHT = 920.0f;

		struct EntryType
		{
			std::string Key;
			std::string Value;
		};

		std::vector<EntryType> Entries;
		bool Copied;
};


VersionDialogClass::VersionDialogClass(void) :
	Entries(),
	Copied(false)
{
	Use_Backdrop(150);
	Use_MenuStudio_Skin();

	char buffer[256];
	if (Addon_Installed(ADDON_FIRESTORM)) {
		snprintf(buffer, sizeof(buffer), "%s: %s", Fetch_String(TXT_SHORT_TITLE), Get_Addon_Title(ADDON_FIRESTORM));
	} else {
		snprintf(buffer, sizeof(buffer), "%s", Fetch_String(TXT_SHORT_TITLE));
	}
	Entries.push_back({"TITLE", From_Ansi(buffer)});

#ifdef _DEBUG
	snprintf(buffer, sizeof(buffer), "%s (Debug)  %s  %s", OPENTS_VERSION_DISPLAY, OPENTS_BUILD_DESCRIPTION, OPENTS_COMMIT_DATE);
#else
	snprintf(buffer, sizeof(buffer), "%s (Release)  %s  %s", OPENTS_VERSION_DISPLAY, OPENTS_BUILD_DESCRIPTION, OPENTS_COMMIT_DATE);
#endif
	Entries.push_back({"BUILD", buffer});

	snprintf(buffer, sizeof(buffer), "v%s (Internal %s)", Version_Name(), VerNum.Version_Name());
	Entries.push_back({"ENGINE", buffer});

	char const * renderer = Backend_Renderer_Name() != nullptr ? Backend_Renderer_Name() : "Auto";
	snprintf(buffer, sizeof(buffer), "%s  (%d " SHELL_TIMES " %d)", renderer, Options.ScreenWidth, Options.ScreenHeight);
	Entries.push_back({"RENDERER", buffer});

	int cpu_type = 5;
	char vendor[64] = "";
	Get_CPU_Type(cpu_type, vendor, sizeof(vendor) - 1);
	Entries.push_back({"PROCESSOR", vendor[0] != '\0' ? vendor : "Unknown"});

	buffer[0] = '\0';
	Get_Language_Version(buffer);
	Entries.push_back({"LANGUAGE", From_Ansi(buffer)});
}


void VersionDialogClass::Render(ShellCanvasClass & canvas)
{
	unsigned const trim = Holo_Page_Nod() ? 0xFF371Eu : 0xFFAD55u;
	canvas.Fill(0.0f, 0.0f, WIDTH, 3.0f, trim);
	canvas.Fill(0.0f, HEIGHT - 3.0f, WIDTH, 3.0f, trim);
	Panel_Head(canvas, 0.0f, 0.0f, WIDTH, "VER", "BUILD & SYSTEM INFORMATION", SHELL_AMBER);

	float y = 70.0f + 44.0f;
	for (size_t i = 0; i < Entries.size(); i++) {
		EntryType const & e = Entries[i];
		canvas.Text(64.0f, y + 24.0f, e.Key.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		if (Holo_Drawing(canvas)) {
			// Over the holotable a value is never cut or run past the box: it shrinks, then scrolls.
			Fit_Line(canvas, 340.0f, y + 20.0f, WIDTH - 64.0f - 340.0f, e.Value.c_str(), SHELL_FONT_BODY, 32.0f, i == 0 ? SHELL_AMBER : SHELL_WHITE);
		} else {
			canvas.Text(340.0f, y + 20.0f, e.Value.c_str(), SHELL_FONT_BODY, 32.0f, i == 0 ? SHELL_AMBER : SHELL_WHITE);
		}
		if (i + 1 < Entries.size()) Shell_Row_Rule(canvas, 64.0f, y + 92.0f, WIDTH - 128.0f);
		y += 94.0f;
	}

	float bw = 320.0f;
	float bh = 96.0f;
	float by = HEIGHT - 48.0f - bh;
	Button(canvas, WIDTH - 64.0f - bw * 2.0f - 24.0f, by, bw, bh, Copied ? "COPIED" : "COPY INFO", 2, 0, false, true);
	Button(canvas, WIDTH - 64.0f - bw, by, bw, bh, "CLOSE", 1, 0, true, true);
}


int VersionDialogClass::Click(int id, int arg, int direction)
{
	(void)arg;
	(void)direction;
	if (id == 1) {
		return(1);
	}
	if (id == 2) {
		std::string text;
		for (EntryType const & e : Entries) {
			text += e.Key + ": " + e.Value + "\r\n";
		}
		if (OpenClipboard(MainWindow)) {
			EmptyClipboard();
			HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
			if (mem != nullptr) {
				void * dst = GlobalLock(mem);
				if (dst != nullptr) {
					memcpy(dst, text.c_str(), text.size() + 1);
					GlobalUnlock(mem);
					SetClipboardData(CF_TEXT, mem);
				} else {
					GlobalFree(mem);
				}
			}
			CloseClipboard();
			Copied = true;
		}
	}
	return(-1);
}


int VersionDialogClass::Key(int code, int key)
{
	(void)key;
	if (code == VK_RETURN || code == VK_ESCAPE) {
		return(1);
	}
	return(-1);
}

}


void Shell_Version_Dialog(void)
{
	if (!Shell_Menu_Available()) {
		return;
	}
	VersionDialogClass dialog;
	dialog.Run();
}


void Shell_Version_Holo_Shoot(void (*shoot)(void *, char const *), void * context)
{
	if (!Shell_Menu_Available()) return;
	VersionDialogClass dialog;
	dialog.Begin();
	dialog.Shot_Modal_Frame();
	shoot(context, "open");
	dialog.End();
	// The same box drawn flat (the holotable off), as it always was.
	char const * const folder = Holo_Shot_Folder();
	if (folder != nullptr) {
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/p2_version_%s_flat_1920x1080.bmp", folder, HoloShellClass::Get().Scheme_Nod() ? "nod" : "gdi");
		dialog.Snapshot(path, 1920, 1080);
	}
}
