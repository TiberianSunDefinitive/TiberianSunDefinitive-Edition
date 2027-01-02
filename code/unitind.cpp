/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// HD unit indicators (unitind.h).

#ifndef OPENTS_UNITIND_TEST_ONLY
#include "always.h"

#include "unitind.h"

#include "_surface.h"
#include "accessoptions.h"
#include "gpupost.h"
#include "gpushell.h"
#include "gpusprite.h"
#include "globals.h"
#include "goptions.h"
#include "hudicons.h"
#include "object.h"
#include "observerzoom.h"
#include "fpscamera.h"
#include "shelldraw.h"
#include "spawner.h"
#include "surface.h"
#include "unitindlogic.h"
#include "vector.h"

#include <cstdio>
#include <functional>
#include <iterator>
#include <string>
#include <string_view>
#include <unordered_map>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>


namespace UnitIndRecorded {

enum class Shape : uint8_t
{
	WorldQuad,
	AnchoredQuad,
	WorldLine,
	AnchoredLine,
	Star
};

struct Primitive
{
	Shape Kind = Shape::WorldQuad;
	bool WorldScaleStroke = false;
	float R = 0.0f, G = 0.0f, B = 0.0f, A = 0.0f;
	float AnchorX = 0.0f, AnchorY = 0.0f;
	float X0 = 0.0f, Y0 = 0.0f, X1 = 0.0f, Y1 = 0.0f;
	float X2 = 0.0f, Y2 = 0.0f, X3 = 0.0f, Y3 = 0.0f;
};

inline Primitive Make_World_Quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3,
	float r, float g, float b, float a)
{
	Primitive p;
	p.Kind = Shape::WorldQuad;
	p.R = r; p.G = g; p.B = b; p.A = a;
	p.X0 = x0; p.Y0 = y0; p.X1 = x1; p.Y1 = y1;
	p.X2 = x2; p.Y2 = y2; p.X3 = x3; p.Y3 = y3;
	return p;
}

inline Primitive Make_Anchored_Quad(float ax, float ay,
	float dx0, float dy0, float dx1, float dy1, float dx2, float dy2, float dx3, float dy3,
	float r, float g, float b, float a)
{
	Primitive p;
	p.Kind = Shape::AnchoredQuad;
	p.R = r; p.G = g; p.B = b; p.A = a;
	p.AnchorX = ax; p.AnchorY = ay;
	p.X0 = dx0; p.Y0 = dy0; p.X1 = dx1; p.Y1 = dy1;
	p.X2 = dx2; p.Y2 = dy2; p.X3 = dx3; p.Y3 = dy3;
	return p;
}

inline Primitive Make_Star(float ax, float ay, float outer, float inner, float pad,
	float r, float g, float b, float a)
{
	Primitive p;
	p.Kind = Shape::Star;
	p.R = r; p.G = g; p.B = b; p.A = a;
	p.AnchorX = ax; p.AnchorY = ay;
	p.X0 = outer; p.Y0 = inner; p.X1 = pad;
	return p;
}

inline Primitive Make_World_Line(float x0, float y0, float x1, float y1, float half,
	bool world_scale_stroke, float r, float g, float b, float a, float z0 = 0.0f, float z1 = 0.0f)
{
	Primitive p;
	p.Kind = Shape::WorldLine;
	p.WorldScaleStroke = world_scale_stroke;
	p.R = r; p.G = g; p.B = b; p.A = a;
	p.X0 = x0; p.Y0 = y0; p.X1 = x1; p.Y1 = y1;
	p.X2 = half; p.Y2 = z0; p.X3 = z1;
	return p;
}

inline Primitive Make_Anchored_Line(float ax, float ay, float dx0, float dy0, float dx1, float dy1, float half,
	float r, float g, float b, float a, float z0 = 0.0f, float z1 = 0.0f)
{
	Primitive p;
	p.Kind = Shape::AnchoredLine;
	p.WorldScaleStroke = false;
	p.R = r; p.G = g; p.B = b; p.A = a;
	p.AnchorX = ax; p.AnchorY = ay;
	p.X0 = dx0; p.Y0 = dy0; p.X1 = dx1; p.Y1 = dy1;
	p.X2 = half; p.Y2 = z0; p.X3 = z1;
	return p;
}

template<typename VertexT>
inline void Project_Primitives(std::vector<Primitive> const & list,
	float ox, float oy, float zx, float zy, uint16_t depth_idx, std::vector<VertexT> & out)
{
	out.clear();
	if (list.empty() || zx <= 0.0f || zy <= 0.0f) {
		return;
	}
	float const scale = std::min(zx, zy);
	out.reserve(list.size() * 4);
	for (Primitive const & p : list) {
		auto vertex = [&](float x, float y, float u, float v, float kind, float a, float b, float c) {
			out.push_back(VertexT{ x, y, u, v, kind, a, b, c, p.R, p.G, p.B, p.A });
		};
		if (p.Kind == Shape::WorldQuad) {
			vertex(ox + p.X0 * zx, oy + p.Y0 * zy, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f);
			vertex(ox + p.X1 * zx, oy + p.Y1 * zy, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f);
			vertex(ox + p.X2 * zx, oy + p.Y2 * zy, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f);
			vertex(ox + p.X3 * zx, oy + p.Y3 * zy, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f);
		} else if (p.Kind == Shape::AnchoredQuad) {
			float const ax = ox + p.AnchorX * zx;
			float const ay = oy + p.AnchorY * zy;
			vertex(ax + p.X0, ay + p.Y0, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f);
			vertex(ax + p.X1, ay + p.Y1, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f);
			vertex(ax + p.X2, ay + p.Y2, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f);
			vertex(ax + p.X3, ay + p.Y3, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f);
		} else if (p.Kind == Shape::Star) {
			float const x = ox + p.AnchorX * zx;
			float const y = oy + p.AnchorY * zy;
			float const outer = p.X0, inner = p.Y0, pad = p.X1;
			float const h = outer + 1.15f * pad + 1.5f;
			vertex(x - h, y - h, -h, -h, 10.0f, outer, inner, pad);
			vertex(x + h, y - h,  h, -h, 10.0f, outer, inner, pad);
			vertex(x + h, y + h,  h,  h, 10.0f, outer, inner, pad);
			vertex(x - h, y + h, -h,  h, 10.0f, outer, inner, pad);
		} else {
			// Expand after projection so the edge coverage ramp remains one display pixel.
			float sx0 = 0.0f, sy0 = 0.0f, sx1 = 0.0f, sy1 = 0.0f;
			if (p.Kind == Shape::AnchoredLine) {
				float const ax = ox + p.AnchorX * zx;
				float const ay = oy + p.AnchorY * zy;
				sx0 = ax + p.X0;
				sy0 = ay + p.Y0;
				sx1 = ax + p.X1;
				sy1 = ay + p.Y1;
			} else {
				sx0 = ox + p.X0 * zx;
				sy0 = oy + p.Y0 * zy;
				sx1 = ox + p.X1 * zx;
				sy1 = oy + p.Y1 * zy;
			}
			float const dx = sx1 - sx0;
			float const dy = sy1 - sy0;
			float const len = std::sqrt(dx * dx + dy * dy);
			if (len < 0.001f) continue;
			float const ux = dx / len, uy = dy / len;
			float const half = p.WorldScaleStroke ? (p.X2 * scale) : p.X2;
			float const across = half + 1.0f;
			float const z0 = p.Y2, z1 = p.X3;
			bool const test = depth_idx != 0xffff && z0 > 0.0f && z1 > 0.0f;
			auto line = [&](float along, float side) {
				float const z = z0 + (z1 - z0) * along / len;
				float const depth_value = test ? std::clamp((z + 0.25f) / 65535.0f, 1.0f / 65535.0f, 1.0f) : 1.0f;
				vertex(sx0 + along * ux - side * uy, sy0 + along * uy + side * ux, side,
					(along + 0.5f) / (len + 2.0f), test ? 5.0f : 0.0f, half, len + 2.0f, depth_value);
			};
			line(-1.5f, across);
			line(-1.5f, -across);
			line(len + 1.5f, -across);
			line(len + 1.5f, across);
		}
	}
}

}	// namespace UnitIndRecorded

#ifndef OPENTS_UNITIND_TEST_ONLY

namespace {

float const PI = 3.14159265f;

unsigned const INK_OUTLINE = SHELL_BLACK;
unsigned const INK_TRACK = SHELL_PANEL2;
unsigned const INK_SILVER_HI = SHELL_WHITE;
unsigned const INK_SILVER_LO = SHELL_MUTED;
unsigned const INK_GREEN_HI = SHELL_GREEN;
unsigned const INK_GREEN_MID = SHELL_GREEN;
unsigned const INK_GOLD_HI = SHELL_AMBER;
unsigned const INK_GOLD_MID = SHELL_AMBER;
unsigned const INK_RED_HI = SHELL_RED;
unsigned const INK_RED_MID = SHELL_RED;
unsigned const INK_BLUE_HI = SHELL_BLUE;
unsigned const INK_BLUE_MID = SHELL_BLUE;
unsigned const INK_WHITE = SHELL_WHITE;

struct Rgb
{
	float R, G, B;
	explicit Rgb(unsigned rgb) : R(((rgb >> 16) & 255) / 255.0f), G(((rgb >> 8) & 255) / 255.0f), B((rgb & 255) / 255.0f) {}
};


bool _Zoomed = false;
std::vector<UnitIndRecorded::Primitive> _Indicators;


void Indicator_Quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3,
	float r, float g, float b, float a)
{
	if (_Zoomed) {
		_Indicators.push_back(UnitIndRecorded::Make_World_Quad(x0, y0, x1, y1, x2, y2, x3, y3, r, g, b, a));
	} else {
		GpuPost_Add_Overlay_Quad(x0, y0, x1, y1, x2, y2, x3, y3, r, g, b, a);
	}
}


void Indicator_Rect(float x0, float y0, float x1, float y1, float r, float g, float b, float a)
{
	if (x1 <= x0 || y1 <= y0 || a <= 0.0f) return;
	Indicator_Quad(x0, y0, x1, y0, x1, y1, x0, y1, r, g, b, a);
}


void Anchored_Quad(float ax, float ay,
	float dx0, float dy0, float dx1, float dy1, float dx2, float dy2, float dx3, float dy3,
	float r, float g, float b, float a)
{
	if (_Zoomed) {
		_Indicators.push_back(UnitIndRecorded::Make_Anchored_Quad(ax, ay, dx0, dy0, dx1, dy1, dx2, dy2, dx3, dy3, r, g, b, a));
	} else {
		GpuPost_Add_Overlay_Quad(ax + dx0, ay + dy0, ax + dx1, ay + dy1, ax + dx2, ay + dy2, ax + dx3, ay + dy3, r, g, b, a);
	}
}


void Anchored_Rect(float ax, float ay, float dx0, float dy0, float dx1, float dy1, float r, float g, float b, float a)
{
	if (dx1 <= dx0 || dy1 <= dy0 || a <= 0.0f) return;
	Anchored_Quad(ax, ay, dx0, dy0, dx1, dy0, dx1, dy1, dx0, dy1, r, g, b, a);
}


void Indicator_Star(float x, float y, float outer, float inner, float pad, float r, float g, float b, float a)
{
	if (_Zoomed) {
		_Indicators.push_back(UnitIndRecorded::Make_Star(x, y, outer, inner, pad, r, g, b, a));
	} else {
		GpuPost_Add_Overlay_Star(x, y, outer, inner, pad, r, g, b, a);
	}
}


// Coordinates are tactical window pixels; callers add a half so a whole-number point is a pixel's centre.
void Stroke(float x0, float y0, float x1, float y1, float half, unsigned rgb, float alpha,
	float z0 = 0.0f, float z1 = 0.0f, bool world_scale_stroke = false)
{
	if (alpha <= 0.0f || half <= 0.0f) return;
	Rgb const c(rgb);
	if (std::fabs(x1 - x0) + std::fabs(y1 - y0) < 0.01f) {
		x1 += 0.02f;
	}
	if (_Zoomed) {
		_Indicators.push_back(UnitIndRecorded::Make_World_Line(x0, y0, x1, y1, half, world_scale_stroke, c.R, c.G, c.B, std::min(alpha, 1.0f), z0, z1));
	} else {
		GpuPost_Add_Overlay_Line(x0, y0, x1, y1, half, c.R, c.G, c.B, std::min(alpha, 1.0f), GPU_WEATHER_ALPHA, z0, z1);
	}
}


// World-anchored display-pixel stroke: anchor (ax, ay) scales with world zoom while (dx0, dy0)..(dx1, dy1) and half stay in display pixels.
void Anchored_Stroke(float ax, float ay, float dx0, float dy0, float dx1, float dy1, float half, unsigned rgb, float alpha)
{
	if (alpha <= 0.0f || half <= 0.0f) return;
	Rgb const c(rgb);
	if (std::fabs(dx1 - dx0) + std::fabs(dy1 - dy0) < 0.01f) {
		dx1 += 0.02f;
	}
	if (_Zoomed) {
		_Indicators.push_back(UnitIndRecorded::Make_Anchored_Line(ax, ay, dx0, dy0, dx1, dy1, half, c.R, c.G, c.B, std::min(alpha, 1.0f)));
	} else {
		GpuPost_Add_Overlay_Line(ax + dx0, ay + dy0, ax + dx1, ay + dy1, half, c.R, c.G, c.B, std::min(alpha, 1.0f), GPU_WEATHER_ALPHA, 0.0f, 0.0f);
	}
}


// A stroke with its dark outline under it.
void Outlined(float x0, float y0, float x1, float y1, float half, unsigned rgb, float alpha, float outline,
	float z0 = 0.0f, float z1 = 0.0f, bool world_scale_stroke = false)
{
	Stroke(x0, y0, x1, y1, half + outline, INK_OUTLINE, alpha * 0.85f, z0, z1, world_scale_stroke);
	Stroke(x0, y0, x1, y1, half, rgb, alpha, z0, z1, world_scale_stroke);
}


void Outlined_Polyline(float const * xy, int count, float half, unsigned rgb, float alpha, float outline, bool world_scale_stroke = false)
{
	for (int pass = 0; pass < 2; pass++) {
		for (int index = 0; index + 1 < count; index++) {
			float const h = pass == 0 ? half + outline : half;
			Stroke(xy[index * 2], xy[index * 2 + 1], xy[index * 2 + 2], xy[index * 2 + 3], h,
				pass == 0 ? INK_OUTLINE : rgb, pass == 0 ? alpha * 0.85f : alpha, 0.0f, 0.0f, world_scale_stroke);
		}
	}
}


unsigned Pip_Hi(int kind)
{
	if (kind >= UNITIND_PIP_AMMO) {
		switch (kind - UNITIND_PIP_AMMO) {
			case 0: return 0xFFC060;
			case 1: return INK_GREEN_HI;
			case 2: return INK_BLUE_HI;
			case 3: return INK_RED_HI;
			default: return INK_WHITE;
		}
	}
	switch (kind) {
		case UNITIND_PIP_GREEN: return INK_GREEN_HI;
		case UNITIND_PIP_YELLOW: return INK_GOLD_HI;
		case UNITIND_PIP_WHITE: return INK_WHITE;
		case UNITIND_PIP_RED: return INK_RED_HI;
		case UNITIND_PIP_BLUE: return INK_BLUE_HI;
		default: return INK_TRACK;
	}
}


unsigned Pip_Mid(int kind)
{
	if (kind >= UNITIND_PIP_AMMO) {
		switch (kind - UNITIND_PIP_AMMO) {
			case 0: return SHELL_AMBER;
			case 1: return SHELL_GREEN;
			case 2: return SHELL_BLUE;
			case 3: return SHELL_RED;
			default: return SHELL_WHITE;
		}
	}
	switch (kind) {
		case UNITIND_PIP_GREEN: return SHELL_GREEN;
		case UNITIND_PIP_YELLOW: return SHELL_AMBER;
		case UNITIND_PIP_WHITE: return SHELL_WHITE;
		case UNITIND_PIP_RED: return SHELL_RED;
		case UNITIND_PIP_BLUE: return SHELL_BLUE;
		default: return SHELL_PANEL2;
	}
}


std::unordered_map<void const *, UnitIndLogic::BarState> _Bars;


// The object the indicators draw for (UnitInd_Begin_Object).
struct ObjectContext
{
	void const * Owner = nullptr;
	bool Selected = false;
	bool Hovered = false;
	bool Done = false;
	float Level = 1.0f;
};
ObjectContext _Cur;


// The opacity of the current object's bar and pips; state is its bar state if the caller has it, else looked up.
float Object_Level(void const * owner, UnitIndLogic::BarState * state)
{
	using namespace UnitIndLogic;
	if (owner == nullptr || owner != _Cur.Owner) return 1.0f;
	if (_Cur.Done) return _Cur.Level;
	if (state == nullptr) {
		auto found = _Bars.find(owner);
		if (found != _Bars.end()) state = &found->second;
	}
	_Cur.Level = state != nullptr ? Opacity_Update(*state, _Cur.Selected, _Cur.Hovered, Spawner_Render_Clock_Ms()) : Opacity_Target(_Cur.Selected, _Cur.Hovered, false);
	_Cur.Done = true;
	return _Cur.Level;
}


unsigned Shade(unsigned rgb, float k)
{
	auto channel = [&](int shift) { return (unsigned)std::clamp((float)((rgb >> shift) & 255) * k, 0.0f, 255.0f); };
	return (channel(16) << 16) | (channel(8) << 8) | channel(0);
}


unsigned Mix(unsigned from, unsigned to, float t)
{
	auto channel = [&](int shift) { return (unsigned)std::clamp((float)((from >> shift) & 255) * (1.0f - t) + (float)((to >> shift) & 255) * t, 0.0f, 255.0f); };
	return (channel(16) << 16) | (channel(8) << 8) | channel(0);
}


// Fills a convex polygon (tactical window pixels) with rows of rects, as fine as the display scale allows.
void Fill_Poly(float const * xy, int count, unsigned rgb, float alpha)
{
	if (alpha <= 0.0f || count < 3) return;
	Rgb const c(rgb);
	if (_Zoomed && count == 4) {
		Indicator_Quad(xy[0], xy[1], xy[2], xy[3], xy[4], xy[5], xy[6], xy[7], c.R, c.G, c.B, alpha);
		return;
	}
	float const row = 1.0f / std::max(1.0f, std::floor(UnitInd_Scale()));
	float y_min = xy[1], y_max = xy[1];
	for (int index = 1; index < count; index++) {
		y_min = std::min(y_min, xy[index * 2 + 1]);
		y_max = std::max(y_max, xy[index * 2 + 1]);
	}
	int const first = (int)std::floor(y_min / row);
	int const last = (int)std::ceil(y_max / row);
	for (int line = first; line < last; line++) {
		float const y = ((float)line + 0.5f) * row;
		float left = 1e30f, right = -1e30f;
		for (int index = 0; index < count; index++) {
			int const next = (index + 1) % count;
			float const y0 = xy[index * 2 + 1], y1 = xy[next * 2 + 1];
			if ((y0 <= y && y < y1) || (y1 <= y && y < y0)) {
				float const x = xy[index * 2] + (xy[next * 2] - xy[index * 2]) * (y - y0) / (y1 - y0);
				left = std::min(left, x);
				right = std::max(right, x);
			}
		}
		if (right > left) {
			Indicator_Rect(left, (float)line * row, right, (float)(line + 1) * row, c.R, c.G, c.B, std::min(alpha, 1.0f));
		}
	}
}


struct TextEntry
{
	int Width = 0;
	int Height = 0;
	std::vector<UnitIndLogic::TextRun> Runs;
};

struct TextKey
{
	unsigned Rgb;
	int Scale4;
	std::string Text;
};

struct TextKeyView
{
	unsigned Rgb;
	int Scale4;
	std::string_view Text;
};

struct TextKeyHash
{
	using is_transparent = void;
	size_t operator()(TextKeyView const & k) const noexcept
	{
		size_t h = std::hash<unsigned>{}(k.Rgb);
		h ^= std::hash<int>{}(k.Scale4) + 0x9e3779b9u + (h << 6) + (h >> 2);
		h ^= std::hash<std::string_view>{}(k.Text) + 0x9e3779b9u + (h << 6) + (h >> 2);
		return h;
	}
	size_t operator()(TextKey const & k) const noexcept
	{
		return (*this)(TextKeyView{ k.Rgb, k.Scale4, k.Text });
	}
};

struct TextKeyEq
{
	using is_transparent = void;
	bool operator()(TextKey const & a, TextKey const & b) const noexcept
	{
		return a.Rgb == b.Rgb && a.Scale4 == b.Scale4 && a.Text == b.Text;
	}
	bool operator()(TextKey const & a, TextKeyView const & b) const noexcept
	{
		return a.Rgb == b.Rgb && a.Scale4 == b.Scale4 && a.Text == b.Text;
	}
	bool operator()(TextKeyView const & a, TextKey const & b) const noexcept
	{
		return a.Rgb == b.Rgb && a.Scale4 == b.Scale4 && a.Text == b.Text;
	}
};

std::unordered_map<TextKey, TextEntry, TextKeyHash, TextKeyEq> _Texts;


ShellCanvasClass & Canvas(int index)
{
	static ShellCanvasClass * canvases[2] = { new ShellCanvasClass, new ShellCanvasClass };
	return *canvases[index];
}


bool Build_Text(TextEntry & entry, char const * text, unsigned rgb, float pixels)
{
	ShellCanvasClass & fill = Canvas(0);
	ShellCanvasClass & edge = Canvas(1);
	if (fill.Get_Width() < 64 || fill.Get_Height() < 64) {
		if (!fill.Resize(512, 128) || !edge.Resize(512, 128)) {
			return false;
		}
	}
	fill.Reset_Transform();
	float const width = fill.Measure(text, SHELL_FONT_BODY_BOLD, pixels);
	int const pad = 3 + (int)std::ceil(pixels * 0.2f);
	int const w = (int)std::ceil(width) + pad * 2;
	int const h = (int)std::ceil(pixels * 1.4f) + pad * 2;
	if (w < 4 || h < 4 || w > (_Zoomed ? 2048 : 512)) {
		return false;
	}
	int const cw = std::max(fill.Get_Width(), w);
	int const ch = std::max(fill.Get_Height(), h);
	if ((fill.Get_Width() < w || fill.Get_Height() < h) && !fill.Resize(cw, ch)) {
		return false;
	}
	if ((edge.Get_Width() != cw || edge.Get_Height() != ch) && !edge.Resize(cw, ch)) {
		return false;
	}
	fill.Reset_Transform();
	edge.Reset_Transform();
	fill.Set_Clip(0.0f, 0.0f, (float)w, (float)h);
	edge.Set_Clip(0.0f, 0.0f, (float)w, (float)h);
	fill.Clear(0x000000);
	edge.Clear(0x000000);
	float const reach = std::max(1.0f, pixels * 0.09f);
	for (int step = 0; step < 8; step++) {
		float const angle = step * PI / 4.0f;
		edge.Text((float)pad + std::cos(angle) * reach, (float)pad + std::sin(angle) * reach, text, SHELL_FONT_BODY_BOLD, pixels, 0xFFFFFF);
	}
	fill.Text((float)pad, (float)pad, text, SHELL_FONT_BODY_BOLD, pixels, 0xFFFFFF);
	fill.Sync();
	edge.Sync();
	fill.Clear_Clip();
	edge.Clear_Clip();

	Rgb const ink(rgb);
	Rgb const dark(INK_OUTLINE);
	uint32_t const * const f = fill.Get_Pixels();
	uint32_t const * const e = edge.Get_Pixels();
	entry.Width = w;
	entry.Height = h;
	UnitIndLogic::Coalesce_Text_Runs(f, e, w, h, ink.R, ink.G, ink.B, dark.R, dark.G, dark.B, entry.Runs, fill.Get_Width());
	return true;
}

unsigned const INK_STUN = 0x4CE4FFu;
unsigned const INK_SHIELD = 0xC084FCu;
unsigned const INK_LIMPET = 0xFFE046u;

std::vector<UnitIndMark> _Marks;


// The whole selection counts, on the screen or off it, so that scrolling never changes what a unit shows.
// How many units are selected, as far as it matters: the count ends where the largest kind of crowd begins.
int Selected_Mobile(void)
{
	int count = 0;
	for (int index = 0; index < CurrentObject.Count(); index++) {
		if (CurrentObject[index] != NULL && CurrentObject[index]->RTTI != RTTI_BUILDING) {
			if (UnitIndLogic::Crowd_For(++count) == UnitIndLogic::CROWD_ARMY) break;
		}
	}
	return count;
}


bool Bar_Asked(UnitIndMark const & m)
{
	return AccessOptions.HealthBars == ACCESS_BARS_ALL || (AccessOptions.HealthBars >= ACCESS_BARS_DAMAGED && m.Health < 0.95f);
}


bool Has_Load(UnitIndMark const & m)
{
	if (!m.IsLoad) return false;
	return std::any_of(std::begin(m.Parts), std::end(m.Parts), [](float part) { return part > 0.0f; });
}


void Box(float x0, float y0, float x1, float y1, unsigned rgb, float alpha)
{
	Rgb const c(rgb);
	Indicator_Rect(x0, y0, x1, y1, c.R, c.G, c.B, std::min(alpha, 1.0f));
}


// An ellipse on the ground, twice as wide as high, from the north round by the east. With a depth the bodies standing in front cover it.
void Ground_Ring(float x, float y, float rx, float half, unsigned rgb, float alpha, float depth, float share, bool dark)
{
	int const steps = rx > 26.0f ? 48 : 36;
	int const last = std::max(1, (int)std::lround((float)steps * std::clamp(share, 0.0f, 1.0f)));
	float const outline = std::max(0.75f, 0.6f * UnitInd_Scale());
	for (int pass = dark ? 0 : 1; pass < 2; pass++) {
		float px = x, py = y - rx * 0.5f;
		for (int step = 1; step <= last; step++) {
			float const angle = -0.5f * PI + 2.0f * PI * (float)step / (float)steps;
			float const nx = x + std::cos(angle) * rx, ny = y + std::sin(angle) * rx * 0.5f;
			auto code = [&](float at) { return depth > 0.0f ? std::clamp(depth + (y - at), 1.0f, 65534.0f) : 0.0f; };
			Stroke(px, py, nx, ny, pass == 0 ? half + outline : half, pass == 0 ? INK_OUTLINE : rgb, pass == 0 ? alpha * 0.7f : alpha, code(py), code(ny));
			px = nx;
			py = ny;
		}
	}
}


void Draw_Ring(UnitIndMark const & m, UnitIndLogic::CrowdType crowd)
{
	using namespace UnitIndLogic;
	float const x = (float)m.Ground.X + 0.5f, y = (float)m.Ground.Y + 0.5f;
	bool const critical = m.Health <= m.Red;
	bool const army = crowd == CROWD_ARMY;
	float const rx = m.RingX * (army ? 0.92f : 1.0f);
	float const s = UnitInd_Scale();
	float const thin = std::max(0.6f, (m.Infantry ? 0.45f : 0.55f) * s), thick = std::max(0.9f, 0.85f * s);
	if (m.Flying) {
		Stroke(x, y, (float)m.Bar.X + 0.5f, (float)m.Bar.Y + 4.0f, 0.5f, INK_WHITE, 0.35f);
	}
	if (m.Stun > 0.0f || m.Shield > 0.0f) {
		// The arc is the time left.
		Ground_Ring(x, y, rx, thick, 0x46525Eu, 1.0f, m.GroundDepth, 1.0f, true);
		Ground_Ring(x, y, rx, thick, m.Stun > 0.0f ? INK_STUN : INK_SHIELD, 1.0f, m.GroundDepth, m.Stun > 0.0f ? m.Stun : m.Shield, false);
		return;
	}
	unsigned const quiet = (army && !m.Hovered) ? Mix(INK_WHITE, 0x505A62u, 0.35f) : INK_WHITE;
	unsigned const ink = critical ? SHELL_RED : (m.Limpet ? INK_LIMPET : quiet);
	Ground_Ring(x, y, rx, (critical || m.Limpet) ? thick : thin, ink, 1.0f, m.GroundDepth, 1.0f, true);
}


// Ring and Outline: the load, crew, ammunition or charge under the bar.
void Draw_Sub_Bar(UnitIndMark const & m, float x, float y, float w, float h, float alpha)
{
	if (!Has_Load(m) && (m.IsLoad || m.SlotMax <= 0)) return;
	Box(x - 1.0f, y, x + w + 1.0f, y + h + 1.0f, INK_OUTLINE, 0.9f * alpha);
	if (m.IsLoad) {
		Box(x, y, x + w, y + h, INK_TRACK, 0.92f * alpha);
		float at = x;
		for (int index = 0; index < UnitIndMark::PARTS; index++) {
			float const to = std::min(x + w, at + w * m.Parts[index]);
			Box(at, y, to, y + h, Pip_Mid(m.Pips[index]), alpha);
			at = to;
		}
		return;
	}
	unsigned const ammo = SHELL_AMBER;
	if (m.SlotMax > UnitIndMark::SLOTS) {
		Box(x, y, x + w, y + h, INK_TRACK, 0.92f * alpha);
		Box(x, y, x + w * std::clamp((float)m.SlotCount / (float)m.SlotMax, 0.0f, 1.0f), y + h, m.IsAmmo ? ammo : Pip_Mid(m.Pips[0]), alpha);
		return;
	}
	float const cell = (w - (float)(m.SlotMax - 1)) / (float)m.SlotMax;
	for (int index = 0; index < m.SlotMax; index++) {
		float const from = x + (float)index * (cell + 1.0f);
		bool const full = index < m.SlotCount;
		Box(from, y, from + cell, y + h, !full ? INK_TRACK : (m.IsAmmo ? ammo : Pip_Mid(m.Pips[index])), full ? alpha : 0.92f * alpha);
	}
}


void Draw_Rank(float x, float y, int rank);


// A control group shows its number once, on the unit that had it before while that one is still there.
void Mark_Group_Numbers(void)
{
	static void const * holder[10] = {};
	void const * first[10] = {};
	bool kept[10] = {};
	for (UnitIndMark const & m : _Marks) {
		if (!m.Selected || m.Group < 0 || m.Group > 9) continue;
		if (first[m.Group] == nullptr) first[m.Group] = m.Owner;
		if (holder[m.Group] == m.Owner) kept[m.Group] = true;
	}
	for (int group = 0; group < 10; group++) {
		if (!kept[group]) holder[group] = first[group];
	}
	for (UnitIndMark & m : _Marks) {
		if (m.Group < 0 || m.Group > 9 || !m.Selected || holder[m.Group] != m.Owner) m.Group = -1;
	}
}


void Draw_Group_Number(UnitIndMark const & m)
{
	if (m.Group < 0) return;
	char text[4];
	std::snprintf(text, sizeof(text), "%d", m.Group);
	UnitInd_Text(m.Ground + Point2D(-(int)std::lround(m.RingX * 0.72f), (int)std::lround(m.RingX * 0.34f)), text, INK_WHITE, 9.0f, 1);
}


// Ring says selected by a thin ring on the ground, Outline by the line round the unit's own shape (Submit_Unit_Outline).
// A unit whose body is not drawn gets the ring in Outline too. Either stays white, so that colour means trouble: red critical, blue stunned, violet shielded, yellow a limpet mine.
void Draw_Ring_Marks(unsigned now, bool ring)
{
	using namespace UnitIndLogic;
	CrowdType const crowd = Crowd_For(Selected_Mobile());

	// The worst hurt last, so that its ring and bar lie on top, and the one under the pointer above all.
	std::stable_sort(_Marks.begin(), _Marks.end(), [](UnitIndMark const & a, UnitIndMark const & b) {
		if (a.Hovered != b.Hovered) return b.Hovered;
		if (a.Selected != b.Selected) return b.Selected;
		return a.Health > b.Health;
	});
	for (UnitIndMark const & m : _Marks) {
		if (m.Selected && (ring || m.Unseen)) Draw_Ring(m, crowd);
	}
	float const s = UnitInd_Scale();
	for (UnitIndMark const & m : _Marks) {
		BarState & state = Bar_Acquire(_Bars, m.Owner, now);
		Bar_Update(state, m.Health, now);
		float const alpha = Opacity_Update(state, m.Selected, m.Hovered, now);
		bool const close_up = m.Hovered || (m.Selected && crowd == CROWD_FEW);
		bool const newly_hit = state.Damaged && now - state.DamageMs < DAMAGE_FULL_MS;

		int const w = Look_Bar_Width(m.MaxStrength, m.Infantry);
		int const h = _Zoomed ? 3 : std::max(3, (int)std::lround((m.Infantry ? 2.2f : 2.6f) * s));
		float const x = (float)(m.Bar.X - w / 2), y = (float)(m.Bar.Y - (m.Infantry ? 26 : 28));
		float const right = x + (float)w, bottom = y + (float)h;
		if (m.ShowBar && (Bar_Asked(m) || Look_Shows_Bar(m.Selected, m.Hovered, newly_hit, m.Health, m.Yellow, crowd))) {
			ToneType const tone = Bar_Tone(m.Health, m.Yellow, m.Red);
			float const fill = std::max(x + 1.0f, x + std::round((float)w * std::clamp(state.Shown, 0.0f, 1.0f)));
			float const ghost = x + std::round((float)w * std::clamp(state.Ghost, 0.0f, 1.0f));
			Box(x - 1.0f, y - 1.0f, right + 1.0f, bottom + 1.0f, INK_OUTLINE, 0.88f * alpha);
			Box(fill, y, right, bottom, INK_TRACK, 0.92f * alpha);
			Box(fill, y, std::max(fill, ghost), bottom, SHELL_WHITE, 0.78f * Ghost_Alpha(state, now) * alpha);
			Box(x, y, fill, bottom, tone == TONE_GREEN ? SHELL_GREEN : (tone == TONE_YELLOW ? SHELL_AMBER : SHELL_RED), alpha);
		}
		if (close_up || m.IsLoad) {
			Draw_Sub_Bar(m, x, bottom + 1.0f, (float)w, _Zoomed ? 2.0f : std::max(2.0f, std::round(1.7f * s)), alpha);
		}
		if (m.Rank > 0) {
			Draw_Rank((float)m.Ground.X + m.RingX * 0.72f, (float)m.Ground.Y + m.RingX * 0.34f, m.Rank);
		}
		Draw_Group_Number(m);
	}
}


// Arrow: every selected unit carries one little downward point over its body; health stands on it, and a stun, a limpet
// mine or the Iron Curtain changes the point's shape. Sizes are display pixels at 1080 lines whatever the camera's
// zoom, so everything is laid out in display pixels and divided by the zoom as it is drawn.
struct ArrowPen
{
	float Zoom, S;

	void Rect(float x0, float y0, float x1, float y1, unsigned rgb, float alpha) const
	{
		if (x1 > x0 && y1 > y0 && alpha > 0.0f) Box(x0 / Zoom, y0 / Zoom, x1 / Zoom, y1 / Zoom, rgb, alpha);
	}

	// A shape in design pixels round the tip, filled a display row at a time with soft side edges.
	void Poly(float tx, float ty, float const * xy, int count, unsigned rgb) const
	{
		float lo = 1e9f, hi = -1e9f;
		for (int i = 0; i < count; i++) {
			lo = std::min(lo, ty + xy[i * 2 + 1] * S);
			hi = std::max(hi, ty + xy[i * 2 + 1] * S);
		}
		for (int row = (int)std::floor(lo); row < (int)std::ceil(hi); row++) {
			float const y = (float)row + 0.5f;
			float left = 1e9f, right = -1e9f;
			for (int i = 0; i < count; i++) {
				int const j = (i + 1) % count;
				float const x0 = tx + xy[i * 2] * S, y0 = ty + xy[i * 2 + 1] * S;
				float const x1 = tx + xy[j * 2] * S, y1 = ty + xy[j * 2 + 1] * S;
				if ((y0 <= y && y < y1) || (y1 <= y && y < y0)) {
					float const x = x0 + (x1 - x0) * (y - y0) / (y1 - y0);
					left = std::min(left, x);
					right = std::max(right, x);
				}
			}
			if (right <= left) continue;
			float const a = std::ceil(left), b = std::floor(right);
			float const r0 = (float)row, r1 = (float)(row + 1);
			if (a > b) {
				Rect(b, r0, b + 1.0f, r1, rgb, right - left);
				continue;
			}
			Rect(a, r0, b, r1, rgb, 1.0f);
			Rect(a - 1.0f, r0, a, r1, rgb, a - left);
			Rect(b, r0, b + 1.0f, r1, rgb, right - b);
		}
	}
};

unsigned const ARROW_INK = 0x070D12u;
unsigned const ARROW_IVORY = 0xF2FCFFu;
unsigned const ARROW_BLUE = 0x90C9E4u;
unsigned const ARROW_CHANNEL = 0x26343Fu;

enum ArrowShape { ARROW_NORMAL, ARROW_STUN, ARROW_LIMPET, ARROW_SHIELD };


float Arrow_Height(ArrowShape shape, bool infantry)
{
	switch (shape) {
		case ARROW_STUN: return 13.0f;
		case ARROW_LIMPET: return 10.0f;
		case ARROW_SHIELD: return 11.0f;
		default: return infantry ? 8.0f : 10.0f;
	}
}


void Draw_Arrow(ArrowPen const & pen, float tx, float ty, ArrowShape shape, bool infantry)
{
	if (shape == ARROW_STUN) {
		static float const outer[] = { -2,-13, 8,-13, 4,-8, 8,-8, -3,2, -2,-4, -7,-4 };
		static float const inner[] = { -1,-11.5f, 5,-11.5f, 1,-6.8f, 4.7f,-6.8f, -1.4f,-1, -0.2f,-5.25f, -4.6f,-5.25f };
		pen.Poly(tx, ty, outer, 7, ARROW_INK);
		pen.Poly(tx, ty, inner, 7, 0x5EEAFFu);
	} else if (shape == ARROW_LIMPET) {
		static float const outer[] = { -9,-10, 9,-10, 1,1, -1,1 };
		static float const left[] = { -6,-8.5f, -1.3f,-8.5f, -1.3f,-2.4f };
		static float const right[] = { 1.3f,-8.5f, 6,-8.5f, 1.3f,-2.4f };
		pen.Poly(tx, ty, outer, 4, ARROW_INK);
		pen.Poly(tx, ty, left, 3, 0xFF995Eu);
		pen.Poly(tx, ty, right, 3, 0xFF995Eu);
	} else if (shape == ARROW_SHIELD) {
		static float const outer[] = { -7,-11, 7,-11, 6,-4, 0,1, -6,-4 };
		static float const left[] = { -5.4f,-9.5f, 0,-9.5f, 0,-1, -4.3f,-4.6f };
		static float const right[] = { 0,-9.5f, 5.4f,-9.5f, 4.3f,-4.6f, 0,-1 };
		pen.Poly(tx, ty, outer, 5, ARROW_INK);
		pen.Poly(tx, ty, left, 4, 0xD3A0FFu);
		pen.Poly(tx, ty, right, 4, 0xA364EDu);
	} else {
		float const w = infantry ? 7.0f : 9.0f, h = infantry ? 8.0f : 10.0f;
		float const outer[] = { -w,-h, w,-h, 0,1 };
		float const left[] = { -w + 2.8f,-h + 1.3f, 0,-h + 1.3f, 0,-1.35f };
		float const right[] = { 0,-h + 1.3f, w - 2.8f,-h + 1.3f, 0,-1.35f };
		pen.Poly(tx, ty, outer, 3, ARROW_INK);
		pen.Poly(tx, ty, left, 3, ARROW_IVORY);
		pen.Poly(tx, ty, right, 3, ARROW_BLUE);
	}
}


struct ArrowMark
{
	UnitIndMark const * Unit = nullptr;
	float X = 0.0f, Tip = 0.0f;		// Display pixels.
	float BarW = 0.0f, BarH = 0.0f;	// 0 without a bar.
	float CompactW = 0.0f;
	bool Point = false, Load = false, Rank = false, Focus = false;
	ArrowShape Shape = ARROW_NORMAL;
	int Class = 0;					// 0 under the pointer, 1 critical, 2 disabled, 3 other selected, 4 not selected.
};

struct PlacedBox
{
	float X, Y, W, H;
};


PlacedBox Arrow_Box(ArrowMark const & m, float s)
{
	bool const infantry = m.Unit->Infantry;
	float const ph = m.Point ? Arrow_Height(m.Shape, infantry) * s : 0.0f;
	float half = m.Point ? (infantry && m.Shape == ARROW_NORMAL ? 7.0f : 9.0f) * s : 0.0f;
	float right = half;
	float const bottom = m.Tip + (m.Point ? 2.0f * s : 0.0f);
	float top = m.Tip - ph;
	if (m.BarW > 0.0f || m.Load || m.Rank) {
		float const width = m.BarW > 0.0f ? m.BarW : m.CompactW;
		float const fill_top = m.Tip - ph - (m.Point ? s : 2.0f * s) - m.BarH;
		top = fill_top - (m.Load ? 6.0f * s : 2.0f * s);
		half = std::max(half, width * 0.5f + 2.0f * s);
		right = half;
		if (m.Rank) {
			right = std::max(right, width * 0.5f + 16.0f * s);
			top = std::min(top, fill_top + m.BarH * 0.5f - 6.0f * s);
		}
	}
	return PlacedBox{ m.X - half, top, half + right, bottom - top };
}


void Draw_Arrow_Mark(ArrowPen const & pen, ArrowMark const & m, UnitIndLogic::BarState const & state, float alpha, unsigned now)
{
	using namespace UnitIndLogic;
	UnitIndMark const & u = *m.Unit;
	float const s = pen.S;
	float const px = std::max(1.0f, std::floor(s + 0.5f));
	float const ph = m.Point ? Arrow_Height(m.Shape, u.Infantry) * s : 0.0f;
	float const width = std::floor((m.BarW > 0.0f ? m.BarW : m.CompactW) + 0.5f);
	float const x0 = std::floor(m.X - width * 0.5f), x1 = x0 + width;
	float const y1 = std::floor(m.Tip - ph - (m.Point ? s : 2.0f * s) + 0.5f);
	float const y0 = y1 - std::max(2.0f, std::floor(m.BarH + 0.5f));
	if (m.Load) {
		float const t = m.BarW > 0.0f ? y0 : y1;
		float const ly0 = t - std::floor(5.0f * s), ly1 = t - std::floor(2.0f * s);
		pen.Rect(x0 - 2.0f * px, t - std::floor(6.0f * s), x1 + 2.0f * px, t, ARROW_INK, alpha);
		pen.Rect(x0, ly0, x1, ly1, ARROW_CHANNEL, alpha);
		if (u.IsLoad) {
			float at = x0;
			for (int i = 0; i < UnitIndMark::PARTS; i++) {
				float const to = std::min(x1, at + std::floor(width * u.Parts[i] + 0.5f));
				pen.Rect(at, ly0, to, ly1, Pip_Mid(u.Pips[i]), alpha);
				at = to;
			}
		} else {
			unsigned const rgb = u.IsAmmo ? 0xFFC151u : ARROW_BLUE;
			float const slot = (width - px * (float)(u.SlotMax - 1)) / (float)u.SlotMax;
			if (slot < 2.0f) {
				pen.Rect(x0, ly0, x0 + width * std::clamp((float)u.SlotCount / (float)u.SlotMax, 0.0f, 1.0f), ly1, rgb, alpha);
			} else {
				for (int i = 0; i < u.SlotMax; i++) {
					float const a = std::floor(x0 + (float)i * (slot + px) + 0.5f);
					float const b = std::floor(x0 + (float)i * (slot + px) + slot + 0.5f);
					if (i < u.SlotCount) pen.Rect(a, ly0, b, ly1, rgb, alpha);
					if (i + 1 < u.SlotMax) pen.Rect(b, ly0, b + px, ly1, ARROW_INK, alpha);
				}
			}
		}
	}
	if (m.BarW > 0.0f) {
		// The casing, two pixels all round with its top right and bottom left corners cut.
		pen.Rect(x0 - 2.0f * px, y0 - 2.0f * px, x1, y0 - px, ARROW_INK, alpha);
		pen.Rect(x0 - 2.0f * px, y0 - px, x1 + px, y0, ARROW_INK, alpha);
		pen.Rect(x0 - 2.0f * px, y0, x1 + 2.0f * px, y1, ARROW_INK, alpha);
		pen.Rect(x0 - px, y1, x1 + 2.0f * px, y1 + px, ARROW_INK, alpha);
		pen.Rect(x0, y1 + px, x1 + 2.0f * px, y1 + 2.0f * px, ARROW_INK, alpha);

		ToneType const tone = Bar_Tone(u.Health, u.Yellow, u.Red);
		bool const alarm = tone == TONE_RED && (u.Selected || u.Hovered);
		unsigned const rgb = tone == TONE_GREEN ? 0x4ED894u : (tone == TONE_YELLOW ? 0xFFC151u : 0xFF5951u);
		float const fill = std::clamp(std::floor(width * state.Shown + 0.5f), 2.0f, width);
		pen.Rect(x0, y0, x1, y1, alarm ? 0x69272Fu : ARROW_CHANNEL, alpha);
		pen.Rect(x0 + fill, y0, x0 + std::floor(width * state.Ghost + 0.5f), y1, 0xECEEF0u, 0.78f * Ghost_Alpha(state, now) * alpha);
		pen.Rect(x0, y0, x0 + fill, y1, rgb, alpha);
		pen.Rect(x0, y0, x0 + fill, y0 + px, Mix(rgb, 0xFFFFFFu, 0.25f), alpha);
		if (u.Hovered && !u.Selected) {
			pen.Rect(x0, y0 - px, x1, y0, ARROW_IVORY, alpha);
		}
	}
	if (m.Rank) {
		Draw_Rank((x1 + 10.0f * s) / pen.Zoom, (y0 + y1) * 0.5f / pen.Zoom, u.Rank);
	}
	if (m.Point) {
		Draw_Arrow(pen, m.X, m.Tip, m.Shape, u.Infantry);
	}
}


void Draw_Arrow_Marks(unsigned now)
{
	using namespace UnitIndLogic;
	ArrowPen pen;
	pen.Zoom = std::max(0.25f, Camera_Zoom());
	pen.S = std::clamp((float)CompositeSurface->Get_Height() / 1080.0f, 0.75f, 2.0f);
	// With the camera far out the units stand closer together, so their marks give way a little too.
	pen.S = std::max(0.7f, pen.S * std::clamp(std::sqrt(pen.Zoom / (2.0f * pen.S)), 0.7f, 1.0f));
	float const s = pen.S;
	int const selected = Selected_Mobile();
	bool const army = Crowd_For(selected) == CROWD_ARMY;

	std::vector<ArrowMark> marks;
	marks.reserve(_Marks.size());
	for (UnitIndMark const & u : _Marks) {
		BarState & state = Bar_Acquire(_Bars, u.Owner, now);
		Bar_Update(state, u.Health, now);

		ArrowMark m;
		m.Unit = &u;
		m.Focus = u.Hovered || (u.Selected && selected == 1);
		m.Point = u.Selected;
		bool const details = m.Focus || (u.Selected && Crowd_For(selected) == CROWD_FEW);
		if (u.Selected) {
			m.Shape = u.Stun > 0.0f ? ARROW_STUN : (u.Limpet ? ARROW_LIMPET : (u.Shield > 0.0f ? ARROW_SHIELD : ARROW_NORMAL));
		}
		bool const crowded = u.Selected && army && !m.Focus;
		bool const squad = u.Selected && !m.Focus && !crowded;
		bool const red = u.Health <= u.Red;
		float const w = m.Focus ? (u.Infantry ? 32.0f : 52.0f) : (squad ? (u.Infantry ? 24.0f : 40.0f) : (u.Infantry ? 20.0f : 32.0f));
		float h = m.Focus ? 5.0f : (squad ? 4.0f : (crowded ? 3.0f : 2.0f));
		if (red && (u.Selected || u.Hovered)) h = 6.0f;
		m.CompactW = (u.Infantry ? 20.0f : 32.0f) * s;

		bool bar = u.ShowBar;
		if (crowded && bar) {
			bool const newly_hit = state.Damaged && now - state.DamageMs < DAMAGE_FULL_MS;
			bar = newly_hit || Bar_Asked(u) || u.Health <= std::max(0.60f, u.Yellow) + (state.MarkBar ? 0.03f : 0.0f);
		}
		state.MarkBar = bar;
		if (bar) {
			m.BarW = w * s;
			m.BarH = h * s;
		}
		if (u.IsLoad) {
			m.Load = !crowded && Has_Load(u);
		} else if (u.SlotMax > 0) {
			m.Load = details || (squad && ((u.IsAmmo && u.Aircraft) || (u.IsCrew && u.SlotCount > 0)));
		}
		m.Rank = u.Rank > 0 && (details || !u.Selected);
		if (!m.Point && !bar && !m.Load && !m.Rank) continue;

		m.X = std::floor(((float)u.Bar.X + 0.5f) * pen.Zoom + 0.5f);
		m.Tip = std::floor(u.TipY * pen.Zoom + 0.5f);
		m.Class = u.Hovered ? 0 : (!u.Selected ? 4 : (red ? 1 : (m.Shape != ARROW_NORMAL ? 2 : 3)));
		marks.push_back(m);
	}

	std::sort(marks.begin(), marks.end(), [](ArrowMark const & a, ArrowMark const & b) {
		if (a.Class != b.Class) return a.Class < b.Class;
		if (a.Unit->Health != b.Unit->Health) return a.Unit->Health < b.Unit->Health;
		return std::less<void const *>()(a.Unit->Owner, b.Unit->Owner);
	});

	// Each mark takes the first free place near its own, giving up its extras before its place, and is not drawn over another.
	// They are kept in bands across the screen, so that in a large army a mark is held only against those at its own height.
	float const band_h = 64.0f;
	std::vector<std::vector<PlacedBox>> bands((size_t)((float)CompositeSurface->Get_Height() / band_h) + 1);
	auto const band = [&](float y) {
		return (size_t)std::clamp((int)std::floor(y / band_h), 0, (int)bands.size() - 1);
	};
	auto const fits = [&](PlacedBox const & b) {
		for (size_t at = band(b.Y - 2.0f); at <= band(b.Y + b.H + 2.0f); at++) {
			if (std::any_of(bands[at].begin(), bands[at].end(), [&](PlacedBox const & p) {
				return b.X < p.X + p.W + 2.0f && b.X + b.W + 2.0f > p.X && b.Y < p.Y + p.H + 2.0f && b.Y + b.H + 2.0f > p.Y;
			})) return false;
		}
		return true;
	};
	auto const place = [&](PlacedBox const & b) {
		for (size_t at = band(b.Y); at <= band(b.Y + b.H); at++) bands[at].push_back(b);
	};
	for (ArrowMark const & wanted : marks) {
		UnitIndMark const & u = *wanted.Unit;
		BarState & state = Bar_Acquire(_Bars, u.Owner, now);
		float const alpha = Opacity_Update(state, u.Selected, u.Hovered, now);
		float const steps[6] = { state.MarkDy, 0.0f, -4.0f, 4.0f, -8.0f, 8.0f };
		bool done = false;
		for (int less = 0; less < 5 && !done; less++) {
			ArrowMark m = wanted;
			if (less >= 1) m.Rank = false;
			if (less >= 2) m.Load = false;
			if (less >= 3 && m.BarW > 0.0f) m.BarW = std::min(m.BarW, m.CompactW);
			if (less >= 4) {
				if (!m.Point || u.Health <= u.Red) break;
				m.BarW = m.BarH = 0.0f;
			}
			if (!m.Point && m.BarW <= 0.0f && !m.Load && !m.Rank) break;
			for (float const step : steps) {
				m.Tip = wanted.Tip + step * s;
				PlacedBox const box = Arrow_Box(m, s);
				if (!fits(box)) continue;
				place(box);
				state.MarkDy = step;
				Draw_Arrow_Mark(pen, m, state, alpha, now);
				done = true;
				break;
			}
		}
		if (!done && wanted.Point) {
			// No room at all: a selected unit still keeps its bare point, in its own place.
			ArrowMark m = wanted;
			m.Rank = m.Load = false;
			m.BarW = m.BarH = 0.0f;
			place(Arrow_Box(m, s));
			state.MarkDy = 0.0f;
			Draw_Arrow_Mark(pen, m, state, alpha, now);
		}
	}
	for (UnitIndMark const & u : _Marks) {
		Draw_Group_Number(u);
	}
}

}	// namespace


void UnitInd_Begin_Zoomed(bool enabled)
{
	_Indicators.clear();
	_Marks.clear();
	_Zoomed = enabled && GpuShell_Indicators_Ready();
}


bool UnitInd_Is_Zoomed(void)
{
	return _Zoomed;
}


void UnitInd_Submit_Zoomed(uint16_t view, float src_x, float src_y, float zx, float zy,
	int world_x, int world_y, int world_w, int world_h, int dst_x, int dst_y, int dst_w, int dst_h, uint16_t depth_idx)
{
	if (!_Zoomed || _Indicators.empty() || zx <= 0 || zy <= 0 || dst_w <= 0 || dst_h <= 0) return;
	float const ox = dst_x + (world_x - src_x) * zx;
	float const oy = dst_y + (world_y - src_y) * zy;
	float const depth[4] = {ox, oy, world_w > 0 ? 1.0f / (world_w * zx) : 0.0f, world_h > 0 ? 1.0f / (world_h * zy) : 0.0f};
	static std::vector<GpuWeatherVertex> vertices;
	UnitIndRecorded::Project_Primitives(_Indicators, ox, oy, zx, zy, depth_idx, vertices);
	if (vertices.empty()) return;
	int const x = std::max(0, dst_x), y = std::max(0, dst_y);
	GpuShell_Submit_Indicators(view, vertices.data(), (int)(vertices.size() / 4), x, y,
		dst_x + dst_w - x, dst_y + dst_h - y, depth_idx, depth);
}


bool UnitInd_Active(void)
{
	return !FpsCamera::Active() && Options.HdUnitIndicators && GpuSprite_Skip_Cpu && CompositeSurface != NULL && GpuPost_Overlay_Available();
}


int UnitInd_Look(void)
{
	return UnitInd_Active() ? std::clamp(Options.UnitIndicatorStyle, 0, UnitIndLogic::LOOK_COUNT - 1) : UnitIndLogic::LOOK_CLASSIC;
}


bool UnitInd_Close_Up(bool selected, bool hovered)
{
	return hovered || (selected && UnitIndLogic::Crowd_For(Selected_Mobile()) == UnitIndLogic::CROWD_FEW);
}


bool UnitInd_Outline_Colour(float health, float red, bool stunned, bool shielded, bool limpet, unsigned & rgb)
{
	if (UnitInd_Look() != UnitIndLogic::LOOK_OUTLINE) return false;
	rgb = stunned ? INK_STUN : (shielded ? INK_SHIELD : (health <= red ? SHELL_RED : (limpet ? INK_LIMPET : INK_WHITE)));
	return true;
}


void UnitInd_Add_Mark(UnitIndMark const & mark)
{
	_Marks.push_back(mark);
	if (mark.Selected && GpuSprite_Select_Overflow()) _Marks.back().Unseen = true;
}


void UnitInd_Flush_Marks(void)
{
	if (_Marks.empty()) return;
	int const look = UnitInd_Look();
	unsigned const now = Spawner_Render_Clock_Ms();
	Mark_Group_Numbers();
	if (look == UnitIndLogic::LOOK_ARROW) {
		Draw_Arrow_Marks(now);
	} else if (look != UnitIndLogic::LOOK_CLASSIC) {
		Draw_Ring_Marks(now, look == UnitIndLogic::LOOK_RING);
	}
	_Marks.clear();
}


float UnitInd_Scale(void)
{
	return UnitIndLogic::Scale_For_Height(CompositeSurface != NULL ? CompositeSurface->Get_Height() : 1080);
}


void UnitInd_Health_Bar(void const * owner, Point2D const & center, bool infantry, float ratio, float yellow, float red, float thickness)
{
	using namespace UnitIndLogic;
	float const s = UnitInd_Scale();
	unsigned const now = Spawner_Render_Clock_Ms();
	BarState & state = Bar_Acquire(_Bars, owner, now);
	Bar_Update(state, ratio, now);
	float const level = Object_Level(owner, &state);

	// Every part is a whole-pixel rectangle that does not overlap another; the outline is the outer edge of the select frame's bar box, so the bar shares the brackets' ends and top.
	int const rows = _Zoomed ? 3 : std::max(3, (int)std::lround(thickness * s));
	int const edge = _Zoomed ? 1 : std::max(1, (int)std::lround(0.6f * s));
	BarRect const outer = Unit_Bar_Rect(center.X, center.Y, infantry, rows + 2 * edge);
	int const left = outer.Left + edge, right = outer.Right - edge;
	int const top = outer.Top + edge;
	int const bottom = outer.Bottom - edge;
	if (right - left < 2) return;

	ToneType const tone = Bar_Tone(ratio, yellow, red);
	unsigned const fill = tone == TONE_GREEN ? SHELL_GREEN : (tone == TONE_YELLOW ? SHELL_AMBER : SHELL_RED);

	auto box = [&](int x0, int y0, int x1, int y1, unsigned rgb, float alpha) {
		if (x1 <= x0 || y1 <= y0) return;
		Rgb const c(rgb);
		Indicator_Rect((float)x0, (float)y0, (float)x1, (float)y1, c.R, c.G, c.B, std::min(alpha * level, 1.0f));
	};

	int const fill_end = left + (int)std::lround((float)(right - left) * std::clamp(state.Shown, 0.0f, 1.0f));
	int const fill_to = std::max(fill_end, left + 1);
	int const ghost_to = left + (int)std::lround((float)(right - left) * std::clamp(state.Ghost, 0.0f, 1.0f));
	float const ghost_a = Ghost_Alpha(state, now);
	box(left - edge, top - edge, right + edge, top, INK_OUTLINE, 0.88f);
	box(left - edge, bottom, right + edge, bottom + edge, INK_OUTLINE, 0.88f);
	box(left - edge, top, left, bottom, INK_OUTLINE, 0.88f);
	box(right, top, right + edge, bottom, INK_OUTLINE, 0.88f);
	box(fill_to, top, right, bottom, INK_TRACK, 0.92f);
	if (ghost_a > 0.0f && ghost_to > fill_to) {
		box(fill_to, top, std::min(ghost_to, right), bottom, SHELL_WHITE, 0.78f * ghost_a);
	}
	box(left, top, fill_to, bottom, fill, 1.0f);
}


void UnitInd_Begin_Object(void const * owner, bool selected, bool hovered)
{
	_Cur.Owner = owner;
	_Cur.Selected = selected;
	_Cur.Hovered = hovered;
	_Cur.Done = false;
	_Cur.Level = 1.0f;
}


void UnitInd_End_Object(void)
{
	_Cur = ObjectContext();
}


void UnitInd_Block_Bar(void const * owner, Point2D const & first, int count, float ratio, float yellow, float red)
{
	using namespace UnitIndLogic;
	if (count < 1) return;
	float const s = UnitInd_Scale();
	unsigned const now = Spawner_Render_Clock_Ms();
	BarState & state = Bar_Acquire(_Bars, owner, now);
	Bar_Update(state, ratio, now);
	float const level = Object_Level(owner, &state);

	ToneType const tone = Bar_Tone(ratio, yellow, red);
	unsigned const mid = tone == TONE_GREEN ? INK_GREEN_MID : (tone == TONE_YELLOW ? INK_GOLD_MID : INK_RED_MID);
	int const lit = Blocks_Filled(count, state.Shown);

	// One continuous slanted bar: the top face is a strip along the footprint edge (block step along it, depth across it), a side face hangs under its front edge and the lower end is closed by an end face. Thin cuts mark the blocks.
	float const sk = std::sqrt(s);
	float const k = _Zoomed ? 1.0f : sk;
	float const stepx = -(float)BLOCK_STEP_X, stepy = (float)BLOCK_STEP_Y;
	float const dx = 3.6f * k, dy = 1.8f * k;
	float const height = 3.0f * k;
	float const half = std::max(0.4f, 0.32f * sk);

	// The strip's centre line runs through the block centres, half a step back from the first one to half a step past the last.
	float const cx = (float)first.X + 0.5f - 0.6f - stepx * 0.5f;
	float const cy = (float)first.Y + 0.5f - stepy * 0.5f - height * 0.5f;
	auto along = [&](float blocks, float across, float drop, float * out) {
		out[0] = cx + stepx * blocks + dx * across;
		out[1] = cy + stepy * blocks + dy * across + drop;
	};

	auto face = [&](int from, int to, unsigned top, unsigned side) {
		if (to <= from) return;
		float q[4][2];
		along((float)from, -0.5f, 0.0f, q[0]);
		along((float)to, -0.5f, 0.0f, q[1]);
		along((float)to, 0.5f, 0.0f, q[2]);
		along((float)from, 0.5f, 0.0f, q[3]);
		float const topq[8] = { q[0][0], q[0][1], q[1][0], q[1][1], q[2][0], q[2][1], q[3][0], q[3][1] };
		float const sideq[8] = { q[3][0], q[3][1], q[2][0], q[2][1], q[2][0], q[2][1] + height, q[3][0], q[3][1] + height };
		Fill_Poly(topq, 4, top, level);
		Fill_Poly(sideq, 4, side, level);
	};

	unsigned const empty_top = SHELL_PANEL2, empty_side = SHELL_PANEL, empty_end = SHELL_PANEL2;
	int const ghost_lit = Blocks_Filled(count, state.Ghost);
	float const ghost_a = Ghost_Alpha(state, now);
	face(0, lit, mid, Shade(mid, 0.65f));
	face(lit, count, empty_top, empty_side);
	if (ghost_a > 0.0f && ghost_lit > lit) {
		float q[4][2];
		along((float)lit, -0.5f, 0.0f, q[0]);
		along((float)ghost_lit, -0.5f, 0.0f, q[1]);
		along((float)ghost_lit, 0.5f, 0.0f, q[2]);
		along((float)lit, 0.5f, 0.0f, q[3]);
		float const topq[8] = { q[0][0], q[0][1], q[1][0], q[1][1], q[2][0], q[2][1], q[3][0], q[3][1] };
		float const sideq[8] = { q[3][0], q[3][1], q[2][0], q[2][1], q[2][0], q[2][1] + height, q[3][0], q[3][1] + height };
		Fill_Poly(topq, 4, SHELL_WHITE, level * 0.78f * ghost_a);
		Fill_Poly(sideq, 4, SHELL_SOFT, level * 0.78f * ghost_a);
	}

	// The end face at the lower end of the strip.
	{
		float e[4][2];
		along((float)count, -0.5f, 0.0f, e[0]);
		along((float)count, 0.5f, 0.0f, e[1]);
		along((float)count, 0.5f, height, e[2]);
		along((float)count, -0.5f, height, e[3]);
		unsigned const end = lit >= count ? mid : empty_end;
		float const endq[8] = { e[0][0], e[0][1], e[1][0], e[1][1], e[2][0], e[2][1], e[3][0], e[3][1] };
		Fill_Poly(endq, 4, end, level);
	}

	// Outline round the hull, the edge of the end face, then thin cuts between the blocks across the top and down the side.
	float v[6][2];
	along(0.0f, -0.5f, 0.0f, v[0]);
	along((float)count, -0.5f, 0.0f, v[1]);
	along((float)count, -0.5f, height, v[2]);
	along((float)count, 0.5f, height, v[3]);
	along(0.0f, 0.5f, height, v[4]);
	along(0.0f, 0.5f, 0.0f, v[5]);
	float const rim = 0.9f * level;
	for (int edge = 0; edge < 6; edge++) {
		int const next = (edge + 1) % 6;
		Stroke(v[edge][0], v[edge][1], v[next][0], v[next][1], half, INK_OUTLINE, rim);
	}
	float inner[3][2];
	along((float)count, -0.5f, 0.0f, inner[0]);
	along((float)count, 0.5f, 0.0f, inner[1]);
	along((float)count, 0.5f, height, inner[2]);
	Stroke(inner[0][0], inner[0][1], inner[1][0], inner[1][1], half, INK_OUTLINE, rim);
	Stroke(inner[1][0], inner[1][1], inner[2][0], inner[2][1], half, INK_OUTLINE, rim);
	float const thin = std::max(0.3f, 0.2f * sk);
	for (int cut = 1; cut < count; cut++) {
		float a[2], b[2], c[2];
		along((float)cut, -0.5f, 0.0f, a);
		along((float)cut, 0.5f, 0.0f, b);
		along((float)cut, 0.5f, height, c);
		Stroke(a[0], a[1], b[0], b[1], thin, INK_OUTLINE, 0.55f * level);
		Stroke(b[0], b[1], c[0], c[1], thin, INK_OUTLINE, 0.55f * level);
	}
}


void UnitInd_Pip(Point2D const & center, int kind)
{
	float const level = Object_Level(_Cur.Owner, nullptr);
	float const x = (float)center.X, y = (float)center.Y;

	// Keep the stock spacing in tactical pixels even when the final quads draw after zoom.
	bool const ammo = (kind >= UNITIND_PIP_AMMO);
	float const w = 2.0f;
	float const h = ammo ? 2.0f : 3.0f;
	float const sh = 1.0f;
	float const x0 = std::floor(x - w * 0.5f), x1 = x0 + w, y0 = std::floor(y - h * 0.5f), y1 = y0 + h;
	Rgb const dark(INK_OUTLINE);
	Indicator_Rect(x0, y0, x1 + sh, y1 + sh, dark.R, dark.G, dark.B, 0.85f * level);
	Rgb const body(kind == UNITIND_PIP_EMPTY ? INK_TRACK : Pip_Mid(kind));
	Indicator_Rect(x0, y0, x1, y1, body.R, body.G, body.B, (kind == UNITIND_PIP_EMPTY ? 0.92f : 1.0f) * level);
}


void UnitInd_Rank(Point2D const & center, int rank)
{
	if (rank != UNITIND_RANK_DUMBASS) {
		Draw_Rank((float)center.X + 0.5f, (float)center.Y + 0.5f, rank);
	}
}


namespace {

void Draw_Rank(float x, float y, int rank)
{
	float const s = UnitInd_Scale();
	// Faceted two-tone metallic rank marks (FieldHUD/selection.js:24-31).
	Rgb const outline(0x090904u);
	if (rank == UNITIND_RANK_ELITE) {
		float const u = 0.40f * s;
		float const r_out = 9.0f * u;
		float const r_in = 3.97f * u;
		float const pad = std::max(0.75f, 1.5f * 0.40f * s);
		Rgb const body(0xEA941Au), glint(0xFFF1A6u);
		Indicator_Star(x, y, r_out, r_in, pad, outline.R, outline.G, outline.B, 1.0f);
		Indicator_Star(x, y, r_out, r_in, 0.0f, body.R, body.G, body.B, 1.0f);
		static float const tris[5][4] = {
			{  0.0f, -9.0f,  2.6f, -3.0f },
			{  9.0f, -2.5f,  4.1f,  1.9f },
			{  5.5f,  8.0f,  0.0f,  4.7f },
			{ -5.5f,  8.0f, -4.1f,  1.9f },
			{ -9.0f, -2.5f, -2.6f, -3.0f },
		};
		for (int i = 0; i < 5; ++i) {
			Anchored_Quad(x, y, 0.0f, 0.0f, tris[i][0] * u, tris[i][1] * u, tris[i][2] * u, tris[i][3] * u, 0.0f, 0.0f, glint.R, glint.G, glint.B, 1.0f);
		}
		return;
	}

	float const u = 0.36f * s;
	float const half = std::max(0.65f, 1.35f * 0.36f * s);
	float const border[14] = {
		-9.0f * u,  1.0f * u,
		 0.0f,     -6.0f * u,
		 9.0f * u,  1.0f * u,
		 9.0f * u,  7.0f * u,
		 0.0f,      0.0f,
		-9.0f * u,  7.0f * u,
		-9.0f * u,  1.0f * u,
	};
	for (int i = 0; i < 6; ++i) {
		Anchored_Stroke(x, y, border[i * 2], border[i * 2 + 1], border[i * 2 + 2], border[i * 2 + 3], half, 0x090904u, 1.0f);
	}
	Rgb const body(0xAD8742u), glint(0xFFE091u);
	// Left & right folded brass wings.
	Anchored_Quad(x, y, -9.0f * u, 1.0f * u, 0.0f, -6.0f * u, 0.0f, 0.0f, -9.0f * u, 7.0f * u, body.R, body.G, body.B, 1.0f);
	Anchored_Quad(x, y, 0.0f, -6.0f * u, 9.0f * u, 1.0f * u, 9.0f * u, 7.0f * u, 0.0f, 0.0f, body.R, body.G, body.B, 1.0f);
	// Upper highlight glints matching selection.js.
	Anchored_Quad(x, y, -9.0f * u, 1.0f * u, 0.0f, -6.0f * u, 0.0f, 0.0f, -9.0f * u, 7.0f * u, glint.R, glint.G, glint.B, 1.0f);
	Anchored_Quad(x, y, 0.0f, -6.0f * u, 9.0f * u, 1.0f * u, 9.0f * u, 3.0f * u, 0.0f, -4.0f * u, glint.R, glint.G, glint.B, 1.0f);
}

}	// namespace


void UnitInd_Medic(Point2D const & center, float alpha)
{
	float const s = UnitInd_Scale();
	float const x = (float)center.X + 0.5f, y = (float)center.Y + 0.5f;
	float const r = 2.4f * s;
	Anchored_Stroke(x, y, -r * 0.4f, 0.0f, r * 0.4f, 0.0f, r + std::max(0.75f, 0.55f * s), INK_OUTLINE, 0.85f * alpha);
	Anchored_Stroke(x, y, -r * 0.4f, 0.0f, r * 0.4f, 0.0f, r, INK_WHITE, alpha);
	float const arm = r * 0.62f;
	float const cross_half = std::max(0.6f, 0.38f * s);
	Anchored_Stroke(x, y, -arm, 0.0f, arm, 0.0f, cross_half, INK_RED_MID, alpha);
	Anchored_Stroke(x, y, 0.0f, -arm, 0.0f, arm, cross_half, INK_RED_MID, alpha);
}


void UnitInd_Talk_Bubble(Point2D const & tip, TalkType type)
{
	// Keep the tail on the speaker and rasterize the outline at the displayed size, even at full zoom.
	static TextEntry bubble;
	static TalkType last = TALK_NONE;
	float const scale = _Zoomed ? std::max(UnitInd_Scale(), std::round(Camera_Zoom() * 3.0f) * 0.25f) : UnitInd_Scale();
	int const w = int(32 * scale), h = int(24 * scale);
	if (bubble.Width != w || last != type) {
		bubble.Width = w;
		bubble.Height = h;
		last = type;
		std::vector<uint32_t> paper(w * h), border(w * h);
		auto coverage = [scale](float d) { return uint32_t(std::clamp(0.5f - d * scale, 0.0f, 1.0f) * 255.0f + 0.5f); };
		for (int row = 0; row < h; ++row) {
			for (int col = 0; col < w; ++col) {
				float const x = (col + 0.5f) / scale - 16.0f, y = (row + 0.5f) / scale - 9.0f;
				float const pill = std::hypot(std::max(0.0f, std::abs(x) - 6.0f), y) - 7.0f;
				// The three inward edges meet at (-6,5), (1,5) and (-7,11).
				float const tail = std::max({5.0f - y, (-6.0f * x - y - 31.0f) / std::sqrt(37.0f), (3.0f * x + 4.0f * y - 23.0f) / 5.0f});
				float const outline = std::min(pill, tail);
				float glyph = std::hypot(x, y - 3.7f) - 1.05f;
				if (type == TALK_EXCLAMATION) {
					glyph = std::min(glyph, std::hypot(x, y - std::clamp(y, -3.9f, 0.9f)) - 1.0f);
				} else if (type == TALK_QUESTION) {
					static constexpr float hook[][2] = {
						{-2.4f, -2.7f}, {-2.0f, -3.6f}, {-1.1f, -4.1f}, {0.0f, -4.3f}, {1.2f, -4.1f},
						{2.1f, -3.5f}, {2.4f, -2.4f}, {2.1f, -1.5f}, {0.3f, -0.1f}, {0.0f, 0.9f}
					};
					for (size_t i = 1; i < std::size(hook); ++i) {
						float const u = x - hook[i - 1][0], v = y - hook[i - 1][1];
						float const dx = hook[i][0] - hook[i - 1][0], dy = hook[i][1] - hook[i - 1][1];
						float const t = std::clamp((u * dx + v * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
						glyph = std::min(glyph, std::hypot(u - t * dx, v - t * dy) - 0.95f);
					}
				} else {
					glyph = std::hypot(std::min(std::abs(x), std::abs(std::abs(x) - 5.0f)), y) - 1.45f;
				}
				paper[row * w + col] = coverage(std::max(outline, -glyph));
				border[row * w + col] = coverage(outline - 1.1f);
			}
		}
		Rgb const fill(0xF3F5F4u), ink(0x19232Bu);
		UnitIndLogic::Coalesce_Text_Runs(paper.data(), border.data(), w, h, fill.R, fill.G, fill.B, ink.R, ink.G, ink.B, bubble.Runs);
	}
	for (UnitIndLogic::TextRun const & run : bubble.Runs) {
		float const x = run.X - 9.0f * scale, y = run.Y - 22.0f * scale;
		Anchored_Rect(float(tip.X), float(tip.Y), x, y, x + run.Width, y + 1.0f, run.R, run.G, run.B, run.A);
	}
}


// The size of one stock pixel of world art on the composite surface: the world zoom and nothing else. The stock wrench and sign are world sprites, so they follow the zoom but not the interface scale of the display height.
float World_Pixel(void)
{
	return std::max(1.0f, Camera_Zoom());
}


static float World_Draw_Scale(void)
{
	return _Zoomed ? 1.0f : World_Pixel();
}


void UnitInd_Wrench(Point2D const & center, unsigned render_ms, bool tech)
{
	float const world = World_Draw_Scale();
	float const size = 24.0f * world;
	float const scale = size / 48.0f;
	float const x0 = (float)center.X + 0.5f - 24.0f * scale;
	float const y0 = (float)center.Y + 0.5f - 24.0f * scale;

	// Crisp vector "REPAIR" wrench from hudicons.h (HudIcons[0]) with pulsing steel/tech-blue fill.
	int const frame = UnitIndLogic::Status_Frame(render_ms);
	unsigned const lo = tech ? Mix(UnitIndLogic::Wrench_Lo(frame), INK_BLUE_MID, 0.5f) : UnitIndLogic::Wrench_Lo(frame);
	unsigned const hi = tech ? Mix(UnitIndLogic::Wrench_Hi(frame), INK_BLUE_HI, 0.5f) : UnitIndLogic::Wrench_Hi(frame);
	float const outline = std::max(0.85f, 0.70f * world);

	HudIconEntry const & icon = HudIcons[0];
	HudIconElement const & elem = HudIconElements[icon.First];
	float const * const pts = HudIconPoints + elem.Start * 2;
	int const count = (int)elem.Count;
	if (count < 3 || count > 32) {
		return;
	}

	static std::vector<int> tris;
	static bool tris_ready = false;
	if (!tris_ready) {
		UnitIndLogic::Triangulate_Polygon(pts, count, tris);
		tris_ready = true;
	}

	float sx[32];
	float sy[32];
	for (int i = 0; i < count; ++i) {
		sx[i] = x0 + pts[i * 2] * scale;
		sy[i] = y0 + pts[i * 2 + 1] * scale;
	}

	// Crisp dark perimeter outline behind the filled vector wrench.
	for (int i = 0; i < count; ++i) {
		int const j = (i + 1) % count;
		Stroke(sx[i], sy[i], sx[j], sy[j], outline, INK_OUTLINE, 0.92f, 0.0f, 0.0f, true);
	}

	// Triangulated exact "REPAIR" wrench body (concave jaw preserved cleanly).
	Rgb const fill_hi(hi);
	Rgb const fill_lo(lo);
	for (size_t t = 0; t + 2 < tris.size(); t += 3) {
		int const i0 = tris[t], i1 = tris[t + 1], i2 = tris[t + 2];
		// Subtle diagonal metallic shading: jaw (upper-right) brighter, lower handle slightly shaded.
		float const avg_y = (pts[i0 * 2 + 1] + pts[i1 * 2 + 1] + pts[i2 * 2 + 1]) / 3.0f;
		float const shade = std::clamp((avg_y - 12.0f) / 28.0f, 0.0f, 1.0f) * 0.45f;
		float const r = fill_hi.R * (1.0f - shade) + fill_lo.R * shade;
		float const g = fill_hi.G * (1.0f - shade) + fill_lo.G * shade;
		float const b = fill_hi.B * (1.0f - shade) + fill_lo.B * shade;
		Indicator_Quad(sx[i0], sy[i0], sx[i1], sy[i1], sx[i2], sy[i2], sx[i2], sy[i2], r, g, b, 1.0f);
	}

	// Crisp bright rim along the top-left facet of the handle & jaw so the wrench pops over bright terrain.
	float const rim = std::max(0.35f, 0.32f * world);
	Stroke(sx[13], sy[13], sx[0], sy[0], rim, hi, 0.85f, 0.0f, 0.0f, true);
	Stroke(sx[1], sy[1], sx[2], sy[2], rim, hi, 0.85f, 0.0f, 0.0f, true);
}


float UnitInd_World_Pixel(void)
{
	return World_Pixel();
}


// Bench only: the seven colour steps of the wrench and the sign in a row each, drawn on a dark plate at a screen point.
void UnitInd_Status_Sheet(Point2D const & origin)
{
	float const plate = 34.0f * World_Draw_Scale();
	for (int row = 0; row < 1; row++) {
		for (int frame = 0; frame < UnitIndLogic::STATUS_FRAMES; frame++) {
			float const x = (float)origin.X + (frame + 0.5f) * plate;
			float const y = (float)origin.Y + (row + 0.5f) * plate * 1.1f;
			Rgb const dark(0x46464E);
			Indicator_Rect(x - plate * 0.5f, y - plate * 0.5f, x + plate * 0.5f, y + plate * 0.5f, dark.R, dark.G, dark.B, 1.0f);
			Point2D const at((int)x, (int)y);
			unsigned const ms = (unsigned)frame * UnitIndLogic::STATUS_FRAME_MS;
			UnitInd_Wrench(at, ms, false);
		}
	}
}


bool UnitInd_Text(Point2D const & at, char const * text, unsigned rgb, float size, int align,
	float offset_x, float offset_y)
{
	if (text == nullptr || *text == '\0') return false;
	float const pixels = std::max(8.0f, size * UnitInd_Scale());
	int const pitch = (int)std::ceil(pixels * 1.12f);
	int const scale4 = (int)(pixels * 4.0f);
	bool drew = false;
	int start = 0, length = 0;
	for (int line = 0; UnitIndLogic::Line_Of(text, line, start, length); line++) {
		if (length <= 0) continue;
		std::string_view const part(text + start, (size_t)length);
		auto found = _Texts.find(TextKeyView{ rgb, scale4, part });
		if (found == _Texts.end()) {
			if (_Texts.size() >= 1024) _Texts.clear();
			std::string part_str(part);
			TextEntry entry;
			if (!Build_Text(entry, part_str.c_str(), rgb, pixels)) {
				continue;
			}
			found = _Texts.emplace(TextKey{ rgb, scale4, std::move(part_str) }, std::move(entry)).first;
		}
		TextEntry const & entry = found->second;
		float const dx_left = offset_x - (align == 1 ? 0.5f * (float)entry.Width : 0.0f);
		float const dy_top = offset_y + (float)(line * pitch) - 0.5f * (float)entry.Height;
		for (UnitIndLogic::TextRun const & run : entry.Runs) {
			Anchored_Rect((float)at.X, (float)at.Y,
				dx_left + (float)run.X, dy_top + (float)run.Y,
				dx_left + (float)(run.X + run.Width), dy_top + (float)(run.Y + 1),
				run.R, run.G, run.B, run.A);
		}
		drew = true;
	}
	return drew;
}


void UnitInd_Select_Box(Point2D const & center, bool infantry, bool powerup, bool limpet)
{
	auto const box = UnitIndLogic::Unit_Bar_Rect(center.X, center.Y, infantry, infantry ? 35 : 40);
	float const s = UnitInd_Scale();
	int const bar_rows = _Zoomed ? 3 : std::max(3, (int)std::lround((infantry ? 2.2f : 2.6f) * s));
	int const bar_edge = _Zoomed ? 1 : std::max(1, (int)std::lround(0.6f * s));
	float const bar_offset = (float)std::max(4, bar_rows + 2 * bar_edge) - 0.5f;
	float const half = std::max(0.6f, 0.45f * s);
	float const outline = std::max(0.75f, 0.6f * s);
	float const arm = infantry ? 4.0f : 8.0f;
	unsigned const ink = limpet ? INK_RED_HI : (powerup ? INK_GOLD_HI : INK_WHITE);
	for (int dx : {-1, 1}) {
		for (int dy : {-1, 1}) {
			float const x = dx < 0 ? box.Left + 0.5f : box.Right - 0.5f;
			float const y = dy < 0 ? box.Top + bar_offset : box.Bottom - 0.5f;
			float const corner[] = {x - dx * arm, y, x, y, x, y - dy * 7.0f};
			Outlined_Polyline(corner, 3, half, ink, 1.0f, outline);
		}
	}
}


void UnitInd_Power_Off_Icon(Point2D const & center)
{
	// The stock sign: a long bolt behind a red ring with a bar across it, in world pixels from the ring's centre.
	static float const shape[6][2] = { { 4.8f, -15.0f }, { -4.4f, 1.6f }, { -1.2f, 0.8f }, { -5.2f, 15.0f }, { 4.4f, -2.4f }, { 1.2f, -1.6f } };
	static int const fill[4][3] = { { 0, 1, 2 }, { 0, 2, 5 }, { 5, 2, 3 }, { 5, 3, 4 } };
	// The bolt burns down and comes back in the stock frames; the ring stays as it is.
	static float const dim[UnitIndLogic::STATUS_FRAMES] = { 0.0f, 0.0f, 0.30f, 0.55f, 0.70f, 0.55f, 0.30f };
	int const RING_SIDES = 32;
	float const RING_RADIUS = 8.2f;

	float const x = center.X + 0.5f, y = center.Y + 0.5f, s = World_Draw_Scale();
	unsigned const ink = Mix(0xFFC83C, 0x7A4408, dim[UnitIndLogic::Status_Frame(Spawner_Render_Clock_Ms())]);

	float bolt[7 * 2];
	for (int i = 0; i < 7; ++i) {
		bolt[i * 2] = x + shape[i % 6][0] * s;
		bolt[i * 2 + 1] = y + shape[i % 6][1] * s;
	}
	Outlined_Polyline(bolt, 7, 0.4f * s, ink, 1.0f, 0.8f * s, true);
	Rgb const c(ink);
	for (int const (&t)[3] : fill) {
		Indicator_Quad(bolt[t[0] * 2], bolt[t[0] * 2 + 1], bolt[t[1] * 2], bolt[t[1] * 2 + 1],
			bolt[t[2] * 2], bolt[t[2] * 2 + 1], bolt[t[2] * 2], bolt[t[2] * 2 + 1], c.R, c.G, c.B, 1.0f);
	}

	float ring[(RING_SIDES + 1) * 2];
	for (int i = 0; i <= RING_SIDES; ++i) {
		float const turn = 2.0f * PI * (float)(i % RING_SIDES) / (float)RING_SIDES;
		ring[i * 2] = x + std::cos(turn) * RING_RADIUS * s;
		ring[i * 2 + 1] = y + std::sin(turn) * RING_RADIUS * s;
	}
	float const across = RING_RADIUS * 0.70710678f * s;
	Outlined(x - across, y - across, x + across, y + across, 1.1f * s, INK_RED_HI, 1.0f, 0.7f * s, 0.0f, 0.0f, true);
	Outlined_Polyline(ring, RING_SIDES + 1, 1.2f * s, INK_RED_HI, 1.0f, 0.7f * s, true);
	Stroke(x - across, y - across, x + across, y + across, 1.1f * s, INK_RED_HI, 1.0f, 0.0f, 0.0f, true);
}


void UnitInd_Repair_Wrench_Icon(Point2D const & center, bool held)
{
	UnitInd_Wrench(center, held ? 0u : Spawner_Render_Clock_Ms(), false);
}


void UnitInd_Bracket(Point2D const & a, Point2D const & b, bool dbl, unsigned rgb, float alpha, float z0, float z1)
{
	float const s = UnitInd_Scale();
	float const ax = (float)a.X + 0.5f, ay = (float)a.Y + 0.5f, bx = (float)b.X + 0.5f, by = (float)b.Y + 0.5f;
	float const half = std::max(0.6f, 0.45f * s);
	float const outline = std::max(0.75f, 0.6f * s);
	bool const depth = z0 > 0.0f && z1 > 0.0f;
	float const zm_a = depth ? (0.75f * z0 + 0.25f * z1) : 0.0f;
	Outlined(ax, ay, (3.0f * ax + bx) * 0.25f, (3.0f * ay + by) * 0.25f, half, rgb, alpha, outline, depth ? z0 : 0.0f, zm_a);
	if (dbl) {
		float const zm_b = depth ? (0.75f * z1 + 0.25f * z0) : 0.0f;
		Outlined(bx, by, (3.0f * bx + ax) * 0.25f, (3.0f * by + ay) * 0.25f, half, rgb, alpha, outline, depth ? z1 : 0.0f, zm_b);
	}
}


void UnitInd_Ground_Brackets(Point2D const (&corners)[4], unsigned rgb, float alpha, float const * depths)
{
	float const z0 = (depths != nullptr) ? depths[0] : 0.0f;
	float const z1 = (depths != nullptr) ? depths[1] : 0.0f;
	float const z2 = (depths != nullptr) ? depths[2] : 0.0f;
	float const z3 = (depths != nullptr) ? depths[3] : 0.0f;
	UnitInd_Bracket(corners[0], corners[1], true, rgb, alpha, z0, z1);
	UnitInd_Bracket(corners[0], corners[3], true, rgb, alpha, z0, z3);
	UnitInd_Bracket(corners[2], corners[1], true, rgb, alpha, z2, z1);
	UnitInd_Bracket(corners[2], corners[3], true, rgb, alpha, z2, z3);
}


void UnitInd_Line(float x0, float y0, float x1, float y1, float half_width, float r, float g, float b, float a)
{
	if (a <= 0.0f || half_width <= 0.0f) return;
	if (std::fabs(x1 - x0) + std::fabs(y1 - y0) < 0.01f) {
		x1 += 0.02f;
	}
	float const alpha = std::min(a, 1.0f);
	if (_Zoomed) {
		_Indicators.push_back(UnitIndRecorded::Make_World_Line(x0, y0, x1, y1, half_width, false, r, g, b, alpha));
	} else {
		GpuPost_Add_Overlay_Line(x0, y0, x1, y1, half_width, r, g, b, alpha, GPU_WEATHER_ALPHA);
	}
}


void UnitInd_Rect(float x0, float y0, float x1, float y1, float r, float g, float b, float a)
{
	Indicator_Rect(x0, y0, x1, y1, r, g, b, std::min(a, 1.0f));
}


void UnitInd_Anchored_Line(float ax, float ay, float dx0, float dy0, float dx1, float dy1,
	float half_width, float r, float g, float b, float a)
{
	if (a <= 0.0f || half_width <= 0.0f) return;
	if (std::fabs(dx1 - dx0) + std::fabs(dy1 - dy0) < 0.01f) {
		dx1 += 0.02f;
	}
	float const alpha = std::min(a, 1.0f);
	if (_Zoomed) {
		_Indicators.push_back(UnitIndRecorded::Make_Anchored_Line(ax, ay, dx0, dy0, dx1, dy1, half_width, r, g, b, alpha));
	} else {
		GpuPost_Add_Overlay_Line(ax + dx0, ay + dy0, ax + dx1, ay + dy1, half_width, r, g, b, alpha, GPU_WEATHER_ALPHA, 0.0f, 0.0f);
	}
}


void UnitInd_Marker(float cx, float cy, float half_size, float r, float g, float b, float a)
{
	if (a <= 0.0f || half_size <= 0.0f) return;
	float const alpha = std::min(a, 1.0f);
	Anchored_Rect(cx, cy, -half_size, -half_size, half_size, half_size, r, g, b, alpha);
}

#endif // !OPENTS_UNITIND_TEST_ONLY
