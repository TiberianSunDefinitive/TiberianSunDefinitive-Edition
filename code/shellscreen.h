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
#include "shellholo.h"
#include "shellskin.h"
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
// A page's row of tabs starts at SHELL_BODY_Y and has this height; the buttons in its foot are this wide.
float const SHELL_TAB_H = 96.0f;
float const SHELL_BACK_W = 440.0f;
float const SHELL_MAIN_W = 560.0f;
float const SHELL_SECOND_W = 400.0f;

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
	SHELL_SFX_TAB,
	SHELL_SFX_QUEUE_ADD,
	SHELL_SFX_QUEUE_CANCEL,
	SHELL_SFX_ZOOM_TICK,
	SHELL_SFX_RADAR_SCAN,
	SHELL_SFX_BEACON,
	SHELL_SFX_ALERT,
	SHELL_SFX_CHAT_TEAM,
	SHELL_SFX_CHAT_PRIV,
	SHELL_SFX_CHAT_SYS,
	SHELL_SFX_HOLO_SWEEP,
	SHELL_SFX_COUNT
};

// Plays a front-end shell UI sound (preferring ui_*.wav from EXPAND98/99, falling back to Rule vocs).
void Shell_Play_Sound(ShellSfx sfx, int freq_permille = 1000);
// Keeps the subtle holotable projector hum alive only while on a HoloShell screen outside matches.
void Shell_Update_Holo_Hum(bool active);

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
// A mission's name without the side and number Firestorm's missions carry in front ("GDI 01:").
std::string Shell_Mission_Name(std::string const & name);
// A day in the short form of the player's Windows settings. Empty if it cannot be written.
std::string Shell_Short_Date(SYSTEMTIME const & time);
// The same for a stored "2026-12-29 18:05"; a text that is no date comes back as it is.
std::string Shell_Short_Date(std::string const & stamp);
std::vector<std::string> Shell_Wrap(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float width);

// The mark of a focused or selected row, tile, button or tab (queue/w2/holopages-2520.md, item 9): the one place
// it is drawn, on every screen, the main menu and the tour included, so that another style is a change here alone.
// The flat shell (no skin, the default palette): a solid block of White with dark Ink and InkSoft on it. The holotable
// (a skinned page, or a palette from Holo_Focus_Palette; queue/w2/holoshell-2500-r6.md, decision 32, the owner's
// style A): the row ground mixed about 16 % toward the scheme's accent, an accent bar on the left edge (action: along
// the bottom, for a call to action), the label in the scheme's white, codes, key caps and small values in the accent.
// It draws the mark over x, y, w, h and returns what to draw on it.
struct ShellFocusPaletteType {
	unsigned White = SHELL_WHITE;
	unsigned Ink = SHELL_BLACK;
	unsigned InkSoft = SHELL_RULE;
	// The holotable's own screens (the menu, the tour) draw unskinned in the scheme's colours: Holo_Focus_Palette.
	bool Holo = false;
	unsigned Ground = SHELL_BLACK;
	int GroundAlpha = 255;
	unsigned Signal = SHELL_GREEN;
	unsigned WashInk = SHELL_GREEN;
	int WashAlpha = ShellSkin::FOCUS_TINT_ALPHA;
	unsigned Soft = SHELL_SOFT;
	unsigned Border = SHELL_RULE2;
};
struct ShellFocusInkType {
	unsigned Ink;			// text and marks on it (the label)
	unsigned InkSoft;		// secondary text on it
	unsigned Border;		// a border drawn round it
	unsigned Accent = SHELL_BLACK;	// its code, key cap and small value (flat: Ink)
	float BarX = 0.0f;		// the accent bar on the holotable (none: BarW 0)
	float BarY = 0.0f;
	float BarW = 0.0f;
	float BarH = 0.0f;
};
ShellFocusInkType Shell_Focus(ShellCanvasClass & canvas, float x, float y, float w, float h, ShellFocusPaletteType const & pal = ShellFocusPaletteType(),
	bool action = false);
// A border round a focus mark: the frame in the mark's Border, with the holotable's accent bar drawn again over it.
void Shell_Focus_Frame(ShellCanvasClass & canvas, float x, float y, float w, float h, float thickness, ShellFocusInkType const & mark);
// The focus palette of a holotable scheme (Holo_Palette), for the screens that draw in its colours.
inline ShellFocusPaletteType Holo_Focus_Palette(HoloPaletteType const & pal)
{
	ShellFocusPaletteType out;
	out.White = pal.White;
	out.Ink = pal.Ink;
	out.InkSoft = pal.InkSoft;
	out.Holo = true;
	out.Ground = pal.RowBg;
	out.GroundAlpha = pal.RowBgAlpha;
	out.Signal = pal.Signal;
	out.WashInk = pal.WashInk;
	out.WashAlpha = pal.WashAlpha;
	out.Soft = pal.Soft;
	out.Border = pal.Rule2;
	return(out);
}

// On the holotable a panel's own fill is see-through: a window over a page (a prompt, a list window) stands on the
// lists' popup fill so the page under it does not show through. Draws nothing on a flat page.
void Shell_Modal_Backing(ShellCanvasClass & canvas, float x, float y, float w, float h);
// The window a full page stands in while a match is behind it. It holds the page's logo and its build number.
void Shell_Match_Frame(ShellCanvasClass & canvas);

// The pages' open look (queue/w2/wave-3600.md, unbox-3608): nothing is outlined; translucent grounds hold a group
// together, and one faint line parts the rows of a list or group.
int const SHELL_QUIET_REST = ShellSkin::QUIET_REST;
int const SHELL_QUIET_HOVER = ShellSkin::QUIET_HOVER;
// The grounds: a group's or list's, and a control's on top of it.
void Shell_Open_Ground(ShellCanvasClass & canvas, float x, float y, float w, float h);
void Shell_Quiet_Ground(ShellCanvasClass & canvas, float x, float y, float w, float h, bool hover = false);
unsigned Shell_Highlight(ShellCanvasClass const & canvas);
// A text entry's ground: there at rest, with the accent bar while typed in.
void Shell_Entry_Ground(ShellCanvasClass & canvas, float x, float y, float w, float h, bool editing, bool hover);
// The solid ground of a list or tip over the page, lighter than the page so that it stands off without an outline.
void Shell_Popup_Ground(ShellCanvasClass & canvas, float x, float y, float w, float h);
// A player's colour as text on that ground, lightened if it is too dark to read there.
unsigned Shell_Popup_Ink(ShellCanvasClass & canvas, unsigned color);
// The accent bar at the left edge of a control the keyboard is on.
void Shell_Key_Bar(ShellCanvasClass & canvas, float x, float y, float h);
// The line between two rows of a list or group.
void Shell_Row_Rule(ShellCanvasClass & canvas, float x, float y, float w);
// A tab of a row of tabs: the focus mark when on, otherwise a control's ground.
ShellFocusInkType Shell_Open_Tab(ShellCanvasClass & canvas, float x, float y, float w, float h, bool on, bool hover);
// One cell of a list whose rows stand gap apart, as part of one column: the ground (or the focus mark) runs to the
// middle of the gaps beside it. y and h are the row's own.
ShellFocusInkType Shell_Open_Cell(ShellCanvasClass & canvas, float x, float y, float w, float h, float gap, bool first, bool last, bool focus, bool hover);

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
		bool Is_Taking_Text(void) const {return(Text_Active());}
		bool Is_Ingame_Modal(void) const {return(IngameModal);}

		// Bounding box of a backdrop modal dialog in frame pixels; false for full-screen screens.
		// Where a backdrop screen covers the frame (in surface pixels); false when it fills the whole frame.
		virtual bool Modal_Backdrop_Rect(int & x, int & y, int & w, int & h) const;
		bool Design_Rect_To_Backdrop(float dx, float dy, float dw, float dh, int & x, int & y, int & w, int & h) const;

		// Test only (-SHELLSHOT=): draws the screen as it stands into a 32-bit BMP of the given size; with tip, also
		// that hover tip as it shows with the mouse resting in the middle of its area.
		bool Snapshot(char const * path, int width, int height, char const * tip = nullptr);

		// Test only (HoloShot, a page on the holotable): passes at the frozen holotable clock (the page drawn again on
		// each when page is set); returns the milliseconds a pass took. Holo_Shot_Still then saves a still of the
		// screen as it stands. Shot_Hover puts the mouse over a hit, as Step would.
		double Holo_Shot_Passes(int passes, bool page = false);
		void Holo_Shot_Still(char const * folder, char const * name);
		// Test only (HoloShot, HoloShotSet=p2a; queue/w2/holopages-2520.md, part 2): the page opened on the holotable
		// (still p2_<page>_<scheme>_open), its pass times logged (steady, and with the page drawn again), then, when
		// second is given, the page in its secondary state (still p2_<page>_<scheme>_<state>), and closed. Stills only
		// at 1920x1080 and below; the times at any size.
		void Holo_Shot_Page(char const * folder, char const * page, char const * scheme, void (*second)(ShellScreenClass &, void *) = nullptr,
			void * context = nullptr, char const * state = nullptr);
		void Shot_Hover(int id, int arg) {HoverId = id; HoverArg = arg; Dirty = true;}
		// Test only (HoloShotSet=logos): the logo of the control id/arg part way through its turn, then at rest again.
		void Holo_Shot_Logo(char const * folder, char const * name, int id, int arg);
		// Test only (HoloShot): a window opened over the holotable menu as its modal layer, drawn once; then shoot takes
		// the menu's still (context, state) with it on top. Begin and End are the caller's.
		void Shot_Modal_Frame(void) {Dirty = true; Redraw_Holo(false);}
		// Test only (HoloShot): input given as the player gives it, through Step. The pointer is put on the middle of
		// the hit id/arg (the last drawn, as Step finds it) and the button pressed and released; a key is pressed and
		// released. Each returns the result Step gave (-1 while the screen goes on), or -2 when no such hit is drawn.
		int Shot_Click(int id, int arg, int button = VK_LBUTTON);
		int Shot_Key(int vk);
		int Shot_Text(char const * utf8);
		// The first hit drawn with any of these flags (SHELL_HIT_*), or nullptr.
		ShellHitType const * Shot_Find_Flags(int flags) const;
		bool Shot_Dropdown_Open(void) const {return(DropdownState.Open);}
		// Test only: the 16-bit surface as it stands (what a flat screen presents) to a 32-bit BMP.
		bool Shot_Surface(char const * path);

		// For a screen driven from a loop that is not its own.
		void Begin(void);
		int Step(void);
		void End(int result = -1);

		// A flat page drawn on the holotable outside the main menu (the campaign map and the briefing between missions,
		// queue/w2/wave-3000.md shellstyle-3001): once it is done, its last frame goes to the 16-bit surface and the
		// holotable is let go, as the menu does when a match starts. Nothing when the page is not on the holotable.
		void Leave_Holotable(void);

	protected:
		virtual void Render(ShellCanvasClass & canvas) = 0;
		virtual int Click(int id, int arg, int direction) = 0;
		virtual int Key(int code, int key) {return(-1);}
		virtual void Char(wchar_t ch) {(void)ch;}
		virtual bool Prepare_Click(int button, int & result) {(void)button; (void)result; return(true);}
		virtual void Sync_After_Input(void) {}
		virtual void Drag(int id, int arg, float fraction) {}
		virtual void Release(int id, int arg) {}
		virtual void Wheel(int id, int arg, int steps) {}
		// True when the control's own sound must be heard without the interface's click.
		virtual bool Quiet_Tick(int id, int arg) const {return(false);}
		virtual void Select_Dropdown(int id, int arg, int value) {(void)id; (void)arg; (void)value;}
		virtual bool Tick(DWORD now) {return(false);}

		// A result the screen reaches on its own, without input; -1 while there is none.
		virtual int Poll(void) {return(-1);}

		// Whether the screen goes on while the player is in another program, unseen and without input.
		virtual bool Runs_Unfocused(void) const {return(false);}

		// Whether a cloud backup may run under this screen.
		virtual bool Allows_Backup(void) const {return(true);}

		// The result to hand back if the game ends while the screen is up.
		virtual int Abandoned(void) {return(0);}

		// A dialog box overrides these to size and center itself instead of filling the screen.
		virtual float Box_Width(void) const {return(0.0f);}
		virtual float Box_Height(void) const {return(0.0f);}

		void Use_Backdrop(int darkness) {Backdrop = true; BackdropDarkness = darkness;}

		void Hit(float x, float y, float w, float h, int id, int arg = 0, int flags = SHELL_HIT_PLAIN);
		void Sync_Layout(void);
		ShellHitType const * Hit_At(float x, float y) const {return(Find_Hit(x, y));}

		// Registers a hover tip over an area, during Render; an empty text registers nothing.
		void Tip(float x, float y, float w, float h, char const * text);
		// For a window drawn over the page: the tips of the page under it no longer show.
		void Clear_Tips(void) {Tips.clear();}
		std::vector<ShellTipType> const & Page_Tips(void) const {return(Tips);}
		std::vector<ShellHitType> const & Page_Hits(void) const {return(Hits);}
		ShellTipType const * Find_Tip(float x, float y) const;
		// Test only: the pointer rests on a hit from the next Step on, as Shot_Click puts it there, without a click.
		bool Shot_Point(int id, int arg);
		// Where the tip's box of size w by h goes, inside bounds of bw by bh: beside the mouse unless a screen says otherwise.
		virtual void Place_Tip(ShellTipType const & tip, float w, float h, float bw, float bh, float & x, float & y) const;
		// The tip's lines as Draw_Tip wraps them, and the size of its box.
		static std::vector<std::string> Tip_Lines(ShellCanvasClass & canvas, char const * text, float & w, float & h);
		bool Is_Hover(int id, int arg) const {return(HoverId == id && HoverArg == arg);}
		bool Is_Hover_Id(int id) const {return(HoverId == id);}

		void Header(ShellCanvasClass & canvas, char const * title, char const * code, std::vector<ShellTileType> const & tiles);
		// The mission selection's header (menu stage 2, readings 65, 71, 97): the side's emblem in place of the game logo,
		// the title beside it on its middle, no EVA / CABAL tile; code (may be null) follows the title on its line.
		void Header_Emblem(ShellCanvasClass & canvas, char const * title, bool nod, char const * code, std::vector<ShellTileType> const & tiles);
		void Draw_Header_Emblem_Sprite(void);
		void Header_Backup_Note(ShellCanvasClass & canvas);
		float Header_Tiles_X(std::vector<ShellTileType> const & tiles) const;
		void Header_Tiles(ShellCanvasClass & canvas, std::vector<ShellTileType> const & tiles);
		void Panel(ShellCanvasClass & canvas, float x, float y, float w, float h);
		float Panel_Head(ShellCanvasClass & canvas, float x, float y, float w, char const * code, char const * title, unsigned bar);
		void Button(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * label, int id, int arg, bool primary, bool enabled = true, int icon = SHELL_ICON_NONE);
		void Slider(ShellCanvasClass & canvas, float x, float y, float w, float fraction, int id, int arg, bool enabled = true, float level = 0.0f);
		void Toggle(ShellCanvasClass & canvas, float x, float y, bool on, int id, int arg, bool enabled = true);
		void Cycler(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg, bool enabled = true, unsigned swatch = 0xFFFFFFFF, int logo = -1);
		// The same for tight seat tables: narrower arrows and smaller type, the same clicks and wheel.
		void Compact_Cycler(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg, bool enabled = true, unsigned swatch = 0xFFFFFFFF, int logo = -1);
		// Closed dropdown trigger matching Cycler/Compact_Cycler with chevron and optional color swatch.
		// A size of 0 takes the text size from the box.
		void Dropdown(ShellCanvasClass & canvas, float x, float y, float w, float h, char const * value, int id, int arg = 0, bool enabled = true, unsigned swatch = 0xFFFFFFFF, float size = 0.0f);
		void Open_Dropdown(int id, int arg, int selected, std::vector<ShellDropdown::OptionType> options);
		void Close_Dropdown(void);
		bool Dropdown_Open(void) const {return(DropdownState.Open);}
		bool Tip_Shown(void) const {return(TipHover.Shown);}
		bool Dropdown_Open(int id, int arg) const {return(DropdownState.Open && DropdownState.TriggerId == id && DropdownState.TriggerArg == arg);}
		// pitch is the distance to the next row; the click area never reaches into it.
		void Checkbox(ShellCanvasClass & canvas, float x, float y, float w, char const * label, bool on, int id, int arg, bool enabled = true, float pitch = 64.0f);
		std::string Fit(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float width, float tracking = 0.0f);
		// A line that may not fit its room. Flat: cut with an ellipsis (Fit) and drawn, as before. On the holotable
		// (a skinned canvas) it is never cut: it shrinks in 1-unit steps to the floor, then scrolls (decision 31).
		// x is the left of the room (the right with SHELL_ALIGN_RIGHT, the middle with SHELL_ALIGN_CENTER).
		float Fit_Line(ShellCanvasClass & canvas, float x, float y, float room, char const * text, ShellFontType font, float size, unsigned rgb,
			ShellAlignType align = SHELL_ALIGN_LEFT, float tracking = 0.0f, bool digits = false);
		// A number that ticks (a time, a countdown, a ping): on the holotable its digits sit in cells of one width
		// (Holo_Number), so it does not shift as it changes, and it fits as Fit_Line; flat it is drawn as before.
		float Digits(ShellCanvasClass & canvas, float x, float y, char const * text, ShellFontType font, float size, unsigned rgb,
			ShellAlignType align = SHELL_ALIGN_LEFT, float tracking = 0.0f);
		// A text field's contents, left aligned at x in room; returns the width drawn (where the caret goes). Flat: cut
		// with an ellipsis (Fit), as always. On the holotable never cut (queue/w2/holopages-2520.md, part 2): it shrinks
		// to its floor, and past that its end shows, the start running under the field's left edge, as typing goes on.
		float Fit_Field(ShellCanvasClass & canvas, float x, float y, float room, char const * text, ShellFontType font, float size, unsigned rgb);

		// Draws a status symbol centred on cx, cy, with r its radius in design units.
		void Icon(ShellCanvasClass & canvas, int icon, float cx, float cy, float r, unsigned rgb);

		// Draws text that may not fit its width: too long, it holds, scrolls right to left to
		// its end, holds again and starts over. Returns the width the text takes on screen.
		float Marquee(ShellCanvasClass & canvas, float x, float y, float w, char const * text, ShellFontType font, float size, unsigned rgb, float tracking = 0.0f);

		// Does a text field have the keyboard, so held letters and backspace repeat?
		virtual bool Text_Active(void) const {return(false);}

		// True when this screen claims key for its own handling, so global shortcuts like ScreenCapture leave it alone.
		virtual bool Owns_Global_Key(int key) const;

		// Does the header speak for Nod, so CABAL stands in for EVA?
		virtual bool Header_Nod(void) const {return(false);}
		void Redraw(void);
		void Redraw_Holo(bool present = true);

		// A screen drawn on the holotable (brief item 13): Render draws its page into the holotable's
		// page layer, Holo_Frame adds the dome and the other layers of a pass, and the pass is presented
		// on the GPU. The holotable keeps running from the screen before, and a dialog over it is its
		// modal layer. Holo_Page_Fade is the crossfade of the page drawn next (seconds).
		virtual bool Holo_Screen(void) const {return(HoloPage);}
		virtual bool Holo_Page_Shown(void) const {return(false);}
		virtual bool Holo_Back_Cover(int) const {return(true);}
		virtual void Holo_Frame(double dt);
		virtual double Holo_Page_Fade(void) {return(0.0);}
		void Transition_Tab(int from, int to);
		void Transition_Section(int from, int to);
		void Motion_Panel(float x, float y, float w, float h);
		// Puts part of the page over a match up again without drawing the page: opaque device pixels, width a row.
		void Refresh_Modal(uint32_t const * pixels, int x, int y, int width, int height);
		void Motion_Preview(HoloRectType rect, bool expanded);
		void Motion_Lift(HoloRectType rect) {Moving.Lifted = Screen_Panel(rect);}
		void Motion_Root(HoloAnim::Panel button) {Moving.Root = true; Moving.Origin = button;}
		void Motion_Continue(void) {NextDialog = true;}
		virtual int Navigation_Page(void) const {return(0);}
		virtual HoloRectType Navigation_Region(void) const
		{
			return {SHELL_MARGIN, SHELL_BODY_Y, SHELL_CONTENT_W, SHELL_FOOT_Y - SHELL_BODY_Y - 24.0f};
		}
		// One pass of a holotable screen; without force it waits 15 ms after the last unless the page changed.
		void Redraw_Holo_Screen(bool force, DWORD now = 0);

		// A flat page drawn on the holotable (queue/w2/holopages-2520.md). A page that calls Use_Holotable in its
		// constructor is a holotable screen while the holotable is available: its one Render draws into the
		// holotable's page layer through the skin of the menu's scheme (shellskin.h), over the lattice backdrop,
		// and the new page grows from the control that opens it.
		void Use_Holotable(void);
		void Use_MenuStudio_Skin(void);
		bool Holo_Page(void) const {return(HoloPage);}
		bool MenuStudio_Skinned(void) const {return(MenuStudioSkin);}
		// Follow the parent menu, or the local side for in-match windows in Auto.
		virtual ShellThemeMode Holo_Page_Theme(void) const;
		virtual bool Holo_Page_Nod(void) const;
		// Is the canvas being drawn on the holotable (a page's own branch, where the skin alone is not enough)?
		static bool Holo_Drawing(ShellCanvasClass const & canvas) {return(canvas.Get_Skin() != nullptr);}
		// The page's lines that scroll, each in a sprite of its own.
		HoloMarqueesClass PageMarquees;
		// The page's logos that turn while pointed at or selected.
		HoloLogosClass PageLogos;
		// The veil under a window opened over the page (canvas.Darken). On the holotable the lines that scroll on the
		// page so far are put on the page first, so the veil and the window cover them (a sprite sits over both).
		void Darken_Page(ShellCanvasClass & canvas, int alpha);

		bool Dirty;
		float MouseX;
		float MouseY;

		// The mouse button (VK_LBUTTON or VK_RBUTTON) behind the Click being handled.
		int ClickButton = VK_LBUTTON;

		// The bands beside the page, and above and below it, on a screen of another shape; in the
		// page's own units, so a ground can be laid from -Band_X() to the width plus Band_X().
		float Band_X(void) const {return(Scale > 0.0f && OffX > 0.0f ? OffX / Scale : 0.0f);}
		float Band_Y(void) const {return(Scale > 0.0f && OffY > 0.0f ? OffY / Scale : 0.0f);}

	private:
		void Layout(void);
		void Capture_Backdrop(void);
		bool Pump(void);
		bool Repeats(int code) const;
		ShellHitType const * Find_Hit(float x, float y) const;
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
		ShellCanvasClass SyncCanvas;
		std::vector<uint16_t> Frame16;
		std::vector<ShellHitType> Hits;
		std::vector<ShellTipType> Tips;
		ShellTip::HoverState TipHover;	// The tip the mouse rests on, and whether it shows.
		int HoverId;
		int HoverArg;
		bool ShotPointer = false;	// test only (Shot_Click): Step takes the pointer from ShotX/ShotY
		float ShotX = 0.0f;
		float ShotY = 0.0f;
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
		bool HoloModal;		// drawn as the holotable's modal layer (brief item 11), not as a 16-bit frame
		bool IngameModal = false;	// drawn as a true 32-bit BGRA8 GPU overlay over the dimmed 16-bit HUD/world
		bool HoloOwn;		// a holotable screen while it runs: the pass a dialog over it runs under it
		bool HoloPage = false;	// a flat page drawn on the holotable (Use_Holotable)
		HoloRectType NavigationOrigin;
		HoloAnim::Panel Dialog_Bounds(void) const;
		float PageShade = 0.0f;
		int NavigationPage = 0;
		HoloRectType LastPress;
		HoloRectType PopupOrigin;
		bool PopupVisible = false;
		ModalLayoutType Moving;
		HoloAnim::Navigation ModalMotion = HoloAnim::Navigation::None;
		HoloRectType DrawnPopup;
		bool AwaitPopup = false;
		bool NextDialog = false;
		HoloAnim::Panel Screen_Panel(HoloRectType rect) const;
		void Reset_Panels(void);
		void Prepare_Navigation(void);
		bool MenuStudioSkin = false;	// flat in-game overlay wearing MenuStudio skin (Use_MenuStudio_Skin)
		bool HeaderDrawn = false;
		std::string BackupShown;	// The backup note as the header last drew it.
		bool HeaderSpinEmblem = false;
		bool HeaderSpinNod = false;
		float HeaderSpinX = 0.0f;
		float HeaderSpinY = 0.0f;
		float HeaderSpinSize = 0.0f;
		ShellSkin::SkinType PageSkin;
		void (*HoloSavedPass)(void *);
		void * HoloSavedContext;
		int BackdropDarkness;
		std::vector<uint32_t> BackPixels;
		std::vector<uint16_t> Back16;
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
bool Shell_Takes_Input(void);
// True while the screen in front has a text field taking typed keys.
bool Shell_Text_Active(void);
void Shell_Push_Key(unsigned short key);
void Shell_Push_Char(wchar_t ch);
void Shell_Clear_Chars(void);
bool Shell_Handle_Input_Message(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);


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
	bool MayObserve = true;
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
	if (in.IsHuman && in.MayObserve) {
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
