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
#include "house.h"
#include "scenario.h"
#include "session.h"
#include "_rules.h"
#include "ccini.h"
#include "holoanim.h"
#include "options.h"
#include "_surface.h"
#include "gscreen.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "shellsetup.h"
#include "surface.h"
#include "video.h"
#include "bgfxbackend.h"
#include "dbgprint.h"

#include "holomark.h"
#include "holoraster.h"
#include "holotext.h"
#include "holotour.h"
#include "shellblend.h"
#include "wdtchallengectl.h"
#include "worlddom.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <chrono>
#include <cmath>
#include <iterator>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>

namespace Gdiplus {
	using std::min;
	using std::max;
}

#include <objidl.h>
#include <gdiplus.h>


HoloPaletteType const & Holo_Palette(bool nod)
{
	static HoloPaletteType const gdi = {
		0x050708, 0x0E1216, 0x12171C, 0x1C2228, 0x232B32, 0x2C353E, 0x7F8D89, 0xBFC9C5, 0xF4F6F5, 0x090C0E, 0x2C353E,
		0x63D297, 0xD4A134, 0xC62828, 0x56786A, 0x8B6EFF, 0x0C1014, 0x242D35,
		0x0A0D10, 148, 0x1A2128, 184, 0x0E1216, 0x4D223A2E, 0x091315, 0x040607, 0x63D297, 0xD4A134, 0,
	};
	static HoloPaletteType const nodp = {
		0x050708, 0x150D0D, 0x1C1111, 0x2A1A1A, 0x3A2222, 0x4D2D2C, 0x94807D, 0xD0C1BE, 0xF4F6F5, 0x090C0E, 0x2C353E,
		0x63D297, 0xC62828, 0xC62828, 0x7A4A46, 0x8B6EFF, 0x140C0C, 0x242D35,
		0x120A0A, 148, 0x2C1A19, 184, 0x180D0D, 0x57561C18, 0x150A09, 0x070404, 0xC62828, 0xD4A134, HoloDome::HOT_ORANGE,
	};
	return(nod ? nodp : gdi);
}



ShellSkin::SkinType Holo_Skin(bool nod)
{
	HoloPaletteType const & pal = Holo_Palette(nod);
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
	// The preview's #tip ground in GDI; in Nod the Nod panel ground, as the W3N box (decision 27).
	s.Popup = nod ? pal.Ctx : 0x090C0F;
	s.DisabledAlpha = HOLO_DISABLED_ALPHA;
	return(ShellSkin::Build(s));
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


void Holo_Legend(ShellCanvasClass & canvas, HoloPaletteType const & pal, float lx, float bottom, int const count[5], bool selected)
{
	struct {char Text[32]; unsigned Rgb; int Kind;} entries[5];
	snprintf(entries[0].Text, sizeof(entries[0].Text), "GDI %d", count[1]);
	snprintf(entries[1].Text, sizeof(entries[1].Text), "NOD %d", count[2]);
	snprintf(entries[2].Text, sizeof(entries[2].Text), "GDI PRESSING %d", count[3]);
	snprintf(entries[3].Text, sizeof(entries[3].Text), "NOD PRESSING %d", count[4]);
	snprintf(entries[4].Text, sizeof(entries[4].Text), "SELECTED");
	entries[0].Rgb = pal.Gdi; entries[0].Kind = 0;
	entries[1].Rgb = pal.Red; entries[1].Kind = 0;
	entries[2].Rgb = pal.Green; entries[2].Kind = 1;
	entries[3].Rgb = pal.Violet; entries[3].Kind = 1;
	entries[4].Rgb = pal.White; entries[4].Kind = 2;
	int const n = selected ? 5 : 4;
	float const size = 19.0f;
	float const track = 0.12f;
	float width = 40.0f;
	for (int i = 0; i < n; i++) width += 22.0f + 12.0f + canvas.Measure(entries[i].Text, SHELL_FONT_MONO, size, track) + (i ? 28.0f : 0.0f);
	float const h = size * 1.3f + 24.0f + 4.0f;
	float const top = bottom - h;
	canvas.Fill(lx, top, width + 4.0f, h, 0x070A0D, 224);
	canvas.Frame(lx, top, width + 4.0f, h, 2.0f, 0x242E36);
	float x = lx + 2.0f + 20.0f;
	float const mid = top + h / 2.0f;
	for (int i = 0; i < n; i++) {
		if (i) x += 28.0f;
		if (entries[i].Kind == 1) {
			canvas.Set_Clip(x, mid - 8.0f, 22.0f, 16.0f);
			for (float s = -16.0f; s < 22.0f; s += 8.0f) {
				canvas.Line(x + s, mid + 8.0f, x + s + 16.0f, mid - 8.0f, 2.8f, entries[i].Rgb);
			}
			canvas.Clear_Clip();
		} else if (entries[i].Kind == 2) {
			canvas.Frame(x, mid - 8.0f, 22.0f, 16.0f, 2.0f, entries[i].Rgb);
		} else {
			canvas.Fill(x, mid - 8.0f, 22.0f, 16.0f, entries[i].Rgb);
		}
		x += 22.0f + 12.0f;
		canvas.Text(x, Holo_Css_Text(top + 2.0f + 12.0f, size), entries[i].Text, SHELL_FONT_MONO, size, pal.Soft, SHELL_ALIGN_LEFT, track);
		x += canvas.Measure(entries[i].Text, SHELL_FONT_MONO, size, track);
	}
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

HoloMarkPictureType const & Mark_Picture(HoloMarkType mark, int height)
{
	static std::vector<std::pair<long, HoloMarkPictureType>> cache;
	long const key = (long)mark * 100000L + height;
	for (auto const & entry : cache) if (entry.first == key) return(entry.second);
	if (cache.size() >= 24) cache.erase(cache.begin());
	bool const w3n = mark == HOLO_MARK_W3N || mark == HOLO_MARK_W3N_NOD;
	cache.emplace_back(key, w3n ? Build_W3N(height, mark == HOLO_MARK_W3N_NOD) : Build_Faction(mark == HOLO_MARK_NOD, height));
	return(cache.back().second);
}

} // namespace


float Holo_Mark_Width(HoloMarkType mark, float h)
{
	return((mark == HOLO_MARK_W3N || mark == HOLO_MARK_W3N_NOD) ? (float)(h * HoloMark::W3N_VIEW_W / HoloMark::W3N_VIEW_H) : h);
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


int Shell_Scheme_Side(int tourside)
{
	ShellSchemeSourceType const source = SCHEME_FOLLOW_TOUR;
	switch (source) {
		case SCHEME_GDI:
			return(0);
		case SCHEME_NOD:
			return(1);
		case SCHEME_FOLLOW_TOUR:
		default:
			// Nod as WDT_Note_Outcome reads the side (3, or 5); no tour or GDI wears GDI.
			return((tourside == 3 || tourside == 5) ? 1 : 0);
	}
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
	ScreenFade(false),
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


double HoloShellClass::Now(void) const
{
	return(Clock);
}


double HoloShellClass::Tick(void)
{
	double const now = (double)(Holo_Counter() - Origin) / (double)Frequency;
	double const dt = Frozen ? 1.0 / 60.0 : std::clamp(now - Last, 0.0, 0.1);
	Last = now;
	Clock += dt;
	return(dt);
}


ShellCanvasClass & HoloShellClass::Begin_Page(int width, int height, float scale, float offx, float offy)
{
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
	if (ScreenFade) {
		seconds = std::max(seconds, 0.4);
		ScreenFade = false;
	}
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


void HoloShellClass::Add_Page(void)
{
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


void HoloShellClass::Add_Fill(float x, float y, float w, float h, uint32_t argb, float opacity)
{
	HoloDrawType draw;
	draw.Kind = HOLO_DRAW_FILL;
	draw.Rect = {x, y, w, h};
	draw.Argb = argb;
	draw.Opacity = opacity;
	Add_Draw(draw);
}


void HoloShellClass::Present(void)
{
	// The first holotable frame after a 16-bit one fades in over it: 250 ms (brief item 11).
	if (!Video_Shell_Presenting()) {
		EntryStart = Clock;
		// A 16-bit screen (a load screen, say) came between: what was on screen last is that frame, which the
		// fade in takes; a copy of the holotable screen before it would show under that fade, so it is dropped.
		CoverStart = -10.0;
		CoverTaken = false;
	}
	Frame.Entry = (float)(1.0 - HoloAnim::Ease(HoloAnim::Progress(Clock, EntryStart, 0.25)));
	// The screen before, fading out over this one (Take_Cover).
	Frame.Cover = (float)(1.0 - HoloAnim::Ease(HoloAnim::Progress(Clock, CoverStart, 0.4)));
	// A dialog over the holotable: its canvas, with the darkened surround, on top of everything.
	if (Modal && GpuShell_Has_Layer(HOLO_MODAL) && Frame.Scale > 0.0f) {
		HoloDrawType draw;
		draw.Kind = HOLO_DRAW_TEXTURE;
		draw.Layer = HOLO_MODAL;
		draw.Rect = {-Frame.OffX / Frame.Scale, -Frame.OffY / Frame.Scale, (float)HiddenSurface->Get_Width() / Frame.Scale,
			(float)HiddenSurface->Get_Height() / Frame.Scale};
		if (Frame.DrawCount >= HOLO_MAX_DRAWS) Frame.DrawCount = HOLO_MAX_DRAWS - 1;
		Add_Draw(draw);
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
	Page.Resize(1, 1, true);
	Sprite.Resize(1, 1, true);
	std::fill(std::begin(SpriteValid), std::end(SpriteValid), false);
	PageValid[0] = PageValid[1] = false;
	PageStart = -10.0;
	CoverTaken = false;
	CoverStart = -10.0;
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
		Update_Visible_Surface(HiddenSurface);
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
		// Shown once as a 16-bit frame, so a present that falls due before the next screen draws
		// shows this frame under the fade, not an older one.
		Update_Visible_Surface(HiddenSurface);
	} else {
		fallback();
	}
}


void HoloShellClass::Take_Cover(void)
{
	if (CoverTaken || !Frame.Active || !Video_Shell_Presenting() || !GpuShell_Ready()) {
		return;
	}
	// The frame on screen, presented again with its copy asked for: no fade of its own over it.
	Frame.Entry = 0.0f;
	Frame.Cover = 0.0f;
	GpuShell_Request_Cover();
	GpuShell_Set_Frame(Frame);
	if (Video_Present_Shell()) {
		PageValid[0] = PageValid[1] = false;
	}
	CoverTaken = true;
}


void HoloShellClass::Start_Cover(void)
{
	if (!CoverTaken) return;
	CoverTaken = false;
	CoverStart = Clock;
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
	wchar_t path[MAX_PATH * 2];
	GetModuleFileNameW(NULL, path, MAX_PATH);
	wchar_t * slash = wcsrchr(path, L'\\');
	if (slash != nullptr) slash[1] = L'\0'; else path[0] = L'\0';
	wcscat_s(path, L"Shell\\");
	wcscat_s(path, name);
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


HoloGlobeDataType * Build_Globe(std::shared_ptr<GlobeCancelType> cancel)
{
	HoloGlobeDataType * data = new HoloGlobeDataType;
	std::string vec, map;
	HoloRaster::EarthType earth;
	std::vector<HoloRaster::TerritoryType> terr;
	if (!Read_Shell_File(L"EARTHVEC.BIN", vec) || !HoloRaster::Parse_Earth_Vec((uint8_t const *)vec.data(), vec.size(), earth)) {
		return(data);
	}
	auto stop = [&] {return(cancel->load(std::memory_order_relaxed));};
	bool const have_map = Read_Shell_File(L"WDTMAP_V2.TXT", map) && HoloRaster::Parse_Wdt_Map(map, terr) > 0;

	int const width = 4096, height = 2048;
	data->Base.assign((size_t)width * height, 0xFF000000u);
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
	Raster_Pass(scratch, width, height, data->Base, 8, 170, [&](Gdiplus::Graphics & g) {
		Gdiplus::Pen pen(Gdiplus::Color(255, 255, 255, 255), 1.5f * k);
		pen.SetLineJoin(Gdiplus::LineJoinRound);
		g.DrawPath(&pen, &land);
	});
	if (stop()) return(data);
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
	GlobeStarted = true;
	GlobeReady = false;
	Collect_Parked_Globes();
	_GlobeCancel = std::make_shared<GlobeCancelType>(false);
	GlobeJob = std::async(std::launch::async, Build_Globe, _GlobeCancel);
}


void HoloShellClass::Set_Highlight(int selected, int hot)
{
	Selected = selected;
	Hot = hot;
}


void HoloShellClass::Step_Globe(double dt, HoloDome::LayoutType const & target, bool mono, bool nod)
{
	// The rasters arrive from the worker; after a device reset gpushell restores its own copies.
	if (GlobeStarted && !GlobeReady && GlobeJob.valid() && GlobeJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
		HoloGlobeDataType * data = GlobeJob.get();
		if (data != nullptr && data->Ok) {
			GpuShell_Set_Base(data->Base.data(), 4096, 2048);
			GpuShell_Set_Ids(data->Ids.data(), 4096, 2048);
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
	}
	MonoMix = HoloAnim::Approach(MonoMix, mono ? 1.0 : 0.0, 4.0, dt);
	NodMix = HoloAnim::Approach(NodMix, nod ? 1.0 : 0.0, 5.0, dt);
	if (mono) {
		TLon = std::fmod(TLon + dt * 3.0 + 540.0, 360.0) - 180.0;
		TLat += (30.0 - TLat) * std::min(1.0, dt);
	}
	Globe.CX = HoloAnim::Approach(Globe.CX, target.CX, 6.0, dt);
	Globe.CY = HoloAnim::Approach(Globe.CY, target.CY, 6.0, dt);
	Globe.R = HoloAnim::Approach(Globe.R, target.R, 6.0, dt);
	GlobeClip.X = HoloAnim::Approach(GlobeClip.X, target.Clip.X, 6.0, dt);
	GlobeClip.Y = HoloAnim::Approach(GlobeClip.Y, target.Clip.Y, 6.0, dt);
	GlobeClip.W = HoloAnim::Approach(GlobeClip.W, target.Clip.W, 6.0, dt);
	GlobeClip.H = HoloAnim::Approach(GlobeClip.H, target.Clip.H, 6.0, dt);
	GlobeHit = target.Hit;
	GlobeGround = target.Ground;
	Globe.Lon = HoloAnim::Approach_Angle(Globe.Lon, TLon, 2.6, dt);
	Globe.Lat = HoloAnim::Approach(Globe.Lat, TLat, 2.6, dt);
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


int HoloShellClass::Pick(double x, double y) const
{
	return(HoloDome::Pick(Globe, GlobeHit, x, y, Ids.empty() ? nullptr : Ids.data(), 4096, 2048));
}


void HoloShellClass::Set_Scheme(HoloPaletteType const & pal, bool nod)
{
	SchemeNod = nod;
	Frame.Page = pal.Page;
	Frame.Lattice = pal.Lattice;
	Frame.GroundIn = pal.GroundIn;
	Frame.GroundOut = pal.GroundOut;
	Frame.Rule = pal.Rule;
	Frame.PulseRgb = nod ? HoloDome::Hot_Derive(0x74BC94) : 0x74BC94;
}


void HoloShellClass::Fill_Globe(int beam)
{
	HoloFrameType & f = Frame;
	double const t = Clock;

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
	for (int x = 0; x < HOLO_TERRITORIES; x++) {
		State[(x + 1) * 4] = (uint8_t)(Terr[x].Code * 40);
		State[(x + 1) * 4 + 1] = (uint8_t)(x == Selected ? 255 : x == Hot ? 128 : 0);
	}
	GpuShell_Set_State(State);

	f.DomeOn = true;
	f.CoronaOn = true;
	f.CX = (float)(Globe.CX * 0.5);
	f.CY = (float)(Globe.CY * 0.5);
	f.R = (float)(Globe.R * 0.5);
	f.Clip = {(float)(GlobeClip.X * 0.5), (float)(GlobeClip.Y * 0.5), (float)(GlobeClip.W * 0.5), (float)(GlobeClip.H * 0.5)};
	f.Ground = GlobeGround ? HoloRectType{f.Clip.X - 1.0f, f.Clip.Y - 1.0f, f.Clip.W + 2.0f, f.Clip.H + 2.0f} : HoloRectType{0.0f, 0.0f, 0.0f, 0.0f};
	for (int i = 0; i < 9; i++) f.M[i] = (float)Globe.M[i];
	for (int i = 0; i < 3; i++) f.Apex[i] = (float)Globe.Apex[i];
	f.Mono = (float)MonoMix;
	f.Nod = (float)NodMix;
	f.Azimuth = (float)azimuth;
	Fill_Lattice(true);
}


void HoloShellClass::Fill_Backdrop(double dt)
{
	// The page colour, the drifting lattice with its streaks and the pulses; no ground, no dome (Frame's defaults).
	double const ease = 1.0 - std::pow(0.95, dt * 60.0);
	LatticeMouseX += (PointerX - LatticeMouseX) * ease;
	LatticeMouseY += (PointerY - LatticeMouseY) * ease;
	Fill_Lattice(false);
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

	// The canvas is the clip grown up and right for the menu's callout, which leaves the clip, and kept on the screen.
	float const scale = Frame.Scale > 0.0f ? Frame.Scale : 1.0f;
	float const ax0 = std::max(0.0f, (float)c.X);
	float const ay0 = std::max(0.0f, (float)c.Y - 200.0f);
	float const ax1 = std::min((float)SHELL_DESIGN_WIDTH, (float)(c.X + c.W) + 440.0f);
	float const ay1 = std::min((float)SHELL_DESIGN_HEIGHT, (float)(c.Y + c.H));
	HoloRectType area = {ax0, ay0, std::max(0.0f, ax1 - ax0), std::max(0.0f, ay1 - ay0)};
	int const x0 = (int)std::floor(Frame.OffX + area.X * scale);
	int const y0 = (int)std::floor(Frame.OffY + area.Y * scale);
	int const x1 = (int)std::ceil(Frame.OffX + (area.X + area.W) * scale);
	int const y1 = (int)std::ceil(Frame.OffY + (area.Y + area.H) * scale);
	if (x1 <= x0 || y1 <= y0) return;
	Hud.Resize(x1 - x0, y1 - y0, true);
	Hud.Clear_Clip();
	Hud.Clear_Transparent();
	Hud.Set_Transform(scale, Frame.OffX - x0, Frame.OffY - y0);
	area = {(x0 - Frame.OffX) / scale, (y0 - Frame.OffY) / scale, (x1 - x0) / scale, (y1 - y0) / scale};
	ShellCanvasClass & o = Hud;
	float const px = 2.0f;	// one preview pixel
	float const dev = 1.0f / scale;	// one device pixel: the width of the WebGL lines (orbits, plumbs, bars)

	auto text = [&](double x, double baseline, char const * s, ShellFontType font, float size, unsigned rgb, double alpha, ShellAlignType align = SHELL_ALIGN_LEFT) {
		o.Text((float)x, (float)(baseline - size * 1.0), s, font, size, rgb, align, 0.0f, A8(alpha));
	};

	o.Set_Clip((float)c.X, (float)c.Y, (float)c.W, (float)c.H);
	double const * A = d.Apex;

	// Deck bearings (Gemini lines 4049-4064).
	static struct {int Deg; char const * Text;} const bearings[] = {{0, "000\xC2\xB0 N"}, {90, "090\xC2\xB0 E"}, {180, "180\xC2\xB0 S"}, {270, "270\xC2\xB0 W"}};
	for (auto const & b : bearings) {
		double const a = b.Deg * DEG;
		PointType const p = Deck_Point(d, std::sin(a) * 1.48, 0.002, std::cos(a) * 1.48);
		text(p.X, p.Y + 3 * px, b.Text, SHELL_FONT_MONO, 17.0f, Kh(0xA8CEBA, nod), 0.58, SHELL_ALIGN_CENTER);
	}

	// Orbit rings, nodal markers, plumb lines and satellites (Gemini lines 2274-2352, 4066-4084).
	static unsigned const orbit_rgb[2] = {Aces_Srgb_Hex(0x6EBC90), Aces_Srgb_Hex(0x5CA37A)};
	static unsigned const plumb_rgb = Aces_Srgb_Hex(0x6EBC90);
	// The satellites keep the preview's raw colours (decision 29); orbits and plumb lines stay tone mapped.
	static unsigned const bar_rgb = 0x00F5C8;
	static unsigned const sat_rgb = 0xF4F6F5;
	if (hud.Menu) {
		for (int ring = 0; ring < 3; ++ring) {
			double const radius = 1.62 + 0.24 * ring;
			unsigned const ink = Globe_Orbit_Rgb(ring, nod, orbit_rgb);
			PointType prev = Deck_Point(d, 0, 0, radius);
			for (int deg = 1; deg <= 360; ++deg) {
				double const x = std::sin(deg * DEG), z = std::cos(deg * DEG);
				auto at = [&](double r) { return Deck_Point(d, x * r, 0, z * r); };
				PointType const p = at(radius);
				if (prev.Visible && p.Visible) o.Line((float)prev.X, (float)prev.Y, (float)p.X, (float)p.Y, px, ink, A8(ring == 2 ? .26 : .30));
				prev = p;
				if (!p.Visible || !ring || deg % (ring == 1 ? 10 : 5)) continue;
				bool const major = ring == 2 && deg % 30 == 0;
				PointType const tick = at(radius + (ring == 1 ? .025 : major ? .0432 : .018));
				if (tick.Visible) o.Line((float)p.X, (float)p.Y, (float)tick.X, (float)tick.Y, px, ink, A8(.32));
				if (major) {
					PointType const num = at(2.17);
					char label[8];
					std::snprintf(label, sizeof(label), "%03d", deg % 360);
					if (num.Visible) text(num.X, num.Y + 6, label, SHELL_FONT_MONO, 17.0f, Kh(0xA8CEBA, nod), .50, SHELL_ALIGN_CENTER);
				}
			}
		}
	}
	struct Track { double Inclination, Yaw, Rate, Radius, Start; int Count; };
	static constexpr Track tracks[] = {
		{28, 24, .16, 1.24, 0, 1}, {-28, 114, .145, 1.24, 0, 4},
		{9, -32, .095, 1.66, .922, 1}, {64, 30, -.06, 2.06, 3.51, 1}
	};
	for (int pi = 0; pi < 4; pi++) {
		Track const & track = tracks[pi];
		double const inc = track.Inclination * DEG, yw = track.Yaw * DEG, cy = std::cos(yw), sy = std::sin(yw);
		auto op = [&](double u, double w[3]) {
			double const ox = std::cos(u) * track.Radius, oy = std::sin(u) * std::sin(inc) * track.Radius, oz = std::sin(u) * std::cos(inc) * track.Radius;
			w[0] = ox * cy + oz * sy;
			w[1] = oy;
			w[2] = -ox * sy + oz * cy;
		};
		for (int pass = 0; pass < 2; pass++) {
			std::vector<float> run;
			auto flush = [&] {
				if (run.size() >= 4) o.Polyline(run.data(), (int)run.size() / 2, dev, Globe_Orbit_Rgb(pi, nod, orbit_rgb), A8(pass ? 0.44 * 0.37 : 0.44));
				run.clear();
			};
			for (int i = 0; i < 240; i++) {
				double a[3], b[3];
				op(i / 240.0 * 2.0 * PI, a);
				op((i + 1) / 240.0 * 2.0 * PI, b);
				bool draw = (pi < 2 ? i % 20 != 19 : i % (pi == 2 ? 2 : 3) == 0) && a[1] >= -0.001 && b[1] >= -0.001;
				PointType p, q;
				if (draw) {
					p = Deck_Point(d, a[0], a[1], a[2]);
					q = Deck_Point(d, b[0], b[1], b[2]);
					draw = !p.Visible == (pass == 1);
				}
				if (!draw) {
					flush();
					continue;
				}
				if (run.empty()) {
					run.push_back((float)p.X);
					run.push_back((float)p.Y);
				}
				run.push_back((float)q.X);
				run.push_back((float)q.Y);
			}
			flush();
		}
		for (int n = 0; pi < 2 && n < 2; n++) {
			double w[3];
			op(n * PI, w);
			PointType const p = Deck_Point(d, w[0], 0.002, w[2]);
			o.Frame((float)p.X - 5.0f, (float)p.Y - 5.0f, 10.0f, 10.0f, px, Kc(0x74BC94, nod), A8(0.46));
		}
		for (int s = 0; s < track.Count; s++) {
			double w[3];
			op(track.Start + s * PI / 2 + t * track.Rate, w);
			if (w[1] < 0.006) continue;
			PointType const p = Deck_Point(d, w[0], w[1], w[2]);
			PointType const g = Deck_Point(d, w[0], 0.001, w[2]);
			double const al = (p.Visible ? 1.0 : 0.37) * (hud.ContactDown && pi < 2 ? .37 : 1.0);
			double const h = d.R * 0.035 * std::fabs(std::cos(t * 1.4 + pi * 4 + s));
			double const r = std::max(2.5 * px, d.R * 0.015);
			o.Line((float)p.X, (float)p.Y, (float)g.X, (float)g.Y, dev, Globe_Plumb_Rgb(nod, plumb_rgb), A8(0.34 * al));
			float const x = (float)p.X, y = (float)p.Y;
			unsigned const ink = Globe_Sat_Rgb(nod, sat_rgb);
			char const * label;
			if (pi == 3) {
				o.Frame(x - 13, y - 13, 26, 26, px, ink, A8(al));
				o.Line(x - 8, y - 8, x + 8, y + 8, px, ink, A8(al));
				o.Line(x + 8, y - 8, x - 8, y + 8, px, ink, A8(al));
				label = "UNIDENTIFIED OBJECT";
			} else if (pi == 2) {
				for (int i = 0; i < 24; ++i) {
					double const a = i * PI / 12, b = (i + 1) * PI / 12;
					auto dx = [](double v) { return (float)std::cos(v); };
					auto dy = [](double v) { return (float)std::sin(v); };
					o.Line(x + 10 * dx(a), y + 10 * dy(a), x + 10 * dx(b), y + 10 * dy(b), px, ink, A8(al));
					if (i % 6 == 0) o.Line(x + 6 * dx(a), y + 6 * dy(a), x + 16 * dx(a), y + 16 * dy(a), px, ink, A8(al));
				}
				label = "KODIAK";
			} else {
				if (h > 0.0) o.Line((float)(p.X - h), y, (float)(p.X + h), y, dev, Globe_Bar_Rgb(nod, bar_rgb), A8(al));
				float const dia[8] = {x, (float)(p.Y - r), (float)(p.X + r), y, x, (float)(p.Y + r), (float)(p.X - r), y};
				o.Polygon(dia, 4, ink, A8(al));
				if (pi == 0) label = nod ? "PHILADELPHIA" : hud.ContactDown ? "PHILADELPHIA \xC2\xB7 CONTACT DOWN" : "GDSS PHILADELPHIA";
				else if (hud.ContactDown && s != 0) continue;
				else label = nod ? "GDI RELAY" : hud.ContactDown ? "SATELLITES DOWN" : "COMSAT";
			}
			text(p.X + (pi < 2 ? 6 : 10) * px, p.Y + 2.5 * px, label, SHELL_FONT_MONO, 15.6f, Globe_Label_Rgb(nod, 0xE8F0F4), .78 * al);
		}
	}
	double ion[3];
	View_Vector(d, 0, 0, ion);
	if (ion[1] * A[1] + ion[2] * A[2] >= 0) {
		float const x = (float)(d.CX + 1.30 * d.R * ion[0]), y = (float)(d.CY - 1.30 * d.R * ion[1]);
		double const al = (ion[2] < 0 && 1.69 * (1 - ion[2] * ion[2]) < 1 ? .37 : 1.0) * (hud.ContactDown ? .37 : 1.0);
		unsigned const ink = Globe_Orbit_Rgb(0, nod, orbit_rgb);
		o.Fill(x - 6, y - 6, 12, 12, ink, A8(al));
		o.Frame(x - 11, y - 11, 22, 22, px, ink, A8(al));
		text(x + 18, y + 6, nod ? "GDI ION CANNON" : "ION CANNON", SHELL_FONT_MONO, 15.6f, Globe_Label_Rgb(nod, 0xE8F0F4), .78 * al);
	}

	// City data nodes, lit as the deck sweep passes their bearing.
	static struct {double Lat, Lon; char const * Name;} const cities[] = {
		{51, 0, "LON-01"}, {40, -74, "NYC-07"}, {30, 31, "CAI-03"}, {56, 38, "MSK-11"}, {35, 139, "TKY-04"}, {-23, -46, "SAO-09"},
		{-34, 151, "SYD-02"}, {39, 116, "BEJ-06"}, {19, -99, "MEX-05"}, {28, 77, "DEL-08"}, {-26, 28, "JNB-12"}, {64, -22, "REY-10"},
		{38, -122, "SFO-13"}, {61, -150, "ANC-14"}, {1, 104, "SIN-15"}, {-12, -77, "LIM-16"},
	};
	double const sw = Sweep_Angle(t);
	int trk = 0;
	if (MonoMix > 0.05) {
		for (int i = 0; i < (int)(sizeof(cities) / sizeof(cities[0])); i++) {
			PointType const p = Project(d, cities[i].Lat, cities[i].Lon);
			if (!p.Visible) continue;
			trk++;
			double const qx = (p.X - d.CX) / d.R, qy = -(p.Y - d.CY) / d.R, qz = std::sqrt(std::max(0.0, 1.0 - qx * qx - qy * qy));
			double const az = std::atan2(qx, -qy * A[2] + qz * A[1]);
			double const raw = sw - az, dd = std::fmod(std::fmod(raw, 2.0 * PI) + 2.0 * PI, 2.0 * PI);
			int const pass = (int)std::floor(raw / (2.0 * PI));
			double const k = std::exp(-dd * 0.85);
			o.Frame((float)p.X - 4.0f, (float)p.Y - 4.0f, 8.0f, 8.0f, px, Kc(0x74BC94, nod), A8(MonoMix * (0.3 + 0.5 * k)));
			if (k > 0.1) {
				double const a = MonoMix * std::min(1.0, k * 1.7);
				char num[32];
				std::snprintf(num, sizeof(num), "%d \xC2\xB7 %02d%%", 1000 + (int)(Hash(i * 13 + pass) * 8999), (int)(Hash(i * 7 + pass * 3) * 99));
				int const shown = (int)std::ceil(dd * 26.0);
				std::string name(cities[i].Name);
				name = name.substr(0, (size_t)std::max(0, std::min(shown, (int)name.size())));
				// The number counts characters as the preview's slice does; the middle dot is one character.
				std::string digits(num);
				int const keep = std::max(0, shown - 6);
				int chars = 0;
				size_t cut = 0;
				while (cut < digits.size() && chars < keep) {
					unsigned char const ch = (unsigned char)digits[cut];
					cut += ch >= 0xC0 ? 2 : 1;
					chars++;
				}
				digits = digits.substr(0, cut);
				text(p.X + 5 * px, p.Y + 2.5 * px, name.c_str(), SHELL_FONT_MONO, 15.2f, 0xDCE8EE, 0.72 * a);
				text(p.X + 5 * px, p.Y + 12 * px, digits.c_str(), SHELL_FONT_MONO, 15.2f, Kh(0x96C6AC, nod), 0.56 * a);
			}
		}
	}

	if (hud.Menu) {
		// Telemetry column (Gemini lines 4035-4047) at the card strip's left edge, and the readout block right-aligned to
		// the page's right edge above the limb (stage 2 proposal 1.3).
		double const tx = 736 * px, ty = 180 * px;
		for (int r = 0; r < 17; r++) {
			char line[12];
			Telemetry_Line(r, t, line);
			text(tx, ty + r * 13 * px, line, SHELL_FONT_MONO, 17.0f, Kh(0x74A88E, nod), 0.30);
		}
		double const rx = 1840 * px, ry = 150 * px;
		double const deg = std::fmod(sw / DEG, 360.0);
		char line[64];
		std::snprintf(line, sizeof(line), "SWEEP %05.1f\xC2\xB0", deg);
		text(rx, ry, line, SHELL_FONT_MONO, 17.0f, Kh(0xA8CEBA, nod), 0.58, SHELL_ALIGN_RIGHT);
		std::snprintf(line, sizeof(line), "LAT %.2f \xC2\xB7 LON %.2f", d.Lat, d.Lon);
		text(rx, ry + 13 * px, line, SHELL_FONT_MONO, 17.0f, Kh(0x74A88E, nod), 0.5, SHELL_ALIGN_RIGHT);
		std::snprintf(line, sizeof(line), "TRK %02d \xC2\xB7 LINK %.1f%%", trk, 96.0 + Hash(std::floor(t)) * 3.9);
		text(rx, ry + 26 * px, line, SHELL_FONT_MONO, 17.0f, Kh(0x74A88E, nod), 0.5, SHELL_ALIGN_RIGHT);
	}

	// Contested reticles.
	PointType hot_point = {0.0, 0.0, false};
	int hot_slot = -1;
	int rank = 0;
	for (int x = 0; x < HOLO_TERRITORIES; x++) {
		HoloTerritoryType const & ter = Terr[x];
		if (ter.Code < 3) continue;
		rank++;
		if (!ter.Placed) continue;
		PointType const p = Project(d, ter.Lat, ter.Lon);
		if (!p.Visible) continue;
		bool const hot = x == hud.Selected || x == hud.Spot;
		unsigned const lean = ter.Code == 3 ? 0x63D297 : 0x8B6EFF;
		unsigned const col = hot ? 0xF4F6F5 : MonoMix > 0.5 ? Kh(0x86B3A0, nod) : lean;
		double const r = (hot ? 11.0 + std::sin(t * 4.0) * 1.5 : 7.0) * px;
		float const w = (hot ? 1.6f : 1.2f) * px;
		o.Ellipse_Outline((float)p.X, (float)p.Y, (float)r, (float)r, w, col);
		int const dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
		for (auto const & dir : dirs) {
			o.Line((float)(p.X + dir[0] * (r + 2 * px)), (float)(p.Y + dir[1] * (r + 2 * px)), (float)(p.X + dir[0] * (r + 8 * px)), (float)(p.Y + dir[1] * (r + 8 * px)), w, col);
		}
		o.Fill((float)(p.X - 1.5 * px), (float)(p.Y - 1.5 * px), 3 * px, 3 * px, col);
		if (!hud.Menu && !hot) {
			char tag[32];
			std::snprintf(tag, sizeof(tag), "%d \xC2\xB7 %s", rank, ter.Tag.c_str());
			float const tw = o.Measure(tag, SHELL_FONT_MONO, 18.0f);
			o.Fill((float)(p.X + r + 11 * px), (float)(p.Y - 8 * px), tw + 12 * px, 16 * px, 0x050607, A8(0.82));
			o.Text((float)(p.X + r + 17 * px), (float)(p.Y - 18.0 * 0.65), tag, SHELL_FONT_MONO, 18.0f, Kh(0xBFC9C5, nod));
		}
		if (hot) {
			hot_point = p;
			hot_slot = x;
		}
	}
	o.Clear_Clip();

	// The tour's leader line from the territory in the INFO panel to the panel's edge (template.html:576),
	// from its reticle (or its centre when it is not on the front).
	if (!hud.Menu && hud.Leader >= 0 && hud.Leader < HOLO_TERRITORIES && Terr[hud.Leader].Placed) {
		PointType const p = Project(d, Terr[hud.Leader].Lat, Terr[hud.Leader].Lon);
		if (p.Visible) {
			double const ty = 1040.0;
			double const mx = std::min(2660.0, p.X + std::fabs(p.Y - ty) + 32.0);
			float const pts[6] = {(float)(p.X + 28.0), (float)(p.Y + (ty < p.Y ? -28.0 : 28.0)), (float)mx, (float)ty, 2720.0f, (float)ty};
			o.Polyline(pts, 3, px, 0xECEEF0, A8(0.75));
		}
	}

	// The tour's #tip at the cursor (template.html:168-169, 729-731).
	if (!hud.Menu && hud.Tip >= 0) {
		std::string head = hud.TipHead;
		std::string name = hud.TipName;
		for (char & ch : head) ch = (char)toupper((unsigned char)ch);
		for (char & ch : name) ch = (char)toupper((unsigned char)ch);
		float const w = std::max(o.Measure(head.c_str(), SHELL_FONT_MONO, 18.0f, 0.14f), o.Measure(name.c_str(), SHELL_FONT_DISPLAY, 26.0f, 0.05f)) + 48.0f + 6.0f;
		float const h = 14.0f + 18.0f * 1.25f + 8.0f + 26.0f * 1.25f + 14.0f;
		float const x = (float)std::min(2200.0, hud.TipX + 36.0);
		float const y = (float)std::min(hud.TipY + 36.0, c.Y + c.H - h);
		o.Fill(x, y, w, h, 0x050607, A8(0.92));
		o.Fill(x, y, 6.0f, h, hud.TipRgb);
		o.Text(x + 30.0f, Holo_Css_Text(y + 14.0f, 18.0f), head.c_str(), SHELL_FONT_MONO, 18.0f, 0x7F8D89, SHELL_ALIGN_LEFT, 0.14f);
		o.Text(x + 30.0f, Holo_Css_Text(y + 14.0f + 18.0f * 1.25f + 8.0f, 26.0f), name.c_str(), SHELL_FONT_DISPLAY, 26.0f, 0xF4F6F5, SHELL_ALIGN_LEFT, 0.05f);
	}

	// The menu's spot callout (template.html:577-580).
	if (hud.Menu && hot_slot >= 0 && hot_slot == hud.Spot) {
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
		o.Fill((float)bx, (float)(ly - 22 * px), 3 * px, 44 * px, ter.Code == 3 ? 0x63D297 : 0x8B6EFF);
		text(bx + 14 * px, ly - 9 * px + 18.0 * 0.35, a.c_str(), SHELL_FONT_MONO, 18.0f, 0x7F8D89, 1.0);
		text(bx + 14 * px, ly + 9 * px + 26.0 * 0.35, b.c_str(), SHELL_FONT_DISPLAY, 26.0f, 0xF4F6F5, 1.0);
	}

	o.Sync();
	GpuShell_Upload(HOLO_HUD, o.Get_Pixels(), o.Get_Width(), o.Get_Height());
	HoloDrawType draw;
	draw.Kind = HOLO_DRAW_TEXTURE;
	draw.Layer = HOLO_HUD;
	draw.Rect = area;
	Add_Draw(draw);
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
	bool PagesB = false;
	bool PagesC = false;
	bool PagesR = false;
	bool AchBadges = false;
	bool Hdr = false;
	bool Options = false;
	bool Open = false;
	bool Match = false;
	bool Briefing = false;
	bool Globe = false;
	bool World = false;
	bool WorldBattle = false;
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
		shot.PagesB = _stricmp(buffer, "p2b") == 0;
		shot.PagesC = _stricmp(buffer, "p2c") == 0;
		shot.PagesR = _stricmp(buffer, "p2r") == 0;
		shot.AchBadges = _stricmp(buffer, "ach") == 0;
		shot.Hdr = _stricmp(buffer, "hdr") == 0;
		shot.Options = _stricmp(buffer, "options") == 0;
		shot.Open = _stricmp(buffer, "unbox") == 0;
		shot.Match = _stricmp(buffer, "p2cmatch") == 0;
		shot.Globe = _stricmp(buffer, "s3001g") == 0;
		shot.World = _stricmp(buffer, "w3300") == 0;
		shot.WorldBattle = _stricmp(buffer, "w3300b") == 0;
		shot.Score = _stricmp(buffer, "s3001w") == 0 ? 1 : (_stricmp(buffer, "s3001l") == 0 ? 2 : 0);
		shot.Briefing = _stricmp(buffer, "s3001") == 0 || shot.Score != 0;
	}
	return(shot);
}

}


char const * Holo_Shot_Folder(void)
{
	HoloShotType const & shot = Holo_Shot();
	return(shot.Folder.empty() ? nullptr : shot.Folder.c_str());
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


bool Holo_Shot_Open(void)
{
	return(Holo_Shot().Open);
}


bool Holo_Shot_Match(void)
{
	return(Holo_Shot().Match);
}


void Holo_Shot_Match_Tick(void)
{
	if (Holo_Shot().WorldBattle) {
		Holo_Shot_World_Battle_Tick();
		return;
	}
	if (!Holo_Shot().Match) return;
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
