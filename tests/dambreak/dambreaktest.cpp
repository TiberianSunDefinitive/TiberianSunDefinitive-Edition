/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The dam's break into blocks (dambreakmath.h).

#include "dambreakmath.h"

#include <cmath>
#include <cstdio>

using namespace DamBreakMath;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-90s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Convex(Poly const & p)
{
	for (int i = 0; i < p.n; i++) {
		V2 const a = p.v[i], b = p.v[(i + 1) % p.n], c = p.v[(i + 2) % p.n];
		if ((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x) >= 0.0f) {
			return false;
		}
	}
	return true;
}

/// A shape file as the dam's: both pictures filled with one colour.
static std::vector<uint8_t> Make_Picture(uint8_t index)
{
	int const rect[2][4] = { { 4, 7, 164, 160 }, { 4, 11, 164, 156 } };
	std::vector<uint8_t> file(8 + 4 * 24, 0);
	auto word = [&file](size_t at, int value) { file[at] = static_cast<uint8_t>(value & 0xFF); file[at + 1] = static_cast<uint8_t>((value >> 8) & 0xFF); };
	word(2, ART_W);
	word(4, ART_H);
	word(6, 4);
	for (int frame = 0; frame < 2; frame++) {
		size_t const record = 8 + static_cast<size_t>(frame) * 24;
		for (int i = 0; i < 4; i++) {
			word(record + static_cast<size_t>(i) * 2, rect[frame][i]);
		}
		word(record + 8, 3);
		word(record + 20, static_cast<int>(file.size() & 0xFFFF));
		word(record + 22, static_cast<int>(file.size() >> 16));
		for (int row = 0; row < rect[frame][3]; row++) {
			file.push_back(166);
			file.push_back(0);
			file.insert(file.end(), 164, index);
		}
	}
	return file;
}


/// The colour of a pixel of the first picture.
static int Pixel(std::vector<uint8_t> const & file, int x, int y)
{
	size_t at = static_cast<size_t>(file[28]) | (static_cast<size_t>(file[29]) << 8);
	for (int row = 7; row < y; row++) {
		at += static_cast<size_t>(file[at]) | (static_cast<size_t>(file[at + 1]) << 8);
	}
	size_t const end = at + (static_cast<size_t>(file[at]) | (static_cast<size_t>(file[at + 1]) << 8));
	std::vector<uint8_t> line;
	for (size_t p = at + 2; p < end; p++) {
		if (file[p] != 0) {
			line.push_back(file[p]);
		} else {
			line.insert(line.end(), file[++p], 0);
		}
	}
	return (line.size() == 164) ? line[static_cast<size_t>(x - 4)] : -1;
}


int main()
{
	float const zpx = 12.0f / 104.0f;
	bool convex = true, still = true, falls = true, gone = true, outward = true;
	for (uint32_t seed = 1; seed < 200; seed += 7) {
		for (int col = 0; col < COLS; col++) {
			for (int row = 0; row < ROWS; row++) {
				Block const b = Make_Block(col, row, zpx, seed * 2654435761u);
				convex = convex && Convex(b.Cut);
				Pose const first = Block_Pose(b, 0.0f);
				still = still && !first.Moving && first.Tilt == 0.0f && first.At[0] - b.Mid[0] < 1.0f;
				float height = b.Mid[2];
				for (float t = 0.0f; t < 5.0f; t += 0.05f) {
					Pose const p = Block_Pose(b, t);
					falls = falls && p.At[2] <= height + 0.01f && std::isfinite(p.At[0]);
					height = p.At[2];
					outward = outward && p.At[0] >= b.Mid[0] - 0.01f;
				}
				gone = gone && Block_Pose(b, 5.0f).Gone;
			}
		}
	}
	Check(convex, "every block is a convex piece of the picture");
	Check(still, "the wall stands as it was when the dam dies");
	Check(falls, "no block rises");
	Check(outward, "every block goes down the river");
	Check(gone, "every block is under the river five seconds later");
	Check(Torrent_Level(0.0f) == 0.0f && Torrent_Level(1.5f) > 0.9f && Torrent_Level(TORRENT_S) == 0.0f, "the flood comes and settles");

	std::vector<uint8_t> river = Make_Picture(13);
	size_t const size = river.size();
	Check(Dry_Picture(river.data(), river.size()) && river.size() == size, "the river comes out of the dam's picture");
	Check(Pixel(river, 80, 90) == 13 && Pixel(river, 80, 140) == 0 && Pixel(river, 155, 40) == 0, "the wall stays, the river and the bank go");
	std::vector<uint8_t> other = Make_Picture(13);
	other[2] = 200;
	std::vector<uint8_t> const before = other;
	Check(!Dry_Picture(other.data(), other.size()) && other == before, "another picture is left alone");
	std::vector<uint8_t> cut = Make_Picture(5);
	cut.resize(1000);
	std::vector<uint8_t> const cut_before = cut;
	Check(!Dry_Picture(cut.data(), cut.size()) && cut == cut_before, "a picture cut short is left alone");
	return Failures == 0 ? 0 : 1;
}
