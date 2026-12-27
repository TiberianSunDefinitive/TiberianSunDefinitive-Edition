/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgslopes.h"
#include "rmgwaywindow.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <vector>

// Rules of the random map generator for the landslides: where a hillside of forest has given way.
//
// A landslide is one tile (halfcliff.h). It lies across the middle of a run of forest slope on straight cliff and takes the
// place of the rim and the low rock there; behind the rim and before the foot it closes the ground its mud and trunks lie on.
//
// Whole numbers only, and every choice comes from the caller's roll(min, max), as in rmgslopes.h.

namespace RMGSlopes
{
	enum class SlideCell : unsigned char { NONE, OPEN, ROCK };

	// A piece of the landslide sets as its tile file has it.
	struct SlidePiece
	{
		bool IsEast = false;		// it falls to the east, else to the south
		int Piece = 0;				// counted from 0 in its set
		std::array<SlideCell, HalfCliff::SLIDE_ROWS * 8> Cells{};

		Stock Set(void) const { return(HalfCliff::Slide_Levels(Piece) == 4 ? Stock::FULL : Stock::HALF); }
		int Length(void) const { return(HalfCliff::Slide_Length(Piece)); }
		int Further(void) const { return(IsEast ? HalfCliff::FURTHER_EAST_LANDSLIDES : HalfCliff::FURTHER_LANDSLIDES); }
		int Slot(int along, int row) const { return(HalfCliff::Slide_Slot(Further(), Piece, along, row)); }
		SlideCell At(int along, int row) const { return(Cells[(std::size_t)Slot(along, row)]); }

		// Rock on the rim and the low cells, and at the foot but for two cells at either end, where it thins out into the feet beside.
		bool Is_Whole(void) const
		{
			for (int along = 0; along < Length(); along++) {
				if (At(along, HalfCliff::SLIDE_RIM) != SlideCell::ROCK || At(along, HalfCliff::SLIDE_LOW) != SlideCell::ROCK) return(false);
				if (along > 1 && along < Length() - 2 && At(along, HalfCliff::SLIDE_FOOT) != SlideCell::ROCK) return(false);
			}
			return(true);
		}
	};

	// One as it is laid. X and Y are the first cell of the tile, behind the rim.
	struct LaidSlide
	{
		int X;
		int Y;
		int Which;					// of the pieces given
	};

	constexpr int SLIDES_APART = 24;	// cells between two landslides
	constexpr int SLIDE_TRIES = 60;		// places looked at for each that is wanted
	constexpr int SLIDE_FOREST = 6;		// cells of forest slope at most on either side of one, at least one
	constexpr int SLIDE_MARGIN = 10;	// ground looked at round one for the ways past it
	constexpr int SLIDE_HIDES = 3;		// a tree so many cells further down the screen stands before what it hides

	// How many a map gets, by the sum of its width and height.
	template<class Roll>
	int Slides_Wanted(int size, Roll && roll)
	{
		if (size <= 200) return(roll(0, 99) < 60 ? 1 : 0);
		return(size <= 280 ? roll(1, 2) : roll(2, 3));
	}

	/*
	 * Lays a map's landslides, each with the forest slope on both sides of it, whose cells are added to `laid`. The trees on them and
	 * before them are told in `felled`. A symmetric map gets none: a landslide has no counterpart on the sides that fall away from the viewer.
	 */
	template<class Roll>
	std::vector<LaidSlide> Lay_Slides(Ground & ground, std::vector<SlidePiece> const & pieces, int wanted, std::vector<LaidCell> & laid, std::vector<int> & felled, Roll && roll, std::vector<std::size_t> * laid_ends = nullptr, std::vector<std::size_t> * felled_ends = nullptr)
	{
		std::vector<LaidSlide> slides;
		if (wanted <= 0 || pieces.empty() || ground.Copies() > 1) return(slides);

		struct Place
		{
			int Which;
			int From;				// its first face in the lines of its set
		};
		Lines const lines[2] = {Lines(ground, Stock::FULL), Lines(ground, Stock::HALF)};
		auto lines_of = [&](SlidePiece const & piece) -> Lines const & { return(lines[piece.Set() == Stock::FULL ? 0 : 1]); };
		std::vector<Place> places;
		for (int which = 0; which < (int)pieces.size(); which++) {
			SlidePiece const & piece = pieces[(std::size_t)which];
			Lines const & along = lines_of(piece);
			int const side = piece.IsEast ? EAST : SOUTH;
			int straight = 0;
			for (int face = 0; face < (int)along.Faces.size(); face++) {
				Face const & at = along.Faces[(std::size_t)face];
				int x;
				int y;
				if (at.Side != side || !along.Is_Rock(face) || !along.Is_Clear(face) || along.Straight_At(face, x, y) < 0 || ground.Seen(at.X, at.Y).IsBand) {
					straight = 0;
					continue;
				}
				bool const goes_on = straight > 0 && along.Lasts[(std::size_t)face - 1] == along.Lasts[(std::size_t)face]
					&& (piece.IsEast ? at.X == along.Faces[(std::size_t)face - 1].X : at.Y == along.Faces[(std::size_t)face - 1].Y);
				straight = goes_on ? straight + 1 : 1;
				if (straight >= piece.Length()) places.push_back({which, face - piece.Length() + 1});
			}
		}
		if (places.empty()) return(slides);

		for (std::size_t i = places.size(); i > 1; i--) {
			std::swap(places[i - 1], places[(std::size_t)roll(0, (int)i - 1)]);
		}
		std::vector<int> used(pieces.size(), 0);
		std::vector<unsigned char> tried(places.size(), 0);
		for (int pass = 0; pass < 2 && (int)slides.size() < wanted; pass++) {
			for (std::size_t index = 0; index < places.size() && (int)slides.size() < wanted; index++) {
				if (tried[index] != 0) continue;
				Place const place = places[index];
				// Another picture first while there are some that have not been laid.
				if (pass == 0 && used[(std::size_t)place.Which] > *std::min_element(used.begin(), used.end())) continue;
				tried[index] = 1;
				int sides[2] = {roll(1, SLIDE_FOREST), roll(1, SLIDE_FOREST)};
				SlidePiece const & piece = pieces[(std::size_t)place.Which];
				Lines const & along = lines_of(piece);
				int const last = place.From + piece.Length() - 1;
				Offset const down = Step(piece.IsEast ? EAST : SOUTH);
				Offset const on = piece.IsEast ? Offset{0, 1} : Offset{1, 0};
				Face const & one = along.Faces[(std::size_t)place.From];
				Face const & other = along.Faces[(std::size_t)last];
				Offset const rim = {std::min(one.X, other.X), std::min(one.Y, other.Y)};
				auto cell_at = [&](int step, int row) { return(Offset{rim.X + on.X * step + down.X * (row - HalfCliff::SLIDE_RIM), rim.Y + on.Y * step + down.Y * (row - HalfCliff::SLIDE_RIM)}); };

				bool is_good = true;
				for (LaidSlide const & before : slides) {
					is_good = is_good && std::max(std::abs(before.X - rim.X), std::abs(before.Y - rim.Y)) >= SLIDES_APART;
				}

				// The ground under it.
				int const top = ground.Seen(rim.X, rim.Y).Height;
				int const low = top - Levels_Of(piece.Set());
				std::vector<int> base_closing;
				for (int step = 0; step < piece.Length() && is_good; step++) {
					for (int row = 0; row < HalfCliff::SLIDE_ROWS && is_good; row++) {
						SlideCell const cell = piece.At(step, row);
						Offset const at = cell_at(step, row);
						if (row == HalfCliff::SLIDE_RIM || row == HalfCliff::SLIDE_LOW) {
							is_good = ground.Seen(at.X, at.Y).Set == piece.Set() && ground.Seen(at.X, at.Y).Height == (row == HalfCliff::SLIDE_RIM ? top : low);
							continue;
						}
						if (cell == SlideCell::NONE) continue;
						Spot const & spot = ground.Seen(at.X, at.Y);
						is_good = ground.Is_Inside(at.X, at.Y) && spot.Height == (row < HalfCliff::SLIDE_RIM ? top : low) && spot.Ramp == 0 && spot.IsSoft
							&& !spot.IsSlide && !spot.IsBand && !ground.Is_Near_Kept(at.X, at.Y);
						if (cell == SlideCell::ROCK && spot.IsOpen) base_closing.push_back(ground.Index(at.X, at.Y));
					}
				}
				if (!is_good) continue;

				// Try full forest flanks first (shrinking from the rolled pair down to 1,1), then shorter fallbacks down to 0,0.
				std::vector<std::pair<int, int>> flank_pairs;
				int s0 = sides[0];
				int s1 = sides[1];
				for (;;) {
					flank_pairs.push_back({s0, s1});
					if (s0 == 1 && s1 == 1) break;
					(s0 >= s1 ? s0 : s1)--;
				}
				flank_pairs.push_back({1, 0});
				flank_pairs.push_back({0, 1});
				flank_pairs.push_back({0, 0});

				std::vector<LaidCell> cells;
				int feet[2] = {-1, -1};
				int first = 0;
				int run_end = 0;
				for (std::pair<int, int> const & pair : flank_pairs) {
					int const cand_first = place.From - pair.first;
					int const cand_end = last + pair.second;
					bool is_free = cand_first >= 0 && cand_end < (int)along.Faces.size() && along.Lasts[(std::size_t)cand_first] >= cand_end;
					int before = is_free ? cand_first : -1;
					int behind = is_free ? cand_end : -1;
					for (int away = 0; away <= RUNS_APART && is_free; away++) {
						for (int const face : {before, behind}) {
							is_free = is_free && (face < 0 || !ground.Seen(along.Faces[(std::size_t)face].X, along.Faces[(std::size_t)face].Y).IsTaken);
						}
						before = before < 0 ? -1 : along.Previous(before);
						behind = behind < 0 ? -1 : along.Next(behind);
					}
					if (!is_free) continue;
					std::vector<LaidCell> cand_cells = along.Cells_Of(cand_first, cand_end);
					if (cand_cells.empty()) continue;

					// A foot of the forest on either flanked side, where its own reaches out to the last cell. Ordinary trees there are felled with it.
					// On EAST (on={0,1}), place.From is step=0 (end 0 uses pair.first); on SOUTH (clockwise, on={-1,0}), place.From is step=Length-1 (end 0 uses pair.second).
					int cand_feet[2] = {-1, -1};
					bool feet_ok = true;
					std::vector<int> closing = base_closing;
					for (int end_idx = 0; end_idx < 2 && feet_ok; end_idx++) {
						int const flank = piece.IsEast ? (end_idx == 0 ? pair.first : pair.second) : (end_idx == 0 ? pair.second : pair.first);
						if (flank == 0) continue;
						if (piece.At(end_idx == 0 ? 0 : piece.Length() - 1, HalfCliff::SLIDE_FOOT) == SlideCell::NONE) continue;
						Offset const at = cell_at(end_idx == 0 ? -1 : piece.Length(), HalfCliff::SLIDE_FOOT);
						Spot const & spot = ground.Seen(at.X, at.Y);
						feet_ok = ground.Is_Inside(at.X, at.Y) && spot.IsSoft && spot.Ramp == 0 && (spot.IsOpen || spot.Tree != 0)
							&& !spot.IsSlide && !spot.IsBand && spot.Height == low && !ground.Is_Near_Kept(at.X, at.Y);
						for (int away = 1; away <= FOOT_ROOM && feet_ok; away++) {
							Spot const & front = ground.Seen(at.X + down.X * away, at.Y + down.Y * away);
							feet_ok = (front.IsOpen || front.Tree != 0) && front.Height == low;
						}
						if (!feet_ok) continue;
						cand_feet[end_idx] = ground.Index(at.X, at.Y);
						if (spot.IsOpen) closing.push_back(cand_feet[end_idx]);
					}
					if (!feet_ok || !Is_Way_Left(ground, closing) || !Are_Lanes_Left(ground, closing, SLIDE_MARGIN)) continue;
					cells = std::move(cand_cells);
					feet[0] = cand_feet[0];
					feet[1] = cand_feet[1];
					first = cand_first;
					run_end = cand_end;
					break;
				}
				if (cells.empty()) continue;

				// Its place in the slope is its own; a piece of two cells that reaches into it leaves half of itself outside.
				auto is_under = [&](int x, int y) {
					int const step = piece.IsEast ? y - rim.Y : x - rim.X;
					int const row = (piece.IsEast ? x - rim.X : y - rim.Y) + HalfCliff::SLIDE_RIM;
					return(step >= 0 && step < piece.Length() && row >= HalfCliff::SLIDE_RIM && row <= HalfCliff::SLIDE_LOW);
				};
				std::vector<LaidCell> own;
				for (LaidCell cell : cells) {
					if (is_under(cell.X, cell.Y)) continue;
					if (cell.IsSlope) cell.Kind = SlopeKind::FOREST;
					if (cell.IsSlope && cell.Piece < HalfCliff::SLOPE_COPIES) {
						Shape const & shape = SHAPES[cell.Piece];
						int const left = cell.X - cell.Sub % shape.Width;
						int const upper = cell.Y - cell.Sub / shape.Width;
						bool is_cut = false;
						for (int sub = 0; sub < shape.Width * shape.Height; sub++) {
							is_cut = is_cut || is_under(left + sub % shape.Width, upper + sub / shape.Width);
						}
						if (is_cut) {
							cell.Sub = Is_High(cell.Piece, cell.Sub) ? 0 : 1;
							cell.Piece = Single_Of(piece.IsEast ? EAST : SOUTH);
						}
					}
					own.push_back(cell);
				}
				Take_Cells(ground, own);
				laid.insert(laid.end(), own.begin(), own.end());
				for (int face = first; face <= run_end; face++) {
					ground.At(along.Faces[(std::size_t)face].X, along.Faces[(std::size_t)face].Y).IsTaken = true;
				}

				auto fell = [&](int x, int y) {
					if (ground.Seen(x, y).Tree == 0) return;
					ground.At(x, y).Tree = 0;
					felled.push_back(ground.Index(x, y));
				};
				for (int step = 0; step < piece.Length(); step++) {
					for (int row = 0; row < HalfCliff::SLIDE_ROWS; row++) {
						SlideCell const cell = piece.At(step, row);
						if (cell == SlideCell::NONE) continue;
						Offset const at = cell_at(step, row);
						Spot & spot = ground.At(at.X, at.Y);
						spot.Set = Stock::NONE;
						spot.Piece = -1;
						spot.Kind = SlopeKind::FOREST;
						spot.IsSlide = true;
						spot.IsSlideFoot = row == HalfCliff::SLIDE_FOOT;
						spot.IsFree = false;
						if (cell == SlideCell::ROCK) {
							spot.IsOpen = false;
							spot.IsClosed = true;
						}
						// The torn edge at either end of a full one's rim may carry a tree.
						if (row == HalfCliff::SLIDE_RIM && piece.Set() == Stock::FULL && (step == 0 || step == piece.Length() - 1)) spot.Face = piece.Set();
						fell(at.X, at.Y);
						for (int away = 1; away <= SLIDE_HIDES; away++) fell(at.X + away, at.Y + away);
					}
				}
				for (int const foot : feet) {
					if (foot < 0) continue;
					Spot & spot = ground.Spots[(std::size_t)foot];
					if (!spot.IsFree) felled.push_back(foot);
					spot.Tree = 0;
					spot.IsFixedFoot = true;
					spot.IsFree = false;
					spot.IsOpen = false;
					spot.IsClosed = true;
				}
				Offset const corner = cell_at(0, 0);
				slides.push_back({corner.X, corner.Y, place.Which});
				if (laid_ends != nullptr) laid_ends->push_back(laid.size());
				if (felled_ends != nullptr) felled_ends->push_back(felled.size());
				used[(std::size_t)place.Which]++;
			}
		}
		return(slides);
	}
}
