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

// What a hit carries beyond its id, marking how a click on it is treated.
enum ShellHitFlagType {
	SHELL_HIT_PLAIN = 0,
	SHELL_HIT_DRAG = 1,
	SHELL_HIT_CYCLE = 2
};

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

		std::vector<uint32_t> GridPixels;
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
