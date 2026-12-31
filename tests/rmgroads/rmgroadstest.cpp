/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the roads the generator lays piece by piece: which piece is open to which sides, on a turned copy
// of the map as well, and that a way is made of pieces that join, on ground a road may use.

#include "rmgroads.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace RMGRoads;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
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

unsigned Sides(char const * letters)
{
	static char const COMPASS[] = "NESW";
	unsigned open = 0;
	for (; *letters != '\0'; letters++) open |= Bit((int)(std::strchr(COMPASS, *letters) - COMPASS));
	return open;
}

// Level, free ground.
Field Meadow(int width, int height)
{
	Field field(0, 0, width, height);
	for (Ground & ground : field.Cells) ground.Cost = 1;
	return field;
}

Gate End(int x, int y, int side)
{
	return {Gate::What::END, x, y, side, 0, 0};
}

int Count_Bends(Plan const & plan)
{
	int bends = 0;
	for (Piece const & piece : plan.Pieces) bends += piece.Number >= 2 && piece.Number <= 5 ? 1 : 0;
	return bends;
}

/*
 * Looks at a road from outside: every piece lies on free ground, level or straight up a slope, and each of its open sides
 * meets one open side of another piece at the same height. Gives how many meet nothing, -1 when anything is wrong.
 */
int Loose_Sides(Field const & field, Plan const & plan, std::vector<Piece> const & old)
{
	int const wide = Cells_Wide(plan.Is);
	auto size = [&](Piece const & piece) { return Piece_Size(piece.Number, wide); };
	auto holds = [&](Piece const & piece, int x, int y) { return x >= piece.X && y >= piece.Y && x < piece.X + size(piece).Width && y < piece.Y + size(piece).Height; };
	auto level = [&](Piece const & piece, int side) { return field.Look(piece.X, piece.Y).Height + (Is_Slope(piece.Number) && Side_Of(piece.Number) == side ? 1 : 0); };
	int loose = 0;
	for (Piece const & piece : plan.Pieces) {
		bool const is_old = std::find_if(old.begin(), old.end(), [&](Piece const & other) { return other.X == piece.X && other.Y == piece.Y; }) != old.end();
		for (int y = 0; y < size(piece).Height; y++) {
			for (int x = 0; x < size(piece).Width; x++) {
				Ground const ground = field.Look(piece.X + x, piece.Y + y);
				if (!is_old && ground.Cost == 0) return -1;
				if (ground.High != (Is_Slope(piece.Number) ? Side_Of(piece.Number) : NO_SIDE) || ground.Height != field.Look(piece.X, piece.Y).Height) return -1;
			}
		}
		for (int side = 0; side < SIDES; side++) {
			if ((Open_Sides(piece.Number) & Bit(side)) == 0) continue;
			int const x = side == EAST ? piece.X + size(piece).Width : side == WEST ? piece.X - 1 : piece.X;
			int const y = side == SOUTH ? piece.Y + size(piece).Height : side == NORTH ? piece.Y - 1 : piece.Y;
			Piece const * next = nullptr;
			for (Piece const & other : plan.Pieces) {
				if (!(other == piece) && holds(other, x, y)) next = &other;
			}
			if (next == nullptr) {
				loose++;
			} else if ((Open_Sides(next->Number) & Bit(Opposite(side))) == 0 || level(piece, side) != level(*next, Opposite(side))) {
				return -1;
			}
		}
	}
	return loose;
}

void Check_Pieces()
{
	char const * const OPEN[] = {"EW", "NS", "NE", "ES", "SW", "NW", "NEW", "NES", "ESW", "NSW", "NESW", "N", "E", "S", "W"};
	bool is_right = true;
	for (int i = 0; i < 15; i++) is_right = is_right && Piece_For(Sides(OPEN[i])) == i && Open_Sides(i) == Sides(OPEN[i]);
	Check(is_right && Piece_For(0) == NO_PIECE, "the first fifteen pieces of a set are the ways a road can be open");
	Check(Is_Slope(15) && Is_Slope(18) && !Is_Slope(14) && !Is_Slope(19) && Side_Of(16) == EAST && Open_Sides(15) == Sides("NS") && Open_Sides(18) == Sides("EW"),
		"then the slopes, each open along its rise");
	Check(Side_Of(19) == NORTH && Side_Of(22) == WEST && Open_Sides(20) == Sides("EW") && Open_Sides(21) == Sides("NS"), "and the pieces where a path comes to another road");
	Size const run = Piece_Size(0, 2);
	Size const down = Piece_Size(17, 2);
	Size const bend = Piece_Size(3, 2);
	Check(run.Width == 1 && run.Height == 2 && down.Width == 2 && down.Height == 1 && bend.Width == 2 && bend.Height == 2 && Piece_Size(3, 1).Width == 1,
		"a straight piece is one cell long, the others as long as the road is wide");

	bool is_turned = true;
	for (int piece = 0; piece < PATH_PIECES; piece++) {
		for (int copy = 0; copy < 4; copy++) {
			int const turned = Turned_Piece(piece, copy);
			is_turned = is_turned && turned >= 0 && Open_Sides(turned) == Turned_Sides(Open_Sides(piece), copy) && Is_Slope(turned) == Is_Slope(piece)
				&& (piece >= MEETS) == (turned >= MEETS) && Side_Of(turned) == Turned(Side_Of(piece), copy) && Turned_Piece(turned, copy) == piece;
		}
	}
	Check(is_turned && Turned_Piece(2, 1) == 4 && Turned_Piece(2, 2) == 4 && Turned_Piece(3, 2) == 3 && Turned_Piece(16, 1) == 18, "every piece has its twin on a turned copy of the map");
}

void Check_Ways()
{
	Plan plan;
	Field field = Meadow(30, 20);
	Check(Find_Way(field, Kind::NARROW, {End(2, 5, EAST)}, {End(20, 5, WEST)}, 40, plan) && plan.Length == 19 && plan.Pieces.size() == 19 && Count_Bends(plan) == 0
		&& plan.Pieces.front() == Piece{2, 5, 12} && plan.Pieces.back() == Piece{20, 5, 14} && Loose_Sides(field, plan, {}) == 0, "a road over a meadow is straight and closed at both ends");
	Check(!Find_Way(field, Kind::NARROW, {End(2, 5, EAST)}, {End(20, 5, WEST)}, 18, plan), "one that would be too long is none");
	Check(Find_Way(field, Kind::NARROW, {End(2, 5, EAST)}, {End(20, 12, NORTH)}, 60, plan) && Count_Bends(plan) == 1 && plan.Length == 26 && Loose_Sides(field, plan, {}) == 0, "round a corner it has one bend");
	Check(Find_Way(field, Kind::WIDE, {End(2, 5, EAST)}, {End(20, 12, WEST)}, 60, plan) && Count_Bends(plan) == 2 && Loose_Sides(field, plan, {}) == 0, "a road of two lanes joins as well");
	Check(Find_Way(field, Kind::NARROW, {End(2, 5, EAST)}, {End(8, 6, WEST)}, 60, plan) && Count_Bends(plan) == 4 && Loose_Sides(field, plan, {}) == 0, "two bends never lie side by side");

	std::vector<Gate> ends;
	for (int side = 0; side < SIDES; side++) ends.push_back(End(9, 9, side));
	Check(Find_Way(field, Kind::PATH, ends, {End(25, 9, WEST), End(9, 3, SOUTH), End(2, 9, EAST)}, 60, plan) && plan.To == 1 && plan.From == NORTH, "of several places it takes the nearest");
	Gate dear = End(9, 3, SOUTH);
	dear.Cost = 20;
	Check(Find_Way(field, Kind::PATH, ends, {End(25, 9, WEST), dear, End(2, 9, EAST)}, 60, plan) && plan.To == 2 && plan.From == WEST, "unless that one is dear");

	for (int y = 0; y < 20; y++) field.At(12, y).Cost = y == 15 ? 1 : 0;
	Check(Find_Way(field, Kind::NARROW, {End(2, 5, EAST)}, {End(20, 5, WEST)}, 60, plan) && Loose_Sides(field, plan, {}) == 0 && plan.Length == 39, "a wall is passed by its gap");
	Check(!Find_Way(field, Kind::WIDE, {End(2, 5, EAST)}, {End(20, 5, WEST)}, 90, plan) && plan.Pieces.empty(), "one too narrow for the road ends it, and nothing is laid");

	field = Meadow(30, 20);
	for (int y = 0; y < 16; y++) field.At(12, y).Cost = 9;
	Check(Find_Way(field, Kind::NARROW, {End(2, 5, EAST)}, {End(20, 5, WEST)}, 60, plan) && Count_Bends(plan) == 0, "dear ground is crossed when the way round is dearer");
	for (int x = 10; x < 15; x++) for (int y = 0; y < 8; y++) field.At(x, y).Cost = 9;
	Check(Find_Way(field, Kind::NARROW, {End(2, 5, EAST)}, {End(20, 5, WEST)}, 60, plan) && Count_Bends(plan) == 4 && Loose_Sides(field, plan, {}) == 0, "else the road goes round it");
}

void Check_Slopes()
{
	// The ground rises by one from x = 10 on, over the slope at x = 9.
	Plan plan;
	Field field = Meadow(24, 16);
	for (int y = 0; y < 16; y++) {
		field.At(9, y).High = EAST;
		for (int x = 10; x < 24; x++) field.At(x, y).Height = 1;
	}
	Check(Find_Way(field, Kind::NARROW, {End(2, 5, EAST)}, {End(20, 5, WEST)}, 40, plan) && Loose_Sides(field, plan, {}) == 0
		&& std::count(plan.Pieces.begin(), plan.Pieces.end(), Piece{9, 5, SLOPES + EAST}) == 1, "a road goes up a slope on the slope's piece");
	Check(Find_Way(field, Kind::WIDE, {End(20, 5, WEST)}, {End(2, 9, EAST)}, 60, plan) && Loose_Sides(field, plan, {}) == 0, "and down again, on two lanes");
	Check(!Find_Way(field, Kind::NARROW, {End(9, 2, SOUTH)}, {End(9, 9, NORTH)}, 40, plan), "none begins on a slope");
	for (int y = 0; y < 16; y++) field.At(9, y).High = NORTH;
	Check(!Find_Way(field, Kind::NARROW, {End(2, 5, EAST)}, {End(20, 5, WEST)}, 90, plan), "or runs across one");
	for (int y = 0; y < 16; y++) {
		field.At(9, y).High = EAST;
		for (int x = 10; x < 24; x++) field.At(x, y).Height = 2;
	}
	Check(!Find_Way(field, Kind::NARROW, {End(2, 5, EAST)}, {End(20, 5, WEST)}, 90, plan), "or climbs a step");
}

void Check_Approaches()
{
	for (int wide : {1, 2}) {
		bool good = true;
		for (int side = 0; side < SIDES; side++) {
			bool const ew = Is_Along_X(side);
			Size const size{ew ? 4 : wide, ew ? wide : 4};
			Field field = Meadow(30, 30);
			for (int i = 0; i < 4 * wide; i++) field.At(12 + i % size.Width, 12 + i / size.Width).Cost = 0;
			Gate const joint = Bridge_Joint(12, 12, size, wide, Bit(Opposite(side)), side, 0);
			Gate const end = End(12 + 10 * Step(side).X, 12 + 10 * Step(side).Y, Opposite(side));
			for (bool first : {false, true}) {
				Plan plan;
				if (!Find_Way(field, wide == 1 ? Kind::NARROW : Kind::WIDE, {first ? joint : end}, {first ? end : joint}, 30, plan)) {
					good = false;
					continue;
				}
				Join_Approach(plan.Pieces, joint, wide, first);
				for (int i = 0; i < 4; i++) {
					Piece const part{12 + (ew ? i : 0), 12 + (ew ? 0 : i), ew ? 0 : 1};
					good &= std::count(plan.Pieces.begin(), plan.Pieces.end(), part) == 1;
				}
			}
		}
		Check(good, wide == 1 ? "one lane joins all four bridge ends from either direction" : "two lanes join all four bridge ends from either direction");
	}
}


void Check_Gates()
{
	{
		Field pass = Meadow(25, 13);
		for (int y = 0; y < 13; y++) pass.At(10, y).Cost = 0;
		Plan route;
		Gate const a = End(2, 6, EAST);
		Gate const b = End(20, 6, WEST);
		Check(!Find_Way(pass, Kind::NARROW, {a}, {b}, 40, route) && route.Refusal != nullptr, "a severed route gives a reason");
		pass.At(10, 6).Cost = 6;
		Check(Find_Way(pass, Kind::NARROW, {a}, {b}, 40, route) && !route.Refusal, "a single clear lane in the building setback admits a road");
	}
	// A road of its own from west to east along y = 5, closed ground to others.
	Plan plan;
	Field field = Meadow(24, 16);
	for (int x = 3; x < 20; x++) field.At(x, 5).Cost = 0;
	Gate joint = {Gate::What::JOINT, 10, 5, SOUTH, 0, Sides("EW")};
	Check(Find_Way(field, Kind::NARROW, {joint}, {End(10, 12, NORTH)}, 40, plan) && plan.Pieces.front() == Piece{10, 5, 8} && Loose_Sides(field, plan, {{10, 5, 0}}) == 2, "a road begins at a tee in another one");
	joint.Open = Sides("NEW");
	Check(Find_Way(field, Kind::NARROW, {End(10, 12, NORTH)}, {joint}, 40, plan) && plan.Pieces.back() == Piece{10, 5, 10}, "a tee becomes a crossing");
	joint.Side = NORTH;
	Check(!Find_Way(field, Kind::NARROW, {End(10, 1, SOUTH)}, {joint}, 40, plan), "a side that is open already takes no road");
	joint = {Gate::What::JOINT, 3, 5, WEST, 0, Sides("E")};
	Check(Find_Way(field, Kind::NARROW, {joint}, {End(0, 5, EAST), End(2, 12, NORTH)}, 40, plan) && plan.Pieces.front() == Piece{3, 5, 0}, "an end goes straight on");
	joint.Side = SOUTH;
	Check(Find_Way(field, Kind::NARROW, {joint}, {End(3, 12, NORTH)}, 40, plan) && plan.Pieces.front() == Piece{3, 5, 3}, "or round a corner");

	field = Meadow(24, 16);
	for (int x = 3; x < 20; x++) field.At(x, 5).Cost = field.At(x, 6).Cost = 0;
	joint = {Gate::What::JOINT, 3, 5, WEST, 0, Sides("E")};
	Check(Find_Way(field, Kind::WIDE, {joint}, {End(0, 12, NORTH)}, 40, plan) && plan.Pieces[0] == Piece{3, 5, 0} && plan.Pieces[1] == Piece{4, 5, 0} && Loose_Sides(field, plan, {{3, 5, 0}, {4, 5, 0}}) == 1,
		"the end of a road of two lanes becomes two straight pieces");

	field = Meadow(24, 16);
	Gate const open = {Gate::What::OPEN, 6, 6, EAST, 0, 0};
	Gate const meet = {Gate::What::MEET, 15, 6, WEST, 0, 0};
	Check(Find_Way(field, Kind::PATH, {open}, {meet}, 40, plan) && plan.Pieces.front() == Piece{6, 6, 0} && plan.Pieces.back() == Piece{15, 6, MEETS + EAST} && plan.Length == 10
		&& Loose_Sides(field, plan, {}) == 2, "a road goes on from what is open to it, and a path widens where it comes to a road");
}

// Hills of steps, slopes where one side of a cell is higher and rock where the ground rises round a corner.
Field Hills(Source & roll, int width, int height)
{
	Field field = Meadow(width, height);
	for (int hills = roll(1, 5); hills > 0; hills--) {
		int const x = roll(0, width - 1), y = roll(0, height - 1), w = roll(3, 12), h = roll(3, 12);
		for (int cy = std::max(0, y); cy < std::min(height, y + h); cy++) {
			for (int cx = std::max(0, x); cx < std::min(width, x + w); cx++) field.At(cx, cy).Height++;
		}
	}
	Field const flat = field;
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			int const own = flat.Look(x, y).Height;
			int higher = 0;
			bool is_step = false;
			for (int by = -1; by <= 1; by++) {
				for (int bx = -1; bx <= 1; bx++) {
					if (!flat.Is_In(x + bx, y + by)) continue;
					int const rise = flat.Look(x + bx, y + by).Height - own;
					is_step = is_step || rise > 1;
					if (rise == 1 && (bx == 0 || by == 0)) {
						higher++;
						field.At(x, y).High = (signed char)(bx > 0 ? EAST : bx < 0 ? WEST : by > 0 ? SOUTH : NORTH);
					}
				}
			}
			if (higher > 1 || is_step) {
				field.At(x, y).High = NO_SIDE;
				field.At(x, y).Cost = 0;
			}
			if (roll(0, 11) == 0) field.At(x, y).Cost = 0;
			if (field.At(x, y).Cost != 0 && roll(0, 5) == 0) field.At(x, y).Cost = (unsigned char)roll(2, 9);
		}
	}
	return field;
}

void Check_Hills()
{
	Source roll = {20261222u};
	int found = 0, wrong = 0, other = 0, slopes = 0, doubled = 0;
	int const SIZE = 28;
	for (int run = 0; run < 600; run++) {
		Field const field = Hills(roll, SIZE, SIZE);
		Kind const kind = (Kind)roll(0, 2);
		int const wide = Cells_Wide(kind);
		std::vector<Gate> from, to;
		for (int side = 0; side < SIDES; side++) {
			from.push_back(End(3, 3, side));
			for (int i = 0; i < 3; i++) to.push_back(End(roll(10, SIZE - 4), roll(10, SIZE - 4), side));
		}
		Plan plan;
		bool const is_way = Find_Way(field, kind, from, to, 200, plan);
		if (is_way) {
			found++;
			wrong += Loose_Sides(field, plan, {}) == 0 ? 0 : 1;
			slopes += (int)std::count_if(plan.Pieces.begin(), plan.Pieces.end(), [](Piece const & piece) { return Is_Slope(piece.Number); });
			for (size_t i = 1; i < plan.Pieces.size(); i++) {
				auto is_bend = [](Piece const & piece) { return piece.Number >= 2 && piece.Number <= 5; };
				doubled += is_bend(plan.Pieces[i]) && is_bend(plan.Pieces[i - 1]) ? 1 : 0;
			}
			Plan again;
			other += Find_Way(field, kind, from, to, 200, again) && again.Pieces == plan.Pieces ? 0 : 1;
		}

		// The same ground turned gives a road that costs the same, and a road that is turned lies as well on it.
		for (int copy = 1; copy < 4; copy++) {
			int const sum = SIZE - 1;
			RMGSymmetry::Mode const mode = RMGSymmetry::Mode::FourWay;
			Field turned(0, 0, SIZE, SIZE);
			for (int y = 0; y < SIZE; y++) {
				for (int x = 0; x < SIZE; x++) {
					RMGSymmetry::Point const at = RMGSymmetry::Transform_Cell({x, y}, sum, mode, copy);
					turned.At(at.X, at.Y) = field.Look(x, y);
					turned.At(at.X, at.Y).High = (signed char)Turned(field.Look(x, y).High, copy);
				}
			}
			auto turn = [&](std::vector<Gate> gates) {
				for (Gate & gate : gates) {
					RMGSymmetry::Point const at = RMGSymmetry::Transform_Footprint({gate.X, gate.Y}, wide, wide, sum, mode, copy);
					gate.X = at.X;
					gate.Y = at.Y;
					gate.Side = Turned(gate.Side, copy);
				}
				return gates;
			};
			Plan road;
			bool const is_road = Find_Way(turned, kind, turn(from), turn(to), 200, road);
			if (is_road != is_way && (is_road ? road.Cost : plan.Cost) != 0) {
				other += plan.Cost == road.Cost ? 0 : 1;
				continue;
			}
			if (!is_way) continue;
			other += road.Cost == plan.Cost ? 0 : 1;
			Plan copied = plan;
			for (Piece & piece : copied.Pieces) piece = Turned(piece, wide, sum, mode, copy);
			wrong += Loose_Sides(turned, copied, {}) == 0 ? 0 : 1;
		}
	}
	std::printf("%d roads over 600 hills, %d slope pieces\n", found, slopes);
	Check(found > 200 && slopes > 100 && wrong == 0, "on any ground a road's pieces lie free and join, on a turned copy as well");
	Check(other == 0 && doubled == 0, "the same ground gives the same road, and turned one that costs the same");
}

}


int main()
{
	Field track(0, 0, 8, 8);
	for (Ground & ground : track.Cells) ground.Cost = 1;
	track.At(3, 4).Crossing = NORTH;
	Check(Cut_Cost(track, 1, {3, 4, SOUTH}) > 0 && Cut_Cost(track, 1, {3, 4, EAST}) == 0
		&& Cut_Cost(track, 2, {3, 3, WEST}) == 0 && Block_Cost(track, 2, 2, 3) == 0,
		"neither lane may turn or follow the rails at a crossing");
	Check_Pieces();
	Check_Ways();
	Check_Slopes();
	Check_Approaches();
	Check_Gates();
	Check_Hills();
	std::printf("%d failures\n", Failures);
	return Failures == 0 ? 0 : 1;
}
