/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "halfcliff.h"
#include "rmgroads.h"
#include "rmgsymmetry.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

// Rules of the random map generator for the slopes: which parts of its cliffs and half cliffs become slopes of fallen rock,
// gravel, forest or low plants, and where such a slope runs out in a foot on the ground before it.
//
// A slope takes the place of a cliff cell for cell, so heights and closed ground stay as they are; only a foot closes more.
// Whole numbers only, and every choice comes from the caller's roll(min, max), as in rmgundergrowth.h.

namespace RMGSlopes
{
	using HalfCliff::SlopeKind;
	using RMGRoads::Bit;
	using RMGRoads::EAST;
	using RMGRoads::NORTH;
	using RMGRoads::NO_SIDE;
	using RMGRoads::Offset;
	using RMGRoads::Opposite;
	using RMGRoads::SIDES;
	using RMGRoads::SOUTH;
	using RMGRoads::Step;
	using RMGRoads::WEST;

	constexpr int SHARE = 33;			// of a hundred cells of a map's cliffs so many become slopes
	constexpr int SHARE_BESIDE = 16;	// where stepped escarpments stand on the map as well (rmgsteps.h)
	constexpr int SHARE_WITHIN = 50;	// and of the faces those keep
	constexpr int SHARE_KINDS = 48;		// the first two where a theater has more kinds than fallen rock
	constexpr int SHARE_KINDS_BESIDE = 32;
	constexpr int RUN_LEAST = 5;		// cells a slope is long, both ends counted in
	constexpr int RUN_MOST = 18;
	constexpr int RUN_MOST_KINDS = 24;
	constexpr int RUNS_APART = 4;		// cells of plain cliff between two slopes
	constexpr int COPY_SLACK = 2;		// cells by which a slope and its copy may differ in length, where the cliffs do
	constexpr int TRIES = 10;			// places looked at for each cell that is wanted
	constexpr int FOOT_ROOM = 2;		// open cells that stay in front of a foot
	constexpr int WAY_MARGIN = 6;		// ground looked at round a foot that may close a way
	constexpr int HALF_FEET = 40;		// of a hundred half slopes so many have a foot

	enum class Stock : unsigned char { NONE, FULL, HALF };

	constexpr int Levels_Of(Stock set)
	{
		return(set == Stock::FULL ? 4 : HalfCliff::LEVELS);
	}

	/*
	 * A piece of the cliff set, and of the half cliff set, which has the same forty: its size, and by a bit for each cell the
	 * rock on the rim and the rock at the foot.
	 */
	struct Shape
	{
		int Width;
		int Height;
		unsigned High;
		unsigned Low;
	};

	constexpr int PIECES = HalfCliff::SLOPE_COPIES;
	constexpr Shape SHAPES[PIECES] = {
		{2, 3, 0x09, 0x24}, {1, 2, 0x01, 0x02}, {2, 3, 0x09, 0x24}, {2, 3, 0x09, 0x24},
		{2, 2, 0x03, 0x0C}, {2, 2, 0x03, 0x0C}, {2, 2, 0x03, 0x0C}, {1, 2, 0x01, 0x02},
		{2, 2, 0x01, 0x06}, {2, 2, 0x01, 0x06}, {2, 2, 0x01, 0x06}, {1, 1, 0x00, 0x01}, {1, 1, 0x00, 0x01}, {1, 1, 0x00, 0x01},
		{2, 2, 0x05, 0x0A}, {2, 2, 0x05, 0x0A}, {2, 2, 0x05, 0x0A}, {2, 1, 0x01, 0x02},
		{3, 2, 0x11, 0x22}, {3, 2, 0x11, 0x22}, {3, 2, 0x11, 0x22}, {2, 1, 0x01, 0x02},
		{2, 1, 0x03, 0x00}, {2, 1, 0x03, 0x00}, {2, 1, 0x03, 0x00}, {1, 1, 0x01, 0x00},
		{2, 2, 0x07, 0x00}, {2, 2, 0x0E, 0x00}, {1, 1, 0x01, 0x00}, {1, 1, 0x01, 0x00}, {2, 2, 0x07, 0x00}, {2, 2, 0x0E, 0x00},
		{1, 1, 0x01, 0x00}, {1, 1, 0x01, 0x00},
		{1, 2, 0x03, 0x00}, {1, 2, 0x03, 0x00}, {1, 2, 0x03, 0x00}, {1, 1, 0x01, 0x00},
		{1, 1, 0x01, 0x00}, {1, 1, 0x01, 0x00}
	};

	constexpr bool Is_High(int piece, int cell) { return((SHAPES[piece].High >> cell & 1) != 0); }
	constexpr bool Is_Low(int piece, int cell) { return((SHAPES[piece].Low >> cell & 1) != 0); }

	// The side to which a straight piece falls. NO_SIDE for all others.
	constexpr int Edge_Of(int piece)
	{
		return(piece >= 4 && piece < 8 ? SOUTH : piece >= 14 && piece < 18 ? EAST : piece >= 22 && piece < 26 ? NORTH : piece >= 34 && piece < 38 ? WEST : NO_SIDE);
	}

	// The straight piece one cell long that falls to this side. The others are two long and can be cut into two of these.
	constexpr int Single_Of(int edge)
	{
		constexpr int SINGLES[SIDES] = {25, 17, 7, 37};
		return(SINGLES[edge]);
	}

	// The end of a slope that falls to this side. Towards: where the slope goes on; plain cliff follows on the other side.
	constexpr int End_Piece(int edge, int towards)
	{
		constexpr int ENDS[SIDES] = {4, 2, 0, 6};
		return(HalfCliff::SLOPE_ENDS + ENDS[edge] + (towards == NORTH || towards == WEST ? 0 : 1));
	}

	// ---- Kinds ----

	constexpr unsigned Kind_Bit(SlopeKind kind) { return(1u << static_cast<int>(kind)); }
	constexpr unsigned ROCK_ALONE = Kind_Bit(SlopeKind::ROCK);

	constexpr int LOOK_ROUND = 6;		// cells round a slope whose trees and water say what it is made of

	// What lies round a slope: of a hundred cells so many have a tree, are water or swamp, or shore.
	struct Surroundings
	{
		int Trees = 0;
		int Wet = 0;
		int Coast = 0;
	};

	// How likely each kind is there. Forest and plants grow by woods and water, gravel lies in the open and pale gravel by the sea.
	constexpr int Weight_Of(SlopeKind kind, Surroundings const & round)
	{
		int const wood = std::min(100, round.Trees * 4);
		int const coast = std::min(100, round.Coast * 8);
		// By the sea the water is no sign of wet ground.
		int const wet = std::min(100, round.Wet * 5) * (100 - coast) / 100;
		switch (kind) {
			case SlopeKind::ROCK: return(32);
			case SlopeKind::GRAVEL: return(8 + 28 * (100 - std::max(wood, wet)) / 100);
			case SlopeKind::PALE_GRAVEL: return(5 + 10 * (100 - wood) / 100 + 35 * coast / 100);
			case SlopeKind::FOREST: return(6 + 40 * wood / 100 + 12 * wet / 100);
			case SlopeKind::GROWTH: return(6 + 14 * wood / 100 + 30 * wet / 100);
			default: return(0);
		}
	}

	// Draws one of these kinds. With one alone nothing is drawn.
	template<class Roll>
	SlopeKind Draw_Kind(unsigned kinds, Surroundings const & round, Roll && roll)
	{
		int total = 0;
		SlopeKind last = SlopeKind::NONE;
		for (int kind = 1; kind < HalfCliff::SLOPE_KINDS; kind++) {
			SlopeKind const is = static_cast<SlopeKind>(kind);
			if ((kinds & Kind_Bit(is)) == 0) continue;
			total += Weight_Of(is, round);
			last = is;
		}
		if ((kinds & (kinds - 1)) == 0) return(last);
		int place = roll(1, total);
		for (int kind = 1; kind < HalfCliff::SLOPE_KINDS; kind++) {
			SlopeKind const is = static_cast<SlopeKind>(kind);
			if ((kinds & Kind_Bit(is)) == 0) continue;
			place -= Weight_Of(is, round);
			if (place <= 0) return(is);
		}
		return(last);
	}

	// ---- Feet ----

	/*
	 * A foot lies on level ground beside the low rock of a slope. Slope: the sides on which that rock lies. Feet: the sides on
	 * which the next foot follows. The set begins with these for full slopes; the same for half slopes follow.
	 */
	struct FootShape
	{
		unsigned Slope;
		unsigned Feet;
	};

	constexpr int FOOT_KINDS = 12;
	constexpr FootShape FEET[FOOT_KINDS] = {
		{Bit(NORTH), Bit(WEST) | Bit(EAST)}, {Bit(NORTH), Bit(EAST)}, {Bit(NORTH), Bit(WEST)}, {Bit(NORTH), 0},
		{Bit(WEST), Bit(NORTH) | Bit(SOUTH)}, {Bit(WEST), Bit(SOUTH)}, {Bit(WEST), Bit(NORTH)}, {Bit(WEST), 0},
		{Bit(NORTH) | Bit(WEST), Bit(EAST) | Bit(SOUTH)}, {Bit(NORTH) | Bit(WEST), Bit(EAST)}, {Bit(NORTH) | Bit(WEST), Bit(SOUTH)}, {Bit(NORTH) | Bit(WEST), 0}
	};
	constexpr int LONG_FEET = 2 * FOOT_KINDS;	// then two of two cells along x and two along y, and the same for half slopes
	constexpr int FOOT_COUNT = 32;

	// The number of a foot in its set, -1 when there is none of that kind.
	constexpr int Foot_Piece(Stock set, unsigned slope, unsigned feet)
	{
		for (int kind = 0; kind < FOOT_KINDS; kind++) {
			if (FEET[kind].Slope == slope && FEET[kind].Feet == feet) return(kind + (set == Stock::HALF ? FOOT_KINDS : 0));
		}
		return(-1);
	}

	constexpr int Long_Foot(Stock set, bool is_along_x, int which)
	{
		return(LONG_FEET + (set == Stock::HALF ? 4 : 0) + (is_along_x ? 0 : 2) + which);
	}


	// ---- The ground ----

	// What opening a cell belongs to: ramps (full or half) and tunnel mouths let slope runs meet them.
	enum class OpeningKind : unsigned char { NONE, RAMP, MOUTH };

	struct Spot
	{
		int Height = 0;
		int Piece = -1;				// counted from 0, of the plain cliff or half cliff here
		int Sub = 0;
		Stock Set = Stock::NONE;	// which of the two sets it is of
		Stock Slope = Stock::NONE;	// the rock at the foot of a slope that has been laid here
		Stock Face = Stock::NONE;	// any rock of one, on the rim too
		SlopeKind Kind = SlopeKind::NONE;	// what that slope or foot is made of
		OpeningKind Opening = OpeningKind::NONE;	// cell of a full/half ramp or tunnel mouth
		bool IsFootless = false;	// tunnel mouth approach: feet, steps, and falling pieces stay off
		bool IsFar = false;			// it falls away from the viewer
		bool IsFoot = false;
		bool IsFixedFoot = false;	// a foot that has to lie here, beside a landslide
		bool IsSlide = false;		// a cell of a landslide's tile
		bool IsSlideFoot = false;	// the row of it the feet beside go on into
		bool IsTaken = false;		// rim of a slope with a landslide in it: the next slope keeps away
		bool IsKept = false;		// no slope and no foot comes on it or beside it
		bool IsOpen = false;		// units can go here
		bool IsClosed = false;		// the ground itself keeps them out, whatever stands on it
		bool IsFree = false;		// a foot could lie here
		int Ramp = 0;				// RampType
		bool IsSoft = false;		// plain ground a stepped escarpment may take (rmgsteps.h), open or behind a cliff, with a tree on it or not
		bool IsFirm = false;		// no stepped escarpment comes near
		bool IsBand = false;		// one that has been laid there
		bool IsWet = false;			// water or swamp
		bool IsCoast = false;		// the shore of the sea
		int Tree = 0;				// the number of the tree that stands here, TREE01 and on
	};

	struct Ground
	{
		int Width = 0;
		int Height = 0;
		std::vector<Spot> Spots;
		RMGSymmetry::Mode Symmetry = RMGSymmetry::Mode::None;
		int Sum = 0;				// RMGSymmetry::Center_Sum

		void Set_Size(int width, int height)
		{
			Width = width;
			Height = height;
			Spots.assign((std::size_t)width * height, Spot());
		}
		bool Is_Inside(int x, int y) const { return(x >= 0 && y >= 0 && x < Width && y < Height); }
		int Index(int x, int y) const { return(y * Width + x); }
		Spot & At(int x, int y) { return(Spots[(std::size_t)Index(x, y)]); }
		Spot const & At(int x, int y) const { return(Seen(x, y)); }
		// A cell that is only looked at. It may lie outside.
		Spot const & Seen(int x, int y) const
		{
			static Spot const OUTSIDE;
			return(Is_Inside(x, y) ? Spots[(std::size_t)Index(x, y)] : OUTSIDE);
		}
		int Copies() const { return(RMGSymmetry::Copy_Count(Symmetry)); }
		RMGSymmetry::Point Copy_Of(int x, int y, int copy) const { return(RMGSymmetry::Transform_Cell({x, y}, Sum, Symmetry, copy)); }
		bool Is_Near_Kept(int x, int y) const
		{
			for (int dy = -1; dy <= 1; dy++) {
				for (int dx = -1; dx <= 1; dx++) {
					if (!Is_Inside(x + dx, y + dy) || At(x + dx, y + dy).IsKept) return(true);
				}
			}
			return(false);
		}
		bool Is_Near_Footless(int x, int y) const
		{
			for (int dy = -1; dy <= 1; dy++) {
				for (int dx = -1; dx <= 1; dx++) {
					if (!Is_Inside(x + dx, y + dy)) return(true);
					Spot const & spot = At(x + dx, y + dy);
					if (spot.IsKept || spot.IsFootless || spot.Opening != OpeningKind::NONE) return(true);
				}
			}
			return(false);
		}
		bool Is_Near_Firm(int x, int y) const
		{
			for (int dy = -1; dy <= 1; dy++) {
				for (int dx = -1; dx <= 1; dx++) {
					if (!Is_Inside(x + dx, y + dy) || At(x + dx, y + dy).IsFirm) return(true);
				}
			}
			return(false);
		}
	};

	// A cell as it is laid: a piece of the slope sets, or of the plain set where a straight piece was cut in two.
	struct LaidCell
	{
		int X;
		int Y;
		Stock Set;
		bool IsSlope;
		int Piece;
		int Sub;
		SlopeKind Kind = SlopeKind::ROCK;
	};


	// ---- Lines of cliff ----

	// One side of a cell on the rim to which the ground falls.
	struct Face
	{
		int X;
		int Y;
		int Side;
	};

	/*
	 * All the lines along which the ground falls by the height of one of the two sets. A line runs clockwise round its high ground.
	 */
	class Lines
	{
	public:
		Lines(Ground const & ground, Stock set) : Of(ground), Set(set), Drop(Levels_Of(set)), Numbers(ground.Spots.size() * SIDES, -1)
		{
			for (int pass = 0; pass < 2; pass++) {
				// Lines with a beginning first; what is left goes round a whole plateau.
				for (int y = 0; y < Of.Height; y++) {
					for (int x = 0; x < Of.Width; x++) {
						for (int side = 0; side < SIDES; side++) {
							Face face = {x, y, side};
							Face other;
							if (!Is_Face(face) || Number(face) >= 0 || (pass == 0 && Before(face, other))) continue;
							for (bool is_more = true; is_more;) {
								Numbers[Key(face)] = (int)Faces.size();
								Faces.push_back(face);
								is_more = After(face, other) && Number(other) < 0;
								face = other;
							}
							Lasts.resize(Faces.size(), (int)Faces.size() - 1);
						}
					}
				}
			}
			Read_Cells();
		}

		std::vector<Face> Faces;		// line after line
		std::vector<int> Lasts;			// for each face the last one of its line

		// The cells of rock a face stands on, and the faces a cell of rock belongs to.
		std::vector<int> const & Rock_Of(int face) const { return(Touched[(std::size_t)face]); }
		std::vector<int> const & Faces_Of(int cell) const { return(Touching[(std::size_t)cell]); }

		int Number(Face const & face) const { return(Of.Is_Inside(face.X, face.Y) ? Numbers[Key(face)] : -1); }

		/*
		 * The face in the place a copy of this one has on a symmetric map, or right beside it: the copies of a cliff are not alike to
		 * the cell everywhere.
		 */
		int Copy_Of(int face, int copy) const
		{
			Face const & own = Faces[face];
			RMGSymmetry::Point const at = Of.Copy_Of(own.X, own.Y, copy);
			int const side = RMGRoads::Turned(own.Side, copy);
			constexpr Offset PLACES[] = {{0, 0}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
			for (Offset const & place : PLACES) {
				int const number = Number({at.X + place.X, at.Y + place.Y, side});
				if (number >= 0) return(number);
			}
			return(-1);
		}

		// The faces beside this one on its line, -1 where the line ends. One that goes round a plateau has no ends.
		int Next(int face) const
		{
			Face other;
			return(face < Lasts[face] ? face + 1 : After(Faces[face], other) ? Number(other) : -1);
		}
		int Previous(int face) const
		{
			Face other;
			return(face > 0 && Lasts[face - 1] == Lasts[face] ? face - 1 : Before(Faces[face], other) ? Number(other) : -1);
		}

		// Is there rock of the set where this face has it? Behind the hill that is the rim alone.
		bool Is_Rock(int face) const
		{
			Face const & at = Faces[face];
			Offset const down = Step(at.Side);
			return(at.Side == SOUTH || at.Side == EAST ? Of.At(at.X + down.X, at.Y + down.Y).Set == Set : Of.At(at.X, at.Y).Set == Set);
		}

		// Opening kind of the rock cell belonging to this face, if it is a closed cell of a ramp or tunnel mouth.
		OpeningKind Opening_Of(int face) const
		{
			if (face < 0 || face >= (int)Faces.size()) return(OpeningKind::NONE);
			Face const & at = Faces[face];
			Offset const down = Step(at.Side);
			Spot const & spot = (at.Side == SOUTH || at.Side == EAST) ? Of.At(at.X + down.X, at.Y + down.Y) : Of.At(at.X, at.Y);
			return(spot.IsClosed ? spot.Opening : OpeningKind::NONE);
		}

		bool Is_Opening_Rock(int face) const
		{
			return(Opening_Of(face) != OpeningKind::NONE);
		}

		// Does a slope here keep off everything that has to stay?
		bool Is_Clear(int face) const
		{
			Face const & at = Faces[face];
			Offset const down = Step(at.Side);
			return(!Of.Is_Near_Kept(at.X, at.Y) && !Of.Is_Near_Kept(at.X + down.X, at.Y + down.Y));
		}

		/*
		 * The straight piece a face belongs to, when its rim and its foot are of one. Its upper corner comes back in x and y. The
		 * generator lays halves of the pieces two cells long as well, so the other half need not be there.
		 */
		int Straight_At(int face, int & x, int & y) const
		{
			Face const & at = Faces[face];
			Spot const & spot = Of.At(at.X, at.Y);
			if (spot.Set != Set || spot.Piece < 0 || spot.Piece >= PIECES || Edge_Of(spot.Piece) != at.Side || !Is_High(spot.Piece, spot.Sub)) return(-1);
			Shape const & shape = SHAPES[spot.Piece];
			x = at.X - spot.Sub % shape.Width;
			y = at.Y - spot.Sub / shape.Width;
			Offset const down = Step(at.Side);
			bool const has_foot = at.Side == SOUTH || at.Side == EAST;
			return(!has_foot || Is_Part(at.X + down.X, at.Y + down.Y, spot.Piece, x, y) ? spot.Piece : -1);
		}

		// Is this cell a part of the piece whose upper corner lies there?
		bool Is_Part(int x, int y, int piece, int left, int top) const
		{
			Spot const & spot = Of.At(x, y);
			return(spot.Set == Set && spot.Piece == piece && spot.Sub == (y - top) * SHAPES[piece].Width + x - left);
		}

		/*
		 * The cells of a slope from one face to another of the same line, ends counted in. None when it cannot stand there: at the ends
		 * a straight piece is wanted and more cliff of the set behind it, and no rock of the slope may belong to a face or a piece
		 * outside it.
		 */
		std::vector<LaidCell> Cells_Of(int from, int to) const
		{
			std::vector<LaidCell> cells;
			int corners[2][2];
			for (int face = from; face <= to; face++) {
				if (!Is_Rock(face) || !Is_Clear(face)) return(cells);
			}
			for (int end = 0; end < 2; end++) {
				if (Straight_At(end == 0 ? from : to, corners[end][0], corners[end][1]) < 0) return(cells);
				int const beyond = end == 0 ? Previous(from) : Next(to);
				if (beyond < 0 || (beyond >= from && beyond <= to) || (!Is_Rock(beyond) && !Is_Opening_Rock(beyond))) return(cells);
			}

			std::vector<int> own;
			for (int face = from; face <= to; face++) {
				for (int const cell : Touched[face]) {
					if (std::find(own.begin(), own.end(), cell) == own.end()) own.push_back(cell);
				}
			}
			for (int const cell : own) {
				if (Of.Is_Near_Kept(cell % Of.Width, cell / Of.Width)) return(cells);
				for (int const face : Touching[cell]) {
					if (face < from || face > to) return(cells);
				}
			}

			auto cut = [&](int number, int x, int y, int sub, bool is_slope, int towards) {
				// The single straight piece in the place of one half of a longer one.
				int const edge = Faces[number].Side;
				int const single = Single_Of(edge);
				cells.push_back({x, y, Set, is_slope, is_slope && towards != NO_SIDE ? End_Piece(edge, towards) : single, sub});
			};
			std::vector<int> done;
			for (int end = 0; end < 2; end++) {
				int const number = end == 0 ? from : to;
				Face const & at = Faces[number];
				Offset const down = Step(at.Side);
				int const beyond = end == 0 ? Previous(from) : Next(to);
				OpeningKind const beyond_open = Is_Rock(beyond) ? OpeningKind::NONE : Opening_Of(beyond);
				bool const is_flank = beyond_open == OpeningKind::RAMP && (at.Side == SOUTH || at.Side == EAST);
				int const towards = is_flank ? NO_SIDE : (end == 0 ? (at.Side + 1) % SIDES : (at.Side + 3) % SIDES);
				bool const has_foot = at.Side == SOUTH || at.Side == EAST;
				cut(number, at.X, at.Y, 0, true, towards);
				done.push_back(Of.Index(at.X, at.Y));
				if (has_foot) {
					cut(number, at.X + down.X, at.Y + down.Y, 1, true, towards);
					done.push_back(Of.Index(at.X + down.X, at.Y + down.Y));
				}
				// The other half of a piece of two cells: inside the slope or beyond it.
				int const piece = Of.At(at.X, at.Y).Piece;
				Shape const & shape = SHAPES[piece];
				bool const is_x = at.Side == NORTH || at.Side == SOUTH;
				if ((is_x ? shape.Width : shape.Height) > 1) {
					int const x = is_x ? corners[end][0] * 2 + 1 - at.X : at.X;
					int const y = is_x ? at.Y : corners[end][1] * 2 + 1 - at.Y;
					bool const is_there = Is_Part(x, y, piece, corners[end][0], corners[end][1])
						&& (!has_foot || Is_Part(x + down.X, y + down.Y, piece, corners[end][0], corners[end][1]));
					if (is_there && std::find(done.begin(), done.end(), Of.Index(x, y)) == done.end()) {
						bool const is_inside = std::find(own.begin(), own.end(), Of.Index(x, y)) != own.end();
						cut(number, x, y, 0, is_inside, NO_SIDE);
						done.push_back(Of.Index(x, y));
						if (has_foot) {
							cut(number, x + down.X, y + down.Y, 1, is_inside, NO_SIDE);
							done.push_back(Of.Index(x + down.X, y + down.Y));
						}
					}
				}
			}

			for (int const cell : own) {
				if (std::find(done.begin(), done.end(), cell) != done.end()) continue;
				int const x = cell % Of.Width;
				int const y = cell / Of.Width;
				Spot const & spot = Of.At(x, y);
				Shape const & shape = SHAPES[spot.Piece];
				int const left = x - spot.Sub % shape.Width;
				int const top = y - spot.Sub / shape.Width;
				for (int sub = 0; sub < shape.Width * shape.Height; sub++) {
					int const px = left + sub % shape.Width;
					int const py = top + sub / shape.Width;
					if (Is_Part(px, py, spot.Piece, left, top) && std::find(own.begin(), own.end(), Of.Index(px, py)) == own.end()) {
						cells.clear();
						return(cells);
					}
				}
				cells.push_back({x, y, Set, true, spot.Piece, spot.Sub});
			}
			return(cells);
		}

	private:
		std::size_t Key(Face const & face) const { return((std::size_t)Of.Index(face.X, face.Y) * SIDES + face.Side); }

		bool Is_Face(Face const & face) const
		{
			Offset const down = Step(face.Side);
			return(Of.Is_Inside(face.X, face.Y) && Of.Is_Inside(face.X + down.X, face.Y + down.Y)
				&& Of.At(face.X, face.Y).Height - Of.At(face.X + down.X, face.Y + down.Y).Height == Drop);
		}

		// The next face of the line along `turn`, where it goes on to the right (1) or to the left (3).
		bool Beside(Face const & face, int turn, Face & other) const
		{
			int const along = (face.Side + turn) % SIDES;
			Offset const on = Step(along);
			Offset const down = Step(face.Side);
			other = {face.X, face.Y, along};
			if (Is_Face(other)) return(true);
			if (Of.At(face.X + on.X, face.Y + on.Y).Height != Of.At(face.X, face.Y).Height) return(false);
			other = {face.X + on.X, face.Y + on.Y, face.Side};
			if (Is_Face(other)) return(true);
			other = {face.X + on.X + down.X, face.Y + on.Y + down.Y, Opposite(along)};
			return(Is_Face(other) && Of.At(other.X, other.Y).Height == Of.At(face.X, face.Y).Height);
		}

		bool After(Face const & face, Face & other) const { return(Beside(face, 1, other)); }
		bool Before(Face const & face, Face & other) const { return(Beside(face, 3, other)); }

		// Which rock each face stands on, the rock in the corner it makes with the next one included, and the other way round.
		void Read_Cells()
		{
			Touched.resize(Faces.size());
			Touching.resize(Of.Spots.size());
			auto touch = [&](int face, int x, int y) {
				if (Of.At(x, y).Set != Set) return;
				Touched[face].push_back(Of.Index(x, y));
				Touching[Of.Index(x, y)].push_back(face);
			};
			for (int face = 0; face < (int)Faces.size(); face++) {
				Face const & at = Faces[face];
				Offset const down = Step(at.Side);
				touch(face, at.X, at.Y);
				touch(face, at.X + down.X, at.Y + down.Y);
				Face next;
				if (!After(at, next) || next.Side == at.Side) continue;
				Offset const on = Step((at.Side + 1) % SIDES);
				int const other = Number(next);
				bool const is_cape = next.X == at.X && next.Y == at.Y;
				int const x = at.X + on.X + (is_cape ? down.X : 0);
				int const y = at.Y + on.Y + (is_cape ? down.Y : 0);
				touch(face, x, y);
				if (other >= 0) touch(other, x, y);
			}
		}

		Ground const & Of;
		Stock Set;
		int Drop;
		std::vector<int> Numbers;
		std::vector<std::vector<int>> Touched;
		std::vector<std::vector<int>> Touching;
	};


	// What a pass has laid.
	struct Count
	{
		int Runs = 0;
		int Faces = 0;		// cells of line that are slopes now
		int All = 0;		// and all there were
	};

	// Tells the ground of the cells of slopes.
	inline void Take_Cells(Ground & ground, std::vector<LaidCell> const & cells)
	{
		for (LaidCell const & cell : cells) {
			Spot & spot = ground.At(cell.X, cell.Y);
			spot.Piece = cell.IsSlope ? -1 : cell.Piece;
			spot.Sub = cell.Sub;
			if (cell.IsSlope) {
				int const further = cell.Set == Stock::FULL ? HalfCliff::FURTHER_SLOPES : HalfCliff::FURTHER_HALF_SLOPES;
				int const plain = HalfCliff::Plain_Piece(further, cell.Piece).Piece;
				spot.Set = Stock::NONE;
				spot.Slope = Is_Low(plain, cell.Sub) ? cell.Set : Stock::NONE;
				spot.Face = cell.Set;
				spot.Kind = cell.Kind;
				spot.IsFar = SHAPES[plain].Low == 0;
			}
		}
	}

	// Looks round a slope and all its copies.
	inline Surroundings Look_Round(Ground const & ground, std::vector<LaidCell> const & cells)
	{
		std::vector<int> seen;
		for (std::size_t i = 0; i < cells.size(); i += 4) {
			for (int y = std::max(cells[i].Y - LOOK_ROUND, 0); y <= std::min(cells[i].Y + LOOK_ROUND, ground.Height - 1); y++) {
				for (int x = std::max(cells[i].X - LOOK_ROUND, 0); x <= std::min(cells[i].X + LOOK_ROUND, ground.Width - 1); x++) {
					seen.push_back(ground.Index(x, y));
				}
			}
		}
		std::sort(seen.begin(), seen.end());
		seen.erase(std::unique(seen.begin(), seen.end()), seen.end());
		int trees = 0;
		int wet = 0;
		int coast = 0;
		for (int const cell : seen) {
			Spot const & spot = ground.Spots[(std::size_t)cell];
			trees += spot.Tree != 0 ? 1 : 0;
			wet += spot.IsWet ? 1 : 0;
			coast += spot.IsCoast ? 1 : 0;
		}
		int const all = std::max((int)seen.size(), 1);
		return(Surroundings{trees * 100 / all, wet * 100 / all, coast * 100 / all});
	}

	/*
	 * Puts slopes in the place of parts of the cliffs of one set, on every side of a symmetric map or nowhere. The cells are added to
	 * `laid`, and the ground knows of them afterwards. is_within: only faces that belong to a stepped escarpment, or only others.
	 * kinds: what the slopes may be made of. Each is of one kind from end to end, and so are its copies.
	 */
	template<class Roll>
	Count Lay_Slopes(Ground & ground, Stock set, std::vector<LaidCell> & laid, Roll && roll, int share = SHARE, bool is_within = false, unsigned kinds = ROCK_ALONE, std::vector<std::size_t> * run_ends = nullptr, bool prefer_openings = false)
	{
		int const run_most = kinds == ROCK_ALONE ? RUN_MOST : RUN_MOST_KINDS;
		Lines const lines(ground, set);
		std::vector<unsigned char> is_used(lines.Faces.size());
		std::vector<int> places;
		struct OpeningStart { int Face; bool Forward; };
		std::vector<OpeningStart> opening_starts;
		for (int face = 0; face < (int)lines.Faces.size(); face++) {
			is_used[face] = ground.At(lines.Faces[face].X, lines.Faces[face].Y).IsTaken ? 1 : 0;
		}
		Count count;
		for (int face = 0; face < (int)lines.Faces.size(); face++) {
			if (!lines.Is_Rock(face) || ground.At(lines.Faces[face].X, lines.Faces[face].Y).IsBand != is_within) continue;
			count.All++;
			int x;
			int y;
			if (lines.Is_Clear(face) && lines.Straight_At(face, x, y) >= 0) {
				places.push_back(face);
				if (prefer_openings && is_used[face] == 0) {
					int const prev = lines.Previous(face);
					int const next = lines.Next(face);
					if (prev >= 0 && !lines.Is_Rock(prev) && lines.Is_Opening_Rock(prev)) {
						opening_starts.push_back({face, true});
					} else if (next >= 0 && !lines.Is_Rock(next) && lines.Is_Opening_Rock(next)) {
						opening_starts.push_back({face, false});
					}
				}
			}
		}
		int const wanted = count.All * share / 100;
		if (places.empty()) return(count);

		std::vector<LaidCell> all;
		std::vector<int> taken;
		int opening_attempts = 0;
		for (int tries = wanted * TRIES; tries > 0 && count.Faces + RUN_LEAST * ground.Copies() <= wanted; tries--) {
			bool const use_opening = prefer_openings && !opening_starts.empty() && ((count.Runs / std::max(1, ground.Copies())) % 2 == 0)
				&& opening_attempts < (int)opening_starts.size() * 2;
			int anchor_from = 0;
			int anchor_to = 0;
			bool anchor_end = false;
			int length = 0;
			if (use_opening) {
				opening_attempts++;
				OpeningStart const & entry = opening_starts[(std::size_t)roll(0, (int)opening_starts.size() - 1)];
				if (entry.Forward) {
					anchor_from = entry.Face;
					length = std::min(roll(RUN_LEAST, run_most), lines.Lasts[anchor_from] - anchor_from + 1);
				} else {
					anchor_end = true;
					anchor_to = entry.Face;
					int const want = roll(RUN_LEAST, run_most);
					int const line_last = lines.Lasts[anchor_to];
					int line_first = anchor_to;
					while (line_first > 0 && lines.Lasts[line_first - 1] == line_last) line_first--;
					length = std::min(want, anchor_to - line_first + 1);
				}
			} else {
				anchor_from = places[(std::size_t)roll(0, (int)places.size() - 1)];
				length = std::min(roll(RUN_LEAST, run_most), lines.Lasts[anchor_from] - anchor_from + 1);
			}
			length = std::min(length, std::max((wanted - count.Faces) / ground.Copies(), RUN_LEAST));
			for (; length >= RUN_LEAST; length--) {
				int const run_first = anchor_end ? anchor_to - length + 1 : anchor_from;
				int const run_last = anchor_end ? anchor_to : anchor_from + length - 1;
				// Every copy of the run, on its own line, which may run the other way round.
				std::vector<LaidCell> cells;
				taken.clear();
				bool is_good = true;
				int all_faces = 0;
				for (int copy = 0; copy < ground.Copies() && is_good; copy++) {
					int const ends[2] = {copy == 0 ? run_first : lines.Copy_Of(run_first, copy), copy == 0 ? run_last : lines.Copy_Of(run_last, copy)};
					is_good = ends[0] >= 0 && ends[1] >= 0;
					if (!is_good) break;
					// A copy may begin and end a cell before or behind, where its cliff is straight.
					int first = 0;
					int last = 0;
					std::vector<LaidCell> part;
					for (int place = 0; place < (copy == 0 ? 1 : 9) && part.empty(); place++) {
						constexpr int SHIFTS[] = {0, 1, -1};
						first = std::min(ends[0], ends[1]) + SHIFTS[place / 3];
						last = std::max(ends[0], ends[1]) + SHIFTS[place % 3];
						int const faces = last - first + 1;
						if (first < 0 || last >= (int)lines.Faces.size() || lines.Lasts[first] < last || faces < RUN_LEAST || std::abs(faces - length) > COPY_SLACK) continue;
						bool is_free = true;
						for (int face = first; is_free && face <= last; face++) {
							is_free = is_used[face] == 0;
						}
						// Along the line, which may go round a plateau and come back to the slope itself.
						int before = first;
						int behind = last;
						for (int away = 0; away < RUNS_APART && is_free; away++) {
							before = before < 0 ? -1 : lines.Previous(before);
							behind = behind < 0 ? -1 : lines.Next(behind);
							is_free = behind != first && (before < 0 || is_used[before] == 0) && (behind < 0 || is_used[behind] == 0);
						}
						if (is_free) part = lines.Cells_Of(first, last);
					}
					is_good = !part.empty();
					if (!is_good) break;
					all_faces += last - first + 1;
					cells.insert(cells.end(), part.begin(), part.end());
					for (int face = first; face <= last; face++) {
						is_used[face] = 1;
						taken.push_back(face);
					}
				}
				if (is_good) {
					SlopeKind const kind = (kinds & (kinds - 1)) == 0 ? Draw_Kind(kinds, {}, roll) : Draw_Kind(kinds, Look_Round(ground, cells), roll);
					for (LaidCell & cell : cells) cell.Kind = kind;
					all.insert(all.end(), cells.begin(), cells.end());
					if (run_ends != nullptr) run_ends->push_back(laid.size() + all.size());
					count.Runs += ground.Copies();
					count.Faces += all_faces;
					break;
				}
				for (int const face : taken) is_used[face] = 0;
			}
		}

		Take_Cells(ground, all);
		laid.insert(laid.end(), all.begin(), all.end());
		return(count);
	}


	/*
	 * May these cells be closed? All open ground beside them that hangs together now has to do so without them as well, from cell to
	 * cell and not only across corners. Where it does not, `parting` is told one of the cells to leave open.
	 */
	inline bool Is_Way_Left(Ground const & ground, std::vector<int> const & closing, int * parting = nullptr)
	{
		if (closing.empty()) return(true);
		int left = ground.Width;
		int top = ground.Height;
		int right = 0;
		int bottom = 0;
		for (int const cell : closing) {
			left = std::min(left, cell % ground.Width);
			right = std::max(right, cell % ground.Width);
			top = std::min(top, cell / ground.Width);
			bottom = std::max(bottom, cell / ground.Width);
		}
		left -= WAY_MARGIN;
		top -= WAY_MARGIN;
		int const width = right + WAY_MARGIN - left + 1;
		int const height = bottom + WAY_MARGIN - top + 1;

		std::vector<int> part[2];
		for (int after = 0; after < 2; after++) {
			auto is_open = [&](int x, int y) {
				return(x >= 0 && y >= 0 && x < width && y < height && ground.At(left + x, top + y).IsOpen
					&& (after == 0 || std::find(closing.begin(), closing.end(), ground.Index(left + x, top + y)) == closing.end()));
			};
			part[after].assign((std::size_t)width * height, 0);
			int parts = 0;
			for (int first = 0; first < width * height; first++) {
				if (part[after][first] != 0 || !is_open(first % width, first / width)) continue;
				std::vector<int> waiting(1, first);
				part[after][first] = ++parts;
				for (std::size_t i = 0; i < waiting.size(); i++) {
					int const x = waiting[i] % width;
					int const y = waiting[i] / width;
					int const own = ground.At(left + x, top + y).Height;
					for (int dy = -1; dy <= 1; dy++) {
						for (int dx = -1; dx <= 1; dx++) {
							if ((after == 1 && dx != 0 && dy != 0) || !is_open(x + dx, y + dy)) continue;
							int const next = (y + dy) * width + x + dx;
							int const rise = ground.At(left + x + dx, top + y + dy).Height - own;
							if (part[after][next] != 0 || rise > 1 || rise < -1) continue;
							part[after][next] = parts;
							waiting.push_back(next);
						}
					}
				}
			}
		}

		std::vector<int> goes_on((std::size_t)width * height + 1, 0);		// by the part it was of: the part it is of
		for (int const cell : closing) {
			for (int dy = -1; dy <= 1; dy++) {
				for (int dx = -1; dx <= 1; dx++) {
					int const at = (cell / ground.Width - top + dy) * width + cell % ground.Width - left + dx;
					if (part[1][at] == 0) continue;
					int & now = goes_on[part[0][at]];
					if (now != 0 && now != part[1][at]) {
						if (parting != nullptr) *parting = cell;
						return(false);
					}
					now = part[1][at];
				}
			}
		}
		return(true);
	}

	// A foot as it is laid.
	struct Foot
	{
		int X;
		int Y;
		int Piece;		// counted from 0 in the set of the feet
		int Sub;
		SlopeKind Kind = SlopeKind::ROCK;
	};

	// The sides on which the low rock of a slope of this set lies beside a cell, on its own level.
	inline unsigned Slope_Sides(Ground const & ground, int x, int y, Stock set)
	{
		unsigned sides = 0;
		for (int const side : {NORTH, WEST}) {
			Spot const & rock = ground.At(x + Step(side).X, y + Step(side).Y);
			if (rock.Slope == set && rock.Height == ground.At(x, y).Height) sides |= Bit(side);
		}
		return(sides);
	}

	// What the slope of this set beside a cell is made of. NONE where two kinds meet or there is no slope.
	inline SlopeKind Kind_Beside(Ground const & ground, int x, int y, Stock set)
	{
		unsigned const sides = Slope_Sides(ground, x, y, set);
		SlopeKind kind = SlopeKind::NONE;
		for (int const side : {NORTH, WEST}) {
			if ((sides & Bit(side)) == 0) continue;
			SlopeKind const other = ground.At(x + Step(side).X, y + Step(side).Y).Kind;
			if (kind != SlopeKind::NONE && other != kind) return(SlopeKind::NONE);
			kind = other;
		}
		return(kind);
	}

	/*
	 * Lays feet before the slopes of a set. A foot needs free ground with open ground in front of it, and closes no way. On a symmetric
	 * map it lies where every copy of its cell gets one too or is closed already, as the ground behind a full cliff is.
	 * kinds: those there are feet of. Before half slopes of fallen rock there is not always a foot, before all others where one can lie.
	 */
	template<class Roll>
	std::vector<Foot> Lay_Feet(Ground & ground, Stock set, Roll && roll, unsigned kinds = ROCK_ALONE)
	{
		std::vector<unsigned char> is_foot(ground.Spots.size());
		std::vector<SlopeKind> is_of(ground.Spots.size(), SlopeKind::NONE);
		auto is_place = [&](int x, int y) {
			unsigned const slope = Slope_Sides(ground, x, y, set);
			Spot const & spot = ground.At(x, y);
			if ((kinds & Kind_Bit(is_of[(std::size_t)ground.Index(x, y)])) == 0) return(false);
			if (spot.IsFixedFoot) return(true);
			if (slope == 0 || !spot.IsFree || !spot.IsOpen || ground.Is_Near_Footless(x, y)) return(false);
			int const dx = (slope & Bit(WEST)) != 0 ? 1 : 0;
			int const dy = (slope & Bit(NORTH)) != 0 ? 1 : 0;
			for (int away = 1; away <= FOOT_ROOM; away++) {
				Spot const & before = ground.Seen(x + dx * away, y + dy * away);
				if (!before.IsOpen || before.Height != spot.Height) return(false);
			}
			return(true);
		};
		for (int y = 0; y < ground.Height; y++) {
			for (int x = 0; x < ground.Width; x++) {
				is_of[(std::size_t)ground.Index(x, y)] = Kind_Beside(ground, x, y, set);
				is_foot[(std::size_t)ground.Index(x, y)] = is_place(x, y) ? 1 : 0;
			}
		}

		auto feet_beside = [&](int x, int y) {
			unsigned sides = 0;
			for (int side = 0; side < SIDES; side++) {
				int const bx = x + Step(side).X;
				int const by = y + Step(side).Y;
				if (!ground.Is_Inside(bx, by) || ground.At(bx, by).Height != ground.At(x, y).Height) continue;
				std::size_t const beside = (std::size_t)ground.Index(bx, by);
				bool const is_same = is_foot[beside] != 0 && is_of[beside] == is_of[(std::size_t)ground.Index(x, y)];
				if (is_same || (ground.At(x, y).IsFixedFoot && ground.At(bx, by).IsSlideFoot)) sides |= Bit(side);
			}
			return(sides);
		};
		auto piece_of = [&](int x, int y) { return(Foot_Piece(set, Slope_Sides(ground, x, y, set), feet_beside(x, y))); };

		// A cell without a piece, or with an open copy, is no place, which can leave its neighbours without one.
		auto settle = [&]() {
			for (bool is_changed = true; is_changed;) {
				is_changed = false;
				for (int y = 0; y < ground.Height; y++) {
					for (int x = 0; x < ground.Width; x++) {
						unsigned char & foot = is_foot[(std::size_t)ground.Index(x, y)];
						if (foot == 0 || ground.At(x, y).IsFixedFoot) continue;
						bool is_good = piece_of(x, y) >= 0;
						for (int copy = 1; copy < ground.Copies() && is_good; copy++) {
							RMGSymmetry::Point const at = ground.Copy_Of(x, y, copy);
							is_good = ground.Is_Inside(at.X, at.Y) && (is_foot[(std::size_t)ground.Index(at.X, at.Y)] != 0 || ground.At(at.X, at.Y).IsClosed);
						}
						if (!is_good) {
							foot = 0;
							is_changed = true;
						}
					}
				}
			}
		};
		settle();

		// Strip by strip: the feet that hang together, over a corner too, with all their copies. A strip that closes a way
		// loses a foot at that place and is looked at again.
		enum : unsigned char { NOT_ASKED, WANTED, UNWANTED };
		std::vector<unsigned char> is_seen(ground.Spots.size());
		for (std::size_t cell = 0; cell < is_seen.size(); cell++) is_seen[cell] = ground.Spots[cell].IsFixedFoot ? 1 : 0;
		std::vector<unsigned char> wish(ground.Spots.size(), set == Stock::FULL ? WANTED : NOT_ASKED);
		for (int first = 0; first < (int)is_foot.size(); first++) {
			if (is_foot[first] == 0 || is_seen[first] != 0) continue;
			std::vector<int> strip(1, first);
			is_seen[first] = 1;
			for (std::size_t i = 0; i < strip.size(); i++) {
				int const x = strip[i] % ground.Width;
				int const y = strip[i] / ground.Width;
				auto add = [&](int ax, int ay) {
					if (!ground.Is_Inside(ax, ay)) return;
					int const cell = ground.Index(ax, ay);
					if (is_foot[cell] == 0 || is_seen[cell] != 0) return;
					is_seen[cell] = 1;
					strip.push_back(cell);
				};
				for (int dy = -1; dy <= 1; dy++) {
					for (int dx = -1; dx <= 1; dx++) add(x + dx, y + dy);
				}
				for (int copy = 1; copy < ground.Copies(); copy++) {
					RMGSymmetry::Point const at = ground.Copy_Of(x, y, copy);
					add(at.X, at.Y);
				}
			}
			if (wish[first] == NOT_ASKED) {
				unsigned char const answer = is_of[(std::size_t)first] != SlopeKind::ROCK || roll(0, 99) < HALF_FEET ? WANTED : UNWANTED;
				for (int const cell : strip) wish[cell] = answer;
			}
			// Each part of a strip lies somewhere else on a symmetric map; the ground between them says nothing about a way.
			bool is_good = wish[first] == WANTED;
			int parting = -1;
			std::vector<unsigned char> is_checked(strip.size());
			for (std::size_t i = 0; i < strip.size() && is_good; i++) {
				if (is_checked[i] != 0) continue;
				std::vector<int> part(1, strip[i]);
				is_checked[i] = 1;
				for (std::size_t k = 0; k < part.size(); k++) {
					for (std::size_t n = 0; n < strip.size(); n++) {
						int const dx = strip[n] % ground.Width - part[k] % ground.Width;
						int const dy = strip[n] / ground.Width - part[k] / ground.Width;
						if (is_checked[n] == 0 && dx >= -2 * WAY_MARGIN && dx <= 2 * WAY_MARGIN && dy >= -2 * WAY_MARGIN && dy <= 2 * WAY_MARGIN) {
							is_checked[n] = 1;
							part.push_back(strip[n]);
						}
					}
				}
				is_good = Is_Way_Left(ground, part, &parting);
			}
			if (parting >= 0) {
				for (int copy = 0; copy < ground.Copies(); copy++) {
					RMGSymmetry::Point const at = ground.Copy_Of(parting % ground.Width, parting / ground.Width, copy);
					is_foot[(std::size_t)ground.Index(at.X, at.Y)] = 0;
				}
				settle();
				for (int const cell : strip) is_seen[(std::size_t)cell] = 0;
				first = *std::min_element(strip.begin(), strip.end()) - 1;
				continue;
			}
			for (int const cell : strip) {
				if (is_good) {
					ground.Spots[(std::size_t)cell].IsOpen = false;
					ground.Spots[(std::size_t)cell].IsClosed = true;
				} else {
					is_foot[(std::size_t)cell] = 0;
				}
			}
		}

		std::vector<Foot> feet;
		std::vector<unsigned char> is_done(ground.Spots.size());
		for (int y = 0; y < ground.Height; y++) {
			for (int x = 0; x < ground.Width; x++) {
				int const cell = ground.Index(x, y);
				if (is_foot[cell] == 0 || is_done[cell] != 0) continue;
				int const piece = piece_of(x, y);
				int const kind = piece % FOOT_KINDS;
				is_done[cell] = 1;
				ground.Spots[(std::size_t)cell].IsFree = false;
				ground.Spots[(std::size_t)cell].IsFoot = true;
				ground.Spots[(std::size_t)cell].Kind = is_of[(std::size_t)cell];
				ground.Spots[(std::size_t)cell].Face = set;
				// Two cells before a straight slope take one long piece now and then.
				if (kind == 0 || kind == 4) {
					int const next = kind == 0 ? cell + 1 : cell + ground.Width;
					if (is_foot[next] != 0 && is_done[next] == 0 && piece_of(next % ground.Width, next / ground.Width) == piece && roll(0, 2) == 0) {
						int const both = Long_Foot(set, kind == 0, roll(0, 1));
						is_done[next] = 1;
						ground.Spots[(std::size_t)next].IsFree = false;
						ground.Spots[(std::size_t)next].IsFoot = true;
						ground.Spots[(std::size_t)next].Kind = is_of[(std::size_t)next];
						ground.Spots[(std::size_t)next].Face = set;
						feet.push_back({x, y, both, 0, is_of[(std::size_t)cell]});
						feet.push_back({next % ground.Width, next / ground.Width, both, 1, is_of[(std::size_t)next]});
						continue;
					}
				}
				feet.push_back({x, y, piece, 0, is_of[(std::size_t)cell]});
			}
		}
		return(feet);
	}
}
