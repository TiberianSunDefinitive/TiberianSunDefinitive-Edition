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

inline int Wall_Rows(Box const & b, float tall)
{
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
	return 1.0f - (1.0f - rest) * Fall((t - start) / 0.55f);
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

/// FALL: a wall column's lower piece turning out about its foot.
inline Aff3 Lower_Motion(Box const & b, int face, int blk, int col, int rows, float t, float const * foot, float ax, float ay)
{
	float const start = CollapseMath::Look::DELAY_S + 0.12f + 0.35f * H(b, face, blk, 0, col, 0);
	float const most = (rows > 1) ? (22.0f + 26.0f * H(b, face, blk, 0, col, 1)) * DEG : (80.0f + 8.0f * H(b, face, blk, 0, col, 1)) * DEG;
	return Rotate(ax, ay, 0.0f, most * Fall((t - start) / 0.95f), foot[0], foot[1], foot[2]);
}

/// Every panel's motion at t seconds after death, the heap sunk by sink leptons.
inline void Move(Box const & b, float t, Panel * p, int n, float sink)
{
	float const t0 = CollapseMath::Look::DELAY_S;
	for (int i = 0; i < n; i++) {
		Panel & q = p[i];
		q.M = Identity();
		if (q.Face == F_APRON) {
			continue;
		}
		float const T = (q.Blk >= 0) ? b.Tall[q.Blk] : b.MaxTall;
		if (q.Face == F_WALL_L || q.Face == F_WALL_R) {
			float const nx = (q.Face == F_WALL_R) ? 1.0f : 0.0f;
			float const ny = (q.Face == F_WALL_L) ? 1.0f : 0.0f;
			float const ax = -ny, ay = nx;		// Up x outward: the axis an outward fall turns about.
			if (b.Variant == VARIANT_FALL) {
				if (q.Row == 0) {
					q.M = Lower_Motion(b, q.Face, q.Blk, q.Col, q.Rows, t, q.P[0], ax, ay);
				} else {
					// The upper piece rides the lower one's top, then breaks off and falls out flat in front of it.
					float h0[3] = { (q.P[0][0] + q.P[1][0]) * 0.5f, (q.P[0][1] + q.P[1][1]) * 0.5f, q.P[0][2] };
					float foot[3] = { q.P[0][0], q.P[0][1], 0.0f };
					Aff3 const lower = Lower_Motion(b, q.Face, q.Blk, q.Col, q.Rows, t, foot, ax, ay);
					float hl[3];
					Apply(lower, h0, hl);
					float const start = t0 + 0.30f * H(b, q.Face, q.Blk, 1, q.Col, 0);
					float const e = Fall((t - start) / 0.85f);
					float const th = (78.0f + 10.0f * H(b, q.Face, q.Blk, 1, q.Col, 1)) * DEG * e;
					float const out = 0.30f * (q.P[2][2] - q.P[0][2]) * e;
					float const tx = hl[0] + nx * out - h0[0];
					float const ty = hl[1] + ny * out - h0[1];
					float const tz = hl[2] * (1.0f - e) - h0[2];
					q.M = Mul(Translate(tx, ty, tz), Rotate(ax, ay, 0.0f, th, h0[0], h0[1], h0[2]));
				}
			} else {
				float z[5];
				Row_Cuts(b, q.Face, q.Blk, q.Col, T, z);
				float base = 0.0f;
				for (int r = 0; r < q.Row; r++) {
					base += (z[r + 1] - z[r]) * Crush(b, q.Face, q.Blk, r, q.Col, q.Rows, t);
				}
				float const s = Crush(b, q.Face, q.Blk, q.Row, q.Col, q.Rows, t);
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
			if (b.Variant == VARIANT_FALL) {
				float const start = t0 + 0.30f + 0.30f * H(b, F_ROOF, q.Blk, 0, id, 0);
				float const e = Fall((t - start) / 0.70f);
				float const rest = T * (0.10f + 0.14f * H(b, F_ROOF, q.Blk, 0, id, 1));
				drop = (T - rest) * e;
				th = (6.0f + 16.0f * H(b, F_ROOF, q.Blk, 0, id, 3)) * DEG * e;
			} else {
				float const top = Crushed_Top(b, F_ROOF, q.Blk, id, T, t);
				drop = T - top;
				th = (3.0f + 9.0f * H(b, F_ROOF, q.Blk, 0, id, 3)) * DEG * (1.0f - top / T);
			}
			q.M = Mul(Translate(0.0f, 0.0f, -drop), Rotate(std::cos(phi), std::sin(phi), 0.0f, th, cx, cy, T));
		} else if (q.Face == F_SPIRE_L || q.Face == F_SPIRE_R) {
			// What stands on the back edges goes down with the roof and falls forward onto it.
			float const ax = (q.Face == F_SPIRE_L) ? 0.0f : -1.0f;
			float const ay = (q.Face == F_SPIRE_L) ? 1.0f : 0.0f;
			float drop = 0.0f, th = 0.0f;
			if (b.Variant == VARIANT_FALL) {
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
	return (b.Variant == VARIANT_FALL) ? (1.05f * b.MaxTall + 64.0f) : (0.30f * b.MaxTall + 64.0f);
}

/// When the heap starts to sink, and how long it takes (seconds after death).
inline float Sink_Start(Box const & b)
{
	return CollapseMath::Look::DELAY_S + ((b.Variant == VARIANT_FALL) ? 2.3f : 1.9f);
}
inline constexpr float SINK_S = 1.3f;

}	// namespace CollapseSurf

#endif
