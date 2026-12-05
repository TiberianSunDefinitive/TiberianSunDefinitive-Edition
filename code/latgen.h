/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rampcorners.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

/*
 * Generated ground transition pieces (docs/lat_generation.md). A mask says which pixels of a cell's diamond are the
 * new ground (white) and which the ground it meets (black); a piece takes each pixel's colour from the plain tile
 * of that ground, in a copy of the plain tile's file, so height, land type, depth data and flags are the plain
 * tile's. The number of a mask is the neighbour mask of CellClass::Fixup_LAT: 1 = north (the upper right edge on
 * screen), 2 = east (lower right), 4 = south (lower left), 8 = west (upper left); a set bit means the neighbour on
 * that side is the other ground. This header needs no engine types, so a test can run it.
 */
namespace LatGen
{
	int const TILE_W = 48;
	int const TILE_H = 24;
	int const DIAMOND_BYTES = 576;		// The pixels of one diamond as a tile file stores them, row by row.
	int const CASES = 16;				// Neighbour masks 0 to 15; 0 is the plain tile.
	int const RECORD_HEADER = 52;		// Bytes of a tile record before its diamond.
	int const LEVEL_PIXELS = 12;		// Screen rows one height level lifts the ground.

	enum Edge { EDGE_N = 0, EDGE_E, EDGE_S, EDGE_W, EDGE_COUNT };

	/// Half the width of row y of the diamond (rows 0 to 22 hold art; row 23 is empty).
	inline int Half_Span(int y)
	{
		if (y < 0 || y > 22) {
			return 0;
		}
		return y < 12 ? 2 * (y + 1) : 2 * (23 - y);
	}

	inline bool In_Diamond(int x, int y)
	{
		int const hs = Half_Span(y);
		return x >= TILE_W / 2 - hs && x < TILE_W / 2 + hs;
	}

	/// The place of pixel (x, y) in the stored diamond, or -1 outside it.
	inline int Diamond_Index(int x, int y)
	{
		if (!In_Diamond(x, y)) {
			return -1;
		}
		int at = 0;
		for (int row = 0; row < y; ++row) {
			at += 2 * Half_Span(row);
		}
		return at + x - (TILE_W / 2 - Half_Span(y));
	}

	// One byte a pixel of the 48 x 24 box: 1 the new ground, 0 the ground it meets or outside the diamond.
	struct Mask
	{
		uint8_t Family[TILE_W * TILE_H];
	};

	enum MaskResult {
		MASK_OK = 0,
		MASK_SIZE,			// Not 48 x 24.
		MASK_OUTLINE		// Its blue area is not the outside of the diamond.
	};

	/*
	 * Reads a mask picture, four bytes a pixel (red, green, blue, anything), top row first. Blue is outside the
	 * tile; any other colour is the nearer of white and black. outline_errors receives the number of pixels that
	 * are blue inside the diamond or not blue outside it; any such pixel refuses the mask.
	 */
	inline MaskResult Mask_From_Pixels(uint8_t const * rgba, int width, int height, Mask & out, int * outline_errors = nullptr)
	{
		if (outline_errors != nullptr) {
			*outline_errors = 0;
		}
		if (rgba == nullptr || width != TILE_W || height != TILE_H) {
			return MASK_SIZE;
		}
		int errors = 0;
		for (int y = 0; y < TILE_H; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				uint8_t const * const p = rgba + (size_t(x) + size_t(y) * size_t(TILE_W)) * 4u;
				bool const blue = p[2] >= 200 && p[0] <= 60 && p[1] <= 60;
				bool const inside = In_Diamond(x, y);
				if (blue == inside) {
					++errors;
				}
				out.Family[x + y * TILE_W] = uint8_t(inside && !blue && int(p[0]) + int(p[1]) + int(p[2]) >= 3 * 128 ? 1 : 0);
			}
		}
		if (outline_errors != nullptr) {
			*outline_errors = errors;
		}
		return errors == 0 ? MASK_OK : MASK_OUTLINE;
	}

	/// The mask mirrored left to right: north changes places with west and east with south.
	inline void Mirror_X(Mask const & in, Mask & out)
	{
		for (int y = 0; y < TILE_H; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				out.Family[x + y * TILE_W] = in.Family[(TILE_W - 1 - x) + y * TILE_W];
			}
		}
	}

	/// The mask mirrored top to bottom (rows 0 to 22): north changes places with east and west with south.
	inline void Mirror_Y(Mask const & in, Mask & out)
	{
		for (int y = 0; y < TILE_H; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				out.Family[x + y * TILE_W] = y <= 22 ? in.Family[x + (22 - y) * TILE_W] : uint8_t(0);
			}
		}
	}

	inline int Case_Mirror_X(int c)
	{
		return ((c & 1) << 3) | ((c & 8) >> 3) | ((c & 2) << 1) | ((c & 4) >> 1);
	}

	inline int Case_Mirror_Y(int c)
	{
		return ((c & 1) << 1) | ((c & 2) >> 1) | ((c & 8) >> 1) | ((c & 4) << 1);
	}

	/// Makes each missing mask of cases 1 to 15 by mirroring one that is present. Returns how many are still missing.
	inline int Fill_Missing(Mask masks[CASES], bool present[CASES])
	{
		bool changed = true;
		while (changed) {
			changed = false;
			for (int c = 1; c < CASES; ++c) {
				if (!present[c]) {
					continue;
				}
				int const mx = Case_Mirror_X(c);
				int const my = Case_Mirror_Y(c);
				if (!present[mx]) {
					Mirror_X(masks[c], masks[mx]);
					present[mx] = true;
					changed = true;
				}
				if (!present[my]) {
					Mirror_Y(masks[c], masks[my]);
					present[my] = true;
					changed = true;
				}
			}
		}
		int missing = 0;
		for (int c = 1; c < CASES; ++c) {
			missing += present[c] ? 0 : 1;
		}
		return missing;
	}

	/// The share of the diamond the new ground holds, 0 to 255.
	inline int Mask_Share(Mask const & mask)
	{
		int total = 0;
		for (int i = 0; i < TILE_W * TILE_H; ++i) {
			total += mask.Family[i];
		}
		return (total * 255 + DIAMOND_BYTES / 2) / DIAMOND_BYTES;
	}

	/// The diamond of a piece: the family's pixel where the mask is the new ground, the base's elsewhere.
	inline void Compose(uint8_t const * family, uint8_t const * base, Mask const & mask, uint8_t * out)
	{
		int at = 0;
		for (int y = 0; y < TILE_H; ++y) {
			int const hs = Half_Span(y);
			for (int x = TILE_W / 2 - hs; x < TILE_W / 2 + hs; ++x, ++at) {
				out[at] = mask.Family[x + y * TILE_W] != 0 ? family[at] : base[at];
			}
		}
	}

	/// The piece a cell takes: a bit for each neighbour (north, east, south, west) that is not its ground.
	inline int Piece_Case(bool north_other, bool east_other, bool south_other, bool west_other)
	{
		return (north_other ? 1 : 0) | (east_other ? 2 : 0) | (south_other ? 4 : 0) | (west_other ? 8 : 0);
	}

	/*
	 * A tile file of one cell: four 32-bit numbers (cells across, cells down, 48, 24), the offset of the record,
	 * then the record: RECORD_HEADER bytes and the diamond. Returns the record's offset, or 0 when the file is
	 * not one cell of 48 x 24 with its diamond inside the file.
	 */
	inline size_t Single_Record(uint8_t const * file, size_t size)
	{
		if (file == nullptr || size < 20) {
			return 0;
		}
		int32_t head[4];
		uint32_t offset = 0;
		std::memcpy(head, file, sizeof(head));
		std::memcpy(&offset, file + 16, sizeof(offset));
		if (head[0] != 1 || head[1] != 1 || head[2] != TILE_W || head[3] != TILE_H) {
			return 0;
		}
		if (offset < 20 || size_t(offset) + size_t(RECORD_HEADER) + size_t(DIAMOND_BYTES) > size) {
			return 0;
		}
		return offset;
	}

	int const RECORD_LOW_COLOR = 43;		// Three bytes each, the radar colours of the record.
	int const RECORD_HIGH_COLOR = 46;
	int const RECORD_TILE_TYPE = 41;
	int const RECORD_RAMP_TYPE = 42;

	/*
	 * The file of a generated piece: the family's plain tile file with the diamond composed from the two grounds
	 * and the radar colours mixed by the mask's share. False when either file is not a single flat cell.
	 */
	inline bool Build_Piece(std::vector<uint8_t> const & family_file, std::vector<uint8_t> const & base_file, Mask const & mask, std::vector<uint8_t> & out)
	{
		size_t const fr = Single_Record(family_file.data(), family_file.size());
		size_t const br = Single_Record(base_file.data(), base_file.size());
		if (fr == 0 || br == 0 || family_file[fr + RECORD_RAMP_TYPE] != 0 || base_file[br + RECORD_RAMP_TYPE] != 0) {
			return false;
		}
		out = family_file;
		Compose(family_file.data() + fr + RECORD_HEADER, base_file.data() + br + RECORD_HEADER, mask, out.data() + fr + RECORD_HEADER);
		int const share = Mask_Share(mask);
		for (int i = 0; i < 6; ++i) {
			int const f = family_file[fr + RECORD_LOW_COLOR + i];
			int const b = base_file[br + RECORD_LOW_COLOR + i];
			out[fr + RECORD_LOW_COLOR + i] = uint8_t(b + ((f - b) * share + (f >= b ? 127 : -127)) / 255);
		}
		return true;
	}

	/// The height, in levels above the cell's own, of the ground of a ramp at the place (u, v) of its cell, 0 to 1 along map x and y.
	inline float Ramp_Height(int ramp, float u, float v)
	{
		if (ramp <= 0 || ramp >= RampCorners::COUNT) {
			return 0.0f;
		}
		unsigned char const * const h = RampCorners::Levels[ramp];
		return float(h[0]) * (1.0f - u) * (1.0f - v) + float(h[1]) * u * (1.0f - v) + float(h[2]) * u * v + float(h[3]) * (1.0f - u) * v;
	}

	/// Is the edge of a ramp level, and how many levels above the cell does it lie? North is the edge between the top and right corners.
	inline bool Ramp_Edge_Level(int ramp, int edge, int & lift)
	{
		lift = 0;
		if (ramp < 0 || ramp >= RampCorners::COUNT || edge < 0 || edge >= EDGE_COUNT) {
			return false;
		}
		unsigned char const * const h = RampCorners::Levels[ramp];
		int const a = h[edge];
		int const b = h[(edge + 1) % RampCorners::CORNERS];
		lift = a;
		return a == b;
	}

	/// Corner ramps: one corner high or three (RAMP_CORNER_* and RAMP_MID_*, ramp.hh). Only these take a generated edge fix-up.
	inline bool Ramp_Is_Corner(int ramp)
	{
		return ramp >= 5 && ramp <= 12;
	}

	/*
	 * The place in its cell of the ground a ramp tile shows at the pixel centre (px, py), in tile pixels from the
	 * diamond's top left corner (py may be negative: the art of raised ground stands above the diamond). One cell
	 * along map x is (+24, +12) pixels, along map y (-24, +12), and a level lifts the ground LEVEL_PIXELS rows.
	 */
	inline void Ramp_Place(int ramp, float px, float py, float & u, float & v)
	{
		float const d = std::clamp((px - float(TILE_W / 2)) / float(TILE_W / 2), -1.0f, 1.0f);
		float lo = std::fabs(d);
		float hi = 2.0f - std::fabs(d);
		for (int i = 0; i < 24; ++i) {
			float const s = 0.5f * (lo + hi);
			float const y = float(LEVEL_PIXELS) * (s - Ramp_Height(ramp, 0.5f * (s + d), 0.5f * (s - d)));
			if (y < py) {
				lo = s;
			} else {
				hi = s;
			}
		}
		float const s = 0.5f * (lo + hi);
		u = std::clamp(0.5f * (s + d), 0.0f, 1.0f);
		v = std::clamp(0.5f * (s - d), 0.0f, 1.0f);
	}

	/// The pixel of a flat diamond that holds the place (u, v) of its cell.
	inline void Flat_Pixel(float u, float v, int & x, int & y)
	{
		y = std::clamp(int(std::floor((u + v) * 12.0f - 0.5f)), 0, TILE_H - 2);
		int const hs = Half_Span(y);
		x = std::clamp(int(std::floor((u - v) * 24.0f + 24.0f)), TILE_W / 2 - hs, TILE_W / 2 + hs - 1);
	}

	float const SLOPE_LIFT_NOISE = 0.45f;	// How far noise moves the level a slope's pixel reads its ground at (Slope_Lift).

	/*
	 * Which level's flat ground a plain tile drawn on a slope shows at a pixel (fs_gputerrain.sc Lat_Slope_Lift): 0 to
	 * 2 levels above the slope cell's own, the slope's height there (Ramp_Height) moved by noise (-1 .. 1). The lower
	 * ground's tiling gives way to the upper ground's along a ragged line across the middle of the slope; at its low
	 * edge the pixel reads as the ground below, at its high edge as the ground above.
	 */
	inline int Slope_Lift(float height, float noise)
	{
		return std::clamp(int(std::floor(height + 0.5f + SLOPE_LIFT_NOISE * noise)), 0, 2);
	}

	/*
	 * The texel of a plain tile drawn on a slope (fs_gputerrain.sc Lat_Slope_Texel): (pu, pv) is the place of the
	 * pixel's centre on its cell's flat diamond (map cells, the cell's own level), lift its Slope_Lift. Flat ground
	 * `lift` levels higher is drawn LEVEL_PIXELS rows a level higher on the screen, so the pixel shows the place half a
	 * cell further along both axes: (cx, cy) is the cell whose diamond holds the pixel there and (x, y) the pixel of
	 * that diamond. The art's diamond lies half a row above the cell's outline (row 11 is the widest), so the place is
	 * taken half a row lower to find them. One screen pixel is one texel, as on flat ground (read at the slope's own
	 * place, a texel would cover several pixels of a steep face), and a flat cell at that level shows the same texel
	 * at the same pixel.
	 */
	inline void Slope_Texel(float pu, float pv, int lift, int & cx, int & cy, int & x, int & y)
	{
		float const qu = pu + 0.5f * float(lift) + 1.0f / 48.0f;
		float const qv = pv + 0.5f * float(lift) + 1.0f / 48.0f;
		cx = int(std::floor(qu));
		cy = int(std::floor(qv));
		float const u = qu - float(cx);
		float const v = qv - float(cy);
		y = std::clamp(int(std::floor((u + v) * 12.0f - 0.5f)), 0, TILE_H - 2);
		int const hs = Half_Span(y);
		x = std::clamp(int(std::floor(24.0f + (u - v) * 24.0f)), TILE_W / 2 - hs, TILE_W / 2 + hs - 1);
	}

	/// The rows of a ramp fix-up mask: the diamond's TILE_H and the rows of art above it (top: the first row of art, zero or negative).
	inline int Fix_Mask_Rows(int top)
	{
		return TILE_H - std::min(top, 0);
	}

	/*
	 * Reads a ramp edge fix-up mask. The picture is TILE_W wide and `rows` high: the diamond's box is its last
	 * TILE_H rows and the art of raised ground stands above them. art holds one byte a pixel of that box, not zero
	 * where the ramp tile has art; blue must be exactly where it has none. out receives one byte a pixel: 1 where
	 * the flat ground beside the ramp is let in (black), 0 where the ramp keeps its art or has none.
	 */
	inline MaskResult Art_Mask_From_Pixels(uint8_t const * rgba, int width, int height, int rows, uint8_t const * art, bool take_white, std::vector<uint8_t> & out, int * outline_errors = nullptr)
	{
		if (outline_errors != nullptr) {
			*outline_errors = 0;
		}
		if (rgba == nullptr || art == nullptr || width != TILE_W || height != rows || rows < TILE_H) {
			return MASK_SIZE;
		}
		out.assign(size_t(TILE_W) * size_t(rows), uint8_t(0));
		int errors = 0;
		for (size_t i = 0; i < out.size(); ++i) {
			uint8_t const * const p = rgba + i * 4u;
			bool const blue = p[2] >= 200 && p[0] <= 60 && p[1] <= 60;
			if (blue == (art[i] != 0)) {
				++errors;
			}
			bool const white = int(p[0]) + int(p[1]) + int(p[2]) >= 3 * 128;
			out[i] = uint8_t(art[i] != 0 && !blue && white == take_white ? 1 : 0);
		}
		if (outline_errors != nullptr) {
			*outline_errors = errors;
		}
		return errors == 0 ? MASK_OK : MASK_OUTLINE;
	}

	inline MaskResult Fix_Mask_From_Pixels(uint8_t const * rgba, int width, int height, int rows, uint8_t const * art, std::vector<uint8_t> & out, int * outline_errors = nullptr)
	{
		return Art_Mask_From_Pixels(rgba, width, height, rows, art, false, out, outline_errors);
	}

	int const RAMP_TYPES = 21;		// Ramp types 0 (flat) to 20.

	/// The flat mask of a neighbour case carried onto a ramp's art box: per pixel of the box, 1 where the art is and the flat mask is the new ground at the same place of the cell.
	inline void Carry_Mask(int ramp, int top, int rows, uint8_t const * art, Mask const & flat, std::vector<uint8_t> & out)
	{
		out.assign(size_t(TILE_W) * size_t(rows), uint8_t(0));
		for (int y = 0; y < rows; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				size_t const i = size_t(x) + size_t(y) * size_t(TILE_W);
				if (art[i] == 0) {
					continue;
				}
				float u = 0.0f;
				float v = 0.0f;
				Ramp_Place(ramp, float(x) + 0.5f, float(y + top) + 1.0f, u, v);
				int fx = 0;
				int fy = 0;
				Flat_Pixel(u, v, fx, fy);
				out[i] = flat.Family[fx + fy * TILE_W];
			}
		}
	}

	inline int Luma(uint8_t const * rgb)
	{
		return (int(rgb[0]) * 299 + int(rgb[1]) * 587 + int(rgb[2]) * 114) / 1000;
	}

	/*
	 * The light of a slope's art: per pixel of the box (256 = as bright as the flat reference ground), the mean
	 * brightness of the art within `radius` pixels over `reference`, held between 0.45 and 1.6. The mean smooths away
	 * the stones and cracks of the art and keeps the shading of its faces. art holds palette indices, 0 = none.
	 */
	inline void Slope_Shade(int rows, uint8_t const * art, uint8_t const * rgb768, int reference, int radius, std::vector<uint16_t> & out)
	{
		size_t const n = size_t(TILE_W) * size_t(rows);
		out.assign(n, uint16_t(256));
		if (reference <= 0) {
			return;
		}
		// Summed tables of brightness and count make every pixel's mean four lookups.
		int const w1 = TILE_W + 1;
		std::vector<int> sum(size_t(w1) * size_t(rows + 1), 0);
		std::vector<int> cnt(sum.size(), 0);
		for (int y = 0; y < rows; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				uint8_t const a = art[size_t(x) + size_t(y) * size_t(TILE_W)];
				int const l = (a != 0) ? Luma(rgb768 + a * 3) : 0;
				size_t const at = size_t(x + 1) + size_t(y + 1) * size_t(w1);
				sum[at] = l + sum[at - 1] + sum[at - size_t(w1)] - sum[at - size_t(w1) - 1];
				cnt[at] = (a != 0 ? 1 : 0) + cnt[at - 1] + cnt[at - size_t(w1)] - cnt[at - size_t(w1) - 1];
			}
		}
		for (int y = 0; y < rows; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				if (art[size_t(x) + size_t(y) * size_t(TILE_W)] == 0) {
					continue;
				}
				int const x0 = std::max(0, x - radius);
				int const x1 = std::min(TILE_W, x + radius + 1);
				int const y0 = std::max(0, y - radius);
				int const y1 = std::min(rows, y + radius + 1);
				auto box = [&](std::vector<int> const & t) {
					return t[size_t(x1) + size_t(y1) * size_t(w1)] - t[size_t(x0) + size_t(y1) * size_t(w1)] - t[size_t(x1) + size_t(y0) * size_t(w1)] + t[size_t(x0) + size_t(y0) * size_t(w1)];
				};
				int const c = box(cnt);
				int const s = c > 0 ? (box(sum) * 256) / (c * reference) : 256;
				out[size_t(x) + size_t(y) * size_t(TILE_W)] = uint16_t(std::clamp(s, 115, 410));
			}
		}
	}

	/// The candidate palette index nearest the colour (r, g, b), weighted for the eye. candidates must not be empty.
	inline uint8_t Nearest_Index(uint8_t const * rgb768, std::vector<uint8_t> const & candidates, int r, int g, int b)
	{
		uint8_t best = candidates.front();
		int best_d = INT32_MAX;
		for (uint8_t c : candidates) {
			int const dr = int(rgb768[c * 3 + 0]) - r;
			int const dg = int(rgb768[c * 3 + 1]) - g;
			int const db = int(rgb768[c * 3 + 2]) - b;
			int const d = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
			if (d < best_d) {
				best_d = d;
				best = c;
			}
		}
		return best;
	}

	/*
	 * Lays a ground on a slope's art box: where mask is set, the pixel takes the ground's colour at the same place
	 * of the cell (ground: the 576 pixels of a flat diamond), lit by shade, as the nearest candidate index. art and
	 * out hold palette indices (0 = none) of the box; out starts as a copy of art.
	 */
	inline void Lay_Ground(int ramp, int top, int rows, uint8_t const * art, uint8_t const * mask, uint8_t const * ground, uint8_t const * rgb768,
		std::vector<uint16_t> const & shade, std::vector<uint8_t> const & candidates, uint8_t * out)
	{
		if (candidates.empty()) {
			return;
		}
		for (int y = 0; y < rows; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				size_t const i = size_t(x) + size_t(y) * size_t(TILE_W);
				if (art[i] == 0 || mask[i] == 0) {
					continue;
				}
				float u = 0.0f;
				float v = 0.0f;
				Ramp_Place(ramp, float(x) + 0.5f, float(y + top) + 1.0f, u, v);
				int fx = 0;
				int fy = 0;
				Flat_Pixel(u, v, fx, fy);
				int const at = Diamond_Index(fx, fy);
				uint8_t const g = at >= 0 ? ground[at] : uint8_t(0);
				if (g == 0) {
					continue;
				}
				int const s = shade[i];
				int const r = std::min(255, int(rgb768[g * 3 + 0]) * s / 256);
				int const gg = std::min(255, int(rgb768[g * 3 + 1]) * s / 256);
				int const b = std::min(255, int(rgb768[g * 3 + 2]) * s / 256);
				out[i] = Nearest_Index(rgb768, candidates, r, gg, b);
			}
		}
	}

	int const SLOPE_VARIANTS = 4;		// Variations of a plain tile and of a fade's noise that cells side by side spread over (Slope_Variant).

	/// A fixed hash of a lattice point and a seed, 0 to 1.
	inline float Hash_Unit(int x, int y, uint32_t seed)
	{
		uint32_t h = uint32_t(x) * 0x8DA6B343u ^ uint32_t(y) * 0xD8163841u ^ seed * 0xCB1AB31Fu;
		h ^= h >> 13;
		h *= 0x5BD1E995u;
		h ^= h >> 15;
		return float(h & 0xFFFFu) / 65535.0f;
	}

	/// Smooth value noise, 0 to 1, one lattice step a unit of x and y.
	inline float Value_Noise(float x, float y, uint32_t seed)
	{
		int const x0 = int(std::floor(x));
		int const y0 = int(std::floor(y));
		float fx = x - float(x0);
		float fy = y - float(y0);
		fx = fx * fx * (3.0f - 2.0f * fx);
		fy = fy * fy * (3.0f - 2.0f * fy);
		float const a = Hash_Unit(x0, y0, seed);
		float const b = Hash_Unit(x0 + 1, y0, seed);
		float const c = Hash_Unit(x0, y0 + 1, seed);
		float const d = Hash_Unit(x0 + 1, y0 + 1, seed);
		float const top = a + (b - a) * fx;
		float const bottom = c + (d - c) * fx;
		return top + (bottom - top) * fy;
	}

	float const FEATHER_WAVE = 7.0f;	// Pixels a wave of the edge noise (its second octave is half as long).
	float const FEATHER_PUSH = 0.55f;	// How far the noise moves a half share: the edge wanders, it is not an even fade.

	/*
	 * An organic edge: each share between none and all is pushed by smooth noise fixed to the picture (two octaves,
	 * the push largest at a half share), so the border of the laid ground wanders like a painted fringe. A pixel that
	 * is wholly ground or wholly art keeps that, so the slope still meets its neighbours as before.
	 */
	inline void Feather(int rows, std::vector<uint8_t> & alpha, uint32_t seed)
	{
		for (int y = 0; y < rows; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				uint8_t & a = alpha[size_t(x) + size_t(y) * size_t(TILE_W)];
				if (a == 0 || a == 255) {
					continue;
				}
				float const s = float(a) / 255.0f;
				// Screen pixels: x as is, y twice (the noise is round on the screen's isometric ground).
				float const n = 0.65f * Value_Noise(float(x) / FEATHER_WAVE, float(y) * 2.0f / FEATHER_WAVE, seed)
					+ 0.35f * Value_Noise(float(x) * 2.0f / FEATHER_WAVE, float(y) * 4.0f / FEATHER_WAVE, seed + 7u);
				float const weight = 1.0f - std::fabs(2.0f * s - 1.0f);
				float const t = std::clamp(s + (n - 0.5f) * 2.0f * FEATHER_PUSH * weight, 0.0f, 1.0f);
				a = uint8_t(std::lround(t * 255.0f));
			}
		}
	}

	float const LAY_DITHER = 0.18f;		// The fine grain added to a partial share before its colour is picked from the palette.

	/*
	 * Lays a ground on a slope's art box with soft shares: alpha (0 to 255 a pixel) is how much of the ground
	 * shows; where it is partial, the pixel's colour is the art's and the lit ground's mixed by that share (with a
	 * fine fixed grain, so the palette's steps dither), as the nearest candidate index. 255 lays the ground as
	 * Lay_Ground does. art and out hold palette indices (0 = none) of the box; out starts as a copy of art.
	 */
	inline void Lay_Ground_Soft(int ramp, int top, int rows, uint8_t const * art, uint8_t const * alpha, uint8_t const * ground, uint8_t const * rgb768,
		std::vector<uint16_t> const & shade, std::vector<uint8_t> const & candidates, uint32_t seed, uint8_t * out)
	{
		if (candidates.empty()) {
			return;
		}
		for (int y = 0; y < rows; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				size_t const i = size_t(x) + size_t(y) * size_t(TILE_W);
				if (art[i] == 0 || alpha[i] == 0) {
					continue;
				}
				float u = 0.0f;
				float v = 0.0f;
				Ramp_Place(ramp, float(x) + 0.5f, float(y + top) + 1.0f, u, v);
				int fx = 0;
				int fy = 0;
				Flat_Pixel(u, v, fx, fy);
				int const at = Diamond_Index(fx, fy);
				uint8_t const g = at >= 0 ? ground[at] : uint8_t(0);
				if (g == 0) {
					continue;
				}
				int const s = shade[i];
				float r = float(std::min(255, int(rgb768[g * 3 + 0]) * s / 256));
				float gg = float(std::min(255, int(rgb768[g * 3 + 1]) * s / 256));
				float b = float(std::min(255, int(rgb768[g * 3 + 2]) * s / 256));
				if (alpha[i] < 255) {
					float const share = std::clamp(float(alpha[i]) / 255.0f + (Hash_Unit(x, y, seed + 101u) - 0.5f) * LAY_DITHER, 0.0f, 1.0f);
					uint8_t const own = art[i];
					r = float(rgb768[own * 3 + 0]) + (r - float(rgb768[own * 3 + 0])) * share;
					gg = float(rgb768[own * 3 + 1]) + (gg - float(rgb768[own * 3 + 1])) * share;
					b = float(rgb768[own * 3 + 2]) + (b - float(rgb768[own * 3 + 2])) * share;
				}
				out[i] = Nearest_Index(rgb768, candidates, int(std::lround(r)), int(std::lround(gg)), int(std::lround(b)));
			}
		}
	}

	float const JOIN_REACH = 0.4f;		// Cells: how far into a flat transition piece its ground is let in from an edge it joins to a laid slope.

	/*
	 * A flat transition piece beside a slope laid with its own ground ends, on that side, in the clear rim every
	 * stock piece has toward a slope (owner, 2026-12-05: "connect the flat ground grass to the slopes'"). Its share of
	 * the ground let in: per pixel of the 48 x 24 diamond box, 255 at an edge named in `edges` (bit 0 north ... bit 3
	 * west), fading smoothly to none JOIN_REACH of a cell in; 0 outside the diamond.
	 */
	inline void Join_Alpha(int edges, std::vector<uint8_t> & out)
	{
		out.assign(size_t(TILE_W) * size_t(TILE_H), uint8_t(0));
		for (int y = 0; y < TILE_H; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				if (Diamond_Index(x, y) < 0) {
					continue;
				}
				float u = 0.0f;
				float v = 0.0f;
				Ramp_Place(0, float(x) + 0.5f, float(y) + 1.0f, u, v);
				float const dist[EDGE_COUNT] = { v, 1.0f - u, 1.0f - v, u };
				float d = 2.0f;
				for (int e = 0; e < EDGE_COUNT; ++e) {
					if ((edges >> e & 1) != 0) {
						d = std::min(d, dist[e]);
					}
				}
				float const t = std::clamp(1.0f - d / JOIN_REACH, 0.0f, 1.0f);
				out[size_t(x) + size_t(y) * size_t(TILE_W)] = uint8_t(std::lround(t * t * (3.0f - 2.0f * t) * 255.0f));
			}
		}
	}

	/// Which of the SLOPE_VARIANTS a cell beside a slope draws (LatGen_Join_Record): a fixed choice by map position.
	inline int Slope_Variant(int cell_x, int cell_y)
	{
		uint32_t h = uint32_t(cell_x) * 0x27D4EB2Du ^ uint32_t(cell_y) * 0x165667B1u;
		h ^= h >> 15;
		h *= 0x85EBCA77u;
		h ^= h >> 13;
		return int(h % uint32_t(SLOPE_VARIANTS));
	}

	/// The edge among those named in `edges` (bit 0 north ... bit 3 west) nearest the place (u, v), or -1 when none is named.
	inline int Nearest_Edge(int edges, float u, float v)
	{
		float const dist[EDGE_COUNT] = { v, 1.0f - u, 1.0f - v, u };
		int best = -1;
		for (int e = 0; e < EDGE_COUNT; ++e) {
			if ((edges >> e & 1) != 0 && (best < 0 || dist[e] < dist[best])) {
				best = e;
			}
		}
		return best;
	}

	/// Whether a cell draws the generated variant of a stock piece: a fixed choice by map position, `percent` of cells.
	inline bool Mix_Pick(int cell_x, int cell_y, int percent)
	{
		uint32_t h = uint32_t(cell_x) * 0x9E3779B1u ^ uint32_t(cell_y) * 0x85EBCA77u;
		h ^= h >> 15;
		h *= 0x2C1B3C6Du;
		h ^= h >> 12;
		return int(h % 100u) < percent;
	}

	/*
	 * Where the first generated set goes. A theatre's sets are numbered without gaps, so to give a generated set
	 * the number an editor expects, the sets between the theatre's last and it are empty placeholders. Returns the
	 * number of placeholder tiles before the first generated tile, or -1 when the wanted place lies below what the
	 * theatre already holds (the generated sets then follow the theatre's last set).
	 */
	inline int Placeholder_Tiles(int theatre_tiles, int wanted_first_tile)
	{
		return wanted_first_tile >= theatre_tiles ? wanted_first_tile - theatre_tiles : -1;
	}
}
