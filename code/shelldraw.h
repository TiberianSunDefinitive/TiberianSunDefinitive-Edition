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

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

class Surface;

namespace ShellSkin {
	struct SkinType;
}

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
	SHELL_FONT_HUD_NUM,
	SHELL_FONT_HUD_LABEL,
	SHELL_FONT_HUD_MED,
	SHELL_FONT_HUD_BODY,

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
			int SrcX16;
			int SrcY16;
			int SrcW16;
			int SrcH16;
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

		// An alpha canvas holds premultiplied pixels that start clear; the default canvas is opaque.
		bool Resize(int width, int height, bool alpha = false);
		bool Is_Alpha(void) const {return(Alpha);}
		void Set_Transform(float scale, float offsetx, float offsety);
		void Reset_Transform(void);

		void Clear(unsigned rgb);
		void Clear_Transparent(void);
		void Fill(float x, float y, float width, float height, unsigned rgb, int alpha = 255);
		void Fill_Linear_Gradient(float x, float y, float width, float height, unsigned rgb0, int alpha0, unsigned rgb1, int alpha1, bool vertical = false, float power = 1.0f);
		void Fill_Radial_Gradient(float cx, float cy, float rx, float ry, unsigned rgb, int alpha_center, int alpha_mid, float mid_stop, int alpha_edge = 0);
		void Fill_Linear_Polygon(float const * xy, int count, float x0, float y0, float x1, float y1, unsigned rgb0, unsigned rgb_mid, float mid_stop, unsigned rgb1, int alpha = 255);
		void Frame(float x, float y, float width, float height, float thickness, unsigned rgb, int alpha = 255);
		void Line(float x1, float y1, float x2, float y2, float thickness, unsigned rgb, int alpha = 255, bool dashed = false);
		void Polygon(float const * xy, int count, unsigned rgb, int alpha = 255);
		void Polygon_Any(float const * xy, int count, unsigned rgb, int alpha = 255);
		// round: round joints and ends, for small icons; otherwise the joints are mitred and the ends are square.
		void Polyline(float const * xy, int count, float thickness, unsigned rgb, int alpha = 255, bool closed = false, bool round = false);
		// Even-odd multi-ring globe region clipped to the dome limb, with optional caution stripes and outer glow.
		void Draw_Globe_Region(
			std::vector<std::vector<float>> const & rings,
			float dome_cx, float dome_cy, float dome_r, float dome_ratio,
			unsigned fill_rgb, int fill_alpha,
			unsigned stripe_bar_rgb, float pin_x, float pin_y,
			unsigned edge_rgb, int edge_alpha, float stroke_width,
			bool glow = false, float opacity = 1.0f);
		// Exact MenuStudio FieldHUD reticon & radar receiver vector layers (projector.mjs, hud.template.html).
		void Set_Octagon_Clip(float x, float y, float w, float h, float cut);
		void Set_Octagon_Clip_Intersect(float x, float y, float w, float h, float cut, float rx, float ry, float rw, float rh);
		void Clip_Row_Span(int row, int & x0, int & x1) const;
		int Get_Clip_Top(void) const {return(ClipTop);}
		int Get_Clip_Bottom(void) const {return(ClipBottom);}
		void Draw_Radar_Receiver_Svg(float cx, float cy, float unit, unsigned house_rgb, unsigned rotor_rgb, float opacity);
		void Draw_Radar_Graticule_Svg(float cx, float cy, float unit, unsigned green_rgb, unsigned accent_rgb, float opacity);
		void Draw_Radar_Surround_Svg(float cx, float cy, float unit, unsigned main_rgb, unsigned rim_rgb);
		void Draw_Gdi_Projection_Grid(float x, float y, float w, float h, unsigned rgb, float opacity);
		// Sculpted MenuStudio reticon medal (medals.js): folded ribbed ribbon, turned metal bezel, rotating split-disc inlay, embossed glyph.
		void Draw_Sculpted_Medal(float cx, float cy, float radius, int tier, unsigned ribbon_rgb, char const * glyph,
			float spin_deg = 0.0f, bool large = false, int edition = 0, bool locked = false);
		void Ellipse(float cx, float cy, float rx, float ry, unsigned rgb, int alpha = 255);
		void Ellipse_Outline(float cx, float cy, float rx, float ry, float thickness, unsigned rgb, int alpha = 255);
		void Arc(float cx, float cy, float rx, float ry, float startdeg, float sweepdeg, float thickness, unsigned rgb, int alpha = 255);
		void Pie(float cx, float cy, float rx, float ry, float startdeg, float sweepdeg, unsigned rgb, int alpha = 255);

		float Text(float x, float y, char const * text, ShellFontType font, float size, unsigned rgb,
			ShellAlignType align = SHELL_ALIGN_LEFT, float tracking = 0.0f, int alpha = 255);
		float Measure(char const * text, ShellFontType font, float size, float tracking = 0.0f);

		// With area set (opaque draws only), shrinking averages the exact source area under each
		// device pixel and enlarging repeats pixels, so a picture is never blurred or aliased.
		void Draw_Pixels(uint32_t const * pixels, int width, int height, float x, float y, float dstwidth, float dstheight, int alpha = 255, bool area = false, bool cache = true);
		// A tint other than 0xFFFFFFFF recolours the picture's coloured pixels to that colour (logocolor.h).
		bool Draw_Image(char const * name, float x, float y, float width, float height, int alpha = 255, uint32_t tint = 0xFFFFFFFFu, bool grayscale = false);
		// Draws a pixel source rectangle (sx, sy, sw, sh) of a cached Shell image into design space (x, y, width, height).
		bool Draw_Image_Slice(char const * name, float sx, float sy, float sw, float sh, float x, float y, float width, float height, int alpha = 255, uint32_t tint = 0xFFFFFFFFu, bool grayscale = false);
		// Multiplies a Shell image slice's RGB channels by rgb and alpha by alpha/255 (for white masks & shadows).
		bool Draw_Image_Slice_Mask(char const * name, float sx, float sy, float sw, float sh, float x, float y, float width, float height, unsigned rgb, int alpha = 255);
		// Tiles a cached Shell image across design space (x, y, width, height) at design-unit cell size (tile_w, tile_h).
		bool Tile_Image(char const * name, float x, float y, float width, float height, float tile_w, float tile_h, int alpha = 255);
		void Darken(int alpha, bool preserve_alpha = false);

		// Limits drawing to a rectangle in design units until the clip is cleared.
		void Set_Clip(float x, float y, float width, float height);
		void Clear_Clip(void);

		void Get_Transform(float & scale, float & offsetx, float & offsety) const {scale = Scale; offsetx = OffX; offsety = OffY;}

		// The holotable's skin (shellskin.h): while one is set, every colour drawn is looked up in it by its use.
		// Only the holotable's page canvas carries one, while a flat page draws itself there; nullptr: none.
		void Set_Skin(ShellSkin::SkinType const * skin) {Skin = skin;}
		ShellSkin::SkinType const * Get_Skin(void) const {return(Skin);}

		// Finishes any drawing GDI+ still holds, before the pixels are read directly.
		void Sync(void);

		void Copy_To_16(uint16_t * dest, int deststride, int destwidth, int destheight, int x, int y) const;
		void Copy_To_Surface(Surface & surface, int x, int y) const;
		// Draws a picture of premultiplied device pixels over the canvas at device pixel (x, y), unscaled,
		// inside the clip.
		void Draw_Premultiplied(uint32_t const * pixels, int width, int height, int x, int y);
		// Copies a device-pixel rectangle of premultiplied pixels out, clipped to the canvas; call Sync first.
		void Copy_Premultiplied(uint32_t * dest, int deststride, int x, int y, int width, int height) const;

		int Get_Width(void) const {return(Width);}
		int Get_Height(void) const {return(Height);}
		uint32_t * Get_Pixels(void) {return(Pixels.data());}
		uint32_t const * Get_Pixels(void) const {return(Pixels.data());}

	private:
		void Release(void);

		void Blit_Coverage(uint8_t const * coverage, int width, int height, int x, int y, unsigned rgb, int alpha);

		int Width;
		int Height;
		bool Alpha;
		std::vector<uint32_t> Pixels;
		Gdiplus::Bitmap * Bitmap;
		Gdiplus::Graphics * Graphics;

		// The transform last set, kept so cached text can be placed in device pixels.
		float Scale;
		float OffX;
		float OffY;


		ShellSkin::SkinType const * Skin = nullptr;

		// The clip in device pixels; the whole canvas when nothing is clipped.
		int ClipLeft;
		int ClipTop;
		int ClipRight;
		int ClipBottom;
		// Optional 45-degree octagonal clip in device pixels, enforced by direct-pixel writers as well as GDI+.
		float OctX0;
		float OctY0;
		float OctX1;
		float OctY1;
		float OctCut;
};

// Where the drawing time has gone since the last call: milliseconds and calls by kind.
std::string Shell_Draw_Profile(void);

// Forgets every cached text rendering, for when the fonts or the display change.
void Shell_Flush_Text_Cache(void);

bool Shell_Graphics_Startup(void);
bool Shell_Image_Size(char const * name, int & width, int & height);
bool Shell_Load_Image_ARGB(char const * name, int max_dim, int & width, int & height, std::vector<uint32_t> & pixels, uint32_t tint = 0xFFFFFFFFu);
bool Shell_Surface_Is_565(void);
void Shell_Copy_16(Surface & surface, uint16_t const * source, int sourcewidth, int sourceheight);

// The scanline scale (out of 256) of every row of a picture, as the menu video feeds darken them.
void Shell_Scanline_Rows(std::vector<uint16_t> & rows, int height, int screenheight);


namespace ShellGrid {

float const STEP = 160.0f;
float const ANCHOR_X = SHELL_DESIGN_WIDTH * 0.5f;
float const ANCHOR_Y = SHELL_DESIGN_HEIGHT * 0.5f;
float const SCROLL_SPEED_X = 6.0f;
float const SCROLL_SPEED_Y = 2.5f;
float const SCROLL_PERIOD_X = STEP;
float const SCROLL_PERIOD_Y = STEP * 0.5f;
unsigned const MASK_SENTINEL = 0x050606u;

struct SegmentType {
	float X1;
	float Y1;
	float X2;
	float Y2;
	int Family;
	int Index;
};

struct ViewportType {
	float FullScale;
	float FullOffX;
	float FullOffY;
	float Stroke;
	float Left;
	float Top;
	float Right;
	float Bottom;
};

inline float Wrap_Coord(float value, float period)
{
	if (period <= 0.0f) {
		return(0.0f);
	}
	float m = std::fmod(value, period);
	if (m < 0.0f) {
		m += period;
	}
	return(m >= period ? 0.0f : m);
}

inline void Wrap_Scroll(double seconds, float & out_x, float & out_y)
{
	auto wrap_d = [](double val, float period) -> float {
		if (period <= 0.0f) {
			return(0.0f);
		}
		double m = std::fmod(val, static_cast<double>(period));
		if (m < 0.0) {
			m += static_cast<double>(period);
		}
		float r = static_cast<float>(m);
		return(r >= period ? 0.0f : r);
	};
	out_x = wrap_d(seconds * static_cast<double>(SCROLL_SPEED_X), SCROLL_PERIOD_X);
	out_y = wrap_d(seconds * static_cast<double>(SCROLL_SPEED_Y), SCROLL_PERIOD_Y);
}

inline float Vignette_Axis(float coord, float extent, float start)
{
	if (extent <= 0.0f) {
		return(0.0f);
	}
	float const n = std::abs(2.0f * (coord + 0.5f) / extent - 1.0f);
	if (n <= start) {
		return(1.0f);
	}
	float const t = std::clamp((n - start) / (1.0f - start), 0.0f, 1.0f);
	float const s = t * t * (3.0f - 2.0f * t);
	return(1.0f - s);
}

inline float Vignette(float x, float y, float width, float height)
{
	return(Vignette_Axis(x, width, 0.55f) * Vignette_Axis(y, height, 0.50f));
}

inline ViewportType Viewport(int width, int height)
{
	ViewportType v = {};
	if (width <= 0 || height <= 0) {
		return(v);
	}
	float const w = (float)width;
	float const h = (float)height;
	v.FullScale = std::min(w / (float)SHELL_DESIGN_WIDTH, h / (float)SHELL_DESIGN_HEIGHT);
	v.FullOffX = (w - SHELL_DESIGN_WIDTH * v.FullScale) * 0.5f;
	v.FullOffY = (h - SHELL_DESIGN_HEIGHT * v.FullScale) * 0.5f;
	v.Stroke = std::max(2.0f, 1.0f / v.FullScale);
	v.Left = -v.FullOffX / v.FullScale;
	v.Top = -v.FullOffY / v.FullScale;
	v.Right = (w - v.FullOffX) / v.FullScale;
	v.Bottom = (h - v.FullOffY) / v.FullScale;
	return(v);
}

inline std::vector<SegmentType> Lines(ViewportType const & v, float scroll_x = 0.0f, float scroll_y = 0.0f)
{
	std::vector<SegmentType> out;
	if (v.FullScale <= 0.0f) {
		return(out);
	}
	float const sx = Wrap_Coord(scroll_x, SCROLL_PERIOD_X);
	float const sy = Wrap_Coord(scroll_y, SCROLL_PERIOD_Y);
	float const wp = Wrap_Coord(sx - 2.0f * sy, STEP);
	float const wm = Wrap_Coord(sx + 2.0f * sy, STEP);

	float const pad = v.Stroke;
	float const dl = (v.Left - pad) - ANCHOR_X;
	float const dt = (v.Top - pad) - ANCHOR_Y;
	float const dr = (v.Right + pad) - ANCHOR_X;
	float const db = (v.Bottom + pad) - ANCHOR_Y;

	int const kmin = (int)std::floor(((dl - 2.0f * db) - wp) / STEP);
	int const kmax = (int)std::ceil(((dr - 2.0f * dt) - wp) / STEP);
	for (int k = kmin; k <= kmax; ++k) {
		float const u = k * STEP + wp;
		float const dy0 = std::max(dt, (dl - u) * 0.5f);
		float const dy1 = std::min(db, (dr - u) * 0.5f);
		if (dy0 < dy1) {
			out.push_back({ANCHOR_X + u + 2.0f * dy0, ANCHOR_Y + dy0, ANCHOR_X + u + 2.0f * dy1, ANCHOR_Y + dy1, +1, k});
		}
	}

	int const mmin = (int)std::floor(((dl + 2.0f * dt) - wm) / STEP);
	int const mmax = (int)std::ceil(((dr + 2.0f * db) - wm) / STEP);
	for (int m = mmin; m <= mmax; ++m) {
		float const u = m * STEP + wm;
		float const dy0 = std::max(dt, (u - dr) * 0.5f);
		float const dy1 = std::min(db, (u - dl) * 0.5f);
		if (dy0 < dy1) {
			out.push_back({ANCHOR_X + u - 2.0f * dy0, ANCHOR_Y + dy0, ANCHOR_X + u - 2.0f * dy1, ANCHOR_Y + dy1, -1, m});
		}
	}
	return(out);
}

template<typename PlotFn>
inline void Render_Grid(int width, int height, float scroll_x, float scroll_y, PlotFn && plot)
{
	ViewportType const vp = Viewport(width, height);
	if (vp.FullScale <= 0.0f) {
		return;
	}
	float const sx = Wrap_Coord(scroll_x, SCROLL_PERIOD_X);
	float const sy = Wrap_Coord(scroll_y, SCROLL_PERIOD_Y);
	float const wp = Wrap_Coord(sx - 2.0f * sy, STEP);
	float const wm = Wrap_Coord(sx + 2.0f * sy, STEP);

	float const dev_stroke = vp.Stroke * vp.FullScale;
	float const half_w = 0.5f * dev_stroke;
	float const inv_sqrt5 = 0.447213595f;
	float const reach_x = (half_w + 0.5f) * 2.236067977f;
	float const pitch = STEP * vp.FullScale;
	if (pitch <= 0.0f) {
		return;
	}
	float const inv_pitch = 1.0f / pitch;

	std::vector<uint16_t> col_vig((size_t)width);
	for (int x = 0; x < width; ++x) {
		col_vig[(size_t)x] = (uint16_t)(Vignette_Axis((float)x, (float)width, 0.55f) * 256.0f + 0.5f);
	}
	std::vector<uint8_t> row_cov((size_t)width, 0);

	for (int y = 0; y < height; ++y) {
		uint32_t const rv = (uint32_t)(Vignette_Axis((float)y, (float)height, 0.50f) * 256.0f + 0.5f);
		if (rv == 0) {
			continue;
		}
		float const dy = ((float)y + 0.5f - vp.FullOffY) / vp.FullScale - ANCHOR_Y;
		float const xref_p = vp.FullOffX - 0.5f + vp.FullScale * (ANCHOR_X + 2.0f * dy + wp);
		float const xref_m = vp.FullOffX - 0.5f + vp.FullScale * (ANCHOR_X - 2.0f * dy + wm);

		int const k0 = (int)std::ceil((-reach_x - xref_p) * inv_pitch);
		int const k1 = (int)std::floor((((float)(width - 1) + reach_x) - xref_p) * inv_pitch);
		int const m0 = (int)std::ceil((-reach_x - xref_m) * inv_pitch);
		int const m1 = (int)std::floor((((float)(width - 1) + reach_x) - xref_m) * inv_pitch);

		auto mark_family = [&](float xref, int i0, int i1) {
			for (int idx = i0; idx <= i1; ++idx) {
				float const xc = xref + (float)idx * pitch;
				int const x0 = std::max(0, (int)std::floor(xc - reach_x));
				int const x1 = std::min(width - 1, (int)std::ceil(xc + reach_x));
				for (int x = x0; x <= x1; ++x) {
					float const d = std::fabs((float)x - xc) * inv_sqrt5;
					float const c = std::clamp((half_w + 0.5f) - d, 0.0f, 1.0f);
					uint8_t const cov = (uint8_t)(c * 255.0f + 0.5f);
					if (cov > row_cov[(size_t)x]) {
						row_cov[(size_t)x] = cov;
					}
				}
			}
		};

		mark_family(xref_p, k0, k1);
		mark_family(xref_m, m0, m1);

		auto flush_family = [&](float xref, int i0, int i1) {
			for (int idx = i0; idx <= i1; ++idx) {
				float const xc = xref + (float)idx * pitch;
				int const x0 = std::max(0, (int)std::floor(xc - reach_x));
				int const x1 = std::min(width - 1, (int)std::ceil(xc + reach_x));
				for (int x = x0; x <= x1; ++x) {
					uint8_t const cov = row_cov[(size_t)x];
					if (cov == 0) {
						continue;
					}
					row_cov[(size_t)x] = 0;
					uint32_t const vig = (rv * (uint32_t)col_vig[(size_t)x]) >> 8;
					uint32_t const alpha = ((uint32_t)cov * vig) >> 8;
					if (alpha > 0) {
						plot(x, y, alpha);
					}
				}
			}
		};

		flush_family(xref_p, k0, k1);
		flush_family(xref_m, m0, m1);
	}
}

} // namespace ShellGrid

// Draws the 2:1 dimetric diamond background grid across the full viewport with edge vignette fade.
// Default scroll offsets (0, 0) stay deterministic for Snapshot() and unit tests.
void Shell_Draw_Grid(ShellCanvasClass & canvas, float scroll_x = 0.0f, float scroll_y = 0.0f);

// Returns scroll offsets wrapped modulo the grid period from a caller QPC timestamp.
void Shell_Grid_Scroll_At(int64_t ticks, int64_t freq, float & scroll_x, float & scroll_y);

// Composites the faded scrolling grid into a 16-bit target frame wherever mask_pixels[i] matches mask_rgb.
void Shell_Draw_Grid_Masked_16(
	uint16_t * dest16,
	int dest_stride,
	uint32_t const * mask_pixels,
	unsigned mask_rgb,
	int width,
	int height,
	float scroll_x,
	float scroll_y
);

// Resolves a shell/font asset path: checks <exe_dir>\<relative_path> first, then <Data_Directory_Name()>\<relative_path>.
bool Shell_Resolve_File(wchar_t const * relative_path, wchar_t * out_path, int out_chars);
