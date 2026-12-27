/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Ground blending bookkeeping (latblend.h): field texel, tile geometry, piece shares, field texels, group shares, the cover map, the fine field, the shapes the redraw keeps, cells that look like a family, and painted families.

#include "latblend.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

using namespace LatBlend;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

uint32_t Seed = 12345u;
int Next(int n)
{
	Seed = Seed * 1664525u + 1013904223u;
	return int((Seed >> 8) % unsigned(n));
}

void Test_Pack(void)
{
	bool ok = true;
	for (int x = 0; x < ATLAS_LIMIT; x += 7) {
		for (int y = 0; y < ATLAS_LIMIT; y += 11) {
			uint16_t t[4];
			int rx, ry, rc, rg, rs;
			bool ro, rpiece;
			int const c = (x + y) % 16;
			int const g = 1 + (x + 3 * y) % (GROUP_COUNT - 1);
			bool const piece = ((x + y) & 2) != 0;
			int const slot = (x + y * 5) & 255;
			Pack(x, y, c, g, piece, slot, t);
			Unpack(t, rx, ry, rc, rg, ro, rpiece, rs);
			ok = ok && rx == x && ry == y && rc == c && rg == g && ro && rpiece == piece && rs == slot;
		}
	}
	Check(ok, "a field texel round-trips atlas position, class, group, piece flag and slot");
	uint16_t const zero[4] = { 0, 0, 0, 0 };
	int rx, ry, rc, rg, rs;
	bool ro, rpiece;
	Unpack(zero, rx, ry, rc, rg, ro, rpiece, rs);
	Check(!ro && rg == NONE, "a texel of zeros is a cell that is not open");
	uint16_t closed[4];
	Pack_Closed(SAND, closed);
	Unpack(closed, rx, ry, rc, rg, ro, rpiece, rs);
	Check(!ro && rg == SAND && !rpiece && rs == 0, "a closed cell's texel carries only the ground it stands in for");
}

// Stock slopes drawn under the blend (CODE_SLOPE) and ground that cannot be read between two patches.
void Test_Slopes(void)
{
	uint16_t t[4];
	Pack_Slope(1234, 567, -12, 7, t);
	int rx, ry, rc, rg, rs;
	bool ro, rpiece;
	Unpack(t, rx, ry, rc, rg, ro, rpiece, rs);
	Check(ro && !rpiece && rg == CLEAR && rc == 7 && (t[3] & CODE_SLOPE) != 0 && rx == 1234 && ry == 567 && t[2] == 12,
		"a slope's texel is open clear ground with its light box and the rows above its diamond");
	Pack(10, 20, 3, GREEN, true, 9, t, 0xA5);
	Unpack(t, rx, ry, rc, rg, ro, rpiece, rs);
	Check(rs == 9 && (t[2] & 255) == 0xA5 && (t[3] & CODE_SLOPE) == 0, "an open cell keeps its slot beside the slope bits of its neighbours");
	// Grass on x < 6 and x >= 6 + w, a band of w cells that cannot be read between them: carried across in full up to two
	// cells wide, mostly at three, fading at four; a step no steeper than an ordinary border (0.1 over 0.075 cell).
	int const n = 24;
	for (int w = 1; w <= 4; ++w) {
		CoverMap map;
		map.Reset(n);
		for (int y = 0; y < n; ++y) {
			for (int x = 0; x < n; ++x) {
				bool const band = x >= 6 && x < 6 + w;
				map.Set_Cell(x, y, band ? NONE : GREEN, false, 0, 255, NONE, 0u);
			}
		}
		int first = 0;
		int last = 0;
		map.Finish_Rows(0, n - 1, first, last);
		float lowest = 1.0f;
		float step = 0.0f;
		float prev = -1.0f;
		for (int i = 0; i <= 80; ++i) {
			float at[GROUP_COUNT];
			map.Fine_At_Place(5.0f + float(w + 2) * float(i) / 80.0f, 12.5f, at);
			lowest = std::min(lowest, at[GREEN]);
			step = prev < 0.0f ? 0.0f : std::max(step, std::fabs(at[GREEN] - prev));
			prev = at[GREEN];
		}
		char what[160];
		std::snprintf(what, sizeof(what), "grass carries on over a band of %d cell(s) that cannot be read, with no step (lowest %.2f, largest step %.3f)", w, lowest, step);
		Check(lowest > (w <= 2 ? 0.95f : (w == 3 ? 0.75f : 0.1f)) && step < 0.1f, what);
	}
	// Deep inside a wide band the carried ground fades toward none, smoothly.
	CoverMap wide;
	wide.Reset(n);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			wide.Set_Cell(x, y, x < 6 ? GREEN : NONE, false, 0, 255, NONE, 0u);
		}
	}
	int first = 0;
	int last = 0;
	wide.Finish_Rows(0, n - 1, first, last);
	float far_cover[GROUP_COUNT];
	wide.Fine_At_Place(14.5f, 12.5f, far_cover);
	float step = 0.0f;
	float prev = -1.0f;
	for (int i = 0; i <= 120; ++i) {
		float at[GROUP_COUNT];
		wide.Fine_At_Place(5.0f + 6.0f * float(i) / 120.0f, 12.5f, at);
		step = prev < 0.0f ? 0.0f : std::max(step, std::fabs(at[GREEN] - prev));
		prev = at[GREEN];
	}
	Check(far_cover[GREEN] < 0.01f && step < 0.08f, "ground fades out smoothly deep inside ground that cannot be read");
}

void Test_Diamond(void)
{
	int pixels = 0;
	bool same = true;
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			if (In_Diamond(x, y)) {
				++pixels;
				float u = 0.0f;
				float v = 0.0f;
				Pixel_Place(x, y, u, v);
				int tx = -1;
				int ty = -1;
				Mask_Texel(u, v, tx, ty);
				same = same && tx == x && ty == y;
			}
		}
	}
	Check(pixels == 576, "the diamond holds 576 pixels");
	Check(same, "the place of a pixel's centre maps back to that pixel");
	bool inside = true;
	for (int k = 0; k < 4000; ++k) {
		int tx = -1;
		int ty = -1;
		Mask_Texel(Next(1001) / 1000.0f, Next(1001) / 1000.0f, tx, ty);
		inside = inside && In_Diamond(tx, ty);
	}
	Check(inside, "every place of a cell maps to a pixel of the diamond");
	Check(Mask_Index(0, 0, 0) == 0 && Mask_Index(17, 3, 2) == size_t(TILE_W + 3) + size_t(TILE_H + 2) * size_t(MASK_W)
		&& Mask_Index(MASK_SLOTS - 1, TILE_W - 1, TILE_H - 1) == size_t(MASK_W) * size_t(MASK_H) - 1u, "the mask slots tile the mask texture");

	// A piece whose map x high half is family ground: the two quarters on that side are full, the other two empty.
	uint8_t shares[TILE_W * TILE_H] = {};
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			float u = 0.0f;
			float v = 0.0f;
			Pixel_Place(x, y, u, v);
			shares[x + y * TILE_W] = (In_Diamond(x, y) && u >= 0.5f) ? 255 : 0;
		}
	}
	uint8_t subs[FINE_SUBS];
	Piece_Subs(shares, subs);
	Check(FINE == 2 && subs[0] == 0 && subs[1] == 255 && subs[2] == 0 && subs[3] == 255, "the quarters of a piece hold the mean share of their part of the diamond");
}

// A palette of grey steps: family ground uses indices 100 to 119, clear ground 10 to 29; 60 lies between and is used by neither.
void Make_Art(uint8_t * rgb, uint32_t * family, uint32_t * clear)
{
	for (int i = 0; i < 256; ++i) {
		rgb[i * 3 + 0] = rgb[i * 3 + 1] = rgb[i * 3 + 2] = uint8_t(i);
		family[i] = 0;
		clear[i] = 0;
	}
	for (int i = 0; i < 20; ++i) {
		family[100 + i] = 50;
		clear[10 + i] = 50;
	}
	// Both grounds share a few pixels of each other's colours.
	family[15] = 2;
	clear[105] = 2;
}

void Test_Piece_Shares(void)
{
	uint8_t rgb[768];
	uint32_t family[256];
	uint32_t clear[256];
	Make_Art(rgb, family, clear);
	float scores[256];
	Piece_Scores(family, clear, rgb, scores);
	Check(scores[110] > 2.0f && scores[20] < -2.0f, "a colour only one ground uses speaks for that ground");
	Check(scores[105] > 0.0f && scores[15] < 0.0f, "a shared colour speaks for the ground that uses it more");
	Check(std::fabs(scores[60]) < 0.4f && scores[90] > 1.0f && scores[35] < -1.0f, "a colour neither uses is placed between the two mean colours");

	float mean[3];
	Histogram_Mean(family, rgb, mean);
	Check(std::fabs(mean[0] - 109.4f) < 1.0f, "the mean colour of a histogram");

	// A piece whose map x high half is family ground, with stray pixels of the other ground in each half.
	uint8_t idx[TILE_W * TILE_H];
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			float u = 0.0f;
			float v = 0.0f;
			Pixel_Place(x, y, u, v);
			bool fam = u >= 0.5f;
			if (Next(12) == 0) {
				fam = !fam;
			}
			idx[x + y * TILE_W] = uint8_t((fam ? 100 : 10) + Next(20));
		}
	}
	uint8_t shares[TILE_W * TILE_H];
	int const cover = Piece_Shares(idx, scores, shares);
	bool sides = true;
	bool outside = true;
	int strays = 0;
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			if (!In_Diamond(x, y)) {
				outside = outside && shares[x + y * TILE_W] == 0;
				continue;
			}
			float u = 0.0f;
			float v = 0.0f;
			Pixel_Place(x, y, u, v);
			if (std::fabs(u - 0.5f) > 0.2f && (shares[x + y * TILE_W] >= 128) != (u >= 0.5f)) {
				++strays;
			}
		}
	}
	sides = strays == 0;
	Check(sides, "a piece's shares follow its two grounds, stray pixels aside");
	Check(outside, "the shares outside the diamond are zero");
	Check(std::abs(cover - 128) < 10, "half a piece of family ground is half coverage");

	// A soft piece: a ramp of in-between colours from clear to family along map x.
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			float u = 0.0f;
			float v = 0.0f;
			Pixel_Place(x, y, u, v);
			idx[x + y * TILE_W] = uint8_t(35 + int(std::clamp(u, 0.0f, 1.0f) * 55.0f));
		}
	}
	Piece_Shares(idx, scores, shares);
	Check(shares[10 + 11 * TILE_W] < 90 && shares[38 + 11 * TILE_W] > 165 && shares[24 + 11 * TILE_W] > shares[14 + 11 * TILE_W]
		&& shares[34 + 11 * TILE_W] > shares[24 + 11 * TILE_W], "a piece painted as a soft fade has shares that rise across it");
}

void Test_Cover_Texel(void)
{
	bool ok = true;
	for (int g = CLEAR; g < GROUP_COUNT; ++g) {
		for (int cover = 0; cover <= 255; cover += 5) {
			uint8_t px[4];
			Cover_Encode(g, cover, px);
			float const in[4] = { px[0] / 255.0f, px[1] / 255.0f, px[2] / 255.0f, px[3] / 255.0f };
			float c[GROUP_COUNT];
			Cover_Decode(in, c);
			float const want = g == CLEAR ? 1.0f : cover / 255.0f;
			float sum = 0.0f;
			for (int k = CLEAR; k < GROUP_COUNT; ++k) {
				sum += c[k];
			}
			ok = ok && std::fabs(c[g] - want) < 0.006f && std::fabs(sum - 1.0f) < 0.006f;
		}
	}
	Check(ok, "a field texel round-trips every group and the groups add up to one");

	// Half way between a crystal texel and a clear one, as a bilinear read gives it.
	uint8_t a[4];
	uint8_t b[4];
	Cover_Encode(CRYSTAL, 255, a);
	Cover_Encode(CLEAR, 255, b);
	float const mid[4] = { 0.0f, 0.0f, 0.0f, (a[3] + b[3]) / 510.0f };
	float c[GROUP_COUNT];
	Cover_Decode(mid, c);
	Check(std::fabs(c[CRYSTAL] - 0.5f) < 0.01f && std::fabs(c[CLEAR] - 0.5f) < 0.01f && c[MOLD] == 0.0f, "crystal ground filters linearly in its shared channel");
	Cover_Encode(MOLD, 255, a);
	float const mid2[4] = { 0.0f, 0.0f, 0.0f, (a[3] + b[3]) / 510.0f };
	Cover_Decode(mid2, c);
	Check(std::fabs(c[MOLD] - 0.5f) < 0.01f && c[CRYSTAL] == 0.0f, "mold ground filters linearly in its shared channel");

	int const several[FAMILY_COUNT] = { 51, 102, 26, 204, 0 };
	Cover_Encode_All(several, a);
	float const in[4] = { a[0] / 255.0f, a[1] / 255.0f, a[2] / 255.0f, a[3] / 255.0f };
	Cover_Decode(in, c);
	Check(std::fabs(c[SAND] - 0.2f) < 0.006f && std::fabs(c[ROUGH] - 0.4f) < 0.006f && std::fabs(c[GREEN] - 0.1f) < 0.006f && std::fabs(c[CRYSTAL] - 0.8f) < 0.006f
		&& c[CLEAR] == 0.0f, "a texel holds several families at once");
	int const mold[FAMILY_COUNT] = { 0, 0, 0, 0, 255 };
	Cover_Encode_All(mold, a);
	Check(a[3] == COVER_MID - COVER_SPAN, "mold ground takes the low half of the shared channel");
}

void Test_Weights(void)
{
	float band[GROUP_COUNT];
	std::fill(band, band + GROUP_COUNT, 0.3f);
	float w[GROUP_COUNT];
	float c[GROUP_COUNT] = { 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f };
	Weights(c, band, 0.04f, w);
	Check(w[GREEN] == 1.0f && w[CLEAR] == 0.0f, "ground that covers a place alone is all of the pixel");

	float c2[GROUP_COUNT] = { 0.0f, 0.5f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f };
	Weights(c2, band, 0.0f, w);
	Check(std::fabs(w[GREEN] - 0.5f) < 1e-5f && std::fabs(w[CLEAR] - 0.5f) < 1e-5f, "two grounds share the pixel where their coverages cross");
	Weights(c2, band, 0.04f, w);
	Check(w[GREEN] > w[CLEAR] && w[CLEAR] > 0.3f, "clear ground gives way a little");

	float c3[GROUP_COUNT] = { 0.0f, 0.34f, 0.33f, 0.0f, 0.33f, 0.0f, 0.0f };
	Weights(c3, band, 0.0f, w);
	Check(w[CLEAR] > 0.3f && w[SAND] > 0.3f && w[GREEN] > 0.3f && std::fabs(w[CLEAR] + w[SAND] + w[GREEN] - 1.0f) < 1e-5f, "three grounds share a corner");

	bool smooth = true;
	bool sums = true;
	float prev = -1.0f;
	for (int k = 0; k <= 100; ++k) {
		float const t = float(k) / 100.0f;
		float const cc[GROUP_COUNT] = { 0.0f, 1.0f - t, t, 0.0f, 0.0f, 0.0f, 0.0f };
		Weights(cc, band, 0.0f, w);
		sums = sums && std::fabs(w[CLEAR] + w[SAND] - 1.0f) < 1e-5f;
		smooth = smooth && w[SAND] >= prev && (prev < 0.0f || w[SAND] - prev < 0.08f);
		prev = w[SAND];
	}
	Check(smooth && sums && prev == 1.0f, "the share rises steadily across a border, with no step, and ends at one");

	band[SAND] = 0.8f;
	float const c4[GROUP_COUNT] = { 0.0f, 0.7f, 0.3f, 0.0f, 0.0f, 0.0f, 0.0f };
	Weights(c4, band, 0.0f, w);
	Check(w[SAND] > 0.2f, "a ground with a wide band fades over a wide stretch, whichever ground leads");
}

void Test_Cover_Map(void)
{
	int const n = 12;
	CoverMap map;
	map.Reset(n);

	// Green ground on x < 6, clear ground beyond, a closed column at x = 9 and beyond; row 5 at x = 5 is a half piece.
	bool changed = false;
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			int const g = x >= 9 ? NONE : (x < 6 ? GREEN : CLEAR);
			bool const piece = (x == 5 && y == 5);
			changed = map.Set_Cell(x, y, g, piece, piece ? 3 : 0, piece ? 128 : 255) || changed;
		}
	}
	int first = 0;
	int last = 0;
	map.Finish_Rows(0, n - 1, first, last);
	Check(changed && first == 0 && last == n - 1, "setting cells reports a change and the rows to upload");
	Check(map.Open(3, 3) && !map.Open(9, 3) && !map.Open(-1, 3) && map.Group(3, 3) == GREEN && map.Piece(5, 5) && !map.Piece(5, 4)
		&& map.Slot(5, 5) == 3 && map.Slot(5, 4) == 0, "the map keeps each cell's group, piece flag and mask slot");
	Check(!map.Set_Cell(8, 2, CLEAR, false, 0, 255), "setting a cell to what it is reports no change");
	Check(map.Set_Cell(5, 5, GREEN, true, 4, 128) && map.Set_Cell(5, 5, GREEN, true, 3, 128), "a new mask slot is a change");
	map.Finish_Rows(5, 5, first, last);
	Check(first == std::max(5 - FIELD_REACH, 0) && last == std::min(5 + FIELD_REACH, n - 1), "a change reaches the rows round it");
	Check(map.Image_Width() == 2 * n && map.Image_Height() == 3 * n && map.Image_Row(2 * n) == map.Wide_At(0, 0) && map.Image_Row(0) == map.Fine_At(0, 0),
		"the fields share one image: the fine field above the two wide squares");

	auto wide = [&](int x, int y, int c) { return int(map.Wide_At(x, y)[c]); };
	Check(wide(2, 5, 2) == 255 && wide(7, 2, 2) == 0, "the wide field is the ground far from a border");
	int const edge = wide(5, 2, 2);
	Check(edge > 150 && edge < 230 && wide(6, 2, 2) > 30 && wide(6, 2, 2) < 110, "the wide field falls off over the cells at a border");
	Check(wide(4, 5, 2) < 255 && wide(4, 5, 2) > 220, "a piece counts by its mean share");
	Check(wide(8, 2, 2) == 0 && wide(9, 2, 2) == 0 && wide(9, 2, 3) == COVER_MID && wide(11, 2, 2) == 0, "cells that are not open take no part in the wide field");
	float cover[GROUP_COUNT];
	map.Cover_At(2.5f, 5.5f, cover);
	Check(std::fabs(cover[GREEN] - 1.0f) < 1e-4f && cover[CLEAR] < 1e-4f, "the wide field reads as coverage at a cell's centre");
	map.Cover_At(6.0f, 2.5f, cover);
	Check(std::fabs(cover[GREEN] - float(wide(5, 2, 2) + wide(6, 2, 2)) / 510.0f) < 1e-4f, "between two cells the wide field is their mean");
	map.Set_Cell(8, 2, GREEN, false, 0, 255);
	map.Finish_Rows(2, 2, first, last);
	Check(wide(9, 2, 2) > 100 && wide(8, 2, 2) > 60, "open ground carries on under a cell that is not open");
	map.Set_Cell(8, 2, CLEAR, false, 0, 255);
	map.Finish_Rows(2, 2, first, last);

	// The second square: how much of the redrawn border a patch takes. A broad patch all of it; a small grass patch, and the clear cells beside it, none.
	Check(wide(n + 3, 6, 2) == 255 && wide(n + 6, 6, 2) == 255 && std::fabs(map.Patch_At(3.5f, 6.5f) - 1.0f) < 1e-4f, "a broad patch is redrawn whole");
	CoverMap tuft;
	tuft.Reset(n);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			bool const piece = (x == 5 && y == 5) || (x == 6 && y == 5);
			tuft.Set_Cell(x, y, piece ? GREEN : CLEAR, piece, piece ? 3 : 0, piece ? 64 : 255);
		}
	}
	tuft.Finish_Rows(0, n - 1, first, last);
	Check(tuft.Wide_At(n + 5, 5)[2] > 0 && tuft.Wide_At(n + 5, 5)[2] < 255 && tuft.Wide_At(n + 7, 4)[2] > 0 && tuft.Wide_At(n + 7, 4)[2] < 255
		&& tuft.Wide_At(n + 8, 5)[2] == 255 && tuft.Wide_At(n + 2, 2)[2] == 255,
		"a grass patch of half a cell and the cells beside it blend smoothly without snapping; further off the border is redrawn");
	Check(tuft.Patch_At(7.5f, 5.5f) > 0.2f && tuft.Patch_At(7.5f, 5.5f) < 0.5f && tuft.Patch_At(8.0f, 5.5f) > tuft.Patch_At(7.5f, 5.5f) && tuft.Patch_At(8.0f, 5.5f) < 0.8f,
		"the share of the redraw changes smoothly between cells");
	// The same tuft beside a broad patch of its own family, and joined to it by a strip of thin pieces, still keeps a partial share.
	for (int y = 0; y < n; ++y) {
		tuft.Set_Cell(10, y, GREEN, false, 0, 255);
		tuft.Set_Cell(11, y, GREEN, false, 0, 255);
	}
	tuft.Set_Cell(7, 5, GREEN, true, 3, 8);
	tuft.Set_Cell(8, 5, GREEN, true, 3, 8);
	tuft.Set_Cell(9, 5, GREEN, true, 3, 8);
	tuft.Finish_Rows(0, n - 1, first, last);
	Check(tuft.Wide_At(n + 5, 5)[2] > 0 && tuft.Wide_At(n + 5, 5)[2] < 255 && tuft.Wide_At(n + 6, 5)[2] > 0 && tuft.Wide_At(n + 6, 5)[2] < 255
		&& tuft.Wide_At(n + 10, 2)[2] == 255, "a tuft joined to a broad patch by a thin strip keeps its own small share");

	// By family: three grass cells in a row exceed PATCH_FULL[GREEN] (1.5) and are redrawn whole, like sand and rough ground.
	CoverMap kinds;
	kinds.Reset(n);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			bool const row = x >= 4 && x <= 6;
			kinds.Set_Cell(x, y, (row && y == 2) ? int(GREEN) : (x == 5 && y == 6) ? int(SAND) : (x == 5 && y == 10) ? int(ROUGH) : int(CLEAR), false, 0, 255);
		}
	}
	kinds.Finish_Rows(0, n - 1, first, last);
	Check(kinds.Wide_At(n + 5, 2)[2] == 255 && kinds.Wide_At(n + 5, 6)[2] == 255 && kinds.Wide_At(n + 5, 10)[2] == 255,
		"three grass cells in a row and a lone cell of sand or rough ground are redrawn whole");
	Check(Detail_Mix(SAND, 0.2f, 1.0f) == 0.2f && Detail_Mix(GREEN, 0.2f, 1.0f) == 1.0f && Detail_Mix(GREEN, 0.9f, 0.0f) == 0.0f
		&& std::fabs(Detail_Mix(GREEN, 0.5f, 0.6f) - (0.5f + DETAIL[GREEN] * 0.1f)) < 1e-6f,
		"grass far from its smoothed outline is the painted picture (a frond, a hole); near it the two are mixed; sand is the smoothed outline alone");

	// A cell that is not open but stands in for a ground reads as all that ground.
	Check(map.Set_Cell(9, 4, NONE, false, 0, 0, SAND) && !map.Set_Cell(9, 4, NONE, false, 0, 0, SAND) && map.Stand_In(9, 4) == SAND && !map.Open(9, 4),
		"a cell that is not open keeps the ground it stands in for");
	std::vector<uint8_t> const none(size_t(MASK_W) * size_t(MASK_H), 255);
	float share = 0.0f;
	Check(Classic_At(map, none.data(), 9.5f, 4.5f, share) == SAND && share == 1.0f && Classic_Group_At(map, none.data(), 9.5f, 4.5f) == NONE,
		"a stand-in cell reads as all its ground but has no classic ground of its own");
	Check(Classic_At(map, none.data(), 9.5f, 5.5f, share) == NONE && share == 0.0f, "a cell that stands in for nothing cannot be read");
	map.Set_Cell(9, 4, NONE, false, 0, 0);

	std::vector<uint8_t> noise(size_t(NOISE_N) * NOISE_N * 2u);
	std::vector<uint8_t> again(noise.size());
	Noise_Fill(noise.data());
	Noise_Fill(again.data());
	double mean = 0.0;
	double spread = 0.0;
	int full = 0;
	for (uint8_t v : noise) {
		mean += v;
		spread += (double(v) - 128.0) * (double(v) - 128.0);
		full += (v <= 1 || v == 255) ? 1 : 0;
	}
	mean /= double(noise.size());
	spread = std::sqrt(spread / double(noise.size())) / 127.0;
	std::printf("  noise: mean %.1f, spread %.3f, texels at the limit %d\n", mean, spread, full);
	Check(noise == again && mean > 126.0 && mean < 130.0, "the noise is the same every time and even");
	Check(spread > 0.2 && spread < 0.6 && full == 0, "the noise uses its range without being cut off");
	// What flows into a texel flows out again: the field neither squeezes nor spreads.
	double worst = 0.0;
	for (int y = 0; y < NOISE_N; ++y) {
		for (int x = 0; x < NOISE_N; ++x) {
			auto at = [&](int ax, int ay, int c) { return double(noise[(size_t(ax & (NOISE_N - 1)) + size_t(ay & (NOISE_N - 1)) * size_t(NOISE_N)) * 2u + size_t(c)]) - 128.0; };
			worst = std::max(worst, std::fabs(at(x + 1, y, 0) - at(x - 1, y, 0) + at(x, y + 1, 1) - at(x, y - 1, 1)) / 127.0);
		}
	}
	std::printf("  noise: worst net flow out of a texel %.3f\n", worst);
	Check(worst < 0.04, "the noise as a shift keeps areas");
	float o1[2];
	float o2[2];
	Noise_Octave(noise.data(), 3.3f, 7.1f, o1);
	Noise_Octave(noise.data(), 3.3f + float(NOISE_WAVES), 7.1f - float(NOISE_WAVES), o2);
	Check(std::fabs(o1[0] - o2[0]) < 1e-3f && std::fabs(o1[1] - o2[1]) < 1e-3f && std::fabs(o1[0]) <= 1.0f && std::fabs(o1[1]) <= 1.0f, "an octave repeats and stays within one");
	// A wave of 12 pixels: a cell along map x is 24 pixels right and 12 down, so 2 waves across and 1 down.
	Screen_Octave(noise.data(), 5.0f, 9.0f, 12.0f, 0.0f, 0.0f, o1);
	Noise_Octave(noise.data(), (5.0f - 9.0f) * 2.0f, (5.0f + 9.0f) * 1.0f, o2);
	Check(o1[0] == o2[0] && o1[1] == o2[1], "the blotch noise is read at the pixel position, so it is round on the screen");
	float curve[FRINGE_BINS];
	std::fill(curve, curve + FRINGE_BINS, 0.9f);
	Check(Fringe_Tone(curve, 0.0f, 2.0f) == 1.0f && Fringe_Tone(curve, 1.0f, 2.0f) == 1.0f && std::fabs(Fringe_Tone(curve, 0.5f, 2.0f) - 0.8f) < 1e-5f,
		"the fringe tone is laid where a share is partial");
	Check(Fringe_Tone(curve, 0.5f, 2.0f, -1.0f, 1.0f) == 1.0f && std::fabs(Fringe_Tone(curve, 0.5f, 2.0f, 1.0f, 1.0f) - 0.6f) < 1e-5f
		&& std::fabs(Fringe_Tone(curve, 0.5f, 2.0f, 1.0f, 9.0f) - (1.0f - 0.2f * FRINGE_PEAK)) < 1e-5f, "the blotch makes the fringe come and go, up to its peak");
}

// The distance, in cells along the map diagonal from (cx, cy), at which a family's fine coverage falls through a half.
float Crossing(CoverMap const & map, int group, float cx, float cy)
{
	float last = 2.0f;
	for (int k = -200; k <= 200; ++k) {
		float const d = float(k) / 100.0f;
		float cover[GROUP_COUNT];
		map.Fine_At_Place(cx + d * 0.70710678f, cy + d * 0.70710678f, cover);
		if (cover[group] < 0.5f) {
			return d;
		}
		last = d;
	}
	return last;
}

int Scatter_Group(int x, int y)
{
	return ((x * 7 + y * 3) % 11 < 4) ? GREEN : ((x * 5 + y * 9) % 13 < 3 ? SAND : ((x + 2 * y) % 17 == 0 ? NONE : CLEAR));
}

bool Scatter_Set(CoverMap & map, int x, int y)
{
	int const g = Scatter_Group(x, y);
	bool const piece = g == GREEN && (x + y) % 3 == 0;
	return map.Set_Cell(x, y, g, piece, piece ? 7 : 0, piece ? 64 : 255, (g == NONE && x % 2 == 0) ? CLEAR : NONE);
}

void Test_Fine(void)
{
	int const n = 24;
	int first = 0;
	int last = 0;

	// A diagonal border as the map holds it: plain sand cells in steps of one cell against plain clear cells.
	CoverMap stairs;
	stairs.Reset(n);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			stairs.Set_Cell(x, y, x + y < n ? SAND : CLEAR, false, 0, 255);
		}
	}
	stairs.Finish_Rows(0, n - 1, first, last);
	float low = 9.0f;
	float high = -9.0f;
	for (int k = -40; k <= 40; ++k) {
		// Points along the line through the step corners.
		float const s = float(k) / 10.0f;
		float const d = Crossing(stairs, SAND, float(n) * 0.5f + s, float(n) * 0.5f - s);
		low = std::min(low, d);
		high = std::max(high, d);
	}
	std::printf("  stairs: the half share lies %.2f to %.2f cells from the line through the step corners (painted: -0.71 to 0)\n", low, high);
	Check(high - low < 0.2f && low > 0.2f && high < 0.5f, "a stair of whole cells becomes one nearly straight border through the middle of its steps");
	int painted = 0;
	int drawn = 0;
	for (int y = 4 * 8; y < (n - 4) * 8; ++y) {
		for (int x = 4 * 8; x < (n - 4) * 8; ++x) {
			float const px = (float(x) + 0.5f) / 8.0f;
			float const py = (float(y) + 0.5f) / 8.0f;
			float cover[GROUP_COUNT];
			stairs.Fine_At_Place(px, py, cover);
			painted += stairs.Group(int(px), int(py)) == SAND ? 1 : 0;
			drawn += cover[SAND] >= 0.5f ? 1 : 0;
		}
	}
	std::printf("  stairs: area %d -> %d\n", painted, drawn);
	Check(std::abs(drawn - painted) * 50 < painted, "the straightened border holds the stair's area within a fiftieth");
	float cover[GROUP_COUNT];
	stairs.Fine_At_Place(4.5f, 4.5f, cover);
	Check(cover[SAND] == 1.0f && cover[CLEAR] == 0.0f, "far inside a patch the fine field is all that ground");
	stairs.Fine_At_Place(float(n) - 4.5f, float(n) - 4.5f, cover);
	Check(cover[SAND] == 0.0f && cover[CLEAR] == 1.0f, "far outside it holds none");

	// Two families side by side with no piece between them: they meet in one line, with no clear ground between.
	CoverMap pair;
	pair.Reset(n);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			pair.Set_Cell(x, y, x < 12 ? SAND : ROUGH, false, 0, 255);
		}
	}
	pair.Finish_Rows(0, n - 1, first, last);
	bool meets = true;
	for (int k = 0; k <= 40; ++k) {
		pair.Fine_At_Place(11.0f + float(k) / 20.0f, 10.3f, cover);
		meets = meets && cover[CLEAR] < 0.02f && std::fabs(cover[SAND] + cover[ROUGH] - 1.0f) < 0.02f;
	}
	pair.Fine_At_Place(12.0f, 10.3f, cover);
	Check(meets && std::fabs(cover[SAND] - 0.5f) < 0.02f, "two families side by side cross-fade into each other, with no clear ground between");
	pair.Fine_At_Place(11.5f, 10.3f, cover);
	Check(cover[SAND] > 0.6f && cover[SAND] < 0.95f, "their border is a gradual one, about a cell wide");

	// A strip of pieces a quarter covered: its smoothed coverage never reaches a half, and it is still drawn, with about its painted area.
	CoverMap strip;
	strip.Reset(n);
	uint8_t const quarter[FINE_SUBS] = { 128, 128, 0, 0 };
	strip.Set_Slot_Subs(7, quarter);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			bool const in = (y == 12 && x >= 6 && x < 18);
			strip.Set_Cell(x, y, in ? ROUGH : CLEAR, in, 7, 64);
		}
	}
	strip.Finish_Rows(0, n - 1, first, last);
	int area = 0;
	bool unbroken = true;
	for (int x = 8 * 16; x < 16 * 16; ++x) {
		bool column = false;
		for (int y = 10 * 16; y < 15 * 16; ++y) {
			strip.Fine_At_Place((float(x) + 0.5f) / 16.0f, (float(y) + 0.5f) / 16.0f, cover);
			area += cover[ROUGH] >= 0.5f ? 1 : 0;
			column = column || cover[ROUGH] >= 0.5f;
		}
		unbroken = unbroken && column;
	}
	std::printf("  strip: painted area %d samples, drawn %d\n", 8 * 16 * 4, area);
	Check(unbroken, "a strip too thin to reach a half share when smoothed is still drawn, unbroken");
	Check(area >= 8 * 16 * 4 * 4 / 10 && area <= 8 * 16 * 4 * 16 / 10, "and with its painted area, give or take a half of a fine texel's width");

	// A change rebuilt row by row gives the same image as building everything at once.
	CoverMap at_once;
	CoverMap stepped;
	at_once.Reset(n);
	stepped.Reset(n);
	at_once.Set_Slot_Subs(7, quarter);
	stepped.Set_Slot_Subs(7, quarter);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			Scatter_Set(at_once, x, y);
			stepped.Set_Cell(x, y, CLEAR, false, 0, 255);
		}
	}
	at_once.Finish_Rows(0, n - 1, first, last);
	stepped.Finish_Rows(0, n - 1, first, last);
	for (int y = 0; y < n; ++y) {
		bool row_changed = false;
		for (int x = 0; x < n; ++x) {
			row_changed = Scatter_Set(stepped, x, y) || row_changed;
		}
		if (row_changed) {
			stepped.Finish_Rows(y, y, first, last);
		}
	}
	bool same = true;
	for (int i = 0; i < at_once.Image_Width() * at_once.Image_Height() * 4; ++i) {
		same = same && at_once.Image_Data()[i] == stepped.Image_Data()[i];
	}
	Check(same, "rebuilding the rows round each change gives the image a full build gives");

	// Beside a cell that stands in for clear ground the border draws back into the open cell; under one that cannot be read the ground carries on.
	CoverMap edge;
	edge.Reset(n);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			edge.Set_Cell(x, y, x < 12 ? SAND : NONE, false, 0, 255, (x >= 12 && y < 12) ? CLEAR : NONE);
		}
	}
	edge.Finish_Rows(0, n - 1, first, last);
	edge.Fine_At_Place(11.9f, 5.5f, cover);
	float const beside_stand_in = cover[SAND];
	edge.Fine_At_Place(11.9f, 18.5f, cover);
	Check(beside_stand_in < 0.5f && cover[SAND] == 1.0f, "sand draws back from a stand-in for clear ground and runs up to a cell that cannot be read");
	edge.Fine_At_Place(11.0f, 5.5f, cover);
	Check(cover[SAND] > 0.8f, "a cell away from the stand-in the sand is whole again");

	// A cell that is not open but stands in for a family (a slope laid with that ground) counts as all of that family.
	CoverMap laid;
	laid.Reset(n);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			bool const slope = x >= 12 && x < 14 && y < 12;
			laid.Set_Cell(x, y, slope ? int(NONE) : (x < 12 ? int(SAND) : int(CLEAR)), false, 0, 255, slope ? int(SAND) : int(NONE));
		}
	}
	laid.Finish_Rows(0, n - 1, first, last);
	laid.Fine_At_Place(11.9f, 5.5f, cover);
	float const beside_laid = cover[SAND];
	float const green_beside = cover[GREEN];
	laid.Fine_At_Place(12.5f, 5.5f, cover);
	float const in_laid = cover[SAND];
	Check(beside_laid > 0.95f && beside_laid > beside_stand_in + 0.4f && green_beside == 0.0f,
		"sand runs up to a cell that stands in for sand, where it draws back from one that stands in for clear ground");
	Check(in_laid > 0.95f, "and reads as sand inside it");
	// Below the stand-ins' last row the open clear cell takes sand from them: more than when they cannot be read, as a stand-in for no family.
	CoverMap unread;
	unread.Reset(n);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			bool const slope = x >= 12 && x < 14 && y < 12;
			unread.Set_Cell(x, y, slope ? int(NONE) : (x < 12 ? int(SAND) : int(CLEAR)), false, 0, 255);
		}
	}
	unread.Finish_Rows(0, n - 1, first, last);
	laid.Fine_At_Place(12.5f, 12.1f, cover);
	float const below_laid = cover[SAND];
	unread.Fine_At_Place(12.5f, 12.1f, cover);
	float const below_unread = cover[SAND];
	std::printf("  sand below the stand-ins: %.3f laid with sand, %.3f unread\n", below_laid, below_unread);
	Check(below_laid > below_unread + 0.1f, "a stand-in for sand counts as sand for the open ground beside it");
	// Only open cells start a family: past two stand-in cells, out of the open sand's reach, the clear ground holds none.
	bool none_past = true;
	for (float px = 14.1f; px < float(n); px += 0.2f) {
		laid.Fine_At_Place(px, 5.5f, cover);
		none_past = none_past && cover[SAND] == 0.0f;
	}
	Check(none_past, "a stand-in does not carry its family into the clear ground past it");
}

// The look the engine ships (GpuGroundLook BLEND_*), and the same without the bend and the blotch noise: the field's own line.
Look const Shipped = { 0.45f, { 0.30f, 0.12f }, 2.3f, 0.16f, 0.45f, 13.0f, 3.0f };
Look const Quiet = { 0.45f, { 0.0f, 0.0f }, 2.3f, 0.16f, 0.0f, 13.0f, 3.0f };

int const RES = 24;		// Samples a cell along each map axis: about a pixel.

struct Raster
{
	int Size = 0;
	std::vector<uint8_t> Cells;
	uint8_t At(int x, int y) const { return (x < 0 || y < 0 || x >= Size || y >= Size) ? uint8_t(0) : Cells[size_t(x) + size_t(y) * size_t(Size)]; }
};

// The samples of a group as a mask.
std::vector<uint8_t> Mask_Of(Raster const & r, int group)
{
	std::vector<uint8_t> m(r.Cells.size());
	for (size_t i = 0; i < m.size(); ++i) {
		m[i] = r.Cells[i] == uint8_t(group) ? 1 : 0;
	}
	return m;
}

// Labels the 8-connected parts of the samples equal to `value`; returns their sizes. A part that touches the frame gets size -1 when open_frame is set.
std::vector<int> Parts(std::vector<uint8_t> const & m, int size, uint8_t value, bool open_frame)
{
	std::vector<int> label(m.size(), -1);
	std::vector<int> sizes;
	std::vector<int> stack;
	for (int start = 0; start < int(m.size()); ++start) {
		if (m[size_t(start)] != value || label[size_t(start)] >= 0) {
			continue;
		}
		int const id = int(sizes.size());
		int count = 0;
		bool frame = false;
		stack.push_back(start);
		label[size_t(start)] = id;
		while (!stack.empty()) {
			int const at = stack.back();
			stack.pop_back();
			++count;
			int const x = at % size;
			int const y = at / size;
			frame = frame || x == 0 || y == 0 || x == size - 1 || y == size - 1;
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					int const nx = x + dx;
					int const ny = y + dy;
					// Holes are 4-connected so that a part's diagonal neighbours do not leak through its rim.
					if (nx < 0 || ny < 0 || nx >= size || ny >= size || (value == 0 && dx != 0 && dy != 0)) {
						continue;
					}
					int const to = nx + ny * size;
					if (m[size_t(to)] == value && label[size_t(to)] < 0) {
						label[size_t(to)] = id;
						stack.push_back(to);
					}
				}
			}
		}
		sizes.push_back((open_frame && frame) ? -1 : count);
	}
	return sizes;
}

int Count_At_Least(std::vector<int> const & sizes, int least)
{
	int n = 0;
	for (int s : sizes) {
		n += s >= least ? 1 : 0;
	}
	return n;
}

// The samples within `radius` (along either axis) of a set sample.
std::vector<uint8_t> Grown(std::vector<uint8_t> const & m, int size, int radius)
{
	std::vector<uint8_t> rows(m.size(), 0);
	std::vector<uint8_t> out(m.size(), 0);
	for (int y = 0; y < size; ++y) {
		for (int x = 0; x < size; ++x) {
			for (int d = -radius; d <= radius && !rows[size_t(x + y * size)]; ++d) {
				rows[size_t(x + y * size)] = (x + d >= 0 && x + d < size && m[size_t(x + d + y * size)]) ? 1 : 0;
			}
		}
	}
	for (int y = 0; y < size; ++y) {
		for (int x = 0; x < size; ++x) {
			for (int d = -radius; d <= radius && !out[size_t(x + y * size)]; ++d) {
				out[size_t(x + y * size)] = (y + d >= 0 && y + d < size && rows[size_t(x + (y + d) * size)]) ? 1 : 0;
			}
		}
	}
	return out;
}

// A mask without its threads and specks: the samples that some 3 x 3 block of the mask covers.
std::vector<uint8_t> Without_Threads(std::vector<uint8_t> const & m, int size)
{
	std::vector<uint8_t> core(m.size(), 0);
	for (int y = 1; y < size - 1; ++y) {
		for (int x = 1; x < size - 1; ++x) {
			bool all = true;
			for (int dy = -1; dy <= 1 && all; ++dy) {
				for (int dx = -1; dx <= 1 && all; ++dx) {
					all = m[size_t(x + dx + (y + dy) * size)] != 0;
				}
			}
			core[size_t(x + y * size)] = all ? 1 : 0;
		}
	}
	return Grown(core, size, 1);
}

/*
 * A map of painted shapes in the way the game holds one: a cell wholly inside a shape is its plain tile, a cell the
 * outline crosses is a transition piece with its own share mask. The shapes are the ones the redraw must keep: a
 * broad patch, a patch with a hole, a strip a quarter of a cell wide, a tuft smaller than a cell, a lone island of
 * a few pixels, a second family, two families side by side with no piece between them, and a closed block.
 */
int Shape_Group(float x, float y)
{
	auto disc = [&](float cx, float cy, float r) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) < r * r; };
	if (x >= 26.0f && x < 30.0f && y >= 4.0f && y < 9.0f) {
		return SAND;
	}
	if (x >= 30.0f && x < 34.0f && y >= 4.0f && y < 9.0f) {
		return ROUGH;
	}
	if (disc(8.0f, 8.0f, 2.7f) && !disc(8.0f, 8.0f, 1.1f)) {
		return GREEN;
	}
	if (disc(18.3f, 7.6f, 1.8f)) {
		return GREEN;
	}
	// The strip: a quarter of a cell wide, four cells long, along the map diagonal.
	float const along = (x - 6.0f + y - 20.0f) * 0.70710678f;
	float const across = (x - 6.0f - (y - 20.0f)) * 0.70710678f;
	if (std::fabs(across) < 0.125f && along > 0.0f && along < 4.0f) {
		return GREEN;
	}
	if (disc(16.4f, 20.6f, 0.36f) || disc(21.5f, 24.5f, 0.16f)) {
		return GREEN;
	}
	// An H-shaped tuft a little over a cell across.
	float const hx = x - 27.5f;
	float const hy = y - 20.5f;
	if (std::fabs(hy) < 0.6f && (std::fabs(std::fabs(hx) - 0.45f) < 0.17f || (std::fabs(hx) < 0.45f && std::fabs(hy) < 0.15f))) {
		return GREEN;
	}
	if (disc(12.5f, 30.0f, 1.4f) || disc(14.6f, 31.2f, 0.9f)) {
		return CRYSTAL;
	}
	if (disc(27.2f, 30.4f, 2.2f)) {
		return ROUGH;
	}
	return CLEAR;
}

bool Shape_Closed(int cx, int cy)
{
	return (cx >= 20 && cx < 22 && cy >= 28 && cy < 36) || cx < 2 || cy < 2 || cx >= 38 || cy >= 38;
}

// quiet: the look has neither bend nor blotch noise, so the border is the fine field's own line and its shape can be held to the painted one.
void Test_Shapes(Look const & look, bool quiet)
{
	int const n = 40;
	CoverMap map;
	map.Reset(n);
	std::vector<uint8_t> masks(size_t(MASK_W) * size_t(MASK_H), 255);
	int slot = 1;
	bool room = true;
	for (int cy = 0; cy < n; ++cy) {
		for (int cx = 0; cx < n; ++cx) {
			if (Shape_Closed(cx, cy)) {
				map.Set_Cell(cx, cy, NONE, false, 0, 0);
				continue;
			}
			int family = CLEAR;
			int inside = 0;
			uint8_t shares[TILE_W * TILE_H] = {};
			for (int y = 0; y < TILE_H; ++y) {
				for (int x = 0; x < TILE_W; ++x) {
					if (!In_Diamond(x, y)) {
						continue;
					}
					float u = 0.0f;
					float v = 0.0f;
					Pixel_Place(x, y, u, v);
					int const g = Shape_Group(float(cx) + u, float(cy) + v);
					if (g != CLEAR) {
						family = g;
						shares[x + y * TILE_W] = 255;
						++inside;
					}
				}
			}
			if (inside == 0 || inside == 576) {
				map.Set_Cell(cx, cy, family, false, 0, 255);
			} else if (slot < MASK_SLOTS) {
				for (int y = 0; y < TILE_H; ++y) {
					std::copy(shares + y * TILE_W, shares + (y + 1) * TILE_W, masks.begin() + ptrdiff_t(Mask_Index(slot, 0, y)));
				}
				uint8_t subs[FINE_SUBS];
				Piece_Subs(shares, subs);
				map.Set_Slot_Subs(slot, subs);
				map.Set_Cell(cx, cy, family, true, slot++, inside * 255 / 576);
			} else {
				room = false;
			}
		}
	}
	Check(room && slot > 40, "the shapes fit the mask slots");
	int first = 0;
	int last = 0;
	map.Finish_Rows(0, n - 1, first, last);
	Check(map.Patch_At(21.5f, 24.5f) > 0.0f && map.Patch_At(21.5f, 24.5f) < 0.25f && map.Patch_At(27.5f, 20.5f) > 0.0f && map.Patch_At(27.5f, 20.5f) < 1.0f
		&& map.Patch_At(27.5f, 6.5f) == 1.0f && map.Patch_At(27.2f, 30.4f) == 1.0f,
		"the shapes hold tufts with partial redraws and broad patches that are redrawn whole");
	std::vector<uint8_t> lattice(size_t(NOISE_N) * NOISE_N * 2u);
	Noise_Fill(lattice.data());

	Raster classic;
	Raster fix;
	classic.Size = fix.Size = n * RES;
	classic.Cells.assign(size_t(classic.Size) * size_t(classic.Size), 0);
	fix.Cells = classic.Cells;
	bool sums = true;
	bool moved = false;
	bool absent = true;
	bool tufts = true;
	for (int y = 0; y < classic.Size; ++y) {
		for (int x = 0; x < classic.Size; ++x) {
			float const px = (float(x) + 0.5f) / float(RES);
			float const py = (float(y) + 0.5f) / float(RES);
			int const g = Classic_Group_At(map, masks.data(), px, py);
			classic.Cells[size_t(x) + size_t(y) * size_t(classic.Size)] = uint8_t(g);
			float w[GROUP_COUNT];
			float cover[GROUP_COUNT] = {};
			Shares_At(map, masks.data(), lattice.data(), look, px, py, w, cover);
			for (int k = CLEAR; k < GROUP_COUNT; ++k) {
				// A ground that is not at a place has no share there, whatever the noise does; a small patch may hold the pixel's classic ground.
				absent = absent && (cover[k] > 0.0005f || w[k] == 0.0f || k == g);
			}
			// The ground with the largest share; the pixel's classic ground where two are level, as the shader has it.
			int top = g;
			float total = 0.0f;
			for (int k = CLEAR; k < GROUP_COUNT; ++k) {
				total += w[k];
				if (w[k] > w[top]) {
					top = k;
				}
			}
			sums = sums && (g == NONE ? total == 0.0f : std::fabs(total - 1.0f) < 1e-4f);
			fix.Cells[size_t(x) + size_t(y) * size_t(fix.Size)] = uint8_t(top);
			moved = moved || top != g;
			// The H-shaped tuft and the lone island are drawn exactly as painted.
			bool const at_tuft = (px > 26.0f && px < 29.0f && py > 19.0f && py < 22.0f) || (px > 20.5f && px < 22.5f && py > 23.5f && py < 25.5f);
			tufts = tufts && (!at_tuft || top == g);
		}
	}
	Check(sums, "the shares of an open pixel add up to one and a closed pixel has none");
	Check(moved, "the redraw moves borders");
	Check(tufts, "a grass tuft of about a cell and a lone island keep their painted shape, sample for sample");
	Check(absent, "a ground that is not at a place has no share of the pixel, unless it is the pixel's classic ground");

	// The border between the sand and the rough block is a straight cell edge in the map, with no piece: both grounds have a share along it and clear ground none.
	bool blended = true;
	int mixed = 0;
	for (int k = 0; k < 4 * RES; ++k) {
		float const py = 4.5f + float(k) / float(RES);
		float w[GROUP_COUNT];
		Shares_At(map, masks.data(), lattice.data(), Quiet, 30.0f, py, w);
		blended = blended && w[SAND] > 0.2f && w[ROUGH] > 0.2f && w[CLEAR] == 0.0f;
		for (int j = -RES / 2; j <= RES / 2; ++j) {
			Shares_At(map, masks.data(), lattice.data(), look, 30.0f + float(j) / float(RES), py, w);
			mixed += (w[SAND] > 0.05f && w[ROUGH] > 0.05f) ? 1 : 0;
		}
	}
	Check(blended && mixed > 4 * RES, "sand and rough ground side by side get a transition of their own");

	int const size = classic.Size;
	int const least = 12;
	bool areas = true;
	bool parts = true;
	bool holes = true;
	bool reach = true;
	bool threads = true;
	for (int g = SAND; g <= CRYSTAL; ++g) {
		std::vector<uint8_t> const a = Mask_Of(classic, g);
		std::vector<uint8_t> const b = Mask_Of(fix, g);
		int na = 0;
		int nb = 0;
		for (size_t i = 0; i < a.size(); ++i) {
			na += a[i];
			nb += b[i];
		}
		float const ratio = float(nb) / float(std::max(na, 1));
		std::vector<int> const pa = Parts(a, size, 1, false);
		std::vector<int> const pb = Parts(b, size, 1, false);
		// A hole: ground of another group wholly inside this one, under two cells in area.
		std::vector<int> const ha = Parts(a, size, 0, true);
		std::vector<int> const hb = Parts(b, size, 0, true);
		auto little = [](std::vector<int> const & v) {
			int k = 0;
			for (int s : v) {
				k += (s >= 6 && s < 2 * RES * RES) ? 1 : 0;
			}
			return k;
		};
		// Two thirds of a cell: the smoothing rounds a corner off by less, the bend and the blotches add the rest.
		int const reach_limit = RES * 2 / 3;
		std::vector<uint8_t> const ga = Grown(a, size, reach_limit);
		std::vector<uint8_t> const gb = Grown(b, size, reach_limit);
		int out = 0;
		for (size_t i = 0; i < a.size(); ++i) {
			out += ((b[i] && !ga[i]) || (a[i] && !gb[i])) ? 1 : 0;
		}
		// A part that a stretch under three samples wide holds together falls apart, or vanishes, without its threads.
		int const ta = Count_At_Least(Parts(Without_Threads(a, size), size, 1, false), least);
		int const tb = Count_At_Least(Parts(Without_Threads(b, size), size, 1, false), least);
		std::printf("  group %d: area %d -> %d (%.3f), parts %d -> %d (any size %d -> %d), small holes %d -> %d, out of reach %d, parts without threads %d -> %d\n",
			g, na, nb, ratio, Count_At_Least(pa, least), Count_At_Least(pb, least), Count_At_Least(pa, 1), Count_At_Least(pb, 1), little(ha), little(hb), out, ta, tb);
		areas = areas && ratio >= 0.9f && ratio <= 1.1f;
		// The two crystal patches lie three pixels apart: the smoothing may join them, and nothing else.
		int const joins = (g == CRYSTAL) ? 1 : 0;
		// The blotches may leave islands of a few pixels in a border's fade; none is as large as a sixth of a cell.
		parts = parts && Count_At_Least(pb, least) >= Count_At_Least(pa, least) - joins
			&& (quiet ? (Count_At_Least(pb, least) <= Count_At_Least(pa, least) && Count_At_Least(pb, 1) <= Count_At_Least(pa, 1)) : Count_At_Least(pb, RES * RES / 6) <= Count_At_Least(pa, RES * RES / 6));
		holes = holes && (!quiet || little(hb) == little(ha));
		reach = reach && out == 0;
		threads = threads && (!quiet || (tb <= ta && tb >= ta - joins));
	}
	Check(areas, "every ground keeps its area within a tenth");
	Check(parts, quiet ? "every patch, strip, tuft and island is still there, in one piece (two three pixels apart may join), and nothing new appears" : "with the bend and the blotches every patch is still there and no new one is as large as a sixth of a cell");
	Check(holes, "without the blotches no patch gains or loses a hole of under two cells");
	Check(reach, "no outline moves more than two thirds of a cell");
	Check(threads, "without the blotches no patch is drawn out into a thread under three pixels wide");
}

// A cell that is not open and looks like a family: unreadable for that family, ground without it for the others.
void Test_Looks(void)
{
	int const n = 12;
	// Rough ground above row 5, sand below it, and row 5 not open: `row` sets what each of its cells is.
	auto build = [&](CoverMap & map, int (*stand_in)(int), unsigned (*looks)(int)) {
		map.Reset(n);
		for (int y = 0; y < n; ++y) {
			for (int x = 0; x < n; ++x) {
				if (y == 5) {
					map.Set_Cell(x, y, NONE, false, 0, 255, stand_in(x), looks(x));
				} else {
					map.Set_Cell(x, y, y < 5 ? ROUGH : SAND, false, 0, 255);
				}
			}
		}
		int first = 0;
		int last = 0;
		map.Finish_Rows(0, n - 1, first, last);
	};
	CoverMap mixed;
	CoverMap clear;
	CoverMap blind;
	build(mixed, [](int x) { return x % 2 == 0 ? int(NONE) : int(CLEAR); }, [](int x) { return x % 2 == 0 ? 1u << ROUGH : 0u; });
	build(clear, [](int) { return int(CLEAR); }, [](int) { return 0u; });
	build(blind, [](int) { return int(NONE); }, [](int) { return 0u; });
	bool sand_same = true;
	bool rough_differs = false;
	for (int fy = 0; fy < n * FINE; ++fy) {
		for (int fx = 0; fx < n * FINE; ++fx) {
			sand_same = sand_same && mixed.Fine_At(fx, fy)[0] == clear.Fine_At(fx, fy)[0];
			rough_differs = rough_differs || mixed.Fine_At(fx, fy)[1] != clear.Fine_At(fx, fy)[1];
		}
	}
	Check(sand_same, "a cell that looks like rough ground is ground without sand, as a stand-in for clear ground is");
	Check(rough_differs, "and is not that for rough ground");
	CoverMap rough_like;
	build(rough_like, [](int) { return int(NONE); }, [](int) { return 1u << ROUGH; });
	bool rough_same = true;
	for (int fy = 0; fy < n * FINE; ++fy) {
		for (int fx = 0; fx < n * FINE; ++fx) {
			rough_same = rough_same && rough_like.Fine_At(fx, fy)[1] == blind.Fine_At(fx, fy)[1];
		}
	}
	Check(rough_same, "rough ground carries on under a cell that looks like it, as under one that cannot be read");
	float at[GROUP_COUNT];
	float under[GROUP_COUNT];
	rough_like.Fine_At_Place(6.5f, 6.1f, at);
	blind.Fine_At_Place(6.5f, 6.1f, under);
	Check(at[SAND] < under[SAND] - 0.1f && under[SAND] > 0.95f, "sand draws back from a cell that looks like rough ground and not from one that cannot be read");
	// Grass keeps a share of its painted outline: it is not drawn back.
	CoverMap grass_like;
	CoverMap grass_blind;
	for (int pass = 0; pass < 2; ++pass) {
		CoverMap & map = pass == 0 ? grass_like : grass_blind;
		map.Reset(n);
		for (int y = 0; y < n; ++y) {
			for (int x = 0; x < n; ++x) {
				map.Set_Cell(x, y, y == 5 ? NONE : (y < 5 ? ROUGH : GREEN), false, 0, 255, NONE, (y == 5 && pass == 0) ? 1u << ROUGH : 0u);
			}
		}
		int first = 0;
		int last = 0;
		map.Finish_Rows(0, n - 1, first, last);
	}
	bool grass_same = true;
	for (int fy = 0; fy < n * FINE; ++fy) {
		for (int fx = 0; fx < n * FINE; ++fx) {
			grass_same = grass_same && grass_like.Fine_At(fx, fy)[2] == grass_blind.Fine_At(fx, fy)[2];
		}
	}
	Check(grass_same, "grass is not drawn back from a cell that looks like rough ground");
	Check(!rough_like.Set_Cell(3, 5, NONE, false, 0, 255, NONE, 1u << ROUGH) && rough_like.Set_Cell(3, 5, NONE, false, 0, 255, NONE, 1u << SAND), "what a cell looks like is part of its state");
}

// Painted families: their cells keep their art, and another family beside them runs up to their painted ground.
void Test_Painted(void)
{
	int const n = 14;
	std::vector<uint8_t> masks(size_t(MASK_W) * size_t(MASK_H), uint8_t(255));
	std::vector<uint8_t> lattice(size_t(NOISE_N) * size_t(NOISE_N) * 2u);
	Noise_Fill(lattice.data());
	// Slot 1: a piece that is clear ground on its low x half and its family's ground on the other.
	uint8_t subs[FINE_SUBS];
	for (int ty = 0; ty < TILE_H; ++ty) {
		for (int tx = 0; tx < TILE_W; ++tx) {
			float u = 0.0f;
			float v = 0.0f;
			Pixel_Place(tx, ty, u, v);
			masks[Mask_Index(1, tx, ty)] = u < 0.5f ? uint8_t(0) : uint8_t(255);
		}
	}
	for (int i = 0; i < FINE_SUBS; ++i) {
		subs[i] = (i % FINE) * 2 < FINE ? uint8_t(0) : uint8_t(255);
	}
	// Rough ground on x < 5, a sand piece at x = 5 with its clear half toward the rough ground, sand to x = 8, a sand piece at x = 9 turned the same way, clear ground beyond.
	auto build = [&](CoverMap & map, unsigned painted) {
		map.Reset(n);
		map.Set_Painted(painted);
		map.Set_Slot_Subs(1, subs);
		for (int y = 0; y < n; ++y) {
			for (int x = 0; x < n; ++x) {
				bool const piece = (x == 5 || x == 9);
				map.Set_Cell(x, y, x < 5 ? ROUGH : (x < 10 ? SAND : CLEAR), piece, piece ? 1 : 0, piece ? 128 : 255);
			}
		}
		int first = 0;
		int last = 0;
		map.Finish_Rows(0, n - 1, first, last);
	};
	CoverMap painted;
	CoverMap plain;
	build(painted, 1u << SAND);
	build(plain, 0u);
	bool held = true;
	bool own = true;
	bool reached = true;
	bool filled = true;
	bool none_out = true;
	for (int i = 0; i < 40; ++i) {
		float const y = 4.0f + 0.15f * float(i);
		float out[GROUP_COUNT];
		Shares_At(painted, masks.data(), lattice.data(), Quiet, 5.75f, y, out);
		held = held && out[SAND] > 0.999f;
		Shares_At(painted, masks.data(), lattice.data(), Quiet, 9.25f, y, out);
		own = own && out[CLEAR] > 0.999f;
		Shares_At(painted, masks.data(), lattice.data(), Quiet, 4.9f, y, out);
		reached = reached && out[ROUGH] > 0.999f;
		Shares_At(painted, masks.data(), lattice.data(), Quiet, 5.1f, y, out);
		filled = filled && out[ROUGH] > 0.999f;
		for (float x = 0.3f; x < float(n); x += 0.45f) {
			Shares_At(painted, masks.data(), lattice.data(), Quiet, x, y, out);
			int const cell = int(x);
			none_out = none_out && (out[SAND] < 0.001f || (cell >= 5 && cell < 10));
		}
	}
	Check(held, "a painted family's ground in its own cell stays its art beside another family");
	Check(own, "the clear ground a painted piece fades into stays its art where no other family is near");
	Check(reached, "rough ground runs up to a painted family's cell");
	Check(filled, "and takes the part of that cell the painted family does not hold");
	Check(none_out, "a painted family is drawn nowhere but in its own cells");
	float out[GROUP_COUNT];
	Shares_At(plain, masks.data(), lattice.data(), Quiet, 5.1f, 7.5f, out);
	Check(out[ROUGH] < 0.999f, "a family that is not painted is redrawn against rough ground as before");
	float keep = 1.0f;
	CoverMap tuft;
	tuft.Reset(n);
	tuft.Set_Painted(1u << GREEN);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			tuft.Set_Cell(x, y, (x == 6 && y == 6) ? GREEN : CLEAR, false, 0, 255);
		}
	}
	int first = 0;
	int last = 0;
	tuft.Finish_Rows(0, n - 1, first, last);
	keep = tuft.Patch_At(6.5f, 6.5f);
	Check(keep > 0.999f, "a painted family has no small-patch rule of its own");
}

// A transition piece whose background is another ground (e.g. SandGreen: SAND over GREEN) packs base_group and blends with no CLEAR strip between them.
void Test_Base_Groups(void)
{
	uint16_t t[4] = {};
	Pack(10, 20, 4, SAND, true, 7, t, 0, false, GREEN);
	int rx = 0, ry = 0, rc = 0, rg = 0, rs = 0;
	bool ro = false, rpiece = false;
	Unpack(t, rx, ry, rc, rg, ro, rpiece, rs);
	int const rbg = (t[3] >> CODE_BASE_SHIFT) & CODE_GROUP_MASK;
	Check(ro && rpiece && rg == SAND && rbg == GREEN && rs == 7, "Pack preserves group in low bits and stores non-clear base_group in upper bits");

	uint16_t st[4] = {};
	Pack_Slope(50, 60, -12, 8, st, GREEN);
	Unpack(st, rx, ry, rc, rg, ro, rpiece, rs);
	Check(ro && !rpiece && rg == GREEN && (st[3] & CODE_SLOPE) != 0, "Pack_Slope preserves a generated slope's own group");

	int const n = 24;
	CoverMap sg;
	sg.Reset(n);
	uint8_t const half[FINE_SUBS] = { 255, 0, 255, 0 };
	sg.Set_Slot_Subs(7, half);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			if (x < 11) {
				sg.Set_Cell(x, y, SAND, false, 0, 255);
			} else if (x == 11) {
				sg.Set_Cell(x, y, SAND, true, 7, 128, NONE, 0, GREEN);
			} else {
				sg.Set_Cell(x, y, GREEN, false, 0, 255);
			}
		}
	}
	int first = 0, last = 0;
	sg.Finish_Rows(0, n - 1, first, last);
	float cover[GROUP_COUNT];
	bool no_clear = true;
	for (int k = 0; k <= 32; ++k) {
		sg.Fine_At_Place(10.5f + float(k) / 16.0f, 12.5f, cover);
		no_clear = no_clear && cover[CLEAR] < 0.02f && std::fabs(cover[SAND] + cover[GREEN] - 1.0f) < 0.02f;
	}
	sg.Fine_At_Place(11.5f, 12.5f, cover);
	Check(no_clear && cover[SAND] > 0.2f && cover[GREEN] > 0.2f, "SandGreen blends directly between SAND and GREEN without injecting CLEAR dirt");
}

// Across a multi-cell unreadable slope band between GREEN and CLEAR, Smooth_Cell does not snap between 255 and 0 across step(0.998).
void Test_Slope_Smooth_Transition(void)
{
	int const n = 24;
	CoverMap map;
	map.Reset(n);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			int const g = x < 10 ? int(GREEN) : (x < 12 ? int(NONE) : int(CLEAR));
			map.Set_Cell(x, y, g, false, 0, 255);
		}
	}
	int first = 0, last = 0;
	map.Finish_Rows(0, n - 1, first, last);
	uint8_t const w10 = map.Wide_At(10, 12)[GREEN - SAND];
	uint8_t const w11 = map.Wide_At(11, 12)[GREEN - SAND];
	std::printf("  slope wide green across 2-cell unreadable band: w[10]=%d, w[11]=%d\n", int(w10), int(w11));
	Check(w10 < 254 && w11 > 0 && w10 > w11, "Wide_At tapers across an unreadable slope band instead of jumping 255 -> 0");
}

void Test_Green_Threshold_And_Clear_Carrier(void)
{
	Check(PATCH_NONE[GREEN] == 0.0f && PATCH_FULL[GREEN] == 1.5f, "PATCH_NONE[GREEN] is 0.0 and PATCH_FULL[GREEN] is 1.5");
	int const n = 12;
	CoverMap map;
	map.Reset(n);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			map.Set_Cell(x, y, x < 6 ? int(GREEN) : int(CLEAR), false, 0, 255);
		}
	}
	int first = 0, last = 0;
	map.Finish_Rows(0, n - 1, first, last);
	float cover[GROUP_COUNT] = {};
	map.Fine_At_Place(6.0f, 6.5f, cover);
	Check(map.Open(6, 6) && cover[GREEN] > 0.25f && cover[CLEAR] > 0.25f,
		"open CLEAR carrier cell blends across the border against GREEN instead of clamping hard");
}

// Which ground runs on under a tile of the shore.
void Test_Beach_Search(void)
{
	BeachSearch nothing;
	nothing.See(NONE, 1, 0);
	Check(nothing.Ground() == NONE && !nothing.Is_Settled(1) && !nothing.Is_Settled(BEACH_REACH), "no ground near: the tile speaks for itself");

	BeachSearch beach;
	beach.See(SAND, 0, 1);
	Check(beach.Ground() == SAND && beach.Is_Settled(2), "sand beside the place runs on under it");
	beach.See(CLEAR, 1, 0);
	Check(beach.Ground() == SAND, "also where grass lies as near");

	BeachSearch stones;
	stones.See(SAND, 2, 0);
	stones.See(ROUGH, 1, 0);
	Check(stones.Ground() == ROUGH, "of sand and stones the nearer one");

	BeachSearch end;
	end.See(CLEAR, 1, 0);
	end.See(SAND, 2, 0);
	Check(end.Ground() == SAND, "a beach reaches a cell further along the shore than its own cells");
	BeachSearch past;
	past.See(GREEN, 1, 0);
	past.See(SAND, 2, 1);
	Check(past.Ground() == NONE, "and ends there");
	BeachSearch grass;
	grass.See(CLEAR, 1, 0);
	Check(!grass.Is_Settled(2) && grass.Is_Settled(3), "beside grass two rings of cells are enough");
}

// A beach: sand, a column of pieces that fade out toward the shore, then the shore's tiles.
void Test_Beach_Field(void)
{
	int const n = 24;
	uint8_t const fading[FINE_SUBS] = { 255, 64, 255, 64 };		// Whole to the left, a quarter of it to the right.
	float beside[2];
	float under[2];
	float far_under[2];
	for (int pass = 0; pass < 2; ++pass) {
		int const shore = pass == 0 ? int(CLEAR) : int(SAND);
		CoverMap map;
		map.Reset(n);
		map.Set_Beaches(pass != 0);
		map.Set_Slot_Subs(3, fading);
		for (int y = 0; y < n; ++y) {
			for (int x = 0; x < n; ++x) {
				if (x < 11) {
					map.Set_Cell(x, y, SAND, false, 0, 255);
				} else if (x == 11) {
					map.Set_Cell(x, y, SAND, true, 3, 160);
				} else {
					map.Set_Cell(x, y, NONE, false, 0, 0, x < 15 ? shore : int(NONE));
				}
			}
		}
		int first = 0;
		int last = 0;
		map.Finish_Rows(0, n - 1, first, last);
		float cover[GROUP_COUNT];
		map.Fine_At_Place(11.75f, 12.5f, cover);
		beside[pass] = cover[SAND];
		map.Fine_At_Place(12.5f, 12.5f, cover);
		under[pass] = cover[SAND];
		map.Fine_At_Place(14.5f, 12.5f, cover);
		far_under[pass] = cover[SAND];
	}
	Check(beside[0] < 0.6f && under[0] < 0.1f, "without the rule a strip of grass cuts the sand off from the shore");
	Check(beside[1] > 0.98f && under[1] > 0.98f && far_under[1] > 0.98f, "with it the sand is whole up to the water, pieces and all");
}

}

int main()
{
	Test_Pack();
	Test_Slopes();
	Test_Diamond();
	Test_Piece_Shares();
	Test_Cover_Texel();
	Test_Weights();
	Test_Cover_Map();
	Test_Fine();
	Test_Shapes(Quiet, true);
	Test_Shapes(Shipped, false);
	Test_Looks();
	Test_Painted();
	Test_Base_Groups();
	Test_Slope_Smooth_Transition();
	Test_Green_Threshold_And_Clear_Carrier();
	Test_Beach_Search();
	Test_Beach_Field();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
