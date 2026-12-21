/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// HD unit indicators (unitind.h).

#include "always.h"

#include "unitind.h"

#include "_surface.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "globals.h"
#include "goptions.h"
#include "observerzoom.h"
#include "shelldraw.h"
#include "spawner.h"
#include "surface.h"
#include "unitindlogic.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>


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


// Coordinates are tactical window pixels; callers add a half so a whole-number point is a pixel's centre.
void Stroke(float x0, float y0, float x1, float y1, float half, unsigned rgb, float alpha, float z0 = 0.0f, float z1 = 0.0f)
{
	if (alpha <= 0.0f || half <= 0.0f) return;
	Rgb const c(rgb);
	if (std::fabs(x1 - x0) + std::fabs(y1 - y0) < 0.01f) {
		x1 += 0.02f;
	}
	GpuPost_Add_Overlay_Line(x0, y0, x1, y1, half, c.R, c.G, c.B, std::min(alpha, 1.0f), GPU_WEATHER_ALPHA, z0, z1);
}


// A stroke with its dark outline under it.
void Outlined(float x0, float y0, float x1, float y1, float half, unsigned rgb, float alpha, float outline, float z0 = 0.0f, float z1 = 0.0f)
{
	Stroke(x0, y0, x1, y1, half + outline, INK_OUTLINE, alpha * 0.85f, z0, z1);
	Stroke(x0, y0, x1, y1, half, rgb, alpha, z0, z1);
}


void Outlined_Polyline(float const * xy, int count, float half, unsigned rgb, float alpha, float outline)
{
	for (int pass = 0; pass < 2; pass++) {
		for (int index = 0; index + 1 < count; index++) {
			float const h = pass == 0 ? half + outline : half;
			Stroke(xy[index * 2], xy[index * 2 + 1], xy[index * 2 + 2], xy[index * 2 + 3], h, pass == 0 ? INK_OUTLINE : rgb, pass == 0 ? alpha * 0.85f : alpha);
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
			GpuPost_Add_Overlay_Rect(left, (float)line * row, right, (float)(line + 1) * row, c.R, c.G, c.B, std::min(alpha, 1.0f));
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
	if (w < 4 || h < 4 || w > 512) {
		return false;
	}
	int const cw = std::max(fill.Get_Width(), w);
	int const ch = std::max(fill.Get_Height(), h);
	if ((fill.Get_Width() < w || fill.Get_Height() < h) && !fill.Resize(cw, ch)) {
		return false;
	}
	if ((edge.Get_Width() < w || edge.Get_Height() < h) && !edge.Resize(cw, ch)) {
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
	UnitIndLogic::Coalesce_Text_Runs(f, e, w, h, ink.R, ink.G, ink.B, dark.R, dark.G, dark.B, entry.Runs);
	return true;
}

}	// namespace


bool UnitInd_Active(void)
{
	return Options.HdUnitIndicators && GpuSprite_Skip_Cpu && CompositeSurface != NULL && GpuPost_Overlay_Available();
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
	int const rows = std::max(3, (int)std::lround(thickness * s));
	int const edge = std::max(1, (int)std::lround(0.6f * s));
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
		GpuPost_Add_Overlay_Rect((float)x0, (float)y0, (float)x1, (float)y1, c.R, c.G, c.B, std::min(alpha * level, 1.0f));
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
	float const k = std::sqrt(s);
	float const stepx = -(float)BLOCK_STEP_X, stepy = (float)BLOCK_STEP_Y;
	float const dx = 3.6f * k, dy = 1.8f * k;
	float const height = 3.0f * k;
	float const half = std::max(0.4f, 0.32f * k);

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
	float const thin = std::max(0.3f, 0.2f * k);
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

	// Pips draw in 1x tactical world space (_SceneTarget) and are magnified afterward by Submit_Tactical_Zoom,
	// so keep stock world-pixel dimensions: 2x3 for standard/Tiberium/passenger pips and compact 2x2 dots for ammo pips.
	bool const ammo = (kind >= UNITIND_PIP_AMMO);
	float const w = 2.0f;
	float const h = ammo ? 2.0f : 3.0f;
	float const sh = 1.0f;
	float const x0 = std::floor(x - w * 0.5f), x1 = x0 + w, y0 = std::floor(y - h * 0.5f), y1 = y0 + h;
	Rgb const dark(INK_OUTLINE);
	GpuPost_Add_Overlay_Rect(x0, y0, x1 + sh, y1 + sh, dark.R, dark.G, dark.B, 0.85f * level);
	Rgb const body(kind == UNITIND_PIP_EMPTY ? INK_TRACK : Pip_Mid(kind));
	GpuPost_Add_Overlay_Rect(x0, y0, x1, y1, body.R, body.G, body.B, (kind == UNITIND_PIP_EMPTY ? 0.92f : 1.0f) * level);
}


void UnitInd_Rank(Point2D const & center, int rank)
{
	if (rank == UNITIND_RANK_DUMBASS) {
		return;
	}
	float const s = UnitInd_Scale();
	float const x = (float)center.X + 0.5f, y = (float)center.Y + 0.5f;
	// Faceted two-tone metallic rank marks (FieldHUD/selection.js:24-31).
	Rgb const outline(0x090904u);
	if (rank == UNITIND_RANK_ELITE) {
		float const u = 0.40f * s;
		float const r_out = 9.0f * u;
		float const r_in = 3.97f * u;
		float const pad = std::max(0.75f, 1.5f * u);
		Rgb const body(0xEA941Au), glint(0xFFF1A6u);
		GpuPost_Add_Overlay_Star(x, y, r_out, r_in, pad, outline.R, outline.G, outline.B, 1.0f);
		GpuPost_Add_Overlay_Star(x, y, r_out, r_in, 0.0f, body.R, body.G, body.B, 1.0f);
		static float const tris[5][4] = {
			{  0.0f, -9.0f,  2.6f, -3.0f },
			{  9.0f, -2.5f,  4.1f,  1.9f },
			{  5.5f,  8.0f,  0.0f,  4.7f },
			{ -5.5f,  8.0f, -4.1f,  1.9f },
			{ -9.0f, -2.5f, -2.6f, -3.0f },
		};
		for (int i = 0; i < 5; ++i) {
			GpuPost_Add_Overlay_Quad(x, y, x + tris[i][0] * u, y + tris[i][1] * u, x + tris[i][2] * u, y + tris[i][3] * u, x, y, glint.R, glint.G, glint.B, 1.0f);
		}
		return;
	}

	float const u = 0.36f * s;
	float const half = std::max(0.65f, 1.35f * u);
	float const border[14] = {
		x - 9.0f * u, y + 1.0f * u,
		x,            y - 6.0f * u,
		x + 9.0f * u, y + 1.0f * u,
		x + 9.0f * u, y + 7.0f * u,
		x,            y,
		x - 9.0f * u, y + 7.0f * u,
		x - 9.0f * u, y + 1.0f * u,
	};
	for (int i = 0; i < 6; ++i) {
		Stroke(border[i * 2], border[i * 2 + 1], border[i * 2 + 2], border[i * 2 + 3], half, 0x090904u, 1.0f);
	}
	Rgb const body(0xAD8742u), glint(0xFFE091u);
	// Left & right folded brass wings.
	GpuPost_Add_Overlay_Quad(x - 9.0f * u, y + 1.0f * u, x, y - 6.0f * u, x, y, x - 9.0f * u, y + 7.0f * u, body.R, body.G, body.B, 1.0f);
	GpuPost_Add_Overlay_Quad(x, y - 6.0f * u, x + 9.0f * u, y + 1.0f * u, x + 9.0f * u, y + 7.0f * u, x, y, body.R, body.G, body.B, 1.0f);
	// Upper highlight glints matching selection.js.
	GpuPost_Add_Overlay_Quad(x - 9.0f * u, y + 1.0f * u, x, y - 6.0f * u, x, y, x - 9.0f * u, y + 7.0f * u, glint.R, glint.G, glint.B, 1.0f);
	GpuPost_Add_Overlay_Quad(x, y - 6.0f * u, x + 9.0f * u, y + 1.0f * u, x + 9.0f * u, y + 3.0f * u, x, y - 4.0f * u, glint.R, glint.G, glint.B, 1.0f);
}


void UnitInd_Medic(Point2D const & center, float alpha)
{
	float const s = UnitInd_Scale();
	float const x = (float)center.X + 0.5f, y = (float)center.Y + 0.5f;
	float const r = 2.4f * s;
	Stroke(x - r * 0.4f, y, x + r * 0.4f, y, r + std::max(0.75f, 0.55f * s), INK_OUTLINE, 0.85f * alpha);
	Stroke(x - r * 0.4f, y, x + r * 0.4f, y, r, INK_WHITE, alpha);
	float const arm = r * 0.62f;
	Stroke(x - arm, y, x + arm, y, std::max(0.6f, 0.38f * s), INK_RED_MID, alpha);
	Stroke(x, y - arm, x, y + arm, std::max(0.6f, 0.38f * s), INK_RED_MID, alpha);
}


// The size of one stock pixel of world art on the composite surface: the world zoom and nothing else. The stock wrench and sign are world sprites, so they follow the zoom but not the interface scale of the display height.
float World_Pixel(void)
{
	return std::max(1.0f, Camera_Zoom());
}


void UnitInd_Wrench(Point2D const & center, unsigned render_ms, bool tech)
{
	float const world = World_Pixel();
	float const s = world * 2.2f;
	float const x = (float)center.X + 0.5f, y = (float)center.Y + 0.5f;

	// The stock wrench never turns: it lies at 45 degrees, jaws to the upper right and lower left, and only its steel colour pulses.
	int const frame = UnitIndLogic::Status_Frame(render_ms);
	float const ux = 0.70710678f, uy = -0.70710678f;
	float const length = 4.1f * s;
	unsigned const lo = tech ? Mix(UnitIndLogic::Wrench_Lo(frame), INK_BLUE_MID, 0.5f) : UnitIndLogic::Wrench_Lo(frame);
	unsigned const hi = tech ? Mix(UnitIndLogic::Wrench_Hi(frame), INK_BLUE_HI, 0.5f) : UnitIndLogic::Wrench_Hi(frame);
	float const outline = std::max(0.9f, 0.7f * world);

	float const x0 = x - ux * length, y0 = y - uy * length, x1 = x + ux * length, y1 = y + uy * length;
	float arcs[2][9 * 2];
	for (int end = 0; end < 2; end++) {
		float const sign = end == 0 ? -1.0f : 1.0f;
		float const cx = x + ux * length * sign, cy = y + uy * length * sign;
		float const jaw = 1.4f * s;
		float const facing = std::atan2(uy * sign, ux * sign);
		for (int step = 0; step < 9; step++) {
			float const a = facing + (0.55f + (2.0f * PI - 1.1f) * step / 8.0f);
			arcs[end][step * 2] = cx + std::cos(a) * jaw;
			arcs[end][step * 2 + 1] = cy + std::sin(a) * jaw;
		}
	}
	Stroke(x0, y0, x1, y1, 0.62f * s + outline, INK_OUTLINE, 0.85f);
	Outlined_Polyline(arcs[0], 9, 0.45f * s, hi, 1.0f, outline);
	Outlined_Polyline(arcs[1], 9, 0.45f * s, lo, 1.0f, outline);
	Stroke(x0, y0, x1, y1, 0.62f * s, lo, 1.0f);
	Stroke(x0 - uy * 0.3f * s, y0 + ux * 0.3f * s, x1 - uy * 0.3f * s, y1 + ux * 0.3f * s, 0.27f * s, hi, 0.9f);
}


float UnitInd_World_Pixel(void)
{
	return World_Pixel();
}


// Bench only: the seven colour steps of the wrench and the sign in a row each, drawn on a dark plate at a screen point.
void UnitInd_Status_Sheet(Point2D const & origin)
{
	float const plate = 34.0f * World_Pixel();
	for (int row = 0; row < 1; row++) {
		for (int frame = 0; frame < UnitIndLogic::STATUS_FRAMES; frame++) {
			float const x = (float)origin.X + (frame + 0.5f) * plate;
			float const y = (float)origin.Y + (row + 0.5f) * plate * 1.1f;
			Rgb const dark(0x46464E);
			GpuPost_Add_Overlay_Rect(x - plate * 0.5f, y - plate * 0.5f, x + plate * 0.5f, y + plate * 0.5f, dark.R, dark.G, dark.B, 1.0f);
			Point2D const at((int)x, (int)y);
			unsigned const ms = (unsigned)frame * UnitIndLogic::STATUS_FRAME_MS;
			UnitInd_Wrench(at, ms, false);
		}
	}
}


bool UnitInd_Text(Point2D const & at, char const * text, unsigned rgb, float size, int align)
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
		int const left = (align == 1) ? at.X - entry.Width / 2 : at.X;
		int const top = at.Y + line * pitch - entry.Height / 2;
		for (UnitIndLogic::TextRun const & run : entry.Runs) {
			GpuPost_Add_Overlay_Rect((float)(left + run.X), (float)(top + run.Y), (float)(left + run.X + run.Width), (float)(top + run.Y + 1), run.R, run.G, run.B, run.A);
		}
		drew = true;
	}
	return drew;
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
