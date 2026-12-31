/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Premultiplied-alpha arithmetic for the shell's 32-bit canvases. Pixels are 0xAARRGGBB with
// the colour channels already multiplied by alpha, which is what GDI+ PARGB bitmaps and the
// GPU compositor (ONE, INV_SRC_ALPHA) expect.

#pragma once

#include <cstdint>

namespace ShellBlend {

// value * alpha / 255, rounded to nearest; exact for every 8-bit pair.
inline unsigned Mul_255(unsigned value, unsigned alpha)
{
	unsigned product = value * alpha + 128;
	return((product + (product >> 8)) >> 8);
}


// Straight colour (r, g, b) at coverage a, drawn over a premultiplied pixel.
inline uint32_t Over(uint32_t dest, unsigned r, unsigned g, unsigned b, unsigned a)
{
	if (a == 0) return(dest);
	if (a >= 255) return(0xFF000000u | (r << 16) | (g << 8) | b);
	unsigned keep = 255 - a;
	unsigned oa = a + Mul_255(dest >> 24, keep);
	unsigned or_ = Mul_255(1, r * a + ((dest >> 16) & 0xFF) * keep);
	unsigned og = Mul_255(1, g * a + ((dest >> 8) & 0xFF) * keep);
	unsigned ob = Mul_255(1, b * a + (dest & 0xFF) * keep);
	if (or_ > oa) or_ = oa;
	if (og > oa) og = oa;
	if (ob > oa) ob = oa;
	return((oa << 24) | (or_ << 16) | (og << 8) | ob);
}


// A premultiplied pixel, its strength scaled by alpha (0-255), drawn over a premultiplied pixel.
inline uint32_t Over_Premultiplied(uint32_t dest, uint32_t source, unsigned strength = 255)
{
	unsigned a = source >> 24;
	unsigned r = (source >> 16) & 0xFF;
	unsigned g = (source >> 8) & 0xFF;
	unsigned b = source & 0xFF;
	if (strength < 255) {
		a = Mul_255(a, strength);
		r = Mul_255(r, strength);
		g = Mul_255(g, strength);
		b = Mul_255(b, strength);
	}
	if (a == 0 && r == 0 && g == 0 && b == 0) return(dest);
	unsigned keep = 255 - a;
	unsigned oa = a + Mul_255(dest >> 24, keep);
	unsigned or_ = r + Mul_255((dest >> 16) & 0xFF, keep);
	unsigned og = g + Mul_255((dest >> 8) & 0xFF, keep);
	unsigned ob = b + Mul_255(dest & 0xFF, keep);
	if (oa > 255) oa = 255;
	if (or_ > oa) or_ = oa;
	if (og > oa) og = oa;
	if (ob > oa) ob = oa;
	return((oa << 24) | (or_ << 16) | (og << 8) | ob);
}


// A modal over an already dimmed world shades only the ink on its own layer.
inline uint32_t Darken(uint32_t dest, unsigned a, bool preserve_alpha = false)
{
	unsigned keep = 255 - (a > 255 ? 255 : a);
	unsigned oa = preserve_alpha ? (dest >> 24) : (255 - keep) + Mul_255(dest >> 24, keep);
	unsigned r = Mul_255((dest >> 16) & 0xFF, keep);
	unsigned g = Mul_255((dest >> 8) & 0xFF, keep);
	unsigned b = Mul_255(dest & 0xFF, keep);
	return((oa << 24) | (r << 16) | (g << 8) | b);
}


inline uint32_t Premultiply(uint32_t straight)
{
	unsigned a = straight >> 24;
	return((a << 24) | (Mul_255((straight >> 16) & 0xFF, a) << 16) | (Mul_255((straight >> 8) & 0xFF, a) << 8) | Mul_255(straight & 0xFF, a));
}


inline uint32_t Unpremultiply(uint32_t pixel)
{
	unsigned a = pixel >> 24;
	if (a == 0) return(0);
	if (a == 255) return(pixel);
	auto channel = [a](unsigned c) -> unsigned {
		unsigned v = (c * 255u + a / 2) / a;
		return(v > 255u ? 255u : v);
	};
	return((a << 24) | (channel((pixel >> 16) & 0xFF) << 16) | (channel((pixel >> 8) & 0xFF) << 8) | channel(pixel & 0xFF));
}

} // namespace ShellBlend
