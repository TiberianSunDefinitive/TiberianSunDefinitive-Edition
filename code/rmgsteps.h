/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rampcorners.h"
#include "rmgslopes.h"
#include "rmgwaywindow.h"

#include <algorithm>
#include <array>
#include <climits>
#include <utility>
#include <vector>

// Rules of the random map generator for the stepped escarpments: which parts of its cliffs become a band of rock several
// cells wide, where the ground comes down from the rim in steps with shelves between them, and which piece lies on each cell.
//
// A band is a field of heights at the corners of the cells. Two corners a side apart differ by one level at most, so each
// cell has the corners of one of the ramps or is level, and every outline can be laid. The high ground keeps its cells; the
// band takes ground from the low side, and all of it is closed. A full cliff keeps a face of two levels at the top, the half
// cliff's, which stands on the first shelf, or loses its face altogether, as a half cliff does.
//
// Whole numbers only, and every choice comes from the caller's roll(min, max), as in rmgslopes.h.

namespace RMGSteps
{
	using RMGRoads::EAST;
	using RMGRoads::NORTH;
	using RMGRoads::Offset;
	using RMGRoads::Opposite;
	using RMGRoads::SIDES;
	using RMGRoads::SOUTH;
	using RMGRoads::Step;
	using RMGRoads::WEST;
	using RMGSlopes::Face;
	using RMGSlopes::Ground;
	using RMGSlopes::Lines;
	using RMGSlopes::Spot;
	using RMGSlopes::POCKET;
	using RMGSlopes::Stock;
	using RMGSlopes::WayWindow;

	constexpr int SHARE = 60;			// of a hundred cells of cliff with room before them so many get a band, where they can; about half do
	constexpr int END = 3;				// cells of an end on straight cliff, along the cliff
	constexpr int MIDDLE_LEAST = 2;		// cells of a band between its ends
	constexpr int RUN_LEAST = 2 * END + MIDDLE_LEAST;		// with shorter ends too
	constexpr int RUN_MOST = 64;
	constexpr int RUNS_APART = 4;		// cells of plain cliff between two bands
	constexpr int REACH = 6;			// cells a band goes out from the foot of the old face at most
	constexpr int KEPT_ROOM = 2;		// cells between a band and what stays as it is
	constexpr int FRONT_ROOM = 1;		// open cells before the narrowest band a place must have room for
	constexpr std::size_t LASTS = 8;	// places tried for the other end of a band
	constexpr int BACK_MOST = 3;		// cells of a jog that faces away from the viewer in the middle of a band
	constexpr int TIGHT_MOST = 6;		// cells of cliff in a row without that room in a band: it is narrower there or not laid
	constexpr int WAY_MARGIN = 10;		// ground looked at round a band for the ways past it
	constexpr int WAY_WIDTHS = 3;		// ways three and five cells wide stay as wide as that
	constexpr int OPEN_LEAST = 5;		// cells a full band goes without a face, where it does
	constexpr int STEEP_LEAST = 3;		// and with one on both sides of that
	constexpr int OPEN_CHANCE = 60;		// of a hundred full bands that are long enough so many do
	constexpr int WANDER = 45;			// of a hundred cells along the cliff the line of a step moves on so many

	// What stands on a cell of a band.
	enum class Rock : unsigned char
	{
		STEP,			// a piece of the steps, by the ramp it has the corners of or one of the ends
		SHELF,			// a level piece; Piece: 0 one cell, 1 two along x, 2 two along y, 3 four
		HALF_CLIFF,
		CLIFF			// a straight piece that was cut in two
	};

	struct LaidCell
	{
		int X;
		int Y;
		int Height;
		Rock Is;
		int Piece;		// counted from 0
		int Sub;
	};

	constexpr int SHELF_WIDTHS[4] = {1, 2, 1, 2};
	constexpr int SHELF_HEIGHTS[4] = {1, 1, 2, 2};

	/*
	 * How a band ends. The ground comes down along the face from the first shelf to the foot of the cliff, a level a cell at most.
	 */
	enum class Tail : unsigned char
	{
		STRAIGHT,		// on three cells of straight cliff
		DIAGONAL,		// in one inner corner of a cliff that runs from corner to corner
		COUNT,
		NONE = COUNT
	};
	constexpr int TAILS = (int)Tail::COUNT;

	// Which of them there are pieces for, by a bit for each.
	constexpr unsigned Tail_Bit(Tail tail) { return(1u << (int)tail); }
	constexpr unsigned STRAIGHT_TAILS = Tail_Bit(Tail::STRAIGHT);
	constexpr unsigned ALL_TAILS = STRAIGHT_TAILS | Tail_Bit(Tail::DIAGONAL);

	constexpr int TAIL_FACES[TAILS] = {END, 2};			// cells of the line an end takes

	// Levels of the ground in a straight end over the foot of the cliff, at the four places between its cells from the plain cliff on: on
	// the line of the face and one cell before it.
	constexpr int END_AT_FACE[END + 1] = {0, 1, 2, 2};
	constexpr int END_BEFORE[END + 1] = {0, 0, 1, 2};

	// The piece of a straight end before a face to the south or to the east. Towards: the side on which the band goes on.
	constexpr int End_Piece(bool is_half, int edge, int towards)
	{
		return(HalfCliff::STEP_ENDS + (is_half ? 4 : 0) + (edge == SOUTH ? 0 : 2) + (towards == NORTH || towards == WEST ? 0 : 1));
	}

	/*
	 * And of a diagonal one, the low cell in the corner. first: the side of the first of its two faces in the order of the line; they fall
	 * to the south and the east, to the east and the north or to the west and the south. is_first: the band goes on behind them in that order.
	 */
	constexpr int Diagonal_Piece(bool is_half, int first, bool is_first)
	{
		return(HalfCliff::STEP_DIAGONAL_ENDS + (is_half ? 6 : 0) + (first == SOUTH ? 0 : first == EAST ? 2 : 4) + (is_first ? 1 : 0));
	}

	// The low cells of a straight end, by its number less STEP_ENDS and modulo 4, along x or y: their ramps.
	constexpr int END_RAMPS[4][END] = {{11, 15, 7}, {8, 16, 12}, {11, 15, 7}, {6, 14, 10}};
	// And of the diagonal ones, by their number less STEP_DIAGONAL_ENDS and modulo 6.
	constexpr int DIAGONAL_RAMPS[6] = {16, 14, 15, 13, 13, 15};

	// The slot of a low cell of a straight end. The cells of the rim are the other three.
	constexpr int End_Slot(int kind, int place) { return(kind < 2 ? END + place : place * 2 + 1); }

	// The ramp with these corners (top, right, bottom, left of the cell), lowest one 0. 0 for level ground, -1 for none.
	inline int Ramp_Of(std::array<int, 4> const & corners)
	{
		for (int ramp = 0; ramp < RampCorners::COUNT; ramp++) {
			bool is_it = true;
			for (int n = 0; n < RampCorners::CORNERS; n++) is_it = is_it && RampCorners::Levels[ramp][n] == corners[(std::size_t)n];
			if (is_it) return(ramp);
		}
		return(-1);
	}

	// The corners of a cell in that order.
	constexpr Offset CORNERS[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};


	// ---- One band ----

	// How a cell of the line is treated.
	enum class Part : unsigned char
	{
		END,			// an end piece, from the plain face to one of two levels, or to none before a half cliff
		DIAGONAL_END,	// an end whose rim belongs to the cells beside it
		INNER_END,		// the same two levels higher, where a full band loses its face
		STEEP,			// a face of two levels
		OPEN			// no face
	};

	/*
	 * The lines of the steps along a band: for each cell of the cliff and each level over the low ground how many cells from the old
	 * face the ground is still that high.
	 */
	struct Plan
	{
		std::vector<Part> Parts;
		std::vector<std::array<int, 4>> Lines;		// by level, from 1

		int Length() const { return((int)Parts.size()); }
	};

	// The two ends of a band, by the order of the line.
	struct Ends
	{
		Tail First = Tail::NONE;
		Tail Last = Tail::NONE;

		bool Is_Whole() const { return(First != Tail::NONE && Last != Tail::NONE); }
		int Length() const { return(TAIL_FACES[(int)First] + TAIL_FACES[(int)Last]); }
	};

	constexpr Part Part_Of(Tail tail) { return(tail == Tail::DIAGONAL ? Part::DIAGONAL_END : Part::END); }

	// can_end: may an inner end begin at this cell of the run?
	template<class Roll, class Test>
	Plan Make_Plan(Stock set, int length, Ends const & ends, bool is_open_inside, Roll && roll, Test && can_end)
	{
		Plan plan;
		plan.Parts.assign((std::size_t)length, set == Stock::FULL ? Part::STEEP : Part::OPEN);
		for (int n = 0; n < TAIL_FACES[(int)ends.First]; n++) plan.Parts[(std::size_t)n] = Part_Of(ends.First);
		for (int n = 0; n < TAIL_FACES[(int)ends.Last]; n++) plan.Parts[(std::size_t)(length - 1 - n)] = Part_Of(ends.Last);
		if (set == Stock::FULL && is_open_inside) {
			std::vector<std::array<int, 2>> places;			// where the two inner ends can begin
			for (int first = TAIL_FACES[(int)ends.First] + STEEP_LEAST; first < length; first++) {
				if (!can_end(first)) continue;
				for (int last = first + END + OPEN_LEAST; last <= length - END - TAIL_FACES[(int)ends.Last] - STEEP_LEAST; last++) {
					if (can_end(last)) places.push_back({first, last});
				}
			}
			if (!places.empty()) {
				std::array<int, 2> const place = places[(std::size_t)roll(0, (int)places.size() - 1)];
				for (int n = place[0]; n < place[1] + END; n++) {
					plan.Parts[(std::size_t)n] = n < place[0] + END || n >= place[1] ? Part::INNER_END : Part::OPEN;
				}
			}
		}

		int const levels = RMGSlopes::Levels_Of(set);
		std::array<int, 4> now = {};
		plan.Lines.resize((std::size_t)length);
		for (int n = 0; n < length; n++) {
			bool const is_steep = set == Stock::FULL && plan.Parts[(std::size_t)n] != Part::OPEN;
			int const top = is_steep ? 2 : levels;
			int const nearest = is_steep ? 1 : 0;
			int const farthest = set == Stock::FULL ? REACH - 1 : 2;
			for (int level = 1; level <= 4; level++) {
				int & line = now[(std::size_t)level - 1];
				if (level > top) {
					line = -1;
					continue;
				}
				int const least_line = nearest + top - level;
				int const most_line = level == 1 ? farthest : now[(std::size_t)level - 2] - 1;
				if (n == 0 || line < 0) {
					line = roll(least_line, std::max(most_line, least_line));
				} else if (roll(0, 99) < WANDER) {
					line += roll(0, 1) * 2 - 1;
				}
				line = std::clamp(line, least_line, std::max(most_line, least_line));
			}
			plan.Lines[(std::size_t)n] = now;
		}
		return(plan);
	}

	// How many cells wide a band may be past the first try. A narrower one fits where the first has no room.
	constexpr int LIMITS[] = {REACH, 4, 3};


	/*
	 * Lays one band along a run of a line, for a look first: the ground stays as it is until Take is called.
	 */
	class Band
	{
	public:
		Band(Ground const & ground, Lines const & lines, Stock set) : Of(ground), Along(lines), Set(set) {}

		std::vector<LaidCell> Cells;		// the band
		std::vector<LaidCell> Beside;		// plain cliff that was cut at its ends

		/*
		 * is_turned: the plan belongs to a copy whose line runs the other way. first: the place in the plan of the first cell.
		 */
		template<class Roll>
		bool Lay(int from, int to, Ends const & ends, Plan const & plan, bool is_turned, int limit, Roll && roll)
		{
			Cells.clear();
			Beside.clear();
			From = from;
			To = to;
			Both = ends;
			int const length = to - from + 1;
			Parts.resize((std::size_t)length);
			for (int n = 0; n < length; n++) Parts[(std::size_t)n] = plan.Parts[(std::size_t)Place(plan, length, n, is_turned)];
			// Copies are a cell longer or shorter now and then, and may end in another way.
			for (Part & part : Parts) part = part != Part::END && part != Part::DIAGONAL_END ? part : Set == Stock::FULL ? Part::STEEP : Part::OPEN;
			for (int n = 0; n < TAIL_FACES[(int)ends.First]; n++) Parts[(std::size_t)n] = Part_Of(ends.First);
			for (int n = 0; n < TAIL_FACES[(int)ends.Last]; n++) Parts[(std::size_t)(length - 1 - n)] = Part_Of(ends.Last);
			if (!Are_Inner_Ends_Straight()) return(false);

			Face const & start = Along.Faces[(std::size_t)from];
			Top = Of.At(start.X, start.Y).Height;
			Low = Top - RMGSlopes::Levels_Of(Set);
			Open_Window();
			if (!Read_Rock() || !Fix_Heights()) return(false);
			if (!Bound()) return(false);
			Shape(plan, is_turned, limit);
			if (!Fill_Pockets()) return(false);
			for (int radius = 0; radius < WAY_WIDTHS; radius++) {
				if (!Ways().Is_Way_Left(radius)) return(false);
			}
			if (!Make_Field_Cells(roll)) return(false);
			Make_Straight_Steep(roll);
			return(true);
		}

		// The ground knows of the band from here on.
		static void Take(Ground & ground, std::vector<LaidCell> const & cells, bool is_band)
		{
			for (LaidCell const & cell : cells) {
				Spot & spot = ground.At(cell.X, cell.Y);
				spot.Height = cell.Height;
				spot.Ramp = cell.Is == Rock::STEP && cell.Piece < HalfCliff::STEP_SHAPES ? cell.Piece + 1 : 0;
				spot.Set = cell.Is == Rock::HALF_CLIFF ? Stock::HALF : cell.Is == Rock::CLIFF ? Stock::FULL : Stock::NONE;
				spot.Piece = spot.Set == Stock::NONE ? -1 : cell.Piece;
				spot.Sub = cell.Sub;
				spot.IsOpen = false;
				spot.IsClosed = true;
				spot.IsFree = false;
				spot.IsSoft = false;
				spot.IsBand = is_band;
			}
		}

		// Two faces in a corner of the low ground, and beyond each of them its cell of the rim turns away.
		static bool Is_Diagonal_Tail(Ground const & ground, Lines const & lines, Stock set, int first)
		{
			if (first < 1 || first + 2 >= (int)lines.Faces.size() || lines.Lasts[(std::size_t)first - 1] != lines.Lasts[(std::size_t)first + 2]) return(false);
			Face const & at = lines.Faces[(std::size_t)first];
			Face const & other = lines.Faces[(std::size_t)first + 1];
			Offset const down = Step(at.Side);
			Offset const on = Step((at.Side + 1) % SIDES);
			if (other.Side != (at.Side + 3) % SIDES || other.X != at.X + down.X + on.X || other.Y != at.Y + down.Y + on.Y) return(false);
			Face const & before = lines.Faces[(std::size_t)first - 1];
			Face const & behind = lines.Faces[(std::size_t)first + 2];
			if (before.X != at.X || before.Y != at.Y || behind.X != other.X || behind.Y != other.Y) return(false);
			if (ground.At(at.X, at.Y).Set != set || ground.At(other.X, other.Y).Set != set) return(false);
			// The rock in the corner. Where both faces are turned from the viewer there is none.
			Spot const & low = ground.At(at.X + down.X, at.Y + down.Y);
			if (Has_Foot(at) || Has_Foot(other)) {
				if (low.Set != set || low.Height != ground.At(at.X, at.Y).Height - RMGSlopes::Levels_Of(set)) return(false);
				for (int const face : lines.Faces_Of(ground.Index(at.X + down.X, at.Y + down.Y))) {
					if (face != first && face != first + 1) return(false);
				}
			}
			// The ground before the corners on both sides gets a slope.
			return(ground.At(at.X + down.X - on.X, at.Y + down.Y - on.Y).IsSoft && ground.At(other.X + down.X - on.X, other.Y + down.Y - on.Y).IsSoft);
		}

		/*
		 * Does the cliff have the shape of such an end from this cell of the line on, with no rock in it that belongs to a cell beside it?
		 */
		static bool Is_Tail(Ground const & ground, Lines const & lines, Stock set, Tail tail, int first)
		{
			int const last = first + TAIL_FACES[(int)tail] - 1;
			if (first < 0 || last >= (int)lines.Faces.size() || lines.Lasts[(std::size_t)first] != lines.Lasts[(std::size_t)last]) return(false);
			if (tail == Tail::DIAGONAL) return(Is_Diagonal_Tail(ground, lines, set, first));
			for (int face = first; face <= last; face++) {
				int x;
				int y;
				if (lines.Faces[(std::size_t)face].Side != lines.Faces[(std::size_t)first].Side || lines.Straight_At(face, x, y) < 0) return(false);
				for (int const cell : lines.Rock_Of(face)) {
					for (int const other : lines.Faces_Of(cell)) {
						if (other < first || other > last) return(false);
					}
				}
			}
			return(true);
		}

		// The place in the plan of a cell of the run.
		static int Place(Plan const & plan, int length, int n, bool is_turned)
		{
			int const place = is_turned ? length - 1 - n : n;
			return(length == plan.Length() ? place : std::clamp(place * plan.Length() / length, 0, plan.Length() - 1));
		}

		/*
		 * Is there room for the narrowest band before this cell of the line, with open ground left in front of it?
		 */
		static bool Has_Room(Ground const & ground, Lines const & lines, Stock set, int face)
		{
			Face const & at = lines.Faces[(std::size_t)face];
			Offset const down = Step(at.Side);
			int const low = ground.At(at.X, at.Y).Height - RMGSlopes::Levels_Of(set);
			int const width = set == Stock::FULL ? 3 : 2;
			for (int away = 1; away <= width + FRONT_ROOM; away++) {
				Spot const & spot = ground.At(at.X + down.X * away, at.Y + down.Y * away);
				if (spot.Set == set && spot.Height == low) continue;			// the foot of the cliff, or of its other wing in a corner
				if (away <= width ? !spot.IsSoft : spot.IsClosed && spot.Height == low) return(false);
				if (spot.Height < low - 1 || spot.Height > low + 1) return(false);
			}
			return(true);
		}

	private:
		enum class Kind : unsigned char
		{
			OTHER,		// ground that stays
			HIGH,		// what is as high as the rim or higher
			SOFT,		// ground the band may take
			FIELD,		// ground it has to take
			PIECE		// rock at the foot of a face that stays
		};
		static constexpr int UNSET = INT_MIN;

		int Cell_At(int x, int y) const { return((y - WindowY) * WindowWidth + x - WindowX); }
		bool Is_In_Window(int x, int y) const { return(x >= WindowX && y >= WindowY && x < WindowX + WindowWidth && y < WindowY + WindowHeight); }
		int Corner_At(int x, int y) const { return((y - WindowY) * (WindowWidth + 1) + x - WindowX); }

		// The two corners of a cell of the line at its foot, in the order of the line.
		static void Line_Corners(Face const & face, int (&x)[2], int (&y)[2])
		{
			switch (face.Side) {
			case SOUTH: x[0] = face.X + 1; y[0] = face.Y + 1; x[1] = face.X; y[1] = face.Y + 1; break;
			case EAST: x[0] = face.X + 1; y[0] = face.Y; x[1] = face.X + 1; y[1] = face.Y + 1; break;
			case NORTH: x[0] = face.X; y[0] = face.Y; x[1] = face.X + 1; y[1] = face.Y; break;
			default: x[0] = face.X; y[0] = face.Y + 1; x[1] = face.X; y[1] = face.Y; break;
			}
		}

		static bool Has_Foot(Face const & face) { return(face.Side == SOUTH || face.Side == EAST); }

		// Each stretch of inner end cells stands on straight cliff.
		bool Are_Inner_Ends_Straight() const
		{
			int const length = (int)Parts.size();
			for (int n = 0; n < length; n++) {
				if (Parts[(std::size_t)n] != Part::INNER_END) continue;
				if (n + END > length || !Is_Tail(Of, Along, Set, Tail::STRAIGHT, From + n)) return(false);
				for (int k = 0; k < END; k++) {
					if (Parts[(std::size_t)(n + k)] != Part::INNER_END) return(false);
				}
				n += END - 1;
			}
			return(true);
		}

		void Open_Window()
		{
			int left = Of.Width;
			int top = Of.Height;
			int right = 0;
			int bottom = 0;
			for (int number = From; number <= To; number++) {
				Face const & face = Along.Faces[(std::size_t)number];
				left = std::min(left, face.X);
				right = std::max(right, face.X);
				top = std::min(top, face.Y);
				bottom = std::max(bottom, face.Y);
			}
			int const margin = REACH + WAY_MARGIN;
			WindowX = left - margin;
			WindowY = top - margin;
			WindowWidth = right - left + 1 + 2 * margin;
			WindowHeight = bottom - top + 1 + 2 * margin;
			std::size_t const cells = (std::size_t)WindowWidth * WindowHeight;
			std::size_t const corners = (std::size_t)(WindowWidth + 1) * (WindowHeight + 1);
			Kinds.assign(cells, Kind::OTHER);
			Fixed.assign(corners, UNSET);
			Stands.assign(corners, UNSET);
			Taken.assign(cells, 0);
			for (int y = WindowY; y < WindowY + WindowHeight; y++) {
				for (int x = WindowX; x < WindowX + WindowWidth; x++) {
					Spot const & spot = Of.At(x, y);
					if (Of.Is_Inside(x, y) && spot.IsSoft && spot.Height < Top) {
						Kinds[(std::size_t)Cell_At(x, y)] = Kind::SOFT;
					} else if (Of.Is_Inside(x, y) && spot.Height >= Top) {
						Kinds[(std::size_t)Cell_At(x, y)] = Kind::HIGH;
					}
				}
			}
		}

		// Gives a corner its height. False when it has another one already.
		bool Fix(int x, int y, int height)
		{
			int & fixed = Fixed[(std::size_t)Corner_At(x, y)];
			if (fixed != UNSET && fixed != height) return(false);
			fixed = height;
			return(true);
		}

		bool Is_Beside_Diagonal(int cell) const
		{
			for (int const face : Along.Faces_Of(cell)) {
				if (face >= From && face <= To && Parts[(std::size_t)(face - From)] == Part::DIAGONAL_END) return(true);
			}
			return(false);
		}

		// The one cell such an end lays.
		bool Is_Diagonal_Foot(int cell) const
		{
			std::vector<int> const & faces = Along.Faces_Of(cell);
			return(faces.size() == 2 && !RMGSlopes::Is_High(Of.Spots[(std::size_t)cell].Piece, Of.Spots[(std::size_t)cell].Sub) && Is_Beside_Diagonal(cell)
				&& std::all_of(faces.begin(), faces.end(), [&](int face) { return(face >= From && face <= To && Parts[(std::size_t)(face - From)] == Part::DIAGONAL_END); }));
		}

		// What becomes of each cell of rock the run stands on.
		bool Read_Rock()
		{
			std::vector<int> own;
			std::vector<Part> parts;
			for (int number = From; number <= To; number++) {
				Part const part = Parts[(std::size_t)(number - From)];
				if (part == Part::DIAGONAL_END) continue;			// its one cell is laid by Make_Ends
				for (int const cell : Along.Rock_Of(number)) {
					if (std::find(own.begin(), own.end(), cell) != own.end()) continue;
					for (int const other : Along.Faces_Of(cell)) {
						if (other < From || other > To) return(false);
						Part const beside = Parts[(std::size_t)(other - From)];
						if (beside != part && beside != Part::DIAGONAL_END) return(false);
					}
					own.push_back(cell);
					parts.push_back(part);
				}
			}

			StraightSteep.clear();
			std::vector<int> straight;
			std::vector<int> corners;
			for (int number = From; number <= To; number++) {
				Face const & face = Along.Faces[(std::size_t)number];
				Offset const down = Step(face.Side);
				Part const part = Parts[(std::size_t)(number - From)];
				int left;
				int top;
				int const piece = Along.Straight_At(number, left, top);
				int const foot = Cell_At(face.X + down.X, face.Y + down.Y);
				if (part != Part::OPEN) {
					if (Has_Foot(face)) {
						Kinds[(std::size_t)foot] = Kind::PIECE;
					} else {
						// In a corner that cell may hold rock of the next piece.
						Spot const & spot = Of.At(face.X + down.X, face.Y + down.Y);
						bool const is_rock = spot.Set == Set && spot.Height == Low;
						if (!is_rock && Kinds[(std::size_t)foot] != Kind::SOFT && Kinds[(std::size_t)foot] != Kind::FIELD) return(false);
						if (is_rock) {
							corners.push_back(foot);
						} else {
							Kinds[(std::size_t)foot] = Kind::FIELD;
						}
					}
				}
				if (piece < 0 || part == Part::DIAGONAL_END) continue;
				straight.push_back(Of.Index(face.X, face.Y));
				if (Has_Foot(face)) straight.push_back(Of.Index(face.X + down.X, face.Y + down.Y));
				if (part == Part::STEEP) StraightSteep.push_back(number);

				// The other half of a piece of two cells, when the run or this part of it ends between them.
				RMGSlopes::Shape const & shape = RMGSlopes::SHAPES[piece];
				bool const is_x = face.Side == NORTH || face.Side == SOUTH;
				if ((is_x ? shape.Width : shape.Height) > 1) {
					int const x = is_x ? left * 2 + 1 - face.X : face.X;
					int const y = is_x ? face.Y : top * 2 + 1 - face.Y;
					int const other = Along.Number({x, y, face.Side});
					if ((other < From || other > To) && Along.Is_Part(x, y, piece, left, top)) {
						Rock const is = Set == Stock::FULL ? Rock::CLIFF : Rock::HALF_CLIFF;
						Beside.push_back({x, y, Top, is, RMGSlopes::Single_Of(face.Side), 0});
						if (Has_Foot(face)) Beside.push_back({x + down.X, y + down.Y, Low, is, RMGSlopes::Single_Of(face.Side), 1});
					}
				}
			}

			for (std::size_t n = 0; n < own.size(); n++) {
				int const x = own[n] % Of.Width;
				int const y = own[n] / Of.Width;
				Spot const & spot = Of.At(x, y);
				if (Of.Is_Near_Firm(x, y) || spot.Piece < 0 || spot.Piece >= RMGSlopes::PIECES) return(false);
				RMGSlopes::Shape const & shape = RMGSlopes::SHAPES[spot.Piece];
				bool const is_high = RMGSlopes::Is_High(spot.Piece, spot.Sub);
				bool const is_straight = std::find(straight.begin(), straight.end(), own[n]) != straight.end();
				if (!is_straight) {
					int const left = x - spot.Sub % shape.Width;
					int const top = y - spot.Sub / shape.Width;
					for (int sub = 0; sub < shape.Width * shape.Height; sub++) {
						int const px = left + sub % shape.Width;
						int const py = top + sub / shape.Width;
						int const cell = Of.Index(px, py);
						if (Along.Is_Part(px, py, spot.Piece, left, top) && std::find(own.begin(), own.end(), cell) == own.end() && !Is_Diagonal_Foot(cell)) return(false);
					}
				}
				if (parts[n] == Part::OPEN && is_high && Is_Beside_Diagonal(own[n])) {
					// Its one side comes down with the end.
					Cells.push_back({x, y, Top, Rock::SHELF, 0, 0});
				} else if (parts[n] == Part::OPEN) {
					Kinds[(std::size_t)Cell_At(x, y)] = Kind::FIELD;
					if (is_high) {
						for (Offset const & corner : CORNERS) {
							if (!Fix(x + corner.X, y + corner.Y, Top)) return(false);
						}
					}
				} else if (!is_high) {
					Kinds[(std::size_t)Cell_At(x, y)] = Kind::PIECE;
				}
				if (!is_straight && parts[n] == Part::STEEP) {
					Cells.push_back({x, y, is_high ? Top : Top - HalfCliff::LEVELS, Rock::HALF_CLIFF, spot.Piece, spot.Sub});
				}
			}
			if (!Make_Ends()) return(false);
			for (int const foot : corners) {
				if (Kinds[(std::size_t)foot] != Kind::PIECE) return(false);
			}
			return(true);
		}

		// The end pieces and the heights at their corners. Behind a hill steps lie before the rim, which keeps a plain piece.
		bool Make_Ends()
		{
			if (!Make_End(Both.First, From, true) || !Make_End(Both.Last, To + 1 - TAIL_FACES[(int)Both.Last], false)) return(false);
			for (int number = From; number <= To; number++) {
				if (Parts[(std::size_t)(number - From)] != Part::INNER_END) continue;
				// The same two levels higher: one leads into the part without a face, one out of it.
				if (!Make_Straight_End(number, Parts[(std::size_t)(number + END - From)] == Part::OPEN, true)) return(false);
				number += END - 1;
			}
			return(true);
		}

		// is_first: the band goes on behind the end, not before it.
		bool Make_End(Tail tail, int number, bool is_first)
		{
			return(tail == Tail::DIAGONAL ? Make_Diagonal_End(number, is_first) : Make_Straight_End(number, is_first, false));
		}

		bool Make_Straight_End(int number, bool is_first, bool is_inner)
		{
			bool const is_half = Set == Stock::HALF || is_inner;
			int const base = Low + (is_inner ? HalfCliff::LEVELS : 0);
			Face const & edge = Along.Faces[(std::size_t)number];
			int const along = (edge.Side + 1) % SIDES;
			int const piece = End_Piece(is_half, edge.Side, is_first ? along : Opposite(along));
			Offset const down = Step(edge.Side);
			bool const is_x = edge.Side == NORTH || edge.Side == SOUTH;
			Face const & last = Along.Faces[(std::size_t)(number + END - 1)];
			int const left = std::min(edge.X, last.X);
			int const top = std::min(edge.Y, last.Y);
			for (int k = 0; k < END; k++) {
				Face const & face = Along.Faces[(std::size_t)(number + k)];
				int x[2];
				int y[2];
				Line_Corners(face, x, y);
				int lowest = INT_MAX;
				for (int n = 0; n < 2; n++) {
					int const place = is_first ? k + n : END - k - n;
					int const at_face = base + END_AT_FACE[place];
					int const before = base + END_BEFORE[place];
					if (!Fix(x[n], y[n], at_face) || !Fix(x[n] + down.X, y[n] + down.Y, before)) return(false);
					lowest = std::min(lowest, std::min(at_face, before));
				}
				if (Has_Foot(face)) {
					int const at = is_x ? face.X - left : face.Y - top;
					Cells.push_back({face.X, face.Y, Top, Rock::STEP, piece, is_x ? at : at * 2});
					Cells.push_back({face.X + down.X, face.Y + down.Y, lowest, Rock::STEP, piece, is_x ? END + at : at * 2 + 1});
				} else {
					Cells.push_back({face.X, face.Y, Top, is_half ? Rock::HALF_CLIFF : Rock::CLIFF, RMGSlopes::Single_Of(face.Side), 0});
				}
			}
			return(true);
		}

		// The low cell in the corner of two faces: two levels up where the band goes on, on the ground where plain cliff does, and one between.
		bool Make_Diagonal_End(int number, bool is_first)
		{
			Face const & at = Along.Faces[(std::size_t)number];
			Face const & other = Along.Faces[(std::size_t)number + 1];
			Offset const down = Step(at.Side);
			Offset const on = Step((at.Side + 1) % SIDES);
			int x[2];
			int y[2];
			Line_Corners(at, x, y);
			int far_x[2];
			int far_y[2];
			Line_Corners(other, far_x, far_y);
			if (!Fix(x[0], y[0], Low + (is_first ? 0 : 2)) || !Fix(x[1], y[1], Low + 1) || !Fix(far_x[1], far_y[1], Low + (is_first ? 2 : 0))
				|| !Fix(x[1] + down.X - on.X, y[1] + down.Y - on.Y, Low + 1)) return(false);
			int const low_x = at.X + down.X;
			int const low_y = at.Y + down.Y;
			if (!Has_Foot(at) && !Has_Foot(other)) return(true);
			if (Of.Is_Near_Firm(low_x, low_y)) return(false);
			Kinds[(std::size_t)Cell_At(low_x, low_y)] = Kind::PIECE;
			Cells.push_back({low_x, low_y, Low, Rock::STEP, Diagonal_Piece(Set == Stock::HALF, at.Side, is_first), 0});
			return(true);
		}

		// The heights that are settled: before a face, and where the ground stays.
		bool Fix_Heights()
		{
			int const steep = Top - HalfCliff::LEVELS;
			for (int number = From; number <= To; number++) {
				if (Parts[(std::size_t)(number - From)] != Part::STEEP) continue;
				Face const & face = Along.Faces[(std::size_t)number];
				Offset const down = Step(face.Side);
				for (Offset const & corner : CORNERS) {
					if (!Fix(face.X + down.X + corner.X, face.Y + down.Y + corner.Y, steep)) return(false);
				}
			}
			for (LaidCell const & cell : Cells) {		// rock in a corner that no side of the rim touches
				if (cell.Is != Rock::HALF_CLIFF || cell.Height != steep) continue;
				for (Offset const & corner : CORNERS) {
					if (!Fix(cell.X + corner.X, cell.Y + corner.Y, steep)) return(false);
				}
			}

			// The corners of the ground as it is. Where two cells do not agree about one, neither can be taken.
			auto is_field = [&](int cell) { return(Kinds[(std::size_t)cell] == Kind::SOFT || Kinds[(std::size_t)cell] == Kind::FIELD); };
			auto stand = [&](int x, int y, int n) {
				Spot const & spot = Of.At(x, y);
				bool const is_rock = Kinds[(std::size_t)Cell_At(x, y)] == Kind::FIELD && spot.Set != Stock::NONE;
				return(is_rock ? Low : spot.Height + RampCorners::Levels[spot.Ramp][n]);
			};
			std::vector<unsigned char> is_torn(Stands.size(), 0);
			for (int pass = 0; pass < 3; pass++) {
				for (int y = WindowY; y < WindowY + WindowHeight; y++) {
					for (int x = WindowX; x < WindowX + WindowWidth; x++) {
						Kind & kind = Kinds[(std::size_t)Cell_At(x, y)];
						for (int n = 0; n < 4 && is_field(Cell_At(x, y)); n++) {
							std::size_t const at = (std::size_t)Corner_At(x + CORNERS[n].X, y + CORNERS[n].Y);
							int const height = stand(x, y, n);
							if (pass == 1) {
								if (is_torn[at] == 0) continue;
								if (kind == Kind::FIELD) return(false);
								kind = Kind::OTHER;
							} else if (Stands[at] == UNSET) {
								Stands[at] = height;
							} else if (Stands[at] != height) {
								is_torn[at] = 1;
							}
						}
					}
				}
				if (pass == 1) Stands.assign(Stands.size(), UNSET);
			}
			// Where the rock of a face meets ground that stays, without a cell of the band between them, both are level with each other.
			for (int y = WindowY; y < WindowY + WindowHeight; y++) {
				for (int x = WindowX; x < WindowX + WindowWidth; x++) {
					if (Kinds[(std::size_t)Cell_At(x, y)] != Kind::OTHER || !Of.Is_Inside(x, y)) continue;
					Spot const & spot = Of.At(x, y);
					bool const is_rim = spot.Set != Stock::NONE && RMGSlopes::Is_High(spot.Piece, spot.Sub);
					for (int n = 0; n < 4; n++) {
						int const fixed = Fixed[(std::size_t)Corner_At(x + CORNERS[n].X, y + CORNERS[n].Y)];
						int const height = spot.Height + RampCorners::Levels[spot.Ramp][n];
						if (fixed != UNSET && fixed != height && !(is_rim && fixed < height)) return(false);
					}
				}
			}
			for (int y = WindowY; y < WindowY + WindowHeight; y++) {
				for (int x = WindowX; x < WindowX + WindowWidth; x++) {
					Kind const kind = Kinds[(std::size_t)Cell_At(x, y)];
					if (kind != Kind::OTHER) continue;
					for (Offset const & corner : CORNERS) {
						int const at = Corner_At(x + corner.X, y + corner.Y);
						if (Stands[(std::size_t)at] == UNSET) continue;
						if (Fixed[(std::size_t)at] != UNSET && Fixed[(std::size_t)at] != Stands[(std::size_t)at]) return(false);
						Fixed[(std::size_t)at] = Stands[(std::size_t)at];
					}
				}
			}
			// Along the edge of the window nothing moves.
			for (int x = WindowX; x <= WindowX + WindowWidth; x++) {
				for (int const y : {WindowY, WindowY + WindowHeight}) Fixed[(std::size_t)Corner_At(x, y)] = Stands[(std::size_t)Corner_At(x, y)];
			}
			for (int y = WindowY; y <= WindowY + WindowHeight; y++) {
				for (int const x : {WindowX, WindowX + WindowWidth}) Fixed[(std::size_t)Corner_At(x, y)] = Stands[(std::size_t)Corner_At(x, y)];
			}

			// The corners that hang together: along the sides of all cells the band may lie on.
			Sides.assign(Fixed.size(), 0);
			for (int y = WindowY; y < WindowY + WindowHeight; y++) {
				for (int x = WindowX; x < WindowX + WindowWidth; x++) {
					Kind const kind = Kinds[(std::size_t)Cell_At(x, y)];
					if (kind != Kind::SOFT && kind != Kind::FIELD && kind != Kind::PIECE) continue;
					Sides[(std::size_t)Corner_At(x, y)] |= 1 << EAST | 1 << SOUTH;
					Sides[(std::size_t)Corner_At(x + 1, y)] |= 1 << WEST | 1 << SOUTH;
					Sides[(std::size_t)Corner_At(x + 1, y + 1)] |= 1 << WEST | 1 << NORTH;
					Sides[(std::size_t)Corner_At(x, y + 1)] |= 1 << EAST | 1 << NORTH;
				}
			}
			return(true);
		}

		int Next_Corner(int corner, int side) const
		{
			Offset const step = Step(side);
			return(corner + step.Y * (WindowWidth + 1) + step.X);
		}

		// Lowers what stands more than a level over its neighbour. With sign -1 the other way round.
		void Settle(std::vector<int> & heights, int sign) const
		{
			std::vector<int> waiting;
			std::vector<unsigned char> is_waiting(heights.size(), 0);
			for (int corner = 0; corner < (int)heights.size(); corner++) {
				if (Sides[(std::size_t)corner] != 0 && heights[(std::size_t)corner] != UNSET) {
					waiting.push_back(corner);
					is_waiting[(std::size_t)corner] = 1;
				}
			}
			for (std::size_t i = 0; i < waiting.size(); i++) {
				int const corner = waiting[i];
				is_waiting[(std::size_t)corner] = 0;
				for (int side = 0; side < SIDES; side++) {
					if ((Sides[(std::size_t)corner] >> side & 1) == 0) continue;
					int const other = Next_Corner(corner, side);
					int const most = heights[(std::size_t)corner] + sign;
					int & height = heights[(std::size_t)other];
					if (height != UNSET && (height - most) * sign <= 0) continue;
					height = most;
					if (is_waiting[(std::size_t)other] == 0) {
						is_waiting[(std::size_t)other] = 1;
						waiting.push_back(other);
					}
				}
			}
		}

		// The highest and the lowest each corner can have. False when the settled ones do not go together.
		bool Bound()
		{
			Highest = Fixed;
			Lowest = Fixed;
			Settle(Highest, 1);
			Settle(Lowest, -1);
			for (std::size_t corner = 0; corner < Fixed.size(); corner++) {
				if (Sides[corner] != 0 && Fixed[corner] != UNSET && (Highest[corner] != Fixed[corner] || Lowest[corner] != Fixed[corner])) return(false);
			}
			return(true);
		}

		// The heights: the lines of the plan, as near as the ground lets them.
		void Shape(Plan const & plan, bool is_turned, int limit)
		{
			int const length = To - From + 1;
			std::vector<int> wish = Stands;
			std::vector<int> away(Fixed.size(), -1);
			std::vector<int> reached;
			for (int number = From; number <= To; number++) {
				int const place = Place(plan, length, number - From, is_turned);
				std::array<int, 4> lines = plan.Lines[(std::size_t)place];
				for (int n = 0; n < 4; n++) lines[(std::size_t)n] = std::min(lines[(std::size_t)n], limit - 1 - n);
				int x[2];
				int y[2];
				Line_Corners(Along.Faces[(std::size_t)number], x, y);
				reached.clear();
				for (int n = 0; n < 2; n++) {
					reached.push_back(Corner_At(x[n], y[n]));
					away[(std::size_t)reached.back()] = 0;
				}
				for (std::size_t i = 0; i < reached.size(); i++) {
					int const corner = reached[i];
					int const distance = away[(std::size_t)corner];
					int levels = 0;
					while (levels < 4 && lines[(std::size_t)levels] >= distance) levels++;
					wish[(std::size_t)corner] = std::max(wish[(std::size_t)corner], Low + levels);
					if (distance >= lines[0]) continue;
					for (int side = 0; side < SIDES; side++) {
						if ((Sides[(std::size_t)corner] >> side & 1) == 0) continue;
						int const other = Next_Corner(corner, side);
						if (away[(std::size_t)other] >= 0) continue;
						away[(std::size_t)other] = distance + 1;
						reached.push_back(other);
					}
				}
				for (int const corner : reached) away[(std::size_t)corner] = -1;
			}
			Settle(wish, 1);
			Heights = wish;
			for (std::size_t corner = 0; corner < Heights.size(); corner++) {
				if (Sides[corner] == 0) continue;
				if (Lowest[corner] != UNSET) Heights[corner] = std::max(Heights[corner], Lowest[corner]);
				if (Highest[corner] != UNSET) Heights[corner] = std::min(Heights[corner], Highest[corner]);
			}
			for (int y = WindowY; y < WindowY + WindowHeight; y++) {
				for (int x = WindowX; x < WindowX + WindowWidth; x++) {
					int const cell = Cell_At(x, y);
					bool is_taken = Kinds[(std::size_t)cell] == Kind::FIELD;
					if (Kinds[(std::size_t)cell] == Kind::SOFT) {
						for (Offset const & corner : CORNERS) {
							int const at = Corner_At(x + corner.X, y + corner.Y);
							is_taken = is_taken || Heights[(std::size_t)at] != Stands[(std::size_t)at];
						}
					}
					Taken[(std::size_t)cell] = is_taken ? 1 : 0;
				}
			}
		}

		// ---- Ways past the band ----

		WayWindow Ways() const { return(WayWindow{Of, WindowX, WindowY, WindowWidth, WindowHeight, Taken}); }

		// Small ground the band shuts in becomes a part of it. False when it parts more than that.
		bool Fill_Pockets()
		{
			WayWindow const ways = Ways();
			std::vector<int> sizes[2];
			std::vector<int> const before = ways.Find_Parts(ways.Open_Cells(0, false), WayWindow::Slits::ALL, sizes[0]);
			std::vector<int> const after = ways.Find_Parts(ways.Open_Cells(0, true), WayWindow::Slits::OLD, sizes[1]);
			std::vector<int> largest(sizes[0].size(), 0);
			for (std::size_t cell = 0; cell < after.size(); cell++) {
				if (after[cell] == 0) continue;
				int & part = largest[(std::size_t)before[cell]];
				if (sizes[1][(std::size_t)after[cell]] > sizes[1][(std::size_t)part]) part = after[cell];
			}
			for (std::size_t cell = 0; cell < after.size(); cell++) {
				if (after[cell] == 0) continue;
				int const size = sizes[1][(std::size_t)after[cell]];
				if (after[cell] == largest[(std::size_t)before[cell]] && (size > POCKET || size == sizes[0][(std::size_t)before[cell]])) continue;
				if (size > POCKET || Kinds[cell] != Kind::SOFT) return(false);
				Taken[cell] = 1;
			}
			return(true);
		}

		// ---- Pieces ----

		// The piece for each cell of the field, by the heights at its corners.
		template<class Roll>
		bool Make_Field_Cells(Roll && roll)
		{
			std::vector<int> level(Taken.size(), UNSET);
			for (int y = WindowY; y < WindowY + WindowHeight; y++) {
				for (int x = WindowX; x < WindowX + WindowWidth; x++) {
					int const cell = Cell_At(x, y);
					if (Taken[(std::size_t)cell] == 0) continue;
					std::array<int, 4> corners;
					for (int n = 0; n < 4; n++) corners[(std::size_t)n] = Heights[(std::size_t)Corner_At(x + CORNERS[n].X, y + CORNERS[n].Y)];
					int const lowest = *std::min_element(corners.begin(), corners.end());
					for (int & corner : corners) corner -= lowest;
					int const ramp = Ramp_Of(corners);
					if (ramp < 0) return(false);
					if (ramp == 0) {
						level[(std::size_t)cell] = lowest;
					} else {
						Cells.push_back({x, y, lowest, Rock::STEP, ramp - 1, 0});
					}
				}
			}
			for (int y = 0; y < WindowHeight; y++) {
				for (int x = 0; x < WindowWidth; x++) {
					int const cell = y * WindowWidth + x;
					int const height = level[(std::size_t)cell];
					if (height == UNSET) continue;
					auto is_level = [&](int dx, int dy) { return(x + dx < WindowWidth && y + dy < WindowHeight && level[(std::size_t)(cell + dy * WindowWidth + dx)] == height); };
					int piece = 0;
					if (is_level(1, 0) && is_level(0, 1) && is_level(1, 1) && roll(0, 3) != 0) {
						piece = 3;
					} else if (is_level(1, 0) && roll(0, 2) != 0) {
						piece = 1;
					} else if (is_level(0, 1) && roll(0, 2) != 0) {
						piece = 2;
					}
					for (int sub = 0; sub < SHELF_WIDTHS[piece] * SHELF_HEIGHTS[piece]; sub++) {
						int const dx = sub % SHELF_WIDTHS[piece];
						int const dy = sub / SHELF_WIDTHS[piece];
						level[(std::size_t)(cell + dy * WindowWidth + dx)] = UNSET;
						Cells.push_back({WindowX + x + dx, WindowY + y + dy, height, Rock::SHELF, piece, sub});
					}
				}
			}
			return(true);
		}

		// Half cliffs of one and of two cells along the straight parts that keep a face.
		template<class Roll>
		void Make_Straight_Steep(Roll && roll)
		{
			for (std::size_t n = 0; n < StraightSteep.size(); n++) {
				Face const & face = Along.Faces[(std::size_t)StraightSteep[n]];
				Offset const on = Step((face.Side + 1) % SIDES);
				Offset const down = Step(face.Side);
				bool is_long = false;
				if (n + 1 < StraightSteep.size()) {
					Face const & next = Along.Faces[(std::size_t)StraightSteep[n + 1]];
					is_long = next.Side == face.Side && next.X == face.X + on.X && next.Y == face.Y + on.Y && roll(0, 2) != 0;
				}
				int const single = RMGSlopes::Single_Of(face.Side);
				int const piece = is_long ? single - 1 - roll(0, 2) : single;
				RMGSlopes::Shape const & shape = RMGSlopes::SHAPES[piece];
				int const left = is_long ? std::min(face.X, face.X + on.X) : face.X;
				int const top = is_long ? std::min(face.Y, face.Y + on.Y) : face.Y;
				for (int k = 0; k < (is_long ? 2 : 1); k++) {
					int const x = face.X + on.X * k;
					int const y = face.Y + on.Y * k;
					Cells.push_back({x, y, Top, Rock::HALF_CLIFF, piece, (y - top) * shape.Width + x - left});
					if (Has_Foot(face)) Cells.push_back({x + down.X, y + down.Y, Top - HalfCliff::LEVELS, Rock::HALF_CLIFF, piece, (y + down.Y - top) * shape.Width + x + down.X - left});
				}
				n += is_long ? 1 : 0;
			}
		}

		Ground const & Of;
		Lines const & Along;
		Stock Set;
		int From = 0;
		int To = 0;
		Ends Both;
		int Top = 0;		// level of the rim
		int Low = 0;		// and of the ground at the foot of the cliff
		int WindowX = 0;
		int WindowY = 0;
		int WindowWidth = 0;
		int WindowHeight = 0;
		std::vector<Part> Parts;
		std::vector<int> StraightSteep;
		std::vector<Kind> Kinds;				// by cell of the window
		std::vector<unsigned char> Taken;
		std::vector<int> Fixed;					// by corner
		std::vector<int> Stands;				// the ground before
		std::vector<int> Highest;
		std::vector<int> Lowest;
		std::vector<int> Heights;				// and with the band
		std::vector<unsigned char> Sides;		// by a bit for each side: does the next corner hang on this one?
	};


	// ---- A map ----

	struct Count
	{
		int Bands = 0;
		int Faces = 0;		// cells of cliff that have a band now
		int Room = 0;		// that had room for one
		int All = 0;		// and all there were
		int Taken = 0;		// cells of ground the bands took
	};

	// Keeps the bands off what stays as it is.
	inline void Keep_Off(Ground & ground)
	{
		std::vector<int> kept;
		for (int cell = 0; cell < (int)ground.Spots.size(); cell++) {
			if (ground.Spots[(std::size_t)cell].IsFirm) kept.push_back(cell);
		}
		for (int const cell : kept) {
			for (int dy = -KEPT_ROOM; dy <= KEPT_ROOM; dy++) {
				for (int dx = -KEPT_ROOM; dx <= KEPT_ROOM; dx++) {
					int const x = cell % ground.Width + dx;
					int const y = cell / ground.Width + dy;
					if (ground.Is_Inside(x, y)) ground.At(x, y).IsSoft = false;
				}
			}
		}
	}

	// Nothing else is laid on the bands or beside them from here on.
	inline void Close_Bands(Ground & ground)
	{
		for (Spot & spot : ground.Spots) spot.IsKept = spot.IsKept || spot.IsBand;
	}

	/*
	 * Puts bands in the place of parts of the cliffs of one set, on every side of a symmetric map or nowhere. Elsewhere a
	 * band stands on the sides that face the viewer, but for short jogs of the cliff. tails: the ends there are pieces for.
	 */
	template<class Roll>
	Count Lay_Bands(Ground & ground, Stock set, std::vector<LaidCell> & laid, Roll && roll, unsigned tails = ALL_TAILS, std::vector<std::size_t> * run_ends = nullptr)
	{
		Lines const lines(ground, set);
		Count count;
		int const all = (int)lines.Faces.size();
		std::vector<unsigned char> is_good((std::size_t)all, 0);		// the outer cells of an end need no more
		std::vector<unsigned char> has_room((std::size_t)all, 0);
		// Behind a hill most of a band would not be seen.
		auto is_back = [&](int face) {
			int const side = lines.Faces[(std::size_t)face].Side;
			return(ground.Copies() == 1 && side != SOUTH && side != EAST);
		};
		for (int face = 0; face < all; face++) {
			if (!lines.Is_Rock(face) || ground.At(lines.Faces[(std::size_t)face].X, lines.Faces[(std::size_t)face].Y).IsBand) continue;
			count.All++;
			int const side = lines.Faces[(std::size_t)face].Side;
			Face const & at = lines.Faces[(std::size_t)face];
			Offset const down = Step(side);
			if (ground.Is_Near_Firm(at.X, at.Y) || ground.Is_Near_Firm(at.X + down.X, at.Y + down.Y)) continue;
			is_good[(std::size_t)face] = 1;
			if (!Band::Has_Room(ground, lines, set, face)) continue;
			has_room[(std::size_t)face] = 1;
			if (!is_back(face)) count.Room++;
		}
		int const wanted = count.Room * SHARE / 100;
		if (count.Room == 0) return(count);

		Band band(ground, lines, set);
		std::vector<LaidCell> cells;
		std::vector<LaidCell> beside;
		std::vector<std::pair<int, Spot>> before;		// the ground under the copies laid so far
		std::vector<int> taken;
		std::vector<int> lasts;
		auto take = [&](std::vector<LaidCell> const & part, bool is_band) {
			for (LaidCell const & cell : part) before.push_back({ground.Index(cell.X, cell.Y), ground.At(cell.X, cell.Y)});
			Band::Take(ground, part, is_band);
		};
		auto is_same_line = [&](int face, int other) { return(face >= 0 && face < all && lines.Lasts[(std::size_t)face] == lines.Lasts[(std::size_t)other]); };
		auto is_free = [&](int face, int line) { return(is_same_line(face, line) && is_good[(std::size_t)face] != 0); };
		// May such an end begin here? One of the two sides of a diagonal corner may be turned from the viewer.
		auto is_end = [&](Tail tail, int at) {
			int const last = at + TAIL_FACES[(int)tail] - 1;
			for (int face = at; face <= last; face++) {
				if (!is_free(face, at) || (tail == Tail::STRAIGHT && is_back(face))) return(false);
			}
			return((!is_back(at) || !is_back(last)) && Band::Is_Tail(ground, lines, set, tail, at));
		};
		// The ends of a run, straight ones where they fit. can: may this one begin at that cell?
		auto find_ends = [&](int from, int to, auto && can) {
			Ends ends;
			for (int pair = 0; pair < TAILS * TAILS && !ends.Is_Whole(); pair++) {
				Ends const both = {(Tail)(pair / TAILS), (Tail)(pair % TAILS)};
				if ((tails & Tail_Bit(both.First)) == 0 || (tails & Tail_Bit(both.Last)) == 0 || to - from + 1 < both.Length() + MIDDLE_LEAST) continue;
				if (can(both.First, from) && can(both.Last, to + 1 - TAIL_FACES[(int)both.Last])) ends = both;
			}
			return(ends);
		};
		// The faces beside each on its line, also where it goes round a hill and comes back. Read before a band changes the heights.
		std::vector<int> previous((std::size_t)all);
		std::vector<int> next((std::size_t)all);
		for (int face = 0; face < all; face++) {
			previous[(std::size_t)face] = lines.Previous(face);
			next[(std::size_t)face] = lines.Next(face);
		}
		// Plain cliff goes on behind both ends.
		auto goes_on = [&](int from, int to) {
			int const beyond[2] = {previous[(std::size_t)from], next[(std::size_t)to]};
			for (int const face : beyond) {
				if (face < 0 || (face >= from && face <= to) || !lines.Is_Rock(face) || ground.At(lines.Faces[(std::size_t)face].X, lines.Faces[(std::size_t)face].Y).IsBand) return(false);
			}
			return(true);
		};
		// Every place where a band can begin is looked at once, in no order.
		std::vector<int> firsts;
		auto is_first = [&](int face) {
			for (int tail = 0; tail < TAILS; tail++) {
				if ((tails >> tail & 1) != 0 && is_end((Tail)tail, face) && goes_on(face, face + TAIL_FACES[tail] - 1)) return(true);
			}
			return(false);
		};
		for (int face = 0; face + RUN_LEAST <= all; face++) {
			if (is_first(face)) firsts.push_back(face);
		}
		for (int left = (int)firsts.size(); left > 0 && count.Faces + RUN_LEAST * ground.Copies() <= wanted + RUN_LEAST; left--) {
			std::swap(firsts[(std::size_t)roll(0, left - 1)], firsts[(std::size_t)left - 1]);
			int const first = firsts[(std::size_t)left - 1];
			// The longer one of two lengths.
			int const longest = std::clamp((wanted - count.Faces) / ground.Copies() + RUN_LEAST / 2, RUN_LEAST, RUN_MOST);
			int const one = roll(RUN_LEAST, longest);
			int const wish = std::max(one, roll(RUN_LEAST, longest));
			bool const is_open_inside = roll(0, 99) < OPEN_CHANCE;
			if (!is_first(first)) continue;
			lasts.clear();
			int back = 0;
			int tight = 0;
			for (int face = first + 1; face < first + RUN_MOST - END && is_free(face, first); face++) {
				back = is_back(face) ? back + 1 : 0;
				tight = has_room[(std::size_t)face] != 0 ? 0 : tight + 1;
				if (back > BACK_MOST || tight > TIGHT_MOST) break;
				for (int tail = 0; tail < TAILS; tail++) {
					int const last = face + TAIL_FACES[tail] - 1;
					if ((tails >> tail & 1) == 0 || last - first + 1 < RUN_LEAST || !is_end((Tail)tail, face) || std::find(lasts.begin(), lasts.end(), last) != lasts.end()) continue;
					if (goes_on(first, last) && find_ends(first, last, is_end).Is_Whole()) lasts.push_back(last);
				}
			}
			// The end that makes it nearest to the wanted length first.
			std::stable_sort(lasts.begin(), lasts.end(), [&](int a, int b) { return(std::abs(a - first + 1 - wish) < std::abs(b - first + 1 - wish)); });

			bool is_laid = false;
			for (std::size_t choice = 0; choice < lasts.size() && choice < LASTS && !is_laid; choice++) {
				int const last = lasts[choice * (lasts.size() - 1) / std::max<std::size_t>(std::min(lasts.size(), LASTS) - 1, 1)];
				int const length = last - first + 1;
				auto can_end = [&](int at) { return(is_end(Tail::STRAIGHT, first + at)); };
				Ends const own = find_ends(first, last, is_end);
				Plan plan = Make_Plan(set, length, own, is_open_inside, roll, can_end);
				constexpr int SHIFTS[] = {0, 1, -1, 2, -2};
				constexpr int SHIFT_COUNT = sizeof(SHIFTS) / sizeof(SHIFTS[0]);
				constexpr int LIMIT_COUNT = sizeof(LIMITS) / sizeof(LIMITS[0]);
				for (int attempt = 0; attempt < 2 * LIMIT_COUNT && !is_laid; attempt++) {
					if (attempt == LIMIT_COUNT) {
						// Once more with a face all the way.
						if (set != Stock::FULL || std::find(plan.Parts.begin(), plan.Parts.end(), Part::OPEN) == plan.Parts.end()) break;
						plan = Make_Plan(set, length, own, false, roll, can_end);
					}
					cells.clear();
					beside.clear();
					before.clear();
					taken.clear();
					is_laid = true;
					for (int copy = 0; copy < ground.Copies() && is_laid; copy++) {
						int ends[2] = {copy == 0 ? first : lines.Copy_Of(first, copy), copy == 0 ? last : lines.Copy_Of(last, copy)};
						is_laid = ends[0] >= 0 && ends[1] >= 0;
						if (!is_laid) break;
						bool const is_turned = ends[0] > ends[1];
						if (is_turned) std::swap(ends[0], ends[1]);
						bool is_part = false;
						for (int shift = 0; shift < (copy == 0 ? 1 : SHIFT_COUNT * SHIFT_COUNT) && !is_part; shift++) {
							int const from = ends[0] + SHIFTS[shift / SHIFT_COUNT];
							int const to = ends[1] + SHIFTS[shift % SHIFT_COUNT];
							bool is_whole = from >= 0 && to < all && is_same_line(from, to) && to - from + 1 >= RUN_LEAST
								&& to - from + 1 - length <= RMGSlopes::COPY_SLACK && length - (to - from + 1) <= RMGSlopes::COPY_SLACK && goes_on(from, to);
							for (int face = from; is_whole && face <= to; face++) {
								is_whole = is_good[(std::size_t)face] != 0 && std::find(taken.begin(), taken.end(), face) == taken.end();
							}
							Ends const both = !is_whole || copy == 0 ? own : find_ends(from, to, [&](Tail tail, int at) { return(Band::Is_Tail(ground, lines, set, tail, at)); });
							is_part = is_whole && both.Is_Whole() && band.Lay(from, to, both, plan, is_turned, LIMITS[attempt % LIMIT_COUNT], roll);
							for (int face = from; is_part && face <= to; face++) taken.push_back(face);
						}
						is_laid = is_part;
						if (!is_laid) break;
						// The next copy has to leave the ways past this one.
						take(band.Beside, false);
						take(band.Cells, true);
						cells.insert(cells.end(), band.Cells.begin(), band.Cells.end());
						beside.insert(beside.end(), band.Beside.begin(), band.Beside.end());
					}
					for (std::size_t n = before.size(); !is_laid && n > 0; n--) ground.Spots[(std::size_t)before[n - 1].first] = before[n - 1].second;
				}
			}
			if (!is_laid) continue;
			for (std::pair<int, Spot> const & cell : before) count.Taken += cell.second.IsClosed ? 0 : 1;
			laid.insert(laid.end(), beside.begin(), beside.end());
			laid.insert(laid.end(), cells.begin(), cells.end());
			if (run_ends != nullptr) run_ends->push_back(laid.size());
			count.Bands += ground.Copies();
			count.Faces += (int)taken.size();
			for (int const face : taken) {
				int before_it = face;
				int behind_it = face;
				for (int away = 0; away <= RUNS_APART; away++) {
					if (before_it >= 0) is_good[(std::size_t)before_it] = 0;
					if (behind_it >= 0) is_good[(std::size_t)behind_it] = 0;
					before_it = before_it < 0 ? -1 : previous[(std::size_t)before_it];
					behind_it = behind_it < 0 ? -1 : next[(std::size_t)behind_it];
				}
			}
		}
		return(count);
	}
}
