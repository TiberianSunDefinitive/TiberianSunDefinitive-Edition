/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef DAMBREAKMATH_H
#define DAMBREAKMATH_H

/*
 * How the dam (CTDAM) breaks: its wall is cut into concrete blocks, which the water pushes out from the breach toward both
 * ends and drops into the river (collapsefx.cpp Draw_Dam_Picture, render only). Pure: no engine types but collapsesurf.h.
 *
 * The cuts are in pixels of the dam's own 240 x 168 picture, whose wall faces the map's +X, and in leptons from the
 * foundation's top corner, with the lower river at height 0.
 */

#include "collapsemath.h"
#include "collapsesurf.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace DamBreakMath {

using CollapseMath::Hash01;
using CollapseSurf::Aff3;
using CollapseSurf::Poly;
using CollapseSurf::V2;

inline constexpr int ART_W = 240;
inline constexpr int ART_H = 168;
inline constexpr int COLS = 13;
inline constexpr int ROWS = 5;
inline constexpr int BLOCKS = COLS * ROWS;

inline constexpr float BREACH_PX = 66.0f;		// Where the wall gives way first: the hole of the damaged picture.
inline constexpr float FIRST_S = 0.28f;			// When it does.
inline constexpr float SPREAD_PX = 48.0f;		// Pixels a second the breach runs along the wall.
inline constexpr float GRAVITY = 1900.0f;		// Leptons a second squared.
inline constexpr float GONE_DEPTH = 190.0f;		// Leptons under the river at which a block is out of sight.
inline constexpr float PLANE_X = 152.0f;		// The wall's plane, and the spillway's before it.
inline constexpr float SPILLWAY_X = 352.0f;
inline constexpr float FLOW_X = 440.0f;			// Leptons a second the water leaves the lip with.
inline constexpr float TORRENT_S = 5.4f;		// The flood is down to the waterfall behind the dam by then.

inline constexpr float COLUMN_PX[COLS + 1] = { 0.0f, 13.0f, 24.0f, 30.0f, 45.0f, 60.0f, 72.0f, 84.0f, 94.0f, 103.0f, 116.0f, 128.0f, 139.0f, 151.0f };


inline float Along(V2 const * line, int count, float x)
{
	if (x <= line[0].x) {
		return line[0].y;
	}
	for (int i = 1; i < count; i++) {
		if (x <= line[i].x) {
			float const u = (x - line[i - 1].x) / std::max(line[i].x - line[i - 1].x, 0.001f);
			return line[i - 1].y + (line[i].y - line[i - 1].y) * u;
		}
	}
	return line[count - 1].y;
}


/// The row where the wall meets the river painted at its foot.
inline float Foot_Row(float x)
{
	static constexpr V2 line[] = { { 0.0f, 108.0f }, { 24.0f, 111.0f }, { 30.0f, 143.0f }, { 60.0f, 128.0f }, { 90.0f, 114.0f },
		{ 103.0f, 109.0f }, { 116.0f, 119.0f }, { 139.0f, 112.0f }, { 151.0f, 97.0f } };
	return Along(line, static_cast<int>(sizeof(line) / sizeof(line[0])), x);
}


/// Is this pixel of the dam's picture the dam, and not the river and the banks painted at its foot? The falls of the damaged
/// picture stay, down to their foam.
inline bool Keeps_Pixel(int x, int y, uint8_t index, bool damaged)
{
	if (x >= 144 || (x >= 139 && y >= 96)) {
		return false;
	}
	float const deep = static_cast<float>(y) - Foot_Row(static_cast<float>(x));
	if (deep < -6.0f) {
		return true;
	}
	bool const pale = index >= 220 && index <= 223;
	bool const blue = pale || (index >= 1 && index <= 15) || (index >= 250 && index <= 254);
	if (damaged && ((x >= 24 && x <= 46) || (x >= 58 && x <= 104))
		&& (deep < 3.0f || (pale && deep < 9.0f) || (index >= 100 && index <= 181 && deep < 16.0f))) {
		return true;
	}
	return !blue && deep <= 7.0f;
}


/// <summary>
/// Takes the painted river out of the dam's shape file in memory, so the map's own water runs up to the wall. Any other art is
/// left as it is.
/// </summary>
/// <returns>Returns with true if the picture was changed.</returns>
inline bool Dry_Picture(uint8_t * shape, size_t size)
{
	auto word = [shape](size_t at) { return static_cast<int>(shape[at]) | (static_cast<int>(shape[at + 1]) << 8); };
	if (shape == nullptr || size < 8 + 4 * 24 || word(2) != ART_W || word(4) != ART_H || word(6) != 4) {
		return false;
	}
	static constexpr int rect[2][4] = { { 4, 7, 164, 160 }, { 4, 11, 164, 156 } };
	for (int frame = 0; frame < 2; frame++) {
		size_t const record = 8 + static_cast<size_t>(frame) * 24;
		for (int i = 0; i < 4; i++) {
			if (word(record + static_cast<size_t>(i) * 2) != rect[frame][i]) {
				return false;
			}
		}
		if ((word(record + 8) & 2) == 0) {
			return false;
		}
	}
	bool changed = false;
	for (int frame = 0; frame < 2; frame++) {
		size_t const record = 8 + static_cast<size_t>(frame) * 24;
		size_t const first = static_cast<size_t>(word(record + 20)) | (static_cast<size_t>(word(record + 22)) << 16);
		int const width = rect[frame][2];
		std::vector<uint8_t> out;
		size_t at = first;
		bool whole = true;		// The file holds all of the picture.
		for (int row = 0; row < rect[frame][3]; row++) {
			size_t const end = (at + 2 <= size) ? at + static_cast<size_t>(word(at)) : size + 1;
			if (end > size) {
				whole = false;
				break;
			}
			size_t const start = out.size();
			out.resize(start + 2);
			int clear = 0;
			auto put = [&](int x, uint8_t index) {
				if (index != 0 && Keeps_Pixel(rect[frame][0] + x, rect[frame][1] + row, index, frame == 1)) {
					if (clear > 0) {
						out.push_back(0);
						out.push_back(static_cast<uint8_t>(clear));
						clear = 0;
					}
					out.push_back(index);
				} else {
					clear++;
				}
			};
			int x = 0;
			for (size_t p = at + 2; p < end && x < width; p++) {
				if (shape[p] != 0) {
					put(x++, shape[p]);
				} else if (++p < end) {
					for (int i = 0; i < shape[p] && x < width; i++) {
						put(x++, 0);
					}
				}
			}
			clear += width - x;
			if (clear > 0) {
				out.push_back(0);
				out.push_back(static_cast<uint8_t>(clear));
			}
			size_t const length = out.size() - start;
			out[start] = static_cast<uint8_t>(length & 0xFF);
			out[start + 1] = static_cast<uint8_t>(length >> 8);
			at = std::max(end, at + 2);
		}
		if (whole && out.size() <= at - first) {
			std::copy(out.begin(), out.end(), shape + first);
			changed = true;
		}
	}
	return changed;
}


/// The row of the wall's crest, the mast left out.
inline float Crest_Row(float x)
{
	static constexpr V2 line[] = { { 0.0f, 76.0f }, { 24.0f, 70.0f }, { 48.0f, 53.0f }, { 84.0f, 41.0f }, { 110.0f, 37.0f }, { 151.0f, 34.0f } };
	return Along(line, static_cast<int>(sizeof(line) / sizeof(line[0])), x);
}


/// A corner of the cut wall; row 0 lies on the river and the last row takes in all that stands above the crest.
inline V2 Corner(int col, int row, uint32_t seed)
{
	float const x = COLUMN_PX[col];
	float const foot = Foot_Row(x);
	if (row <= 0) {
		return { x, foot };
	}
	if (row >= ROWS) {
		return { x, 0.0f };
	}
	uint32_t const key = static_cast<uint32_t>(col * 16 + row);
	float const step = (foot - Crest_Row(x)) / static_cast<float>(ROWS);
	// The narrow column at the cliff has no room for a crooked cut.
	float const gap = (col > 0 && col < COLS) ? std::min(x - COLUMN_PX[col - 1], COLUMN_PX[col + 1] - x) : 0.0f;
	float const room = (gap < 8.0f) ? 0.0f : std::min(gap, 12.0f);
	float const slip = (Hash01(seed, 7100u + key) - 0.5f) * 0.34f * room;
	return { x + slip, foot - step * (static_cast<float>(row) + (Hash01(seed, 7300u + key) - 0.5f) * 0.04f * room) };
}


struct Block
{
	Poly Cut;						// Its piece of the picture, pixels from the canvas centre.
	float Plane = PLANE_X;
	float Mid[3] = {};				// Leptons.
	float Start = 0.0f;				// Seconds after the dam's end.
	float Push = 0.0f;				// Leptons a second.
	float Side = 0.0f;
	float Tilt = 0.0f;				// Radians a second its top leans out; below 0 it falls back.
	float Roll = 0.0f;
	bool Washed = false;			// Painted water in the damaged picture: the torrent takes its place.
};


/// The point of the plane X = plane drawn at pixel p from the canvas centre.
inline void Plane_Point(float plane, float zpx, V2 p, float * out)
{
	out[0] = plane;
	out[1] = plane - p.x * (256.0f / 24.0f);
	out[2] = ((out[0] + out[1]) * (12.0f / 256.0f) - p.y) / zpx;
}


inline Block Make_Block(int col, int row, float zpx, uint32_t seed)
{
	Block b;
	uint32_t const key = static_cast<uint32_t>(col * 16 + row);
	V2 const at[4] = { Corner(col, row, seed), Corner(col + 1, row, seed), Corner(col + 1, row + 1, seed), Corner(col, row + 1, seed) };
	float const x = 0.5f * (COLUMN_PX[col] + COLUMN_PX[col + 1]);
	// The mast's empty sky does not lift the top row's middle.
	float const y = 0.5f * (0.5f * (at[0].y + at[1].y) + std::max(0.5f * (at[2].y + at[3].y), Crest_Row(x)));
	for (V2 const & p : at) {
		b.Cut.Push({ p.x - 0.5f * ART_W, p.y - 0.5f * ART_H });
	}
	b.Plane = (x > 104.0f && x < 141.0f) ? SPILLWAY_X : PLANE_X;
	Plane_Point(b.Plane, zpx, { x - 0.5f * ART_W, y - 0.5f * ART_H }, b.Mid);
	float const away = std::fabs(x - BREACH_PX);
	float const far_share = std::min(away / 85.0f, 1.0f);
	b.Start = FIRST_S + away / SPREAD_PX + 0.09f * static_cast<float>(row) + 0.16f * Hash01(seed, 7500u + key);
	b.Push = (640.0f - 330.0f * far_share) * (0.75f + 0.5f * Hash01(seed, 7600u + key));
	b.Side = (Hash01(seed, 7700u + key) - 0.5f) * 170.0f;
	// Most are kicked out at the foot and fall back. Leaning out, a face is seen edge-on past half a radian.
	float const lean = Hash01(seed, 7800u + key);
	b.Tilt = (lean < 0.25f) ? 0.4f + lean : -(0.4f + 1.6f * lean);
	b.Roll = (Hash01(seed, 7900u + key) - 0.5f) * 2.4f;
	b.Washed = row < 2 && ((x > 60.0f && x < 86.0f) || (x > 30.0f && x < 46.0f));
	return b;
}


/// Seconds a block falls before its middle meets the river.
inline float Fall_Time(Block const & b)
{
	return std::sqrt(2.0f * std::max(b.Mid[2], 8.0f) / GRAVITY);
}


struct Pose
{
	bool Moving = false;
	bool Gone = false;
	float Wet = -1.0f;				// Seconds since it met the river, below 0 before.
	float At[3] = {};				// Its middle, leptons.
	float Tilt = 0.0f;				// Radians its top has leaned out.
	Aff3 M = {};
};


/// Where a block is t seconds after the dam's end.
inline Pose Block_Pose(Block const & b, float t)
{
	Pose p;
	float const run = t - b.Start;
	float dx = 0.0f, dy = 0.0f, dz = 0.0f, roll = 0.0f;
	if (run <= 0.0f) {
		// The wall bulges as the water works behind it.
		float const u = std::clamp(1.0f + run / 0.30f, 0.0f, 1.0f);
		dx = 16.0f * u * u;
	} else {
		p.Moving = true;
		float const land = Fall_Time(b);
		float const air = std::min(run, land);
		dx = 16.0f + b.Push * air;
		dy = b.Side * air;
		dz = -0.5f * GRAVITY * air * air;
		p.Tilt = b.Tilt * air;
		roll = b.Roll * air;
		if (run > land) {
			// The river takes its speed, carries it on and closes over it.
			p.Wet = run - land;
			float const slow = 1.0f - std::exp(-3.0f * p.Wet);
			dx += b.Push * 0.20f * slow;
			dz -= 110.0f * p.Wet + 120.0f * p.Wet * p.Wet;
			p.Tilt += b.Tilt * 0.12f * slow;
			p.Gone = b.Mid[2] + dz < -GONE_DEPTH;
		}
		p.Tilt = std::clamp(p.Tilt, -1.5f, 0.45f);
	}
	p.At[0] = b.Mid[0] + dx;
	p.At[1] = b.Mid[1] + dy;
	p.At[2] = b.Mid[2] + dz;
	p.M = CollapseSurf::Mul(CollapseSurf::Translate(dx, dy, dz), CollapseSurf::Mul(
		CollapseSurf::Rotate(0.0f, 1.0f, 0.0f, p.Tilt, b.Mid[0], b.Mid[1], b.Mid[2]),
		CollapseSurf::Rotate(1.0f, 0.0f, 0.0f, roll, b.Mid[0], b.Mid[1], b.Mid[2])));
	return p;
}


/// The flood's strength: it bursts through, holds while the lake drives it and settles.
inline float Torrent_Level(float t)
{
	float const rise = std::clamp((t - FIRST_S) / 0.35f, 0.0f, 1.0f);
	float const fall = std::clamp((TORRENT_S - t) / 2.6f, 0.0f, 1.0f);
	return rise * fall * fall * (3.0f - 2.0f * fall);
}


/// The open breach along the wall, leptons along Y.
inline void Torrent_Span(float t, float & y0, float & y1)
{
	float const mid = PLANE_X - (BREACH_PX - 0.5f * ART_W) * (256.0f / 24.0f);
	float const run = std::max(t - FIRST_S, 0.0f) * SPREAD_PX * (256.0f / 24.0f);
	y0 = mid - std::min(60.0f + run * 0.95f, 560.0f);
	y1 = mid + std::min(60.0f + run * 0.95f, 400.0f);
}

}	// namespace DamBreakMath

#endif
