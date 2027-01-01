/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "audiosample.h"

#include "shellscreen.h"

#include "_keyboar.h"
#include "_rules.h"
#include "_surface.h"
#include "_xmouse.h"
#include "accessoptions.h"
#include "bgfxbackend.h"
#include "commander.h"
#include "cliprecorder.h"
#include "conquer.h"
#include "dbgprint.h"
#include "spawner.h"
#include "dsaudio.h"
#include "formtext.h"
#include "gamewindow.h"
#include "globals.h"
#include "keyboard.h"
#include "keyholdrule.h"
#include "msgloop.h"
#include "netshare.h"
#include "opsmapdress.h"
#include "overlayhost.h"
#include "playercolors.h"
#include "goptions.h"
#include "gpusprite.h"
#include "gscreen.h"
#include "options.h"
#include "ownrdraw.h"
#include "rules.h"
#include "screencaplogic.h"
#include "session.h"
#include "shellcloud.h"
#include "shellholo.h"
#include "holotext.h"
#include "shellmenu.h"
#include "spatialaudio.h"
#include "surface.h"
#include "taunt.h"
#include "video.h"
#include "vidscale.h"
#include "viewdiag.h"
#include "voc.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <vector>


/*
**	The screens open now, the newest last; a screen can open another over itself.
**	Suspended is true while a screen is inside its own input callback (e.g. Play_Movie),
**	so modal non-shell loops keep using Keyboard->Message_Handler unless a child shell opens.
*/
struct OpenScreenEntry {
	ShellScreenClass const * Screen = nullptr;
	bool Suspended = false;
};
static std::vector<OpenScreenEntry> _OpenScreens;
static FormInputQueueClass _ShellInput;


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


std::string Shell_Mission_Name(std::string const & name)
{
	std::size_t at = 0;
	auto const skip = [&](auto keep) {while (at < name.size() && keep((unsigned char)name[at])) at++;};
	auto const space = [](unsigned char c) {return(c == ' ');};
	auto const digit = [](unsigned char c) {return(c >= '0' && c <= '9');};
	if (_strnicmp(name.c_str(), "GDI", 3) != 0 && _strnicmp(name.c_str(), "NOD", 3) != 0) return(name);
	at = 3;
	skip(space);
	std::size_t const number = at;
	skip(digit);
	if (at == number) return(name);
	if (at < name.size() && isalpha((unsigned char)name[at])) at++;
	skip(space);
	if (at >= name.size() || name[at] != ':') return(name);
	at++;
	skip(space);
	return(at < name.size() ? name.substr(at) : name);
}


std::string Shell_Short_Date(SYSTEMTIME const & time)
{
	char date[64] = {};
	if (!GetDateFormatA(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &time, nullptr, date, sizeof(date))) return(std::string());
	return(Shell_From_Ansi(date));
}


std::string Shell_Short_Date(std::string const & stamp)
{
	SYSTEMTIME time = {};
	if (sscanf_s(stamp.c_str(), "%hu-%hu-%hu", &time.wYear, &time.wMonth, &time.wDay) != 3) return(stamp);
	std::string const date = Shell_Short_Date(time);
	return(date.empty() ? stamp.substr(0, 10) : date);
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
	HoloModal(false),
	HoloOwn(false),
	HoloSavedPass(nullptr),
	HoloSavedContext(nullptr),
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
		{"ui_toggle.wav", {}, false},
		{"ui_tab.wav", {}, false},
		{"ui_queue_add.wav", {}, false},
		{"ui_queue_cancel.wav", {}, false},
		{"ui_zoom_tick.wav", {}, false},
		{"ui_radar_scan.wav", {}, false},
		{"ui_beacon.wav", {}, false},
		{"ui_alert.wav", {}, false},
		{"ui_chat_team.wav", {}, false},
		{"ui_chat_priv.wav", {}, false},
		{"ui_chat_sys.wav", {}, false},
		{"ui_holo_sweep.wav", {}, false}
	};
	int _HoloHumHandle = SpatialAudio::INVALID_EMITTER;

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
		if ((hit.Flags & ~HOLO_HIT_ZOOM) == SHELL_HIT_PLAIN && hit.W >= 600.0f && hit.H >= 300.0f) {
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


void Shell_Update_Holo_Hum(bool active)
{
	bool const want = active && !GameActive && Options.HoloShell && Options.IsDiegeticUiAudio
		&& Spatial.Available() && !Debug_Quiet && Options.SoundVolume > 0.0f;
	if (want) {
		if (!Spatial.Is_Active(_HoloHumHandle)) {
			_HoloHumHandle = Spatial.Play_Ui_Wav("ui_holo_hum_loop.wav", 0.24f, 1.0f, true);
		}
	} else if (_HoloHumHandle != SpatialAudio::INVALID_EMITTER) {
		if (Spatial.Available()) Spatial.Stop(_HoloHumHandle);
		_HoloHumHandle = SpatialAudio::INVALID_EMITTER;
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
	if (sfx >= SHELL_SFX_TAB && !Options.IsDiegeticUiAudio) {
		return;
	}
	int const freq = std::clamp(freq_permille, 500, 2000);
	float gain = 0.70f;
	if (sfx == SHELL_SFX_ROLLOVER) gain = 0.55f;
	else if (sfx == SHELL_SFX_ZOOM_TICK) gain = 0.42f;
	else if (sfx == SHELL_SFX_HOLO_SWEEP) gain = 0.48f;
	ShellSfxSlotType & slot = _ShellSfxSlots[sfx];
	if (Options.IsDiegeticUiAudio && Spatial.Available()) {
		if (Spatial.Play_Ui_Wav(slot.Filename, gain, freq / 1000.0f) != SpatialAudio::INVALID_EMITTER) {
			return;
		}
	}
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


bool ShellScreenClass::Snapshot(char const * path, int width, int height, char const * tip)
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
	if (tip != nullptr) {
		for (ShellTipType const & at : Tips) {
			if (at.Text == tip) {
				MouseX = at.X + at.W / 2.0f;
				MouseY = at.Y + at.H / 2.0f;
				TipHover.Text = at.Text;
				Draw_Tip(canvas);
				break;
			}
		}
	}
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
	// A holotable screen draws into the holotable's page canvas; its own is not used.
	bool const own = Holo_Screen();
	Canvas.Resize(own ? 1 : ScreenWidth, own ? 1 : ScreenHeight, HoloModal || IngameModal);
	Canvas.Set_Transform(Scale, OffX, OffY);
	Frame16.assign((own || HoloModal) ? 0 : (size_t)ScreenWidth * ScreenHeight, 0);
	Clean16.clear();
	if (IngameModal && !BackPixels.empty()) {
		Back16.resize((size_t)ScreenWidth * ScreenHeight);
		ShellCanvasClass tmp;
		if (tmp.Resize(ScreenWidth, ScreenHeight, false)) {
			tmp.Draw_Pixels(BackPixels.data(), BackWidth, BackHeight, 0.0f, 0.0f, (float)ScreenWidth, (float)ScreenHeight, 255, false, false);
			tmp.Copy_To_16(Back16.data(), ScreenWidth, ScreenWidth, ScreenHeight, 0, 0);
		} else {
			Back16.assign((size_t)ScreenWidth * ScreenHeight, 0);
		}
	} else {
		Back16.clear();
	}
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


static unsigned Modal_Ground(ShellSkin::SkinType const & skin)
{
	unsigned rule = SHELL_RULE;
	int alpha = SHELL_QUIET_REST;
	skin.Map(ShellSkin::FILL, rule, alpha);
	return ShellSkin::Blend(skin.PopupFill, rule, alpha);
}


/// <summary>
/// A dialog over the holotable: the canvas, transparent but for the darkened surround and the
/// dialog, goes to the holotable's modal layer, and the holotable's own pass presents it, so the
/// table keeps moving under it.
/// </summary>
void ShellScreenClass::Redraw_Holo(bool present)
{
	Prepare_Navigation();
	DWORD now = GetTickCount();
	if (!GpuShell_Has_Layer(HOLO_MODAL)) {
		Dirty = true;	// first frame, or the device was reset
	}
	// A line of the window that scrolls moves on the window itself (20 a second).
	if (PageMarquees.Page_Due(HoloShellClass::Get().Now()) || PageLogos.Page_Due(HoloShellClass::Get().Now())) {
		Dirty = true;
	}
	bool const drew = Dirty;
	if (Dirty) {
		Hits.clear();
		Tips.clear();
		Animating = false;
		Canvas.Reset_Transform();
		Canvas.Clear_Clip();
		Canvas.Clear_Transparent();
		Canvas.Fill(0.0f, 0.0f, (float)ScreenWidth, (float)ScreenHeight, 0x000000, std::clamp(BackdropDarkness, 0, 255));
		Canvas.Set_Transform(Scale, OffX, OffY);
		// A window over the holotable (a prompt, the profile list, the key editor) wears the scheme of the screen under
		// it through the same skin as a page (queue/w2/holopages-2520.md, part 2), and stands on the lists' popup fill
		// so the screen under it does not show through its panel. Its lines are never cut; one that scrolls moves on
		// the window (no sprites: they would sit under the modal layer).
		PageSkin = Holo_Skin_For(Holo_Page_Theme());
		Canvas.Set_Skin(&PageSkin);
		PageMarquees.Begin(HoloShellClass::Get().Now());
		PageMarquees.Open = false;
		PageLogos.Begin(HoloShellClass::Get().Now());
		if (Box_Width() > 0.0f && Box_Height() > 0.0f) {
			Shell_Modal_Backing(Canvas, 0.0f, 0.0f, Box_Width(), Box_Height());
			Canvas.Set_Clip(0.0f, 0.0f, Box_Width(), Box_Height());
		}
		Audio_Service_Streams();
		Reset_Panels();
		Render(Canvas);
		Audio_Service_Streams();
		Canvas.Clear_Clip();
		Draw_Dropdown(Canvas);
		if (TipHover.Shown) {
			Draw_Tip(Canvas);
		}
		PageMarquees.End();
		PageLogos.End();
		Canvas.Set_Skin(nullptr);
		Canvas.Sync();
		GpuShell_Upload(HOLO_MODAL, Canvas.Get_Pixels(), Canvas.Get_Width(), Canvas.Get_Height());
		Dirty = false;
	}
	HoloShellClass::Get().Set_Modal_Panels(Moving.Parts, Modal_Ground(PageSkin));
	HoloShellClass::Get().Set_Modal(true);
	PageLogos.Pass_Modal(Scale, OffX, OffY);
	if (present && (drew || now - LastPresent >= 15)) {
		HoloShellClass & holo = HoloShellClass::Get();
		holo.Set_Modal(true);
		holo.Run_Under();
		LastPresent = now;
	}
	if (drew) {
		Shell_Transition_Shown("the next screen");
	}
}


void ShellScreenClass::Redraw_Holo_Screen(bool force, DWORD now)
{
	Prepare_Navigation();
	HoloShellClass & holo = HoloShellClass::Get();
	if (!force && !Dirty && now != 0 && now - LastPresent < 15) {
		return;
	}
	double const dt = holo.Tick();
	holo.Begin_Frame(Scale, OffX, OffY);
	if (holo.Layers_Lost()) {
		Dirty = true;
	}
	// A flat page's lines that scroll past its sprites move on the page itself.
	if ((HoloPage && PageMarquees.Page_Due(holo.Now())) || PageLogos.Page_Due(holo.Now())) {
		Dirty = true;
	}
	bool const drew = Dirty;
	if (Dirty) {
		Hits.clear();
		Tips.clear();
		Animating = false;
		Dirty = false;
		Reset_Panels();
		ShellCanvasClass & page = holo.Begin_Page(ScreenWidth, ScreenHeight, Scale, OffX, OffY);
		// A flat page draws itself in the scheme's colours through the skin; its scrolling lines go to sprites,
		// except while a list or a tip is drawn over the page (they would sit over it).
		if (HoloPage) {
			PageSkin = Holo_Skin_For(Holo_Page_Theme());
			page.Set_Skin(&PageSkin);
			PageMarquees.Begin(holo.Now());
			PageMarquees.Open = !TipHover.Shown && !DropdownState.Open;
		}
		PageLogos.Begin(holo.Now());
		Audio_Service_Streams();
		Render(page);
		Audio_Service_Streams();
		page.Clear_Clip();
		Draw_Dropdown(page);
		if (TipHover.Shown) {
			Draw_Tip(page);
		}
		if (HoloPage) {
			PageMarquees.End();
			page.Set_Skin(nullptr);
		}
		PageLogos.End();
		holo.Commit_Page(Holo_Page_Fade());
	}
	holo.Navigation_Layout().Shade = PageShade;
	Holo_Frame(dt);
	PageLogos.Pass();
	auto & layout = holo.Navigation_Layout();
	layout.Parts = Moving.Parts;
	if (layout.Popup.W <= 0) layout.Popup = DrawnPopup;
	if (layout.Popup.W > 0 && !PopupVisible) PopupOrigin = LastPress;
	PopupVisible = layout.Popup.W > 0;
	if (PopupVisible && layout.PopupOrigin.W <= 0) layout.PopupOrigin = PopupOrigin;
	LastPress = {};
	Shell_Update_Holo_Hum(true);
	holo.Present();
	if (now != 0) {
		LastPresent = now;
	}
	if (drew) {
		Shell_Transition_Shown("the next screen");
	}
}


void ShellScreenClass::Use_Holotable(void)
{
	HoloPage = Shell_Holo_Available();
}


void ShellScreenClass::Use_MenuStudio_Skin(void)
{
	if (Shell_Menu_Wanted() && Options.HoloShell) {
		MenuStudioSkin = true;
	}
}


void ShellScreenClass::Leave_Holotable(void)
{
	Shell_Update_Holo_Hum(false);
	if (!HoloPage) return;
	Shell_Holo_Hand_Over();
	Shell_Holo_Release();
}


ShellThemeMode ShellScreenClass::Holo_Page_Theme(void) const
{
	if (Backdrop && GameActive && ScenarioActive && !HoloModal && !HoloOwn) return(Shell_Match_Theme());
	return(HoloShellClass::Get().Scheme_Theme());
}


bool ShellScreenClass::Holo_Page_Nod(void) const
{
	return(Holo_Page_Theme() == SHELL_THEME_NOD);
}


/// <summary>
/// The rest of a flat page's holotable pass: the scheme, the lattice backdrop, the page and its scrolling lines.
/// </summary>
void ShellScreenClass::Holo_Frame(double dt)
{
	if (!HoloPage) return;
	HoloShellClass & holo = HoloShellClass::Get();
	holo.Set_Scheme_Theme(Holo_Page_Theme());
	holo.Set_Pointer(MouseX, MouseY);
	holo.Fill_Backdrop(dt);
	holo.Add_Page();
	PageMarquees.Pass();
	Draw_Header_Emblem_Sprite();
}


void ShellScreenClass::Draw_Header_Emblem_Sprite(void)
{
	if (!HoloPage || !HeaderSpinEmblem) return;
	HoloShellClass::Get().Add_Spinning_Emblem(15, HeaderSpinNod, HeaderSpinX, HeaderSpinY, HeaderSpinSize, false, 1.0f);
}


double ShellScreenClass::Holo_Shot_Passes(int passes, bool page)
{
	LARGE_INTEGER frequency, t0, t1;
	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&t0);
	for (int pass = 0; pass < passes; pass++) {
		if (page) Dirty = true;
		Windows_Message_Handler();
		if (HoloModal || IngameModal) {
			// A dialog such as Save draws over the page. Sample the same layer as Step().
			LastPresent = 0;
			Redraw();
		} else {
			// Also used by Show_Once before the page enters its dialog loop.
			Redraw_Holo_Screen(true);
		}
	}
	QueryPerformanceCounter(&t1);
	return((double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)frequency.QuadPart / std::max(1, passes));
}


void ShellScreenClass::Holo_Shot_Still(char const * folder, char const * name)
{
	std::string const path = std::string(folder) + "\\" + name + ".png";
	bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
	Holo_Shot_Passes(3);
	bool const written = Backend_Wait_Screenshots(5000);
	DebugString("HoloShot: %s %s\n", name, asked && written ? "saved" : "FAILED");
}


void ShellScreenClass::Holo_Shot_Logo(char const * folder, char const * name, int id, int arg)
{
	int const key = id * 4096 + arg;
	Shot_Hover(id, arg);
	double const turning = Holo_Shot_Passes(20);
	bool const turned = PageLogos.Turning(key);
	Holo_Shot_Still(folder, (std::string(name) + "_turn").c_str());
	Shot_Hover(-1, -1);
	Holo_Shot_Passes(30);
	bool const finishing = PageLogos.Turning(key);
	double const resting = Holo_Shot_Passes(240);
	DebugString("HoloInput: logos: %s turns, finishes and rests: %s (%.2f ms a pass turning, %.2f ms)\n", name,
		turned && finishing && !PageLogos.Turning(key) ? "ok" : "FAILED", turning, resting);
	Holo_Shot_Still(folder, (std::string(name) + "_rest").c_str());
}


void ShellScreenClass::Holo_Shot_Page(char const * folder, char const * page, char const * scheme, void (*second)(ShellScreenClass &, void *), void * context,
	char const * state)
{
	char name[96];
	bool const stills = HiddenSurface->Get_Height() <= 1080 || Holo_Shot_Studio() || Holo_Shot_Archive() || Holo_Shot_Options_Preview();
	HoloShellClass & holo = HoloShellClass::Get();
	holo.Freeze(Holo_Shot_Clock());
	Begin();
	Holo_Shot_Passes(72);
	snprintf(name, sizeof(name), "p2_%s_%s_open", page, scheme);
	if (stills) Holo_Shot_Still(folder, name);
	double const steady = Holo_Shot_Passes(60);
	double const drawn = Holo_Shot_Passes(30, true);
	DebugString("HoloShot: p2_%s_%s %dx%d pass %.2f ms steady, %.2f ms with the page drawn again (holotable %s)\n", page, scheme,
		HiddenSurface->Get_Width(), HiddenSurface->Get_Height(), steady, drawn, HoloPage ? "page" : "NOT USED");
	if (stills && second != nullptr) {
		second(*this, context);
		Holo_Shot_Passes(20, true);
		snprintf(name, sizeof(name), "p2_%s_%s_%s", page, scheme, state != nullptr ? state : "second");
		Holo_Shot_Still(folder, name);
	}
	Holo_Shot_Passes(3, true);
	End();
}


bool ShellScreenClass::Shot_Point(int id, int arg)
{
	ShellHitType const * found = nullptr;
	for (auto it = Hits.rbegin(); it != Hits.rend() && found == nullptr; ++it) {
		if (it->Id == id && it->Arg == arg) found = &(*it);
	}
	if (found == nullptr) {
		DebugString("HoloInput: no hit %d/%d to click\n", id, arg);
		return(false);
	}
	ShotPointer = true;
	ShotX = found->X + found->W / 2.0f;
	ShotY = found->Y + found->H / 2.0f;
	return(true);
}


int ShellScreenClass::Shot_Click(int id, int arg, int button)
{
	if (!Shot_Point(id, arg)) {
		return(-2);
	}
	// The pointer arrives first (hover), then the button goes down and up.
	int result = Step();
	if (result == -1) {
		_ShellInput.Push_Key((unsigned short)button);
		_ShellInput.Push_Key((unsigned short)(button | WWKEY_RLS_BIT));
		result = Step();
	}
	for (int pass = 0; pass < 3 && result == -1; pass++) result = Step();
	return(result);
}


bool ShellScreenClass::Shot_Surface(char const * path)
{
	if (HiddenSurface == nullptr) return(false);
	int const width = HiddenSurface->Get_Width();
	int const height = HiddenSurface->Get_Height();
	std::vector<uint32_t> pixels((size_t)width * height, 0xFF000000u);
	Read_Surface(HiddenSurface, pixels.data(), width, height, 0, 0, Shell_Surface_Is_565());
	FILE * file = fopen(path, "wb");
	if (file == nullptr) return(false);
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
	fwrite(pixels.data(), 4, pixels.size(), file);
	fclose(file);
	DebugString("[SHELLSHOT] %s %dx%d (the 16-bit surface)\n", path, width, height);
	return(true);
}


int ShellScreenClass::Shot_Key(int vk)
{
	// Step takes no input while the window is not in focus (a run on the private desktop may not be).
	bool const focus = GameInFocus;
	GameInFocus = true;
	_ShellInput.Push_Key((unsigned short)vk);
	_ShellInput.Push_Key((unsigned short)(vk | WWKEY_RLS_BIT));
	int result = Step();
	for (int pass = 0; pass < 3 && result == -1; pass++) result = Step();
	GameInFocus = focus;
	return(result);
}


int ShellScreenClass::Shot_Text(char const * utf8)
{
	if (utf8 == nullptr || utf8[0] == '\0') {
		return(-1);
	}
	bool const focus = GameInFocus;
	GameInFocus = true;
	int result = -1;
	int const wide_len = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
	if (wide_len > 1) {
		std::wstring wide((size_t)wide_len, L'\0');
		MultiByteToWideChar(CP_UTF8, 0, utf8, -1, &wide[0], wide_len);
		int const count = wide_len - 1;
		for (int i = 0; i < count && result == -1; ) {
			int const end = std::min(count, i + 128);
			for (; i < end; ++i) {
				_ShellInput.Push_Char(static_cast<char16_t>(wide[(size_t)i]));
			}
			result = Step();
		}
	}
	for (int pass = 0; pass < 3 && result == -1; pass++) result = Step();
	GameInFocus = focus;
	return(result);
}


ShellHitType const * ShellScreenClass::Shot_Find_Flags(int flags) const
{
	for (ShellHitType const & hit : Hits) {
		if ((hit.Flags & flags) != 0) return(&hit);
	}
	return(nullptr);
}


void ShellScreenClass::Darken_Page(ShellCanvasClass & canvas, int alpha)
{
	if (canvas.Get_Skin() != nullptr) {
		PageMarquees.Flush(canvas);
	}
	PageLogos.Flush(canvas);
	PageShade = std::clamp(alpha, 0, 255) / 255.0f;
	AwaitPopup = true;
	canvas.Darken(alpha, IngameModal);
}


ShellFocusInkType Shell_Focus(ShellCanvasClass & canvas, float x, float y, float w, float h, ShellFocusPaletteType const & pal, bool action)
{
	ShellFocusInkType mark = {pal.Ink, pal.InkSoft, pal.White};
	mark.Accent = pal.Ink;
	ShellSkin::SkinType const * skin = canvas.Get_Skin();
	if (!pal.Holo && skin == nullptr) {
		// The flat shell: a solid block of the screen's white, dark ink on it.
		canvas.Fill(x, y, w, h, pal.White);
		return(mark);
	}
	// MenuStudio gradient focus wash + fading hairlines + luminous signal bar.
	unsigned const signal = pal.Holo ? pal.Signal : skin->Signal;
	unsigned const wash_rgb = pal.Holo ? pal.WashInk : skin->WashInk;
	int const wash_alpha = pal.Holo ? pal.WashAlpha : skin->WashAlpha;
	unsigned const ground = pal.Holo ? pal.Ground : SHELL_BLACK;
	int const ground_alpha = pal.Holo ? pal.GroundAlpha : 255;
	canvas.Fill(x, y, w, h, ground, ground_alpha);
	if (action) {
		canvas.Fill_Linear_Gradient(x, y, w, h, wash_rgb, 0, wash_rgb, wash_alpha, true, 1.35f);
		canvas.Fill(x, y, w, 2.0f, signal, 130);
		mark.BarH = std::min(ShellSkin::FOCUS_BAR, h);
		mark.BarX = x;
		mark.BarY = y + h - mark.BarH;
		mark.BarW = w;
	} else {
		canvas.Fill_Linear_Gradient(x, y, w, h, wash_rgb, wash_alpha, wash_rgb, 0, false, 1.45f);
		canvas.Fill_Linear_Gradient(x, y, w, 2.0f, signal, 190, signal, 0, false, 1.0f);
		canvas.Fill_Linear_Gradient(x, y + h - 2.0f, w, 2.0f, signal, 190, signal, 0, false, 1.0f);
		mark.BarW = std::min(ShellSkin::FOCUS_BAR, w);
		mark.BarX = x;
		mark.BarY = y;
		mark.BarH = h;
	}
	canvas.Fill(mark.BarX, mark.BarY, mark.BarW, mark.BarH, signal);
	mark.Ink = pal.Holo ? pal.White : SHELL_WHITE;
	mark.InkSoft = pal.Holo ? pal.Soft : SHELL_SOFT;
	mark.Border = signal;
	mark.Accent = signal;
	return(mark);
}


void Shell_Focus_Frame(ShellCanvasClass & canvas, float x, float y, float w, float h, float thickness, ShellFocusInkType const & mark)
{
	canvas.Frame(x, y, w, h, thickness, mark.Border);
	if (mark.BarW > 0.0f && mark.BarH > 0.0f) {
		canvas.Fill(mark.BarX, mark.BarY, mark.BarW, mark.BarH, mark.Accent);
	}
}


void Shell_Modal_Backing(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	if (ShellSkin::SkinType const * skin = canvas.Get_Skin()) {
		canvas.Fill(x, y, w, h, Modal_Ground(*skin));
	}
}


void Shell_Match_Frame(ShellCanvasClass & canvas)
{
	float const x = SHELL_MARGIN - 24.0f;
	float const y = 16.0f;
	float const w = SHELL_CONTENT_W + 48.0f;
	float const h = SHELL_DESIGN_HEIGHT - 2.0f * y;
	Shell_Modal_Backing(canvas, x, y, w, h);
	unsigned const trim = Shell_Highlight(canvas);
	canvas.Fill(x, y, w, 3.0f, trim);
	canvas.Fill(x, y + h - 3.0f, w, 3.0f, trim);
}


void Shell_Open_Ground(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	// The flat panel colour is all but the backdrop's; without an outline the flat page takes the next one up.
	canvas.Fill(x, y, w, h, canvas.Get_Skin() != nullptr ? SHELL_PANEL : SHELL_GRID);
}


void Shell_Quiet_Ground(ShellCanvasClass & canvas, float x, float y, float w, float h, bool hover)
{
	canvas.Fill(x, y, w, h, SHELL_RULE, hover ? SHELL_QUIET_HOVER : SHELL_QUIET_REST);
}


unsigned Shell_Highlight(ShellCanvasClass const & canvas)
{
	auto const * skin = canvas.Get_Skin();
	return(skin ? skin->Signal : SHELL_GREEN);
}


void Shell_Entry_Ground(ShellCanvasClass & canvas, float x, float y, float w, float h, bool editing, bool hover)
{
	Shell_Quiet_Ground(canvas, x, y, w, h, editing || hover);
	if (editing) {
		canvas.Fill(x, y, ShellSkin::FOCUS_BAR, h, Shell_Highlight(canvas));
	}
}


void Shell_Popup_Ground(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	canvas.Fill(x, y, w, h, canvas.Get_Skin() != nullptr ? canvas.Get_Skin()->PopupFill : SHELL_BLACK);
	Shell_Quiet_Ground(canvas, x, y, w, h, true);
}


unsigned Shell_Popup_Ink(ShellCanvasClass & canvas, unsigned color)
{
	ShellSkin::SkinType const * const skin = canvas.Get_Skin();
	unsigned rule = SHELL_RULE;
	int alpha = SHELL_QUIET_HOVER;
	if (skin != nullptr) skin->Map(ShellSkin::FILL, rule, alpha);
	return(ShellSkin::Lighten(color, ShellSkin::Blend(skin != nullptr ? skin->PopupFill : SHELL_BLACK, rule, alpha)));
}


void Shell_Key_Bar(ShellCanvasClass & canvas, float x, float y, float h)
{
	canvas.Fill(x, y, ShellSkin::FOCUS_BAR, h, Shell_Highlight(canvas));
}


void Shell_Row_Rule(ShellCanvasClass & canvas, float x, float y, float w)
{
	canvas.Fill(x, y, w, 2.0f, SHELL_RULE, 150);
}


ShellFocusInkType Shell_Open_Tab(ShellCanvasClass & canvas, float x, float y, float w, float h, bool on, bool hover)
{
	if (on) {
		return(Shell_Focus(canvas, x, y, w, h));
	}
	Shell_Quiet_Ground(canvas, x, y, w, h, hover);
	return(ShellFocusInkType {SHELL_WHITE, SHELL_MUTED, SHELL_RULE});
}


ShellFocusInkType Shell_Open_Cell(ShellCanvasClass & canvas, float x, float y, float w, float h, float gap, bool first, bool last, bool focus, bool hover)
{
	float const top = first ? y : y - gap / 2.0f;
	float const bottom = last ? y + h : y + h + gap / 2.0f;
	ShellFocusInkType mark = {SHELL_WHITE, SHELL_MUTED, SHELL_RULE};
	if (focus) {
		mark = Shell_Focus(canvas, x, top, w, bottom - top);
	} else {
		Shell_Open_Ground(canvas, x, top, w, bottom - top);
		if (hover) Shell_Quiet_Ground(canvas, x, top, w, bottom - top);
	}
	if (!last) {
		Shell_Row_Rule(canvas, x, bottom - 2.0f, w);
	}
	return(mark);
}


// A tab, a section or a page of a list changes in one frame: the page is drawn again and nothing moves.
void ShellScreenClass::Transition_Tab(int from, int to)
{
	if (from != to) Dirty = true;
}


void ShellScreenClass::Transition_Section(int from, int to)
{
	Transition_Tab(from, to);
}


HoloAnim::Panel ShellScreenClass::Dialog_Bounds(void) const
{
	if (Box_Width() <= 0.0f || Box_Height() <= 0.0f || ScreenWidth <= 0 || ScreenHeight <= 0) return {};
	return {OffX / ScreenWidth, OffY / ScreenHeight, Box_Width() * Scale / ScreenWidth, Box_Height() * Scale / ScreenHeight};
}


void ShellScreenClass::Prepare_Navigation(void)
{
	int const next = Navigation_Page();
	Transition_Tab(NavigationPage, next);
	NavigationPage = next;
}


void ShellScreenClass::Redraw(void)
{
	DWORD now = GetTickCount();
	if (HoloOwn) {
		Redraw_Holo_Screen(false, now);
		return;
	}
	if (HoloModal) {
		Redraw_Holo();
		return;
	}
	if (IngameModal) {
		Prepare_Navigation();
		bool const drew_ig = Dirty;
		if (Dirty) {
			Hits.clear();
			Tips.clear();
			Animating = false;
			Canvas.Reset_Transform();
			Canvas.Clear_Clip();
			Canvas.Clear_Transparent();
			Moving.Window = Dialog_Bounds();
			int x, y, w, h;
			if (MenuStudioSkin && Modal_Backdrop_Rect(x, y, w, h)) {
				Moving.Window = {(float)x / ScreenWidth, (float)y / ScreenHeight, (float)w / ScreenWidth, (float)h / ScreenHeight};
			} else if (Box_Width() <= 0.0f || Box_Height() <= 0.0f) {
				Canvas.Fill(0.0f, 0.0f, (float)ScreenWidth, (float)ScreenHeight, 0x050708u, 216);
			}
			Canvas.Set_Transform(Scale, OffX, OffY);
			if (MenuStudioSkin) {
				PageSkin = Holo_Skin_For(Holo_Page_Theme());
				Canvas.Set_Skin(&PageSkin);
			}
			if (Box_Width() > 0.0f && Box_Height() > 0.0f) {
				Shell_Modal_Backing(Canvas, 0.0f, 0.0f, Box_Width(), Box_Height());
				Canvas.Set_Clip(0.0f, 0.0f, Box_Width(), Box_Height());
			}
			Audio_Service_Streams();
			Reset_Panels();
			Render(Canvas);
			Audio_Service_Streams();
			Canvas.Clear_Clip();
			Draw_Dropdown(Canvas);
			if (TipHover.Shown) {
				Draw_Tip(Canvas);
			}
			if (MenuStudioSkin) {
				Canvas.Set_Skin(nullptr);
			}
			Canvas.Sync();
			if (DrawnPopup.W > 0 && !PopupVisible) PopupOrigin = LastPress;
			PopupVisible = DrawnPopup.W > 0;
			Moving.Popup = Screen_Panel(DrawnPopup);
			Moving.Fill = MenuStudioSkin ? Modal_Ground(PageSkin) : 0x050708u;
			if (PopupVisible) Moving.PopupOrigin = Screen_Panel(PopupOrigin);
			GpuShell_Set_Ingame_Modal(Canvas.Get_Pixels(), Canvas.Get_Width(), Canvas.Get_Height(), Moving, ModalMotion,
				AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
			ModalMotion = HoloAnim::Navigation::None;
			LastPress = {};
			if (!Back16.empty() && Back16.size() == Frame16.size()) {
				Frame16 = Back16;
			}
			Dirty = false;
		}
		if (drew_ig) {
			Shell_Copy_16(*HiddenSurface, Frame16.data(), ScreenWidth, ScreenHeight);
			Update_Visible_Surface(HiddenSurface);
			LastPresent = now;
		} else if (now - LastPresent >= 33) {
			Video_Present();
			LastPresent = now;
		}
		if (drew_ig) {
			Shell_Transition_Shown("the next screen");
		}
		return;
	}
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
			Canvas.Draw_Pixels(BackPixels.data(), BackWidth, BackHeight, 0.0f, 0.0f, (float)ScreenWidth, (float)ScreenHeight, 1.0f, false);
			Canvas.Set_Transform(Scale, OffX, OffY);
		} else {
			Canvas.Clear(ShellGrid::MASK_SENTINEL);
		}
		QueryPerformanceCounter(&t1);

		if (MenuStudioSkin) {
			PageSkin = Holo_Skin_For(Holo_Page_Theme());
			Canvas.Set_Skin(&PageSkin);
			if (Box_Width() > 0.0f && Box_Height() > 0.0f) {
				Shell_Modal_Backing(Canvas, 0.0f, 0.0f, Box_Width(), Box_Height());
			}
		}
		if (Box_Width() > 0.0f && Box_Height() > 0.0f) {
			Canvas.Set_Clip(0.0f, 0.0f, Box_Width(), Box_Height());
		}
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
		if (MenuStudioSkin) {
			Canvas.Set_Skin(nullptr);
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
	if (drew || (animate_grid && now - LastPresent >= 16) || now - LastPresent >= 250 || Backend_Has_Pending_Screenshots() || ScreenCapture_Is_Area_Selecting() || ClipCapture_Is_Capture_Active()) {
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


void ShellScreenClass::Sync_Layout(void)
{
	if (SyncCanvas.Get_Width() <= 0 && !SyncCanvas.Resize(8, 8)) {
		return;
	}
	bool const saved_anim = Animating;
	ModalLayoutType const saved_moving = Moving;
	HoloRectType const saved_popup = DrawnPopup;
	bool const saved_await = AwaitPopup;
	float const saved_shade = PageShade;
	bool const saved_emblem = HeaderSpinEmblem;

	Hits.clear();
	Tips.clear();
	SyncCanvas.Set_Transform(Scale > 0.0f ? Scale : 1.0f, OffX, OffY);
	SyncCanvas.Clear_Clip();
	SyncCanvas.Set_Skin(nullptr);
	Render(SyncCanvas);
	SyncCanvas.Clear_Clip();
	Draw_Dropdown(SyncCanvas);

	Animating = saved_anim;
	Moving = saved_moving;
	DrawnPopup = saved_popup;
	AwaitPopup = saved_await;
	PageShade = saved_shade;
	HeaderSpinEmblem = saved_emblem;
	Dirty = true;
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


void ShellScreenClass::Place_Tip(ShellTipType const & tip, float w, float h, float bw, float bh, float & x, float & y) const
{
	(void)tip;
	ShellTip::Place(MouseX, MouseY, w, h, bw, bh, x, y);
}


float const TIP_SIZE = 26.0f;
float const TIP_PITCH = 38.0f;
float const TIP_PAD = 20.0f;

std::vector<std::string> ShellScreenClass::Tip_Lines(ShellCanvasClass & canvas, char const * text, float & w, float & h)
{
	std::vector<std::string> const lines = Shell_Wrap(canvas, text, SHELL_FONT_BODY, TIP_SIZE, 1000.0f);
	float width = 0.0f;
	for (std::string const & line : lines) {
		width = std::max(width, canvas.Measure(line.c_str(), SHELL_FONT_BODY, TIP_SIZE));
	}
	w = width + TIP_PAD * 2.0f;
	h = lines.size() * TIP_PITCH + TIP_PAD * 2.0f - (TIP_PITCH - TIP_SIZE);
	return(lines);
}


/// <summary>
/// Draws the tip the mouse rests on, wrapped to a few lines in a box where Place_Tip puts it,
/// inside the screen or the dialog's box.
/// </summary>
void ShellScreenClass::Draw_Tip(ShellCanvasClass & canvas)
{
	ShellTipType const * tip = Find_Tip(MouseX, MouseY);
	if (tip == nullptr || tip->Text != TipHover.Text) {
		return;
	}
	float w = 0.0f;
	float h = 0.0f;
	std::vector<std::string> const lines = Tip_Lines(canvas, tip->Text.c_str(), w, h);
	if (lines.empty()) {
		return;
	}
	float const bw = Box_Width() > 0.0f ? Box_Width() : (float)SHELL_DESIGN_WIDTH;
	float const bh = Box_Height() > 0.0f ? Box_Height() : (float)SHELL_DESIGN_HEIGHT;
	float x = 0.0f;
	float y = 0.0f;
	Place_Tip(*tip, w, h, bw, bh, x, y);
	Shell_Popup_Ground(canvas, x, y, w, h);
	PageLogos.Cover(x, y, w, h);
	for (size_t index = 0; index < lines.size(); index++) {
		canvas.Text(x + TIP_PAD, y + TIP_PAD + index * TIP_PITCH, lines[index].c_str(), SHELL_FONT_BODY, TIP_SIZE, SHELL_WHITE);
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
	if (Allows_Backup()) Commander::Auto_Backup_Service();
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
	if (HoloPage) {
		HoloShellClass & holo = HoloShellClass::Get();
		Layout();
		bool const has_cover = holo.Cover_Active();
		holo.Start_Cover();
		Dirty = true;
		if (!has_cover) {
			Redraw_Holo_Screen(true);
			return;
		}
		double const start = holo.Now();
		for (int pass = 0; pass < 40 && holo.Cover_Active() && holo.Now() - start < 0.4; pass++) {
			Windows_Message_Handler();
			Redraw_Holo_Screen(true);
			Sleep(10);
		}
		return;
	}
	Shell_Holo_Hand_Over();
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


namespace {

struct ShellInputSuspendGuard {
	ShellScreenClass const * Screen = nullptr;
	bool Prev = false;

	explicit ShellInputSuspendGuard(ShellScreenClass const * screen) : Screen(screen)
	{
		for (auto it = _OpenScreens.rbegin(); it != _OpenScreens.rend(); ++it) {
			if (it->Screen == Screen) {
				Prev = it->Suspended;
				it->Suspended = true;
				break;
			}
		}
	}

	~ShellInputSuspendGuard()
	{
		for (auto it = _OpenScreens.rbegin(); it != _OpenScreens.rend(); ++it) {
			if (it->Screen == Screen) {
				it->Suspended = Prev;
				break;
			}
		}
	}
};

} // namespace


bool ShellScreenClass::Design_Rect_To_Backdrop(float dx, float dy, float dw, float dh, int & x, int & y, int & w, int & h) const
{
	if (!Backdrop || ScreenWidth <= 0 || ScreenHeight <= 0 || dw <= 0.0f || dh <= 0.0f) {
		return(false);
	}
	x = std::max(0, (int)std::floor(OffX + dx * Scale));
	y = std::max(0, (int)std::floor(OffY + dy * Scale));
	int const x1 = std::min(ScreenWidth, (int)std::ceil(OffX + (dx + dw) * Scale));
	int const y1 = std::min(ScreenHeight, (int)std::ceil(OffY + (dy + dh) * Scale));
	w = x1 - x;
	h = y1 - y;
	return(w > 0 && h > 0);
}


bool ShellScreenClass::Modal_Backdrop_Rect(int & x, int & y, int & w, int & h) const
{
	if (!Backdrop || Box_Width() <= 0.0f || Box_Height() <= 0.0f || ScreenWidth <= 0 || ScreenHeight <= 0) {
		return(false);
	}
	return(Design_Rect_To_Backdrop(0.0f, 0.0f, Box_Width(), Box_Height(), x, y, w, h));
}


int Shell_Get_Overlay_Exclusions(int * rects, int max)
{
	if (_OpenScreens.empty() || rects == nullptr || max <= 0 || HiddenSurface == nullptr) {
		return(0);
	}

	int count = 0;
	for (OpenScreenEntry const & entry : _OpenScreens) {
		ShellScreenClass const * screen = entry.Screen;
		if (screen == nullptr || screen->Is_Ingame_Modal()) {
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
	return(_OpenScreens.back().Screen->Backdrop_Brightness());
}


bool Shell_Screen_Is_Open(void)
{
	return(!_OpenScreens.empty());
}


bool Shell_Takes_Input(void)
{
	return(!_OpenScreens.empty() && !_OpenScreens.back().Suspended);
}


bool Shell_Text_Active(void)
{
	return(Shell_Takes_Input() && _OpenScreens.back().Screen->Is_Taking_Text());
}


void Shell_Push_Key(unsigned short key)
{
	if (!Shell_Takes_Input()) {
		return;
	}
	_ShellInput.Push_Key(key);
}


void Shell_Push_Char(wchar_t ch)
{
	if (!Shell_Takes_Input()) {
		return;
	}
	_ShellInput.Push_Char(static_cast<char16_t>(ch));
}


void Shell_Clear_Chars(void)
{
	_ShellInput.Clear();
}


bool Shell_Handle_Input_Message(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	if (!Shell_Takes_Input()) {
		return(false);
	}
	switch (message) {
		case WM_SYSKEYDOWN: case WM_KEYDOWN:
		case WM_SYSKEYUP: case WM_KEYUP:
			if (wParam == VK_PROCESSKEY) {
				DefWindowProcW(hwnd, message, wParam, lParam);
				return(true);
			}
			break;
		case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
		case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK:
		case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
			break;
		default:
			return(false);
	}

	if (Spawner_Frame_Checksum() || KeyHold_Is_Mask_Message(message, (unsigned)wParam)) {
		DefWindowProcW(hwnd, message, wParam, lParam);
		return(true);
	}

	bool const is_press = (message == WM_SYSKEYDOWN || message == WM_KEYDOWN
		|| message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN || message == WM_MBUTTONDOWN
		|| message == WM_LBUTTONDBLCLK || message == WM_RBUTTONDBLCLK || message == WM_MBUTTONDBLCLK);
	if (Overlay_Is_Active() && is_press) {
		DefWindowProcW(hwnd, message, wParam, lParam);
		return(true);
	}

	auto make_key = [](unsigned short vk, bool release) -> unsigned short {
		if ((GetKeyState(VK_SHIFT) & 0x8000) != 0) vk |= WWKEY_SHIFT_BIT;
		if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) vk |= WWKEY_CTRL_BIT;
		if ((GetKeyState(VK_MENU) & 0x8000) != 0) vk |= WWKEY_ALT_BIT;
		if (release) vk |= WWKEY_RLS_BIT;
		return(vk);
	};

	POINT point;
	point.x = (short)LOWORD(lParam);
	point.y = (short)HIWORD(lParam);
	Clamp_To_Game(point);
	int16_t const mx = (int16_t)point.x;
	int16_t const my = (int16_t)point.y;

	switch (message) {
		case WM_SYSKEYDOWN:
		case WM_KEYDOWN:
			if (wParam != VK_SCROLL && !(lParam & (1 << 30))) {
				_ShellInput.Push_Key(make_key((unsigned short)wParam, false));
			}
			break;
		case WM_SYSKEYUP:
		case WM_KEYUP:
			_ShellInput.Push_Key(make_key((unsigned short)wParam, true));
			break;
		case WM_LBUTTONDOWN:
			_ShellInput.Push_Mouse(VK_LBUTTON, mx, my);
			break;
		case WM_LBUTTONUP:
			_ShellInput.Push_Mouse(VK_LBUTTON | WWKEY_RLS_BIT, mx, my);
			break;
		case WM_LBUTTONDBLCLK:
			_ShellInput.Push_Mouse(VK_LBUTTON, mx, my);
			_ShellInput.Push_Mouse(VK_LBUTTON | WWKEY_RLS_BIT, mx, my);
			break;
		case WM_MBUTTONDOWN:
			_ShellInput.Push_Mouse(VK_MBUTTON, mx, my);
			break;
		case WM_MBUTTONUP:
			_ShellInput.Push_Mouse(VK_MBUTTON | WWKEY_RLS_BIT, mx, my);
			break;
		case WM_MBUTTONDBLCLK:
			_ShellInput.Push_Mouse(VK_MBUTTON, mx, my);
			_ShellInput.Push_Mouse(VK_MBUTTON | WWKEY_RLS_BIT, mx, my);
			break;
		case WM_RBUTTONDOWN:
			_ShellInput.Push_Mouse(VK_RBUTTON, mx, my);
			break;
		case WM_RBUTTONUP:
			_ShellInput.Push_Mouse(VK_RBUTTON | WWKEY_RLS_BIT, mx, my);
			break;
		case WM_RBUTTONDBLCLK:
			_ShellInput.Push_Mouse(VK_RBUTTON, mx, my);
			_ShellInput.Push_Mouse(VK_RBUTTON | WWKEY_RLS_BIT, mx, my);
			break;
	}

	DefWindowProcW(hwnd, message, wParam, lParam);
	return(true);
}


void ShellScreenClass::Begin(void)
{
	// A dialog straight over the running holotable is its modal layer; anything else takes the
	// holotable's last frame as its backdrop.
	// A holotable screen takes the holotable over from the screen before (no hand-over), and is
	// the pass a dialog opened over it runs under.
	HoloOwn = Holo_Screen();
	// Over the menu, or over the holotable screen on top (a page opened from a page, such as the key editor over
	// Options or the achievements over the service record, is on top and owns the holotable's pass).
	bool const over_holo = _OpenScreens.empty() || _OpenScreens.back().Screen->HoloOwn;
	HoloModal = !HoloOwn && Backdrop && over_holo && HoloShellClass::Get().Can_Modal();
	IngameModal = !HoloOwn && !HoloModal && Backdrop && GpuShell_Ready();
	NavigationPage = Navigation_Page();
	PopupVisible = false;
	LastPress = {};
	if (IngameModal) {
		ModalMotion = HoloAnim::Navigation::OpenDialog;
		NextDialog = false;
		if (!_OpenScreens.empty()) {
			auto const & parent = *_OpenScreens.back().Screen;
			Moving.Origin = parent.Screen_Panel(parent.LastPress);
		}
	}
	_OpenScreens.push_back({this, false});
	if (_TransitionLabel == nullptr) {
		Shell_Mark_Transition("opening a screen");
	}
	if (HoloOwn) {
		HoloShellClass & holo = HoloShellClass::Get();
		holo.Get_Under(HoloSavedPass, HoloSavedContext);
		holo.Set_Under([](void * self) {static_cast<ShellScreenClass *>(self)->Redraw_Holo_Screen(true);}, this);
		Shell_Update_Holo_Hum(true);
		if (!Holo_Page_Shown()) {
			if (HoloPage) Shell_Play_Sound(SHELL_SFX_HOLO_SWEEP);
			NavigationOrigin = holo.Take_Cover();
		}
	} else if (HoloModal) {
		Layout();
		NavigationOrigin = HoloShellClass::Get().Take_Cover(HoloAnim::Navigation::OpenDialog, Dialog_Bounds(), 1.0f - Backdrop_Brightness());
	} else {
		Shell_Holo_Hand_Over();
		if (Backdrop) {
			Capture_Backdrop();
		}
	}
	if (!HoloModal) Layout();
	HoverPrimed = false;
	Close_Dropdown();
	OwnerDraw::Capture_Mouse();
	Keyboard->Clear();
	Shell_Clear_Chars();
	Game_Window_Take_Wheel();

	// While a screen is up over a game, the presenter shows it rather than the playfield.
	++_dialog_count;
}


/// <summary>
/// Finishes with a screen that was begun.
/// </summary>
void ShellScreenClass::End(int result)
{
	Close_Dropdown();
	auto found = std::find_if(_OpenScreens.begin(), _OpenScreens.end(),
		[this](OpenScreenEntry const & e) {return(e.Screen == this);});
	if (found != _OpenScreens.end()) {
		_OpenScreens.erase(found);
	}
	Shell_Mark_Transition("closing a screen");
	if (HoloModal || HoloOwn) {
		HoloShellClass::Get().Set_Navigation_Origin(NavigationOrigin.X, NavigationOrigin.Y, NavigationOrigin.W, NavigationOrigin.H);
	}
	if (HoloModal) {
		HoloShellClass::Get().Take_Cover(HoloAnim::Navigation::CloseDialog, Dialog_Bounds(), 1.0f - Backdrop_Brightness());
		HoloShellClass::Get().Set_Modal(false);
		GpuShell_Drop_Layer(HOLO_MODAL);
		HoloModal = false;
	}
	if (IngameModal) {
		IngameModal = false;
		bool parent_modal = false;
		for (auto it = _OpenScreens.rbegin(); it != _OpenScreens.rend(); ++it) {
			if (it->Screen->IngameModal) {
				auto & parent = *const_cast<ShellScreenClass *>(it->Screen);
				parent.ModalMotion = HoloAnim::Navigation::CloseDialog;
				parent.Dirty = true;
				parent_modal = true;
				break;
			}
		}
		if (!parent_modal) {
			GpuShell_Dismiss_Ingame_Modal(Screen_Panel(NextDialog ? LastPress : HoloRectType{}),
				AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
		}
	}
	if (HoloOwn) {
		HoloShellClass::Get().Set_Under(HoloSavedPass, HoloSavedContext);
		HoloOwn = false;
		if (Shell_Holo_Available()) {
			if (Holo_Back_Cover(result)) HoloShellClass::Get().Take_Cover(HoloAnim::Navigation::Back);
		} else {
			Shell_Holo_Hand_Over();
			Shell_Holo_Release();
		}
	}
	--_dialog_count;
	OwnerDraw::Release_Mouse();
	Keyboard->Clear();
	Shell_Clear_Chars();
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
	ClipCapture_Service();
	if (!GameInFocus || Overlay_Is_Active()) {
		// While an overlay has focus or input, hold menu interaction still so clicks/keys/tips never leak through,
		// while letting live lobby refreshes, animations and keepalive presents continue.
		Dragging = false;
		RepeatCode = 0;
		Keyboard->Clear();
		Shell_Clear_Chars();
		Game_Window_Take_Wheel();
		if (ShellTip::Step(TipHover, std::string(), now, SHELL_TIP_DELAY, false)) {
			Dirty = true;
		}
	} else {
		if (ShotPointer) {
			MouseX = ShotX;
			MouseY = ShotY;
		} else {
			MouseX = (Get_Mouse_X() - OffX) / Scale;
			MouseY = (Get_Mouse_Y() - OffY) / Scale;
		}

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
					{
						ShellInputSuspendGuard suspend(this);
						Drag(DragId, DragArg, fraction);
					}
					if (!DragVertical && !Quiet_Tick(DragId, DragArg) && fabsf(fraction - LastDragFraction) >= 0.015f && now - LastDragSfx >= 60) {
						Shell_Play_Sound(SHELL_SFX_TOGGLE, 960 + (int)(fraction * 80.0f));
						LastDragFraction = fraction;
						LastDragSfx = now;
					}
				}
			} else {
				Dragging = false;
				if (DragId != SHELL_DROPDOWN_SCROLL_HIT) {
					ShellInputSuspendGuard suspend(this);
					Release(DragId, DragArg);
				}
			}
			Dirty = true;
		}

		int wheel = Game_Window_Take_Wheel();
		if (wheel != 0 && hover != nullptr) {
			bool const page_wheel = DropdownState.Open || !(hover->Flags & HOLO_HIT_ZOOM);
			int const step = wheel > 0 ? 1 : -1;
			if (DropdownState.Open) {
				if (hover->Id == SHELL_DROPDOWN_ITEM_HIT || hover->Id == SHELL_DROPDOWN_PANEL_HIT || hover->Id == SHELL_DROPDOWN_SCROLL_HIT) {
					Step_Dropdown_Scroll(step);
				}
			} else {
				if ((hover->Flags & (SHELL_HIT_CYCLE | SHELL_HIT_DRAG | SHELL_HIT_DROPDOWN)) != 0 && !Quiet_Tick(hover->Id, hover->Arg)) {
					Shell_Play_Sound(SHELL_SFX_TOGGLE, step > 0 ? 1050 : 940);
				}
				ShellInputSuspendGuard suspend(this);
				Wheel(hover->Id, hover->Arg, step);
			}
			if (page_wheel) Dirty = true;
		}

		char16_t skip_char = 0;
		auto take_event = [&](FormInputEvent & ev) -> bool {
			if (_ShellInput.Pop(ev)) {
				return(true);
			}
			if (Keyboard != nullptr && Keyboard->Check() != KN_NONE) {
				int x = 0, y = 0;
				bool const has_pos = Keyboard->Next_Mouse_Point(x, y);
				unsigned short const k = (unsigned short)Keyboard->Get();
				ev = {};
				ev.Kind = FormInputEvent::KEY;
				ev.Code = k;
				if (has_pos) {
					ev.X = (int16_t)x;
					ev.Y = (int16_t)y;
					ev.HasPos = true;
				}
				return(true);
			}
			return(_ShellInput.Pop(ev));
		};

		FormInputEvent ev;
		while (result == -1 && take_event(ev)) {
			if (ev.Kind == FormInputEvent::CHAR) {
				if (skip_char != 0 && ev.Code == skip_char) {
					skip_char = 0;
					continue;
				}
				skip_char = 0;
				Sync_After_Input();
				// Characters that no active field accepts are dropped here at dispatch time, not before.
				if (Text_Active()) {
					ShellInputSuspendGuard suspend(this);
					Char(static_cast<wchar_t>(ev.Code));
				}
				continue;
			}

			int const key = (int)ev.Code;
			if (key & KN_RLSE_BIT) {
				if ((key & 0xFF) == RepeatCode) {
					RepeatCode = 0;
				}
				continue;
			}
			skip_char = 0;
			int const code = key & 0xFF;
			Dirty = true;

			if (code == VK_LBUTTON || code == VK_RBUTTON) {
				if (!ShotPointer && ev.HasPos && Scale > 0.0f) {
					MouseX = (ev.X - OffX) / Scale;
					MouseY = (ev.Y - OffY) / Scale;
				}
				Sync_After_Input();
				ClickButton = code;
				bool proceed = true;
				{
					ShellInputSuspendGuard suspend(this);
					proceed = Prepare_Click(code, result);
				}
				if (!proceed) {
					if (result == -1 && !_ShellInput.Empty()) Sync_After_Input();
					continue;
				}
				hover = Find_Hit(MouseX, MouseY);
				if (hover == nullptr) {
					{
						ShellInputSuspendGuard suspend(this);
						result = Click(-1, 0, 1);
					}
					if (result == -1 && !_ShellInput.Empty()) Sync_After_Input();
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
							ShellInputSuspendGuard suspend(this);
							Accept_Dropdown_Item(hover->Arg);
						}
						if (result == -1 && !_ShellInput.Empty()) Sync_After_Input();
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
						{
							ShellInputSuspendGuard suspend(this);
							Drag(DragId, DragArg, fraction);
						}
						if (!DragVertical && !Quiet_Tick(DragId, DragArg)) {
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
				if (!Quiet_Tick(clicked.Id, clicked.Arg)) Shell_Play_Click_Sound(clicked, direction);
				LastPress = {clicked.X, clicked.Y, clicked.W, clicked.H};
				if (HoloOwn) {
					HoloShellClass::Get().Set_Navigation_Origin(clicked.X, clicked.Y, clicked.W, clicked.H);
				}
				{
					ShellInputSuspendGuard suspend(this);
					result = Click(clicked.Id, clicked.Arg, direction);
				}
				if (HoloOwn) HoloShellClass::Get().Set_Navigation_Origin(0, 0, 0, 0);
				if ((clicked.Flags & SHELL_HIT_DROPDOWN) != 0 && result == -1) {
					if (direction < 0) {
						Shell_Play_Sound(SHELL_SFX_TOGGLE, 940);
					} else if (DropdownState.Open && (!was_dropdown || DropdownState.TriggerId != prev_trig_id || DropdownState.TriggerArg != prev_trig_arg)) {
						Shell_Play_Sound(SHELL_SFX_TOGGLE, 1050);
					} else if (was_dropdown && !DropdownState.Open) {
						Shell_Play_Sound(SHELL_SFX_BACK);
					}
				}
				if (result == -1 && !_ShellInput.Empty()) Sync_After_Input();
				continue;
			}

			// The first press of a key that repeats starts the repeat; Windows' own repeats are
			// passed over so the timing is the same everywhere.
			if (!Owns_Global_Key(key) && ScreenCapture_Try_Hotkey(key)) {
				continue;
			}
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
			Sync_After_Input();
			bool const was_text = Text_Active();
			{
				ShellInputSuspendGuard suspend(this);
				result = Key(code, key);
			}
			if (result == -1 && !_ShellInput.Empty()) Sync_After_Input();
			if (result == -1 && !was_text && Text_Active() && code == VK_SPACE && (key & (WWKEY_CTRL_BIT | WWKEY_ALT_BIT)) == 0) {
				skip_char = L' ';
			}
		}
		if (result != -1) {
			return(result);
		}

		if (!ShotPointer && Scale > 0.0f) {
			MouseX = (Get_Mouse_X() - OffX) / Scale;
			MouseY = (Get_Mouse_Y() - OffY) / Scale;
		}

		// Held keys repeat after a pause, as text fields do everywhere else.
		if (RepeatCode != 0) {
			if ((GetAsyncKeyState(RepeatCode) & 0x8000) == 0 || !Repeats(RepeatCode)) {
				RepeatCode = 0;
			} else if ((int)(now - RepeatNext) >= 0) {
				RepeatNext = now + 33;
				Dirty = true;
				{
					ShellInputSuspendGuard suspend(this);
					result = Key(RepeatCode, RepeatKey);
				}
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

	bool ticked = false;
	{
		ShellInputSuspendGuard suspend(this);
		ticked = Tick(now);
	}
	if (ticked || (HeaderDrawn && BackupShown != Shell_Backup_Note_Key())) {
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
		bool const net_running = GameActive && Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH;
		if (!GameInFocus && !oop_overlay && !net_running) {
			if (Runs_Unfocused()) {
				if (Tick(GetTickCount())) Dirty = true;
				result = Poll();
			}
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

	End(result);
	return(result);
}


void ShellScreenClass::Header(ShellCanvasClass & canvas, char const * title, char const * code, std::vector<ShellTileType> const & tiles)
{
	HeaderSpinEmblem = false;
	bool const holo = Holo_Drawing(canvas);
	if (holo) {
		int iw = 0, ih = 0;
		if (Shell_Image_Size("TITLE_CAST.PNG", iw, ih) && iw > 0 && ih > 0) {
			float const h = 112.0f;
			canvas.Draw_Image("TITLE_CAST.PNG", SHELL_MARGIN, 46.0f, h * iw / ih, h);
		} else {
			Shell_Draw_Brand(canvas);
		}
	} else {
		Shell_Draw_Brand(canvas);
	}

	float x = Header_Tiles_X(tiles);
	// On the holotable the advisor tile stays on the main menu only; flat subpages omit it.
	if (!holo) {
		bool const nodlogo = Header_Nod();
		Shell_Draw_EVA_Tile(canvas, x - 12.0f, nodlogo);
		Hit(x - 12.0f - 300.0f, 96.0f, 300.0f, 104.0f, SHELL_LOGO_HIT, nodlogo ? 1 : 0);
		if (Shell_Logo_Speaking()) Animating = true;
	}
	Shell_Draw_Version(canvas);
	Header_Backup_Note(canvas);
	Header_Tiles(canvas, tiles);

	float titlewidth = canvas.Text(SHELL_MARGIN, SHELL_TITLE_Y, title, SHELL_FONT_DISPLAY, 44.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.12f);
	if (code != nullptr && code[0] != '\0') {
		canvas.Text(SHELL_MARGIN + titlewidth + 32.0f, SHELL_TITLE_Y + 16.0f, code, SHELL_FONT_MONO, 24.0f, holo ? Shell_Highlight(canvas) : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.2f);
	}
	if (holo) {
		canvas.Fill(SHELL_MARGIN, SHELL_TITLE_Y + 58.0f, SHELL_DESIGN_WIDTH - 2.0f * SHELL_MARGIN, 2.0f, Shell_Highlight(canvas), 165);
	}
}


void ShellScreenClass::Header_Emblem(ShellCanvasClass & canvas, char const * title, bool nod, char const * code, std::vector<ShellTileType> const & tiles)
{
	HeaderSpinEmblem = false;
	// The emblem at the game logo's place and height, its own width (GDI.PNG is square, NOD.PNG wider).
	float const h = OpsMapDress::OPS_EMBLEM_H;
	float w = h;
	bool const holo = Holo_Drawing(canvas);
	if (Shell_Has_Spin_Emblem(nod)) {
		if (holo) {
			HeaderSpinEmblem = true;
			HeaderSpinNod = nod;
			HeaderSpinX = OpsMapDress::OPS_EMBLEM_X;
			HeaderSpinY = OpsMapDress::OPS_EMBLEM_Y;
			HeaderSpinSize = h;
		} else {
			Shell_Draw_Spin_Emblem(canvas, nod, OpsMapDress::OPS_EMBLEM_X, OpsMapDress::OPS_EMBLEM_Y, h, 0.0, false, 255);
		}
	} else {
		char const * const emblem = nod ? "NOD.PNG" : "GDI.PNG";
		int iw = 0;
		int ih = 0;
		if (Shell_Image_Size(emblem, iw, ih) && iw > 0 && ih > 0) {
			w = h * iw / ih;
			canvas.Draw_Image(emblem, OpsMapDress::OPS_EMBLEM_X, OpsMapDress::OPS_EMBLEM_Y, w, h);
		} else {
			Holo_Draw_Mark(canvas, nod ? HOLO_MARK_NOD : HOLO_MARK_GDI, OpsMapDress::OPS_EMBLEM_X, OpsMapDress::OPS_EMBLEM_Y, h, nod ? SHELL_RED : SHELL_AMBER);
		}
	}

	if (!Holo_Drawing(canvas)) {
		float const right = Header_Tiles_X(tiles) - 12.0f;
		Shell_Draw_EVA_Tile(canvas, right, nod);
		Hit(right - 300.0f, 96.0f, 300.0f, 104.0f, SHELL_LOGO_HIT, nod ? 1 : 0);
		if (Shell_Logo_Speaking()) Animating = true;
	}
	Shell_Draw_Version(canvas);
	Header_Backup_Note(canvas);
	Header_Tiles(canvas, tiles);

	float const size = 44.0f;
	OpsMapDress::TitleType const at = OpsMapDress::Title_Beside(OpsMapDress::OPS_EMBLEM_X, OpsMapDress::OPS_EMBLEM_Y, w, h, size);
	float const top = Holo_Css_Text(at.Top, size);
	float titlewidth = canvas.Text(at.X, top, title, SHELL_FONT_DISPLAY, size, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.12f);
	if (code != nullptr && code[0] != '\0') {
		canvas.Text(at.X + titlewidth + 32.0f, top + 16.0f, code, SHELL_FONT_MONO, 24.0f, Holo_Drawing(canvas) ? Shell_Highlight(canvas) : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.2f);
	}
}


// In the bottom margin, level with the build number of a holotable page.
void ShellScreenClass::Header_Backup_Note(ShellCanvasClass & canvas)
{
	if (!Allows_Backup()) return;
	HeaderDrawn = true;
	BackupShown = Shell_Backup_Note_Key();
	Shell_Draw_Backup_Note(canvas, SHELL_MARGIN, 2092.0f, SHELL_ALIGN_LEFT);
}


// The header's tiles end at the right margin; this is where the first starts.
float ShellScreenClass::Header_Tiles_X(std::vector<ShellTileType> const & tiles) const
{
	float const width = 300.0f;
	return(SHELL_DESIGN_WIDTH - SHELL_MARGIN - (width + 12.0f) * tiles.size() + 12.0f);
}


void ShellScreenClass::Header_Tiles(ShellCanvasClass & canvas, std::vector<ShellTileType> const & tiles)
{
	float const width = 300.0f;
	float x = Header_Tiles_X(tiles);
	bool const holo = Holo_Drawing(canvas);
	for (ShellTileType const & tile : tiles) {
		bool const hover = (tile.Hit >= 0 && Is_Hover(tile.Hit, 0));
		if (holo) {
			// Feathered glass telemetry tiles with subtle top accent line (no hard solid boxes).
			unsigned const bar = (tile.Background == SHELL_BLACK || tile.Background == SHELL_PANEL) ? SHELL_RULE : tile.Background;
			auto const & pal = Holo_Palette_For(Holo_Page_Theme());
			canvas.Fill_Linear_Gradient(x, 96.0f, width, 104.0f, pal.GroundIn, hover ? 210 : 168, pal.GroundOut, hover ? 140 : 88, true, 1.0f);
			if (hover) canvas.Fill(x, 96.0f, width, 104.0f, SHELL_PANEL2, 90);
			unsigned line = bar;
			int line_alpha = hover ? 255 : 210;
			if (ShellSkin::SkinType const * skin = canvas.Get_Skin()) skin->Map(ShellSkin::FILL, line, line_alpha);	// A gradient takes finished colours.
			canvas.Fill_Linear_Gradient(x, 96.0f, width, 3.0f, line, line_alpha, line, 30, false, 1.0f);
			canvas.Text(x + 18.0f, 112.0f, tile.Code, SHELL_FONT_MONO, 19.0f, hover ? SHELL_WHITE : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			float valuex = x + 18.0f;
			if (tile.Icon != SHELL_ICON_NONE) {
				Icon(canvas, tile.Icon, valuex + 15.0f, 168.0f, 15.0f, bar);
				valuex += 44.0f;
			}
			Marquee(canvas, valuex, 152.0f, x + width - 18.0f - valuex, tile.Value.c_str(), SHELL_FONT_DISPLAY, 26.0f, SHELL_WHITE);
		} else {
			canvas.Fill(x, 96.0f, width, 104.0f, tile.Background);
			if (hover) {
				canvas.Fill(x, 96.0f, width, 104.0f, tile.Background == SHELL_WHITE ? SHELL_GREEN : SHELL_WHITE, 70);
			}
			canvas.Text(x + 18.0f, 110.0f, tile.Code, SHELL_FONT_MONO, 20.0f, tile.Ink, SHELL_ALIGN_LEFT, 0.14f);
			float valuex = x + 18.0f;
			if (tile.Icon != SHELL_ICON_NONE) {
				Icon(canvas, tile.Icon, valuex + 15.0f, 168.0f, 15.0f, tile.Ink);
				valuex += 44.0f;
			}
			Marquee(canvas, valuex, 152.0f, x + width - 18.0f - valuex, tile.Value.c_str(), SHELL_FONT_DISPLAY, 26.0f, tile.Ink);
		}
		if (tile.Hit >= 0) {
			Hit(x, 96.0f, width, 104.0f, tile.Hit, 0, SHELL_HIT_BUTTON);
		}
		x += width + 12.0f;
	}
}


HoloAnim::Panel ShellScreenClass::Screen_Panel(HoloRectType rect) const
{
	if (ScreenWidth <= 0 || ScreenHeight <= 0 || rect.W <= 0 || rect.H <= 0) return {0, 0, 0, 0};
	return HoloAnim::Intersection({}, {(OffX + rect.X * Scale) / ScreenWidth, (OffY + rect.Y * Scale) / ScreenHeight,
		rect.W * Scale / ScreenWidth, rect.H * Scale / ScreenHeight});
}


void ShellScreenClass::Reset_Panels(void)
{
	Moving.Parts.Count = 0;
	Moving.Lifted = Moving.Preview = {0, 0, 0, 0};
	Moving.Expanded = false;
	AwaitPopup = false;
	DrawnPopup = {};
	PageShade = 0;
}


void ShellScreenClass::Motion_Preview(HoloRectType rect, bool expanded)
{
	Moving.Preview = Screen_Panel(rect);
	Moving.Expanded = expanded;
}


void ShellScreenClass::Refresh_Modal(uint32_t const * pixels, int x, int y, int width, int height)
{
	if (!IngameModal || Dirty || pixels == nullptr) return;
	Canvas.Clear_Clip();
	Canvas.Draw_Premultiplied(pixels, width, height, x, y);
	GpuShell_Upload_Rect(HOLO_INGAME_MODAL, Canvas.Get_Pixels(), Canvas.Get_Width(), x, y, width, height);
	LastPresent = 0;
}


void ShellScreenClass::Motion_Panel(float x, float y, float w, float h)
{
	if (HoloOwn || HoloModal || IngameModal) Moving.Parts.Add(Screen_Panel({x, y, w, h}));
}


void ShellScreenClass::Panel(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	if (AwaitPopup) {
		AwaitPopup = false;
		DrawnPopup = {x, y, w, h};
		Moving.Parts.Count = 0;
	} else if (x != 0 || y != 0 || w != Box_Width() || h != Box_Height()) {
		Motion_Panel(x, y, w, h);
	}
	Shell_Open_Ground(canvas, x, y, w, h);
}


float ShellScreenClass::Panel_Head(ShellCanvasClass & canvas, float x, float y, float w, char const * code, char const * title, unsigned bar)
{
	if (Holo_Drawing(canvas)) {
		canvas.Fill(x, y + 18.0f, 6.0f, 32.0f, bar == SHELL_RED ? bar : Shell_Highlight(canvas));
		canvas.Text(x + 20.0f, y + 15.0f, title, SHELL_FONT_DISPLAY, 24.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.1f);
		return(y + 70.0f);
	}
	canvas.Fill(x, y, 12.0f, 68.0f, bar);
	canvas.Text(x + 36.0f, y + 15.0f, title, SHELL_FONT_DISPLAY, 24.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.1f);
	return(y + 70.0f);
}


void ShellScreenClass::Button(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * label, int id, int arg, bool primary, bool enabled, int icon)
{
	float const left = x, width = w;
	bool hover = enabled && Is_Hover(id, arg);
	bool const holo = Holo_Drawing(canvas);
	unsigned ink = !enabled ? SHELL_RULE2 : (primary || hover ? SHELL_BLACK : SHELL_WHITE);
	// A quiet ground, and the focus mark under the pointer; a primary button is a call to action (on the holotable,
	// decision 32, its accent bar runs along the bottom) and takes a second coat of the accent when hovered.
	if (!enabled) {
		canvas.Fill(x, y, w, h, SHELL_RULE, SHELL_QUIET_REST / 2);
	} else if (primary && hover && !holo) {
		canvas.Fill(x, y, w, h, SHELL_GREEN);
	} else if (primary || hover) {
		ink = Shell_Focus(canvas, x, y, w, h, ShellFocusPaletteType(), holo && primary).Ink;
		if (primary && hover) canvas.Fill(x, y, w, h, Shell_Highlight(canvas), ShellSkin::FOCUS_TINT_ALPHA);
	} else {
		Shell_Quiet_Ground(canvas, x, y, w, h);
	}
	if (icon != SHELL_ICON_NONE && w >= 156.0f) {
		float const gap = std::min(74.0f, h * 0.7f);
		Icon(canvas, icon, x + gap * 0.58f, y + h * 0.5f, gap * 0.25f,
			!enabled ? SHELL_MUTED : ink == SHELL_BLACK ? ink : Shell_Highlight(canvas));
		x += gap;
		w -= gap;
	}
	// A low button takes a smaller label. The middle of the display font's capitals lies 0.8 of its size below the line's top.
	float size = std::min(32.0f, h * 0.62f);
	float const room = w - 32.0f;
	if (holo) {
		// On the holotable a label is never cut or squeezed past its floor: it shrinks, then scrolls (decision 31).
		size = Holo_Line_Fit(canvas, label, SHELL_FONT_DISPLAY, size, HoloText::FLOOR_NAME, room, 0.12f).Size;
		Fit_Line(canvas, x + w / 2.0f, y + h / 2.0f - size * 0.8f, room, label, SHELL_FONT_DISPLAY, size, ink, SHELL_ALIGN_CENTER, 0.12f);
	} else {
		// The label shrinks to fit a narrow button rather than running past its edges.
		float wide = canvas.Measure(label, SHELL_FONT_DISPLAY, size, 0.12f);
		if (wide > room && wide > 0.0f) {
			size = std::max(16.0f, size * room / wide);
		}
		canvas.Text(x + w / 2.0f, y + h / 2.0f - size * 0.8f, label, SHELL_FONT_DISPLAY, size, ink, SHELL_ALIGN_CENTER, 0.12f);
	}
	if (enabled) {
		int flags = SHELL_HIT_BUTTON;
		if (Shell_Is_Back_Button_Label(label)) {
			flags |= SHELL_HIT_BACK;
		}
		Hit(left, y, width, h, id, arg, flags);
	}
}


void ShellScreenClass::Slider(ShellCanvasClass & canvas, float x, float y, float w, float fraction, int id, int arg, bool enabled, float level)
{
	fraction = std::clamp(fraction, 0.0f, 1.0f);
	bool hover = enabled && Is_Hover(id, arg);
	if (ShellSkin::SkinType const * skin = canvas.Get_Skin()) {
		unsigned const sig = skin->Signal != 0 ? skin->Signal : skin->FocusAccent;
		canvas.Fill(x, y - 3.0f, w, 6.0f, SHELL_RULE);
		float const thick = AudioSampleLogic::Thickness(6.0f, level);
		canvas.Fill(x, y - thick / 2.0f, w * fraction, thick, enabled ? sig : SHELL_RULE2);
		float const tx = x + w * fraction;
		if (enabled && hover) canvas.Fill(tx - 14.0f, y - 22.0f, 28.0f, 44.0f, skin->WashInk, 96);
		canvas.Fill(tx - 7.0f, y - 18.0f, 14.0f, 36.0f, enabled ? sig : SHELL_RULE2);
		canvas.Fill(tx - 2.0f, y - 12.0f, 4.0f, 24.0f, 0x05080A);
	} else {
		canvas.Fill(x, y - 4.0f, w, 8.0f, SHELL_RULE);
		float const thick = AudioSampleLogic::Thickness(8.0f, level);
		canvas.Fill(x, y - thick / 2.0f, w * fraction, thick, enabled ? SHELL_WHITE : SHELL_RULE2);
		canvas.Fill(x + w * fraction - 10.0f, y - 20.0f, 20.0f, 40.0f, enabled ? (hover ? SHELL_GREEN : SHELL_WHITE) : SHELL_RULE2);
	}
	if (enabled) {
		Hit(x, y - 30.0f, w, 60.0f, id, arg, SHELL_HIT_DRAG);
	}
}


void ShellScreenClass::Toggle(ShellCanvasClass & canvas, float x, float y, bool on, int id, int arg, bool enabled)
{
	bool hover = enabled && Is_Hover(id, arg);
	if (ShellSkin::SkinType const * skin = canvas.Get_Skin()) {
		unsigned const sig = skin->Signal != 0 ? skin->Signal : skin->FocusAccent;
		if (!enabled) {
			Shell_Quiet_Ground(canvas, x, y, 96.0f, 48.0f);
		} else if (on) {
			canvas.Fill(x, y, 96.0f, 48.0f, skin->WashInk, std::min(220, skin->WashAlpha + (hover ? 40 : 0)));
			canvas.Frame(x, y, 96.0f, 48.0f, 2.0f, sig);
		} else {
			canvas.Fill(x, y, 96.0f, 48.0f, 0x05080A, 180);
			canvas.Frame(x, y, 96.0f, 48.0f, 2.0f, hover ? sig : SHELL_RULE2);
		}
		canvas.Fill(on ? x + 54.0f : x + 8.0f, y + 8.0f, 34.0f, 32.0f, !enabled ? SHELL_RULE2 : (on ? sig : (hover ? SHELL_WHITE : SHELL_MUTED)));
		canvas.Text(x - 20.0f, y + 10.0f, on ? "ON" : "OFF", SHELL_FONT_MONO, 24.0f, enabled ? (on ? sig : SHELL_MUTED) : SHELL_RULE2, SHELL_ALIGN_RIGHT, 0.1f);
	} else {
		// Filled shapes: on is the white track, off a grey one with a light knob, disabled a faint one with a dim knob.
		if (!enabled) {
			Shell_Quiet_Ground(canvas, x, y, 96.0f, 48.0f);
		} else {
			canvas.Fill(x, y, 96.0f, 48.0f, on ? SHELL_WHITE : SHELL_RULE2);
		}
		canvas.Fill(on ? x + 52.0f : x + 6.0f, y + 6.0f, 38.0f, 36.0f, !enabled ? SHELL_RULE2 : (on ? SHELL_BLACK : (hover ? SHELL_WHITE : SHELL_MUTED)));
		canvas.Text(x - 20.0f, y + 10.0f, on ? "ON" : "OFF", SHELL_FONT_MONO, 24.0f, enabled ? SHELL_MUTED : SHELL_RULE2, SHELL_ALIGN_RIGHT, 0.1f);
	}
	if (enabled) {
		Hit(x - 100.0f, y - 8.0f, 204.0f, 64.0f, id, arg, SHELL_HIT_TOGGLE | (on ? SHELL_HIT_STATE_ON : 0));
	}
}


void ShellScreenClass::Cycler(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg, bool enabled, unsigned swatch, int logo)
{
	bool hover = enabled && Is_Hover(id, arg);
	if (hover) Shell_Quiet_Ground(canvas, x, y, w, h, true);
	unsigned ink = enabled ? SHELL_WHITE : SHELL_RULE2;
	float textx = x + SHELL_CYCLER_ARROW;
	if (logo >= 0) {
		float const box = std::max(16.0f, h - 14.0f);
		if (!PageLogos.Add(canvas, id * 4096 + arg, logo, textx, y + (h - box) * 0.5f, box, hover, enabled ? 245 : 120)) {
			canvas.Draw_Image(logo == SPIN_NOD ? "NOD.PNG" : "GDI.PNG", textx, y + (h - box) * 0.5f, box, box, enabled ? 245 : 120);
		}
		textx += box + 14.0f;
	}
	if (swatch != 0xFFFFFFFF) {
		canvas.Fill(textx, y + (h - 36.0f) / 2.0f, 36.0f, 36.0f, swatch);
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


void ShellScreenClass::Compact_Cycler(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg, bool enabled, unsigned swatch, int logo)
{
	float const arrow = 40.0f;
	bool hover = enabled && Is_Hover(id, arg);
	if (hover) Shell_Quiet_Ground(canvas, x, y, w, h, true);
	unsigned ink = enabled ? SHELL_WHITE : SHELL_RULE2;
	float textx = x + arrow;
	if (logo >= 0) {
		float const box = std::max(14.0f, h - 12.0f);
		if (!PageLogos.Add(canvas, id * 4096 + arg, logo, textx, y + (h - box) * 0.5f, box, hover, enabled ? 245 : 120)) {
			canvas.Draw_Image(logo == SPIN_NOD ? "NOD.PNG" : "GDI.PNG", textx, y + (h - box) * 0.5f, box, box, enabled ? 245 : 120);
		}
		textx += box + 10.0f;
	}
	if (swatch != 0xFFFFFFFF) {
		float const box = std::min(30.0f, h - 12.0f);
		canvas.Fill(textx, y + (h - box) / 2.0f, box, box, swatch);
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


void ShellScreenClass::Dropdown(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg, bool enabled, unsigned swatch, float size)
{
	bool const open = Dropdown_Open(id, arg);
	bool const hover = enabled && Is_Hover(id, arg);
	bool const compact = (w < 210.0f || h < 54.0f);
	float const pad_l = compact ? 14.0f : 20.0f;
	float const chevron_w = compact ? 36.0f : 48.0f;
	if (open || hover) Shell_Quiet_Ground(canvas, x, y, w, h, true);
	unsigned const ink = enabled ? SHELL_WHITE : SHELL_RULE2;
	float textx = x + pad_l;
	if (swatch != 0xFFFFFFFF) {
		float const box = compact ? std::min(28.0f, h - 14.0f) : std::min(34.0f, h - 16.0f);
		canvas.Fill(textx, y + (h - box) / 2.0f, box, box, swatch);
		textx += box + (compact ? 10.0f : 16.0f);
	}
	float const fontsize = size > 0.0f ? size : (compact ? 24.0f : 28.0f);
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

	Shell_Popup_Ground(canvas, lp.X, lp.Y, lp.W, lp.H);
	PageLogos.Cover(lp.X, lp.Y, lp.W, lp.H);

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

		if (hovered) canvas.Fill(rx, ry, rw, lp.RowH - 2.0f, SHELL_RULE2);
		if (selected) {
			canvas.Fill(rx, ry, rw, lp.RowH - 2.0f, Shell_Highlight(canvas), ShellSkin::FOCUS_TINT_ALPHA);
			canvas.Fill(rx, ry, 4.0f, lp.RowH - 2.0f, Shell_Highlight(canvas));
		}

		float const sy = ry + (lp.RowH - 2.0f - sw) * 0.5f;
		float const sx = rx + 12.0f;
		if (opt.Swatch != 0xFFFFFFFF) {
			if (opt.Disabled) {
				canvas.Fill(sx, sy, sw, sw, opt.Swatch, 75);
				canvas.Line(sx + 3.0f, sy + sw - 3.0f, sx + sw - 3.0f, sy + 3.0f, 3.0f, SHELL_MUTED);
			} else {
				canvas.Fill(sx, sy, sw, sw, opt.Swatch);
			}
		} else {
			canvas.Fill(sx, sy, sw, sw, SHELL_PANEL2);
		}

		float const tx = sx + sw + 14.0f;
		float const right_pad = selected ? 34.0f : 10.0f;
		// The list's ground is lighter than the page's, so a taken entry is written in the muted grey, not the disabled ink.
		unsigned const ink = opt.Disabled ? SHELL_MUTED : (selected || hovered ? SHELL_WHITE : SHELL_SOFT);
		Marquee(canvas, tx, ry + (lp.RowH - 2.0f) * 0.5f - fontsize * 0.56f, std::max(40.0f, rx + rw - right_pad - tx), opt.Label.c_str(), SHELL_FONT_BODY, fontsize, ink);

		if (selected) {
			float const cx = rx + rw - 28.0f;
			float const cy = ry + (lp.RowH - 2.0f) * 0.5f;
			float tick[] = {cx, cy, cx + 6.0f, cy + 6.0f, cx + 16.0f, cy - 6.0f};
			canvas.Polyline(tick, 3, 3.0f, Shell_Highlight(canvas));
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


void ShellScreenClass::Checkbox(ShellCanvasClass & canvas, float x, float y, float w, char const * label, bool on, int id, int arg, bool enabled, float pitch)
{
	bool hover = enabled && Is_Hover(id, arg);
	if (!enabled) {
		Shell_Quiet_Ground(canvas, x, y, 44.0f, 44.0f);
	} else {
		canvas.Fill(x, y, 44.0f, 44.0f, on ? SHELL_WHITE : (hover ? SHELL_MUTED : SHELL_RULE2));
	}
	if (on) {
		float tick[] = {x + 9.0f, y + 23.0f, x + 19.0f, y + 33.0f, x + 36.0f, y + 11.0f};
		canvas.Polyline(tick, 3, 5.0f, enabled ? SHELL_BLACK : SHELL_MUTED);
	}
	canvas.Text(x + 68.0f, y + 4.0f, label, SHELL_FONT_BODY, 28.0f, !enabled ? SHELL_RULE2 : (hover ? SHELL_WHITE : SHELL_SOFT));
	if (enabled) {
		float const hith = std::min(pitch, 64.0f);
		Hit(x - 8.0f, y + 22.0f - hith / 2.0f, w, hith, id, arg, SHELL_HIT_CHECK | (on ? SHELL_HIT_STATE_ON : 0));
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


float ShellScreenClass::Fit_Line(ShellCanvasClass & canvas, float x, float y, float room, char const * text, ShellFontType font, float size, unsigned rgb,
	ShellAlignType align, float tracking, bool digits)
{
	if (text == nullptr || *text == '\0') return(0.0f);
	if (ShellSkin::SkinType const * skin = canvas.Get_Skin()) {
		// On the holotable a line is never cut: it shrinks to its floor, then scrolls in its room (decision 31).
		int alpha = 255;
		skin->Map(ShellSkin::TEXT, rgb, alpha);
		float const left = align == SHELL_ALIGN_RIGHT ? x - room : (align == SHELL_ALIGN_CENTER ? x - room / 2.0f : x);
		return(PageMarquees.Line(canvas, left, y, room, text, font, size, std::min(size, HoloText::FLOOR_NAME), rgb, tracking, align, alpha, digits));
	}
	std::string const fitted = Fit(canvas, text, font, size, room, tracking);
	return(canvas.Text(x, y, fitted.c_str(), font, size, rgb, align, tracking));
}


float ShellScreenClass::Digits(ShellCanvasClass & canvas, float x, float y, char const * text, ShellFontType font, float size, unsigned rgb,
	ShellAlignType align, float tracking)
{
	if (text == nullptr || *text == '\0') return(0.0f);
	if (Holo_Drawing(canvas)) {
		// The canvas's skin maps the colour, as it does for Text.
		return(Holo_Number(canvas, x, y, text, font, size, rgb, align, tracking));
	}
	return(canvas.Text(x, y, text, font, size, rgb, align, tracking));
}


float ShellScreenClass::Fit_Field(ShellCanvasClass & canvas, float x, float y, float room, char const * text, ShellFontType font, float size, unsigned rgb)
{
	if (text == nullptr || *text == '\0') return(0.0f);
	if (!Holo_Drawing(canvas)) {
		std::string const fitted = Fit(canvas, text, font, size, room);
		return(canvas.Text(x, y, fitted.c_str(), font, size, rgb));
	}
	float shown = size;
	float width = canvas.Measure(text, font, shown);
	if (width > room && width > 0.0f) {
		shown = std::max(std::min(size, HoloText::FLOOR_NAME), size * room / width);
		width = canvas.Measure(text, font, shown);
	}
	// A smaller size keeps the line's middle where it was.
	float const top = y + (size - shown) / 2.0f;
	if (width <= room) {
		return(canvas.Text(x, top, text, font, shown, rgb));
	}
	canvas.Set_Clip(x, y - size, room, size * 3.0f);
	canvas.Text(x + room - width, top, text, font, shown, rgb);
	canvas.Clear_Clip();
	return(room);
}


float ShellScreenClass::Marquee(ShellCanvasClass & canvas, float x, float y, float w, char const * text, ShellFontType font, float size, unsigned rgb, float tracking)
{
	if (text == nullptr || *text == '\0') return(0.0f);
	if (canvas.Get_Skin() != nullptr) {
		// On the holotable: shrink to the floor, then scroll on the holotable's clock in a sprite (decision 31).
		return(Fit_Line(canvas, x, y, w, text, font, size, rgb, SHELL_ALIGN_LEFT, tracking));
	}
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


bool ShellScreenClass::Owns_Global_Key(int key) const
{
	return(ScreenCapLogic::Shell_Owns_Global_Key(Text_Active(), false, key, VK_F1, VK_F24));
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


