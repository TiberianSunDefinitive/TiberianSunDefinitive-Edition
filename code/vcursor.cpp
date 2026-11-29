/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Vector pointers drawn at the display's own resolution. Each one stands in for a frame
// of MOUSE.SHP, so the game keeps choosing pointers and animation steps exactly as before.

#include "always.h"

#include "vcursor.h"

#include "_surface.h"
#include "goptions.h"
#include "mouse.h"
#include "shelldraw.h"
#include "surface.h"
#include "video.h"
#include "vcursorlogic.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace Gdiplus {
	using std::min;
	using std::max;
}

#include <objidl.h>
#include <gdiplus.h>


namespace {

using Gdiplus::Color;
using Gdiplus::GraphicsPath;
using Gdiplus::LinearGradientBrush;
using Gdiplus::PointF;

float const PI = 3.14159265f;

// Pointers are drawn in the original MOUSE.SHP frame's own pixel units, centred on (32, 32),
// so each keeps the footprint of the frame it replaces.
float const DESIGN = 64.0f;

float const RING_RX = 11.5f;
float const RING_RY = 6.2f;

unsigned const CUR_BLACK      = 0x0A0E12;
unsigned const CUR_WHITE      = 0xF4F8FC;
unsigned const CUR_SILVER_HI  = 0xE6EEF6;
unsigned const CUR_SILVER_LO  = 0x7A8898;
unsigned const CUR_GREEN_HI   = 0x7CFF68;
unsigned const CUR_GREEN_MID  = 0x24D820;
unsigned const CUR_GREEN_LO   = 0x0E7410;
unsigned const CUR_RED_HI     = 0xFF6858;
unsigned const CUR_RED_MID    = 0xEC2820;
unsigned const CUR_RED_LO     = 0x8E1010;
unsigned const CUR_GOLD_HI    = 0xFFE866;
unsigned const CUR_GOLD_MID   = 0xF0AC18;
unsigned const CUR_GOLD_LO    = 0x985A08;
unsigned const CUR_BLUE_HI    = 0x78E0FF;
unsigned const CUR_BLUE_MID   = 0x2898F0;
unsigned const CUR_BLUE_LO    = 0x104C90;

Color Ink(unsigned rgb, int alpha = 255)
{
	return(Color((BYTE)std::clamp(alpha, 0, 255), (BYTE)(rgb >> 16), (BYTE)(rgb >> 8), (BYTE)rgb));
}


float Ease_In(float t)
{
	return(t * t);
}


class PainterClass
{
	public:
		PainterClass(Gdiplus::Graphics & graphics) : G(graphics) {}

		void Fill(GraphicsPath & path, unsigned rgb, int alpha = 255)
		{
			Gdiplus::SolidBrush brush(Ink(rgb, alpha));
			G.FillPath(&brush, &path);
		}

		void Fill_Grad(GraphicsPath & path, float x1, float y1, float x2, float y2, unsigned rgb_top, unsigned rgb_bot, int alpha = 255)
		{
			LinearGradientBrush brush(PointF(x1, y1), PointF(x2, y2), Ink(rgb_top, alpha), Ink(rgb_bot, alpha));
			G.FillPath(&brush, &path);
		}

		void Stroke(GraphicsPath & path, unsigned rgb, float width = 1.6f, int alpha = 255)
		{
			Gdiplus::Pen pen(Ink(rgb, alpha), width);
			pen.SetLineJoin(Gdiplus::LineJoinRound);
			pen.SetStartCap(Gdiplus::LineCapRound);
			pen.SetEndCap(Gdiplus::LineCapRound);
			G.DrawPath(&pen, &path);
		}

		void Fill_Outlined(GraphicsPath & path, float y1, float y2, unsigned hi, unsigned lo, float outline_w = 1.2f, int alpha = 255)
		{
			Stroke(path, CUR_BLACK, outline_w * 2.0f, (int)(alpha * 0.85f));
			Fill_Grad(path, 32.0f, y1, 32.0f, y2, hi, lo, alpha);
		}

		void Poly(std::initializer_list<float> xy, unsigned rgb, int alpha = 255)
		{
			std::vector<PointF> points;
			for (auto it = xy.begin(); it != xy.end(); it += 2) {
				points.push_back(PointF(it[0], it[1]));
			}
			GraphicsPath path;
			path.AddPolygon(points.data(), (int)points.size());
			Fill(path, rgb, alpha);
		}

		void Poly_Outlined(std::initializer_list<float> xy, unsigned hi, unsigned lo, float outline_w = 1.0f, int alpha = 255)
		{
			std::vector<PointF> points;
			float miny = 64.0f, maxy = 0.0f;
			for (auto it = xy.begin(); it != xy.end(); it += 2) {
				points.push_back(PointF(it[0], it[1]));
				miny = std::min(miny, it[1]);
				maxy = std::max(maxy, it[1]);
			}
			if (maxy <= miny) maxy = miny + 1.0f;
			GraphicsPath path;
			path.AddPolygon(points.data(), (int)points.size());
			Fill_Outlined(path, miny, maxy, hi, lo, outline_w, alpha);
		}

		void Lines(std::initializer_list<float> xy, unsigned rgb, float width = 1.6f, int alpha = 255)
		{
			std::vector<PointF> points;
			for (auto it = xy.begin(); it != xy.end(); it += 2) {
				points.push_back(PointF(it[0], it[1]));
			}
			GraphicsPath path;
			path.AddLines(points.data(), (int)points.size());
			Stroke(path, rgb, width, alpha);
		}

		void Lines_Outlined(std::initializer_list<float> xy, unsigned rgb, float width = 1.8f, int alpha = 255)
		{
			Lines(xy, CUR_BLACK, width + 1.6f, (int)(alpha * 0.85f));
			Lines(xy, rgb, width, alpha);
		}

		void Ring(float cx, float cy, float rx, float ry, unsigned rgb, float width = 1.6f, int alpha = 255)
		{
			GraphicsPath path;
			path.AddEllipse(cx - rx, cy - ry, rx * 2.0f, ry * 2.0f);
			Stroke(path, rgb, width, alpha);
		}

		void Ring_Outlined(float cx, float cy, float rx, float ry, unsigned rgb, float width = 1.7f, int alpha = 255)
		{
			Ring(cx, cy, rx, ry, CUR_BLACK, width + 1.5f, (int)(alpha * 0.85f));
			Ring(cx, cy, rx, ry, rgb, width, alpha);
		}

		void Square(float cx, float cy, float half, unsigned rgb, int alpha = 255)
		{
			Poly({cx - half, cy - half, cx + half, cy - half, cx + half, cy + half, cx - half, cy + half}, rgb, alpha);
		}

		void Ticks(float rx, float ry, float cy, unsigned rgb)
		{
			Square(32.0f, cy - ry - 1.2f, 1.0f, CUR_BLACK, 220);
			Square(32.0f, cy + ry + 1.2f, 1.0f, CUR_BLACK, 220);
			Square(32.0f - rx - 1.2f, cy, 1.0f, CUR_BLACK, 220);
			Square(32.0f + rx + 1.2f, cy, 1.0f, CUR_BLACK, 220);
			Square(32.0f, cy - ry - 1.2f, 0.7f, rgb);
			Square(32.0f, cy + ry + 1.2f, 0.7f, rgb);
			Square(32.0f - rx - 1.2f, cy, 0.7f, rgb);
			Square(32.0f + rx + 1.2f, cy, 0.7f, rgb);
		}

		void Diagonal_Heads(float rx, float ry, float cy, float size, float t, unsigned hi, unsigned lo, unsigned tip_hi = CUR_WHITE)
		{
			float travel = 2.4f - 3.0f * Ease_In(t);
			int alpha = (int)(135 + 120 * Ease_In(t));
			int const signs[4][2] = {{1, -1}, {-1, -1}, {1, 1}, {-1, 1}};
			for (auto const & sign : signs) {
				float dx = -sign[0] * 0.7071f;
				float dy = -sign[1] * 0.7071f;
				float px = 32.0f + sign[0] * rx - dx * travel;
				float py = cy + sign[1] * ry * 0.8f - dy * travel;
				float tipx = px + dx * size;
				float tipy = py + dy * size;
				float bx1 = px - dx * size * 0.6f - dy * size * 0.85f;
				float by1 = py - dy * size * 0.6f + dx * size * 0.85f;
				float bx2 = px - dx * size * 0.6f + dy * size * 0.85f;
				float by2 = py - dy * size * 0.6f - dx * size * 0.85f;
				Poly_Outlined({tipx, tipy, bx1, by1, bx2, by2}, hi, lo, 0.8f, alpha);
				Poly({tipx, tipy, (tipx + bx1) * 0.5f, (tipy + by1) * 0.5f, (tipx + bx2) * 0.5f, (tipy + by2) * 0.5f}, tip_hi, (int)(alpha * 0.7f));
			}
		}

		void Forbid(float scale = 1.0f)
		{
			Gdiplus::GraphicsState state = G.Save();
			G.TranslateTransform(32.0f, 32.0f);
			G.ScaleTransform(scale, scale);
			G.TranslateTransform(-32.0f, -32.0f);
			Ring(32.0f, 32.0f, 10.0f, 10.0f, CUR_BLACK, 4.2f, 230);
			Lines({25.0f, 39.0f, 39.0f, 25.0f}, CUR_BLACK, 4.2f, 230);
			Ring(32.0f, 32.0f, 10.0f, 10.0f, CUR_RED_MID, 2.5f);
			Lines({25.0f, 39.0f, 39.0f, 25.0f}, CUR_RED_MID, 2.5f);
			Ring(31.6f, 31.6f, 9.7f, 9.7f, CUR_RED_HI, 0.9f, 180);
			G.Restore(state);
		}

		void Shield(float cy_offset = 0.0f)
		{
			GraphicsPath shield;
			shield.AddLine(25.0f, 16.5f + cy_offset, 39.0f, 16.5f + cy_offset);
			shield.AddLine(39.0f, 16.5f + cy_offset, 39.0f, 24.8f + cy_offset);
			shield.AddBezier(39.0f, 24.8f + cy_offset, 39.0f, 29.8f + cy_offset, 36.6f, 33.0f + cy_offset, 32.0f, 35.5f + cy_offset);
			shield.AddBezier(32.0f, 35.5f + cy_offset, 27.4f, 33.0f + cy_offset, 25.0f, 29.8f + cy_offset, 25.0f, 24.8f + cy_offset);
			shield.CloseFigure();
			Fill_Outlined(shield, 16.5f + cy_offset, 35.5f + cy_offset, CUR_SILVER_HI, CUR_SILVER_LO, 1.1f);

			GraphicsPath inner;
			inner.AddLine(27.0f, 18.5f + cy_offset, 37.0f, 18.5f + cy_offset);
			inner.AddLine(37.0f, 18.5f + cy_offset, 37.0f, 24.5f + cy_offset);
			inner.AddBezier(37.0f, 24.5f + cy_offset, 37.0f, 28.4f + cy_offset, 35.2f, 31.0f + cy_offset, 32.0f, 33.0f + cy_offset);
			inner.AddBezier(32.0f, 33.0f + cy_offset, 28.8f, 31.0f + cy_offset, 27.0f, 28.4f + cy_offset, 27.0f, 24.5f + cy_offset);
			inner.CloseFigure();
			Fill_Grad(inner, 27.0f, 18.5f + cy_offset, 37.0f, 33.0f + cy_offset, CUR_BLUE_HI, CUR_BLUE_LO);
			Poly({32.0f, 19.5f + cy_offset, 34.8f, 24.0f + cy_offset, 32.0f, 30.5f + cy_offset, 29.2f, 24.0f + cy_offset}, CUR_GOLD_HI);
		}

		void Chevron_Down(float cy, int alpha = 255)
		{
			Poly_Outlined({24.5f, cy, 39.5f, cy, 32.0f, cy + 6.2f}, CUR_BLUE_HI, CUR_BLUE_LO, 0.9f, alpha);
			Poly({27.0f, cy + 0.8f, 37.0f, cy + 0.8f, 32.0f, cy + 4.4f}, CUR_WHITE, (int)(alpha * 0.85f));
		}

		void Chevron_Up(float cy, int alpha = 255)
		{
			Poly_Outlined({24.5f, cy, 39.5f, cy, 32.0f, cy - 6.2f}, CUR_BLUE_HI, CUR_BLUE_LO, 0.9f, alpha);
			Poly({27.0f, cy - 0.8f, 37.0f, cy - 0.8f, 32.0f, cy - 4.4f}, CUR_WHITE, (int)(alpha * 0.85f));
		}

		// The wrench is drawn upright, then leaned by lean (-1 to 1) and narrowed as it turns edge-on.
		void Wrench(unsigned hi, unsigned lo, float lean)
		{
			Gdiplus::GraphicsState state = G.Save();
			G.TranslateTransform(32.0f, 32.0f);
			G.RotateTransform(VCursorLogic::Wrench_Tilt_Degrees(lean));
			G.ScaleTransform(VCursorLogic::Wrench_Width(lean), 1.0f);
			G.RotateTransform(-45.0f);
			G.TranslateTransform(-32.0f, -32.0f);

			// Double-ended crescent wrench aligned along the diagonal, with open C-jaws at both ends.
			GraphicsPath shaft;
			shaft.AddLine(27.2f, 36.8f, 36.8f, 27.2f);
			GraphicsPath top;
			top.AddArc(35.2f, 19.2f, 8.2f, 8.2f, -12.0f, 284.0f);
			GraphicsPath bottom;
			bottom.AddArc(20.6f, 36.6f, 8.2f, 8.2f, 168.0f, 284.0f);

			Stroke(shaft, CUR_BLACK, 5.2f, 225);
			Stroke(top, CUR_BLACK, 4.4f, 225);
			Stroke(bottom, CUR_BLACK, 4.4f, 225);

			Stroke(shaft, lo, 3.2f);
			Stroke(top, hi, 2.5f);
			Stroke(bottom, lo, 2.5f);
			Lines({28.0f, 36.0f, 36.0f, 28.0f}, hi, 1.4f, 230);
			Lines({29.6f, 34.4f, 34.4f, 29.6f}, CUR_BLACK, 0.7f, 130);

			G.Restore(state);
		}

		void Waypoint(unsigned flag_hi, unsigned flag_lo, float t, bool with_base = false)
		{
			if (with_base) {
				Poly_Outlined({32.0f, 38.5f, 41.0f, 43.0f, 32.0f, 47.5f, 23.0f, 43.0f}, CUR_WHITE, CUR_SILVER_LO, 0.9f);
			} else {
				Ring_Outlined(28.0f, 42.0f, 4.5f, 2.2f, CUR_WHITE, 1.4f);
			}
			float bob = -1.2f * std::sin(t * 2.0f * PI);
			float wave = 1.6f * std::sin(t * 2.0f * PI + 0.7f);
			float px = with_base ? 32.0f : 28.0f;
			float py_bot = with_base ? 42.5f : 41.0f;
			Lines_Outlined({px, 21.0f + bob, px, py_bot}, CUR_SILVER_HI, 1.8f);
			GraphicsPath flag;
			flag.AddLine(px + 0.6f, 21.0f + bob, px + 11.0f, 24.5f + bob + wave);
			flag.AddLine(px + 11.0f, 24.5f + bob + wave, px + 0.6f, 29.0f + bob);
			flag.CloseFigure();
			Fill_Outlined(flag, 21.0f + bob, 29.0f + bob, flag_hi, flag_lo, 0.9f);
		}

		void Block_Arrow(float angle, float scale, unsigned hi, unsigned lo)
		{
			Gdiplus::GraphicsState state = G.Save();
			G.TranslateTransform(32.0f, 32.0f);
			G.RotateTransform(angle);
			G.ScaleTransform(scale, scale);
			G.TranslateTransform(-32.0f, -32.0f);
			Poly_Outlined({32.0f, 23.5f, 42.5f, 32.0f, 36.5f, 32.0f, 36.5f, 40.5f, 27.5f, 40.5f, 27.5f, 32.0f, 21.5f, 32.0f}, hi, lo, 1.1f);
			Lines({24.0f, 31.2f, 32.0f, 24.8f, 40.0f, 31.2f}, CUR_WHITE, 0.9f, 140);
			G.Restore(state);
		}

		void Trefoil(float r_outer, float r_inner, unsigned hi, unsigned lo, float pulse_scale)
		{
			Gdiplus::GraphicsState state = G.Save();
			G.TranslateTransform(32.0f, 32.0f);
			G.ScaleTransform(pulse_scale, pulse_scale);
			G.TranslateTransform(-32.0f, -32.0f);

			for (int k = 0; k < 3; k++) {
				float a0 = (k * 120.0f - 90.0f - 28.0f) * PI / 180.0f;
				float a1 = (k * 120.0f - 90.0f + 28.0f) * PI / 180.0f;
				GraphicsPath blade;
				blade.AddLine(32.0f + std::cos(a0) * r_inner, 32.0f + std::sin(a0) * r_inner,
				              32.0f + std::cos(a0) * r_outer, 32.0f + std::sin(a0) * r_outer);
				blade.AddArc(32.0f - r_outer, 32.0f - r_outer, r_outer * 2.0f, r_outer * 2.0f, k * 120.0f - 90.0f - 28.0f, 56.0f);
				blade.AddLine(32.0f + std::cos(a1) * r_outer, 32.0f + std::sin(a1) * r_outer,
				              32.0f + std::cos(a1) * r_inner, 32.0f + std::sin(a1) * r_inner);
				blade.CloseFigure();
				Fill_Outlined(blade, 32.0f - r_outer, 32.0f + r_outer, hi, lo, 0.9f);
			}
			GraphicsPath core;
			core.AddEllipse(32.0f - 2.6f, 32.0f - 2.6f, 5.2f, 5.2f);
			Fill_Outlined(core, 29.4f, 34.6f, CUR_WHITE, hi, 0.8f);
			G.Restore(state);
		}

		Gdiplus::Graphics & G;
};


void Draw_Pointer(PainterClass & paint, MouseType type, int phase, int count)
{
	float t = count > 1 ? (float)phase / count : 0.0f;
	float fast = std::fmod(t * 2.0f, 1.0f);
	float pulse = 0.5f - 0.5f * std::cos(t * 2.0f * PI);
	Gdiplus::Graphics & g = paint.G;

	switch (type) {
		case MOUSE_NORMAL:
			paint.Poly_Outlined({28.0f, 23.0f, 28.0f, 39.5f, 31.4f, 36.1f, 34.0f, 41.2f, 36.2f, 40.2f, 33.6f, 35.1f, 38.0f, 35.1f}, CUR_WHITE, CUR_SILVER_LO, 1.1f);
			paint.Lines({29.0f, 25.0f, 29.0f, 37.5f}, CUR_WHITE, 0.8f, 180);
			break;

		case MOUSE_N: case MOUSE_NE: case MOUSE_E: case MOUSE_SE:
		case MOUSE_S: case MOUSE_SW: case MOUSE_W: case MOUSE_NW:
			paint.Block_Arrow((type - MOUSE_N) * 45.0f, 1.05f, CUR_GREEN_HI, CUR_GREEN_LO);
			break;

		case MOUSE_NO_N: case MOUSE_NO_NE: case MOUSE_NO_E: case MOUSE_NO_SE:
		case MOUSE_NO_S: case MOUSE_NO_SW: case MOUSE_NO_W: case MOUSE_NO_NW:
			paint.Block_Arrow((type - MOUSE_NO_N) * 45.0f, 0.72f, CUR_GREEN_MID, CUR_GREEN_LO);
			paint.Forbid(0.95f);
			break;

		case MOUSE_SCROLL_COASTING:
			paint.Square(32.0f, 32.0f, 2.0f, CUR_BLACK);
			paint.Square(32.0f, 32.0f, 1.3f, CUR_GREEN_HI);
			break;

		case MOUSE_SCROLL_COASTING_N: case MOUSE_SCROLL_COASTING_NE: case MOUSE_SCROLL_COASTING_E: case MOUSE_SCROLL_COASTING_SE:
		case MOUSE_SCROLL_COASTING_S: case MOUSE_SCROLL_COASTING_SW: case MOUSE_SCROLL_COASTING_W: case MOUSE_SCROLL_COASTING_NW:
			paint.Block_Arrow((type - MOUSE_SCROLL_COASTING_N) * 45.0f, 0.68f, CUR_GREEN_HI, CUR_GREEN_LO);
			paint.Square(32.0f, 32.0f, 1.4f, CUR_RED_HI);
			break;

		case MOUSE_CAN_SELECT:
		{
			Gdiplus::GraphicsState state = g.Save();
			float scale = 1.0f - 0.16f * pulse;
			g.TranslateTransform(32.0f, 32.0f);
			g.ScaleTransform(scale, scale);
			g.TranslateTransform(-32.0f, -32.0f);
			paint.Lines_Outlined({20.0f, 26.0f, 20.0f, 20.0f, 26.0f, 20.0f}, CUR_GREEN_HI, 1.9f);
			paint.Lines_Outlined({38.0f, 20.0f, 44.0f, 20.0f, 44.0f, 26.0f}, CUR_GREEN_HI, 1.9f);
			paint.Lines_Outlined({44.0f, 38.0f, 44.0f, 44.0f, 38.0f, 44.0f}, CUR_GREEN_HI, 1.9f);
			paint.Lines_Outlined({26.0f, 44.0f, 20.0f, 44.0f, 20.0f, 38.0f}, CUR_GREEN_HI, 1.9f);
			g.Restore(state);
			break;
		}

		case MOUSE_CAN_MOVE:
			paint.Ring_Outlined(32.0f, 32.0f, RING_RX, RING_RY, CUR_GREEN_MID);
			paint.Ticks(RING_RX, RING_RY, 32.0f, CUR_GREEN_HI);
			paint.Diagonal_Heads(RING_RX, RING_RY, 32.0f, 4.6f, t, CUR_GREEN_HI, CUR_GREEN_LO);
			break;

		case MOUSE_CAN_ATTACK:
			paint.Ring_Outlined(32.0f, 32.0f, RING_RX, RING_RY, CUR_RED_MID);
			paint.Ticks(RING_RX, RING_RY, 32.0f, CUR_RED_HI);
			paint.Square(32.0f, 32.0f, 1.3f, CUR_GOLD_HI);
			paint.Diagonal_Heads(RING_RX, RING_RY, 32.0f, 4.2f, fast, CUR_RED_HI, CUR_RED_LO);
			break;

		case MOUSE_STAY_ATTACK:
			paint.Ring_Outlined(32.0f, 32.0f, RING_RX, 5.6f, CUR_RED_MID);
			paint.Square(32.0f, 32.0f, 1.3f, CUR_GOLD_HI);
			paint.Diagonal_Heads(RING_RX, 5.6f, 32.0f, 3.8f, fast, CUR_GOLD_HI, CUR_RED_MID);
			break;

		case MOUSE_AREA_GUARD:
			paint.Ring_Outlined(32.0f, 36.5f, RING_RX, RING_RY, CUR_GREEN_MID);
			paint.Ticks(RING_RX, RING_RY, 36.5f, CUR_GREEN_HI);
			paint.Diagonal_Heads(RING_RX, RING_RY, 36.5f, 3.8f, t, CUR_GREEN_HI, CUR_GREEN_LO);
			paint.Shield(0.0f);
			break;

		case MOUSE_ENTER:
		case MOUSE_ENTER_WAYPOINT:
		{
			paint.Ring_Outlined(32.0f, 36.5f, RING_RX, RING_RY, CUR_GREEN_MID);
			paint.Diagonal_Heads(RING_RX, RING_RY, 36.5f, 3.6f, t, CUR_GREEN_HI, CUR_GREEN_LO);
			float drop = -2.5f + 4.5f * t;
			int alpha = (int)(120 + 135 * t);
			paint.Chevron_Down(17.5f + drop, alpha);
			paint.Chevron_Down(24.0f + drop, alpha);
			paint.Chevron_Down(30.5f + drop, alpha);
			break;
		}

		case MOUSE_TOTE:
		case MOUSE_WAYPOINT_TOTE:
		{
			paint.Ring_Outlined(32.0f, 36.5f, RING_RX, RING_RY, CUR_GREEN_MID);
			paint.Diagonal_Heads(RING_RX, RING_RY, 36.5f, 3.6f, t, CUR_GREEN_HI, CUR_GREEN_LO);
			float lift = -2.5f + 4.5f * t;
			int alpha = (int)(120 + 135 * t);
			paint.Chevron_Up(37.5f - lift, alpha);
			paint.Chevron_Up(31.0f - lift, alpha);
			paint.Chevron_Up(24.5f - lift, alpha);
			break;
		}

		case MOUSE_DEPLOY:
		case MOUSE_UNDEPLOY:
		{
			paint.Poly_Outlined({32.0f, 28.5f, 36.5f, 32.0f, 32.0f, 35.5f, 27.5f, 32.0f}, CUR_WHITE, CUR_SILVER_LO, 0.9f);
			float out = (type == MOUSE_DEPLOY) ? (-1.0f + 4.2f * t) : (3.2f - 4.2f * t);
			int alpha = (int)(130 + 125 * t);
			paint.Poly_Outlined({32.0f, 22.0f - out, 36.0f, 26.0f - out, 28.0f, 26.0f - out}, CUR_WHITE, CUR_SILVER_LO, 0.8f, alpha);
			paint.Poly_Outlined({32.0f, 42.0f + out, 36.0f, 38.0f + out, 28.0f, 38.0f + out}, CUR_WHITE, CUR_SILVER_LO, 0.8f, alpha);
			paint.Poly_Outlined({20.0f - out, 32.0f, 25.0f - out, 28.5f, 25.0f - out, 35.5f}, CUR_WHITE, CUR_SILVER_LO, 0.8f, alpha);
			paint.Poly_Outlined({44.0f + out, 32.0f, 39.0f + out, 28.5f, 39.0f + out, 35.5f}, CUR_WHITE, CUR_SILVER_LO, 0.8f, alpha);
			break;
		}

		case MOUSE_SELL_BACK:
		case MOUSE_SELL_UNIT:
		{
			unsigned hi = (type == MOUSE_SELL_UNIT) ? CUR_GREEN_HI : CUR_GOLD_HI;
			unsigned lo = (type == MOUSE_SELL_UNIT) ? CUR_GREEN_LO : CUR_GOLD_LO;
			float spin = std::cos(t * 2.0f * PI);
			float sx = std::max(0.18f, std::abs(spin));
			Gdiplus::GraphicsState state = g.Save();
			g.TranslateTransform(32.0f, 32.0f);
			g.ScaleTransform(sx, 1.0f);
			g.TranslateTransform(-32.0f, -32.0f);
			GraphicsPath dollar;
			dollar.AddBezier(36.8f, 25.8f, 35.5f, 22.8f, 27.5f, 22.6f, 27.5f, 27.4f);
			dollar.AddBezier(27.5f, 27.4f, 27.5f, 31.8f, 36.5f, 31.2f, 36.5f, 36.4f);
			dollar.AddBezier(36.5f, 36.4f, 36.5f, 41.2f, 27.8f, 41.2f, 26.8f, 38.0f);
			paint.Stroke(dollar, CUR_BLACK, 4.4f, 225);
			paint.Lines({32.0f, 20.5f, 32.0f, 43.5f}, CUR_BLACK, 4.0f, 225);
			paint.Lines({32.0f, 20.5f, 32.0f, 43.5f}, lo, 2.2f);
			paint.Stroke(dollar, hi, 2.5f);
			g.Restore(state);
			break;
		}

		case MOUSE_REPAIR:
			paint.Wrench(CUR_SILVER_HI, CUR_SILVER_LO, VCursorLogic::Wrench_Lean(phase, count));
			break;

		case MOUSE_GREPAIR:
			paint.Ring_Outlined(32.0f, 36.5f, RING_RX, RING_RY, CUR_GREEN_MID);
			paint.Diagonal_Heads(RING_RX, RING_RY, 36.5f, 3.6f, t, CUR_GREEN_HI, CUR_GREEN_LO);
			paint.Wrench(CUR_GOLD_HI, CUR_GOLD_LO, VCursorLogic::Wrench_Lean_Ground(phase, count));
			break;

		case MOUSE_WAYPOINT_REPAIR:
			paint.Ring_Outlined(32.0f, 36.5f, RING_RX, RING_RY, CUR_GREEN_MID);
			paint.Diagonal_Heads(RING_RX, RING_RY, 36.5f, 3.6f, t, CUR_GREEN_HI, CUR_GREEN_LO);
			paint.Wrench(CUR_BLUE_HI, CUR_BLUE_LO, 45.0f / VCursorLogic::WRENCH_MAX_TILT);
			break;

		case MOUSE_WAYPOINT:
			paint.Waypoint(CUR_RED_HI, CUR_RED_LO, t, false);
			break;

		case MOUSE_PLACE_WAYPOINT:
			paint.Waypoint(CUR_RED_HI, CUR_RED_LO, t, true);
			break;

		case MOUSE_SELECT_WAYPOINT:
		{
			float s = 1.0f - 0.14f * pulse;
			Gdiplus::GraphicsState state = g.Save();
			g.TranslateTransform(32.0f, 32.0f);
			g.ScaleTransform(s, s);
			g.TranslateTransform(-32.0f, -32.0f);
			paint.Poly_Outlined({24.0f, 23.0f, 40.0f, 23.0f, 32.0f, 41.0f}, CUR_GREEN_HI, CUR_GREEN_LO, 1.1f, 220);
			paint.Poly({27.0f, 25.0f, 37.0f, 25.0f, 32.0f, 36.0f}, CUR_BLACK, 180);
			g.Restore(state);
			break;
		}

		case MOUSE_ENTER_WAYPOINT_MODE:
			paint.Ring_Outlined(32.0f, 36.5f, RING_RX, RING_RY, CUR_GREEN_MID);
			paint.Waypoint(CUR_SILVER_HI, CUR_SILVER_LO, t, true);
			break;

		case MOUSE_FOLLOW_WAYPOINT:
			paint.Ring_Outlined(32.0f, 36.5f, RING_RX, RING_RY, CUR_GREEN_MID);
			paint.Diagonal_Heads(RING_RX, RING_RY, 36.5f, 3.5f, t, CUR_GREEN_HI, CUR_GREEN_LO);
			paint.Waypoint(CUR_GREEN_HI, CUR_GREEN_LO, t, false);
			break;

		case MOUSE_ATTACK_WAYPOINT:
			paint.Ring_Outlined(32.0f, 36.5f, RING_RX, RING_RY, CUR_RED_MID);
			paint.Diagonal_Heads(RING_RX, RING_RY, 36.5f, 3.5f, fast, CUR_RED_HI, CUR_RED_LO);
			paint.Waypoint(CUR_RED_HI, CUR_RED_LO, t, false);
			break;

		case MOUSE_LOOP_WAYPOINT_PATH:
		{
			GraphicsPath loop;
			loop.AddArc(22.5f, 22.5f, 19.0f, 19.0f, -45.0f, 285.0f);
			paint.Stroke(loop, CUR_BLACK, 4.2f, 225);
			paint.Stroke(loop, CUR_GREEN_HI, 2.2f);
			paint.Poly_Outlined({39.0f, 24.5f, 43.0f, 28.5f, 36.0f, 29.0f}, CUR_GREEN_HI, CUR_GREEN_LO, 0.8f);
			break;
		}

		case MOUSE_PATROL_WAYPOINT:
			paint.Ring_Outlined(32.0f, 36.5f, RING_RX, RING_RY, CUR_GREEN_MID);
			paint.Diagonal_Heads(RING_RX, RING_RY, 36.5f, 3.5f, t, CUR_GREEN_HI, CUR_GREEN_LO);
			paint.Shield(0.0f);
			break;

		case MOUSE_AIR_STRIKE:
		{
			paint.Lines_Outlined({27.5f, 25.5f, 36.5f, 25.5f}, CUR_RED_HI, 1.8f);
			paint.Lines_Outlined({32.0f, 25.5f, 32.0f, 38.5f}, CUR_RED_HI, 1.8f);
			paint.Lines_Outlined({27.5f, 38.5f, 36.5f, 38.5f}, CUR_RED_HI, 1.8f);
			paint.Square(32.0f, 32.0f, 1.6f, CUR_WHITE);
			float in = 3.2f - 4.0f * Ease_In(fast);
			int alpha = (int)(130 + 125 * Ease_In(fast));
			paint.Lines_Outlined({21.5f - in, 24.0f, 17.5f - in, 24.0f, 17.5f - in, 40.0f, 21.5f - in, 40.0f}, CUR_BLUE_HI, 1.8f, alpha);
			paint.Lines_Outlined({42.5f + in, 24.0f, 46.5f + in, 24.0f, 46.5f + in, 40.0f, 42.5f + in, 40.0f}, CUR_BLUE_HI, 1.8f, alpha);
			break;
		}

		case MOUSE_CHEMBOMB:
			paint.Trefoil(11.5f, 3.6f, CUR_GREEN_HI, CUR_GREEN_LO, 0.92f + 0.14f * pulse);
			break;

		case MOUSE_NUCLEAR_BOMB:
			paint.Trefoil(11.5f, 3.6f, CUR_RED_HI, CUR_RED_LO, 0.92f + 0.14f * pulse);
			break;

		case MOUSE_DEMOLITIONS:
		{
			paint.Poly_Outlined({22.0f, 26.0f, 42.0f, 26.0f, 42.0f, 38.0f, 22.0f, 38.0f}, CUR_SILVER_HI, 0x38424C, 1.1f);
			paint.Lines({26.0f, 26.5f, 26.0f, 37.5f}, CUR_RED_MID, 1.8f);
			paint.Lines({38.0f, 26.5f, 38.0f, 37.5f}, CUR_RED_MID, 1.8f);
			bool led = (phase % 4) < 2;
			paint.Square(32.0f, 32.0f, 2.2f, led ? CUR_RED_HI : CUR_RED_LO);
			if (led) {
				paint.Square(32.0f, 32.0f, 1.0f, CUR_WHITE);
			}
			break;
		}

		case MOUSE_TOGGLE_POWER:
		{
			float spin = std::cos(t * 2.0f * PI);
			float sx = std::max(0.20f, std::abs(spin));
			Gdiplus::GraphicsState state = g.Save();
			g.TranslateTransform(32.0f, 32.0f);
			g.ScaleTransform(sx, 1.0f);
			g.TranslateTransform(-32.0f, -32.0f);
			paint.Poly_Outlined({35.5f, 17.0f, 25.5f, 33.0f, 31.0f, 33.0f, 28.0f, 47.0f, 38.5f, 29.0f, 33.0f, 29.0f}, CUR_GOLD_HI, CUR_GOLD_LO, 1.1f);
			g.Restore(state);
			break;
		}

		case MOUSE_HEAL:
		{
			GraphicsPath disc;
			disc.AddEllipse(23.5f, 23.5f, 17.0f, 17.0f);
			paint.Fill_Outlined(disc, 23.5f, 40.5f, CUR_WHITE, CUR_SILVER_LO, 1.1f);
			float s = 1.0f - 0.12f * pulse;
			Gdiplus::GraphicsState state = g.Save();
			g.TranslateTransform(32.0f, 32.0f);
			g.ScaleTransform(s, s);
			g.TranslateTransform(-32.0f, -32.0f);
			paint.Poly_Outlined({30.5f, 26.5f, 33.5f, 26.5f, 33.5f, 30.5f, 37.5f, 30.5f, 37.5f, 33.5f, 33.5f, 33.5f,
				33.5f, 37.5f, 30.5f, 37.5f, 30.5f, 33.5f, 26.5f, 33.5f, 26.5f, 30.5f, 30.5f, 30.5f}, CUR_RED_HI, CUR_RED_LO, 0.7f);
			g.Restore(state);
			break;
		}

		case MOUSE_EM_PULSE:
		case MOUSE_EM_PULSE_RANGE:
		{
			float radii[3][2] = {{5.0f, 3.0f}, {9.8f, 6.2f}, {14.5f, 9.2f}};
			for (int ring = 0; ring < 3; ring++) {
				bool lit = (type == MOUSE_EM_PULSE) && t >= ring / 3.0f && t < ring / 3.0f + 0.45f;
				paint.Ring_Outlined(32.0f, 32.0f, radii[ring][0], radii[ring][1], lit ? CUR_BLUE_HI : CUR_GREEN_MID, 1.6f, lit ? 255 : 95);
			}
			paint.Poly_Outlined({31.5f, 27.5f, 34.5f, 31.5f, 32.0f, 32.0f, 33.5f, 36.5f, 29.8f, 32.5f, 32.2f, 32.0f}, CUR_BLUE_HI, CUR_BLUE_LO, 0.7f);
			if (type == MOUSE_EM_PULSE_RANGE) {
				paint.Forbid(0.95f);
			}
			break;
		}

		case MOUSE_NO_MOVE:
		case MOUSE_NO_TOTE:
		case MOUSE_NO_ENTER:
		case MOUSE_NO_DEPLOY:
		case MOUSE_NO_SELL_BACK:
		case MOUSE_NO_REPAIR:
		case MOUSE_NO_PLACE_WAYPOINT:
		case MOUSE_NO_TOGGLE_POWER:
			paint.Forbid(1.0f);
			break;

		default:
			paint.Poly_Outlined({28.0f, 23.0f, 28.0f, 39.5f, 31.4f, 36.1f, 34.0f, 41.2f, 36.2f, 40.2f, 33.6f, 35.1f, 38.0f, 35.1f}, CUR_WHITE, CUR_SILVER_LO, 1.1f);
			break;
	}
}


Point2D Hotspot(MouseType type, int size)
{
	float scale = size / DESIGN;
	auto at = [scale](float x, float y) {return(Point2D((int)(x * scale + 0.5f), (int)(y * scale + 0.5f)));};

	if (type == MOUSE_NORMAL) {
		return(at(28.0f, 23.0f));
	}

	int direction = -1;
	if (type >= MOUSE_N && type <= MOUSE_NW) direction = type - MOUSE_N;
	if (type >= MOUSE_NO_N && type <= MOUSE_NO_NW) direction = type - MOUSE_NO_N;
	if (direction >= 0) {
		float angle = (direction * 45.0f - 90.0f) * PI / 180.0f;
		return(at(32.0f + std::cos(angle) * 8.0f, 32.0f + std::sin(angle) * 8.0f));
	}

	if (type >= MOUSE_WAYPOINT && type <= MOUSE_ENTER_WAYPOINT) {
		return(at(28.0f, 42.0f));
	}

	return(at(32.0f, 32.0f));
}

}


/// <summary>
/// Returns the edge length of the vector pointers, in device pixels.
/// </summary>
int Vector_Cursor_Size(void)
{
	if (Options.CursorScale > 0) {
		return(std::clamp(Options.CursorScale, 1, 8) * 36);
	}

	// Sized from the picture on screen, not the render surface, so the pointer stays the
	// same size when the 640 x 400 dialog mode is scaled up to fill the window.
	int height = Video_Get_Scale_Info().DestHeight;
	if (height <= 0) {
		height = (HiddenSurface != nullptr) ? HiddenSurface->Get_Height() : 1080;
	}
	int size = (int)(72.0f * height / 2160.0f + 0.5f);
	return(std::clamp(size, 24, 256));
}


/// <summary>
/// Draws the vector pointer standing in for a MOUSE.SHP frame.
/// </summary>
/// <returns>The new cursor, or NULL if the frame is not one the vector set covers. The
/// caller owns the cursor.</returns>
static HCURSOR Build_Cursor(int frame, int size, char const * dump_path)
{
	MouseType type;
	int phase;
	int count;
	if (!MouseClass::Describe_Frame(frame, type, phase, count) || !Shell_Graphics_Startup()) {
		return(NULL);
	}

	Gdiplus::Bitmap image(size, size, PixelFormat32bppARGB);
	{
		Gdiplus::Graphics graphics(&image);
		graphics.Clear(Color(0, 0, 0, 0));
		graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
		graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
		graphics.ScaleTransform(size / DESIGN, size / DESIGN);
		PainterClass paint(graphics);
		Draw_Pointer(paint, type, phase, count);
	}

	std::vector<uint32_t> art((size_t)size * size, 0);
	Gdiplus::BitmapData data;
	Gdiplus::Rect rect(0, 0, size, size);
	if (image.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) == Gdiplus::Ok) {
		for (int y = 0; y < size; y++) {
			memcpy(&art[(size_t)y * size], (BYTE *)data.Scan0 + y * data.Stride, size * 4);
		}
		image.UnlockBits(&data);
	}

	// Crisp shaded art over a soft drop shadow cast slightly below.
	int offset = std::max(1, size / 40);
	std::vector<uint32_t> out((size_t)size * size, 0);
	for (int y = 0; y < size; y++) {
		for (int x = 0; x < size; x++) {
			int shadow = 0;
			for (int sy = -1; sy <= 1; sy++) {
				for (int sx = -1; sx <= 1; sx++) {
					int ux = x + sx;
					int uy = y - offset + sy;
					if (ux >= 0 && ux < size && uy >= 0 && uy < size) {
						shadow += art[(size_t)uy * size + ux] >> 24;
					}
				}
			}
			float shadow_a = shadow / 9.0f / 255.0f * 0.50f;

			uint32_t pixel = art[(size_t)y * size + x];
			float art_a = (pixel >> 24) / 255.0f * 0.96f;
			float out_a = art_a + shadow_a * (1.0f - art_a);
			if (out_a <= 0.0f) {
				continue;
			}
			float scale = art_a / out_a;
			int red = (int)(((pixel >> 16) & 0xFF) * scale);
			int green = (int)(((pixel >> 8) & 0xFF) * scale);
			int blue = (int)((pixel & 0xFF) * scale);
			out[(size_t)y * size + x] = ((uint32_t)(out_a * 255.0f + 0.5f) << 24) | (red << 16) | (green << 8) | blue;
		}
	}

	if (dump_path != NULL) {
		// Bench evidence: the finished pointer as 32-bit width, height and straight BGRA rows.
		if (FILE * file = fopen(dump_path, "wb")) {
			int32_t const header[2] = {size, size};
			fwrite(header, sizeof(header), 1, file);
			fwrite(out.data(), sizeof(uint32_t), out.size(), file);
			fclose(file);
		}
		return(NULL);
	}

	BITMAPINFO info;
	memset(&info, '\0', sizeof(info));
	info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	info.bmiHeader.biWidth = size;
	info.bmiHeader.biHeight = -size;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	info.bmiHeader.biCompression = BI_RGB;

	void * bits = NULL;
	HBITMAP color = CreateDIBSection(NULL, &info, DIB_RGB_COLORS, &bits, NULL, 0);
	if (color == NULL) {
		return(NULL);
	}
	memcpy(bits, out.data(), out.size() * sizeof(uint32_t));

	int mask_pitch = ((size + 15) / 16) * 2;
	std::vector<char> mask_bits((size_t)mask_pitch * size, 0);
	HBITMAP mask = CreateBitmap(size, size, 1, 1, mask_bits.data());

	Point2D hotspot = Hotspot(type, size);

	ICONINFO icon;
	icon.fIcon = FALSE;
	icon.xHotspot = std::clamp(hotspot.X, 0, size - 1);
	icon.yHotspot = std::clamp(hotspot.Y, 0, size - 1);
	icon.hbmMask = mask;
	icon.hbmColor = color;
	HCURSOR cursor = (HCURSOR)CreateIconIndirect(&icon);

	DeleteObject(mask);
	DeleteObject(color);
	return(cursor);
}


HCURSOR Vector_Cursor_Build(int frame)
{
	return(Build_Cursor(frame, Vector_Cursor_Size(), NULL));
}


void Vector_Cursor_Dump(int frame, int size, char const * path)
{
	Build_Cursor(frame, size, path);
}
