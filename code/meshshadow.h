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
#include <cstring>

/*
 * Directional orthographic shadow map math for the real-time GPU 3D mesh renderer.
 * Operates in isotropic world space:
 *   wx = DrawX + INV_SQRT2 * (local_x + local_y)
 *   wy = 2 * (DrawY + 0.86602540 * base_h) + INV_SQRT2 * (local_x - local_y)
 *   wz = local_z + base_h
 * so the sun direction sun.Ground[0..2] maps identically without skew or re-rotation.
 */
namespace GpuMeshShadow {

constexpr int MAP_SIZE = 2048;
constexpr float MIN_SUN_Z = 0.35f;
constexpr float XY_PAD = 16.0f;
constexpr float Z_PAD = 32.0f;
constexpr float MIN_SPAN = 64.0f;
constexpr float SPAN_SPARE = 1.10f;		// A new span is this much more than what casts needs,
constexpr float SPAN_LOOSE = 1.35f;		// and it is kept until it is more than so much of it.

struct Basis
{
	float U[3] = { 1.0f, 0.0f, 0.0f };
	float V[3] = { 0.0f, 1.0f, 0.0f };
	float L[3] = { 0.0f, 0.0f, 1.0f };	// Unit vector toward the sun.
	float ShadowShiftX = 0.0f;			// Screen px right per mesh unit height.
	float ShadowShiftY = 0.0f;			// Screen px down per mesh unit height.
	float Uniforms[4][4] = {};			// u_meshShadow[0..3].
};

struct Bounds
{
	float Lo[3] = { 1.0e30f, 1.0e30f, 1.0e30f };
	float Hi[3] = { -1.0e30f, -1.0e30f, -1.0e30f };
	bool Any = false;

	void Expand_Point(float x, float y, float z)
	{
		Lo[0] = std::min(Lo[0], x);
		Lo[1] = std::min(Lo[1], y);
		Lo[2] = std::min(Lo[2], z);
		Hi[0] = std::max(Hi[0], x);
		Hi[1] = std::max(Hi[1], y);
		Hi[2] = std::max(Hi[2], z);
		Any = true;
	}

	void Expand_Box(float x0, float y0, float z0, float x1, float y1, float z1)
	{
		Expand_Point(std::min(x0, x1), std::min(y0, y1), std::min(z0, z1));
		Expand_Point(std::max(x0, x1), std::max(y0, y1), std::max(z0, z1));
	}
};

inline void Cross(float const a[3], float const b[3], float out[3])
{
	out[0] = a[1] * b[2] - a[2] * b[1];
	out[1] = a[2] * b[0] - a[0] * b[2];
	out[2] = a[0] * b[1] - a[1] * b[0];
}

inline float Dot(float const a[3], float const b[3])
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline void Normalize(float v[3])
{
	float const len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
	if (len > 1.0e-6f) {
		v[0] /= len;
		v[1] /= len;
		v[2] /= len;
	}
}

inline void Build_Basis(float sun_gx, float sun_gy, float sun_gz, Basis & out)
{
	out = Basis();
	float l[3] = {
		std::isfinite(sun_gx) ? sun_gx : 0.0f,
		std::isfinite(sun_gy) ? sun_gy : 0.0f,
		std::isfinite(sun_gz) ? sun_gz : 1.0f
	};
	float raw_len = std::sqrt(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
	if (raw_len < 1.0e-5f) {
		l[0] = -1.0f;
		l[1] = 0.2f;
		l[2] = 1.0f;
		raw_len = std::sqrt(l[0] * l[0] + l[1] * l[1] + l[2] * l[2]);
	}
	l[0] /= raw_len;
	l[1] /= raw_len;
	l[2] /= raw_len;
	if (l[2] < MIN_SUN_Z) {
		float const xy_len = std::hypot(l[0], l[1]);
		float const xy_target = std::sqrt(std::max(1.0f - MIN_SUN_Z * MIN_SUN_Z, 0.0f));
		if (xy_len > 1.0e-5f) {
			float const s = xy_target / xy_len;
			l[0] *= s;
			l[1] *= s;
			l[2] = MIN_SUN_Z;
		} else {
			l[0] = 0.0f;
			l[1] = 0.0f;
			l[2] = 1.0f;
		}
	}
	out.L[0] = l[0];
	out.L[1] = l[1];
	out.L[2] = l[2];

	float const up_ref[3] = {
		(std::fabs(l[1]) > 0.9f) ? 1.0f : 0.0f,
		(std::fabs(l[1]) > 0.9f) ? 0.0f : 1.0f,
		0.0f
	};
	Cross(up_ref, out.L, out.U);
	Normalize(out.U);
	Cross(out.L, out.U, out.V);
	Normalize(out.V);

	out.ShadowShiftX = -out.L[0] / out.L[2];
	out.ShadowShiftY = -0.5f * out.L[1] / out.L[2];
}

/*
 * Lays the map over the casters. The edges of the shadows follow its grid. Both of these keep that where it was: kept_span holds the map's
 * width from one picture to the next, and origin is the place of the picture's corner on the ground, in the units of wx and wy.
 */
inline void Finalize(Basis & b, Bounds const & bounds, int map_size, bool origin_bottom_left, float * kept_span = nullptr, double const * origin = nullptr)
{
	std::memset(b.Uniforms, 0, sizeof(b.Uniforms));
	if (!bounds.Any || map_size <= 0) {
		return;
	}

	float u_lo = 1.0e30f, u_hi = -1.0e30f;
	float v_lo = 1.0e30f, v_hi = -1.0e30f;
	float l_lo = 1.0e30f, l_hi = -1.0e30f;
	for (int i = 0; i < 8; ++i) {
		float const p[3] = {
			(i & 1) ? bounds.Hi[0] : bounds.Lo[0],
			(i & 2) ? bounds.Hi[1] : bounds.Lo[1],
			(i & 4) ? bounds.Hi[2] : bounds.Lo[2]
		};
		float const u = Dot(p, b.U);
		float const v = Dot(p, b.V);
		float const l = Dot(p, b.L);
		u_lo = std::min(u_lo, u);
		u_hi = std::max(u_hi, u);
		v_lo = std::min(v_lo, v);
		v_hi = std::max(v_hi, v);
		l_lo = std::min(l_lo, l);
		l_hi = std::max(l_hi, l);
	}

	u_lo -= XY_PAD;
	u_hi += XY_PAD;
	v_lo -= XY_PAD;
	v_hi += XY_PAD;
	l_lo -= Z_PAD;
	l_hi += Z_PAD;

	float span = std::max({ u_hi - u_lo, v_hi - v_lo, MIN_SPAN });
	if (kept_span != nullptr) {
		if (*kept_span < span || *kept_span > SPAN_LOOSE * span) {
			*kept_span = SPAN_SPARE * span;
		}
		span = *kept_span;
	}
	float const z_range = std::max(l_hi - l_lo, MIN_SPAN);
	float const texel_world = span / float(map_size);

	auto const on_grid = [texel_world, origin](float lo, float hi, float const axis[3]) {
		double const off = (origin != nullptr) ? double(axis[0]) * origin[0] + double(axis[1]) * origin[1] : 0.0;
		return float(std::floor((0.5 * (double(lo) + double(hi)) + off) / double(texel_world)) * double(texel_world) - off);
	};
	float const u_center = on_grid(u_lo, u_hi, b.U);
	float const v_center = on_grid(v_lo, v_hi, b.V);
	float const u_min = u_center - 0.5f * span;
	float const v_min = v_center - 0.5f * span;

	b.Uniforms[0][0] = b.U[0] / span;
	b.Uniforms[0][1] = b.U[1] / span;
	b.Uniforms[0][2] = b.U[2] / span;
	b.Uniforms[0][3] = -u_min / span;

	b.Uniforms[1][0] = b.V[0] / span;
	b.Uniforms[1][1] = b.V[1] / span;
	b.Uniforms[1][2] = b.V[2] / span;
	b.Uniforms[1][3] = -v_min / span;

	// Depth 0 is closest to the sun (max dot(p, L)); depth 1 is farthest (min dot(p, L)).
	b.Uniforms[2][0] = -b.L[0] / z_range;
	b.Uniforms[2][1] = -b.L[1] / z_range;
	b.Uniforms[2][2] = -b.L[2] / z_range;
	b.Uniforms[2][3] = l_hi / z_range;

	b.Uniforms[3][0] = origin_bottom_left ? 2.0f : 1.0f;
	b.Uniforms[3][1] = 1.0f / float(map_size);
	b.Uniforms[3][2] = texel_world;
	b.Uniforms[3][3] = 1.35f * texel_world / z_range;
}

struct DrapeResult
{
	float OwnKey = 0.0f;
	float Over = 0.0f;
	bool Draped = false;
};

/*
 * Per-pixel 2.5D terrain-depth shadow draping (mirrors fs_gpumesh.sc Mode 6).
 * Given pixel offset (px, py) from the caster's ground shadow anchor, flat ground depth key
 * (0x8000 + ShadowZAdjust - floor(tact_px.y)), near_bias (2 for units, 4 for buildings), and
 * the terrain-only depth key at this pixel (32767 - tact_px.y - H_terrain_px):
 *   delta_h = flat_key - terrain_key ~= H_terrain_px - H_caster_px.
 * Drapes onto continuous slopes (both uphill and downhill) while refusing vertical foreground
 * cliffs (delta_h > max_climb -> stays occluded) and elevated bridge drops for mobile units
 * (delta_h < -max_drop -> stays on the bridge deck). A shadow read from the shadow map (is_mapped)
 * is right at any height, so it lies on whatever ground the pixel shows. Falls back to the planar
 * ground normal strictly when no terrain depth sample is available.
 */
inline DrapeResult Drape_Depth(
	float px,
	float py,
	float flat_key,
	float near_bias,
	float terrain_key,
	float caster_climb,
	bool has_terrain_depth,
	float const ground_n[3],
	bool is_mapped)
{
	DrapeResult out;
	out.OwnKey = flat_key - near_bias;
	out.Over = 0.0f;
	out.Draped = false;

	if (has_terrain_depth) {
		float const delta_h = flat_key - terrain_key;
		float const ax = std::fabs(px);
		float const max_climb = std::min(
			5.0f + 0.58f * ax + 1.08f * std::max(py, 0.0f) + 0.55f * std::max(-py, 0.0f),
			std::max(caster_climb, 16.0f));
		float const max_drop = std::min(6.0f + 0.58f * ax + 1.08f * std::max(-py, 0.0f) + 0.55f * std::max(py, 0.0f), 30.0f);
		if (is_mapped || (delta_h >= -max_drop && delta_h <= max_climb)) {
			out.OwnKey = terrain_key - near_bias;
			out.Over = delta_h * 1.15470054f;
			out.Draped = true;
		}
		return out;
	}

	if (ground_n != nullptr && ground_n[2] > 0.0f) {
		float const denom = std::max(ground_n[2] + 1.22474487f * (ground_n[0] - ground_n[1]), 0.2f);
		float const over = std::clamp(
			-(0.70710678f * px * (ground_n[0] + ground_n[1]) + 1.41421356f * py * (ground_n[0] - ground_n[1])) / denom,
			-24.0f, 24.0f);
		out.Over = over;
		out.OwnKey -= std::max(0.86602540f * over, 1.15470054f * over);
	}
	return out;
}

}	// namespace GpuMeshShadow
