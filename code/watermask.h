/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/
#pragma once

#include <algorithm>
#include <cstdint>

/*
 * Hand-made water masks of the snow theatre's pieces with water painted on a cliff or ramp (docs/gpu_lighting.md 27.3, "Snow water masks").
 * One PNG per tile file, `snowwater_<file>.png` in EXPAND99.MIX, laid out as the tile's pieces stand together: each
 * subtile's diamond at (X, Y - 12 Height) and its upright image at (ExtraX, ExtraY - 12 Height), less the smallest of those
 * corners. Each pixel is one of four colours (or transparent): foam and falling water, open water, ice and snow, rock.
 * The terrain shader reads a water piece's mask in place of guessing water from the art's colour (sunshadow.h FALL_*).
 */
namespace WaterMask
{
	// The class of a mask pixel as the tile atlas holds it, below a water piece's image (gputerrain.cpp Ensure_Tile_In_Atlas).
	enum : uint8_t
	{
		NONE = 0,			// Outside the art.
		ROCK = 1,
		ICE = 2,			// Ice, frozen falls and snow.
		WATER = 3,			// Open water.
		FOAM = 4,			// Foam, white water and falling water.
		NO_MASK = 255,		// A water piece with no mask file: the shader judges the art by its colour, as before.
	};

	struct Colour
	{
		uint8_t Class;
		uint8_t R, G, B;
	};

	// The mask files' colours.
	inline constexpr Colour COLOURS[4] = {
		{ ROCK, 150, 80, 20 },
		{ ICE, 0, 220, 220 },
		{ WATER, 0, 70, 255 },
		{ FOAM, 255, 255, 255 },
	};

	inline constexpr char const * FILE_PREFIX = "snowwater_";

	// The class of a mask file pixel: the nearest of COLOURS, or NONE where it is transparent.
	inline uint8_t Class_Of(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
	{
		if (a < 128) {
			return NONE;
		}
		uint8_t best = NONE;
		int best_d = 0x7fffffff;
		for (Colour const & c : COLOURS) {
			int const dr = int(r) - c.R;
			int const dg = int(g) - c.G;
			int const db = int(b) - c.B;
			int const d = dr * dr + dg * dg + db * db;
			if (d < best_d) {
				best_d = d;
				best = c.Class;
			}
		}
		return best;
	}

	inline bool Is_Water(uint8_t cls)
	{
		return cls == WATER || cls == FOAM;
	}

	// A subtile's place in the tile file, in the tile set's pixels (IsoTileRecord).
	struct Piece
	{
		bool Present;
		int X, Y, Height;
		bool HasExtra;
		int ExtraX, ExtraY, ExtraW, ExtraH;
	};

	// The mask's top left corner in the tile set's pixels: the smallest corner of any diamond or upright image, lifted by height.
	inline void Origin(Piece const * pieces, int count, int & x0, int & y0)
	{
		bool any = false;
		x0 = 0;
		y0 = 0;
		for (int i = 0; i < count; ++i) {
			Piece const & p = pieces[i];
			if (!p.Present) {
				continue;
			}
			int const lift = 12 * p.Height;
			int px = p.X;
			int py = p.Y - lift;
			if (p.HasExtra) {
				px = std::min(px, p.ExtraX);
				py = std::min(py, p.ExtraY - lift);
			}
			x0 = any ? std::min(x0, px) : px;
			y0 = any ? std::min(y0, py) : py;
			any = true;
		}
	}

	// Is texel (x, y) of a 48 x 24 diamond inside its art (the rows the tile file stores)?
	inline bool In_Diamond(int x, int y)
	{
		if (y < 0 || y >= 23 || x < 0 || x >= 48) {
			return false;
		}
		int const half = (y < 12) ? 2 * (y + 1) : 2 * (23 - y);
		return x >= 24 - half && x < 24 + half;
	}

	/*
	 * Writes the classes of one image (w x h, its top left at (left, top) in the mask) into out (w x h): the mask's class where
	 * the image has art (index[i] != 0, and inside the diamond for a diamond), NONE elsewhere and outside the mask.
	 */
	inline void Cut(uint8_t const * classes, int mask_w, int mask_h, int left, int top, int w, int h, bool diamond, uint8_t const * index,
		int index_stride, uint8_t * out)
	{
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				uint8_t cls = NONE;
				int const mx = left + x;
				int const my = top + y;
				bool const art = index[size_t(y) * size_t(w) * size_t(index_stride) + size_t(x) * size_t(index_stride)] != 0;
				if (art && (!diamond || In_Diamond(x, y)) && mx >= 0 && my >= 0 && mx < mask_w && my < mask_h) {
					cls = classes[size_t(my) * size_t(mask_w) + size_t(mx)];
				}
				out[size_t(y) * size_t(w) + size_t(x)] = cls;
			}
		}
	}
}
