/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Integer rectangle clamping for bgfx::blit and bgfx::setScissor so negative shake
// offsets or clipped view rectangles never wrap unsigned 16-bit hardware coordinates.

#pragma once

#include <algorithm>


struct ClampedBlitRect
{
	int DstX0;
	int DstY0;
	int SrcX0;
	int SrcY0;
	int Width;
	int Height;
};


inline bool Compute_Shake_Blit_Rect(
	int rx0, int ry0, int rx1, int ry1,
	int dst_w, int dst_h,
	int origin_x, int origin_y,
	int src_w, int src_h,
	ClampedBlitRect & out)
{
	if (dst_w <= 0 || dst_h <= 0 || src_w <= 0 || src_h <= 0) {
		return(false);
	}
	int const cx0 = std::max({ rx0, 0, -origin_x });
	int const cy0 = std::max({ ry0, 0, -origin_y });
	int const cx1 = std::min({ rx1, dst_w, src_w - origin_x });
	int const cy1 = std::min({ ry1, dst_h, src_h - origin_y });
	if (cx0 >= cx1 || cy0 >= cy1) {
		return(false);
	}
	out.DstX0 = cx0;
	out.DstY0 = cy0;
	out.SrcX0 = origin_x + cx0;
	out.SrcY0 = origin_y + cy0;
	out.Width = cx1 - cx0;
	out.Height = cy1 - cy0;
	return(true);
}


inline bool Clamp_Scissor_Rect(
	int x0, int y0, int x1, int y1,
	int bound_x0, int bound_y0, int bound_x1, int bound_y1,
	int & out_x0, int & out_y0, int & out_x1, int & out_y1)
{
	out_x0 = std::max({ x0, bound_x0, 0 });
	out_y0 = std::max({ y0, bound_y0, 0 });
	out_x1 = std::min(x1, bound_x1);
	out_y1 = std::min(y1, bound_y1);
	return(out_x0 < out_x1 && out_y0 < out_y1);
}


inline bool Clamp_NonNegative_Scissor(
	int x0, int y0, int x1, int y1,
	int & out_x0, int & out_y0, int & out_w, int & out_h)
{
	out_x0 = std::max(0, x0);
	out_y0 = std::max(0, y0);
	out_w = x1 - out_x0;
	out_h = y1 - out_y0;
	return(out_w > 0 && out_h > 0);
}
