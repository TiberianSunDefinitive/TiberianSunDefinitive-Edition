/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Snow water masks (watermask.h): the file colours, the layout of a tile's pieces in its mask, and the cut of one image.

#include "watermask.h"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

void Test_Colours(void)
{
	using namespace WaterMask;
	bool exact = true;
	for (Colour const & c : COLOURS) {
		exact = exact && Class_Of(c.R, c.G, c.B, 255) == c.Class;
	}
	Check(exact, "each file colour reads as its class");
	Check(Class_Of(255, 255, 255, 0) == NONE && Class_Of(0, 70, 255, 127) == NONE, "a transparent pixel is outside the art");
	Check(Class_Of(240, 245, 250, 255) == FOAM, "near white is foam");
	Check(Class_Of(10, 80, 240, 200) == WATER, "near blue is open water");
	Check(Class_Of(20, 200, 210, 255) == ICE, "near cyan is ice");
	Check(Class_Of(140, 70, 30, 255) == ROCK, "near brown is rock");
	Check(Is_Water(WATER) && Is_Water(FOAM) && !Is_Water(ICE) && !Is_Water(ROCK) && !Is_Water(NONE) && !Is_Water(NO_MASK),
		"open water and foam are water; ice, rock, outside and no mask are not");
	Check(NO_MASK > FOAM, "no mask lies above every class (the shader tests < 254.5)");
}

void Test_Diamond(void)
{
	int count = 0;
	bool centred = true;
	for (int y = 0; y < 24; ++y) {
		int row = 0;
		for (int x = 0; x < 48; ++x) {
			if (WaterMask::In_Diamond(x, y)) {
				++row;
				centred = centred && WaterMask::In_Diamond(47 - x, y);
			}
		}
		count += row;
	}
	Check(count == 576, "a diamond holds the 576 texels the tile file stores");
	Check(centred, "the diamond is symmetric about its centre column");
	Check(WaterMask::In_Diamond(22, 0) && WaterMask::In_Diamond(25, 0) && !WaterMask::In_Diamond(21, 0), "row 0 is 4 wide");
	Check(WaterMask::In_Diamond(0, 11) && WaterMask::In_Diamond(47, 11) && !WaterMask::In_Diamond(24, 23), "row 11 is full, row 23 empty");
}

void Test_Origin(void)
{
	using namespace WaterMask;
	// A fall as W-a-02 stands: two cells at height 4 above, the fall's upright image and the pool's diamond at height 0.
	Piece pieces[4] = {
		{ true, 72, 0, 4, false, 0, 0, 0, 0 },
		{ true, 48, 12, 4, false, 0, 0, 0, 0 },
		{ true, 48, 60, 0, true, 48, 24, 24, 59 },
		{ false, 0, 0, 0, false, 0, 0, 0, 0 },
	};
	int x0 = -1;
	int y0 = -1;
	Origin(pieces, 4, x0, y0);
	Check(x0 == 48 && y0 == -48, "the origin is the smallest corner, each piece lifted 12 pixels a level");
	Piece only_extra[1] = { { true, 10, 10, 0, true, 4, 2, 5, 5 } };
	Origin(only_extra, 1, x0, y0);
	Check(x0 == 4 && y0 == 2, "an upright image left of and above its diamond sets the origin");
	Piece none[1] = { { false, 5, 5, 0, false, 0, 0, 0, 0 } };
	Origin(none, 1, x0, y0);
	Check(x0 == 0 && y0 == 0, "no piece: origin 0, 0");
}

void Test_Cut(void)
{
	using namespace WaterMask;
	// A 4 x 3 mask: rows of foam, water, ice.
	int const mw = 4;
	int const mh = 3;
	uint8_t const classes[mw * mh] = { FOAM, FOAM, FOAM, FOAM, WATER, WATER, WATER, WATER, ICE, ICE, ICE, ROCK };
	// A 3 x 3 upright image at (2, 1): its texels' index and depth interleaved; one transparent texel.
	uint8_t index[3 * 3 * 2] = {};
	for (int i = 0; i < 9; ++i) {
		index[i * 2] = 7;
		index[i * 2 + 1] = 99;
	}
	index[4 * 2] = 0;
	uint8_t out[9] = {};
	Cut(classes, mw, mh, 2, 1, 3, 3, false, index, 2, out);
	Check(out[0] == WATER && out[1] == WATER && out[2] == NONE, "the image's first row reads mask row 1, past the right edge is outside");
	Check(out[3] == ICE && out[4] == NONE && out[5] == NONE, "a transparent texel of the image is outside");
	Check(out[6] == NONE && out[7] == NONE && out[8] == NONE, "below the mask is outside");
	uint8_t left_out[9] = {};
	Cut(classes, mw, mh, -1, 0, 3, 3, false, index, 2, left_out);
	Check(left_out[0] == NONE && left_out[1] == FOAM && left_out[7] == ICE, "left of the mask is outside");

	// A diamond: the corners of the 48 x 24 image lie outside it even where the mask has a class.
	std::vector<uint8_t> big(size_t(48 * 24), FOAM);
	std::vector<uint8_t> didx(size_t(48 * 24 * 2), 5);
	std::vector<uint8_t> dout(size_t(48 * 24), 0);
	Cut(big.data(), 48, 24, 0, 0, 48, 24, true, didx.data(), 2, dout.data());
	int foam = 0;
	for (uint8_t c : dout) {
		foam += (c == FOAM) ? 1 : 0;
	}
	Check(foam == 576 && dout[0] == NONE && dout[47] == NONE && dout[24] == FOAM, "a diamond takes classes inside its art only");
}

}

int main()
{
	Test_Colours();
	Test_Diamond();
	Test_Origin();
	Test_Cut();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
