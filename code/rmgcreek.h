/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <queue>
#include <utility>
#include <vector>

// The creeks: the pieces of their tile set and how they meet, and the rules by which the random map generator finds
// the way of one from its spring down to a shore, a bog or an older creek.
//
// Whole numbers only, and every choice comes from the caller's roll(min, max), which takes both ends in, or from a salt
// the caller drew, so a seed gives the same creeks on every machine.

namespace RMGCreek
{
	// The sides of a cell on the map: y grows to the south, x to the east.
	enum Side : signed char { NO_SIDE = -1, NORTH, EAST, SOUTH, WEST, SIDES };

	struct Offset
	{
		int X;
		int Y;
	};

	constexpr Offset Step(Side side)
	{
		constexpr Offset STEPS[SIDES] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
		return(STEPS[side]);
	}

	constexpr Side Opposite(Side side)
	{
		return(Side((side + 2) % SIDES));
	}

	// What becomes of a side on a copy of the map (rmgsymmetry.h): copy 1 is turned by a half, 2 has x and y changed over, 3 both.
	constexpr Side Turned(Side side, int copy)
	{
		Side const swapped = (copy & 2) != 0 ? Side(SIDES - 1 - side) : side;
		return((copy & 1) != 0 ? Opposite(swapped) : swapped);
	}


	enum class Kind : unsigned char { RUN, BEND, MEET, END, SLOPE, SWING, WIDE, SPRING, POOL, MOUTH, FALL };

	// Where water crosses the rim of a piece: in the middle of this side of this cell.
	struct Opening
	{
		signed char X = 0;
		signed char Y = 0;
		Side At = NO_SIDE;
	};

	struct Piece
	{
		Kind Is;
		signed char Width;
		signed char Height;
		signed char Count;			// of the open sides
		Opening Open[3];
	};

	/*
	 * The pieces in the order of their tiles. Down a slope, out of a mouth and over a fall the water runs from the first
	 * open side to the second one; two creeks that meet leave by the last. Else it may run either way.
	 */
	constexpr Piece PIECES[] = {
		{Kind::RUN, 1, 1, 2, {{0, 0, WEST}, {0, 0, EAST}}},
		{Kind::RUN, 1, 1, 2, {{0, 0, NORTH}, {0, 0, SOUTH}}},
		{Kind::BEND, 1, 1, 2, {{0, 0, NORTH}, {0, 0, EAST}}},
		{Kind::BEND, 1, 1, 2, {{0, 0, EAST}, {0, 0, SOUTH}}},
		{Kind::BEND, 1, 1, 2, {{0, 0, SOUTH}, {0, 0, WEST}}},
		{Kind::BEND, 1, 1, 2, {{0, 0, WEST}, {0, 0, NORTH}}},
		{Kind::MEET, 1, 1, 3, {{0, 0, NORTH}, {0, 0, EAST}, {0, 0, WEST}}},
		{Kind::MEET, 1, 1, 3, {{0, 0, NORTH}, {0, 0, EAST}, {0, 0, SOUTH}}},
		{Kind::MEET, 1, 1, 3, {{0, 0, EAST}, {0, 0, SOUTH}, {0, 0, WEST}}},
		{Kind::MEET, 1, 1, 3, {{0, 0, NORTH}, {0, 0, SOUTH}, {0, 0, WEST}}},
		{Kind::END, 1, 1, 1, {{0, 0, NORTH}}},
		{Kind::END, 1, 1, 1, {{0, 0, EAST}}},
		{Kind::END, 1, 1, 1, {{0, 0, SOUTH}}},
		{Kind::END, 1, 1, 1, {{0, 0, WEST}}},
		{Kind::SLOPE, 1, 1, 2, {{0, 0, NORTH}, {0, 0, SOUTH}}},
		{Kind::SLOPE, 1, 1, 2, {{0, 0, EAST}, {0, 0, WEST}}},
		{Kind::SLOPE, 1, 1, 2, {{0, 0, SOUTH}, {0, 0, NORTH}}},
		{Kind::SLOPE, 1, 1, 2, {{0, 0, WEST}, {0, 0, EAST}}},
		{Kind::SWING, 3, 2, 2, {{0, 0, WEST}, {2, 1, EAST}}},
		{Kind::SWING, 3, 2, 2, {{0, 1, WEST}, {2, 0, EAST}}},
		{Kind::SWING, 2, 3, 2, {{0, 0, NORTH}, {1, 2, SOUTH}}},
		{Kind::SWING, 2, 3, 2, {{1, 0, NORTH}, {0, 2, SOUTH}}},
		{Kind::WIDE, 2, 2, 2, {{0, 0, NORTH}, {1, 1, EAST}}},
		{Kind::WIDE, 2, 2, 2, {{1, 0, EAST}, {0, 1, SOUTH}}},
		{Kind::WIDE, 2, 2, 2, {{1, 1, SOUTH}, {0, 0, WEST}}},
		{Kind::WIDE, 2, 2, 2, {{0, 1, WEST}, {1, 0, NORTH}}},
		{Kind::SPRING, 2, 2, 1, {{0, 0, NORTH}}},
		{Kind::SPRING, 2, 2, 1, {{1, 0, EAST}}},
		{Kind::SPRING, 2, 2, 1, {{1, 1, SOUTH}}},
		{Kind::SPRING, 2, 2, 1, {{0, 1, WEST}}},
		{Kind::POOL, 3, 3, 2, {{0, 1, WEST}, {2, 1, EAST}}},
		{Kind::POOL, 3, 3, 2, {{1, 0, NORTH}, {1, 2, SOUTH}}},
		{Kind::MOUTH, 1, 2, 2, {{0, 0, NORTH}, {0, 1, SOUTH}}},
		{Kind::MOUTH, 2, 1, 2, {{0, 0, WEST}, {1, 0, EAST}}},
		{Kind::MOUTH, 1, 2, 2, {{0, 1, SOUTH}, {0, 0, NORTH}}},
		{Kind::MOUTH, 2, 1, 2, {{1, 0, EAST}, {0, 0, WEST}}},
		{Kind::FALL, 1, 2, 2, {{0, 0, NORTH}, {0, 1, SOUTH}}},
		{Kind::FALL, 2, 1, 2, {{0, 0, WEST}, {1, 0, EAST}}},
	};
	constexpr int PIECE_COUNT = (int)std::size(PIECES);
	constexpr int NO_PIECE = -1;

	constexpr bool Is_Kind(int piece, Kind kind)
	{
		return(piece >= 0 && piece < PIECE_COUNT && PIECES[piece].Is == kind);
	}

	constexpr bool Is_One_Way(Kind kind)
	{
		return(kind == Kind::SLOPE || kind == Kind::MOUTH || kind == Kind::FALL);
	}

	// Mouths and falls take the place of one piece of a shore or a cliff.
	constexpr bool Is_Twin(Kind kind)
	{
		return(kind == Kind::MOUTH || kind == Kind::FALL);
	}

	/*
	 * The piece that lies in a piece's place on a copy of the map, NO_PIECE without one: no fall faces away from the viewer,
	 * few meetings let the water out by the side it would have to leave by, and a spring has no mirror image.
	 */
	constexpr int Sister(int piece, int copy)
	{
		Piece const & own = PIECES[piece];
		bool const is_swapped = (copy & 2) != 0;
		int const width = is_swapped ? own.Height : own.Width;
		int const height = is_swapped ? own.Width : own.Height;
		Opening turned[3];
		for (int n = 0; n < own.Count; n++) {
			int const x = is_swapped ? own.Open[n].Y : own.Open[n].X;
			int const y = is_swapped ? own.Open[n].X : own.Open[n].Y;
			turned[n].X = (signed char)((copy & 1) != 0 ? width - 1 - x : x);
			turned[n].Y = (signed char)((copy & 1) != 0 ? height - 1 - y : y);
			turned[n].At = Turned(own.Open[n].At, copy);
		}
		for (int other = 0; other < PIECE_COUNT; other++) {
			Piece const & sister = PIECES[other];
			bool is_same = sister.Is == own.Is && sister.Width == width && sister.Height == height && sister.Count == own.Count;
			for (int n = 0; n < own.Count && is_same; n++) {
				bool const is_fixed = Is_One_Way(own.Is) || (own.Is == Kind::MEET && n == 2);
				bool is_there = false;
				for (int k = 0; k < sister.Count; k++) {
					Opening const & open = sister.Open[k];
					is_there = is_there || ((k == n || !is_fixed) && open.X == turned[n].X && open.Y == turned[n].Y && open.At == turned[n].At);
				}
				is_same = is_there;
			}
			if (is_same) return(other);
		}
		return(NO_PIECE);
	}

	// Has a piece one to lie in its place on every copy of a map that is made of so many?
	constexpr bool Has_Sisters(int piece, int copies)
	{
		for (int copy = 1; copy < copies; copy++) {
			if (Sister(piece, copy) == NO_PIECE) return(false);
		}
		return(true);
	}

	/*
	 * The piece of a shore or a cliff whose place a mouth or a fall takes, cell for cell: its number in the shore set or the
	 * cliff set, counted from 0.
	 */
	constexpr int Original(int piece)
	{
		constexpr int ORIGINALS[] = {3, 11, 19, 27, 1, 21};
		return(piece >= PIECE_COUNT - (int)std::size(ORIGINALS) && piece < PIECE_COUNT ? ORIGINALS[piece - (PIECE_COUNT - (int)std::size(ORIGINALS))] : NO_PIECE);
	}

	/*
	 * The meeting that takes the place of a run or a bend when a second creek joins it from a side. Without one the water
	 * would have to leave by another side than the last.
	 */
	constexpr int Meeting(Side in, Side out, Side joins)
	{
		for (int piece = 0; piece < PIECE_COUNT; piece++) {
			Opening const (&open)[3] = PIECES[piece].Open;
			if (PIECES[piece].Is == Kind::MEET && open[2].At == out
				&& ((open[0].At == in && open[1].At == joins) || (open[0].At == joins && open[1].At == in))) {
				return(piece);
			}
		}
		return(NO_PIECE);
	}


	constexpr int LEAST_CELLS = 12;			// of a creek, counted along it
	constexpr int MOST_CELLS = 70;
	constexpr int MOST_CREEKS = 8;			// of a map
	constexpr int CELLS_FOR_ONE = 9000;

	// How many cells a piece adds to the length of its creek.
	constexpr int Cells_Along(Piece const & piece)
	{
		if (piece.Count < 2) return(piece.Width);
		int const x = piece.Open[1].X - piece.Open[0].X;
		int const y = piece.Open[1].Y - piece.Open[0].Y;
		return(std::max({x, -x, y, -y}) + 1);
	}

	/*
	 * How many creeks a map gets by its dry cells and the water asked for, 0 to 100. On a symmetric map each has its copies,
	 * and the number is that of the creeks which are no copies.
	 */
	template<class Roll>
	int Creeks_For(int cells, int water, int copies, Roll && roll)
	{
		constexpr int ONE = CELLS_FOR_ONE * 100;
		std::int64_t const share = (std::int64_t)std::max(cells, 0) * (60 + std::clamp(water, 0, 100) * 4 / 5);
		int const wanted = (int)std::clamp<std::int64_t>((share + roll(0, ONE - 1)) / ONE, 1, MOST_CREEKS);
		return(std::max((wanted + copies / 2) / copies, 1));
	}


	// What a creek comes to at its lower end, from the least to the best.
	enum class Goal : unsigned char { NONE, LOWLAND, THICKET, BOG, MEETING, MOUTH, COUNT };

	// A cell as a creek finds it.
	struct Ground
	{
		bool IsFree = false;				// plain ground that a creek may cover
		bool IsBeside = false;				// beside an older creek: only one that joins it comes here
		signed char Level = 0;
		Side Down = NO_SIDE;				// where a plain slope goes down to
		unsigned char Toll = 0;				// what it costs to cross the cell, so that a creek winds
		Goal Ends = Goal::NONE;				// what an end here lies by
		signed char Twin = NO_PIECE;		// the mouth or the fall that has its first open side in this cell
		Side Cut = NO_SIDE;					// only a run that opens to this side lies here: through the rim behind the top of a fall, or under a bridge
		bool IsCrossed = false;				// a road crosses the creek here
		Side In = NO_SIDE;					// where a run or a bend of an older creek lies: the way of its water
		Side Out = NO_SIDE;
	};

	struct Field
	{
		int Width = 0;
		int Height = 0;
		std::vector<Ground> Cells;

		Ground const & At(int x, int y) const
		{
			static Ground const NOTHING;
			return(x >= 0 && y >= 0 && x < Width && y < Height ? Cells[(std::size_t)y * Width + x] : NOTHING);
		}
	};

	// A piece on the map, by its cell farthest north-west.
	struct Part
	{
		int Piece = NO_PIECE;
		int X = 0;
		int Y = 0;
	};

	// The pieces of a creek from its spring down.
	using Course = std::vector<Part>;

	// A place where water crosses from cell to cell, seen from one of the two: the side of it that is open.
	struct Gate
	{
		int X = 0;
		int Y = 0;
		Side At = NO_SIDE;

		constexpr bool operator==(Gate const &) const = default;
	};

	constexpr Gate Gate_At(Part const & part, int open)
	{
		Opening const & opening = PIECES[part.Piece].Open[open];
		return(Gate{part.X + opening.X, part.Y + opening.Y, opening.At});
	}

	// The same place seen from the other cell.
	constexpr Gate Across(Gate const & gate)
	{
		return(Gate{gate.X + Step(gate.At).X, gate.Y + Step(gate.At).Y, Opposite(gate.At)});
	}

	/*
	 * The open side by which the water of a creek comes into one of its pieces. -1 for the first of them, and where two do
	 * not meet.
	 */
	inline int Way_In(Course const & course, int number)
	{
		for (int in = 0; number > 0 && in < PIECES[course[number].Piece].Count; in++) {
			Gate const before = Across(Gate_At(course[number], in));
			for (int out = 0; out < PIECES[course[number - 1].Piece].Count; out++) {
				if (Gate_At(course[number - 1], out) == before) return(in);
			}
		}
		return(-1);
	}

	/*
	 * Can a piece lie here? Its cells are free and level with each other, or a plain slope that falls its way. A twin needs
	 * its shore or cliff.
	 */
	inline bool Is_Room(Field const & field, Part const & part)
	{
		Piece const & piece = PIECES[part.Piece];
		if (Is_Twin(piece.Is)) {
			Gate const top = Gate_At(part, 0);
			return(field.At(top.X, top.Y).Twin == part.Piece);
		}
		Side const down = piece.Is == Kind::SLOPE ? piece.Open[1].At : NO_SIDE;
		int const level = field.At(part.X, part.Y).Level;
		for (int y = 0; y < piece.Height; y++) {
			for (int x = 0; x < piece.Width; x++) {
				Ground const & ground = field.At(part.X + x, part.Y + y);
				if (!ground.IsFree || ground.Down != down || ground.Level != level) return(false);
				if (ground.Cut != NO_SIDE && (piece.Is != Kind::RUN || (piece.Open[0].At != ground.Cut && piece.Open[1].At != ground.Cut))) return(false);
			}
		}
		return(true);
	}

	// How high the water stands where it crosses an open side.
	inline int Level_At(Field const & field, Part const & part, int open)
	{
		Gate const gate = Gate_At(part, open);
		int const level = field.At(gate.X, gate.Y).Level;
		return(Is_Kind(part.Piece, Kind::SLOPE) && open == 0 ? level + 1 : level);
	}

	// How far one piece lies from another, along x and y together.
	constexpr int Cells_Away(Part const & a, Part const & b)
	{
		return(std::max(a.X - b.X, b.X - a.X) + std::max(a.Y - b.Y, b.Y - a.Y));
	}

	// The cells between two pieces along x or y, whichever is more. Below 0 they cover each other.
	constexpr int Cells_Between(Part const & a, Part const & b)
	{
		int const x = std::max(b.X - (a.X + PIECES[a.Piece].Width), a.X - (b.X + PIECES[b.Piece].Width));
		int const y = std::max(b.Y - (a.Y + PIECES[a.Piece].Height), a.Y - (b.Y + PIECES[b.Piece].Height));
		return(std::max(x, y));
	}


	/*
	 * All the ways the water of a spring could take. Every cell has its toll and every piece its price, and the cheapest
	 * way to each place counts: swings and wide bends are cheap, runs are not, and least of all a second one.
	 */
	class Search
	{
	public:
		// A place where a creek could end: the piece it ends with, and the way there.
		struct Arrival
		{
			Goal At = Goal::NONE;
			Part Last;
			int Before = -1;
			int Cells = 0;
			int Away = 0;					// from the spring
			int SecondRuns = 0;				// right behind another run
			bool HasFall = false;
			bool HasBridge = false;			// It passes under a road.
		};
		std::vector<Arrival> Arrivals;

		Search(Field const & field, Part const & source, int most, std::uint32_t salt) :
			Land(field),
			Most(most),
			Salt(salt),
			Left(source.X - most - 1),
			Top(source.Y - most - 1),
			Size(2 * most + 4),
			Costs((std::size_t)Size * Size * SIDES, INT_MAX)
		{
			Reach place;
			place.Laid = source;
			place.Cells = Cells_Along(PIECES[source.Piece]);
			Add(place, 0);
			while (!Waiting.empty()) {
				auto const [cost, number] = Waiting.top();
				Waiting.pop();
				if (cost > Costs[Index(Places[number].Next)]) continue;
				Look_For_Ends(number);
				Go_On(number);
			}
		}

		Course Way_To(Arrival const & arrival) const
		{
			Course course(1, arrival.Last);
			for (int number = arrival.Before; number >= 0; number = Places[number].Before) {
				course.push_back(Places[number].Laid);
			}
			std::reverse(course.begin(), course.end());
			return(course);
		}

	private:
		// A piece laid down on trial, and where its water goes on: into the next cell, at a level.
		struct Reach
		{
			Part Laid;
			int Before = -1;
			int Cost = 0;
			Gate Next;
			int Level = 0;
			int Cells = 0;
			int SincePool = 0;
			int SecondRuns = 0;
			bool HasFall = false;
			bool HasBridge = false;
			int SinceBridge = BRIDGE_ROOM;
		};

		static constexpr int CELL = 8;				// the least a cell costs
		static constexpr int SECOND_RUN = 90;
		static constexpr int POOL_ROOM = 14;		// cells between two pools
		static constexpr int POOL_CHANCE = 4;		// one place in so many has room for one
		static constexpr int BRIDGE_ROOM = 20;		// cells between two roads it passes under
		static constexpr int BRIDGE_RUN = 5;		// and between a road and an end in the open

		static constexpr int Price(Kind kind)
		{
			switch (kind) {
			case Kind::RUN: return(36);
			case Kind::BEND: return(30);
			case Kind::SWING: return(6);
			case Kind::WIDE: return(8);
			default: return(0);
			}
		}

		// A number that a place always draws alike.
		int Draw(Part const & part, int sides) const
		{
			std::uint32_t bits = Salt ^ ((std::uint32_t)part.X * 0x9E3779B1u) ^ ((std::uint32_t)part.Y * 0x85EBCA77u) ^ ((std::uint32_t)part.Piece * 0xC2B2AE3Du);
			bits = (bits ^ (bits >> 15)) * 0x2C1B3C6Du;
			bits = (bits ^ (bits >> 12)) * 0x297A2D39u;
			return((int)((bits ^ (bits >> 15)) % (std::uint32_t)sides));
		}

		std::size_t Index(Gate const & gate) const
		{
			return(((std::size_t)(gate.Y - Top) * Size + (gate.X - Left)) * SIDES + gate.At);
		}

		// Lays a piece down, whose water leaves by this open side, if no cheaper way leads on from there.
		void Add(Reach place, int out)
		{
			place.Next = Across(Gate_At(place.Laid, out));
			place.Level = Level_At(Land, place.Laid, out);
			if (place.Next.X < Left || place.Next.Y < Top || place.Next.X >= Left + Size || place.Next.Y >= Top + Size) return;
			int & cost = Costs[Index(place.Next)];
			if (place.Cost >= cost) return;
			cost = place.Cost;
			Waiting.push({place.Cost, (int)Places.size()});
			Places.push_back(place);
		}

		// Does a piece keep off the way that leads to it? The two before it may lie at its side, all others stay a cell away.
		bool Is_Apart(Part const & part, int before) const
		{
			for (int back = 0; before >= 0; back++, before = Places[before].Before) {
				if (Cells_Between(part, Places[before].Laid) < (back < 2 ? 0 : 1)) return(false);
			}
			return(true);
		}

		// The meeting a creek ends in that comes to this cell, NO_PIECE without one.
		int Meeting_At(Gate const & gate, int level) const
		{
			Ground const & ground = Land.At(gate.X, gate.Y);
			return(ground.Out != NO_SIDE && ground.Level == level ? Meeting(ground.In, ground.Out, gate.At) : NO_PIECE);
		}

		void Look_For_Ends(int number)
		{
			Reach const place = Places[number];
			Gate const & next = place.Next;
			Ground const & ground = Land.At(next.X, next.Y);
			Arrival arrival;
			arrival.Before = number;
			arrival.SecondRuns = place.SecondRuns;
			arrival.HasFall = place.HasFall;
			arrival.HasBridge = place.HasBridge;
			auto arrive = [&](Goal goal, Part const & last) {
				arrival.At = goal;
				arrival.Last = last;
				arrival.Cells = place.Cells + Cells_Along(PIECES[last.Piece]);
				arrival.Away = Cells_Away(Places.front().Laid, last);
				if (arrival.Cells >= LEAST_CELLS && arrival.Cells <= MOST_CELLS && Is_Apart(last, number)) Arrivals.push_back(arrival);
			};

			int const meeting = Meeting_At(next, place.Level);
			if (meeting != NO_PIECE) {
				arrive(Goal::MEETING, {meeting, next.X, next.Y});
			}
			if (Is_Kind(ground.Twin, Kind::MOUTH) && PIECES[ground.Twin].Open[0].At == next.At && ground.Level == place.Level) {
				Opening const & open = PIECES[ground.Twin].Open[0];
				arrive(Goal::MOUTH, {ground.Twin, next.X - open.X, next.Y - open.Y});
			}
			if (ground.IsFree && !ground.IsBeside && ground.Down == NO_SIDE && ground.Ends != Goal::NONE && ground.Level == place.Level && place.SinceBridge >= BRIDGE_RUN) {
				for (int piece = 0; piece < PIECE_COUNT; piece++) {
					if (PIECES[piece].Is == Kind::END && PIECES[piece].Open[0].At == next.At) {
						arrive(ground.Ends, {piece, next.X, next.Y});
					}
				}
			}
		}

		void Go_On(int number)
		{
			Reach const place = Places[number];
			for (int n = 0; n < PIECE_COUNT; n++) {
				Piece const & piece = PIECES[n];
				if (piece.Count != 2 || piece.Is == Kind::MOUTH) continue;
				for (int in = 0; in < (Is_One_Way(piece.Is) ? 1 : 2); in++) {
					if (piece.Open[in].At != place.Next.At) continue;
					Reach next;
					next.Laid = {n, place.Next.X - piece.Open[in].X, place.Next.Y - piece.Open[in].Y};
					next.Before = number;
					next.Cells = place.Cells + Cells_Along(piece);
					next.SincePool = piece.Is == Kind::POOL ? 0 : place.SincePool + Cells_Along(piece);
					next.HasFall = place.HasFall || piece.Is == Kind::FALL;
					bool const is_crossed = Land.At(next.Laid.X, next.Laid.Y).IsCrossed;
					next.HasBridge = place.HasBridge || is_crossed;
					next.SinceBridge = is_crossed ? 0 : place.SinceBridge + Cells_Along(piece);
					if (next.Cells >= Most || !Is_Room(Land, next.Laid) || Level_At(Land, next.Laid, in) != place.Level) continue;
					if (piece.Is == Kind::POOL && (place.SincePool < POOL_ROOM || Draw(next.Laid, POOL_CHANCE) != 0)) continue;
					if (is_crossed && place.SinceBridge > 0 && (place.SinceBridge < BRIDGE_ROOM || place.Cells < BRIDGE_RUN)) continue;

					Gate const out = Gate_At(next.Laid, 1 - in);
					if (Is_Beside(next.Laid) && Meeting_At(Across(out), Level_At(Land, next.Laid, 1 - in)) == NO_PIECE) continue;
					if (!Is_Apart(next.Laid, number)) continue;

					int const toll = Land.At(place.Next.X, place.Next.Y).Toll + Land.At(out.X, out.Y).Toll;
					bool const is_second = piece.Is == Kind::RUN && Is_Kind(place.Laid.Piece, Kind::RUN) && !is_crossed;
					next.SecondRuns = place.SecondRuns + (is_second ? 1 : 0);
					next.Cost = place.Cost + Price(piece.Is) + (is_second ? SECOND_RUN : 0) + Cells_Along(piece) * (CELL + toll / 2) + Draw(next.Laid, 12);
					Add(next, 1 - in);
				}
			}
		}

		bool Is_Beside(Part const & part) const
		{
			for (int y = 0; y < PIECES[part.Piece].Height; y++) {
				for (int x = 0; x < PIECES[part.Piece].Width; x++) {
					if (Land.At(part.X + x, part.Y + y).IsBeside) return(true);
				}
			}
			return(false);
		}

		Field const & Land;
		int Most;
		std::uint32_t Salt;
		int Left;							// The part of the land a creek can reach,
		int Top;
		int Size;
		std::vector<int> Costs;				// and what the way to each side of its cells costs.
		std::vector<Reach> Places;
		std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<std::pair<int, int>>> Waiting;
	};

	/*
	 * What an end is worth to a creek that should be so many cells long: a shore more than a bog, a bog more than a wood, and
	 * all of them more below a fall. A creek that bends back to its spring is worth less, and so is a straight ditch.
	 */
	inline int Worth(Search::Arrival const & arrival, int wanted)
	{
		constexpr int SHARES[(int)Goal::COUNT] = {0, 2, 6, 16, 14, 20};
		int const cells = std::min({arrival.Cells, wanted, arrival.Away * 3 / 2});
		return(SHARES[(int)arrival.At] * cells * (arrival.HasFall ? 3 : 1) * arrival.Cells / std::max(arrival.Cells + 4 * arrival.SecondRuns, 1));
	}

	/*
	 * Picks one of the places a creek could end at: what it comes to by what the best way there is worth, and then one of
	 * the ways nearly as good. Returns its number, or -1 when there is none.
	 */
	template<class Roll>
	int Choose_Arrival(std::vector<Search::Arrival> const & arrivals, int wanted, Roll && roll)
	{
		int best[(int)Goal::COUNT] = {};
		int all = 0;
		for (Search::Arrival const & arrival : arrivals) {
			int const more = Worth(arrival, wanted) - best[(int)arrival.At];
			best[(int)arrival.At] += std::max(more, 0);
			all += std::max(more, 0);
		}
		if (all == 0) return(-1);

		int pick = (int)roll(1, all);
		int goal = 0;
		while (pick > best[goal]) {
			pick -= best[goal++];
		}
		std::vector<int> good;
		for (std::size_t n = 0; n < arrivals.size(); n++) {
			if ((int)arrivals[n].At == goal && Worth(arrivals[n], wanted) * 4 >= best[goal] * 3) {
				good.push_back((int)n);
			}
		}
		return(good[(std::size_t)roll(0, (int)good.size() - 1)]);
	}
}
