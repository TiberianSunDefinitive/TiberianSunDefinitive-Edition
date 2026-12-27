/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator's stepped escarpments: every corner of one fits its neighbours and the ground round it, all of
// it is closed, no way is lost past it, and a symmetric map stays one.

#include "rmgsteps.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace RMGSteps;
using RMGSlopes::Is_High;
using RMGSlopes::Is_Low;
using RMGSlopes::Levels_Of;
using RMGSlopes::Shape;
using RMGSlopes::SHAPES;
using RMGSlopes::Single_Of;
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

int const WIDTH = 100;
int const HEIGHT = 80;
int const EDGE = 60;			// the corner of the high ground on a cape

void Put(Ground & ground, int x, int y, Stock set, int piece)
{
	Shape const & shape = SHAPES[piece];
	for (int sub = 0; sub < shape.Width * shape.Height; sub++) {
		if (!Is_High(piece, sub) && !Is_Low(piece, sub)) continue;
		int const px = x + sub % shape.Width;
		int const py = y + sub / shape.Width;
		if (!ground.Is_Inside(px, py)) continue;
		Spot & spot = ground.At(px, py);
		spot.Set = set;
		spot.Piece = piece;
		spot.Sub = sub;
		spot.IsOpen = false;
		spot.IsFree = false;
		spot.IsSoft = false;
		spot.IsClosed = true;
	}
}

void Open_All(Ground & ground, Mode mode)
{
	ground.Set_Size(WIDTH, HEIGHT);
	ground.Symmetry = mode;
	for (Spot & spot : ground.Spots) spot.IsOpen = spot.IsFree = spot.IsSoft = true;
}

// High ground right across the map between two rows. is_rough: gentle swells before it.
Ground Bank(Stock set, Mode mode, bool is_rough)
{
	Ground ground;
	Open_All(ground, mode);
	ground.Set_Size(HEIGHT, HEIGHT);
	ground.Sum = HEIGHT - 1;
	int const top = 30;
	int const bottom = HEIGHT - 1 - top;
	for (int y = 0; y < HEIGHT; y++) {
		for (int x = 0; x < HEIGHT; x++) {
			Spot & spot = ground.At(x, y);
			spot.IsOpen = spot.IsFree = spot.IsSoft = true;
			spot.Height = y >= top && y <= bottom ? 1 + Levels_Of(set) : 1;
		}
	}
	for (int x = 0; x < HEIGHT; x += 2) {
		Put(ground, x, bottom, set, 4 + x / 2 % 3);
		Put(ground, x, top, set, 22 + x / 2 % 3);
	}
	for (int x = 0; x < HEIGHT; x++) {
		for (int behind = 1; behind <= (set == Stock::FULL ? 2 : 1); behind++) ground.At(x, top - behind).IsOpen = false;
	}
	if (is_rough) {
		// A swell of one level, four cells wide with its slopes, comes near the foot here and there.
		for (int x = 6; x + 8 < HEIGHT; x += 21) {
			for (int copy = 0; copy < 2; copy++) {
				std::vector<int> corners((HEIGHT + 1) * (HEIGHT + 1), 0);
				for (int cy = bottom + 5; cy <= bottom + 8; cy++) {
					for (int cx = x; cx <= x + 6; cx++) corners[copy == 0 ? cy * (HEIGHT + 1) + cx : (HEIGHT - cy) * (HEIGHT + 1) + HEIGHT - cx] = 1;
				}
				for (int y = 0; y < HEIGHT; y++) {
					for (int cx = 0; cx < HEIGHT; cx++) {
						std::array<int, 4> levels;
						for (int n = 0; n < 4; n++) levels[n] = corners[(y + CORNERS[n].Y) * (HEIGHT + 1) + cx + CORNERS[n].X];
						int const lowest = std::min(std::min(levels[0], levels[1]), std::min(levels[2], levels[3]));
						for (int & level : levels) level -= lowest;
						if (lowest == 0 && Ramp_Of(levels) == 0) continue;
						ground.At(cx, y).Height += lowest;
						ground.At(cx, y).Ramp = Ramp_Of(levels);
						ground.At(cx, y).IsFree = false;
					}
				}
			}
		}
	}
	return ground;
}

// High ground in one corner of the map, which falls to the south and to the east.
Ground Cape(Stock set)
{
	Ground ground;
	Open_All(ground, Mode::None);
	for (int y = 0; y < HEIGHT; y++) {
		for (int x = 0; x < WIDTH; x++) ground.At(x, y).Height = x <= EDGE && y <= EDGE ? Levels_Of(set) : 0;
	}
	for (int at = 0; at < EDGE; at++) {
		Put(ground, at, EDGE, set, 7);
		Put(ground, EDGE, at, set, 17);
	}
	Put(ground, EDGE, EDGE, set, 8);
	Put(ground, EDGE + 1, EDGE + 1, set, 11);
	return ground;
}

// A square hill in the middle of a map with four equal quarters. Its four sides are copies of each other.
Ground Hill(Stock set)
{
	Ground ground;
	Open_All(ground, Mode::FourWay);
	ground.Set_Size(HEIGHT, HEIGHT);
	ground.Sum = HEIGHT - 1;
	int const first = 22;
	int const last = HEIGHT - 1 - first;
	int const hidden = set == Stock::FULL ? 2 : 1;			// rows behind the hill the cliff closes
	for (int y = 0; y < HEIGHT; y++) {
		for (int x = 0; x < HEIGHT; x++) {
			Spot & spot = ground.At(x, y);
			bool const is_high = x >= first && x <= last && y >= first && y <= last;
			spot.Height = is_high ? Levels_Of(set) : 0;
			spot.IsFree = spot.IsSoft = true;
			spot.IsOpen = is_high || x < first - hidden || y < first - hidden || x > last || y > last;
		}
	}
	for (int at = first + 1; at < last; at++) {
		Put(ground, at, first, set, Single_Of(NORTH));
		Put(ground, first, at, set, Single_Of(WEST));
		Put(ground, at, last, set, Single_Of(SOUTH));
		Put(ground, last, at, set, Single_Of(EAST));
	}
	Put(ground, first, first, set, 28);
	Put(ground, last, first, set, 21);
	Put(ground, first, last, set, 1);
	Put(ground, last, last, set, 8);
	Put(ground, last + 1, last + 1, set, 11);
	return ground;
}

// A hill with its corners cut off: four straight sides and four that run from corner to corner.
Ground Octagon(Stock set, Mode mode)
{
	Ground ground;
	Open_All(ground, mode);
	ground.Set_Size(HEIGHT, HEIGHT);
	ground.Sum = HEIGHT - 1;
	auto is_high = [](int x, int y) {
		int const dx = std::abs(2 * x + 1 - HEIGHT);			// in half cells from the middle
		int const dy = std::abs(2 * y + 1 - HEIGHT);
		return dx <= 39 && dy <= 39 && dx + dy <= 52;
	};
	for (int y = 0; y < HEIGHT; y++) {
		for (int x = 0; x < HEIGHT; x++) {
			Spot & spot = ground.At(x, y);
			spot.Height = is_high(x, y) ? 1 + Levels_Of(set) : 1;
			spot.IsFree = spot.IsSoft = spot.IsOpen = true;
			for (int behind = 1; !is_high(x, y) && behind <= (set == Stock::FULL ? 2 : 1); behind++) spot.IsOpen = spot.IsOpen && !is_high(x + behind, y + behind);
		}
	}
	for (int y = 0; y < HEIGHT; y++) {
		for (int x = 0; x < HEIGHT; x++) {
			if (!is_high(x, y)) continue;
			bool const south = !is_high(x, y + 1);
			bool const east = !is_high(x + 1, y);
			bool const north = !is_high(x, y - 1);
			bool const west = !is_high(x - 1, y);
			if (south && east) {
				Put(ground, x, y, set, 8);
			} else if (south) {
				Put(ground, x, y, set, west ? 1 : 7);
			} else if (east) {
				Put(ground, x, y, set, north ? 21 : 17);
			} else if (north) {
				Put(ground, x, y, set, west ? 28 : 25);
			} else if (west) {
				Put(ground, x, y, set, 37);
			} else if (!is_high(x + 1, y - 1)) {
				Put(ground, x, y, set, 39);
			} else if (!is_high(x - 1, y + 1)) {
				Put(ground, x, y, set, 38);
			}
		}
	}
	return ground;
}

// Single cells before the cliff that stay as they are, open or not, though nothing keeps a band off them: a large tree, a wreck.
void Strew(Ground & ground, std::uint32_t seed)
{
	Source source = {seed};
	for (int n = 0; n < 60; n++) {
		int const x = source(0, ground.Width - 1);
		int const y = source(0, ground.Height - 1);
		bool const is_open = source(0, 1) != 0;
		if (ground.At(x, y).Set != Stock::NONE) continue;
		for (int copy = 0; copy < ground.Copies(); copy++) {
			RMGSymmetry::Point const at = ground.Copy_Of(x, y, copy);
			Spot & spot = ground.At(at.X, at.Y);
			if (spot.Set != Stock::NONE) continue;
			spot.IsSoft = spot.IsFree = false;
			spot.IsOpen = spot.IsOpen && is_open;
		}
	}
}

// The heights at the corners of a laid cell of ground; false for rock with a wall, high cells and the cells of the rim in an end piece.
bool Corners_Of(LaidCell const & cell, std::array<int, 4> & corners)
{
	int ramp = 0;
	if (cell.Is == Rock::HALF_CLIFF || cell.Is == Rock::CLIFF) {
		if (!Is_Low(cell.Piece, cell.Sub)) return false;
	} else if (cell.Is == Rock::STEP && cell.Piece < HalfCliff::STEP_SHAPES) {
		ramp = cell.Piece + 1;
	} else if (cell.Is == Rock::STEP && cell.Piece >= HalfCliff::STEP_DIAGONAL_ENDS) {
		ramp = DIAGONAL_RAMPS[(cell.Piece - HalfCliff::STEP_DIAGONAL_ENDS) % 6];
	} else if (cell.Is == Rock::STEP) {
		int const kind = (cell.Piece - HalfCliff::STEP_ENDS) % 4;
		int const place = kind < 2 ? cell.Sub - END : cell.Sub / 2;
		if (kind < 2 ? cell.Sub < END : cell.Sub % 2 == 0) return false;
		ramp = END_RAMPS[kind][place];
	}
	for (int n = 0; n < 4; n++) corners[(std::size_t)n] = cell.Height + RampCorners::Levels[ramp][n];
	return true;
}

// With SHOW set in the environment the bands are drawn: capital E an end, H and # rock with a wall, digits shelves, letters steps, by height.
void Show(Ground const & ground, std::vector<LaidCell> const & laid, RMGSteps::Count const & count)
{
	if (std::getenv("SHOW") == nullptr) return;
	std::printf("%d of %d of %d, %d bands\n", count.Faces, count.Room, count.All, count.Bands);
	std::vector<std::vector<char>> picture((std::size_t)ground.Height, std::vector<char>((std::size_t)ground.Width, ' '));
	for (LaidCell const & cell : laid) {
		bool const is_step = cell.Is == Rock::STEP && cell.Piece < HalfCliff::STEP_SHAPES;
		picture[(std::size_t)cell.Y][(std::size_t)cell.X] = (char)(cell.Is == Rock::SHELF ? '0' + cell.Height : is_step ? 'a' + cell.Height : cell.Is == Rock::STEP ? 'E' : cell.Is == Rock::CLIFF ? '#' : 'H');
	}
	for (std::vector<char> const & row : picture) std::printf("%.*s\n", (int)row.size(), row.data());
}

struct Look
{
	bool IsFitting = true;		// the corners
	bool IsOwn = true;			// only soft ground and rock of the line, each cell once
	bool IsWayLeft = true;
	bool IsBetweenCliff = true;
	bool IsWhole = true;		// pieces of several cells
	int Widest = 0;
	int Open = 0;				// bands with a stretch that has no face
	int Turns = 0;				// bands round the corner of a cape
	unsigned Diagonal = 0;		// by a bit for each piece: the diagonal ends that were laid
};

// The open ground that hangs together, over a corner too, but not between two closed cells of which one is of a band.
std::vector<int> Parts_Of(Ground const & ground, std::vector<unsigned char> const & is_taken)
{
	std::vector<int> part(ground.Spots.size(), 0);
	int parts = 0;
	for (int first = 0; first < (int)part.size(); first++) {
		if (part[(std::size_t)first] != 0 || !ground.Spots[(std::size_t)first].IsOpen || is_taken[(std::size_t)first] != 0) continue;
		std::vector<int> waiting(1, first);
		part[(std::size_t)first] = ++parts;
		for (std::size_t i = 0; i < waiting.size(); i++) {
			for (int around = 0; around < 9; around++) {
				int const own_x = waiting[i] % ground.Width;
				int const own_y = waiting[i] / ground.Width;
				int const x = own_x + around % 3 - 1;
				int const y = own_y + around / 3 - 1;
				if (!ground.Is_Inside(x, y)) continue;
				std::size_t const beside[2] = {(std::size_t)ground.Index(x, own_y), (std::size_t)ground.Index(own_x, y)};
				auto is_shut = [&](std::size_t cell) { return !ground.Spots[cell].IsOpen || is_taken[cell] != 0; };
				if (x != own_x && y != own_y && is_shut(beside[0]) && is_shut(beside[1]) && (is_taken[beside[0]] != 0 || is_taken[beside[1]] != 0)) continue;
				int const next = ground.Index(x, y);
				if (part[(std::size_t)next] != 0 || !ground.Spots[(std::size_t)next].IsOpen || is_taken[(std::size_t)next] != 0) continue;
				if (std::abs(ground.Spots[(std::size_t)next].Height - ground.Spots[(std::size_t)waiting[i]].Height) > 1) continue;
				part[(std::size_t)next] = parts;
				waiting.push_back(next);
			}
		}
	}
	return part;
}

// Can a unit go from one cell to the other by the sides of the cells alone?
bool Is_Joined_By_Sides(Ground const & ground, int from, int to)
{
	std::vector<unsigned char> is_seen(ground.Spots.size(), 0);
	std::vector<int> waiting(1, from);
	is_seen[(std::size_t)from] = 1;
	for (std::size_t i = 0; i < waiting.size(); i++) {
		for (int side = 0; side < SIDES; side++) {
			int const x = waiting[i] % ground.Width + Step(side).X;
			int const y = waiting[i] / ground.Width + Step(side).Y;
			if (!ground.Is_Inside(x, y)) continue;
			int const next = ground.Index(x, y);
			if (is_seen[(std::size_t)next] != 0 || !ground.Spots[(std::size_t)next].IsOpen) continue;
			if (std::abs(ground.Spots[(std::size_t)next].Height - ground.Spots[(std::size_t)waiting[i]].Height) > 1) continue;
			is_seen[(std::size_t)next] = 1;
			waiting.push_back(next);
		}
	}
	return(is_seen[(std::size_t)to] != 0);
}

void Look_At(Ground const & before, Ground const & after, std::vector<LaidCell> const & laid, Stock set, Look & look)
{
	int const width = before.Width;
	std::vector<unsigned char> is_taken(before.Spots.size(), 0);
	std::vector<LaidCell> ends;
	std::vector<int> heights((std::size_t)(width + 1) * (before.Height + 1), INT_MIN);
	// In a diagonal end the ground lies a level lower at the place between both faces than the rim on either side.
	std::vector<unsigned char> is_wall(heights.size(), 0);
	for (LaidCell const & cell : laid) {
		if (cell.Is != Rock::STEP || cell.Piece < HalfCliff::STEP_DIAGONAL_ENDS) continue;
		constexpr int BETWEEN[3] = {0, 3, 1};
		Offset const & corner = CORNERS[BETWEEN[(cell.Piece - HalfCliff::STEP_DIAGONAL_ENDS) % 6 / 2]];
		is_wall[(std::size_t)((cell.Y + corner.Y) * (width + 1) + cell.X + corner.X)] = 1;
	}
	// Where both faces are turned from the viewer it has no piece: one cell of the rim is of the band, the other plain.
	for (int y = 1; y < before.Height; y++) {
		for (int x = 1; x < width; x++) {
			auto is_rim = [&](int cx, int cy) { return before.At(cx, cy).Set == set && Is_High(before.At(cx, cy).Piece, before.At(cx, cy).Sub); };
			if (before.At(x - 1, y - 1).Height < before.At(x, y).Height && is_rim(x, y - 1) && is_rim(x - 1, y) && after.At(x, y - 1).IsBand != after.At(x - 1, y).IsBand) is_wall[(std::size_t)(y * (width + 1) + x)] = 1;
		}
	}
	auto fits = [&](int x, int y, std::array<int, 4> const & corners) {
		Spot const & was = before.At(x, y);
		bool const is_rim = was.Set == set && Is_High(was.Piece, was.Sub);
		for (int n = 0; n < 4; n++) {
			if (is_rim && is_wall[(std::size_t)((y + CORNERS[n].Y) * (width + 1) + x + CORNERS[n].X)] != 0) continue;
			int & height = heights[(std::size_t)((y + CORNERS[n].Y) * (width + 1) + x + CORNERS[n].X)];
			if (height == INT_MIN) height = corners[(std::size_t)n];
			look.IsFitting = look.IsFitting && height == corners[(std::size_t)n];
		}
	};
	for (LaidCell const & cell : laid) {
		std::size_t const at = (std::size_t)before.Index(cell.X, cell.Y);
		look.IsOwn = look.IsOwn && is_taken[at] == 0 && (before.Spots[at].IsSoft || before.Spots[at].Set == set) && !before.Spots[at].IsFirm && after.Spots[at].IsClosed
			&& !after.Spots[at].IsOpen && !after.Spots[at].IsSoft;
		// A piece of the plain cliff that was cut in two is laid anew, but is none of the band.
		bool const is_plain = cell.Is == Rock::CLIFF || (cell.Is == Rock::HALF_CLIFF && set == Stock::HALF);
		is_taken[at] = is_plain ? 2 : 1;
		std::array<int, 4> corners;
		if (Corners_Of(cell, corners)) fits(cell.X, cell.Y, corners);
		if (cell.Is == Rock::STEP && cell.Piece >= HalfCliff::STEP_ENDS) ends.push_back(cell);
		if (cell.Is == Rock::SHELF && cell.Sub == 0) {
			for (int sub = 1; sub < SHELF_WIDTHS[cell.Piece] * SHELF_HEIGHTS[cell.Piece]; sub++) {
				LaidCell const & other = (&cell)[sub];
				look.IsWhole = look.IsWhole && other.Is == Rock::SHELF && other.Piece == cell.Piece && other.Sub == sub && other.Height == cell.Height
					&& other.X == cell.X + sub % SHELF_WIDTHS[cell.Piece] && other.Y == cell.Y + sub / SHELF_WIDTHS[cell.Piece];
			}
		}
	}
	for (int y = 0; y < before.Height; y++) {
		for (int x = 0; x < width; x++) {
			Spot const & spot = before.At(x, y);
			bool is_beside = false;
			for (int around = 0; around < 9; around++) {			// over a corner as well
				int const bx = x + around % 3 - 1;
				int const by = y + around / 3 - 1;
				is_beside = is_beside || (before.Is_Inside(bx, by) && is_taken[(std::size_t)before.Index(bx, by)] != 0);
			}
			if (!is_beside || is_taken[(std::size_t)before.Index(x, y)] != 0 || (spot.Set != Stock::NONE && !Is_Low(spot.Piece, spot.Sub))) continue;
			if (spot.Height >= Levels_Of(set)) continue;			// the high ground beside a wall
			std::array<int, 4> corners;
			for (int n = 0; n < 4; n++) corners[(std::size_t)n] = spot.Height + RampCorners::Levels[spot.Ramp][n];
			fits(x, y, corners);
		}
	}
	for (LaidCell const & end : ends) {
		if (end.Piece >= HalfCliff::STEP_DIAGONAL_ENDS) {
			// The cell of the rim on the side away from the band keeps its plain piece, the one on the other side does not.
			constexpr Offset PLAIN[6] = {{-1, 0}, {0, -1}, {0, 1}, {-1, 0}, {0, -1}, {1, 0}};
			int const kind = (end.Piece - HalfCliff::STEP_DIAGONAL_ENDS) % 6;
			Offset const & plain = PLAIN[kind];
			Offset const & rock = PLAIN[kind ^ 1];
			look.IsBetweenCliff = look.IsBetweenCliff && after.At(end.X + plain.X, end.Y + plain.Y).Set == set && !after.At(end.X + plain.X, end.Y + plain.Y).IsBand
				&& after.At(end.X + rock.X, end.Y + rock.Y).IsBand && before.At(end.X, end.Y).Set == set && Is_Low(before.At(end.X, end.Y).Piece, before.At(end.X, end.Y).Sub)
				&& (end.Piece - HalfCliff::STEP_DIAGONAL_ENDS < 6) == (set == Stock::FULL);
			look.Diagonal |= 1u << (end.Piece - HalfCliff::STEP_DIAGONAL_ENDS);
			continue;
		}
		// On the side away from the band. Ends of the half kind in a full band stand between its own parts.
		if (set == Stock::FULL && end.Piece >= HalfCliff::STEP_ENDS + 4) continue;
		bool const is_along_x = (end.Piece - HalfCliff::STEP_ENDS) % 4 < 2;
		int const away = (end.Piece - HalfCliff::STEP_ENDS) % 2 == 0 ? 1 : -1;
		int x = end.X;
		int y = end.Y;
		while (before.Is_Inside(x, y) && is_taken[(std::size_t)before.Index(x, y)] == 1) (is_along_x ? x : y) += away;
		look.IsBetweenCliff = look.IsBetweenCliff && before.Is_Inside(x, y) && before.At(x, y).Set == set;
	}
	std::vector<int> const parts[2] = {Parts_Of(before, std::vector<unsigned char>(before.Spots.size(), 0)), Parts_Of(before, is_taken)};
	std::vector<int> goes_on(before.Spots.size() + 1, 0);
	for (std::size_t cell = 0; cell < is_taken.size(); cell++) {
		if (parts[1][cell] == 0) continue;
		int & now = goes_on[(std::size_t)parts[0][cell]];
		look.IsWayLeft = look.IsWayLeft && (now == 0 || now == parts[1][cell]);
		now = parts[1][cell];
	}
}

}


int main()
{
	// Pieces.
	bool is_ramp = true;
	for (int ramp = 0; ramp < RampCorners::COUNT; ramp++) {
		std::array<int, 4> corners;
		for (int n = 0; n < 4; n++) corners[(std::size_t)n] = RampCorners::Levels[ramp][n];
		int const found = Ramp_Of(corners);
		is_ramp = is_ramp && found >= 0 && found <= ramp;
		for (int n = 0; n < 4 && found >= 0; n++) is_ramp = is_ramp && RampCorners::Levels[found][n] == corners[(std::size_t)n];
	}
	bool is_all = true;
	for (int number = 0; number < 81; number++) {
		// Any four corners of which two on a side are a level apart at most.
		std::array<int, 4> corners = {number % 3, number / 3 % 3, number / 9 % 3, number / 27};
		int const lowest = std::min(std::min(corners[0], corners[1]), std::min(corners[2], corners[3]));
		bool is_field = lowest == 0;
		for (int n = 0; n < 4; n++) is_field = is_field && std::abs(corners[(std::size_t)n] - corners[(std::size_t)((n + 1) % 4)]) <= 1;
		is_all = is_all && (!is_field || Ramp_Of(corners) >= 0);
	}
	Check(is_ramp && is_all, "there is a ramp for every cell whose corners are a level apart at most");
	Check(End_Piece(false, SOUTH, WEST) == 20 && End_Piece(false, SOUTH, EAST) == 21 && End_Piece(false, EAST, NORTH) == 22 && End_Piece(false, EAST, SOUTH) == 23
		&& End_Piece(true, SOUTH, WEST) == 24 && End_Piece(true, EAST, SOUTH) == HalfCliff::STEP_SET_COUNT - 1, "the ends in the order of the set");
	unsigned numbers = 0;
	bool is_falling = true;
	for (int number = 0; number < 12; number++) {
		int const first = number % 6 < 2 ? SOUTH : number % 6 < 4 ? EAST : WEST;
		int const piece = Diagonal_Piece(number >= 6, first, number % 2 != 0) - HalfCliff::STEP_DIAGONAL_ENDS;
		if (piece >= 0 && piece < 12) numbers |= 1u << piece;
		// Two levels between the tips on the line of the cliff, and the two others in the middle.
		unsigned char const (&levels)[RampCorners::CORNERS] = RampCorners::Levels[DIAGONAL_RAMPS[number % 6]];
		int const line = first == SOUTH ? 1 : 0;
		is_falling = is_falling && std::abs(levels[line] - levels[line + 2]) == 2 && levels[1 - line] == 1 && levels[3 - line] == 1;
	}
	Check(numbers == 0xFFF && is_falling && HalfCliff::STEP_DIAGONAL_ENDS + 12 == HalfCliff::STEP_FULL_COUNT, "twelve diagonal ends, each with a number and a fall along the cliff of its own");

	Look look;
	bool is_symmetric = true;
	bool is_repeated = true;
	bool is_share = true;
	bool is_laid[2] = {};
	int bands = 0;
	int none = 0;
	int rough = 0;
	for (int seed = 1; seed <= 48; seed++) {
		Stock const set = seed % 2 == 0 ? Stock::FULL : Stock::HALF;
		Mode const mode = seed % 4 < 2 ? Mode::None : Mode::Rot180;
		bool const is_cape = seed % 3 == 0 && mode == Mode::None;
		bool const is_rough = seed % 8 >= 4;
		Ground const before = is_cape ? Cape(set) : Bank(set, mode, is_rough);
		Ground ground = before;
		std::vector<LaidCell> laid;
		Source source = {(std::uint32_t)seed * 7919u};
		RMGSteps::Count const count = Lay_Bands(ground, set, laid, source);
		bands += count.Bands;
		none += count.Bands == 0 ? 1 : 0;
		if (is_rough && !is_cape) rough += count.Bands;
		is_laid[set == Stock::FULL ? 1 : 0] |= count.Bands > 0;
		is_share = is_share && count.Faces <= count.Room * SHARE / 100 + 2 * RUN_LEAST && count.Bands % ground.Copies() == 0;
		Look_At(before, ground, laid, set, look);
		for (int y = 0; mode != Mode::None && y < ground.Height; y++) {
			for (int x = 0; x < ground.Width; x++) {
				RMGSymmetry::Point const at = ground.Copy_Of(x, y, 1);
				Spot const & spot = ground.At(x, y);
				Spot const & copy = ground.At(at.X, at.Y);
				if (before.At(x, y).Height >= Levels_Of(set)) continue;			// the rim
				// Rock at the foot lies on one side alone, and a copy may begin a cell before or behind.
				bool is_there = !spot.IsBand || copy.IsBand || copy.Set != Stock::NONE;
				for (int away = -1; away <= 1; away += 2) is_there = is_there || ground.At(at.X + away, at.Y).IsBand || ground.At(at.X, at.Y + away).IsBand;
				is_symmetric = is_symmetric && is_there;
			}
		}
		if (seed <= 6) Show(ground, laid, count);

		Ground again = before;
		std::vector<LaidCell> laid_again;
		Source source_again = {(std::uint32_t)seed * 7919u};
		Lay_Bands(again, set, laid_again, source_again);
		is_repeated = is_repeated && laid_again.size() == laid.size() && source.State == source_again.State;
	}
	std::printf("%d bands on 48 grounds, %d without one, %d on rough ground\n", bands, none, rough);
	Check(is_laid[0] && is_laid[1] && bands > 48 && rough > 0, "bands before full cliffs and before half cliffs, on level and on uneven ground");
	Check(look.IsFitting, "every corner of a band fits its neighbours and the ground round it");
	Check(look.IsOwn, "it takes soft ground and its own rock alone, each cell once, and closes them all");
	Check(look.IsWhole, "shelves of several cells lie whole");
	Check(look.IsWayLeft, "open ground that hung together still does");
	Check(look.IsBetweenCliff, "plain cliff goes on behind the ends");
	Check(is_share, "no more of a cliff than its share");
	Check(is_symmetric, "a turned map has the same bands on both sides");
	Check(is_repeated, "the same numbers give the same bands");

	// A hill with four equal sides, and ground with single cells no band may take.
	Look look_strewn;
	int hill_bands = 0;
	int strewn_bands = 0;
	bool has_copies = true;
	// Each copy may begin two cells before or behind the first one, and behind the hill the steps go round the end of the band.
	int const COPY_MOST = 6;
	int farthest = 0;
	for (int seed = 1; seed <= 24; seed++) {
		Stock const set = seed % 2 == 0 ? Stock::FULL : Stock::HALF;
		bool const is_hill = seed % 4 < 2;
		Ground before = is_hill ? Hill(set) : Bank(set, seed % 8 < 4 ? Mode::None : Mode::Rot180, false);
		if (seed > 4) Strew(before, (std::uint32_t)seed * 31337u);
		Ground ground = before;
		std::vector<LaidCell> laid;
		Source source = {(std::uint32_t)seed * 15485863u};
		RMGSteps::Count const count = Lay_Bands(ground, set, laid, source);
		(is_hill ? hill_bands : strewn_bands) += count.Bands;
		has_copies = has_copies && count.Bands % ground.Copies() == 0;
		Look_At(before, ground, laid, set, look_strewn);
		if (seed <= 4) Show(ground, laid, count);
		for (LaidCell const & cell : laid) {
			for (int copy = 1; copy < ground.Copies(); copy++) {
				RMGSymmetry::Point const at = ground.Copy_Of(cell.X, cell.Y, copy);
				int away = 0;
				for (bool is_there = false; !is_there && away <= COPY_MOST; away += is_there ? 0 : 1) {
					for (int around = 0; around < (2 * away + 1) * (2 * away + 1) && !is_there; around++) {
						int const x = at.X + around % (2 * away + 1) - away;
						int const y = at.Y + around / (2 * away + 1) - away;
						is_there = ground.Is_Inside(x, y) && ground.At(x, y).IsBand;
					}
				}
				farthest = std::max(farthest, away);
			}
		}
	}
	std::printf("%d bands on hills with four sides, %d on strewn ground, a copy %d cells away at most\n", hill_bands, strewn_bands, farthest);
	Check(hill_bands >= 8 && strewn_bands >= 8 && has_copies && farthest <= COPY_MOST, "bands on all four sides of a map with four quarters, or on none");
	Check(look_strewn.IsFitting && look_strewn.IsOwn && look_strewn.IsWhole, "they fit there too, also beside single cells that stay as they are");
	Check(look_strewn.IsWayLeft && look_strewn.IsBetweenCliff, "and leave the ways and the plain cliff at their ends");

	// Cliffs that run from corner to corner, on maps of all kinds, with pieces for diagonal ends and without them.
	Look diagonal;
	int diagonal_bands[2] = {};
	int diagonal_faces[2] = {};
	bool is_even = true;
	bool is_known = true;
	for (int seed = 1; seed <= 72; seed++) {
		Stock const set = seed % 2 == 0 ? Stock::FULL : Stock::HALF;
		Mode const mode = seed % 6 < 2 ? Mode::None : seed % 6 < 4 ? Mode::Rot180 : Mode::FourWay;
		Ground before = Octagon(set, mode);
		if (seed % 5 == 0) Strew(before, (std::uint32_t)seed * 7717u);
		for (int without = 0; without < 2; without++) {
			Ground ground = before;
			std::vector<LaidCell> laid;
			Source source = {(std::uint32_t)seed * 32452843u};
			RMGSteps::Count const count = Lay_Bands(ground, set, laid, source, without != 0 ? STRAIGHT_TAILS : ALL_TAILS);
			diagonal_bands[without] += count.Bands;
			diagonal_faces[without] += count.Faces;
			is_even = is_even && count.Bands % ground.Copies() == 0;
			for (LaidCell const & cell : laid) is_known = is_known && (without == 0 || cell.Is != Rock::STEP || cell.Piece < HalfCliff::STEP_SET_COUNT);
			Look_At(before, ground, laid, set, diagonal);
			if (without == 0 && seed <= 6) Show(ground, laid, count);
		}
	}
	std::printf("%d bands of %d cells on octagons, %d of %d with straight ends alone; ends used %03x\n", diagonal_bands[0], diagonal_faces[0], diagonal_bands[1], diagonal_faces[1], diagonal.Diagonal);
	Check(diagonal.Diagonal == 0xFFF && diagonal_bands[1] > 0 && diagonal_faces[0] > diagonal_faces[1], "every diagonal end is used, and bands do without them where they are not there");
	Check(is_known && is_even, "then none of them is laid; on a symmetric map each band has its copies");
	Check(diagonal.IsFitting && diagonal.IsOwn && diagonal.IsWhole, "a band between diagonal ends fits its neighbours, the ground and the plain cliff");
	Check(diagonal.IsWayLeft && diagonal.IsBetweenCliff, "and leaves the ways and the plain cliff beside each end");

	// A short cliff: the ground before it rises to the top of the cliff at both sides, and its line ends there.
	Look ends;
	int at_ends = 0;
	for (int seed = 1; seed <= 24; seed++) {
		Stock const set = seed % 2 == 0 ? Stock::FULL : Stock::HALF;
		int const bottom = HEIGHT - 31;
		Ground before = Bank(set, Mode::None, false);
		for (int y = bottom; y < HEIGHT; y++) {
			for (int x = 0; x < HEIGHT; x++) {
				if (x >= 30 && x < 38 + seed % 4) continue;
				before.At(x, y).Set = Stock::NONE;
				before.At(x, y).Height = 1 + Levels_Of(set);
			}
		}
		Ground ground = before;
		std::vector<LaidCell> short_one;
		Source source_short = {(std::uint32_t)seed * 104729u};
		at_ends += Lay_Bands(ground, set, short_one, source_short).Bands;
		Look_At(before, ground, short_one, set, ends);
	}
	std::printf("%d bands on short cliffs\n", at_ends);
	Check(at_ends > 0 && ends.IsBetweenCliff, "also where the cliff is hardly longer than the band");

	// Things a band keeps off.
	Ground kept = Bank(Stock::FULL, Mode::None, false);
	for (int x = 0; x < HEIGHT; x += 7) kept.At(x, 53).IsFirm = true;
	Keep_Off(kept);
	std::vector<LaidCell> laid;
	Source source = {11u};
	Lay_Bands(kept, Stock::FULL, laid, source);
	Check(laid.empty(), "no band where something that stays lies before every seventh cell");

	Ground narrow = Bank(Stock::FULL, Mode::None, false);
	for (int x = 0; x < HEIGHT; x++) {
		// The lane opens at both ends, where no band has room.
		bool const is_lane = x >= 14 && x < HEIGHT - 14;
		narrow.At(x, 53).IsFirm = !is_lane;
		for (int y = 56; is_lane && y < HEIGHT; y++) {
			narrow.At(x, y).IsOpen = narrow.At(x, y).IsSoft = false;
			narrow.At(x, y).IsClosed = true;
		}
	}
	Keep_Off(narrow);
	RMGSteps::Count const lane = Lay_Bands(narrow, Stock::FULL, laid, source);
	Show(narrow, laid, lane);
	Check(laid.empty(), "nor in a lane of five cells before the cliff");

	// Walls of old rock run up to the cliff and leave a lane two cells wide. Beside it two rocks touch at a corner: a slit that was there before.
	int by_walls = 0;
	int shut = 0;
	for (int seed = 1; seed <= 40; seed++) {
		Stock const set = seed % 2 == 0 ? Stock::FULL : Stock::HALF;
		Ground ground = Bank(set, Mode::None, false);
		int const end = HEIGHT - 31 + (set == Stock::FULL ? 4 : 3);			// the first row behind the lane
		int const walls[2] = {20 + seed % 7, 50 + seed % 5};
		for (int const wall : walls) {
			for (int y = end; y < HEIGHT; y++) {
				Spot & rock = y == end ? ground.At(wall - 1, y) : ground.At(wall, y);
				rock.IsOpen = rock.IsSoft = rock.IsFree = false;
				rock.IsClosed = true;
			}
		}
		std::vector<LaidCell> by_wall;
		Source source_wall = {(std::uint32_t)seed * 49979687u};
		by_walls += Lay_Bands(ground, set, by_wall, source_wall).Bands;
		int const row = HEIGHT - 5;
		for (int const wall : walls) shut += Is_Joined_By_Sides(ground, ground.Index(wall - 5, row), ground.Index(wall + 5, row)) ? 0 : 1;
	}
	std::printf("%d bands beside walls with a lane, %d of 80 lanes shut but for a slit\n", by_walls, shut);
	Check(by_walls > 0 && shut == 0, "nor where nothing but a slit between two old rocks would be left of a lane");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
