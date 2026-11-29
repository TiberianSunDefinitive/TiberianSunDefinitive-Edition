/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "actionline.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "compositedirty.h"

#include "_map.h"
#include "_rect.h"
#include "_surface.h"
#include "_tactica.h"
#include "abstract.h"
#include "cell.h"
#include "dsurface.h"
#include "globals.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "mouse.h"
#include "point.h"
#include "rect.h"
#include "surface.h"
#include "tactical.h"
#include "uicontrol.h"
#include "video.h"
#include "win.h"
#include "xsurface.h"


namespace {

// The dash pattern repeats every sixteen pixels, which is what the line drawer walks.
int const PATTERN_LENGTH = 16;


// Splits a hicolor pixel into its channels using the surface's own channel layout.
struct PixelFormat
{
	unsigned Mask[3];
	int Shift[3];
	int Bits[3];

	PixelFormat(void)
	{
		int const probe[3] = {
			DSurface::Build_Hicolor_Pixel(255, 0, 0),
			DSurface::Build_Hicolor_Pixel(0, 255, 0),
			DSurface::Build_Hicolor_Pixel(0, 0, 255)
		};
		for (int channel = 0; channel < 3; channel++) {
			Mask[channel] = (unsigned)probe[channel];
			Shift[channel] = 0;
			while (Shift[channel] < 16 && !((Mask[channel] >> Shift[channel]) & 1)) Shift[channel]++;
			Bits[channel] = 0;
			while (Shift[channel] + Bits[channel] < 16 && ((Mask[channel] >> (Shift[channel] + Bits[channel])) & 1)) Bits[channel]++;
		}
	}

	int Get(unsigned pixel, int channel) const
	{
		int value = (int)((pixel & Mask[channel]) >> Shift[channel]);
		return((value << (8 - Bits[channel])) | (value >> (2 * Bits[channel] - 8)));
	}

	unsigned Blend(unsigned dest, unsigned source, int alpha) const
	{
		unsigned result = 0;
		for (int channel = 0; channel < 3; channel++) {
			int d = Get(dest, channel);
			int s = Get(source, channel);
			int v = d + (((s - d) * alpha) >> 8);
			result |= ((unsigned)(v >> (8 - Bits[channel])) << Shift[channel]) & Mask[channel];
		}
		return(result);
	}
};


// Draws an anti-aliased line of the given width. Pixel centers sit at +0.5, so a one pixel
// wide line at a whole-number position covers whole pixels and a diagonal fades smoothly
// into the ground instead of stepping. Dashes follow the same pattern as before: the
// pattern index advances one per step along the longer axis from the start of the line.
void Draw_Smooth_Run(Surface & surface, Point2D start, Point2D end, float y_center, float width, unsigned color, bool dashed, bool pattern[], int offset, int alpha)
{
	if (!Clip_Line_To_Rect(start, end, TacticalRect)) return;

	static PixelFormat const format;

	float x0 = (float)start.X + 0.5f;
	float y0 = (float)start.Y + 0.5f + y_center;
	float x1 = (float)end.X + 0.5f;
	float y1 = (float)end.Y + 0.5f + y_center;
	float dx = x1 - x0;
	float dy = y1 - y0;
	float length = std::sqrt(dx * dx + dy * dy);
	if (length < 0.001f) return;

	float half = width * 0.5f;
	bool const steep = std::fabs(dy) > std::fabs(dx);
	int const steps = (int)std::max(std::fabs(dx), std::fabs(dy));
	int const reach = (int)std::ceil(half + 1.0f);

	/*
	 * GPU world view, slice 2: the composite holds no ground to blend the coverage into, so the
	 * line (or each dash: a run of pattern steps, one pixel along the major axis each) goes to
	 * the GPU overlay as an anti-aliased streak with the same coverage rule, over the world.
	 */
	if (GpuSprite_Skip_Cpu && &surface == CompositeSurface) {
		float const r = (float)format.Get(color, 0) / 255.0f;
		float const g = (float)format.Get(color, 1) / 255.0f;
		float const b = (float)format.Get(color, 2) / 255.0f;
		float const ox = (float)TacticalRect.X;
		float const oy = (float)TacticalRect.Y;
		float const a = (float)alpha / 256.0f;
		if (!dashed || steps <= 0) {
			GpuPost_Add_Overlay_Line(x0 - ox, y0 - oy, x1 - ox, y1 - oy, half, r, g, b, a, GPU_WEATHER_ALPHA);
			return;
		}
		int run_start = -1;
		for (int step = 0; step <= steps + 1; step++) {
			bool const on = step <= steps && pattern[(offset + step) & (PATTERN_LENGTH - 1)];
			if (on && run_start < 0) {
				run_start = step;
			} else if (!on && run_start >= 0) {
				float const t0 = (float)run_start / (float)steps;
				float const t1 = (float)(step - 1) / (float)steps;
				GpuPost_Add_Overlay_Line(x0 + dx * t0 - ox, y0 + dy * t0 - oy, x0 + dx * t1 - ox, y0 + dy * t1 - oy, half, r, g, b, a, GPU_WEATHER_ALPHA);
				run_start = -1;
			}
		}
		return;
	}

	Rect const area = TacticalRect;
	int const bpp = 2;
	void * base = NULL;
	{
		CompositeDirtyKnownLockScope known_lock;
		base = surface.Lock(Point2D(area.X, area.Y));
	}
	if (base == NULL) return;
	int const stride = surface.Stride();
	CompositeDirty_Mark_Surface(&surface, Rect(std::min(start.X, end.X) - reach, std::min(start.Y, end.Y) - reach + (int)std::floor(y_center), abs(end.X - start.X) + 1 + 2 * reach, abs(end.Y - start.Y) + 1 + 2 * reach + 1));

	// Perpendicular distance from a pixel center to the line, via the cross product.
	float const inverse_length = 1.0f / length;
	float const direction = steep ? ((dy > 0) ? 1.0f : -1.0f) : ((dx > 0) ? 1.0f : -1.0f);

	for (int step = 0; step <= steps; step++) {
		if (dashed && !pattern[(offset + step) & (PATTERN_LENGTH - 1)]) continue;

		// The major-axis pixel for this step and where the line sits on the other axis.
		int major;
		float minor_center;
		if (steep) {
			major = start.Y + (int)(direction * step);
			float t = ((float)major + 0.5f - y0) / dy;
			minor_center = x0 + dx * t;
		} else {
			major = start.X + (int)(direction * step);
			float t = ((float)major + 0.5f - x0) / dx;
			minor_center = y0 + dy * t;
		}

		int minor_first = (int)std::floor(minor_center) - reach;
		for (int minor = minor_first; minor <= minor_first + 2 * reach; minor++) {
			int px = steep ? minor : major;
			int py = steep ? major : minor;
			if (px < area.X || px >= area.X + area.Width || py < area.Y || py >= area.Y + area.Height) continue;

			float cross = ((float)px + 0.5f - x0) * dy - ((float)py + 0.5f - y0) * dx;
			float distance = std::fabs(cross) * inverse_length;
			float coverage = half + 0.5f - distance;
			if (coverage <= 0.0f) continue;
			if (coverage > 1.0f) coverage = 1.0f;

			unsigned short * pixel = (unsigned short *)((unsigned char *)base + (py - area.Y) * stride + (px - area.X) * bpp);
			*pixel = (unsigned short)format.Blend(*pixel, color, (int)(coverage * (float)alpha));
		}
	}

	surface.Unlock();
}

}


Coord Action_Line_Coord(AbstractClass const * target)
{
	Coord coord = target->Center_Coord();
	if (Map.In_Radar(coord.As_Cell()) && Map[coord].IsUnderBridge) {
		coord.Z = BRIDGE_LEPTON_HEIGHT + Map.Get_Height_GL(coord);
	}
	return(coord);
}


void Draw_Action_Line_Segment(Surface & surface, Coord const & start, Coord const & end, UILineStyleType const & style, int point_size, int dash_length, int dash_rate, int alpha)
{
	Point2D start_point;
	Point2D end_point;
	TacticalMap->Coord_To_Pixel(start, start_point);
	TacticalMap->Coord_To_Pixel(end, end_point);
	start_point += Point2D(TacticalRect.X, TacticalRect.Y);
	end_point += Point2D(TacticalRect.X, TacticalRect.Y);

	// Interface: the weather grade must not reach the line or its end squares (video.h scopes).
	Video_Ui_Scope_Line(start_point.X, start_point.Y, end_point.X, end_point.Y, 8);

	unsigned color = DSurface::Build_Hicolor_Pixel(style.Color);
	unsigned drop_color = DSurface::Build_Hicolor_Pixel(style.DropShadowColor);

	bool pattern[PATTERN_LENGTH];
	for (int index = 0; index < PATTERN_LENGTH; index++) {
		pattern[index] = ((index / dash_length) & 1) == 0;
	}
	int offset = (dash_rate > 0) ? ((-(int)timeGetTime() / dash_rate) & (PATTERN_LENGTH - 1)) : (7 * Frame % PATTERN_LENGTH);

	// A thick line is two rows; its shadow sits below both.
	int rows = style.IsThick ? 2 : 1;
	float const center = (rows - 1) * 0.5f;
	if (style.IsDropShadow) {
		Draw_Smooth_Run(surface, start_point, end_point, rows + center, (float)rows, drop_color, style.IsDashed, pattern, offset, alpha);
	}
	Draw_Smooth_Run(surface, start_point, end_point, center, (float)rows, color, style.IsDashed, pattern, offset, alpha);

	// The squares come from the unclipped ends, so an end beyond the view draws nothing
	// rather than sticking to its edge.
	int size = style.IsThick ? 4 : point_size;
	Point2D corner = style.IsThick ? Point2D(-2, -2) : Point2D(-1, -1);
	if (style.IsDropShadow) {
		int drop_size = size + (style.IsThick ? 3 : 2);
		Point2D drop_corner = corner + (style.IsThick ? Point2D(-2, -2) : Point2D(-1, -1));
		surface.Fill_Rect(Intersect(TacticalRect, Rect(start_point + drop_corner, drop_size, drop_size)), drop_color);
		surface.Fill_Rect(Intersect(TacticalRect, Rect(end_point + drop_corner, drop_size, drop_size)), drop_color);
		if (style.IsThick) {
			size--;
		}
	}
	surface.Fill_Rect(Intersect(TacticalRect, Rect(start_point + corner, size, size)), color);
	surface.Fill_Rect(Intersect(TacticalRect, Rect(end_point + corner, size, size)), color);
}
