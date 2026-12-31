/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator's ways across country: that the way over the shore pieces hangs together, on a turned
// copy of the map as well, which stretch of a coast gets one, and which part of a half cliff gets a wall.

#include "rmgways.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace RMGWays;
using HalfCliff::Plain_Piece;
using HalfCliff::PlainSet;
using RMGRoads::NO_SIDE;
using RMGRoads::SIDES;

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

bool Is_In(ShorePiece const & piece, Offset const & at)
{
	return at.X >= 0 && at.Y >= 0 && at.X < piece.Width && at.Y < piece.Height;
}

// The spots of a row of single straight pieces.
std::vector<Spot> Row_Of_Singles(int count)
{
	Spot spot;
	spot.IsFree = true;
	spot.IsStraight = true;
	return std::vector<Spot>(count, spot);
}

std::vector<RimSpot> Rim_Of(char const * text)
{
	// A letter for the side to which the cliff falls or c for a corner, in capitals where a road runs by.
	std::vector<RimSpot> rim;
	for (; *text != '\0'; text++) {
		char const letter = (char)(*text | 32);
		rim.push_back({letter == 'n' ? NORTH : letter == 'e' ? EAST : letter == 's' ? SOUTH : letter == 'w' ? WEST : NO_SIDE, *text < 'a'});
	}
	return rim;
}

}

int main()
{
	Check(!Takes_Traffic(Kind::PATH) && Takes_Traffic(Kind::NARROW) && Takes_Traffic(Kind::WIDE), "coast walks are not destinations for vehicles");
	// The way over every piece.
	bool is_joined = true;
	bool is_leaving = true;
	for (ShorePiece const & piece : SHORES) {
		for (int i = 0; i < piece.Count; i++) {
			is_joined = is_joined && Is_In(piece, piece.Way[i]) && (i == 0 || std::abs(piece.Way[i].X - piece.Way[i - 1].X) + std::abs(piece.Way[i].Y - piece.Way[i - 1].Y) == 1);
		}
		for (int end = 0; end < 2; end++) {
			Offset const at = piece.Way[end == 0 ? 0 : piece.Count - 1];
			is_leaving = is_leaving && !Is_In(piece, {at.X + Step(piece.Ends[end]).X, at.Y + Step(piece.Ends[end]).Y});
		}
	}
	Check(is_joined, "the way over a shore piece runs from cell to cell inside it");
	Check(is_leaving, "and leaves it at both ends");

	// Its copies.
	constexpr int TWINS[SHORE_PIECES][3] = {
		{17, 9, 25}, {18, 10, 26}, {19, 11, 27}, {20, 12, 28}, {22, 14, 29}, {21, 13, 30}, {23, 7, 23}, {24, 8, 24},
		{25, 1, 17}, {26, 2, 18}, {27, 3, 19}, {28, 4, 20}, {30, 6, 21}, {29, 5, 22}, {31, 31, 15}, {32, 32, 16},
		{1, 25, 9}, {2, 26, 10}, {3, 27, 11}, {4, 28, 12}, {6, 30, 13}, {5, 29, 14}, {7, 23, 7}, {8, 24, 8},
		{9, 17, 1}, {10, 18, 2}, {11, 19, 3}, {12, 20, 4}, {14, 22, 5}, {13, 21, 6}, {15, 15, 31}, {16, 16, 32},
		{37, 33, 37}, {38, 34, 38}, {39, 39, 35}, {40, 40, 36}, {33, 37, 33}, {34, 38, 34}, {35, 35, 39}, {36, 36, 40}
	};
	bool is_known = true;
	bool is_back = true;
	bool is_same_kind = true;
	for (int piece = 0; piece < SHORE_PIECES; piece++) {
		is_known = is_known && Turned_Shore(piece, 0) == piece;
		for (int copy = 1; copy < 4; copy++) {
			int const twin = Turned_Shore(piece, copy);
			is_known = is_known && twin == TWINS[piece][copy - 1] - 1;
			is_back = is_back && twin >= 0 && Turned_Shore(twin, copy) == piece;
			is_same_kind = is_same_kind && twin >= 0 && Is_Straight(twin) == Is_Straight(piece) && Is_Single(twin) == Is_Single(piece) && Is_Corner(twin) == Is_Corner(piece)
				&& (!Is_Straight(piece) || Inland(twin) == RMGRoads::Turned(Inland(piece), copy));
		}
	}
	Check(is_known, "the piece on a copy of the map is the one the shore set has for it");
	Check(is_back, "and that one's own copy is the first again");
	Check(is_same_kind, "straight pieces stay straight, corners corners, and the land lies behind both");

	// The numbers in the wall sets.
	bool is_plain = true;
	for (int piece = 0; piece < SHORE_PIECES; piece++) {
		if (!Is_Single(piece)) continue;
		int const along = Inland(piece) == NORTH || Inland(piece) == SOUTH ? WEST : NORTH;
		for (int const side : {along, Opposite(along)}) {
			HalfCliff::PlainPiece const plain = Plain_Piece(HalfCliff::FURTHER_SEA_WALLS, End_Piece(piece, side));
			is_plain = is_plain && plain.Set == PlainSet::SHORE && plain.Piece == piece;
		}
		is_plain = is_plain && End_Piece(piece, along) + 1 == End_Piece(piece, Opposite(along)) && Work_Piece(piece, Work::PLAIN) == piece
			&& Plain_Piece(HalfCliff::FURTHER_SEA_PATHS, Work_Piece(piece, Work::STEPS)).Piece == piece && Plain_Piece(HalfCliff::FURTHER_SEA_PATHS, Work_Piece(piece, Work::BROKEN)).Piece == piece;
	}
	Check(is_plain, "ends, steps and fallen walls stand on the piece they take the place of");
	Check(End_Piece(3, WEST) == 40 && End_Piece(3, EAST) == 41 && End_Piece(11, NORTH) == 42 && End_Piece(19, EAST) == 45 && End_Piece(27, SOUTH) == 47, "the ends in their order");

	// Rows: once round a small lake, in any order of the list.
	std::vector<Shore> const lake = {
		{19, 3, 4}, {32, 0, 0}, {3, 2, 0}, {11, 0, 3}, {38, 4, 0}, {27, 4, 2}, {3, 3, 0}, {36, 4, 4}, {27, 4, 3}, {19, 2, 4}, {34, 0, 4}, {11, 0, 2}
	};
	std::vector<std::vector<Link>> rows = Rows_Of(lake);
	Check(rows.size() == 1 && rows[0].size() == lake.size(), "the shore of a lake is one row");
	auto is_row_joined = [](std::vector<Shore> const & shores, std::vector<Link> const & row) {
		for (int i = 0; i + 1 < (int)row.size(); i++) {
			Shore const & a = shores[row[i].Of];
			Shore const & b = shores[row[i + 1].Of];
			int const side = Side_Of_Link(a, row[i], false);
			Offset const out = Way_Cell(a, row[i].IsBack ? 0 : SHORES[a.Piece].Count - 1);
			Offset const in = Way_Cell(b, row[i + 1].IsBack ? SHORES[b.Piece].Count - 1 : 0);
			if (Side_Of_Link(b, row[i + 1], true) != Opposite(side) || in.X != out.X + Step(side).X || in.Y != out.Y + Step(side).Y) return false;
		}
		return true;
	};
	Check(is_row_joined(lake, rows[0]), "each piece goes on where the one before it ends");
	std::vector<Shore> parted = lake;
	parted.erase(parted.begin() + 2);
	parted.erase(parted.begin() + 7);
	rows = Rows_Of(parted);
	Check(rows.size() == 2 && rows[0].size() + rows[1].size() == parted.size() && is_row_joined(parted, rows[0]) && is_row_joined(parted, rows[1]), "with two pieces missing it is two rows");
	Check(Rows_Of({}).empty(), "no shore, no row");

	// Straight pieces of two cells are cut in two where a way ends or has steps.
	bool is_halved = true;
	for (int piece = 0; piece < SHORE_PIECES; piece++) {
		if (!Is_Straight(piece) || Is_Single(piece)) continue;
		Shore const whole = {piece, 40, 50};
		std::array<Shore, 2> const halves = Halves_Of(whole);
		for (int half = 0; half < 2; half++) {
			Offset const way = Way_Cell(halves[half], 0);
			is_halved = is_halved && Is_Single(halves[half].Piece) && Inland(halves[half].Piece) == Inland(piece) && way.X == Way_Cell(whole, half).X && way.Y == Way_Cell(whole, half).Y;
		}
	}
	Check(is_halved, "the halves of a straight piece hold its way, with the land on the same side");
	std::vector<Shore> const beach = {{0, 10, 10}, {3, 12, 10}, {1, 13, 10}, {2, 15, 10}, {3, 17, 10}, {0, 18, 10}};
	rows = Rows_Of(beach);
	std::vector<Work> chosen(6, Work::PLAIN);
	chosen[2] = Work::STEPS;
	chosen[4] = Work::BROKEN;
	std::vector<WallPiece> laid = Pieces_Of(beach, rows[0], {0, 0, 5, 0}, chosen);
	bool is_laid = rows.size() == 1 && laid.size() == 9;
	int way_x = 10;
	for (WallPiece const & piece : laid) {
		for (int cell = 0; cell < SHORES[piece.On.Piece].Count; cell++, way_x++) is_laid = is_laid && Way_Cell(piece.On, cell).X == way_x && Way_Cell(piece.On, cell).Y == 10;
	}
	Check(is_laid && way_x == 20, "the pieces of a way cover the shore it takes the place of");
	Check(is_laid && Is_Single(laid.front().On.Piece) && Is_Single(laid.back().On.Piece) && laid[3].Is == Work::STEPS && Is_Single(laid[3].On.Piece) && laid[3].On.X == 13
		&& laid[5].On.Piece == 2 && laid[6].Is == Work::BROKEN, "with one cell at both ends and under the steps, and whole ones between");
	std::reverse(rows[0].begin(), rows[0].end());
	for (Link & link : rows[0]) link.IsBack = !link.IsBack;
	std::reverse(chosen.begin(), chosen.end());
	laid = Pieces_Of(beach, rows[0], {0, 0, 5, 0}, chosen);
	Check(laid.size() == 9 && laid.front().On.X == 19 && laid[1].On.X == 18 && laid.back().On.X == 10 && laid[4].Is == Work::STEPS && laid[4].On.X == 14, "the same from the other end");

	// Where a way may lie.
	Source roll = {4711};
	std::vector<Spot> spots = Row_Of_Singles(60);
	spots[20].IsFree = false;
	for (int i = 30; i < 45; i++) spots[i].IsSqueezed = true;
	spots[33].IsStraight = false;
	spots[50].IsTied = true;
	std::vector<Stretch> stretches;
	Add_Stretches(stretches, 7, spots, roll);
	bool is_right = !stretches.empty();
	Stretch best = {0, 0, 0, -1};
	for (Stretch const & stretch : stretches) {
		int const pieces = stretch.To - stretch.From + 1;
		is_right = is_right && stretch.Row == 7 && pieces >= WAY_LEAST && pieces <= WAY_MOST && (stretch.To < 20 || stretch.From > 20) && stretch.From != 33 && stretch.To != 33 && stretch.To < 60
			&& stretch.From != 50 && stretch.To != 49;
		if (stretch.Score > best.Score) best = stretch;
	}
	Check(is_right, "a way is 8 to 45 pieces long, from one straight piece to another, over free shore");
	Check(best.From >= 27 && best.To <= 48, "the best one lies between the mountain and the water");
	stretches.clear();
	Add_Stretches(stretches, 0, Row_Of_Singles(7), roll);
	Check(stretches.empty(), "no way on seven pieces");

	bool is_path = true;
	int roads = 0;
	for (int i = 0; i < 400; i++) {
		is_path = is_path && Choose_Coast_Kind(13, roll) == Kind::PATH;
		roads += Choose_Coast_Kind(14, roll) == Kind::NARROW ? 1 : 0;
	}
	Check(is_path && roads > 180 && roads < 300, "a short way is a path, of the longer ones more than half are roads");

	// Steps and fallen walls.
	bool is_apart = true;
	int steps = 0;
	int broken = 0;
	for (int i = 0; i < 200; i++) {
		std::vector<Work> const works = Choose_Works(std::vector<bool>(30, true), roll);
		int last = -WORKS_APART;
		is_apart = is_apart && works.size() == 30 && works[0] == Work::PLAIN && works[1] == Work::PLAIN && works[28] == Work::PLAIN && works[29] == Work::PLAIN;
		for (int k = 0; k < 30; k++) {
			if (works[k] == Work::PLAIN) continue;
			is_apart = is_apart && k - last >= WORKS_APART;
			last = k;
			(works[k] == Work::STEPS ? steps : broken)++;
		}
	}
	Check(is_apart, "never two of them within six pieces, nor one at an end");
	Check(steps > 380 && steps < 560 && broken > 230 && broken < 400, "about one straight piece in ten has steps, one in fifteen has fallen");
	std::vector<Work> const none = Choose_Works(std::vector<bool>(30, false), roll);
	Check(std::count(none.begin(), none.end(), Work::PLAIN) == 30, "none without a piece for them");

	Check(!Is_Shortcut(100, 80) && Is_Shortcut(100, 79) && !Is_Shortcut(0, 0) && !Is_Shortcut(-1, -1) && !Is_Shortcut(100, 100), "a way saves a fifth at most");
	Check(Ways_For_Coast(0) == 1 && Ways_For_Coast(99) == 1 && Ways_For_Coast(100) == 2 && Ways_For_Coast(499) == 3 && Ways_For_Coast(5000) == 4, "one to four ways by the length of the coast");
	Check(Roads_For_Map(60, 60) == 1 && Roads_For_Map(90, 90) == 2 && Roads_For_Map(300, 300) == 3, "one to three roads by the size of the map");

	// Walls on half cliffs.
	bool is_wall = true;
	for (int edge = 0; edge < SIDES; edge++) {
		int const along = edge == NORTH || edge == SOUTH ? WEST : NORTH;
		is_wall = is_wall && Edge_Of(Single_Of(edge)) == edge && Is_Rim(Single_Of(edge), 0) && !Is_Rim(Single_Of(edge), 1) && Wall_End(edge, along) + 1 == Wall_End(edge, Opposite(along))
			&& Plain_Piece(HalfCliff::FURTHER_RETAINING_WALLS, Wall_End(edge, along)).Set == PlainSet::HALF_CLIFF;
	}
	Check(is_wall && Wall_End(SOUTH, WEST) == 40 && Wall_End(EAST, SOUTH) == 43 && Wall_End(NORTH, EAST) == 45 && Wall_End(WEST, NORTH) == 46, "each straight edge has a piece of one cell and two ends");
	Check(Wall_Work(SOUTH, Work::STEPS) == 48 && Wall_Work(EAST, Work::STEPS) == 49 && Wall_Work(SOUTH, Work::BROKEN) == 50 && Wall_Work(EAST, Work::BROKEN) == 51 && Wall_Work(NORTH, Work::STEPS) == RMGRoads::NO_PIECE,
		"stairs and fallen walls only where the face is in sight");
	Check(Is_Rim(4, 1) && !Is_Rim(4, 2) && Is_Rim(14, 2) && !Is_Rim(14, 3) && !Is_Rim(12, 0) && Is_Rim(8, 0) && !Is_Rim(8, 1) && Is_Rim(23, 1) && Is_Rim(35, 1), "the rim and the stones at its foot");

	std::vector<Arc> arcs = Arcs_Of(Rim_Of("ssSSSSSsss"));
	Check(arcs.size() == 1 && arcs[0].From == 2 && arcs[0].To == 6, "a wall where a road runs by for five cells");
	Check(Arcs_Of(Rim_Of("ssSSSSsss")).empty(), "none for four");
	arcs = Arcs_Of(Rim_Of("CSSSssSSSCsssEE"));
	Check(arcs.size() == 1 && arcs[0].From == 1 && arcs[0].To == 8, "it goes on over a gap of two cells, and never ends at a corner");
	arcs = Arcs_Of(Rim_Of("SSSSCCEEEEsssNNNNNN"));
	Check(arcs.size() == 2 && arcs[0].From == 0 && arcs[0].To == 9 && arcs[1].From == 13 && arcs[1].To == 18, "round a corner it is one wall, behind a wider gap another");
	Check(Cells_Held(Rim_Of("SSSSCCEEEEsssNNNNNN")) == 16 && Cells_Held(Rim_Of("ssSSSSsss")) == 0, "the cells that walls hold");
	std::vector<Arc> parts = Parts_Of(Rim_Of("nnnnnncsssssceeeeec"));
	Check(parts.size() == 1 && parts[0].From == 0 && parts[0].To == 18 && Faces_In(Rim_Of("nnnnnncsssssceeeeec"), parts[0]) == 10, "a road follows all of a short rim");
	parts = Parts_Of(std::vector<RimSpot>(30, RimSpot{SOUTH, false}));
	Check(parts.size() == 4 && parts[1].From == 4 && parts[1].To == 23 && parts[3].From == 10 && parts[3].To == 29, "and parts of a long one, from its one end to the other");
	Check(Parts_Of(Rim_Of("sssssss")).empty(), "a rim of seven cells is too short");

	std::printf("%s\n", Failures == 0 ? "all ok" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
