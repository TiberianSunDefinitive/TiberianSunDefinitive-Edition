/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The house-colour mapping of the faction logos: luminance kept, grey kept, contrast floor.

#include "logocolor.h"

#include <cstdio>
#include <cstdlib>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

uint32_t Rgb(int red, int green, int blue)
{
	return(((uint32_t)red << 16) | ((uint32_t)green << 8) | (uint32_t)blue);
}

}


int main()
{
	using namespace LogoColor;

	uint32_t const gold = Rgb(209, 153, 3);
	uint32_t const red = Rgb(156, 26, 26);
	uint32_t const tints[] = {
		Tint_Of(255, 255, 0), Tint_Of(0, 0, 120), Tint_Of(140, 0, 0), Tint_Of(0, 200, 0),
		Tint_Of(200, 0, 200), Tint_Of(0, 200, 200), Tint_Of(255, 120, 0), Tint_Of(255, 255, 255), Tint_Of(0, 0, 0)
	};

	{
		bool kept = true;
		bool above = true;
		for (uint32_t tint : tints) {
			int const before = Luma(gold);
			int const after = Luma(Map_Pixel(gold, tint));
			if (std::abs(after - before) > 2) kept = false;
			if (Luma(Map_Pixel(red, tint)) < MIN_LUMA - 2) above = false;
		}
		Check(kept, "a coloured pixel keeps its luminance for every house colour");
		Check(above, "the dark Nod red is never drawn below the contrast floor");
	}

	{
		uint32_t const mapped = Map_Pixel(gold, Tint_Of(0, 0, 255));
		int const r = (int)((mapped >> 16) & 255);
		int const b = (int)(mapped & 255);
		Check(b > r + 100, "a blue house turns the gold emblem blue");
	}

	{
		Check(Map_Pixel(Rgb(255, 255, 255), tints[1]) == Rgb(255, 255, 255), "white stays white");
		Check(Map_Pixel(Rgb(0, 0, 0), tints[1]) == 0, "black stays black");
		Check(Map_Pixel(Rgb(90, 92, 91), tints[2]) == Rgb(90, 92, 91), "grey stays grey");
		Check(Map_Pixel(gold, NO_TINT) == gold, "no tint draws the picture unchanged");
	}

	{
		// Dark outline detail with a little colour is not lifted; a dark body colour is.
		uint32_t const outline = Rgb(14, 6, 2);
		uint32_t const out = Map_Pixel(outline, Tint_Of(0, 0, 255));
		Check(Luma(out) <= Luma(outline) + 2, "a near-black detail is not lifted");
		uint32_t const body = Rgb(120, 20, 20);
		Check(Luma(Map_Pixel(body, Tint_Of(0, 0, 255))) >= MIN_LUMA - 3, "a dark body colour is lifted to the floor");
		Check(Luma(Map_Pixel(body, Tint_Of(0, 0, 255), 0)) <= Luma(body) + 2, "a floor of zero lifts nothing");
	}

	{
		// Anti-aliased edge: half-coloured pixels stay between grey and the colour, in luminance too.
		uint32_t const edge = Rgb(232, 204, 129);
		uint32_t const out = Map_Pixel(edge, Tint_Of(0, 0, 255));
		Check(std::abs(Luma(out) - Luma(edge)) <= 2, "an edge pixel keeps its luminance");
	}

	{
		uint32_t const grey = Map_Pixel(gold, Tint_Of(128, 128, 128));
		int const r = (int)((grey >> 16) & 255);
		int const g = (int)((grey >> 8) & 255);
		int const b = (int)(grey & 255);
		Check(std::abs(r - g) <= 2 && std::abs(g - b) <= 2, "a grey tint gives a grey emblem");
		Check(Tint_Of(0, 0, 0) == 0x808080u, "a colour with no brightness gives a neutral tint");
		Check(Tint_Of(0, 0, 100) == Rgb(0, 0, 255), "a tint is raised to full strength");
	}

	{
		bool gamut = true;
		for (uint32_t tint : tints) {
			for (int level = 0; level < 256; level += 5) {
				uint32_t const out = Set_Luma(tint, level);
				if (std::abs(Luma(out) - level) > 3 && level > 4 && level < 252) gamut = false;
			}
		}
		Check(gamut, "Set_Luma hits the requested luminance inside the gamut");
	}

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
