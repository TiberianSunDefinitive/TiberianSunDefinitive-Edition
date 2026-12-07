/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "rect.h"
#include "surface.h"
#include "globals.h"

#include "stealthfx.h"
#include "renderinterp.h"

#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <cstring>


bool Stealth_Fx_Begin(Surface & surface, Rect const & area, StealthFxSnapshot & snap)
{
	if (surface.Bytes_Per_Pixel() != 2) {
		return(false);
	}
	Rect const clip = Intersect(area, surface.Get_Rect());
	if (!clip.Is_Valid() || clip.Width <= 0 || clip.Height <= 0 || clip.Width > 512 || clip.Height > 512) {
		return(false);
	}
	unsigned short const * base = static_cast<unsigned short const *>(surface.Lock());
	if (base == NULL) {
		return(false);
	}
	int const pitch = surface.Stride() / 2;
	snap.X = clip.X;
	snap.Y = clip.Y;
	snap.Width = clip.Width;
	snap.Height = clip.Height;
	snap.Pixels.resize(size_t(clip.Width) * size_t(clip.Height));
	for (int y = 0; y < clip.Height; y++) {
		std::memcpy(&snap.Pixels[size_t(y) * size_t(clip.Width)], base + size_t(clip.Y + y) * size_t(pitch) + size_t(clip.X), size_t(clip.Width) * 2);
	}
	surface.Unlock();
	return(true);
}


static inline int Ch_R(unsigned short p) { return((p >> 11) & 31); }
static inline int Ch_G(unsigned short p) { return((p >> 5) & 63); }
static inline int Ch_B(unsigned short p) { return(p & 31); }
static inline unsigned short Pack(int r, int g, int b)
{
	r = std::clamp(r, 0, 31);
	g = std::clamp(g, 0, 63);
	b = std::clamp(b, 0, 31);
	return(static_cast<unsigned short>((r << 11) | (g << 5) | b));
}


void Stealth_Fx_End(Surface & surface, StealthFxSnapshot const & snap, float strength, float keep, int seed)
{
	if (snap.Pixels.empty() || strength <= 0.0f) {
		return;
	}
	unsigned short * base = static_cast<unsigned short *>(surface.Lock());
	if (base == NULL) {
		return;
	}
	int const pitch = surface.Stride() / 2;
	int const w = snap.Width;
	int const h = snap.Height;

	// Silhouette: whatever the object's draw changed.
	std::vector<unsigned char> sil(size_t(w) * size_t(h), 0);
	bool any = false;
	for (int y = 0; y < h; y++) {
		unsigned short const * now = base + size_t(snap.Y + y) * size_t(pitch) + size_t(snap.X);
		unsigned short const * was = &snap.Pixels[size_t(y) * size_t(w)];
		for (int x = 0; x < w; x++) {
			if (now[x] != was[x]) {
				sil[size_t(y) * size_t(w) + size_t(x)] = 1;
				any = true;
			}
		}
	}
	if (!any) {
		surface.Unlock();
		return;
	}

	float const t = static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 100.0));
	float const phase = static_cast<float>(seed % 97) * 0.37f;
	float const amp = 3.0f * strength;
	int const keep_256 = std::clamp(static_cast<int>(keep * 256.0f), 0, 256);

	for (int y = 0; y < h; y++) {
		unsigned short * now = base + size_t(snap.Y + y) * size_t(pitch) + size_t(snap.X);
		for (int x = 0; x < w; x++) {
			if (sil[size_t(y) * size_t(w) + size_t(x)] == 0) continue;

			// Refraction: the saved background through a ripple that runs down and sways across the body.
			float const wy = std::sin(static_cast<float>(y) * 0.55f + t * 5.0f + phase);
			float const wx = std::sin(static_cast<float>(x) * 0.45f - t * 3.5f + phase * 1.7f);
			int const sx = std::clamp(x + static_cast<int>(std::lround(amp * wy)), 0, w - 1);
			int const sy = std::clamp(y + static_cast<int>(std::lround(amp * 0.5f * wx)), 0, h - 1);
			unsigned short const bg = snap.Pixels[size_t(sy) * size_t(w) + size_t(sx)];
			unsigned short const sp = now[x];

			int r = (Ch_R(bg) * (256 - keep_256) + Ch_R(sp) * keep_256) >> 8;
			int g = (Ch_G(bg) * (256 - keep_256) + Ch_G(sp) * keep_256) >> 8;
			int b = (Ch_B(bg) * (256 - keep_256) + Ch_B(sp) * keep_256) >> 8;

			// Rim: silhouette pixels touching the outside catch a faint highlight.
			bool const edge = (x == 0 || y == 0 || x == w - 1 || y == h - 1 ||
				sil[size_t(y) * size_t(w) + size_t(x - 1)] == 0 || sil[size_t(y) * size_t(w) + size_t(x + 1)] == 0 ||
				sil[size_t(y - 1) * size_t(w) + size_t(x)] == 0 || sil[size_t(y + 1) * size_t(w) + size_t(x)] == 0);
			if (edge) {
				float const rim = (0.55f + 0.45f * wy) * strength;
				r += static_cast<int>(3.0f * rim);
				g += static_cast<int>(6.0f * rim);
				b += static_cast<int>(3.0f * rim);
			}
			now[x] = Pack(r, g, b);
		}
	}
	surface.Unlock();
}
