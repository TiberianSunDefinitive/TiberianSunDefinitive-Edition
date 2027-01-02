/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellholo.h"

#include "globals.h"
#include "goptions.h"
#include "building.h"
#include "cell.h"
#include "factory.h"
#include "house.h"
#include "houstype.h"
#include "unittype.h"
#include "scenario.h"
#include "session.h"
#include "_rules.h"
#include "ccini.h"
#include "holoanim.h"
#include "accessoptions.h"
#include "options.h"
#include "previewfilm.h"
#include "_surface.h"
#include "gscreen.h"
#include "hud.h"
#include "radarfx.h"
#include "spawner.h"
#include "_map.h"
#include "techno.h"
#include "shelldialogs.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "shellsetup.h"
#include "surface.h"
#include "video.h"
#include "bgfxbackend.h"
#include "dbgprint.h"

#include "holocampaignmap.h"
#include "holomark.h"
#include "holoraster.h"
#include "holorelays.h"
#include "holotext.h"
#include "holotour.h"
#include "shellblend.h"
#include "wdtchallengectl.h"
#include "worlddom.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <future>
#include <memory>
#include <chrono>
#include <cmath>
#include <iterator>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>

namespace Gdiplus {
	using std::min;
	using std::max;
}

#include <objidl.h>
#include <gdiplus.h>


HoloPaletteType const & Holo_Palette_For(ShellThemeMode theme)
{
	// MenuStudio/Globe palettes (menu.template.html:12-14). Ensure no output RGB matches a flat SHELL_* key.
	static HoloPaletteType const unassigned = {
		0x030707, 0x0D1312, 0x121B19, 0x1D2825, 0x25322E, 0x31413C, 0x94A69F, 0xBFCAC4, 0xF3F5ED, 0x090C0E, 0x2C353E,
		0x63D297, 0xFFC35B, 0xC62828, 0x4E8E72, 0x8B6EFF, 0x0A100F, 0x24312D,
		0x090F0E, 148, 0x162220, 184, 0x0D1312, 0x4D223A2E, 0x091315, 0x040607, 0x4FF48D, 0xFFC35B, 0,
		0xFFDA8D, 0xF6B04C, 54
	};
	static HoloPaletteType const gdi = {
		0x030707, 0x0C1319, 0x111B24, 0x1B2834, 0x223241, 0x2D4255, 0x94A69F, 0xC2D4DF, 0xF3F5ED, 0x090C0E, 0x2C353E,
		0x63D297, 0xFFAD55, 0xC62828, 0x4EACFF, 0x8B6EFF, 0x0A1118, 0x243240,
		0x090F14, 148, 0x142433, 184, 0x0C1319, 0x4D223A2E, 0x08131A, 0x030609, 0x63D297, 0xFFAD55, 0,
		0xB9EAFF, 0x1F8FFF, 92
	};
	static HoloPaletteType const nodp = {
		0x0B0704, 0x160D0C, 0x1E1211, 0x2B1917, 0x3B211E, 0x4E2C28, 0x9E8B8A, 0xD4C2BE, 0xF3F5ED, 0x090C0E, 0x2C353E,
		0xFFBC4C, 0xFFB845, 0xE5392A, 0x8A4E48, 0x8B6EFF, 0x140C0B, 0x38201D,
		0x120A09, 148, 0x2E1815, 184, 0x180D0C, 0x57561C18, 0x150A09, 0x070404, 0xFF7024, 0xFFC268, HoloDome::HOT_ORANGE,
		0xFFCC5C, 0xE8541C, 82
	};
	switch (theme) {
		case SHELL_THEME_GDI: return(gdi);
		case SHELL_THEME_NOD: return(nodp);
		case SHELL_THEME_UNASSIGNED:
		default: return(unassigned);
	}
}


HoloPaletteType const & Holo_Palette(bool nod)
{
	return(Holo_Palette_For(nod ? SHELL_THEME_NOD : SHELL_THEME_GDI));
}


ShellSkin::SkinType Holo_Skin_For(ShellThemeMode theme)
{
	HoloPaletteType const & pal = Holo_Palette_For(theme);
	bool const nod = (theme == SHELL_THEME_NOD);
	ShellSkin::SchemeType s;
	s.Pr = pal.Pr;
	s.RowBg = pal.RowBg;
	s.RowBgAlpha = pal.RowBgAlpha;
	s.RowHover = pal.RowHover;
	s.RowHoverAlpha = pal.RowHoverAlpha;
	s.Hair = pal.Hair;
	s.Rule = pal.Rule;
	s.Rule2 = pal.Rule2;
	s.Muted = pal.Muted;
	s.Soft = pal.Soft;
	s.White = pal.White;
	s.Ink = pal.Ink;
	s.InkSoft = pal.InkSoft;
	s.Green = pal.Green;
	s.Gdi = pal.Gdi;
	s.Red = pal.Red;
	s.Blue = pal.Blue;
	s.Hot = pal.Hot;
	s.Popup = nod ? pal.Ctx : 0x090C0F;
	s.DisabledAlpha = HOLO_DISABLED_ALPHA;
	s.Signal = pal.Signal;
	s.WashInk = pal.WashInk;
	s.WashAlpha = pal.WashAlpha;
	return(ShellSkin::Build(s));
}


ShellSkin::SkinType Holo_Skin(bool nod)
{
	return(Holo_Skin_For(nod ? SHELL_THEME_NOD : SHELL_THEME_GDI));
}


HoloLineFitType Holo_Line_Fit(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float floor, float room, float tracking,
	bool digits)
{
	HoloLineFitType fit;
	fit.Size = size;
	if (text == nullptr || *text == '\0' || canvas.Get_Width() <= 0) return(fit);
	auto measure = [&](float s) {
		return(digits ? Holo_Number_Width(canvas, text, font, s, tracking) : canvas.Measure(text, font, s, tracking));
	};
	fit.Size = HoloText::Fit_Size(measure, size, std::min(size, floor), room);
	fit.Width = measure(fit.Size);
	fit.Scrolls = fit.Width > room;
	fit.Overflow = fit.Scrolls ? fit.Width - room : 0.0f;
	return(fit);
}


float Holo_Line(ShellCanvasClass & canvas, float x, float y, float room, char const * text, ShellFontType font, float size, float floor,
	unsigned rgb, float tracking, double clock, ShellAlignType align, int alpha, HoloLineFitType * out, bool digits)
{
	HoloLineFitType const fit = Holo_Line_Fit(canvas, text, font, size, floor, room, tracking, digits);
	if (out != nullptr) *out = fit;
	if (text == nullptr || *text == '\0') return(0.0f);
	float const ty = y + (size - fit.Size) * 0.5f;
	if (!fit.Scrolls) {
		float const tx = align == SHELL_ALIGN_RIGHT ? x + room : (align == SHELL_ALIGN_CENTER ? x + room / 2.0f : x);
		if (digits) {
			Holo_Number(canvas, tx, ty, text, font, fit.Size, rgb, align, tracking, alpha);
		} else {
			canvas.Text(tx, ty, text, font, fit.Size, rgb, align, tracking, alpha);
		}
		return(fit.Width);
	}
	// Clipped to the box: the line's own height, so it reaches no neighbour.
	float const shift = HoloText::Marquee_Offset(clock, fit.Overflow);
	canvas.Set_Clip(x, ty - fit.Size * 0.25f, room, fit.Size * 1.6f);
	if (digits) {
		Holo_Number(canvas, x - shift, ty, text, font, fit.Size, rgb, SHELL_ALIGN_LEFT, tracking, alpha);
	} else {
		canvas.Text(x - shift, ty, text, font, fit.Size, rgb, SHELL_ALIGN_LEFT, tracking, alpha);
	}
	canvas.Clear_Clip();
	return(room);
}


float Holo_Wrap_Fit(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float floor, float width, int lines, float lead,
	std::vector<std::string> & out)
{
	out.clear();
	if (text == nullptr || *text == '\0' || canvas.Get_Width() <= 0) return(size);
	float const fitted = HoloText::Fit_Lines([&](float s) {return((int)Shell_Wrap(canvas, text, font, s, width).size());}, size, std::min(size, floor),
		lead, (float)lines * lead * size);
	out = Shell_Wrap(canvas, text, font, fitted, width);
	return(fitted);
}


float HoloMarqueesClass::Line(ShellCanvasClass & canvas, float x, float y, float room, char const * text, ShellFontType font, float size, float floor,
	unsigned rgb, float tracking, ShellAlignType align, int alpha, bool digits)
{
	room = std::max(0.0f, room);
	HoloLineFitType const fit = Holo_Line_Fit(canvas, text, font, size, floor, room, tracking, digits);
	if (fit.Scrolls && Open && (int)Lines.size() < SLOTS) {
		HoloMarqueeType m;
		m.X = x;
		m.Y = y;
		m.Room = room;
		m.Text = text;
		m.Font = font;
		m.Size = size;
		m.Floor = floor;
		m.Rgb = rgb;
		m.Tracking = tracking;
		m.Alpha = alpha;
		m.Digits = digits;
		m.Overflow = fit.Overflow;
		Lines.push_back(m);
		return(room);
	}
	if (fit.Scrolls && Drawing) Overflowed = true;
	return(Holo_Line(canvas, x, y, room, text, font, size, floor, rgb, tracking, HoloShellClass::Get().Now(), align, alpha, nullptr, digits));
}


void HoloMarqueesClass::Flush(ShellCanvasClass & canvas)
{
	// Drawn where they stand at this moment, on the page, so what is drawn next (a veil, a window) covers them.
	double const now = HoloShellClass::Get().Now();
	for (HoloMarqueeType const & m : Lines) {
		Holo_Line(canvas, m.X, m.Y, m.Room, m.Text.c_str(), m.Font, m.Size, m.Floor, m.Rgb, m.Tracking, now, SHELL_ALIGN_LEFT, m.Alpha, nullptr, m.Digits);
	}
	Lines.clear();
}


void HoloMarqueesClass::Pass(void)
{
	HoloShellClass & holo = HoloShellClass::Get();
	double const now = holo.Now();
	float const scale = holo.Frame_Scale();
	for (int j = 0; j < (int)Lines.size() && j < SLOTS; j++) {
		HoloMarqueeType & m = Lines[(size_t)j];
		int const slot = FIRST + j;
		int const step = HoloText::Marquee_Step(now, m.Overflow, scale);
		if (step != m.Shown || !holo.Has_Sprite(slot)) {
			ShellCanvasClass & c = holo.Begin_Sprite(slot, {m.X, m.Y - m.Size * 0.25f, m.Room, m.Size * 1.6f});
			Holo_Line(c, m.X, m.Y, m.Room, m.Text.c_str(), m.Font, m.Size, m.Floor, m.Rgb, m.Tracking, now, SHELL_ALIGN_LEFT, m.Alpha, nullptr, m.Digits);
			holo.Commit_Sprite(slot);
			m.Shown = step;
		}
		holo.Add_Sprite(slot);
	}
}


namespace {

// The width of the widest digit of a font at a size, measured once (hud.cpp Digit_Cell, which is private to the HUD).
// Only called with a canvas that can measure, so no 0 is kept.
float Digit_Cell(ShellCanvasClass & canvas, ShellFontType font, float size)
{
	static std::unordered_map<int, float> _cells;
	int const key = (int)font * 100000 + (int)(size * 4.0f + 0.5f);
	auto const found = _cells.find(key);
	if (found != _cells.end()) return(found->second);
	float widest = 0.0f;
	char digit[2] = {'0', '\0'};
	for (int value = 0; value < 10; value++) {
		digit[0] = (char)('0' + value);
		widest = std::max(widest, canvas.Measure(digit, font, size));
	}
	if (widest > 0.0f) _cells[key] = widest;
	return(widest);
}

// The pieces of a number line: a digit, a space, or a run of anything else (kept whole, so UTF-8 stays intact).
template <class PieceFn>
void Number_Pieces(char const * text, PieceFn const & piece)
{
	char const * at = text;
	while (*at != '\0') {
		if ((*at >= '0' && *at <= '9') || *at == ' ') {
			piece(std::string(at, 1));
			at++;
			continue;
		}
		char const * end = at;
		while (*end != '\0' && !(*end >= '0' && *end <= '9') && *end != ' ') end++;
		piece(std::string(at, (size_t)(end - at)));
		at = end;
	}
}

}


float Holo_Number_Width(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float tracking)
{
	// Digit_Cell keeps what it measured; a canvas that cannot measure yet would leave it 0 (the HUD's lesson).
	if (text == nullptr || *text == '\0' || canvas.Get_Width() <= 0) return(0.0f);
	float const cell = Digit_Cell(canvas, font, size);
	float width = 0.0f;
	bool first = true;
	Number_Pieces(text, [&](std::string const & piece) {
		if (!first) width += tracking * size;
		first = false;
		if (piece[0] >= '0' && piece[0] <= '9') {
			width += cell;
		} else if (piece[0] == ' ') {
			width += cell * 0.5f;
		} else {
			width += canvas.Measure(piece.c_str(), font, size, tracking);
		}
	});
	return(width);
}


float Holo_Number(ShellCanvasClass & canvas, float x, float y, char const * text, ShellFontType font, float size, unsigned rgb,
	ShellAlignType align, float tracking, int alpha)
{
	float const total = Holo_Number_Width(canvas, text, font, size, tracking);
	if (total <= 0.0f) return(0.0f);
	if (align == SHELL_ALIGN_CENTER) {
		x -= total / 2.0f;
	} else if (align == SHELL_ALIGN_RIGHT) {
		x -= total;
	}
	float const cell = Digit_Cell(canvas, font, size);
	bool first = true;
	Number_Pieces(text, [&](std::string const & piece) {
		if (!first) x += tracking * size;
		first = false;
		if (piece[0] >= '0' && piece[0] <= '9') {
			canvas.Text(x + cell, y, piece.c_str(), font, size, rgb, SHELL_ALIGN_RIGHT, 0.0f, alpha);
			x += cell;
		} else if (piece[0] == ' ') {
			x += cell * 0.5f;
		} else {
			x += canvas.Text(x, y, piece.c_str(), font, size, rgb, SHELL_ALIGN_LEFT, tracking, alpha);
		}
	});
	return(total);
}


float Holo_Chip(ShellCanvasClass & canvas, float x, float y, char const * text, float size, float padx, float pady, unsigned ink,
	unsigned border, unsigned fill, int fillalpha, float tracking, bool right)
{
	float const tw = canvas.Measure(text, SHELL_FONT_MONO, size, tracking);
	float const w = tw + padx * 2.0f + 4.0f;
	float const h = size * 1.3f + pady * 2.0f + 4.0f;
	if (right) x -= w;
	if (fillalpha > 0) canvas.Fill(x, y, w, h, fill, fillalpha);
	canvas.Frame(x, y, w, h, 2.0f, border);
	canvas.Text(x + 2.0f + padx, Holo_Css_Text(y + 2.0f + pady, size), text, SHELL_FONT_MONO, size, ink, SHELL_ALIGN_LEFT, tracking);
	return(w);
}


float Holo_Side_Mark_Gap(float size)
{
	return(size * 0.42f);
}


float Holo_Side_Chip(ShellCanvasClass & canvas, float x, float y, bool nod, char const * text, float size, float padx, float pady, unsigned ink,
	unsigned border, unsigned fill, int fillalpha, float tracking, bool right)
{
	float const tw = canvas.Measure(text, SHELL_FONT_MONO, size, tracking);
	float const mark = Holo_Mark_Width(nod ? HOLO_MARK_NOD : HOLO_MARK_GDI, size);
	float const gap = Holo_Side_Mark_Gap(size);
	float const w = mark + gap + tw + padx * 2.0f + 4.0f;
	float const h = size * 1.3f + pady * 2.0f + 4.0f;
	if (right) x -= w;
	if (fillalpha > 0) canvas.Fill(x, y, w, h, fill, fillalpha);
	canvas.Frame(x, y, w, h, 2.0f, border);
	float const line = y + 2.0f + pady;
	Holo_Draw_Mark(canvas, nod ? HOLO_MARK_NOD : HOLO_MARK_GDI, x + 2.0f + padx, line + (size * 1.3f - size) / 2.0f, size, ink);
	canvas.Text(x + 2.0f + padx + mark + gap, Holo_Css_Text(line, size), text, SHELL_FONT_MONO, size, ink, SHELL_ALIGN_LEFT, tracking);
	return(w);
}


/*
**	Gemini's marks (holomark.h), rasterised at the device size they are drawn at and kept. GDI+ gives
**	the coverage of each shape (pixel offset half, as a browser samples); the colours, the midline
**	split and the bevel filter are worked out in holomark.h.
*/
namespace {

struct HoloMarkPictureType {
	int Width = 0;
	int Height = 0;
	std::vector<uint32_t> Pixels;	// premultiplied 0xAARRGGBB; the faction marks white
};

// The coverage (0-1) of what draw paints in white on a clear w x h picture.
template<class Draw>
std::vector<float> Mark_Coverage(int w, int h, Draw draw)
{
	std::vector<uint32_t> buffer((size_t)w * h, 0u);
	{
		Gdiplus::Bitmap bitmap(w, h, w * 4, PixelFormat32bppPARGB, (BYTE *)buffer.data());
		Gdiplus::Graphics g(&bitmap);
		g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
		g.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);
		draw(g);
		g.Flush(Gdiplus::FlushIntentionSync);
	}
	std::vector<float> out((size_t)w * h);
	for (size_t i = 0; i < out.size(); i++) out[i] = (buffer[i] >> 24) / 255.0f;
	return(out);
}

// Path data to a GDI+ path (holomark.h's reader, curves cut fine enough for 4K).
void Mark_Path(Gdiplus::GraphicsPath & path, char const * d, bool closed_only)
{
	std::vector<HoloMark::SubpathType> subs;
	if (!HoloMark::Parse_Path(d, subs, 24)) return;
	for (HoloMark::SubpathType const & s : subs) {
		if (s.Points.size() < 2) continue;
		std::vector<Gdiplus::PointF> pts;
		for (HoloMark::PointType const & p : s.Points) pts.push_back(Gdiplus::PointF((float)p.X, (float)p.Y));
		path.StartFigure();
		path.AddLines(pts.data(), (int)pts.size());
		if (s.Closed || closed_only) path.CloseFigure();
	}
}

void Mark_Over(std::vector<float> & rgba, std::vector<float> const & cov, unsigned rgb, double opacity, double const * rowkeep, int w)
{
	float const r = ((rgb >> 16) & 0xFF) / 255.0f, g = ((rgb >> 8) & 0xFF) / 255.0f, b = (rgb & 0xFF) / 255.0f;
	for (size_t i = 0; i < cov.size(); i++) {
		float a = cov[i] * (float)opacity;
		if (rowkeep != nullptr) a *= (float)rowkeep[i / (size_t)w];
		if (a <= 0.0f) continue;
		float const src[4] = {r * a, g * a, b * a, a};
		HoloMark::Over(&rgba[i * 4], src);
	}
}

HoloMarkPictureType Build_W3N(int height, bool nod)
{
	using namespace HoloMark;
	HoloMarkPictureType pic;
	double const s = height / W3N_VIEW_H;
	pic.Height = height;
	pic.Width = (int)std::ceil(W3N_VIEW_W * s);
	int const w = pic.Width, h = pic.Height;
	double const shear = std::tan(W3N_SKEW_DEG * 3.14159265358979323846 / 180.0);
	Gdiplus::Matrix const glyphs((float)s, 0.0f, (float)(s * shear), (float)s, (float)(W3N_SHIFT_X * s), 0.0f);

	std::vector<double> keep((size_t)h);
	for (int y = 0; y < h; y++) keep[(size_t)y] = Split_Keep(y, s);
	std::vector<float> rgba((size_t)w * h * 4, 0.0f);

	// The back layer: every letter filled and stroked 4.4 round in #111305.
	std::vector<float> const back = Mark_Coverage(w, h, [&](Gdiplus::Graphics & g) {
		g.SetTransform(&glyphs);
		Gdiplus::SolidBrush brush(Gdiplus::Color(255, 255, 255, 255));
		Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), (float)W3N_BACK_STROKE);
		pen.SetLineJoin(Gdiplus::LineJoinRound);
		for (char const * d : W3N_PATHS) {
			Gdiplus::GraphicsPath path(Gdiplus::FillModeWinding);
			Mark_Path(path, d, true);
			g.FillPath(&brush, &path);
			g.DrawPath(&pen, &path);
		}
	});
	Mark_Over(rgba, back, W3N_BACK_RGB, 1.0, keep.data(), w);

	// The face of each letter: the gradient over its own box, then its 1.2 edge.
	for (char const * d : W3N_PATHS) {
		std::vector<SubpathType> subs;
		Parse_Path(d, subs, 24);
		double top = 1e9, bottom = -1e9;
		for (SubpathType const & sp : subs) for (PointType const & p : sp.Points) {top = std::min(top, p.Y); bottom = std::max(bottom, p.Y);}
		std::vector<float> const face = Mark_Coverage(w, h, [&](Gdiplus::Graphics & g) {
			g.SetTransform(&glyphs);
			Gdiplus::SolidBrush brush(Gdiplus::Color(255, 255, 255, 255));
			Gdiplus::GraphicsPath path(Gdiplus::FillModeWinding);
			Mark_Path(path, d, true);
			g.FillPath(&brush, &path);
		});
		for (int y = 0; y < h; y++) {
			// The gradient runs down the letter's box; skewX leaves y alone, so each device row has one colour.
			unsigned const rgb = Gradient_At(((y + 0.5) / s - top) / std::max(1e-6, bottom - top), nod);
			std::vector<float> row(face.begin() + (size_t)y * w, face.begin() + (size_t)(y + 1) * w);
			std::vector<float> part(rgba.begin() + (size_t)y * w * 4, rgba.begin() + (size_t)(y + 1) * w * 4);
			double const k = keep[(size_t)y];
			Mark_Over(part, row, rgb, k, nullptr, w);
			std::copy(part.begin(), part.end(), rgba.begin() + (size_t)y * w * 4);
		}
		std::vector<float> const edge = Mark_Coverage(w, h, [&](Gdiplus::Graphics & g) {
			g.SetTransform(&glyphs);
			Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), (float)W3N_EDGE_STROKE);
			pen.SetLineJoin(Gdiplus::LineJoinRound);
			Gdiplus::GraphicsPath path(Gdiplus::FillModeWinding);
			Mark_Path(path, d, true);
			g.DrawPath(&pen, &path);
		});
		Mark_Over(rgba, edge, W3N_EDGE_RGB, 1.0, keep.data(), w);
	}

	// The highlight lines, over the split.
	for (LineType const & l : W3N_LINES) {
		std::vector<float> const line = Mark_Coverage(w, h, [&](Gdiplus::Graphics & g) {
			g.SetTransform(&glyphs);
			Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), (float)l.Width);
			g.DrawLine(&pen, (float)l.X1, (float)l.Y1, (float)l.X2, (float)l.Y2);
		});
		Mark_Over(rgba, line, l.Rgb, l.Opacity, nullptr, w);
	}

	Bevel(rgba, w, h, s);
	pic.Pixels.resize((size_t)w * h);
	for (size_t i = 0; i < pic.Pixels.size(); i++) {
		auto c8 = [&](int c) {return((uint32_t)std::clamp((int)std::lround(rgba[i * 4 + c] * 255.0f), 0, 255));};
		uint32_t const a = c8(3);
		pic.Pixels[i] = (a << 24) | (std::min(c8(0), a) << 16) | (std::min(c8(1), a) << 8) | std::min(c8(2), a);
	}
	return(pic);
}

HoloMarkPictureType Build_Faction(bool nod, int height)
{
	using namespace HoloMark;
	HoloMarkPictureType pic;
	double const s = height / 100.0;
	pic.Width = pic.Height = height;
	Gdiplus::Matrix const m((float)s, 0.0f, 0.0f, (float)s, 0.0f, 0.0f);
	std::vector<float> const fill = Mark_Coverage(height, height, [&](Gdiplus::Graphics & g) {
		g.SetTransform(&m);
		Gdiplus::SolidBrush brush(Gdiplus::Color(255, 255, 255, 255));
		ShapeType const * shapes = nod ? NOD_SHAPES : GDI_SHAPES;
		for (int i = 0; i < 3; i++) {
			ShapeType const & shape = shapes[i];
			Gdiplus::GraphicsPath path(shape.EvenOdd ? Gdiplus::FillModeAlternate : Gdiplus::FillModeWinding);
			Mark_Path(path, shape.D, true);
			g.FillPath(&brush, &path);
		}
	});
	std::vector<float> cut((size_t)height * height, 0.0f);
	if (!nod) {
		cut = Mark_Coverage(height, height, [&](Gdiplus::Graphics & g) {
			g.SetTransform(&m);
			Gdiplus::SolidBrush brush(Gdiplus::Color(255, 255, 255, 255));
			for (char const * d : GDI_CUT_POLYGONS) {
				Gdiplus::GraphicsPath path(Gdiplus::FillModeWinding);
				Mark_Path(path, d, true);
				g.FillPath(&brush, &path);
			}
			for (CutLineType const & l : GDI_CUT_LINES) {
				Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), (float)l.Width);
				pen.SetLineJoin(Gdiplus::LineJoinMiter);
				Gdiplus::GraphicsPath path(Gdiplus::FillModeWinding);
				Mark_Path(path, l.D, false);
				g.DrawPath(&pen, &path);
			}
		});
	}
	pic.Pixels.resize(fill.size());
	for (size_t i = 0; i < fill.size(); i++) {
		uint32_t const a = (uint32_t)std::clamp((int)std::lround(fill[i] * (1.0f - cut[i]) * 255.0f), 0, 255);
		pic.Pixels[i] = (a << 24) | (a << 16) | (a << 8) | a;
	}
	return(pic);
}

HoloMarkPictureType Build_Cabal(int height)
{
	using namespace HoloMark;
	HoloMarkPictureType pic;
	double const s = height / CABAL_VIEW_H;
	int const w = std::max(4, (int)std::lround(CABAL_VIEW_W * s));
	pic.Width = w;
	pic.Height = height;
	Gdiplus::Matrix const m((float)s, 0.0f, 0.0f, (float)s, 0.0f, 0.0f);
	std::vector<float> const fill = Mark_Coverage(w, height, [&](Gdiplus::Graphics & g) {
		g.SetTransform(&m);
		Gdiplus::SolidBrush brush(Gdiplus::Color(255, 255, 255, 255));
		Gdiplus::GraphicsPath path(Gdiplus::FillModeWinding);
		Mark_Path(path, CABAL_SHAPES[0].D, true);
		g.FillPath(&brush, &path);
	});
	pic.Pixels.resize(fill.size());
	for (size_t i = 0; i < fill.size(); i++) {
		uint32_t const a = (uint32_t)std::clamp((int)std::lround(fill[i] * 255.0f), 0, 255);
		pic.Pixels[i] = (a << 24) | (a << 16) | (a << 8) | a;
	}
	return(pic);
}

HoloMarkPictureType const & Mark_Picture(HoloMarkType mark, int height)
{
	static std::vector<std::pair<long, HoloMarkPictureType>> cache;
	long const key = (long)mark * 100000L + height;
	for (auto const & entry : cache) if (entry.first == key) return(entry.second);
	if (cache.size() >= 32) cache.erase(cache.begin());
	if (mark == HOLO_MARK_CABAL) {
		cache.emplace_back(key, Build_Cabal(height));
	} else {
		bool const w3n = mark == HOLO_MARK_W3N || mark == HOLO_MARK_W3N_NOD;
		cache.emplace_back(key, w3n ? Build_W3N(height, mark == HOLO_MARK_W3N_NOD) : Build_Faction(mark == HOLO_MARK_NOD, height));
	}
	return(cache.back().second);
}

} // namespace


float Holo_Mark_Width(HoloMarkType mark, float h)
{
	if (mark == HOLO_MARK_W3N || mark == HOLO_MARK_W3N_NOD) return((float)(h * HoloMark::W3N_VIEW_W / HoloMark::W3N_VIEW_H));
	if (mark == HOLO_MARK_CABAL) return((float)(h * HoloMark::CABAL_VIEW_W / HoloMark::CABAL_VIEW_H));
	return(h);
}


float Holo_Draw_Mark(ShellCanvasClass & canvas, HoloMarkType mark, float x, float y, float h, unsigned rgb, int alpha)
{
	float scale, offx, offy;
	canvas.Get_Transform(scale, offx, offy);
	int const dh = std::max(4, (int)std::lround(h * scale));
	int const dx = (int)std::lround(offx + x * scale);
	int const dy = (int)std::lround(offy + y * scale);
	HoloMarkPictureType const & pic = Mark_Picture(mark, dh);
	bool const w3n = mark == HOLO_MARK_W3N || mark == HOLO_MARK_W3N_NOD;
	if (w3n && alpha >= 255) {
		canvas.Draw_Premultiplied(pic.Pixels.data(), pic.Width, pic.Height, dx, dy);
	} else {
		// A faction mark in its ink (or the W3N mark faded): the coverage times the colour.
		std::vector<uint32_t> tinted(pic.Pixels.size());
		unsigned const r = (rgb >> 16) & 0xFF, g = (rgb >> 8) & 0xFF, b = rgb & 0xFF;
		for (size_t i = 0; i < tinted.size(); i++) {
			uint32_t const p = pic.Pixels[i];
			unsigned const a = ShellBlend::Mul_255(p >> 24, (unsigned)std::clamp(alpha, 0, 255));
			if (w3n) {
				tinted[i] = (a << 24) | (ShellBlend::Mul_255((p >> 16) & 0xFF, (unsigned)alpha) << 16) | (ShellBlend::Mul_255((p >> 8) & 0xFF, (unsigned)alpha) << 8) | ShellBlend::Mul_255(p & 0xFF, (unsigned)alpha);
			} else {
				tinted[i] = (a << 24) | (ShellBlend::Mul_255(r, a) << 16) | (ShellBlend::Mul_255(g, a) << 8) | ShellBlend::Mul_255(b, a);
			}
		}
		canvas.Draw_Premultiplied(tinted.data(), pic.Width, pic.Height, dx, dy);
	}
	return((float)pic.Width / (scale > 0.0f ? scale : 1.0f));
}


void Holo_Draw_Epic_Region(ShellCanvasClass & canvas, float x, float y, float radius, int alpha)
{
	float const diamond[] = {x, y - radius, x + radius, y, x, y + radius, x - radius, y};
	canvas.Polygon_Any(diamond, 4, 0x041821, alpha);
	canvas.Polyline(diamond, 4, radius * 0.22f, HoloRelays::EPIC_INK, alpha, true);
	canvas.Ellipse(x, y, radius * 0.29f, radius * 0.29f, HoloRelays::EPIC_INK, alpha);
}


double HoloTweenType::Value(double now) const
{
	double const p = HoloAnim::Progress(now, Start, Length);
	return(From + (To - From) * (Out ? HoloAnim::Out(p) : HoloAnim::Ease(p)));
}


void HoloTweenType::Target(double to, double now, double length, bool out)
{
	if (to == To) return;
	From = Value(now);
	To = to;
	Start = now;
	Length = length;
	Out = out;
}


bool Shell_Holo_Available(void)
{
	return(Options.HoloShell && Video_Shell_Available());
}


ShellThemeMode Wdt_Locked_Theme(int tour_side, int fallback_option)
{
	if (tour_side == 3 || tour_side == 5) return(SHELL_THEME_NOD);
	if (tour_side == 2) return(SHELL_THEME_GDI);
	return(Shell_Resolve_Theme_Option(fallback_option, 0) == SHELL_THEME_NOD ? SHELL_THEME_NOD : SHELL_THEME_GDI);
}


ShellThemeMode Shell_Resolve_Theme(int tourside)
{
	return(Shell_Resolve_Theme_Option(Options.ShellTheme, tourside));
}


ShellThemeMode Shell_Match_Theme(void)
{
	if (Options.ShellTheme != 0 || PlayerPtr == nullptr || PlayerPtr->IsObserver) return(Shell_Resolve_Theme(0));
	bool const nod = PlayerPtr->ActLike == HOUSE_BAD || (PlayerPtr->Class != nullptr &&
		(PlayerPtr->Class->Side == SIDE_NOD || PlayerPtr->Class->House == HOUSE_BAD));
	return(nod ? SHELL_THEME_NOD : SHELL_THEME_GDI);
}


int Shell_Scheme_Side(int tourside)
{
	return(Shell_Resolve_Theme(tourside) == SHELL_THEME_NOD ? 1 : 0);
}


void Holo_Load_Territories(WDTTourType const & tour, std::vector<HoloTour::LogEntryType> const & log, HoloTerritoryType * terr)
{
	int owners[HoloTour::SLOTS] = {};
	for (int x = 0; x < HoloTour::SLOTS && x < WDT_TOUR_SLOTS; x++) owners[x] = tour.Territory[x].Owner;
	for (int x = 0; x < HOLO_TERRITORIES && x < WDT_TOUR_SLOTS; x++) {
		WDTTourTerritoryType const & t = tour.Territory[x];
		HoloTerritoryType & h = terr[x];
		h.Tag = WDT_Slot_Tag(x);
		h.Name = t.Name;
		h.Profile = t.Profile;
		int const lean = t.Owner == HoloTour::CONTESTED ? HoloTour::Lean(x, owners, t.AdjacentCount, t.Adjacent, log) : 0;
		h.Code = (t.Owner == HoloTour::GDI || t.Owner == HoloTour::NOD || t.Owner == HoloTour::CONTESTED) ? HoloTour::Code(t.Owner, lean) : 0;
	}
}


HoloShellClass & HoloShellClass::Get(void)
{
	static HoloShellClass _holo;
	return(_holo);
}


/*
**	The one performance-counter read of the shell clock. Presentation only: nothing in the simulation reads it.
*/
static long long Holo_Counter(void)
{
	LARGE_INTEGER value;
	QueryPerformanceCounter(&value);
	return(value.QuadPart);
}


namespace {

static int const WORDMARK_RW = 688;
static int const WORDMARK_RH = 360;
static int const SPIN_COLS = 10;
static int const SPIN_ROWS = 12;
static int const SPIN_FRAMES = SPIN_COLS * SPIN_ROWS;
static int const SPIN_ATLAS_COLS = 16;
static int const SPIN_ATLAS_ROWS = 8;
static int const SPIN_ATLAS_CELL = 256;	// the largest; a sheet of 128 pixel cells takes a quarter of the memory
static double const SPIN_TURN = SPIN_FRAMES / 30.0;	// seconds until a logo faces front again

struct SpinKindType {
	wchar_t const * File;
	bool Reverse;	// Nod's side turns the other way
};
static SpinKindType const SPIN_KINDS[SPIN_COUNT] = {
	{L"Shell\\EMBLEM_GDI_SPIN.PNG", false},
	{L"Shell\\EMBLEM_NOD_SPIN.PNG", true},
	{L"Shell\\EVA_SPIN.PNG", false},
	{L"Shell\\CABAL_SPIN.PNG", true},
	{L"Shell\\EMBLEM_GDI_FS_SPIN.PNG", false},
	{L"Shell\\EMBLEM_NOD_FS_SPIN.PNG", true},
};

struct SpinSheetType {
	bool Tried = false;
	bool Ready = false;
	int Cell = 192;
	std::vector<uint32_t> Frames;	// SPIN_FRAMES contiguous Cell x Cell premultiplied PARGB frames
};

struct PredecodeStagingType {
	std::mutex Mu;
	int ActiveWorkers = 0;
	bool CastReady = false;
	int CastSrcW = 0;
	int CastSrcH = 0;
	std::vector<uint32_t> CastBase;
	std::vector<uint8_t> CastMask;
	bool FlameReady = false;
	int FlameW = 0;
	int FlameH = 0;
	std::vector<uint32_t> FlamePx;
	bool SpinReady[SPIN_COUNT] = {};
	SpinSheetType SpinSheets[SPIN_COUNT];
};

// Declared before _ParkedGlobes so parked futures finish joining before _Predecode is destroyed.
PredecodeStagingType _Predecode;

// Set when the menu lets go of a globe still being built: the worker stops at its next pass.
using GlobeCancelType = std::atomic<bool>;
std::shared_ptr<GlobeCancelType> _GlobeCancel;

// Builds let go of before they finished; collected (and freed) once done, never waited for on a menu exit.
std::vector<std::future<HoloGlobeDataType *>> _ParkedGlobes;

void Collect_Parked_Globes(void)
{
	std::erase_if(_ParkedGlobes, [](std::future<HoloGlobeDataType *> & job) {
		if (job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return(false);
		delete job.get();
		return(true);
	});
}

} // namespace


// Taken while the program's statics are made, before the first screen: the start of the session.
static long long const _SessionOrigin = Holo_Counter();


double HoloShellClass::Session(void)
{
	LARGE_INTEGER value;
	QueryPerformanceFrequency(&value);
	return((double)(Holo_Counter() - _SessionOrigin) / (double)std::max<long long>(1, value.QuadPart));
}


HoloShellClass::HoloShellClass(void) :
	Origin(0),
	Frequency(1),
	Last(0.0),
	Clock(0.0),
	Frozen(false),
	Page(),
	PageFront(HOLO_PAGE_A),
	PageValid{false, false},
	PageStart(-10.0),
	PageLength(0.0),
	Generation(0),
	Sprite(),
	SpriteRect(),
	SpriteValid(),
	Frame(),
	EntryStart(-10.0),
	UnderPass(nullptr),
	UnderContext(nullptr),
	InUnder(false),
	Modal(false),
	GlobeJob(),
	GlobeStarted(false),
	GlobeReady(false),
	GlobeGeneration(0),
	Ids(),
	Terr(),
	State(),
	Selected(-1),
	Hot(-1),
	Globe(),
	GlobeClip(),
	GlobePlaced(false),
	TLat(40.0),
	TLon(-98.0),
	MonoMix(1.0),
	NodMix(0.0),
	Corona(),
	CoronaTime(0.0),
	PulseGen(),
	PointerX(0.0),
	PointerY(0.0),
	LatticeMouseX(0.0),
	LatticeMouseY(0.0),
	Yaw(0.0),
	YawLon(0.0),
	YawSet(false),
	Pulses(),
	Hud()
{
	LARGE_INTEGER value;
	QueryPerformanceFrequency(&value);
	Frequency = std::max<long long>(1, value.QuadPart);
	Origin = Holo_Counter();
}


HoloShellClass::~HoloShellClass(void)
{
	if (_GlobeCancel) {
		_GlobeCancel->store(true, std::memory_order_relaxed);
	}
	if (GlobeJob.valid()) {
		delete GlobeJob.get();
	}
	for (std::future<HoloGlobeDataType *> & job : _ParkedGlobes) {
		if (job.valid()) {
			delete job.get();
		}
	}
	_ParkedGlobes.clear();
}


double HoloShellClass::Now(void) const
{
	return(Clock);
}


double HoloShellClass::Tick(double media_time)
{
	double const now = (double)(Holo_Counter() - Origin) / (double)Frequency;
	double const elapsed = media_time >= 0.0 ? media_time - Clock : now - Last;
	double const dt = Frozen ? 1.0 / 60.0 : std::clamp(elapsed, 0.0, 0.1);
	Last = now;
	Clock = media_time >= 0.0 ? media_time : Clock + dt;
	return(dt);
}


ShellCanvasClass & HoloShellClass::Begin_Page(int width, int height, float scale, float offx, float offy)
{
	PageOwner = nullptr;
	Page.Resize(width, height, true);
	Page.Clear_Clip();
	Page.Clear_Transparent();
	Page.Set_Transform(scale, offx, offy);
	return(Page);
}


void HoloShellClass::Commit_Page(double seconds)
{
	Page.Sync();
	int const back = PageFront == HOLO_PAGE_A ? HOLO_PAGE_B : HOLO_PAGE_A;
	if (AccessOptions.ReduceFlashes != ACCESS_FLASHES_FULL) seconds = PageLength = 0.0;
	bool const fade = seconds > 0.0 && PageValid[PageFront - HOLO_PAGE_A];
	int const target = fade ? back : PageFront;
	GpuShell_Upload(target, Page.Get_Pixels(), Page.Get_Width(), Page.Get_Height());
	PageValid[target - HOLO_PAGE_A] = true;
	if (fade) {
		PageFront = target;
		PageStart = Clock;
		PageLength = seconds;
	}
	Generation = GpuShell_Generation();
}


bool HoloShellClass::Can_Reuse_Page(int width, int height, void const * owner) const
{
	if (owner == nullptr || PageOwner != owner) {
		return(false);
	}
	if (!PageValid[PageFront - HOLO_PAGE_A] || !GpuShell_Has_Layer(PageFront)) {
		return(false);
	}
	if (Page.Get_Width() != width || Page.Get_Height() != height) {
		return(false);
	}
	int lw = 0, lh = 0;
	if (!GpuShell_Layer_Size(PageFront, &lw, &lh) || lw != width || lh != height) {
		return(false);
	}
	return(HoloAnim::Progress(Clock, PageStart, PageLength) >= 1.0);
}


ShellCanvasClass & HoloShellClass::Reuse_Page(int width, int height, float scale, float offx, float offy)
{
	Page.Resize(width, height, true);
	Page.Clear_Clip();
	Page.Set_Transform(scale, offx, offy);
	return(Page);
}


void HoloShellClass::Commit_Page_Rects(HoloRectType const * rects, int count)
{
	Page.Sync();
	float scale = 1.0f, offx = 0.0f, offy = 0.0f;
	Page.Get_Transform(scale, offx, offy);
	int const pw = Page.Get_Width();
	int const ph = Page.Get_Height();
	uint32_t const * px = Page.Get_Pixels();
	for (int i = 0; i < count; ++i) {
		HoloRectType const & r = rects[i];
		int const x0 = std::max(0, (int)std::floor(offx + r.X * scale));
		int const y0 = std::max(0, (int)std::floor(offy + r.Y * scale));
		int const x1 = std::min(pw, (int)std::ceil(offx + (r.X + r.W) * scale));
		int const y1 = std::min(ph, (int)std::ceil(offy + (r.Y + r.H) * scale));
		if (x1 > x0 && y1 > y0) {
			GpuShell_Upload_Rect(PageFront, px, pw, x0, y0, x1 - x0, y1 - y0);
		}
	}
}


bool HoloShellClass::Layers_Lost(void)
{
	if (Generation == GpuShell_Generation() && PageValid[PageFront - HOLO_PAGE_A] && GpuShell_Has_Layer(PageFront)) {
		return(false);
	}
	PageValid[0] = PageValid[1] = false;
	PageStart = -10.0;
	std::fill(std::begin(SpriteValid), std::end(SpriteValid), false);
	return(true);
}


ShellCanvasClass & HoloShellClass::Begin_Sprite(int slot, HoloRectType const & rect)
{
	slot = std::clamp(slot, 0, HOLO_SPRITE_COUNT - 1);
	float const scale = Frame.Scale > 0.0f ? Frame.Scale : 1.0f;
	int const x0 = (int)std::floor(Frame.OffX + rect.X * scale);
	int const y0 = (int)std::floor(Frame.OffY + rect.Y * scale);
	int const x1 = (int)std::ceil(Frame.OffX + (rect.X + rect.W) * scale);
	int const y1 = (int)std::ceil(Frame.OffY + (rect.Y + rect.H) * scale);
	Sprite.Resize(std::max(1, x1 - x0), std::max(1, y1 - y0), true);
	Sprite.Clear_Clip();
	Sprite.Clear_Transparent();
	Sprite.Set_Transform(scale, Frame.OffX - x0, Frame.OffY - y0);
	SpriteRect[slot] = {(x0 - Frame.OffX) / scale, (y0 - Frame.OffY) / scale, (x1 - x0) / scale, (y1 - y0) / scale};
	return(Sprite);
}


void HoloShellClass::Commit_Sprite(int slot)
{
	slot = std::clamp(slot, 0, HOLO_SPRITE_COUNT - 1);
	Sprite.Sync();
	GpuShell_Upload(HOLO_SPRITE_0 + slot, Sprite.Get_Pixels(), Sprite.Get_Width(), Sprite.Get_Height());
	SpriteValid[slot] = true;
}


void HoloShellClass::Add_Sprite(int slot, float opacity, float dy)
{
	if (slot < 0 || slot >= HOLO_SPRITE_COUNT || !SpriteValid[slot]) return;
	HoloDrawType draw;
	draw.Kind = HOLO_DRAW_TEXTURE;
	draw.Layer = HOLO_SPRITE_0 + slot;
	draw.Rect = SpriteRect[slot];
	draw.Rect.Y += dy;
	draw.Opacity = opacity;
	Add_Draw(draw);
}


bool HoloShellClass::Has_Sprite(int slot) const
{
	return(slot >= 0 && slot < HOLO_SPRITE_COUNT && SpriteValid[slot]);
}


HoloFrameType & HoloShellClass::Begin_Frame(float scale, float offx, float offy)
{
	Frame = HoloFrameType();
	Frame.Active = true;
	Frame.Time = (float)Clock;
	Frame.Scale = scale;
	Frame.OffX = offx;
	Frame.OffY = offy;
	return(Frame);
}


HoloRectType HoloShellClass::Screen_Rect(void) const
{
	float const scale = Frame.Scale > 0.0f ? Frame.Scale : 1.0f;
	float const x = std::max(0.0f, Frame.OffX / scale);
	float const y = std::max(0.0f, Frame.OffY / scale);
	return {-x, -y, SHELL_DESIGN_WIDTH + 2.0f * x, SHELL_DESIGN_HEIGHT + 2.0f * y};
}


void HoloShellClass::Add_Page(void)
{
	Frame.PageStart = Frame.DrawCount;
	double const p = HoloAnim::Ease(HoloAnim::Progress(Clock, PageStart, PageLength));
	int const back = PageFront == HOLO_PAGE_A ? HOLO_PAGE_B : HOLO_PAGE_A;
	HoloDrawType draw;
	draw.Rect = {-Frame.OffX / Frame.Scale, -Frame.OffY / Frame.Scale, (float)Page.Get_Width() / Frame.Scale, (float)Page.Get_Height() / Frame.Scale};
	if (p < 1.0 && PageValid[back - HOLO_PAGE_A]) {
		draw.Kind = HOLO_DRAW_CROSSFADE;
		draw.Layer = back;
		draw.AltLayer = PageFront;
		draw.Opacity = (float)p;
		Add_Draw(draw);
		return;
	}
	draw.Kind = HOLO_DRAW_TEXTURE;
	draw.Layer = PageFront;
	draw.Opacity = 1.0f;
	Add_Draw(draw);
}


void HoloShellClass::Add_Draw(HoloDrawType const & draw)
{
	if (Frame.DrawCount < HOLO_MAX_DRAWS) {
		Frame.Draws[Frame.DrawCount++] = draw;
	}
}


void HoloShellClass::Add_Device_Draw(HoloDrawType draw)
{
	float const scale = Frame.Scale > 0.0f ? Frame.Scale : 1.0f;
	draw.Rect = {(draw.Rect.X - Frame.OffX) / scale, (draw.Rect.Y - Frame.OffY) / scale, draw.Rect.W / scale, draw.Rect.H / scale};
	Add_Draw(draw);
}


void HoloShellClass::Add_Fill(float x, float y, float w, float h, uint32_t argb, float opacity)
{
	HoloDrawType draw;
	draw.Kind = HOLO_DRAW_FILL;
	draw.Rect = {x, y, w, h};
	draw.Argb = argb;
	draw.Opacity = opacity;
	Add_Draw(draw);
}


void HoloShellClass::Add_Radial(float cx, float cy, float rx, float ry, uint32_t rgb, int alpha_center, int alpha_mid, float mid_stop, int alpha_edge, float opacity)
{
	if (rx <= 0.0f || ry <= 0.0f || opacity <= 0.0f) return;
	HoloDrawType draw;
	draw.Kind = HOLO_DRAW_RADIAL;
	draw.Rect = {cx - rx, cy - ry, rx * 2.0f, ry * 2.0f};
	draw.Argb = rgb & 0xFFFFFFu;
	draw.Opacity = opacity;
	draw.U0 = std::clamp(alpha_center / 255.0f, 0.0f, 1.0f);
	draw.V0 = std::clamp(alpha_mid / 255.0f, 0.0f, 1.0f);
	draw.U1 = std::clamp(mid_stop, 0.001f, 0.999f);
	draw.V1 = std::clamp(alpha_edge / 255.0f, 0.0f, 1.0f);
	Add_Draw(draw);
}


void HoloShellClass::Present(void)
{
	if (!Video_Shell_Presenting()) {
		// Only a deliberate handover populated the legacy surface. An incidental present can leave it black.
		EntryStart = HandedOver ? Clock : -10.0;
		HandedOver = false;
		CoverStart = -10.0;
		CoverTaken = false;
	}
	bool const no_motion = (AccessOptions.ReduceFlashes != ACCESS_FLASHES_FULL);
	Frame.Entry = no_motion ? 0.0f : (float)(1.0 - HoloAnim::Ease(HoloAnim::Progress(Clock, EntryStart, 0.25)));
	Start_Cover();
	Frame.Motion = CoverMotion;
	Frame.Origin = CoverOrigin;
	Frame.PreviousLayout = CoverLayout;
	Frame.Destination = CoverDestination;
	Frame.Dim = CoverDim;
	if (no_motion) CoverStart = -10.0;
	Frame.Cover = (float)(1.0 - HoloAnim::Progress(Clock, CoverStart, HoloAnim::Duration(CoverMotion)));
	// A dialog over the holotable: its canvas, with the darkened surround, on top of everything.
	if (Modal && GpuShell_Has_Layer(HOLO_MODAL) && Frame.Scale > 0.0f) {
		Frame.Layout = {};
		Frame.Layout.Parts = ModalParts;
		Frame.Layout.ModalFill = ModalFill;
		HoloDrawType draw;
		draw.Kind = HOLO_DRAW_TEXTURE;
		draw.Layer = HOLO_MODAL;
		draw.Rect = {-Frame.OffX / Frame.Scale, -Frame.OffY / Frame.Scale, (float)HiddenSurface->Get_Width() / Frame.Scale,
			(float)HiddenSurface->Get_Height() / Frame.Scale};
		if (Frame.DrawCount >= HOLO_MAX_DRAWS) Frame.DrawCount = HOLO_MAX_DRAWS - 1;
		Add_Draw(draw);
		for (HoloDrawType const & logo : ModalLogos) Add_Device_Draw(logo);
	}
	GpuShell_Set_Frame(Frame);
	if (Video_Present_Shell()) {
		PageValid[0] = PageValid[1] = false;
	}
}


void HoloShellClass::Release(void)
{
	// A build still running is told to stop and parked, not waited for: leaving the menu does not stall.
	if (GlobeJob.valid()) {
		if (_GlobeCancel) _GlobeCancel->store(true, std::memory_order_relaxed);
		_ParkedGlobes.push_back(std::move(GlobeJob));
		GlobeJob = std::future<HoloGlobeDataType *>();
	}
	_GlobeCancel.reset();
	Collect_Parked_Globes();
	GlobeStarted = GlobeReady = false;
	Ids.clear();
	Ids.shrink_to_fit();
	Pulses.clear();
	Hud.Resize(1, 1, true);
	GlobeLabels.clear();
	GlobeLabelDraws.clear();
	GlobeLabelScale = 0.0f;
	CampaignStageName.clear();
	CampaignStageGen = 0;
	CampaignBox[0] = CampaignBox[1] = CampaignBox[2] = CampaignBox[3] = 0.0f;
	CampaignTargetKeys.clear();
	CampaignCards.clear();
	CampaignCardDraws.clear();
	CampaignCardScale = 0.0f;
	CampaignCardGen = 0;
	OrderLabelKey.clear();
	HudLastInteractKey.clear();
	HudLastPoseKey.clear();
	HudLastArea = {};
	HudLastOrderHit = {};
	HudLastGen = 0;
	HudLastScrimActive = false;
	HudLastScrimTour = false;
	Page.Resize(1, 1, true);
	Sprite.Resize(1, 1, true);
	ChipBoard.Resize(1, 1, true);
	ChipOverlay.Resize(1, 1, true);
	ArchiveCanvas.Resize(1, 1, true);
	WordmarkCanvas.Resize(1, 1, true);
	ChipBoardTheme = -1;
	ChipBoardW = 0;
	ChipBoardH = 0;
	ChipBoardGen = 0;
	ChipOverlayTime = -10.0;
	ArchiveOverlayKey.clear();
	ArchiveOverlayScale = 0.0f;
	ArchiveOverlayGen = 0;
	WordmarkFrame = -999;
	WordmarkGen = 0;
	for (SpinCacheType & sc : SpinCache) sc = SpinCacheType();
	std::fill(std::begin(SpinAtlasGen), std::end(SpinAtlasGen), 0u);
	std::fill(std::begin(SpriteValid), std::end(SpriteValid), false);
	PageValid[0] = PageValid[1] = false;
	PageStart = -10.0;
	CoverTaken = false;
	CoverStart = EntryStart = -10.0;
	HandedOver = false;
	PendingOrigin = {};
	Frame = HoloFrameType();
	GpuShell_Set_Frame(Frame);
	GpuShell_Release();
	// Nothing of the holotable is left to present again.
	Video_Shell_Stop();
}


void HoloShellClass::Hand_Over(void)
{
	if (!Frame.Active || !Video_Shell_Presenting() || !GpuShell_Ready() || HiddenSurface == nullptr) {
		return;
	}

	/*
	**	The frame on screen is presented again with a copy requested; the read-back lands a frame
	**	or two later, so it is presented (unchanged) until then. The 16-bit surface gets it with
	**	the rule the shell's canvases use (Copy_To_16), so the next screen's backdrop is this frame.
	*/
	Frame.Entry = 0.0f;
	Frame.Cover = 0.0f;
	GpuShell_Request_Capture();
	uint32_t const * pixels = nullptr;
	int width = 0;
	int height = 0;
	bool landed = false;
	for (int attempt = 0; attempt < 8 && !landed; attempt++) {
		GpuShell_Set_Frame(Frame);
		Video_Present_Shell();
		landed = GpuShell_Take_Capture(&pixels, &width, &height);
	}
	// From here the frame is the 16-bit surface's: the presents below, and any that fall due before the next screen
	// draws, show it (the holotable frame repeated would keep the frame texture of the last 16-bit present, an
	// older screen).
	Video_Shell_Stop();
	/*
	**	Without a read-back the 16-bit surface gets the flat shell backdrop instead, presented once, so that
	**	the next screen's backdrop and any present that falls due before it draws are not an older frame.
	*/
	auto fallback = [] {
		Shell_Draw_Backdrop(*HiddenSurface);
		Video_Present_Surface_Now(HiddenSurface);
	};
	if (!landed) {
		DebugString("Shell: the holotable frame was not read back; the next screen gets the flat backdrop\n");
		fallback();
		return;
	}
	GpuShell_Start_Exit_Fade(0.25);
	if (width != HiddenSurface->Get_Width() || height != HiddenSurface->Get_Height()) {
		DebugString("Shell: holotable read-back %dx%d does not fit the %dx%d surface\n", width, height,
			HiddenSurface->Get_Width(), HiddenSurface->Get_Height());
		fallback();
	} else if (uint8_t * dest = (uint8_t *)HiddenSurface->Lock()) {
		bool const is565 = Shell_Surface_Is_565();
		int const stride = HiddenSurface->Stride() / 2;
		for (int row = 0; row < height; row++) {
			uint32_t const * source = pixels + (size_t)row * width;
			uint16_t * target = (uint16_t *)dest + (size_t)row * stride;
			for (int column = 0; column < width; column++) {
				uint32_t const pixel = source[column];
				target[column] = is565
					? (uint16_t)(((pixel >> 8) & 0xF800) | ((pixel >> 5) & 0x07E0) | ((pixel >> 3) & 0x001F))
					: (uint16_t)(((pixel >> 9) & 0x7C00) | ((pixel >> 6) & 0x03E0) | ((pixel >> 3) & 0x001F));
			}
		}
		HiddenSurface->Unlock();
		// Shown once as a 16-bit frame (bypassing present throttle), so the read-back lands in _FrameTexture before fade ticks.
		Video_Present_Surface_Now(HiddenSurface);
		HandedOver = true;
	} else {
		fallback();
	}
}


static bool Draw_Spin_Frame(ShellCanvasClass & canvas, int kind, float x, float y, float size, int frame, int alpha, std::array<int, 2> const & next = { -1, -1 });

/// <summary>
/// A page of rows or panes moves out as its own picture, without what the passes draw over it. The logos of the last
/// frame are put on it first, as they stand.
/// </summary>
void HoloShellClass::Put_Logos_On_Page(void)
{
	if (Frame.Layout.Deck.W <= 0.0f && Frame.Layout.Sidebar.W <= 0.0f) return;
	if (Frame.PageStart < 0 || Frame.PageStart >= Frame.DrawCount || Frame.Draws[Frame.PageStart].Kind != HOLO_DRAW_TEXTURE
		|| Frame.Draws[Frame.PageStart].Layer != PageFront) return;
	bool drawn = false;
	for (int i = Frame.PageStart + 1; i < Frame.DrawCount; i++) {
		HoloDrawType & draw = Frame.Draws[i];
		int const kind = draw.Layer - HOLO_SPIN_GDI;
		// One cut by a tip or a list is not whole, and stays off.
		if (draw.Kind != HOLO_DRAW_TEXTURE || kind < 0 || kind >= SPIN_COUNT || std::fabs(draw.Rect.W - draw.Rect.H) > 1.5f / Frame_Scale()) continue;
		int const frame = (int)(draw.V0 * SPIN_ATLAS_ROWS) * SPIN_ATLAS_COLS + (int)(draw.U0 * SPIN_ATLAS_COLS);
		if (!drawn) Page.Clear_Clip();
		if (Draw_Spin_Frame(Page, kind, draw.Rect.X, draw.Rect.Y, draw.Rect.W, frame, (int)(draw.Opacity * 255.0f + 0.5f))) {
			drawn = true;
			draw.Opacity = 0.0f;
		}
	}
	if (!drawn) return;
	PageOwner = nullptr;	// no longer the page as its screen drew it
	Page.Sync();
	GpuShell_Upload(PageFront, Page.Get_Pixels(), Page.Get_Width(), Page.Get_Height());
}


HoloRectType HoloShellClass::Take_Cover(HoloAnim::Navigation motion, HoloAnim::Panel destination, float dim)
{
	HoloRectType const origin = PendingOrigin;
	PendingOrigin = {};
	// A second dialog can open before the parent presents a frame of the first dialog closing.
	if (CoverTaken && CoverMotion == HoloAnim::Navigation::CloseDialog && motion == HoloAnim::Navigation::OpenDialog) {
		CoverTaken = false;
		CoverStart = -10.0;
		Frame.Cover = 0.0f;
		return origin;
	}
	// The main menu can capture its last video frame before the child calls Begin.
	if (CoverTaken) return CoverOrigin;
	if (AccessOptions.ReduceFlashes != ACCESS_FLASHES_FULL || !Frame.Active || !Video_Shell_Presenting() || !GpuShell_Ready()) {
		return origin;
	}
	using Motion = HoloAnim::Navigation;
	bool const reversing = Frame.Cover > 0.0f && ((motion == Motion::Back && CoverMotion == Motion::Forward)
		|| (motion == Motion::CloseDialog && CoverMotion == Motion::OpenDialog))
		&& origin.X == CoverOrigin.X && origin.Y == CoverOrigin.Y && origin.W == CoverOrigin.W && origin.H == CoverOrigin.H
		&& GpuShell_Reverse_Cover();
	CoverFrom = reversing ? Frame.Cover : 0.0f;
	CoverOrigin = origin;
	CoverLayout = Frame.Layout;
	CoverDestination = destination;
	CoverDim = dim;
	CoverMotion = motion;
	if (reversing) {
		CoverTaken = true;
		return origin;
	}
	Frame.Entry = 0.0f;
	Frame.Cover = 0.0f;
	Frame.Motion = motion;
	if (motion != Motion::OpenDialog && motion != Motion::CloseDialog) Put_Logos_On_Page();
	GpuShell_Request_Cover();
	GpuShell_Set_Frame(Frame);
	if (Video_Present_Shell()) {
		PageValid[0] = PageValid[1] = false;
	}
	CoverTaken = true;
	return origin;
}


void HoloShellClass::Start_Cover(void)
{
	if (!CoverTaken) return;
	CoverTaken = false;
	CoverStart = Clock - CoverFrom * HoloAnim::Duration(CoverMotion);
}


bool HoloShellClass::Cover_Active(void) const
{
	return(AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL &&
		(CoverTaken || (CoverStart > -9.0 && Clock - CoverStart < HoloAnim::Duration(CoverMotion))));
}


bool HoloShellClass::Can_Modal(void) const
{
	return(UnderPass != nullptr && !InUnder && Frame.Active && Video_Shell_Presenting() && GpuShell_Ready());
}


void HoloShellClass::Run_Under(void)
{
	if (UnderPass == nullptr || InUnder) return;
	InUnder = true;
	UnderPass(UnderContext);
	InUnder = false;
}


void Shell_Holo_Release(void)
{
	HoloShellClass::Get().Release();
}


void Shell_Holo_Hand_Over(void)
{
	HoloShellClass::Get().Hand_Over();
}


/*
**	The globe's rasters (brief 2.7): base R = land fill, G = coast 170 + country lines 120 (added, as
**	the preview's 'lighter'), B = territory edges; all antialiased at the preview's widths, rows from
**	the south as the shader samples them. Ids by the preview's scanline fill. Built on a worker thread
**	with its own GDI+ objects; the shell's canvases are never touched there.
*/
namespace {

bool Read_Shell_File(wchar_t const * name, std::string & out)
{
	wchar_t rel[MAX_PATH];
	_snwprintf_s(rel, MAX_PATH, _TRUNCATE, L"Shell\\%s", name);
	wchar_t path[MAX_PATH * 2];
	if (!Shell_Resolve_File(rel, path, MAX_PATH * 2)) return(false);
	FILE * file = _wfopen(path, L"rb");
	if (file == nullptr) return(false);
	char buffer[65536];
	size_t got = 0;
	while ((got = fread(buffer, 1, sizeof(buffer), file)) > 0) out.append(buffer, got);
	fclose(file);
	return(true);
}


void Add_Rings(Gdiplus::GraphicsPath & path, std::vector<HoloRaster::PathType> const & rings, bool close, int width, int height)
{
	std::vector<Gdiplus::PointF> pts;
	for (HoloRaster::PathType const & ring : rings) {
		pts.clear();
		for (size_t i = 0; i + 1 < ring.size(); i += 2) {
			pts.push_back(Gdiplus::PointF((float)((ring[i + 1] + 180.0) / 360.0 * width), (float)((90.0 - ring[i]) / 180.0 * height)));
		}
		if (pts.size() < 2) continue;
		path.StartFigure();
		path.AddLines(pts.data(), (INT)pts.size());
		if (close) path.CloseFigure();
	}
}


// One pass: clears, draws, and adds value x coverage into one channel of the base (north-up input rows).
template<typename DrawFn>
void Raster_Pass(std::vector<uint32_t> & scratch, int width, int height, std::vector<uint32_t> & base, int shift, int value, DrawFn && draw)
{
	std::fill(scratch.begin(), scratch.end(), 0u);
	{
		Gdiplus::Bitmap bitmap(width, height, width * 4, PixelFormat32bppPARGB, (BYTE *)scratch.data());
		Gdiplus::Graphics g(&bitmap);
		g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
		draw(g);
		g.Flush(Gdiplus::FlushIntentionSync);
	}
	for (int y = 0; y < height; y++) {
		uint32_t const * src = scratch.data() + (size_t)y * width;
		uint32_t * dst = base.data() + (size_t)(height - 1 - y) * width;
		for (int x = 0; x < width; x++) {
			int const cover = (int)(src[x] >> 24);
			if (cover == 0) continue;
			int const add = (cover * value + 127) / 255;
			int const now = (int)((dst[x] >> shift) & 0xFF);
			int const sum = std::min(255, now + add);
			dst[x] = (dst[x] & ~(0xFFu << shift)) | ((uint32_t)sum << shift);
		}
	}
}


bool Decode_Cast_Wordmark_Base(int & src_w, int & src_h, std::vector<uint32_t> & base, std::vector<uint8_t> & mask)
{
	wchar_t path[MAX_PATH * 2];
	if (!Shell_Resolve_File(L"Shell\\TITLE_CAST.PNG", path, MAX_PATH * 2)) return(false);
	Gdiplus::Bitmap cast_bmp(path);
	if (cast_bmp.GetLastStatus() != Gdiplus::Ok || cast_bmp.GetWidth() <= 0 || cast_bmp.GetHeight() <= 0) return(false);
	src_w = (int)cast_bmp.GetWidth();
	src_h = (int)cast_bmp.GetHeight();
	base.assign((size_t)WORDMARK_RW * WORDMARK_RH, 0u);
	mask.assign((size_t)WORDMARK_RW * WORDMARK_RH, 0u);
	{
		Gdiplus::Bitmap base_bmp(WORDMARK_RW, WORDMARK_RH, WORDMARK_RW * 4, PixelFormat32bppPARGB, (BYTE *)base.data());
		Gdiplus::Graphics g(&base_bmp);
		g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
		Gdiplus::ColorMatrix sm = {
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.65f, 0.0f,
			0.0f, 0.0f, 0.0f, 0.0f, 1.0f
		};
		Gdiplus::ImageAttributes sa;
		sa.SetColorMatrix(&sm);
		g.DrawImage(&cast_bmp, Gdiplus::Rect(2, 5, WORDMARK_RW, WORDMARK_RH), 0, 0, src_w, src_h, Gdiplus::UnitPixel, &sa);
		g.DrawImage(&cast_bmp, Gdiplus::Rect(0, 0, WORDMARK_RW, WORDMARK_RH));
		g.Flush(Gdiplus::FlushIntentionSync);
	}
	std::vector<uint32_t> mask_buf((size_t)WORDMARK_RW * WORDMARK_RH, 0u);
	{
		Gdiplus::Bitmap mask_bmp(WORDMARK_RW, WORDMARK_RH, WORDMARK_RW * 4, PixelFormat32bppARGB, (BYTE *)mask_buf.data());
		Gdiplus::Graphics mg(&mask_bmp);
		mg.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
		mg.DrawImage(&cast_bmp, Gdiplus::Rect(0, 0, WORDMARK_RW, WORDMARK_RH));
		mg.Flush(Gdiplus::FlushIntentionSync);
	}
	for (size_t i = 0; i < (size_t)WORDMARK_RW * WORDMARK_RH; ++i) mask[i] = (uint8_t)(mask_buf[i] >> 24);
	return(true);
}

bool Decode_Title_Flame(int & flame_w, int & flame_h, std::vector<uint32_t> & flame_px)
{
	wchar_t path[MAX_PATH * 2];
	if (!Shell_Resolve_File(L"Shell\\TITLE_FLAME.PNG", path, MAX_PATH * 2)) return(false);
	Gdiplus::Bitmap flame_bmp(path);
	if (flame_bmp.GetLastStatus() != Gdiplus::Ok || flame_bmp.GetWidth() <= 0 || flame_bmp.GetHeight() <= 0) return(false);
	int const w = (int)flame_bmp.GetWidth();
	int const h = (int)flame_bmp.GetHeight();
	Gdiplus::BitmapData fd = {};
	Gdiplus::Rect fr(0, 0, w, h);
	if (flame_bmp.LockBits(&fr, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &fd) != Gdiplus::Ok) return(false);
	flame_px.resize((size_t)w * (size_t)h);
	for (int yy = 0; yy < h; ++yy) {
		std::memcpy(flame_px.data() + (size_t)yy * (size_t)w,
			(BYTE const *)fd.Scan0 + (size_t)yy * (size_t)fd.Stride,
			(size_t)w * sizeof(uint32_t));
	}
	flame_bmp.UnlockBits(&fd);
	flame_w = w;
	flame_h = h;
	return(true);
}

bool Decode_Spin_Sheet_Kind(int kind, SpinSheetType & out)
{
	wchar_t path[MAX_PATH * 2];
	if (!Shell_Resolve_File(SPIN_KINDS[std::clamp(kind, 0, SPIN_COUNT - 1)].File, path, MAX_PATH * 2)) return(false);
	Gdiplus::Bitmap bmp(path);
	int const bw = (int)bmp.GetWidth();
	int const bh = (int)bmp.GetHeight();
	if (bmp.GetLastStatus() != Gdiplus::Ok || bw <= 0 || bh <= 0 || (bw % SPIN_COLS) != 0 || (bh % SPIN_ROWS) != 0) {
		return(false);
	}
	int const cell = bw / SPIN_COLS;
	if (cell != bh / SPIN_ROWS || cell <= 0 || cell > SPIN_ATLAS_CELL) {
		return(false);
	}
	Gdiplus::BitmapData data = {};
	Gdiplus::Rect rect(0, 0, bw, bh);
	if (bmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &data) != Gdiplus::Ok) {
		return(false);
	}
	out.Cell = cell;
	out.Frames.resize((size_t)SPIN_FRAMES * (size_t)cell * (size_t)cell, 0u);
	for (int f = 0; f < SPIN_FRAMES; f++) {
		int const col = f % SPIN_COLS;
		int const row = f / SPIN_COLS;
		int const sx = col * cell;
		int const sy = row * cell;
		uint32_t * dst = out.Frames.data() + (size_t)f * (size_t)cell * (size_t)cell;
		for (int yy = 0; yy < cell; yy++) {
			uint32_t const * src_row = (uint32_t const *)((BYTE const *)data.Scan0 + (size_t)(sy + yy) * (size_t)data.Stride) + sx;
			memcpy(dst + (size_t)yy * (size_t)cell, src_row, (size_t)cell * sizeof(uint32_t));
		}
	}
	bmp.UnlockBits(&data);
	out.Ready = true;
	return(true);
}

HoloGlobeDataType * Build_Globe(std::shared_ptr<GlobeCancelType> cancel)
{
	struct PredecodeGuard {
		~PredecodeGuard()
		{
			std::lock_guard<std::mutex> lock(_Predecode.Mu);
			if (_Predecode.ActiveWorkers > 0) {
				--_Predecode.ActiveWorkers;
			}
		}
	} guard;

	auto stop = [&] {return(cancel->load(std::memory_order_relaxed));};

	// Pre-decode shell wordmark, spinner atlases, and campaign map text ahead of heavy globe rastering.
	if (!stop()) {
		bool need = false;
		{
			std::lock_guard<std::mutex> lock(_Predecode.Mu);
			need = !_Predecode.CastReady;
		}
		if (need) {
			int src_w = 0, src_h = 0;
			std::vector<uint32_t> base;
			std::vector<uint8_t> mask;
			bool const ok = Decode_Cast_Wordmark_Base(src_w, src_h, base, mask);
			std::lock_guard<std::mutex> lock(_Predecode.Mu);
			if (!_Predecode.CastReady) {
				if (ok) {
					_Predecode.CastSrcW = src_w;
					_Predecode.CastSrcH = src_h;
					_Predecode.CastBase = std::move(base);
					_Predecode.CastMask = std::move(mask);
				}
				_Predecode.CastReady = true;
			}
		}
	}
	if (!stop()) {
		bool need = false;
		{
			std::lock_guard<std::mutex> lock(_Predecode.Mu);
			need = !_Predecode.FlameReady;
		}
		if (need) {
			int fw = 0, fh = 0;
			std::vector<uint32_t> fpx;
			bool const ok = Decode_Title_Flame(fw, fh, fpx);
			std::lock_guard<std::mutex> lock(_Predecode.Mu);
			if (!_Predecode.FlameReady) {
				if (ok) {
					_Predecode.FlameW = fw;
					_Predecode.FlameH = fh;
					_Predecode.FlamePx = std::move(fpx);
				}
				_Predecode.FlameReady = true;
			}
		}
	}
	for (int kind : { SPIN_EVA, SPIN_CABAL, SPIN_GDI, SPIN_NOD, SPIN_GDI_FS, SPIN_NOD_FS }) {
		if (stop()) break;
		bool need = false;
		{
			std::lock_guard<std::mutex> lock(_Predecode.Mu);
			need = !_Predecode.SpinReady[kind];
		}
		if (!need) continue;
		SpinSheetType sheet;
		Decode_Spin_Sheet_Kind(kind, sheet);
		std::lock_guard<std::mutex> lock(_Predecode.Mu);
		if (!_Predecode.SpinReady[kind]) {
			_Predecode.SpinSheets[kind] = std::move(sheet);
			_Predecode.SpinReady[kind] = true;
		}
	}
	if (!stop()) {
		(void)HoloCampaignMap::Load_Cached();
	}

	HoloGlobeDataType * data = new HoloGlobeDataType;
	if (stop()) return(data);
	std::string vec, map;
	HoloRaster::EarthType earth;
	std::vector<HoloRaster::TerritoryType> terr;
	if (!Read_Shell_File(L"EARTHVEC.BIN", vec) || !HoloRaster::Parse_Earth_Vec((uint8_t const *)vec.data(), vec.size(), earth)) {
		return(data);
	}
	bool const have_map = Read_Shell_File(L"WDTMAP_V2.TXT", map) && HoloRaster::Parse_Wdt_Map(map, terr) > 0;

	int const width = 4096, height = 2048;
	// Alpha starts at 0 so the separable coastal-glow blur fills bits 24..31 cleanly.
	data->Base.assign((size_t)width * height, 0x00000000u);
	std::vector<uint32_t> scratch((size_t)width * height);
	float const k = width / 4096.0f;

	Gdiplus::GraphicsPath land(Gdiplus::FillModeAlternate);
	Add_Rings(land, earth.Land, true, width, height);
	Gdiplus::GraphicsPath lines;
	Add_Rings(lines, earth.Lines, false, width, height);

	if (stop()) return(data);
	Raster_Pass(scratch, width, height, data->Base, 16, 255, [&](Gdiplus::Graphics & g) {
		Gdiplus::SolidBrush brush(Gdiplus::Color(255, 255, 255, 255));
		g.FillPath(&brush, &land);
	});
	if (stop()) return(data);
	// Coastal glow blur on a half-res buffer (2048x1024), written into alpha channel (bits 24..31) of Base.
	{
		int const gw = 2048, gh = 1024;
		std::vector<uint8_t> src((size_t)gw * gh), tmp((size_t)gw * gh), blur1((size_t)gw * gh), blur2((size_t)gw * gh);
		for (int y = 0; y < gh; y++) {
			uint32_t const * r0 = data->Base.data() + (size_t)(y * 2) * width;
			uint32_t const * r1 = r0 + width;
			for (int x = 0; x < gw; x++) {
				int const s = (int)((r0[x * 2] >> 16) & 0xFF) + (int)((r0[x * 2 + 1] >> 16) & 0xFF)
					+ (int)((r1[x * 2] >> 16) & 0xFF) + (int)((r1[x * 2 + 1] >> 16) & 0xFF);
				src[(size_t)y * gw + x] = (uint8_t)(s >> 2);
			}
		}
		auto box_blur = [&](std::vector<uint8_t> const & in, std::vector<uint8_t> & out, int rad) {
			for (int y = 0; y < gh; y++) {
				int const rx = std::clamp((int)std::lround(rad / std::max(0.12, std::sin((y + 0.5) * HoloDome::PI / gh))), 1, gw / 4);
				size_t const row = (size_t)y * gw;
				int sum = 0;
				for (int i = -rx; i <= rx; i++) sum += in[row + (size_t)((i + gw) % gw)];
				int const denom = 2 * rx + 1;
				for (int x = 0; x < gw; x++) {
					tmp[row + (size_t)x] = (uint8_t)(sum / denom);
					sum += in[row + (size_t)((x + rx + 1) % gw)] - in[row + (size_t)((x - rx + gw) % gw)];
				}
			}
			std::vector<int> colsum((size_t)gw, 0);
			int const denom = 2 * rad + 1;
			for (int y = -rad; y <= rad; y++) {
				size_t const row = (size_t)std::clamp(y, 0, gh - 1) * gw;
				for (int x = 0; x < gw; x++) colsum[(size_t)x] += tmp[row + (size_t)x];
			}
			for (int y = 0; y < gh; y++) {
				size_t const add_r = (size_t)std::min(gh - 1, y + rad + 1) * gw;
				size_t const sub_r = (size_t)std::max(0, y - rad) * gw;
				size_t const out_r = (size_t)y * gw;
				for (int x = 0; x < gw; x++) {
					out[out_r + (size_t)x] = (uint8_t)(colsum[(size_t)x] / denom);
					colsum[(size_t)x] += tmp[add_r + (size_t)x] - tmp[sub_r + (size_t)x];
				}
			}
		};
		box_blur(src, blur1, 3);
		box_blur(src, blur2, 12);
		for (int y = 0; y < height; y++) {
			size_t const gy = (size_t)(y >> 1) * gw;
			size_t const by = (size_t)y * width;
			for (int x = 0; x < width; x++) {
				size_t const gx = gy + (size_t)(x >> 1);
				int const glow = std::min(255, (int)(blur1[gx] * 0.7f + blur2[gx] * 1.45f));
				data->Base[by + (size_t)x] = (data->Base[by + (size_t)x] & 0x00FFFFFFu) | ((uint32_t)glow << 24);
			}
		}
	}
	if (stop()) return(data);
	// Keep borders only in green channel (s_hsBase.g) so coastlines don't double-tint (MenuStudio/Globe).
	Raster_Pass(scratch, width, height, data->Base, 8, 120, [&](Gdiplus::Graphics & g) {
		Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), 1.2f * k);
		pen.SetLineJoin(Gdiplus::LineJoinRound);
		g.DrawPath(&pen, &lines);
	});
	if (have_map) {
		std::vector<HoloRaster::PathType> rings;
		for (HoloRaster::TerritoryType const & t : terr) rings.insert(rings.end(), t.Rings.begin(), t.Rings.end());
		Gdiplus::GraphicsPath edges;
		Add_Rings(edges, rings, true, width, height);
		if (stop()) return(data);
		Raster_Pass(scratch, width, height, data->Base, 0, 255, [&](Gdiplus::Graphics & g) {
			Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), 2.6f * k);
			pen.SetLineJoin(Gdiplus::LineJoinRound);
			g.DrawPath(&pen, &edges);
		});
		if (stop()) return(data);
		data->Ids = HoloRaster::Build_Ids(terr, width, height);
		for (int i = 0; i < HOLO_TERRITORIES && i < (int)terr.size(); i++) {
			data->Placed[i] = terr[i].Placed;
			data->Lat[i] = terr[i].Lat;
			data->Lon[i] = terr[i].Lon;
		}
	} else {
		data->Ids.assign((size_t)width * height, 0);
	}
	// Optional MenuStudio Blue Marble NG + Tiberium survey atlas (row 0 south to match s_hsBase UVs).
	if (!stop()) {
		wchar_t bmng_path[MAX_PATH * 2];
		if (Shell_Resolve_File(L"Shell\\EARTH_BMNG.JPG", bmng_path, MAX_PATH * 2)) {
			Gdiplus::Bitmap bmng(bmng_path);
			if (bmng.GetLastStatus() == Gdiplus::Ok && bmng.GetWidth() > 0 && bmng.GetHeight() > 0) {
				int const sw = std::min(8192, (int)bmng.GetWidth());
				int const sh = std::min(4096, (int)bmng.GetHeight());
				std::vector<uint32_t> sat_top((size_t)sw * sh, 0u);
				{
					Gdiplus::Bitmap dst(sw, sh, sw * 4, PixelFormat32bppARGB, (BYTE *)sat_top.data());
					Gdiplus::Graphics g(&dst);
					g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBilinear);
					g.DrawImage(&bmng, 0, 0, sw, sh);
					g.Flush(Gdiplus::FlushIntentionSync);
				}
				std::vector<uint8_t> tib((size_t)sw * sh, 0u);
				wchar_t tib_path[MAX_PATH * 2];
				if (Shell_Resolve_File(L"Shell\\EARTH_TIB.PNG", tib_path, MAX_PATH * 2)) {
					Gdiplus::Bitmap timg(tib_path);
					if (timg.GetLastStatus() == Gdiplus::Ok && timg.GetWidth() > 0 && timg.GetHeight() > 0) {
						std::vector<uint32_t> tbuf((size_t)sw * sh, 0u);
						Gdiplus::Bitmap tdst(sw, sh, sw * 4, PixelFormat32bppARGB, (BYTE *)tbuf.data());
						Gdiplus::Graphics tg(&tdst);
						tg.SetInterpolationMode(Gdiplus::InterpolationModeBilinear);
						tg.DrawImage(&timg, 0, 0, sw, sh);
						tg.Flush(Gdiplus::FlushIntentionSync);
						for (size_t i = 0; i < tib.size(); i++) tib[i] = (uint8_t)((tbuf[i] >> 8) & 0xFF);
					}
				}
				data->SatW = sw;
				data->SatH = sh;
				data->Sat.resize((size_t)sw * sh);
				for (int y = 0; y < sh; y++) {
					// Flip vertically so row 0 is south (matching s_hsBase UV convention).
					int const sy = sh - 1 - y;
					for (int x = 0; x < sw; x++) {
						uint32_t const px = sat_top[(size_t)y * sw + (size_t)x] & 0x00FFFFFFu;
						data->Sat[(size_t)sy * sw + (size_t)x] = px | ((uint32_t)tib[(size_t)y * sw + (size_t)x] << 24);
					}
				}
			}
		}
	}
	data->Ok = true;
	return(data);
}

unsigned Kc(unsigned rgb, bool nod)
{
	return(nod ? HoloDome::Nod_Derive(rgb) : rgb);
}

// The Nod scheme's highlight of a read-out colour (decision 26): CABAL's orange where Kc gives red.
unsigned Kh(unsigned rgb, bool nod)
{
	return(nod ? HoloDome::Hot_Derive(rgb) : rgb);
}

int A8(double a)
{
	return(std::clamp((int)std::lround(a * 255.0), 0, 255));
}

} // namespace


void HoloShellClass::Start_Globe(void)
{
	if (GlobeStarted) return;
	// Ensure GDI+ is initialized on the calling/main thread before Build_Globe uses it on a worker.
	if (!Shell_Graphics_Startup()) return;
	GlobeStarted = true;
	GlobeReady = false;
	Collect_Parked_Globes();
	{
		std::lock_guard<std::mutex> lock(_Predecode.Mu);
		++_Predecode.ActiveWorkers;
	}
	_GlobeCancel = std::make_shared<GlobeCancelType>(false);
	GlobeJob = std::async(std::launch::async, Build_Globe, _GlobeCancel);
}


void HoloShellClass::Wait_Globe_Briefly(int max_ms)
{
	if (!GlobeStarted || GlobeReady || !GlobeJob.valid() || max_ms <= 0) return;
	if (GlobeJob.wait_for(std::chrono::milliseconds(max_ms)) == std::future_status::ready) {
		HoloGlobeDataType * data = GlobeJob.get();
		if (data != nullptr && data->Ok) {
			GpuShell_Set_Base(data->Base.data(), 4096, 2048);
			GpuShell_Set_Ids(data->Ids.data(), 4096, 2048);
			if (!data->Sat.empty()) GpuShell_Set_Sat(data->Sat.data(), data->SatW, data->SatH);
			Ids = std::move(data->Ids);
			for (int i = 0; i < HOLO_TERRITORIES; i++) {
				Terr[i].Placed = data->Placed[i];
				Terr[i].Lat = data->Lat[i];
				Terr[i].Lon = data->Lon[i];
			}
		}
		delete data;
		GlobeReady = true;
	}
}


void HoloShellClass::Step_Relays(int delta)
{
	int const n = HoloRelays::VIEW_COUNT;
	RelayIndex = ((RelayIndex + delta) % n + n) % n;
	RelayStepped = true;
	RelayStart = Clock;
	TLon = HoloRelays::VIEWS[RelayIndex].Lon;
	TLat = HoloRelays::VIEWS[RelayIndex].Lat;
}


void HoloShellClass::Set_Highlight(int selected, int hot)
{
	Selected = selected;
	Hot = hot;
}


void HoloShellClass::Set_View_Mode(HoloViewMode mode)
{
	if (mode == ViewMode) return;
	for (int i = 0; i < HOLO_VIEW_COUNT; ++i) ViewFrom[i] = ViewWeight[i];
	ViewMode = mode;
	ViewSince = Clock;
	ViewFading = true;
	if (mode == HOLO_VIEW_RELAYS) {
		RelayStart = Clock;
		RelayIndex = 0;
		RelayStepped = false;
	}
}


void HoloShellClass::Step_Globe(double dt, HoloDome::LayoutType const & layout, bool mono, bool nod, bool hold_aim, bool neutral)
{
	// A planet the page does not frame runs to the edges of the screen.
	HoloDome::LayoutType target = layout;
	if (target.Clip.W >= SHELL_DESIGN_WIDTH && target.Clip.H >= SHELL_DESIGN_HEIGHT) {
		HoloRectType const screen = Screen_Rect();
		target.Clip = {screen.X, screen.Y, screen.W, screen.H};
		target.Hit = {target.Hit.X, screen.Y, screen.X + screen.W - target.Hit.X, screen.H};
	}
	if (ViewFading) {
		bool const no_motion = (AccessOptions.ReduceFlashes != ACCESS_FLASHES_FULL);
		double const t = no_motion ? 1.0 : std::clamp((Clock - ViewSince) / 0.43, 0.0, 1.0);
		double const u = t * t * (3.0 - 2.0 * t);
		for (int i = 0; i < HOLO_VIEW_COUNT; ++i) {
			ViewWeight[i] = ViewFrom[i] + ((i == (int)ViewMode ? 1.0 : 0.0) - ViewFrom[i]) * u;
		}
		if (t >= 1.0) ViewFading = false;
	}
	// The rasters arrive from the worker; after a device reset gpushell restores its own copies.
	if (GlobeStarted && !GlobeReady && GlobeJob.valid() && GlobeJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
		HoloGlobeDataType * data = GlobeJob.get();
		if (data != nullptr && data->Ok) {
			GpuShell_Set_Base(data->Base.data(), 4096, 2048);
			GpuShell_Set_Ids(data->Ids.data(), 4096, 2048);
			if (!data->Sat.empty()) GpuShell_Set_Sat(data->Sat.data(), data->SatW, data->SatH);
			Ids = std::move(data->Ids);
			for (int i = 0; i < HOLO_TERRITORIES; i++) {
				Terr[i].Placed = data->Placed[i];
				Terr[i].Lat = data->Lat[i];
				Terr[i].Lon = data->Lon[i];
			}
		} else {
			DebugString("Shell: the holotable globe's map files could not be read; the dome shows its deck only\n");
		}
		delete data;
		GlobeReady = true;
	}

	if (!GlobePlaced) {
		GlobePlaced = true;
		Globe.CX = target.CX;
		Globe.CY = target.CY;
		Globe.R = target.R;
		GlobeClip = target.Clip;
		Globe.Lat = TLat;
		Globe.Lon = TLon;
		MonoMix = mono ? 1.0 : 0.0;
		NodMix = nod ? 1.0 : 0.0;
		NeutralMix = neutral ? 1.0 : 0.0;
	}
	MonoMix = HoloAnim::Approach(MonoMix, mono ? 1.0 : 0.0, 4.0, dt);
	NodMix = HoloAnim::Approach(NodMix, nod ? 1.0 : 0.0, 5.0, dt);
	NeutralMix = HoloAnim::Approach(NeutralMix, neutral ? 1.0 : 0.0, 5.0, dt);
	bool const animate = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
	if (ViewMode == HOLO_VIEW_RELAYS && !hold_aim) {
		if (animate && !RelayStepped) {
			double const elapsed = std::max(0.0, Clock - RelayStart - 2.0);
			TLon = std::fmod(-38.0 + elapsed * 5.5 + 540.0, 360.0) - 180.0;
			TLat = HoloRelays::Relay_Tilt_Deg(TLon);
		} else if (!RelayStepped) {
			TLon = HoloRelays::VIEWS[RelayIndex].Lon;
			TLat = HoloRelays::VIEWS[RelayIndex].Lat;
		}
	} else if (mono && !hold_aim && animate) {
		TLon = std::fmod(TLon + dt * 3.0 + 540.0, 360.0) - 180.0;
		TLat += (30.0 - TLat) * std::min(1.0, dt);
	}
	Globe.CX = HoloAnim::Approach(Globe.CX, target.CX, 6.0, dt);
	Globe.CY = HoloAnim::Approach(Globe.CY, target.CY, 6.0, dt);
	Globe.R = HoloAnim::Approach(Globe.R, target.R, 6.0, dt);
	TargetR = target.R;
	GlobeClip.X = HoloAnim::Approach(GlobeClip.X, target.Clip.X, 6.0, dt);
	GlobeClip.Y = HoloAnim::Approach(GlobeClip.Y, target.Clip.Y, 6.0, dt);
	GlobeClip.W = HoloAnim::Approach(GlobeClip.W, target.Clip.W, 6.0, dt);
	GlobeClip.H = HoloAnim::Approach(GlobeClip.H, target.Clip.H, 6.0, dt);
	GlobeHit = target.Hit;
	GlobeGround = target.Ground;
	Globe.Lon = HoloAnim::Approach_Angle(Globe.Lon, TLon, 2.6, dt);
	Globe.Lat = HoloAnim::Approach(Globe.Lat, TLat, 2.6, dt);
	// Snap sub-pixel asymptotic residuals so static views settle and hit the HUD cache cleanly.
	auto snap_lin = [](double & cur, double dst, double eps) {
		if (std::fabs(cur - dst) < eps) cur = dst;
	};
	snap_lin(Globe.CX, target.CX, 0.05);
	snap_lin(Globe.CY, target.CY, 0.05);
	snap_lin(Globe.R, target.R, 0.05);
	snap_lin(GlobeClip.X, target.Clip.X, 0.05);
	snap_lin(GlobeClip.Y, target.Clip.Y, 0.05);
	snap_lin(GlobeClip.W, target.Clip.W, 0.05);
	snap_lin(GlobeClip.H, target.Clip.H, 0.05);
	if (hold_aim || !mono) {
		if (std::fabs(std::remainder(Globe.Lon - TLon, 360.0)) < 0.005) Globe.Lon = TLon;
		snap_lin(Globe.Lat, TLat, 0.005);
	}
	Globe.Dome = true;
	HoloDome::Orient(Globe);

	// The lattice's mouse (Gemini: x += (tx - x) * .05 a frame at 60 fps, here by the time step) and yaw.
	double const ease = 1.0 - std::pow(0.95, dt * 60.0);
	LatticeMouseX += (PointerX - LatticeMouseX) * ease;
	LatticeMouseY += (PointerY - LatticeMouseY) * ease;
}


void HoloShellClass::Set_Pointer(double x, double y)
{
	if (Frozen) return;
	PointerX = std::clamp((x / 3840.0 - 0.5) * 2.0, -1.0, 1.0);
	PointerY = std::clamp((y / 2160.0 - 0.5) * 2.0, -1.0, 1.0);
}


void HoloShellClass::Rotate(double dx, double dy)
{
	double const r = std::max(1.0, Globe.R);
	Globe.Lon = std::fmod(Globe.Lon - dx / r / HoloDome::DEG + 540.0, 360.0) - 180.0;
	Globe.Lat = std::clamp(Globe.Lat + dy / r / HoloDome::DEG, -70.0, 80.0);
	TLon = Globe.Lon;
	TLat = Globe.Lat;
	HoloDome::Orient(Globe);
}


bool HoloShellClass::Globe_Settled() const
{
	return std::fabs(Globe.Lat - TLat) < 0.06 && std::fabs(std::remainder(Globe.Lon - TLon, 360.0)) < 0.06
		&& std::fabs(Globe.R - TargetR) < 0.5;
}


int HoloShellClass::Pick(double x, double y) const
{
	return(HoloDome::Pick(Globe, GlobeHit, x, y, Ids.empty() ? nullptr : Ids.data(), 4096, 2048));
}


/// <summary>
/// Does a box on the globe cover contested land other than the given territory? Goes by the outlines, as the mouse
/// does, and by the middle of each territory, so that small islands count as well.
/// </summary>
bool HoloShellClass::Front_Under(ShellTip::Box const & box, int except) const
{
	auto contested = [&](int slot) {
		return(slot >= 0 && slot < HOLO_TERRITORIES && slot != except && Terr[slot].Placed && Terr[slot].Code >= 3);
	};
	for (int slot = 0; slot < HOLO_TERRITORIES; slot++) {
		if (!contested(slot)) continue;
		HoloDome::PointType const middle = HoloDome::Project(Globe, Terr[slot].Lat, Terr[slot].Lon);
		if (middle.Visible && ShellTip::Touches(box, {(float)middle.X, (float)middle.Y, 28.0f})) return(true);
	}
	float const margin = 8.0f;
	float const step = 12.0f;
	int const across = (int)std::ceil((box.W + 2.0f * margin) / step);
	int const down = (int)std::ceil((box.H + 2.0f * margin) / step);
	for (int row = 0; row <= down; row++) {
		for (int col = 0; col <= across; col++) {
			double const x = box.X - margin + (box.W + 2.0f * margin) * col / across;
			double const y = box.Y - margin + (box.H + 2.0f * margin) * row / down;
			if (contested(Pick(x, y))) return(true);
		}
	}
	return(false);
}


void HoloShellClass::Set_Scheme(HoloPaletteType const & pal, bool nod)
{
	SchemeNod = nod;
	SchemeTheme = nod ? SHELL_THEME_NOD : SHELL_THEME_GDI;
	Frame.Page = pal.Page;
	Frame.Lattice = pal.Lattice;
	Frame.GroundIn = pal.GroundIn;
	Frame.GroundOut = pal.GroundOut;
	Frame.Rule = pal.Rule;
	Frame.PulseRgb = nod ? HoloDome::Hot_Derive(0x74BC94) : 0x74BC94;
}


void HoloShellClass::Set_Scheme_Theme(ShellThemeMode theme)
{
	HoloPaletteType const & pal = Holo_Palette_For(theme);
	SchemeTheme = theme;
	SchemeNod = (theme == SHELL_THEME_NOD);
	Frame.Page = pal.Page;
	Frame.Lattice = pal.Lattice;
	Frame.GroundIn = pal.GroundIn;
	Frame.GroundOut = pal.GroundOut;
	Frame.Rule = pal.Rule;
	Frame.PulseRgb = (theme == SHELL_THEME_NOD) ? HoloDome::Hot_Derive(0x74BC94) : (theme == SHELL_THEME_UNASSIGNED ? 0x4FF48D : 0x74BC94);
}


void HoloShellClass::Fill_Globe(int beam, float dim, bool map_nod, bool map_neutral, bool use_map_theme, bool territories)
{
	HoloFrameType & f = Frame;
	double const t = Clock;
	bool const animate = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);

	// Corona energies (the preview steps them by at most .08 s).
	double azimuth = 0.0;
	if (beam >= 0 && beam < HOLO_TERRITORIES && Terr[beam].Placed) {
		azimuth = HoloDome::Beam_Azimuth(Globe, Terr[beam].Lat, Terr[beam].Lon);
	}
	HoloDome::Corona_Step(Corona, t, std::clamp(t - CoronaTime, 0.001, 0.08), azimuth);
	CoronaTime = t;
	GpuShell_Set_Corona(Corona);

	// State texture (template.html:460).
	std::memset(State, 0, sizeof(State));
	for (int x = 0; territories && x < HOLO_TERRITORIES; x++) {
		State[(x + 1) * 4] = (uint8_t)(Terr[x].Code * 40);
		State[(x + 1) * 4 + 1] = (uint8_t)(x == Selected ? 255 : x == Hot ? 128 : 0);
	}
	GpuShell_Set_State(State);

	f.DomeOn = true;
	f.CoronaOn = false;		// MenuStudio Globe: no legacy Gemini corona needles or azimuth laser beam.
	f.CX = (float)(Globe.CX * 0.5);
	f.CY = (float)(Globe.CY * 0.5);
	f.R = (float)(Globe.R * 0.5);
	f.Clip = {(float)(GlobeClip.X * 0.5), (float)(GlobeClip.Y * 0.5), (float)(GlobeClip.W * 0.5), (float)(GlobeClip.H * 0.5)};
	f.Ground = GlobeGround ? HoloRectType{f.Clip.X - 1.0f, f.Clip.Y - 1.0f, f.Clip.W + 2.0f, f.Clip.H + 2.0f} : HoloRectType{0.0f, 0.0f, 0.0f, 0.0f};
	for (int i = 0; i < 9; i++) f.M[i] = (float)Globe.M[i];
	for (int i = 0; i < 3; i++) f.Apex[i] = (float)Globe.Apex[i];
	f.Mono = (float)MonoMix;
	f.Nod = (float)NodMix;
	f.Neutral = (float)NeutralMix;
	f.Tiberium = 0.20f;
	f.RotorAngle = animate ? (float)(std::fmod(t, 480.0) * 2.0 * HoloDome::PI / 480.0) : 0.0f;
	f.DimGlobe = std::clamp(dim, 0.0f, 1.0f);
	f.ScanAlpha = Options.MenuScanlines ? 1.0f : 0.0f;
	if (use_map_theme) {
		f.MapNod = map_nod ? 1.0f : 0.0f;
		f.MapNeutral = map_neutral ? 1.0f : 0.0f;
	} else {
		f.MapNod = (float)NodMix;
		f.MapNeutral = (float)NeutralMix;
	}
	f.Azimuth = (float)azimuth;
	Fill_Lattice(true);
	// MenuStudio Globe uses a clean static lattice (no drifting streaks/pulses).
	f.Drift[0] = f.Drift[1] = 0.0f;
	f.Streaks = false;
	f.PulseCount = 0;
}


void HoloShellClass::Fill_Backdrop(double dt)
{
	// The page colour, the drifting lattice with its streaks and the pulses; no ground, no dome (Frame's defaults).
	double const ease = 1.0 - std::pow(0.95, dt * 60.0);
	LatticeMouseX += (PointerX - LatticeMouseX) * ease;
	LatticeMouseY += (PointerY - LatticeMouseY) * ease;
	Fill_Lattice(false);
}


void HoloShellClass::Ensure_Chip_Board(ShellThemeMode theme)
{
	float const scale = Frame_Scale();
	HoloRectType const screen = Screen_Rect();
	int const dev_w = (int)std::max(1.0f, std::ceil(screen.W * scale));
	int const dev_h = (int)std::max(1.0f, std::ceil(screen.H * scale));
	int const theme_i = (int)theme;
	if (ChipBoardTheme == theme_i && ChipBoardW == dev_w && ChipBoardH == dev_h && ChipBoardGen == Generation && GpuShell_Has_Layer(HOLO_CHIP_BOARD)) {
		return;
	}
	ChipBoardTheme = theme_i;
	ChipBoardW = dev_w;
	ChipBoardH = dev_h;
	ChipBoardGen = Generation;
	ChipLeads.clear();
	ChipBanks.clear();

	ChipBoard.Resize(dev_w, dev_h, true);
	ChipBoard.Clear_Clip();
	ChipBoard.Clear(theme == SHELL_THEME_NOD ? 0x0B0704 : 0x030707);
	ChipBoard.Set_Transform(scale, -screen.X * scale, -screen.Y * scale);
	ShellCanvasClass & g = ChipBoard;

	// Use HoloDome::LATTICE_SLOPE (tan 28 deg) so globe <-> chip crossfades never snap the grid angle.
	float const ratio = (float)HoloDome::LATTICE_SLOPE;
	float const pitch = 42.0f / ratio;
	float const X = 1470.0f;
	float const Y = 597.0f;
	float const chipX = X - pitch;
	float const chipY = Y - 42.0f;
	auto cx2 = [](float x) { return x * 2.0f; };
	auto cy2 = [](float y) { return y * 2.0f; };
	auto chip_pt = [&](float u, float v, float & ox, float & oy) {
		ox = chipX + (u - v) * pitch;
		oy = chipY + (u + v) * 42.0f;
	};

	uint32_t seed = 66312u;
	auto rand_star = [&]() {
		seed = seed * 1664525u + 1013904223u;
		return (float)seed / 4294967296.0f;
	};
	// The page's own stars come first and are the same on every screen; the bands beside it get as many to the area.
	float const spread = screen.W * screen.H / ((float)SHELL_DESIGN_WIDTH * SHELL_DESIGN_HEIGHT);
	int const stars = 1080 + (spread > 1.001f ? (int)(1080.0f * spread) : 0);
	for (int i = 0; i < stars; ++i) {
		float sx = rand_star() * 1920.0f;
		float sy = rand_star() * 1080.0f;
		float const a = rand_star();
		float const r = a > 0.985f ? 1.35f : 0.7f;
		int const alpha = std::clamp((int)((0.08f + 0.41f * a * a) * 255.0f), 0, 255);
		if (i >= 1080) {
			sx = (screen.X + sx / 1920.0f * screen.W) * 0.5f;
			sy = (screen.Y + sy / 1080.0f * screen.H) * 0.5f;
			if (sx > 0.0f && sx < 1920.0f && sy > 0.0f && sy < 1080.0f) continue;
		}
		if (a > 0.99f) g.Ellipse(cx2(sx), cy2(sy), cx2(6.0f), cy2(6.0f), 0xBCE9ED, 0x22);
		g.Ellipse(cx2(sx), cy2(sy), cx2(r), cy2(r), 0xDCEEE1, alpha);
	}

	// +-28 deg lattice matching fs_holoshell.sc.
	float const left = screen.X * 0.5f;
	float const right = (screen.X + screen.W) * 0.5f;
	for (int i = -26; i <= 26; ++i) {
		float const ly = Y + (float)i * 84.0f;
		unsigned const col = (i == 0) ? 0xEABE72 : ((i % 4 == 0) ? 0xACBF9B : 0xA3B99A);
		int const al = (i == 0) ? 0x66 : ((i % 4 == 0) ? 0x3B : 0x24);
		g.Line(cx2(left), cy2(ly - (X - left) * ratio), cx2(right), cy2(ly + (right - X) * ratio), 2.0f, col, al);
		g.Line(cx2(left), cy2(ly + (X - left) * ratio), cx2(right), cy2(ly - (right - X) * ratio), 2.0f, col, al);
	}

	bool const nod = (theme == SHELL_THEME_NOD);
	bool const neutral = (theme == SHELL_THEME_UNASSIGNED);
	unsigned const trace = nod ? 0xFF5937 : (neutral ? 0x46DB9A : 0x469FFF);
	unsigned const light = nod ? Holo_Palette(true).Signal : (neutral ? 0xC6FFE0 : 0xCFF6FF);
	unsigned const copper = nod ? 0xE79048 : (neutral ? 0xFFC35B : 0xFFBA4E);
	unsigned const bloom_col = nod ? 0xA02200 : (neutral ? 0x0A6E43 : 0x126BEA);
	int const bloom_peak = nod ? 0x37 : (neutral ? 0x48 : 0x59);

	// Ambient elliptical bloom beneath the die (smooth radial gradient).
	g.Fill_Radial_Gradient(cx2(chipX), cy2(chipY), cx2(890.0f), cy2(890.0f * ratio), bloom_col, bloom_peak, bloom_peak / 4, 0.48f, 0);

	// Signal leads running straight along the +-30 deg lattice lines (chip.js).
	uint32_t cseed = 13447u;
	auto rand_chip = [&]() {
		cseed = cseed * 1664525u + 1013904223u;
		return (float)cseed / 4294967296.0f;
	};
	for (int side = 0; side < 4; ++side) {
		for (int i = -3; i <= 3; ++i) {
			auto q = [&](float n, float & ox, float & oy) {
				if (side == 0) chip_pt(n, (float)i, ox, oy);
				else if (side == 1) chip_pt((float)i, n, ox, oy);
				else if (side == 2) chip_pt(-n, (float)i, ox, oy);
				else chip_pt((float)i, -n, ox, oy);
			};
			float ax, ay, bx, by;
			q(4.0f, ax, ay);
			q(15.0f, bx, by);
			unsigned const col = (i % 3 != 0) ? trace : copper;
			int const segs = 48;
			for (int s = 0; s < segs; ++s) {
				float const t0 = (float)s / (float)segs;
				float const t1 = (float)(s + 1) / (float)segs;
				float const tm = 0.5f * (t0 + t1);
				float const a_f = (tm < 0.45f) ? (0.70f + (0.31f - 0.70f) * (tm / 0.45f)) : (0.31f * (1.0f - (tm - 0.45f) / 0.55f));
				g.Line(cx2(ax + (bx - ax) * t0), cy2(ay + (by - ay) * t0),
					cx2(ax + (bx - ax) * t1), cy2(ay + (by - ay) * t1), 3.3f, col, std::clamp((int)(a_f * 255.0f), 0, 255));
			}
			for (int j = 5; j <= 12; ++j) {
				float vx, vy;
				q((float)j, vx, vy);
				if (vx > 738.0f) g.Ellipse(cx2(vx), cy2(vy), cx2(1.95f), cy2(1.95f), col, 0x8C);
			}
			ChipLeads.push_back({ax, ay, bx, by, rand_chip(), 0.115f + 0.053f * rand_chip(), ((i + side) % 2) == 0});
		}
	}

	// Die-space helper matching ctx.setTransform(1, ratio, -1, ratio, chipX, chipY).
	auto map_die = [&](float lx, float ly, int rot, float & ox, float & oy) {
		float rx = lx, ry = ly;
		if (rot == 1) { rx = -ly; ry = lx; }
		else if (rot == 2) { rx = -lx; ry = -ly; }
		else if (rot == 3) { rx = ly; ry = -lx; }
		ox = cx2(chipX + rx - ry);
		oy = cy2(chipY + (rx + ry) * ratio);
	};
	auto die_rect = [&](float x, float y, float w, float h, unsigned fill, int fill_a, unsigned stroke, int stroke_a, float sw, int rot = 0) {
		float pts[8];
		map_die(x, y, rot, pts[0], pts[1]);
		map_die(x + w, y, rot, pts[2], pts[3]);
		map_die(x + w, y + h, rot, pts[4], pts[5]);
		map_die(x, y + h, rot, pts[6], pts[7]);
		if (fill_a > 0) g.Polygon_Any(pts, 4, fill, fill_a);
		if (stroke_a > 0) g.Polyline(pts, 4, cx2(sw), stroke, stroke_a, true);
	};

	float const half = 4.0f * pitch;
	float const edge = half - 22.0f;

	// Outer silicon halo and stepped diagonal gradient fill.
	for (int ring = 6; ring >= 1; --ring) {
		float const pad = (float)ring * 5.0f;
		die_rect(-half - pad, -half - pad, 2.0f * (half + pad), 2.0f * (half + pad), trace, 12 - ring, 0, 0, 1.0f);
	}
	unsigned const si_tl = nod ? 0x461A0F : (neutral ? 0x0D3D29 : 0x10376B);
	unsigned const si_md = nod ? Holo_Palette(true).Page : (neutral ? 0x061A13 : 0x061328);
	unsigned const si_br = 0x030505;
	float die_pts[8];
	map_die(-half, -half, 0, die_pts[0], die_pts[1]);
	map_die(half, -half, 0, die_pts[2], die_pts[3]);
	map_die(half, half, 0, die_pts[4], die_pts[5]);
	map_die(-half, half, 0, die_pts[6], die_pts[7]);
	g.Fill_Linear_Polygon(die_pts, 4, die_pts[0], die_pts[1], die_pts[4], die_pts[5], si_tl, si_md, 0.52f, si_br, 255);
	die_rect(-half, -half, 2.0f * half, 2.0f * half, 0, 0, light, 255, 2.0f);

	for (float d : {4.0f, 9.0f, 19.0f, 22.0f}) {
		die_rect(d - half, d - half, 2.0f * (half - d), 2.0f * (half - d), 0, 0, d == 19.0f ? copper : trace, d == 19.0f ? 255 : 0x84, 1.3f);
	}
	for (int s = 0; s < 4; ++s) {
		for (float i = -half + 25.0f; i < half - 23.0f; i += 6.0f) {
			die_rect(i, half - 17.0f, 4.0f, 6.0f, copper, 0xBA, 0, 0, 0.0f, s);
			die_rect(i, half - 11.0f, 2.0f, 5.0f, light, 0x75, 0, 0, 0.0f, s);
		}
		for (int i = -3; i <= 3; ++i) {
			die_rect((float)i * pitch - 5.0f, half - 18.0f, 10.0f, 18.0f, 0x090B07, 255, copper, 255, 1.0f, s);
			die_rect((float)i * pitch - 2.0f, half - 16.0f, 4.0f, 15.0f, light, 255, 0, 0, 0.0f, s);
		}
	}

	auto memory = [&](float x, float y, float w, float h, unsigned col) {
		die_rect(x, y, w, h, col, 0x10, col, 0x9D, 1.0f);
		for (float i = 4.0f; i < w - 2.0f; i += 3.0f) {
			die_rect(x + i, y + 3.0f, 1.6f, h - 6.0f, col, rand_chip() > 0.32f ? 0x79 : 0x45, 0, 0, 0.0f);
		}
		for (float j = 4.0f; j < h - 2.0f; j += 5.0f) {
			die_rect(x + 2.0f, y + j, w - 4.0f, 1.8f, 0x010705, 0xB8, 0, 0, 0.0f);
		}
		ChipBanks.push_back({x, y, w, h, rand_chip()});
	};
	auto logic = [&](float x, float y, float w, float h, unsigned col) {
		die_rect(x, y, w, h, 0x050A07, 255, col, 0x74, 1.0f);
		static int const alphas[4] = {0x35, 0x51, 0x96, 0x79};
		for (float i = 3.0f; i < h - 5.0f; i += 4.0f) {
			float off = 3.0f;
			while (off < w - 5.0f) {
				float const sz = std::min(w - off - 3.0f, 2.0f + rand_chip() * 16.0f);
				unsigned const c = rand_chip() > 0.16f ? col : copper;
				die_rect(x + off, y + i, sz, 2.8f, c, alphas[(int)(rand_chip() * 4.0f) & 3], 0, 0, 0.0f);
				off += sz + 1.0f + rand_chip() * 3.0f;
			}
		}
		for (float i = 9.0f; i < w - 3.0f; i += 16.0f) {
			die_rect(x + i, y, 1.0f, h, light, 0x72, 0, 0, 0.0f);
		}
	};

	for (float y : {-edge + 5.0f, edge - 90.0f}) {
		for (int i = 0; i < 8; ++i) {
			memory(-edge + 6.0f + 66.0f * (float)i, y, 60.0f, 83.0f, (i % 4 == 0) ? copper : trace);
		}
	}
	for (int i = -3; i <= 3; ++i) {
		float const o = (float)i * 3.0f;
		die_rect(-edge, -170.0f + o, 2.0f * edge, 1.5f, copper, 0x9D, 0, 0, 0.0f);
		die_rect(-edge, 170.0f + o, 2.0f * edge, 1.5f, trace, 0x95, 0, 0, 0.0f);
		die_rect(o, -157.0f, 1.5f, 314.0f, copper, 0xCB, 0, 0, 0.0f);
	}
	for (float x : {-262.0f, 15.0f}) {
		for (float y : {-152.0f, 7.0f}) {
			logic(x, y, 148.0f, 145.0f, trace);
			memory(x + 154.0f, y, 93.0f, 64.0f, trace);
			logic(x + 154.0f, y + 69.0f, 93.0f, 76.0f, copper);
			for (int i = 0; i < 3; ++i) {
				die_rect(x, -5.0f + 4.0f * (float)i, 248.0f, 1.6f, trace, 0xA6, 0, 0, 0.0f);
			}
		}
	}

	ChipBoard.Sync();
	GpuShell_Upload(HOLO_CHIP_BOARD, ChipBoard.Get_Pixels(), ChipBoard.Get_Width(), ChipBoard.Get_Height());
}


void HoloShellClass::Fill_Chip(double dt, bool nod, bool dim_for_reader, float opacity)
{
	Fill_Chip_Theme(dt, nod ? SHELL_THEME_NOD : SHELL_THEME_GDI, dim_for_reader, opacity);
}


void HoloShellClass::Fill_Chip_Theme(double dt, ShellThemeMode theme, bool dim_for_reader, float opacity)
{
	if (opacity <= 0.005f) return;
	Ensure_Chip_Board(theme);
	if (!GpuShell_Has_Layer(HOLO_CHIP_BOARD)) {
		Fill_Backdrop(dt);
		return;
	}
	Frame.LatticeOn = opacity < 0.99f;
	if (opacity >= 0.99f) Frame.DomeOn = false;
	float const board_op = opacity * (dim_for_reader ? 0.56f : 1.0f);
	HoloDrawType board_draw;
	board_draw.Kind = HOLO_DRAW_TEXTURE;
	board_draw.Layer = HOLO_CHIP_BOARD;
	HoloRectType const screen = Screen_Rect();
	board_draw.Rect = screen;
	board_draw.Opacity = board_op;
	Add_Draw(board_draw);

	// Half-resolution animated pulse overlay throttled to 30 fps (eliminates 33 MB/frame 4K CPU upload).
	bool const animate = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
	bool const due = !GpuShell_Has_Layer(HOLO_CHIP_OVERLAY) || (animate && (Clock - ChipOverlayTime >= 1.0 / 30.0 || Clock < ChipOverlayTime));
	if (due) {
		ChipOverlayTime = Clock;
		float const half_scale = Frame_Scale() * 0.5f;
		int const w = std::max(1, (int)std::ceil(screen.W * half_scale));
		int const h = std::max(1, (int)std::ceil(screen.H * half_scale));
		ChipOverlay.Resize(w, h, true);
		ChipOverlay.Clear_Clip();
		ChipOverlay.Clear_Transparent();
		ChipOverlay.Set_Transform(half_scale, -screen.X * half_scale, -screen.Y * half_scale);

		if (animate) {
			float const ratio = (float)HoloDome::LATTICE_SLOPE;
			float const pitch = 42.0f / ratio;
			float const chipX = 1470.0f - pitch;
			float const chipY = 597.0f - 42.0f;
			bool const nod = (theme == SHELL_THEME_NOD);
			bool const neutral = (theme == SHELL_THEME_UNASSIGNED);
			unsigned const trace = nod ? 0xFF5937 : (neutral ? 0x46DB9A : 0x469FFF);
			unsigned const light = nod ? Holo_Palette(true).Signal : (neutral ? 0xC6FFE0 : 0xCFF6FF);
			double const beat = std::pow(0.5 - 0.5 * std::cos(Clock * 1.85), 3.0);

			for (ChipLeadType const & ld : ChipLeads) {
				double const phase = std::fmod(Clock * ld.Rate + ld.Offset, 1.0);
				double const t = ld.Reverse ? (1.0 - phase) : phase;
				float const px = (float)(ld.AX + (ld.BX - ld.AX) * t);
				float const py = (float)(ld.AY + (ld.BY - ld.AY) * t);
				if (px < 710.0f) continue;
				float const fade_x = std::clamp((px - 710.0f) / 120.0f, 0.0f, 1.0f);
				float const fade_t = std::clamp((float)std::min(t, 1.0 - t) * 20.0f, 0.0f, 1.0f);
				float const a = fade_x * fade_t;
				if (a <= 0.01f) continue;
				double const tail_t = std::clamp(t + (ld.Reverse ? 0.073 : -0.073), 0.0, 1.0);
				float const ex = (float)(ld.AX + (ld.BX - ld.AX) * tail_t);
				float const ey = (float)(ld.AY + (ld.BY - ld.AY) * tail_t);
				ChipOverlay.Ellipse(px * 2.0f, py * 2.0f, 38.0f, 38.0f, trace, std::clamp((int)(a * 60.0f), 0, 255));
				ChipOverlay.Ellipse(px * 2.0f, py * 2.0f, 18.0f, 18.0f, trace, std::clamp((int)(a * 110.0f), 0, 255));
				for (int s = 0; s < 3; ++s) {
					float const u0 = (float)s / 3.0f;
					float const u1 = (float)(s + 1) / 3.0f;
					int const sa = std::clamp((int)(a * (1.0f - u0) * 220.0f), 0, 255);
					ChipOverlay.Line((px + (ex - px) * u0) * 2.0f, (py + (ey - py) * u0) * 2.0f,
						(px + (ex - px) * u1) * 2.0f, (py + (ey - py) * u1) * 2.0f, 5.2f, light, sa);
				}
				ChipOverlay.Ellipse(px * 2.0f, py * 2.0f, 4.2f, 4.2f, 0xFFF6C9, std::clamp((int)(a * 255.0f), 0, 255));
			}

			auto die_fill = [&](float x, float y, float rw, float rh, unsigned col, float alpha) {
				int const al = std::clamp((int)(alpha * 255.0f), 0, 255);
				if (al <= 0) return;
				float const pts[8] = {
					(chipX + x - y) * 2.0f, (chipY + (x + y) * ratio) * 2.0f,
					(chipX + x + rw - y) * 2.0f, (chipY + (x + rw + y) * ratio) * 2.0f,
					(chipX + x + rw - (y + rh)) * 2.0f, (chipY + (x + rw + y + rh) * ratio) * 2.0f,
					(chipX + x - (y + rh)) * 2.0f, (chipY + (x + y + rh) * ratio) * 2.0f
				};
				ChipOverlay.Polygon_Any(pts, 4, col, al);
			};
			for (ChipBankType const & bk : ChipBanks) {
				double const q = std::fmod(Clock * 0.34 + bk.Delay, 1.0);
				double const sq = std::sin(HoloDome::PI * q);
				float const fa = (float)(0.03 + beat * 0.12 + 0.28 * std::pow(sq, 12.0));
				die_fill(bk.X, bk.Y, bk.W, bk.H, trace, fa);
				die_fill(bk.X + bk.W * (float)q, bk.Y, 2.5f, bk.H, trace, (float)(0.47 * sq));
			}
			float const bus_a = (float)(0.11 + 0.25 * beat);
			die_fill(-8.0f, -160.0f, 16.0f, 320.0f, trace, bus_a);
			die_fill(-258.0f, -6.0f, 516.0f, 12.0f, trace, bus_a);
		}

		ChipOverlay.Sync();
		GpuShell_Upload(HOLO_CHIP_OVERLAY, ChipOverlay.Get_Pixels(), ChipOverlay.Get_Width(), ChipOverlay.Get_Height());
	}
	HoloDrawType draw;
	draw.Kind = HOLO_DRAW_TEXTURE;
	draw.Layer = HOLO_CHIP_OVERLAY;
	draw.Rect = screen;
	draw.Opacity = board_op;
	Add_Draw(draw);

	if (dim_for_reader) {
		// Smooth feathered reader scrim (replaces hard vertical slabs) so the processor die glows cleanly behind panels.
		unsigned const scrim = (theme == SHELL_THEME_NOD) ? 0x0C0605u : 0x04090Eu;
		Add_Fill(screen.X, screen.Y, screen.W, screen.H, 0x66000000u | scrim, opacity);
		Add_Radial(1580.0f, 1080.0f, 2150.0f, 1650.0f, scrim, 138, 66, 0.56f, 0, opacity);
	}
}


void HoloShellClass::Fill_Studio_Backdrop(double dt, HoloViewMode mode, ShellThemeMode theme, float dim)
{
	Set_Scheme_Theme(theme);
	if (mode == HOLO_VIEW_CHIP) {
		Fill_Chip_Theme(dt, theme, true, 1.0f);
		return;
	}
	bool const nod = (theme == SHELL_THEME_NOD);
	bool const neutral = (theme == SHELL_THEME_UNASSIGNED);
	Set_View_Mode(mode);
	Set_Highlight(-1, -1);
	Step_Globe(dt, HoloDome::Layout_Studio(), mode != HOLO_VIEW_TOUR, nod, false, neutral);
	Fill_Globe(-1, dim, nod, neutral, true);
	HoloHudType hud;
	hud.Menu = true;
	hud.Nod = nod;
	hud.Neutral = neutral;
	hud.HideOrbits = (mode == HOLO_VIEW_RELAYS || (mode == HOLO_VIEW_EARTH && dim < 0.85f));
	hud.HudOpacity = std::clamp(dim + 0.12f, 0.25f, 1.0f);
	Draw_Hud(hud);
	// Subtle dark feathered veil so open subpage typography stays high-contrast over the live globe.
	unsigned const scrim = nod ? 0x090403u : 0x030709u;
	HoloRectType const screen = Screen_Rect();
	Add_Fill(screen.X, screen.Y, screen.W, screen.H, 0x5C000000u | scrim, 1.0f);
}


void HoloShellClass::Fill_Lattice(bool globe)
{
	HoloFrameType & f = Frame;
	double const t = Clock;

	// The lattice's drift (decision 20, gemini-exact-css.md section 2): time, the eased mouse and the globe's
	// yaw, which follows the longitude the shortest way round so a turn past 180 does not jump.
	if (!YawSet) {
		YawSet = true;
		Yaw = HoloDome::Gemini_Yaw(Globe.Lon);
		YawLon = Globe.Lon;
	}
	Yaw -= (std::fmod(Globe.Lon - YawLon + 540.0, 360.0) - 180.0) * HoloDome::DEG;
	YawLon = Globe.Lon;
	double shiftx, shifty, driftx, drifty;
	HoloDome::Lattice_Shift(t, LatticeMouseX, LatticeMouseY, Yaw, shiftx, shifty);
	HoloDome::Lattice_Drift(t, LatticeMouseX, LatticeMouseY, Yaw, driftx, drifty);
	f.Drift[0] = (float)driftx;
	f.Drift[1] = (float)drifty;
	f.Streaks = true;
	for (int s = 0; s < HoloDome::LATTICE_STREAKS; s++) {
		f.Streak[s] = (float)HoloDome::Streak_Intercept(Streaks[s], s, t, shiftx, shifty);
	}

	// Light pulses on the lattice, never over the globe (template.html:488-497); they ride the drift.
	while (Pulses.size() < (size_t)HOLO_MAX_PULSES) Pulses.push_back(PulseGen.Spawn(t, shiftx * 2.0, shifty * 2.0));
	f.PulseCount = 0;
	for (size_t i = Pulses.size(); i-- > 0; ) {
		double hx, hy, tx, ty, alpha;
		if (!HoloDome::Pulse_At(Pulses[i], t, hx, hy, tx, ty, alpha)) {
			Pulses.erase(Pulses.begin() + (std::ptrdiff_t)i);
			continue;
		}
		hx += shiftx * 2.0;
		hy += shifty * 2.0;
		tx += shiftx * 2.0;
		ty += shifty * 2.0;
		double v[3];
		if (alpha <= 0.0 || (globe && HoloDome::On_Globe(Globe, hx, hy, v))) continue;
		float * p = f.Pulses[f.PulseCount++];
		p[0] = (float)(hx * 0.5);
		p[1] = (float)(hy * 0.5);
		p[2] = (float)(tx * 0.5);
		p[3] = (float)(ty * 0.5);
		p[4] = (float)alpha;
	}
}


/*
**	Rasterizes a campaign stage's GDI, Nod and selectable target territories once into a compact
**	equirectangular GPU mask pair (s_hsCamp BGRA8 + s_hsCampId RG8), eliminating per-frame CPU
**	re-rasterization and 4K texture uploads during globe flight, drag, zoom and hover.
*/
bool HoloShellClass::Ensure_Campaign_Stage_Gpu(std::string const & stage_name)
{
	if (stage_name == CampaignStageName && CampaignStageGen == Generation && (CampaignBox[2] <= 0.0f || GpuShell_Has_Campaign())) {
		return(CampaignBox[2] > 0.0f);
	}
	HoloCampaignMap::StageType const * st = HoloCampaignMap::Find_Stage(stage_name);
	if (st == nullptr || st->Rings.empty()) {
		CampaignStageName = stage_name;
		CampaignStageGen = Generation;
		CampaignBox[0] = CampaignBox[1] = CampaignBox[2] = CampaignBox[3] = 0.0f;
		CampaignTargetKeys.clear();
		GpuShell_Clear_Campaign();
		return(false);
	}

	bool any_pt = false;
	double lat_min = 90.0, lat_max = -90.0;
	double ref_lon = 0.0;
	double dlon_min = 0.0, dlon_max = 0.0;
	std::vector<HoloCampaignMap::RingType const *> gdi_rings;
	std::vector<HoloCampaignMap::RingType const *> nod_rings;
	std::vector<int> target_keys;
	for (HoloCampaignMap::RingType const & ring : st->Rings) {
		if (ring.Points.size() < 6) continue;
		if (ring.Layer == 'G') {
			gdi_rings.push_back(&ring);
		} else if (ring.Layer == 'N') {
			nod_rings.push_back(&ring);
		} else if (ring.Layer == 'T') {
			if (std::find(target_keys.begin(), target_keys.end(), ring.Key) == target_keys.end() && target_keys.size() < 63) {
				target_keys.push_back(ring.Key);
			}
		} else {
			continue;
		}
		for (size_t i = 0; i + 1 < ring.Points.size(); i += 2) {
			double const lat = ring.Points[i];
			double const lon = ring.Points[i + 1];
			if (!any_pt) {
				any_pt = true;
				ref_lon = lon;
				lat_min = lat_max = lat;
				dlon_min = dlon_max = 0.0;
			} else {
				lat_min = std::min(lat_min, lat);
				lat_max = std::max(lat_max, lat);
				double const d = std::remainder(lon - ref_lon, 360.0);
				dlon_min = std::min(dlon_min, d);
				dlon_max = std::max(dlon_max, d);
			}
		}
	}
	if (!any_pt) {
		CampaignStageName = stage_name;
		CampaignStageGen = Generation;
		CampaignBox[0] = CampaignBox[1] = CampaignBox[2] = CampaignBox[3] = 0.0f;
		CampaignTargetKeys.clear();
		GpuShell_Clear_Campaign();
		return(false);
	}

	double const raw_lat_span = std::max(0.5, lat_max - lat_min);
	double const raw_lon_span = std::max(0.5, dlon_max - dlon_min);
	double const pad_lat = std::max(1.5, raw_lat_span * 0.08);
	double const pad_lon = std::max(2.0, raw_lon_span * 0.08);
	double const lat_top = std::min(90.0, lat_max + pad_lat);
	double const lat_bot = std::max(-90.0, lat_min - pad_lat);
	double const lat_center = 0.5 * (lat_top + lat_bot);
	double const lat_span = std::max(0.5, lat_top - lat_bot);
	double lon_span = std::min(360.0, raw_lon_span + 2.0 * pad_lon);
	double lon_center = lon_span >= 359.0 ? 0.0 : std::remainder(ref_lon + 0.5 * (dlon_min + dlon_max), 360.0);

	double const cos_lat = std::max(0.25, std::cos(lat_center * HoloDome::DEG));
	double const eff_w = std::max(0.5, lon_span * cos_lat);
	double const eff_h = std::max(0.5, lat_span);
	double const px_per_deg = std::min(1280.0 / eff_w, 1024.0 / eff_h);
	int const tex_w = std::clamp((int)std::lround(eff_w * px_per_deg), 128, 1280);
	int const tex_h = std::clamp((int)std::lround(eff_h * px_per_deg), 128, 1024);
	size_t const total = (size_t)tex_w * (size_t)tex_h;
	std::vector<uint32_t> camp_rgba(total, 0u);
	std::vector<uint16_t> camp_ids(total, 0u);
	std::vector<uint32_t> scratch(total, 0u);

	auto add_stage_rings = [&](Gdiplus::GraphicsPath & path, std::vector<HoloCampaignMap::RingType const *> const & rings) {
		std::vector<Gdiplus::PointF> pts;
		for (HoloCampaignMap::RingType const * ring : rings) {
			pts.clear();
			pts.reserve(ring->Points.size() / 2);
			for (size_t i = 0; i + 1 < ring->Points.size(); i += 2) {
				double const lat = ring->Points[i];
				double const lon = ring->Points[i + 1];
				double const dlon = std::remainder(lon - lon_center, 360.0);
				float const px = (float)((dlon / lon_span + 0.5) * tex_w);
				float const py = (float)(((lat_center - lat) / lat_span + 0.5) * tex_h);
				pts.push_back(Gdiplus::PointF(px, py));
			}
			if (pts.size() < 3) continue;
			path.StartFigure();
			path.AddLines(pts.data(), (INT)pts.size());
			path.CloseFigure();
		}
	};
	auto render_scratch = [&](auto && draw_fn) {
		std::fill(scratch.begin(), scratch.end(), 0u);
		Gdiplus::Bitmap bmp(tex_w, tex_h, tex_w * 4, PixelFormat32bppPARGB, (BYTE *)scratch.data());
		Gdiplus::Graphics g(&bmp);
		g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
		draw_fn(g);
		g.Flush(Gdiplus::FlushIntentionSync);
	};

	float const base_w = std::clamp((float)std::min(tex_w, tex_h) * 0.0042f, 2.2f, 5.5f);

	// Channel R (bits 16..23): GDI held territory fill.
	if (!gdi_rings.empty()) {
		Gdiplus::GraphicsPath path(Gdiplus::FillModeAlternate);
		add_stage_rings(path, gdi_rings);
		render_scratch([&](Gdiplus::Graphics & g) {
			Gdiplus::SolidBrush brush(Gdiplus::Color(255, 255, 255, 255));
			g.FillPath(&brush, &path);
		});
		for (size_t i = 0; i < total; ++i) {
			uint32_t const a = scratch[i] >> 24;
			if (a > 0u) camp_rgba[i] |= (a << 16);
		}
	}

	// Channel G (bits 8..15): Nod held territory fill.
	if (!nod_rings.empty()) {
		Gdiplus::GraphicsPath path(Gdiplus::FillModeAlternate);
		add_stage_rings(path, nod_rings);
		render_scratch([&](Gdiplus::Graphics & g) {
			Gdiplus::SolidBrush brush(Gdiplus::Color(255, 255, 255, 255));
			g.FillPath(&brush, &path);
		});
		for (size_t i = 0; i < total; ++i) {
			uint32_t const a = scratch[i] >> 24;
			if (a > 0u) camp_rgba[i] |= (a << 8);
		}
	}

	// Channel B (bits 0..7): Held territory outlines (GDI + Nod).
	if (!gdi_rings.empty() || !nod_rings.empty()) {
		Gdiplus::GraphicsPath path(Gdiplus::FillModeAlternate);
		add_stage_rings(path, gdi_rings);
		add_stage_rings(path, nod_rings);
		render_scratch([&](Gdiplus::Graphics & g) {
			Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), base_w * 0.85f);
			pen.SetLineJoin(Gdiplus::LineJoinRound);
			g.DrawPath(&pen, &path);
		});
		for (size_t i = 0; i < total; ++i) {
			uint32_t const a = scratch[i] >> 24;
			if (a > 0u) camp_rgba[i] |= a;
		}
	}

	// Target regions: s_hsCampId R = fill slot (1..63), G = edge/glow owner slot (1..63),
	// s_hsCamp A = 0..96 outer glow, 97..255 crisp border.
	for (size_t si = 0; si < target_keys.size(); ++si) {
		uint16_t const slot = (uint16_t)(si + 1);
		int const key = target_keys[si];
		std::vector<HoloCampaignMap::RingType const *> trings;
		for (HoloCampaignMap::RingType const & ring : st->Rings) {
			if (ring.Layer == 'T' && ring.Key == key && ring.Points.size() >= 6) trings.push_back(&ring);
		}
		if (trings.empty()) continue;
		Gdiplus::GraphicsPath path(Gdiplus::FillModeAlternate);
		add_stage_rings(path, trings);

		// Interior fill -> fill slot & owner slot.
		render_scratch([&](Gdiplus::Graphics & g) {
			Gdiplus::SolidBrush brush(Gdiplus::Color(255, 255, 255, 255));
			g.FillPath(&brush, &path);
		});
		for (size_t i = 0; i < total; ++i) {
			if ((scratch[i] >> 24) >= 96u) {
				camp_ids[i] = (uint16_t)((slot << 8) | slot);
			}
		}

		// Crisp border -> A in [97..255], owner slot where exterior or own interior.
		render_scratch([&](Gdiplus::Graphics & g) {
			Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), base_w * 1.15f);
			pen.SetLineJoin(Gdiplus::LineJoinRound);
			g.DrawPath(&pen, &path);
		});
		for (size_t i = 0; i < total; ++i) {
			uint32_t const cov = scratch[i] >> 24;
			if (cov == 0u) continue;
			uint32_t const edge_a = 97u + (cov * 158u) / 255u;
			uint32_t const old_a = camp_rgba[i] >> 24;
			if (edge_a > old_a) {
				camp_rgba[i] = (camp_rgba[i] & 0x00FFFFFFu) | (edge_a << 24);
			}
			uint16_t const fill_id = (uint16_t)(camp_ids[i] & 0xFFu);
			if (cov >= 24u && (fill_id == 0u || fill_id == slot)) {
				camp_ids[i] = (uint16_t)((slot << 8) | fill_id);
			}
		}

		// Soft multi-ring outer glow -> A in [0..96] (never overwrites crisp border > 96).
		render_scratch([&](Gdiplus::Graphics & g) {
			static struct { float Mult; BYTE Alpha; } const rings_glow[3] = {
				{6.8f, 22}, {4.4f, 38}, {2.6f, 62}
			};
			for (auto const & rg : rings_glow) {
				Gdiplus::Pen pen(Gdiplus::Color(rg.Alpha, 255, 255, 255), base_w * rg.Mult);
				pen.SetLineJoin(Gdiplus::LineJoinRound);
				g.DrawPath(&pen, &path);
			}
		});
		for (size_t i = 0; i < total; ++i) {
			uint32_t const cov = scratch[i] >> 24;
			if (cov == 0u) continue;
			uint32_t const glow_a = std::min(96u, (cov * 96u + 127u) / 255u);
			uint32_t const old_a = camp_rgba[i] >> 24;
			if (glow_a > old_a) {
				camp_rgba[i] = (camp_rgba[i] & 0x00FFFFFFu) | (glow_a << 24);
			}
			if ((camp_ids[i] >> 8) == 0u && glow_a >= 8u) {
				camp_ids[i] = (uint16_t)((slot << 8) | (camp_ids[i] & 0xFFu));
			}
		}
	}

	GpuShell_Set_Campaign(camp_rgba.data(), camp_ids.data(), tex_w, tex_h);
	CampaignStageName = stage_name;
	CampaignStageGen = Generation;
	CampaignTargetKeys = std::move(target_keys);
	CampaignBox[0] = (float)lon_center;
	CampaignBox[1] = (float)lat_center;
	CampaignBox[2] = (float)(1.0 / lon_span);
	CampaignBox[3] = (float)(1.0 / lat_span);
	return(true);
}


/*
**	The dome's HUD, the preview's drawOverlay (template.html:498-582) without the corona, which the
**	shader draws. Design units: every preview length is doubled. Text placed by its baseline.
*/
void HoloShellClass::Draw_Hud(HoloHudType const & hud)
{
	using namespace HoloDome;
	double const t = Clock;
	bool const nod = hud.Nod;
	RectType const & c = GlobeClip;
	DomeType const & d = Globe;
	HoloRectType const screen = Screen_Rect();

	// The canvas is the clip grown up and right for the menu's callout, which leaves the clip, and kept on the screen.
	float const scale = Frame.Scale > 0.0f ? Frame.Scale : 1.0f;
	double const * A = d.Apex;
	float const w_earth = (float)ViewWeight[HOLO_VIEW_EARTH];
	float const w_tour = (float)ViewWeight[HOLO_VIEW_TOUR];
	float const w_relays = (float)ViewWeight[HOLO_VIEW_RELAYS];
	float const w_archive = (float)ViewWeight[HOLO_VIEW_ARCHIVE];

	// Campaign stage territories are rendered directly on the GPU dome shader (0 ms CPU per frame).
	if (!hud.CampaignStage.empty() && Ensure_Campaign_Stage_Gpu(hud.CampaignStage)) {
		int sel_slot = 0;
		int hov_slot = 0;
		for (size_t i = 0; i < CampaignTargetKeys.size(); ++i) {
			if (hud.CampaignTargetKey >= 0 && CampaignTargetKeys[i] == hud.CampaignTargetKey) sel_slot = (int)i + 1;
			if (hud.CampaignHoverKey >= 0 && CampaignTargetKeys[i] == hud.CampaignHoverKey) hov_slot = (int)i + 1;
		}
		bool const show_all = hud.CampaignShowAllTargets || hud.CampaignTargetKey < 0;
		for (int i = 0; i < 4; ++i) Frame.CampBox[i] = CampaignBox[i];
		Frame.CampParams[0] = (float)sel_slot;
		Frame.CampParams[1] = (float)hov_slot;
		Frame.CampParams[2] = show_all ? 1.0f : 0.0f;
		Frame.CampParams[3] = (hud.CampaignNod ? -1.0f : 1.0f) * std::clamp(hud.HudOpacity, 0.0f, 1.0f);
	}

	// The projected layers must use the same view as this frame's globe, even during a turn.
	char projection[240];
	std::snprintf(projection, sizeof(projection), "%.3f|%.3f|%.1f|%.1f|%.1f|%.1f|%.1f|%.1f|%.1f|%d|%.5f|%.1f|%.1f|%.3f|%.3f",
		d.Lat, d.Lon, d.CX, d.CY, d.R, c.X, c.Y, c.W, c.H, d.Dome ? 1 : 0, scale, Frame.OffX, Frame.OffY, hud.TargetLat, hud.TargetLon);

	unsigned camp_state = 0u;
	float camp_prog = 0.0f;
	for (size_t i = 0; i < hud.CampaignArcs.size(); ++i) {
		camp_prog += hud.CampaignArcs[i].Fraction;
		if (hud.CampaignArcs[i].Active) camp_state ^= (unsigned)(1u << (i & 15));
	}
	for (size_t i = 0; i < hud.CampaignMarkers.size(); ++i) {
		camp_prog += hud.CampaignMarkers[i].Appear;
		if (hud.CampaignMarkers[i].Active) camp_state ^= (unsigned)(1u << ((i + 16) & 30));
		if (hud.CampaignMarkers[i].Hover) camp_state ^= (unsigned)(1u << ((i + 24) & 30)) ^ 0x80000000u;
	}
	char ikey_buf[576];
	std::snprintf(ikey_buf, sizeof(ikey_buf), "%d|%d|%d|%d|%d|%d|%d|%s|%s|%d|%d|%d|%d|%d|%d|%d|%d|%d|%u|%d",
		(int)ViewMode, hud.Menu ? 1 : 0, hud.Nod ? 1 : 0, hud.Neutral ? 1 : 0, hud.ContactDown ? 1 : 0,
		hud.Spot, hud.Selected,
		hud.CampaignStage.c_str(), hud.Order.Operation.c_str(),
		hud.HasTargetPin ? 1 : 0, hud.Order.Active ? 1 : 0, hud.HideOrbits ? 1 : 0, hud.CampaignNod ? 1 : 0,
		hud.CampaignShowAllTargets ? 1 : 0,
		(int)hud.CampaignArcs.size(), (int)hud.CampaignMarkers.size(),
		(int)std::lround(hud.HudOpacity * 100.0f), Frozen ? 1 : 0, camp_state, hud.ShowRelayRegions ? 1 : 0);
	std::string const interact_key = std::string(ikey_buf) + "|" + hud.Order.Origin + "|" + hud.Order.Verb
		+ (hud.Order.Nod ? "|nod" : "|gdi") + (hud.Order.Tour ? "|tour" : "|campaign");
	std::string const pose_key = std::string(projection) + "|" + std::to_string(hud.Order.Lat) + "|" + std::to_string(hud.Order.Lon)
		+ "|" + std::to_string(std::lround(w_earth * 100.0f)) + "|" + std::to_string(std::lround(w_relays * 100.0f))
		+ "|" + std::to_string(std::lround(camp_prog * 30.0f));
	bool const hud_cached = !Frozen && interact_key == HudLastInteractKey && pose_key == HudLastPoseKey
		&& HudLastGen == Generation && GpuShell_Has_Layer(HOLO_HUD) && GlobeLabelScale == scale
		&& (GlobeLabels.empty() || GpuShell_Has_Layer(HOLO_GLOBE_LABELS))
		&& (CampaignCards.empty() || (CampaignCardScale == scale && CampaignCardGen == Generation && GpuShell_Has_Layer(HOLO_CAMPAIGN_STAGE)))
		&& (!HudLastScrimActive || GpuShell_Has_Layer(HOLO_ORDER_LABEL));
	// The cursor only moves the draw rectangle. Reuse the same obstacles as the
	// displayed HUD even while the camera moves.
	auto draw_tip = [&] {
		if (hud.Menu || hud.Tip < 0 || hud.CampaignShowAllTargets || !hud.CampaignStage.empty()) return;
		std::string const head = Shell_Upper(std::string(hud.TipHead).c_str()), name = Shell_Upper(std::string(hud.TipName).c_str());
		float const head_width = Hud.Measure(head.c_str(), SHELL_FONT_MONO, 18.0f, 0.14f);
		float const name_width = Hud.Measure(name.c_str(), SHELL_FONT_DISPLAY, 26.0f, 0.05f);
		float const width = std::max(head_width, name_width) + 54.0f;
		// Beside the mouse where that hides no other territory to choose; else on one line at the foot of the globe,
		// or at its head where the foot holds one.
		auto const taken = [&](ShellTip::Box const & box) {return(Front_Under(box, hud.Tip));};
		ShellTip::Box box;
		bool const line = !HudLabels.Place_Tip({608, 356, 2060, 1486}, (float)hud.TipX, (float)hud.TipY, 44, width, 91.0f, taken, box);
		if (line) {
			box.W = head_width + name_width + 84.0f;
			box.H = 52.0f;
			box.X = 1638.0f - box.W * 0.5f;
			box.Y = 1842.0f;
			ShellTip::Box const top = {box.X, 346.0f, box.W, box.H};
			auto const is_clear = [&](ShellTip::Box const & at) {
				return(HudLabels.Clear(at) && !ShellTip::Touches(at, {(float)hud.TipX, (float)hud.TipY, 44.0f}) && !taken(at));
			};
			if (!is_clear(box) && is_clear(top)) box = top;
		}
		if (!Has_Sprite(TOUR_TIP_SLOT) || TipRegion != hud.Tip || TipColor != hud.TipRgb ||
			TipHeading != hud.TipHead || TipTitle != hud.TipName || TipIsLine != line) {
			TipRegion = hud.Tip;
			TipColor = hud.TipRgb;
			TipHeading = hud.TipHead;
			TipTitle = hud.TipName;
			TipIsLine = line;
			ShellCanvasClass & tip = Begin_Sprite(TOUR_TIP_SLOT, {0, 0, box.W, box.H});
			if (line) {
				tip.Fill(0, 0, box.W, box.H, 0x050607, A8(0.92));
				tip.Fill(0, 0, 6, box.H, TipColor);
				tip.Text(30, Holo_Css_Text(17, 18), head.c_str(), SHELL_FONT_MONO, 18, 0xBFC9C5, SHELL_ALIGN_LEFT, 0.14f);
				tip.Text(60 + head_width, Holo_Css_Text(13, 26), name.c_str(), SHELL_FONT_DISPLAY, 26, 0xF4F6F5, SHELL_ALIGN_LEFT, 0.05f);
			} else {
				tip.Fill(0, 0, width, 91, 0x050607, A8(0.92));
				tip.Fill(0, 0, 6, 91, TipColor);
				tip.Text(30, Holo_Css_Text(14, 18), head.c_str(), SHELL_FONT_MONO, 18, 0xBFC9C5, SHELL_ALIGN_LEFT, 0.14f);
				tip.Text(30, Holo_Css_Text(44.5f, 26), name.c_str(), SHELL_FONT_DISPLAY, 26, 0xF4F6F5, SHELL_ALIGN_LEFT, 0.05f);
			}
			Commit_Sprite(TOUR_TIP_SLOT);
		}
		SpriteRect[TOUR_TIP_SLOT].X = box.X;
		SpriteRect[TOUR_TIP_SLOT].Y = box.Y;
		Add_Sprite(TOUR_TIP_SLOT, hud.HudOpacity);
	};
	if (hud_cached) {
		if (hud.OutOrderHit != nullptr) *hud.OutOrderHit = HudLastOrderHit;
		if (HudLastScrimActive) {
			if (HudLastScrimTour) {
				Add_Radial(HudLastScrimCX, HudLastScrimCY, HudLastScrimRX, HudLastScrimRY, 0x030603u, A8(0.92 * hud.HudOpacity), A8(0.62 * hud.HudOpacity), 0.52f, 0, 1.0f);
			} else {
				Add_Radial(HudLastScrimCX, HudLastScrimCY, HudLastScrimRX, HudLastScrimRY, 0x030606u, A8(0.88 * hud.HudOpacity), A8(0.54 * hud.HudOpacity), 0.50f, 0, 1.0f);
			}
		}
		HoloDrawType draw;
		draw.Kind = HOLO_DRAW_TEXTURE;
		draw.Layer = HOLO_HUD;
		draw.Rect = HudLastArea;
		draw.Opacity = hud.HudOpacity;
		Add_Draw(draw);
		for (auto const & label : GlobeLabelDraws) Add_Draw(label);
		for (auto const & card : CampaignCardDraws) Add_Draw(card);
		draw_tip();
		return;
	}

	HudLabels.Markers.clear();
	HudLabels.Labels.clear();
	// Campaign callout cards render on their own native-res cached strip (HOLO_CAMPAIGN_STAGE), so the
	// scaled vector HUD always stays at 0.55x (4.5x smaller than 4K full-res, matching WDT).
	float const hud_scale = std::min(scale, std::max(0.5f, scale * 0.55f));
	// Moving labels share a native-resolution strip independent of the scaled globe effects.
	GlobeLabelDraws.clear();
	CampaignCardDraws.clear();
	std::vector<GlobeLabel> labels;
	std::vector<CampaignCardSpec> camp_cards;
	int const row = (int)std::ceil(42.0f * scale) + 8;
	int strip_width = 0;
	auto label = [&](float x, float y, char const * name, float width, unsigned ink, bool orbit, double opacity) {
		int const pixels = (int)std::ceil(width * scale) + 12;
		strip_width = std::max(strip_width, pixels);
		labels.push_back({name, ink, orbit});
		HoloDrawType draw;
		draw.Layer = HOLO_GLOBE_LABELS;
		draw.Rect = {x - 4.0f / scale, y - 4.0f / scale, pixels / scale, row / scale};
		draw.Opacity = (float)opacity * hud.HudOpacity;
		GlobeLabelDraws.push_back(draw);
	};
	float ax0 = std::max(screen.X, (float)c.X);
	if (hud.Menu) {
		ax0 = std::max(ax0, (float)std::floor(d.CX - d.R * 1.35));
	}
	// Only the main menu's #order callout overhangs above/right of GlobeClip; clamp tightly on operations/tour maps.
	float const ay0 = hud.Menu ? std::max(screen.Y, (float)c.Y - 200.0f) : std::max(screen.Y, (float)c.Y);
	float const ax1 = hud.Menu ? std::min(screen.X + screen.W, (float)(c.X + c.W) + 440.0f) : std::min(screen.X + screen.W, (float)(c.X + c.W));
	float const ay1 = std::min(screen.Y + screen.H, (float)(c.Y + c.H));
	HoloRectType area = {ax0, ay0, std::max(0.0f, ax1 - ax0), std::max(0.0f, ay1 - ay0)};
	int const x0 = (int)std::floor(Frame.OffX + area.X * hud_scale);
	int const y0 = (int)std::floor(Frame.OffY + area.Y * hud_scale);
	int const x1 = (int)std::ceil(Frame.OffX + (area.X + area.W) * hud_scale);
	int const y1 = (int)std::ceil(Frame.OffY + (area.Y + area.H) * hud_scale);
	if (x1 <= x0 || y1 <= y0) return;
	Hud.Resize(x1 - x0, y1 - y0, true);
	Hud.Clear_Clip();
	Hud.Clear_Transparent();
	Hud.Set_Transform(hud_scale, Frame.OffX - x0, Frame.OffY - y0);
	area = {(x0 - Frame.OffX) / hud_scale, (y0 - Frame.OffY) / hud_scale, (x1 - x0) / hud_scale, (y1 - y0) / hud_scale};
	ShellCanvasClass & o = Hud;
	float const px = 2.0f;	// one preview pixel
	float const dev = 1.0f / hud_scale;	// one device pixel: the width of the WebGL lines (orbits, plumbs, bars)

	// Fast software premultiplied radial dot stamp for MenuStudio dual dotted latitude scan (menu/archive backdrop only;
	// skipped on the Campaign Directive Map to match WDT's clean tactical globe and avoid per-frame software dot blending).
	float const scan_w = (hud.Menu || hud.CampaignStage.empty())
		? (std::min(1.0f, w_earth + 0.22f * w_archive) * hud.HudOpacity)
		: 0.0f;
	if (scan_w > 0.01f) {
		double const offset = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL) ? std::cos(t * 2.0 * PI / 40.0) : 0.83;
		unsigned const scan_col = nod ? Holo_Palette(true).Hot : 0xFFD061u;
		unsigned const sr = (scan_col >> 16) & 255u;
		unsigned const sg = (scan_col >> 8) & 255u;
		unsigned const sb = scan_col & 255u;
		int const buf_w = o.Get_Width();
		int const buf_h = o.Get_Height();
		uint32_t * buf = o.Get_Pixels();
		float const toff_x = Frame.OffX - (float)x0;
		float const toff_y = Frame.OffY - (float)y0;
		int const clip_l = std::max(0, (int)std::floor(toff_x + (float)c.X * hud_scale));
		int const clip_t = std::max(0, (int)std::floor(toff_y + (float)c.Y * hud_scale));
		int const clip_r = std::min(buf_w, (int)std::ceil(toff_x + (float)(c.X + c.W) * hud_scale));
		int const clip_b = std::min(buf_h, (int)std::ceil(toff_y + (float)(c.Y + c.H) * hud_scale));
		float const r_inner = 4.5f * hud_scale;
		float const r_outer = 9.0f * hud_scale;
		int const rad_i = (int)std::ceil(r_outer) + 1;
		struct ScanCircle {
			double X[136], Z[136];
			ScanCircle() {
				for (int i = 0; i < 136; ++i) {
					X[i] = std::cos(i * 2.0 * PI / 136);
					Z[i] = std::sin(i * 2.0 * PI / 136);
				}
			}
		};
		static ScanCircle const circle;
		double const attenuation = 1.0 - 0.4 * std::exp(-180.0 * offset * offset);
		for (int sgn : {-1, 1}) {
			double const lat_r = (34.0 + sgn * 26.0 * offset) * DEG;
			double const rad_c = std::cos(lat_r) * 1.009;
			double const h_c = std::sin(lat_r) * 1.009;
			double const cp = std::cos(sgn * t * 0.16), sp = std::sin(sgn * t * 0.16);
			for (int i = 0; i < 136; ++i) {
				PointType const p = Deck_Point(d, rad_c * circle.X[i], h_c, rad_c * circle.Z[i]);
				if (!p.Visible || p.X > screen.X + screen.W || p.Y < screen.Y) continue;
				double const power = (0.64 + 0.36 * (circle.X[i] * cp - circle.Z[i] * sp)) * attenuation;
				float const al = scan_w * (float)power * 0.65f;
				if (al <= 0.004f) continue;
				float const fx = toff_x + (float)p.X * hud_scale;
				float const fy = toff_y + (float)p.Y * hud_scale;
				int const px0 = std::max(clip_l, (int)std::floor(fx - (float)rad_i));
				int const py0 = std::max(clip_t, (int)std::floor(fy - (float)rad_i));
				int const px1 = std::min(clip_r, (int)std::ceil(fx + (float)rad_i) + 1);
				int const py1 = std::min(clip_b, (int)std::ceil(fy + (float)rad_i) + 1);
				for (int yy = py0; yy < py1; ++yy) {
					float const dy = ((float)yy + 0.5f) - fy;
					float const dy2 = dy * dy;
					uint32_t * row = buf + (size_t)yy * (size_t)buf_w;
					for (int xx = px0; xx < px1; ++xx) {
						float const dx = ((float)xx + 0.5f) - fx;
						float const dist = std::sqrt(dx * dx + dy2);
						if (dist >= r_outer + 0.5f) continue;
						float const cov_out = std::clamp(r_outer + 0.5f - dist, 0.0f, 1.0f) * 0.36f;
						float const cov_in = std::clamp(r_inner + 0.5f - dist, 0.0f, 1.0f);
						float const cov = cov_in + cov_out * (1.0f - cov_in);
						int const ai = std::clamp((int)std::lround(al * cov * 255.0f), 0, 255);
						if (ai > 0) row[xx] = ShellBlend::Over(row[xx], sr, sg, sb, (unsigned)ai);
					}
				}
			}
		}
	}

	auto text = [&](double x, double baseline, char const * s, ShellFontType font, float size, unsigned rgb, double alpha, ShellAlignType align = SHELL_ALIGN_LEFT) {
		o.Text((float)x, (float)(baseline - size * 1.0), s, font, size, rgb, align, 0.0f, A8(alpha));
	};

	o.Set_Clip((float)c.X, (float)c.Y, (float)c.W, (float)c.H);

	// Deck bearings (legacy non-MenuStudio views only; avoids leaking "270° W" into Options nav row).
	if (!hud.Menu) {
		static struct {int Deg; char const * Text;} const bearings[] = {{0, "000\xC2\xB0 N"}, {90, "090\xC2\xB0 E"}, {180, "180\xC2\xB0 S"}, {270, "270\xC2\xB0 W"}};
		for (auto const & b : bearings) {
			double const a = b.Deg * DEG;
			PointType const p = Deck_Point(d, std::sin(a) * 1.48, 0.002, std::cos(a) * 1.48);
			text(p.X, p.Y + 3 * px, b.Text, SHELL_FONT_MONO, 17.0f, Kh(0xA8CEBA, nod), 0.58, SHELL_ALIGN_CENTER);
		}
	}

	// Orbit rings, nodal markers, plumb lines and satellites (Gemini lines 2274-2352, 4066-4084).
	static unsigned const orbit_rgb[2] = {Aces_Srgb_Hex(0x6EBC90), Aces_Srgb_Hex(0x5CA37A)};
	static unsigned const plumb_rgb = Aces_Srgb_Hex(0x6EBC90);
	// The satellites keep the preview's raw colours (decision 29); orbits and plumb lines stay tone mapped.
	static unsigned const bar_rgb = 0x00F5C8;
	static unsigned const sat_rgb = 0xF4F6F5;
	// MenuStudio orbits.js:70-159 (3 amber tracks, strict back-face occlusion, left fade, collision-avoiding 28D labels)
	// vs legacy non-MenuStudio views. Always respect hud.HideOrbits!
	if (!hud.HideOrbits) {
		if (hud.Menu) {
			struct MsTrack { int Kind; double Radius, Inc, Yaw, Phase, Rate; int Count; };
			static constexpr MsTrack ms_tracks[] = {
				{0, 1.25, 65.0, -17.0, 132.0, -2.45, 1},	// GDSS Philadelphia
				{1, 1.194, -28.0, 114.0, 261.0, 3.7, 4},	// Relay ring A
				{1, 1.24, 28.0, 24.0, 97.0, 3.45, 2},		// Relay ring B
			};
			auto ms_orbit = [&](MsTrack const & tr, double a_rad, double w[3]) {
				double const s = std::sin(a_rad) * tr.Radius;
				double const x = std::cos(a_rad) * tr.Radius;
				double const y = s * std::sin(tr.Inc * DEG);
				double const z = s * std::cos(tr.Inc * DEG);
				double const cy = std::cos(tr.Yaw * DEG), sy = std::sin(tr.Yaw * DEG);
				w[0] = x * cy + z * sy;
				w[1] = y;
				w[2] = -x * sy + z * cy;
			};
			double const orb_op = (1.0 - std::max(w_archive, w_tour * 0.45f)) * hud.HudOpacity * (hud.ContactDown ? 0.36 : 1.0);
			if (orb_op > 0.02) {
				auto left_fade = [](double px_d) -> double {
					return std::clamp((px_d - 1290.0) / (2080.0 - 1290.0), 0.0, 1.0);
				};
				struct OrbObj { int Kind; double X, Y, Z; };
				std::vector<OrbObj> objects;
				for (int ti = 0; ti < 3; ti++) {
					MsTrack const & tr = ms_tracks[ti];
					bool const station = (tr.Kind == 0);
					double const tr_alpha = orb_op * (station ? 0.82 : 0.54);
					std::vector<float> run;
					auto flush = [&](double seg_x) {
						double const lf = left_fade(seg_x);
						if (run.size() >= 4 && lf > 0.02) {
							o.Polyline(run.data(), (int)run.size() / 2, station ? 2.7f : 2.0f, 0xFFCE69, A8(tr_alpha * lf));
						}
						run.clear();
					};
					double seg_sum_x = 0.0;
					int seg_n = 0;
					for (int i = 0; i <= 360; i++) {
						double w[3];
						ms_orbit(tr, (double)i * 2.0 * PI / 360.0, w);
						bool const dash_ok = station || ((i % 6) < 4);
						PointType const p = (dash_ok && w[1] >= -1e-6) ? Deck_Point(d, w[0], w[1], w[2]) : PointType{0.0, 0.0, false};
						// Strict back-face occlusion: never draw occluded tracks behind the dome.
						if (!p.Visible) {
							flush(seg_n > 0 ? seg_sum_x / seg_n : 0.0);
							seg_sum_x = 0.0;
							seg_n = 0;
							continue;
						}
						if (run.size() >= 18) {
							flush(seg_sum_x / seg_n);
							seg_sum_x = 0.0;
							seg_n = 0;
						}
						run.push_back((float)p.X);
						run.push_back((float)p.Y);
						seg_sum_x += p.X;
						seg_n++;
					}
					flush(seg_n > 0 ? seg_sum_x / seg_n : 0.0);

					for (int j = 0; j < tr.Count; j++) {
						double const ang = (tr.Phase + tr.Rate * t) * DEG + j * 2.0 * PI / tr.Count;
						double w[3];
						ms_orbit(tr, ang, w);
						if (w[1] < -1e-6) continue;
						PointType const p = Deck_Point(d, w[0], w[1], w[2]);
						if (!p.Visible) continue;
						objects.push_back({tr.Kind, p.X, p.Y, w[2]});
					}
				}
				// Ion cannon at (lat 0, lon 20, dist 1.30) with strict back-face occlusion.
				{
					double ion[3];
					View_Vector(d, 0.0, 20.0, ion);
					double const ix = d.CX + 1.30 * d.R * ion[0];
					double const iy = d.CY - 1.30 * d.R * ion[1];
					double const dx_i = ix - d.CX, dy_i = iy - d.CY;
					bool const exposed = (ion[1] * A[1] + ion[2] * A[2] >= -1e-6) && (ion[2] >= 0.0 || (dx_i * dx_i + dy_i * dy_i > d.R * d.R));
					if (exposed) objects.push_back({2, ix, iy, ion[2]});
				}

				struct Box { double L, T, R, B; };
				std::vector<Box> boxes;
				if (hud.Order.Active) {
					PointType const lp = Project(d, hud.Order.Lat, hud.Order.Lon);
					if (lp.Visible) boxes.push_back({lp.X - 92.0, lp.Y - 284.0, lp.X + 800.0, lp.Y + 90.0});
				}
				auto occupied = [&](double x, double y, double w, double h) {
					for (Box const & b : boxes) {
						if (x + w > b.L && x < b.R && y + h > b.T && y < b.B) return true;
					}
					return false;
				};
				std::sort(objects.begin(), objects.end(), [](OrbObj const & a, OrbObj const & b) { return a.Z > b.Z; });
				bool relay_named = false;
				for (OrbObj const & ob : objects) {
					if (ob.X < 1410.0 || ob.X > 3860.0 || ob.Y < 196.0 || ob.Y > 2180.0 || occupied(ob.X - 22.0, ob.Y - 22.0, 44.0, 44.0)) continue;
					double const al = orb_op * std::clamp((ob.X - 1410.0) / 120.0, 0.0, 1.0) * std::clamp((ob.Y - 196.0) / 88.0, 0.0, 1.0);
					if (al <= 0.02) continue;
					float const ox = (float)ob.X, oy = (float)ob.Y;
					if (ob.Kind == 1) {
						o.Ellipse(ox, oy, 8.0f, 8.0f, 0xFFCE70, A8(al));
					} else if (ob.Kind == 0) {
						float const dm[8] = {ox, oy - 16.0f, ox + 16.0f, oy, ox, oy + 16.0f, ox - 16.0f, oy};
						o.Polygon(dm, 4, 0x0D0D09, A8(al));
						o.Polyline(dm, 4, 3.6f, 0xFFF0B2, A8(al), true);
					} else {
						o.Fill(ox - 10.0f, oy - 10.0f, 20.0f, 20.0f, 0x0D0D09, A8(al));
						o.Frame(ox - 10.0f, oy - 10.0f, 20.0f, 20.0f, 3.6f, 0xFFF0B2, A8(al));
					}
					if (ob.Y > 2060.0 || al < 0.28) continue;
					if (ob.Kind == 1 && relay_named) continue;
					char const * name = (ob.Kind == 0)
						? (hud.ContactDown ? "PHILADELPHIA  /  LINK LOST" : (nod ? "PHILADELPHIA" : "GDSS PHILADELPHIA"))
						: (ob.Kind == 2 ? (nod ? "GDI ION CANNON" : "ION CANNON") : (hud.ContactDown ? "LINK LOST" : (nod ? "GDI RELAY" : "COMSAT")));
					float const lw = o.Measure(name, SHELL_FONT_MONO, 28.0f);
					double const x0 = ((ob.X < d.CX && ob.X - lw - 32.0 >= 1444.0) || ob.X + 32.0 + lw > 3788.0) ? (ob.X - lw - 32.0) : (ob.X + 32.0);
					double const y0 = ob.Y + 10.0;
					if (x0 < 1444.0 || x0 + lw > 3788.0 || y0 > 2120.0 || occupied(x0, y0 - 34.0, lw, 48.0)) continue;
					label((float)x0, (float)y0 - 28.0f, name, lw, ob.Kind == 0 ? 0xFFE0A2 : 0xFCD494, true, al);
					if (ob.Kind == 1) relay_named = true;
					boxes.push_back({x0 - 14.0, y0 - 44.0, x0 + lw + 10.0, y0 + 12.0});
				}
			}
		} else {
			struct Track { double Inclination, Yaw, Rate, Radius, Start; int Count; };
			static constexpr Track tracks[] = {
				{28, 24, .16, 1.24, 0, 1}, {-28, 114, .145, 1.24, 0, 4},
				{9, -32, .095, 1.66, .922, 1}, {64, 30, -.06, 2.06, 3.51, 1}
			};
			// Inclination and yaw are fixed. Cache the transformed unit circles for both passes.
			struct OrbitPaths {
				double Points[4][241][3];
				OrbitPaths() {
					for (int i = 0; i <= 240; ++i) {
						double const u = i * 2.0 * PI / 240, cs = std::cos(u), sn = std::sin(u);
						for (int pi = 0; pi < 4; ++pi) {
							auto const & tr = tracks[pi];
							double const inc = tr.Inclination * DEG, yaw = tr.Yaw * DEG;
							double const ox = cs * tr.Radius, oz = sn * std::cos(inc) * tr.Radius;
							auto & p = Points[pi][i];
							p[0] = ox * std::cos(yaw) + oz * std::sin(yaw);
							p[1] = sn * std::sin(inc) * tr.Radius;
							p[2] = -ox * std::sin(yaw) + oz * std::cos(yaw);
						}
					}
				}
			};
			static OrbitPaths const paths;
			for (int pi = 0; pi < 4; pi++) {
				for (int pass = 0; pass < 2; pass++) {
					std::vector<float> run;
					auto flush = [&] {
						if (run.size() >= 4) o.Polyline(run.data(), (int)run.size() / 2, dev, Globe_Orbit_Rgb(pi, nod, orbit_rgb), A8(pass ? 0.44 * 0.37 : 0.44));
						run.clear();
					};
					for (int i = 0; i < 240; i++) {
						auto const & a = paths.Points[pi][i];
						auto const & b = paths.Points[pi][i + 1];
						bool draw = (pi < 2 ? i % 20 != 19 : i % (pi == 2 ? 2 : 3) == 0) && a[1] >= -0.001 && b[1] >= -0.001;
						PointType p, q;
						if (draw) {
							p = Deck_Point(d, a[0], a[1], a[2]);
							q = Deck_Point(d, b[0], b[1], b[2]);
							draw = !p.Visible == (pass == 1);
						}
						if (!draw) { flush(); continue; }
						if (run.empty()) { run.push_back((float)p.X); run.push_back((float)p.Y); }
						run.push_back((float)q.X); run.push_back((float)q.Y);
					}
					flush();
				}
			}
		}
	}

	if (hud.HasTargetPin) {
		PointType const p = Project(d, hud.TargetLat, hud.TargetLon);
		if (p.Visible) {
			unsigned const edge = hud.CampaignNod ? 0xFF8379u : 0x9BFFBDu;
			double const pulse = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL) ? std::fmod(t * 0.55, 1.0) : 0.3;
			o.Ellipse_Outline((float)p.X, (float)p.Y, (float)(42.0 + pulse * 30.0), (float)(42.0 + pulse * 30.0), 3.0f, edge, A8(0.55 * (1.0 - pulse) * hud.HudOpacity));
			o.Ellipse((float)p.X, (float)p.Y, 8.0f, 8.0f, 0x000000, A8(0.73 * hud.HudOpacity));
			o.Ellipse((float)p.X, (float)p.Y, 5.0f, 5.0f, 0xFFFDE5, A8(hud.HudOpacity));
		}
	}

	// MenuStudio CnCNet relay network layer with 9-offset collision-avoiding leader labels (previews.js:75-124).
	if (w_relays > 0.01f) {
		static std::vector<HoloRelays::LinkType> const relay_links = HoloRelays::Build_Links();
		unsigned const link_ink = nod ? Holo_Palette(true).Hot : (hud.Neutral ? 0x83E4AC : 0x9EE7EB);
		auto proj_unit = [&](HoloRelays::Vec3 const & u, double & ox, double & oy, double & oz) {
			double const lon_r = d.Lon * DEG;
			double const a_sin = std::sin(lon_r), b_cos = std::cos(lon_r);
			double const x = u.X * b_cos - u.Z * a_sin;
			double const z = u.Z * b_cos + u.X * a_sin;
			double const th = ((d.Dome ? std::min(88.0, d.Lat + DOME_OFFSET_DEG) : d.Lat) - TAU_DEG) * DEG;
			double const ct = std::cos(th), st = std::sin(th);
			double const vy = u.Y * ct - z * st;
			double const vz = u.Y * st + z * ct;
			ox = d.CX + d.R * x;
			oy = d.CY - d.R * vy;
			oz = vz;
			return vz > 0.0 && (!d.Dome || vy * A[1] + vz * A[2] >= -1e-6);
		};
		for (size_t li = 0; li < relay_links.size(); ++li) {
			HoloRelays::LinkType const & lk = relay_links[li];
			double const pulse = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL) ? std::fmod(t / lk.Duration + (double)li * 0.372, 1.0) : -1.0;
			double px0 = 0.0, py0 = 0.0, pz0 = 0.0;
			bool has_prev = false;
			for (size_t si = 0; si < lk.Points.size(); ++si) {
				double qx, qy, qz;
				bool const ok = proj_unit(lk.Points[si], qx, qy, qz);
				if (!ok) { has_prev = false; continue; }
				if (has_prev) {
					double const frac = (double)si / (double)(lk.Points.size() - 1);
					bool const hot = pulse >= frac && (pulse - frac) < 0.09;
					unsigned const col = hot ? 0xFFF2B0 : (lk.Primary ? 0xFFBD57 : link_ink);
					double const alpha = w_relays * hud.HudOpacity * (hot ? 1.0 : (lk.Primary ? 0.88 : 0.55));
					float const width = hot ? 5.4f : (lk.Primary ? 3.6f : 2.2f);
					o.Line((float)px0, (float)py0, (float)qx, (float)qy, width, col, A8(alpha));
				}
				px0 = qx; py0 = qy; pz0 = qz; has_prev = true;
			}
		}
		struct LabelBox { double L, T, R, B; };
		std::vector<LabelBox> bounds;
		struct VisSite { double X, Y, Z; char const * Name; bool Epic; };
		std::vector<VisSite> vis_sites;
		double const bottom = hud.ShowRelayRegions ? 1900.0 : SHELL_DESIGN_HEIGHT - 48.0;
		auto add_site = [&](HoloRelays::SiteType const & site, bool epic) {
			double sx, sy, sz;
			if (!proj_unit(HoloRelays::Unit(site.Lat, site.Lon), sx, sy, sz)) return;
			if (sx < 1432.0 || sx > SHELL_DESIGN_WIDTH - 24.0 || sy < 228.0 || sy > bottom - 24.0) return;
			if (epic && std::any_of(vis_sites.begin(), vis_sites.end(), [&](VisSite const & other) {
				return(std::hypot(sx - other.X, sy - other.Y) < 42.0);
			})) return;
			vis_sites.push_back({sx, sy, sz, site.Name, epic});
			bounds.push_back({sx - 22.0, sy - 22.0, sx + 22.0, sy + 22.0});
		};
		for (auto const & site : HoloRelays::SITES) add_site(site, false);
		if (hud.ShowRelayRegions) {
			for (auto const & region : HoloRelays::EPIC_REGIONS) add_site(region, true);
		}
		static double const offs[9][2] = {{1,-1},{-1,-1},{1,1},{-1,1},{-1.5,2},{0.5,-2},{0.5,2},{-2,-2.7},{-2,3}};
		for (VisSite const & vs : vis_sites) {
			double const sa = w_relays * hud.HudOpacity * std::clamp(vs.Z * 8.0, 0.0, 1.0);
			if (vs.Name[0] == '\0') {
				o.Ellipse((float)vs.X, (float)vs.Y, 9.2f, 9.2f, 0x060908, A8(sa));
				o.Ellipse((float)vs.X, (float)vs.Y, 6.2f, 6.2f, link_ink, A8(sa));
				continue;
			}
			if (vs.Epic) {
				o.Ellipse((float)vs.X, (float)vs.Y, 46.0f, 46.0f, HoloRelays::EPIC_INK, A8(sa * 0.18));
				Holo_Draw_Epic_Region(o, (float)vs.X, (float)vs.Y, 20.0f, A8(sa));
			} else {
				o.Ellipse((float)vs.X, (float)vs.Y, 46.0f, 46.0f, 0xFFB331, A8(sa * 0.28));
				o.Ellipse((float)vs.X, (float)vs.Y, 16.0f, 16.0f, 0x0A0E0D, A8(sa));
				o.Ellipse_Outline((float)vs.X, (float)vs.Y, 16.0f, 16.0f, 4.7f, 0xFFCD6B, A8(sa));
				o.Ellipse((float)vs.X, (float)vs.Y, 6.0f, 6.0f, 0xFFF7C0, A8(sa));
				if (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL) {
					double const beat = std::fmod(t * 0.39 + vs.X * 0.0005, 1.0);
					o.Ellipse_Outline((float)vs.X, (float)vs.Y, (float)(20.0 + beat * 26.0), (float)(20.0 + beat * 26.0), 2.8f, 0xFFCE70, A8(sa * (1.0 - beat)));
				}
			}
			float const tw = o.Measure(vs.Name, SHELL_FONT_MONO, 26.0f);
			for (auto const & od : offs) {
				double const tx = vs.X + od[0] * 92.0;
				double const ty = vs.Y + od[1] * 92.0 * HoloDome::LATTICE_SLOPE;
				double const xx = od[0] > 0 ? tx + 12.0 : tx - tw - 12.0;
				if (xx < 1490.0 || xx + tw > SHELL_DESIGN_WIDTH - 48.0 || ty < 264.0 || ty > bottom - 40.0) continue;
				bool clash = false;
				for (LabelBox const & b : bounds) {
					if (xx - 16.0 < b.R && xx + tw + 16.0 > b.L && ty + 24.0 > b.T && ty - 24.0 < b.B) { clash = true; break; }
				}
				if (clash) continue;
				bounds.push_back({xx, ty - 24.0, xx + tw, ty + 24.0});
				o.Line((float)(vs.X + od[0] * 18.0), (float)(vs.Y + od[1] * 18.0 * HoloDome::LATTICE_SLOPE), (float)tx, (float)ty, 2.8f, vs.Epic ? HoloRelays::EPIC_INK : 0xFFC967, A8(sa * 0.82));
				o.Fill((float)xx - 8.0f, (float)ty - 18.0f, tw + 16.0f, 36.0f, 0x030706, A8(sa * 0.82));
				label((float)xx, (float)ty - 13.0f, vs.Name, tw, vs.Epic ? HoloRelays::EPIC_INK : 0xFFE1A1, false, sa);
				break;
			}
		}
	}

	// Campaign directive great-circle arcs and mission markers on the 3D globe (styled in the WDT faction scheme).
	if (!hud.CampaignArcs.empty() || !hud.CampaignMarkers.empty()) {
		HoloPaletteType const & cpal = Holo_Palette(hud.CampaignNod);
		unsigned const camp_side = hud.CampaignNod ? cpal.Red : cpal.Gdi;
		unsigned const camp_front = HoloTour::Front_Ink(hud.CampaignNod ? HoloTour::NOD : HoloTour::GDI);
		unsigned const camp_hot = hud.CampaignNod ? 0xFF8379u : 0x9BFFBDu;
		double const * M = d.M;
		auto to_unit = [](double lat_d, double lon_d, double u[3]) {
			double const f = lat_d * DEG, l = lon_d * DEG, cf = std::cos(f);
			u[0] = cf * std::sin(l);
			u[1] = std::sin(f);
			u[2] = cf * std::cos(l);
		};
		for (HoloHudType::CampaignArcType const & arc : hud.CampaignArcs) {
			if (arc.Fraction <= 0.01f) continue;
			double u0[3], u1[3];
			to_unit(arc.Lat0, arc.Lon0, u0);
			to_unit(arc.Lat1, arc.Lon1, u1);
			double const dot = std::clamp(u0[0] * u1[0] + u0[1] * u1[1] + u0[2] * u1[2], -1.0, 1.0);
			double const omega = std::acos(dot);
			double const sin_o = std::sin(omega);
			int const steps = 24;
			std::vector<float> pts;
			pts.reserve((steps + 1) * 2);
			unsigned const col = arc.Active ? camp_hot : (arc.Past ? camp_side : cpal.Soft);
			int const al = A8((arc.Active ? 0.94 : (arc.Past ? 0.64 : 0.44)) * hud.HudOpacity);
			float const width = arc.Active ? 4.6f : (arc.Past ? 3.2f : 2.4f);
			auto flush_arc = [&]() {
				if (pts.size() >= 4) {
					if (arc.Active) {
						o.Polyline(pts.data(), (int)pts.size() / 2, width + 4.4f, 0x050607u, A8(0.62 * hud.HudOpacity));
					}
					o.Polyline(pts.data(), (int)pts.size() / 2, width, col, al);
				}
				pts.clear();
			};
			for (int si = 0; si <= steps; ++si) {
				double const frac = ((double)si / (double)steps) * std::clamp((double)arc.Fraction, 0.0, 1.0);
				double w[3];
				if (sin_o < 1e-4) {
					double const k0 = 1.0 - frac, k1 = frac;
					w[0] = u0[0] * k0 + u1[0] * k1;
					w[1] = u0[1] * k0 + u1[1] * k1;
					w[2] = u0[2] * k0 + u1[2] * k1;
					double const len = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
					if (len > 1e-6) { w[0] /= len; w[1] /= len; w[2] /= len; }
				} else {
					double const k0 = std::sin((1.0 - frac) * omega) / sin_o;
					double const k1 = std::sin(frac * omega) / sin_o;
					w[0] = u0[0] * k0 + u1[0] * k1;
					w[1] = u0[1] * k0 + u1[1] * k1;
					w[2] = u0[2] * k0 + u1[2] * k1;
				}
				double const vx = M[0] * w[0] + M[1] * w[1] + M[2] * w[2];
				double const vy = M[3] * w[0] + M[4] * w[1] + M[5] * w[2];
				double const vz = M[6] * w[0] + M[7] * w[1] + M[8] * w[2];
				if (vz > 0.02 && (!d.Dome || vy * A[1] + vz * A[2] > -0.01)) {
					pts.push_back((float)(d.CX + d.R * vx));
					pts.push_back((float)(d.CY - d.R * vy));
				} else {
					flush_arc();
				}
			}
			flush_arc();
		}
		auto radius = [](HoloHudType::CampaignMarkerType const & m) {
			return (m.Active ? 30.0f : (m.Hover ? 26.0f : 21.0f)) + (1.0f - std::clamp(m.Appear, 0.0f, 1.0f)) * 58.0f;
		};
		for (auto const & m : hud.CampaignMarkers) {
			auto const p = Project(d, m.Lat, m.Lon);
			if (p.Visible && !m.Past && !m.Origin)
				HudLabels.Markers.push_back({(float)p.X, (float)p.Y, std::max(64.0f, radius(m) + 28)});
		}
		// Reserve the active callout first, then place tags. Callout cards are rasterized once at native
		// resolution into HOLO_CAMPAIGN_STAGE so text stays sharp at 4K and never re-uploads during motion.
		unsigned const card_bg = hud.CampaignNod ? 0x0C0606u : 0x05080Au;
		for (bool active : {true, false}) {
			for (auto const & m : hud.CampaignMarkers) {
				if (m.Active != active || m.Past || m.Origin) continue;
				auto const p = Project(d, m.Lat, m.Lon);
				if (!p.Visible) continue;
				float const mx = (float)p.X, my = (float)p.Y;
				float const appear = std::clamp(m.Appear, 0.0f, 1.0f);
				unsigned const ink = m.Active ? camp_front : (m.Hover ? 0xF3F5EDu : camp_front);
				int const al = A8(appear * hud.HudOpacity);
				if (!m.Tag.empty() && appear > 0.25f) {
					float const min_x = (float)c.X + 16.0f;
					float const max_r = (float)(c.X + c.W) - 24.0f;
					float const min_y = (float)c.Y + 16.0f;
					float const max_b = (float)(c.Y + c.H) - 24.0f;
					bool const expanded = m.Active && appear >= 0.99f && !m.Name.empty();
					float const bw = expanded
						? (std::max(o.Measure(m.Name.c_str(), SHELL_FONT_DISPLAY, 28.0f, 0.06f),
							o.Measure(m.Tag.c_str(), SHELL_FONT_MONO, 19.0f, 0.14f)) + 56.0f)
						: (o.Measure(m.Tag.c_str(), SHELL_FONT_MONO, 19.0f, 0.14f) + 36.0f);
					float const bh = expanded ? 100.0f : 42.0f;
					ShellTip::Box box;
					if (!HudLabels.Place({min_x, min_y, max_r - min_x, max_b - min_y}, mx, my,
						std::max(68.0f, radius(m) + 32), bw, bh, box)) continue;
					HudLabels.Leader(o, box, mx, my, m.Active ? camp_hot : ink, al);
					CampaignCardSpec spec;
					spec.Tag = m.Tag;
					if (expanded) spec.Name = m.Name;
					spec.Ink = expanded ? camp_front : (m.Hover ? 0xF3F5EDu : camp_front);
					spec.Bar = m.Active ? camp_hot : (m.Hover ? 0xF3F5EDu : camp_front);
					spec.Bg = card_bg;
					spec.Accent = cpal.Amber;
					spec.Hair = cpal.Hair;
					spec.BgAlpha = expanded ? 232 : 215;
					spec.Width = bw;
					spec.Height = bh;
					spec.Expanded = expanded;
					spec.Hover = m.Hover;
					camp_cards.push_back(std::move(spec));
					HoloDrawType cdraw;
					cdraw.Kind = HOLO_DRAW_TEXTURE;
					cdraw.Layer = HOLO_CAMPAIGN_STAGE;
					cdraw.Rect = {box.X, box.Y, bw, bh};
					cdraw.Opacity = appear * hud.HudOpacity;
					CampaignCardDraws.push_back(cdraw);
				}
			}
		}
		for (HoloHudType::CampaignMarkerType const & m : hud.CampaignMarkers) {
			PointType const p = Project(d, m.Lat, m.Lon);
			if (!p.Visible) continue;
			float const mx = (float)p.X, my = (float)p.Y;
			if (m.Past && !m.Origin) {
				float const s = 10.0f;
				float const dm_out[8] = {mx, my - (s + 2.5f), mx + (s + 2.5f), my, mx, my + (s + 2.5f), mx - (s + 2.5f), my};
				float const dm[8] = {mx, my - s, mx + s, my, mx, my + s, mx - s, my};
				o.Polygon(dm_out, 4, 0x050607u, A8(0.70 * hud.HudOpacity));
				o.Polygon(dm, 4, camp_side, A8(0.90 * hud.HudOpacity));
			} else if (m.Origin) {
				o.Ellipse_Outline(mx, my, 22.0f, 22.0f, 7.2f, 0x050607u, A8(0.68 * hud.HudOpacity));
				o.Ellipse_Outline(mx, my, 22.0f, 22.0f, 3.6f, 0xF3F5EDu, A8(0.94 * hud.HudOpacity));
				o.Ellipse(mx, my, 8.0f, 8.0f, camp_side, A8(hud.HudOpacity));
			} else {
				float const appear = std::clamp(m.Appear, 0.0f, 1.0f);
				unsigned const ring_ink = m.Active ? 0xF3F5EDu : (m.Hover ? camp_hot : camp_front);
				unsigned const tick_ink = m.Active ? camp_hot : (m.Hover ? 0xF3F5EDu : camp_front);
				int const al = A8(appear * hud.HudOpacity);
				float const r = radius(m);
				float const tick = r + 16.0f;
				float const sw = m.Active ? 4.4f : (m.Hover ? 3.6f : 3.0f);
				o.Ellipse_Outline(mx, my, r, r, sw + 4.4f, 0x050607u, A8(0.72 * appear * hud.HudOpacity));
				o.Ellipse_Outline(mx, my, r, r, sw, ring_ink, al);
				o.Line(mx - tick, my, mx - r + 5.0f, my, 3.0f, tick_ink, al);
				o.Line(mx + r - 5.0f, my, mx + tick, my, 3.0f, tick_ink, al);
				o.Line(mx, my - tick, mx, my - r + 5.0f, 3.0f, tick_ink, al);
				o.Line(mx, my + r - 5.0f, mx, my + tick, 3.0f, tick_ink, al);
				o.Ellipse(mx, my, m.Active ? 9.0f : 7.0f, m.Active ? 9.0f : 7.0f, 0x050607u, A8(0.75 * appear * hud.HudOpacity));
				o.Ellipse(mx, my, m.Active ? 6.5f : 5.0f, m.Active ? 6.5f : 5.0f, tick_ink, al);
			}
		}
	}

	// The hatching marks the front. Reserve the reticle for the territory in focus.
	int const hot_slot = hud.Menu ? hud.Spot : hud.Selected;
	PointType hot_point = {0.0, 0.0, false};
	if (hot_slot >= 0 && hot_slot < HOLO_TERRITORIES && Terr[hot_slot].Placed && hud.CampaignStage.empty() && !hud.CampaignShowAllTargets) {
		HoloTerritoryType const & ter = Terr[hot_slot];
		hot_point = Project(d, ter.Lat, ter.Lon);
		if (hot_point.Visible) {
			float const x = (float)hot_point.X;
			float const y = (float)hot_point.Y;
			if (!hud.Menu) HudLabels.Markers.push_back({x, y, std::max(60.0f, 23.0f * px)});
			float const r = 11.0f * px;
			unsigned const col = 0xF4F6F5;
			o.Ellipse_Outline(x, y, r, r, 4.0f * px, 0x050607, A8(0.68));
			o.Ellipse_Outline(x, y, r, r, 1.6f * px, col);
			int const dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
			for (auto const & dir : dirs) {
				o.Line(x + dir[0] * (r + 2 * px), y + dir[1] * (r + 2 * px), x + dir[0] * (r + 8 * px), y + dir[1] * (r + 8 * px), 1.6f * px, col);
			}
			o.Fill(x - 1.5f * px, y - 1.5f * px, 3 * px, 3 * px, col);
		}
	}
	o.Clear_Clip();

	// Floating MenuStudio #order callout anchored directly to a campaign or tour target pin (renderer.js:407-441, menu.template.html:72-78).
	if (hud.OutOrderHit != nullptr) *hud.OutOrderHit = {};
	HudLastOrderHit = {};
	bool order_scrim = false;
	float scrim_cx = 0.0f, scrim_cy = 0.0f, scrim_rx = 0.0f, scrim_ry = 0.0f;
	if (hud.Menu && hud.Order.Active) {
		PointType const p = Project(d, hud.Order.Lat, hud.Order.Lon);
		if (p.Visible) {
			double const ratio = HoloDome::LATTICE_SLOPE;
			std::string orig = hud.Order.Origin;
			std::string oper = hud.Order.Operation;
			std::string verb = hud.Order.Verb;
			for (char & ch : orig) ch = (char)toupper((unsigned char)ch);
			for (char & ch : oper) ch = (char)toupper((unsigned char)ch);
			for (char & ch : verb) ch = (char)toupper((unsigned char)ch);
			float const op_size = oper.size() > (hud.Order.Tour ? 16u : 20u) ? 40.0f : 48.0f;
			float const ow = std::max(std::max(o.Measure(orig.c_str(), SHELL_FONT_MONO, 30.0f, 0.11f),
				o.Measure(oper.c_str(), SHELL_FONT_DISPLAY, op_size, 0.01f)),
				o.Measure(verb.c_str(), SHELL_FONT_MONO, 32.0f, 0.11f) + 28.0f) + 48.0f;
			float const box_w = std::min(ow, 1120.0f);
			float const heading = orig.empty() ? 0.0f : 44.0f;
			float const box_h = 128.0f + heading;
			double px_l = hud.Order.Tour
				? 2960.0
				: std::min({p.X + 238.0, 2960.0, p.X + std::max(70.0, (p.Y - 438.0) / ratio)});
			px_l = std::min(px_l, 3680.0 - box_w);
			double const py_l = hud.Order.Tour
				? std::max(530.0, p.Y - std::max(168.0, px_l - p.X) * ratio)
				: (p.Y - std::fabs(px_l - p.X) * ratio);
			float const bx = (float)px_l;
			float const line_y = (float)std::clamp(py_l, 420.0, 1780.0);
			float const by = line_y - box_h;
			scrim_cx = bx + box_w * 0.45f;
			scrim_cy = by + box_h * 0.50f;
			scrim_rx = std::max(box_w * 0.68f, 340.0f);
			scrim_ry = box_h * 0.95f;
			order_scrim = true;
			double const sgn_x = (bx >= p.X) ? 1.0 : -1.0;
			double const sgn_y = (line_y >= p.Y) ? 1.0 : -1.0;
			float const sx_e = (float)(p.X + sgn_x * 22.0);
			float const sy_e = (float)(p.Y + sgn_y * 22.0 * ratio);
			float const elbow_x = hud.Order.Tour ? (float)(p.X + sgn_x * std::fabs(line_y - p.Y) / ratio) : bx;
			float const lpts[6] = {sx_e, sy_e, elbow_x, line_y, bx + 440.0f, line_y};
			if (hud.Order.Tour) {
				o.Polyline(lpts, 3, 6.6f, 0x170F09, A8(0.63 * hud.HudOpacity), false, true);
			}
			unsigned const front_ink = HoloTour::Front_Ink(hud.Order.Nod ? HoloTour::NOD : HoloTour::GDI);
			o.Polyline(lpts, 3, 2.9f, hud.Order.Tour ? front_ink : 0xFFC259, A8(0.86 * hud.HudOpacity), false, true);
			unsigned const side_ink = hud.Order.Tour ? front_ink : (hud.Order.Nod ? Holo_Palette(true).Amber : 0xFFAD55);
			unsigned const verb_ink = hud.Order.Tour ? front_ink : (hud.Order.Nod ? Holo_Palette(true).Signal : 0x9DF8C7u);
			// The caption moves as one native-pixel layer. The orbit effects may render at lower resolution.
			int const width = (int)std::ceil(box_w * scale) + 8;
			int const height = (int)std::ceil(box_h * scale) + 8;
			std::string const key = orig + "|" + oper + "|" + verb + "|" + std::to_string(verb_ink)
				+ "|" + std::to_string(scale) + "|" + std::to_string(width);
			if (key != OrderLabelKey || !GpuShell_Has_Layer(HOLO_ORDER_LABEL)) {
				ShellCanvasClass caption;
				caption.Resize(width, height, true);
				caption.Clear_Transparent();
				caption.Set_Transform(scale, 4.0f, 4.0f);
				auto line = [&](char const * value, float y, ShellFontType font, float size, float tracking, unsigned ink) {
					float const room = box_w - 8.0f;
					float const measured = caption.Measure(value, font, size, tracking);
					float const fitted = measured > room ? size * room / measured : size;
					float const top = y + (size - fitted) * 0.5f;
					caption.Text(2.0f, top + 3.0f, value, font, fitted, 0x000000, SHELL_ALIGN_LEFT, tracking, 199);
					caption.Text(0.0f, top, value, font, fitted, ink, SHELL_ALIGN_LEFT, tracking);
				};
				if (!orig.empty()) line(orig.c_str(), 6.0f, SHELL_FONT_MONO, 30.0f, 0.11f, side_ink);
				line(oper.c_str(), 6.0f + heading, SHELL_FONT_DISPLAY, op_size, 0.01f, 0xF3F5ED);
				if (!verb.empty()) line(verb.c_str(), 78.0f + heading, SHELL_FONT_MONO, 32.0f, 0.11f, verb_ink);
				caption.Sync();
				GpuShell_Upload(HOLO_ORDER_LABEL, caption.Get_Pixels(), width, height);
				OrderLabelKey = key;
			}
			HoloDrawType caption;
			caption.Layer = HOLO_ORDER_LABEL;
			caption.Rect = {bx - 4.0f / scale, by - 4.0f / scale, width / scale, height / scale};
			caption.Opacity = hud.HudOpacity;
			GlobeLabelDraws.push_back(caption);
			HudLastOrderHit = {bx - 16.0f, by - 12.0f, box_w + 32.0f, box_h + 24.0f};
			if (hud.OutOrderHit != nullptr) *hud.OutOrderHit = HudLastOrderHit;
		}
	}

	// The menu's spot callout (template.html:577-580), shown when no #order callout replaces it.
	if (hud.Menu && !hud.Order.Active && hot_point.Visible) {
		HoloTerritoryType const & ter = Terr[hot_slot];
		PointType const & p = hot_point;
		std::string a = ter.Tag + " \xC2\xB7 " + ter.Profile;
		std::string b = ter.Name;
		for (char & ch : a) ch = (char)toupper((unsigned char)ch);
		for (char & ch : b) ch = (char)toupper((unsigned char)ch);
		float const w = std::max(o.Measure(a.c_str(), SHELL_FONT_MONO, 18.0f), o.Measure(b.c_str(), SHELL_FONT_DISPLAY, 26.0f)) + 26 * px;
		// Up and right of the reticle; up and left where the box would cross the page's right edge (stage 2 proposal 1.3).
		double const side = Callout_Side(p.X, w);
		double const lx = p.X + side * 70 * px, ly = p.Y - 70 * px;
		double const bx = side > 0.0 ? lx + 22 * px : lx - 22 * px - w;
		o.Line((float)(p.X + side * 10 * px), (float)(p.Y - 10 * px), (float)lx, (float)ly, px, 0xECEEF0, A8(0.75));
		o.Line((float)lx, (float)ly, (float)(lx + side * 22 * px), (float)ly, px, 0xECEEF0, A8(0.75));
		o.Fill((float)bx, (float)(ly - 22 * px), w, 44 * px, 0x050607, A8(0.9));
		o.Fill((float)bx, (float)(ly - 22 * px), 3 * px, 44 * px, HoloTour::Front_Ink(ter.Code == 3 ? HoloTour::GDI : HoloTour::NOD));
		text(bx + 14 * px, ly - 9 * px + 18.0 * 0.35, a.c_str(), SHELL_FONT_MONO, 18.0f, 0x7F8D89, 1.0);
		text(bx + 14 * px, ly + 9 * px + 26.0 * 0.35, b.c_str(), SHELL_FONT_DISPLAY, 26.0f, 0xF4F6F5, 1.0);
	}

	if (!labels.empty()) {
		int const height = row * (int)labels.size();
		if (labels != GlobeLabels || GlobeLabelScale != scale || HudLastGen != Generation || !GpuShell_Has_Layer(HOLO_GLOBE_LABELS)) {
			ShellCanvasClass strip;
			strip.Resize(strip_width, height, true);
			strip.Clear_Transparent();
			for (int i = 0; i < (int)labels.size(); ++i) {
				auto const & spec = labels[i];
				strip.Set_Transform(scale, 4.0f, (float)(row * i + 4));
				if (spec.Orbit) strip.Text(2, 2, spec.Name.c_str(), SHELL_FONT_MONO, 28, 0x000000, SHELL_ALIGN_LEFT, 0, 199);
				strip.Text(0, 0, spec.Name.c_str(), SHELL_FONT_MONO, spec.Orbit ? 28 : 26, spec.Ink);
			}
			strip.Sync();
			GpuShell_Upload(HOLO_GLOBE_LABELS, strip.Get_Pixels(), strip_width, height);
		}
		for (int i = 0; i < (int)labels.size(); ++i) {
			auto & draw = GlobeLabelDraws[i];
			draw.U1 = std::round(draw.Rect.W * scale) / strip_width;
			draw.V0 = (float)(row * i) / height;
			draw.V1 = (float)(row * (i + 1)) / height;
		}
	}
	if (!camp_cards.empty()) {
		int card_strip_w = 0;
		int card_strip_h = 0;
		std::vector<int> card_y;
		std::vector<int> card_pw;
		std::vector<int> card_ph;
		card_y.reserve(camp_cards.size());
		card_pw.reserve(camp_cards.size());
		card_ph.reserve(camp_cards.size());
		for (CampaignCardSpec const & spec : camp_cards) {
			int const pw = (int)std::ceil(spec.Width * scale) + 4;
			int const ph = (int)std::ceil(spec.Height * scale) + 4;
			card_y.push_back(card_strip_h);
			card_pw.push_back(pw);
			card_ph.push_back(ph);
			card_strip_w = std::max(card_strip_w, pw);
			card_strip_h += ph + 4;
		}
		if (camp_cards != CampaignCards || CampaignCardScale != scale || CampaignCardGen != Generation || !GpuShell_Has_Layer(HOLO_CAMPAIGN_STAGE)) {
			ShellCanvasClass cstrip;
			cstrip.Resize(std::max(1, card_strip_w), std::max(1, card_strip_h), true);
			cstrip.Clear_Transparent();
			for (size_t i = 0; i < camp_cards.size(); ++i) {
				CampaignCardSpec const & spec = camp_cards[i];
				cstrip.Set_Transform(scale, 2.0f, (float)(card_y[i] + 2));
				cstrip.Fill(0.0f, 0.0f, spec.Width, spec.Height, spec.Bg, spec.BgAlpha);
				if (spec.Expanded) {
					cstrip.Fill(0.0f, 0.0f, spec.Width, 2.0f, spec.Accent, 185);
					cstrip.Fill(0.0f, spec.Height - 2.0f, spec.Width, 2.0f, spec.Hair, 210);
					cstrip.Fill(0.0f, 0.0f, 7.0f, spec.Height, spec.Bar);
					cstrip.Text(24.0f, 14.0f, spec.Tag.c_str(), SHELL_FONT_MONO, 19.0f, spec.Ink, SHELL_ALIGN_LEFT, 0.14f);
					cstrip.Text(24.0f, 48.0f, spec.Name.c_str(), SHELL_FONT_DISPLAY, 28.0f, 0xF3F5EDu, SHELL_ALIGN_LEFT, 0.06f);
				} else {
					if (spec.Hover) cstrip.Fill(0.0f, 0.0f, spec.Width, 2.0f, spec.Accent, 160);
					cstrip.Fill(0.0f, spec.Height - 2.0f, spec.Width, 2.0f, spec.Hair, 190);
					cstrip.Fill(0.0f, 0.0f, 5.0f, spec.Height, spec.Bar);
					cstrip.Text(18.0f, 11.0f, spec.Tag.c_str(), SHELL_FONT_MONO, 19.0f, spec.Ink, SHELL_ALIGN_LEFT, 0.14f);
				}
			}
			cstrip.Sync();
			GpuShell_Upload(HOLO_CAMPAIGN_STAGE, cstrip.Get_Pixels(), card_strip_w, card_strip_h);
			CampaignCardScale = scale;
			CampaignCardGen = Generation;
		}
		for (size_t i = 0; i < camp_cards.size(); ++i) {
			HoloDrawType & cdraw = CampaignCardDraws[i];
			cdraw.Rect = {cdraw.Rect.X - 2.0f / scale, cdraw.Rect.Y - 2.0f / scale, card_pw[i] / scale, card_ph[i] / scale};
			cdraw.U0 = 0.0f;
			cdraw.U1 = (float)card_pw[i] / (float)card_strip_w;
			cdraw.V0 = (float)card_y[i] / (float)card_strip_h;
			cdraw.V1 = (float)(card_y[i] + card_ph[i]) / (float)card_strip_h;
		}
	}
	CampaignCards = std::move(camp_cards);
	GlobeLabels = std::move(labels);
	GlobeLabelScale = scale;
	o.Sync();
	GpuShell_Upload(HOLO_HUD, o.Get_Pixels(), o.Get_Width(), o.Get_Height());
	HudLastInteractKey = interact_key;
	HudLastPoseKey = pose_key;
	HudLastArea = area;
	HudLastGen = Generation;
	HudLastScrimActive = order_scrim;
	HudLastScrimTour = hud.Order.Tour;
	HudLastScrimCX = scrim_cx;
	HudLastScrimCY = scrim_cy;
	HudLastScrimRX = scrim_rx;
	HudLastScrimRY = scrim_ry;
	if (order_scrim) {
		if (hud.Order.Tour) {
			Add_Radial(scrim_cx, scrim_cy, scrim_rx, scrim_ry, 0x030603u, A8(0.92 * hud.HudOpacity), A8(0.62 * hud.HudOpacity), 0.52f, 0, 1.0f);
		} else {
			Add_Radial(scrim_cx, scrim_cy, scrim_rx, scrim_ry, 0x030606u, A8(0.88 * hud.HudOpacity), A8(0.54 * hud.HudOpacity), 0.50f, 0, 1.0f);
		}
	}
	HoloDrawType draw;
	draw.Kind = HOLO_DRAW_TEXTURE;
	draw.Layer = HOLO_HUD;
	draw.Rect = area;
	draw.Opacity = hud.HudOpacity;
	Add_Draw(draw);
	for (auto const & caption : GlobeLabelDraws) Add_Draw(caption);
	for (auto const & card : CampaignCardDraws) Add_Draw(card);
	draw_tip();
}


HoloRectType HoloArchive::Position(HoloRectType const * slots, int card, int count, float offset, float & opacity)
{
	float const t = std::fabs(offset);
	int const from = Step[card] + (offset > 0 ? 1 : -1);
	bool const incoming = std::abs(from) > 1 && count > 2;
	HoloRectType const & end = slots[card];
	HoloRectType start = slots[count == 2 ? (card == MAIN_CARD ? NEXT_CARD : MAIN_CARD)
		: from > 0 ? NEXT_CARD : from < 0 ? PREV_CARD : MAIN_CARD];
	if (incoming) {
		// A new neighbour enters from the edge as the previous centre card recedes.
		start.X += Step[card] * end.W * 0.28f;
		start.Y += Step[card] * end.H * 0.65f;
	}
	float const start_alpha = incoming ? 0.0f : (from == 0 || (count == 2 && card != MAIN_CARD)) ? 1.0f : 0.44f;
	opacity = std::lerp(opacity, start_alpha, t);
	HoloRectType r = {std::lerp(end.X, start.X, t), std::lerp(end.Y, start.Y, t),
		std::lerp(end.W, start.W, t), std::lerp(end.H, start.H, t)};
	if (count == 2) r.X += (card == MAIN_CARD ? 1 : -1) * t * (1 - t) * end.W * 0.62f;
	return r;
}


HoloRectType HoloArchive::Crop(HoloRectType const & rect, int width, int height, double seconds)
{
	float const zoom = 1.0f + 0.04f * (1.0f - (float)std::cos(seconds * 0.55));
	float const fill = std::max(rect.W / width, rect.H / height) * zoom;
	float const u = std::min(1.0f, rect.W / (width * fill));
	float const v = std::min(1.0f, rect.H / (height * fill));
	// Keep the upper third of the briefing in the wide monitor as it pans.
	return {(1.0f - u) * (0.5f + 0.43f * (float)std::sin(seconds * 0.42)),
		(1.0f - v) * (0.25f + 0.15f * (float)std::sin(seconds * 0.54)), u, v};
}


std::string HoloArchive::Hex_Sample(std::vector<uint32_t> const & pixels)
{
	if (pixels.empty()) return(std::string());
	static constexpr char hex[] = "0123456789ABCDEF";
	std::string out;
	out.reserve(149);
	// Fifty equal strides in a 400-line VQA would always sample its black left border.
	for (size_t i = 0; i < 50; ++i) {
		unsigned const byte = (pixels[(i + 1) * pixels.size() / 51] >> (8 * (i % 3))) & 0xFFu;
		if (i) out.push_back(i % 10 == 0 ? '\n' : ' ');
		out.push_back(hex[byte >> 4]);
		out.push_back(hex[byte & 15]);
	}
	return(out);
}


void HoloShellClass::Draw_Archive_View(std::vector<HoloArchiveItemType> const & items, int active_index, int hover, ShellThemeMode theme,
	float opacity, HoloAnim::ArchiveTurn const & turn, HoloArchive::Focus * focus)
{
	using namespace HoloArchive;
	int const count = (int)items.size();
	if (opacity <= 0.005f || active_index < 0 || active_index >= count) return;
	auto const & active = items[active_index];
	auto const & main = Cards[MAIN_CARD];
	int const shown = std::min(count, VISIBLE);
	unsigned const accent = Holo_Palette_For(theme).Amber;
	double const t = AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL ? Clock : 0.0;
	float const scale = Frame_Scale();
	Add_Radial(2720, 1034, 1574, 1574, 0x010305u, 217, 153, 0.52f, 0, opacity);

	// Cached stills travel with their frames. The loop and map belong only to the settled selection.
	float const offset = turn.Offset();
	std::string key = std::to_string((int)theme) + "|" + std::to_string(active_index) + "/" + std::to_string(count);
	key.reserve(840);
	if (focus) {
		key += "|picker";
		for (auto const & line : focus->Highlights) key += "|" + line;
	}
	for (int card = 0; card < shown; ++card) {
		int const index = Index(active_index, count, card);
		auto const & item = items[index];
		bool const primary = card == MAIN_CARD;
		float brightness = primary ? 1.0f : (hover == card ? 0.85f : 0.44f);
		HoloRectType const r = Position(Cards, card, count, offset, brightness);
		float const a = opacity * brightness;
		key += "|" + item.File + "|" + item.Title + "|" + item.Date + "|" + item.Kind + "|" + item.Hex;
		auto image = [&](int layer, HoloRectType const & rect, HoloRectType const & crop) {
			HoloDrawType draw;
			draw.Kind = HOLO_DRAW_ARCHIVE_CARD;
			draw.Layer = layer;
			draw.Rect = rect;
			draw.U0 = crop.X;
			draw.V0 = crop.Y;
			draw.U1 = crop.X + crop.W;
			draw.V1 = crop.Y + crop.H;
			draw.Opacity = a;
			draw.Argb = Options.MenuScanlines ? 1u : 0u;
			Add_Draw(draw);
		};
		if (item.Width > 0 && item.Height > 0 && GpuShell_Has_Layer(item.Layer)) {
			Add_Radial(r.X + r.W * 0.5f, r.Y + r.H * 0.5f + 16, r.W * 0.62f, r.H * 0.72f, 0x000000u, 135, 55, 0.55f, 0, a);
			int layer = item.Layer, w = item.Width, h = item.Height;
			double clock = t;
			if (focus) {
				auto const current = focus->Current(index);
				if (current.Pixels) {
					layer = focus->ShowingMap ? HOLO_ARCHIVE_MAP : HOLO_ARCHIVE_LOOP;
					clock = focus->ShowingMap ? t * 0.5 : 0.0;
					w = current.Width;
					h = current.Height;
					bool const uploaded = focus->ShowingMap ? focus->UploadedMap : focus->UploadedFrame == focus->Frame;
					if (!uploaded || !GpuShell_Has_Layer(layer)) {
						GpuShell_Upload(layer, current.Pixels, w, h);
						if (focus->ShowingMap) focus->UploadedMap = true;
						else focus->UploadedFrame = focus->Frame;
					}
				}
			}
			image(layer, r, Crop(r, w, h, clock));
		}
		if (item.Art.Side >= 0) {
			float const size = std::min(116.0f, r.H * 0.29f);
			float const pad = size * 0.18f;
			Add_Spinning_Emblem(15, item.Art.Side == 1, r.X + r.W - size - pad, r.Y + pad, size, false, a);
		}
		unsigned const border = hover == card ? 0xFF000000u | accent : 0xFFEDECE0u;
		float const b = 3.4f;
		Add_Fill(r.X, r.Y, r.W, b, border, a);
		Add_Fill(r.X, r.Y + r.H - b, r.W, b, border, a);
		Add_Fill(r.X, r.Y + b, b, r.H - 2 * b, border, a);
		Add_Fill(r.X + r.W - b, r.Y + b, b, r.H - 2 * b, border, a);
	}

	// A quick scroll may pass many files before their captions need to be rasterised.
	if (turn.Reveal() <= 0.0f) return;

	// Cache the lettering and traces at output resolution. Only an oversize title needs to
	// scroll, so the first rows of the texture hold that line for a small partial upload.
	float const ox = 1632, oy = 304;
	int const width = (int)std::ceil(1960 * scale);
	int const title_w = (int)std::ceil(1040 * scale);
	int const title_h = (int)std::ceil((focus ? 154 : 96) * scale);
	int const height = title_h + (int)std::ceil(1520 * scale);
	auto title = [&](ShellCanvasClass & canvas, double seconds) {
		canvas.Set_Transform(scale, 0, 0);
		if (focus) {
			ArchiveTitleOverflow = 0;
			for (int i = 0; i < std::min(2, (int)focus->Highlights.size()); ++i) {
				char const * text = focus->Highlights[i].c_str();
				float const y = 8.0f + i * 68.0f;
				auto const font = i ? SHELL_FONT_MONO : SHELL_FONT_BODY_BOLD;
				float const size = i ? 34.0f : 46.0f;
				Holo_Line(canvas, 10, y + 2, 1020, text, font, size, 28, 0x010303, 0, 0, SHELL_ALIGN_LEFT, 217);
				Holo_Line(canvas, 8, y, 1020, text, font, size, 28, i ? 0xEFEEE5 : accent, 0, 0, SHELL_ALIGN_LEFT, 255);
			}
			return;
		}
		std::string const name = Shell_Upper(active.Title.c_str());
		auto line = [&](float offset, unsigned ink, int alpha) {
			HoloLineFitType fit;
			Holo_Line(canvas, 8 + offset, 8 + offset, 1020, name.c_str(), SHELL_FONT_DISPLAY, 56, 34, ink,
				0.04f, seconds, SHELL_ALIGN_LEFT, alpha, &fit);
			ArchiveTitleOverflow = fit.Overflow;
		};
		line(3, 0x010303, 217);
		line(-2, 0x010303, 217);
		line(0, accent, 255);
	};
	if (ArchiveOverlayKey != key || ArchiveOverlayScale != scale || ArchiveOverlayGen != Generation || !GpuShell_Has_Layer(HOLO_ARCHIVE_LABELS)) {
		ShellCanvasClass c;
		if (!c.Resize(width, height, true)) return;
		title(c, 0);
		ArchiveTitleStart = Clock;
		ArchiveTitleStep = 0;
		c.Set_Transform(scale, -ox * scale, title_h - oy * scale);
		auto label = [&](float x, float y, std::string const & value, float size, unsigned ink, float tracking, int alpha = 255, ShellAlignType align = SHELL_ALIGN_LEFT) {
			c.Text(x + 3, y + 3, value.c_str(), SHELL_FONT_MONO, size, 0x010303, align, tracking, alpha * 85 / 100);
			c.Text(x, y, value.c_str(), SHELL_FONT_MONO, size, ink, align, tracking, alpha);
		};
		auto hex = [&](HoloArchiveItemType const & item, float x, float y, int rows, int alpha) {
			// Ten bytes per row, including the extra separator between rows.
			for (int row = 0; row < rows && (size_t)row * 30 < item.Hex.size(); ++row) {
				label(x, y + 36.0f * row, item.Hex.substr(row * 30, 29), 28, row ? 0xC4BBB4 : 0xF6F4E9, 0, alpha);
			}
		};
		for (int card = 0; card < shown; ++card) {
			auto const & item = items[Index(active_index, count, card)];
			auto const & r = Cards[card];
			if (item.Width <= 0) {
				float const size = card == MAIN_CARD ? 44.0f : 28.0f;
				label(r.X + r.W * 0.5f, r.Y + (r.H - size) * 0.5f, "NO PREVIEW", size, 0xD0D3CF, 0.08f,
					card == MAIN_CARD ? 255 : 149, SHELL_ALIGN_CENTER);
			}
			if (card == PREV_CARD) {
				float const x = r.X + r.W, y = r.Y + r.H - 40;
				float const pts[] = {x, y, x + 88, y, x + 158, y - 70};
				c.Polyline(pts, 3, 3.2f, accent, 56);
				hex(item, x + 182, y - 144, 4, 72);
			} else if (card == NEXT_CARD) {
				float const x = r.X, y = r.Y + 48;
				float const pts[] = {x, y, x - 102, y, x - 178, y + 76, x - 340, y + 76};
				c.Polyline(pts, 4, 3.2f, accent, 56);
				hex(item, x - 720, y + 130, 3, 72);
			}
		}
		float const x = main.X, y = main.Y;
		float const right = x + main.W, bottom = y + main.H;
		float const left_trace[] = {x, y + 84, x - 72, y + 84, x - 144, y + 12, x - 320, y + 12};
		float const right_trace[] = {right, bottom - 104, right + 92, bottom - 104, right + 194, bottom - 2};
		c.Polyline(left_trace, 4, 3.4f, accent);
		c.Polyline(right_trace, 3, 3.4f, accent);
		hex(active, x + 1076, bottom + 78, 5, 255);
		std::string meta = focus ? std::string() : active.Kind;
		if (count > 1) meta += (meta.empty() ? "" : "   /   ") + std::to_string(active_index + 1) + " / " + std::to_string(count);
		label(x, y - 56, meta, 36, 0xEFEEE5, 0.08f);
		if (!focus) label(x, bottom + 166, active.Date, 38, 0xD0D3CF, 0.06f);
		c.Sync();
		GpuShell_Upload(HOLO_ARCHIVE_LABELS, c.Get_Pixels(), width, height);
		ArchiveOverlayKey = std::move(key);
		ArchiveOverlayScale = scale;
		ArchiveOverlayGen = Generation;
	} else if (ArchiveTitleOverflow > 0) {
		double const elapsed = std::max(0.0, Clock - ArchiveTitleStart);
		int const step = HoloText::Marquee_Step(elapsed, ArchiveTitleOverflow, scale);
		if (ArchiveTitleStep != step) {
			ShellCanvasClass c;
			if (c.Resize(title_w, title_h, true)) {
				title(c, elapsed);
				c.Sync();
				GpuShell_Upload_Rect(HOLO_ARCHIVE_LABELS, c.Get_Pixels(), title_w, 0, 0, title_w, title_h);
				ArchiveTitleStep = step;
			}
		}
	}
	HoloDrawType draw;
	draw.Layer = HOLO_ARCHIVE_LABELS;
	float const reveal = AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL ? turn.Reveal() : 1.0f;
	draw.Opacity = opacity * reveal;
	draw.Rect = {ox, oy, width / scale, (height - title_h) / scale};
	draw.V0 = (float)title_h / height;
	Add_Draw(draw);
	if (focus && focus->Highlights.empty()) return;
	draw.Rect = {main.X - 8, main.Y + main.H + 76 + (1 - reveal) * 42, title_w / scale, title_h / scale};
	draw.U1 = (float)title_w / width;
	draw.V1 = draw.V0;
	draw.V0 = 0;
	Add_Draw(draw);
}


void HoloShellClass::Draw_Skirmish_Scrim(float opacity)
{
	if (opacity <= 0.005f) return;
	Add_Radial(2640.0f, 1040.0f, 1600.0f, 1600.0f, 0x000000u, 238, 120, 0.55f, 0, opacity);
}


void HoloShellClass::Draw_Skirmish_Preview(HoloSkirmishPreviewType const & preview, ShellThemeMode theme, float opacity)
{
	if (opacity <= 0.005f) return;
	bool const animate = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
	double const t = animate ? Clock : 6.0;
	static std::string _SkirKey;
	static double _SkirTime = -10.0;
	std::string skir_key = preview.MapName + "|" + std::to_string((int)theme) + "|" + std::to_string(preview.ThumbW) + "x" + std::to_string(preview.ThumbH) + "|" + preview.OpponentText + "|" + std::to_string(preview.Starts.size()) + "|" + (preview.LocalObserver ? "O" : "P");
	for (bool a : preview.ActiveStarts) skir_key.push_back(a ? '1' : '0');
	bool const need_upload = (!GpuShell_Has_Layer(HOLO_ARCHIVE_LAYER) || skir_key != _SkirKey || (animate && (Clock < _SkirTime || (Clock - _SkirTime) >= (1.0 / 30.0))));
	if (!need_upload) {
		HoloDrawType draw;
		draw.Kind = HOLO_DRAW_TEXTURE;
		draw.Layer = HOLO_ARCHIVE_LAYER;
		draw.Rect = {0.0f, 0.0f, 3840.0f, 2160.0f};
		draw.Opacity = opacity;
		Add_Draw(draw);
		return;
	}
	_SkirKey = skir_key;
	_SkirTime = Clock;
	float const scale = Frame_Scale() * 0.5f;
	int const cw = std::max(1, (int)std::ceil(3840.0f * scale));
	int const ch = std::max(1, (int)std::ceil(2160.0f * scale));
	ArchiveCanvas.Resize(cw, ch, true);
	ArchiveCanvas.Clear_Clip();
	ArchiveCanvas.Clear_Transparent();
	ArchiveCanvas.Set_Transform(scale, 0.0f, 0.0f);
	ShellCanvasClass & c = ArchiveCanvas;

	bool const nod = (theme == SHELL_THEME_NOD);
	bool const neutral = (theme == SHELL_THEME_UNASSIGNED);
	unsigned const ink = nod ? Holo_Palette(true).Signal : (neutral ? 0x70F395 : 0xFFBE5E);
	float const vx = 1780.0f, vy = 520.0f, vw = 1780.0f, vh = 1040.0f;
	if (!preview.Thumb.empty() && preview.ThumbW > 0 && preview.ThumbH > 0) {
		float const fit = std::min(vw / (float)preview.ThumbW, vh / (float)preview.ThumbH);
		float const dw = preview.ThumbW * fit;
		float const dh = preview.ThumbH * fit;
		float const dx = vx + (vw - dw) * 0.5f;
		float const dy = vy + (vh - dh) * 0.5f;
		c.Fill(dx - 32.0f, dy - 32.0f, dw + 64.0f, dh + 64.0f, 0x020608, 0xB8);
		c.Draw_Pixels(preview.Thumb.data(), preview.ThumbW, preview.ThumbH, dx, dy, dw, dh, 255, false);
		c.Fill(dx, dy, dw, dh, 0x010608, 0x50);
		if (Options.MenuScanlines) {
			for (float j = dy; j < dy + dh; j += 8.0f) c.Fill(dx, j, dw, 3.0f, 0x000000, 0x30);
		}
		// Subtle 30-degree isometric air-sortie trails between active start points (skirmish.js).
		std::vector<std::pair<float, float>> pts;
		for (size_t i = 0; i < preview.Starts.size(); i++) {
			pts.push_back({dx + preview.Starts[i].first * dw, dy + preview.Starts[i].second * dh});
		}
		if (animate && pts.size() >= 2) {
			float const cx_m = dx + dw * 0.5f, cy_m = dy + dh * 0.5f;
			float const ratio = (float)HoloDome::LATTICE_SLOPE;
			double const st_t = std::fmod(t, 18.0);
			auto plane = [&](size_t i, double sec, float & ox, float & oy) {
				float const ddx = pts[i].first - cx_m;
				float const ddz = (pts[i].second - cy_m) / ratio;
				double const bearing = std::atan2(ddz, ddx);
				double const ang = bearing + (sec - 3.3) * 0.51;
				float const rad = 260.0f + 50.0f * (float)std::cos((double)i * 2.2 + sec * 1.37);
				double const f = std::clamp(sec / 4.6, 0.0, 1.0) * (1.0 - std::clamp((sec - 13.2) / 4.4, 0.0, 1.0));
				ox = cx_m + ddx * (float)(1.0 - f) + (float)(std::cos(ang) * rad * f);
				oy = cy_m + (ddz * (float)(1.0 - f) + (float)(std::sin(ang) * rad * f)) * ratio - 40.0f * (float)f;
			};
			for (size_t i = 0; i < pts.size(); i++) {
				unsigned const pcol = i < preview.StartColors.size() ? preview.StartColors[i] : ink;
				float trace_xy[30];
				for (int j = 0; j < 15; j++) plane(i, st_t - 1.28 + j * (1.28 / 14.0), trace_xy[j * 2], trace_xy[j * 2 + 1]);
				c.Polyline(trace_xy, 15, 3.2f, pcol, 0x90);
				float px, py;
				plane(i, st_t, px, py);
				c.Ellipse(px, py, 9.0f, 9.0f, pcol, 0xF0);
				c.Ellipse(px, py, 4.0f, 4.0f, 0xFFFDE5, 0xFF);
			}
		}
		// Circular start-position markers.
		for (size_t i = 0; i < pts.size(); i++) {
			bool const act = i < preview.ActiveStarts.size() && preview.ActiveStarts[i];
			unsigned const pcol = act && i < preview.StartColors.size() ? preview.StartColors[i] : 0xD8E0DB;
			c.Ellipse(pts[i].first, pts[i].second, 30.0f, 30.0f, 0x010605, 0xDC);
			c.Ellipse_Outline(pts[i].first, pts[i].second, 29.0f, 29.0f, 4.5f, pcol, act ? 0xFF : 0x80);
			char num[8];
			std::snprintf(num, sizeof(num), act ? "%d" : "-", (int)i + 1);
			c.Text(pts[i].first, pts[i].second - 17.0f, num, SHELL_FONT_MONO, 32.0f, pcol, SHELL_ALIGN_CENTER);
		}
		// Corner viewfinder L-brackets (#E5E9CE, skirmish.js:55-58).
		for (int ix : {-1, 1}) {
			for (int iy : {-1, 1}) {
				float const ax = ix > 0 ? dx + dw + 14.0f : dx - 14.0f;
				float const ay = iy > 0 ? dy + dh + 14.0f : dy - 14.0f;
				float const br[6] = {ax - ix * 78.0f, ay, ax, ay, ax, ay - iy * 50.0f};
				c.Polyline(br, 3, 5.2f, 0xE5E9CE);
			}
		}
		std::string up = preview.MapName;
		for (char & ch_u : up) ch_u = (char)toupper((unsigned char)ch_u);
		c.Text(dx, dy - 78.0f, up.c_str(), SHELL_FONT_DISPLAY, 44.0f, 0xEFF2E5, SHELL_ALIGN_LEFT, 0.04f);
		c.Text(dx, dy + dh + 36.0f, preview.LocalObserver ? "OBSERVER" : "COMMANDER", SHELL_FONT_MONO, 36.0f, ink, SHELL_ALIGN_LEFT, 0.12f);
		c.Text(dx + dw, dy + dh + 36.0f, preview.OpponentText.c_str(), SHELL_FONT_MONO, 36.0f, 0xDEDFD4, SHELL_ALIGN_RIGHT, 0.10f);
	}

	c.Sync();
	GpuShell_Upload(HOLO_ARCHIVE_LAYER, c.Get_Pixels(), c.Get_Width(), c.Get_Height());
	HoloDrawType draw;
	draw.Kind = HOLO_DRAW_TEXTURE;
	draw.Layer = HOLO_ARCHIVE_LAYER;
	draw.Rect = {0.0f, 0.0f, 3840.0f, 2160.0f};
	draw.Opacity = opacity;
	Add_Draw(draw);
}


bool HoloShellClass::Add_Title_Wordmark(float x, float y, float w, bool animated)
{
	static bool _cast_tried = false;
	static bool _flame_tried = false;
	static int _cast_src_w = 0;
	static int _cast_src_h = 0;
	static std::vector<uint32_t> _cast_base;
	static std::vector<uint8_t> _cast_mask;
	static std::vector<uint32_t> _flame_px;
	static int _flame_w = 0;
	static int _flame_h = 0;
	int const rw = WORDMARK_RW, rh = WORDMARK_RH;
	if (!_cast_tried) {
		bool took = false;
		{
			std::lock_guard<std::mutex> lock(_Predecode.Mu);
			if (_Predecode.CastReady) {
				_cast_src_w = _Predecode.CastSrcW;
				_cast_src_h = _Predecode.CastSrcH;
				_cast_base = std::move(_Predecode.CastBase);
				_cast_mask = std::move(_Predecode.CastMask);
				took = true;
			}
		}
		if (!took) {
			Decode_Cast_Wordmark_Base(_cast_src_w, _cast_src_h, _cast_base, _cast_mask);
			std::lock_guard<std::mutex> lock(_Predecode.Mu);
			_Predecode.CastReady = true;
			_Predecode.CastBase.clear();
			_Predecode.CastBase.shrink_to_fit();
			_Predecode.CastMask.clear();
			_Predecode.CastMask.shrink_to_fit();
		}
		_cast_tried = true;
	}
	if (!_flame_tried) {
		bool took = false;
		bool running = false;
		{
			std::lock_guard<std::mutex> lock(_Predecode.Mu);
			if (_Predecode.FlameReady) {
				_flame_w = _Predecode.FlameW;
				_flame_h = _Predecode.FlameH;
				_flame_px = std::move(_Predecode.FlamePx);
				took = true;
			} else {
				running = (_Predecode.ActiveWorkers > 0);
			}
		}
		if (took) {
			_flame_tried = true;
		} else if (!running) {
			Decode_Title_Flame(_flame_w, _flame_h, _flame_px);
			std::lock_guard<std::mutex> lock(_Predecode.Mu);
			_Predecode.FlameReady = true;
			_Predecode.FlamePx.clear();
			_Predecode.FlamePx.shrink_to_fit();
			_flame_tried = true;
		}
	}
	if (_cast_base.empty() || _cast_src_w <= 0) return(false);
	float const h = w * (float)_cast_src_h / (float)_cast_src_w;
	bool const reduce = (AccessOptions.ReduceFlashes != ACCESS_FLASHES_FULL);
	bool const do_anim = animated && !reduce && !_flame_px.empty();
	int frame_idx = -1;
	if (do_anim) {
		int const tick = (int)std::floor(std::max(0.0, Clock) * 24.0 + 1e-6);
		frame_idx = 32 + (tick % 96);
	}
	bool const full_upload = (WordmarkGen != Generation || !GpuShell_Has_Layer(HOLO_WORDMARK) || WordmarkCanvas.Get_Width() != rw || WordmarkCanvas.Get_Height() != rh);
	if (full_upload || frame_idx != WordmarkFrame) {
		WordmarkFrame = frame_idx;
		WordmarkGen = Generation;
		int const fx0 = 24, fy0 = 120, fw_dst = 640, fh_dst = 160;
		if (full_upload) {
			WordmarkCanvas.Resize(rw, rh, true);
			WordmarkCanvas.Clear_Clip();
			WordmarkCanvas.Sync();
			std::memcpy(WordmarkCanvas.Get_Pixels(), _cast_base.data(), (size_t)rw * rh * sizeof(uint32_t));
		} else {
			uint32_t * px = WordmarkCanvas.Get_Pixels();
			for (int yy = fy0; yy < fy0 + fh_dst; ++yy) {
				std::memcpy(px + (size_t)yy * rw + fx0, _cast_base.data() + (size_t)yy * rw + fx0, (size_t)fw_dst * sizeof(uint32_t));
			}
		}
		if (frame_idx >= 0 && !_flame_px.empty() && _flame_w >= 8 && _flame_h >= 16) {
			int const src_fw = _flame_w / 8;
			int const src_fh = _flame_h / 16;
			int const sx_base = (frame_idx % 8) * src_fw;
			int const sy_base = (frame_idx / 8) * src_fh;
			float const step_x = (float)src_fw / (float)fw_dst;
			float const step_y = (float)src_fh / (float)fh_dst;
			uint32_t * px = WordmarkCanvas.Get_Pixels();
			auto sample_flame = [&](int ix, int iy) -> uint32_t {
				ix = sx_base + std::clamp(ix, 0, src_fw - 1);
				iy = sy_base + std::clamp(iy, 0, src_fh - 1);
				return(_flame_px[(size_t)iy * (size_t)_flame_w + (size_t)ix]);
			};
			for (int dy = 0; dy < fh_dst; ++dy) {
				int const yy = fy0 + dy;
				size_t const row_off = (size_t)yy * (size_t)rw;
				float const fy = ((float)dy + 0.5f) * step_y - 0.5f;
				int const iy0 = (int)std::floor(fy);
				int const wy = std::clamp((int)std::lround((fy - (float)iy0) * 256.0f), 0, 256);
				int const iwy = 256 - wy;
				for (int dx = 0; dx < fw_dst; ++dx) {
					int const xx = fx0 + dx;
					unsigned const ma = _cast_mask[row_off + (size_t)xx];
					if (ma == 0) continue;
					float const fx = ((float)dx + 0.5f) * step_x - 0.5f;
					int const ix0 = (int)std::floor(fx);
					int const wx = std::clamp((int)std::lround((fx - (float)ix0) * 256.0f), 0, 256);
					int const iwx = 256 - wx;
					uint32_t const p00 = sample_flame(ix0, iy0);
					uint32_t const p10 = sample_flame(ix0 + 1, iy0);
					uint32_t const p01 = sample_flame(ix0, iy0 + 1);
					uint32_t const p11 = sample_flame(ix0 + 1, iy0 + 1);
					uint32_t const w00 = (uint32_t)(iwx * iwy);
					uint32_t const w10 = (uint32_t)(wx * iwy);
					uint32_t const w01 = (uint32_t)(iwx * wy);
					uint32_t const w11 = (uint32_t)(wx * wy);
					uint32_t const fa = (((p00 >> 24) & 255u) * w00 + ((p10 >> 24) & 255u) * w10 + ((p01 >> 24) & 255u) * w01 + ((p11 >> 24) & 255u) * w11 + 32768u) >> 16;
					if (fa == 0) continue;
					uint32_t const fr = (((p00 >> 16) & 255u) * w00 + ((p10 >> 16) & 255u) * w10 + ((p01 >> 16) & 255u) * w01 + ((p11 >> 16) & 255u) * w11 + 32768u) >> 16;
					uint32_t const fg = (((p00 >> 8) & 255u) * w00 + ((p10 >> 8) & 255u) * w10 + ((p01 >> 8) & 255u) * w01 + ((p11 >> 8) & 255u) * w11 + 32768u) >> 16;
					uint32_t const fb = ((p00 & 255u) * w00 + (p10 & 255u) * w10 + (p01 & 255u) * w01 + (p11 & 255u) * w11 + 32768u) >> 16;
					uint32_t const fp = (fa << 24) | (fr << 16) | (fg << 8) | fb;
					px[row_off + (size_t)xx] = ShellBlend::Over_Premultiplied(px[row_off + (size_t)xx], fp, ma);
				}
			}
		}
		if (full_upload) {
			GpuShell_Upload(HOLO_WORDMARK, WordmarkCanvas.Get_Pixels(), rw, rh);
		} else {
			GpuShell_Upload_Rect(HOLO_WORDMARK, WordmarkCanvas.Get_Pixels(), rw, fx0, fy0, fw_dst, fh_dst);
		}
	}
	HoloDrawType draw;
	draw.Kind = HOLO_DRAW_TEXTURE;
	draw.Layer = HOLO_WORDMARK;
	draw.Rect = {x, y, w, h};
	draw.Opacity = 1.0f;
	Add_Draw(draw);
	return(true);
}


namespace {

SpinSheetType & Get_Spin_Sheet_Kind(int kind)
{
	static SpinSheetType sheets[SPIN_COUNT];
	int const idx = std::clamp(kind, 0, SPIN_COUNT - 1);
	SpinSheetType & sheet = sheets[idx];
	if (sheet.Ready || sheet.Tried) return(sheet);
	bool took = false;
	bool running = false;
	{
		std::lock_guard<std::mutex> lock(_Predecode.Mu);
		if (_Predecode.SpinReady[idx]) {
			sheet = std::move(_Predecode.SpinSheets[idx]);
			took = true;
		} else {
			running = (_Predecode.ActiveWorkers > 0);
		}
	}
	if (took) {
		sheet.Tried = true;
		return(sheet);
	}
	if (running) {
		return(sheet);
	}
	sheet.Tried = true;
	Decode_Spin_Sheet_Kind(idx, sheet);
	{
		std::lock_guard<std::mutex> lock(_Predecode.Mu);
		_Predecode.SpinReady[idx] = true;
		_Predecode.SpinSheets[idx].Frames.clear();
		_Predecode.SpinSheets[idx].Frames.shrink_to_fit();
	}
	return(sheet);
}

SpinSheetType & Get_Spin_Sheet(bool nod)
{
	return(Get_Spin_Sheet_Kind(nod ? 1 : 0));
}

int Spin_Frame_Index_Kind(int kind, double clock_sec, bool animate)
{
	if (!animate || AccessOptions.ReduceFlashes != ACCESS_FLASHES_FULL) return(0);
	long long const step = std::llround(clock_sec * 30.0);
	long long const signed_step = SPIN_KINDS[kind].Reverse ? -step : step;
	return((int)(((signed_step % SPIN_FRAMES) + SPIN_FRAMES) % SPIN_FRAMES));
}

int Spin_Frame_Index(bool nod, double clock_sec, bool animate)
{
	return(Spin_Frame_Index_Kind(nod ? 1 : 0, clock_sec, animate));
}

} // namespace


bool Shell_Has_Spin_Emblem(bool nod)
{
	return(Get_Spin_Sheet(nod).Ready);
}


bool Shell_Has_Spin(int kind)
{
	return(Get_Spin_Sheet_Kind(kind).Ready);
}


bool Shell_Spin_Pending(int kind)
{
	SpinSheetType const & sheet = Get_Spin_Sheet_Kind(kind);
	return(!sheet.Ready && !sheet.Tried);
}


bool Shell_Get_Spin_Frame(bool nod, int frame, uint32_t const *& out_px, int & out_cell)
{
	SpinSheetType const & sheet = Get_Spin_Sheet(nod);
	if (!sheet.Ready) {
		out_px = nullptr;
		out_cell = 0;
		return(false);
	}
	int const f = ((frame % SPIN_FRAMES) + SPIN_FRAMES) % SPIN_FRAMES;
	out_px = sheet.Frames.data() + (size_t)f * (size_t)sheet.Cell * (size_t)sheet.Cell;
	out_cell = sheet.Cell;
	return(true);
}


static std::vector<uint32_t> Scale_Spin_Frame(uint32_t const * src, int cell, int width, int height)
{
	std::vector<uint32_t> scaled((size_t)width * height, 0u);
	Gdiplus::Bitmap src_bmp(cell, cell, cell * 4, PixelFormat32bppPARGB, (BYTE *)src);
	Gdiplus::Bitmap dst_bmp(width, height, width * 4, PixelFormat32bppPARGB, (BYTE *)scaled.data());
	Gdiplus::Graphics g(&dst_bmp);
	g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
	g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
	Gdiplus::ImageAttributes clamp;
	clamp.SetWrapMode(Gdiplus::WrapModeTileFlipXY);
	g.DrawImage(&src_bmp, Gdiplus::Rect(0, 0, width, height), 0, 0, cell, cell, Gdiplus::UnitPixel, &clamp);
	g.Flush(Gdiplus::FlushIntentionSync);
	return(scaled);
}


// The scaled frames of an emblem that turns. One at the size of the radar takes 4 ms, so those that come next are scaled on a side thread.
struct SpinAheadStruct
{
	int Kind = -1;
	int Width = 0;
	int Height = 0;
	int Frame = -1;
	std::vector<uint32_t> Pixels;
	std::future<std::vector<uint32_t>> Made;

	bool Is(int kind, int width, int height, int frame) const { return(Kind == kind && Width == width && Height == height && Frame == frame); }
};


static std::vector<uint32_t> Take_Spin_Frame(SpinSheetType const & sheet, int kind, int width, int height, int frame, std::array<int, 2> const & next)
{
	static std::array<SpinAheadStruct, 4> ahead;
	auto const find = [&](int wanted) {
		return(std::find_if(ahead.begin(), ahead.end(), [&](SpinAheadStruct const & item) { return(item.Is(kind, width, height, wanted)); }));
	};
	auto const source = [&](int wanted) { return(sheet.Frames.data() + (size_t)wanted * (size_t)sheet.Cell * (size_t)sheet.Cell); };
	auto const claim = [&](int wanted) -> SpinAheadStruct & {
		auto const is_old = [&](SpinAheadStruct const & item) {
			return(!item.Is(kind, width, height, frame) && !item.Is(kind, width, height, next[0]) && !item.Is(kind, width, height, next[1]));
		};
		SpinAheadStruct & item = *std::find_if(ahead.begin(), ahead.end(), is_old);		// Three of the four are spoken for at most.
		if (item.Made.valid()) item.Made.wait();
		item = SpinAheadStruct{ kind, width, height, wanted, {}, {} };
		return(item);
	};
	auto it = find(frame);
	if (it == ahead.end()) {
		SpinAheadStruct & item = claim(frame);
		item.Pixels = Scale_Spin_Frame(source(frame), sheet.Cell, width, height);
		it = ahead.begin() + (&item - ahead.data());
	} else if (it->Made.valid()) {
		it->Pixels = it->Made.get();
	}
	for (int const wanted : next) {
		if (wanted >= 0 && find(wanted) == ahead.end()) {
			claim(wanted).Made = std::async(std::launch::async, Scale_Spin_Frame, source(wanted), sheet.Cell, width, height);
		}
	}
	return(it->Pixels);
}


static bool Draw_Spin_Frame(ShellCanvasClass & canvas, int kind, float x, float y, float size, int frame, int alpha, std::array<int, 2> const & next)
{
	if (size <= 0.0f || alpha <= 0) return(false);
	SpinSheetType const & sheet = Get_Spin_Sheet_Kind(kind);
	if (!sheet.Ready) return(false);
	int const cell = sheet.Cell;
	uint32_t const * src = sheet.Frames.data() + (size_t)frame * (size_t)cell * (size_t)cell;
	float scale = 1.0f;
	float offx = 0.0f;
	float offy = 0.0f;
	canvas.Get_Transform(scale, offx, offy);
	int const left = (int)std::floor(offx + x * scale + 0.5f);
	int const top = (int)std::floor(offy + y * scale + 0.5f);
	int const devw = (int)std::floor(offx + (x + size) * scale + 0.5f) - left;
	int const devh = (int)std::floor(offy + (y + size) * scale + 0.5f) - top;
	if (devw <= 0 || devh <= 0) return(true);
	unsigned const strength = (unsigned)std::clamp(alpha, 0, 255);
	if (devw == cell && devh == cell && strength >= 255u) {
		canvas.Draw_Premultiplied(src, cell, cell, left, top);
		return(true);
	}
	std::vector<uint32_t> scaled;
	if (devw == cell && devh == cell) {
		scaled.assign(src, src + (size_t)cell * (size_t)cell);
	} else {
		scaled = Take_Spin_Frame(sheet, kind, devw, devh, frame, next);
	}
	if (strength < 255u) {
		for (uint32_t & px : scaled) {
			if (px == 0u) continue;
			px = (ShellBlend::Mul_255(px >> 24, strength) << 24)
				| (ShellBlend::Mul_255((px >> 16) & 255u, strength) << 16)
				| (ShellBlend::Mul_255((px >> 8) & 255u, strength) << 8)
				| ShellBlend::Mul_255(px & 255u, strength);
		}
	}
	canvas.Draw_Premultiplied(scaled.data(), devw, devh, left, top);
	return(true);
}


bool Shell_Draw_Spin_Emblem(ShellCanvasClass & canvas, bool nod, float x, float y, float size, double clock_sec, bool animate, int alpha)
{
	int const frame = Spin_Frame_Index(nod, clock_sec, animate);
	std::array<int, 2> next = { Spin_Frame_Index(nod, clock_sec + 1.0 / 30.0, animate), Spin_Frame_Index(nod, clock_sec + 2.0 / 30.0, animate) };
	if (next[0] == frame) next = { -1, -1 };		// It stands still.
	return(Draw_Spin_Frame(canvas, Holo_Side_Spin(nod), x, y, size, frame, alpha, next));
}


bool Shell_Draw_Spin(ShellCanvasClass & canvas, int kind, float x, float y, float size, int alpha)
{
	return(Draw_Spin_Frame(canvas, kind, x, y, size, 0, alpha));
}


/// <summary>
/// The draw of a logo as it stands after so many seconds of turning, with its sheet uploaded. The caller places it.
/// </summary>
bool HoloShellClass::Spin_Draw(int kind, double seconds, HoloDrawType & draw)
{
	kind = std::clamp(kind, 0, SPIN_COUNT - 1);
	SpinSheetType const & sheet = Get_Spin_Sheet_Kind(kind);
	if (!sheet.Ready) return(false);
	int const layer = HOLO_SPIN_GDI + kind;
	int const cell = sheet.Cell;
	int const box = cell <= SPIN_ATLAS_CELL / 2 ? SPIN_ATLAS_CELL / 2 : SPIN_ATLAS_CELL;
	int const pad = (box - cell) / 2;
	int const width = SPIN_ATLAS_COLS * box;
	int const height = SPIN_ATLAS_ROWS * box;
	if (SpinAtlasGen[kind] != Generation || !GpuShell_Has_Layer(layer)) {
		std::vector<uint32_t> atlas((size_t)width * (size_t)height, 0u);
		for (int f = 0; f < SPIN_FRAMES; ++f) {
			int const dx = f % SPIN_ATLAS_COLS * box + pad;
			int const dy = f / SPIN_ATLAS_COLS * box + pad;
			uint32_t const * src = sheet.Frames.data() + (size_t)f * (size_t)cell * (size_t)cell;
			for (int yy = 0; yy < cell; ++yy) {
				std::memcpy(atlas.data() + (size_t)(dy + yy) * (size_t)width + (size_t)dx,
					src + (size_t)yy * (size_t)cell, (size_t)cell * sizeof(uint32_t));
			}
		}
		GpuShell_Upload_Mipped(layer, atlas.data(), width, height);
		SpinAtlasGen[kind] = Generation;
	}
	int const frame = Spin_Frame_Index_Kind(kind, seconds, true);
	float const left = (float)(frame % SPIN_ATLAS_COLS * box + pad);
	float const top = (float)(frame / SPIN_ATLAS_COLS * box + pad);
	draw = HoloDrawType();
	draw.Kind = HOLO_DRAW_TEXTURE;
	draw.Layer = layer;
	draw.U0 = left / (float)width;
	draw.V0 = top / (float)height;
	draw.U1 = (left + (float)cell) / (float)width;
	draw.V1 = (top + (float)cell) / (float)height;
	return(true);
}


bool HoloShellClass::Add_Spinning_Emblem(int, bool nod, float x, float y, float size, bool animate, float opacity)
{
	HoloDrawType draw;
	if (size <= 0.0f || opacity <= 0.0f || !Spin_Draw(Holo_Side_Spin(nod), animate ? Clock : 0.0, draw)) return(false);
	draw.Rect = {x, y, size, size};
	draw.Opacity = opacity;
	Add_Draw(draw);
	return(true);
}


void HoloLogosClass::Begin(double now)
{
	Logos.clear();
	Covers.clear();
	Drawing = true;
	Moving = HoloShellClass::Get().Page_Moving();
	Baked = Settled = Waiting = false;
	Drawn = now;
}


bool HoloLogosClass::Page_Due(double now) const
{
	return(Settled || (Waiting && now - Drawn >= 0.1) || (Baked && !HoloShellClass::Get().Cover_Active()));
}


void HoloLogosClass::End(void)
{
	Drawing = false;
	std::erase_if(Turns, [&](TurnType const & turn) {
		return(std::none_of(Logos.begin(), Logos.end(), [&](LogoType const & logo) {return(logo.Key == turn.Key);}));
	});
}


bool HoloLogosClass::Add(ShellCanvasClass & canvas, int key, int kind, float x, float y, float size, bool active, int alpha)
{
	if (!Drawing) return(Shell_Draw_Spin(canvas, kind, x, y, size, alpha));
	if (!Shell_Has_Spin(kind)) {
		if (Shell_Spin_Pending(kind)) Waiting = true;
		return(false);
	}
	if (Moving) {
		Baked = true;
		return(Shell_Draw_Spin(canvas, kind, x, y, size, alpha));
	}
	auto const turn = std::find_if(Turns.begin(), Turns.end(), [key](TurnType const & t) {return(t.Key == key);});
	if (active && AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL) {
		if (turn == Turns.end()) {
			Turns.push_back({key, Drawn, -1.0});
		} else {
			turn->Stop = -1.0;
		}
	} else if (turn != Turns.end() && turn->Stop < 0.0) {
		turn->Stop = turn->Start + std::ceil(std::max(0.0, Drawn - turn->Start) / SPIN_TURN) * SPIN_TURN;
	}
	Logos.push_back({key, kind, x, y, size, alpha});
	return(true);
}


void HoloLogosClass::Flush(ShellCanvasClass & canvas)
{
	for (LogoType const & logo : Logos) {
		Shell_Draw_Spin(canvas, logo.Kind, logo.X, logo.Y, logo.Size, logo.Alpha);
	}
	Logos.clear();
	Covers.clear();
}


bool HoloLogosClass::Turning(int key) const
{
	return(std::any_of(Turns.begin(), Turns.end(), [key](TurnType const & turn) {return(turn.Key == key);}));
}


void HoloLogosClass::Collect(float scale, float offx, float offy, std::vector<HoloDrawType> & out)
{
	HoloShellClass & holo = HoloShellClass::Get();
	double const now = holo.Now();
	for (TurnType & turn : Turns) {
		// The clock was set back (the still pictures): the turn starts over.
		if (now < turn.Start) turn = {turn.Key, now, turn.Stop >= 0.0 ? turn.Stop + now - turn.Start : -1.0};
	}
	if (std::erase_if(Turns, [now](TurnType const & turn) {return(turn.Stop >= 0.0 && now >= turn.Stop);}) > 0) Settled = true;

	struct BoxType {int X0, Y0, X1, Y1;};
	auto snap = [scale](float off, float at) {return((int)std::round(off + at * scale));};
	std::vector<BoxType> parts, rest;
	for (int i = 0; i < (int)Logos.size(); i++) {
		LogoType const & logo = Logos[(size_t)i];
		auto const turn = std::find_if(Turns.begin(), Turns.end(), [&](TurnType const & t) {return(t.Key == logo.Key);});
		HoloDrawType whole;
		if (!holo.Spin_Draw(logo.Kind, turn != Turns.end() ? now - turn->Start : 0.0, whole)) continue;
		BoxType const all = {snap(offx, logo.X), snap(offy, logo.Y), snap(offx, logo.X + logo.Size), snap(offy, logo.Y + logo.Size)};
		if (all.X1 <= all.X0 || all.Y1 <= all.Y0) continue;
		whole.Opacity = logo.Alpha / 255.0f;
		// What was drawn over the page later cuts its own box out of the logo.
		parts.assign(1, all);
		for (CoverType const & cover : Covers) {
			if (i >= cover.Count) continue;
			BoxType const c = {snap(offx, cover.X), snap(offy, cover.Y), snap(offx, cover.X + cover.W), snap(offy, cover.Y + cover.H)};
			rest.clear();
			for (BoxType const & p : parts) {
				BoxType const in = {std::max(p.X0, c.X0), std::max(p.Y0, c.Y0), std::min(p.X1, c.X1), std::min(p.Y1, c.Y1)};
				if (in.X0 >= in.X1 || in.Y0 >= in.Y1) {
					rest.push_back(p);
					continue;
				}
				if (p.Y0 < in.Y0) rest.push_back({p.X0, p.Y0, p.X1, in.Y0});
				if (in.Y1 < p.Y1) rest.push_back({p.X0, in.Y1, p.X1, p.Y1});
				if (p.X0 < in.X0) rest.push_back({p.X0, in.Y0, in.X0, in.Y1});
				if (in.X1 < p.X1) rest.push_back({in.X1, in.Y0, p.X1, in.Y1});
			}
			parts.swap(rest);
		}
		float const w = (float)(all.X1 - all.X0);
		float const h = (float)(all.Y1 - all.Y0);
		for (BoxType const & p : parts) {
			HoloDrawType draw = whole;
			draw.Rect = {(float)p.X0, (float)p.Y0, (float)(p.X1 - p.X0), (float)(p.Y1 - p.Y0)};
			draw.U0 = whole.U0 + (whole.U1 - whole.U0) * (float)(p.X0 - all.X0) / w;
			draw.U1 = whole.U0 + (whole.U1 - whole.U0) * (float)(p.X1 - all.X0) / w;
			draw.V0 = whole.V0 + (whole.V1 - whole.V0) * (float)(p.Y0 - all.Y0) / h;
			draw.V1 = whole.V0 + (whole.V1 - whole.V0) * (float)(p.Y1 - all.Y0) / h;
			out.push_back(draw);
		}
	}
}


void HoloLogosClass::Pass(void)
{
	if (Logos.empty() && Turns.empty()) return;
	HoloShellClass & holo = HoloShellClass::Get();
	std::vector<HoloDrawType> draws;
	Collect(holo.Frame_Scale(), holo.Frame_X(), holo.Frame_Y(), draws);
	for (HoloDrawType & draw : draws) holo.Add_Device_Draw(draw);
}


void HoloLogosClass::Pass_Modal(float scale, float offx, float offy)
{
	std::vector<HoloDrawType> draws;
	Collect(scale, offx, offy, draws);
	HoloShellClass::Get().Set_Modal_Logos(draws);
}


void HoloShellClass::Freeze(double t)
{
	Frozen = true;
	// A page crossfade under way keeps its progress when the clock is set back.
	if (PageStart > -10.0) {
		PageStart += t - Clock;
	}
	// So does a screen change's cover, and the fade in over a 16-bit frame.
	if (CoverStart > -10.0) {
		CoverStart += t - Clock;
	}
	if (EntryStart > -10.0) {
		EntryStart += t - Clock;
	}
	Clock = t;
	PulseGen.Seed(1);
	Pulses.clear();
	for (HoloDome::StreakTrackType & s : Streaks) s = HoloDome::StreakTrackType();
	PointerX = ShotPointerX;
	PointerY = ShotPointerY;
	LatticeMouseX = LatticeMouseY = 0.0;
}


namespace {

struct HoloShotType {
	bool Read = false;
	std::string Folder;
	double Clock = 12.0;
	bool Round3 = false;
	bool Round4 = false;
	bool Round5 = false;
	bool Round6 = false;
	bool Pages = false;
	bool PagesA = false;
	bool Multiplayer = false;
	bool Archive = false;
	bool Logos = false;
	bool PagesB = false;
	bool PagesC = false;
	bool PagesR = false;
	bool AchBadges = false;
	bool Hdr = false;
	bool Options = false;
	bool OptionsPreview = false;
	bool Open = false;
	bool Back = false;
	bool Match = false;
	bool LivePlay = false;
	bool Briefing = false;
	bool Globe = false;
	bool World = false;
	bool WorldBattle = false;
	bool Studio = false;
	bool Previews = false;
	bool HudTrial = false;
	std::string HudTrialTag = "hud";
	int Score = 0;		// s3001w 1, s3001l 2: mission one is won or lost with its score card shown
};

HoloShotType & Holo_Shot(void)
{
	static HoloShotType shot;
	if (!shot.Read) {
		shot.Read = true;
		char buffer[260] = "";
		ConfigINI.Get_String("Benchmark", "HoloShot", "", buffer, sizeof(buffer));
		shot.Folder = buffer;
		ConfigINI.Get_String("Benchmark", "HoloShotClock", "12", buffer, sizeof(buffer));
		shot.Clock = std::clamp(atof(buffer), 0.0, 600.0);
		ConfigINI.Get_String("Benchmark", "HoloShotSet", "", buffer, sizeof(buffer));
		shot.Round3 = _stricmp(buffer, "r3") == 0;
		shot.Round4 = _stricmp(buffer, "r4") == 0;
		shot.Round5 = _stricmp(buffer, "r5") == 0;
		shot.Round6 = _stricmp(buffer, "r6") == 0;
		shot.Pages = _stricmp(buffer, "p1") == 0;
		shot.PagesA = _stricmp(buffer, "p2a") == 0;
		shot.Multiplayer = _stricmp(buffer, "multiplayer") == 0;
		shot.Archive = _stricmp(buffer, "archive") == 0;
		shot.Logos = _stricmp(buffer, "logos") == 0;
		shot.PagesB = _stricmp(buffer, "p2b") == 0;
		shot.PagesC = _stricmp(buffer, "p2c") == 0;
		shot.PagesR = _stricmp(buffer, "p2r") == 0;
		shot.AchBadges = _stricmp(buffer, "ach") == 0;
		shot.Hdr = _stricmp(buffer, "hdr") == 0;
		shot.Options = _stricmp(buffer, "options") == 0;
		shot.OptionsPreview = _stricmp(buffer, "optprev") == 0;
		shot.Open = _stricmp(buffer, "unbox") == 0;
		shot.Back = _stricmp(buffer, "back") == 0;
		shot.LivePlay = !shot.Folder.empty() && (_stricmp(buffer, "liveplay") == 0 || _stricmp(buffer, "mission") == 0);
		shot.Match = shot.LivePlay || _stricmp(buffer, "p2cmatch") == 0;
		shot.Globe = _stricmp(buffer, "s3001g") == 0;
		shot.World = _stricmp(buffer, "w3300") == 0;
		shot.WorldBattle = _stricmp(buffer, "w3300b") == 0;
		shot.Studio = _stricmp(buffer, "studio") == 0;
		shot.Previews = _stricmp(buffer, "previews") == 0;
		shot.HudTrial = _stricmp(buffer, "hudtrial") == 0;
		shot.Score = _stricmp(buffer, "s3001w") == 0 ? 1 : (_stricmp(buffer, "s3001l") == 0 ? 2 : 0);
		shot.Briefing = _stricmp(buffer, "s3001") == 0 || shot.Score != 0;
		char tag_buf[64] = "";
		ConfigINI.Get_String("Benchmark", "HudTrialTag", "hud", tag_buf, sizeof(tag_buf));
		shot.HudTrialTag = tag_buf[0] ? tag_buf : "hud";
		if (shot.HudTrial && _strnicmp(tag_buf, "optprev", 7) == 0) shot.OptionsPreview = true;
	}
	return(shot);
}

}


char const * Holo_Shot_Folder(void)
{
	HoloShotType const & shot = Holo_Shot();
	return(shot.Folder.empty() ? nullptr : shot.Folder.c_str());
}


bool Holo_Shot_Previews(void)
{
	return(Holo_Shot().Previews);
}


bool Holo_Shot_Round3(void)
{
	return(Holo_Shot().Round3);
}


bool Holo_Shot_Round4(void)
{
	return(Holo_Shot().Round4);
}


bool Holo_Shot_Round5(void)
{
	return(Holo_Shot().Round5);
}


bool Holo_Shot_Round6(void)
{
	return(Holo_Shot().Round6);
}


bool Holo_Shot_Pages(void)
{
	return(Holo_Shot().Pages);
}


bool Holo_Shot_Pages_A(void)
{
	return(Holo_Shot().PagesA);
}


bool Holo_Shot_Multiplayer(void)
{
	return(Holo_Shot().Multiplayer);
}


bool Holo_Shot_Archive(void)
{
	return(Holo_Shot().Archive);
}


bool Holo_Shot_Logos(void)
{
	return(Holo_Shot().Logos);
}


bool Holo_Shot_Pages_B(void)
{
	return(Holo_Shot().PagesB);
}


bool Holo_Shot_Pages_C(void)
{
	return(Holo_Shot().PagesC);
}


bool Holo_Shot_Pages_R(void)
{
	return(Holo_Shot().PagesR);
}


bool Holo_Shot_Ach_Badges(void)
{
	return(Holo_Shot().AchBadges);
}


bool Holo_Shot_Hdr(void)
{
	return(Holo_Shot().Hdr);
}


bool Holo_Shot_Options(void)
{
	return(Holo_Shot().Options);
}


bool Holo_Shot_Options_Preview(void)
{
	return(Holo_Shot().OptionsPreview);
}


bool Holo_Shot_Back(void)
{
	return(Holo_Shot().Back);
}


bool Holo_Shot_Open(void)
{
	return(Holo_Shot().Open);
}


bool Holo_Shot_Match(void)
{
	return(Holo_Shot().Match);
}


bool Holo_Shot_Live_Play(void)
{
	return Holo_Shot().LivePlay;
}


void Holo_Shot_Hud_Trial_Tick(void)
{
	if (!Holo_Shot().HudTrial || Scen == nullptr || PlayerPtr == nullptr) return;
	static int _stage = 0;
	static int _passes = 0;
	static unsigned _mark_ms = 0;
	static int _saved_power = 0;
	static int _saved_drain = 0;
	_passes++;
	char const * const folder = Holo_Shot_Folder();
	std::string const tag = Holo_Shot().HudTrialTag;
	bool const obs = PlayerPtr->IsObserver;
	bool const is_nod = (PlayerPtr->ActLike == HOUSE_BAD || (PlayerPtr->Class != NULL && (PlayerPtr->Class->Side == SIDE_NOD || PlayerPtr->Class->House == HOUSE_BAD)));
	auto still = [&](char const * suffix) {
		if (folder == nullptr) return;
		std::string const name = tag + "_" + suffix;
		std::string const path = std::string(folder) + "\\" + name + ".png";
		bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name.c_str());
		DebugString("HoloShot: hudtrial: %s asked (%s)\n", name.c_str(), asked ? "ok" : "FAILED");
	};
	unsigned const now = Spawner_Render_Clock_Ms();
	if (_stage == 0 && _passes >= 8) {
		Map.Reveal_The_Map(true);
		if (!obs) {
			Hud_Set_Trial_Demo(3);
			int picked = 0;
			Coord focus(0, 0, 0);
			for (int i = 0; i < Technos.Count(); i++) {
				TechnoClass * t = Technos[i];
				if (t == nullptr || t->House != PlayerPtr || t->IsInLimbo) continue;
				if (picked == 0) {
					focus = t->Center_Coord();
					t->Group = 0;
					t->Select();
				} else if (picked == 1) {
					t->Group = 1;
				}
				picked++;
				if (picked >= 2) break;
			}
			if (focus.X != 0 || focus.Y != 0) {
				Map.Set_Tactical_Position(focus);
			}
			DebugString("HoloShot: hudtrial: %s picked %d units, revealed map\n", tag.c_str(), picked);
		}
		Hud_Set_Trial_Radar_Cause((int)RadarFx::CAUSE_NO_RADAR);
		_stage = 1;
		_mark_ms = now;
	} else if (_stage == 1 && now - _mark_ms >= 350u) {
		still("offline");
		if (!obs) {
			_saved_power = PlayerPtr->Power;
			_saved_drain = PlayerPtr->Drain;
			PlayerPtr->Drain = PlayerPtr->Power + 200;
		}
		Hud_Set_Trial_Radar_Cause((int)RadarFx::CAUSE_LOW_POWER);
		_stage = 2;
		_mark_ms = now;
	} else if (_stage == 2 && now - _mark_ms >= 350u) {
		still("lowpower");
		if (!obs) {
			PlayerPtr->Power = _saved_power;
			PlayerPtr->Drain = _saved_drain;
		}
		Hud_Set_Trial_Radar_Cause((int)RadarFx::CAUSE_JAMMED);
		_stage = 3;
		_mark_ms = now;
	} else if (_stage == 3 && now - _mark_ms >= 350u) {
		still("ionstorm");
		Hud_Set_Trial_Radar_Cause(-1);
		Scen->IsFreeRadar = true;
		PlayerPtr->Recalc_Radar_Availability();
		Map.Radar_Activate(1);
		_stage = 4;
		_mark_ms = now;
	} else if (_stage == 4 && now - _mark_ms >= 1300u) {
		still("online");
		if (!obs) {
			Map.Set_Active_Tab(1);
			Map.SidebarClass::IsToRedraw = true;
			Map.Flag_To_Redraw();
			_stage = 5;
			_mark_ms = now;
		} else {
			_stage = 9;
			_mark_ms = now;
		}
	} else if (_stage == 5 && now - _mark_ms >= 350u) {
		still("tabs_defs");
		Map.Set_Active_Tab(2);
		Map.SidebarClass::IsToRedraw = true;
		Map.Flag_To_Redraw();
		_stage = 6;
		_mark_ms = now;
	} else if (_stage == 6 && now - _mark_ms >= 350u) {
		still("tabs_inf");
		Map.Set_Active_Tab(3);
		Map.SidebarClass::IsToRedraw = true;
		Map.Flag_To_Redraw();
		_stage = 7;
		_mark_ms = now;
	} else if (_stage == 7 && now - _mark_ms >= 350u) {
		still("tabs_veh");
		// Place two player war factories and a barracks (if absent) to verify the multi-factory 1|2 queue strip.
		char const * const weap_name = is_nod ? "NAWEAP" : "GAWEAP";
		char const * const bar_name = is_nod ? "NAHAND" : "GAHAND";
		auto spawn_near = [&](char const * bname, Coord const & origin) -> bool {
			StructType const st = BuildingTypeClass::From_Name(bname);
			BuildingTypeClass const * bt = (st != STRUCT_NONE && (int)st >= 0 && (int)st < BuildingTypes.Count()) ? BuildingTypes[(int)st] : NULL;
			if (bt == NULL) return false;
			Cell const base = origin.As_Cell();
			for (int r = 3; r <= 18; r++) {
				for (int dy = -r; dy <= r; dy++) {
					for (int dx = -r; dx <= r; dx++) {
						if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
						Cell const c(base.X + dx, base.Y + dy);
						if (!Map.In_Local_Radar(c)) continue;
						if (!Map[c].Is_Clear_To_Build(SPEED_NONE, const_cast<BuildingTypeClass *>(bt), PlayerPtr)) continue;
						BuildingClass * b = new BuildingClass(bt, PlayerPtr);
						if (b != NULL && b->Unlimbo(Map[c].Cell_Coord())) {
							return true;
						}
						delete b;
					}
				}
			}
			return false;
		};
		Coord origin(0, 0, 0);
		for (int i = 0; i < Technos.Count(); i++) {
			TechnoClass * t = Technos[i];
			if (t != NULL && t->House == PlayerPtr && !t->IsInLimbo) {
				origin = t->Center_Coord();
				break;
			}
		}
		if (origin.X != 0 || origin.Y != 0) {
			spawn_near(weap_name, origin);
			spawn_near(weap_name, origin);
			spawn_near(bar_name, origin);
			PlayerPtr->Bind_Build_Queues();
		}
		Map.Set_Active_Tab(3);
		Map.SidebarClass::IsToRedraw = true;
		Map.Flag_To_Redraw();
		_stage = 8;
		_mark_ms = now;
	} else if (_stage == 8 && now - _mark_ms >= 500u) {
		still("multifactory");
		// Start producing a heavy vehicle and arm Repair mode to verify big cameo counter + lit bottom light bar.
		int const uid = (int)UnitTypeClass::From_Name(is_nod ? "TTNK" : "MMCH");
		if (uid >= 0) {
			PlayerPtr->Begin_Production(RTTI_UNITTYPE, uid, false);
		}
		FactoryClass * f = PlayerPtr->Fetch_Factory(RTTI_UNITTYPE, -1);
		for (int g = 0; f != NULL && f->Completion() < 25 && g < 5000; g++) {
			f->AI();
		}
		if (!obs) {
			Map.Repair_Mode_Control(1);
		}
		Map.Set_Active_Tab(3);
		Map.SidebarClass::IsToRedraw = true;
		Map.Flag_To_Redraw();
		_stage = 85;
		_mark_ms = now;
	} else if (_stage == 85 && now - _mark_ms >= 350u) {
		still("building_mode");
		if (!obs) {
			Map.Repair_Mode_Control(0);
		}
		if (!obs) {
			Backend_Wait_Screenshots(5000);
			Shell_Game_Menu_Shoot(is_nod ? "ingame_menu_nod" : "ingame_menu_gdi");
			Shell_Options_Match_Shoot();
			ExitProcess(0);
		}
		_stage = 9;
		_mark_ms = now;
	} else if (_stage == 9 && now - _mark_ms >= 300u) {
		bool const written = Backend_Wait_Screenshots(5000);
		DebugString("HoloShot: hudtrial: %s stills %s; done\n", tag.c_str(), written ? "saved" : "FAILED");
		ExitProcess(0);
	}
}


void Holo_Shot_Match_Tick(void)
{
	if (Holo_Shot_Previews()) {
		PreviewFilm::Tick();
		return;
	}
	if (Holo_Shot().HudTrial) {
		Holo_Shot_Hud_Trial_Tick();
		return;
	}
	if (Holo_Shot().WorldBattle) {
		Holo_Shot_World_Battle_Tick();
		return;
	}
	if (!Holo_Shot().Match || Holo_Shot_Live_Play()) return;
	// Called once per pass of the game's main loop. The first is the first game frame after the hand-over; a still of
	// it and of the 60th pass are taken, then the run ends (nothing of the match needs keeping).
	static int _passes = 0;
	_passes++;
	char const * const folder = Holo_Shot_Folder();
	auto still = [&](char const * name) {
		if (folder == nullptr) return;
		std::string const path = std::string(folder) + "\\" + name + ".png";
		bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
		DebugString("HoloShot: match: %s asked (%s)\n", name, asked ? "ok" : "FAILED");
	};
	if (_passes == 1) {
		DebugString("HoloShot: match: first game frame (holotable presenting: %s, GPU shell layers: %s)\n",
			Video_Shell_Presenting() ? "YES" : "no", Shell_Holo_Available() ? "available" : "not available");
		still("p2_match_first_frame");
	} else if (_passes == 60) {
		still("p2_match_frame60");
	} else if (_passes == 66) {
		bool const written = Backend_Wait_Screenshots(5000);
		DebugString("HoloShot: match: stills %s; the run ends\n", written ? "saved" : "FAILED");
		ExitProcess(0);
	}
}


bool Holo_Shot_Briefing(void)
{
	return(Holo_Shot().Briefing);
}


int Holo_Shot_Score(void)
{
	return(Holo_Shot().Score);
}


bool Holo_Shot_Globe(void)
{
	return(Holo_Shot().Globe);
}


bool Holo_Shot_World(void)
{
	return(Holo_Shot().World);
}


bool Holo_Shot_World_Battle(void)
{
	return(Holo_Shot().WorldBattle);
}


bool Holo_Shot_Studio(void)
{
	return(Holo_Shot().Studio);
}


bool Holo_Shot_Hud_Trial(void)
{
	return(Holo_Shot().HudTrial);
}


void Holo_Shot_World_Battle_Tick(void)
{
	// Called once per pass of the game's main loop from the first frame of the tour battle: stills of the first frame,
	// of the 75th (the challenge named on the message line at frame 30) and of the 300th, the challenge's facts at the
	// 300th (WDT_Challenge_Probe), then the run ends.
	static int _passes = 0;
	_passes++;
	char const * const folder = Holo_Shot_Folder();
	auto still = [&](char const * name) {
		if (folder == nullptr) return;
		std::string const path = std::string(folder) + "\\" + name + ".png";
		bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
		DebugString("HoloShot: tour battle: %s asked (%s)\n", name, asked ? "ok" : "FAILED");
	};
	if (_passes == 1) {
		DebugString("HoloShot: tour battle: first game frame (tour battle: %s)\n", Session.IsWDT ? "yes" : "NO");
		still("w3300b_battle_first_frame");
	} else if (_passes == 75) {
		still("w3300b_battle_frame75");
	} else if (_passes == 300) {
		WDT_Challenge_Probe();
		still("w3300b_battle_frame300");
	} else if (_passes == 306) {
		bool const written = Backend_Wait_Screenshots(5000);
		DebugString("HoloShot: tour battle: stills %s; the run ends\n", written ? "saved" : "FAILED");
		ExitProcess(0);
	}
}


void Holo_Shot_Page_Still(ShellScreenClass & screen, bool holo, char const * name)
{
	char const * const folder = Holo_Shot_Folder();
	if (folder == nullptr) return;
	if (holo) {
		screen.Holo_Shot_Still(folder, name);
		return;
	}
	std::string const path = std::string(folder) + "\\" + name + ".bmp";
	DebugString("HoloShot: %s %s (flat)\n", name, screen.Shot_Surface(path.c_str()) ? "saved" : "FAILED");
}


void Holo_Shot_Briefing_Tick(void)
{
	if (!Holo_Shot().Briefing || Scen == nullptr || PlayerPtr == nullptr) return;
	// Called once per pass of the game's main loop; counted again for each mission.
	static std::string _mission;
	static int _passes = 0;
	static int _missions = 0;
	static int _frame = 0;
	static bool _retry = false;
	// A mission played again after a loss (s3001l) has the same name and starts again from frame 0.
	bool const again = _mission == Scen->ScenarioName && Frame < _frame;
	if (_mission != Scen->ScenarioName || again) {
		_mission = Scen->ScenarioName;
		_passes = 0;
		_missions++;
		_retry = again;
	}
	_frame = Frame;
	_passes++;
	char const * const folder = Holo_Shot_Folder();
	auto still = [&](char const * what) {
		if (folder == nullptr) return;
		char name[128];
		snprintf(name, sizeof(name), "s3001_%s%s_%s", _mission.c_str(), _retry ? "_retry" : "", what);
		std::string const path = std::string(folder) + "\\" + name + ".png";
		bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
		DebugString("HoloShot: s3001: %s asked (%s)\n", name, asked ? "ok" : "FAILED");
	};
	if (_passes == 1) {
		DebugString("HoloShot: s3001: %s first game frame (holotable presenting: %s, available: %s)\n", _mission.c_str(),
			Video_Shell_Presenting() ? "YES" : "no", Shell_Holo_Available() ? "yes" : "no");
		still("game_first_frame");
	} else if (_passes == 30) {
		still("game_frame30");
	} else if (_missions == 1 && _passes == 90) {
		bool const written = Backend_Wait_Screenshots(5000);
		int const score = Holo_Shot().Score;
		if (score == 0) {
			DebugString("HoloShot: s3001: stills %s; %s is won now, without its debrief\n", written ? "saved" : "FAILED", _mission.c_str());
			Scen->IsSkipScore = true;
			PlayerPtr->Flag_To_Win();
			return;
		}
		// s3001w/s3001l: the score card comes up (the bench's SPAWN.INI passes over it in skirmish).
		DebugString("HoloShot: s3001: stills %s; %s is %s now, with its score card\n", written ? "saved" : "FAILED", _mission.c_str(),
			score == 2 ? "lost" : "won");
		Scen->IsSkipScore = false;
		Session.SkipScoreScreen = false;
		Shell_Options_Match_Shoot();
		if (score == 2) {
			PlayerPtr->Flag_To_Lose();
		} else {
			PlayerPtr->Flag_To_Win();
		}
	} else if (_missions >= 2 && _passes == 66) {
		bool const written = Backend_Wait_Screenshots(5000);
		DebugString("HoloShot: s3001: stills %s; the run ends\n", written ? "saved" : "FAILED");
		ExitProcess(0);
	}
}


double Holo_Shot_Clock(void)
{
	return(Holo_Shot().Clock);
}
