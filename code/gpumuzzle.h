/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

struct GpuPostRect;

/*
 * Muzzle flames of the 3D vehicles (gpumesh.h): one quad per flame along the barrel, its picture worked out in
 * shaders/gpumuzzle_flame.sh. Any drawer that knows its muzzle and its barrel's direction can add one. Render-only.
 */
struct GpuMuzzleFlash
{
	float X = 0.0f, Y = 0.0f;			// The muzzle on the tactical picture, 1x pixels.
	float AxisX = 1.0f, AxisY = 0.0f;	// What one pixel of flame covers on the picture (shorter than 1 toward the viewer).
	float Key = 0.0f, KeyStep = 0.0f;	// World depth key at the muzzle and its change per pixel of flame.
	float Length = 14.0f;				// Of the tongue, 1x pixels.
	float Radius = 2.2f;				// Of the ball of fire at the muzzle, 1x pixels.
	float Age = 0.0f;					// 0 the shot .. 1 gone.
	float Seed = 0.0f;					// 0 .. 1, another one for every shot.
	float Rgb[3] = { 1.0f, 0.90f, 0.66f };
	float Power = 1.0f;
	int ClipX0 = 0, ClipY0 = 0, ClipX1 = 0, ClipY1 = 0;	// Tactical pixels.
};

/*
 * Puts a flame at a muzzle given in mesh axes (pixels from the unit's draw point, z up) with the barrel's unit direction:
 * the view of vs_gpumesh.sc and its depth key. key_base is 0x8000 + the unit's z adjust.
 */
inline void GpuMuzzle_Place(GpuMuzzleFlash & f, float draw_x, float draw_y, float key_base, float const muzzle[3], float const dir[3])
{
	float const h = 0.70710678f;
	auto const right = [&](float const v[3]) { return h * (v[0] + v[1]); };
	auto const up = [&](float const v[3]) { return 0.5f * h * (v[1] - v[0]) + 0.86602540f * v[2]; };
	f.X = draw_x + right(muzzle);
	f.Y = draw_y - up(muzzle);
	f.AxisX = right(dir);
	f.AxisY = -up(dir);
	f.Key = key_base - f.Y - 1.15470054f * muzzle[2] - 2.0f;
	f.KeyStep = -f.AxisY - 1.15470054f * dir[2];
}

// A flame's quad on the tactical picture: the corners' places along and across the barrel, and the depth there.
struct GpuMuzzleQuad
{
	float DirX = 1.0f, DirY = 0.0f;		// The barrel's direction on the picture.
	float Seen = 0.0f;					// The tongue's length on the picture.
	float Facing = 0.0f;				// 0 from the side .. 1 along the line of sight.
	float Along[2] = {};				// From behind the muzzle to beyond the tip.
	float Across = 0.0f;
	float Key[2] = {};					// At Along[0] and Along[1].
};

inline GpuMuzzleQuad GpuMuzzle_Quad(GpuMuzzleFlash const & f)
{
	float const REACH = 1.45f;			// Room for the longest tongue ...
	float const HALO = 3.2f;			// ... and for the glow, in radii.
	GpuMuzzleQuad q;
	float const share = std::sqrt(f.AxisX * f.AxisX + f.AxisY * f.AxisY);
	if (share > 1.0e-3f) {
		q.DirX = f.AxisX / share;
		q.DirY = f.AxisY / share;
	}
	q.Facing = std::sqrt(std::max(0.0f, 1.0f - share * share));
	q.Seen = f.Length * std::min(share, 1.0f);
	q.Along[0] = -HALO * f.Radius;
	q.Along[1] = REACH * q.Seen + HALO * f.Radius;
	q.Across = HALO * f.Radius + 0.25f * q.Seen;
	// A tongue seen end on has no length to spread its depth over: the flame then stands at its middle.
	float const span = std::max(q.Seen, 2.0f * f.Radius);
	float const middle = 0.5f * (1.0f - q.Seen / span) * f.Length;
	for (int i = 0; i < 2; ++i) {
		float const t = std::clamp(q.Along[i], -f.Radius, span) * (f.Length / span) * (q.Seen / span) + middle;
		q.Key[i] = f.Key + f.KeyStep * t - 0.57735027f * f.Radius;
	}
	return q;
}

void GpuMuzzle_Begin_Frame(void);
bool GpuMuzzle_Add(GpuMuzzleFlash const & flash);
bool GpuMuzzle_Has_Draws(void);

// At 1x, on the finished world after its lights and the weather and under the shroud and the interface, inside the pieces
// (frame pixels). depth_tex: the world depth target (w x h); origin: the tactical view's place in the frame.
void GpuMuzzle_Submit_World(uint16_t view_id, int origin_x, int origin_y, GpuPostRect const * pieces, int piece_count,
	uint16_t depth_tex, int w, int h, float brightness);

struct GpuMuzzleZoom
{
	uint16_t SceneTex, DepthTex, GeomTex;	// GeomTex: the world G-buffer with the meshes' marks, or an invalid handle.
	int SceneW, SceneH, TactW, TactH;
	float Left, Top;						// The zoomed part's corner, tactical pixels.
	float ZoomX, ZoomY;
	int WorldX, WorldY;						// The tactical view's place in the scene.
	int DstX, DstY, DstW, DstH;
	float KeyMiddle, KeyScale;				// The meshes' depth in this view is 0.5 + (key - middle) * scale ...
	float DepthScale;						// ... in the slab of the view's depth range that holds their nearest sample.
};

// In the camera zoom at the screen's own resolution, over the meshes just drawn into the same view.
void GpuMuzzle_Submit_Zoom(uint16_t view_id, GpuMuzzleZoom const & zoom);

void GpuMuzzle_Shutdown(void);
