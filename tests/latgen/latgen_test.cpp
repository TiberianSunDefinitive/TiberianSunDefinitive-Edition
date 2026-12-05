/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Generated ground transition pieces (latgen.h): the diamond, mask pictures, mirrors, composing a piece, the piece's tile file, the neighbour case, ramp geometry, edge fix-ups, the variety pick, set placement and ground on slopes.

#include "latgen.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

using namespace LatGen;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// The place of a pixel centre in its cell, as the ground blend has it.
void Pixel_Place(int x, int y, float & u, float & v)
{
	float const px = float(x) + 0.5f - 24.0f;
	float const py = float(y) + 1.0f;
	u = 0.5f * (py / 12.0f + px / 24.0f);
	v = 0.5f * (py / 12.0f - px / 24.0f);
}

// A mask picture whose other ground lies within `depth` of the edges named in `edges` (bit 0 north ... bit 3 west).
std::vector<uint8_t> Edge_Picture(int edges, float depth)
{
	std::vector<uint8_t> rgba(size_t(TILE_W) * size_t(TILE_H) * 4u);
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			uint8_t * const p = &rgba[(size_t(x) + size_t(y) * size_t(TILE_W)) * 4u];
			p[3] = 255;
			if (!In_Diamond(x, y)) {
				p[0] = 0; p[1] = 0; p[2] = 255;
				continue;
			}
			float u = 0.0f;
			float v = 0.0f;
			Pixel_Place(x, y, u, v);
			float const dist[4] = { v, 1.0f - u, 1.0f - v, u };
			bool other = false;
			for (int e = 0; e < 4; ++e) {
				other = other || ((edges >> e & 1) != 0 && dist[e] < depth);
			}
			p[0] = p[1] = p[2] = other ? 0 : 255;
		}
	}
	return rgba;
}

Mask Edge_Mask(int edges, float depth)
{
	Mask m;
	std::vector<uint8_t> const pic = Edge_Picture(edges, depth);
	Mask_From_Pixels(pic.data(), TILE_W, TILE_H, m);
	return m;
}

// The mean share of the new ground beside the middle of each edge.
void Edge_Shares(Mask const & m, float out[4])
{
	float sum[4] = {};
	int count[4] = {};
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			if (!In_Diamond(x, y)) {
				continue;
			}
			float u = 0.0f;
			float v = 0.0f;
			Pixel_Place(x, y, u, v);
			float const dist[4] = { v, 1.0f - u, 1.0f - v, u };
			float const along[4] = { u, v, u, v };
			for (int e = 0; e < 4; ++e) {
				if (dist[e] < 0.15f && along[e] > 0.3f && along[e] < 0.7f) {
					sum[e] += float(m.Family[x + y * TILE_W]);
					++count[e];
				}
			}
		}
	}
	for (int e = 0; e < 4; ++e) {
		out[e] = count[e] > 0 ? sum[e] / float(count[e]) : 1.0f;
	}
}

int Read_Case(Mask const & m)
{
	float s[4];
	Edge_Shares(m, s);
	return Piece_Case(s[0] < 0.5f, s[1] < 0.5f, s[2] < 0.5f, s[3] < 0.5f);
}

void Test_Diamond(void)
{
	int pixels = 0;
	bool order = true;
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			int const at = Diamond_Index(x, y);
			if (In_Diamond(x, y)) {
				order = order && at == pixels;
				++pixels;
			} else {
				order = order && at == -1;
			}
		}
	}
	Check(pixels == DIAMOND_BYTES, "the diamond holds 576 pixels");
	Check(order, "the stored diamond runs row by row, left to right, and nothing outside it has a place");
	Check(Half_Span(0) == 2 && Half_Span(11) == 24 && Half_Span(12) == 22 && Half_Span(22) == 2 && Half_Span(23) == 0, "rows are 4 to 48 to 4 pixels wide and row 23 is empty");
}

void Test_Mask_Picture(void)
{
	std::vector<uint8_t> pic = Edge_Picture(1, 0.25f);
	Mask m;
	int errors = -1;
	Check(Mask_From_Pixels(pic.data(), TILE_W, TILE_H, m, &errors) == MASK_OK && errors == 0, "a mask with blue outside the diamond is accepted");
	bool known = true;
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			float u = 0.0f;
			float v = 0.0f;
			Pixel_Place(x, y, u, v);
			int const want = In_Diamond(x, y) && v >= 0.25f ? 1 : 0;
			known = known && m.Family[x + y * TILE_W] == want;
		}
	}
	Check(known, "a known mask gives the known pixels: white the new ground, black and outside not");
	Check(Read_Case(m) == 1, "a mask with the other ground along the upper right edge reads as case 1 (north)");

	// Light grey reads as white and dark grey as black.
	std::vector<uint8_t> grey = pic;
	for (size_t i = 0; i < grey.size(); i += 4) {
		if (grey[i + 2] == 255 && grey[i] == 0) {
			continue;
		}
		uint8_t const g = grey[i] != 0 ? 190 : 70;
		grey[i] = grey[i + 1] = grey[i + 2] = g;
	}
	Mask mg;
	Check(Mask_From_Pixels(grey.data(), TILE_W, TILE_H, mg) == MASK_OK && std::memcmp(mg.Family, m.Family, sizeof(m.Family)) == 0, "any other colour reads as the nearer of white and black");

	Check(Mask_From_Pixels(pic.data(), TILE_W, TILE_H - 1, m, &errors) == MASK_SIZE, "a mask of the wrong height is refused");
	Check(Mask_From_Pixels(pic.data(), TILE_W * 2, TILE_H, m, &errors) == MASK_SIZE, "a mask of the wrong width is refused");
	Check(Mask_From_Pixels(nullptr, TILE_W, TILE_H, m, &errors) == MASK_SIZE, "no picture is refused");

	// Three blue pixels inside the diamond and two white ones outside it.
	std::vector<uint8_t> bad = pic;
	int const inside[3][2] = { { 24, 10 }, { 25, 10 }, { 10, 12 } };
	for (auto const & p : inside) {
		uint8_t * const q = &bad[(size_t(p[0]) + size_t(p[1]) * size_t(TILE_W)) * 4u];
		q[0] = 0; q[1] = 0; q[2] = 255;
	}
	int const outside[2][2] = { { 0, 0 }, { 47, 23 } };
	for (auto const & p : outside) {
		uint8_t * const q = &bad[(size_t(p[0]) + size_t(p[1]) * size_t(TILE_W)) * 4u];
		q[0] = 255; q[1] = 255; q[2] = 255;
	}
	Check(Mask_From_Pixels(bad.data(), TILE_W, TILE_H, m, &errors) == MASK_OUTLINE && errors == 5, "a mask whose blue area is not the outside of the diamond is refused, with the number of pixels that differ");
}

void Test_Mirrors(void)
{
	bool cases = true;
	for (int c = 0; c < CASES; ++c) {
		cases = cases && Case_Mirror_X(Case_Mirror_X(c)) == c && Case_Mirror_Y(Case_Mirror_Y(c)) == c;
	}
	Check(cases, "mirroring a case twice gives the case back");
	Check(Case_Mirror_X(1) == 8 && Case_Mirror_X(2) == 4 && Case_Mirror_X(3) == 12 && Case_Mirror_X(15) == 15, "left to right, north changes places with west and east with south");
	Check(Case_Mirror_Y(1) == 2 && Case_Mirror_Y(8) == 4 && Case_Mirror_Y(9) == 6 && Case_Mirror_Y(5) == 10, "top to bottom, north changes places with east and west with south");

	bool pictures = true;
	for (int c = 1; c < CASES; ++c) {
		Mask const m = Edge_Mask(c, 0.3f);
		Mask mx;
		Mask my;
		Mirror_X(m, mx);
		Mirror_Y(m, my);
		pictures = pictures && Read_Case(m) == c && Read_Case(mx) == Case_Mirror_X(c) && Read_Case(my) == Case_Mirror_Y(c);
		Mask back;
		Mirror_X(mx, back);
		pictures = pictures && std::memcmp(back.Family, m.Family, sizeof(m.Family)) == 0;
		Mirror_Y(my, back);
		pictures = pictures && std::memcmp(back.Family, m.Family, sizeof(m.Family)) == 0;
		for (int y = 0; y < TILE_H; ++y) {
			for (int x = 0; x < TILE_W; ++x) {
				pictures = pictures && (In_Diamond(x, y) || (mx.Family[x + y * TILE_W] == 0 && my.Family[x + y * TILE_W] == 0));
			}
		}
	}
	Check(pictures, "a mirrored mask shows the mirrored case, stays inside the diamond and mirrors back to itself");

	// The six basic shapes: one edge, two edges at a side corner, two at the top or bottom corner, two opposite, three, four.
	Mask masks[CASES];
	bool present[CASES] = {};
	int const basic[6] = { 1, 3, 9, 5, 7, 15 };
	for (int c : basic) {
		masks[c] = Edge_Mask(c, 0.3f);
		present[c] = true;
	}
	int const missing = Fill_Missing(masks, present);
	bool filled = missing == 0;
	for (int c = 1; c < CASES; ++c) {
		filled = filled && present[c] && Read_Case(masks[c]) == c;
	}
	Check(filled, "six basic shapes give all fifteen masks by mirroring, each showing its own case");

	Mask one[CASES];
	bool has[CASES] = {};
	one[1] = Edge_Mask(1, 0.3f);
	has[1] = true;
	Check(Fill_Missing(one, has) == 11 && has[1] && has[2] && has[4] && has[8] && !has[3] && !has[15], "one edge mask gives only the four one-edge cases; the rest are reported missing");
}

void Test_Compose(void)
{
	uint8_t family[DIAMOND_BYTES];
	uint8_t base[DIAMOND_BYTES];
	for (int i = 0; i < DIAMOND_BYTES; ++i) {
		family[i] = uint8_t(100 + i % 50);
		base[i] = uint8_t(10 + i % 40);
	}
	Mask const m = Edge_Mask(6, 0.3f);
	uint8_t out[DIAMOND_BYTES];
	Compose(family, base, m, out);
	bool ok = true;
	int from_family = 0;
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			int const at = Diamond_Index(x, y);
			if (at < 0) {
				continue;
			}
			bool const fam = m.Family[x + y * TILE_W] != 0;
			ok = ok && out[at] == (fam ? family[at] : base[at]);
			from_family += fam ? 1 : 0;
		}
	}
	Check(ok, "a piece takes each pixel from the plain tile of the ground its mask names, at the same place");
	Check(Mask_Share(m) == (from_family * 255 + DIAMOND_BYTES / 2) / DIAMOND_BYTES, "the mask's share is the part of the diamond the new ground holds");

	Mask all;
	std::memset(all.Family, 0, sizeof(all.Family));
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			all.Family[x + y * TILE_W] = In_Diamond(x, y) ? 1 : 0;
		}
	}
	Compose(family, base, all, out);
	Check(std::memcmp(out, family, DIAMOND_BYTES) == 0 && Mask_Share(all) == 255, "a mask that is all the new ground gives the plain tile");
}

// A one-cell tile file: header, record offset, record header, diamond, depth data.
std::vector<uint8_t> Tile_File(uint8_t fill, uint8_t tile_type, uint8_t ramp, uint8_t low, uint8_t high)
{
	std::vector<uint8_t> f(20 + RECORD_HEADER + DIAMOND_BYTES * 2, 0);
	int32_t const head[4] = { 1, 1, TILE_W, TILE_H };
	uint32_t const offset = 20;
	std::memcpy(f.data(), head, sizeof(head));
	std::memcpy(f.data() + 16, &offset, sizeof(offset));
	uint8_t * const r = f.data() + offset;
	int32_t const zoff = RECORD_HEADER + DIAMOND_BYTES;
	std::memcpy(r + 12, &zoff, sizeof(zoff));
	r[36] = 2;			// Has depth data.
	r[40] = 3;			// Height.
	r[RECORD_TILE_TYPE] = tile_type;
	r[RECORD_RAMP_TYPE] = ramp;
	for (int i = 0; i < 3; ++i) {
		r[RECORD_LOW_COLOR + i] = low;
		r[RECORD_HIGH_COLOR + i] = high;
	}
	std::memset(r + RECORD_HEADER, fill, DIAMOND_BYTES);
	std::memset(r + RECORD_HEADER + DIAMOND_BYTES, 77, DIAMOND_BYTES);
	return f;
}

void Test_Build_Piece(void)
{
	std::vector<uint8_t> const family = Tile_File(200, 14, 0, 200, 250);
	std::vector<uint8_t> const base = Tile_File(50, 13, 0, 100, 150);
	Mask const m = Edge_Mask(3, 0.3f);
	std::vector<uint8_t> out;
	Check(Build_Piece(family, base, m, out), "a piece is built from two flat one-cell tile files");
	size_t const r = Single_Record(out.data(), out.size());
	bool same = out.size() == family.size() && r == 20;
	// Everything but the diamond and the radar colours is the family's plain tile.
	for (size_t i = 0; i < out.size() && same; ++i) {
		bool const diamond = i >= r + RECORD_HEADER && i < r + RECORD_HEADER + DIAMOND_BYTES;
		bool const radar = i >= r + RECORD_LOW_COLOR && i < r + RECORD_LOW_COLOR + 6;
		same = diamond || radar || out[i] == family[i];
	}
	Check(same, "its height, land type, flags and depth data are the new ground's plain tile's");
	Check(out[r + RECORD_TILE_TYPE] == 14 && out[r + 40] == 3 && out[r + RECORD_RAMP_TYPE] == 0, "it has the new ground's land type and height and is flat");
	bool pixels = true;
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			int const at = Diamond_Index(x, y);
			if (at >= 0) {
				pixels = pixels && out[r + RECORD_HEADER + at] == (m.Family[x + y * TILE_W] != 0 ? 200 : 50);
			}
		}
	}
	Check(pixels, "its diamond is the two grounds as the mask says");
	int const share = Mask_Share(m);
	int const low = out[r + RECORD_LOW_COLOR];
	int const high = out[r + RECORD_HIGH_COLOR];
	Check(std::abs(low - (100 + 100 * share / 255)) <= 1 && std::abs(high - (150 + 100 * share / 255)) <= 1, "its radar colours are the two grounds' mixed by the mask's share");

	std::vector<uint8_t> scratch;
	Check(!Build_Piece(Tile_File(200, 14, 1, 0, 0), base, m, scratch), "a ramp is refused as the new ground's plain tile");
	Check(!Build_Piece(family, Tile_File(50, 13, 5, 0, 0), m, scratch), "a ramp is refused as the other ground's plain tile");
	std::vector<uint8_t> two = family;
	int32_t const cells = 2;
	std::memcpy(two.data(), &cells, sizeof(cells));
	Check(!Build_Piece(two, base, m, scratch), "a tile of more than one cell is refused");
	std::vector<uint8_t> cut(family.begin(), family.begin() + 200);
	Check(!Build_Piece(cut, base, m, scratch) && Single_Record(cut.data(), cut.size()) == 0, "a file too short to hold its diamond is refused");
}

void Test_Case(void)
{
	Check(Piece_Case(false, false, false, false) == 0, "a cell with its own ground on all four sides takes the plain tile");
	Check(Piece_Case(true, false, false, false) == 1 && Piece_Case(false, true, false, false) == 2
		&& Piece_Case(false, false, true, false) == 4 && Piece_Case(false, false, false, true) == 8, "north, east, south and west are bits 1, 2, 4 and 8, as CellClass::Fixup_LAT counts them");
	Check(Piece_Case(true, true, true, true) == 15, "a lone cell takes piece 15");
}

void Test_Ramps(void)
{
	bool flat = true;
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			if (!In_Diamond(x, y)) {
				continue;
			}
			float u = 0.0f;
			float v = 0.0f;
			Ramp_Place(0, float(x) + 0.5f, float(y) + 1.0f, u, v);
			int fx = 0;
			int fy = 0;
			Flat_Pixel(u, v, fx, fy);
			flat = flat && fx == x && fy == y;
		}
	}
	Check(flat, "on flat ground every pixel of the diamond is its own place");

	bool round = true;
	float worst = 0.0f;
	for (int ramp = 1; ramp <= 12; ++ramp) {
		for (int iu = 1; iu < 10; ++iu) {
			for (int iv = 1; iv < 10; ++iv) {
				float const u = float(iu) / 10.0f;
				float const v = float(iv) / 10.0f;
				float const px = 24.0f + (u - v) * 24.0f;
				float const py = (u + v) * 12.0f - Ramp_Height(ramp, u, v) * float(LEVEL_PIXELS);
				float ru = 0.0f;
				float rv = 0.0f;
				Ramp_Place(ramp, px, py, ru, rv);
				// Where a ramp faces the viewer edge on, a row of the screen holds a stretch of ground: only the screen position must agree.
				float const qx = 24.0f + (ru - rv) * 24.0f;
				float const qy = (ru + rv) * 12.0f - Ramp_Height(ramp, ru, rv) * float(LEVEL_PIXELS);
				worst = std::max(worst, std::max(std::fabs(qx - px), std::fabs(qy - py)));
			}
		}
	}
	round = worst < 0.05f;
	Check(round, "a place on a straight or corner ramp is found again from the pixel it is drawn at");

	Check(Ramp_Height(1, 1.0f, 0.5f) == 1.0f && Ramp_Height(1, 0.0f, 0.5f) == 0.0f, "the west ramp rises from its west edge to its east edge");
	Check(Ramp_Height(5, 1.0f, 1.0f) == 1.0f && Ramp_Height(5, 0.0f, 0.0f) == 0.0f && Ramp_Height(5, 1.0f, 0.0f) == 0.0f, "an outside corner has one corner high");
	Check(Ramp_Height(9, 0.0f, 0.0f) == 0.0f && Ramp_Height(9, 1.0f, 0.0f) == 1.0f && Ramp_Height(9, 0.0f, 1.0f) == 1.0f, "an inside corner has three corners high");

	int lift = -1;
	Check(Ramp_Edge_Level(1, EDGE_W, lift) && lift == 0 && Ramp_Edge_Level(1, EDGE_E, lift) && lift == 1
		&& !Ramp_Edge_Level(1, EDGE_N, lift) && !Ramp_Edge_Level(1, EDGE_S, lift), "the west ramp's foot is its west edge and its top its east edge");
	bool corners = true;
	for (int ramp = 5; ramp <= 8; ++ramp) {
		int level = 0;
		for (int e = 0; e < EDGE_COUNT; ++e) {
			if (Ramp_Edge_Level(ramp, e, lift)) {
				++level;
				corners = corners && lift == 0;
			}
		}
		corners = corners && level == 2 && Ramp_Is_Corner(ramp);
	}
	for (int ramp = 9; ramp <= 12; ++ramp) {
		int level = 0;
		for (int e = 0; e < EDGE_COUNT; ++e) {
			if (Ramp_Edge_Level(ramp, e, lift)) {
				++level;
				corners = corners && lift == 1;
			}
		}
		corners = corners && level == 2 && Ramp_Is_Corner(ramp);
	}
	Check(corners, "an outside corner has two level edges at its foot, an inside corner two at its top");
	bool steep = !Ramp_Is_Corner(0) && !Ramp_Is_Corner(4) && !Ramp_Is_Corner(13) && !Ramp_Is_Corner(17) && !Ramp_Is_Corner(20);
	for (int ramp = 13; ramp <= 16; ++ramp) {
		for (int e = 0; e < EDGE_COUNT; ++e) {
			steep = steep && !Ramp_Edge_Level(ramp, e, lift);
		}
	}
	Check(steep, "flat ground, straight, steep and double ramps are not corner ramps, and a steep ramp has no level edge");
	Check(!Ramp_Edge_Level(21, EDGE_N, lift) && !Ramp_Edge_Level(-1, EDGE_N, lift) && !Ramp_Edge_Level(5, 4, lift) && Ramp_Height(21, 0.5f, 0.5f) == 0.0f, "a ramp or edge outside the tables is not level and counts as flat");
}

void Test_Fixups(void)
{
	// A tile with art in the lower half of its diamond and four rows of raised art above it.
	int const rows = Fix_Mask_Rows(-4);
	Check(rows == TILE_H + 4 && Fix_Mask_Rows(0) == TILE_H && Fix_Mask_Rows(3) == TILE_H, "a fix-up mask is the diamond's box and the rows of raised art above it");
	std::vector<uint8_t> art(size_t(TILE_W) * size_t(rows), 0);
	std::vector<uint8_t> pic(art.size() * 4u, 0);
	int black = 0;
	for (int y = 0; y < rows; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(TILE_W);
			bool const has = (y < 4 && x >= 20 && x < 28) || (y >= 4 + 12 && In_Diamond(x, y - 4));
			art[i] = has ? 9 : 0;
			uint8_t * const p = &pic[i * 4u];
			if (!has) {
				p[2] = 255;
			} else if (x < 24) {
				p[0] = p[1] = p[2] = 255;
			} else {
				++black;
			}
		}
	}
	std::vector<uint8_t> mask;
	int errors = -1;
	Check(Fix_Mask_From_Pixels(pic.data(), TILE_W, rows, rows, art.data(), mask, &errors) == MASK_OK && errors == 0, "a fix-up mask with blue exactly where the ramp has no art is accepted");
	bool known = mask.size() == art.size();
	int taken = 0;
	for (int y = 0; y < rows && known; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(TILE_W);
			known = known && mask[i] == ((art[i] != 0 && x >= 24) ? 1 : 0);
			taken += mask[i];
		}
	}
	Check(known && taken == black, "black lets the flat ground in, white keeps the ramp's art, and nothing outside the art is touched");
	Check(Fix_Mask_From_Pixels(pic.data(), TILE_W, rows, rows + 1, art.data(), mask, &errors) == MASK_SIZE
		&& Fix_Mask_From_Pixels(pic.data(), TILE_W - 1, rows, rows, art.data(), mask, &errors) == MASK_SIZE
		&& Fix_Mask_From_Pixels(nullptr, TILE_W, rows, rows, art.data(), mask, &errors) == MASK_SIZE, "a fix-up mask of the wrong size is refused");
	std::vector<uint8_t> bad = pic;
	bad[2] = 0;					// A pixel outside the art that is not blue.
	size_t const inside = (size_t(24) + size_t(rows - 6) * size_t(TILE_W)) * 4u;
	bad[inside] = 0; bad[inside + 1] = 0; bad[inside + 2] = 255;		// A blue pixel inside the art.
	Check(Fix_Mask_From_Pixels(bad.data(), TILE_W, rows, rows, art.data(), mask, &errors) == MASK_OUTLINE && errors == 2, "a fix-up mask whose blue area is not the outside of the ramp's art is refused, with the number of pixels that differ");

	Check(Nearest_Edge(1 | 8, 0.5f, 0.1f) == EDGE_N && Nearest_Edge(1 | 8, 0.1f, 0.5f) == EDGE_W, "a place takes the ground of the nearest edge that meets flat ground");
	Check(Nearest_Edge(2, 0.1f, 0.1f) == EDGE_E && Nearest_Edge(0, 0.5f, 0.5f) == -1, "only the edges named count, and with none named there is no ground to take");
	int fx = 0;
	int fy = 0;
	Flat_Pixel(0.95f, 0.5f, fx, fy);
	float u = 0.0f;
	float v = 0.0f;
	Pixel_Place(fx, fy, u, v);
	Check(In_Diamond(fx, fy) && std::fabs(u - 0.95f) < 0.06f && std::fabs(v - 0.5f) < 0.06f, "the flat ground's art is read at the same place of its own diamond");
}

void Test_Mix(void)
{
	int picked = 0;
	bool fixed = true;
	for (int y = 0; y < 200; ++y) {
		for (int x = 0; x < 200; ++x) {
			bool const p = Mix_Pick(x, y, 35);
			fixed = fixed && p == Mix_Pick(x, y, 35);
			picked += p ? 1 : 0;
		}
	}
	Check(fixed, "a cell's pick is the same every time it is asked");
	Check(picked > 40000 * 32 / 100 && picked < 40000 * 38 / 100, "about the asked share of cells draws the generated piece");
	bool ends = true;
	int runs = 0;
	for (int x = 0; x < 500; ++x) {
		ends = ends && !Mix_Pick(x, 7, 0) && Mix_Pick(x, 7, 100);
		runs += Mix_Pick(x, 31, 50) != Mix_Pick(x + 1, 31, 50) ? 1 : 0;
	}
	Check(ends, "a share of none picks no cell and a share of all picks every cell");
	Check(runs > 180 && runs < 320, "picked cells are scattered, not in runs along a row");
}

void Test_Placement(void)
{
	Check(Placeholder_Tiles(1032, 1050) == 18, "a set wanted past the theatre's last tile is reached with placeholder tiles");
	Check(Placeholder_Tiles(1032, 1032) == 0, "a set wanted right after the theatre's last tile needs none");
	Check(Placeholder_Tiles(1062, 1050) == -1, "a set wanted below what the theatre holds cannot be placed there");
}

// A straight ramp's art box as a stock slope has it: the diamond and 12 rows of raised art above it, every pixel art.
void Slope_Box(int ramp, int & top, int & rows, std::vector<uint8_t> & art, uint8_t index)
{
	top = -LEVEL_PIXELS;
	rows = Fix_Mask_Rows(top);
	art.assign(size_t(TILE_W) * size_t(rows), uint8_t(0));
	for (int y = 0; y < rows; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			// The art of a slope: the pixels whose ground lies inside the cell.
			float u = 0.0f;
			float v = 0.0f;
			Ramp_Place(ramp, float(x) + 0.5f, float(y + top) + 1.0f, u, v);
			float const d = (float(x) + 0.5f - 24.0f) / 24.0f;
			float const s = u + v;
			float const sy = float(LEVEL_PIXELS) * (s - Ramp_Height(ramp, u, v));
			if (std::fabs(d) < 0.98f && s > std::fabs(d) + 0.02f && s < 2.0f - std::fabs(d) - 0.02f && std::fabs(sy - (float(y + top) + 1.0f)) < 1.0f) {
				art[size_t(x) + size_t(y) * size_t(TILE_W)] = index;
			}
		}
	}
}

void Test_Slope_Ground(void)
{
	int top = 0;
	int rows = 0;
	std::vector<uint8_t> art;
	Slope_Box(3, top, rows, art, 7);
	int art_pixels = 0;
	for (uint8_t a : art) {
		art_pixels += a != 0 ? 1 : 0;
	}
	Check(art_pixels > 200, "the test slope has art above and inside the diamond's box");

	// A slope mask takes white as the ground laid on the slope.
	std::vector<uint8_t> pic(size_t(TILE_W) * size_t(rows) * 4u, uint8_t(0));
	for (size_t i = 0; i < art.size(); ++i) {
		uint8_t * const p = &pic[i * 4u];
		p[3] = 255;
		if (art[i] == 0) {
			p[2] = 255;
		} else if (int(i % TILE_W) < TILE_W / 2) {
			p[0] = p[1] = p[2] = 255;
		}
	}
	std::vector<uint8_t> laid;
	std::vector<uint8_t> let_in;
	int errors = -1;
	Check(Art_Mask_From_Pixels(pic.data(), TILE_W, rows, rows, art.data(), true, laid, &errors) == MASK_OK && errors == 0
		&& Fix_Mask_From_Pixels(pic.data(), TILE_W, rows, rows, art.data(), let_in, &errors) == MASK_OK, "a slope mask with blue exactly where the slope has no art is accepted");
	bool split = true;
	for (size_t i = 0; i < art.size(); ++i) {
		if (art[i] != 0) {
			bool const left = int(i % TILE_W) < TILE_W / 2;
			split = split && laid[i] == (left ? 1 : 0) && let_in[i] == (left ? 0 : 1);
		} else {
			split = split && laid[i] == 0;
		}
	}
	Check(split, "a slope mask reads white as the laid ground, a fix-up mask the same picture's black as the ground let in");

	// The flat mask of a case carried onto the slope keeps its side of the cell: screen x does not depend on height.
	Mask west = {};
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			west.Family[x + y * TILE_W] = uint8_t(In_Diamond(x, y) && x < TILE_W / 2 ? 1 : 0);
		}
	}
	std::vector<uint8_t> carried;
	Carry_Mask(3, top, rows, art.data(), west, carried);
	bool sides = true;
	int carried_pixels = 0;
	for (size_t i = 0; i < art.size(); ++i) {
		int const x = int(i % TILE_W);
		if (art[i] == 0) {
			sides = sides && carried[i] == 0;
		} else if (x <= TILE_W / 2 - 2 || x >= TILE_W / 2 + 1) {
			sides = sides && carried[i] == (x < TILE_W / 2 ? 1 : 0);
		}
		carried_pixels += carried[i];
	}
	Check(sides && carried_pixels > 0, "a flat mask carried onto a slope lays the ground on the same side of the cell, on art only");
	Mask all = {};
	for (int i = 0; i < TILE_W * TILE_H; ++i) {
		all.Family[i] = 1;
	}
	Carry_Mask(3, top, rows, art.data(), all, carried);
	bool covers = true;
	for (size_t i = 0; i < art.size(); ++i) {
		covers = covers && carried[i] == (art[i] != 0 ? 1 : 0);
	}
	Check(covers, "a mask of all new ground carried onto a slope covers all of its art and nothing else");

	// Light: a palette of greys, the art one grey and the flat reference another.
	uint8_t rgb[768];
	for (int i = 0; i < 256; ++i) {
		rgb[i * 3 + 0] = rgb[i * 3 + 1] = rgb[i * 3 + 2] = uint8_t(i);
	}
	std::vector<uint8_t> grey(art.size(), uint8_t(0));
	for (size_t i = 0; i < art.size(); ++i) {
		grey[i] = art[i] != 0 ? uint8_t(60) : uint8_t(0);
	}
	std::vector<uint16_t> shade;
	Slope_Shade(rows, grey.data(), rgb, 120, 3, shade);
	bool half = true;
	for (size_t i = 0; i < art.size(); ++i) {
		if (art[i] != 0) {
			half = half && shade[i] == 128;
		}
	}
	Check(half, "a slope half as bright as the flat reference ground lights the laid ground at half");
	Slope_Shade(rows, grey.data(), rgb, 10, 3, shade);
	bool held = true;
	for (size_t i = 0; i < art.size(); ++i) {
		held = held && (art[i] == 0 || shade[i] == 410);
	}
	Check(held, "the light of a slope is held to at most 1.6 times the flat ground's");

	std::vector<uint8_t> candidates = { 10, 50, 100, 200 };
	Check(Nearest_Index(rgb, candidates, 90, 90, 90) == 100 && Nearest_Index(rgb, candidates, 0, 0, 0) == 10 && Nearest_Index(rgb, candidates, 255, 255, 255) == 200,
		"a laid pixel takes the nearest colour among the candidates");

	// Laying: every pixel of a flat diamond of grey 200, lit at half, becomes the candidate nearest grey 100.
	std::vector<uint8_t> ground(DIAMOND_BYTES, uint8_t(200));
	Slope_Shade(rows, grey.data(), rgb, 120, 3, shade);
	std::vector<uint8_t> out(grey);
	Carry_Mask(3, top, rows, art.data(), west, carried);
	Lay_Ground(3, top, rows, grey.data(), carried.data(), ground.data(), rgb, shade, candidates, out.data());
	bool laid_ok = true;
	int changed = 0;
	for (size_t i = 0; i < art.size(); ++i) {
		if (art[i] == 0) {
			laid_ok = laid_ok && out[i] == 0;
		} else if (carried[i] != 0) {
			laid_ok = laid_ok && out[i] == 100;
			changed++;
		} else {
			laid_ok = laid_ok && out[i] == 60;
		}
	}
	Check(laid_ok && changed > 0, "the ground is laid where the mask says, lit as the slope, and the rest keeps the slope's art");
}

// Soft ground beside slopes: feathered shares and laying by share.
void Test_Soft_Slopes(void)
{
	int top = 0;
	int rows = 0;
	std::vector<uint8_t> art;
	Slope_Box(3, top, rows, art, 7);
	// Shares across the box: none at its west side, whole at its east side, partial between.
	std::vector<uint8_t> alpha(art.size(), uint8_t(0));
	for (size_t i = 0; i < art.size(); ++i) {
		int const x = int(i % TILE_W);
		alpha[i] = art[i] != 0 ? uint8_t(std::min(255, std::max(0, (x - 8) * 255 / 32))) : uint8_t(0);
	}
	int partial = 0;
	int full = 0;
	bool on_art = true;
	for (size_t i = 0; i < art.size(); ++i) {
		on_art = on_art && (art[i] != 0 || alpha[i] == 0);
		partial += (alpha[i] > 0 && alpha[i] < 255) ? 1 : 0;
		full += alpha[i] == 255 ? 1 : 0;
	}
	Check(on_art && partial > 40 && full > 40, "the shares lie on art only, a wide band of them partial");

	std::vector<uint8_t> before(alpha);
	Feather(rows, alpha, 5u);
	bool kept = true;
	int moved = 0;
	for (size_t i = 0; i < alpha.size(); ++i) {
		if (before[i] == 0 || before[i] == 255) {
			kept = kept && alpha[i] == before[i];
		} else {
			moved += alpha[i] != before[i] ? 1 : 0;
		}
	}
	Check(kept && moved > partial / 3, "the feather moves partial shares by noise and keeps whole ones");
	std::vector<uint8_t> again(before);
	Feather(rows, again, 5u);
	std::vector<uint8_t> other(before);
	Feather(rows, other, 6u);
	Check(again == alpha && other != alpha, "the feather is fixed by its seed and differs between seeds");

	// Laying by share: 255 lays as Lay_Ground does, 0 keeps the art, a half share mixes the colours.
	uint8_t rgb[768];
	for (int i = 0; i < 256; ++i) {
		rgb[i * 3 + 0] = rgb[i * 3 + 1] = rgb[i * 3 + 2] = uint8_t(i);
	}
	std::vector<uint8_t> grey(art.size(), uint8_t(0));
	for (size_t i = 0; i < art.size(); ++i) {
		grey[i] = art[i] != 0 ? uint8_t(60) : uint8_t(0);
	}
	std::vector<uint16_t> shade;
	Slope_Shade(rows, grey.data(), rgb, 60, 3, shade);
	std::vector<uint8_t> ground(DIAMOND_BYTES, uint8_t(200));
	std::vector<uint8_t> candidates;
	for (int c = 1; c < 256; ++c) {
		candidates.push_back(uint8_t(c));
	}
	std::vector<uint8_t> whole(art.size(), uint8_t(0));
	std::vector<uint8_t> ones(art.size(), uint8_t(0));
	for (size_t i = 0; i < art.size(); ++i) {
		whole[i] = art[i] != 0 ? uint8_t(255) : uint8_t(0);
		ones[i] = art[i] != 0 ? uint8_t(1) : uint8_t(0);
	}
	std::vector<uint8_t> soft_out(grey);
	std::vector<uint8_t> hard_out(grey);
	Lay_Ground_Soft(3, top, rows, grey.data(), whole.data(), ground.data(), rgb, shade, candidates, 0u, soft_out.data());
	Lay_Ground(3, top, rows, grey.data(), ones.data(), ground.data(), rgb, shade, candidates, hard_out.data());
	Check(soft_out == hard_out, "a whole share lays the ground exactly as the hard mask does");
	std::vector<uint8_t> halves(art.size(), uint8_t(0));
	for (size_t i = 0; i < art.size(); ++i) {
		halves[i] = art[i] != 0 ? uint8_t(128) : uint8_t(0);
	}
	std::vector<uint8_t> mixed(grey);
	Lay_Ground_Soft(3, top, rows, grey.data(), halves.data(), ground.data(), rgb, shade, candidates, 0u, mixed.data());
	bool between = true;
	long total = 0;
	int count = 0;
	for (size_t i = 0; i < art.size(); ++i) {
		if (art[i] != 0) {
			between = between && mixed[i] > 60 && mixed[i] < 200;
			total += mixed[i];
			count++;
		}
	}
	float const mean = count > 0 ? float(total) / float(count) : 0.0f;
	Check(between && mean > 115.0f && mean < 145.0f, "a half share mixes the art's colour and the ground's, with a fine grain about the mean");

	bool range = true;
	int seen[SLOPE_VARIANTS] = {};
	for (int y = 0; y < 64; ++y) {
		for (int x = 0; x < 64; ++x) {
			int const v = Slope_Variant(x, y);
			range = range && v >= 0 && v < SLOPE_VARIANTS && v == Slope_Variant(x, y);
			if (v >= 0 && v < SLOPE_VARIANTS) {
				seen[v]++;
			}
		}
	}
	bool spread = true;
	for (int v = 0; v < SLOPE_VARIANTS; ++v) {
		spread = spread && seen[v] > 4096 / SLOPE_VARIANTS / 2;
	}
	Check(range && spread, "each cell draws one of the slope's variants, fixed by position and spread over all of them");

	// A piece joined to a laid slope on its west edge: whole at that edge, none past JOIN_REACH, falling steadily between.
	std::vector<uint8_t> join;
	Join_Alpha(8, join);
	float u = 0.0f;
	float v = 0.0f;
	bool join_ok = true;
	int partial_join = 0;
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			uint8_t const a = join[size_t(x) + size_t(y) * size_t(TILE_W)];
			if (!In_Diamond(x, y)) {
				join_ok = join_ok && a == 0;
				continue;
			}
			Pixel_Place(x, y, u, v);
			if (u > JOIN_REACH + 0.05f) {
				join_ok = join_ok && a == 0;
			} else if (u < 0.03f) {
				join_ok = join_ok && a > 230;
			} else if (a > 0 && a < 255) {
				partial_join++;
			}
		}
	}
	Check(join_ok && partial_join > 60, "a joined edge lets the ground in wholly at the edge and fades it out within JOIN_REACH");
	Join_Alpha(0, join);
	bool none_joined = true;
	for (uint8_t a : join) {
		none_joined = none_joined && a == 0;
	}
	Check(none_joined, "a piece joined on no edge lets nothing in");
}

// Ground drawn on a slope at the density of flat ground: each screen pixel a texel of the flat cell at the level it reads.
void Test_Slope_Texel(void)
{
	// A slope cell at (10, 20); tile pixels from its diamond's top left at its own level, raised art up to two levels above.
	bool one_to_one = true;
	bool inside = true;
	for (int lift = 0; lift <= 2; ++lift) {
		for (int py = -2 * LEVEL_PIXELS; py < TILE_H; ++py) {
			for (int px = 0; px < TILE_W; ++px) {
				float const pu = 10.0f + (float(py) + 0.5f) / 24.0f + (float(px) + 0.5f - 24.0f) / 48.0f;
				float const pv = 20.0f + (float(py) + 0.5f) / 24.0f - (float(px) + 0.5f - 24.0f) / 48.0f;
				int cx = 0;
				int cy = 0;
				int x = 0;
				int y = 0;
				Slope_Texel(pu, pv, lift, cx, cy, x, y);
				// Where the flat cell (cx, cy) `lift` levels up draws that texel.
				int const sx = 24 * ((cx - 10) - (cy - 20)) + x;
				int const sy = 12 * ((cx - 10) + (cy - 20)) - LEVEL_PIXELS * lift + y;
				one_to_one = one_to_one && sx == px && sy == py;
				inside = inside && In_Diamond(x, y);
			}
		}
	}
	Check(one_to_one && inside, "a slope's pixel shows the texel a flat cell at its level draws there: one pixel, one texel");

	// Down a column of a steep face (ramp 15 rises two levels away from the viewer) the texel steps a row a pixel.
	bool no_stretch = true;
	for (int lift = 0; lift <= 2; ++lift) {
		int last = -1000;
		for (int py = -2 * LEVEL_PIXELS; py < TILE_H; ++py) {
			float const pu = 10.0f + (float(py) + 0.5f) / 24.0f + (17.5f - 24.0f) / 48.0f;
			float const pv = 20.0f + (float(py) + 0.5f) / 24.0f - (17.5f - 24.0f) / 48.0f;
			int cx = 0;
			int cy = 0;
			int x = 0;
			int y = 0;
			Slope_Texel(pu, pv, lift, cx, cy, x, y);
			int const row = 12 * (cx + cy) + y;
			no_stretch = no_stretch && (last == -1000 || row == last + 1);
			last = row;
		}
	}
	Check(no_stretch, "down a steep face the ground moves one texel row a pixel, as on flat ground");

	bool ends = true;
	for (int i = -10; i <= 10; ++i) {
		float const n = float(i) / 10.0f;
		ends = ends && Slope_Lift(0.0f, n) == 0 && Slope_Lift(1.0f, n) == 1 && Slope_Lift(2.0f, n) == 2;
	}
	Check(ends, "a slope reads as the ground below at its foot and as the ground above at its top, whatever the noise");
	Check(Slope_Lift(0.5f, -1.0f) == 0 && Slope_Lift(0.5f, 1.0f) == 1 && Slope_Lift(0.3f, 0.0f) == 0 && Slope_Lift(0.7f, 0.0f) == 1,
		"across the middle of a slope the noise moves the change from one level to the next");
}

}

int main()
{
	Test_Diamond();
	Test_Mask_Picture();
	Test_Mirrors();
	Test_Compose();
	Test_Build_Piece();
	Test_Case();
	Test_Ramps();
	Test_Fixups();
	Test_Mix();
	Test_Placement();
	Test_Slope_Ground();
	Test_Soft_Slopes();
	Test_Slope_Texel();
	std::printf("\n%s (%d failed)\n", Failures == 0 ? "ALL PASSED" : "FAILURES", Failures);
	return Failures == 0 ? 0 : 1;
}
