/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "rmgholes.h"

#include <cstdio>
#include <functional>

using namespace RMGHoles;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


int const CLIFFS = 100;
int const SLOPES = 40;
int const SHORE = 300;
int const ROAD = 310;
int const CORNER = 320;		// A piece two cells wide.
int const SIDE = 44;


// The picture of a wall one cliff high, from the ground of the cell above down to the cell's own.
Picture Wall(int x, int w)
{
	Picture picture;
	picture.X = static_cast<short>(x);
	picture.Y = -48;
	picture.W = static_cast<short>(w);
	picture.H = 59;
	for (int column = x; column < x + w; column++) {
		int const slant = (column < 24 ? column : 47 - column) / 2;
		picture.Runs.push_back({{static_cast<short>(11 - slant), static_cast<short>(58)}});
	}
	return picture;
}


// A cliff set in the shape of the game's: which cells stand high, and which walls the low ones have a picture of.
Tiles Test_Tiles()
{
	struct Part { bool High; bool North; bool West; };
	auto part = [](int tile, int sub) {
		int const piece = tile - CLIFFS + 1;
		if (piece < 1 || piece > 40) return Part{false, false, false};
		if (piece >= 5 && piece <= 7) return Part{sub < 2, sub >= 2, false};
		if (piece >= 9 && piece <= 11) return Part{sub == 0, sub == 2, sub == 1};
		if (piece >= 12 && piece <= 14) return Part{false, true, true};
		if (piece >= 15 && piece <= 17) return Part{(sub & 1) == 0, false, (sub & 1) != 0};
		if (piece == 2 || piece == 8) return Part{sub == 0, sub == 1, false};
		if (piece == 18 || piece == 22) return Part{sub == 0, false, sub == 1};
		return Part{true, false, false};
	};
	Tiles tiles;
	tiles.CliffFirst = CLIFFS;
	tiles.SlopeFirst = SLOPES;
	tiles.Rise = [part](int tile, int sub) { return part(tile, sub).High ? CLIFF : 0; };
	tiles.Tall = [part](int tile, int sub) -> Picture const & {
		static Picture const none, both = Wall(0, 48), north = Wall(24, 24), west = Wall(0, 24);
		Part const p = part(tile, sub);
		return p.North && p.West ? both : p.North ? north : p.West ? west : none;
	};
	tiles.Has = [](int tile, int sub) { return tile >= CLIFFS && sub < (tile == CORNER ? 4 : 1); };
	tiles.Width = [](int tile) {
		int const piece = tile - CLIFFS + 1;
		return tile == CORNER || (piece >= 5 && piece <= 7) || (piece >= 9 && piece <= 11) || (piece >= 15 && piece <= 18) || piece == 22 ? 2 : 1;
	};
	return tiles;
}


Grid Flat_Map()
{
	Grid grid;
	grid.Set_Size(SIDE, SIDE);
	for (Spot & spot : grid.Spots) {
		spot.What = Ground::PLAIN;
		spot.Walk = true;
	}
	return grid;
}


void Raise(Grid & grid, int x, int y, int w, int h, int level)
{
	for (int cy = y; cy < y + h; cy++) {
		for (int cx = x; cx < x + w; cx++) {
			grid.At(cx, cy).Base = grid.At(cx, cy).Height = static_cast<short>(level);
		}
	}
}


Mender Make_Mender(Grid & grid, Tiles const & tiles)
{
	return Mender(grid, tiles, 2 - SIDE, SIDE - 2);
}


bool Same(Spot const & a, Spot const & b)
{
	return a.Tile == b.Tile && a.Sub == b.Sub && a.Height == b.Height && a.Ramp == b.Ramp && a.Base == b.Base;
}


int Count_Changes(Grid const & a, Grid const & b, int x, int y, int within)
{
	int outside = 0;
	for (int cy = 0; cy < SIDE; cy++) {
		for (int cx = 0; cx < SIDE; cx++) {
			if (!Same(a.Look(cx, cy), b.Look(cx, cy)) && std::max(std::abs(cx - x), std::abs(cy - y)) > within) outside++;
		}
	}
	return outside;
}


int Steepest(Grid const & grid)
{
	int most = 0;
	for (int y = 0; y < SIDE; y++) {
		for (int x = 0; x < SIDE; x++) {
			for (auto const & at : AROUND) {
				if (grid.In(x + at[0], y + at[1])) most = std::max(most, std::abs(grid.Look(x, y).Base - grid.Look(x + at[0], y + at[1]).Base));
			}
		}
	}
	return most;
}


// Can a unit on foot walk from one cell to the other?
bool Is_Joined(Grid const & grid, Point from, Point to)
{
	std::vector<unsigned char> seen(grid.Spots.size(), 0);
	std::vector<Point> open(1, from);
	seen[grid.Index(from.X, from.Y)] = 1;
	while (!open.empty()) {
		Point const at = open.back();
		open.pop_back();
		for (auto const & next : AROUND) {
			int const x = at.X + next[0], y = at.Y + next[1];
			if (!grid.In(x, y) || seen[grid.Index(x, y)] || !grid.Look(x, y).Walk || std::abs(grid.Look(x, y).Height - grid.Look(at.X, at.Y).Height) > 1) continue;
			seen[grid.Index(x, y)] = 1;
			open.push_back(Point{x, y});
		}
	}
	return seen[grid.Index(to.X, to.Y)] != 0;
}


/*
 * Bare high ground above a passage two cells wide, which leads from the open west to a room among water. The cliff takes the
 * whole passage unless the high ground gives way.
 */
Point const WEST{4, 24};
Point const ROOM{27, 24};

Grid Room_Map(int depth)
{
	Grid grid = Flat_Map();
	Raise(grid, 15, 15, 9, 8, CLIFF);
	for (int y = 0; y < SIDE; y++) {
		for (int x = 13; x < SIDE; x++) {
			bool const high = x <= 25 && y >= 15 && y <= 22;
			bool const passage = y >= 23 && y <= 24 && x <= 25;
			bool const room = x >= 26 && x <= 29 && y >= 25 - depth && y <= 24;
			if (high || passage || room) continue;
			grid.At(x, y).What = Ground::KEPT;
			grid.At(x, y).Tile = SHORE;
			grid.At(x, y).Walk = false;
		}
	}
	return grid;
}

}


int main()
{
	Tiles const tiles = Test_Tiles();

	{
		Grid grid = Flat_Map();
		Grid const before = grid;
		Mender::Result const result = Make_Mender(grid, tiles).Run();
		Check(result.Found == 0 && result.Left == 0, "level ground has no holes");
		Check(Count_Changes(before, grid, 0, 0, -1) == 0, "a map without holes stays as it is");
	}

	// High ground with no cliff at all gets one.
	Grid hill = Flat_Map();
	Raise(hill, 15, 15, 9, 8, CLIFF);
	{
		Mender::Result const result = Make_Mender(hill, tiles).Run();
		Check(result.Found > 0 && result.Left == 0, "bare high ground is walled all round");
		Check(hill.Look(15, 15).What == Ground::PLAIN && hill.Look(15, 15).Height == CLIFF, "the high ground itself stays");
		Check(hill.Look(23, 23).What == Ground::ROCK && hill.Look(23, 23).Height == CLIFF, "its rim stands on the low cells beside it");
	}

	// A mountain is laid as a whole, and its pieces cover each other.
	{
		Grid grid = Flat_Map();
		Raise(grid, 15, 15, 9, 8, CLIFF);
		for (int y = 14; y <= 24; y++) {
			for (int x = 14; x <= 25; x++) {
				grid.At(x, y).Whole = grid.At(x, y).Fixed = true;
			}
		}
		Grid const before = grid;
		Check(Make_Mender(grid, tiles).Run().Found == 0, "the slits within a mountain are no holes");
		Check(Count_Changes(before, grid, 0, 0, -1) == 0, "and nothing of it is changed");
		for (int y = 14; y <= 24; y++) {
			grid.At(24, y).Whole = false;
		}
		Check(!Make_Mender(grid, tiles).Search().empty(), "bare ground beside one still is");
	}

	// One corner missing, as the crystal corners left it.
	{
		Grid grid = hill;
		int corner_x = -1, corner_y = -1;
		for (int y = 0; y < SIDE; y++) {
			for (int x = 0; x < SIDE; x++) {
				int const piece = grid.Look(x, y).Tile - CLIFFS + 1;
				if (piece >= 12 && piece <= 14) { corner_x = x; corner_y = y; }
			}
		}
		Check(corner_x >= 0, "the corner towards the viewer has a corner piece");
		Spot & corner = grid.At(corner_x, corner_y);
		corner.Tile = 0;
		corner.What = Ground::PLAIN;
		Grid const before = grid;
		Mender::Result const result = Make_Mender(grid, tiles).Run();
		Check(result.Found == 1 && result.Mended == 1 && result.Left == 0, "a missing corner is found and mended");
		Check(Count_Changes(before, grid, corner_x, corner_y, 1) == 0, "nothing but the corner's surroundings changes");
		Check(Count_Changes(before, grid, corner_x, corner_y, -1) > 0, "and there it does");

		Grid again = before;
		Make_Mender(again, tiles).Run();
		Check(Count_Changes(again, grid, 0, 0, -1) == 0, "the same map is mended the same way twice");
		Mender mender = Make_Mender(again, tiles);
		mender.Search();
		again.At(corner_x, corner_y) = before.Look(corner_x, corner_y);
		Check(mender.Search().empty(), "a search looks only where the map was renewed");
		mender.Renew(corner_x, corner_y);
		Check(mender.Search().size() == 1, "and there it finds the hole");
	}

	// Eight levels in one step.
	{
		Grid grid = Flat_Map();
		Raise(grid, 14, 14, 12, 12, 2 * CLIFF);
		Mender::Result const result = Make_Mender(grid, tiles).Run();
		Check(result.Found > 0 && result.Left == 0, "a step of two cliffs is mended");
		Check(Steepest(grid) <= CLIFF, "no step of more than one cliff is left");
	}

	// The same on a map with two alike halves.
	{
		Grid grid = Flat_Map();
		int const sum = SIDE - 1;
		Raise(grid, 8, 8, 9, 9, 2 * CLIFF);
		Raise(grid, sum - 16, sum - 16, 9, 9, 2 * CLIFF);
		Mender mender = Make_Mender(grid, tiles);
		mender.Mode = RMGSymmetry::Mode::Rot180;
		mender.CenterSum = sum;
		Mender::Result const result = mender.Run();
		bool alike = true;
		for (int y = 0; y < SIDE; y++) {
			for (int x = 0; x < SIDE; x++) {
				if (grid.Look(x, y).Base != grid.Look(sum - x, sum - y).Base) alike = false;
			}
		}
		Check(result.Found > 0 && result.Left == 0, "a symmetric map is mended");
		Check(alike, "and stays symmetric");
	}

	// High ground right at a shore, whose pieces have to stay.
	{
		Grid grid = Flat_Map();
		Raise(grid, 12, 6, 14, 14, CLIFF);
		for (int x = 0; x < SIDE; x++) {
			for (int y = 20; y < 23; y++) {
				grid.At(x, y).What = Ground::KEPT;
				grid.At(x, y).Tile = SHORE;
				grid.At(x, y).Walk = false;
			}
		}
		Grid const before = grid;
		Mender::Result const result = Make_Mender(grid, tiles).Run();
		bool kept = true;
		for (int x = 0; x < SIDE; x++) {
			for (int y = 20; y < 23; y++) if (!Same(before.Look(x, y), grid.Look(x, y))) kept = false;
		}
		Check(result.Found > 0 && result.Left == 0, "high ground steps back from a shore");
		Check(kept, "the shore keeps its pieces");
	}

	// A road on the high ground right at a shore: neither can move, so the wall is laid over the shore.
	{
		Grid grid = Flat_Map();
		Raise(grid, 12, 6, 14, 14, CLIFF);
		for (int x = 0; x < SIDE; x++) {
			for (int y = 19; y < 23; y++) {
				if (y == 19 && (x < 12 || x >= 26)) continue;
				grid.At(x, y).What = Ground::KEPT;
				grid.At(x, y).Tile = y == 19 ? ROAD : SHORE;
				grid.At(x, y).Walk = y == 19;
			}
		}
		Mender::Result const result = Make_Mender(grid, tiles).Run();
		bool kept = true;
		for (int x = 12; x < 26; x++) if (grid.Look(x, 19).Tile != ROAD || grid.Look(x, 19).Height != CLIFF) kept = false;
		Check(result.Found > 0 && result.Left == 0, "a wall between a road and a shore is laid over the shore");
		Check(kept, "the road keeps its pieces");
	}

	// Something stands where the rim would come.
	{
		Grid grid = Flat_Map();
		Raise(grid, 15, 15, 9, 8, CLIFF);
		grid.At(18, 23).Stands = true;
		Mender::Result const result = Make_Mender(grid, tiles).Run();
		Check(result.Found > 0 && result.Left == 0, "a cliff goes round what stands beside it");
		Check(grid.Look(18, 23).What == Ground::PLAIN && grid.Look(18, 23).Walk, "whose cell stays open ground");
	}

	// One cell of a shore piece was torn up with the ground beside it.
	{
		Grid grid = Flat_Map();
		Raise(grid, 10, 10, 11, 11, CLIFF);
		for (int sub = 0; sub < 4; sub++) {
			Spot & spot = grid.At(20 + sub % 2, 20 + sub / 2);
			spot.What = Ground::KEPT;
			spot.Tile = CORNER;
			spot.Sub = static_cast<short>(sub);
		}
		Mender::Result const result = Make_Mender(grid, tiles).Run();
		Check(result.Found > 0 && result.Left == 0, "high ground beside a torn piece is mended");
		Check(grid.Look(20, 20).Height == 0 && grid.Look(20, 20).Tile == CORNER, "and the piece lies level again");
	}

	// A mend that would close the only way stays undone: a strip one cell wide between two rooms, high ground bare beside it.
	{
		Grid grid = Flat_Map();
		for (int y = 0; y < SIDE; y++) {
			for (int x = 0; x < SIDE; x++) {
				if (y == 20 && x != 12) {
					grid.At(x, y).What = Ground::KEPT;
					grid.At(x, y).Walk = false;
				}
			}
		}
		Raise(grid, 5, 10, 7, 9, CLIFF);
		Mender mender = Make_Mender(grid, tiles);
		mender.Starts = {Point{30, 5}, Point{30, 35}};
		mender.Run();
		std::vector<unsigned char> seen(grid.Spots.size(), 0);
		std::vector<Point> open(1, Point{30, 5});
		while (!open.empty()) {
			Point const at = open.back();
			open.pop_back();
			if (!grid.In(at.X, at.Y) || seen[grid.Index(at.X, at.Y)] || !grid.Look(at.X, at.Y).Walk || grid.Look(at.X, at.Y).Height != 0) continue;
			seen[grid.Index(at.X, at.Y)] = 1;
			for (auto const & next : AROUND) open.push_back(Point{at.X + next[0], at.Y + next[1]});
		}
		Check(seen[grid.Index(30, 35)] != 0, "starts that could reach each other still can");
	}

	// What a mend may cut off, and what it may not.
	{
		Grid grid = Room_Map(3);
		Mender mender = Make_Mender(grid, tiles);
		mender.Starts = {WEST};
		Mender::Result const result = mender.Run();
		Check(Is_Joined(Room_Map(3), WEST, ROOM) && result.Found > 0 && result.Left == 0 && !Is_Joined(grid, WEST, ROOM), "a nook of twelve cells may be cut off");
	}
	{
		Grid grid = Room_Map(3);
		grid.At(28, 23).What = Ground::KEPT;
		grid.At(28, 23).Tile = ROAD;
		grid.At(28, 23).Holds = true;
		Mender mender = Make_Mender(grid, tiles);
		mender.Starts = {WEST};
		mender.Run();
		Check(Is_Joined(grid, WEST, Point{28, 23}), "not when the end of a bridge lies in it");
	}
	{
		Grid grid = Room_Map(3);
		grid.At(29, 22).Fixed = true;
		grid.At(29, 22).Holds = true;
		grid.At(29, 22).Walk = false;
		Mender mender = Make_Mender(grid, tiles);
		mender.Starts = {WEST};
		mender.Run();
		Check(Is_Joined(grid, WEST, Point{28, 23}), "nor when a building stands in it");
	}
	{
		Grid grid = Room_Map(3);
		grid.At(28, 23).What = Ground::SLOPE;
		Mender mender = Make_Mender(grid, tiles);
		mender.Starts = {WEST};
		mender.Run();
		Check(Is_Joined(grid, WEST, ROOM), "nor when a slope ends in it");
	}
	{
		Grid grid = Room_Map(12);
		Mender mender = Make_Mender(grid, tiles);
		mender.Starts = {WEST};
		mender.Run();
		Check(Is_Joined(grid, WEST, ROOM), "a larger stretch stays joined to the starts");
	}
	{
		Grid grid = Room_Map(12);
		Mender mender = Make_Mender(grid, tiles);
		mender.Run();
		Check(!Is_Joined(grid, WEST, ROOM), "one that no start could reach may go");
	}
	{
		Grid grid = Room_Map(12);
		Mender mender = Make_Mender(grid, tiles);
		// The start stands on ground of its own, from which only a bridge leads here.
		for (int x = 0; x < 12; x++) {
			grid.At(x, 8).What = Ground::KEPT;
			grid.At(x, 8).Walk = false;
		}
		for (int y = 0; y < 8; y++) {
			grid.At(12, y).What = Ground::KEPT;
			grid.At(12, y).Walk = false;
		}
		mender.Starts = {Point{2, 2}};
		mender.Decks = {{Point{4, 5}, Point{4, 11}}};
		mender.Run();
		Check(Is_Joined(grid, WEST, ROOM), "nor may one that a start reaches over a bridge");
	}

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
