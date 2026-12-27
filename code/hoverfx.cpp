/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * Ground disturbance under hover vehicles. Render-only: it reads the render clock and the
 * vehicle's drawn position and never touches the simulation or its random numbers.
 */

#include "always.h"

#include "hoverfx.h"

#include "_surface.h"
#include "compositedirty.h"
#include "_rect.h"
#include "globals.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "renderinterp.h"
#include "shaderfx.h"
#include "surface.h"

#include <algorithm>
#include <cmath>


namespace {

struct HoverPatch
{
	unsigned short * Base;
	int Pitch;			// In pixels.
	Rect Clip;			// Absolute surface pixels.
	int OriginX;		// Window origin on the surface.
	int OriginY;
	bool Gpu;			// GPU world view: record the shapes (gpupost.h GpuPost_Fx_*) instead.
};


// Overall strength of the effect being drawn, 0..256 (256 = full). Set per call of Draw_Ground_Effect.
int _HoverStrength = 256;


void Hover_Blend(unsigned short & pixel, int r, int g, int b, int a)
{
	a = (a * _HoverStrength) >> 8;
	if (a <= 0) {
		return;
	}
	unsigned const p = pixel;
	int pr = (p >> 11) & 31;
	int pg = (p >> 5) & 63;
	int pb = p & 31;
	pr += ((r - pr) * a) >> 8;
	pg += ((g - pg) * a) >> 8;
	pb += ((b - pb) * a) >> 8;
	pixel = (unsigned short)((pr << 11) | (pg << 5) | pb);
}


/*
 * Soft isometric ellipse (2:1) or ring. inner is the hole as a fraction of the radius; zero
 * gives a filled blob that fades toward its rim (squared falloff when soft, for puffs).
 */
void Hover_Ellipse(HoverPatch const & patch, float cx, float cy, float rx, float inner, int r, int g, int b, int alpha, bool soft = false)
{
	if (alpha <= 0 || rx < 0.5f) {
		return;
	}
	float const ry = rx * 0.5f;
	if (patch.Gpu) {
		/*
		 * The same blob or ring under the vehicle, into the world target before the sprites, at
		 * 8 bits per channel (the 565 components widened). Window pixel x covers x .. x + 1, so
		 * the centre moves to view pixels without the half-pixel step the CPU adds per pixel.
		 */
		int const a = (alpha * _HoverStrength) >> 8;
		if (a <= 0) {
			return;
		}
		float const gx = cx + float(patch.OriginX - TacticalRect.X);
		float const gy = cy + float(patch.OriginY - TacticalRect.Y);
		float const fr = float(r) / 31.0f;
		float const fg = float(g) / 63.0f;
		float const fb = float(b) / 31.0f;
		float const fa = float(std::min(a, 256)) / 256.0f;
		if (inner <= 0.0f) {
			GpuPost_Fx_Ellipse(GPU_FX_GROUND, GPU_FX_ALPHA, gx, gy, rx, ry, soft ? 2.0f : 1.0f, fr, fg, fb, fa);
		} else {
			GpuPost_Fx_Ring(GPU_FX_GROUND, GPU_FX_ALPHA, gx, gy, rx, ry, (inner + 1.0f) * 0.5f, std::max((1.0f - inner) * 0.5f, 0.05f), true, fr, fg, fb, fa);
		}
		return;
	}
	int const x0 = std::max(patch.Clip.X, (int)std::floor(patch.OriginX + cx - rx));
	int const x1 = std::min(patch.Clip.X + patch.Clip.Width - 1, (int)std::ceil(patch.OriginX + cx + rx));
	int const y0 = std::max(patch.Clip.Y, (int)std::floor(patch.OriginY + cy - ry));
	int const y1 = std::min(patch.Clip.Y + patch.Clip.Height - 1, (int)std::ceil(patch.OriginY + cy + ry));
	if (x0 > x1 || y0 > y1) {
		return;
	}
	float const inv_rx = 1.0f / rx;
	float const inv_ry = 1.0f / ry;
	float const mid = (inner + 1.0f) * 0.5f;
	float const half = std::max((1.0f - inner) * 0.5f, 0.05f);
	for (int y = y0; y <= y1; y++) {
		float const dy = (float(y - patch.OriginY) + 0.5f - cy) * inv_ry;
		unsigned short * row = patch.Base + y * patch.Pitch;
		for (int x = x0; x <= x1; x++) {
			float const dx = (float(x - patch.OriginX) + 0.5f - cx) * inv_rx;
			float const d2 = dx * dx + dy * dy;
			if (d2 >= 1.0f) {
				continue;
			}
			float w;
			if (inner <= 0.0f) {
				w = 1.0f - d2;
				if (soft) {
					w *= w;
				}
			} else {
				float const d = std::sqrt(d2);
				w = 1.0f - std::fabs(d - mid) / half;
				if (w <= 0.0f) {
					continue;
				}
				w *= w;
			}
			Hover_Blend(row[x], r, g, b, (int)(alpha * w));
		}
	}
}

}


void HoverFX::Draw_Ground_Effect(Surface & surface, Rect const & window, Point2D const & ground, bool water, bool moving, int dir8, unsigned seed, float strength, UnitClass const * unit)
{
	if (surface.Bytes_Per_Pixel() != 2) {
		return;
	}
	_HoverStrength = std::clamp(static_cast<int>(strength * 256.0f + 0.5f), 0, 256);
	if (_HoverStrength <= 0) {
		return;		// Settled on the ground (or powered down): no cushion, no downwash.
	}
	// GPU world view: it blends into the ground under the vehicle, which the composite does not
	// hold while the GPU draws the world, so the same shapes go to the GPU's ground list.
	bool const gpu = GpuSprite_Skip_Cpu && &surface == CompositeSurface;
	if (gpu && !GpuPost_Fx_Recording()) {
		return;
	}
	// GPU world view: the air cushion shader (shaderfx.h) replaces these shapes; same caller,
	// same on/off rules (it is only reached with a strength above zero, uncloaked).
	if (gpu && ShaderFX::Hover_Cushion(float(window.X + ground.X - TacticalRect.X), float(window.Y + ground.Y - TacticalRect.Y),
		water, moving, dir8, seed, strength, 1.0f, unit)) {
		return;
	}

	Rect const clip = Intersect(window, surface.Get_Rect());
	if (!clip.Is_Valid()) {
		return;
	}
	float const reach = 64.0f;
	float const gx = float(ground.X);
	float const gy = float(ground.Y);
	if (window.X + gx + reach < clip.X || window.X + gx - reach > clip.X + clip.Width ||
		window.Y + gy + reach < clip.Y || window.Y + gy - reach > clip.Y + clip.Height) {
		return;
	}

	void * base = NULL;
	if (!gpu) {
		{
			CompositeDirtyKnownLockScope known_lock;
			base = surface.Lock();
		}
		if (base == NULL) {
			return;
		}
		CompositeDirty_Mark_Surface(&surface, Intersect(clip, Rect(window.X + ground.X - 64, window.Y + ground.Y - 64, 129, 129)));
	}
	HoverPatch patch;
	patch.Base = (unsigned short *)base;
	patch.Pitch = surface.Stride() / 2;
	patch.Clip = clip;
	patch.OriginX = window.X;
	patch.OriginY = window.Y;
	patch.Gpu = gpu;

	// Render clock in ticks, continuous between ticks.
	float const t = float(Frame) - 1.0f + std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
	float const phase = float(seed % 997u) * 0.0063f;

	/*
	**	Downwash. Air pushed down under the hull flattens and darkens the ground (or water)
	**	beneath it, and spills outward: soft translucent dust (or spray) puffs are born at the
	**	hull edge, drift radially outward while they grow, and dissipate. Nothing orbits. When
	**	moving, the wash is left behind the craft: it sits aft of the hull and the puffs spill
	**	mostly backwards and trail away. tools/hoverfx/sim.py mirrors these numbers.
	*/

	// Heading as a unit vector on the ground plane (screen x, screen y doubled to undo the
	// 2:1 isometric squash); aft is its opposite.
	float hx = 0.0f;
	float hy = 0.0f;
	if (moving) {
		static float const _dx[8] = {0.0f, 1.0f, 1.0f, 1.0f, 0.0f, -1.0f, -1.0f, -1.0f};
		static float const _dy[8] = {-1.0f, -1.0f, 0.0f, 1.0f, 1.0f, 1.0f, 0.0f, -1.0f};
		int const d = dir8 & 7;
		hx = _dx[d] - _dy[d];
		hy = _dx[d] + _dy[d];
		float const len = std::sqrt(hx * hx + hy * hy);
		if (len > 0.0f) {
			hx /= len;
			hy /= len;
		} else {
			moving = false;
		}
	}

	float const hull = 13.0f;									// hull edge radius, ground pixels
	float const aft_shift = moving ? 5.0f : 0.0f;
	float const wx = gx - hx * aft_shift;						// wash centre
	float const wy = gy - hy * aft_shift * 0.5f;

	// Flattened, slightly darkened patch right under the hull.
	float const breathe = 0.5f + 0.5f * std::sin(t * 0.21f + phase);
	Hover_Ellipse(patch, wx, wy, hull + 3.0f + 1.5f * breathe, 0.0f, water ? 2 : 4, water ? 8 : 6, water ? 9 : 3, water ? 40 : 44);

	// 565 components: dust is a pale, desaturated sand; spray a blue-white.
	int const cr = water ? 27 : 23;
	int const cg = water ? 58 : 45;
	int const cb = water ? 30 : 17;

	if (water) {
		// Ripple rings pushed outward from the hull, two in flight at once.
		float const period = 26.0f;
		for (int i = 0; i < 2; i++) {
			float const age = std::fmod(t / period + float(i) * 0.5f + phase, 1.0f);
			float const rad = hull * (1.0f + 1.3f * age);
			Hover_Ellipse(patch, wx, wy, rad, 0.78f, cr, cg, cb, int(70.0f * (1.0f - age)));
		}
	} else {
		// Faint pressure ring where the downwash meets the ground.
		Hover_Ellipse(patch, wx, wy, hull + 6.0f, 0.62f, cr, cg, cb, 26);
	}

	// Billowing puffs. Each slot respawns every life ticks at a fresh angle (a hash of the
	// slot, its cycle and the vehicle), so the spill looks irregular without any sim RNG.
	int const puffs = moving ? 7 : 6;
	float const life = water ? 16.0f : (moving ? 18.0f : 24.0f);
	int const peak = water ? 88 : 124;
	for (int i = 0; i < puffs; i++) {
		float const cyc = t / life + float(i) / float(puffs) + phase;
		float const age = cyc - std::floor(cyc);
		unsigned h = unsigned(std::floor(cyc)) * 2654435761u + unsigned(i) * 40503u + seed * 97u;
		h ^= h >> 15;
		h *= 2246822519u;
		h ^= h >> 13;
		float const u = float(h & 0xFFFF) / 65535.0f;
		float const v = float((h >> 16) & 0xFFFF) / 65535.0f;

		float ux;
		float uy;
		float travel = 1.0f;
		if (moving) {
			// Spill aft in a fan of about +-80 degrees; the forward half of the skirt is held
			// in by the craft's own motion.
			float const fan = (u - 0.5f) * 2.8f;
			float const c = std::cos(fan);
			float const s = std::sin(fan);
			ux = -hx * c + hy * s;
			uy = -hy * c - hx * s;
			travel = 0.8f + 0.5f * v;
		} else {
			float const a = (float(i) + u * 0.8f) * (6.2831853f / float(puffs)) + phase * 7.0f + std::floor(cyc) * 2.4f;
			ux = std::cos(a);
			uy = std::sin(a);
			travel = 0.8f + 0.4f * v;
		}

		float const ease = 1.0f - (1.0f - age) * (1.0f - age);
		float const rad = hull * (0.85f + 0.9f * travel * ease);
		float px = wx + ux * rad;
		float py = wy + uy * rad * 0.5f;
		if (moving) {
			// Left behind as the craft flies on.
			px -= hx * 9.0f * age;
			py -= hy * 4.5f * age;
		}
		float const size = (water ? 3.0f : 4.0f) + (water ? 5.0f : 7.0f) * ease;
		float const fade = (1.0f - age) * std::min(1.0f, age * 5.0f);
		Hover_Ellipse(patch, px, py, size, 0.0f, cr, cg, cb, int(float(peak) * fade), true);
	}

	if (!gpu) {
		surface.Unlock();
	}
}
