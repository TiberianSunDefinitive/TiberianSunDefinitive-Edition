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
#include "actiondash.h"
#include "actionspot.h"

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
#include "spawner.h"
#include "surface.h"
#include "tactical.h"
#include "uicontrol.h"
#include "unitind.h"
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
void Draw_Smooth_Run(Surface & surface, ActionSpot from, ActionSpot to, float y_center, float width, unsigned color, bool dashed, bool pattern[], int offset, float slide, int alpha)
{
	static PixelFormat const format;

	/*
	 * GPU world view: emit crisp post-zoom anti-aliased vector streaks via UnitInd_Line
	 * (records into the post-zoom indicator pass when zoomed, falls back to GpuPost overlay
	 * when unzoomed) so target/action lines stay razor-sharp at every camera zoom level.
	 */
	if (GpuSprite_Skip_Cpu && &surface == CompositeSurface) {
		float cut = 0.0f;
		float const whole = std::max(std::fabs(to.X - from.X), std::fabs(to.Y - from.Y));
		if (!ActionLineMath::Clip(from, to, (float)TacticalRect.Width, (float)TacticalRect.Height, cut)) return;
		float const dx = to.X - from.X;
		float const dy = to.Y - from.Y;
		float const reach = std::max(std::fabs(dx), std::fabs(dy));
		if (reach < 0.001f) return;
		float const r = (float)format.Get(color, 0) / 255.0f;
		float const g = (float)format.Get(color, 1) / 255.0f;
		float const b = (float)format.Get(color, 2) / 255.0f;
		float const a = (float)alpha / 256.0f;
		float const gpu_half = width * 0.5f * UnitInd_Scale();
		if (!dashed) {
			UnitInd_Line(from.X, from.Y + y_center, to.X, to.Y + y_center, gpu_half, r, g, b, a);
			return;
		}
		int const steps = (int)std::ceil(reach);
		float const step = (float)steps / reach;
		ActionLineMath::Skip_Dashes(offset, slide, cut * whole);
		ActionDash::Runs(steps, pattern, offset, [&](float t0, float t1) {
			t0 = std::min(t0 * step, 1.0f);
			t1 = std::min(t1 * step, 1.0f);
			if (t1 > t0) {
				UnitInd_Line(from.X + dx * t0, from.Y + dy * t0 + y_center, from.X + dx * t1, from.Y + dy * t1 + y_center, gpu_half, r, g, b, a);
			}
		}, slide);
		return;
	}

	Point2D start((int)std::floor(from.X) + TacticalRect.X, (int)std::floor(from.Y) + TacticalRect.Y);
	Point2D end((int)std::floor(to.X) + TacticalRect.X, (int)std::floor(to.Y) + TacticalRect.Y);
	if (!Clip_Line_To_Rect(start, end, TacticalRect)) return;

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


ActionSpot Action_Line_Spot(AbstractClass const * target)
{
	return(Action_Spot_Middle(target, Action_Line_Coord(target)));
}


void Draw_Action_Line_Segment(Surface & surface, Coord const & start, Coord const & end, UILineStyleType const & style, int point_size, int dash_length, int dash_rate, int alpha)
{
	Draw_Action_Line_Segment(surface, Action_Spot(start), Action_Spot(end), style, point_size, dash_length, dash_rate, alpha);
}


void Draw_Action_Line_Segment(Surface & surface, ActionSpot const & start, ActionSpot const & end, UILineStyleType const & style, int point_size, int dash_length, int dash_rate, int alpha)
{
	Point2D const start_point((int)std::floor(start.X) + TacticalRect.X, (int)std::floor(start.Y) + TacticalRect.Y);
	Point2D const end_point((int)std::floor(end.X) + TacticalRect.X, (int)std::floor(end.Y) + TacticalRect.Y);

	// Interface: the weather grade must not reach the line or its end squares (video.h scopes).
	Video_Ui_Scope_Line(start_point.X, start_point.Y, end_point.X, end_point.Y, 8);

	unsigned color = DSurface::Build_Hicolor_Pixel(style.Color);
	unsigned drop_color = DSurface::Build_Hicolor_Pixel(style.DropShadowColor);

	bool pattern[PATTERN_LENGTH];
	for (int index = 0; index < PATTERN_LENGTH; index++) {
		pattern[index] = ((index / dash_length) & 1) == 0;
	}
	int offset = 7 * Frame % PATTERN_LENGTH;
	float slide = 0.0f;
	if (dash_rate > 0) {
		unsigned const now = (unsigned)Spawner_Render_Clock_Ms();
		offset = (int)((0u - now / (unsigned)dash_rate) & (PATTERN_LENGTH - 1));
		slide = (float)(now % (unsigned)dash_rate) / (float)dash_rate;
	}

	// A thick line is two rows; its shadow sits below both.
	int rows = style.IsThick ? 2 : 1;
	float const center = (rows - 1) * 0.5f;
	if (style.IsDropShadow) {
		Draw_Smooth_Run(surface, start, end, rows + center, (float)rows, drop_color, style.IsDashed, pattern, offset, slide, alpha);
	}
	Draw_Smooth_Run(surface, start, end, center, (float)rows, color, style.IsDashed, pattern, offset, slide, alpha);

	// The squares come from the unclipped ends, so an end beyond the view draws nothing
	// rather than sticking to its edge.
	int size = style.IsThick ? 4 : point_size;
	if (GpuSprite_Skip_Cpu && &surface == CompositeSurface) {
		static PixelFormat const format;
		float const r = (float)format.Get(color, 0) / 255.0f;
		float const g = (float)format.Get(color, 1) / 255.0f;
		float const b = (float)format.Get(color, 2) / 255.0f;
		float const dr = (float)format.Get(drop_color, 0) / 255.0f;
		float const dg = (float)format.Get(drop_color, 1) / 255.0f;
		float const db = (float)format.Get(drop_color, 2) / 255.0f;
		float const a = (float)alpha / 256.0f;
		float const s = UnitInd_Scale();
		auto in_view = [&](ActionSpot const & at) -> bool {
			return at.X >= 0.0f && at.X < (float)TacticalRect.Width && at.Y >= 0.0f && at.Y < (float)TacticalRect.Height;
		};
		float const half_sq = std::max(1.0f, (float)size * 0.5f) * s;
		if (style.IsDropShadow) {
			float const drop_half = half_sq + (style.IsThick ? 1.5f : 1.0f) * s;
			if (in_view(start)) UnitInd_Marker(start.X, start.Y, drop_half, dr, dg, db, a * 0.9f);
			if (in_view(end)) UnitInd_Marker(end.X, end.Y, drop_half, dr, dg, db, a * 0.9f);
		}
		if (in_view(start)) UnitInd_Marker(start.X, start.Y, half_sq, r, g, b, a);
		if (in_view(end)) UnitInd_Marker(end.X, end.Y, half_sq, r, g, b, a);
		return;
	}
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
