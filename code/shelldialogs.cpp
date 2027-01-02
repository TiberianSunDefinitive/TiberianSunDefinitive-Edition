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
#include "accessoptions.h"
#include "addon.h"
#include "bgfxbackend.h"
#include "commander.h"
#include "conquer.h"
#include "data.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "getcpu.h"
#include "globals.h"
#include "liveplay.h"
#include "mapsession.h"
#include "goptions.h"
#include "house.h"
#include "houstype.h"
#include "hud.h"
#include "init.h"
#include "keyboard.h"
#include "language/language.h"
#include "loaddlg.h"
#include "mainopt.h"
#include "msgbox.h"
#include "opents_build.h"
#include "ownrdraw.h"
#include "queue.h"
#include "rect.h"
#include "savemgr.h"
#include "savethumb.h"
#include "savehighlights.h"
#include "shelldraw.h"
#include "scenario.h"
#include "session.h"
#include "shellcloud.h"
#include "shellmenu.h"
#include "shellholo.h"
#include "shellscreen.h"
#include "shellscroll.h"
#include "shellupdate.h"
#include "spawner.h"
#include "updater/update_service.h"
#include "video.h"
#include "_surface.h"

#include <algorithm>
#include <array>
#include <cmath>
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


struct ArchivePictureType
{
	int Index = -1;
	int Width = 0;
	int Height = 0;
	bool Reduced = false;
	bool IsMovie = false;
	SaveArtType Art;
	std::vector<uint32_t> Pixels;

	void Read(FileEntryClass const & entry)
	{
		Reduced = false;
		Art = Save_Art(entry);
		if (!Save_Archive_Pixels(entry.Valid ? entry.Filename : nullptr, Pixels, Width, Height, Art, From_Ansi(entry.Descr), &IsMovie)) {
			Pixels.clear();
			Width = Height = 0;
		}
	}

	// Keep only the selected picture at full size when a save has a large preview.
	void Compact(void)
	{
		if (Reduced || Pixels.size() <= 1024 * 1024) return;
		float const scale = std::min(352.0f / Width, 208.0f / Height);
		int const w = std::max(1, (int)(Width * scale + 0.5f));
		int const h = std::max(1, (int)(Height * scale + 0.5f));
		ShellCanvasClass reduced;
		if (!reduced.Resize(w, h)) return;
		reduced.Draw_Pixels(Pixels.data(), Width, Height, 0, 0, (float)w, (float)h, 255, true);
		reduced.Sync();
		std::vector<uint32_t> scaled(reduced.Get_Pixels(), reduced.Get_Pixels() + w * h);
		Pixels.swap(scaled);
		Width = w;
		Height = h;
		Reduced = true;
	}

	HoloRectType Draw(ShellCanvasClass & canvas, float x, float y, float w, float h, HoloArchive::Focus const & focus) const
	{
		auto source = focus.Current(Index);
		if (!source.Pixels) source = {Pixels.data(), Width, Height};
		if (!source.Pixels) return {};
		int const width = source.Width;
		int const height = source.Height;
		float const fit = std::min(w / width, h / height);
		float const dw = width * fit;
		float const dh = height * fit;
		float scale, ox, oy;
		canvas.Get_Transform(scale, ox, oy);
		HoloRectType const box{x + (w - dw) * 0.5f, y + (h - dh) * 0.5f, dw, dh};
		canvas.Draw_Pixels(source.Pixels, width, height, box.X, box.Y, dw, dh, 255, fit * scale < 1.0f);
		return box;
	}

	// Match the holotable's monochrome monitor at the dialog's output resolution.
	void Draw_Archive_Card(ShellCanvasClass & canvas, HoloRectType const & box, double seconds,
		HoloArchive::Focus const & focus) const
	{
		auto const [x, y, w, h] = box;
		float scale, ox, oy;
		canvas.Get_Transform(scale, ox, oy);
		auto source = focus.Current(Index);
		if (source.Pixels) seconds = focus.ShowingMap ? seconds * 0.5 : 0;
		else source = {Pixels.data(), Width, Height};
		HoloRectType const crop = HoloArchive::Crop(box, source.Width, source.Height, seconds);
		float const dw = w / crop.W, dh = h / crop.H;
		canvas.Set_Clip(x, y, w, h);
		canvas.Draw_Pixels(source.Pixels, source.Width, source.Height, x - crop.X * dw, y - crop.Y * dh, dw, dh, 255, false, false);
		canvas.Clear_Clip();
		canvas.Sync();
		static auto const silver = [] {
			std::array<std::array<uint32_t, 256>, 2> table{};
			for (int i = 0; i < 256; ++i) {
				float const value = 255.0f * (std::pow(i / 255.0f, 0.90f) * 0.965f + 0.02f);
				for (int line = 0; line < 2; ++line) {
					unsigned const v = (unsigned)(value * (line ? 0.84f : 1.0f) + 0.5f);
					table[line][i] = 0xFF000000u | (v << 16) | (v << 8) | ((v * 248u) >> 8);
				}
			}
			return(table);
		}();
		int const pitch = std::max(3, (int)std::round(8.0f * scale));
		int const left = std::max(0, (int)std::round(ox + x * scale));
		int const right = std::min(canvas.Get_Width(), (int)std::round(ox + (x + w) * scale));
		int const top = std::max(canvas.Get_Clip_Top(), (int)std::round(oy + y * scale));
		int const bottom = std::min(canvas.Get_Clip_Bottom(), (int)std::round(oy + (y + h) * scale));
		for (int row = top; row < bottom; ++row) {
			auto const & tone = silver[Options.MenuScanlines && (row - top) % pitch < pitch / 3];
			uint32_t * pixels = canvas.Get_Pixels() + (size_t)row * canvas.Get_Width();
			for (int col = left; col < right; ++col) {
				uint32_t const p = pixels[col];
				pixels[col] = tone[(77 * ((p >> 16) & 255) + 150 * ((p >> 8) & 255) + 29 * (p & 255) + 128) >> 8];
			}
		}
	}
};


struct ChoiceType
{
	std::string Label;
	int Result;
	bool Enabled;
};


/*
**	A box of text with a row of choices under it, drawn over whatever is on screen. It stands
**	in for the message box and for the other small prompts that are only a question and its
**	answers. The choices are drawn left to right as given, the accepting one rightmost.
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
	Lines = Shell_Wrap(measure, message, SHELL_FONT_BODY, 36.0f, WIDTH - 160.0f);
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
	// Three answers fill the width of the text; fewer stay at the right.
	float bw = (WIDTH - 160.0f - gap * (count - 1)) / count;
	if (count < 3) bw = std::min(440.0f, bw);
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


// Asks before a saved game is deleted or written over. name is game text, when the day and time in UTF-8.
bool Confirm_Saved_Game(char const * code, char const * title, char const * question, char const * action,
	char const * name, std::string const & when)
{
	if (Spawner_Background()) {
		return(false);
	}
	std::string message = question;
	message += "\n\n";
	message += From_Ansi(name);
	if (!when.empty()) {
		message += "\n";
		message += when;
	}
	std::vector<ChoiceType> choices = {
		{"CANCEL", 0, true},
		{action, 1, true}
	};
	PromptClass confirm(code, title, message.c_str(), choices, 0, 0);
	return(confirm.Run() == 1);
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

	if (LivePlay::Active()) {
		for (int id : {GM_SAVE, GM_LOAD, GM_DELETE, GM_BRIEFING}) Shown[id] = Enabled[id] = false;
	} else if (Single) {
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
	Rect gear;
	HoloAnim::Panel anchor{0, 0, 0, 0};
	if (Hud_Options_Bounds(gear) && HiddenSurface) {
		float const sw = (float)HiddenSurface->Get_Width();
		float const sh = (float)HiddenSurface->Get_Height();
		if (sw > 0 && sh > 0) anchor = {gear.X / sw, gear.Y / sh, gear.Width / sw, gear.Height / sh};
	}
	Motion_Root(anchor);
	float const w = Box_Width();
	float const h = Height;
	auto const * skin = canvas.Get_Skin();
	unsigned const trim = skin ? skin->Signal : (Single ? SHELL_AMBER : SHELL_BLUE);
	unsigned const wash = skin ? skin->WashInk : trim;
	// Subtle 2:1 dimetric grid over the same modal ground as Settings.
	canvas.Set_Clip(0.0f, 0.0f, w, h);
	for (float gy = -w; gy < h + w; gy += 96.0f) {
		canvas.Line(0.0f, gy, w, gy + w * 0.5f, 1.0f, SHELL_MUTED, 18);
		canvas.Line(0.0f, gy + w * 0.5f, w, gy, 1.0f, SHELL_MUTED, 18);
	}
	canvas.Clear_Clip();
	canvas.Fill(0.0f, 0.0f, w, 3.0f, trim);
	canvas.Fill(0.0f, h - 3.0f, w, 3.0f, trim);
	bool const campaign = Session.Type == GAME_NORMAL;
	Panel_Head(canvas, 0.0f, 0.0f, w, Single ? "MSN" : "NET", campaign ? "MISSION PAUSED" : (Single ? "BATTLE PAUSED" : "MATCH MENU"), trim);

	std::string name = Fit(canvas, Shell_Mission_Name(From_Ansi(Scen->Description)).c_str(), SHELL_FONT_MONO, 24.0f, w - 120.0f, 0.1f);
	canvas.Text(60.0f, 70.0f + 30.0f, Shell_Upper(name.c_str()).c_str(), SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);

	char const * const labels[GM_COUNT] = {"RESUME", "SAVE GAME", "LOAD GAME", "DELETE SAVES", "BRIEFING", "SETTINGS",
		LivePlay::Active() ? "EXIT MAP EDITOR" : (campaign ? "ABORT MISSION" : (Single ? "ABORT BATTLE" : "LEAVE MATCH"))};
	float y = 70.0f + 100.0f;
	for (int index = 0; index < GM_COUNT; index++) {
		if (!Shown[index]) continue;
		bool const hot = (Is_Hover(1, index) || (index == GM_RESUME && !Is_Hover_Id(1)));
		bool const enabled = Enabled[index];
		float const bx = 60.0f, bw = w - 120.0f, bh = 92.0f;
		Motion_Panel(bx, y, bw, bh);
		if (hot && enabled) {
			canvas.Fill_Linear_Gradient(bx, y, bw, bh, wash, skin ? skin->WashAlpha : 68, wash, 0, false, 1.4f);
			canvas.Fill_Linear_Gradient(bx, y, bw, 2.0f, trim, 210, trim, 0, false, 1.0f);
			canvas.Fill_Linear_Gradient(bx, y + bh - 2.0f, bw, 2.0f, trim, 210, trim, 0, false, 1.0f);
			float const tri[6] = {bx + 24.0f, y + bh * 0.5f - 10.0f, bx + 40.0f, y + bh * 0.5f, bx + 24.0f, y + bh * 0.5f + 10.0f};
			canvas.Polygon_Any(tri, 3, trim);
		} else {
			canvas.Fill(bx, y, bw, 1.0f, SHELL_MUTED, 38);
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
				strncpy(description, Shell_Mission_Name(Scen->Description).c_str(), sizeof(description) - 1);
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
			Motion_Continue();
			return(IDC_LOAD_GAME);

		case GM_DELETE:
			LoadOptionsClass::Request_List(Session.Type == GAME_NORMAL ? SaveListKind::Campaign : (Session.IsWDT ? SaveListKind::Wdt : SaveListKind::Skirmish), false);
			LoadOptionsClass().Delete();
			Refresh();
			return(-1);

		case GM_BRIEFING:
			return(IDC_BRIEFING);

		case GM_SETTINGS:
			Motion_Continue();
			SpecialDialog = SDLG_SETTINGS;
			return(IDOK);

		case GM_ABORT:
			Motion_Continue();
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
			// The first button accepts and answers 0; it is drawn rightmost.
			choices.insert(choices.begin(), {Shell_Upper(From_Ansi(labels[index]).c_str()), (int)choices.size(), true});
		}
	}

	int count = (int)choices.size();
	int defresult = std::clamp(defresponse, 0, std::max(count - 1, 0));
	int cancel = count > 1 ? 1 : 0;
	PromptClass prompt("EVA", "MESSAGE", From_Ansi(message).c_str(), choices, defresult, cancel);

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
	choices.push_back({"CANCEL", 1, true});
	choices.push_back({"OK", 0, true});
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
	if (!Shell_Dialogs_Available()) {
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
		for (int step = 0; step < 18; step++) {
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

	// A battle of the map editor has no result, so there is nothing to surrender.
	if (LivePlay::Active()) {
		if (MapSession::Is_Unsaved()) {
			PromptClass prompt("ABT", "EXIT MAP EDITOR", "Your scripting changes are not saved.",
				{{"SAVE", IDYES, true}, {"EXIT", IDOK, true}, {"STAY", IDCANCEL, true}}, IDCANCEL, IDCANCEL);
			return(prompt.Run());
		}
		PromptClass prompt("ABT", "EXIT MAP EDITOR", "Your setup and this battle are not saved.",
			{{"EXIT", IDOK, true}, {"CARRY ON", IDCANCEL, true}}, IDCANCEL, IDCANCEL);
		return(prompt.Run());
	}

	bool campaign = Session.Type == GAME_NORMAL;
	bool spectating = !campaign && PlayerPtr != NULL && (PlayerPtr->IsDefeated || PlayerPtr->IsObserver);
	bool can_restart = true;
	if (!campaign && PlayerPtr != NULL && (PlayerPtr->IsDefeated || PlayerPtr->IsObserver || PlayerPtr->IsToWin || PlayerPtr->IsToLose || PlayerPtr->IsToDie)) {
		can_restart = false;
	}

	bool allies = false;
	if (!campaign && PlayerPtr != NULL) {
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (house != NULL && house != PlayerPtr && !house->IsDefeated && !house->IsObserver && !house->Class->IsMultiplayPassive
					&& PlayerPtr->Is_Ally(house) && house->Is_Ally(PlayerPtr)) {
				allies = true;
			}
		}
	}

	std::vector<ChoiceType> choices = {{"QUIT", IDOK, true}};
	if (!spectating) {
		choices.push_back({campaign ? "RESTART" : Shell_Upper(From_Ansi(Fetch_String(TXT_SURRENDER)).c_str()), IDABORT, can_restart});
	}
	choices.push_back({"CARRY ON", IDCANCEL, true});

	// Where QUIT leads out of a battle.
	char const * const quit = Spawner_Is_Active() ? "takes you out of the game"
		: (Session.IsWDT ? "returns you to the tour map"
		: (Session.Type == GAME_SKIRMISH ? "returns you to skirmish setup" : "returns you to the main menu"));
	std::string message;
	if (campaign) {
		message = "Leave this mission? Quitting returns you to the main menu; restarting begins it again from the start.";
	} else if (spectating) {
		message = std::string("You are spectating this battle. Quitting ") + quit + "; carry on to keep watching.";
	} else {
		message = std::string("Leave this battle? Quitting ") + quit
			+ (allies ? "; if you surrender, your allies fight on." : "; surrendering hands the win to your opponents.");
	}
	PromptClass prompt("ABT", campaign ? "ABORT MISSION" : (Session.Type == GAME_SKIRMISH ? "ABORT BATTLE" : "LEAVE MATCH"), message.c_str(), choices, IDCANCEL, IDCANCEL);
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
	std::string requested;
	requested.swap(RequestedSelection);
	if (!Shell_Dialogs_Available()) {
		return(false);
	}

	/*
	**	The screen is a local class so that it shares this routine's access to the list.
	*/
	class FileScreenClass : public ShellScreenClass
	{
		public:
			FileScreenClass(LoadOptionsClass * owner, std::string const & selected_file = {}) :
				Owner(owner),
				Selected(0),
				Scroll(0),
				Rows(6)
			{
				Use_Backdrop(170);
				if (Owner->Style == LoadOptionsClass::LOAD && !ScenarioActive && _stricmp(Owner->Extension, "SAV") == 0) Cloud.Refresh();
				// Loading from the holotable menu, which stays up for it, expands into a full-screen MenuStudio page.
				if (Owner->Style == LoadOptionsClass::LOAD && Video_Shell_Presenting()) {
					FullScreenStudio = true;
					Use_Holotable();
				} else {
					Use_MenuStudio_Skin();
				}
				if (Owner->Style == LoadOptionsClass::LOAD) {
					Selected = First_Valid();
					if (!selected_file.empty()) {
						for (int index = 0; index < Owner->Files.Count(); index++) {
							auto const * entry = Owner->Files[index];
							if (entry->Valid && !_stricmp(selected_file.c_str(), entry->Filename)) {
								Selected = Scroll = index;
								break;
							}
						}
					}
				}
				if (Owner->Style == LoadOptionsClass::SAVE) {
					Text = Owner->Description != NULL ? Owner->Description : "";
				}
			}

			~FileScreenClass(void) override {Reset_Pictures();}

			bool On_Holotable(void) const {return(Holo_Page());}
			bool Preview_Open(void) const {return(Expanded);}
			bool Has_Map(void) const {return(Preview.Index == Selected && !Preview.Media.Map.empty());}
			bool Showing_Map(void) const {return(Preview.Index == Selected && Preview.ShowingMap);}
			int Preview_Index(void) const {return(Selected);}
			int Preview_Frame(void) const {return(Preview.Frame);}
			void Log_Preview(void) const
			{
				DebugString("HoloShot: archive %d, %d frames, map %dx%d, %d highlights\n", Selected,
					(int)Preview.Media.Frames.size(), Preview.Media.MapWidth, Preview.Media.MapHeight, (int)Preview.Highlights.size());
			}

		protected:
			virtual float Box_Width(void) const override {return(FullScreenStudio ? 0.0f : 2580.0f);}
			virtual float Box_Height(void) const override {return(FullScreenStudio ? 0.0f : 1560.0f);}
			virtual HoloRectType Navigation_Region(void) const override
			{
				return Expanded ? PictureBounds : ArchiveBounds;
			}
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
					if (!Expanded && !Archive.empty()) {
						Turn.Advance(dt);
						Prepare_Focus();
						holo.Draw_Archive_View(Archive, Selected, CardHover, theme, 1.0f, Turn, &Preview);
					}
				} else {
					holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_EARTH, Holo_Page_Theme(), 0.46f);
				}
				holo.Add_Page();
				if (FullScreenStudio) {
					auto & layout = holo.Navigation_Layout();
					layout.Preview = PictureBounds;
					layout.Expanded = Expanded;
				}
				PageMarquees.Pass();
			}

			virtual void Render(ShellCanvasClass & canvas) override
			{
				float const w = FullScreenStudio ? (float)SHELL_DESIGN_WIDTH : Box_Width();
				float const h = FullScreenStudio ? (float)SHELL_DESIGN_HEIGHT : Box_Height();
				int const count = Owner->Files.Count();
				PictureBounds = {};
				if (Expanded && count > 0) {
					Render_Expanded(canvas, w, h);
					Motion_Preview(PictureBounds, true);
					return;
				}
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
					Header(canvas, "SAVES", "", {});
					listx = SHELL_MARGIN;
					listy = SHELL_BODY_Y;
				} else {
					Panel(canvas, 0.0f, 0.0f, w, h);
					Panel_Head(canvas, 0.0f, 0.0f, w, "SAV", title, Owner->Style == LoadOptionsClass::WWDELETE ? SHELL_RED : SHELL_AMBER);
				}

				float const listw = FullScreenStudio ? 1376.0f : 1112.0f;
				float const bottom = FullScreenStudio ? (SHELL_FOOT_Y - 36.0f) : (h - 192.0f - (Owner->Style == LoadOptionsClass::SAVE ? 140.0f : 0.0f));
				float const top = listy;
				// A save window is held to one kind, so it has no row of tabs.
				if (Owner->ListKind != SaveListKind::All && Owner->Style != LoadOptionsClass::SAVE) {
					float const gap = 8.0f;
					float const tabw = (listw - 2.0f * gap) / 3.0f;
					float const tabh = FullScreenStudio ? SHELL_TAB_H : 80.0f;
					char const * const names[3] = {"CAMPAIGN", "SKIRMISH", "TOUR"};
					for (int tab = 0; tab < 3; tab++) {
						bool const on = Owner->ListKind == Tab_Kind(tab);
						bool const usable = on || !Owner->ListLocked;
						bool const hover = usable && !on && Is_Hover(5, tab);
						float const tx = listx + tab * (tabw + gap);
						float const ty = listy + tabh * 0.5f - 17.0f;
						ShellFocusInkType const mark = Shell_Open_Tab(canvas, tx, listy, tabw, tabh, on, hover);
						unsigned const ink = on ? mark.Ink : (hover ? SHELL_WHITE : (usable ? SHELL_SOFT : SHELL_MUTED));
						canvas.Text(tx + 26.0f, ty, names[tab], SHELL_FONT_MONO, 29.0f, ink, SHELL_ALIGN_LEFT, 0.08f);
						Digits(canvas, tx + tabw - 26.0f, ty, std::to_string(Owner->ListCounts[tab]).c_str(), SHELL_FONT_MONO,
							29.0f, on ? ink : SHELL_MUTED, SHELL_ALIGN_RIGHT);
						if (usable && !on) Hit(tx, listy, tabw, tabh, 5, tab);
					}
					listy += tabh + gap;
				}

				Rows = std::max(1, (int)((bottom - listy) / (FullScreenStudio ? 164.0f : 152.0f)));
				Scroll = std::clamp(Scroll, 0, std::max(0, count - Rows));
				std::erase_if(Pictures, [this](ArchivePictureType const & pic) {
					int const count = Owner->Files.Count();
					for (int card = 0; card < std::min(count, HoloArchive::VISIBLE); ++card) {
						if (pic.Index == HoloArchive::Index(Selected, count, card)) return(false);
					}
					return(true);
				});
				Motion_Panel(listx, listy, listw, bottom - listy);
				Render_Rows(canvas, listx, listy, listw, bottom - listy);
				float const right = listx + listw + 32.0f;
				ArchiveBounds = {listx, top, w - 2 * listx, bottom - top};
				Motion_Panel(right, top, w - listx - right, bottom - top);
				Render_Preview(canvas, right, top, w - listx - right, bottom - top);
				Motion_Preview(PictureBounds, false);

				if (Owner->Style == LoadOptionsClass::SAVE) {
					float ey = bottom + 20.0f;
					canvas.Text(listx, ey, "DESCRIPTION", SHELL_FONT_MONO, 25.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
					Shell_Entry_Ground(canvas, listx, ey + 32.0f, w - 2 * listx, 80.0f, true, false);
					float tw = Fit_Field(canvas, listx + 28.0f, ey + 52.0f, w - 2 * listx - 64, From_Ansi(Text.c_str()).c_str(), SHELL_FONT_BODY_BOLD, 34.0f, SHELL_WHITE);
					if ((GetTickCount() / 500) % 2 == 0) {
						canvas.Fill(listx + 32.0f + tw, ey + 50.0f, 3.0f, 44.0f, Shell_Highlight(canvas));
					}
				}

				float bw = 440.0f;
				float by = FullScreenStudio ? SHELL_FOOT_Y : (h - 48.0f - 104.0f);
				float bh = FullScreenStudio ? SHELL_FOOT_H : 104.0f;
				bool can_act = count > 0 && Selected >= 0 && Selected < count && (Owner->Style == LoadOptionsClass::SAVE || Owner->Files[Selected]->Valid);
				if (FullScreenStudio) {
					float const delx = SHELL_MARGIN + SHELL_CONTENT_W - SHELL_MAIN_W - 24.0f - SHELL_SECOND_W;
					Button(canvas, SHELL_MARGIN, by, SHELL_BACK_W, bh, "BACK", 1, 1, false);
					if (Owner->Style != LoadOptionsClass::WWDELETE) {
						bool can_delete = count > 0 && Selected >= 0 && Selected < count && Owner->Files[Selected]->Valid;
						Button(canvas, delx, by, SHELL_SECOND_W, bh, "DELETE", 1, 2, false, can_delete);
					}
					Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - SHELL_MAIN_W, by, SHELL_MAIN_W, bh, action, 1, 0, true, can_act);
					if (Cloud.Linked) {
						Render_Cloud_Buttons(canvas, SHELL_MARGIN + bw + 24.0f, by, bw, bh);
						float const lx = SHELL_MARGIN + (bw + 24.0f) * 3.0f;
						Fit_Line(canvas, lx, by + bh * 0.5f - 15.0f, delx - 24.0f - lx, Cloud.Line.c_str(), SHELL_FONT_BODY, 26.0f, Cloud.Ink);
					}
				} else {
					if (Owner->Style != LoadOptionsClass::WWDELETE) {
						bool can_delete = count > 0 && Selected >= 0 && Selected < count && Owner->Files[Selected]->Valid;
						Button(canvas, 60.0f, by, bw, bh, "DELETE", 1, 2, false, can_delete);
					}
					Button(canvas, w - 60.0f - bw, by, bw, bh, action, 1, 0, true, can_act);
					Button(canvas, w - 60.0f - bw * 2.0f - 24.0f, by, bw, bh, "CANCEL", 1, 1, false);
					if (Cloud.Linked) Render_Cloud_Buttons(canvas, 84.0f + bw, by, bw, bh);
				}
			}

			virtual bool Tick(DWORD now) override
			{
				if (Expanded) return(false);
				if (Cloud.Update()) return(true);
				if (!Holo_Page() && !Pictures.empty() && AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL && now - LastPan >= 40) {
					if (LastPan) {
						double const dt = std::min<DWORD>(now - LastPan, 100) * 0.001;
						PanSeconds += dt;
						Turn.Advance(dt);
					}
					LastPan = now;
					return(true);
				}
				return(Owner->Style == LoadOptionsClass::SAVE && (now / 500) % 2 != ((now - 20) / 500) % 2);
			}

			virtual void Drag(int id, int arg, float fraction) override
			{
				if (id == 4) {
					Scroll = Scrollbar.Drag(fraction);
				}
			}

			virtual void Release(int id, int arg) override
			{
				if (id == 4) Scrollbar.Release();
			}


			virtual void Wheel(int id, int arg, int steps) override
			{
				if (Expanded || id == 6 || id == 8) {
					if (!Expanded || Owner->Style == LoadOptionsClass::LOAD) Move_To(Selected - steps);
				} else {
					Scroll = std::clamp(Scroll - steps * 2, 0, std::max(0, Owner->Files.Count() - Rows));
				}
			}

			virtual int Click(int id, int arg, int direction) override
			{
				if (id == 6) {
					Transition_Tab(Expanded, !Expanded);
					Expanded = !Expanded;
					return(-1);
				}
				if (Expanded) {
					if (id == 7) Move_To(Selected + arg);
					return(-1);
				}
				if (id == 8) {
					Move_To(arg);
					return(-1);
				}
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
					if (arg == CLOUD_BACK_UP) {
						Commander::Auto_Backup_Ask();
						Cloud.Update();
						return(-1);
					}
					if (arg == CLOUD_RESTORE) return(Restore_Saves());
					return(0);
				}
				return(-1);
			}

			// Saving types a description, so held keys repeat there.
			virtual bool Text_Active(void) const override {return(!Expanded && Owner->Style == LoadOptionsClass::SAVE);}

			virtual int Key(int code, int key) override
			{
				if (Expanded) {
					if (code == VK_ESCAPE || code == VK_RETURN || code == VK_SPACE) {
						Transition_Tab(1, 0);
						Expanded = false;
					}
					if (Owner->Style != LoadOptionsClass::LOAD) return(-1);
					if (code != VK_LEFT && code != VK_RIGHT && code != VK_UP && code != VK_DOWN &&
							code != VK_HOME && code != VK_END && code != VK_PRIOR && code != VK_NEXT) return(-1);
				}
				switch (code) {
					case VK_ESCAPE:
						return(0);
					case VK_RETURN:
						return(Act());
					case VK_TAB:
						if (Owner->ListKind != SaveListKind::All) {
							int const step = (key & WWKEY_SHIFT_BIT) ? -1 : 1;
							int const tab = (int)Owner->ListKind - (int)SaveListKind::Campaign;
							Switch_List(Tab_Kind((tab + 3 + step) % 3), step);
						}
						return(-1);
					case VK_SPACE:
						if (Owner->Style != LoadOptionsClass::LOAD) break;
						if (Owner->Files.Count() > 0 && !Picture(Selected).Pixels.empty()) {
							Transition_Tab(0, 1);
							Expanded = true;
						}
						return(-1);
					case VK_UP:
					case VK_LEFT:
						Move_To(Selected - 1);
						return(-1);
					case VK_DOWN:
					case VK_RIGHT:
						Move_To(Selected + 1);
						return(-1);
					case VK_HOME:
						Move_To(0);
						return(-1);
					case VK_END:
						Move_To(Owner->Files.Count() - 1);
						return(-1);
					case VK_PRIOR:
					case VK_NEXT:
						Move_To(Selected + (code == VK_PRIOR ? -Rows : Rows));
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
			int First_Valid(void) const
			{
				for (int i = 0; i < Owner->Files.Count(); i++) {
					if (Owner->Files[i]->Valid) return(i);
				}
				return(0);
			}

			void Reset_Pictures(void)
			{
				// The menu reuses these layers on return.
				for (int card = 0; card < HoloArchive::VISIBLE; ++card) {
					if (Uploaded[card] >= 0) GpuShell_Drop_Layer(HOLO_ARCHIVE_THUMB_0 + card);
				}
				if (FullScreenStudio) {
					GpuShell_Drop_Layer(HOLO_ARCHIVE_LOOP);
					GpuShell_Drop_Layer(HOLO_ARCHIVE_MAP);
				}
				Preview = {};
				Turn = {};
				Pictures.clear();
				Archive.clear();
				Uploaded.fill(-1);
			}

			ArchivePictureType const & Picture(int index)
			{
				auto it = std::find_if(Pictures.begin(), Pictures.end(), [index](auto const & pic) {return(pic.Index == index);});
				bool const fresh = it == Pictures.end();
				ArchivePictureType & pic = fresh ? Pictures.emplace_back() : *it;
				pic.Index = index;
				auto const * entry = Owner->Files[index];
				if (fresh || (index == Selected && pic.Reduced)) {
					if (entry->Valid || (Owner->Style == LoadOptionsClass::SAVE && !_stricmp(Owner->Extension, "SAV"))) pic.Read(*entry);
				}
				if (index != Selected) pic.Compact();
				return(pic);
			}

			// Do not start a movie for every row passed while holding an arrow key.
			void Prepare_Focus(void)
			{
				if (Turn.Outgoing()) return;
				if (Preview.Index != Selected) {
					Preview = {};
					Preview.Index = Selected;
					auto const & entry = *Owner->Files[Selected];
					auto const & pic = Picture(Selected);
					Preview.Highlights = Save_Highlights(entry);
					if (pic.IsMovie) {
						Save_Focus_Media(entry.Valid ? entry.Filename : nullptr, pic.Art, From_Ansi(entry.Descr),
							Preview.Media, AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
					}
				}
				bool const animate = AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL;
				if (animate) Preview.Media.Advance();
				bool const has_map = !Preview.Media.Map.empty();
				Preview.ShowingMap = Turn.Show_Map(animate, has_map);
				Preview.Frame = animate && !Preview.ShowingMap && !Preview.Media.Frames.empty()
					? Preview.Media.Frame_Index(Turn.Picture_Time(has_map)) : -1;
			}

			static std::string Save_Title(FileEntryClass const & entry)
			{
				return(Save_Display_Title(From_Ansi(entry.Descr[0] == '\0' ? entry.Filename : entry.Descr)));
			}

			static std::string Save_Details(FileEntryClass const & entry)
			{
				if (!entry.Valid) return("New save");
				std::string result = entry.Type == GAME_NORMAL ? "Campaign" :
					(entry.Type == GAME_SKIRMISH ? (entry.IsWDT ? "World Domination Tour" : "Skirmish") : "Multiplayer");
				if (entry.PlayerName[0] != '\0') result += "  " SHELL_DOT "  " + From_Ansi(entry.PlayerName);
				std::string const date = Format_Save_When(&entry);
				if (!date.empty()) result += "  " SHELL_DOT "  " + date;
				return(result);
			}

			void Draw_Placeholder(ShellCanvasClass & canvas, bool existing, float x, float y, float r, unsigned ink)
			{
				if (!existing) {
					Icon(canvas, SHELL_ICON_EDIT, x, y, r, ink);
					return;
				}
				float const ridge[] = {x - r, y + r * 0.45f, x - r * 0.28f, y - r * 0.22f, x + r * 0.1f, y + r * 0.16f,
					x + r * 0.48f, y - r * 0.16f, x + r, y + r * 0.35f};
				canvas.Frame(x - r, y - r * 0.75f, r * 2, r * 1.5f, 4, ink);
				canvas.Polyline(ridge, 5, 4, ink);
				canvas.Ellipse(x + r * 0.36f, y - r * 0.42f, r * 0.12f, r * 0.12f, ink);
			}

			void Render_Rows(ShellCanvasClass & canvas, float x, float y, float w, float h)
			{
				int const count = Owner->Files.Count();
				int const visible = std::min(Rows, count - Scroll);
				float const rowh = h / Rows;
				float const roww = w - (count > Rows ? 34.0f : 0.0f);
				float const emblem = std::min(rowh - 40.0f, FullScreenStudio ? 112.0f : 96.0f);
				canvas.Fill(x, y, w, h, SHELL_BLACK, 174);
				Hit(x, y, w, h, 3, 0);
				if (!count) {
					char const * empty = "No saved games";
					if (Owner->ListKind == SaveListKind::Campaign) empty = "No campaign saves";
					if (Owner->ListKind == SaveListKind::Skirmish) empty = "No skirmish saves";
					if (Owner->ListKind == SaveListKind::Wdt) empty = "No World Domination Tour saves";
					canvas.Text(x + w / 2, y + h / 2 - 24.0f, empty, SHELL_FONT_BODY, 38, SHELL_SOFT, SHELL_ALIGN_CENTER);
				}
				for (int row = 0; row < visible; row++) {
					int const index = Scroll + row;
					auto const & entry = *Owner->Files[index];
					float const ry = y + row * rowh;
					float const mid = ry + rowh * 0.5f;
					bool const selected = index == Selected;
					ShellFocusInkType const mark = Shell_Open_Cell(canvas, x, ry, roww, rowh, 0.0f, row == 0, row + 1 == visible,
						selected, Is_Hover(2, index));
					float const tx = x + 32.0f;
					int const side = Save_Art(entry).Side;
					if (!entry.Valid || side < 0 || !PageLogos.Add(canvas, index, Holo_Side_Spin(side == 1), tx, mid - emblem / 2, emblem,
						selected || Is_Hover(2, index))) {
						Draw_Placeholder(canvas, entry.Valid, tx + emblem / 2, mid, 30, SHELL_SOFT);
					}
					float const left = tx + emblem + 34.0f;
					float const room = x + roww - left - 24.0f;
					float const title = FullScreenStudio ? 40.0f : 36.0f;
					if (!entry.Valid) {
						canvas.Text(left, mid - title / 2, "New save", SHELL_FONT_BODY_BOLD, title, mark.Ink);
						Hit(x, ry, roww, rowh, 2, index);
						continue;
					}
					float const dy = entry.Unrated ? -20.0f : 0.0f;
					std::string const name = Fit(canvas, Save_Title(entry).c_str(), SHELL_FONT_BODY_BOLD, title, room);
					canvas.Text(left, mid + dy - 49.0f, name.c_str(), SHELL_FONT_BODY_BOLD, title, mark.Ink);
					auto const label = Format_Save_When(&entry);
					Fit_Line(canvas, left, mid + dy + 9.0f, room, label.c_str(), SHELL_FONT_BODY, 30.0f, selected ? mark.InkSoft : SHELL_SOFT);
					if (entry.Unrated) {
						canvas.Text(left, mid + 35.0f, "CHEATS " SHELL_DOT " UNRATED", SHELL_FONT_MONO, 26.0f, selected ? mark.Ink : SHELL_RED);
					}
					Hit(x, ry, roww, rowh, 2, index);
				}
				if (Scrollbar.Draw(canvas, x + w, y, h, count, Rows, Scroll, Is_Hover_Id(4))) {
					Hit(x + w - ShellRowScrollClass::WIDTH, y, ShellRowScrollClass::WIDTH, h, 4, 0, SHELL_HIT_DRAG);
				}
			}

			void Render_Preview(ShellCanvasClass & canvas, float x, float y, float w, float h)
			{
				int const count = Owner->Files.Count();
				if (!count) return;
				using namespace HoloArchive;
				bool const live = FullScreenStudio && Holo_Page();
				if (live) Archive.resize(count);
				else Prepare_Focus();
				CardHover = -1;
				HoloRectType const compact[] = {
					{x + 0.08f * w, y + 0.25f * h, 0.84f * w, 0.44f * h},
					{x + 0.73f * w, y + 0.82f * h, 0.24f * w, 0.16f * h},
					{x + 0.03f * w, y + 0.01f * h, 0.24f * w, 0.16f * h}
				};
				double const seconds = AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL ? PanSeconds : 0.0;
				unsigned const accent = Shell_Highlight(canvas);
				for (int card = 0; card < std::min(count, VISIBLE); ++card) {
					int const index = Index(Selected, count, card);
					bool const primary = card == MAIN_CARD;
					auto const & entry = *Owner->Files[index];
					auto const & pic = Picture(index);
					bool const available = !pic.Pixels.empty();
					auto const & r = live ? Cards[card] : compact[card];
					if (primary) {
						PictureBounds = r;
						if (available) Hit(r.X, r.Y, r.W, r.H, 6, 0);
						if (Is_Hover_Id(6)) CardHover = card;
					} else {
						Hit(r.X, r.Y, r.W, r.H, 8, index);
						Tip(r.X, r.Y, r.W, r.H, Save_Title(entry).c_str());
						if (Is_Hover(8, index)) CardHover = card;
					}

					if (live) {
						auto & item = Archive[index];
						int const layer = HOLO_ARCHIVE_THUMB_0 + card;
						if (Uploaded[card] != index || (available && !GpuShell_Has_Layer(layer))) {
							Uploaded[card] = index;
							item.File = entry.Filename;
							item.Title = Save_Title(entry);
							item.Kind = Save_Kind_Label(entry.Type, entry.IsWDT);
							item.Date = Format_Save_When(&entry);
							item.Art = pic.Art;
							item.Layer = layer;
							item.Width = pic.Width;
							item.Height = pic.Height;
							item.Hex = Hex_Sample(pic.Pixels);
							if (available) GpuShell_Upload(layer, pic.Pixels.data(), pic.Width, pic.Height);
						}
						continue;
					}

					float brightness = primary ? 1.0f : (CardHover == card ? 0.85f : 0.44f);
					auto const box = Position(compact, card, count, Turn.Offset(), brightness);
					if (available) {
						pic.Draw_Archive_Card(canvas, box, seconds, Preview);
					} else {
						canvas.Fill(box.X, box.Y, box.W, box.H, SHELL_BLACK, 114);
						Draw_Placeholder(canvas, entry.Valid, box.X + box.W / 2, box.Y + box.H / 2, primary ? 46.0f : 28.0f, SHELL_MUTED);
					}
					if (pic.Art.Side >= 0) {
						float const size = std::min(96.0f, box.H * 0.29f);
						Shell_Draw_Spin_Emblem(canvas, pic.Art.Side == 1, box.X + box.W - size - 14, box.Y + 14, size);
					}
					canvas.Fill(box.X, box.Y, box.W, box.H, SHELL_BLACK, (int)(255 * (1 - brightness)));
					canvas.Frame(box.X, box.Y, box.W, box.H, 3.4f, CardHover == card ? accent : 0xEDECE0, (int)(255 * brightness));
					if (primary && !Turn.Moving()) {
						if (count > 1) {
							std::string const pos = std::to_string(Selected + 1) + " / " + std::to_string(count);
							canvas.Text(r.X, r.Y - 60, pos.c_str(), SHELL_FONT_MONO, 30, SHELL_SOFT);
						}
						float const slide = seconds > 0 ? (1 - Turn.Reveal()) * 32 : 0;
						for (size_t i = 0; i < Preview.Highlights.size(); ++i) {
							Fit_Line(canvas, r.X, r.Y + r.H + 22 + slide + i * 52, w * 0.63f, Preview.Highlights[i].c_str(),
								i ? SHELL_FONT_MONO : SHELL_FONT_BODY_BOLD, i ? 28 : 36, i ? SHELL_SOFT : accent);
						}
					}
				}
			}


			void Render_Expanded(ShellCanvasClass & canvas, float w, float h)
			{
				auto const & entry = *Owner->Files[Selected];
				auto const & pic = Picture(Selected);
				float const side = FullScreenStudio ? SHELL_MARGIN : 32.0f;
				float const inset = FullScreenStudio ? 58.0f : 32.0f;
				float const bottom = FullScreenStudio ? SHELL_FOOT_Y - 24.0f : h - inset - 126.0f;
				float const by = FullScreenStudio ? SHELL_FOOT_Y : bottom + 24.0f;
				float const bh = FullScreenStudio ? SHELL_FOOT_H : 96.0f;
				canvas.Fill(0, 0, w, h, SHELL_BLACK);
				if (!pic.Pixels.empty()) {
					PictureBounds = pic.Draw(canvas, side, inset, w - 2 * side, bottom - inset, Preview);
				} else {
					canvas.Text(w / 2, bottom / 2, "No preview available", SHELL_FONT_BODY, 38, SHELL_SOFT, SHELL_ALIGN_CENTER);
				}
				Hit(0, 0, w, bottom, 6, 0);
				Fit_Line(canvas, side, bottom + 16, w - 2 * side - 1060, Save_Title(entry).c_str(), SHELL_FONT_BODY_BOLD, 42, SHELL_WHITE);
				Fit_Line(canvas, side, bottom + 76, w - 2 * side - 1060, Save_Details(entry).c_str(), SHELL_FONT_BODY, 32, SHELL_SOFT);
				if (Owner->Style == LoadOptionsClass::LOAD) {
					Button(canvas, w - side - 1020, by, 340, bh, "PREVIOUS", 7, -1, false, Selected > 0);
					Button(canvas, w - side - 660, by, 260, bh, "NEXT", 7, 1, false, Selected + 1 < Owner->Files.Count());
				}
				Button(canvas, w - side - 380, by, 380, bh, "CLOSE", 6, 0, true);
			}

			static SaveListKind Tab_Kind(int tab)
			{
				if (tab == 0) return(SaveListKind::Campaign);
				if (tab == 1) return(SaveListKind::Skirmish);
				return(SaveListKind::Wdt);
			}

			// Shows the other kind of save, unless the menu was opened on one kind alone.
			void Switch_List(SaveListKind kind, int step = 0)
			{
				if (Owner->ListLocked || Owner->ListKind == SaveListKind::All || kind == Owner->ListKind) {
					return;
				}
				Transition_Tab(0, step != 0 ? step : (int)kind - (int)Owner->ListKind);
				int const previous = (int)Owner->ListKind - (int)SaveListKind::Campaign;
				TabSelection[previous] = Selected;
				TabScroll[previous] = Scroll;
				Owner->ListKind = kind;
				Owner->Fill_List(NULL);
				int const tab = (int)kind - (int)SaveListKind::Campaign;
				Selected = TabSelection[tab] >= 0 && TabSelection[tab] < Owner->Files.Count() ? TabSelection[tab] : First_Valid();
				Scroll = TabScroll[tab];
				Reset_Pictures();
				if (Owner->Style == LoadOptionsClass::SAVE) {
					Pick(Selected);
				}
				Dirty = true;
			}

			void Render_Cloud_Buttons(ShellCanvasClass & canvas, float x, float y, float w, float h)
			{
				bool const running = Commander::Auto_Backup_Note().State == Commander::BackupNote::Kind::RUNNING;
				Button(canvas, x, y, w, h, "RESTORE SAVES", 1, CLOUD_RESTORE, false);
				Tip(x, y, w, h, "Choose saves to bring back from Epic Cloud.");
				Button(canvas, x + w + 24.0f, y, w, h, running ? "BACKING UP" : "BACK UP NOW", 1, CLOUD_BACK_UP, false, !running);
				Tip(x + w + 24.0f, y, w, h, Cloud.Line.c_str());
			}

			int Restore_Saves(void)
			{
				bool const changed = Shell_Restore_Saves();
				Dirty = true;
				Cloud.Refresh();
				if (!changed) return(-1);
				Reset_Pictures();
				Owner->Fill_List(NULL);
				TabSelection.fill(-1);
				TabScroll.fill(0);
				Selected = First_Valid();
				Scroll = 0;
				return(-1);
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

			void Move_To(int index)
			{
				if (Owner->Files.Count() == 0) return;
				Pick(std::clamp(index, 0, Owner->Files.Count() - 1));
				Keep_Visible();
				if (Expanded) {
					std::erase_if(Pictures, [this](ArchivePictureType const & pic) {return(pic.Index != Selected);});
				}
			}

			void Pick(int index)
			{
				if (index < 0 || index >= Owner->Files.Count()) return;
				if (Selected != index) {
					if (Expanded) Preview = {};
					Turn.Start(Selected, index, Owner->Files.Count(), !Expanded && AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
				}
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
				char clock[48] = {};
				if (!FileTimeToLocalFileTime(&entry->DateTime, &ft) || !FileTimeToSystemTime(&ft, &time)) return(std::string());
				std::string const date = Shell_Short_Date(time);
				if (date.empty() || !GetTimeFormatA(LOCALE_USER_DEFAULT, TIME_NOSECONDS, &time, nullptr, clock, sizeof(clock))) return(std::string());
				return(date + "  " + From_Ansi(clock));
			}

			bool Confirm_Delete(FileEntryClass const & entry)
			{
				bool const answer = Confirm_Saved_Game("DEL", "DELETE SAVED GAME", "Permanently delete this saved game?", "DELETE",
					entry.Descr[0] != '\0' ? entry.Descr : entry.Filename, Format_Save_When(&entry));
				Dirty = true;
				return(answer);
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
				if (!Confirm_Delete(*entry)) {
					return(-1);
				}
				if (!Owner->Delete_File(entry->Filename)) {
					return(-1);
				}
				Count_Removed(entry);
				delete entry;
				Owner->Files.Delete_Index(Selected);
				Reset_Pictures();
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
						if (exists) {
							bool const answer = Confirm_Saved_Game("SAV", "OVERWRITE SAVED GAME", "Overwrite this saved game?", "OVERWRITE",
								entry->Valid && entry->Descr[0] != '\0' ? entry->Descr : filename, Format_Save_When(entry));
							Dirty = true;
							if (!answer) {
								return(-1);
							}
						}
						if (!Owner->Save_File(filename, Text.c_str())) {
							WWMessageBox().Process(TXT_ERROR_SAVING_GAME, TXT_OK, TXT_NONE, TXT_NONE);
							return(-1);
						}
						if (Owner->Description != NULL) {
							strcpy(Owner->Description, Text.c_str());
						}
						return(1);
					}

					case LoadOptionsClass::WWDELETE: {
						if (!entry->Valid) return(-1);
						if (!Confirm_Delete(*entry)) {
							return(-1);
						}
						if (!Owner->Delete_File(entry->Filename)) return(-1);
						Reset_Pictures();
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
			ShellRowScrollClass Scrollbar;
			int Rows;
			std::string Text;

			enum {CLOUD_BACK_UP = 3, CLOUD_RESTORE};
			ShellCloudStatusClass Cloud;
			bool FullScreenStudio = false;
			HoloRectType PictureBounds;
			HoloRectType ArchiveBounds;
			bool Expanded = false;
			std::vector<ArchivePictureType> Pictures;
			std::vector<HoloArchiveItemType> Archive;
			std::array<int, HoloArchive::VISIBLE> Uploaded = {-1, -1, -1};
			std::array<int, 3> TabSelection = {-1, -1, -1};
			std::array<int, 3> TabScroll = {};
			HoloAnim::ArchiveTurn Turn;
			HoloArchive::Focus Preview;
			int CardHover = -1;
			DWORD LastPan = 0;
			double PanSeconds = 0.0;
	};

	// A menu preview can only select a file that passed the normal compatibility and mode checks.
	SaveListKind asked = RequestedKind;
	bool const locked = RequestedLocked;
	RequestedKind = SaveListKind::All;
	RequestedLocked = false;
	ListKind = SaveListKind::All;
	ListLocked = false;
	Fill_List(NULL);
	if (_stricmp(Extension, "SAV") == 0) {
		if (asked == SaveListKind::All && Style == LOAD && !requested.empty()) {
			for (int index = 0; index < Files.Count(); ++index) {
				auto const * entry = Files[index];
				if (entry->Valid && !_stricmp(requested.c_str(), entry->Filename)) {
					asked = entry->Type == GAME_NORMAL ? SaveListKind::Campaign : (entry->IsWDT ? SaveListKind::Wdt : SaveListKind::Skirmish);
					break;
				}
			}
		}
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
		FileScreenClass screen(this, requested);
		screen.Holo_Shot_Page(HoloShotFolder, Style == SAVE ? "save" : "load", HoloShotScheme, [](ShellScreenClass & shown, void * context) {
			auto const & list = *static_cast<LoadOptionsClass *>(context);
			if (list.Style == LOAD && list.Files.Count() > 0) {
				std::string const prefix = std::string("p2_load_") + list.HoloShotScheme;
				auto const & files = static_cast<FileScreenClass &>(shown);
				if (Holo_Shot_Archive() && files.Has_Map() && AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL) {
					bool const focus = GameInFocus;
					GameInFocus = true;
					int const initial = files.Preview_Index();
					// Frozen HoloShot advances the presentation by one sixtieth per pass.
					auto wait_for = [&](bool map) {
						using Turn = HoloAnim::ArchiveTurn;
						int const limit = (int)std::ceil((Turn::FilmSeconds + Turn::MapSeconds) * 60);
						for (int pass = 0; pass < limit && files.Showing_Map() != map; pass += 6) shown.Holo_Shot_Passes(6);
						return(files.Showing_Map() == map && files.Preview_Index() == initial);
					};
					auto enlarge = [&](bool map, bool space, char const * name) {
						int const result = space ? shown.Shot_Key(VK_SPACE) : shown.Shot_Click(6, 0);
						int const frame = files.Preview_Frame();
						shown.Holo_Shot_Passes(24);
						if (name) shown.Holo_Shot_Still(list.HoloShotFolder, (prefix + name).c_str());
						bool const opened = result == -1 && files.Preview_Open() && files.Showing_Map() == map && files.Preview_Frame() == frame;
						if (files.Preview_Open()) shown.Shot_Key(VK_ESCAPE);
						shown.Holo_Shot_Passes(24);
						return(opened && !files.Preview_Open() && files.Preview_Index() == initial);
					};
					bool const map = wait_for(true);
					shown.Holo_Shot_Still(list.HoloShotFolder, (prefix + "_map_card").c_str());
					bool const click = map && enlarge(true, false, "_map");
					bool const space = map && enlarge(true, true, nullptr);
					bool const film = wait_for(false);
					shown.Holo_Shot_Still(list.HoloShotFolder, (prefix + "_film_card").c_str());
					bool const back = film && enlarge(false, false, "_film");
					DebugString("HoloInput: load %s open map and return: %s\n", list.HoloShotScheme, click && space ? "ok" : "FAILED");
					DebugString("HoloInput: load %s cycle to map and back to film: %s\n", list.HoloShotScheme, map && back ? "ok" : "FAILED");
					GameInFocus = focus;
				}
				if (Holo_Shot_Archive() && list.Files.Count() > 1) {
					int const initial = files.Preview_Index();
					int const next = (initial + 1) % list.Files.Count();
					bool const focus = GameInFocus;
					GameInFocus = true;
					bool const moved = shown.Shot_Click(8, next) == -1 && files.Preview_Index() == next;
					shown.Holo_Shot_Passes(3);
					shown.Holo_Shot_Still(list.HoloShotFolder, (prefix + "_turn").c_str());
					shown.Holo_Shot_Passes(75);
					files.Log_Preview();
					shown.Holo_Shot_Still(list.HoloShotFolder, (prefix + "_loop_a").c_str());
					shown.Holo_Shot_Passes(9);
					shown.Holo_Shot_Still(list.HoloShotFolder, (prefix + "_loop_b").c_str());
					bool const returned = shown.Shot_Click(8, initial) == -1 && files.Preview_Index() == initial;
					if (!list.ListLocked && list.ListKind != SaveListKind::All) {
						int const tab = (int)list.ListKind - (int)SaveListKind::Campaign;
						bool const switched = shown.Shot_Click(5, (tab + 1) % 3) == -1;
						shown.Holo_Shot_Passes(26);
						bool const back = shown.Shot_Click(5, tab) == -1;
						shown.Holo_Shot_Passes(26);
						DebugString("HoloInput: load %s tabs keep selection: %s\n", list.HoloShotScheme,
							switched && back && files.Preview_Index() == initial ? "ok" : "FAILED");
					}
					GameInFocus = focus;
					DebugString("HoloInput: load %s next and previous preview: %s\n", list.HoloShotScheme, moved && returned ? "ok" : "FAILED");
				}
				shown.Shot_Key(VK_SPACE);
				if (files.Preview_Open()) {
					shown.Holo_Shot_Passes(24);
					shown.Holo_Shot_Still(list.HoloShotFolder, (prefix + "_expanded").c_str());
					shown.Shot_Key(VK_ESCAPE);
					shown.Holo_Shot_Passes(24);
					DebugString("HoloInput: load %s return from the enlarged preview: %s\n", list.HoloShotScheme, files.Preview_Open() ? "FAILED" : "ok");
				}
				shown.Shot_Key(VK_END);
				shown.Holo_Shot_Passes(64);
				files.Log_Preview();
				shown.Holo_Shot_Still(list.HoloShotFolder, (prefix + "_last").c_str());
			}
			shown.Shot_Key(VK_TAB);
			shown.Holo_Shot_Passes(52);
		}, this, "tab");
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
		FileScreenClass screen(this, requested);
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
		virtual float Box_Height(void) const override {return(Height);}

	private:
		static constexpr float WIDTH = 1760.0f;

		struct EntryType
		{
			std::string Key;
			std::string Value;
			unsigned Accent = 0;
		};

		std::vector<EntryType> Entries;
		bool Copied;
		bool AllowUpdates;
		float Height;
};


VersionDialogClass::VersionDialogClass(void) :
	Entries(),
	Copied(false),
	AllowUpdates(!ScenarioActive && !UpdateService::Instance().Is_Match_Active()),
	Height(920.0f)
{
	Use_Backdrop(150);
	Use_MenuStudio_Skin();

	char buffer[256];
	if (Addon_Installed(ADDON_FIRESTORM)) {
		snprintf(buffer, sizeof(buffer), "%s: %s", Fetch_String(TXT_SHORT_TITLE), Get_Addon_Title(ADDON_FIRESTORM));
	} else {
		snprintf(buffer, sizeof(buffer), "%s", Fetch_String(TXT_SHORT_TITLE));
	}
	Entries.push_back({"TITLE", From_Ansi(buffer), SHELL_AMBER});

#ifdef _DEBUG
	snprintf(buffer, sizeof(buffer), "%s (Debug)  %s  %s", OPENTS_VERSION_DISPLAY, OPENTS_BUILD_DESCRIPTION, OPENTS_COMMIT_DATE);
#else
	snprintf(buffer, sizeof(buffer), "%s (Release)  %s  %s", OPENTS_VERSION_DISPLAY, OPENTS_BUILD_DESCRIPTION, OPENTS_COMMIT_DATE);
#endif
	Entries.push_back({"BUILD", buffer, 0});

	snprintf(buffer, sizeof(buffer), "v%s (Internal %s)", Version_Name(), VerNum.Version_Name());
	Entries.push_back({"ENGINE", buffer, 0});

	char const * renderer = Backend_Renderer_Name() != nullptr ? Backend_Renderer_Name() : "Auto";
	snprintf(buffer, sizeof(buffer), "%s  (%d " SHELL_TIMES " %d)", renderer, Options.ScreenWidth, Options.ScreenHeight);
	Entries.push_back({"RENDERER", buffer, 0});

	int cpu_type = 5;
	char vendor[64] = "";
	Get_CPU_Type(cpu_type, vendor, sizeof(vendor) - 1);
	Entries.push_back({"PROCESSOR", vendor[0] != '\0' ? vendor : "Unknown", 0});

	buffer[0] = '\0';
	Get_Language_Version(buffer);
	Entries.push_back({"LANGUAGE", From_Ansi(buffer), 0});

	if (AllowUpdates) {
		UpdateSnapshot const upd = UpdateService::Instance().Snapshot();
		std::string upd_status = "Not checked";
		unsigned upd_col = SHELL_MUTED;
		if (upd.has_update && !upd.latest_release_id.empty()) {
			upd_status = "Update " + upd.latest_release_id + " available";
			if (!upd.is_offline_only && (upd.download_bytes > 0 || upd.files_to_update > 0)) {
				upd_status += " \xE2\x80\x94 " + UpdateService::Format_Download_Summary(upd.download_bytes, upd.files_to_update);
			}
			upd_col = SHELL_GREEN;
		} else if (upd.update_checked && upd.phase == UpdatePhase::UpToDate) {
			upd_status = "Up to date";
			upd_col = SHELL_GREEN;
		}
		Entries.push_back({"UPDATES", upd_status, upd_col});
		Height = 1016.0f;
	}
}


void VersionDialogClass::Render(ShellCanvasClass & canvas)
{
	unsigned const trim = Shell_Highlight(canvas);
	canvas.Fill(0.0f, 0.0f, WIDTH, 3.0f, trim);
	canvas.Fill(0.0f, Height - 3.0f, WIDTH, 3.0f, trim);
	Panel_Head(canvas, 0.0f, 0.0f, WIDTH, "VER", "BUILD & SYSTEM INFORMATION", SHELL_AMBER);

	float y = 70.0f + 44.0f;
	for (size_t i = 0; i < Entries.size(); i++) {
		EntryType const & e = Entries[i];
		unsigned const val_col = e.Accent != 0 ? e.Accent : SHELL_WHITE;
		canvas.Text(64.0f, y + 24.0f, e.Key.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		if (Holo_Drawing(canvas)) {
			// Over the holotable a value is never cut or run past the box: it shrinks, then scrolls.
			Fit_Line(canvas, 340.0f, y + 20.0f, WIDTH - 64.0f - 340.0f, e.Value.c_str(), SHELL_FONT_BODY, 32.0f, val_col);
		} else {
			canvas.Text(340.0f, y + 20.0f, e.Value.c_str(), SHELL_FONT_BODY, 32.0f, val_col);
		}
		if (i + 1 < Entries.size()) Shell_Row_Rule(canvas, 64.0f, y + 92.0f, WIDTH - 128.0f);
		y += 94.0f;
	}

	float const bh = 96.0f;
	float const by = Height - 48.0f - bh;
	if (AllowUpdates) {
		Button(canvas, 64.0f, by, 370.0f, bh, "CHECK FOR UPDATES", 3, 0, false, true);
		Button(canvas, 64.0f + 370.0f + 20.0f, by, 330.0f, bh, "VERIFY & REPAIR", 4, 0, false, true);
		Button(canvas, WIDTH - 64.0f - 250.0f - 20.0f - 270.0f, by, 270.0f, bh, Copied ? "COPIED" : "COPY INFO", 2, 0, false, true);
		Button(canvas, WIDTH - 64.0f - 250.0f, by, 250.0f, bh, "CLOSE", 1, 0, true, true);
	} else {
		float const bw = 320.0f;
		Button(canvas, WIDTH - 64.0f - bw * 2.0f - 24.0f, by, bw, bh, Copied ? "COPIED" : "COPY INFO", 2, 0, false, true);
		Button(canvas, WIDTH - 64.0f - bw, by, bw, bh, "CLOSE", 1, 0, true, true);
	}
}


int VersionDialogClass::Click(int id, int arg, int direction)
{
	(void)arg;
	(void)direction;
	if (id == 1 || id == 3 || id == 4) {
		return(id);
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
	int const action = [&]() {
		VersionDialogClass dialog;
		return(dialog.Run());
	}();
	if (action == 3) {
		Shell_Update_Run_Check();
	} else if (action == 4) {
		Shell_Update_Run_Verify();
	}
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
