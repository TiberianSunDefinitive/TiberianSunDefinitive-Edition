/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef COLLAPSESURF_H
#define COLLAPSESURF_H

/*
 * A destroyed structure's body broken by the surfaces its picture shows (collapsefx.cpp, GPU world view, render
 * only). Pure: no engine types.
 *
 * The structure is a row of boxes standing on its body cells. The light pass's body box (tactical.cpp
 * Gpu_Light_Body_Box) gives each screen column of the art the height whose back roof edge meets the column's top
 * pixel, with plateaus narrower than a chimney removed. Columns of like height make one block; a block is the box
 * cut to its screen strip. A strip's edges are upright planes along the view, seen edge-on, so they show no face of
 * their own. Every pixel of the picture then lies on one plane of one block:
 *   - the roof (Z = the block's height),
 *   - the front-left wall (Y = Y1) or the front-right wall (X = X1),
 *   - the planes on the two back edges above the roof (chimneys, masts, a tower's tip: what the opening removed),
 *   - the strips left and right of the box, and the apron below its front edges (static, two convex pieces).
 * Every panel's piece is a convex polygon (Inside and the drawing's fans rely on it).
 * Each plane is cut into panels along its own axes (wall joints and courses, roof slabs), each panel moves in 3D,
 * and since the camera is orthographic its piece of the picture is the affine image of the panel.
 *
 * Variant CRUSH: each wall column crushes floor by floor from the top and bulges out; the roof comes down onto it.
 * Variant FALL: each wall breaks in two, the lower half leans out and the upper half falls out flat; the roof drops
 * inside in tilted slabs. Both end with the heap sinking behind the footprint's front edges.
 */

#include "collapsemath.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>

namespace CollapseSurf
{

enum Variant {
	VARIANT_NONE = 0,		// Today's upright slabs (collapsefx.cpp Draw_Band_Part).
	VARIANT_CRUSH = 1,
	VARIANT_FALL = 2
};

enum Face { F_APRON, F_SPIRE_L, F_SPIRE_R, F_ROOF, F_WALL_R, F_WALL_L, F_SIDE_L, F_SIDE_R };

inline constexpr int MAX_BLOCKS = 4;
inline constexpr int MAX_PANELS = 160;
inline constexpr int POLY_MAX = 16;
inline constexpr float CELL = 256.0f;			// Leptons per cell.
inline constexpr float BIG = 6000.0f;			// Leptons: "to the edge of the picture".
inline constexpr float DEG = 0.017453293f;
inline constexpr float STEP_MIN = 40.0f;		// Leptons: a roof step under this (or STEP_SHARE of the height) is one block.
inline constexpr float STEP_SHARE = 0.18f;
inline constexpr int BLOCK_MIN_PX = 12;			// A block is at least this many screen columns wide.

struct V2 { float x, y; };
struct Aff3 { float m[3][4]; };

/// The boxes, leptons from the foundation's top corner (the point the picture is centred on).
struct Box
{
	float X0 = 0.0f, Y0 = 0.0f, X1 = 0.0f, Y1 = 0.0f;
	float Zpx = 0.1f;							// Pixels a lepton of height rises.
	int Blocks = 0;
	float Left[MAX_BLOCKS] = {};				// Each block's screen strip, pixels from the canvas centre.
	float Right[MAX_BLOCKS] = {};
	float Tall[MAX_BLOCKS] = {};				// Leptons.
	float MaxTall = 0.0f;
	uint32_t Seed = 0;
	int Variant = VARIANT_NONE;
	int Mode = CollapseMath::COLLAPSE_SINK;
};

struct Panel
{
	int Face = F_APRON;
	int Blk = -1;								// Its block (its strip clips it), -1: none.
	int N = 4;
	float P[6][3] = {};
	int Row = 0, Col = 0, Rows = 1;
	Aff3 M = {};
};

/// A convex polygon of at most POLY_MAX corners.
struct Poly
{
	V2 v[POLY_MAX];
	int n = 0;
	void Push(V2 p) { if (n < POLY_MAX) { v[n++] = p; } }
};


inline Aff3 Identity(void)
{
	Aff3 a = {};
	a.m[0][0] = a.m[1][1] = a.m[2][2] = 1.0f;
	return a;
}

/// a after b.
inline Aff3 Mul(Aff3 const & a, Aff3 const & b)
{
	Aff3 r = {};
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 4; j++) {
			float v = (j == 3) ? a.m[i][3] : 0.0f;
			for (int k = 0; k < 3; k++) {
				v += a.m[i][k] * b.m[k][j];
			}
			r.m[i][j] = v;
		}
	}
	return r;
}

inline Aff3 Translate(float x, float y, float z)
{
	Aff3 a = Identity();
	a.m[0][3] = x;
	a.m[1][3] = y;
	a.m[2][3] = z;
	return a;
}

/// About the unit axis (ax, ay, az) through (px, py, pz), right-handed.
inline Aff3 Rotate(float ax, float ay, float az, float th, float px, float py, float pz)
{
	float const c = std::cos(th), s = std::sin(th), k = 1.0f - c;
	Aff3 r = Identity();
	r.m[0][0] = c + ax * ax * k;      r.m[0][1] = ax * ay * k - az * s; r.m[0][2] = ax * az * k + ay * s;
	r.m[1][0] = ay * ax * k + az * s; r.m[1][1] = c + ay * ay * k;      r.m[1][2] = ay * az * k - ax * s;
	r.m[2][0] = az * ax * k - ay * s; r.m[2][1] = az * ay * k + ax * s; r.m[2][2] = c + az * az * k;
	return Mul(Translate(px, py, pz), Mul(r, Translate(-px, -py, -pz)));
}

/// z' = s z + dz.
inline Aff3 Squash(float s, float dz)
{
	Aff3 a = Identity();
	a.m[2][2] = s;
	a.m[2][3] = dz;
	return a;
}

inline void Apply(Aff3 const & a, float const * p, float * o)
{
	for (int i = 0; i < 3; i++) {
		o[i] = a.m[i][0] * p[0] + a.m[i][1] * p[1] + a.m[i][2] * p[2] + a.m[i][3];
	}
}

/// Leptons from the foundation's top corner to pixels from the canvas centre.
inline V2 Proj(Box const & b, float const * p)
{
	return { (p[0] - p[1]) * (24.0f / 256.0f), (p[0] + p[1]) * (12.0f / 256.0f) - p[2] * b.Zpx };
}

/// Screen x of the box's left corner (X0, Y1) and right corner (X1, Y0).
inline float Left_Edge(Box const & b) { return (b.X0 - b.Y1) * (24.0f / 256.0f); }
inline float Right_Edge(Box const & b) { return (b.X1 - b.Y0) * (24.0f / 256.0f); }


/*
 * The blocks: heights[i] is the roof (leptons) of screen column i, whose left edge is roof_x + i pixels from the
 * canvas centre. Columns inside the box's strip are grouped where the roof steps by more than STEP_MIN or STEP_SHARE
 * of the height. A block narrower than BLOCK_MIN_PX joins the neighbour nearest in height and takes its height (what
 * stood higher on it is then art above that roof: a back plane). Neighbours that end up within a step of each other
 * join, and at most MAX_BLOCKS stay (the two nearest in height join first). A block is as tall as its tallest
 * column. No column: one block of tall.
 */
inline int Segment(float const * heights, int n, int roof_x, float tall, Box & b)
{
	float const lo = Left_Edge(b), hi = Right_Edge(b);
	int first[64], last[64];
	float top[64];
	int count = 0;
	float const thr = std::max(STEP_MIN, STEP_SHARE * tall);
	float ref = 0.0f;
	for (int i = 0; i < n && heights != nullptr; i++) {
		float const cx = static_cast<float>(roof_x + i) + 0.5f;
		if (cx < lo || cx > hi) {
			continue;
		}
		float const h = std::clamp(heights[i], 0.0f, tall);
		if (count == 0 || std::fabs(h - ref) > thr) {
			if (count == 64) {
				break;
			}
			first[count] = i;
			last[count] = i;
			top[count] = h;
			ref = h;
			count++;
		} else {
			last[count - 1] = i;
			top[count - 1] = std::max(top[count - 1], h);
		}
	}
	auto join = [&](int k, float height) {	// k and k + 1 become one block of that height.
		last[k] = last[k + 1];
		top[k] = height;
		for (int j = k + 1; j + 1 < count; j++) {
			first[j] = first[j + 1];
			last[j] = last[j + 1];
			top[j] = top[j + 1];
		}
		count--;
	};
	for (bool again = true; again && count > 1;) {
		again = false;
		for (int k = 0; k < count; k++) {
			if (last[k] - first[k] + 1 >= BLOCK_MIN_PX) {
				continue;
			}
			int with = k - 1;
			if (k == 0 || (k + 1 < count && std::fabs(top[k + 1] - top[k]) < std::fabs(top[k - 1] - top[k]))) {
				with = k + 1;
			}
			join(std::min(k, with), top[with]);
			again = true;
			break;
		}
	}
	for (int k = 0; k + 1 < count;) {
		if (std::fabs(top[k + 1] - top[k]) <= thr) {
			join(k, std::max(top[k], top[k + 1]));
		} else {
			k++;
		}
	}
	while (count > MAX_BLOCKS) {
		int best = 0;
		for (int k = 1; k + 1 < count; k++) {
			if (std::fabs(top[k + 1] - top[k]) < std::fabs(top[best + 1] - top[best])) {
				best = k;
			}
		}
		join(best, std::max(top[best], top[best + 1]));
	}
	b.MaxTall = 0.0f;
	if (count == 0) {
		b.Blocks = 1;
		b.Left[0] = lo;
		b.Right[0] = hi;
		b.Tall[0] = tall;
		b.MaxTall = tall;
		return 1;
	}
	b.Blocks = count;
	for (int k = 0; k < count; k++) {
		b.Left[k] = (k == 0) ? lo : static_cast<float>(roof_x + first[k]);
		b.Right[k] = (k + 1 == count) ? hi : static_cast<float>(roof_x + last[k] + 1);
		b.Tall[k] = std::max(top[k], 24.0f);
		b.MaxTall = std::max(b.MaxTall, b.Tall[k]);
	}
	return count;
}


inline float H(Box const & b, int face, int blk, int row, int col, int k)
{
	uint32_t const f = static_cast<uint32_t>(face) + 8u * static_cast<uint32_t>(blk + 1);
	return CollapseMath::Hash01(b.Seed, 7919u * f + 613u * static_cast<uint32_t>(row) + 31u * static_cast<uint32_t>(col) + static_cast<uint32_t>(k) + 101u);
}

inline float Fall(float u)
{
	u = std::clamp(u, 0.0f, 1.0f);
	return u * u;
}

/// [a, b] cut into about (b - a) / step pieces (1 .. max), the cuts moved by up to jitter of a piece.
inline int Splits(float a, float b, float step, float jitter, uint32_t seed, float * out, int max)
{
	int const n = std::clamp(static_cast<int>(std::lround((b - a) / step)), 1, max);
	out[0] = a;
	for (int i = 1; i < n; i++) {
		float const u = (static_cast<float>(i) + (CollapseMath::Hash01(seed, static_cast<uint32_t>(i)) - 0.5f) * jitter) / static_cast<float>(n);
		out[i] = a + (b - a) * u;
	}
	out[n] = b;
	return n;
}

inline bool Is_Rigid_Topple(Box const & b)
{
	return b.Variant == VARIANT_CRUSH && b.Mode == CollapseMath::COLLAPSE_TOPPLE && b.MaxTall >= 90.0f;
}

inline float Topple_Split_Z(Box const & b)
{
	float const max_split = std::max(24.0f, b.MaxTall - 28.0f);
	return std::clamp(b.MaxTall * (0.34f + 0.12f * CollapseMath::Hash01(b.Seed, 51u)), 24.0f, max_split);
}

inline float Topple_Side(Box const & b)
{
	return (CollapseMath::Hash01(b.Seed, 99u) < 0.5f) ? -1.0f : 1.0f;
}

inline float Topple_Tip_Start(void)
{
	return CollapseMath::Look::DELAY_S * 0.65f;
}

inline float Topple_Impact_Time(Box const & b)
{
	(void)b;
	return Topple_Tip_Start() + 0.82f;
}

inline void Topple_Pivot(Box const & b, float & px, float & py)
{
	float const cx = 0.5f * (b.X0 + b.X1);
	float const cy = 0.5f * (b.Y0 + b.Y1);
	if (b.Blocks <= 0) {
		px = cx;
		py = cy;
		return;
	}
	int tall_blk = 0;
	for (int k = 1; k < b.Blocks; k++) {
		if (b.Tall[k] > b.Tall[tall_blk]) {
			tall_blk = k;
		}
	}
	float const sx_mid = 0.5f * (b.Left[tall_blk] + b.Right[tall_blk]);
	float const du = (sx_mid - (cx - cy) * (24.0f / 256.0f)) * (256.0f / 24.0f);
	px = cx + 0.5f * du;
	py = cy - 0.5f * du;
}

inline void Topple_Landing_Point(Box const & b, float & wx, float & wy)
{
	float const split_z = Topple_Split_Z(b);
	float const reach = 0.65f * std::max(0.0f, b.MaxTall - split_z);
	float const side = Topple_Side(b);
	float px = 0.0f, py = 0.0f;
	Topple_Pivot(b, px, py);
	wx = px + side * 0.70710678f * reach + 85.0f;
	wy = py - side * 0.70710678f * reach + 85.0f;
}

inline int Wall_Rows(Box const & b, float tall)
{
	if (Is_Rigid_Topple(b)) {
		return (tall > Topple_Split_Z(b) + 12.0f) ? 2 : 1;
	}
	if (b.Variant == VARIANT_CRUSH) {
		return (tall >= 150.0f) ? 3 : 2;
	}
	return (tall >= 120.0f) ? 2 : 1;
}

/// A wall column's row cuts, z[0] = 0 .. z[rows] = tall.
inline void Row_Cuts(Box const & b, int face, int blk, int col, float tall, float * z)
{
	int const rows = Wall_Rows(b, tall);
	z[0] = 0.0f;
	if (Is_Rigid_Topple(b) && rows == 2) {
		z[1] = std::clamp(Topple_Split_Z(b), 12.0f, std::max(12.0f, tall - 12.0f));
		z[2] = tall;
		return;
	}
	for (int r = 1; r < rows; r++) {
		z[r] = tall * (static_cast<float>(r) + (H(b, face, blk, r, col, 9) - 0.5f) * 0.45f) / static_cast<float>(rows);
	}
	z[rows] = tall;
}

/// The panel's corners projected unmoved.
inline Poly Outline(Box const & b, Panel const & q)
{
	Poly poly;
	for (int k = 0; k < q.N; k++) {
		poly.Push(Proj(b, q.P[k]));
	}
	return poly;
}

/// Keeps a x + b y + d >= 0.
inline void Clip(Poly & poly, float a, float bb, float d)
{
	Poly out;
	int const n = poly.n;
	for (int i = 0; i < n; i++) {
		V2 const p = poly.v[i];
		V2 const q = poly.v[(i + 1) % n];
		float const dp = a * p.x + bb * p.y + d;
		float const dq = a * q.x + bb * q.y + d;
		if (dp >= 0.0f) {
			out.Push(p);
		}
		if ((dp > 0.0f && dq < 0.0f) || (dp < 0.0f && dq > 0.0f)) {	// A corner on the line is kept once.
			float const s = dp / (dp - dq);
			out.Push({ p.x + (q.x - p.x) * s, p.y + (q.y - p.y) * s });
		}
	}
	poly = out;
}

inline float Area(Poly const & poly)
{
	float a = 0.0f;
	for (int i = 0; i < poly.n; i++) {
		V2 const p = poly.v[i], q = poly.v[(i + 1) % poly.n];
		a += p.x * q.y - q.x * p.y;
	}
	return std::fabs(a) * 0.5f;
}

/// Strictly inside a convex polygon (either winding).
inline bool Inside(Poly const & poly, V2 p)
{
	if (poly.n < 3) {
		return false;
	}
	int pos = 0, neg = 0;
	for (int i = 0; i < poly.n; i++) {
		V2 const a = poly.v[i], c = poly.v[(i + 1) % poly.n];
		if (a.x == c.x && a.y == c.y) {
			continue;
		}
		float const cr = (c.x - a.x) * (p.y - a.y) - (c.y - a.y) * (p.x - a.x);
		if (cr > 0.0f) {
			pos++;
		} else if (cr < 0.0f) {
			neg++;
		} else {
			return false;
		}
	}
	return pos == 0 || neg == 0;
}

/// The part of the picture a panel owns: its unmoved outline cut to its block's strip.
inline Poly Region(Box const & b, Panel const & q)
{
	Poly poly = Outline(b, q);
	if (q.Blk >= 0) {
		Clip(poly, 1.0f, 0.0f, -b.Left[q.Blk]);
		Clip(poly, -1.0f, 0.0f, b.Right[q.Blk]);
	}
	return poly;
}


/*
 * The panels of every block, drawn in this order: apron, back planes, roofs, right walls, left walls, sides (front
 * faces cover the roof while they stand). Panels that miss their block's strip are left out. Returns the count.
 */
inline int Build(Box const & b, Panel * out)
{
	int n = 0;
	auto add = [&](int face, int blk, int row, int col, int rows, std::initializer_list<float> v) {
		if (n >= MAX_PANELS) {
			return;
		}
		Panel p;
		p.Face = face;
		p.Blk = blk;
		p.Row = row;
		p.Col = col;
		p.Rows = rows;
		p.N = static_cast<int>(v.size() / 3);
		int i = 0;
		for (float const f : v) {
			p.P[i / 3][i % 3] = f;
			i++;
		}
		p.M = Identity();
		if (blk >= 0) {
			Poly const r = Region(b, p);
			if (r.n < 3 || Area(r) < 0.01f) {
				return;
			}
		}
		out[n++] = p;
	};
	float const x0 = b.X0, y0 = b.Y0, x1 = b.X1, y1 = b.Y1;
	// Below the two front edges: two convex pieces (as one the V under the front corner would not be convex).
	add(F_APRON, -1, 0, 0, 1, { x0, y1, 0.0f, x1, y1, 0.0f, x1, y1, -BIG, x0, y1, -BIG });
	add(F_APRON, -1, 0, 1, 1, { x1, y1, 0.0f, x1, y0, 0.0f, x1, y0, -BIG, x1, y1, -BIG });
	float xs[9], ys[9];
	int const nx = Splits(x0, x1, CELL, 0.5f, b.Seed + 11u, xs, 8);
	int const ny = Splits(y0, y1, CELL, 0.5f, b.Seed + 23u, ys, 8);
	for (int k = 0; k < b.Blocks; k++) {
		float const T = b.Tall[k];
		for (int j = 0; j < ny; j++) {
			add(F_SPIRE_L, k, 0, j, 1, { x0, ys[j + 1], T, x0, ys[j], T, x0, ys[j], T + BIG, x0, ys[j + 1], T + BIG });
		}
		for (int i = 0; i < nx; i++) {
			add(F_SPIRE_R, k, 0, i, 1, { xs[i], y0, T, xs[i + 1], y0, T, xs[i + 1], y0, T + BIG, xs[i], y0, T + BIG });
		}
	}
	float rx[5], ry[5];
	int const rnx = Splits(x0, x1, std::max(CELL, (x1 - x0) / 3.0f), 0.6f, b.Seed + 37u, rx, 3);
	int const rny = Splits(y0, y1, std::max(CELL, (y1 - y0) / 3.0f), 0.6f, b.Seed + 41u, ry, 3);
	for (int k = 0; k < b.Blocks; k++) {
		float const T = b.Tall[k];
		for (int j = 0; j < rny; j++) {
			for (int i = 0; i < rnx; i++) {
				add(F_ROOF, k, j, i, 1, { rx[i], ry[j], T, rx[i + 1], ry[j], T, rx[i + 1], ry[j + 1], T, rx[i], ry[j + 1], T });
			}
		}
	}
	float z[5];
	for (int k = 0; k < b.Blocks; k++) {
		float const T = b.Tall[k];
		int const rows = Wall_Rows(b, T);
		for (int j = 0; j < ny; j++) {
			Row_Cuts(b, F_WALL_R, k, j, T, z);
			for (int r = 0; r < rows; r++) {
				add(F_WALL_R, k, r, j, rows, { x1, ys[j], z[r], x1, ys[j + 1], z[r], x1, ys[j + 1], z[r + 1], x1, ys[j], z[r + 1] });
			}
		}
	}
	for (int k = 0; k < b.Blocks; k++) {
		float const T = b.Tall[k];
		int const rows = Wall_Rows(b, T);
		for (int i = 0; i < nx; i++) {
			Row_Cuts(b, F_WALL_L, k, i, T, z);
			for (int r = 0; r < rows; r++) {
				add(F_WALL_L, k, r, i, rows, { xs[i], y1, z[r], xs[i + 1], y1, z[r], xs[i + 1], y1, z[r + 1], xs[i], y1, z[r + 1] });
			}
		}
	}
	add(F_SIDE_L, -1, 0, 0, 1, { x0 - BIG, y1, -BIG, x0, y1, -BIG, x0, y1, BIG, x0 - BIG, y1, BIG });
	add(F_SIDE_R, -1, 0, 0, 1, { x1, y0, -BIG, x1, y0 - BIG, -BIG, x1, y0 - BIG, BIG, x1, y0, BIG });
	return n;
}


/// CRUSH: share of its height a crushed row keeps at t.
inline float Crush(Box const & b, int face, int blk, int row, int col, int rows, float t)
{
	float const start = CollapseMath::Look::DELAY_S + 0.10f + static_cast<float>(rows - 1 - row) * 0.22f + 0.18f * H(b, face, blk, row, col, 0);
	float const rest = 0.10f + 0.10f * H(b, face, blk, row, col, 1);
	float const main_fall = Fall((t - start) / 0.55f);
	float const settle_creep = 0.06f * std::clamp((t - (start + 0.55f)) / 1.25f, 0.0f, 1.0f);
	return std::max(0.05f, 1.0f - (1.0f - rest) * main_fall - rest * settle_creep);
}

/// CRUSH: the height a column of crushed rows keeps.
inline float Crushed_Top(Box const & b, int face, int blk, int col, float tall, float t)
{
	int const rows = Wall_Rows(b, tall);
	float top = 0.0f;
	for (int r = 0; r < rows; r++) {
		top += (tall / static_cast<float>(rows)) * Crush(b, face, blk, r, col, rows, t);
	}
	return top;
}

/// Shared rigid hinge transform for the upper sheared block of a toppling tower.
inline Aff3 Topple_Upper_Motion(Box const & b, float t)
{
	float const t_tip = Topple_Tip_Start();
	if (t <= t_tip) {
		return Identity();
	}
	float const side = Topple_Side(b);
	float const split_z = Topple_Split_Z(b);
	float px = 0.0f, py = 0.0f;
	Topple_Pivot(b, px, py);
	// Rotate around the horizontal camera-depth axis so depth (X+Y) stays invariant and the spire tips sideways down.
	float const ax = 0.70710678f;
	float const ay = 0.70710678f;
	float const u = std::clamp((t - t_tip) / 0.82f, 0.0f, 1.0f);
	float const theta = side * (82.0f * DEG) * (u * u);
	float const fwd = 85.0f * (u * u);
	float const drop_z = split_z * 0.85f * (u * u * u);
	float const t_imp = Topple_Impact_Time(b);
	float bounce_z = 0.0f;
	if (t > t_imp && t < t_imp + 0.24f) {
		float const bu = (t - t_imp) / 0.24f;
		bounce_z = 22.0f * std::sin(3.1415927f * bu) * (1.0f - bu);
	}
	return Mul(Translate(fwd, fwd, -drop_z + bounce_z), Rotate(ax, ay, 0.0f, theta, px, py, split_z));
}

inline bool Is_Topple_Upper_Panel(Box const & b, Panel const & q)
{
	if (!Is_Rigid_Topple(b) || q.Blk < 0) {
		return false;
	}
	float const T = b.Tall[q.Blk];
	if (T <= Topple_Split_Z(b) + 12.0f) {
		return false;
	}
	if (q.Face == F_WALL_L || q.Face == F_WALL_R) {
		return q.Row >= 1;
	}
	return q.Face == F_ROOF || q.Face == F_SPIRE_L || q.Face == F_SPIRE_R;
}

/// Pre-collapse tremor in leptons, strictly zero at t <= 0.02 and after DELAY_S.
inline void Tremor_Offset(Box const & b, float t, float & tx, float & ty)
{
	float const t0 = CollapseMath::Look::DELAY_S;
	if (t <= 0.02f || t >= t0) {
		tx = 0.0f;
		ty = 0.0f;
		return;
	}
	float const u = std::clamp((t - 0.02f) / std::max(0.01f, t0 - 0.02f), 0.0f, 1.0f);
	float const env = std::sin(3.1415927f * u);
	float const amp = 6.0f * env * (0.45f + 0.55f * u);
	float const ph = CollapseMath::Hash01(b.Seed, 333u) * 6.2831853f;
	tx = std::sin(67.0f * t + ph) * amp;
	ty = std::cos(53.0f * t + ph * 1.3f) * amp;
}

/// FALL: a wall column's lower piece turning out about its foot.
inline Aff3 Lower_Motion(Box const & b, int face, int blk, int col, int rows, float t, float const * foot, float ax, float ay, float speed_mult = 1.0f)
{
	float const start = CollapseMath::Look::DELAY_S + 0.12f / speed_mult + 0.35f / speed_mult * H(b, face, blk, 0, col, 0);
	float const most = (rows > 1) ? (22.0f + 26.0f * H(b, face, blk, 0, col, 1)) * DEG : (80.0f + 8.0f * H(b, face, blk, 0, col, 1)) * DEG;
	return Rotate(ax, ay, 0.0f, most * Fall((t - start) * speed_mult / 0.95f), foot[0], foot[1], foot[2]);
}

/// Per-panel sink stagger inside [sink_start, sink_start + SINK_S]; reaches full depth at t >= sink_start + SINK_S.
inline float Panel_Sink_Leptons(Box const & b, Panel const & q, float t, float sink_start, float depth)
{
	if (t <= sink_start || depth <= 0.0f) {
		return 0.0f;
	}
	if (t >= sink_start + 1.3f) {
		return depth;
	}
	float const st = 0.28f * H(b, q.Face, q.Blk, q.Row, q.Col, 15);
	float const dur = std::max(0.45f, 1.3f - st);
	return depth * Fall((t - (sink_start + st)) / dur);
}

inline float Panel_Ground_Margin(Box const & b, Panel const & q, float base_margin)
{
	if (q.Face == F_APRON) {
		return base_margin;
	}
	float const jitter = (H(b, q.Face, q.Blk, q.Row, q.Col, 21) * 2.0f - 1.0f) * 28.0f;
	return std::max(16.0f, base_margin + jitter);
}

/// Every panel's motion at t seconds after death, the heap sunk by sink leptons.
inline void Move(Box const & b, float t, Panel * p, int n, float sink)
{
	float const t0 = CollapseMath::Look::DELAY_S;
	float trem_x = 0.0f, trem_y = 0.0f;
	Tremor_Offset(b, t, trem_x, trem_y);
	bool const rigid_topple = Is_Rigid_Topple(b);
	bool const crush_implode = (b.Variant == VARIANT_CRUSH && b.Mode == CollapseMath::COLLAPSE_IMPLODE);
	bool const crush_blowout = (b.Variant == VARIANT_CRUSH && b.Mode == CollapseMath::COLLAPSE_BLOWOUT);
	Aff3 const topple_m = rigid_topple ? Topple_Upper_Motion(b, t) : Identity();
	float const t_imp = rigid_topple ? Topple_Impact_Time(b) : 999.0f;
	float const box_cx = 0.5f * (b.X0 + b.X1);
	float const box_cy = 0.5f * (b.Y0 + b.Y1);

	for (int i = 0; i < n; i++) {
		Panel & q = p[i];
		q.M = Identity();
		if (q.Face == F_APRON) {
			continue;
		}
		if (rigid_topple && Is_Topple_Upper_Panel(b, q)) {
			q.M = topple_m;
			if (t > t_imp) {
				float const su = std::clamp((t - t_imp) / 0.25f, 0.0f, 1.0f);
				float const ease = su * (2.0f - su);
				float const sx = (H(b, q.Face, q.Blk, q.Row, q.Col, 27) * 2.0f - 1.0f) * 22.0f * ease;
				float const sy = (H(b, q.Face, q.Blk, q.Row, q.Col, 28) * 2.0f - 1.0f) * 22.0f * ease;
				float const tilt = (H(b, q.Face, q.Blk, q.Row, q.Col, 29) * 2.0f - 1.0f) * 8.0f * DEG * ease;
				float const phi = H(b, q.Face, q.Blk, q.Row, q.Col, 30) * 6.2831853f;
				float pc[3] = { 0.0f, 0.0f, 0.0f };
				for (int k = 0; k < q.N; k++) {
					pc[0] += q.P[k][0];
					pc[1] += q.P[k][1];
					pc[2] += q.P[k][2];
				}
				float const invn = 1.0f / static_cast<float>(std::max(1, q.N));
				pc[0] *= invn;
				pc[1] *= invn;
				pc[2] *= invn;
				float mpc[3];
				Apply(topple_m, pc, mpc);
				q.M = Mul(Translate(sx, sy, 0.0f), Mul(Rotate(std::cos(phi), std::sin(phi), 0.0f, tilt, mpc[0], mpc[1], mpc[2]), topple_m));
			}
			if (sink > 0.0f) {
				q.M = Mul(Translate(0.0f, 0.0f, -sink), q.M);
			}
			continue;
		}
		float const T = (q.Blk >= 0) ? b.Tall[q.Blk] : b.MaxTall;
		if (q.Face == F_WALL_L || q.Face == F_WALL_R) {
			float const nx = (q.Face == F_WALL_R) ? 1.0f : 0.0f;
			float const ny = (q.Face == F_WALL_L) ? 1.0f : 0.0f;
			float const ax = -ny, ay = nx;		// Up x outward: the axis an outward fall turns about.
			if (b.Variant == VARIANT_FALL || crush_blowout) {
				float const spd = crush_blowout ? 1.25f : 1.0f;
				float const throw_mult = crush_blowout ? 1.2f : 1.0f;
				if (q.Row == 0) {
					q.M = Lower_Motion(b, q.Face, q.Blk, q.Col, q.Rows, t, q.P[0], ax, ay, spd);
				} else {
					float h0[3] = { (q.P[0][0] + q.P[1][0]) * 0.5f, (q.P[0][1] + q.P[1][1]) * 0.5f, q.P[0][2] };
					float foot[3] = { q.P[0][0], q.P[0][1], 0.0f };
					Aff3 const lower = Lower_Motion(b, q.Face, q.Blk, q.Col, q.Rows, t, foot, ax, ay, spd);
					float hl[3];
					Apply(lower, h0, hl);
					float const start = t0 * (crush_blowout ? 0.55f : 1.0f) + (0.30f / spd) * H(b, q.Face, q.Blk, 1, q.Col, 0);
					float const dur = 0.85f / spd;
					float const e = Fall((t - start) / dur);
					float const th = (78.0f + 10.0f * H(b, q.Face, q.Blk, 1, q.Col, 1)) * DEG * e;
					float const out = 0.30f * throw_mult * (q.P[2][2] - q.P[0][2]) * e;
					float const land_t = start + dur;
					float bounce_z = 0.0f;
					if (t > land_t && t < land_t + 0.22f) {
						float const bu = (t - land_t) / 0.22f;
						bounce_z = (crush_blowout ? 20.0f : 14.0f) * std::sin(3.1415927f * bu) * (1.0f - bu);
					}
					float const tx = hl[0] + nx * out - h0[0];
					float const ty = hl[1] + ny * out - h0[1];
					float const tz = hl[2] * (1.0f - e) - h0[2] + bounce_z;
					q.M = Mul(Translate(tx, ty, tz), Rotate(ax, ay, 0.0f, th, h0[0], h0[1], h0[2]));
				}
			} else if (crush_implode) {
				float z[5];
				Row_Cuts(b, q.Face, q.Blk, q.Col, T, z);
				float const delay_t = t + -0.15f;
				float base = 0.0f;
				for (int r = 0; r < q.Row; r++) {
					base += (z[r + 1] - z[r]) * Crush(b, q.Face, q.Blk, r, q.Col, q.Rows, delay_t);
				}
				float const s = Crush(b, q.Face, q.Blk, q.Row, q.Col, q.Rows, delay_t);
				Aff3 const squash = Squash(s, base - s * z[q.Row]);
				float const inward = -(1.0f - s) * T * 0.08f * (0.4f + H(b, q.Face, q.Blk, q.Row, q.Col, 2));
				float const tilt = -(6.0f + 10.0f * H(b, q.Face, q.Blk, q.Row, q.Col, 3)) * DEG * (1.0f - s);
				Aff3 const lean = Rotate(ax, ay, 0.0f, tilt, q.P[0][0], q.P[0][1], base);
				q.M = Mul(Translate(nx * inward, ny * inward, 0.0f), Mul(lean, squash));
			} else {
				float z[5];
				Row_Cuts(b, q.Face, q.Blk, q.Col, T, z);
				float const t_use = rigid_topple ? (t - 0.10f) : t;
				float base = 0.0f;
				for (int r = 0; r < q.Row; r++) {
					base += (z[r + 1] - z[r]) * Crush(b, q.Face, q.Blk, r, q.Col, q.Rows, t_use);
				}
				float const s = Crush(b, q.Face, q.Blk, q.Row, q.Col, q.Rows, t_use);
				Aff3 const squash = Squash(s, base - s * z[q.Row]);
				float const bulge = (1.0f - s) * T * 0.10f * (0.4f + H(b, q.Face, q.Blk, q.Row, q.Col, 2));
				float const tilt = (14.0f * H(b, q.Face, q.Blk, q.Row, q.Col, 3) - 4.0f) * DEG * (1.0f - s);
				Aff3 const lean = Rotate(ax, ay, 0.0f, tilt, q.P[0][0], q.P[0][1], base);
				q.M = Mul(Translate(nx * bulge, ny * bulge, 0.0f), Mul(lean, squash));
			}
		} else if (q.Face == F_ROOF) {
			float cx = 0.0f, cy = 0.0f;
			for (int k = 0; k < 4; k++) {
				cx += q.P[k][0] * 0.25f;
				cy += q.P[k][1] * 0.25f;
			}
			int const id = q.Row * 4 + q.Col;
			float const phi = 6.2831853f * H(b, F_ROOF, q.Blk, 0, id, 2);
			float drop = 0.0f, th = 0.0f;
			float rx = std::cos(phi), ry = std::sin(phi);
			if (b.Variant == VARIANT_FALL) {
				float const start = t0 + 0.30f + 0.30f * H(b, F_ROOF, q.Blk, 0, id, 0);
				float const e = Fall((t - start) / 0.70f);
				float const rest = T * (0.10f + 0.14f * H(b, F_ROOF, q.Blk, 0, id, 1));
				drop = (T - rest) * e;
				th = (6.0f + 16.0f * H(b, F_ROOF, q.Blk, 0, id, 3)) * DEG * e;
			} else if (crush_blowout) {
				float const hscale = std::clamp(T / 120.0f, 0.35f, 1.0f);
				float const heave_h = (42.0f + 26.0f * H(b, F_ROOF, q.Blk, 0, id, 1)) * hscale;
				if (t < 0.18f) {
					float const hu = std::clamp(t / 0.18f, 0.0f, 1.0f);
					drop = -heave_h * std::sin(1.5707963f * hu);
					th = (5.0f + 10.0f * H(b, F_ROOF, q.Blk, 0, id, 3)) * hscale * DEG * hu;
				} else {
					float const e = Fall((t - 0.18f) / 0.68f);
					float const rest = T * (0.08f + 0.10f * H(b, F_ROOF, q.Blk, 0, id, 0));
					drop = -heave_h * (1.0f - e) + (T - rest) * e;
					th = ((5.0f + 10.0f * H(b, F_ROOF, q.Blk, 0, id, 3)) + (12.0f + 18.0f * H(b, F_ROOF, q.Blk, 0, id, 3)) * e) * hscale * DEG;
				}
			} else if (crush_implode) {
				float const start = t0 * 0.65f + 0.22f * H(b, F_ROOF, q.Blk, 0, id, 0);
				float const e = Fall((t - start) / 0.62f);
				float const rest = T * (0.08f + 0.10f * H(b, F_ROOF, q.Blk, 0, id, 1));
				drop = (T - rest) * e;
				// Tilt inward toward box center so roof slabs cave into the cavity first.
				float const dx = box_cx - cx;
				float const dy = box_cy - cy;
				float const dlen = std::sqrt(dx * dx + dy * dy);
				if (dlen > 1.0f) {
					rx = -dy / dlen;
					ry = dx / dlen;
				}
				th = (8.0f + 18.0f * H(b, F_ROOF, q.Blk, 0, id, 3)) * DEG * e;
			} else {
				float const top = Crushed_Top(b, F_ROOF, q.Blk, id, T, t);
				drop = T - top;
				th = (3.0f + 9.0f * H(b, F_ROOF, q.Blk, 0, id, 3)) * DEG * (1.0f - top / T);
			}
			q.M = Mul(Translate(0.0f, 0.0f, -drop), Rotate(rx, ry, 0.0f, th, cx, cy, T));
		} else if (q.Face == F_SPIRE_L || q.Face == F_SPIRE_R) {
			// What stands on the back edges goes down with the roof and falls forward onto it.
			float const ax = (q.Face == F_SPIRE_L) ? 0.0f : -1.0f;
			float const ay = (q.Face == F_SPIRE_L) ? 1.0f : 0.0f;
			float drop = 0.0f, th = 0.0f;
			if (b.Variant == VARIANT_FALL || crush_blowout) {
				float const start = t0 + 0.30f + 0.25f * H(b, q.Face, q.Blk, 0, q.Col, 0);
				float const e = Fall((t - start) / 0.80f);
				drop = T * (0.80f + 0.10f * H(b, q.Face, q.Blk, 0, q.Col, 1)) * e;
				th = (30.0f + 45.0f * H(b, q.Face, q.Blk, 0, q.Col, 2)) * DEG * e;
			} else {
				float const top = Crushed_Top(b, q.Face, q.Blk, q.Col, T, t);
				drop = T - top;
				th = (20.0f + 35.0f * H(b, q.Face, q.Blk, 0, q.Col, 2)) * DEG * (1.0f - top / T);
			}
			q.M = Mul(Translate(0.0f, 0.0f, -drop), Rotate(ax, ay, 0.0f, th, q.P[0][0], q.P[0][1], q.P[0][2]));
		} else if (q.Face == F_SIDE_L || q.Face == F_SIDE_R) {
			// Beside the box: moves with the wall's end piece (first block on the left, last on the right).
			int const wall = (q.Face == F_SIDE_L) ? F_WALL_L : F_WALL_R;
			int const blk = (q.Face == F_SIDE_L) ? 0 : b.Blocks - 1;
			for (int k = 0; k < i; k++) {
				if (p[k].Face == wall && p[k].Blk == blk && p[k].Col == 0 && p[k].Row == 0) {
					q.M = p[k].M;
					break;
				}
			}
		}
		if ((trem_x != 0.0f || trem_y != 0.0f) && q.Face != F_SIDE_L && q.Face != F_SIDE_R) {
			q.M = Mul(Translate(trem_x, trem_y, 0.0f), q.M);
		}
		if (sink > 0.0f && q.Face != F_SIDE_L && q.Face != F_SIDE_R) {	// The sides copy a wall's move, sink included.
			q.M = Mul(Translate(0.0f, 0.0f, -sink), q.M);
		}
	}
}


/// The picture's map for a panel: moved = A unmoved + B (pixels from the canvas centre). False when edge-on.
/// back: the panel's outer face has turned away from the camera.
inline bool Panel_Map(Box const & b, Panel const & q, float * A, V2 & B, bool & back)
{
	float mv[6][3];
	for (int k = 0; k < q.N; k++) {
		Apply(q.M, q.P[k], mv[k]);
	}
	V2 const u0 = Proj(b, q.P[0]), u1 = Proj(b, q.P[1]), u3 = Proj(b, q.P[q.N - 1]);
	V2 const w0 = Proj(b, mv[0]), w1 = Proj(b, mv[1]), w3 = Proj(b, mv[q.N - 1]);
	float const e1x = u1.x - u0.x, e1y = u1.y - u0.y, e2x = u3.x - u0.x, e2y = u3.y - u0.y;
	float const f1x = w1.x - w0.x, f1y = w1.y - w0.y, f2x = w3.x - w0.x, f2y = w3.y - w0.y;
	float const det = e1x * e2y - e2x * e1y;
	if (std::fabs(det) < 1e-4f) {
		return false;
	}
	A[0] = (f1x * e2y - f2x * e1y) / det;
	A[1] = (-f1x * e2x + f2x * e1x) / det;
	A[2] = (f1y * e2y - f2y * e1y) / det;
	A[3] = (-f1y * e2x + f2y * e1x) / det;
	B = { w0.x - (A[0] * u0.x + A[1] * u0.y), w0.y - (A[2] * u0.x + A[3] * u0.y) };
	float const detf = f1x * f2y - f2x * f1y;
	back = (detf * det) < 0.0f;
	return std::fabs(A[0] * A[3] - A[1] * A[2]) > 1e-3f;
}

/// The point of the panel's plane drawn at s (unmoved), and where the move takes it.
inline void Panel_Point(Box const & b, Panel const & q, V2 s, float * before, float * after)
{
	V2 const u0 = Proj(b, q.P[0]), u1 = Proj(b, q.P[1]), u3 = Proj(b, q.P[q.N - 1]);
	float const e1x = u1.x - u0.x, e1y = u1.y - u0.y, e2x = u3.x - u0.x, e2y = u3.y - u0.y;
	float const det = e1x * e2y - e2x * e1y;
	float al = 0.0f, be = 0.0f;
	if (std::fabs(det) > 1e-4f) {
		float const dx = s.x - u0.x, dy = s.y - u0.y;
		al = (dx * e2y - e2x * dy) / det;
		be = (e1x * dy - dx * e1y) / det;
	}
	for (int i = 0; i < 3; i++) {
		before[i] = q.P[0][i] + al * (q.P[1][i] - q.P[0][i]) + be * (q.P[q.N - 1][i] - q.P[0][i]);
	}
	Apply(q.M, before, after);
}

/// Depth key change of a point moved from before to after (smaller is nearer): a ground row nearer per row forward,
/// an upright surface a third of a row nearer per row of height.
inline int Key_Shift(Box const & b, float const * before, float const * after)
{
	float const rows = ((after[0] + after[1]) - (before[0] + before[1])) * (12.0f / 256.0f);
	float const rise = (after[2] - before[2]) * b.Zpx;
	return static_cast<int>(std::lround(-rows - rise / 3.0f));
}

/// The heap's ground line: margin leptons past the footprint's front edges; keeps what is above both.
inline void Cut_Ground(Box const & b, Poly & poly, float margin)
{
	float const c1 = 2.0f * (b.Y1 + margin) * (12.0f / 256.0f);
	float const c2 = 2.0f * (b.X1 + margin) * (12.0f / 256.0f);
	Clip(poly, 0.5f, -1.0f, c1);
	Clip(poly, -0.5f, -1.0f, c2);
}

/// The heap's ground line's screen row at screen column x (pixels from the canvas centre).
inline float Ground_Row(Box const & b, float x, float margin)
{
	float const c1 = 2.0f * (b.Y1 + margin) * (12.0f / 256.0f);
	float const c2 = 2.0f * (b.X1 + margin) * (12.0f / 256.0f);
	return std::min(0.5f * x + c1, -0.5f * x + c2);
}

/// How far past the footprint's front edges the heap reaches (leptons): fallen walls lie outside it.
inline float Margin(Box const & b)
{
	bool const wide = b.Variant == VARIANT_FALL || Is_Rigid_Topple(b)
		|| (b.Variant == VARIANT_CRUSH && b.Mode == CollapseMath::COLLAPSE_BLOWOUT);
	return wide ? (1.05f * b.MaxTall + 64.0f) : (0.30f * b.MaxTall + 64.0f);
}

/// When the heap starts to sink, and how long it takes (seconds after death).
inline float Sink_Start(Box const & b)
{
	bool const longer = b.Variant == VARIANT_FALL || Is_Rigid_Topple(b);
	return CollapseMath::Look::DELAY_S + (longer ? 2.3f : 1.9f);
}
inline constexpr float SINK_S = 1.3f;

/// Smooth 3D normal-based relighting multiplier for a moving panel, bounded in [0.25, 1.32].
inline float Panel_Light_Scale(Box const & b, Panel const & q, float const * sun_world, float sink_u)
{
	if (q.Face == F_APRON) {
		return std::clamp(1.0f - 0.50f * std::clamp(sink_u, 0.0f, 1.0f), 0.25f, 1.32f);
	}
	auto cross_norm = [](float const * a, float const * c, float const * d, float * out) {
		float const e1x = c[0] - a[0], e1y = c[1] - a[1], e1z = c[2] - a[2];
		float const e2x = d[0] - a[0], e2y = d[1] - a[1], e2z = d[2] - a[2];
		out[0] = e1y * e2z - e1z * e2y;
		out[1] = e1z * e2x - e1x * e2z;
		out[2] = e1x * e2y - e1y * e2x;
		float const len = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
		if (len < 1e-4f) {
			return false;
		}
		out[0] /= len;
		out[1] /= len;
		out[2] /= len;
		return true;
	};
	float mv[6][3];
	for (int k = 0; k < q.N; k++) {
		Apply(q.M, q.P[k], mv[k]);
	}
	float n_rest[3], n_now[3];
	if (!cross_norm(q.P[0], q.P[1], q.P[q.N - 1], n_rest) || !cross_norm(mv[0], mv[1], mv[q.N - 1], n_now)) {
		return std::clamp(1.0f - 0.50f * std::clamp(sink_u, 0.0f, 1.0f), 0.25f, 1.32f);
	}
	float const vz = (24.0f / 256.0f) / std::max(b.Zpx, 0.02f);
	float const vlen = std::sqrt(2.0f + vz * vz);
	float const vx = 1.0f / vlen, vy = 1.0f / vlen, vzz = vz / vlen;
	if (n_rest[0] * vx + n_rest[1] * vy + n_rest[2] * vzz < 0.0f) {
		n_rest[0] = -n_rest[0]; n_rest[1] = -n_rest[1]; n_rest[2] = -n_rest[2];
		n_now[0] = -n_now[0];   n_now[1] = -n_now[1];   n_now[2] = -n_now[2];
	}
	float sx = 0.5f, sy = -0.3f, sz = 0.8f;
	if (sun_world != nullptr) {
		float const sl = std::sqrt(sun_world[0] * sun_world[0] + sun_world[1] * sun_world[1] + sun_world[2] * sun_world[2]);
		if (sl > 1e-4f) {
			sx = sun_world[0] / sl;
			sy = sun_world[1] / sl;
			sz = sun_world[2] / sl;
		}
	}
	float const ndl_rest = n_rest[0] * sx + n_rest[1] * sy + n_rest[2] * sz;
	float const ndl_now = n_now[0] * sx + n_now[1] * sy + n_now[2] * sz;
	float const sun_mod = 1.0f + 0.42f * (ndl_now - ndl_rest);
	float const view_cos = n_now[0] * vx + n_now[1] * vy + n_now[2] * vzz;
	float const tu = std::clamp((view_cos + 0.15f) / 0.30f, 0.0f, 1.0f);
	float const smooth = tu * tu * (3.0f - 2.0f * tu);
	float const face_mod = 0.62f + 0.38f * smooth;
	float z_avg = 0.0f;
	for (int k = 0; k < q.N; k++) {
		z_avg += mv[k][2];
	}
	z_avg /= static_cast<float>(std::max(1, q.N));
	float const h_share = std::clamp(z_avg / std::max(b.MaxTall, 1.0f), 0.0f, 1.0f);
	float const pit_ao = 0.90f + 0.10f * h_share;
	float const sink_dim = 1.0f - 0.45f * std::clamp(sink_u, 0.0f, 1.0f);
	return std::clamp(sun_mod * face_mod * pit_ao * sink_dim, 0.38f, 1.32f);
}

/// Builds inset dark interior core panels (up to 3 per block) so panel gaps reveal solid mass instead of empty space.
inline int Build_Core(Box const & b, float t, float sink, Panel * out, int max_out)
{
	if (out == nullptr || max_out <= 0) {
		return 0;
	}
	bool const blowout = (b.Variant == VARIANT_CRUSH && b.Mode == CollapseMath::COLLAPSE_BLOWOUT);
	float const inset_x = blowout ? std::min(28.0f, 0.10f * (b.X1 - b.X0)) : std::min(38.0f, 0.16f * (b.X1 - b.X0));
	float const inset_y = blowout ? std::min(28.0f, 0.10f * (b.Y1 - b.Y0)) : std::min(38.0f, 0.16f * (b.Y1 - b.Y0));
	float const cx0 = b.X0 + inset_x;
	float const cx1 = b.X1 - inset_x;
	float const cy0 = b.Y0 + inset_y;
	float const cy1 = b.Y1 - inset_y;
	if (cx1 - cx0 < 8.0f || cy1 - cy0 < 8.0f) {
		return 0;
	}
	int n = 0;
	auto add = [&](int face, int blk, float rest_h, float cur_h, std::initializer_list<float> v) {
		if (n >= max_out || rest_h <= 4.0f) {
			return;
		}
		Panel p;
		p.Face = face;
		p.Blk = blk;
		p.N = static_cast<int>(v.size() / 3);
		int i = 0;
		for (float const f : v) {
			p.P[i / 3][i % 3] = f;
			i++;
		}
		p.M = Squash(cur_h / rest_h, -sink * 1.15f);
		if (blk >= 0) {
			Poly const r = Region(b, p);
			if (r.n < 3 || Area(r) < 0.01f) {
				return;
			}
		}
		out[n++] = p;
	};
	for (int k = 0; k < b.Blocks; k++) {
		float const T = b.Tall[k];
		float rest_h = T * 0.72f;
		float cur_h = rest_h;
		if (Is_Rigid_Topple(b)) {
			rest_h = std::min(T * 0.72f, Topple_Split_Z(b) * 0.78f);
			float const u = std::clamp((t - Topple_Tip_Start()) / 0.82f, 0.0f, 1.0f);
			cur_h = rest_h * (1.0f - 0.68f * (u * u));
		} else if (b.Variant == VARIANT_FALL) {
			cur_h = rest_h * (1.0f - 0.80f * Fall((t - CollapseMath::Look::DELAY_S) / 0.90f));
		} else if (blowout) {
			rest_h = std::max(14.0f, T * 0.72f);
			cur_h = rest_h * (1.0f - 0.55f * Fall((t - CollapseMath::Look::DELAY_S * 0.65f) / 1.15f));
		} else if (b.Variant == VARIANT_CRUSH && b.Mode == CollapseMath::COLLAPSE_IMPLODE) {
			cur_h = rest_h * (1.0f - 0.88f * Fall((t - CollapseMath::Look::DELAY_S * 0.55f) / 0.58f));
		} else {
			cur_h = 0.70f * Crushed_Top(b, F_ROOF, k, 0, T, t);
		}
		cur_h -= sink * 1.15f;
		if (cur_h <= 4.0f) {
			continue;
		}
		float const vis_h = cur_h + sink * 1.15f;
		add(F_ROOF, k, rest_h, vis_h, { cx0, cy0, rest_h, cx1, cy0, rest_h, cx1, cy1, rest_h, cx0, cy1, rest_h });
		add(F_WALL_R, k, rest_h, vis_h, { cx1, cy0, 0.0f, cx1, cy1, 0.0f, cx1, cy1, rest_h, cx1, cy0, rest_h });
		add(F_WALL_L, k, rest_h, vis_h, { cx0, cy1, 0.0f, cx1, cy1, 0.0f, cx1, cy1, rest_h, cx0, cy1, rest_h });
	}
	return n;
}

/// 2D affine transform contracting/shearing a building's painted shadow frame along PAINTED_SHADOW_DIR.
inline bool Shadow_Transform(Box const & b, float height_share, float sink_share, float topple_dx, float topple_dy, float * A, V2 & B)
{
	float const sx = std::clamp(height_share, 0.0f, 1.0f) * (1.0f - std::clamp(sink_share, 0.0f, 1.0f));
	if (sx < 0.04f) {
		return false;
	}
	float const sy = (0.65f + 0.35f * std::clamp(height_share, 0.0f, 1.0f)) * (1.0f - std::clamp(sink_share, 0.0f, 1.0f));
	// Orthonormal basis along PAINTED_SHADOW_DIR = (0.9597, -0.2809) and its perpendicular.
	float const ux = 0.9597f, uy = -0.2809f;
	float const vx = 0.2809f, vy = 0.9597f;
	float const sh_x = std::clamp(topple_dx * 0.006f, -0.35f, 0.35f);
	float const sh_y = std::clamp(topple_dy * 0.006f, -0.35f, 0.35f);
	// M = [u v] * diag(sx, sy) * [u^T; v^T], plus gentle topple shear along u from vertical offset.
	A[0] = sx * ux * ux + sy * vx * vx + sh_x * vx;
	A[1] = sx * ux * uy + sy * vx * vy + sh_x * vy;
	A[2] = sx * uy * ux + sy * vy * vx + sh_y * vx;
	A[3] = sx * uy * uy + sy * vy * vy + sh_y * vy;
	float const foot3[3] = { 0.5f * (b.X0 + b.X1), 0.5f * (b.Y0 + b.Y1), 0.0f };
	V2 const foot = Proj(b, foot3);
	B = { foot.x - (A[0] * foot.x + A[1] * foot.y), foot.y - (A[2] * foot.x + A[3] * foot.y) };
	return true;
}

/// Damped impact pulse (0..1) and world impact point for ground-slap dust bursts and secondary screen shake.
inline float Impact_Pulse(Box const & b, float t, float & wx, float & wy)
{
	float t_imp = CollapseMath::Look::DELAY_S + 0.65f;
	float dur = 0.42f;
	wx = 0.5f * (b.X0 + b.X1);
	wy = 0.5f * (b.Y0 + b.Y1);
	if (Is_Rigid_Topple(b)) {
		t_imp = Topple_Impact_Time(b);
		dur = 0.55f;
		Topple_Landing_Point(b, wx, wy);
	} else if (b.Variant == VARIANT_FALL || (b.Variant == VARIANT_CRUSH && b.Mode == CollapseMath::COLLAPSE_BLOWOUT)) {
		bool const blow = (b.Variant == VARIANT_CRUSH && b.Mode == CollapseMath::COLLAPSE_BLOWOUT);
		t_imp = CollapseMath::Look::DELAY_S * (blow ? 0.55f : 1.0f) + (blow ? 0.72f : 0.95f);
		dur = 0.48f;
		wx = b.X1 + 0.4f * b.MaxTall;
		wy = b.Y1 + 0.4f * b.MaxTall;
	}
	float const dt = t - t_imp;
	if (dt < 0.0f || dt >= dur) {
		return 0.0f;
	}
	float const u = dt / dur;
	float const rise = std::min(1.0f, dt / 0.045f);
	float const fall = (1.0f - u) * (1.0f - u);
	return rise * fall;
}

}	// namespace CollapseSurf

#endif
