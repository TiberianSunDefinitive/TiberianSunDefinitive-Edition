/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The skeleton every v2 screen and dialog is built on: input routing, hit testing, the shared
// widgets, and the present. A screen fills the 3840 x 2160 design space; a dialog sizes its
// own box and is drawn over whatever was on screen when it opened, a running game included.

#pragma once

#include "shelldraw.h"
#include "shelltip.h"

#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>


#define SHELL_DOT "\xC2\xB7"
#define SHELL_EN_DASH "\xE2\x80\x93"
#define SHELL_ELLIPSIS "\xE2\x80\xA6"
#define SHELL_LCHEVRON "\xE2\x80\xB9"
#define SHELL_RCHEVRON "\xE2\x80\xBA"
#define SHELL_TIMES "\xC3\x97"

float const SHELL_MARGIN = 160.0f;
float const SHELL_CONTENT_W = 3520.0f;
float const SHELL_TITLE_Y = 254.0f;
float const SHELL_BODY_Y = 340.0f;
float const SHELL_FOOT_Y = 1940.0f;
float const SHELL_FOOT_H = 112.0f;
float const SHELL_CYCLER_ARROW = 72.0f;

// The hit over the EVA or CABAL logo in the header, which every screen takes in charge itself:
// a click makes the logo speak. Its arg is 1 for CABAL and 0 for EVA.
int const SHELL_LOGO_HIT = -100;
int const SHELL_DROPDOWN_DISMISS_HIT = -200;
int const SHELL_DROPDOWN_PANEL_HIT = -201;
int const SHELL_DROPDOWN_ITEM_HIT = -202;
int const SHELL_DROPDOWN_SCROLL_HIT = -203;

// What a hit carries beyond its id, marking how a click on it is treated.
enum ShellHitFlagType {
	SHELL_HIT_PLAIN = 0,
	SHELL_HIT_DRAG = 1,
	SHELL_HIT_CYCLE = 2,
	SHELL_HIT_TOGGLE = 4,
	SHELL_HIT_CHECK = 8,
	SHELL_HIT_STATE_ON = 16,
	SHELL_HIT_BUTTON = 32,
	SHELL_HIT_BACK = 64,
	SHELL_HIT_DROPDOWN = 128
};
using ShellHitFlags = ShellHitFlagType;

enum ShellSfx {
	SHELL_SFX_SELECT = 0,
	SHELL_SFX_ROLLOVER,
	SHELL_SFX_BACK,
	SHELL_SFX_TOGGLE,
	SHELL_SFX_COUNT
};

// Plays a front-end shell UI sound (preferring ui_*.wav from EXPAND99, falling back to Rule vocs).
void Shell_Play_Sound(ShellSfx sfx, int freq_permille = 1000);

struct ShellHitType
{
	float X;
	float Y;
	float W;
	float H;
	int Id;
	int Arg;
	int Flags;
};

// Small status symbols drawn in vector form, so they stay sharp at any resolution.
enum ShellIconType {
	SHELL_ICON_NONE,
	SHELL_ICON_ONLINE,		// A ring with a tick: connected and working.
	SHELL_ICON_BUSY,		// A turning arc: connecting or waiting on the network.
	SHELL_ICON_OFFLINE,		// A ring with a cross: not connected.
	SHELL_ICON_WARNING,		// A triangle with a bar: needs the player's attention.
	SHELL_ICON_HOST,		// A star: the player who runs the game.
	SHELL_ICON_READY,		// A filled disc with a tick.
	SHELL_ICON_WAITING,		// An open ring: not ready yet.
	SHELL_ICON_LOCK,		// A padlock: needs a password.
	SHELL_ICON_COMPUTER,	// A square face: a computer player.
	SHELL_ICON_EDIT,		// A pencil: this can be changed.
	SHELL_ICON_SHIELD,		// A shield: staff of the service.
	SHELL_ICON_PERSON,		// A head and shoulders: a player.
	SHELL_ICON_SETTINGS,	// A cog: settings.
};

// A hover tip: text that appears beside the mouse once it has rested on the area for a moment.
// Descriptions live here rather than as lines of text on the screen.
struct ShellTipType
{
	float X;
	float Y;
	float W;
	float H;
	std::string Text;
};


namespace ShellDropdown {

struct OptionType {
	int Value = 0;
	std::string Label;
	unsigned Swatch = 0xFFFFFFFF;
	bool Disabled = false;
};

struct LayoutType {
	float X = 0.0f;
	float Y = 0.0f;
	float W = 0.0f;
	float H = 0.0f;
	float RowH = 48.0f;
	float Pad = 6.0f;
	bool Upward = false;
	int VisibleRows = 0;
	int MaxScroll = 0;
	int Scroll = 0;
	bool HasScrollbar = false;
	float ScrollbarX = 0.0f;
	float ScrollbarW = 24.0f;
	float ThumbY = 0.0f;
	float ThumbH = 0.0f;
};

inline int Clamp_Scroll(int scroll, int item_count, int visible_rows)
{
	int const max_scroll = std::max(0, item_count - std::max(1, visible_rows));
	return(std::clamp(scroll, 0, max_scroll));
}

inline LayoutType Compute_Layout(
	float trigger_x, float trigger_y, float trigger_w, float trigger_h,
	int item_count, int scroll,
	float viewport_w = (float)SHELL_DESIGN_WIDTH,
	float viewport_h = (float)SHELL_DESIGN_HEIGHT)
{
	LayoutType out;
	if (item_count <= 0) {
		return(out);
	}
	float const margin = 24.0f;
	float const gap = 4.0f;
	out.Pad = 6.0f;
	out.RowH = std::clamp(trigger_h * 0.85f, 44.0f, 52.0f);
	float const desired_w = std::max(trigger_w, 260.0f);
	out.W = std::min(desired_w, std::max(120.0f, viewport_w - margin * 2.0f));
	out.X = std::clamp(trigger_x, margin, std::max(margin, viewport_w - margin - out.W));

	float const full_h = out.Pad * 2.0f + item_count * out.RowH;
	float const avail_below = std::max(0.0f, (viewport_h - margin) - (trigger_y + trigger_h + gap));
	float const avail_above = std::max(0.0f, (trigger_y - gap) - margin);

	if (full_h <= avail_below) {
		out.Upward = false;
	} else if (avail_above > avail_below) {
		out.Upward = true;
	} else {
		out.Upward = false;
	}

	float const avail_h = out.Upward ? avail_above : avail_below;
	int const max_rows = std::max(1, (int)std::floor((avail_h - out.Pad * 2.0f) / out.RowH));
	out.VisibleRows = std::min(item_count, max_rows);
	out.H = std::min(std::max(out.Pad * 2.0f + out.RowH, out.Pad * 2.0f + out.VisibleRows * out.RowH),
		std::max(out.Pad * 2.0f + out.RowH, viewport_h - margin * 2.0f));

	if (out.Upward) {
		out.Y = std::clamp(trigger_y - gap - out.H, margin, std::max(margin, viewport_h - margin - out.H));
	} else {
		out.Y = std::clamp(trigger_y + trigger_h + gap, margin, std::max(margin, viewport_h - margin - out.H));
	}

	out.MaxScroll = std::max(0, item_count - out.VisibleRows);
	out.Scroll = Clamp_Scroll(scroll, item_count, out.VisibleRows);
	out.HasScrollbar = (out.MaxScroll > 0);
	out.ScrollbarW = out.HasScrollbar ? 24.0f : 0.0f;
	out.ScrollbarX = out.X + out.W - out.Pad - out.ScrollbarW;
	if (out.HasScrollbar) {
		float const track_y = out.Y + out.Pad;
		float const track_h = std::max(1.0f, out.H - out.Pad * 2.0f);
		out.ThumbH = std::max(28.0f, track_h * out.VisibleRows / (float)item_count);
		float const range = std::max(0.0f, track_h - out.ThumbH);
		float const frac = out.MaxScroll > 0 ? out.Scroll / (float)out.MaxScroll : 0.0f;
		out.ThumbY = track_y + range * std::clamp(frac, 0.0f, 1.0f);
	}
	return(out);
}

inline int Scroll_To_Ensure_Visible(int scroll, int selected_index, int item_count, int visible_rows)
{
	int s = Clamp_Scroll(scroll, item_count, visible_rows);
	if (selected_index >= 0 && selected_index < item_count) {
		if (selected_index < s) {
			s = selected_index;
		} else if (selected_index >= s + visible_rows) {
			s = selected_index - visible_rows + 1;
		}
	}
	return(Clamp_Scroll(s, item_count, visible_rows));
}

template <typename NameFn, typename SwatchFn>
inline std::vector<OptionType> Build_Color_Options(
	bool include_random,
	int random_value,
	int color_offset,
	int color_count,
	unsigned taken_mask,
	int current_value,
	NameFn && name_fn,
	SwatchFn && swatch_fn)
{
	std::vector<OptionType> options;
	options.reserve((size_t)color_count + (include_random ? 1 : 0));
	if (include_random) {
		options.push_back({random_value, name_fn(-1), 0xFFFFFFFF, false});
	}
	for (int c = 0; c < color_count; ++c) {
		int const val = c + color_offset;
		bool const taken = ((taken_mask & (1u << c)) != 0u) && (val != current_value);
		options.push_back({val, name_fn(c), swatch_fn(c), taken});
	}
	return(options);
}

} // namespace ShellDropdown


// Builds the full house-color dropdown option list with optional Random entry and taken mask.
std::vector<ShellDropdown::OptionType> Shell_Color_Dropdown_Options(
	bool include_random,
	int random_value,
	int color_offset,
	unsigned taken_mask,
	int current_value);

unsigned const SHELL_TIP_DELAY = 400;		// Milliseconds the mouse rests on an area before its tip shows.

struct ShellTileType
{
	char const * Code;
	std::string Value;
	unsigned Background;
	unsigned Ink;
	int Icon = SHELL_ICON_NONE;
	int Hit = -1;				// The hit to register over the tile, or -1 for none.
};

unsigned Shell_Colorref_To_RGB(COLORREF color);
std::string Shell_Upper(char const * text);
std::string Shell_From_Ansi(char const * text);
std::vector<std::string> Shell_Wrap(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float width);

// Can the v2 dialogs be drawn right now? Before the display and fonts are up they cannot.
bool Shell_Dialogs_Available(void);


class ShellScreenClass
{
	public:
		ShellScreenClass(void);
		virtual ~ShellScreenClass(void) {}

		int Run(void);
		void Show_Once(void);

		// How bright the battlefield behind the screen is, 0 to 1; 0 when it is not shown.
		float Backdrop_Brightness(void) const {return(Backdrop ? (255 - BackdropDarkness) / 255.0f : 0.0f);}

		// Bounding box of a backdrop modal dialog in frame pixels; false for full-screen screens.
		bool Modal_Backdrop_Rect(int & x, int & y, int & w, int & h) const;

		// Test only (-SHELLSHOT=): draws the screen as it stands into a 32-bit BMP of the given size.
		bool Snapshot(char const * path, int width, int height);

		// For a screen driven from a loop that is not its own.
		void Begin(void);
		int Step(void);
		void End(void);

	protected:
		virtual void Render(ShellCanvasClass & canvas) = 0;
		virtual int Click(int id, int arg, int direction) = 0;
		virtual int Key(int code, int key) {return(-1);}
		virtual void Drag(int id, int arg, float fraction) {}
		virtual void Release(int id, int arg) {}
		virtual void Wheel(int id, int arg, int steps) {}
		virtual void Select_Dropdown(int id, int arg, int value) {(void)id; (void)arg; (void)value;}
		virtual bool Tick(DWORD now) {return(false);}

		// A result the screen reaches on its own, without input; -1 while there is none.
		virtual int Poll(void) {return(-1);}

		// The result to hand back if the game ends while the screen is up.
		virtual int Abandoned(void) {return(0);}

		// A dialog box overrides these to size and center itself instead of filling the screen.
		virtual float Box_Width(void) const {return(0.0f);}
		virtual float Box_Height(void) const {return(0.0f);}

		void Use_Backdrop(int darkness) {Backdrop = true; BackdropDarkness = darkness;}

		void Hit(float x, float y, float w, float h, int id, int arg = 0, int flags = SHELL_HIT_PLAIN);

		// Registers a hover tip over an area, during Render; an empty text registers nothing.
		void Tip(float x, float y, float w, float h, char const * text);
		bool Is_Hover(int id, int arg) const {return(HoverId == id && HoverArg == arg);}
		bool Is_Hover_Id(int id) const {return(HoverId == id);}

		void Header(ShellCanvasClass & canvas, char const * title, char const * code, std::vector<ShellTileType> const & tiles);
		void Panel(ShellCanvasClass & canvas, float x, float y, float w, float h);
		float Panel_Head(ShellCanvasClass & canvas, float x, float y, float w, char const * code, char const * title, unsigned bar);
		void Button(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * label, int id, int arg, bool primary, bool enabled = true);
		void Slider(ShellCanvasClass & canvas, float x, float y, float w, float fraction, int id, int arg, bool enabled = true);
		void Toggle(ShellCanvasClass & canvas, float x, float y, bool on, int id, int arg, bool enabled = true);
		void Cycler(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg, bool enabled = true, unsigned swatch = 0xFFFFFFFF);
		// The same for tight seat tables: narrower arrows and smaller type, the same clicks and wheel.
		void Compact_Cycler(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg, bool enabled = true, unsigned swatch = 0xFFFFFFFF);
		// Closed dropdown trigger matching Cycler/Compact_Cycler with chevron and optional color swatch.
		void Dropdown(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg = 0, bool enabled = true, unsigned swatch = 0xFFFFFFFF);
		void Open_Dropdown(int id, int arg, int selected, std::vector<ShellDropdown::OptionType> options);
		void Close_Dropdown(void);
		bool Dropdown_Open(void) const {return(DropdownState.Open);}
		bool Dropdown_Open(int id, int arg) const {return(DropdownState.Open && DropdownState.TriggerId == id && DropdownState.TriggerArg == arg);}
		void Checkbox(ShellCanvasClass & canvas, float x, float y, float w, char const * label, bool on, int id, int arg, bool enabled = true);
		std::string Fit(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float width, float tracking = 0.0f);

		// Draws a status symbol centred on cx, cy, with r its radius in design units.
		void Icon(ShellCanvasClass & canvas, int icon, float cx, float cy, float r, unsigned rgb);

		// Draws text that may not fit its width: too long, it holds, scrolls right to left to
		// its end, holds again and starts over. Returns the width the text takes on screen.
		float Marquee(ShellCanvasClass & canvas, float x, float y, float w, char const * text, ShellFontType font, float size, unsigned rgb, float tracking = 0.0f);

		// Does a text field have the keyboard, so held letters and backspace repeat?
		virtual bool Text_Active(void) const {return(false);}

		// Does the header speak for Nod, so CABAL stands in for EVA?
		virtual bool Header_Nod(void) const {return(false);}
		void Redraw(void);

		bool Dirty;
		float MouseX;
		float MouseY;

		// The mouse button (VK_LBUTTON or VK_RBUTTON) behind the Click being handled.
		int ClickButton = VK_LBUTTON;

	private:
		void Layout(void);
		void Capture_Backdrop(void);
		bool Pump(void);
		bool Repeats(int code) const;
		ShellHitType const * Find_Hit(float x, float y) const;
		ShellTipType const * Find_Tip(float x, float y) const;
		void Draw_Tip(ShellCanvasClass & canvas);
		void Draw_Dropdown(ShellCanvasClass & canvas);
		void Set_Dropdown_Scroll_Fraction(float fraction);
		void Step_Dropdown_Scroll(int steps);
		void Accept_Dropdown_Item(int index);

		struct DropdownStateType {
			bool Open = false;
			int TriggerId = -1;
			int TriggerArg = 0;
			int SelectedValue = 0;
			int Scroll = 0;
			float AnchorX = 0.0f;
			float AnchorY = 0.0f;
			float AnchorW = 0.0f;
			float AnchorH = 0.0f;
			std::vector<ShellDropdown::OptionType> Options;
		} DropdownState;

		int ScreenWidth;
		int ScreenHeight;
		float Scale;
		float OffX;
		float OffY;
		ShellCanvasClass Canvas;
		std::vector<uint16_t> Frame16;
		std::vector<ShellHitType> Hits;
		std::vector<ShellTipType> Tips;
		ShellTip::HoverState TipHover;	// The tip the mouse rests on, and whether it shows.
		int HoverId;
		int HoverArg;
		bool Dragging;
		int DragId;
		int DragArg;
		float DragX;
		float DragY;
		float DragW;
		float DragH;
		bool DragVertical;

		std::vector<uint16_t> Clean16;
		DWORD LastPresent;
		bool Animating;
		DWORD LastAnimate;
		int RepeatCode;
		int RepeatKey;
		DWORD RepeatNext;

		bool Backdrop;
		int BackdropDarkness;
		std::vector<uint32_t> BackPixels;
		int BackWidth;
		int BackHeight;
		bool HoverPrimed;
		DWORD LastHoverSfx;
		DWORD LastDragSfx;
		float LastDragFraction;
};

// Marks the start of a change between screens, and reports how long the next screen took to
// show its first frame, so a slow change shows up in the debug log with its cause.
void Shell_Mark_Transition(char const * label);

// Test only: -SHELLSHOT=<folder> opens the skirmish setup, saves pictures of it and quits.
void Shell_Shot_Request(char const * folder);
char const * Shell_Shot_Folder(void);
void Shell_Transition_Shown(char const * screen);

// While a v2 screen is up over a running game, the GPU's weather and shroud overlays must not
// tint it: these report the rectangles (x, y, width, height in frame pixels) to leave out of
// them, and how bright the overlays should be over the dimmed battlefield behind the screen.
int Shell_Get_Overlay_Exclusions(int * rects, int max);
float Shell_Get_Backdrop_Brightness(void);
bool Shell_Screen_Is_Open(void);


namespace SkirmishStartRules {

struct TeamCheckInput {
	bool Observing;
	int TotalPlayers;
	int MinPlayers;
	int MaxPlayers;
	int MapMaxPlayers;
	int MapPlayerCount;
	bool MapOfferedByMode;
	bool FixedTeams;
	bool AnyUnassignedTeam;
	unsigned TeamMaskExcludingNone;
	char const * ModeNameUpper;
};

// Pure validation matching SkirmishScreenClass::Start_Game (solo total==1 permitted when !Observing).
inline std::string Validate(TeamCheckInput const & in)
{
	char refusal[96] = {};
	std::string const mode = in.ModeNameUpper != nullptr ? in.ModeNameUpper : "";
	if (in.Observing && in.TotalPlayers < 2) {
		snprintf(refusal, sizeof(refusal), "OBSERVING NEEDS TWO COMPUTER PLAYERS");
	} else if (in.TotalPlayers < 1) {
		snprintf(refusal, sizeof(refusal), "%s NEEDS %d PLAYERS", mode.c_str(), 1);
	} else if (in.TotalPlayers > in.MaxPlayers) {
		snprintf(refusal, sizeof(refusal), "%s SEATS %d \xE2\x80\x93 CLOSE %d", mode.c_str(), in.MaxPlayers, in.TotalPlayers - in.MaxPlayers);
	} else if (in.MapMaxPlayers > 0 && in.MapPlayerCount > in.MapMaxPlayers) {
		snprintf(refusal, sizeof(refusal), "%s IS PLAYED ON MAPS FOR %d OR FEWER", mode.c_str(), in.MapMaxPlayers);
	} else if (!in.MapOfferedByMode) {
		snprintf(refusal, sizeof(refusal), "PICK ONE OF THE %s MAPS", mode.c_str());
	} else if (in.FixedTeams && in.TotalPlayers >= 2) {
		if (in.AnyUnassignedTeam) {
			snprintf(refusal, sizeof(refusal), "%s \xE2\x80\x93 PUT EVERY PLAYER ON A TEAM", mode.c_str());
		} else if ((in.TeamMaskExcludingNone & (in.TeamMaskExcludingNone - 1)) == 0) {
			snprintf(refusal, sizeof(refusal), "%s NEEDS TWO TEAMS", mode.c_str());
		}
	}
	return(std::string(refusal));
}

struct SideCycleInput {
	bool IsHuman = false;
	bool Observing = false;
	int Side = -1;
	int Team = 0;
	int ForcedSide = -1;
	int Direction = 1;
	int OpenPlayingSlots = 0;
	int MapMaxPlayers = 0;
	bool ExtraObserverSeatOpen = false;
	int ExtraObserverSeatNumber = 0;
	std::vector<int> Houses;
};

struct SideCycleResult {
	bool Changed = false;
	bool Observing = false;
	int Side = -1;
	int Team = 0;
	bool LeftObserver = false;
	std::string Error;
};

// Pure seat side-cycling transition: only a human seat can enter or leave Observer,
// so AI bot side changes never touch Observing or run the human return-to-play checks.
inline SideCycleResult Apply_Side_Cycle(SideCycleInput const & in)
{
	SideCycleResult out;
	out.Observing = in.Observing;
	out.Side = in.Side;
	out.Team = in.Team;

	if (in.ForcedSide >= 0 && !in.IsHuman) {
		return(out);
	}

	int const OBSERVE = -3;
	std::vector<int> choices;
	if (in.ForcedSide >= 0) {
		choices.push_back(in.ForcedSide);
	} else {
		if (!in.IsHuman) {
			choices.push_back(-1);
		}
		choices.insert(choices.end(), in.Houses.begin(), in.Houses.end());
	}
	if (in.IsHuman) {
		choices.push_back(OBSERVE);
	}
	if (choices.empty()) {
		return(out);
	}

	int const current = (in.IsHuman && in.Observing) ? OBSERVE : in.Side;
	int at = 0;
	for (int i = 0; i < (int)choices.size(); i++) {
		if (choices[i] == current) {
			at = i;
			break;
		}
	}
	int const count = (int)choices.size();
	at = ((at + in.Direction) % count + count) % count;

	if (choices[at] == OBSERVE) {
		out.Changed = true;
		out.Observing = true;
		out.Team = 0;
		return(out);
	}

	if (in.IsHuman && in.Observing) {
		// Back in play: the seat needs room on the map and the observer-only extra seat closed first.
		if (in.ExtraObserverSeatOpen) {
			char text[48];
			snprintf(text, sizeof(text), "CLOSE SEAT %02d TO PLAY", in.ExtraObserverSeatNumber);
			out.Error = text;
			return(out);
		}
		if (in.OpenPlayingSlots + 1 > in.MapMaxPlayers) {
			out.Error = "THE MAP IS FULL " SHELL_EN_DASH " CLOSE A SEAT TO PLAY";
			return(out);
		}
		out.Observing = false;
		out.LeftObserver = true;
	}

	if (in.ForcedSide < 0) {
		out.Side = choices[at];
	}
	out.Changed = true;
	return(out);
}

} // namespace SkirmishStartRules
