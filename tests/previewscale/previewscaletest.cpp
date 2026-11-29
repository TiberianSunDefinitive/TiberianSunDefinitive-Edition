/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Downscaling of the map render into a preview picture.

#include "previewscale.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Fill(PreviewScale::Accumulator & acc, int w, int h, int red, int green, int blue)
{
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			acc.Add(x, y, red, green, blue);
		}
	}
}

}


int main()
{
	// Size keeps the aspect ratio of the map.
	Check(PreviewScale::Output_Size(4800, 4) == 800, "4800 map pixels at scale 4 give 800");
	Check(PreviewScale::Output_Size(2400, 4) == 400, "2400 map pixels at scale 4 give 400");
	Check(PreviewScale::Output_Size(1, 1) == 1, "a tiny map still gets one pixel");

	// A flat colour survives the average unchanged.
	{
		PreviewScale::Accumulator acc(96, 48, 4);
		Fill(acc, 96, 48, 90, 140, 60);
		int r, g, b;
		bool const ok = acc.Resolve(3, 2, r, g, b);
		Check(ok && r == 90 && g == 140 && b == 60, "a flat area keeps its colour");
		Check(acc.Out_Width() == 16 && acc.Out_Height() == 8, "96x48 at scale 4 is 16x8");
	}

	// Black and white in equal parts average in linear light, not in the stored values.
	{
		PreviewScale::Accumulator acc(12, 6, 4);
		for (int y = 0; y < 6; y++) {
			for (int x = 0; x < 12; x++) {
				int const v = (x & 1) ? 255 : 0;
				acc.Add(x, y, v, v, v);
			}
		}
		int r, g, b;
		bool const ok = acc.Resolve(0, 0, r, g, b);
		Check(ok && r >= 186 && r <= 190 && r == g && g == b, "half black half white averages to about 188");
	}

	// Pixels that no map pixel reached stay unresolved.
	{
		PreviewScale::Accumulator acc(48, 24, 4);
		acc.Add(0, 0, 255, 255, 255);
		int r, g, b;
		Check(!acc.Resolve(5, 3, r, g, b), "an untouched preview pixel is reported empty");
		Check(acc.Resolve(0, 0, r, g, b) && r == 255, "a touched preview pixel resolves");
	}

	// A scale that does not divide 24 still covers every pixel with full weight.
	{
		PreviewScale::Accumulator acc(120, 60, 5);
		Fill(acc, 120, 60, 200, 10, 30);
		int r, g, b;
		bool all = true;
		for (int y = 0; y < acc.Out_Height(); y++) {
			for (int x = 0; x < acc.Out_Width(); x++) {
				if (!acc.Resolve(x, y, r, g, b) || r != 200 || g != 10 || b != 30) all = false;
			}
		}
		Check(all, "scale 5 covers the picture evenly");
	}

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
