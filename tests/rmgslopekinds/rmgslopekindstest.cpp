/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks what the generator makes its slopes of, its landslides and the trees on the forest slopes.

#include "rmgslides.h"
#include "rmgslopes.h"
#include "rmgslopetrees.h"
#include "rmgsteps.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace RMGSlopes;
using HalfCliff::FURTHER_FOREST;
using RMGSymmetry::Mode;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-96s %s\n", what, condition ? "ok" : "FAILED");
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

int const SIZE = 80;
int const TOP = 28;				// the first and the last row of the high ground
int const BOTTOM = 51;
unsigned const ALL_KINDS = Kind_Bit(SlopeKind::ROCK) | Kind_Bit(SlopeKind::GRAVEL) | Kind_Bit(SlopeKind::PALE_GRAVEL) | Kind_Bit(SlopeKind::FOREST) | Kind_Bit(SlopeKind::GROWTH);
unsigned const FOREST_ALONE = Kind_Bit(SlopeKind::FOREST);

void Put(Ground & ground, int x, int y, Stock set, int piece, int sub)
{
	Spot & spot = ground.At(x, y);
	spot.Set = set;
	spot.Piece = piece;
	spot.Sub = sub;
	spot.IsOpen = spot.IsFree = spot.IsSoft = false;
	spot.IsClosed = true;
}

// High ground right across the map. On its lower side pairs of cells take turns with single ones. Turned: it falls to the east and west.
Ground Bank(Stock set, Mode mode, bool is_turned = false)
{
	Ground ground;
	ground.Set_Size(SIZE, SIZE);
	ground.Symmetry = mode;
	ground.Sum = SIZE - 1;
	for (int across = 0; across < SIZE; across++) {
		for (int along = 0; along < SIZE; along++) {
			Spot & spot = is_turned ? ground.At(across, along) : ground.At(along, across);
			spot.Height = across >= TOP && across <= BOTTOM ? Levels_Of(set) : 0;
			spot.IsOpen = spot.IsFree = spot.IsSoft = true;
		}
	}
	for (int along = 0; along < SIZE; along++) {
		bool const is_pair = along % 5 < 2 && along + 1 < SIZE;
		if (is_turned) {
			Put(ground, BOTTOM, along, set, is_pair ? 14 : 17, is_pair ? along % 5 * 2 : 0);
			Put(ground, BOTTOM + 1, along, set, is_pair ? 14 : 17, is_pair ? along % 5 * 2 + 1 : 1);
			Put(ground, TOP, along, set, 37, 0);
		} else {
			Put(ground, along, BOTTOM, set, is_pair ? 4 : 7, is_pair ? along % 5 : 0);
			Put(ground, along, BOTTOM + 1, set, is_pair ? 4 : 7, is_pair ? along % 5 + 2 : 1);
			Put(ground, along, TOP, set, 25, 0);
		}
		for (int behind = 1; behind <= (set == Stock::FULL ? 2 : 1); behind++) {
			Spot & spot = is_turned ? ground.At(TOP - behind, along) : ground.At(along, TOP - behind);
			spot.IsOpen = spot.IsFree = false;
			spot.IsClosed = true;
		}
	}
	return ground;
}

// Landslides as they are drawn, a full and a half one to the south and to the east; # rock, o open.
SlidePiece Slide(bool is_east, int number)
{
	static char const * const ROWS[4][HalfCliff::SLIDE_ROWS] = {
		{"..o##o..", "########", "########", "########", "o######o", "..o##o.."},
		{".o#o..", "######", "######", "######", "oo###o", "...oo."},
		{"..o##o..", "########", "########", "########", ".######o", "..o###.."},
		{".o##o.", "######", "######", "######", "o####o", "..oo.."}
	};
	SlidePiece piece;
	piece.IsEast = is_east;
	piece.Piece = number;
	for (int row = 0; row < HalfCliff::SLIDE_ROWS; row++) {
		for (int along = 0; along < piece.Length(); along++) {
			char const cell = ROWS[(is_east ? 2 : 0) + number % 2][row][along];
			piece.Cells[(std::size_t)piece.Slot(along, row)] = cell == '#' ? SlideCell::ROCK : cell == 'o' ? SlideCell::OPEN : SlideCell::NONE;
		}
	}
	return piece;
}

int Form_Of(int x, int y) { return (x * 7 + y * 13) % TREE_FORMS; }

bool Is_Low_Or_None(int number) { return number == 0 || Is_In(LOW_TREES, number); }

}


int main()
{
	// Kinds.
	auto is_most = [](SlopeKind kind, Surroundings const & round) {
		for (int other = 1; other < HalfCliff::SLOPE_KINDS; other++) {
			if (static_cast<SlopeKind>(other) != kind && Weight_Of(static_cast<SlopeKind>(other), round) >= Weight_Of(kind, round)) return false;
		}
		return true;
	};
	Check(is_most(SlopeKind::FOREST, {25, 0, 0}) && is_most(SlopeKind::GRAVEL, {0, 0, 0}) && is_most(SlopeKind::PALE_GRAVEL, {2, 10, 15}) && is_most(SlopeKind::GROWTH, {0, 20, 0}),
		"forest in the woods, gravel in the open, pale gravel by the sea, plants on wet ground");
	bool is_weight = Weight_Of(SlopeKind::NONE, {}) == 0;
	for (int trees = 0; trees <= 100; trees += 5) {
		for (int wet = 0; wet <= 100; wet += 5) {
			for (int coast = 0; coast <= 100; coast += 5) {
				int total = 0;
				for (int kind = 1; kind < HalfCliff::SLOPE_KINDS; kind++) {
					int const weight = Weight_Of(static_cast<SlopeKind>(kind), {trees, wet, coast});
					is_weight = is_weight && weight >= 5;
					total += weight;
				}
				is_weight = is_weight && Weight_Of(SlopeKind::ROCK, {trees, wet, coast}) * 5 >= total;
			}
		}
	}
	Check(is_weight, "every kind can come everywhere, and fallen rock keeps a fifth at least");
	int calls = 0;
	auto counted = [&](int lo, int) { calls++; return lo; };
	Check(Draw_Kind(ROCK_ALONE, {}, counted) == SlopeKind::ROCK && Draw_Kind(FOREST_ALONE, {}, counted) == SlopeKind::FOREST && calls == 0, "with one kind nothing is drawn");
	bool is_drawn = true;
	unsigned seen = 0;
	Source draw = {77u};
	for (int i = 0; i < 400; i++) {
		SlopeKind const kind = Draw_Kind(ALL_KINDS & ~Kind_Bit(SlopeKind::GRAVEL), {10, 5, 0}, draw);
		is_drawn = is_drawn && kind != SlopeKind::NONE && kind != SlopeKind::GRAVEL;
		seen |= Kind_Bit(kind);
	}
	Check(is_drawn && seen == (ALL_KINDS & ~Kind_Bit(SlopeKind::GRAVEL)), "only kinds there are, and all of them");

	// Slopes and feet of all kinds.
	bool is_one = true;
	bool is_alike = true;
	bool is_foot_like = true;
	bool is_soft_footed = true;
	bool is_same_rock = true;
	unsigned laid_kinds = 0;
	int feet_laid = 0;
	for (int seed = 1; seed <= 40; seed++) {
		Stock const set = seed % 2 == 0 ? Stock::FULL : Stock::HALF;
		Mode const mode = seed % 4 < 2 ? Mode::None : Mode::Rot180;
		Ground ground = Bank(set, mode);
		std::vector<LaidCell> laid;
		Source source = {(std::uint32_t)seed * 7919u};
		Lay_Slopes(ground, set, laid, source, SHARE_KINDS, false, ALL_KINDS);
		for (LaidCell const & cell : laid) {
			if (!cell.IsSlope) continue;
			laid_kinds |= Kind_Bit(cell.Kind);
			is_one = is_one && ground.At(cell.X, cell.Y).Kind == cell.Kind && ground.At(cell.X, cell.Y).Face == set;
			for (LaidCell const & other : laid) {
				if (other.IsSlope && std::abs(other.X - cell.X) <= 1 && std::abs(other.Y - cell.Y) <= 1) is_one = is_one && other.Kind == cell.Kind;
			}
			if (ground.Copies() > 1 && cell.Y == BOTTOM) {
				RMGSymmetry::Point const at = ground.Copy_Of(cell.X, cell.Y, 1);
				is_alike = is_alike && ground.At(at.X, at.Y).Kind == cell.Kind;
			}
		}
		std::vector<Foot> const feet = Lay_Feet(ground, set, source, ALL_KINDS & ~Kind_Bit(SlopeKind::GROWTH));
		feet_laid += (int)feet.size();
		for (Foot const & foot : feet) {
			is_foot_like = is_foot_like && foot.Kind == ground.At(foot.X, foot.Y - 1).Kind && foot.Kind != SlopeKind::GROWTH && ground.At(foot.X, foot.Y).Kind == foot.Kind && ground.At(foot.X, foot.Y).IsFoot;
		}
		if (mode == Mode::None) {
			for (LaidCell const & cell : laid) {
				if (cell.IsSlope && cell.Y == BOTTOM + 1 && cell.Kind != SlopeKind::ROCK && cell.Kind != SlopeKind::GROWTH) is_soft_footed = is_soft_footed && ground.At(cell.X, cell.Y + 1).IsFoot;
			}
		}

		// With fallen rock alone the numbers drawn are those from before there were kinds.
		Ground plain[2] = {Bank(set, mode), Bank(set, mode)};
		std::vector<LaidCell> rock[2];
		Source sources[2] = {{(std::uint32_t)seed * 104729u}, {(std::uint32_t)seed * 104729u}};
		Lay_Slopes(plain[0], set, rock[0], sources[0]);
		Lay_Slopes(plain[1], set, rock[1], sources[1], SHARE, false, ROCK_ALONE);
		is_same_rock = is_same_rock && rock[0].size() == rock[1].size() && Lay_Feet(plain[0], set, sources[0]).size() == Lay_Feet(plain[1], set, sources[1], ALL_KINDS).size() && sources[0].State == sources[1].State;
	}
	Check(is_one && laid_kinds == ALL_KINDS, "a slope is of one kind from end to end, and all kinds come");
	Check(is_alike, "so are its copies on a turned map");
	Check(feet_laid > 0 && is_foot_like, "a foot is of the kind of its slope, and none where there are none of it");
	Check(is_soft_footed, "gravel and forest always run out in a foot where one can lie");
	Check(is_same_rock, "fallen rock alone is laid as before");

	// Landslides.
	std::vector<SlidePiece> const pieces = {Slide(false, 0), Slide(false, 1), Slide(true, 0), Slide(true, 1)};
	bool is_whole = true;
	for (SlidePiece const & piece : pieces) is_whole = is_whole && piece.Is_Whole();
	SlidePiece holed = pieces[0];
	holed.Cells[(std::size_t)holed.Slot(3, HalfCliff::SLIDE_LOW)] = SlideCell::OPEN;
	Check(is_whole && !holed.Is_Whole(), "a landslide has rock on all of its cliff and its foot");
	bool is_wanted = true;
	int small = 0;
	for (int i = 0; i < 200; i++) {
		int const few = Slides_Wanted(160, draw);
		int const many = Slides_Wanted(400, draw);
		small += few;
		is_wanted = is_wanted && few >= 0 && few <= 1 && many >= 2 && many <= 3;
	}
	Check(is_wanted && small > 60 && small < 180, "one at most on a small map, two or three on a large one");

	int laid_slides[2][2] = {};
	bool is_in_forest = true;
	bool is_ground_right = true;
	bool is_footed = true;
	bool is_way = true;
	bool is_apart = true;
	bool is_clean = true;
	bool is_planted_right = true;
	bool is_like_apart = true;
	bool is_repeated = true;
	bool is_column_free = true;
	int slope_cells = 0;
	int slope_trees = 0;
	int woods = 0;
	for (int seed = 1; seed <= 32; seed++) {
		Stock const set = seed % 2 == 0 ? Stock::FULL : Stock::HALF;
		bool const is_east = seed % 4 < 2;
		Ground const before = Bank(set, Mode::None, is_east);
		std::vector<PlantedTree> trees[2];
		for (int again = 0; again < 2; again++) {
			Ground ground = before;
			for (int cell = 0; cell < (int)ground.Spots.size(); cell += 23) {
				Spot & spot = ground.Spots[(std::size_t)cell];
				if (!spot.IsFree) continue;
				spot.Tree = 7;
				spot.IsFree = spot.IsOpen = false;
			}
			Ground const wooded = ground;
			std::vector<LaidCell> laid;
			std::vector<int> felled;
			Source source = {(std::uint32_t)seed * 15485863u};
			std::vector<LaidSlide> const slides = Lay_Slides(ground, pieces, 2, laid, felled, source);
			std::vector<int> closed;
			int joined = 0;
			for (LaidSlide const & slide : slides) {
				SlidePiece const & piece = pieces[(std::size_t)slide.Which];
				laid_slides[is_east ? 1 : 0][set == Stock::FULL ? 0 : 1]++;
				is_in_forest = is_in_forest && piece.IsEast == is_east && piece.Set() == set;
				auto at = [&](int along, int row) -> Spot const & { return ground.At(slide.X + (is_east ? row : along), slide.Y + (is_east ? along : row)); };
				for (int along = 0; along < piece.Length(); along++) {
					for (int row = 0; row < HalfCliff::SLIDE_ROWS; row++) {
						Spot const & spot = at(along, row);
						is_ground_right = is_ground_right && spot.Height == (row <= HalfCliff::SLIDE_RIM ? Levels_Of(set) : 0);
						if (piece.At(along, row) == SlideCell::NONE) continue;
						is_ground_right = is_ground_right && spot.IsSlide && spot.Tree == 0 && spot.Set == Stock::NONE && (piece.At(along, row) != SlideCell::ROCK || (spot.IsClosed && !spot.IsOpen));
						int const cell = ground.Index(slide.X + (is_east ? row : along), slide.Y + (is_east ? along : row));
						if (piece.At(along, row) == SlideCell::ROCK && wooded.Spots[(std::size_t)cell].IsOpen) closed.push_back(cell);
					}
				}
				for (int const along : {-1, piece.Length()}) {
					Spot const & rim = at(along, HalfCliff::SLIDE_RIM);
					Spot const & low = at(along, HalfCliff::SLIDE_LOW);
					is_in_forest = is_in_forest && Is_Forest(rim) && rim.Slope == Stock::NONE && Is_Forest(low) && low.Slope == set;
					bool const is_joined = piece.At(along < 0 ? 0 : along - 1, HalfCliff::SLIDE_FOOT) != SlideCell::NONE;
					is_footed = is_footed && at(along, HalfCliff::SLIDE_FOOT).IsFixedFoot == is_joined;
					joined += is_joined ? 1 : 0;
					if (!is_joined) continue;
					closed.push_back(ground.Index(slide.X + (is_east ? HalfCliff::SLIDE_FOOT : along), slide.Y + (is_east ? along : HalfCliff::SLIDE_FOOT)));
				}
				for (LaidSlide const & other : slides) {
					is_apart = is_apart && (&other == &slide || std::max(std::abs(other.X - slide.X), std::abs(other.Y - slide.Y)) >= SLIDES_APART);
				}
			}
			is_way = is_way && Is_Way_Left(wooded, closed);

			// The other slopes and the feet afterwards.
			std::vector<LaidCell> const own = laid;
			Lay_Slopes(ground, set, laid, source, SHARE_KINDS, false, FOREST_ALONE);
			for (std::size_t i = own.size(); i < laid.size(); i++) {
				for (LaidCell const & cell : own) {
					is_clean = is_clean && (cell.X != laid[i].X || cell.Y != laid[i].Y);
					if (cell.IsSlope && laid[i].IsSlope) is_clean = is_clean && std::max(std::abs(cell.X - laid[i].X), std::abs(cell.Y - laid[i].Y)) > RUNS_APART;
				}
			}
			std::vector<Foot> const feet = Lay_Feet(ground, set, source, FOREST_ALONE);
			int fixed = 0;
			for (Foot const & foot : feet) {
				Spot const & spot = ground.At(foot.X, foot.Y);
				is_footed = is_footed && !spot.IsSlide;
				if (!spot.IsFixedFoot) continue;
				fixed++;
				// It goes on into the landslide.
				int const kind = foot.Piece < LONG_FEET ? foot.Piece % FOOT_KINDS : -1;
				unsigned towards = 0;
				for (int side = 0; side < SIDES; side++) {
					Spot const & beside = ground.At(foot.X + Step(side).X, foot.Y + Step(side).Y);
					if (beside.IsSlideFoot || beside.IsFoot) towards |= Bit(side);
				}
				if (kind >= 0) is_footed = is_footed && (FEET[kind].Feet & towards) == FEET[kind].Feet && FEET[kind].Feet != 0;
			}
			is_footed = is_footed && fixed == joined;

			// Trees.
			Ground const bare = ground;
			std::uint32_t const salt = (std::uint32_t)seed * 101u;
			unsigned const loaded = 0x03FFFFFEu & ~(1u << 16);
			Stand stand(ground, loaded, salt, Form_Of);
			Plant_Slopes(ground, stand, salt);
			int const on_slopes = (int)stand.Trees.size();
			Plant_Woods(ground, stand, salt);
			trees[again] = stand.Trees;
			std::vector<int> all_woods;
			for (int i = 0; i < (int)stand.Trees.size(); i++) {
				PlantedTree const & tree = stand.Trees[(std::size_t)i];
				if (i >= on_slopes) all_woods.push_back(ground.Index(tree.X, tree.Y));
			}
			if (!all_woods.empty()) {
				is_way = is_way && Is_Way_Left(bare, all_woods) && Are_Lanes_Left(bare, all_woods, WAY_ROOM);
			}
			for (int i = 0; i < (int)stand.Trees.size(); i++) {
				PlantedTree const & tree = stand.Trees[(std::size_t)i];
				Spot const & spot = bare.At(tree.X, tree.Y);
				bool const is_on_slope = i < on_slopes;
				is_planted_right = is_planted_right && spot.Tree == 0 && tree.Number != 16 && Is_Forest(spot) == is_on_slope && (is_on_slope || spot.IsFree);
				if (spot.IsSlide) is_planted_right = is_planted_right && spot.Face == Stock::FULL;
				if (!is_on_slope) is_planted_right = is_planted_right && !Does_Hide(bare, tree.X, tree.Y, false, 1, 3) && !Does_Hide(bare, tree.X, tree.Y, true, 1, 4);
				if (spot.IsFar) is_planted_right = is_planted_right && Is_Low_Or_None(tree.Number);
				is_column_free = is_column_free && !stand.Is_Tree(tree.X + 1, tree.Y + 1) && !stand.Is_Tree(tree.X - 1, tree.Y - 1);
				for (int dy = -2; dy <= 2; dy++) {
					for (int dx = -2; dx <= 2; dx++) is_like_apart = is_like_apart && ((dx == 0 && dy == 0) || ground.Seen(tree.X + dx, tree.Y + dy).Tree != tree.Number);
				}
				if (!is_on_slope) woods++;
			}
			for (Spot const & spot : ground.Spots) {
				if (!Is_Forest(spot) || spot.IsFar) continue;
				slope_cells++;
				slope_trees += spot.Tree != 0 ? 1 : 0;
			}
		}
		is_repeated = is_repeated && trees[0].size() == trees[1].size();
		for (std::size_t i = 0; i < trees[0].size() && is_repeated; i++) {
			is_repeated = trees[0][i].X == trees[1][i].X && trees[0][i].Y == trees[1][i].Y && trees[0][i].Number == trees[1][i].Number;
		}
	}
	std::printf("landslides south %d %d, east %d %d; %d trees on %d cells of slope, %d in the woods\n", laid_slides[0][0], laid_slides[0][1], laid_slides[1][0], laid_slides[1][1], slope_trees, slope_cells, woods);
	Check(laid_slides[0][0] > 0 && laid_slides[0][1] > 0 && laid_slides[1][0] > 0 && laid_slides[1][1] > 0 && is_in_forest, "each landslide lies in a forest slope that falls its way");
	Check(is_ground_right, "on the ground of its cliff, whose heights stay, with no tree on it");
	Check(is_footed, "the feet beside run into it");
	Check(is_way, "neither it nor the woods close a way");
	Check(is_apart && is_clean, "landslides lie far apart, and the next slope keeps away from their own");
	Check(woods > 0 && is_planted_right, "trees stand on the forest slopes and free ground beside, not on a landslide, and hide neither");
	Check(is_column_free && is_like_apart, "no two in one column of the screen, no two alike side by side");
	Check(slope_trees * 100 > slope_cells * 30 && slope_trees * 100 < slope_cells * 60, "about half of a front slope's cells have one");
	Check(is_repeated, "the same numbers give the same trees");

	auto is_none = [&](Ground ground) {
		std::vector<LaidCell> laid;
		std::vector<int> felled;
		Source source = {4711u};
		return Lay_Slides(ground, pieces, 3, laid, felled, source).empty() && laid.empty() && felled.empty();
	};
	Check(is_none(Bank(Stock::FULL, Mode::Rot180)), "none on a symmetric map");
	Ground narrow = Bank(Stock::FULL, Mode::None);
	for (int x = 0; x < SIZE; x++) {
		narrow.At(x, BOTTOM + 7).IsOpen = false;
		// At the edge of the map a lane leads nowhere.
		narrow.At(x, BOTTOM).IsKept = x < 16 || x >= SIZE - 16;
	}
	Check(is_none(narrow), "none where a way five cells wide would become narrower");
	Ground kept = Bank(Stock::FULL, Mode::None);
	for (int x = 0; x < SIZE; x += 6) kept.At(x, BOTTOM + 4).IsKept = true;
	Check(is_none(kept), "none beside something that stays");
	Ground hilly = Bank(Stock::FULL, Mode::None);
	for (int x = 0; x < SIZE; x += 5) hilly.At(x, BOTTOM + 2).Ramp = 3;
	Check(is_none(hilly), "none on a hill");

	// Woods on symmetric maps (Rot180 and FourWay), including narrow ways through the centre.
	bool is_symmetric = true;
	bool is_sym_way = true;
	int mirrored = 0;
	for (Mode const mode : {Mode::Rot180, Mode::FourWay}) {
		for (int seed = 1; seed <= 12; seed++) {
			Ground ground = Bank(seed % 2 == 0 ? Stock::FULL : Stock::HALF, mode);
			std::vector<LaidCell> laid;
			Source source = {(std::uint32_t)seed * 32452843u};
			Lay_Slopes(ground, seed % 2 == 0 ? Stock::FULL : Stock::HALF, laid, source, SHARE_KINDS, false, FOREST_ALONE);
			Stand stand(ground, 0x03FFFFFEu, (std::uint32_t)seed, Form_Of);
			Plant_Slopes(ground, stand, (std::uint32_t)seed);
			Ground const bare = ground;
			std::size_t const on_slopes = stand.Trees.size();
			Plant_Woods(ground, stand, (std::uint32_t)seed);
			std::vector<int> woods_cells;
			for (std::size_t i = on_slopes; i < stand.Trees.size(); i++) {
				woods_cells.push_back(ground.Index(stand.Trees[i].X, stand.Trees[i].Y));
				for (int copy = 1; copy < ground.Copies(); copy++) {
					RMGSymmetry::Point const at = ground.Copy_Of(stand.Trees[i].X, stand.Trees[i].Y, copy);
					is_symmetric = is_symmetric && (stand.Is_Tree(at.X, at.Y) || ground.At(at.X, at.Y).IsClosed);
				}
				mirrored++;
			}
			if (!woods_cells.empty()) {
				is_sym_way = is_sym_way && Is_Way_Left(bare, woods_cells) && Are_Lanes_Left(bare, woods_cells, WAY_ROOM);
			}
		}
	}
	Check(is_symmetric && mirrored > 0, "the woods stand alike on all sides of Rot180 and FourWay maps");
	Check(is_sym_way, "the woods keep 1-, 3- and 5-cell ways open on Rot180 and FourWay maps");

	// Explicit narrow corridors (2, 4 and 6 cells wide) passing right through the map centre with forest slopes nearby.
	bool is_corridor_safe = true;
	for (Mode const mode : {Mode::Rot180, Mode::FourWay}) {
		for (int const width : {2, 4, 6}) {
			int const side = 60;
			int const half = width / 2;
			int const mid = side / 2;
			for (int seed = 1; seed <= 8; seed++) {
				Ground ground;
				ground.Set_Size(side, side);
				ground.Symmetry = mode;
				ground.Sum = side - 1;
				for (int y = 0; y < side; y++) {
					for (int x = 0; x < side; x++) {
						Spot & spot = ground.At(x, y);
						bool const in_corridor = (y >= mid - half && y < mid + half);
						spot.IsOpen = spot.IsFree = in_corridor;
						spot.IsClosed = !in_corridor;
						// Forest slopes within 6 cells of the centre on both sides of the corridor.
						if ((y == mid - half - 3 || y == mid + half + 2) && x >= mid - 5 && x <= mid + 4) {
							spot.Kind = SlopeKind::FOREST;
							spot.Face = Stock::FULL;
							spot.Slope = Stock::FULL;
						}
					}
				}
				Ground const bare = ground;
				Stand stand(ground, 0x03FFFFFEu, (std::uint32_t)seed * 97u, Form_Of);
				Plant_Woods(ground, stand, (std::uint32_t)seed * 97u);
				std::vector<int> placed;
				for (PlantedTree const & tree : stand.Trees) placed.push_back(ground.Index(tree.X, tree.Y));
				if (!placed.empty()) {
					is_corridor_safe = is_corridor_safe && Is_Way_Left(bare, placed) && Are_Lanes_Left(bare, placed, WAY_ROOM);
				}
			}
		}
	}
	Check(is_corridor_safe, "woods never close or narrow 2-, 4- and 6-cell ways through the symmetry centre");

	// An obstacle just outside the WAY_ROOM window border must still count when eroding wide lanes (no phantom bridge).
	bool is_border_real = true;
	for (int const radius : {1, 2}) {
		int const side = 50;
		int const cx = 25;
		int const cy = 25;
		Ground ground;
		ground.Set_Size(side, side);
		// A vertical lane (2*radius+1 wide) running from y = cy - WAY_ROOM down to y = cy + radius + 3, plugged at y = cy - WAY_ROOM - 1.
		for (int y = cy - WAY_ROOM; y <= cy + radius + 3; y++) {
			for (int x = cx - radius; x <= cx + radius; x++) {
				ground.At(x, y).IsOpen = ground.At(x, y).IsFree = true;
			}
		}
		int const win = 2 * WAY_ROOM + 1;
		std::vector<unsigned char> taken((std::size_t)win * win, 0);
		WayWindow const ways{ground, cx - WAY_ROOM, cy - WAY_ROOM, win, win, taken};
		std::vector<unsigned char> const eroded = ways.Open_Cells(radius, false);
		is_border_real = is_border_real && eroded[(std::size_t)WAY_ROOM] == 0;
		is_border_real = is_border_real && !Are_Lanes_Left(ground, {ground.Index(cx, cy)}, WAY_ROOM);
	}
	Check(is_border_real, "wide lane check reads real obstacles outside the window border");

	// A tree standing on an adjoining foot cell or within FOOT_ROOM in front of it does not block a landslide and is felled.
	{
		Ground tree_foot = Bank(Stock::FULL, Mode::None);
		for (int x = 0; x < SIZE; x++) {
			tree_foot.At(x, BOTTOM + 2).Tree = 5;
			tree_foot.At(x, BOTTOM + 2).IsOpen = tree_foot.At(x, BOTTOM + 2).IsFree = false;
			tree_foot.At(x, BOTTOM + 3).Tree = 8;
			tree_foot.At(x, BOTTOM + 3).IsOpen = tree_foot.At(x, BOTTOM + 3).IsFree = false;
		}
		Ground const before_foot = tree_foot;
		std::vector<LaidCell> foot_laid;
		std::vector<int> foot_felled;
		Source foot_src = {9001u};
		std::vector<LaidSlide> const foot_slides = Lay_Slides(tree_foot, {pieces[0]}, 1, foot_laid, foot_felled, foot_src);
		bool is_foot_tree_ok = foot_slides.size() == 1 && !foot_felled.empty();
		int flanked_feet = 0;
		std::vector<int> foot_closed;
		for (LaidSlide const & slide : foot_slides) {
			for (int const along : {-1, pieces[0].Length()}) {
				int const fx = slide.X + along;
				int const fy = slide.Y + HalfCliff::SLIDE_FOOT;
				Spot const & spot = tree_foot.At(fx, fy);
				bool const is_flanked = Is_Forest(tree_foot.At(fx, slide.Y + HalfCliff::SLIDE_LOW));
				is_foot_tree_ok = is_foot_tree_ok && spot.IsFixedFoot == is_flanked;
				if (!is_flanked) continue;
				flanked_feet++;
				is_foot_tree_ok = is_foot_tree_ok && spot.Tree == 0;
				is_foot_tree_ok = is_foot_tree_ok && std::find(foot_felled.begin(), foot_felled.end(), tree_foot.Index(fx, fy)) != foot_felled.end();
				if (before_foot.At(fx, fy).IsOpen) foot_closed.push_back(tree_foot.Index(fx, fy));
			}
		}
		is_foot_tree_ok = is_foot_tree_ok && flanked_feet > 0 && Is_Way_Left(before_foot, foot_closed) && Are_Lanes_Left(before_foot, foot_closed, WAY_ROOM);
		Check(is_foot_tree_ok, "landslides fell ordinary trees standing at their adjoining feet");
	}

	// Regression: exact 8-cell clear cliff (1 cell of IsNearKept margin beyond each end blocks flanks) falls back to (0, 0) without fixed feet.
	{
		Ground tight = Bank(Stock::FULL, Mode::None);
		for (int x = 0; x < SIZE; x++) {
			if (x < 35 || x >= 45) tight.At(x, BOTTOM).IsKept = true;
		}
		for (int x = 35; x <= 44; x++) {
			tight.At(x, BOTTOM).Piece = 7;
			tight.At(x, BOTTOM).Sub = 0;
			tight.At(x, BOTTOM + 1).Piece = 7;
			tight.At(x, BOTTOM + 1).Sub = 1;
		}
		Ground const before_tight = tight;
		std::vector<LaidCell> tight_laid;
		std::vector<int> tight_felled;
		Source tight_src = {12345u};
		std::vector<LaidSlide> const tight_slides = Lay_Slides(tight, {pieces[0]}, 1, tight_laid, tight_felled, tight_src);
		bool ok_tight = tight_slides.size() == 1 && tight_laid.empty();
		std::vector<int> tight_closed;
		for (LaidSlide const & slide : tight_slides) {
			ok_tight = ok_tight && !tight.At(slide.X - 1, slide.Y + HalfCliff::SLIDE_FOOT).IsFixedFoot
				&& !tight.At(slide.X + pieces[0].Length(), slide.Y + HalfCliff::SLIDE_FOOT).IsFixedFoot;
			for (int along = 0; along < pieces[0].Length(); along++) {
				for (int row = 0; row < HalfCliff::SLIDE_ROWS; row++) {
					if (pieces[0].At(along, row) != SlideCell::ROCK) continue;
					int const cell = tight.Index(slide.X + along, slide.Y + row);
					if (before_tight.Spots[(std::size_t)cell].IsOpen) tight_closed.push_back(cell);
				}
			}
		}
		ok_tight = ok_tight && Is_Way_Left(before_tight, tight_closed) && Are_Lanes_Left(before_tight, tight_closed, WAY_ROOM);
		Check(ok_tight, "landslides fit an exact 8-cell cliff via (0,0) fallback without fixed feet");
	}

	// Regression: slides laid before RMGSteps::Keep_Off + Lay_Bands never overlap any stepped escarpment cell.
	{
		Ground mixed = Bank(Stock::FULL, Mode::None);
		std::vector<LaidCell> mixed_laid;
		std::vector<int> mixed_felled;
		Source mixed_src = {24680u};
		std::vector<LaidSlide> const mixed_slides = Lay_Slides(mixed, {pieces[0]}, 2, mixed_laid, mixed_felled, mixed_src);
		std::vector<unsigned char> reserved(mixed.Spots.size(), 0);
		for (LaidSlide const & slide : mixed_slides) {
			for (int along = 0; along < pieces[0].Length(); along++) {
				for (int row = 0; row < HalfCliff::SLIDE_ROWS; row++) {
					if (pieces[0].At(along, row) == SlideCell::NONE) continue;
					int const x = slide.X + along;
					int const y = slide.Y + row;
					mixed.At(x, y).IsFirm = true;
					reserved[(std::size_t)mixed.Index(x, y)] = 1;
				}
			}
		}
		for (LaidCell const & cell : mixed_laid) {
			mixed.At(cell.X, cell.Y).IsFirm = true;
			reserved[(std::size_t)mixed.Index(cell.X, cell.Y)] = 1;
		}
		for (int i = 0; i < (int)mixed.Spots.size(); i++) {
			if (mixed.Spots[(std::size_t)i].IsFixedFoot) {
				mixed.Spots[(std::size_t)i].IsFirm = true;
				reserved[(std::size_t)i] = 1;
			}
		}
		RMGSteps::Keep_Off(mixed);
		std::vector<RMGSteps::LaidCell> steps;
		RMGSteps::Lay_Bands(mixed, Stock::FULL, steps, mixed_src);
		bool ok_no_overlap = !mixed_slides.empty();
		for (RMGSteps::LaidCell const & st : steps) {
			ok_no_overlap = ok_no_overlap && reserved[(std::size_t)mixed.Index(st.X, st.Y)] == 0;
		}
		Check(ok_no_overlap, "stepped escarpments never overlap slides, flanks or fixed feet laid first");
	}

	// The numbers of the tool the look was made with (tools/pnw/wooded_trees.py).
	auto is_about = [](int value, int wanted) { return std::abs(value - wanted) <= 4; };
	Check(Cell_Hash(10, 20, 5) == 11367451 && Cell_Hash(131, 77, 1234567) == 13877687, "the hash of the planting tool");
	Check(is_about(Wave_Noise(105, 205, 34, 5), 16532378) && is_about(Wave_Noise(1315, 775, 34, 1234572), 6345143) && is_about(Wave_Noise(400, 410, 40, 9), 5434322), "and its slow noise");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
