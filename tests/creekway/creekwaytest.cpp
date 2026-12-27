/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks which way the water of a creek is found to run: down to a shore, a bog or a low end, whatever way its pieces
// were drawn for.

#include "creekway.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using namespace RMGCreek;
using CreekWay::Net;
using CreekWay::Place;
using CreekWay::Stretch;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

// The pieces by their places in the set.
int const RUN_X = 0;
int const RUN_Y = 1;
int const BEND_NE = 2;
int const BEND_ES = 3;
int const BEND_SW = 4;
int const BEND_WN = 5;
int const MEET_NE_W = 6;
int const END_N = 10;
int const END_E = 11;
int const END_S = 12;
int const END_W = 13;
int const SLOPE_TO_E = 17;
int const SWING_X = 18;
int const WIDE_NE = 22;
int const SPRING_E = 27;
int const SPRING_W = 29;
int const POOL_X = 30;
int const MOUTH_S = 32;
int const MOUTH_E = 33;
int const FALL_E = 37;

// Which pieces run against their motion map, as a text of 0 and 1.
std::string Against(std::vector<Stretch> const & pieces)
{
	Net const net(pieces);
	std::string text;
	for (int n = 0; n < (int)pieces.size(); n++) text += net.Is_Against(n) ? '1' : '0';
	return text;
}

Stretch Lay(int piece, int x, int y, Place by = Place::GROUND)
{
	return Stretch{Part{piece, x, y}, by};
}

void Check_Mouths()
{
	Check(Against({Lay(SPRING_E, 0, 0), Lay(RUN_X, 2, 0), Lay(SWING_X, 3, 0), Lay(RUN_X, 6, 1), Lay(MOUTH_E, 7, 1)}) == "00000",
		"from a spring to a mouth in the east nothing is turned that is drawn that way");
	Check(Against({Lay(SPRING_E, 0, 0), Lay(RUN_X, 2, 0), Lay(SWING_X, 3, 0), Lay(BEND_SW, 6, 1), Lay(MOUTH_S, 6, 2)}) == "00010",
		"a bend is, where the water comes in by the side it is drawn to leave by");
	Check(Against({Lay(MOUTH_E, 6, 0), Lay(RUN_X, 5, 0), Lay(POOL_X, 2, -1), Lay(END_E, 1, 0)}) == "0001", "the end a creek comes out of is turned, for it is drawn swallowing the water");

	int const mouth_west = 35;
	Check(Against({Lay(mouth_west, 0, 0), Lay(RUN_X, 2, 0), Lay(SWING_X, 3, 0), Lay(BEND_WN, 6, 1), Lay(RUN_Y, 6, 0), Lay(END_S, 6, -1)}) == "011101",
		"toward a mouth in the west runs, swings and bends are turned");
	Check(Against({Lay(END_W, 9, 0), Lay(RUN_X, 8, 0), Lay(mouth_west, 6, 0), Lay(MOUTH_E, 20, 0), Lay(RUN_X, 19, 0), Lay(RUN_X, 18, 0)}) == "110000", "each creek goes by its own mouth");
	Check(Against({Lay(mouth_west, 0, 0), Lay(RUN_X, 2, 0), Lay(RUN_X, 3, 0), Lay(RUN_X, 4, 0), Lay(RUN_X, 5, 0), Lay(MOUTH_E, 6, 0)}) == "011000", "between two mouths the water parts in the middle");
}

void Check_Slopes()
{
	Check(Against({Lay(END_E, 0, 0), Lay(RUN_X, 1, 0), Lay(SLOPE_TO_E, 2, 0), Lay(RUN_X, 3, 0), Lay(END_W, 4, 0)}) == "10000", "a slope sends the water down on both its sides");
	int const slope_to_west = 15;
	Check(Against({Lay(END_E, 0, 0), Lay(RUN_X, 1, 0), Lay(slope_to_west, 2, 0), Lay(RUN_X, 3, 0), Lay(END_W, 4, 0)}) == "01011", "whichever way it falls");
	Check(Against({Lay(END_E, 0, 0), Lay(FALL_E, 1, 0), Lay(BEND_SW, 3, 0), Lay(END_N, 3, 1)}) == "1010", "a fall does the same");
	Check(Against({Lay(END_E, 0, 0, Place::BOG), Lay(RUN_X, 1, 0), Lay(SLOPE_TO_E, 2, 0), Lay(RUN_X, 3, 0), Lay(END_W, 4, 0, Place::ROCK)}) == "10000",
		"so a creek comes out of a bog that lies above one");
}

void Check_Ends()
{
	Check(Against({Lay(END_E, 0, 0, Place::BOG), Lay(RUN_X, 1, 0), Lay(RUN_X, 2, 0), Lay(END_W, 3, 0)}) == "0111", "on level ground the water runs to the bog");
	Check(Against({Lay(END_E, 0, 0), Lay(RUN_X, 1, 0), Lay(RUN_X, 2, 0), Lay(END_W, 3, 0, Place::BOG)}) == "1000", "on whichever side that lies");
	Check(Against({Lay(END_E, 0, 0), Lay(RUN_X, 1, 0), Lay(RUN_X, 2, 0), Lay(END_W, 3, 0)}) == "1000", "without one it runs toward the viewer");
	Check(Against({Lay(END_E, 0, 0), Lay(RUN_X, 1, 0), Lay(RUN_X, 2, 0), Lay(END_W, 3, 0, Place::ROCK)}) == "0111", "but away from the foot of a rock");
	Check(Against({Lay(SPRING_E, 0, 0), Lay(RUN_X, 2, 0), Lay(END_W, 3, 0)}) == "000", "a spring is never where it ends");
	Check(Against({Lay(SPRING_W, 5, 0), Lay(RUN_X, 4, 1), Lay(RUN_X, 3, 1)}) == "011", "without any end it runs out by an open side that meets nothing");
	Check(Against({Lay(END_E, 0, 0), Lay(RUN_X, 1, 0), Lay(RUN_X, 2, 0)}) == "011", "but not where it has an end");
	Check(Against({Lay(RUN_X, 0, 0), Lay(BEND_ES, 5, 5), Lay(END_N, 9, 9)}) == "000", "pieces that lie alone keep the way they are drawn");
}

void Check_Meetings()
{
	// A second creek comes from the north and the water leaves to the west.
	std::vector<Stretch> const joined = {Lay(END_E, 0, 5), Lay(RUN_X, 1, 5), Lay(MEET_NE_W, 2, 5), Lay(RUN_X, 3, 5), Lay(END_W, 4, 5), Lay(RUN_Y, 2, 4), Lay(END_S, 2, 3)};
	Check(Against(joined) == "0101101", "two creeks that meet leave by the last side, though another end is nearer to the viewer");
	std::vector<Stretch> turned = joined;
	turned[4] = Lay(MOUTH_E, 4, 5);
	Check(Net(turned).Way_Out(2) == 1 && Against(turned).substr(0, 2) == "10", "but a mouth on another side draws it there");
	turned = joined;
	turned[6] = Lay(MOUTH_S, 9, 9);
	turned.push_back(Lay(BEND_NE, 2, 3));
	Check(Against(turned)[2] == '0', "a creek with a loose arm is found out as well");
}

void Check_Rings()
{
	// A ring with nothing that gives a way.
	std::vector<Stretch> const ring = {Lay(BEND_ES, 0, 0), Lay(RUN_X, 1, 0), Lay(BEND_SW, 2, 0), Lay(BEND_WN, 2, 1), Lay(RUN_X, 1, 1), Lay(BEND_NE, 0, 1)};
	Check(Against(ring) == "000000", "a ring stays as it is drawn");
	Check(Against({}).empty(), "a map without creeks has none to turn");
	Check(Against({Lay(WIDE_NE, 0, 0), Lay(WIDE_NE, 0, 0)}).size() == 2, "nor does a map with a piece laid twice do harm");
}

struct Source
{
	std::uint32_t State;
	int operator()(int lo, int hi)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return lo + (int)(State % (std::uint32_t)(hi - lo + 1));
	}
};

// The creeks the generator finds run from their springs to where it wanted them to go.
void Check_Generated()
{
	Source roll{2026};
	bool is_right = true;
	int creeks = 0;
	for (int n = 0; n < 40; n++) {
		Field field;
		field.Width = 100;
		field.Height = 100;
		Ground ground;
		ground.IsFree = true;
		field.Cells.assign(100 * 100, ground);
		for (Ground & cell : field.Cells) cell.Toll = (unsigned char)roll(0, 60);
		for (int i = 0; i < 30; i++) field.Cells[(std::size_t)roll(5, 94) * 100 + roll(5, 94)].Ends = Goal::THICKET;
		Search const search(field, Part{26 + n % 4, 50, 50}, 60, (std::uint32_t)n);
		int const pick = Choose_Arrival(search.Arrivals, 40, roll);
		if (pick < 0) continue;
		creeks++;
		Course const course = search.Way_To(search.Arrivals[pick]);
		std::vector<Stretch> pieces;
		for (Part const & part : course) pieces.push_back(Stretch{part});
		Net const net(pieces);
		for (int k = 1; k + 1 < (int)course.size(); k++) is_right = is_right && net.Way_Out(k) == 1 - Way_In(course, k);
		is_right = is_right && !net.Is_Against(0) && !net.Is_Against((int)course.size() - 1);
	}
	Check(creeks > 20 && is_right, "the generator's creeks run from their springs down");
}

}


int main()
{
	Check_Mouths();
	Check_Slopes();
	Check_Ends();
	Check_Meetings();
	Check_Rings();
	Check_Generated();
	std::printf("%d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
