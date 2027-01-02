/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef TREEBURN_H
#define TREEBURN_H

/*
 * A burning tree in the GPU world view (render only). The burn is drawn on the tree's own sprite
 * (fs_gpusprite.sc Burn_Tree) as char, not as flames: a burn front spreads over the sprite's pixels
 * from the point where it was lit, climbing faster than it spreads sideways or down; behind the front
 * the pixels char, and the parts that burn smoulder with ember specks. Above the crown, glowing embers
 * drift up and away with the wind, and smoke rises (shaderfx.cpp Tree_Flames). As the fire dies down
 * the parts lit first go out first, and the char stays. Pure functions: nothing is stored, saved or
 * read by the simulation. The shader repeats Reach, Ease and the burn-out terms; change them together.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace TreeBurn
{

inline constexpr float CLIMB = 0.55f;				// Distance upward counts this much: the fire climbs faster than it spreads sideways.
inline constexpr int ENGULF_FRAMES = 420;			// Game frames from the first spark to the whole tree burning (28 s at normal speed).
inline constexpr int GROW_FRAMES = 60;				// Game frames a part takes to burn at full strength once the front passed it.
inline constexpr float FIRST_FRONT = 0.12f;			// Share of the tree's reach burning the moment it is lit ...
inline constexpr float FIRST_FRONT_PX = 4.0f;		// ... and at least this many pixels.
inline constexpr float OUT_SPREAD = 0.85f;			// Dying down: a part at reach share u goes out when the fire's level falls below (1 - u) x this ...
inline constexpr float OUT_SOFT = 0.15f;			// ... over this much of the level.
inline constexpr int EMBER_FRAMES = 450;			// Embers glow in the char this long after the fire is out (30 s).
inline constexpr float EMBER_RISE_PX = 34.0f;		// A drifting ember's rise over its life (view pixels) ...
inline constexpr float EMBER_DRIFT_PX = 20.0f;		// ... how far a full wind carries it downwind ...
inline constexpr float EMBER_SWIRL_PX = 4.0f;		// ... and how far it sways from side to side.
inline constexpr float EMBER_FADE_IN = 0.08f;		// Share of its life it takes to brighten.

// Depth-layering constants shared between CPU (terrain.cpp, shaderfx.cpp) and GPU (fs_gpusprite.sc Burn_Tree_Flames).
inline constexpr float CELL_HALF_W = 24.0f;			// Half an isometric cell's screen width (48 px diamond).
inline constexpr float MESH_FLAME_PULL_MIN = 2.0f;	// Minimum pull ahead of a 3D tree's upright plane, depth keys.
inline constexpr float MESH_FLAME_PULL_MAX = 12.0f;	// Strictly below an adjacent SE/SW cell boundary (-16 keys at center).
inline constexpr float MESH_FLAME_TOP_FADE_PX = 16.0f;	// Exterior height above the sprite over which 3D flame pull tapers.
inline constexpr float MESH_FLAME_TOP_KEEP = 0.35f;	// Residual pull share high above a 3D crown.
inline constexpr float SPRITE_FLAME_PULL = 0.5f;	// Sub-key offset ahead of a 2D tree's own opaque depth (D32F).
inline constexpr float GLOW_CORE_MARGIN = 3.0f;		// Core glow pull ahead of a burning tree's upright plane.

struct Shape
{
	float Reach = 0.0f;		// The farthest pixel of the sprite from the point the fire was lit: the front has covered the tree there.
	float Top = 0.0f;		// The silhouette's bounds, sprite frame pixels.
	float Bottom = 0.0f;
	float Left = 0.0f;
	float Right = 0.0f;
};


inline float Smooth(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


/// The fire's distance from the point it was lit to an offset (dx, dy) in sprite pixels, y down.
inline float Reach(float dx, float dy)
{
	if (dy < 0.0f) {
		dy *= CLIMB;
	}
	return std::sqrt(dx * dx + dy * dy);
}


/// The front's progress 0..1 over the engulfing time: quick at first, slowing as it reaches the far side.
inline float Ease(float x)
{
	x = std::clamp(x, 0.0f, 1.0f);
	return 1.0f - (1.0f - x) * (1.0f - x);
}


inline float Ease_Inverse(float y)
{
	y = std::clamp(y, 0.0f, 1.0f);
	return 1.0f - std::sqrt(1.0f - y);
}


/// <summary>
/// Reads a tree sprite frame (mask: w x h, nonzero where the frame has a pixel) for a fire lit at (lit_x,
/// lit_y) in the same pixels: its reach and bounds.
/// </summary>
inline Shape Read_Shape(uint8_t const * mask, int w, int h, float lit_x, float lit_y)
{
	Shape s;
	if (mask == nullptr || w <= 0 || h <= 0 || w > 1024 || h > 1024) {
		return s;
	}
	int left = w;
	int right = -1;
	int high = h;
	int low = -1;
	float reach = 0.0f;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			if (mask[y * w + x] == 0) {
				continue;
			}
			left = std::min(left, x);
			right = std::max(right, x);
			high = std::min(high, y);
			low = std::max(low, y);
			reach = std::max(reach, Reach(static_cast<float>(x) + 0.5f - lit_x, static_cast<float>(y) + 0.5f - lit_y));
		}
	}
	if (right < 0) {
		return s;
	}
	s.Reach = std::max(reach, 1.0f);
	s.Top = static_cast<float>(high);
	s.Bottom = static_cast<float>(low + 1);
	s.Left = static_cast<float>(left);
	s.Right = static_cast<float>(right + 1);
	return s;
}


/// The burn front's distance from the point the fire was lit, age game frames after it was lit, on a tree of this reach.
inline float Front(float age, float reach)
{
	float const first = std::min(std::max(FIRST_FRONT_PX, FIRST_FRONT * reach), reach);
	return first + (reach - first) * Ease(std::max(age, 0.0f) / static_cast<float>(ENGULF_FRAMES));
}


/// The game frame (after the fire was lit) the front reaches a point at this distance.
inline float Reached_At(float distance, float reach)
{
	float const first = std::min(std::max(FIRST_FRONT_PX, FIRST_FRONT * reach), reach);
	if (distance <= first || reach <= first) {
		return 0.0f;
	}
	return Ease_Inverse((distance - first) / (reach - first)) * static_cast<float>(ENGULF_FRAMES);
}


/// 1 while a part at this distance burns and 0 once it is out: fade is the fire's level, 1 while it burns, falling
/// to 0 as it dies down, so the parts lit first go out first.
inline float Still_Burning(float distance, float reach, float fade)
{
	float const u = (reach > 0.0f) ? std::clamp(distance / reach, 0.0f, 1.0f) : 0.0f;
	return std::clamp((std::clamp(fade, 0.0f, 1.0f) - (1.0f - u) * OUT_SPREAD) / OUT_SOFT, 0.0f, 1.0f);
}


/// <summary>
/// Strength 0..1 of the fire at a point this far from where it was lit, age game frames after: it grows once
/// the front has passed and goes out as the fire dies down (fade 1 .. 0).
/// </summary>
inline float Level_At(float distance, float reach, float age, float fade)
{
	float const grow = Smooth((age - Reached_At(distance, reach)) / static_cast<float>(GROW_FRAMES));
	float const first = (distance <= std::max(FIRST_FRONT_PX, FIRST_FRONT * reach)) ? 0.35f : 0.0f;
	return std::max(grow, first * (age >= 0.0f ? 1.0f : 0.0f)) * Still_Burning(distance, reach, fade);
}


/// <summary>
/// The share 0..1 of the tree that burns (drives the fire's glow and light): the fire's strength over the
/// tree's area, taken in rings round the point it was lit.
/// </summary>
inline float Burning_Share(float reach, float age, float fade)
{
	if (reach <= 0.0f) {
		return 0.0f;
	}
	constexpr int RINGS = 8;
	float sum = 0.0f;
	float weight = 0.0f;
	for (int i = 0; i < RINGS; i++) {
		float const u = (static_cast<float>(i) + 0.5f) / static_cast<float>(RINGS);
		sum += u * Level_At(u * reach, reach, age, fade);
		weight += u;
	}
	return sum / weight;
}


/// The heat 0..1 of the hottest part of the tree (drives the smoke): the strongest level over rings round the point it was lit.
inline float Heat(float reach, float age, float fade)
{
	if (reach <= 0.0f) {
		return 0.0f;
	}
	constexpr int RINGS = 8;
	float heat = 0.0f;
	for (int i = 0; i < RINGS; i++) {
		float const u = (static_cast<float>(i) + 0.5f) / static_cast<float>(RINGS);
		heat = std::max(heat, Level_At(u * reach, reach, age, fade));
	}
	return heat;
}


struct Ember
{
	float Dx = 0.0f;		// Offset from where it left the crown, view pixels (y down).
	float Dy = 0.0f;
	float Glow = 0.0f;		// Brightness 0..1.
	float Cool = 0.0f;		// 0 a bright amber .. 1 a dull red about to go out.
	float Size = 0.0f;		// Radius share 0..1.
};


/// <summary>
/// A glowing ember u (0..1) of the way through its life, lofted by the fire's heat: it rises quickly at first and
/// then floats, carried downwind (east -1..1) and swaying gently, cooling from amber to red and dimming as it goes.
/// lift and sway (0..1) vary one ember from the next.
/// </summary>
inline Ember Ember_At(float u, float lift, float sway, float east)
{
	constexpr float TWO_PI = 6.2831853f;
	u = std::clamp(u, 0.0f, 1.0f);
	Ember e;
	float const loft = 1.0f - std::pow(1.0f - u, 1.6f);
	e.Dy = -EMBER_RISE_PX * (0.6f + 0.6f * std::clamp(lift, 0.0f, 1.0f)) * loft;
	e.Dx = std::clamp(east, -1.0f, 1.0f) * EMBER_DRIFT_PX * u * (0.5f + 0.5f * u)
		+ EMBER_SWIRL_PX * u * std::sin(TWO_PI * (1.3f * u + sway));
	e.Glow = std::min(1.0f, u / EMBER_FADE_IN) * std::pow(1.0f - u, 1.3f);
	e.Cool = u;
	e.Size = 1.0f - 0.45f * u;
	return e;
}


/// Glow 0..1 of the embers left in the char, frames after the fire went out.
inline float Ember_Glow(int frames_out)
{
	if (frames_out < 0 || frames_out >= EMBER_FRAMES) {
		return 0.0f;
	}
	float const u = static_cast<float>(frames_out) / static_cast<float>(EMBER_FRAMES);
	return (1.0f - u) * (1.0f - u);
}


/// Linear lateral taper: 1 at the tree's foot column, falling to 0 at the cell's east/west corners (+-24 px).
inline float Taper_X(float dx_from_foot)
{
	return std::clamp(1.0f - std::abs(dx_from_foot) / CELL_HALF_W, 0.0f, 1.0f);
}


/// Upright plane depth intercept at row 0 (matches fs_gpumesh.sc own_key and CfxDepth::Upright):
/// key(row) = Upright_Key0(foot_y, z_off) + row / 3.
inline float Upright_Key0(float foot_y, float z_off)
{
	return 32768.0f + z_off - foot_y * (4.0f / 3.0f);
}


/// Upright plane depth key at tactical screen row (smaller = nearer viewer).
inline float Upright_Key(float foot_y, float z_off, float row)
{
	return Upright_Key0(foot_y, z_off) + row * (1.0f / 3.0f);
}


/// Horizontal-only depth pull (keys) needed for a 3D tree's flames to clear its nearest foliage without double-counting height.
/// max_horiz_rows is max(0.5 * INV_SQRT2 * (wx - wy)) over the posed mesh.
inline float Mesh_Horiz_Pull(float max_horiz_rows)
{
	float const horiz = std::max(0.0f, max_horiz_rows);
	return std::clamp(horiz * (4.0f / 3.0f) + 1.0f, MESH_FLAME_PULL_MIN, MESH_FLAME_PULL_MAX);
}


/// Depth key for a 3D burning tree's flames-only fragment (matches fs_gpusprite.sc Burn_Tree_Flames).
inline float Mesh_Flame_Key(float key0, float row, float dx_from_foot, float local_y, float mesh_pull)
{
	float const taper_x = Taper_X(dx_from_foot);
	float const above = std::clamp(-local_y / MESH_FLAME_TOP_FADE_PX, 0.0f, 1.0f);
	float const taper_top = 1.0f - (1.0f - MESH_FLAME_TOP_KEEP) * above;
	return key0 + std::floor(row) * (1.0f / 3.0f) - mesh_pull * taper_x * taper_top;
}


/// Depth key for a 2D burning tree's flames fragment (matches fs_gpusprite.sc Burn_Tree_Flames).
/// Covered pixels stay SPRITE_FLAME_PULL ahead of the tree's own opaque depth; exterior flames in empty air
/// clamp back to at least the tree's upright cell plane so they never pierce buildings in front.
inline float Sprite_Flame_Key(float sprite_key, float key0, float row, float cover)
{
	float z = sprite_key - SPRITE_FLAME_PULL;
	if (cover <= 0.01f && key0 > 100.0f) {
		z = std::max(z, key0 + std::floor(row) * (1.0f / 3.0f));
	}
	return z;
}


/// Depth offset z for an upright GpuCfx_Box (s.Upright = true) centered at screen row cy so every row r on the quad
/// has key = Upright_Key(foot_y, z_off, r) - margin.
inline float Upright_Cfx_Offset(float foot_y, float z_off, float cy, float margin)
{
	return z_off - margin - (foot_y - cy) * (4.0f / 3.0f);
}


/// Screen row where the upright plane Upright_Key(foot_y, ground_z - 1, r) - margin meets the ground glow plane
/// 32768 - r + ground_z - 1: above this row the tree glow follows the upright plane; below it follows the ground plane.
inline float Glow_Flat_Row(float foot_y, float margin)
{
	return foot_y + 0.75f * std::max(0.0f, margin);
}

}

#endif
