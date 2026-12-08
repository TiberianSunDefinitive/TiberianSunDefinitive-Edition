/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellscreen.h"

#include "_keyboar.h"
#include "_rules.h"
#include "_surface.h"
#include "_xmouse.h"
#include "conquer.h"
#include "dbgprint.h"
#include "spawner.h"
#include "dsaudio.h"
#include "gamewindow.h"
#include "globals.h"
#include "keyboard.h"
#include "msgloop.h"
#include "netshare.h"
#include "overlayhost.h"
#include "playercolors.h"
#include "goptions.h"
#include "gpusprite.h"
#include "gscreen.h"
#include "ownrdraw.h"
#include "rules.h"
#include "shellmenu.h"
#include "surface.h"
#include "taunt.h"
#include "video.h"
#include "viewdiag.h"
#include "voc.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <vector>


unsigned Shell_Colorref_To_RGB(COLORREF color)
{
	return((GetRValue(color) << 16) | (GetGValue(color) << 8) | GetBValue(color));
}


std::string Shell_Upper(char const * text)
{
	std::string out = text != nullptr ? text : "";
	for (char & ch : out) {
		ch = (char)toupper((unsigned char)ch);
	}
	return(out);
}


// Game text is in the system code page; the shell draws UTF-8.
std::string Shell_From_Ansi(char const * text)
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
/// Breaks text into lines that fit the width given, at spaces and at the text's own line
/// breaks. A word too long for a line is left whole on a line of its own.
/// </summary>
std::vector<std::string> Shell_Wrap(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float width)
{
	std::vector<std::string> lines;
	std::string source = text != nullptr ? text : "";
	size_t start = 0;
	while (start <= source.size()) {
		size_t end = source.find('\n', start);
		std::string paragraph = source.substr(start, end == std::string::npos ? std::string::npos : end - start);
		if (!paragraph.empty() && paragraph.back() == '\r') {
			paragraph.pop_back();
		}

		std::string line;
		size_t at = 0;
		while (at < paragraph.size()) {
			size_t space = paragraph.find(' ', at);
			std::string word = paragraph.substr(at, space == std::string::npos ? std::string::npos : space - at);
			std::string trial = line.empty() ? word : line + " " + word;
			if (!line.empty() && canvas.Measure(trial.c_str(), font, size) > width) {
				lines.push_back(line);
				line = word;
			} else {
				line = trial;
			}
			if (space == std::string::npos) break;
			at = space + 1;
		}
		lines.push_back(line);

		if (end == std::string::npos) break;
		start = end + 1;
	}
	return(lines);
}


bool Shell_Dialogs_Available(void)
{
	return(Shell_Menu_Wanted() && HiddenSurface != nullptr && HiddenSurface->Get_Width() > 0 && Shell_Graphics_Startup());
}


ShellScreenClass::ShellScreenClass(void) :
	Dirty(true),
	MouseX(0.0f),
	MouseY(0.0f),
	ScreenWidth(0),
	ScreenHeight(0),
	Scale(1.0f),
	OffX(0.0f),
	OffY(0.0f),
	Canvas(),
	Frame16(),
	Clean16(),
	LastPresent(0),
	Animating(false),
	LastAnimate(0),
	RepeatCode(0),
	RepeatKey(0),
	RepeatNext(0),
	Hits(),
	HoverId(-1),
	HoverArg(0),
	Dragging(false),
	DragId(-1),
	DragArg(0),
	DragX(0.0f),
	DragY(0.0f),
	DragW(1.0f),
	DragH(1.0f),
	DragVertical(false),
	Backdrop(false),
	BackdropDarkness(0),
	BackPixels(),
	BackWidth(0),
	BackHeight(0),
	HoverPrimed(false),
	LastHoverSfx(0),
	LastDragSfx(0),
	LastDragFraction(0.0f)
{
}


namespace {
	std::string ShotFolder;

	struct ShellSfxSlotType {
		char const * Filename;
		std::vector<unsigned char> Sample;
		bool Attempted;
	};

	ShellSfxSlotType _ShellSfxSlots[SHELL_SFX_COUNT] = {
		{"ui_select.wav", {}, false},
		{"ui_rollover.wav", {}, false},
		{"ui_back.wav", {}, false},
		{"ui_toggle.wav", {}, false}
	};

	bool Shell_Is_Back_Button_Label(char const * label)
	{
		if (label == nullptr || label[0] == '\0') {
			return(false);
		}
		static char const * const _back_labels[] = {
			"BACK", "CANCEL", "MAIN MENU", "CLOSE", "LEAVE",
			"REVERT", "ABORT", "NO", "HIDE", "DISCONNECT",
			"SIGN OUT", "REFUSE"
		};
		for (char const * back : _back_labels) {
			if (_stricmp(label, back) == 0) {
				return(true);
			}
		}
		return(false);
	}

	bool Shell_Hit_Is_Interactive(ShellHitType const & hit)
	{
		if (hit.Id == SHELL_DROPDOWN_ITEM_HIT) {
			return(true);
		}
		if (hit.Id < 0 || hit.Id == SHELL_LOGO_HIT) {
			return(false);
		}
		if (hit.W >= 3839.0f && hit.H >= 2159.0f) {
			return(false);
		}
		if (hit.Flags == SHELL_HIT_PLAIN && hit.W >= 600.0f && hit.H >= 300.0f) {
			return(false);
		}
		return(true);
	}

	void Shell_Play_Click_Sound(ShellHitType const & hit, int direction)
	{
		if ((hit.Flags & SHELL_HIT_DROPDOWN) != 0) {
			return;
		}
		if (!Shell_Hit_Is_Interactive(hit)) {
			return;
		}
		if ((hit.Flags & (SHELL_HIT_TOGGLE | SHELL_HIT_CHECK)) != 0) {
			bool const turning_on = (hit.Flags & SHELL_HIT_STATE_ON) == 0;
			Shell_Play_Sound(SHELL_SFX_TOGGLE, turning_on ? 1050 : 940);
			return;
		}
		if ((hit.Flags & SHELL_HIT_CYCLE) != 0) {
			Shell_Play_Sound(SHELL_SFX_TOGGLE, direction > 0 ? 1020 : 980);
			return;
		}
		if (direction <= 0) {
			return;
		}
		Shell_Play_Sound((hit.Flags & SHELL_HIT_BACK) != 0 ? SHELL_SFX_BACK : SHELL_SFX_SELECT);
	}
}


void Shell_Play_Sound(ShellSfx sfx, int freq_permille)
{
	if (Debug_Quiet || !Audio_Available() || Options.SoundVolume <= 0.0f) {
		return;
	}
	if (sfx < 0 || sfx >= SHELL_SFX_COUNT) {
		return;
	}
	int const freq = std::clamp(freq_permille, 500, 2000);
	float const gain = (sfx == SHELL_SFX_ROLLOVER) ? 0.55f : 0.70f;
	ShellSfxSlotType & slot = _ShellSfxSlots[sfx];
	if (!slot.Attempted) {
		slot.Attempted = true;
		if (!Taunt_Read_Sound(slot.Filename, slot.Sample)) {
			slot.Sample.clear();
		}
	}
	if (!slot.Sample.empty()) {
		int const volume = std::clamp(int(255.0f * gain * Options.SoundVolume + 0.5f), 0, 255);
		if (volume > 0) {
			Audio.Play_Sample(slot.Sample.data(), 100, volume, 0, freq);
		}
		return;
	}
	if (Rule != nullptr) {
		VocType voc = VOC_NONE;
		switch (sfx) {
			case SHELL_SFX_SELECT:
			case SHELL_SFX_TOGGLE:
				voc = Rule->GenericClick;
				break;
			case SHELL_SFX_ROLLOVER:
				voc = Rule->GenericBeep;
				break;
			case SHELL_SFX_BACK:
				voc = Rule->ScoldSound;
				break;
			default:
				break;
		}
		if (voc != VOC_NONE) {
			if (VocClass * v = VocClass_From_Name(Voc_Name(voc))) {
				v->Play(gain, 0, 0, freq);
			} else {
				Sound_Effect(voc, gain);
			}
		}
	}
}


void Shell_Shot_Request(char const * folder)
{
	ShotFolder = folder != nullptr ? folder : "";
}


char const * Shell_Shot_Folder(void)
{
	return(ShotFolder.empty() ? nullptr : ShotFolder.c_str());
}


bool ShellScreenClass::Snapshot(char const * path, int width, int height)
{
	ShellCanvasClass canvas;
	if (!canvas.Resize(width, height)) {
		return(false);
	}
	float const scale = std::min(width / (float)SHELL_DESIGN_WIDTH, height / (float)SHELL_DESIGN_HEIGHT);
	canvas.Set_Transform(scale, (width - SHELL_DESIGN_WIDTH * scale) / 2.0f, (height - SHELL_DESIGN_HEIGHT * scale) / 2.0f);
	canvas.Clear(SHELL_BLACK);
	float const boxw = Box_Width();
	float const boxh = Box_Height();
	Shell_Draw_Grid(canvas);
	if (boxw > 0.0f && boxh > 0.0f) {
		// A box is placed as Layout places it on a display of this size.
		float box = std::max(height / (float)SHELL_DESIGN_HEIGHT, 0.45f);
		box = std::min(box, std::min(width * 0.94f / boxw, height * 0.94f / boxh));
		canvas.Set_Transform(box, (width - boxw * box) / 2.0f, (height - boxh * box) / 2.0f);
	}
	Hits.clear();
	Tips.clear();
	Render(canvas);
	canvas.Clear_Clip();
	Draw_Dropdown(canvas);
	canvas.Sync();

	FILE * file = fopen(path, "wb");
	if (file == nullptr) {
		return(false);
	}
	uint32_t const image = (uint32_t)width * (uint32_t)height * 4u;
	uint8_t header[54] = {'B', 'M'};
	auto put32 = [&header](int at, uint32_t value) {
		for (int byte = 0; byte < 4; byte++) header[at + byte] = (uint8_t)(value >> (8 * byte));
	};
	put32(2, 54u + image);
	put32(10, 54u);
	put32(14, 40u);
	put32(18, (uint32_t)width);
	put32(22, (uint32_t)-height);
	header[26] = 1;
	header[28] = 32;
	put32(34, image);
	fwrite(header, 1, sizeof(header), file);
	fwrite(canvas.Get_Pixels(), 4, (size_t)width * height, file);
	fclose(file);
	DebugString("[SHELLSHOT] %s %dx%d\n", path, width, height);
	return(true);
}


void ShellScreenClass::Layout(void)
{
	ScreenWidth = HiddenSurface->Get_Width();
	ScreenHeight = HiddenSurface->Get_Height();

	float boxw = Box_Width();
	float boxh = Box_Height();
	if (boxw > 0.0f && boxh > 0.0f) {
		// A box keeps its 4K proportions, but is never shrunk past legibility on a small
		// display, nor allowed to run off one.
		Scale = std::max(ScreenHeight / (float)SHELL_DESIGN_HEIGHT, 0.45f);
		Scale = std::min(Scale, std::min(ScreenWidth * 0.94f / boxw, ScreenHeight * 0.94f / boxh));
		OffX = (ScreenWidth - boxw * Scale) / 2.0f;
		OffY = (ScreenHeight - boxh * Scale) / 2.0f;
	} else {
		Scale = std::min(ScreenWidth / (float)SHELL_DESIGN_WIDTH, ScreenHeight / (float)SHELL_DESIGN_HEIGHT);
		OffX = (ScreenWidth - SHELL_DESIGN_WIDTH * Scale) / 2.0f;
		OffY = (ScreenHeight - SHELL_DESIGN_HEIGHT * Scale) / 2.0f;
	}
	Canvas.Resize(ScreenWidth, ScreenHeight);
	Canvas.Set_Transform(Scale, OffX, OffY);
	Frame16.assign((size_t)ScreenWidth * ScreenHeight, 0);
	Clean16.clear();
	Dirty = true;
}


static void Read_Surface(Surface * surface, uint32_t * dest, int destwidth, int destheight, int x, int y, bool is565)
{
	if (surface == nullptr || surface->Bytes_Per_Pixel() != 2) {
		return;
	}
	uint8_t const * base = (uint8_t const *)surface->Lock();
	if (base == nullptr) {
		return;
	}
	int stride = surface->Stride();
	int width = std::min(surface->Get_Width(), destwidth - x);
	int height = std::min(surface->Get_Height(), destheight - y);
	for (int row = 0; row < height; row++) {
		uint16_t const * in = (uint16_t const *)(base + row * stride);
		uint32_t * out = dest + (size_t)(y + row) * destwidth + x;
		for (int col = 0; col < width; col++) {
			unsigned p = in[col];
			unsigned r, g, b;
			if (is565) {
				r = (p >> 11) & 0x1F; g = (p >> 5) & 0x3F; b = p & 0x1F;
				r = (r << 3) | (r >> 2); g = (g << 2) | (g >> 4); b = (b << 3) | (b >> 2);
			} else {
				r = (p >> 10) & 0x1F; g = (p >> 5) & 0x1F; b = p & 0x1F;
				r = (r << 3) | (r >> 2); g = (g << 3) | (g >> 2); b = (b << 3) | (b >> 2);
			}
			out[col] = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
	surface->Unlock();
}


/// <summary>
/// Takes a copy of what is on screen to draw behind the screen or dialog. In a running game
/// the playfield and sidebar go to the screen without passing through the hidden surface, so
/// the frame is put back together from them the same way the presenter places them.
/// </summary>
void ShellScreenClass::Capture_Backdrop(void)
{
	BackWidth = HiddenSurface->Get_Width();
	BackHeight = HiddenSurface->Get_Height();
	BackPixels.assign((size_t)BackWidth * BackHeight, 0xFF000000u);
	bool is565 = Shell_Surface_Is_565();

	if (ScenarioActive && GameActive && CompositeSurface != nullptr && CompositeSurface->Get_Height() == BackHeight) {
		int mapx = 0;
		if (!Options.IsSidebarOnRight && SidebarSurface != nullptr) {
			mapx = SidebarSurface->Get_Width();
		}
		Read_Surface(CompositeSurface, BackPixels.data(), BackWidth, BackHeight, mapx, 0, is565);
		if (SidebarSurface != nullptr) {
			int sidex = Options.IsSidebarOnRight ? CompositeSurface->Get_Width() : 0;
			Read_Surface(SidebarSurface, BackPixels.data(), BackWidth, BackHeight, sidex, 0, is565);
		}
	} else {
		Read_Surface(HiddenSurface, BackPixels.data(), BackWidth, BackHeight, 0, 0, is565);
	}

	/*
	 * Under the GPU world view the battlefield part of the composite holds only the interface
	 * over the overlay key, and the world is dimmed on the GPU. The key is kept exact here, as
	 * darkened it would be the same black as the interface's darkest fills and those would turn
	 * see-through while the menu is up.
	 */
	bool const keyed = ScenarioActive && GameActive && GpuSprite_Skip_Cpu && CompositeSurface != nullptr && CompositeSurface->Get_Height() == BackHeight;
	int keyx0 = 0;
	int keyx1 = 0;
	uint32_t key = 0;
	if (keyed) {
		keyx0 = (!Options.IsSidebarOnRight && SidebarSurface != nullptr) ? SidebarSurface->Get_Width() : 0;
		keyx1 = std::min(BackWidth, keyx0 + CompositeSurface->Get_Width());
		unsigned const p = GPU_WORLD_OVERLAY_KEY;
		unsigned r = (p >> 11) & 0x1F;
		unsigned g = (p >> 5) & 0x3F;
		unsigned b = p & 0x1F;
		r = (r << 3) | (r >> 2);
		g = (g << 2) | (g >> 4);
		b = (b << 3) | (b >> 2);
		key = 0xFF000000u | (r << 16) | (g << 8) | b;
	}

	// The backdrop is darkened once here rather than on every frame.
	int keep = 255 - std::clamp(BackdropDarkness, 0, 255);
	for (size_t at = 0; at < BackPixels.size(); at++) {
		uint32_t & pixel = BackPixels[at];
		if (keyed && pixel == key) {
			int const x = (int)(at % (size_t)BackWidth);
			if (x >= keyx0 && x < keyx1) continue;
		}
		uint32_t red = ((pixel >> 16) & 0xFF) * keep / 255;
		uint32_t green = ((pixel >> 8) & 0xFF) * keep / 255;
		uint32_t blue = (pixel & 0xFF) * keep / 255;
		pixel = 0xFF000000u | (red << 16) | (green << 8) | blue;
	}
}


void ShellScreenClass::Redraw(void)
{
	DWORD now = GetTickCount();
	bool drew = Dirty;
	LARGE_INTEGER frequency, t0, t1, t2, t3;
	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&t0);
	t1 = t2 = t3 = t0;
	if (Dirty) {
		Hits.clear();
		Tips.clear();
		Animating = false;
		if (Backdrop && !BackPixels.empty()) {
			Canvas.Reset_Transform();
			Canvas.Draw_Pixels(BackPixels.data(), BackWidth, BackHeight, 0.0f, 0.0f, (float)ScreenWidth, (float)ScreenHeight);
			Canvas.Set_Transform(Scale, OffX, OffY);
		} else {
			Canvas.Clear(ShellGrid::MASK_SENTINEL);
		}
		QueryPerformanceCounter(&t1);

		// The music is streamed from this thread, so it is fed between the stages of a frame
		// and never runs dry while the screen is drawn.
		Audio_Service_Streams();
		Render(Canvas);
		Audio_Service_Streams();
		Canvas.Clear_Clip();
		Draw_Dropdown(Canvas);
		if (TipHover.Shown) {
			Draw_Tip(Canvas);
		}
		Canvas.Sync();
		QueryPerformanceCounter(&t2);
		if (Backdrop && !BackPixels.empty()) {
			Canvas.Copy_To_16(Frame16.data(), ScreenWidth, ScreenWidth, ScreenHeight, 0, 0);
		} else {
			Clean16.resize((size_t)ScreenWidth * ScreenHeight);
			Canvas.Copy_To_16(Clean16.data(), ScreenWidth, ScreenWidth, ScreenHeight, 0, 0);
		}
		QueryPerformanceCounter(&t3);
		Dirty = false;
	}

	bool const animate_grid = !Backdrop && !Clean16.empty() && Clean16.size() == Frame16.size() && Canvas.Get_Width() == ScreenWidth && Canvas.Get_Height() == ScreenHeight;
	// Animate the background grid smoothly at interactive frame rate without re-running Render().
	if (drew || (animate_grid && now - LastPresent >= 16) || now - LastPresent >= 250) {
		if (animate_grid) {
			float scroll_x = 0.0f;
			float scroll_y = 0.0f;
			Shell_Grid_Scroll_At(t0.QuadPart, frequency.QuadPart, scroll_x, scroll_y);
			std::memcpy(Frame16.data(), Clean16.data(), Clean16.size() * sizeof(uint16_t));
			Shell_Draw_Grid_Masked_16(
				Frame16.data(),
				ScreenWidth,
				Canvas.Get_Pixels(),
				ShellGrid::MASK_SENTINEL,
				ScreenWidth,
				ScreenHeight,
				scroll_x,
				scroll_y
			);
		}
		Shell_Copy_16(*HiddenSurface, Frame16.data(), ScreenWidth, ScreenHeight);
		Update_Visible_Surface(HiddenSurface);
		LastPresent = now;
	}

	if (drew) {
		LARGE_INTEGER t4;
		QueryPerformanceCounter(&t4);
		auto ms = [&](LARGE_INTEGER a, LARGE_INTEGER b) {return((double)(b.QuadPart - a.QuadPart) * 1000.0 / frequency.QuadPart);};
		Shell_Transition_Shown("the next screen");
		std::string profile = Shell_Draw_Profile();
		if (ms(t0, t4) > 30.0) {
			DebugString("Shell: slow frame %.0f ms (background %.0f, drawing %.0f, convert %.0f, present %.0f; %s)\n",
				ms(t0, t4), ms(t0, t1), ms(t1, t2), ms(t2, t3), ms(t3, t4), profile.c_str());
		}
	}
}


ShellHitType const * ShellScreenClass::Find_Hit(float x, float y) const
{
	// Later hits sit on top, so an overlay wins over what it covers.
	for (auto it = Hits.rbegin(); it != Hits.rend(); ++it) {
		if (x >= it->X && x < it->X + it->W && y >= it->Y && y < it->Y + it->H) {
			return(&(*it));
		}
	}
	return(nullptr);
}


void ShellScreenClass::Hit(float x, float y, float w, float h, int id, int arg, int flags)
{
	Hits.push_back({x, y, w, h, id, arg, flags});
}


void ShellScreenClass::Tip(float x, float y, float w, float h, char const * text)
{
	if (text != nullptr && text[0] != '\0') {
		Tips.push_back({x, y, w, h, text});
	}
}


ShellTipType const * ShellScreenClass::Find_Tip(float x, float y) const
{
	// Later tips sit on top, as hits do.
	for (auto it = Tips.rbegin(); it != Tips.rend(); ++it) {
		if (x >= it->X && x < it->X + it->W && y >= it->Y && y < it->Y + it->H) {
			return(&(*it));
		}
	}
	return(nullptr);
}


/// <summary>
/// Draws the tip the mouse rests on, wrapped to a few lines in a framed box beside the mouse,
/// inside the screen or the dialog's box.
/// </summary>
void ShellScreenClass::Draw_Tip(ShellCanvasClass & canvas)
{
	ShellTipType const * tip = Find_Tip(MouseX, MouseY);
	if (tip == nullptr || tip->Text != TipHover.Text) {
		return;
	}
	float const size = 26.0f;
	float const pitch = 38.0f;
	float const pad = 20.0f;
	std::vector<std::string> const lines = Shell_Wrap(canvas, tip->Text.c_str(), SHELL_FONT_BODY, size, 1000.0f);
	if (lines.empty()) {
		return;
	}
	float width = 0.0f;
	for (std::string const & line : lines) {
		width = std::max(width, canvas.Measure(line.c_str(), SHELL_FONT_BODY, size));
	}
	float const w = width + pad * 2.0f;
	float const h = lines.size() * pitch + pad * 2.0f - (pitch - size);
	float const bw = Box_Width() > 0.0f ? Box_Width() : (float)SHELL_DESIGN_WIDTH;
	float const bh = Box_Height() > 0.0f ? Box_Height() : (float)SHELL_DESIGN_HEIGHT;
	float x = 0.0f;
	float y = 0.0f;
	ShellTip::Place(MouseX, MouseY, w, h, bw, bh, x, y);
	canvas.Fill(x, y, w, h, SHELL_PANEL2);
	canvas.Frame(x, y, w, h, 2.0f, SHELL_SOFT);
	for (size_t index = 0; index < lines.size(); index++) {
		canvas.Text(x + pad, y + pad + index * pitch, lines[index].c_str(), SHELL_FONT_BODY, size, SHELL_WHITE);
	}
}


/// <summary>
/// Keeps the game serviced for one pass. A network game goes on underneath, exactly as it
/// does under the dialogs these screens replace.
/// </summary>
/// <returns>bool; Has the game ended, so that the screen should close?</returns>
bool ShellScreenClass::Pump(void)
{
	// A background test run that has been closed leaves whatever screen is up.
	if (Spawner_Background_Quit() || Viewdiag_Menu_Done()) {
		return(true);
	}
	if (GameActive) {
		return(OwnerDraw::Dialog_Message_Handler());
	}
	Call_Back();
	Windows_Message_Handler();
	return(false);
}


/// <summary>
/// Draws the screen once and leaves it showing, for a notice that waits on nothing.
/// </summary>
void ShellScreenClass::Show_Once(void)
{
	if (Backdrop) {
		Capture_Backdrop();
	}
	Layout();
	Redraw();
}


/// <summary>
/// Gets the screen ready to be stepped from someone else's loop.
/// </summary>
static LARGE_INTEGER _TransitionStart = {};
static char const * _TransitionLabel = nullptr;


void Shell_Mark_Transition(char const * label)
{
	QueryPerformanceCounter(&_TransitionStart);
	_TransitionLabel = label;
}


void Shell_Transition_Shown(char const * screen)
{
	if (_TransitionLabel == nullptr) return;
	LARGE_INTEGER now;
	LARGE_INTEGER frequency;
	QueryPerformanceCounter(&now);
	QueryPerformanceFrequency(&frequency);
	double ms = (now.QuadPart - _TransitionStart.QuadPart) * 1000.0 / frequency.QuadPart;
	DebugString("Shell: %s to %s took %.0f ms\n", _TransitionLabel, screen, ms);
	_TransitionLabel = nullptr;
}


/*
**	The screens open now, the newest last; a screen can open another over itself.
*/
static std::vector<ShellScreenClass const *> _OpenScreens;


bool ShellScreenClass::Modal_Backdrop_Rect(int & x, int & y, int & w, int & h) const
{
	if (!Backdrop || Box_Width() <= 0.0f || Box_Height() <= 0.0f || ScreenWidth <= 0 || ScreenHeight <= 0) {
		return(false);
	}
	x = (int)std::floor(OffX);
	y = (int)std::floor(OffY);
	w = (int)std::ceil(OffX + Box_Width() * Scale) - x;
	h = (int)std::ceil(OffY + Box_Height() * Scale) - y;
	return(w > 0 && h > 0);
}


int Shell_Get_Overlay_Exclusions(int * rects, int max)
{
	if (_OpenScreens.empty() || rects == nullptr || max <= 0 || HiddenSurface == nullptr) {
		return(0);
	}

	int count = 0;
	for (ShellScreenClass const * screen : _OpenScreens) {
		if (screen == nullptr) {
			continue;
		}
		int x = 0, y = 0, w = 0, h = 0;
		if (!screen->Modal_Backdrop_Rect(x, y, w, h) || count >= max) {
			// A full-screen or overflowed screen covers the whole frame.
			rects[0] = 0;
			rects[1] = 0;
			rects[2] = HiddenSurface->Get_Width();
			rects[3] = HiddenSurface->Get_Height();
			return(1);
		}
		rects[count * 4 + 0] = x;
		rects[count * 4 + 1] = y;
		rects[count * 4 + 2] = w;
		rects[count * 4 + 3] = h;
		count++;
	}
	return(count);
}


float Shell_Get_Backdrop_Brightness(void)
{
	if (_OpenScreens.empty()) {
		return(1.0f);
	}
	return(_OpenScreens.back()->Backdrop_Brightness());
}


bool Shell_Screen_Is_Open(void)
{
	return(!_OpenScreens.empty());
}


void ShellScreenClass::Begin(void)
{
	_OpenScreens.push_back(this);
	if (_TransitionLabel == nullptr) {
		Shell_Mark_Transition("opening a screen");
	}
	if (Backdrop) {
		Capture_Backdrop();
	}
	Layout();
	HoverPrimed = false;
	Close_Dropdown();
	OwnerDraw::Capture_Mouse();
	Keyboard->Clear();
	Game_Window_Take_Wheel();

	// While a screen is up over a game, the presenter shows it rather than the playfield.
	++_dialog_count;
}


/// <summary>
/// Finishes with a screen that was begun.
/// </summary>
void ShellScreenClass::End(void)
{
	Close_Dropdown();
	auto found = std::find(_OpenScreens.begin(), _OpenScreens.end(), this);
	if (found != _OpenScreens.end()) {
		_OpenScreens.erase(found);
	}
	Shell_Mark_Transition("closing a screen");
	--_dialog_count;
	OwnerDraw::Release_Mouse();
	Keyboard->Clear();
}


/// <summary>
/// Handles the input that has arrived and puts the screen up, once.
/// </summary>
/// <returns>Returns with the screen's result, or -1 while it is still going.</returns>
int ShellScreenClass::Step(void)
{
	bool const oop_overlay = !GameInFocus && Overlay_Foreground_Is_Discord();
	if ((!GameInFocus && !oop_overlay) || HiddenSurface == nullptr) {
		return(-1);
	}

	// A display mode change replaces every surface, so the screen lays itself out again.
	if (HiddenSurface->Get_Width() != ScreenWidth || HiddenSurface->Get_Height() != ScreenHeight) {
		Layout();
	}

	int result = -1;
	DWORD now = GetTickCount();
	if (!GameInFocus || Overlay_Is_Active()) {
		// While an overlay has focus or input, hold menu interaction still so clicks/keys/tips never leak through,
		// while letting live lobby refreshes, animations and keepalive presents continue.
		Dragging = false;
		RepeatCode = 0;
		Keyboard->Clear();
		Game_Window_Take_Wheel();
		if (ShellTip::Step(TipHover, std::string(), now, SHELL_TIP_DELAY, false)) {
			Dirty = true;
		}
	} else {
		MouseX = (Get_Mouse_X() - OffX) / Scale;
		MouseY = (Get_Mouse_Y() - OffY) / Scale;

		ShellHitType const * hover = Find_Hit(MouseX, MouseY);
		int hoverid = hover != nullptr ? hover->Id : -1;
		int hoverarg = hover != nullptr ? hover->Arg : 0;
		if (!Hits.empty()) {
			if (!HoverPrimed) {
				HoverPrimed = true;
				LastHoverSfx = now;
			} else if ((hoverid != HoverId || hoverarg != HoverArg) && hover != nullptr && Shell_Hit_Is_Interactive(*hover) && now - LastHoverSfx >= 35) {
				Shell_Play_Sound(SHELL_SFX_ROLLOVER);
				LastHoverSfx = now;
			}
		}
		if (hoverid != HoverId || hoverarg != HoverArg) {
			HoverId = hoverid;
			HoverArg = hoverarg;
			Dirty = true;
		}

		if (Dragging) {
			if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) {
				float fraction = DragVertical
					? std::clamp((MouseY - DragY) / DragH, 0.0f, 1.0f)
					: std::clamp((MouseX - DragX) / DragW, 0.0f, 1.0f);
				if (DragId == SHELL_DROPDOWN_SCROLL_HIT) {
					Set_Dropdown_Scroll_Fraction(fraction);
				} else {
					Drag(DragId, DragArg, fraction);
					if (!DragVertical && fabsf(fraction - LastDragFraction) >= 0.015f && now - LastDragSfx >= 60) {
						Shell_Play_Sound(SHELL_SFX_TOGGLE, 960 + (int)(fraction * 80.0f));
						LastDragFraction = fraction;
						LastDragSfx = now;
					}
				}
			} else {
				Dragging = false;
				if (DragId != SHELL_DROPDOWN_SCROLL_HIT) {
					Release(DragId, DragArg);
				}
			}
			Dirty = true;
		}

		int wheel = Game_Window_Take_Wheel();
		if (wheel != 0 && hover != nullptr) {
			int const step = wheel > 0 ? 1 : -1;
			if (DropdownState.Open) {
				if (hover->Id == SHELL_DROPDOWN_ITEM_HIT || hover->Id == SHELL_DROPDOWN_PANEL_HIT || hover->Id == SHELL_DROPDOWN_SCROLL_HIT) {
					Step_Dropdown_Scroll(step);
				}
			} else {
				if ((hover->Flags & (SHELL_HIT_CYCLE | SHELL_HIT_DRAG | SHELL_HIT_DROPDOWN)) != 0) {
					Shell_Play_Sound(SHELL_SFX_TOGGLE, step > 0 ? 1050 : 940);
				}
				Wheel(hover->Id, hover->Arg, step);
			}
			Dirty = true;
		}

		while (result == -1 && Keyboard->Check() != KN_NONE) {
			int key = Keyboard->Get();
			if (key & KN_RLSE_BIT) {
				if ((key & 0xFF) == RepeatCode) {
					RepeatCode = 0;
				}
				continue;
			}
			int code = key & 0xFF;
			Dirty = true;

			if (code == VK_LBUTTON || code == VK_RBUTTON) {
				ClickButton = code;
				hover = Find_Hit(MouseX, MouseY);
				if (hover == nullptr) {
					result = Click(-1, 0, 1);
					continue;
				}
				int direction = code == VK_LBUTTON ? 1 : -1;
				if (DropdownState.Open) {
					if (hover->Id == SHELL_DROPDOWN_DISMISS_HIT) {
						Close_Dropdown();
						Shell_Play_Sound(SHELL_SFX_BACK);
						continue;
					}
					if (hover->Id == SHELL_DROPDOWN_PANEL_HIT) {
						continue;
					}
					if (hover->Id == SHELL_DROPDOWN_ITEM_HIT) {
						if (direction > 0) {
							Accept_Dropdown_Item(hover->Arg);
						}
						continue;
					}
				}
				if (hover->Id == SHELL_LOGO_HIT) {
					if (direction > 0) Shell_Logo_Click(hover->Arg != 0);
					continue;
				}
				if ((hover->Flags & SHELL_HIT_DRAG) && direction > 0) {
					Dragging = true;
					DragId = hover->Id;
					DragArg = hover->Arg;
					DragX = hover->X;
					DragY = hover->Y;
					DragW = std::max(hover->W, 1.0f);
					DragH = std::max(hover->H, 1.0f);
					DragVertical = (hover->H > hover->W);
					float fraction = DragVertical
						? std::clamp((MouseY - DragY) / DragH, 0.0f, 1.0f)
						: std::clamp((MouseX - DragX) / DragW, 0.0f, 1.0f);
					if (DragId == SHELL_DROPDOWN_SCROLL_HIT) {
						Set_Dropdown_Scroll_Fraction(fraction);
					} else {
						Drag(DragId, DragArg, fraction);
						if (!DragVertical) {
							Shell_Play_Sound(SHELL_SFX_TOGGLE, 960 + (int)(fraction * 80.0f));
						}
					}
					LastDragFraction = fraction;
					LastDragSfx = now;
					continue;
				}
				// The left end of a cycler steps it back, like the arrow drawn there.
				if ((hover->Flags & SHELL_HIT_CYCLE) && MouseX < hover->X + SHELL_CYCLER_ARROW) {
					direction = -1;
				}
				ShellHitType const clicked = *hover;
				bool const was_dropdown = DropdownState.Open;
				int const prev_trig_id = DropdownState.TriggerId;
				int const prev_trig_arg = DropdownState.TriggerArg;
				Shell_Play_Click_Sound(clicked, direction);
				result = Click(clicked.Id, clicked.Arg, direction);
				if ((clicked.Flags & SHELL_HIT_DROPDOWN) != 0 && result == -1) {
					if (direction < 0) {
						Shell_Play_Sound(SHELL_SFX_TOGGLE, 940);
					} else if (DropdownState.Open && (!was_dropdown || DropdownState.TriggerId != prev_trig_id || DropdownState.TriggerArg != prev_trig_arg)) {
						Shell_Play_Sound(SHELL_SFX_TOGGLE, 1050);
					} else if (was_dropdown && !DropdownState.Open) {
						Shell_Play_Sound(SHELL_SFX_BACK);
					}
				}
				continue;
			}

			// The first press of a key that repeats starts the repeat; Windows' own repeats are
			// passed over so the timing is the same everywhere.
			bool repeats = Repeats(code);
			if (repeats && code == RepeatCode) {
				continue;
			}
			if (repeats) {
				RepeatCode = code;
				RepeatKey = key;
				RepeatNext = GetTickCount() + 450;
			}
			if (code == VK_ESCAPE && DropdownState.Open) {
				Close_Dropdown();
				Shell_Play_Sound(SHELL_SFX_BACK);
				continue;
			}
			if (code == VK_ESCAPE) {
				Shell_Play_Sound(SHELL_SFX_BACK);
			}
			result = Key(code, key);
		}
		if (result != -1) {
			return(result);
		}

		// Held keys repeat after a pause, as text fields do everywhere else.
		if (RepeatCode != 0) {
			if ((GetAsyncKeyState(RepeatCode) & 0x8000) == 0 || !Repeats(RepeatCode)) {
				RepeatCode = 0;
			} else if ((int)(now - RepeatNext) >= 0) {
				RepeatNext = now + 33;
				Dirty = true;
				result = Key(RepeatCode, RepeatKey);
				if (result != -1) {
					RepeatCode = 0;
					return(result);
				}
			}
		}

		// A tip shows once the mouse has rested on its area, and goes when the mouse leaves it.
		ShellTipType const * tip = DropdownState.Open ? nullptr : Find_Tip(MouseX, MouseY);
		if (ShellTip::Step(TipHover, tip != nullptr ? tip->Text : std::string(), now, SHELL_TIP_DELAY, Dragging)) {
			Dirty = true;
		}
	}

	if (Animating && now - LastAnimate >= 50) {
		LastAnimate = now;
		Dirty = true;
	}

	if (Tick(now)) {
		Dirty = true;
	}

	Redraw();
	return(-1);
}


int ShellScreenClass::Run(void)
{
	Begin();

	int result = -1;
	while (result == -1) {
		if (Pump()) {
			result = Abandoned();
			break;
		}

		bool const oop_overlay = !GameInFocus && Overlay_Foreground_Is_Discord();
		if (!GameInFocus && !oop_overlay) {
			Sleep(50);
			continue;
		}

		if (HiddenSurface == nullptr) {
			break;
		}

		result = Step();
		if (result == -1) {
			result = Poll();
		}

		// These screens only change on input, so a short rest keeps a core free.
		Sleep(1);
	}

	End();
	return(result);
}


void ShellScreenClass::Header(ShellCanvasClass & canvas, char const * title, char const * code, std::vector<ShellTileType> const & tiles)
{
	Shell_Draw_Brand(canvas);

	float width = 300.0f;
	float x = SHELL_DESIGN_WIDTH - SHELL_MARGIN - (width * tiles.size() + 12.0f * (tiles.size() - 1));
	bool const nodlogo = Header_Nod();
	Shell_Draw_EVA_Tile(canvas, x - 12.0f, nodlogo);
	Hit(x - 12.0f - 300.0f, 96.0f, 300.0f, 104.0f, SHELL_LOGO_HIT, nodlogo ? 1 : 0);
	if (Shell_Logo_Speaking()) Animating = true;
	Shell_Draw_Version(canvas);
	for (ShellTileType const & tile : tiles) {
		canvas.Fill(x, 96.0f, width, 104.0f, tile.Background);
		canvas.Text(x + 18.0f, 110.0f, tile.Code, SHELL_FONT_MONO, 20.0f, tile.Ink, SHELL_ALIGN_LEFT, 0.14f);
		float valuex = x + 18.0f;
		if (tile.Icon != SHELL_ICON_NONE) {
			Icon(canvas, tile.Icon, valuex + 15.0f, 168.0f, 15.0f, tile.Ink);
			valuex += 44.0f;
		}
		Marquee(canvas, valuex, 152.0f, x + width - 18.0f - valuex, tile.Value.c_str(), SHELL_FONT_DISPLAY, 26.0f, tile.Ink);
		if (tile.Hit >= 0) {
			if (Is_Hover(tile.Hit, 0)) {
				canvas.Frame(x, 96.0f, width, 104.0f, 4.0f, SHELL_WHITE);
			}
			Hit(x, 96.0f, width, 104.0f, tile.Hit, 0, SHELL_HIT_BUTTON);
		}
		x += width + 12.0f;
	}

	float titlewidth = canvas.Text(SHELL_MARGIN, SHELL_TITLE_Y, title, SHELL_FONT_DISPLAY, 44.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.12f);
	canvas.Text(SHELL_MARGIN + titlewidth + 32.0f, SHELL_TITLE_Y + 16.0f, code, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.2f);
}


void ShellScreenClass::Panel(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	canvas.Fill(x, y, w, h, SHELL_PANEL);
	canvas.Frame(x, y, w, h, 2.0f, SHELL_RULE);
}


float ShellScreenClass::Panel_Head(ShellCanvasClass & canvas, float x, float y, float w, char const * code, char const * title, unsigned bar)
{
	float codewidth = canvas.Measure(code, SHELL_FONT_MONO, 22.0f, 0.16f) + 48.0f;
	canvas.Fill(x, y, codewidth, 68.0f, bar);
	canvas.Text(x + 24.0f, y + 20.0f, code, SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.16f);
	canvas.Text(x + codewidth + 24.0f, y + 20.0f, title, SHELL_FONT_DISPLAY, 24.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.1f);
	canvas.Fill(x, y + 68.0f, w, 2.0f, SHELL_RULE);
	return(y + 70.0f);
}


void ShellScreenClass::Button(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * label, int id, int arg, bool primary, bool enabled)
{
	bool hover = enabled && Is_Hover(id, arg);
	unsigned background = primary ? (hover ? SHELL_GREEN : SHELL_WHITE) : (hover ? SHELL_WHITE : SHELL_BLACK);
	unsigned ink = primary || hover ? SHELL_BLACK : SHELL_WHITE;
	if (!enabled) {
		background = SHELL_PANEL;
		ink = SHELL_RULE2;
	}
	canvas.Fill(x, y, w, h, background);
	canvas.Frame(x, y, w, h, 2.0f, enabled ? (primary || hover ? background : SHELL_RULE2) : SHELL_RULE);
	// The label shrinks to fit a narrow button rather than running past its edges.
	float size = 32.0f;
	float room = w - 32.0f;
	float wide = canvas.Measure(label, SHELL_FONT_DISPLAY, size, 0.12f);
	if (wide > room && wide > 0.0f) {
		size = std::max(16.0f, size * room / wide);
	}
	canvas.Text(x + w / 2.0f, y + h / 2.0f - size * 0.5625f, label, SHELL_FONT_DISPLAY, size, ink, SHELL_ALIGN_CENTER, 0.12f);
	if (enabled) {
		int flags = SHELL_HIT_BUTTON;
		if (Shell_Is_Back_Button_Label(label)) {
			flags |= SHELL_HIT_BACK;
		}
		Hit(x, y, w, h, id, arg, flags);
	}
}


void ShellScreenClass::Slider(ShellCanvasClass & canvas, float x, float y, float w, float fraction, int id, int arg, bool enabled)
{
	fraction = std::clamp(fraction, 0.0f, 1.0f);
	bool hover = enabled && Is_Hover(id, arg);
	canvas.Fill(x, y - 4.0f, w, 8.0f, SHELL_RULE);
	canvas.Fill(x, y - 4.0f, w * fraction, 8.0f, enabled ? SHELL_WHITE : SHELL_RULE2);
	canvas.Fill(x + w * fraction - 10.0f, y - 20.0f, 20.0f, 40.0f, enabled ? (hover ? SHELL_GREEN : SHELL_WHITE) : SHELL_RULE2);
	if (enabled) {
		Hit(x, y - 30.0f, w, 60.0f, id, arg, SHELL_HIT_DRAG);
	}
}


void ShellScreenClass::Toggle(ShellCanvasClass & canvas, float x, float y, bool on, int id, int arg, bool enabled)
{
	bool hover = enabled && Is_Hover(id, arg);
	unsigned frame = !enabled ? SHELL_RULE : (on ? SHELL_WHITE : (hover ? SHELL_SOFT : SHELL_RULE2));
	canvas.Fill(x, y, 96.0f, 48.0f, on && enabled ? SHELL_WHITE : SHELL_BLACK);
	canvas.Frame(x, y, 96.0f, 48.0f, 2.0f, frame);
	// A disabled toggle has a black track, so its knob must not be black when it is on.
	canvas.Fill(on ? x + 52.0f : x + 6.0f, y + 6.0f, 38.0f, 36.0f, !enabled ? (on ? SHELL_RULE2 : SHELL_RULE) : (on ? SHELL_BLACK : SHELL_MUTED));
	canvas.Text(x - 20.0f, y + 10.0f, on ? "ON" : "OFF", SHELL_FONT_MONO, 24.0f, enabled ? SHELL_MUTED : SHELL_RULE2, SHELL_ALIGN_RIGHT, 0.1f);
	if (enabled) {
		Hit(x - 100.0f, y - 8.0f, 204.0f, 64.0f, id, arg, SHELL_HIT_TOGGLE | (on ? SHELL_HIT_STATE_ON : 0));
	}
}


void ShellScreenClass::Cycler(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg, bool enabled, unsigned swatch)
{
	bool hover = enabled && Is_Hover(id, arg);
	canvas.Fill(x, y, w, h, hover ? SHELL_PANEL2 : SHELL_PANEL);
	canvas.Frame(x, y, w, h, 2.0f, hover ? SHELL_SOFT : SHELL_RULE);
	unsigned ink = enabled ? SHELL_WHITE : SHELL_RULE2;
	float textx = x + SHELL_CYCLER_ARROW;
	if (swatch != 0xFFFFFFFF) {
		canvas.Fill(textx, y + (h - 36.0f) / 2.0f, 36.0f, 36.0f, swatch);
		canvas.Frame(textx, y + (h - 36.0f) / 2.0f, 36.0f, 36.0f, 2.0f, SHELL_RULE2);
		textx += 56.0f;
	}
	Marquee(canvas, textx, y + h / 2.0f - 18.0f, x + w - SHELL_CYCLER_ARROW - textx, value, SHELL_FONT_BODY, 28.0f, ink);
	if (enabled) {
		unsigned arrow = hover ? SHELL_WHITE : SHELL_MUTED;
		canvas.Text(x + SHELL_CYCLER_ARROW / 2.0f, y + h / 2.0f - 22.0f, SHELL_LCHEVRON, SHELL_FONT_BODY_BOLD, 34.0f, arrow, SHELL_ALIGN_CENTER);
		canvas.Text(x + w - SHELL_CYCLER_ARROW / 2.0f, y + h / 2.0f - 22.0f, SHELL_RCHEVRON, SHELL_FONT_BODY_BOLD, 34.0f, arrow, SHELL_ALIGN_CENTER);
		Hit(x, y, w, h, id, arg, SHELL_HIT_CYCLE);
	}
}


void ShellScreenClass::Compact_Cycler(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg, bool enabled, unsigned swatch)
{
	float const arrow = 40.0f;
	bool hover = enabled && Is_Hover(id, arg);
	canvas.Fill(x, y, w, h, hover ? SHELL_PANEL2 : SHELL_PANEL);
	canvas.Frame(x, y, w, h, 2.0f, hover ? SHELL_SOFT : SHELL_RULE);
	unsigned ink = enabled ? SHELL_WHITE : SHELL_RULE2;
	float textx = x + arrow;
	if (swatch != 0xFFFFFFFF) {
		float const box = std::min(30.0f, h - 12.0f);
		canvas.Fill(textx, y + (h - box) / 2.0f, box, box, swatch);
		canvas.Frame(textx, y + (h - box) / 2.0f, box, box, 2.0f, SHELL_RULE2);
		textx += box + 12.0f;
	}
	Marquee(canvas, textx, y + h / 2.0f - 15.0f, x + w - arrow - textx, value, SHELL_FONT_BODY, 24.0f, ink);
	if (enabled) {
		unsigned tint = hover ? SHELL_WHITE : SHELL_MUTED;
		canvas.Text(x + arrow / 2.0f, y + h / 2.0f - 18.0f, SHELL_LCHEVRON, SHELL_FONT_BODY_BOLD, 28.0f, tint, SHELL_ALIGN_CENTER);
		canvas.Text(x + w - arrow / 2.0f, y + h / 2.0f - 18.0f, SHELL_RCHEVRON, SHELL_FONT_BODY_BOLD, 28.0f, tint, SHELL_ALIGN_CENTER);
		Hit(x, y, w, h, id, arg, SHELL_HIT_CYCLE);
	}
}


std::vector<ShellDropdown::OptionType> Shell_Color_Dropdown_Options(
	bool include_random,
	int random_value,
	int color_offset,
	unsigned taken_mask,
	int current_value)
{
	return(ShellDropdown::Build_Color_Options(
		include_random,
		random_value,
		color_offset,
		PlayerColors::COUNT,
		taken_mask,
		current_value,
		[](int color_index) {return(Player_Color_Name(color_index));},
		[](int color_index) {return(Shell_Colorref_To_RGB(PlayerColorTable[color_index]));}
	));
}


void ShellScreenClass::Dropdown(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg, bool enabled, unsigned swatch)
{
	bool const open = Dropdown_Open(id, arg);
	bool const hover = enabled && Is_Hover(id, arg);
	bool const compact = (w < 210.0f || h < 54.0f);
	float const pad_l = compact ? 14.0f : 20.0f;
	float const chevron_w = compact ? 36.0f : 48.0f;
	canvas.Fill(x, y, w, h, open || hover ? SHELL_PANEL2 : SHELL_PANEL);
	canvas.Frame(x, y, w, h, 2.0f, open ? SHELL_WHITE : (hover ? SHELL_SOFT : SHELL_RULE));
	unsigned const ink = enabled ? SHELL_WHITE : SHELL_RULE2;
	float textx = x + pad_l;
	if (swatch != 0xFFFFFFFF) {
		float const box = compact ? std::min(28.0f, h - 14.0f) : std::min(34.0f, h - 16.0f);
		canvas.Fill(textx, y + (h - box) / 2.0f, box, box, swatch);
		canvas.Frame(textx, y + (h - box) / 2.0f, box, box, 2.0f, SHELL_RULE2);
		textx += box + (compact ? 10.0f : 16.0f);
	}
	float const fontsize = compact ? 24.0f : 28.0f;
	Marquee(canvas, textx, y + h / 2.0f - fontsize * 0.56f, std::max(24.0f, x + w - chevron_w - textx), value, SHELL_FONT_BODY, fontsize, ink);
	if (enabled) {
		unsigned const tint = open || hover ? SHELL_WHITE : SHELL_MUTED;
		float const cx = x + w - chevron_w * 0.5f;
		float const cy = y + h * 0.5f;
		float const s = compact ? 6.0f : 8.0f;
		if (open) {
			float pts[] = {cx - s, cy + s * 0.45f, cx, cy - s * 0.45f, cx + s, cy + s * 0.45f};
			canvas.Polyline(pts, 3, compact ? 2.5f : 3.0f, tint);
		} else {
			float pts[] = {cx - s, cy - s * 0.45f, cx, cy + s * 0.45f, cx + s, cy - s * 0.45f};
			canvas.Polyline(pts, 3, compact ? 2.5f : 3.0f, tint);
		}
		Hit(x, y, w, h, id, arg, SHELL_HIT_DROPDOWN);
	}
}


void ShellScreenClass::Open_Dropdown(int id, int arg, int selected, std::vector<ShellDropdown::OptionType> options)
{
	if (options.empty()) {
		Close_Dropdown();
		return;
	}
	ShellHitType const * anchor = nullptr;
	for (auto it = Hits.rbegin(); it != Hits.rend(); ++it) {
		if (it->Id == id && it->Arg == arg && (it->Flags & SHELL_HIT_DROPDOWN) != 0) {
			anchor = &(*it);
			break;
		}
	}
	DropdownState.Open = true;
	DropdownState.TriggerId = id;
	DropdownState.TriggerArg = arg;
	DropdownState.SelectedValue = selected;
	DropdownState.Options = std::move(options);
	if (anchor != nullptr) {
		DropdownState.AnchorX = anchor->X;
		DropdownState.AnchorY = anchor->Y;
		DropdownState.AnchorW = anchor->W;
		DropdownState.AnchorH = anchor->H;
	}
	float const view_w = (Box_Width() > 0.0f && Box_Height() > 0.0f) ? Box_Width() : (float)SHELL_DESIGN_WIDTH;
	float const view_h = (Box_Width() > 0.0f && Box_Height() > 0.0f) ? Box_Height() : (float)SHELL_DESIGN_HEIGHT;
	ShellDropdown::LayoutType const lp = ShellDropdown::Compute_Layout(
		DropdownState.AnchorX, DropdownState.AnchorY, DropdownState.AnchorW, DropdownState.AnchorH,
		(int)DropdownState.Options.size(), 0, view_w, view_h);
	int selected_index = -1;
	for (int i = 0; i < (int)DropdownState.Options.size(); ++i) {
		if (DropdownState.Options[i].Value == selected) {
			selected_index = i;
			break;
		}
	}
	DropdownState.Scroll = ShellDropdown::Scroll_To_Ensure_Visible(0, selected_index, (int)DropdownState.Options.size(), lp.VisibleRows);
	Dirty = true;
}


void ShellScreenClass::Close_Dropdown(void)
{
	if (!DropdownState.Open) {
		return;
	}
	DropdownState.Open = false;
	DropdownState.TriggerId = -1;
	DropdownState.TriggerArg = 0;
	DropdownState.Scroll = 0;
	DropdownState.Options.clear();
	if (Dragging && DragId == SHELL_DROPDOWN_SCROLL_HIT) {
		Dragging = false;
	}
	Dirty = true;
}


void ShellScreenClass::Set_Dropdown_Scroll_Fraction(float fraction)
{
	if (!DropdownState.Open || DropdownState.Options.empty()) {
		return;
	}
	float const view_w = (Box_Width() > 0.0f && Box_Height() > 0.0f) ? Box_Width() : (float)SHELL_DESIGN_WIDTH;
	float const view_h = (Box_Width() > 0.0f && Box_Height() > 0.0f) ? Box_Height() : (float)SHELL_DESIGN_HEIGHT;
	ShellDropdown::LayoutType const lp = ShellDropdown::Compute_Layout(
		DropdownState.AnchorX, DropdownState.AnchorY, DropdownState.AnchorW, DropdownState.AnchorH,
		(int)DropdownState.Options.size(), DropdownState.Scroll, view_w, view_h);
	if (lp.MaxScroll > 0) {
		DropdownState.Scroll = std::clamp((int)std::lround(fraction * lp.MaxScroll), 0, lp.MaxScroll);
		Dirty = true;
	}
}


void ShellScreenClass::Step_Dropdown_Scroll(int steps)
{
	if (!DropdownState.Open || DropdownState.Options.empty() || steps == 0) {
		return;
	}
	float const view_w = (Box_Width() > 0.0f && Box_Height() > 0.0f) ? Box_Width() : (float)SHELL_DESIGN_WIDTH;
	float const view_h = (Box_Width() > 0.0f && Box_Height() > 0.0f) ? Box_Height() : (float)SHELL_DESIGN_HEIGHT;
	ShellDropdown::LayoutType const lp = ShellDropdown::Compute_Layout(
		DropdownState.AnchorX, DropdownState.AnchorY, DropdownState.AnchorW, DropdownState.AnchorH,
		(int)DropdownState.Options.size(), DropdownState.Scroll, view_w, view_h);
	if (lp.MaxScroll <= 0) {
		return;
	}
	int const old_scroll = DropdownState.Scroll;
	int const amount = (lp.MaxScroll > 8) ? 2 : 1;
	DropdownState.Scroll = std::clamp(DropdownState.Scroll + (steps > 0 ? -amount : amount), 0, lp.MaxScroll);
	if (DropdownState.Scroll != old_scroll) {
		Shell_Play_Sound(SHELL_SFX_TOGGLE, steps > 0 ? 1050 : 940);
		Dirty = true;
	}
}


void ShellScreenClass::Accept_Dropdown_Item(int index)
{
	if (!DropdownState.Open || index < 0 || index >= (int)DropdownState.Options.size()) {
		return;
	}
	ShellDropdown::OptionType const opt = DropdownState.Options[index];
	if (opt.Disabled) {
		return;
	}
	int const tid = DropdownState.TriggerId;
	int const targ = DropdownState.TriggerArg;
	Close_Dropdown();
	Shell_Play_Sound(SHELL_SFX_SELECT);
	Select_Dropdown(tid, targ, opt.Value);
}


void ShellScreenClass::Draw_Dropdown(ShellCanvasClass & canvas)
{
	if (!DropdownState.Open) {
		return;
	}
	ShellHitType const * anchor = nullptr;
	for (auto it = Hits.rbegin(); it != Hits.rend(); ++it) {
		if (it->Id == DropdownState.TriggerId && it->Arg == DropdownState.TriggerArg && (it->Flags & SHELL_HIT_DROPDOWN) != 0) {
			anchor = &(*it);
			break;
		}
	}
	if (anchor == nullptr || DropdownState.Options.empty()) {
		Close_Dropdown();
		return;
	}
	DropdownState.AnchorX = anchor->X;
	DropdownState.AnchorY = anchor->Y;
	DropdownState.AnchorW = anchor->W;
	DropdownState.AnchorH = anchor->H;

	float const view_w = (Box_Width() > 0.0f && Box_Height() > 0.0f) ? Box_Width() : (float)SHELL_DESIGN_WIDTH;
	float const view_h = (Box_Width() > 0.0f && Box_Height() > 0.0f) ? Box_Height() : (float)SHELL_DESIGN_HEIGHT;
	ShellDropdown::LayoutType const lp = ShellDropdown::Compute_Layout(
		DropdownState.AnchorX, DropdownState.AnchorY, DropdownState.AnchorW, DropdownState.AnchorH,
		(int)DropdownState.Options.size(), DropdownState.Scroll, view_w, view_h);
	DropdownState.Scroll = lp.Scroll;

	canvas.Fill(lp.X - 4.0f, lp.Y - 4.0f, lp.W + 8.0f, lp.H + 8.0f, SHELL_BLACK, 180);
	canvas.Fill(lp.X, lp.Y, lp.W, lp.H, SHELL_BLACK, 250);
	canvas.Frame(lp.X, lp.Y, lp.W, lp.H, 2.0f, SHELL_WHITE);

	Hit(-4000.0f, -4000.0f, 12000.0f, 10000.0f, SHELL_DROPDOWN_DISMISS_HIT, 0, SHELL_HIT_BACK);
	Hit(lp.X, lp.Y, lp.W, lp.H, SHELL_DROPDOWN_PANEL_HIT, 0, SHELL_HIT_PLAIN);

	float const rw = lp.W - lp.Pad * 2.0f - (lp.HasScrollbar ? lp.ScrollbarW + 6.0f : 0.0f);
	float const rx = lp.X + lp.Pad;
	float const sw = std::min(30.0f, lp.RowH - 14.0f);
	float const fontsize = lp.RowH >= 48.0f ? 26.0f : 23.0f;

	for (int row = 0; row < lp.VisibleRows; ++row) {
		int const idx = lp.Scroll + row;
		if (idx < 0 || idx >= (int)DropdownState.Options.size()) {
			break;
		}
		ShellDropdown::OptionType const & opt = DropdownState.Options[idx];
		float const ry = lp.Y + lp.Pad + row * lp.RowH;
		bool const selected = (opt.Value == DropdownState.SelectedValue);
		bool const hovered = !opt.Disabled && Is_Hover(SHELL_DROPDOWN_ITEM_HIT, idx);

		if (selected || hovered) {
			canvas.Fill(rx, ry, rw, lp.RowH - 2.0f, SHELL_PANEL2);
		}
		if (selected) {
			canvas.Fill(rx, ry, 4.0f, lp.RowH - 2.0f, SHELL_GREEN);
		}

		float const sy = ry + (lp.RowH - 2.0f - sw) * 0.5f;
		float const sx = rx + 12.0f;
		if (opt.Swatch != 0xFFFFFFFF) {
			if (opt.Disabled) {
				canvas.Fill(sx, sy, sw, sw, opt.Swatch, 75);
				canvas.Frame(sx, sy, sw, sw, 2.0f, SHELL_RULE);
				canvas.Line(sx + 3.0f, sy + sw - 3.0f, sx + sw - 3.0f, sy + 3.0f, 2.0f, SHELL_RULE2);
			} else {
				canvas.Fill(sx, sy, sw, sw, opt.Swatch);
				canvas.Frame(sx, sy, sw, sw, 2.0f, selected || hovered ? SHELL_WHITE : SHELL_RULE2);
			}
		} else {
			canvas.Fill(sx, sy, sw, sw, SHELL_PANEL);
			canvas.Frame(sx, sy, sw, sw, 2.0f, opt.Disabled ? SHELL_RULE : SHELL_MUTED);
		}

		float const tx = sx + sw + 14.0f;
		float const right_pad = selected ? 34.0f : 10.0f;
		unsigned const ink = opt.Disabled ? SHELL_RULE2 : (selected || hovered ? SHELL_WHITE : SHELL_SOFT);
		Marquee(canvas, tx, ry + (lp.RowH - 2.0f) * 0.5f - fontsize * 0.56f, std::max(40.0f, rx + rw - right_pad - tx), opt.Label.c_str(), SHELL_FONT_BODY, fontsize, ink);

		if (selected) {
			float const cx = rx + rw - 28.0f;
			float const cy = ry + (lp.RowH - 2.0f) * 0.5f;
			float tick[] = {cx, cy, cx + 6.0f, cy + 6.0f, cx + 16.0f, cy - 6.0f};
			canvas.Polyline(tick, 3, 3.0f, SHELL_GREEN);
		}

		if (!opt.Disabled) {
			Hit(rx, ry, rw, lp.RowH, SHELL_DROPDOWN_ITEM_HIT, idx, SHELL_HIT_BUTTON | (selected ? SHELL_HIT_STATE_ON : 0));
		}
	}

	if (lp.HasScrollbar) {
		float const track_y = lp.Y + lp.Pad;
		float const track_h = std::max(1.0f, lp.H - lp.Pad * 2.0f);
		canvas.Fill(lp.ScrollbarX + lp.ScrollbarW * 0.5f - 2.0f, track_y, 4.0f, track_h, SHELL_RULE);
		bool const sb_hover = Is_Hover_Id(SHELL_DROPDOWN_SCROLL_HIT);
		canvas.Fill(lp.ScrollbarX + 6.0f, lp.ThumbY, lp.ScrollbarW - 12.0f, lp.ThumbH, sb_hover ? SHELL_WHITE : SHELL_MUTED);
		Hit(lp.ScrollbarX, track_y, lp.ScrollbarW, track_h, SHELL_DROPDOWN_SCROLL_HIT, 0, SHELL_HIT_DRAG);
	}
}


void ShellScreenClass::Checkbox(ShellCanvasClass & canvas, float x, float y, float w, char const * label, bool on, int id, int arg, bool enabled)
{
	bool hover = enabled && Is_Hover(id, arg);
	canvas.Fill(x, y, 44.0f, 44.0f, on && enabled ? SHELL_WHITE : SHELL_BLACK);
	canvas.Frame(x, y, 44.0f, 44.0f, 2.0f, !enabled ? SHELL_RULE : (on || hover ? SHELL_WHITE : SHELL_RULE2));
	if (on) {
		float tick[] = {x + 9.0f, y + 23.0f, x + 19.0f, y + 33.0f, x + 36.0f, y + 11.0f};
		canvas.Polyline(tick, 3, 5.0f, enabled ? SHELL_BLACK : SHELL_RULE2);
	}
	canvas.Text(x + 68.0f, y + 4.0f, label, SHELL_FONT_BODY, 28.0f, !enabled ? SHELL_RULE2 : (hover ? SHELL_WHITE : SHELL_SOFT));
	if (enabled) {
		Hit(x - 8.0f, y - 10.0f, w, 64.0f, id, arg, SHELL_HIT_CHECK | (on ? SHELL_HIT_STATE_ON : 0));
	}
}


void ShellScreenClass::Icon(ShellCanvasClass & canvas, int icon, float cx, float cy, float r, unsigned rgb)
{
	float stroke = std::max(2.0f, r * 0.18f);
	switch (icon) {
		case SHELL_ICON_ONLINE: {
			canvas.Ellipse_Outline(cx, cy, r - stroke / 2.0f, r - stroke / 2.0f, stroke, rgb);
			float tick[] = {cx - r * 0.45f, cy + r * 0.02f, cx - r * 0.1f, cy + r * 0.38f, cx + r * 0.5f, cy - r * 0.35f};
			canvas.Polyline(tick, 3, stroke, rgb);
			break;
		}
		case SHELL_ICON_BUSY: {
			float start = (float)((GetTickCount() / 4) % 360);
			canvas.Ellipse_Outline(cx, cy, r - stroke / 2.0f, r - stroke / 2.0f, stroke, rgb, 60);
			canvas.Arc(cx, cy, r - stroke / 2.0f, r - stroke / 2.0f, start, 100.0f, stroke, rgb);
			Animating = true;
			break;
		}
		case SHELL_ICON_OFFLINE: {
			canvas.Ellipse_Outline(cx, cy, r - stroke / 2.0f, r - stroke / 2.0f, stroke, rgb);
			float d = r * 0.38f;
			canvas.Line(cx - d, cy - d, cx + d, cy + d, stroke, rgb);
			canvas.Line(cx - d, cy + d, cx + d, cy - d, stroke, rgb);
			break;
		}
		case SHELL_ICON_WARNING: {
			float tri[] = {cx, cy - r, cx + r, cy + r * 0.85f, cx - r, cy + r * 0.85f};
			canvas.Polyline(tri, 3, stroke, rgb, 255, true);
			canvas.Line(cx, cy - r * 0.35f, cx, cy + r * 0.3f, stroke, rgb);
			canvas.Fill(cx - stroke / 2.0f, cy + r * 0.5f, stroke, stroke, rgb);
			break;
		}
		case SHELL_ICON_HOST: {
			float star[20];
			for (int point = 0; point < 10; point++) {
				float angle = -1.5707963f + point * 0.6283185f;
				float radius = (point % 2 == 0) ? r : r * 0.45f;
				star[point * 2] = cx + cosf(angle) * radius;
				star[point * 2 + 1] = cy + sinf(angle) * radius;
			}
			canvas.Polygon_Any(star, 10, rgb);
			break;
		}
		case SHELL_ICON_READY: {
			canvas.Ellipse(cx, cy, r, r, rgb);
			float tick[] = {cx - r * 0.45f, cy + r * 0.02f, cx - r * 0.1f, cy + r * 0.38f, cx + r * 0.5f, cy - r * 0.35f};
			canvas.Polyline(tick, 3, stroke, SHELL_BLACK);
			break;
		}
		case SHELL_ICON_WAITING:
			canvas.Ellipse_Outline(cx, cy, r - stroke / 2.0f, r - stroke / 2.0f, stroke, rgb);
			break;
		case SHELL_ICON_LOCK:
			canvas.Fill(cx - r * 0.7f, cy - r * 0.1f, r * 1.4f, r * 1.05f, rgb);
			canvas.Arc(cx, cy - r * 0.1f, r * 0.45f, r * 0.55f, 180.0f, 180.0f, stroke, rgb);
			break;
		case SHELL_ICON_COMPUTER:
			canvas.Frame(cx - r * 0.8f, cy - r * 0.7f, r * 1.6f, r * 1.4f, stroke, rgb);
			canvas.Fill(cx - r * 0.4f, cy - r * 0.2f, r * 0.25f, r * 0.25f, rgb);
			canvas.Fill(cx + r * 0.15f, cy - r * 0.2f, r * 0.25f, r * 0.25f, rgb);
			canvas.Line(cx - r * 0.35f, cy + r * 0.3f, cx + r * 0.35f, cy + r * 0.3f, stroke, rgb);
			break;
		case SHELL_ICON_SHIELD: {
			float shield[] = {cx - r * 0.8f, cy - r * 0.75f, cx + r * 0.8f, cy - r * 0.75f, cx + r * 0.8f, cy + r * 0.05f, cx, cy + r, cx - r * 0.8f, cy + r * 0.05f};
			canvas.Polygon_Any(shield, 5, rgb);
			break;
		}
		case SHELL_ICON_PERSON:
			canvas.Ellipse(cx, cy - r * 0.38f, r * 0.42f, r * 0.42f, rgb);
			canvas.Pie(cx, cy + r * 0.95f, r * 0.85f, r * 0.8f, 180.0f, 180.0f, rgb);
			break;
		case SHELL_ICON_SETTINGS: {
			canvas.Ellipse_Outline(cx, cy, r * 0.5f, r * 0.5f, stroke * 1.4f, rgb);
			for (int tooth = 0; tooth < 8; tooth++) {
				float angle = tooth * 0.7853982f;
				float c = cosf(angle);
				float s2 = sinf(angle);
				canvas.Line(cx + c * r * 0.62f, cy + s2 * r * 0.62f, cx + c * r * 0.98f, cy + s2 * r * 0.98f, stroke * 1.6f, rgb);
			}
			break;
		}
		case SHELL_ICON_EDIT: {
			float body[] = {cx - r * 0.75f, cy + r * 0.45f, cx + r * 0.45f, cy - r * 0.75f, cx + r * 0.75f, cy - r * 0.45f, cx - r * 0.45f, cy + r * 0.75f};
			canvas.Polygon_Any(body, 4, rgb);
			float tip[] = {cx - r * 0.75f, cy + r * 0.45f, cx - r * 0.45f, cy + r * 0.75f, cx - r * 0.9f, cy + r * 0.9f};
			canvas.Polygon_Any(tip, 3, rgb);
			break;
		}
	}
}


std::string ShellScreenClass::Fit(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float width, float tracking)
{
	std::string source = text != nullptr ? text : "";
	if (canvas.Measure(source.c_str(), font, size, tracking) <= width) {
		return(source);
	}

	// The cut points that keep whole UTF-8 sequences, searched by halves.
	std::vector<size_t> cuts;
	for (size_t at = 0; at < source.size(); at++) {
		if (((unsigned char)source[at] & 0xC0) != 0x80) cuts.push_back(at);
	}
	int low = 0;
	int high = (int)cuts.size() - 1;
	std::string best = SHELL_ELLIPSIS;
	while (low <= high) {
		int middle = (low + high) / 2;
		std::string trial = source.substr(0, cuts[middle]) + SHELL_ELLIPSIS;
		if (canvas.Measure(trial.c_str(), font, size, tracking) <= width) {
			best = trial;
			low = middle + 1;
		} else {
			high = middle - 1;
		}
	}
	return(best);
}


float ShellScreenClass::Marquee(ShellCanvasClass & canvas, float x, float y, float w, char const * text, ShellFontType font, float size, unsigned rgb, float tracking)
{
	if (text == nullptr || *text == '\0') return(0.0f);
	float full = canvas.Measure(text, font, size, tracking);
	if (full <= w) {
		return(canvas.Text(x, y, text, font, size, rgb, SHELL_ALIGN_LEFT, tracking));
	}

	// Hold, glide to the end at a reading pace, hold, then jump back.
	float overflow = full - w;
	DWORD const hold = 1600;
	DWORD glide = (DWORD)(overflow / 140.0f * 1000.0f);
	DWORD period = hold * 2 + glide;
	DWORD phase = GetTickCount() % period;
	float offset = 0.0f;
	if (phase >= hold + glide) {
		offset = overflow;
	} else if (phase > hold) {
		offset = overflow * (phase - hold) / (float)std::max<DWORD>(glide, 1);
	}

	canvas.Set_Clip(x, y - size * 0.4f, w, size * 2.0f);
	canvas.Text(x - offset, y, text, font, size, rgb, SHELL_ALIGN_LEFT, tracking);
	canvas.Clear_Clip();
	Animating = true;
	return(w);
}


bool ShellScreenClass::Repeats(int code) const
{
	if (code == VK_UP || code == VK_DOWN || code == VK_LEFT || code == VK_RIGHT) {
		return(true);
	}
	if (!Text_Active()) {
		return(false);
	}
	return(code == VK_BACK || code == VK_DELETE || code == VK_SPACE || (code >= '0' && code <= '9') || (code >= 'A' && code <= 'Z') || (code >= VK_OEM_1 && code <= VK_OEM_8));
}


