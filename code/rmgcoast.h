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
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

// Rules of the random map generator for a wet, coastal theatre: rivers that have run dry, the sea along the
// map's edge, the stretches a shore changes in, the pieces lying on it, and the pools of a swamp.
//
// Whole numbers only, and every choice comes from the caller's roll(min, max), which draws from the map's own
// random numbers and takes both ends in, so a seed gives the same map on every machine.

namespace RMGCoast
{
	constexpr int NO_TILE = -1;

	struct TileSet
	{
		int First = NO_TILE;
		int Count = 0;
	};

	constexpr bool Overlaps(TileSet a, TileSet b)
	{
		return(a.First < b.First + b.Count && b.First < a.First + a.Count);
	}

	/*
	 * Can the banks and the bed stand in for the shore and the water, tile for tile? The sets come from a control
	 * file, so nothing is taken for granted: each must be there, be whole and share no tile with another.
	 */
	constexpr bool Is_Dry_Pair(TileSet shore, TileSet water, TileSet banks, TileSet bed)
	{
		if (shore.First < 0 || water.First < 0 || banks.First < 0 || bed.First < 0) return(false);
		if (shore.Count <= 0 || water.Count <= 0 || banks.Count < shore.Count || bed.Count < water.Count) return(false);
		return(!Overlaps(shore, water) && !Overlaps(banks, bed)
			&& !Overlaps(banks, shore) && !Overlaps(banks, water) && !Overlaps(bed, shore) && !Overlaps(bed, water));
	}

	// The tile a cell of a river holds once the river is dry, NO_TILE for a tile that is neither shore nor water.
	constexpr int Dry_Twin(int tile, TileSet shore, TileSet water, TileSet banks, TileSet bed)
	{
		if (tile >= shore.First && tile < shore.First + shore.Count) return(tile - shore.First + banks.First);
		if (tile >= water.First && tile < water.First + water.Count) return(tile - water.First + bed.First);
		return(NO_TILE);
	}


	// The map's edges as the generator numbers them.
	enum Edge { EDGE_TOP, EDGE_RIGHT, EDGE_BOTTOM, EDGE_LEFT, EDGE_COUNT };

	constexpr int Opposite(int edge)
	{
		return((edge + 2) % EDGE_COUNT);
	}

	// What the waters of a map are to be.
	struct WaterPlan
	{
		bool HasRiver = false;
		bool IsDry = false;			// the river has no water in it
		int SeaEdge = NO_TILE;		// the edge open to the sea, NO_TILE without one
		int SeaEdge2 = NO_TILE;		// a second one beside it
		int RiverEdge = NO_TILE;	// the edge the river is drawn from, NO_TILE for any

		// Is the river drawn out of the sea? The two are one body of water then.
		constexpr bool Is_River_From_Sea(void) const { return(HasRiver && !IsDry && SeaEdge != NO_TILE); }
	};

	constexpr int RIVER_WATER = 20;		// the water setting above which a map has a river
	constexpr int SEA_WATER = 50;		// and from which on it may lie by the sea

	/*
	 * Decides what waters a map has. Of the maps wet enough one in two lies by the sea; one river in three is dry.
	 * A symmetric map gets its second sea from its twin side.
	 */
	template<class Roll>
	WaterPlan Plan_Water(int water, bool is_symmetric, bool can_dry, Roll && roll)
	{
		WaterPlan plan;
		int const sea_roll = (int)roll(0, 99);
		int const edge_roll = (int)roll(0, EDGE_COUNT - 1);
		int const second_roll = (int)roll(0, 99);
		int const dry_roll = (int)roll(0, 2);
		int const river_roll = (int)roll(0, 99);
		int const side_roll = (int)roll(0, 1);

		plan.HasRiver = water > RIVER_WATER;
		if (water >= SEA_WATER && sea_roll < 50) {
			plan.SeaEdge = edge_roll;
			if (!is_symmetric && second_roll < 30) {
				plan.SeaEdge2 = (edge_roll + 1) % EDGE_COUNT;
			}
			plan.HasRiver = plan.HasRiver && river_roll < 80;
		}
		plan.IsDry = plan.HasRiver && can_dry && dry_roll == 0;
		if (plan.SeaEdge != NO_TILE && plan.HasRiver) {
			// A river with water in it is drawn from its mouth, which lies in the sea; a dry one comes from the land side.
			if (!plan.IsDry) {
				plan.RiverEdge = (plan.SeaEdge2 != NO_TILE && side_roll != 0) ? plan.SeaEdge2 : plan.SeaEdge;
			} else if (is_symmetric) {
				plan.RiverEdge = (plan.SeaEdge + 1) % EDGE_COUNT;
			} else {
				plan.RiverEdge = (plan.SeaEdge2 != NO_TILE && side_roll != 0) ? Opposite(plan.SeaEdge2) : Opposite(plan.SeaEdge);
			}
		}
		return(plan);
	}

	// How far the sea reaches into the map from an edge on average, in rows or columns, for the map's extent that way.
	constexpr int Sea_Depth(int extent, int water, int edges)
	{
		int const percent = std::clamp(12 + (water - SEA_WATER) / 5, 12, 22) * (edges > 1 ? 65 : 100);
		return(std::clamp(extent * percent / 10000, std::min(6, extent / 6), std::max(extent / 4, 1)));
	}


	// The line of a coast: how deep the sea is at each place along its edge, in half rows or columns.
	class SeaLine
	{
	public:
		template<class Roll>
		SeaLine(int length, int depth, Roll && roll) :
			Depth(std::max(depth, 1)),
			Bays(Knots(length, BAY), 0),
			Coves(Knots(length, COVE), 0)
		{
			for (int & knot : Bays) knot = (int)roll(0, 200) - 100;
			for (int & knot : Coves) knot = (int)roll(0, 200) - 100;
		}

		int Half_Depth(int place) const
		{
			int const bay = Wave(Bays, place, BAY);
			int const cove = Wave(Coves, place, COVE);
			int const deep = 2 * Depth * 100 + Depth * bay * 11 / 10 + std::max(Depth * 4 / 10, 2) * cove;
			return(std::clamp(deep / 100, Depth * 2 / 3, Depth * 7 / 2));
		}

	private:
		static constexpr int BAY = 13;		// places between the knots of the bays and headlands
		static constexpr int COVE = 5;		// and of the smaller ones along them

		static std::size_t Knots(int length, int step) { return((std::size_t)(std::max(length, 1) / step + 2)); }

		static int Wave(std::vector<int> const & knots, int place, int step)
		{
			int const at = std::clamp(place, 0, ((int)knots.size() - 1) * step - 1);
			int const from = knots[at / step];
			int const to = knots[at / step + 1];
			int const t = at % step;
			return(from + (to - from) * (t * t * (3 * step - 2 * t)) / (step * step * step));
		}

		int Depth;
		std::vector<int> Bays;
		std::vector<int> Coves;
	};


	// What a shore is made of.
	enum class Coast : unsigned char { NONE, SAND, STONY, ROCK };

	constexpr int STRETCH_MIN = 8;
	constexpr int STRETCH_MAX = 20;

	constexpr int Band_Min(Coast kind) { return(kind == Coast::SAND ? 2 : 1); }
	constexpr int Band_Max(Coast kind) { return(kind == Coast::SAND ? 6 : 3); }

	template<class Roll>
	Coast Next_Coast(Coast previous, Roll && roll)
	{
		int const weight_sand = previous == Coast::SAND ? 0 : 45;
		int const weight_stony = previous == Coast::STONY ? 0 : 25;
		int const weight_rock = previous == Coast::ROCK ? 0 : 30;
		int const pick = (int)roll(0, weight_sand + weight_stony + weight_rock - 1);
		if (pick < weight_sand) return(Coast::SAND);
		return(pick < weight_sand + weight_stony ? Coast::STONY : Coast::ROCK);
	}

	// A cell of dry land beside a shore.
	struct ShoreCell
	{
		int X = 0;
		int Y = 0;
		int Stretch = -1;
		int Width = 0;				// how many cells of beach lie here, this one included
		Coast Kind = Coast::NONE;
	};

	constexpr std::int64_t Cell_Key(int x, int y)
	{
		return((std::int64_t)y * 65536 + x);
	}

	/*
	 * Divides a shore into stretches of STRETCH_MIN to STRETCH_MAX cells, each of one kind, no two neighbours alike.
	 * What is left over at the end of a shore joins the stretch before it. The cells are put in the order the
	 * stretches were walked, so neighbours in the list are mostly neighbours on the shore. Returns the number of stretches.
	 */
	template<class Roll>
	int Split_Shore(std::vector<ShoreCell> & line, Roll && roll)
	{
		std::unordered_map<std::int64_t, int> index;
		index.reserve(line.size() * 2);
		for (std::size_t i = 0; i < line.size(); i++) {
			line[i].Stretch = -1;
			index.emplace(Cell_Key(line[i].X, line[i].Y), (int)i);
		}
		auto neighbours = [&](int at, auto && use) {
			for (int dy = -1; dy <= 1; dy++) {
				for (int dx = -1; dx <= 1; dx++) {
					auto const found = index.find(Cell_Key(line[at].X + dx, line[at].Y + dy));
					if (found != index.end() && found->second != at) use(found->second);
				}
			}
		};

		int stretches = 0;
		std::vector<int> walked;
		std::vector<int> starts;
		for (std::size_t first = 0; first < line.size(); first++) {
			if (line[first].Stretch >= 0) continue;
			starts.assign(1, (int)first);
			for (std::size_t s = 0; s < starts.size(); s++) {
				int const start = starts[s];
				if (line[start].Stretch >= 0) continue;

				int before = -1;
				neighbours(start, [&](int n) { if (before < 0 && line[n].Stretch >= 0) before = n; });
				Coast const kind = Next_Coast(before >= 0 ? line[before].Kind : Coast::NONE, roll);
				int const wanted = (int)roll(STRETCH_MIN, STRETCH_MAX);
				int const width = before >= 0 ? line[before].Width : (int)roll(Band_Min(kind), Band_Max(kind));

				std::size_t const begin = walked.size();
				walked.push_back(start);
				line[start].Stretch = stretches;
				line[start].Kind = kind;
				line[start].Width = std::clamp(width, Band_Min(kind), Band_Max(kind));
				for (std::size_t w = begin; w < walked.size() && (int)(walked.size() - begin) < wanted; w++) {
					int const from = walked[w];
					neighbours(from, [&](int n) {
						if (line[n].Stretch >= 0 || (int)(walked.size() - begin) >= wanted) return;
						line[n].Stretch = stretches;
						line[n].Kind = kind;
						line[n].Width = std::clamp(line[from].Width + (int)roll(0, 2) - 1, Band_Min(kind), Band_Max(kind));
						walked.push_back(n);
					});
				}

				bool const is_rest = (int)(walked.size() - begin) < STRETCH_MIN && before >= 0;
				for (std::size_t w = begin; w < walked.size(); w++) {
					ShoreCell & cell = line[walked[w]];
					if (is_rest) {
						cell.Stretch = line[before].Stretch;
						cell.Kind = line[before].Kind;
						cell.Width = std::clamp(cell.Width, Band_Min(cell.Kind), Band_Max(cell.Kind));
					}
					neighbours(walked[w], [&](int n) { if (line[n].Stretch < 0) starts.push_back(n); });
				}
				if (!is_rest) stretches++;
			}
		}

		std::vector<ShoreCell> ordered;
		ordered.reserve(line.size());
		for (int at : walked) ordered.push_back(line[at]);
		line.swap(ordered);
		return(stretches);
	}


	/*
	 * The twelve pieces of the beach set, in its order: which coasts each suits and which way it lies. A piece
	 * the table does not know suits any beach.
	 */
	enum class Lie : unsigned char { ANY, X, Y, SOUTH };	// along the shore: the shore runs along x, or along y; SOUTH: along x with the water to the south

	struct BeachPiece
	{
		int Sand;
		int Stony;
		int Rock;
		Lie Way;
		bool IsLandmark = false;	// nobody is to see two of them at once
	};

	constexpr BeachPiece BEACH_PIECES[] = {
		{0, 2, 6, Lie::ANY},	// rock shelf with tide pools
		{0, 2, 6, Lie::X},		// rock shelf along the water
		{0, 2, 6, Lie::Y},		// rock shelf, upright
		{1, 5, 6, Lie::ANY},	// sea boulders
		{6, 5, 1, Lie::X},		// drift logs
		{6, 5, 1, Lie::Y},		// drift logs, upright
		{5, 4, 1, Lie::ANY},	// log with its root plate
		{5, 2, 0, Lie::ANY},	// kelp heap
		{5, 2, 0, Lie::X},		// kelp line
		{3, 1, 0, Lie::X},		// channel the tide has left; it runs up the beach
		{0, 5, 5, Lie::ANY},	// mussel rocks
		{2, 1, 0, Lie::ANY},	// whale bones
	};
	constexpr BeachPiece BEACH_UNKNOWN = {2, 2, 0, Lie::ANY};
	constexpr int FIRST_BEACH_PIECES = (int)(sizeof(BEACH_PIECES) / sizeof(BEACH_PIECES[0]));

	/*
	 * A theater with a second set takes the pieces of both as one list: the twelve, and behind them the sixteen of the
	 * other set. Of these there are no more that close the ground, nor more big ones, than of the twelve alone.
	 */
	constexpr BeachPiece ALL_BEACH_PIECES[] = {
		{0, 5, 16, Lie::ANY},
		{0, 6, 18, Lie::X},
		{0, 6, 18, Lie::Y},
		{4, 20, 24, Lie::ANY},
		{22, 18, 4, Lie::X},
		{22, 18, 4, Lie::Y},
		{20, 16, 4, Lie::ANY},
		{20, 8, 0, Lie::ANY},
		{20, 8, 0, Lie::X},
		{12, 4, 0, Lie::X},
		{0, 20, 20, Lie::ANY},
		{2, 2, 0, Lie::ANY},
		{2, 0, 0, Lie::ANY},	// tide flat
		{1, 0, 0, Lie::ANY, true},	// large tide flat
		{2, 0, 0, Lie::X},		// runnels that drain the beach
		{0, 2, 3, Lie::X, true},	// storm jam
		{0, 2, 3, Lie::Y, true},	// storm jam, upright
		{14, 8, 0, Lie::ANY},	// bank of shells
		{1, 1, 0, Lie::X},		// pier posts
		{1, 1, 0, Lie::Y},		// pier posts, upright
		{0, 2, 6, Lie::ANY},	// garden of anemones round a pool
		{0, 1, 6, Lie::ANY, true},	// great rock shelf with pools
		{4, 3, 0, Lie::ANY},	// stranded jelly colony
		{0, 1, 6, Lie::ANY},	// glass sponges on rock
		{3, 5, 0, Lie::SOUTH},	// mat of roots that runs down to the water
		{14, 6, 0, Lie::ANY},	// dune grass
		{0, 4, 8, Lie::ANY, true},	// stump of a sea stack
		{12, 6, 0, Lie::X},		// line of foam
	};
	constexpr int BOTH_BEACH_PIECES = (int)(sizeof(ALL_BEACH_PIECES) / sizeof(ALL_BEACH_PIECES[0]));

	constexpr BeachPiece const & Beach_Row(int piece, bool has_both)
	{
		return(piece < 0 || piece >= (has_both ? BOTH_BEACH_PIECES : FIRST_BEACH_PIECES) ? BEACH_UNKNOWN : has_both ? ALL_BEACH_PIECES[piece] : BEACH_PIECES[piece]);
	}

	// Can a piece that lies this way be laid beside a shore that runs so? Only what runs down to the water asks for its side.
	constexpr bool Is_Right_Way(Lie way, Lie shore)
	{
		if (way == Lie::SOUTH) return(shore == Lie::SOUTH);
		return(way == Lie::ANY || shore == Lie::ANY || way == (shore == Lie::SOUTH ? Lie::X : shore));
	}

	constexpr int Beach_Weight(int piece, Coast kind, Lie shore, bool has_both = false)
	{
		if (piece < 0) return(0);
		BeachPiece const & row = Beach_Row(piece, has_both);
		if (!Is_Right_Way(row.Way, shore)) return(0);
		return(kind == Coast::SAND ? row.Sand : kind == Coast::STONY ? row.Stony : kind == Coast::ROCK ? row.Rock : 0);
	}

	// Picks a beach piece out of a list of that many, NO_TILE when none suits. The barred ones are not to be laid here.
	template<class Roll>
	int Pick_Beach_Piece(int pieces, Coast kind, Lie shore, Roll && roll, bool has_both = false, std::vector<int> const & barred = {})
	{
		auto weight = [&](int piece) {
			return(std::find(barred.begin(), barred.end(), piece) != barred.end() ? 0 : Beach_Weight(piece, kind, shore, has_both));
		};
		pieces = std::clamp(pieces, 0, 99);
		int total = 0;
		for (int i = 0; i < pieces; i++) total += weight(i);
		if (total <= 0) return(NO_TILE);
		int pick = (int)roll(0, total - 1);
		for (int i = 0; i < pieces; i++) {
			pick -= weight(i);
			if (pick < 0) return(i);
		}
		return(NO_TILE);
	}

	// A landmark that lies on a beach.
	struct Landmark
	{
		int Piece = NO_TILE;
		int X = 0;
		int Y = 0;

		constexpr bool Is_In_View(int x, int y) const
		{
			int const REACH = 40;		// Cells each way.
			return(std::max(X < x ? x - X : X - x, Y < y ? y - Y : Y - y) < REACH);
		}
	};

	// Cells of shore from one beach piece to the next. A rocky coast is full of them.
	template<class Roll>
	int Piece_Gap(Coast kind, Roll && roll)
	{
		return(kind == Coast::ROCK ? (int)roll(5, 8) : (int)roll(10, 15));
	}


	/*
	 * Would something put on the map close a way? The window holds the ground round it. A cell is open to units, is
	 * about to be closed, or was closed before. Open cells joined to each other must stay joined with one more cell
	 * left out all round what closes, so that a way past it is at least two cells wide. Only the cells of a road may count
	 * as a way however narrow they are, for what stands along it on purpose.
	 */
	class WayWindow
	{
	public:
		WayWindow(int width, int height) :
			Width(std::max(width, 0)),
			Height(std::max(height, 0)),
			Cells((std::size_t)Width * Height, CLOSED)
		{
		}

		void Set_Open(int x, int y) { if (Is_Inside(x, y)) At(x, y) = OPEN; }
		void Set_Closing(int x, int y) { if (Is_Inside(x, y)) At(x, y) = CLOSING; }
		void Set_Road(int x, int y) { if (Is_Inside(x, y)) At(x, y) = ROAD; }

		bool Is_Way_Left() const
		{
			std::vector<unsigned char> after(Cells);
			for (int y = 0; y < Height; y++) {
				for (int x = 0; x < Width; x++) {
					if (Cells[(std::size_t)y * Width + x] != CLOSING) continue;
					for (int dy = -1; dy <= 1; dy++) {
						for (int dx = -1; dx <= 1; dx++) {
							if (!Is_Inside(x + dx, y + dy)) continue;
							unsigned char & cell = after[(std::size_t)(y + dy) * Width + x + dx];
							if (cell != ROAD) cell = CLOSED;
						}
					}
				}
			}
			for (unsigned char & cell : after) {
				if (cell == ROAD) cell = OPEN;
			}

			std::vector<unsigned char> before(Cells);
			for (unsigned char & cell : before) {
				if (cell != CLOSED) cell = OPEN;
			}

			std::vector<int> const was = Label(before);
			std::vector<int> const is = Label(after);
			std::unordered_map<int, int> part;
			for (std::size_t i = 0; i < Cells.size(); i++) {
				if (is[i] == 0) continue;
				auto const entry = part.emplace(was[i], is[i]);
				if (entry.first->second != is[i]) return(false);
			}
			return(true);
		}

	private:
		enum : unsigned char { CLOSED, OPEN, CLOSING, ROAD };

		bool Is_Inside(int x, int y) const { return(x >= 0 && y >= 0 && x < Width && y < Height); }
		unsigned char & At(int x, int y) { return(Cells[(std::size_t)y * Width + x]); }

		// Numbers the pieces of open ground from 1. A step needs a shared side: units do not squeeze past a corner.
		std::vector<int> Label(std::vector<unsigned char> const & cells) const
		{
			std::vector<int> label(cells.size(), 0);
			std::vector<int> stack;
			int next = 0;
			for (std::size_t i = 0; i < cells.size(); i++) {
				if (cells[i] != OPEN || label[i] != 0) continue;
				label[i] = ++next;
				stack.assign(1, (int)i);
				while (!stack.empty()) {
					int const at = stack.back();
					stack.pop_back();
					int const x = at % Width;
					int const y = at / Width;
					int const step[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
					for (auto const & d : step) {
						int const nx = x + d[0];
						int const ny = y + d[1];
						if (!Is_Inside(nx, ny)) continue;
						int const n = ny * Width + nx;
						if (cells[n] == OPEN && label[n] == 0) {
							label[n] = next;
							stack.push_back(n);
						}
					}
				}
			}
			return(label);
		}

		int Width;
		int Height;
		std::vector<unsigned char> Cells;
	};


	constexpr int SWAMP_START_DISTANCE = 10;	// cells kept between a pool and a start

	// How many places of a map have swamp pools, by its size in cells and its water and vegetation settings.
	constexpr int Swamp_Places(int cells, int water, int vegetation, int copies)
	{
		int const wet = std::clamp(water, 0, 100) + std::clamp(vegetation, 0, 100);
		int const places = (int)((std::int64_t)std::max(cells, 0) * wet / 220000);
		return(places <= 0 || copies <= 1 ? std::max(places, 0) : std::max(1, places / copies));
	}

	// How many pools lie at one place where there is room.
	template<class Roll>
	int Swamp_Pools(Roll && roll)
	{
		return((int)roll(2, 3));
	}

	struct PoolBox
	{
		int X = 0;
		int Y = 0;
		int Width = 1;
		int Height = 1;
	};

	// The cells from a cell to a pool, along the longer side. 0 for one of its own, 1 beside it.
	constexpr int Pool_Distance(PoolBox const & pool, int x, int y)
	{
		return(std::max({pool.X - x, x - (pool.X + pool.Width - 1), pool.Y - y, y - (pool.Y + pool.Height - 1), 0}));
	}

	// The free cells between two pools, along the longer side. 0 where they touch or meet.
	constexpr int Pool_Gap(PoolBox const & a, PoolBox const & b)
	{
		return(std::max({b.X - (a.X + a.Width), a.X - (b.X + b.Width), b.Y - (a.Y + a.Height), a.Y - (b.Y + b.Height), 0}));
	}

	/*
	 * Moves a pool to one of the sides of another one, a cell away or two, seldom three, and never past its ends.
	 */
	template<class Roll>
	void Place_Pool(PoolBox const & other, PoolBox & pool, Roll && roll)
	{
		int const side = (int)roll(0, 3);
		int const draw = (int)roll(0, 9);
		int const gap = draw < 5 ? 1 : draw < 8 ? 2 : 3;
		if ((side & 1) == 0) {
			pool.X = side == 0 ? other.X + other.Width + gap : other.X - pool.Width - gap;
			pool.Y = other.Y - pool.Height + 1 + (int)roll(0, other.Height + pool.Height - 2);
		} else {
			pool.X = other.X - pool.Width + 1 + (int)roll(0, other.Width + pool.Width - 2);
			pool.Y = side == 1 ? other.Y + other.Height + gap : other.Y - pool.Height - gap;
		}
	}

	// How far the ground round a pool is soaked. Between two pools their shares add up.
	constexpr int SOAKED_REACH = 3;

	/*
	 * Is the ground wet here? The cells beside a pool are, those behind them half the time, and those between two pools.
	 */
	template<class Roll>
	bool Is_Soaked(std::vector<PoolBox> const & pools, int x, int y, Roll && roll)
	{
		int share = 0;
		for (PoolBox const & pool : pools) share += std::max(SOAKED_REACH + 1 - Pool_Distance(pool, x, y), 0);
		return(share >= SOAKED_REACH || (share == SOAKED_REACH - 1 && roll(0, 1) == 0));
	}
}
