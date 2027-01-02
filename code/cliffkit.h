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
#include <cstddef>
#include <tuple>
#include <cstdint>
#include <vector>

/*
 * Which part of a small kit of walls stands on which border between a high and a low cell, from nothing but the heights of the cells
 * and the style each one's tile asks for. No types of the engine, so that a test can hold it against made-up ground.
 *
 * Sides and turns count S (0, +y), E (1, +x), N (2, -y), W (3, -x): the way a face looks. A part turned by t looks t sides further,
 * and so does everything said of it here. S and E are seen, N and W are the far sides of a hill.
 *
 * A cell is either taken, and then every border it has is laid from the kit, or it keeps its picture, and then none is. What cannot
 * be laid therefore spreads through corners and stops on a straight stretch.
 */
namespace CliffKit {

	// Kinds of cells. OTHER: a ramp or a picture of its own, and no style; MOUTH: the same, but its wall stands upright in the edge, as a tunnel's does.
	enum : uint8_t { PLAIN = 0, OTHER = 1, OFF_MAP = 2, MOUTH = 3, STYLE_FIRST = 4 };
	int const STYLES_MAX = 12;
	int const RUN_LENGTH = 3, FORMATIONS = 3, RUN_PARTS = RUN_LENGTH * FORMATIONS;
	// Three cuts of each length, ordered by length then by cut.
	inline constexpr int CRAG_START[] = { 0, 2, 4, 6, 9, 12, 15, 19, 23, 27, 32, 37, 42 };
	int const CRAGS = 12, CRAG_PARTS = CRAG_START[CRAGS];
	int const FULL = 4, HALF = 2;							// Levels.
	int const STAIRS_EVERY = 5;								// One straight piece in so many has them,
	int const SECOND_EVERY = 3;								// and one in so many of the others is the second plain one.

	enum PartType : uint8_t {
		PART_S,		// a straight face in its low cell,
		PART_S2,	// one with something on it that stands alone, such as stairs,
		PART_SB,	// and a second plain one.
		PART_I,		// both faces of a low cell, sides t and t + 1,
		PART_O,		// what is missing between the faces t and t + 1 of a high cell, in the low cell diagonally before it,
		PART_EL,	// a straight face that is closed at its left, seen from the front,
		PART_ER,	// and at its right.
		PART_B,		// The rim over a face that is not seen, in its high cell: t = 0 over a face to the north, 1 to the west;
		PART_BI,	// the joint of two such rims in the high cell diagonally behind the low one;
		PART_BO,	// and the joint of the two rims of one high cell. Both joints come on top of the rims.
		PART_TL,	// A straight face that runs flat into the upright plane of the edge at its left, seen from the front: a picture goes on there;
		PART_TR,	// and at its right.
		PART_COUNT
	};
	inline char const * const PART_NAMES[PART_COUNT] = { "S", "S2", "SB", "I", "O", "EL", "ER", "B", "BI", "BO", "TL", "TR" };

	struct Ground
	{
		int8_t Level = 0;
		uint8_t Kind = OFF_MAP;
		uint32_t MouthTile = 0;
		bool operator==(Ground const &) const = default;
	};

	// Local coordinates run along the face and from the back of the tile towards increasing map coordinates.
	struct Portal
	{
		int Turn;	// S, E, N, W in the order used by Layout.
		int Lanes;
		bool Stock;

		constexpr bool Front() const { return Turn < 2; }
		constexpr bool AcrossX() const { return (Turn & 1) == 0; }
		constexpr int Width() const { return Lanes + 2; }
		constexpr int Depth() const { return (Stock || Front()) ? 3 : 2; }
		constexpr int LowRow() const { return Front() ? 1 + int(!Stock) : Depth() - 2; }
		constexpr int Axis() const { return (Lanes + 1 + int(Turn == 1 || Turn == 2)) / 2; }
		constexpr bool Lane(int along) const { return along > 0 && along <= Lanes; }
		constexpr bool Present(int along, int row) const { return Stock || row != 0 || Lane(along); }
		constexpr bool Plateau(int row) const { return Front() ? row < LowRow() : row > LowRow(); }
		constexpr bool Side(int along) const { return Stock && Front() && along == Width() - 1; }
		constexpr int X(int along, int row) const { return AcrossX() ? along : row; }
		constexpr int Y(int along, int row) const { return AcrossX() ? row : along; }
		constexpr int Sub(int along, int row) const
		{
			if (Side(along)) return row;
			int const stride = AcrossX() ? Width() - int(Stock && Front()) : Depth();
			return X(along, row) + Y(along, row) * stride;
		}
	};

	enum PartFlags : uint8_t {
		FLAG_NONE      = 0u,
		FLAG_MIRROR    = 1u << 0,	// Mirror along face u (S/CRAG/ROCK) or across corner diagonal (I/O).
		FLAG_PIN_LEFT  = 1u << 1,	// Left edge (or east arm of I/O) meets tunnel, ramp, or 2D picture.
		FLAG_PIN_RIGHT = 1u << 2,	// Right edge (or south arm of I/O) meets tunnel, ramp, or 2D picture.
	};

	inline uint8_t Mirrored_Relief(uint8_t relief)
	{
		if (relief == 0u) return 0u;
		if (relief <= uint8_t(RUN_PARTS)) {
			int const idx = int(relief) - 1;
			int const shape = idx / RUN_LENGTH;
			int const slot = idx % RUN_LENGTH;
			return uint8_t(1 + shape * RUN_LENGTH + (RUN_LENGTH - 1 - slot));
		}
		int const idx = int(relief) - RUN_PARTS - 1;
		for (int cut = 0; cut < CRAGS; ++cut) {
			if (idx >= CRAG_START[cut] && idx < CRAG_START[cut + 1]) {
				int const width = CRAG_START[cut + 1] - CRAG_START[cut];
				int const slot = idx - CRAG_START[cut];
				return uint8_t(RUN_PARTS + 1 + CRAG_START[cut] + (width - 1 - slot));
			}
		}
		return relief;
	}

	struct Part
	{
		int16_t X = 0, Y = 0;		// The cell of its origin.
		int8_t Level = 0;			// Of that origin: the low ground, for the rims (B*) the high one.
		uint8_t Type = PART_S;
		uint8_t Turn = 0;
		uint8_t Style = 0;			// Counted from 0.
		uint8_t High = FULL;
		uint8_t Relief = 0;			// One-based piece of a continuous rock formation, or zero for the ordinary part.
		uint8_t Flags = FLAG_NONE;	// PartFlags bitmask (mirroring and boundary pinning).
		bool operator==(Part const &) const = default;
	};

	// A plant of a wall: where it stands, for the caller to choose what it is from Pick.
	struct Plant
	{
		int16_t X = 0, Y = 0;		// On the hill the high cell, else the low one of the face it grows on.
		int8_t Level = 0;			// Of that cell.
		uint8_t Turn = 0;			// The face's.
		uint8_t Style = 0;
		uint8_t High = FULL;
		int8_t Ledge = -1;			// Counted from the top, -1 on the hill.
		float Along = 0.0f;			// From the middle of the cell, in cells: along the wall, or on the hill along the map's x
		float Off = 0.0f;			// and y. Not used on a ledge.
		uint32_t Pick = 0;
	};

	// How many of a hundred cells have one: the cells on the hill along the walls of a style, and the straight pieces of it with ledges.
	struct Growth
	{
		uint8_t Top[STYLES_MAX] = {};
		uint8_t Ledge[STYLES_MAX] = {};
	};

	// Which parts there are, a bit for each type. A style needs S and O; everything else is made up for.
	struct Stock
	{
		uint16_t Has[STYLES_MAX][2] = {};
		bool Relief[STYLES_MAX][2] = {};
		bool Crags[STYLES_MAX][2] = {};
		uint16_t Bare = 0;			// A bit for each style with nothing over its far sides. Its inner corners of a near and a far side are the near one alone.
		bool Is_Bare(int style) const { return ((Bare >> style) & 1u) != 0u; }
		static int Row(int high) { return high == FULL ? 0 : 1; }
		bool Is(int style, int high, int type) const { return ((Has[style][Row(high)] >> type) & 1u) != 0u; }
		bool Can(int style, int high) const { return style >= 0 && style < STYLES_MAX && Is(style, high, PART_S) && Is(style, high, PART_O); }
		static Stock All(void)
		{
			Stock all;
			for (auto & style : all.Has) for (uint16_t & bits : style) bits = uint16_t((1u << PART_COUNT) - 1u);
			return all;
		}
	};

	enum Why : uint8_t { WHY_NONE, WHY_LEVELS, WHY_BESIDE, WHY_STYLE, WHY_ALONE, WHY_SPREAD, WHY_NO_BORDER, WHY_COUNT };
	inline char const * const WHY_NAMES[WHY_COUNT] = { "taken", "a step the kit has not", "a ramp or another picture before it",
		"no parts of its style", "a single piece with nothing going on beside it", "shares a corner with one that stays", "no border at all" };

	class Layout
	{
	public:
		int W = 0, H = 0;
		std::vector<Ground> Cells;			// The caller fills these.
		std::vector<Part> Parts;			// What Lay found.
		std::vector<Plant> Plants;			// And Grow.
		std::vector<uint8_t> Reason;		// Why, for each cell with a style: WHY_NONE is taken.
		int Borders = 0, Taken = 0;

		void Size(int w, int h)
		{
			W = w;
			H = h;
			Cells.assign(size_t(w) * size_t(h), Ground());
			Reason.assign(Cells.size(), uint8_t(WHY_NO_BORDER));
			Parts.clear();
			Plants.clear();
			Borders = Taken = 0;
		}

		Ground At(int x, int y) const { return (x >= 0 && y >= 0 && x < W && y < H) ? Cells[Index(x, y)] : Ground(); }
		bool Covers(int x, int y) const
		{
			return x >= 0 && y >= 0 && x < W && y < H && Is_Style(Cells[Index(x, y)]) && Reason[Index(x, y)] == WHY_NONE;
		}

		static int DX(int side) { static int const d[4] = { 0, 1, 0, -1 }; return d[side & 3]; }
		static int DY(int side) { static int const d[4] = { 1, 0, -1, 0 }; return d[side & 3]; }
		static bool Is_Style(Ground const & g) { return g.Kind >= STYLE_FIRST; }
		static bool Is_Other(Ground const & g) { return g.Kind == OTHER || g.Kind == MOUTH; }

		/*
		 * The border of a low cell toward the high one behind the face that looks to this side. High 0: there is none the kit knows of.
		 * One neither of whose cells asks for a wall is bare ground, and a far side counts only where the high cell has the picture of it.
		 */
		struct Border
		{
			int High = 0;
			int Style = -1;
			bool Laid = false;
		};

		Border Border_Of(int x, int y, int side) const
		{
			Border out;
			Ground const low = At(x, y), high = At(x - DX(side), y - DY(side));
			int const step = high.Level - low.Level;
			bool const seen = side < 2;
			if ((step != FULL && step != HALF) || low.Kind == OFF_MAP || high.Kind == OFF_MAP || Is_Other(high)
				|| (seen ? (Is_Other(low) || (!Is_Style(low) && !Is_Style(high))) : !Is_Style(high))) {
				return out;
			}
			out.High = step;
			out.Style = ((seen && Is_Style(low)) ? low.Kind : high.Kind) - STYLE_FIRST;
			// The far side leaves the picture of a low cell with a style alone, but that cell is laid as a whole or not at all.
			out.Laid = Free(x, y) && Free(x - DX(side), y - DY(side));
			return out;
		}

		void Lay(Stock const & stock)
		{
			Find_Walls();
			Block_Unknown(stock);
			Spread();
			while (Give_Back_Singles()) {
				Spread();
			}
			Settle_Corner_Cells();
			Place(stock);
		}

		// Select whole formations before the renderer splits the map into batches.
		void Vary_Rock(Stock const & stock)
		{
			std::vector<Part *> fronts;
			for (Part & p : Parts) {
				p.Relief = 0;
				p.Flags &= uint8_t(~FLAG_MIRROR);
				if (p.Turn < 2 && (p.Type == PART_S || p.Type == PART_S2 || p.Type == PART_SB)
					&& stock.Relief[p.Style][Stock::Row(p.High)]) fronts.push_back(&p);
			}
			auto const row = [](Part const * p) {
				return std::tuple(p->Turn, p->Style, p->High, p->Level, p->Turn ? p->X : p->Y);
			};
			auto const along = [](Part const * p) { return p->Turn ? -p->Y : int(p->X); };
			std::sort(fronts.begin(), fronts.end(), [&](Part const * a, Part const * b) {
				return row(a) == row(b) ? along(a) < along(b) : row(a) < row(b);
			});
			for (size_t first = 0; first < fronts.size();) {
				size_t end = first + 1;
				while (end < fronts.size() && row(fronts[first]) == row(fronts[end])
					&& along(fronts[end]) == along(fronts[end - 1]) + 1) ++end;
				Part const & head = *fronts[first];
				if (stock.Crags[head.Style][Stock::Row(head.High)]) {
					int recent[3] = { -1, -1, -1 };
					while (end - first >= 2) {
						Part const & p = *fronts[first];
						uint32_t const roll = Mixed(p.X + 47 * p.Turn + 23 * p.Level, p.Y + 53 * p.Style + p.High);
						int picks[CRAGS];
						int count = 0;
						for (int cut = 0; cut < CRAGS; ++cut) {
							size_t const width = CRAG_START[cut + 1] - CRAG_START[cut];
							if (width > end - first || end - first - width == 1) continue;
							if (cut == recent[0] || cut == recent[1] || cut == recent[2]) continue;
							picks[count++] = cut;
						}
						if (!count) break;
						int const cut = picks[roll % count];
						uint8_t const mirror = ((roll >> 16) & 1u) ? uint8_t(FLAG_MIRROR) : uint8_t(FLAG_NONE);
						for (int i = CRAG_START[cut]; i < CRAG_START[cut + 1]; ++i) {
							fronts[first]->Relief = uint8_t(RUN_PARTS + 1 + i);
							fronts[first]->Flags |= mirror;
							++first;
						}
						recent[2] = recent[1];
						recent[1] = recent[0];
						recent[0] = cut;
					}
					first = end;
					continue;
				}
				int last = -1;
				while (first + RUN_LENGTH <= end) {
					Part const & p = *fronts[first];
					uint32_t const roll = Mixed(p.X + 47 * p.Turn, p.Y + 53 * p.Style);
					int shape = int(roll % FORMATIONS);
					if (shape == last) shape = (last + 1 + int((roll >> 8) % (FORMATIONS - 1))) % FORMATIONS;
					uint8_t const mirror = ((roll >> 16) & 1u) ? uint8_t(FLAG_MIRROR) : uint8_t(FLAG_NONE);
					for (int i = 0; i < RUN_LENGTH; ++i) {
						fronts[first]->Relief = uint8_t(1 + shape * RUN_LENGTH + i);
						fronts[first]->Flags |= mirror;
						++first;
					}
					last = shape;
					if (first < end && (roll & 0x3000u) == 0u) ++first;
				}
				first = end;
			}
		}

		// The plants of the walls as they were laid. ledges: how many each style has in a full wall and in a half one.
		void Grow(Growth const & growth, uint8_t const (&ledges)[STYLES_MAX][2])
		{
			Plants.clear();
			for (int const i : Walls) {
				int const x = i % W, y = i / W;
				int const style = int(Cells[size_t(i)].Kind) - STYLE_FIRST;
				uint32_t const roll = Mixed(x + 511, y + 77);
				if (style >= STYLES_MAX || Reason[size_t(i)] != WHY_NONE || !Is_Hill(x, y) || roll % 100u >= growth.Top[style]) {
					continue;
				}
				Plant plant;
				plant.X = int16_t(x);
				plant.Y = int16_t(y);
				plant.Level = Cells[size_t(i)].Level;
				plant.Style = uint8_t(style);
				plant.Along = float((roll >> 8) & 255u) / 255.0f * 0.4f - 0.2f;
				plant.Off = float((roll >> 16) & 255u) / 255.0f * 0.4f - 0.2f;
				plant.Pick = Mixed(y + 31, x + 5);
				Plants.push_back(plant);
			}
			for (Part const & part : Parts) {
				if (part.Type != PART_S && part.Type != PART_SB) {
					continue;
				}
				uint32_t const roll = Mixed(part.X + 211, part.Y + 4 * part.Turn);
				int const count = ledges[part.Style][Stock::Row(part.High)];
				if (count == 0 || roll % 100u >= growth.Ledge[part.Style]) {
					continue;
				}
				Plant plant;
				plant.X = part.X;
				plant.Y = part.Y;
				plant.Level = part.Level;
				plant.Turn = part.Turn;
				plant.Style = part.Style;
				plant.High = part.High;
				plant.Ledge = int8_t((roll >> 24) % uint32_t(count));
				plant.Along = float((roll >> 8) & 255u) / 255.0f * 0.5f - 0.25f;
				plant.Pick = Mixed(part.Y + 19, part.X + 3);
				Plants.push_back(plant);
			}
		}

	private:
		std::vector<int> Walls;				// The cells with a style.
		std::vector<int> Work;

		// Does a wall fall from this cell or from a corner of it, and none stand on it?
		bool Is_Hill(int x, int y) const
		{
			bool falls = false;
			for (int side = 0; side < 4; ++side) {
				int const lower = At(x + DX(side), y + DY(side)).Level;
				if (Border_Of(x, y, side).High != 0) {
					return false;
				}
				int const cx = x + DX(side) + DX(side + 1), cy = y + DY(side) + DY(side + 1);
				falls = falls || Border_Of(x + DX(side), y + DY(side), side).High != 0
					|| (At(cx, cy).Kind != OFF_MAP && lower == At(x, y).Level && At(cx, cy).Level < At(x, y).Level);
			}
			return falls;
		}

		size_t Index(int x, int y) const { return size_t(y) * size_t(W) + size_t(x); }

		bool Free(int x, int y) const
		{
			return x < 0 || y < 0 || x >= W || y >= H || !Is_Style(Cells[Index(x, y)]) || Reason[Index(x, y)] == WHY_NONE || Reason[Index(x, y)] == WHY_NO_BORDER;
		}

		void Block(int x, int y, Why why)
		{
			if (Is_Style(At(x, y)) && (Reason[Index(x, y)] == WHY_NONE || Reason[Index(x, y)] == WHY_NO_BORDER)) {
				Reason[Index(x, y)] = why;
				Work.push_back(int(Index(x, y)));
			}
		}

		void Find_Walls(void)
		{
			Walls.clear();
			Work.clear();
			Parts.clear();
			Reason.assign(Cells.size(), uint8_t(WHY_NO_BORDER));
			for (size_t i = 0; i < Cells.size(); ++i) {
				if (Is_Style(Cells[i])) {
					Walls.push_back(int(i));
				}
			}
			for (int const i : Walls) {
				int const x = i % W, y = i / W;
				for (int side = 0; side < 4; ++side) {
					if (Border_Of(x, y, side).High != 0 || Border_Of(x + DX(side), y + DY(side), side).High != 0) {
						Reason[size_t(i)] = WHY_NONE;
					}
				}
			}
		}

		// Cells with a step on a side of theirs that no part is made for.
		void Block_Unknown(Stock const & stock)
		{
			for (int const i : Walls) {
				int const x = i % W, y = i / W;
				for (int side = 0; side < 4; ++side) {
					for (bool const is_low : { true, false }) {
						int const lx = is_low ? x : x + DX(side), ly = is_low ? y : y + DY(side);
						Ground const low = At(lx, ly), high = At(lx - DX(side), ly - DY(side));
						int const step = high.Level - low.Level;
						if (step <= 0 || low.Kind == OFF_MAP || high.Kind == OFF_MAP || (side >= 2 && !Is_Style(high))) {
							continue;
						}
						Border const border = Border_Of(lx, ly, side);
						if (border.High != 0) {
							if (!stock.Can(border.Style, border.High)) {
								Block(x, y, WHY_STYLE);
							}
						} else if (Is_Other(low) || Is_Other(high)) {
							// Beside a ramp the ramp's picture has the face. Only a whole step before the wall was the wall's own.
							// A tunnel's road is below its lid. The mouth owns the drop across that road.
							if (side < 2 && low.Kind != MOUTH && (step == FULL || step == HALF)) {
								Block(x, y, WHY_BESIDE);
							}
						} else {
							Block(x, y, WHY_LEVELS);
						}
					}
				}
			}
		}

		// A border is laid only if both its cells are, and a cell only if all its borders are.
		void Spread(void)
		{
			while (!Work.empty()) {
				int const i = Work.back();
				Work.pop_back();
				int const x = i % W, y = i / W;
				for (int side = 0; side < 4; ++side) {
					if (Border_Of(x, y, side).High != 0) {
						Block(x - DX(side), y - DY(side), WHY_SPREAD);
					}
					if (Border_Of(x + DX(side), y + DY(side), side).High != 0) {
						Block(x + DX(side), y + DY(side), WHY_SPREAD);
					}
				}
			}
		}

		enum Beyond : uint8_t { OPEN, SAME, PICTURE, CORNER, HILL };

		/*
		 * What a face meets at its end toward the side `along`: the same wall going on, one that stays a picture, an outer corner, ground as
		 * high as its own hill or higher, or nothing that would cover the end.
		 */
		Beyond End_Of(int x, int y, int side, int along, Border const & own) const
		{
			int const hx = x - DX(side), hy = y - DY(side);
			Ground const low = At(x, y), high = At(hx, hy);
			Ground const beside_low = At(x + DX(along), y + DY(along)), beside_high = At(hx + DX(along), hy + DY(along));
			if (beside_low.Kind == OFF_MAP || beside_high.Kind == OFF_MAP) {
				return PICTURE;
			}
			if (!Is_Other(beside_low) && beside_low.Level >= high.Level) {
				return HILL;
			}
			if (beside_low.Level != low.Level || Is_Other(beside_low)) {
				return OPEN;
			}
			if (beside_high.Level == high.Level) {
				Border const next = Border_Of(x + DX(along), y + DY(along), side);
				if (next.High != own.High || next.Style != own.Style) {
					return OPEN;
				}
				return next.Laid ? SAME : PICTURE;
			}
			if (beside_high.Level == low.Level) {
				Border const round = Border_Of(hx + DX(along), hy + DY(along), along);
				return (round.High == own.High && round.Style == own.Style && round.Laid) ? CORNER : OPEN;
			}
			return OPEN;
		}

		/*
		 * Which picture of its own carries the face on toward the side `along`: MOUTH or OTHER, PLAIN for none. The hill goes on there too. A ramp's
		 * wall stands out as far as the ones beside it, and theirs run on into it; at a mouth they have to run flat.
		 */
		int Picture_Beyond(int x, int y, int side, int along) const
		{
			int const hx = x - DX(side), hy = y - DY(side);
			Ground const beside_low = At(x + DX(along), y + DY(along)), beside_high = At(hx + DX(along), hy + DY(along));
			if ((beside_low.Kind == MOUTH || beside_high.Kind == MOUTH) && beside_low.Level == At(x, y).Level) {
				return MOUTH;
			}
			if (beside_high.Level != At(hx, hy).Level || !(Is_Other(beside_low) || Is_Other(beside_high))) {
				return PLAIN;
			}
			return (beside_low.Kind == MOUTH || beside_high.Kind == MOUTH) ? MOUTH : OTHER;
		}

		// A face with an open end on either side, or one alone between two that stay pictures, stays a picture as well.
		bool Give_Back_Singles(void)
		{
			for (int const i : Walls) {
				int const x = i % W, y = i / W;
				for (int side = 0; side < 2; ++side) {
					for (bool const is_low : { true, false }) {
						int const lx = is_low ? x : x + DX(side), ly = is_low ? y : y + DY(side);
						Border const own = Border_Of(lx, ly, side);
						if (own.High == 0 || !own.Laid) {
							continue;
						}
						Beyond const left = End_Of(lx, ly, side, side + 3, own), right = End_Of(lx, ly, side, side + 1, own);
						if ((left == OPEN || left == PICTURE) && (right == OPEN || right == PICTURE)) {
							Block(x, y, WHY_ALONE);
						}
					}
				}
			}
			return !Work.empty();
		}

		// A cell that has the ground of another level only at a corner has no border, but its picture may hold a bit of that corner.
		void Settle_Corner_Cells(void)
		{
			for (int const i : Walls) {
				if (Reason[size_t(i)] != WHY_NO_BORDER) {
					continue;
				}
				int const x = i % W, y = i / W;
				int corners = 0;
				bool laid = true;
				for (int t = 0; t < 4; ++t) {
					int const cx = x + DX(t) + DX(t + 1), cy = y + DY(t) + DY(t + 1);
					int const step = At(cx, cy).Level - At(x, y).Level;
					if (At(cx, cy).Kind == OFF_MAP || (step != FULL && step != HALF && step != -FULL && step != -HALF)) {
						continue;
					}
					++corners;
					// The two borders that meet in this corner, both away from this cell.
					Border const one = step < 0 ? Border_Of(cx, cy, t) : Border_Of(x + DX(t), y + DY(t), t + 3);
					Border const two = step < 0 ? Border_Of(cx, cy, (t + 1) & 3) : Border_Of(x + DX(t + 1), y + DY(t + 1), (t + 2) & 3);
					laid = laid && one.Laid && two.Laid;
				}
				if (corners != 0 && laid) {
					Reason[size_t(i)] = WHY_NONE;
				}
			}
		}

		// A number of the place alone, so that a wall keeps its pieces when something beside it changes.
		static uint32_t Mixed(int x, int y)
		{
			uint32_t h = uint32_t(x) * 0x9E3779B1u + uint32_t(y) * 0x85EBCA77u;
			h ^= h >> 15;
			h *= 0x2C1B3C6Du;
			h ^= h >> 13;
			return h ^ (h >> 16);
		}

		static bool Is_Stairs(int x, int y) { return Mixed(x, y) % uint32_t(STAIRS_EVERY) == 0u; }

		void Add(int x, int y, int type, int turn, Border const & border, int level)
		{
			Part part;
			part.X = int16_t(x);
			part.Y = int16_t(y);
			part.Level = int8_t(level);
			part.Type = uint8_t(type);
			part.Turn = uint8_t(turn & 3);
			part.Style = uint8_t(border.Style);
			part.High = uint8_t(border.High);
			Parts.push_back(part);
		}

		void Place(Stock const & stock)
		{
			Borders = Taken = 0;
			// Every cell that can be the low one of a border: the walls and what lies round them.
			std::vector<int> low;
			std::vector<uint8_t> seen(Cells.size(), uint8_t(0));
			for (int const i : Walls) {
				int const x = i % W, y = i / W;
				for (int dy = -1; dy <= 1; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						if (At(x + dx, y + dy).Kind != OFF_MAP && seen[Index(x + dx, y + dy)] == 0u) {
							seen[Index(x + dx, y + dy)] = 1u;
							low.push_back(int(Index(x + dx, y + dy)));
						}
					}
				}
			}
			for (int const i : low) {
				Place_Low(i % W, i / W, stock);
			}
			for (int const i : Walls) {
				Place_High(i % W, i / W, stock);
			}
		}

		// The parts of the borders of this low cell, and the outer corners that stand in it.
		void Place_Low(int x, int y, Stock const & stock)
		{
			Border borders[4];
			for (int side = 0; side < 4; ++side) {
				borders[side] = Border_Of(x, y, side);
				Borders += borders[side].High != 0 ? 1 : 0;
				if (borders[side].High == 0 || !borders[side].Laid) {
					borders[side].High = 0;
				} else {
					++Taken;
				}
			}
			int const level = At(x, y).Level;

			// An inner corner whose walls go on at both its ends is laid whole.
			for (int t = 0; t < 4; ++t) {
				if (Is_Inner(x, y, t, stock)) {
					Add(x, y, PART_I, t, borders[t], level);
					borders[t].High = borders[(t + 1) & 3].High = 0;
					break;
				}
			}

			for (int side = 0; side < 4; ++side) {
				Border const & own = borders[side];
				if (own.High == 0 || (side >= 2 && stock.Is(own.Style, own.High, PART_B))) {
					continue;		// Place_High has the rims.
				}
				int type = PART_S;
				if (side < 2) {
					Beyond const left = End_Of(x, y, side, side + 3, own), right = End_Of(x, y, side, side + 1, own);
					// Only the walls stand close enough to the plane of the edge to run into it.
					bool const is_wall = stock.Is(own.Style, own.High, PART_TL) && stock.Is(own.Style, own.High, PART_TR);
					int const on_left = (left == OPEN && is_wall) ? Picture_Beyond(x, y, side, side + 3) : int(PLAIN);
					int const on_right = (right == OPEN && is_wall) ? Picture_Beyond(x, y, side, side + 1) : int(PLAIN);
					if (on_left == MOUTH) {
						type = PART_TL;
					} else if (on_right == MOUTH) {
						type = PART_TR;
					} else if (on_left == OTHER || on_right == OTHER) {
						type = PART_S;
					} else if (left == OPEN && stock.Is(own.Style, own.High, PART_EL)) {
						type = PART_EL;
					} else if (right == OPEN && stock.Is(own.Style, own.High, PART_ER)) {
						type = PART_ER;
					} else if (left != PICTURE && right != PICTURE && (left == SAME || right == SAME) && stock.Is(own.Style, own.High, PART_S2) && Is_Stairs(x, y)
						&& !Is_Stairs(x + DX(side + 3), y + DY(side + 3))) {
						type = PART_S2;
					} else if (stock.Is(own.Style, own.High, PART_SB) && (x + y + int(Mixed(side == 0 ? y : x, side) % SECOND_EVERY)) % SECOND_EVERY == 0) {
						type = PART_SB;
					}
				}
				Add(x, y, type, side, own, level);
			}

			Border const north = Border_Of(x, y, 2), west = Border_Of(x, y, 3);
			if (north.High != 0 && north.Laid && west.Laid && north.High == west.High && north.Style == west.Style
				&& At(x + 1, y + 1).Level - level == north.High && stock.Is(north.Style, north.High, PART_BI)) {
				Add(x + 1, y + 1, PART_BI, 0, north, level + north.High);
			}

			for (int t = 0; t < 4; ++t) {
				if (t == 2 && Has_Rims(x + 1, y, stock)) {
					continue;		// Both faces look away.
				}
				int const hx = x - DX(t) - DX(t + 1), hy = y - DY(t) - DY(t + 1);
				Border const a = Border_Of(hx + DX(t), hy + DY(t), t), b = Border_Of(hx + DX(t + 1), hy + DY(t + 1), (t + 1) & 3);
				if (a.High != 0 && a.Laid && b.Laid && a.High == b.High && a.Style == b.Style && At(hx, hy).Level - level == a.High) {
					Add(x, y, PART_O, t, a, level);
				}
			}
		}

		// Are rims laid over the face to the north of this low cell's hill? Then they also make its far corner.
		bool Has_Rims(int x, int y, Stock const & stock) const
		{
			Border const border = Border_Of(x, y, 2);
			return border.High == 0 || stock.Is(border.Style, border.High, PART_B);
		}

		// The rims whose origin is this high cell.
		void Place_High(int x, int y, Stock const & stock)
		{
			Border north = Border_Of(x, y - 1, 2), west = Border_Of(x - 1, y, 3);
			int const level = At(x, y).Level;
			// Mixed inner corners were laid whole, with this rim in them.
			auto const is_open = [&](int lx, int ly, int side, Border const & border) {
				if (border.High == 0 || !border.Laid || !stock.Is(border.Style, border.High, PART_B)) {
					return false;
				}
				for (int t = 0; t < 4; ++t) {
					if (Is_Inner(lx, ly, t, stock) && (t == side || ((t + 1) & 3) == side)) {
						return false;
					}
				}
				return true;
			};
			bool const has_north = is_open(x, y - 1, 2, north), has_west = is_open(x - 1, y, 3, west);
			if (has_north && has_west && north.High == west.High && north.Style == west.Style && stock.Is(north.Style, north.High, PART_BO)) {
				Add(x, y, PART_BO, 0, north, level);
			}
			if (has_north) Add(x, y, PART_B, 0, north, level);
			if (has_west) Add(x, y, PART_B, 1, west, level);
		}

		// Do the borders t and t + 1 of this low cell, and no others, make an inner corner that one part can stand for? Not one of two far sides.
		bool Is_Inner(int x, int y, int t, Stock const & stock) const
		{
			if (t == 2) {
				return false;
			}
			int count = 0;
			for (int side = 0; side < 4; ++side) {
				Border const b = Border_Of(x, y, side);
				count += (b.High != 0 && b.Laid) ? 1 : 0;
			}
			Border const a = Border_Of(x, y, t), b = Border_Of(x, y, (t + 1) & 3);
			return count == 2 && a.High != 0 && b.High != 0 && a.Laid && b.Laid && a.High == b.High && a.Style == b.Style && stock.Is(a.Style, a.High, PART_I)
				&& !(t != 0 && stock.Is_Bare(a.Style))
				&& End_Of(x, y, t, t + 1, a) != OPEN && End_Of(x, y, (t + 1) & 3, t, b) != OPEN;
		}
	};
}
