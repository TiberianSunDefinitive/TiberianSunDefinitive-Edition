/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies that a dirt road piece finds the piece that carries its image on a mirrored random map, and that the only
// pieces without one are the curves and the junction the piece table has no turned counterpart for.

#include "rmgroad.h"

#include <cstdio>
#include <set>


namespace {

using RMGSymmetry::Mode;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


struct Piece
{
	int Count;
	RMGRoad::Link Links[RMGRoad::MAX_LINKS];
};

// The connections of DirtRoadTiles (mapgen.cpp), in its order.
Piece const Pieces[] = {
	{2, {{0, 0, 0}, {2, 0, 1}}},
	{2, {{0, 0, 0}, {1, 0, 2}}},
	{2, {{0, 0, 0}, {1, 1, 3}}},
	{2, {{0, 0, 0}, {1, 0, 5}}},
	{2, {{0, 0, 0}, {0, 0, 6}}},
	{2, {{1, 0, 0}, {1, 1, 7}}},
	{2, {{1, 0, 1}, {1, 1, 2}}},
	{2, {{1, 0, 1}, {1, 1, 3}}},
	{2, {{1, 0, 1}, {0, 1, 4}}},
	{2, {{1, 0, 1}, {0, 0, 6}}},
	{2, {{2, 0, 1}, {1, 1, 7}}},
	{2, {{2, 0, 1}, {0, 0, 0}}},
	{2, {{1, 0, 2}, {1, 2, 3}}},
	{2, {{1, 0, 2}, {0, 1, 4}}},
	{2, {{1, 0, 2}, {1, 0, 5}}},
	{2, {{1, 0, 2}, {1, 1, 7}}},
	{2, {{2, 1, 3}, {0, 1, 4}}},
	{2, {{1, 1, 3}, {1, 0, 5}}},
	{2, {{1, 1, 3}, {0, 0, 6}}},
	{2, {{1, 1, 4}, {1, 0, 5}}},
	{2, {{0, 1, 4}, {0, 0, 6}}},
	{2, {{0, 1, 4}, {1, 1, 7}}},
	{2, {{1, 1, 5}, {1, 1, 7}}},
	{2, {{0, 1, 6}, {1, 1, 7}}},
	{3, {{0, 0, 0}, {1, 0, 2}, {0, 1, 4}}},
	{3, {{1, 0, 2}, {0, 1, 4}, {0, 0, 6}}},
	{3, {{0, 0, 0}, {0, 1, 4}, {0, 0, 6}}},
	{3, {{0, 0, 0}, {1, 0, 2}, {0, 0, 6}}},
	{4, {{0, 0, 0}, {1, 0, 2}, {0, 1, 4}, {0, 0, 6}}},
	{3, {{2, 0, 1}, {2, 2, 3}, {1, 1, 5}}},
	{3, {{1, 1, 7}, {1, 1, 5}, {2, 2, 3}}},
	{3, {{2, 0, 1}, {1, 1, 7}, {1, 1, 5}}},
	{3, {{1, 1, 7}, {2, 0, 1}, {2, 2, 3}}},
	{4, {{1, 1, 7}, {1, 1, 5}, {2, 0, 1}, {2, 2, 3}}},
	{3, {{3, 0, 1}, {3, 2, 2}, {0, 2, 6}}},
	{2, {{3, 0, 1}, {1, 2, 5}}},
	{2, {{3, 0, 1}, {1, 2, 5}}},
	{2, {{3, 0, 1}, {1, 2, 5}}},
	{2, {{3, 0, 1}, {1, 2, 5}}},
	{2, {{2, 0, 1}, {1, 1, 5}}},
	{2, {{1, 0, 1}, {1, 0, 5}}},
	{2, {{1, 0, 1}, {1, 0, 5}}},
	{1, {{1, 2, 5}}},
	{1, {{1, 1, 5}}},
	{1, {{1, 1, 5}}},
	{1, {{3, 0, 1}}},
	{1, {{2, 0, 1}}},
	{1, {{2, 0, 1}}},
	{2, {{4, 0, 1}, {1, 1, 5}}},
	{2, {{2, 0, 1}, {1, 3, 5}}},
	{0, {}},
	{2, {{0, 0, 6}, {3, 0, 2}}},
	{2, {{0, 0, 6}, {3, 0, 2}}},
	{2, {{0, 0, 6}, {3, 0, 2}}},
	{2, {{0, 0, 6}, {3, 0, 2}}},
	{2, {{0, 0, 6}, {2, 0, 2}}},
	{2, {{0, 0, 6}, {1, 0, 2}}},
	{2, {{0, 0, 6}, {0, 0, 2}}},
	{2, {{0, 0, 6}, {0, 0, 2}}},
	{1, {{0, 0, 6}}},
	{1, {{0, 0, 6}}},
	{1, {{0, 1, 6}}},
	{1, {{2, 0, 2}}},
	{1, {{1, 0, 2}}},
	{1, {{1, 0, 2}}},
	{2, {{0, 0, 6}, {3, 1, 2}}},
	{2, {{0, 1, 6}, {3, 0, 2}}},
	{0, {}},
	{2, {{1, 1, 7}, {3, 3, 3}}},
	{2, {{1, 1, 7}, {3, 3, 3}}},
	{2, {{1, 1, 7}, {3, 3, 3}}},
	{2, {{1, 1, 7}, {3, 3, 3}}},
	{2, {{1, 1, 7}, {2, 2, 3}}},
	{2, {{1, 1, 7}, {1, 1, 3}}},
	{2, {{1, 1, 7}, {1, 1, 3}}},
	{1, {{1, 1, 7}}},
	{1, {{1, 1, 7}}},
	{1, {{1, 1, 7}}},
	{1, {{3, 3, 3}}},
	{1, {{1, 2, 3}}},
	{1, {{2, 2, 3}}},
	{2, {{1, 1, 7}, {4, 2, 3}}},
	{2, {{1, 1, 7}, {2, 4, 3}}},
	{0, {}},
	{2, {{0, 0, 0}, {0, 3, 4}}},
	{2, {{0, 0, 0}, {0, 3, 4}}},
	{2, {{0, 0, 0}, {0, 3, 4}}},
	{2, {{0, 0, 0}, {0, 3, 4}}},
	{2, {{0, 0, 0}, {0, 2, 4}}},
	{2, {{0, 0, 0}, {0, 1, 4}}},
	{2, {{0, 0, 0}, {0, 0, 4}}},
	{2, {{0, 0, 0}, {0, 0, 4}}},
	{1, {{0, 3, 4}}},
	{1, {{0, 2, 4}}},
	{1, {{0, 2, 4}}},
	{1, {{0, 0, 0}}},
	{1, {{0, 0, 0}}},
	{1, {{0, 0, 0}}},
	{2, {{1, 0, 0}, {0, 3, 4}}},
	{2, {{0, 0, 0}, {1, 3, 4}}},
};

int const PIECES = sizeof(Pieces) / sizeof(Pieces[0]);
int const CENTER_SUM = 215;


// The first piece that carries the image, or -1.
int Image_Of(int index, RMGSymmetry::Point at, Mode mode, int copy, RMGSymmetry::Point & origin)
{
	Piece const & piece = Pieces[index];
	RMGRoad::Link wanted[RMGRoad::MAX_LINKS];
	for (int k = 0; k < piece.Count; k++) {
		wanted[k] = RMGRoad::Image_Link({at.X + piece.Links[k].X, at.Y + piece.Links[k].Y, piece.Links[k].Facing}, CENTER_SUM, mode, copy);
	}
	for (int i = 0; i < PIECES; i++) {
		int const candidate = (index + i) % PIECES;
		if (RMGRoad::Fits(wanted, piece.Count, Pieces[candidate].Links, Pieces[candidate].Count, origin)) {
			return(candidate);
		}
	}
	return(-1);
}


std::set<int> Without_Image(Mode mode)
{
	std::set<int> missing;
	for (int index = 0; index < PIECES; index++) {
		for (int copy = 1; copy < RMGSymmetry::Copy_Count(mode) && Pieces[index].Count > 0; copy++) {
			RMGSymmetry::Point origin;
			if (Image_Of(index, {40, 60}, mode, copy, origin) < 0) {
				missing.insert(index);
			}
		}
	}
	return(missing);
}

}


int main()
{
	RMGSymmetry::Point origin;
	Check(Image_Of(51, {40, 60}, Mode::Rot180, 1, origin) == 51 && origin == RMGSymmetry::Point{215 - 43, 215 - 61}, "a straight of four cells turns onto itself");
	Check(Image_Of(1, {40, 60}, Mode::Rot180, 1, origin) == 20, "a curve from north to east becomes one from south to west");
	Check(Image_Of(24, {40, 60}, Mode::Rot180, 1, origin) == 26, "a junction open to the east becomes one open to the west");
	Check(Image_Of(51, {40, 60}, Mode::FourWay, 2, origin) == 84 && origin == RMGSymmetry::Point{60, 40}, "the diagonal axis turns a road east into one south");

	Check(Without_Image(Mode::Rot180) == std::set<int>({6, 7, 10, 17, 22, 34}), "turned maps go without five curves and one junction");
	Check(Without_Image(Mode::FourWay) == std::set<int>({0, 6, 7, 10, 11, 17, 19, 22, 34}), "four-way maps go without three curves more");

	bool back = true;
	for (int index = 0; index < PIECES; index++) {
		for (int copy = 1; copy < 4; copy++) {
			RMGSymmetry::Point first;
			int const image = Pieces[index].Count > 1 ? Image_Of(index, {40, 60}, Mode::FourWay, copy, first) : -1;
			if (image < 0) continue;
			RMGSymmetry::Point second;
			int const again = Image_Of(image, first, Mode::FourWay, copy, second);
			for (int k = 0; again >= 0 && k < Pieces[index].Count; k++) {
				bool met = false;
				for (int j = 0; j < Pieces[again].Count; j++) {
					met = met || (Pieces[again].Links[j].Facing == Pieces[index].Links[k].Facing
						&& second.X + Pieces[again].Links[j].X == 40 + Pieces[index].Links[k].X
						&& second.Y + Pieces[again].Links[j].Y == 60 + Pieces[index].Links[k].Y);
				}
				back = back && met;
			}
			back = back && again >= 0;
		}
	}
	Check(back, "the image of an image connects where the road began");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
