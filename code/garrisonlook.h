/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Where the flag pole and the sandbags of a held civilian structure may stand, read from the pixels
// of the art frame the structure is drawn with. Presentation only. The twins are flag_auto() and
// frame_segments() in modernization/tools/garrison_accent/accent.py.
//
// A frame is the data rectangle of one shape frame: w * h palette indices, 0 transparent.

#pragma once

#include <algorithm>
#include <vector>

namespace GarrisonLook {

enum {
	FLAG_BAND = 3,			// The pole looks for a footing this many columns either side of the wanted column.
	FLAG_INSET = 2,			// The foot stands this far below the top of its footing.
	FLAG_BLOCK_W = 2,		// A footing is solid art this many columns either side of the foot ...
	FLAG_BLOCK_H = 6,		// ... and this many rows down from it,
	FLAG_BLOCK_HOLES = 2,	// with at most this many transparent pixels.
	BAG_FOOT_W = 8,			// A sandbag segment's foot: this many columns either side of its ground point ...
	BAG_FOOT_H = 8,			// ... and this many rows down from it.
	BAG_FRONT_REACH = 2,	// A segment along the walls is left out where art in this many columns either side ...
	BAG_FRONT_CLEAR = 3		// ... reaches more than this many rows below its ground point.
};


inline bool Opaque(unsigned char const * pixels, int w, int h, int x, int y)
{
	return(x >= 0 && x < w && y >= 0 && y < h && pixels[y * w + x] != 0);
}


// Is the art solid under a pole foot at this column and row? A spar, an antenna or the edge of a
// broken wall is not.
inline bool Flag_Solid(unsigned char const * pixels, int w, int h, int column, int row)
{
	int holes = 0;
	for (int y = row; y < row + FLAG_BLOCK_H; y++) {
		for (int x = column - FLAG_BLOCK_W; x <= column + FLAG_BLOCK_W; x++) {
			if (!Opaque(pixels, w, h, x, y)) holes++;
		}
	}
	return(holes <= FLAG_BLOCK_HOLES);
}


// The highest row of a column where a pole foot has solid art under it, or -1.
inline int Flag_Column_Foot(unsigned char const * pixels, int w, int h, int column)
{
	if (column < 0 || column >= w) return(-1);
	for (int row = 0; row < h; row++) {
		if (pixels[row * w + column] != 0 && Flag_Solid(pixels, w, h, column, row + FLAG_INSET)) {
			return(row + FLAG_INSET);
		}
	}
	return(-1);
}


// Finds where the pole foot stands: the highest solid footing within FLAG_BAND columns of the
// wanted column, else the nearest column that has one. offset is the foot's column less the wanted
// one. Returns false when the frame has no footing at all.
inline bool Flag_Foot(unsigned char const * pixels, int w, int h, int column, int & offset, int & row)
{
	bool found = false;
	for (int dx = -FLAG_BAND; dx <= FLAG_BAND; dx++) {
		int const r = Flag_Column_Foot(pixels, w, h, column + dx);
		if (r < 0) continue;
		if (!found || r < row || (r == row && (dx < 0 ? -dx : dx) < (offset < 0 ? -offset : offset))) {
			found = true;
			offset = dx;
			row = r;
		}
	}
	for (int reach = FLAG_BAND + 1; !found && reach < w; reach++) {
		for (int dx : { -reach, reach }) {
			int const r = Flag_Column_Foot(pixels, w, h, column + dx);
			if (r >= 0 && (!found || r < row)) {
				found = true;
				offset = dx;
				row = r;
			}
		}
	}
	return(found);
}


// The two front edges of a foundation, for a structure whose walls nobody has measured, in pixels from the draw point and a
// little inside the outline: the corner where they meet, and the horizontal extent of each. The left one runs along the
// foundation's width, the right one along its height.
struct FrontEdgesStruct
{
	int X, Y;
	int Left, Right;
};

constexpr FrontEdgesStruct Front_Edges(int width, int height)
{
	return(FrontEdgesStruct{ (width - height) * 24, (width + height) * 12 - 6, width * 24 - 12, height * 24 - 12 });
}


// How many pixels of the foot of a sandbag segment whose ground point is (x, y) the art covers.
inline int Bag_Foot_Cover(unsigned char const * pixels, int w, int h, int x, int y)
{
	int covered = 0;
	for (int yy = y; yy < y + BAG_FOOT_H; yy++) {
		for (int xx = x - BAG_FOOT_W; xx < x + BAG_FOOT_W; xx++) {
			if (Opaque(pixels, w, h, xx, yy)) covered++;
		}
	}
	return(covered);
}


// Does the art cover more than half of the foot of a sandbag segment whose ground point is (x, y)?
inline bool Bag_Foot_Hidden(unsigned char const * pixels, int w, int h, int x, int y)
{
	return(Bag_Foot_Cover(pixels, w, h, x, y) * 2 > BAG_FOOT_W * 2 * BAG_FOOT_H);
}


// Does art stand where a segment along the walls would go: below its ground point in its own
// columns, or under more than a quarter of its foot? That is a yard, forecourt, porch, fence or
// debris field in front of the wall; the segment is left out there.
inline bool Bag_Front_Blocked(unsigned char const * pixels, int w, int h, int x, int y)
{
	for (int xx = x - BAG_FRONT_REACH; xx <= x + BAG_FRONT_REACH; xx++) {
		for (int yy = y + BAG_FRONT_CLEAR + 1; yy < h; yy++) {
			if (Opaque(pixels, w, h, xx, yy)) return(true);
		}
	}
	return(Bag_Foot_Cover(pixels, w, h, x, y) * 4 > BAG_FOOT_W * 2 * BAG_FOOT_H);
}


// Which segments behind the body are drawn. hidden lists them in the order of the ring, from the
// right corner round to the left one. The ring is followed from each corner only as far as the
// feet are free, so no segment shows alone over a roof.
inline std::vector<bool> Back_Run_Shown(std::vector<bool> const & hidden)
{
	int const count = int(hidden.size());
	int first = count;
	int last = -1;
	for (int i = 0; i < count; i++) {
		if (!hidden[i]) continue;
		if (first == count) first = i;
		last = i;
	}
	std::vector<bool> shown(hidden.size());
	for (int i = 0; i < count; i++) {
		shown[i] = (i < first || i > last);
	}
	return(shown);
}


// One segment of a sandbag ring, in the order of the ring: is it behind the body, and its wall
// connection bits (N=1, E=2, S=4, W=8) toward the next and the previous segment.
struct RingBagStruct
{
	bool Back;
	int Next;
	int Prev;
};


// Which segments of a ring are drawn on one art frame, and with which shape frame. blocked and
// hidden run parallel to ring: blocked counts for the segments along the walls (Bag_Front_Blocked),
// hidden for those behind the body (Bag_Foot_Hidden). A blocked segment is a gap; a segment beside
// a gap loses its joint toward it, so the run ends there.
inline void Ring_Look(std::vector<RingBagStruct> const & ring, std::vector<bool> const & blocked, std::vector<bool> const & hidden,
	std::vector<bool> & shown, std::vector<int> & frame)
{
	int const count = int(ring.size());
	std::vector<bool> gap(ring.size());
	std::vector<bool> back_hidden;
	for (int i = 0; i < count; i++) {
		gap[i] = !ring[i].Back && blocked[i];
		if (ring[i].Back) back_hidden.push_back(hidden[i]);
	}
	std::vector<bool> const back_shown = Back_Run_Shown(back_hidden);
	shown.assign(ring.size(), true);
	frame.assign(ring.size(), 0);
	int k = 0;
	for (int i = 0; i < count; i++) {
		shown[i] = ring[i].Back ? bool(back_shown[k++]) : !gap[i];
		frame[i] = (gap[(i + 1) % count] ? 0 : ring[i].Next) | (gap[(i + count - 1) % count] ? 0 : ring[i].Prev);
	}
}


// The garrison drawing of a structure type (<art>_GT.SHP temperate, <art>_GA.SHP snow, with true-colour .TC32 twins): the
// frames of the file. Written by modernization/tools/garrison_art/pack_garrison.py. A frame not delivered is empty.
enum ArtFrameType : int
{
	ART_BODY = 0,
	ART_BODY_DAMAGED = 1,
	ART_MARK = 2,			// Banner marks: per state (intact, damaged), side (GDI, Nod) and ink (black, white).
	ART_FRAMES = 10,
	ART_CLEAN = 10,			// Unfortified clean body: intact and damaged, shown when unoccupied.
	ART_CLEAN_DAMAGED = 11,
	ART_CLEAN_FRAMES = 12
};

// The body frame drawn for this state (fortified or unoccupied clean, intact or damaged).
inline int Art_Body_Frame(bool fortified, bool damaged)
{
	if (fortified) return(damaged ? ART_BODY_DAMAGED : ART_BODY);
	return(damaged ? ART_CLEAN_DAMAGED : ART_CLEAN);
}

// Whose mark the banner carries.
enum BannerSideType : int
{
	BANNER_PLAIN = -1,
	BANNER_GDI = 0,
	BANNER_NOD = 1
};


// The mark frame drawn over the body, or -1 for plain cloth.
inline int Art_Mark_Frame(BannerSideType side, bool white, bool damaged)
{
	if (side == BANNER_PLAIN) return(-1);
	return(ART_MARK + (damaged ? 4 : 0) + int(side) * 2 + (white ? 1 : 0));
}


// Is the mark white on cloth of this house colour? Black on gold, red, green and grey; white on blue and dark colours.
inline bool Art_White_Ink(int red, int green, int blue)
{
	(void)blue;
	return(red * 60 + green * 55 < 13000);
}


// One image of palette indices (0 clear); X and Y place its top left pixel from the structure's draw point.
struct ArtImageStruct
{
	unsigned char const * Pix;
	int X, Y, W, H;

	bool Solid(int x, int y) const
	{
		x -= X;
		y -= Y;
		return(x >= 0 && y >= 0 && x < W && y < H && Pix[size_t(y) * W + x] != 0);
	}
};


/// <summary>
/// Works out the z-shape of a garrison drawing, so that every pixel of the original body keeps the depth it has
/// without the garrison and what the drawing adds outside it (sandbags, crates) stands on the ground at the foot of its
/// own column. The depth of a z-shaped image is the key of its bottom row less the z-shape's byte.
/// </summary>
/// <param name="body">the original body frame.</param>
/// <param name="art">the garrison body frame.</param>
/// <param name="stock">the z-shape the original body is drawn with, or NULL; stock_w x stock_h bytes.</param>
/// <param name="stock_x">the pixel of it that lies at the draw point.</param>
/// <param name="left">the top left of the result from the draw point, then its size.</param>
inline std::vector<unsigned char> Art_Depth(ArtImageStruct const & body, ArtImageStruct const & art,
	signed char const * stock, int stock_w, int stock_h, int stock_x, int stock_y, int left, int top, int width, int height)
{
	std::vector<unsigned char> out(size_t(width) * height, 0);
	std::vector<bool> known(out.size(), false);
	int const body_bottom = body.Y + body.H - 1;
	int const art_bottom = art.Y + art.H - 1;

	for (int x = 0; x < width; x++) {
		bool run = false;
		int value = 0;
		for (int y = height - 1; y >= 0; y--) {
			int const px = left + x;
			int const py = top + y;
			bool const old = body.Solid(px, py);
			if (old) {
				// The z-shape is read by linear index, as the blitters do.
				int const at = (stock_y + py) * stock_w + stock_x + px;
				value = (stock != nullptr && at >= 0 && at < stock_w * stock_h) ? stock[at] : 0;
				value += body_bottom - art_bottom;
			} else if (!art.Solid(px, py)) {
				run = false;
				continue;
			} else if (!run) {
				value = py - art_bottom;
			}
			run = true;
			out[size_t(y) * width + x] = (unsigned char)(signed char)std::clamp(value, -128, 127);
			known[size_t(y) * width + x] = true;
		}
	}

	// The soft edge of the true-colour drawing reaches one pixel past the cover: it takes its neighbour's depth.
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			size_t const at = size_t(y) * width + x;
			if (known[at]) continue;
			if (y + 1 < height && known[at + width]) out[at] = out[at + width];
			else if (y > 0 && known[at - width]) out[at] = out[at - width];
			else if (x > 0 && known[at - 1]) out[at] = out[at - 1];
			else if (x + 1 < width && known[at + 1]) out[at] = out[at + 1];
			else out[at] = (unsigned char)(signed char)std::clamp(top + y - art_bottom, -128, 127);
		}
	}
	return(out);
}

}
