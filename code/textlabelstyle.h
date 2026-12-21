/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "dialog.hh"

#include <algorithm>
#include <cstring>

namespace TextLabelStyle {

struct RectBox {
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;

	constexpr bool Is_Valid(void) const noexcept { return Width > 0 && Height > 0; }
};

struct Rgb {
	unsigned char R = 0;
	unsigned char G = 0;
	unsigned char B = 0;
};

inline constexpr int Clamp_Transparency(int value) noexcept
{
	return std::clamp(value, 0, 100);
}

// Clear every shadow flag before forcing TPF_NOSHADOW so Simple_Text_Print selects its no-shadow case.
inline constexpr TextPrintType Apply_Outline(TextPrintType style, bool outline) noexcept
{
	if (outline) {
		return style;
	}
	int const mask = static_cast<int>(TPF_NOSHADOW | TPF_DROPSHADOW | TPF_FULLSHADOW | TPF_LIGHTSHADOW);
	return static_cast<TextPrintType>((static_cast<int>(style) & ~mask) | static_cast<int>(TPF_NOSHADOW));
}

inline constexpr bool Use_Translucent_Background(int transparency) noexcept
{
	return Clamp_Transparency(transparency) > 0;
}

inline constexpr RectBox Compute_Background_Rect(
	int x,
	int y,
	int text_width,
	int text_height,
	int pix_width,
	TextPrintType style,
	int surface_x,
	int surface_y,
	int surface_w,
	int surface_h,
	bool trim_trailing_space,
	int space_width) noexcept
{
	if (text_width <= 0 || text_height <= 0 || surface_w <= 0 || surface_h <= 0) {
		return RectBox{};
	}

	int w = text_width;
	int const h = text_height;
	if (trim_trailing_space && space_width > 0) {
		w = std::max(0, w - space_width);
	}
	if (pix_width >= 0) {
		w = std::min(w, pix_width);
	}
	if (w <= 0) {
		return RectBox{};
	}

	int rx = x;
	int const align = static_cast<int>(style) & static_cast<int>(TPF_CENTER | TPF_RIGHT);
	if (align == static_cast<int>(TPF_CENTER)) {
		rx -= (w >> 1);
	} else if (align == static_cast<int>(TPF_RIGHT)) {
		rx -= w;
	}

	int const x0 = std::max(rx, surface_x);
	int const y0 = std::max(y, surface_y);
	int const x1 = std::min(rx + w, surface_x + surface_w);
	int const y1 = std::min(y + h, surface_y + surface_h);
	if (x1 <= x0 || y1 <= y0) {
		return RectBox{};
	}
	return RectBox{x0, y0, x1 - x0, y1 - y0};
}

}
