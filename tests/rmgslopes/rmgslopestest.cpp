/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator's rock slopes: which parts of a cliff become one, with whole pieces and an end on each
// side, and that their feet close no way and keep a symmetric map one.

#include "rmgslopes.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace RMGSlopes;
using RMGSymmetry::Mode;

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

int const WIDTH = 60;
int const HEIGHT = 60;
int const TOP = 20;				// the first and the last row of the high ground
int const BOTTOM = 39;

void Put(Ground & ground, int x, int y, Stock set, int piece)
{
	Shape const & shape = SHAPES[piece];
	for (int sub = 0; sub < shape.Width * shape.Height; sub++) {
		if (!Is_High(piece, sub) && !Is_Low(piece, sub)) continue;
		Spot & spot = ground.At(x + sub % shape.Width, y + sub / shape.Width);
		spot.Set = set;
		spot.Piece = piece;
		spot.Sub = sub;
		spot.IsOpen = false;
		spot.IsFree = false;
		spot.IsClosed = true;
	}
}

// High ground right across the map, with straight pieces of one and two cells along its two sides.
Ground Bank(Stock set, Mode mode)
{
	Ground ground;
	ground.Set_Size(WIDTH, HEIGHT);
	ground.Symmetry = mode;
	ground.Sum = WIDTH - 1;
	for (int y = 0; y < HEIGHT; y++) {
		for (int x = 0; x < WIDTH; x++) {
			Spot & spot = ground.At(x, y);
			spot.Height = y >= TOP && y <= BOTTOM ? Levels_Of(set) : 0;
			spot.IsOpen = true;
			spot.IsFree = true;
		}
	}
	for (int x = 0; x < WIDTH; x += 3) {
		Put(ground, x, BOTTOM, set, 4 + x / 3 % 3);
		if (x % 6 == 0) Put(ground, x + 1, BOTTOM, set, 7);			// over the second half of the piece before
		Put(ground, x + 2, BOTTOM, set, 7);
		Put(ground, x, TOP, set, 25);
		Put(ground, x + 1, TOP, set, 22 + x / 3 % 3);
	}
	// The game closes the ground behind a cliff, two cells of it behind a full one.
	for (int x = 0; x < WIDTH; x++) {
		for (int behind = 1; behind <= (set == Stock::FULL ? 2 : 1); behind++) {
			Spot & spot = ground.At(x, TOP - behind);
			spot.IsOpen = false;
			spot.IsFree = false;
			spot.IsClosed = true;
		}
	}
	return ground;
}

int Further(Stock set)
{
	return set == Stock::FULL ? HalfCliff::FURTHER_SLOPES : HalfCliff::FURTHER_HALF_SLOPES;
}

int Plain(LaidCell const & cell)
{
	return cell.IsSlope ? HalfCliff::Plain_Piece(Further(cell.Set), cell.Piece).Piece : cell.Piece;
}

// Each laid cell keeps the kind of rock it was, and the pieces it belongs to are all there, but for halves that were halves before.
bool Is_Sound(Ground const & before, std::vector<LaidCell> const & laid)
{
	for (LaidCell const & cell : laid) {
		Spot const & was = before.At(cell.X, cell.Y);
		int const piece = Plain(cell);
		if (was.Set != cell.Set || Is_High(was.Piece, was.Sub) != Is_High(piece, cell.Sub) || Is_Low(was.Piece, was.Sub) != Is_Low(piece, cell.Sub)) return false;
		Shape const & shape = SHAPES[piece];
		int found = 0;
		int wanted = 0;
		for (int sub = 0; sub < shape.Width * shape.Height; sub++) {
			if (!Is_High(piece, sub) && !Is_Low(piece, sub)) continue;
			int const x = cell.X - cell.Sub % shape.Width + sub % shape.Width;
			int const y = cell.Y - cell.Sub / shape.Width + sub / shape.Width;
			Spot const & part = before.At(x, y);
			if (piece == was.Piece && cell.Sub == was.Sub && (part.Piece != was.Piece || part.Sub != sub)) continue;
			wanted++;
			for (LaidCell const & other : laid) {
				found += other.X == x && other.Y == y
					&& other.Piece == cell.Piece && other.IsSlope == cell.IsSlope && other.Sub == sub ? 1 : 0;
			}
		}
		if (found != wanted) return false;
	}
	return true;
}

// Along a row of rim cells: every slope has an end on both sides, the right one, and enough cells.
bool Are_Runs_Whole(std::vector<LaidCell> const & laid, int row, int edge)
{
	std::vector<int> piece(WIDTH + 1, -1);
	for (LaidCell const & cell : laid) {
		if (cell.Y == row && cell.IsSlope) piece[cell.X] = cell.Piece;
	}
	for (int x = 0; x < WIDTH; x++) {
		if (piece[x] < 0) continue;
		int last = x;
		while (piece[last + 1] >= 0) last++;
		if (last - x + 1 < RUN_LEAST || piece[x] != End_Piece(edge, EAST) || piece[last] != End_Piece(edge, WEST)) return false;
		for (int between = x + 1; between < last; between++) {
			if (piece[between] >= HalfCliff::SLOPE_ENDS) return false;
		}
		for (int beyond = last + 1; beyond <= last + RUNS_APART && beyond < WIDTH; beyond++) {
			if (piece[beyond] >= 0) return false;
		}
		x = last;
	}
	return true;
}

bool Is_Symmetric(Ground const & ground, std::vector<LaidCell> const & laid)
{
	std::vector<unsigned char> is_slope(ground.Spots.size());
	for (LaidCell const & cell : laid) {
		if (cell.IsSlope && Is_High(Plain(cell), cell.Sub)) is_slope[(std::size_t)ground.Index(cell.X, cell.Y)] = 1;
	}
	for (int y = 0; y < ground.Height; y++) {
		for (int x = 0; x < ground.Width; x++) {
			for (int copy = 1; copy < ground.Copies(); copy++) {
				RMGSymmetry::Point const at = ground.Copy_Of(x, y, copy);
				if (is_slope[(std::size_t)ground.Index(x, y)] != is_slope[(std::size_t)ground.Index(at.X, at.Y)]) return false;
			}
		}
	}
	return true;
}

}


int main()
{
	// Pieces.
	bool is_shaped = true;
	for (int piece = 0; piece < PIECES; piece++) {
		is_shaped = is_shaped && (SHAPES[piece].High & SHAPES[piece].Low) == 0 && (SHAPES[piece].High | SHAPES[piece].Low) < (1u << SHAPES[piece].Width * SHAPES[piece].Height);
	}
	Check(is_shaped, "no cell of a piece is both rim and foot, and none lies outside it");
	bool is_straight = true;
	for (int side = 0; side < SIDES; side++) {
		int const single = Single_Of(side);
		is_straight = is_straight && Edge_Of(single) == side && SHAPES[single].Width * SHAPES[single].Height == (side == SOUTH || side == EAST ? 2 : 1);
		for (int const towards : {(side + 1) % SIDES, (side + 3) % SIDES}) {
			for (int const further : {HalfCliff::FURTHER_SLOPES, HalfCliff::FURTHER_HALF_SLOPES}) {
				is_straight = is_straight && HalfCliff::Plain_Piece(further, End_Piece(side, towards)).Piece == single;
			}
		}
	}
	Check(is_straight, "an end stands for the straight piece of one cell on its side");
	Check(End_Piece(SOUTH, WEST) == 40 && End_Piece(SOUTH, EAST) == 41 && End_Piece(EAST, NORTH) == 42 && End_Piece(EAST, SOUTH) == 43
		&& End_Piece(NORTH, WEST) == 44 && End_Piece(NORTH, EAST) == 45 && End_Piece(WEST, NORTH) == 46 && End_Piece(WEST, SOUTH) == 47, "the ends in the order of the set");
	Check(Foot_Piece(Stock::FULL, Bit(NORTH), Bit(EAST)) == 1 && Foot_Piece(Stock::FULL, Bit(WEST), 0) == 7 && Foot_Piece(Stock::HALF, Bit(NORTH) | Bit(WEST), Bit(SOUTH)) == 22
		&& Foot_Piece(Stock::FULL, 0, Bit(EAST)) == -1 && Foot_Piece(Stock::FULL, Bit(NORTH), Bit(SOUTH)) == -1, "the feet in the order of the set");
	Check(Long_Foot(Stock::FULL, true, 0) == 24 && Long_Foot(Stock::FULL, false, 1) == 27 && Long_Foot(Stock::HALF, true, 1) == 29 && Long_Foot(Stock::HALF, false, 1) == FOOT_COUNT - 1, "the long feet behind them");

	// Slopes on a bank.
	bool is_sound = true;
	bool is_whole = true;
	bool is_symmetric = true;
	bool is_share = true;
	bool is_repeated = true;
	bool is_open = true;
	bool is_foot_right = true;
	bool is_foot_symmetric = true;
	int runs = 0;
	int feet_laid = 0;
	int half_mirrored = 0;
	for (int seed = 1; seed <= 24; seed++) {
		Stock const set = seed % 2 == 0 ? Stock::FULL : Stock::HALF;
		Mode const mode = seed % 4 < 2 ? Mode::None : Mode::Rot180;
		Ground const before = Bank(set, mode);
		Ground ground = before;
		std::vector<LaidCell> laid;
		Source source = {(std::uint32_t)seed * 7919u};
		Count const count = Lay_Slopes(ground, set, laid, source);
		runs += count.Runs;
		is_sound = is_sound && Is_Sound(before, laid);
		is_whole = is_whole && Are_Runs_Whole(laid, BOTTOM, SOUTH) && Are_Runs_Whole(laid, TOP, NORTH);
		is_symmetric = is_symmetric && Is_Symmetric(ground, laid);
		is_share = is_share && count.All == 2 * WIDTH && count.Faces > 0 && count.Faces * 100 <= count.All * SHARE && count.Runs % ground.Copies() == 0;

		std::vector<Foot> const feet = Lay_Feet(ground, set, source);
		feet_laid += (int)feet.size();
		if (set == Stock::HALF && mode != Mode::None) half_mirrored += (int)feet.size();
		std::vector<int> closed;
		for (Foot const & foot : feet) {
			int const cell = before.Index(foot.X, foot.Y);
			closed.push_back(cell);
			is_foot_right = is_foot_right && foot.Y == BOTTOM + 2 && before.At(foot.X, foot.Y).IsFree && ground.At(foot.X, foot.Y - 1).Slope == set && foot.Piece >= 0 && foot.Piece < FOOT_COUNT;
			for (int copy = 1; copy < ground.Copies(); copy++) {
				RMGSymmetry::Point const at = ground.Copy_Of(foot.X, foot.Y, copy);
				is_foot_symmetric = is_foot_symmetric && before.At(at.X, at.Y).IsClosed;
			}
		}
		is_open = is_open && Is_Way_Left(before, closed);

		Ground again = before;
		std::vector<LaidCell> laid_again;
		Source source_again = {(std::uint32_t)seed * 7919u};
		Lay_Slopes(again, set, laid_again, source_again);
		is_repeated = is_repeated && laid_again.size() == laid.size() && Lay_Feet(again, set, source_again).size() == feet.size() && source.State == source_again.State;
	}
	Check(runs > 24 && is_sound, "a slope lies cell for cell on the cliff, in whole pieces");
	Check(is_whole, "with an end on both sides, long enough, and plain cliff before the next one");
	Check(is_share, "no more of a cliff than its share");
	Check(is_symmetric, "a turned map has the same slopes on both sides");
	Check(feet_laid > 0 && is_foot_right, "a foot lies on free ground at the low rock of a slope");
	Check(is_foot_symmetric && half_mirrored == 0, "on a turned map only where the other side is closed anyway: not behind half cliffs");
	Check(is_open, "feet close no way");
	Check(is_repeated, "the same numbers give the same slopes");

	// Things a slope keeps off.
	Ground kept = Bank(Stock::FULL, Mode::None);
	for (int x = 0; x < WIDTH; x += 5) {
		kept.At(x, BOTTOM + 2).IsKept = true;
		kept.At(x, TOP - 1).IsKept = true;
	}
	std::vector<LaidCell> laid;
	Source source = {11u};
	Lay_Slopes(kept, Stock::FULL, laid, source);
	Check(laid.empty(), "no slope where something that stays lies beside every fifth cell");

	// A plateau's corner: the line goes round it, and what is laid there stays whole.
	bool is_cape = true;
	bool is_kept_clear = true;
	int capes = 0;
	for (int seed = 1; seed <= 12; seed++) {
		int const edge = 30;
		Ground corner;
		corner.Set_Size(WIDTH, HEIGHT);
		for (int y = 0; y < HEIGHT; y++) {
			for (int x = 0; x < WIDTH; x++) {
				Spot & spot = corner.At(x, y);
				spot.Height = x <= edge && y <= edge ? 4 : 0;
				spot.IsOpen = true;
				spot.IsFree = true;
			}
		}
		for (int at = 0; at < edge; at++) {
			Put(corner, at, edge, Stock::FULL, 7);
			Put(corner, edge, at, Stock::FULL, 17);
		}
		Put(corner, edge, edge, Stock::FULL, 8);
		Put(corner, edge + 1, edge + 1, Stock::FULL, 11);
		Lines const lines(corner, Stock::FULL);
		is_cape = is_cape && lines.Faces.size() == (std::size_t)2 * edge + 2 && lines.Lasts[0] == 2 * edge + 1;
		Ground const before = corner;
		std::vector<LaidCell> rock;
		Source other = {(std::uint32_t)seed * 104729u};
		Lay_Slopes(corner, Stock::FULL, rock, other);
		is_cape = is_cape && !rock.empty() && Is_Sound(before, rock);
		int round = 0;
		for (LaidCell const & cell : rock) round += (cell.X == edge && cell.Y == edge) || (cell.X == edge + 1 && cell.Y == edge + 1) ? 1 : 0;
		is_cape = is_cape && (round == 0 || round == 2);
		capes += round / 2;

		// Something that stays right before the corner touches no more than the rock in the corner itself.
		Ground guarded = before;
		guarded.At(edge + 2, edge + 2).IsKept = true;
		std::vector<LaidCell> beside;
		Source third = {(std::uint32_t)seed * 104729u};
		Lay_Slopes(guarded, Stock::FULL, beside, third);
		for (LaidCell const & cell : beside) is_kept_clear = is_kept_clear && !(cell.IsSlope && guarded.Is_Near_Kept(cell.X, cell.Y));
	}
	Check(is_cape && capes > 0, "round a corner a slope takes the rock before it too");
	Check(is_kept_clear, "and that rock keeps off what stays as well");

	// A cliff of another kind goes on in the line, as one by the sea does: no slope ends beside it.
	bool is_behind = true;
	int beside_others = 0;
	for (int seed = 1; seed <= 12; seed++) {
		Ground mixed = Bank(Stock::FULL, Mode::None);
		auto is_other = [](int x) { return x % 20 < 3; };
		for (int x = 0; x < WIDTH; x++) {
			if (!is_other(x)) continue;
			for (int const y : {TOP, BOTTOM, BOTTOM + 1}) {
				mixed.At(x, y).Set = Stock::NONE;
				mixed.At(x, y).Piece = -1;
			}
		}
		std::vector<LaidCell> rock;
		Source other = {(std::uint32_t)seed * 15485863u};
		Lay_Slopes(mixed, Stock::FULL, rock, other);
		beside_others += (int)rock.size();
		for (LaidCell const & cell : rock) {
			if (cell.IsSlope && cell.Piece >= HalfCliff::SLOPE_ENDS) is_behind = is_behind && cell.X > 0 && cell.X < WIDTH - 1 && !is_other(cell.X - 1) && !is_other(cell.X + 1);
		}
	}
	Check(is_behind && beside_others > 0, "behind each end the same cliff goes on");

	// A plateau with cliff all round: its line has no beginning, and plain cliff stays between any two slopes.
	int const low = 20;
	int const high = 33;
	Ground plateau;
	plateau.Set_Size(WIDTH, HEIGHT);
	for (int y = 0; y < HEIGHT; y++) {
		for (int x = 0; x < WIDTH; x++) {
			Spot & spot = plateau.At(x, y);
			spot.Height = x >= low && x <= high && y >= low && y <= high ? 4 : 0;
			spot.IsOpen = true;
			spot.IsFree = true;
		}
	}
	for (int at = low + 1; at < high; at++) {
		Put(plateau, at, low, Stock::FULL, 25);
		Put(plateau, low, at, Stock::FULL, 37);
		Put(plateau, at, high, Stock::FULL, 7);
		Put(plateau, high, at, Stock::FULL, 17);
	}
	Put(plateau, low, low, Stock::FULL, 28);
	Put(plateau, high, low, Stock::FULL, 28);
	Put(plateau, high + 1, low, Stock::FULL, 11);
	Put(plateau, low, high, Stock::FULL, 28);
	Put(plateau, low, high + 1, Stock::FULL, 11);
	Put(plateau, high, high, Stock::FULL, 8);
	Put(plateau, high + 1, high + 1, Stock::FULL, 11);
	bool is_apart = true;
	int round_runs = 0;
	for (int seed = 1; seed <= 24; seed++) {
		Ground hill = plateau;
		Lines const lines(hill, Stock::FULL);
		int const count = (int)lines.Faces.size();
		is_apart = is_apart && count == 4 * (high - low + 1) && lines.Next(count - 1) == 0 && lines.Previous(0) == count - 1;

		std::vector<LaidCell> rock;
		Source other = {(std::uint32_t)seed * 32452843u};
		round_runs += Lay_Slopes(hill, Stock::FULL, rock, other).Runs;
		std::vector<unsigned char> is_slope(hill.Spots.size());
		for (LaidCell const & cell : rock) {
			if (cell.IsSlope) is_slope[(std::size_t)hill.Index(cell.X, cell.Y)] = 1;
		}
		auto is_on = [&](int face) { return is_slope[(std::size_t)hill.Index(lines.Faces[face].X, lines.Faces[face].Y)] != 0; };
		for (int face = 0; face < count && is_apart; face++) {
			if (!is_on(face) || is_on(lines.Next(face))) continue;
			for (int away = 1, beyond = face; away <= RUNS_APART; away++) {
				beyond = lines.Next(beyond);
				is_apart = is_apart && !is_on(beyond);
			}
		}
	}
	Check(is_apart && round_runs > 24, "round a whole plateau plain cliff stays between two slopes as well");
	// The same at the place where the count of that line begins: the second slope would end three cells before the first, then four.
	int runs_beside[2];
	for (int which = 0; which < 2; which++) {
		Ground hill = plateau;
		std::vector<LaidCell> rock;
		int calls = 0;
		auto choice = [&](int lo, int hi) {
			int const call = calls++;
			return lo != 0 ? RUN_LEAST : call == 2 ? hi - 5 - which : 0;
		};
		runs_beside[which] = Lay_Slopes(hill, Stock::FULL, rock, choice).Runs;
	}
	Check(runs_beside[0] == 1 && runs_beside[1] == 2, "and where its line begins and ends");

	// Ways.
	Ground pass;
	pass.Set_Size(20, 20);
	for (int x = 0; x < 20; x++) pass.At(x, 10).IsOpen = true;
	for (int y = 0; y < 20; y++) pass.At(10, y).IsOpen = true;
	Check(!Is_Way_Left(pass, {pass.Index(10, 10)}) && !Is_Way_Left(pass, {pass.Index(5, 10)}), "the only way through may not be closed");
	pass.At(9, 9).IsOpen = pass.At(9, 10).IsOpen = pass.At(9, 11).IsOpen = true;
	pass.At(11, 9).IsOpen = pass.At(11, 10).IsOpen = pass.At(11, 11).IsOpen = true;
	Check(Is_Way_Left(pass, {pass.Index(10, 10)}) && Is_Way_Left(pass, {}), "a cell with a way round it may");
	pass.At(9, 10).IsOpen = pass.At(11, 10).IsOpen = false;
	Check(!Is_Way_Left(pass, {pass.Index(10, 10)}), "a step across a corner is no way round");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
