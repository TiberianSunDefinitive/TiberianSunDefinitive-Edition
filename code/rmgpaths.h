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
#include <array>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// Pure integer rules for Pacific Northwest walk paths (wave 8700, sets 200 to 204): piece numbering,
// symmetry closure, deterministic x/y noise, A*/Dijkstra meandering layout, relaying set 105 ways,
// clearings and props, and underlying ground recovery.
//
// Zero engine dependencies; matches tools/pnw_paths/layout.py and work/pnw/paths/path_set.json.
// Cells are numbered y * stride + x (MapCellStride in the engine), and every noise reads (x, y)
// directly — never the raw cell index — so identical coordinates match across map strides.

namespace RMGPaths
{
	using RMGRoads::NORTH;
	using RMGRoads::EAST;
	using RMGRoads::SOUTH;
	using RMGRoads::WEST;
	using RMGRoads::ALL_SIDES;
	using RMGRoads::SIDES;
	using RMGRoads::Bit;
	using RMGRoads::Opposite;

	constexpr uint32_t SALT = 0x50415448u;			// 'PATH'
	constexpr uint32_t NOISE_SALT = 0x6D65616Eu;	// 'mean'

	constexpr int CLEAR = 0;
	constexpr int ROUGH = 1;
	constexpr int GREEN = 2;
	constexpr int SAND = 3;
	constexpr int OTHER = 4;

	// ---- Tuning constants (tools/pnw_paths/layout.py) ----
	constexpr int START_SHUT = 9;
	constexpr int START_REACH = 14;
	constexpr int DEAR_START = 6;
	constexpr int TIB_SHUT = 2;
	constexpr int TIB_REACH = 5;
	constexpr int DEAR_TIB = 6;
	constexpr int DEAR_SAND = 2;
	constexpr int DEAR_HOUSE = 3;
	constexpr int DEAR_TREE = 0;
	constexpr int DEAR_EDGE = 3;
	constexpr int NEAR_PATH[5] = { 0, 0, 24, 14, 6 };
	constexpr int NEAR_ROAD = 8;
	constexpr int GUIDE[9] = { 1, 2, 3, 4, 5, 4, 3, 2, 1 };
	constexpr int BASE = 3;
	constexpr int NOISE = 33;
	constexpr int LATTICE_WIDE[2] = { 5, 9 };
	constexpr int LATTICE_WEIGHT[2] = { 3, 2 };
	constexpr int BEND = 2;
	// Slightly softer straightness penalty on narrow relayed corridors without breaking connectivity.
	constexpr int RUN_GENTLE[5] = { 0, 0, 0, 4, 6 };
	constexpr int RUN_COST[5] = { 0, 0, 0, 14, 30 };
	constexpr int SYSTEM_CELLS = 1900;
	constexpr int SYSTEMS_MOST = 12;
	constexpr int APART = 9;
	constexpr int JOINT_ROOM = 3;
	constexpr int SLANT_MOST = 6;
	constexpr int STRAIGHT_MOST = 5;
	constexpr int NARROW_STRAIGHT = 14;
	constexpr int NARROW_SLANT = 10;

	constexpr int PIECE_COUNT = HalfCliff::PATH_PIECES;		// 59
	constexpr int OLD_PATH_PIECES = 23;

	constexpr int PIECE_FADE = 11;		// 11..14
	constexpr int PIECE_SLOPE = 15;		// 15..18
	constexpr int PIECE_MEET = 19;		// 19..22
	constexpr int PIECE_SLANT = 23;		// 23..34 (4 bends x 3 slant modes: so, os, ss)
	constexpr int PIECE_SPOT = 35;		// 35..38
	constexpr int PIECE_GLADE_2 = 39;	// 39..42 (NE, ES, SW, NW)
	constexpr int PIECE_GLADE_3 = 43;	// 43..50 (NEW, NES, ESW, NSW, NEW 2, NES 2, ESW 2, NSW 2)
	constexpr int PIECE_NECK = 51;		// 51..54
	constexpr int PIECE_STUB = 55;		// 55..58

	// Open-side bitmasks (N=1, E=2, S=4, W=8) of the 23 pieces in set 105 (FURTHER_FOOTPATHS).
	constexpr uint8_t OLD_OPEN[OLD_PATH_PIECES] = {
		10, 5, 3, 6, 12, 9, 11, 7, 14, 13, 15,
		1, 2, 4, 8,
		5, 10, 5, 10,
		5, 10, 5, 10
	};

	enum class TrailKind : uint8_t { MAIN, BRANCH, TAIL, LINK, LOOP };
	enum class CellKind : uint8_t { NONE, FADE, SPOT, GLADE, MEET, NECK };
	enum class ThingKind : uint8_t { NONE, FIRE, BENCH, TABLE };

	enum EndReason : uint8_t
	{
		END_VIEW = 0,
		END_SHORE = 1,
		END_TREE = 2,
		END_ROCK = 3,
		END_TRUNK = 4,
		END_WATER = 5,
		END_GLADE = 6,
		END_WOODS = 7,
		END_FADE = 8,
		END_COUNT = 9
	};

	constexpr int END_WEIGHT[END_COUNT] = { 9, 6, 5, 4, 5, 5, 10, 4, 3 };

	enum CellFlag : uint8_t
	{
		FLAG_THERE = 1 << 0,
		FLAG_TAKEN = 1 << 1,
		FLAG_ROAD  = 1 << 2,
		FLAG_HOUSE = 1 << 3,
		FLAG_TREE  = 1 << 4,
		FLAG_TRUNK = 1 << 5,
		FLAG_BOARD = 1 << 6,
		FLAG_TIB   = 1 << 7
	};

	enum FeatureKind : uint8_t
	{
		FEAT_NONE = 0,
		FEAT_CLIFF = 1,		// land 15/7/8, not in rock-face set list
		FEAT_ROCK = 2,		// land 15/7/8, in rock-face set list (10,100,112,113,114,119,120,999)
		FEAT_SHORE = 3,		// set 12 or 107
		FEAT_WATER = 4,		// water tile (land 9)
		FEAT_CREEK = 5,		// set 84 or 106
		FEAT_NECK_JOINT = 6	// set 110 or 111
	};

	struct CellInfo
	{
		uint8_t Flags = 0;
		uint8_t Family = OTHER;
		int8_t Level = 0;
		uint8_t High = 4;		// 0..3 simple slope high side, 4 level, 9 complex/impassable
		uint8_t Feature = FEAT_NONE;
		uint8_t OldOpen = 0;	// non-zero for old set 105 cells (bits N1 E2 S4 W8)
	};

	struct PieceDef
	{
		uint8_t Open;
		uint8_t Inner;		// glade inner sides (0 for non-glade)
		uint8_t Slant;		// bends: bit 0 first side slants, bit 1 second side slants
		int8_t Toward;		// meet/neck/stub/slope named side, else -1
		uint8_t Kind;		// 0 path, 1 bend, 2 fade, 3 slope, 4 meet, 5 spot, 6 glade, 7 neck, 8 stub
	};

	// Exact contract of all 59 pieces from work/pnw/paths/path_set.json.
	constexpr PieceDef PIECE_DEFS[PIECE_COUNT] = {
		{ 10,  0, 0, -1, 0 }, //  0: path EW
		{  5,  0, 0, -1, 0 }, //  1: path NS
		{  3,  0, 0, -1, 1 }, //  2: bend NE oo
		{  6,  0, 0, -1, 1 }, //  3: bend ES oo
		{ 12,  0, 0, -1, 1 }, //  4: bend SW oo
		{  9,  0, 0, -1, 1 }, //  5: bend NW oo
		{ 11,  0, 0, -1, 0 }, //  6: path NEW
		{  7,  0, 0, -1, 0 }, //  7: path NES
		{ 14,  0, 0, -1, 0 }, //  8: path ESW
		{ 13,  0, 0, -1, 0 }, //  9: path NSW
		{ 15,  0, 0, -1, 0 }, // 10: path NESW
		{  1,  0, 0, -1, 2 }, // 11: fade N
		{  2,  0, 0, -1, 2 }, // 12: fade E
		{  4,  0, 0, -1, 2 }, // 13: fade S
		{  8,  0, 0, -1, 2 }, // 14: fade W
		{  5,  0, 0,  0, 3 }, // 15: slope N
		{ 10,  0, 0,  1, 3 }, // 16: slope E
		{  5,  0, 0,  2, 3 }, // 17: slope S
		{ 10,  0, 0,  3, 3 }, // 18: slope W
		{  5,  0, 0,  0, 4 }, // 19: meet N
		{ 10,  0, 0,  1, 4 }, // 20: meet E
		{  5,  0, 0,  2, 4 }, // 21: meet S
		{ 10,  0, 0,  3, 4 }, // 22: meet W
		{  3,  0, 1, -1, 1 }, // 23: bend NE so
		{  3,  0, 2, -1, 1 }, // 24: bend NE os
		{  3,  0, 3, -1, 1 }, // 25: bend NE ss
		{  6,  0, 1, -1, 1 }, // 26: bend ES so
		{  6,  0, 2, -1, 1 }, // 27: bend ES os
		{  6,  0, 3, -1, 1 }, // 28: bend ES ss
		{ 12,  0, 1, -1, 1 }, // 29: bend SW so
		{ 12,  0, 2, -1, 1 }, // 30: bend SW os
		{ 12,  0, 3, -1, 1 }, // 31: bend SW ss
		{  9,  0, 1, -1, 1 }, // 32: bend NW so
		{  9,  0, 2, -1, 1 }, // 33: bend NW os
		{  9,  0, 3, -1, 1 }, // 34: bend NW ss
		{  1,  0, 0, -1, 5 }, // 35: spot N
		{  2,  0, 0, -1, 5 }, // 36: spot E
		{  4,  0, 0, -1, 5 }, // 37: spot S
		{  8,  0, 0, -1, 5 }, // 38: spot W
		{  3,  3, 0, -1, 6 }, // 39: glade NE
		{  6,  6, 0, -1, 6 }, // 40: glade ES
		{ 12, 12, 0, -1, 6 }, // 41: glade SW
		{  9,  9, 0, -1, 6 }, // 42: glade NW
		{ 11,  3, 0, -1, 6 }, // 43: glade NEW
		{  7,  3, 0, -1, 6 }, // 44: glade NES
		{ 14,  6, 0, -1, 6 }, // 45: glade ESW
		{ 13,  9, 0, -1, 6 }, // 46: glade NSW
		{ 11,  9, 0, -1, 6 }, // 47: glade NEW 2
		{  7,  6, 0, -1, 6 }, // 48: glade NES 2
		{ 14, 12, 0, -1, 6 }, // 49: glade ESW 2
		{ 13, 12, 0, -1, 6 }, // 50: glade NSW 2
		{  5,  0, 0,  0, 7 }, // 51: neck N
		{ 10,  0, 0,  1, 7 }, // 52: neck E
		{  5,  0, 0,  2, 7 }, // 53: neck S
		{ 10,  0, 0,  3, 7 }, // 54: neck W
		{  1,  0, 0,  0, 8 }, // 55: stub N
		{  2,  0, 0,  1, 8 }, // 56: stub E
		{  4,  0, 0,  2, 8 }, // 57: stub S
		{  8,  0, 0,  3, 8 }  // 58: stub W
	};

	constexpr uint32_t Mix(uint32_t v)
	{
		v = (v ^ (v >> 16)) * 0x7FEB352Du;
		v = (v ^ (v >> 15)) * 0x846CA68Bu;
		return v ^ (v >> 16);
	}

	constexpr int Popcount4(unsigned bits)
	{
		return int((bits & 1u) + ((bits >> 1) & 1u) + ((bits >> 2) & 1u) + ((bits >> 3) & 1u));
	}

	constexpr int Turned_Side(int side, int copy)
	{
		return copy == 0 ? side : copy == 1 ? (side ^ 2) : copy == 2 ? (side ^ 3) : (side ^ 1);
	}

	constexpr unsigned Turned_Sides(unsigned bits, int copy)
	{
		unsigned out = 0;
		for (int s = 0; s < SIDES; s++) {
			if ((bits & (1u << s)) != 0u) {
				out |= 1u << Turned_Side(s, copy);
			}
		}
		return out;
	}

	constexpr int Bend_Piece(int s0, int s1, bool slant0, bool slant1)
	{
		if (s0 > s1) {
			int const tmp = s0;
			s0 = s1;
			s1 = tmp;
			bool const t = slant0;
			slant0 = slant1;
			slant1 = t;
		}
		int const code = (s0 == NORTH && s1 == EAST) ? 0
			: (s0 == EAST && s1 == SOUTH) ? 1
			: (s0 == SOUTH && s1 == WEST) ? 2
			: (s0 == NORTH && s1 == WEST) ? 3 : -1;
		if (code < 0) return -1;
		int const slant = (slant0 ? 1 : 0) | (slant1 ? 2 : 0);
		return slant == 0 ? (2 + code) : (PIECE_SLANT + code * 3 + (slant - 1));
	}

	constexpr int Quarter_Piece(unsigned open_bits, unsigned inner_bits)
	{
		for (int p = PIECE_GLADE_2; p <= PIECE_GLADE_3 + 7; p++) {
			if (PIECE_DEFS[p].Open == open_bits && PIECE_DEFS[p].Inner == inner_bits) {
				return p;
			}
		}
		return -1;
	}

	// Exact symmetry image of any of the 59 pieces under copy (0=id, 1=rot180, 2=swapXY, 3=rot180+swapXY).
	constexpr int Turned_Piece(int piece, int copy)
	{
		if (piece < 0 || piece >= PIECE_COUNT) return -1;
		if ((copy & 3) == 0) return piece;
		PieceDef const & def = PIECE_DEFS[piece];
		unsigned const open = Turned_Sides(def.Open, copy & 3);
		switch (def.Kind) {
		case 0: return RMGRoads::Piece_For(open);
		case 1: {
			int s0 = -1;
			int s1 = -1;
			for (int s = 0; s < SIDES; s++) {
				if ((def.Open & (1u << s)) != 0u) {
					if (s0 < 0) s0 = s; else s1 = s;
				}
			}
			bool const sl0 = (def.Slant & 1u) != 0u;
			bool const sl1 = (def.Slant & 2u) != 0u;
			return Bend_Piece(Turned_Side(s0, copy & 3), Turned_Side(s1, copy & 3), sl0, sl1);
		}
		case 2:
			for (int s = 0; s < SIDES; s++) {
				if ((open & (1u << s)) != 0u) return PIECE_FADE + s;
			}
			return -1;
		case 3: return PIECE_SLOPE + Turned_Side(def.Toward, copy & 3);
		case 4: return PIECE_MEET + Turned_Side(def.Toward, copy & 3);
		case 5:
			for (int s = 0; s < SIDES; s++) {
				if ((open & (1u << s)) != 0u) return PIECE_SPOT + s;
			}
			return -1;
		case 6: return Quarter_Piece(open, Turned_Sides(def.Inner, copy & 3));
		case 7: return PIECE_NECK + Turned_Side(def.Toward, copy & 3);
		case 8: return PIECE_STUB + Turned_Side(def.Toward, copy & 3);
		default: return -1;
		}
	}

	struct PlacedCell
	{
		int X = 0;
		int Y = 0;
		int FurtherSet = HalfCliff::FURTHER_PATH_CLEAR;
		int Piece = 0;
		int Ground = CLEAR;
		bool IsOld = false;
	};

	struct VacatedCell
	{
		int X = 0;
		int Y = 0;
		int Ground = CLEAR;
		uint8_t High = 4;
	};

	struct PlacedThing
	{
		int X = 0;
		int Y = 0;
		ThingKind Kind = ThingKind::NONE;
	};

	struct Result
	{
		std::vector<PlacedCell> Cells;
		std::vector<VacatedCell> Vacated;
		std::vector<PlacedThing> Things;
		int SystemsWanted = 0;
		int SystemsMade = 0;
		int OldKept = 0;
		int OldRelaid = 0;
		int Loops = 0;
		int Glades = 0;
	};

	// Input grid indexed by y * Stride + x (matching MapCellStride in the engine).
	struct Input
	{
		int Stride = 0;
		int Width = 0;			// valid x range: [0, Width)
		int Height = 0;			// valid y range: [0, Height)
		int LocalWidth = 0;		// playable width for system count
		int LocalHeight = 0;	// playable height for system count
		int CenterSum = 0;
		RMGSymmetry::Mode Symmetry = RMGSymmetry::Mode::None;
		std::vector<CellInfo> Cells;
		std::vector<RMGSymmetry::Point> Starts;

		bool In_Bounds(int x, int y) const
		{
			return x >= 0 && y >= 0 && x < Width && y < Height;
		}

		int Pack(int x, int y) const
		{
			return y * Stride + x;
		}

		int Cell_X(int c) const { return c % Stride; }
		int Cell_Y(int c) const { return c / Stride; }

		CellInfo const & At(int x, int y) const
		{
			return Cells[size_t(y * Stride + x)];
		}

		CellInfo const & At_Packed(int c) const
		{
			return Cells[size_t(c)];
		}
	};

	namespace Detail
	{
		constexpr int DX[SIDES] = { 0, 1, 0, -1 };
		constexpr int DY[SIDES] = { -1, 0, 1, 0 };
		constexpr int D8X[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
		constexpr int D8Y[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };

		constexpr int Most_Len(TrailKind k)
		{
			return k == TrailKind::MAIN ? 50 : k == TrailKind::BRANCH ? 24 : k == TrailKind::TAIL ? 9 : 0;
		}

		constexpr std::pair<int, int> Reach_Of(TrailKind k)
		{
			return k == TrailKind::MAIN ? std::pair<int, int>{ 11, 28 }
				: k == TrailKind::BRANCH ? std::pair<int, int>{ 6, 14 }
				: std::pair<int, int>{ 3, 6 };
		}

		inline int Far(Input const & g, int a, int b)
		{
			return std::max(std::abs(g.Cell_X(a) - g.Cell_X(b)), std::abs(g.Cell_Y(a) - g.Cell_Y(b)));
		}

		struct State
		{
			Input const & G;
			std::function<int(int, int)> Roll;
			int Copies = 1;
			uint32_t NoiseSeed = 0;

			std::vector<int> Cost;
			std::vector<uint8_t> OldFlag;
			std::vector<uint8_t> OwnFlag;
			std::vector<uint8_t> Net;			// open bits per cell (all copies)
			std::vector<uint8_t> Kind;			// CellKind
			std::vector<uint8_t> JointSide;		// side for MEET / NECK
			std::vector<uint8_t> Inner;			// glade inner side bits
			std::vector<int> Order;				// trail index (-1 for kept old, -2 empty)
			std::vector<int> SystemOf;			// system id (-1 empty; negative <= -100 for old)
			std::vector<uint8_t> GroundOf;		// recovered ground family for old/all cells
			std::vector<int> Halo;				// extra cost near a path, 0 none
			std::vector<int> HaloCells;			// the cells of it that are not 0
			std::unordered_map<int, ThingKind> Things;

			struct Trail
			{
				TrailKind What = TrailKind::MAIN;
				int System = 0;
				std::vector<int> Way;
			};
			std::vector<Trail> Trails;
			int Loops = 0;
			int Glades = 0;
			int OldKept = 0;
			int OldRelaid = 0;

			struct Reason
			{
				int Cell = 0;
				uint8_t Why = 0;
				uint8_t Sides = 0;
			};
			std::vector<Reason> Why;

			struct Source
			{
				int Cell = 0;
				uint8_t What = 0;	// 0 road, 1 house, 2 board
				int8_t Side = -1;
				CellKind Piece = CellKind::NONE;
				uint8_t Joint = 0;
				uint8_t OpenBehind = 0;
			};

			struct StartEntry
			{
				int Cell = 0;
				int8_t Side = -1;	// -1 means all 4 sides
			};

			struct GoalKey
			{
				int Cell = 0;
				int8_t Came = -1;	// -1 matches any arrival side
				bool operator==(GoalKey const & rhs) const { return Cell == rhs.Cell && Came == rhs.Came; }
			};

			struct GoalHash
			{
				size_t operator()(GoalKey const & k) const
				{
					return std::hash<uint64_t>{}((uint64_t(uint32_t(k.Cell)) << 8) ^ uint64_t(uint8_t(k.Came)));
				}
			};

			std::vector<int> Step4;

			// Which ways into a cell (side and run, one bit each) the search numbered Search has settled.
			struct Settled
			{
				uint32_t Search = 0;
				uint32_t Ways = 0;
			};
			mutable std::vector<Settled> Seen;
			mutable uint32_t Search = 0;

			State(Input const & g, uint32_t seed, std::function<int(int, int)> roll)
				: G(g)
				, Roll(std::move(roll))
				, Copies(RMGSymmetry::Copy_Count(g.Symmetry))
				, NoiseSeed(Mix(seed ^ NOISE_SALT))
			{
				Step4 = { -g.Stride, 1, g.Stride, -1 };
				size_t const n = g.Cells.size();
				Cost.assign(n, 0);
				OldFlag.assign(n, 0);
				OwnFlag.assign(n, 0);
				Net.assign(n, 0);
				Kind.assign(n, uint8_t(CellKind::NONE));
				JointSide.assign(n, 0);
				Inner.assign(n, 0);
				Order.assign(n, -2);
				SystemOf.assign(n, -1);
				Halo.assign(n, 0);
				Seen.assign(n, Settled());
				Look();
			}

			int Turned(int cell, int copy) const
			{
				int const x = G.Cell_X(cell);
				int const y = G.Cell_Y(cell);
				RMGSymmetry::Point const p = RMGSymmetry::Transform_Cell({ x, y }, G.CenterSum, G.Symmetry, copy);
				return G.In_Bounds(p.X, p.Y) ? G.Pack(p.X, p.Y) : -1;
			}

			int Point_Noise(int n, int a, int b) const
			{
				return int(Mix(NoiseSeed + Mix(uint32_t(a) * 0x9E3779B1u + Mix(uint32_t(b) + uint32_t(n) * 0x3C6EF372u))) >> 24);
			}

			// Slow two-octave noise in [0, NOISE], taking (x, y) directly — never raw cell index.
			int Calc_Noise(int x, int y) const
			{
				int total = 0;
				int weight = 0;
				for (int n = 0; n < 2; n++) {
					int const wide = LATTICE_WIDE[n];
					int const w = LATTICE_WEIGHT[n];
					int const a = x >= 0 ? (x / wide) : ((x - wide + 1) / wide);
					int const b = y >= 0 ? (y / wide) : ((y - wide + 1) / wide);
					int const fx = x - a * wide;
					int const fy = y - b * wide;
					int const q0 = Point_Noise(n, a, b);
					int const q1 = Point_Noise(n, a + 1, b);
					int const q2 = Point_Noise(n, a, b + 1);
					int const q3 = Point_Noise(n, a + 1, b + 1);
					int const top = q0 * (wide - fx) + q1 * fx;
					int const low = q2 * (wide - fx) + q3 * fx;
					total += w * ((top * (wide - fy) + low * fy) / (wide * wide));
					weight += w;
				}
				int v = total / weight;
				v = std::clamp((v - 64) * 2, 0, 255);
				return v * v * NOISE / (255 * 255);
			}

			int Shaken_At(int turn, int x, int y) const
			{
				if (turn <= 0) return 0;
				uint32_t const k = Mix(NoiseSeed + uint32_t(turn) * 7919u);
				int const bx = x / 3;
				int const by = y / 3;
				return int(Mix(k ^ Mix(uint32_t(by) * 0x9E3779B1u + Mix(uint32_t(bx)))) >> 28);
			}

			std::unordered_map<int, int> Spread(std::vector<int> const & seeds, int reach) const
			{
				std::unordered_map<int, int> out;
				std::vector<int> front;
				for (int c : seeds) {
					if (c >= 0 && c < int(G.Cells.size()) && out.emplace(c, 0).second) {
						front.push_back(c);
					}
				}
				for (int d = 1; d <= reach; d++) {
					std::vector<int> next;
					for (int c : front) {
						int const cx = G.Cell_X(c);
						int const cy = G.Cell_Y(c);
						for (int k = 0; k < 8; k++) {
							int const nx = cx + D8X[k];
							int const ny = cy + D8Y[k];
							if (!G.In_Bounds(nx, ny)) continue;
							int const nc = G.Pack(nx, ny);
							if (out.emplace(nc, d).second) {
								next.push_back(nc);
							}
						}
					}
					front.swap(next);
				}
				return out;
			}

			void Look()
			{
				std::vector<int> starts;
				std::vector<int> tib;
				std::vector<int> houses;
				std::vector<int> trees;
				std::vector<int> roads;
				for (RMGSymmetry::Point const & s : G.Starts) {
					if (G.In_Bounds(s.X, s.Y)) starts.push_back(G.Pack(s.X, s.Y));
				}
				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						int const c = G.Pack(x, y);
						CellInfo const & ci = G.Cells[size_t(c)];
						if ((ci.Flags & FLAG_TIB) != 0) tib.push_back(c);
						if ((ci.Flags & FLAG_HOUSE) != 0) houses.push_back(c);
						if ((ci.Flags & FLAG_TREE) != 0) trees.push_back(c);
						if ((ci.Flags & FLAG_ROAD) != 0) roads.push_back(c);
						if (ci.OldOpen != 0 && (ci.Flags & FLAG_THERE) != 0 && (ci.Flags & FLAG_TAKEN) == 0) {
							OldFlag[size_t(c)] = 1;
						}
					}
				}
				auto const near_start = Spread(starts, START_REACH);
				auto const near_tib = Spread(tib, TIB_REACH);
				auto const near_house = Spread(houses, 1);
				auto const near_tree = Spread(trees, 1);
				auto const near_road = Spread(roads, 2);

				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						int const c = G.Pack(x, y);
						CellInfo const & ci = G.Cells[size_t(c)];
						if ((ci.Flags & FLAG_THERE) == 0 || (ci.Flags & FLAG_TAKEN) != 0 || ci.High == 9) continue;
						if (ci.Family == OTHER && !OldFlag[size_t(c)]) continue;
						auto const si = near_start.find(c);
						if (si != near_start.end() && si->second <= START_SHUT) continue;
						auto const ti = near_tib.find(c);
						if (ti != near_tib.end() && ti->second <= TIB_SHUT) continue;

						int cost = BASE + Calc_Noise(x, y);
						if (si != near_start.end()) cost += DEAR_START;
						if (ti != near_tib.end()) cost += DEAR_TIB;
						if (near_house.count(c) != 0) cost += DEAR_HOUSE;
						if (near_tree.count(c) != 0) cost += DEAR_TREE;
						if (ci.Family == SAND) cost += DEAR_SAND;
						if (near_road.count(c) != 0) cost += NEAR_ROAD;
						bool near_edge = false;
						for (int s = 0; s < SIDES; s++) {
							int const ex = x + 2 * DX[s];
							int const ey = y + 2 * DY[s];
							if (!G.In_Bounds(ex, ey) || (G.At(ex, ey).Flags & FLAG_THERE) == 0) {
								near_edge = true;
								break;
							}
						}
						if (near_edge) cost += DEAR_EDGE;
						Cost[size_t(c)] = cost;
					}
				}
				// Reopen old set 105 cells (slopes and all under them) if not occupied/taken.
				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						int const c = G.Pack(x, y);
						if (OldFlag[size_t(c)] && Cost[size_t(c)] == 0 && (G.Cells[size_t(c)].Flags & FLAG_THERE) != 0
							&& (G.Cells[size_t(c)].Flags & FLAG_TAKEN) == 0 && G.Cells[size_t(c)].High != 9) {
							Cost[size_t(c)] = BASE + Calc_Noise(x, y);
						}
					}
				}
				// On symmetric maps, keep only cells where every copy is open, at the same level, with matching slope direction.
				if (Copies > 1) {
					std::vector<int> own = Cost;
					for (int y = 0; y < G.Height; y++) {
						for (int x = 0; x < G.Width; x++) {
							int const c = G.Pack(x, y);
							if (own[size_t(c)] == 0) continue;
							CellInfo const & ci = G.Cells[size_t(c)];
							int best = own[size_t(c)];
							bool ok = true;
							for (int k = 1; k < Copies; k++) {
								int const j = Turned(c, k);
								if (j < 0 || own[size_t(j)] == 0) {
									ok = false;
									break;
								}
								CellInfo const & cj = G.Cells[size_t(j)];
								int const want_high = ci.High > 3 ? ci.High : Turned_Side(ci.High, k);
								if (cj.Level != ci.Level || cj.High != want_high || Far(G, c, j) <= 3) {
									ok = false;
									break;
								}
								best = std::max(best, own[size_t(j)]);
							}
							Cost[size_t(c)] = ok ? best : 0;
						}
					}
				}
				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						int const c = G.Pack(x, y);
						if ((G.Cells[size_t(c)].Flags & FLAG_THERE) == 0) continue;
						bool is_own = true;
						for (int k = 1; k < Copies; k++) {
							int const j = Turned(c, k);
							if (j < 0 || c > j) {
								is_own = false;
								break;
							}
						}
						OwnFlag[size_t(c)] = is_own ? 1 : 0;
					}
				}
			}

			int Rise(int cell, int side) const
			{
				CellInfo const & ci = G.Cells[size_t(cell)];
				return ci.Level + (ci.High == side ? 1 : 0);
			}

			bool May_Go(int cell, int side) const
			{
				int const nx = G.Cell_X(cell) + DX[side];
				int const ny = G.Cell_Y(cell) + DY[side];
				if (!G.In_Bounds(nx, ny)) return false;
				int const n = G.Pack(nx, ny);
				if (Cost[size_t(n)] == 0) return false;
				uint8_t const hc = G.Cells[size_t(cell)].High;
				uint8_t const hn = G.Cells[size_t(n)].High;
				if (hc < 4 && ((hc ^ side) & 1) != 0) return false;
				if (hn < 4 && ((hn ^ side) & 1) != 0) return false;
				return Rise(cell, side) == Rise(n, Opposite(side));
			}

			bool Touching(int cell, std::vector<int> const & but) const
			{
				int const x = G.Cell_X(cell);
				int const y = G.Cell_Y(cell);
				for (int s = 0; s < SIDES; s++) {
					int const nx = x + DX[s];
					int const ny = y + DY[s];
					if (!G.In_Bounds(nx, ny)) continue;
					int const n = G.Pack(nx, ny);
					if (Net[size_t(n)] != 0 && std::find(but.begin(), but.end(), n) == but.end()) {
						return true;
					}
				}
				return false;
			}

			std::vector<int> Cut_Short(std::vector<int> way) const
			{
				std::unordered_map<int, int> at;
				for (int i = 0; i < int(way.size()); i++) at[way[size_t(i)]] = i;
				int i = 1;
				while (i < int(way.size()) - 2) {
					int const c = way[size_t(i)];
					int const cx = G.Cell_X(c);
					int const cy = G.Cell_Y(c);
					int far_on = 0;
					for (int s = 0; s < SIDES; s++) {
						int const nx = cx + DX[s];
						int const ny = cy + DY[s];
						if (!G.In_Bounds(nx, ny)) continue;
						int const n = G.Pack(nx, ny);
						auto const it = at.find(n);
						if (it != at.end() && May_Go(c, s)) {
							far_on = std::max(far_on, it->second);
						}
					}
					if (far_on > i + 1 && far_on < int(way.size()) - 1) {
						way.erase(way.begin() + i + 1, way.begin() + far_on);
						at.clear();
						for (int k = 0; k < int(way.size()); k++) at[way[size_t(k)]] = k;
					}
					i++;
				}
				return way;
			}

			bool Find(
				std::vector<StartEntry> const & starts,
				std::unordered_map<GoalKey, int, GoalHash> const & goals,
				int most,
				std::vector<int> const & but,
				int shake_turn,
				std::unordered_map<int, int> const * shun,
				std::unordered_map<int, int> const * guide,
				bool gentle,
				std::vector<int> & out_way) const
			{
				out_way.clear();
				struct HeapItem
				{
					int Cost;
					int Order;
					int Cell;
					uint8_t Dir;
					uint8_t Run;
					int Parent;
					bool operator>(HeapItem const & rhs) const
					{
						return Cost != rhs.Cost ? Cost > rhs.Cost : Order > rhs.Order;
					}
				};
				struct Node
				{
					int Cell;
					uint8_t Dir;
					int Parent;
				};
				std::priority_queue<HeapItem, std::vector<HeapItem>, std::greater<HeapItem>> heap;
				std::vector<Node> nodes;
				Search++;
				int seq = 0;
				int const * const run_cost = guide != nullptr ? nullptr : (gentle ? RUN_GENTLE : RUN_COST);
				int const bend = guide != nullptr ? 0 : BEND;
				int const limit = guide != nullptr ? (INT_MAX / 2) : (most * 40);

				for (StartEntry const & st : starts) {
					if (st.Cell < 0 || Net[size_t(st.Cell)] != 0) continue;
					int start_c = 0;
					if (guide != nullptr) {
						auto const git = guide->find(st.Cell);
						if (git == guide->end()) continue;
						start_c = git->second;
					} else {
						start_c = Cost[size_t(st.Cell)];
						if (start_c == 0) continue;
					}
					int const s0 = st.Side < 0 ? 0 : int(st.Side);
					int const s1 = st.Side < 0 ? SIDES : int(st.Side) + 1;
					for (int s = s0; s < s1; s++) {
						heap.push(HeapItem{ start_c, seq++, st.Cell, uint8_t(s), 0, -1 });
					}
				}

				while (!heap.empty()) {
					HeapItem const cur = heap.top();
					heap.pop();
					Settled & seen = Seen[size_t(cur.Cell)];
					if (seen.Search != Search) seen = Settled{ Search, 0u };
					uint32_t const way_in = 1u << (int(cur.Dir) * 5 + int(cur.Run));	// Run is 0 to 4
					if ((seen.Ways & way_in) != 0u) continue;
					int const node_id = int(nodes.size());
					seen.Ways |= way_in;
					nodes.push_back(Node{ cur.Cell, cur.Dir, cur.Parent });

					if (cur.Parent >= 0) {
						int const came = int(nodes[size_t(cur.Parent)].Dir);
						if (int(cur.Dir) == came) {
							bool hit = goals.find(GoalKey{ cur.Cell, int8_t(came) }) != goals.end()
								|| goals.find(GoalKey{ cur.Cell, -1 }) != goals.end();
							if (hit) {
								std::vector<int> way;
								for (int at = node_id; at >= 0; at = nodes[size_t(at)].Parent) {
									way.push_back(nodes[size_t(at)].Cell);
								}
								std::reverse(way.begin(), way.end());
								out_way = Cut_Short(std::move(way));
								return true;
							}
						}
					}
					if (cur.Cost > limit) return false;
					uint8_t const hc = G.Cells[size_t(cur.Cell)].High;
					if (hc < 4 && ((hc ^ cur.Dir) & 1) != 0) continue;
					if (!May_Go(cur.Cell, cur.Dir)) continue;
					int const n = cur.Cell + Step4[cur.Dir];
					if (Net[size_t(n)] != 0 || Touching(n, but)) continue;

					int kn = cur.Cost;
					if (guide == nullptr) {
						kn += Cost[size_t(n)];
						kn += Halo[size_t(n)];
						if (shun != nullptr) {
							auto const si = shun->find(n);
							if (si != shun->end()) kn += si->second;
						}
						if (shake_turn > 0) {
							kn += Shaken_At(shake_turn, G.Cell_X(n), G.Cell_Y(n));
						}
					} else {
						auto const git = guide->find(n);
						if (git == guide->end()) continue;
						kn += git->second;
					}
					for (int s = 0; s < SIDES; s++) {
						if (s == Opposite(cur.Dir)) continue;
						uint8_t r = 0;
						int e = bend;
						if (s == int(cur.Dir)) {
							r = uint8_t(std::min<int>(cur.Run + 1, 4));
							e = run_cost != nullptr ? run_cost[r] : 0;
						}
						heap.push(HeapItem{ kn + e, seq++, n, uint8_t(s), r, node_id });
					}
				}
				return false;
			}

			bool Is_Good(std::vector<int> const & way, int most, int straight = STRAIGHT_MOST, int slant_most = SLANT_MOST) const
			{
				if (way.empty() || int(way.size()) > most) return false;
				std::unordered_map<int, int> at;
				at.reserve(way.size() * 2);
				for (int i = 0; i < int(way.size()); i++) {
					if (!at.emplace(way[size_t(i)], i).second) return false;
				}
				for (int i = 0; i < int(way.size()); i++) {
					int const c = way[size_t(i)];
					int const cx = G.Cell_X(c);
					int const cy = G.Cell_Y(c);
					for (int s = 0; s < SIDES; s++) {
						int const nx = cx + DX[s];
						int const ny = cy + DY[s];
						if (!G.In_Bounds(nx, ny)) continue;
						auto const it = at.find(G.Pack(nx, ny));
						if (it != at.end() && std::abs(i - it->second) != 1) return false;
					}
				}
				if (Copies > 1) {
					for (int c : way) {
						for (int k = 1; k < Copies; k++) {
							int const t = Turned(c, k);
							if (t < 0) return false;
							int const tx = G.Cell_X(t);
							int const ty = G.Cell_Y(t);
							if (at.find(t) != at.end()) return false;
							for (int d = 0; d < 8; d++) {
								int const nx = tx + D8X[d];
								int const ny = ty + D8Y[d];
								if (G.In_Bounds(nx, ny) && at.find(G.Pack(nx, ny)) != at.end()) return false;
							}
						}
					}
				}
				int run = 1;
				int slant = 1;
				for (int i = 1; i + 1 < int(way.size()); i++) {
					int const m_cur = way[size_t(i + 1)] - way[size_t(i)];
					int const m_prev = way[size_t(i)] - way[size_t(i - 1)];
					int const m_prev2 = i > 1 ? (way[size_t(i - 1)] - way[size_t(i - 2)]) : 0;
					run = (m_cur == m_prev) ? (run + 1) : 1;
					if (i > 1 && m_cur == m_prev2 && m_cur != m_prev) slant++;
					else if (m_cur != m_prev) slant = 2;
					else slant = 1;
					if (run > straight + 1 || slant > slant_most + 1) return false;
				}
				return true;
			}

			std::vector<int> Even(
				std::vector<int> const & way,
				std::vector<StartEntry> const & starts,
				std::unordered_map<GoalKey, int, GoalHash> const & goals,
				std::vector<int> const & but) const
			{
				int const n = int(way.size());
				if (n < 3) return way;
				std::vector<std::pair<int, int>> line(static_cast<std::size_t>(n));
				for (int i = 0; i < n; i++) {
					int const reach = std::min({ 4, i, n - 1 - i });
					int w = 0;
					int sx = 0;
					int sy = 0;
					for (int j = -reach; j <= reach; j++) {
						int const k = GUIDE[j + 4];
						w += k;
						sx += k * G.Cell_X(way[size_t(i + j)]);
						sy += k * G.Cell_Y(way[size_t(i + j)]);
					}
					line[size_t(i)] = { (16 * sx) / w, (16 * sy) / w };
				}
				std::unordered_map<int, int> guide;
				for (int i = 0; i < n; i++) {
					int const steps = (i + 1 < n) ? 4 : 1;
					auto const a = line[size_t(i)];
					auto const b = line[size_t(std::min(i + 1, n - 1))];
					for (int m = 0; m < steps; m++) {
						int const x = (a.first * (4 - m) + b.first * m) / 4;
						int const y = (a.second * (4 - m) + b.second * m) / 4;
						for (int cy = y / 16 - 1; cy <= y / 16 + 2; cy++) {
							for (int cx = x / 16 - 1; cx <= x / 16 + 2; cx++) {
								if (!G.In_Bounds(cx, cy)) continue;
								int const c = G.Pack(cx, cy);
								if (Cost[size_t(c)] == 0) continue;
								int const dx = cx * 16 - x;
								int const dy = cy * 16 - y;
								int const d = 4 + (dx * dx + dy * dy) / 8;
								auto const it = guide.find(c);
								if (it == guide.end() || d < it->second) guide[c] = d;
							}
						}
					}
				}
				std::vector<StartEntry> st;
				for (StartEntry const & q : starts) {
					if (q.Cell == way.front()) st.push_back(q);
				}
				std::unordered_map<GoalKey, int, GoalHash> ends;
				for (auto const & kv : goals) {
					if (kv.first.Cell == way.back()) ends.emplace(kv.first, kv.second);
				}
				std::vector<int> got;
				if (Find(st, ends, n * 2, but, 0, nullptr, &guide, false, got) && Is_Good(got, n + 4)) {
					return got;
				}
				return way;
			}

			bool Find_To(
				std::vector<StartEntry> const & go,
				std::vector<std::pair<int, int>> const & come,
				int most,
				std::vector<int> const & but,
				int shake_turn,
				std::unordered_map<int, int> const * shun,
				bool gentle,
				std::vector<int> & out_way) const
			{
				std::unordered_map<GoalKey, int, GoalHash> goals;
				for (auto const & cs : come) {
					for (int t = 0; t < SIDES; t++) {
						if (t != Opposite(cs.second)) {
							goals[GoalKey{ cs.first, int8_t(t) }] = 0;
						}
					}
				}
				std::vector<int> way;
				if (!Find(go, goals, most, but, shake_turn, shun, nullptr, gentle, way)) {
					return false;
				}
				out_way = Even(way, go, goals, but);
				return true;
			}

			bool Keeps_Off(std::vector<int> const & way, int first_ok = -1, int last_ok = -1) const
			{
				for (int i = 0; i < int(way.size()); i++) {
					int const c = way[size_t(i)];
					int const x = G.Cell_X(c);
					int const y = G.Cell_Y(c);
					for (int s = 0; s < SIDES; s++) {
						int const nx = x + DX[s];
						int const ny = y + DY[s];
						if (!G.In_Bounds(nx, ny)) continue;
						int const n = G.Pack(nx, ny);
						if (Net[size_t(n)] == 0) continue;
						if (i == 0 && n == first_ok) continue;
						if (i + 1 == int(way.size()) && n == last_ok) continue;
						return false;
					}
				}
				return true;
			}

			int Side_Index(int from, int to) const
			{
				int const d = to - from;
				for (int s = 0; s < SIDES; s++) {
					if (Step4[s] == d) return s;
				}
				return -1;
			}

			void Fresh()
			{
				for (int c : HaloCells) Halo[size_t(c)] = 0;
				HaloCells.clear();
				std::vector<int> seeds;
				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						int const c = G.Pack(x, y);
						if (Net[size_t(c)] != 0) seeds.push_back(c);
					}
				}
				auto const dist = Spread(seeds, 4);
				for (auto const & kv : dist) {
					if (kv.second > 1 && kv.second <= 4) {
						Halo[size_t(kv.first)] = NEAR_PATH[kv.second];
						HaloCells.push_back(kv.first);
					}
				}
			}

			void Lay(
				std::vector<int> const & way,
				TrailKind what,
				int system,
				CellKind first_kind = CellKind::NONE,
				uint8_t first_joint = 0,
				CellKind last_kind = CellKind::NONE,
				uint8_t last_joint = 0,
				uint8_t first_open = 0,
				uint8_t last_open = 0)
			{
				std::vector<uint8_t> sides(way.size(), 0);
				for (int i = 0; i < int(way.size()); i++) {
					if (i > 0) sides[size_t(i)] |= uint8_t(Bit(Side_Index(way[size_t(i)], way[size_t(i - 1)])));
					if (i + 1 < int(way.size())) sides[size_t(i)] |= uint8_t(Bit(Side_Index(way[size_t(i)], way[size_t(i + 1)])));
				}
				sides.front() |= first_open;
				sides.back() |= last_open;
				int const num = int(Trails.size());
				for (int k = 0; k < Copies; k++) {
					for (int i = 0; i < int(way.size()); i++) {
						int const q = Turned(way[size_t(i)], k);
						if (q < 0) continue;
						Net[size_t(q)] |= uint8_t(Turned_Sides(sides[size_t(i)], k));
						Order[size_t(q)] = num;
						SystemOf[size_t(q)] = system;
					}
					if (first_kind != CellKind::NONE) {
						int const q = Turned(way.front(), k);
						if (q >= 0) {
							Kind[size_t(q)] = uint8_t(first_kind);
							JointSide[size_t(q)] = uint8_t(Turned_Side(first_joint, k));
						}
					}
					if (last_kind != CellKind::NONE) {
						int const q = Turned(way.back(), k);
						if (q >= 0) {
							Kind[size_t(q)] = uint8_t(last_kind);
							JointSide[size_t(q)] = uint8_t(Turned_Side(last_joint, k));
						}
					}
				}
				Trails.push_back(Trail{ what, system, way });
				Fresh();
			}

			void Join(int cell, int side)
			{
				for (int k = 0; k < Copies; k++) {
					int const q = Turned(cell, k);
					if (q >= 0) Net[size_t(q)] |= uint8_t(Bit(Turned_Side(side, k)));
				}
				Fresh();
			}

			bool Is_Joint(int cell, int room = JOINT_ROOM) const
			{
				auto const two = [&](int c) {
					return Popcount4(Net[size_t(c)]) == 2 && Kind[size_t(c)] == uint8_t(CellKind::NONE);
				};
				if (!two(cell) || G.Cells[size_t(cell)].High < 4) return false;
				for (int s = 0; s < SIDES; s++) {
					if ((Net[size_t(cell)] & Bit(s)) == 0) continue;
					int c = cell;
					int came = s;
					for (int step = 0; step < room; step++) {
						int const nx = G.Cell_X(c) + DX[came];
						int const ny = G.Cell_Y(c) + DY[came];
						if (!G.In_Bounds(nx, ny)) return false;
						c = G.Pack(nx, ny);
						if (Net[size_t(c)] == 0 || !two(c)) return false;
						int next_dir = -1;
						for (int t = 0; t < SIDES; t++) {
							if ((Net[size_t(c)] & Bit(t)) != 0 && t != Opposite(came)) {
								next_dir = t;
								break;
							}
						}
						if (next_dir < 0) return false;
						came = next_dir;
					}
				}
				return true;
			}

			bool Is_Apart(int cell, int room, int system = -999999) const
			{
				// Only a cell of the square about it can lie so near.
				int const cx = G.Cell_X(cell);
				int const cy = G.Cell_Y(cell);
				for (int y = std::max(0, cy - room); y <= std::min(G.Height - 1, cy + room); y++) {
					for (int x = std::max(0, cx - room); x <= std::min(G.Width - 1, cx + room); x++) {
						int const c = G.Pack(x, y);
						if (Net[size_t(c)] == 0) continue;
						if (system != -999999 && SystemOf[size_t(c)] == system) continue;
						return false;
					}
				}
				return true;
			}

			std::vector<int> Forks(int system, bool everywhere = false) const
			{
				std::vector<int> out;
				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						int const c = G.Pack(x, y);
						if (Net[size_t(c)] == 0 || SystemOf[size_t(c)] != system || Order[size_t(c)] < 0) continue;
						if (!everywhere && !OwnFlag[size_t(c)]) continue;
						if (Is_Joint(c)) out.push_back(c);
					}
				}
				return out;
			}

			std::vector<Reason> Gather_Reasons() const
			{
				std::vector<Reason> out;
				std::vector<uint8_t> crowd(G.Cells.size(), 0);
				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						if ((G.At(x, y).Flags & FLAG_TREE) == 0) continue;
						for (int dy = -2; dy <= 2; dy++) {
							for (int dx = -2; dx <= 2; dx++) {
								int const nx = x + dx;
								int const ny = y + dy;
								if (G.In_Bounds(nx, ny)) {
									int const q = G.Pack(nx, ny);
									if (crowd[size_t(q)] < 255) crowd[size_t(q)]++;
								}
							}
						}
					}
				}
				for (int y = 3; y < G.Height - 3; y++) {
					for (int x = 3; x < G.Width - 3; x++) {
						int const c = G.Pack(x, y);
						if (Cost[size_t(c)] == 0 || G.Cells[size_t(c)].High != 4) continue;
						uint8_t seen_mask = 0;
						auto const add = [&](uint8_t w, uint8_t sides) {
							if ((seen_mask & (1u << w)) == 0u) {
								seen_mask |= uint8_t(1u << w);
								out.push_back(Reason{ c, w, sides });
							}
						};
						int8_t const lv = G.Cells[size_t(c)].Level;
						for (int s = 0; s < SIDES; s++) {
							int const nx = x + DX[s];
							int const ny = y + DY[s];
							if (!G.In_Bounds(nx, ny)) continue;
							int const n = G.Pack(nx, ny);
							CellInfo const & ni = G.Cells[size_t(n)];
							uint8_t const back = uint8_t(ALL_SIDES & ~Bit(s));
							if ((ni.Flags & FLAG_TREE) != 0 && crowd[size_t(n)] <= 2) add(END_TREE, back);
							else if ((ni.Flags & FLAG_TRUNK) != 0) add(END_TRUNK, back);
							if (Cost[size_t(n)] != 0) continue;
							if (ni.Feature == FEAT_CLIFF || ni.Feature == FEAT_ROCK) {
								bool view = false;
								for (int k = 1; k <= 3; k++) {
									int const qx = x + DX[s] * k;
									int const qy = y + DY[s] * k;
									if (G.In_Bounds(qx, qy)) {
										CellInfo const & qi = G.At(qx, qy);
										if ((qi.Flags & FLAG_THERE) != 0 && qi.Level + 2 <= lv) {
											view = true;
											break;
										}
									}
								}
								if (view) add(END_VIEW, back);
								else if (ni.Feature == FEAT_ROCK && ni.Level >= lv) add(END_ROCK, back);
							}
							if (ni.Feature == FEAT_SHORE) {
								bool sea = false;
								for (int k = 1; k <= 3; k++) {
									int const qx = x + DX[s] * k;
									int const qy = y + DY[s] * k;
									if (G.In_Bounds(qx, qy) && G.At(qx, qy).Feature == FEAT_WATER) {
										sea = true;
										break;
									}
								}
								if (sea) add(END_SHORE, back);
							}
							if (ni.Feature == FEAT_CREEK) add(END_WATER, back);
						}
						if (crowd[size_t(c)] >= 5) add(END_WOODS, uint8_t(ALL_SIDES));
					}
				}
				return out;
			}

			/// Every place a path could begin at. Those that lie under a path by now are for the caller to leave out.
			std::vector<Source> Gather_Sources() const
			{
				std::vector<Source> out;
				for (int y = 3; y < G.Height - 3; y++) {
					for (int x = 3; x < G.Width - 3; x++) {
						int const c = G.Pack(x, y);
						if (Cost[size_t(c)] == 0 || G.Cells[size_t(c)].High != 4) continue;
						int8_t const lv = G.Cells[size_t(c)].Level;
						for (int s = 0; s < SIDES; s++) {
							int const nx = x + DX[s];
							int const ny = y + DY[s];
							if (!G.In_Bounds(nx, ny)) continue;
							CellInfo const & ni = G.At(nx, ny);
							if ((ni.Flags & FLAG_ROAD) != 0 && ni.High == 4 && ni.Level == lv) {
								int const ax = nx + DX[(s + 1) & 3];
								int const ay = ny + DY[(s + 1) & 3];
								int const bx = nx + DX[(s + 3) & 3];
								int const by = ny + DY[(s + 3) & 3];
								if (G.In_Bounds(ax, ay) && G.In_Bounds(bx, by)
									&& (G.At(ax, ay).Flags & FLAG_ROAD) != 0 && (G.At(bx, by).Flags & FLAG_ROAD) != 0) {
									out.push_back(Source{ c, 0, int8_t(Opposite(s)), CellKind::MEET, uint8_t(s), uint8_t(Bit(s)) });
								}
							} else if ((ni.Flags & FLAG_HOUSE) != 0) {
								out.push_back(Source{ c, 1, int8_t(Opposite(s)), CellKind::SPOT, 0, 0 });
							} else if ((ni.Flags & FLAG_BOARD) != 0) {
								out.push_back(Source{ c, 2, -1, CellKind::SPOT, 0, 0 });
							}
						}
					}
				}
				return out;
			}

			struct OldEnd
			{
				int Cell = 0;
				int8_t LeaveSide = 0;
				CellKind Piece = CellKind::NONE;
				uint8_t Joint = 0;
				uint8_t OpenBehind = 0;
				bool operator<(OldEnd const & rhs) const
				{
					if (Cell != rhs.Cell) return Cell < rhs.Cell;
					if (LeaveSide != rhs.LeaveSide) return LeaveSide < rhs.LeaveSide;
					return int(Piece) < int(rhs.Piece);
				}
			};

			void Relay()
			{
				std::vector<int> old_cells;
				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						int const c = G.Pack(x, y);
						if (OldFlag[size_t(c)]) old_cells.push_back(c);
					}
				}
				std::unordered_set<int> seen;
				int done = 0;
				for (int seed_cell : old_cells) {
					if (seen.count(seed_cell) != 0 || Net[size_t(seed_cell)] != 0) continue;
					std::vector<int> part;
					std::vector<int> todo(1, seed_cell);
					seen.insert(seed_cell);
					while (!todo.empty()) {
						int const c = todo.back();
						todo.pop_back();
						part.push_back(c);
						uint8_t const oo = G.Cells[size_t(c)].OldOpen;
						int const cx = G.Cell_X(c);
						int const cy = G.Cell_Y(c);
						for (int s = 0; s < SIDES; s++) {
							if ((oo & Bit(s)) == 0) continue;
							int const nx = cx + DX[s];
							int const ny = cy + DY[s];
							if (!G.In_Bounds(nx, ny)) continue;
							int const n = G.Pack(nx, ny);
							if (OldFlag[size_t(n)] && seen.insert(n).second) {
								todo.push_back(n);
							}
						}
					}
					std::sort(part.begin(), part.end());
					std::unordered_set<int> part_set(part.begin(), part.end());
					std::vector<OldEnd> ends;
					for (int c : part) {
						uint8_t const oo = G.Cells[size_t(c)].OldOpen;
						int const cx = G.Cell_X(c);
						int const cy = G.Cell_Y(c);
						for (int s = 0; s < SIDES; s++) {
							if ((oo & Bit(s)) == 0) continue;
							int const nx = cx + DX[s];
							int const ny = cy + DY[s];
							int const n = G.In_Bounds(nx, ny) ? G.Pack(nx, ny) : -1;
							if (n < 0 || part_set.count(n) == 0) {
								bool const neck = n >= 0 && G.Cells[size_t(n)].Feature == FEAT_NECK_JOINT;
								ends.push_back(OldEnd{ c, int8_t(Opposite(s)), neck ? CellKind::NECK : CellKind::MEET, uint8_t(s), uint8_t(Bit(s)) });
							}
						}
						if (Popcount4(oo) == 1) {
							int only_s = 0;
							for (int s = 0; s < SIDES; s++) {
								if ((oo & Bit(s)) != 0) only_s = s;
							}
							ends.push_back(OldEnd{ c, int8_t(only_s), CellKind::SPOT, 0, 0 });
						}
					}
					int const system = -100 - done;
					std::unordered_set<int> mine;
					for (int c : part) {
						for (int k = 0; k < Copies; k++) {
							int const q = Turned(c, k);
							if (q >= 0) {
								mine.insert(q);
								seen.insert(q);
							}
						}
					}
					// Temporarily close other old runs still waiting to be laid.
					std::vector<std::pair<int, int>> saved;
					std::unordered_set<int> closed;
					for (int c : old_cells) {
						if (mine.count(c) != 0 || Net[size_t(c)] != 0) continue;
						int const cx = G.Cell_X(c);
						int const cy = G.Cell_Y(c);
						for (int d = -1; d < SIDES; d++) {
							int const nx = d < 0 ? cx : cx + DX[d];
							int const ny = d < 0 ? cy : cy + DY[d];
							if (!G.In_Bounds(nx, ny)) continue;
							int const q = G.Pack(nx, ny);
							if (mine.count(q) == 0 && closed.insert(q).second) {
								saved.emplace_back(q, Cost[size_t(q)]);
								Cost[size_t(q)] = 0;
							}
						}
					}
					Keep_Old(part, part_set, mine, ends, system);
					for (auto const & kv : saved) Cost[size_t(kv.first)] = kv.second;
					done++;
				}
			}

			bool Lay_Again(std::vector<int> const & part, std::vector<OldEnd> ends, int system, int turn)
			{
				std::sort(ends.begin(), ends.end());
				int best_i = 0;
				int best_j = 1;
				int best_d = -1;
				for (int i = 0; i < int(ends.size()); i++) {
					for (int j = i + 1; j < int(ends.size()); j++) {
						int const d = Far(G, ends[size_t(i)].Cell, ends[size_t(j)].Cell);
						if (d > best_d) {
							best_d = d;
							best_i = i;
							best_j = j;
						}
					}
				}
				OldEnd const a = ends[size_t(best_i)];
				OldEnd const b = ends[size_t(best_j)];
				int const most = int(part.size()) * 2 + 8;
				std::vector<StartEntry> go = { StartEntry{ a.Cell, a.LeaveSide } };
				std::unordered_map<GoalKey, int, GoalHash> come;
				come[GoalKey{ b.Cell, int8_t(Opposite(b.LeaveSide)) }] = 0;
				std::vector<int> way;
				if (!Find(go, come, most, {}, turn, nullptr, nullptr, turn > 0, way)) return false;
				way = Even(way, go, come, {});
				if (!Is_Good(way, most, NARROW_STRAIGHT, NARROW_SLANT) || !Keeps_Off(way)) return false;
				Lay(way, TrailKind::LINK, system, a.Piece, a.Joint, b.Piece, b.Joint, a.OpenBehind, b.OpenBehind);

				for (int idx = 0; idx < int(ends.size()); idx++) {
					if (idx == best_i || idx == best_j) continue;
					OldEnd const & e = ends[size_t(idx)];
					std::vector<int> const forks = Forks(system, true);
					std::vector<std::pair<int, int>> come_f;
					for (int f : forks) {
						for (int s = 0; s < SIDES; s++) {
							if ((Net[size_t(f)] & Bit(s)) == 0 && May_Go(f, s)) {
								come_f.emplace_back(f + Step4[s], Opposite(s));
							}
						}
					}
					std::vector<int> branch;
					if (!Find_To({ StartEntry{ e.Cell, e.LeaveSide } }, come_f, most, forks, turn, nullptr, turn > 0, branch)) {
						return false;
					}
					if (!Is_Good(branch, most, NARROW_STRAIGHT, NARROW_SLANT)) return false;
					int fork_cell = -1;
					int fork_side = -1;
					for (int s = 0; s < SIDES; s++) {
						int const nx = G.Cell_X(branch.back()) + DX[s];
						int const ny = G.Cell_Y(branch.back()) + DY[s];
						if (!G.In_Bounds(nx, ny)) continue;
						int const n = G.Pack(nx, ny);
						if (std::find(come_f.begin(), come_f.end(), std::pair<int, int>{ branch.back(), s }) != come_f.end()
							&& Is_Joint(n)) {
							fork_cell = n;
							fork_side = s;
							break;
						}
					}
					if (fork_cell < 0 || !Keeps_Off(branch, -1, fork_cell)) return false;
					Lay(branch, TrailKind::LINK, system, e.Piece, e.Joint, CellKind::NONE, 0, e.OpenBehind, uint8_t(Bit(fork_side)));
					Join(fork_cell, Opposite(fork_side));
				}
				return true;
			}

			void Settle_Kept(std::vector<int> const & part, std::unordered_set<int> const & mine)
			{
				for (int iter = 0; iter <= int(part.size()); iter++) {
					int hit_c = -1;
					int hit_s = -1;
					for (int c : part) {
						if (Net[size_t(c)] == 0) continue;
						int const cx = G.Cell_X(c);
						int const cy = G.Cell_Y(c);
						for (int s = 0; s < SIDES; s++) {
							int const nx = cx + DX[s];
							int const ny = cy + DY[s];
							if (!G.In_Bounds(nx, ny)) continue;
							int const n = G.Pack(nx, ny);
							if (Net[size_t(n)] != 0 && mine.count(n) == 0 && (Net[size_t(c)] & Bit(s)) == 0) {
								hit_c = c;
								hit_s = s;
								break;
							}
						}
						if (hit_c >= 0) break;
					}
					if (hit_c < 0) return;
					int const n = hit_c + Step4[hit_s];
					int const ones_c = Popcount4(Net[size_t(hit_c)]);
					int const ones_n = Popcount4(Net[size_t(n)]);
					CellKind const kc = CellKind(Kind[size_t(hit_c)]);
					CellKind const kn = CellKind(Kind[size_t(n)]);
					if ((kc == CellKind::NONE || kc == CellKind::SPOT) && ones_c < 3
						&& (kn == CellKind::NONE || kn == CellKind::SPOT) && ones_n < 3
						&& G.Cells[size_t(hit_c)].High == 4 && G.Cells[size_t(n)].High == 4
						&& G.Cells[size_t(hit_c)].Level == G.Cells[size_t(n)].Level) {
						for (int k = 0; k < Copies; k++) {
							int const qc = Turned(hit_c, k);
							int const qn = Turned(n, k);
							if (qc >= 0) Kind[size_t(qc)] = uint8_t(CellKind::NONE);
							if (qn >= 0) Kind[size_t(qn)] = uint8_t(CellKind::NONE);
						}
						Join(hit_c, hit_s);
						Join(n, Opposite(hit_s));
					} else if (kc == CellKind::SPOT && ones_c == 1) {
						int t = 0;
						for (int s = 0; s < SIDES; s++) {
							if ((Net[size_t(hit_c)] & Bit(s)) != 0) t = s;
						}
						int const b = hit_c + Step4[t];
						for (int k = 0; k < Copies; k++) {
							int const q = Turned(hit_c, k);
							int const w = Turned(b, k);
							if (q >= 0) {
								Net[size_t(q)] = 0;
								Kind[size_t(q)] = uint8_t(CellKind::NONE);
								JointSide[size_t(q)] = 0;
								Order[size_t(q)] = -2;
								SystemOf[size_t(q)] = -1;
							}
							if (w >= 0) {
								Net[size_t(w)] &= uint8_t(~Bit(Turned_Side(Opposite(t), k)));
								if (Kind[size_t(w)] == uint8_t(CellKind::NONE)) Kind[size_t(w)] = uint8_t(CellKind::SPOT);
							}
						}
					} else {
						return;
					}
				}
			}

			void Keep_Old(
				std::vector<int> const & part,
				std::unordered_set<int> const & part_set,
				std::unordered_set<int> const & mine,
				std::vector<OldEnd> const & ends,
				int system)
			{
				bool apart = true;
				for (int k = 1; k < Copies && apart; k++) {
					for (int c : part) {
						int const q = Turned(c, k);
						if (q < 0 || part_set.count(q) != 0) {
							apart = false;
							break;
						}
					}
				}
				if (ends.size() >= 2 && part.size() >= 4 && apart) {
					auto const net_bak = Net;
					auto const kind_bak = Kind;
					auto const joint_bak = JointSide;
					auto const order_bak = Order;
					auto const sys_bak = SystemOf;
					size_t const trail_bak = Trails.size();
					for (int turn = 0; turn < 4; turn++) {
						if (Lay_Again(part, ends, system, turn)) {
							OldRelaid++;
							return;
						}
						Net = net_bak;
						Kind = kind_bak;
						JointSide = joint_bak;
						Order = order_bak;
						SystemOf = sys_bak;
						Trails.resize(trail_bak);
						Fresh();
					}
				}
				for (int c : part) {
					if (Net[size_t(c)] != 0) continue;
					uint8_t const oo = G.Cells[size_t(c)].OldOpen;
					for (int k = 0; k < Copies; k++) {
						int const q = Turned(c, k);
						if (q < 0) continue;
						Net[size_t(q)] = uint8_t(Turned_Sides(oo, k));
						Kind[size_t(q)] = uint8_t(CellKind::NONE);
						Order[size_t(q)] = -1;
						SystemOf[size_t(q)] = system;
					}
				}
				for (OldEnd const & e : ends) {
					if (e.Piece == CellKind::SPOT) {
						bool has_joint = false;
						for (OldEnd const & o : ends) {
							if (o.Cell == e.Cell && o.Piece != CellKind::SPOT) {
								has_joint = true;
								break;
							}
						}
						if (has_joint) continue;
					}
					for (int k = 0; k < Copies; k++) {
						int const q = Turned(e.Cell, k);
						if (q < 0) continue;
						Kind[size_t(q)] = uint8_t(e.Piece);
						if (e.Piece != CellKind::SPOT) {
							JointSide[size_t(q)] = uint8_t(Turned_Side(e.Joint, k));
						}
					}
				}
				OldKept++;
				Settle_Kept(part, mine);
				Fresh();
			}

			int Pick_Weighted(std::vector<std::pair<int, int>> const & items)
			{
				int total = 0;
				for (auto const & kv : items) total += kv.second;
				if (total <= 0) return -1;
				int at = Roll(0, total - 1);
				for (auto const & kv : items) {
					at -= kv.second;
					if (at < 0) return kv.first;
				}
				return items.back().first;
			}

			bool Glade_At(int corner, std::array<int, 4> & c4) const
			{
				int const cx = G.Cell_X(corner);
				int const cy = G.Cell_Y(corner);
				if (cx < 1 || cy < 1 || cx + 2 >= G.Width || cy + 2 >= G.Height) return false;
				c4 = { G.Pack(cx, cy), G.Pack(cx + 1, cy), G.Pack(cx, cy + 1), G.Pack(cx + 1, cy + 1) };
				int8_t const lv = G.Cells[size_t(corner)].Level;
				for (int q : c4) {
					if (Net[size_t(q)] != 0 || Touching(q, {}) || Cost[size_t(q)] == 0 || G.Cells[size_t(q)].High != 4 || G.Cells[size_t(q)].Level != lv) {
						return false;
					}
				}
				int open_ring = 0;
				for (int dy = -1; dy <= 2; dy++) {
					for (int dx = -1; dx <= 2; dx++) {
						int const q = G.Pack(cx + dx, cy + dy);
						if (Cost[size_t(q)] != 0 && G.Cells[size_t(q)].High == 4 && G.Cells[size_t(q)].Level == lv) {
							open_ring++;
						}
					}
				}
				if (open_ring < 13) return false;
				if (Copies > 1) {
					for (int q : c4) {
						for (int k = 1; k < Copies; k++) {
							int const t = Turned(q, k);
							if (t < 0 || Far(G, corner, t) <= 4) return false;
						}
					}
				}
				return true;
			}

			bool Is_Way_Left(int cell) const
			{
				int const x = G.Cell_X(cell);
				int const y = G.Cell_Y(cell);
				int8_t const lv = G.Cells[size_t(cell)].Level;
				bool ok[8] = {};
				bool any_ok = false;
				for (int i = 0; i < 8; i++) {
					int const nx = x + D8X[i];
					int const ny = y + D8Y[i];
					if (G.In_Bounds(nx, ny)) {
						int const q = G.Pack(nx, ny);
						ok[i] = Cost[size_t(q)] != 0 && std::abs(G.Cells[size_t(q)].Level - lv) <= 1;
						any_ok = any_ok || ok[i];
					}
				}
				if (!any_ok) return false;
				int runs = 0;
				for (int i = 0; i < 8; i++) {
					if (ok[i] && !ok[(i + 7) & 7]) runs++;
				}
				return runs <= 1;
			}

			void Clear_And_Furnish(int inlet, std::array<int, 4> const & c4)
			{
				int const x0 = G.Cell_X(c4[0]);
				int const y0 = G.Cell_Y(c4[0]);
				for (int q : c4) {
					unsigned const inner = Bit(G.Cell_X(q) == x0 ? EAST : WEST) | Bit(G.Cell_Y(q) == y0 ? SOUTH : NORTH);
					for (int k = 0; k < Copies; k++) {
						int const t = Turned(q, k);
						int const tin = Turned(inlet, k);
						if (t < 0 || tin < 0) continue;
						unsigned const ti = Turned_Sides(inner, k);
						Inner[size_t(t)] = uint8_t(ti);
						Net[size_t(t)] |= uint8_t(ti);
						Kind[size_t(t)] = uint8_t(CellKind::GLADE);
						Order[size_t(t)] = Order[size_t(tin)];
						SystemOf[size_t(t)] = SystemOf[size_t(tin)];
					}
				}
				Glades++;
				Fresh();
				static constexpr ThingKind PICK[4] = { ThingKind::FIRE, ThingKind::BENCH, ThingKind::TABLE, ThingKind::FIRE };
				ThingKind const what = PICK[Roll(0, 3)];
				if (what == ThingKind::FIRE) {
					for (int k = 0; k < Copies; k++) {
						int best = INT_MAX;
						for (int q : c4) {
							int const t = Turned(q, k);
							if (t >= 0) best = std::min(best, t);
						}
						if (best != INT_MAX) Things[best] = ThingKind::FIRE;
					}
					return;
				}
				std::vector<int> ring;
				for (int dy = -1; dy <= 2; dy++) {
					for (int dx = -1; dx <= 2; dx++) {
						bool const y_edge = (dy == -1 || dy == 2);
						bool const x_edge = (dx == -1 || dx == 2);
						if (y_edge == x_edge) continue;
						int const nx = x0 + dx;
						int const ny = y0 + dy;
						if (!G.In_Bounds(nx, ny)) continue;
						int const q = G.Pack(nx, ny);
						if (Cost[size_t(q)] != 0 && Net[size_t(q)] == 0 && Is_Way_Left(q)) {
							ring.push_back(q);
						}
					}
				}
				if (!ring.empty()) {
					std::sort(ring.begin(), ring.end(), [&](int a, int b) {
						int const fa = Far(G, a, inlet);
						int const fb = Far(G, b, inlet);
						return fa != fb ? fa > fb : a < b;
					});
					for (int k = 0; k < Copies; k++) {
						int const t = Turned(ring.front(), k);
						if (t >= 0) Things[t] = what;
					}
				}
			}

			bool One_End(
				int at,
				std::pair<int, int> reach,
				std::vector<uint8_t> const & used,
				std::unordered_map<GoalKey, int, GoalHash> & out_goals,
				uint8_t & out_why,
				CellKind & out_piece,
				bool & out_has_glade,
				std::array<int, 4> & out_c4)
			{
				out_goals.clear();
				out_has_glade = false;
				std::vector<int> by[END_COUNT];
				for (int i = 0; i < int(Why.size()); i++) {
					Reason const & r = Why[size_t(i)];
					int const d = Far(G, at, r.Cell);
					if (d >= reach.first && d <= reach.second && Halo[size_t(r.Cell)] == 0
						&& Net[size_t(r.Cell)] == 0 && !Touching(r.Cell, {})) {
						by[r.Why].push_back(i);
					}
				}
				std::vector<std::pair<int, int>> choices;
				for (int k = 0; k < END_COUNT; k++) {
					bool avail = false;
					if (k == END_FADE) avail = true;
					else if (k == END_GLADE) avail = (reach.first >= 6);
					else avail = !by[k].empty();
					if (!avail) continue;
					int count = 0;
					for (uint8_t u : used) if (u == uint8_t(k)) count++;
					int const w = std::max(1, END_WEIGHT[k] * 4 / (1 + 2 * count));
					choices.emplace_back(k, w);
				}
				int const k = Pick_Weighted(choices);
				if (k < 0) return false;
				out_why = uint8_t(k);
				if (k == END_GLADE || k == END_FADE) {
					int const ax = G.Cell_X(at);
					int const ay = G.Cell_Y(at);
					int const hi = reach.second;
					for (int tries = 0; tries < 24; tries++) {
						int const x = ax + Roll(-hi, hi);
						int const y = ay + Roll(-hi, hi);
						if (x <= 4 || y <= 4 || x >= G.Width - 4 || y >= G.Height - 4) continue;
						int const c = G.Pack(x, y);
						if (Far(G, at, c) < reach.first || Cost[size_t(c)] == 0 || G.Cells[size_t(c)].High != 4
							|| Net[size_t(c)] != 0 || Halo[size_t(c)] != 0) {
							continue;
						}
						if (k == END_FADE) {
							out_goals[GoalKey{ c, -1 }] = 0;
							out_piece = CellKind::FADE;
							return true;
						}
						std::array<int, 4> c4{};
						if (Glade_At(c, c4)) {
							for (int q : c4) {
								int const qx = G.Cell_X(q);
								int const qy = G.Cell_Y(q);
								for (int s = 0; s < SIDES; s++) {
									int const px = qx - DX[s];
									int const py = qy - DY[s];
									int const p = G.In_Bounds(px, py) ? G.Pack(px, py) : -1;
									if (p != c4[0] && p != c4[1] && p != c4[2] && p != c4[3]) {
										out_goals[GoalKey{ q, int8_t(s) }] = 0;
									}
								}
							}
							out_piece = CellKind::GLADE;
							out_has_glade = true;
							out_c4 = c4;
							return true;
						}
					}
					return false;
				}
				Reason const & r = Why[size_t(by[k][size_t(Roll(0, int(by[k].size()) - 1))])];
				for (int s = 0; s < SIDES; s++) {
					if ((r.Sides & Bit(Opposite(s))) != 0) {
						out_goals[GoalKey{ r.Cell, int8_t(s) }] = 0;
					}
				}
				out_piece = (k == END_WOODS) ? CellKind::FADE : CellKind::SPOT;
				return true;
			}

			bool Make_Trail(
				std::vector<StartEntry> const & starts,
				int at,
				TrailKind what,
				int system,
				std::vector<uint8_t> & used,
				CellKind first_kind,
				uint8_t first_joint,
				uint8_t first_open,
				std::vector<int> const & but,
				int tries,
				std::vector<int> & out_way)
			{
				auto const reach = Reach_Of(what);
				int const most = Most_Len(what);
				for (int turn = 0; turn < tries; turn++) {
					std::unordered_map<GoalKey, int, GoalHash> goals;
					uint8_t why = END_FADE;
					CellKind end_piece = CellKind::SPOT;
					bool has_glade = false;
					std::array<int, 4> c4{};
					if (!One_End(at, reach, used, goals, why, end_piece, has_glade, c4)) continue;
					std::vector<int> way;
					if (!Find(starts, goals, most, but, turn, nullptr, nullptr, turn > 3, way)) continue;
					way = Even(way, starts, goals, but);
					if (!Is_Good(way, most) || int(way.size()) < std::max(3, reach.first - 1)) continue;
					if (!Keeps_Off(way, but.empty() ? -1 : but.front())) continue;
					if (has_glade) {
						int in_c4 = 0;
						bool bad = false;
						for (int c : way) {
							if (c == c4[0] || c == c4[1] || c == c4[2] || c == c4[3]) in_c4++;
						}
						if (in_c4 != 1) continue;
						for (int q : c4) {
							if (Net[size_t(q)] != 0 || Touching(q, but)) {
								bad = true;
								break;
							}
							if (q == way.back()) continue;
							int const qx = G.Cell_X(q);
							int const qy = G.Cell_Y(q);
							for (int s = 0; s < SIDES; s++) {
								int const nx = qx + DX[s];
								int const ny = qy + DY[s];
								if (!G.In_Bounds(nx, ny)) continue;
								int const n = G.Pack(nx, ny);
								if (std::find(way.begin(), way.end() - 1, n) != way.end() - 1) {
									bad = true;
									break;
								}
							}
							if (bad) break;
						}
						if (bad) continue;
					}
					int const apart_room = (what == TrailKind::MAIN) ? APART : 3;
					bool too_close = false;
					for (int i = 1; i < int(way.size()); i += 3) {
						if (!Is_Apart(way[size_t(i)], apart_room, system)) {
							too_close = true;
							break;
						}
					}
					if (too_close) continue;
					Lay(way, what, system, first_kind, first_joint, end_piece, 0, first_open, 0);
					if (has_glade) Clear_And_Furnish(way.back(), c4);
					used.push_back(why);
					out_way = std::move(way);
					return true;
				}
				return false;
			}

			int Room_Inside(std::vector<int> const & ring) const
			{
				int64_t s = 0;
				size_t const n = ring.size();
				for (size_t i = 0; i < n; i++) {
					int const a = ring[i];
					int const b = ring[(i + 1) % n];
					s += int64_t(G.Cell_X(a)) * G.Cell_Y(b) - int64_t(G.Cell_X(b)) * G.Cell_Y(a);
				}
				return int((std::llabs(s) - int64_t(n)) / 2 + 1);
			}

			bool Make_Loop(int system)
			{
				std::vector<std::vector<int>> candidates;
				for (Trail const & t : Trails) {
					if (t.System == system && (t.What == TrailKind::MAIN || t.What == TrailKind::LINK || t.What == TrailKind::BRANCH)) {
						candidates.push_back(t.Way);
					}
				}
				for (std::vector<int> const & way : candidates) {
					std::vector<int> good;
					for (int i = 0; i < int(way.size()); i++) {
						if (Is_Joint(way[size_t(i)], 2)) good.push_back(i);
					}
					std::vector<std::pair<int, int>> pairs;
					for (int a : good) {
						for (int b : good) {
							if (b - a >= 6 && b - a <= 17) pairs.emplace_back(a, b);
						}
					}
					int const tries = std::min(16, int(pairs.size()));
					for (int tr = 0; tr < tries; tr++) {
						auto const ab = pairs[size_t(Roll(0, int(pairs.size()) - 1))];
						int const a = ab.first;
						int const b = ab.second;
						std::vector<int> between(way.begin() + a, way.begin() + b + 1);
						auto const sp = Spread(between, 2);
						std::unordered_map<int, int> shun;
						for (auto const & kv : sp) {
							if (kv.second > 0) shun[kv.first] = 60;
						}
						for (int end_cell : { way[size_t(a)], way[size_t(b)] }) {
							int const ex = G.Cell_X(end_cell);
							int const ey = G.Cell_Y(end_cell);
							for (int d = 0; d < 8; d++) {
								int const nx = ex + D8X[d];
								int const ny = ey + D8Y[d];
								if (G.In_Bounds(nx, ny)) shun.erase(G.Pack(nx, ny));
							}
						}
						std::vector<StartEntry> go;
						std::vector<std::pair<int, int>> come;
						for (int s = 0; s < SIDES; s++) {
							if ((Net[size_t(way[size_t(a)])] & Bit(s)) == 0 && May_Go(way[size_t(a)], s)) {
								go.push_back(StartEntry{ way[size_t(a)] + Step4[s], int8_t(s) });
							}
							if ((Net[size_t(way[size_t(b)])] & Bit(s)) == 0 && May_Go(way[size_t(b)], s)) {
								come.emplace_back(way[size_t(b)] + Step4[s], Opposite(s));
							}
						}
						if (go.empty() || come.empty()) continue;
						int const most = (b - a) * 2 + 8;
						std::vector<int> got;
						if (!Find_To(go, come, most, { way[size_t(a)], way[size_t(b)] }, 0, &shun, false, got)) continue;
						if (!Is_Good(got, most) || !Keeps_Off(got, way[size_t(a)], way[size_t(b)])) continue;
						std::vector<int> ring = between;
						for (auto it = got.rbegin(); it != got.rend(); ++it) ring.push_back(*it);
						int const area = Room_Inside(ring);
						if (area < 4 || area > 60) continue;
						int const sa = Side_Index(got.front(), way[size_t(a)]);
						int const sb = Side_Index(got.back(), way[size_t(b)]);
						if (sa < 0 || sb < 0) continue;
						Lay(got, TrailKind::LOOP, system, CellKind::NONE, 0, CellKind::NONE, 0, uint8_t(Bit(sa)), uint8_t(Bit(sb)));
						Join(way[size_t(a)], Opposite(sa));
						Join(way[size_t(b)], Opposite(sb));
						Loops++;
						return true;
					}
				}
				return false;
			}

			void Make_Branches(int system, int count, std::vector<uint8_t> & used)
			{
				for (int n = 0; n < count; n++) {
					TrailKind const what = (n > 0 && Roll(0, 2) == 0) ? TrailKind::TAIL : TrailKind::BRANCH;
					for (int tr = 0; tr < 12; tr++) {
						std::vector<int> const forks = Forks(system);
						if (forks.empty()) return;
						int const f = forks[size_t(Roll(0, int(forks.size()) - 1))];
						std::vector<StartEntry> go;
						for (int s = 0; s < SIDES; s++) {
							if ((Net[size_t(f)] & Bit(s)) == 0 && May_Go(f, s) && !Touching(f + Step4[s], { f })) {
								go.push_back(StartEntry{ f + Step4[s], int8_t(s) });
							}
						}
						if (go.empty()) continue;
						std::vector<int> way;
						if (Make_Trail(go, f, what, system, used, CellKind::NONE, 0, 0, { f }, 3, way)) {
							int const s = Side_Index(f, way.front());
							if (s >= 0) {
								Join(f, s);
								Join(way.front(), Opposite(s));
							}
							break;
						}
					}
				}
			}

			int Name_Piece(int c) const
			{
				uint8_t const o = Net[size_t(c)];
				CellKind const k = CellKind(Kind[size_t(c)]);
				uint8_t const h = G.Cells[size_t(c)].High;
				int sides[4] = {};
				int n_sides = 0;
				for (int s = 0; s < SIDES; s++) {
					if ((o & Bit(s)) != 0) sides[n_sides++] = s;
				}
				if (k == CellKind::MEET || k == CellKind::NECK) {
					int open_out = sides[0];
					int const cx = G.Cell_X(c);
					int const cy = G.Cell_Y(c);
					for (int i = 0; i < n_sides; i++) {
						int const nx = cx + DX[sides[i]];
						int const ny = cy + DY[sides[i]];
						if (!G.In_Bounds(nx, ny) || Net[size_t(G.Pack(nx, ny))] == 0) {
							open_out = sides[i];
							break;
						}
					}
					if (n_sides == 1) return (k == CellKind::NECK ? PIECE_STUB : PIECE_SPOT) + sides[0];
					if (n_sides == 2 && (sides[0] ^ sides[1]) == 2) return (k == CellKind::NECK ? PIECE_NECK : PIECE_MEET) + open_out;
					if (n_sides == 2) return Bend_Piece(sides[0], sides[1], false, false);
					return RMGRoads::Piece_For(o);
				}
				if (h < 4) return PIECE_SLOPE + h;
				if (k == CellKind::GLADE) return Quarter_Piece(o, Inner[size_t(c)]);
				if (n_sides == 1) return (k == CellKind::FADE ? PIECE_FADE : PIECE_SPOT) + sides[0];
				if (n_sides == 2 && (sides[0] ^ sides[1]) != 2) {
					bool slant[2] = { false, false };
					int const cx = G.Cell_X(c);
					int const cy = G.Cell_Y(c);
					for (int i = 0; i < 2; i++) {
						int const s = sides[i];
						int const other = sides[1 - i];
						int const nx = cx + DX[s];
						int const ny = cy + DY[s];
						if (!G.In_Bounds(nx, ny)) continue;
						int const n = G.Pack(nx, ny);
						uint8_t const q = Net[size_t(n)];
						slant[i] = k == CellKind::NONE
							&& Kind[size_t(n)] == uint8_t(CellKind::NONE)
							&& G.Cells[size_t(n)].High == 4
							&& Popcount4(q) == 2
							&& q == uint8_t(Bit(Opposite(s)) | Bit(Opposite(other)));
					}
					return Bend_Piece(sides[0], sides[1], slant[0], slant[1]);
				}
				return RMGRoads::Piece_For(o);
			}

			Result Run()
			{
				Result res;
				Relay();

				Why.clear();
				for (Reason const & r : Gather_Reasons()) {
					if (OwnFlag[size_t(r.Cell)] || Copies == 1) Why.push_back(r);
				}
				int const whole = std::max(2, std::min(SYSTEMS_MOST, (G.LocalWidth * G.LocalHeight + SYSTEM_CELLS / 2) / SYSTEM_CELLS));
				int const wanted = (whole + Copies - 1) / Copies;
				res.SystemsWanted = wanted;

				std::vector<int> open_cells;
				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						int const c = G.Pack(x, y);
						if (OwnFlag[size_t(c)] && Cost[size_t(c)] != 0 && G.Cells[size_t(c)].High == 4) {
							open_cells.push_back(c);
						}
					}
				}
				if (open_cells.empty()) {
					Finish(res);
					return res;
				}

				std::vector<int> old_systems;
				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						int const sy = SystemOf[size_t(G.Pack(x, y))];
						if (sy <= -100 && std::find(old_systems.begin(), old_systems.end(), sy) == old_systems.end()) {
							old_systems.push_back(sy);
						}
					}
				}
				std::sort(old_systems.begin(), old_systems.end());
				for (int sy : old_systems) {
					if (Roll(0, 2) != 0) {
						std::vector<uint8_t> used;
						Make_Branches(sy, 1, used);
					}
				}

				std::vector<Source> sources;
				for (Source const & s : Gather_Sources()) {
					if (OwnFlag[size_t(s.Cell)]) sources.push_back(s);
				}

				int made = 0;
				for (int turn = 0; turn < wanted * 24 && made < wanted; turn++) {
					TrailKind const size = (turn < wanted * 12) ? TrailKind::MAIN : TrailKind::BRANCH;
					int const system = made;
					std::vector<uint8_t> used;
					std::vector<Source> src;
					for (Source const & s : sources) {
						if (Net[size_t(s.Cell)] == 0 && Is_Apart(s.Cell, APART)) src.push_back(s);
					}
					bool const nowhere = Roll(0, 9) < 3 || src.empty();
					std::vector<int> way;
					bool got = false;
					if (nowhere) {
						int const c = open_cells[size_t(Roll(0, int(open_cells.size()) - 1))];
						if (!Is_Apart(c, APART) || Net[size_t(c)] != 0) continue;
						std::vector<Reason> nearby;
						for (Reason const & r : Why) {
							if (Far(G, r.Cell, c) <= 4 && Net[size_t(r.Cell)] == 0
								&& (r.Why == END_VIEW || r.Why == END_WATER || r.Why == END_SHORE || r.Why == END_TREE || r.Why == END_TRUNK)) {
								nearby.push_back(r);
							}
						}
						if (!nearby.empty() && Roll(0, 2) != 0) {
							Reason const & r = nearby[size_t(Roll(0, int(nearby.size()) - 1))];
							std::vector<StartEntry> st;
							for (int s = 0; s < SIDES; s++) {
								if ((r.Sides & Bit(s)) != 0) st.push_back(StartEntry{ r.Cell, int8_t(s) });
							}
							got = Make_Trail(st, r.Cell, size, system, used, CellKind::SPOT, 0, 0, {}, 7, way);
							if (got) used.push_back(r.Why);
						} else {
							got = Make_Trail({ StartEntry{ c, -1 } }, c, size, system, used, CellKind::FADE, 0, 0, {}, 7, way);
						}
					} else {
						std::vector<Source> by[3];
						for (Source const & s : src) by[s.What].push_back(s);
						std::vector<std::pair<int, int>> kinds;
						if (!by[0].empty()) kinds.emplace_back(0, 5);
						if (!by[1].empty()) kinds.emplace_back(1, 3);
						if (!by[2].empty()) kinds.emplace_back(2, 4);
						int const k = Pick_Weighted(kinds);
						Source const & s = by[k][size_t(Roll(0, int(by[k].size()) - 1))];
						got = Make_Trail({ StartEntry{ s.Cell, s.Side } }, s.Cell, size, system, used, s.Piece, s.Joint, s.OpenBehind, {}, 7, way);
					}
					if (!got) continue;
					made++;
					if (Roll(0, 9) < 6) Make_Loop(system);
					Make_Branches(system, Roll(1, 3), used);
				}
				res.SystemsMade = made;
				Finish(res);
				return res;
			}

			void Finish(Result & res)
			{
				// Recover ground family for old set 105 cells from the rim inward, all cells of a round simultaneously.
				std::vector<int> fam(G.Cells.size(), OTHER);
				std::vector<int> todo;
				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						int const c = G.Pack(x, y);
						if (OldFlag[size_t(c)]) todo.push_back(c);
						else fam[size_t(c)] = G.Cells[size_t(c)].Family;
					}
				}
				while (!todo.empty()) {
					std::vector<std::pair<int, int>> update;
					std::vector<int> next_todo;
					for (int c : todo) {
						int const cx = G.Cell_X(c);
						int const cy = G.Cell_Y(c);
						int cnt[4] = {};
						int best_sum = 0;
						for (int d = 0; d < 8; d++) {
							int const nx = cx + D8X[d];
							int const ny = cy + D8Y[d];
							if (!G.In_Bounds(nx, ny)) continue;
							int const f = fam[size_t(G.Pack(nx, ny))];
							if (f != OTHER) {
								cnt[f]++;
								best_sum++;
							}
						}
						if (best_sum > 0) {
							int best = 0;
							for (int f = 1; f < 4; f++) {
								if (cnt[f] > cnt[best]) best = f;
							}
							update.emplace_back(c, best);
						} else {
							next_todo.push_back(c);
						}
					}
					if (update.empty()) {
						for (int c : todo) fam[size_t(c)] = CLEAR;
						break;
					}
					for (auto const & kv : update) fam[size_t(kv.first)] = kv.second;
					todo.swap(next_todo);
				}
				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						int const c = G.Pack(x, y);
						if (OldFlag[size_t(c)] && G.Cells[size_t(c)].High < 4) fam[size_t(c)] = CLEAR;
					}
				}

				for (int y = 0; y < G.Height; y++) {
					for (int x = 0; x < G.Width; x++) {
						int const c = G.Pack(x, y);
						if (Net[size_t(c)] != 0) {
							int const piece = Name_Piece(c);
							if (piece < 0 || piece >= PIECE_COUNT) continue;
							int const f = fam[size_t(c)];
							int set = HalfCliff::FURTHER_PATH_CLEAR;
							if (f != CLEAR && G.Cells[size_t(c)].High >= 4) {
								bool all_same = true;
								for (int s = 0; s < SIDES; s++) {
									int const nx = x + DX[s];
									int const ny = y + DY[s];
									if (!G.In_Bounds(nx, ny) || fam[size_t(G.Pack(nx, ny))] != f) {
										all_same = false;
										break;
									}
								}
								set = all_same ? (HalfCliff::FURTHER_PATH_CLEAR + f) : HalfCliff::FURTHER_PATH_RIM;
							}
							res.Cells.push_back(PlacedCell{ x, y, set, piece, f, OldFlag[size_t(c)] != 0 });
						} else if (OldFlag[size_t(c)]) {
							res.Vacated.push_back(VacatedCell{ x, y, fam[size_t(c)], G.Cells[size_t(c)].High });
						}
					}
				}
				std::vector<std::pair<int, ThingKind>> sorted_things(Things.begin(), Things.end());
				std::sort(sorted_things.begin(), sorted_things.end());
				for (auto const & kv : sorted_things) {
					res.Things.push_back(PlacedThing{ G.Cell_X(kv.first), G.Cell_Y(kv.first), kv.second });
				}
				res.Loops = Loops;
				res.Glades = Glades;
				res.OldKept = OldKept;
				res.OldRelaid = OldRelaid;
			}
		};
	}

	inline Result Lay(Input const & input, uint32_t terrain_seed, std::function<int(int, int)> roll)
	{
		if (input.Stride <= 0 || input.Width <= 0 || input.Height <= 0 || input.Cells.size() < size_t(input.Stride * input.Height)) {
			return Result{};
		}
		Detail::State state(input, terrain_seed, std::move(roll));
		return state.Run();
	}
}
