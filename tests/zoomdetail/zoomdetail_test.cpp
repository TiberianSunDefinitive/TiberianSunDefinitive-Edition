/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Full-detail structures in the camera zoom (zoomdetailmath.h): the detail level, the mask's numbers, the reduced art.

#include "zoomdetailmath.h"

#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	using namespace ZoomDetailMath;

	Check(Level(1.0f, 4) == 0 && Level(4.0f, 1) == 0, "no magnification, or a 1x file: the 1x look stays");
	Check(Level(1.5f, 4) == 2 && Level(2.0f, 4) == 2, "up to 2x zoom a 4x file is held at 2x");
	Check(Level(2.2f, 4) == 4 && Level(8.0f, 4) == 4 && Level(8.0f, 2) == 2, "above it the file's own scale, and never more");

	// The mask: every number, bare and under up to four layers of cover, down to the share the shader still draws at.
	float const covers[][4] = { { 0, 0, 0, 0 }, { 0.25f, 0, 0, 0 }, { 0.5f, 0, 0, 0 }, { 0.75f, 0, 0, 0 }, { 0.5f, 0.5f, 0, 0 },
		{ 0.33f, 0.2f, 0.07f, 0.6f }, { 0.84f, 0, 0, 0 } };
	bool read = true;
	bool other = false;
	bool light = true;
	bool hidden = false;
	for (int number = 1; number <= MAX_SPRITES; number++) {
		for (auto const & cover : covers) {
			MaskPixel pixel;
			MaskPixel lit;
			pixel.Draw(number, false, 1.0f);
			lit.Draw(number, false, 1.0f);
			lit.Draw(number + 3, true, 0.6f);
			for (float alpha : cover) {
				pixel.Draw(0, false, alpha);
				lit.Draw(0, false, alpha);
			}
			read = read && pixel.Is(number);
			other = other || pixel.Is(number - 1) || pixel.Is(number + 1);
			light = light && lit.Is(number + 3, true, 0.6f, number, 1.0f);
			hidden = hidden || lit.Is(number) || pixel.Is(number + 3, true, 0.6f, number, 1.0f);
		}
	}
	Check(read, "every sprite number is read right under shadows, smoke and soft edges");
	Check(!other, "and is never taken for its neighbour");
	Check(light, "a light of 60% over its structure is known as the two together");
	Check(!hidden, "such a pixel is not the structure's alone, nor the light's where it is hidden");
	MaskPixel edge;
	edge.Draw(7, false, 0.5f);
	edge.Draw(8, true, 0.4f);
	Check(edge.Is(8, true, 0.4f, 7, 0.5f) && !edge.Is(8, true, 0.4f, 7, 1.0f), "over the structure's soft edge too");

	Check(Lies_On(10, 10, 20, 20, 0, 0, 100, 80) && Lies_On(-9, 0, 20, 20, 0, 0, 100, 80), "an animation half or more within lies on the structure");
	Check(!Lies_On(-11, 0, 20, 20, 0, 0, 100, 80) && !Lies_On(0, 0, 120, 90, 0, 0, 100, 80), "less, or a larger one, does not");
	int const used[4] = { 90, 40, 99, 0 };
	Check(Oldest_Block(used, 4, 99) == 3 && Oldest_Block(used, 3, 99) == 1, "a full page gives up the block unused the longest");
	Check(Oldest_Block(used, 3, 40) == -1, "and none while all are in use");

	// A 4 x 4 file frame whose first texel lies 2 texels to the right: 2 x 1 texels at step 4, then 8 x 4 at step 1.
	std::vector<uint8_t> pixels(4 * 4 * 4, 0);
	std::vector<uint8_t> accent(4 * 4, 255);
	for (int i = 0; i < 16; i++) {
		pixels[i * 4 + 0] = 200;
		pixels[i * 4 + 3] = 255;
	}
	ArtSource source;
	source.Rgba = pixels.data();
	source.Accent = accent.data();
	source.Width = 4;
	source.Height = 4;
	source.X = 2;
	std::vector<uint8_t> rgba(4 * 3 * 4, 9);
	std::vector<uint8_t> aux(4 * 3 * 2, 9);
	Reduce(source, 4, 2, 1, rgba.data(), aux.data());
	uint8_t const * left = &rgba[(1 * 4 + 1) * 4];
	Check(left[3] == 128 && left[0] == 100 && left[7] == 128, "a half covered texel has half the alpha and premultiplied colour");
	Check(aux[(1 * 4 + 1) * 2] == 128 && aux[(1 * 4 + 1) * 2 + 1] == 0, "the accent is reduced with it; no emissive reads as none");
	bool border = true;
	for (int x = 0; x < 4; x++) {
		border = border && rgba[x * 4 + 3] == 0 && rgba[(2 * 4 + x) * 4 + 3] == 0;
	}
	Check(border && rgba[4 * 4 + 3] == 0 && rgba[(4 + 3) * 4 + 3] == 0, "the border is clear");

	pixels[3] = 51;
	std::vector<uint8_t> full(10 * 6 * 4, 9);
	std::vector<uint8_t> full_aux(10 * 6 * 2, 9);
	Reduce(source, 1, 8, 4, full.data(), full_aux.data());
	uint8_t const * first = &full[(1 * 10 + 3) * 4];
	Check(first[-1] == 0 && first[0] == 40 && first[3] == 51 && first[4] == 200 && first[7] == 255, "at step 1 the file's texels stand at their offset, premultiplied");
	Check(full[(1 * 10 + 7) * 4 + 3] == 0 && full_aux[(1 * 10 + 3) * 2] == 51, "nothing past the frame; the accent is premultiplied too");

	int width = 0;
	int height = 0;
	Page_Size(-1, 16384, width, height);
	Check(width == 8192 && height == 4096, "unknown memory: the full page");
	Page_Size(3900, 16384, width, height);
	Check(width == 8192 && height == 4096, "enough memory: the full page");
	Page_Size(20000, 16384, width, height);
	Check(width == 8192 && height == 8192, "plenty of memory: the double page");
	Page_Size(20000, 4096, width, height);
	Check(width == 4096 && height == 4096, "a card of small textures: half of it");
	Page_Size(600, 16384, width, height);
	Check(width == 4096 && height == 4096, "little memory: half of it");
	Page_Size(300, 16384, width, height);
	Check(width == 0 && height == 0, "too little: none");

	return(Failures == 0 ? 0 : 1);
}
