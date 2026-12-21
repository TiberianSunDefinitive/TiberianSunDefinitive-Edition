/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The fine water depth field (waterdepthfield.h) and the object waterline (waterline.h).

#include "waterdepthfield.h"
#include "waterline.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

using namespace WaterDepthField;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


bool Near(float a, float b, float tolerance)
{
	return std::fabs(a - b) <= tolerance;
}


// An n by n map, all steep land; Water() makes a cell open water.
struct Map
{
	int N;
	std::vector<CellIn> Cells;
	std::vector<uint8_t> Field;

	explicit Map(int n) : N(n), Cells(size_t(n) * size_t(n)), Field(size_t(n) * size_t(n) * SUB * SUB, DEEP) {}

	CellIn & At(int x, int y) { return Cells[size_t(x) + size_t(y) * size_t(N)]; }
	void Water(int x, int y, int8_t height = 0) { At(x, y).Water = 0xFFFF; At(x, y).Height = height; At(x, y).Head = STEEP; }
	void Bank(int x, int y, float head) { At(x, y).Water = 0; At(x, y).Head = head; }
	void Build_All(void) { Build(Cells.data(), N, 0, 0, N - 1, N - 1, Field.data(), size_t(N) * SUB); }
	float Texel(int tx, int ty) const { return Cells_Of(Field[size_t(tx) + size_t(ty) * size_t(N) * SUB]); }
};


void Test_Beach(void)
{
	// Columns 0..3 beach, 4.. water: the bank is at texel column 16.
	Map m(24);
	for (int y = 0; y < 24; ++y) {
		for (int x = 0; x < 24; ++x) {
			if (x < 4) {
				m.Bank(x, y, BEACH);
			} else {
				m.Water(x, y);
			}
		}
	}
	m.Build_All();
	int const ty = 40;
	Check(Near(m.Texel(15, ty), 0.0f, 0.01f), "a beach texel holds its head start, 0");
	Check(Near(m.Texel(16, ty), 0.25f, 0.02f), "the first water texel is a quarter cell from the beach");
	Check(Near(m.Texel(19, ty), 1.0f, 0.02f), "four texels out the water is one cell deep");
	Check(Near(m.Texel(40, ty), RANGE, 0.02f), "far from the bank the field holds RANGE");
	Check(m.Texel(17, ty) < m.Texel(18, ty) && m.Texel(18, ty) < m.Texel(19, ty), "the depth grows away from the beach");
}


void Test_Cliff_And_Rock(void)
{
	Map m(24);
	for (int y = 0; y < 24; ++y) {
		for (int x = 0; x < 24; ++x) {
			m.Water(x, y);
		}
	}
	for (int y = 0; y < 24; ++y) {
		m.Bank(4, y, STEEP);		// A cliff line.
	}
	m.Bank(14, 12, ROCK);			// A rock standing in the water.
	m.Build_All();
	Check(Near(m.Texel(18, 40), STEEP, 0.02f), "a cliff texel holds STEEP");
	Check(Near(m.Texel(20, 40), STEEP + 0.25f, 0.02f), "the water beside a cliff is deep at once");
	Check(Near(m.Texel(14 * 4 + 1, 12 * 4 + 1), ROCK, 0.02f), "a rock texel holds ROCK");
	Check(Near(m.Texel(15 * 4, 12 * 4 + 1), ROCK + 0.25f, 0.02f), "the water beside a rock starts at ROCK");
}


void Test_Height_Step(void)
{
	// Two pools, height 0 left and height 2 right, side by side; a beach far to the left of the low pool.
	Map m(30);
	for (int y = 0; y < 30; ++y) {
		for (int x = 0; x < 30; ++x) {
			if (x < 2) {
				m.Bank(x, y, BEACH);
			} else if (x < 15) {
				m.Water(x, y, 0);
			} else {
				m.Water(x, y, 2);
			}
		}
	}
	m.Build_All();
	Check(Near(m.Texel(60, 50), STEEP + 0.25f, 0.02f), "water at another height is a steep bank");
	Check(Near(m.Texel(59, 50), STEEP + 0.25f, 0.02f), "on both sides of the step");
	Check(m.Texel(9, 50) < 0.6f, "the beach still governs the low pool's near water");
}


void Test_Bank_Height_Step(void)
{
	// A BEACH bank 4 levels above a pool must act as a steep cliff wall rather than leaking shallow sand.
	Map m(20);
	for (int y = 0; y < 20; ++y) {
		for (int x = 0; x < 20; ++x) {
			if (x < 8) {
				m.Bank(x, y, BEACH);
				m.At(x, y).Height = 4;
			} else {
				m.Water(x, y, 0);
			}
		}
	}
	m.Build_All();
	Check(Near(m.Texel(32, 40), STEEP + 0.25f, 0.02f), "elevated beach bank does not leak shallow depth onto lower pool");
}


void Test_Region_Rebuild(void)
{
	// A rebuild of some rows gives exactly what a full build gives there.
	Map full(40);
	for (int y = 0; y < 40; ++y) {
		for (int x = 0; x < 40; ++x) {
			bool const land = (x + y * 3) % 11 == 0 || x < 3 || (x > 20 && y > 25 && y < 28);
			if (land) {
				full.Bank(x, y, ((x * 7 + y) % 3 == 0) ? BEACH : STEEP);
			} else {
				full.Water(x, y, int8_t(y > 30 ? 1 : 0));
			}
			if (!land && (x * y) % 13 == 5) {
				full.At(x, y).Water = 0x0FF0;
				full.At(x, y).Head = ROCK;
			}
		}
	}
	full.Build_All();
	Map part = full;
	std::fill(part.Field.begin(), part.Field.end(), uint8_t(DEEP));
	Build(part.Cells.data(), part.N, 0, 12, 39, 20, part.Field.data(), size_t(part.N) * SUB);
	bool same = true;
	bool untouched = true;
	for (int ty = 0; ty < 40 * SUB; ++ty) {
		for (int tx = 0; tx < 40 * SUB; ++tx) {
			size_t const i = size_t(tx) + size_t(ty) * 40 * SUB;
			if (ty >= 12 * SUB && ty < 21 * SUB) {
				same = same && part.Field[i] == full.Field[i];
			} else {
				untouched = untouched && part.Field[i] == DEEP;
			}
		}
	}
	Check(same, "a rebuild of rows 12..20 equals the full build there");
	Check(untouched, "and leaves the other rows alone");
}


void Test_Sample(void)
{
	Map m(16);
	for (int y = 0; y < 16; ++y) {
		for (int x = 0; x < 16; ++x) {
			if (x < 4) {
				m.Bank(x, y, BEACH);
			} else {
				m.Water(x, y);
			}
		}
	}
	m.Build_All();
	float const a = Sample(m.Field.data(), m.N, 4.0f + 0.125f, 8.0f);
	float const b = Sample(m.Field.data(), m.N, 5.0f, 8.0f);
	Check(Near(a, 0.25f, 0.03f), "a sample at the first water texel's centre reads that texel");
	Check(Near(b, 1.125f, 0.05f), "a sample between texels interpolates");
}


void Test_Waterline_Gate(void)
{
	using namespace Waterline;
	Subject s;
	s.Depth = 1.0f;
	s.Swims = true;
	Check(Takes_Line(s), "a ground unit standing in water takes a waterline");
	Subject t = s;
	t.Swims = false;
	Check(!Takes_Line(t), "not a land vehicle on a beach's painted water");
	t = s;
	t.OnBridge = true;
	Check(!Takes_Line(t), "not on a bridge");
	t = s;
	t.InAir = true;
	Check(!Takes_Line(t), "not in the air");
	t = s;
	t.Hover = true;
	Check(!Takes_Line(t), "not a hover unit");
	t = s;
	t.InLimbo = true;
	Check(!Takes_Line(t), "not in limbo");
	t = s;
	t.Depth = 0.0f;
	Check(!Takes_Line(t), "not on a bank");
	t = s;
	t.Ice = true;
	Check(!Takes_Line(t), "not on ice");
}


void Test_Waterline_Maths(void)
{
	using namespace Waterline;
	Check(Near(Line_Px(0.0f, 4.0f, 1.0f), 0.0f, 0.001f), "no depth, no line");
	Check(Near(Line_Px(4.0f, 4.0f, 1.0f), 4.0f, 0.001f), "the line stops at the draft");
	Check(Line_Px(0.5f, 4.0f, 1.0f) < Line_Px(1.0f, 4.0f, 1.0f), "deeper water, higher line");
	Check(Near(Line_Px(1.0f, 4.0f, 3.0f), 3.0f * Line_Px(1.0f, 4.0f, 1.0f), 0.001f), "the line scales with the zoom");
	Check(Near(Cover(5.0f, 4.0f), 0.0f, 0.001f), "above the line nothing is covered");
	Check(Cover(1.0f, 4.0f) > Cover(3.0f, 4.0f), "lower pixels are covered more");
	Check(Cover(-5.0f, 4.0f) <= COVER_MAX + 1.0e-4f, "the cover never exceeds COVER_MAX");
}

}	// namespace

int main(void)
{
	Test_Beach();
	Test_Cliff_And_Rock();
	Test_Height_Step();
	Test_Bank_Height_Step();
	Test_Region_Rebuild();
	Test_Sample();
	Test_Waterline_Gate();
	Test_Waterline_Maths();

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return 1;
	}
	return 0;
}
