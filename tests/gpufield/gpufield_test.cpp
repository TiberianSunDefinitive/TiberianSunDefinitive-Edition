/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The per-cell GPU fields at both sides (gpufield.h): the instance's surface code, and the two fields that follow
// changed cells only (aofield.h, tibfield.h) against the same fields made whole.

#include "aofield.h"
#include "gpufield.h"
#include "tibfield.h"

#include <cstdio>
#include <random>

namespace {

int Failures = 0;

void Check(bool condition, char const * what, int side = 0)
{
	std::printf("%-78s %4d %s\n", what, side, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Side(void)
{
	Check(GpuField::Side_For(255, 256) == 512 && GpuField::Side_For(1, 1) == 512 && GpuField::Side_For(0, 0) == 512, "a map of today's sizes keeps the side it has");
	Check(GpuField::Side_For(256, 256) == 1024 && GpuField::Side_For(500, 499) == 1024 && GpuField::Side_For(998, 1) == 1024, "a larger one takes the large side");
	Check(GpuField::Side == GpuField::SIDE_SMALL, "the small side stands before any map");
}


// As shaders/terrain_code.sh undoes the two words, in floats.
struct Undone
{
	float Shade, RockFace, Mountain, Lamps, Kind, Light, Motion, X, Y;
};

Undone Undo(float shade_word, float cell_word)
{
	Undone u;
	u.Light = std::floor(shade_word / 65536.0f);
	float left = shade_word - u.Light * 65536.0f;
	u.Kind = std::floor(left / 1024.0f);
	left -= u.Kind * 1024.0f;
	u.Mountain = std::floor(left / 512.0f);
	left -= u.Mountain * 512.0f;
	u.RockFace = std::floor(left / 256.0f);
	u.Shade = left - u.RockFace * 256.0f;
	u.Lamps = u.RockFace * u.Mountain;
	u.RockFace -= u.Lamps;
	u.Mountain -= u.Lamps;
	u.Motion = std::floor(cell_word / 1048576.0f);
	float const cell = cell_word - u.Motion * 1048576.0f;
	u.Y = std::floor(cell / 1024.0f);
	u.X = cell - u.Y * 1024.0f;
	return u;
}


void Test_Code(void)
{
	bool exact = true;
	bool read = true;
	int const at[] = { 0, 1, 255, 510, 511, 512, 767, 998, 1023 };
	int const lights[] = { 0, 1, 2, 16, 241, GpuField::LIGHTS - 1 };
	float const shades[] = { 0.0f, 1.0f, 127.0f, 254.0f, 255.0f };
	auto const check = [&](int x, int y, int kind, float shade, int rock, int mountain, int light, int motion) {
		double const code = GpuField::Cell_Code(x, y) + double(kind);
		float const word = GpuField::Code_Shade(code, shade + float(rock) * GpuField::ROCK_FACE + float(mountain) * GpuField::MOUNTAIN, light);
		float const cell = GpuField::Code_Cell(code, motion);
		Undone const u = Undo(word, cell);
		exact = exact && u.Shade == shade && u.RockFace == float(rock & ~mountain) && u.Mountain == float(mountain & ~rock) && u.Lamps == float(rock & mountain) && u.Kind == float(kind)
			&& u.Light == float(light) && u.Motion == float(motion) && u.X == float(x) && u.Y == float(y);
		int cx, cy;
		GpuField::Instance_Cell(cell, cx, cy);
		read = read && cx == x && cy == y && GpuField::Instance_Kind(word) == kind && (int(code) & 63) == kind;
	};
	for (int kind = 0; kind < GpuField::KINDS; ++kind) {
		for (float shade : shades) {
			for (int flags = 0; flags < 4; ++flags) {
				for (int light : lights) {
					check(1023, 1023, kind, shade, flags & 1, flags >> 1, light, GpuField::MOTIONS - 1);
					check(0, 0, kind, shade, flags & 1, flags >> 1, light, 0);
				}
			}
		}
	}
	for (int y : at) {
		for (int x : at) {
			for (int motion = 0; motion < GpuField::MOTIONS; ++motion) {
				check(x, y, 0, 0.0f, 0, 0, 0, motion);
				check(x, y, GpuField::KINDS - 1, 255.0f, 1, 1, GpuField::LIGHTS - 1, motion);
			}
		}
	}
	Check(exact, "every field of an instance's two words comes back exactly, each at its largest value beside all others at theirs");
	Check(read, "and the grass reads the same kind and cell");
	double const full = GpuField::Cell_Code(1023, 1023) + double(GpuField::KINDS - 1);
	Check(GpuField::Code_Shade(full, 255.0f + GpuField::ROCK_FACE + GpuField::MOUNTAIN, GpuField::LIGHTS - 1) == 16777215.0f && GpuField::Code_Cell(full, GpuField::MOTIONS - 1) == 16777215.0f,
		"both words full are the last number below 2 ^ 24");
}


void Test_Ao(int n)
{
	std::mt19937 rng(7);
	std::vector<uint16_t> heights(size_t(n) * size_t(n), 0);
	auto put = [&](int x0, int y0, int x1, int y1, uint16_t v) {
		for (int y = y0; y < y1; ++y) {
			for (int x = x0; x < x1; ++x) {
				heights[size_t(y) * size_t(n) + size_t(x)] = v;
			}
		}
	};
	int const none[4] = { 0, 0, 0, 0 };
	int box[4];
	AoField::Field level;
	Check(AoField::Update(level, heights.data(), n, none, 3, 0.8f, 1.0f / 16.0f, box) && box[2] == n - 1 && box[3] == n - 1, "the first darkening field is whole, level ground too", n);
	Check(!AoField::Update(level, heights.data(), n, none, 3, 0.8f, 1.0f / 16.0f, box), "nothing changed: nothing made again", n);

	for (int i = 0; i < 300; ++i) {
		int const x = int(rng() % unsigned(n - 12));
		int const y = int(rng() % unsigned(n - 12));
		put(x, y, x + 1 + int(rng() % 12), y + 1 + int(rng() % 12), uint16_t(rng() % 30000));
	}
	AoField::Field kept;
	AoField::Update(kept, heights.data(), n, none, 3, 0.8f, 1.0f / 16.0f, box);
	bool same = true;
	int const corners[][2] = { { 0, 0 }, { n - 4, n - 4 }, { n - 4, 0 }, { 0, n - 4 }, { n / 2, n / 3 }, { n - 20, n / 2 } };
	for (auto const & c : corners) {
		put(c[0], c[1], c[0] + 4, c[1] + 4, uint16_t(rng() % 30000));
		int const rect[4] = { std::max(c[0] - 2, 0), std::max(c[1] - 1, 0), std::min(c[0] + 6, n), std::min(c[1] + 5, n) };
		AoField::Field fresh;
		AoField::Update(kept, heights.data(), n, rect, 3, 0.8f, 1.0f / 16.0f, box);
		int unused[4];
		AoField::Update(fresh, heights.data(), n, none, 3, 0.8f, 1.0f / 16.0f, unused);
		same = same && kept.Out == fresh.Out && kept.Raw == fresh.Raw && kept.Seen == fresh.Seen && box[2] - box[0] < 20 && box[3] - box[1] < 20;
	}
	Check(same, "a changed rectangle gives the field a whole build gives", n);
}


void Test_Tib(int n)
{
	std::mt19937 rng(11);
	std::vector<uint8_t> bits(size_t(n) * size_t(n), 0);
	for (uint8_t & b : bits) {
		b = uint8_t((rng() % 200 == 0 ? 1 : 0) | ((rng() & 15) << 1));
	}
	for (float reach : { 1.0f, 2.5f, 4.0f }) {
		std::vector<uint8_t> kept(bits.size() * 4u, 7);
		TibField::Nearness(bits.data(), kept.data(), n, reach, 0, n - 1);
		bool same = true;
		bool others = true;
		for (int row : { 0, 1, n / 2, n - 2, n - 1 }) {
			for (int i = 0; i < 8; ++i) {
				bits[size_t(row) * size_t(n) + size_t(rng() % unsigned(n))] ^= 1;
			}
			bits[size_t(row) * size_t(n) + size_t(n - 1)] ^= 1;
			int y0, y1;
			TibField::Reached_Rows(n, reach, row, row, y0, y1);
			TibField::Nearness(bits.data(), kept.data(), n, reach, y0, y1);
			std::vector<uint8_t> fresh(bits.size() * 4u, 7);
			TibField::Nearness(bits.data(), fresh.data(), n, reach, 0, n - 1);
			same = same && kept == fresh;
			others = others && kept[1] == 7 && kept.back() == 7;
		}
		Check(same, "changed rows give the Tiberium field a whole build gives", n);
		Check(others, "the other channels are left alone", n);
	}
	std::vector<uint8_t> lone(size_t(n) * size_t(n), 0);
	std::vector<uint8_t> field(lone.size() * 4u, 0);
	lone[size_t(n - 1) * size_t(n) + size_t(n - 1)] = 1;
	TibField::Nearness(lone.data(), field.data(), n, 4.0f, 0, n - 1);
	size_t const last = (size_t(n) * size_t(n) - 1u) * 4u;
	Check(field[last] == 255 && field[last - 4u] == 191 && field[last - 16u] == 0, "nearness falls from 1 at the cell to 0 at the reach", n);
}

// The side changes between two matches of one process, up and down again.
void Test_Fitted(void)
{
	std::vector<uint16_t> cells;
	for (int side : { GpuField::SIDE_SMALL, GpuField::SIDE_LARGE, GpuField::SIDE_SMALL }) {
		GpuField::Side = side;
		uint16_t * const field = GpuField::Fitted(cells);
		size_t const count = size_t(side) * size_t(side);
		bool empty = cells.size() == count && field == cells.data();
		for (uint16_t cell : cells) {
			empty = empty && cell == 0;
		}
		Check(empty, "a field follows the side in use and starts empty", side);
		field[count - 1] = 7;
		Check(GpuField::Fitted(cells) == field && field[count - 1] == 7, "it stays as it is while the side does", side);
	}
	GpuField::Side = GpuField::SIDE_SMALL;
}

}	// namespace


int main(void)
{
	Test_Side();
	Test_Fitted();
	Test_Code();
	for (int side : { GpuField::SIDE_SMALL, GpuField::SIDE_LARGE }) {
		Test_Ao(side);
		Test_Tib(side);
	}
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
