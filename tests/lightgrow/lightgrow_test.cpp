/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Sizes of the GPU light pass that follow what a frame holds (lightgrow.h).

#include "lightgrow.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

constexpr int FIRST = 256;
constexpr int LIMIT = 8192;

}	// namespace


int main()
{
	using LightGrow::Data_Rows;
	using LightGrow::Wall_Rows;

	// The data texture.
	Check(Data_Rows(0, 4, FIRST, LIMIT) == 256, "the first texture has the first height");
	Check(Data_Rows(256, 78, FIRST, LIMIT) == 256, "a frame that fits leaves the texture as it is");
	Check(Data_Rows(256, 256, FIRST, LIMIT) == 256, "a frame that fills it exactly still fits");
	Check(Data_Rows(256, 257, FIRST, LIMIT) == 512, "one row more doubles it");
	Check(Data_Rows(256, 3000, FIRST, LIMIT) == 4096, "a far larger frame doubles until it fits");
	Check(Data_Rows(4096, 100, FIRST, LIMIT) == 4096, "it never shrinks");
	Check(Data_Rows(4096, 20000, FIRST, LIMIT) == 8192, "never more than the device allows");
	Check(Data_Rows(0, 20000, FIRST, 6000) == 6000, "a device limit that is no power of two is reached exactly");
	Check(Data_Rows(8192, 20000, FIRST, LIMIT) == 8192, "at the limit it stays there");
	bool monotonic = true;
	int held = 0;
	for (int staged = 1; staged <= 9000; staged += 37) {
		int const next = Data_Rows(held, staged, FIRST, LIMIT);
		if (next < held || (staged <= LIMIT && next < staged)) {
			monotonic = false;
		}
		held = next;
	}
	Check(monotonic, "growing demand is always held and the height never falls");

	// Wall sections: the stock art (48 x 48 canvas, the cell's centre at row 36, the far edge 6 rows above it).
	Check(Wall_Rows(36, 20, 6, 3, 24, 11) == 10, "sandbags (art from row 20) stand 10 rows");
	Check(Wall_Rows(36, 15, 6, 3, 24, 11) == 15, "the concrete wall (row 15) 15 rows");
	Check(Wall_Rows(36, 16, 6, 3, 24, 11) == 14, "the Nod wall (row 16) 14 rows");
	Check(Wall_Rows(36, 25, 6, 3, 24, 11) == 5, "a Firestorm plate (row 25) 5 rows");
	Check(Wall_Rows(36, 34, 6, 3, 24, 11) == 3, "flat art is still a low wall, not none");
	Check(Wall_Rows(36, 0, 6, 3, 24, 11) == 24, "tall art is capped: a wall is low");
	Check(Wall_Rows(36, -1, 6, 3, 24, 11) == 11, "art without pixels takes the fallback");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
