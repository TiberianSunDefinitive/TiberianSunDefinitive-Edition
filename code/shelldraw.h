/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Vector drawing for the front-end shell. Everything is laid out in a 3840 x 2160 design
// space and rasterised at the display's own resolution, so a 4K display gets 4K art with
// no bitmap scaling.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

class Surface;

namespace Gdiplus {
	class Bitmap;
	class Graphics;
}

int const SHELL_DESIGN_WIDTH = 3840;
int const SHELL_DESIGN_HEIGHT = 2160;

// The v2 palette, as 0xRRGGBB.
unsigned const SHELL_BLACK = 0x050607;
unsigned const SHELL_PANEL = 0x0A0C0E;
unsigned const SHELL_PANEL2 = 0x14171B;
unsigned const SHELL_GRID = 0x101317;
unsigned const SHELL_RULE = 0x2A2E34;
unsigned const SHELL_RULE2 = 0x3A3F46;
unsigned const SHELL_MUTED = 0x8F98A3;
unsigned const SHELL_SOFT = 0xC4CAD1;
unsigned const SHELL_WHITE = 0xECEEF0;
unsigned const SHELL_GREEN = 0x3FBF7F;
unsigned const SHELL_AMBER = 0xE8A33D;
unsigned const SHELL_RED = 0xE0403A;
unsigned const SHELL_BLUE = 0x5B95F5;
unsigned const SHELL_TIBERIUM = 0x3FBF7F;

enum ShellFontType {
	SHELL_FONT_DISPLAY,
	SHELL_FONT_MONO,
	SHELL_FONT_BODY,
	SHELL_FONT_BODY_BOLD,

	SHELL_FONT_COUNT
};

enum ShellAlignType {
	SHELL_ALIGN_LEFT,
	SHELL_ALIGN_CENTER,
	SHELL_ALIGN_RIGHT
};

class ShellCanvasClass
{
	public:
		// A picture scaled to the size it is drawn at, kept in a cache all canvases share.
		struct ScaledImageType
		{
			void const * Source;
			int SourceWidth;
			int SourceHeight;
			int Width;
			int Height;
			uint32_t Sum;
			unsigned Used;
			std::vector<uint32_t> Pixels;
		};

	public:
		ShellCanvasClass(void);
		~ShellCanvasClass(void);

		ShellCanvasClass(ShellCanvasClass const &) = delete;
		ShellCanvasClass & operator = (ShellCanvasClass const &) = delete;

		bool Resize(int width, int height);
		void Set_Transform(float scale, float offsetx, float offsety);
		void Reset_Transform(void);

		void Clear(unsigned rgb);
		void Fill(float x, float y, float width, float height, unsigned rgb, int alpha = 255);
		void Frame(float x, float y, float width, float height, float thickness, unsigned rgb, int alpha = 255);
		void Line(float x1, float y1, float x2, float y2, float thickness, unsigned rgb, int alpha = 255, bool dashed = false);
		void Polygon(float const * xy, int count, unsigned rgb, int alpha = 255);
		void Polygon_Any(float const * xy, int count, unsigned rgb, int alpha = 255);
		void Polyline(float const * xy, int count, float thickness, unsigned rgb, int alpha = 255, bool closed = false);
		void Ellipse(float cx, float cy, float rx, float ry, unsigned rgb, int alpha = 255);
		void Ellipse_Outline(float cx, float cy, float rx, float ry, float thickness, unsigned rgb, int alpha = 255);
		void Arc(float cx, float cy, float rx, float ry, float startdeg, float sweepdeg, float thickness, unsigned rgb, int alpha = 255);
		void Pie(float cx, float cy, float rx, float ry, float startdeg, float sweepdeg, unsigned rgb, int alpha = 255);

		float Text(float x, float y, char const * text, ShellFontType font, float size, unsigned rgb,
			ShellAlignType align = SHELL_ALIGN_LEFT, float tracking = 0.0f, int alpha = 255);
		float Measure(char const * text, ShellFontType font, float size, float tracking = 0.0f);

		// With area set (opaque draws only), shrinking averages the exact source area under each
		// device pixel and enlarging repeats pixels, so a picture is never blurred or aliased.
		void Draw_Pixels(uint32_t const * pixels, int width, int height, float x, float y, float dstwidth, float dstheight, int alpha = 255, bool area = false);
		// A tint other than 0xFFFFFFFF recolours the picture's coloured pixels to that colour (logocolor.h).
		bool Draw_Image(char const * name, float x, float y, float width, float height, int alpha = 255, uint32_t tint = 0xFFFFFFFFu);
		void Darken(int alpha);

		// Limits drawing to a rectangle in design units until the clip is cleared.
		void Set_Clip(float x, float y, float width, float height);
		void Clear_Clip(void);

		// Finishes any drawing GDI+ still holds, before the pixels are read directly.
		void Sync(void);

		void Copy_To_16(uint16_t * dest, int deststride, int destwidth, int destheight, int x, int y) const;
		void Copy_To_Surface(Surface & surface, int x, int y) const;

		int Get_Width(void) const {return(Width);}
		int Get_Height(void) const {return(Height);}
		uint32_t * Get_Pixels(void) {return(Pixels.data());}
		uint32_t const * Get_Pixels(void) const {return(Pixels.data());}

	private:
		void Release(void);

		void Blit_Coverage(uint8_t const * coverage, int width, int height, int x, int y, unsigned rgb, int alpha);

		int Width;
		int Height;
		std::vector<uint32_t> Pixels;
		Gdiplus::Bitmap * Bitmap;
		Gdiplus::Graphics * Graphics;

		// The transform last set, kept so cached text can be placed in device pixels.
		float Scale;
		float OffX;
		float OffY;


		// The clip in device pixels; the whole canvas when nothing is clipped.
		int ClipLeft;
		int ClipTop;
		int ClipRight;
		int ClipBottom;
};

// Where the drawing time has gone since the last call: milliseconds and calls by kind.
std::string Shell_Draw_Profile(void);

// Forgets every cached text rendering, for when the fonts or the display change.
void Shell_Flush_Text_Cache(void);

bool Shell_Graphics_Startup(void);
bool Shell_Image_Size(char const * name, int & width, int & height);
bool Shell_Surface_Is_565(void);
void Shell_Copy_16(Surface & surface, uint16_t const * source, int sourcewidth, int sourceheight);

// The scanline scale (out of 256) of every row of a picture, as the menu video feeds darken them.
void Shell_Scanline_Rows(std::vector<uint16_t> & rows, int height, int screenheight);
