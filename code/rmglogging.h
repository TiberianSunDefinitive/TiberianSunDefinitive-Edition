/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgsymmetry.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <queue>
#include <string_view>
#include <utility>
#include <vector>

// Rules of the random map generator for logged forests and slash piles (wave 8600 part B, logging_set.json).
//
// Whole numbers only. Every random choice comes from Stream(map_seed ^ 0x4C4F4753u), independent of every other pass.
// No engine globals are touched here, so tests/rmglogging runs the exact planner and way proof standalone.

namespace RMGLogging
{
	constexpr uint32_t STREAM_KEY = 0x4C4F4753u;	// "LOGS"

	// Tile counts required in HalfCliff::FURTHER_LOG_CUT (190), FURTHER_LOG_MUD (191) and FURTHER_LOG_RUT (192).
	constexpr int LGCUT_MIN_TILES = 13;
	constexpr int LGMUD_MIN_TILES = 1;
	constexpr int LGRUT_MIN_TILES = 20;

	// LGCUT piece offsets (matching tools/pnw_farm/shapes.py and tools/pnw_logging/patch_show.py).
	constexpr int CUT_FLOOR = 0;		// '' (all four corners, or NS/EW)
	constexpr int CUT_EDGE_SW = 1;
	constexpr int CUT_EDGE_NW = 2;
	constexpr int CUT_EDGE_NE = 3;
	constexpr int CUT_EDGE_ES = 4;
	constexpr int CUT_OUTER_S = 5;
	constexpr int CUT_OUTER_W = 6;
	constexpr int CUT_OUTER_N = 7;
	constexpr int CUT_OUTER_E = 8;
	constexpr int CUT_INNER_ESW = 9;
	constexpr int CUT_INNER_NSW = 10;
	constexpr int CUT_INNER_NEW = 11;
	constexpr int CUT_INNER_NES = 12;

	// LGRUT piece offsets: 0..9 on open ground, 10..19 on felled ground.
	constexpr int RUT_X = 0;
	constexpr int RUT_Y = 1;
	constexpr int RUT_BEND_N = 2;
	constexpr int RUT_BEND_E = 3;
	constexpr int RUT_BEND_S = 4;
	constexpr int RUT_BEND_W = 5;
	constexpr int RUT_END_XA = 6;		// fades at -x, enters from +x
	constexpr int RUT_END_XB = 7;		// fades at +x, enters from -x
	constexpr int RUT_END_YA = 8;		// fades at -y, enters from +y
	constexpr int RUT_END_YB = 9;		// fades at +y, enters from -y
	constexpr int RUT_FELLED_OFFSET = 10;

	// Laying parameters from logging_set.json.
	constexpr int TRIES = 600;
	constexpr int PATCH_SIZE_MIN = 10;
	constexpr int PATCH_SIZE_MAX = 14;
	constexpr int DEPTH_MIN = 8;
	constexpr int DEPTH_MAX = 11;
	constexpr int PATCHES_MIN = 1;
	constexpr int PATCHES_MAX = 4;
	constexpr int WOOD_PERCENT = 45;
	constexpr int FROM_START = 18;
	constexpr int LEAST_FROM_START = 15;	// No wood begins nearer than this, so a clearing there takes no room from a base.
	constexpr int RIM_FAULTS_PERCENT = 25;	// Of the two cells round a clearing, how much may be rock, water or a slope at a second look.
	constexpr int PROOFS_AGAIN = 40;		// Whole maps gone through at a second look, a few thousandths of a second each at most.
	constexpr int FROM_TIBERIUM = 6;
	constexpr int TIBERIUM_THIN_REACH = 12;
	constexpr int SAWMILL_REACH = 24;
	constexpr int ROAD_LENGTH = 16;
	constexpr int LOW_PIECES_PERCENT = 45;
	constexpr int CLOSED_TRIES = 24;
	constexpr int SEEDLING_ROWS = 2;
	constexpr int SEEDLING_MIN_LEN = 3;
	constexpr int SEEDLING_MAX_LEN = 5;
	constexpr int OLDER_CHANCE_MOD = 3;
	constexpr int MIN_POCKET_CELLS = 20;
	constexpr int PATCH_GAP = 4;
	constexpr int WAY_MARGIN = 12;
	constexpr int NO_ROAD = 999;

	// Dedicated xorshift32 stream (identical to tools/pnw_logging/way_check.py).
	struct Stream
	{
		uint32_t State = 1u;

		explicit Stream(uint32_t map_seed)
		{
			uint32_t const init = map_seed ^ STREAM_KEY;
			State = init != 0u ? init : 1u;
		}

		uint32_t operator()(uint32_t n)
		{
			uint32_t s = State;
			s ^= s << 13;
			s ^= s >> 17;
			s ^= s << 5;
			State = s;
			return(n == 0u ? 0u : (s % n));
		}

		int Range(int lo, int hi)
		{
			if (hi <= lo) return(lo);
			return(lo + static_cast<int>((*this)(static_cast<uint32_t>(hi - lo + 1))));
		}
	};

	struct Point
	{
		int X = 0;
		int Y = 0;

		constexpr bool operator==(Point const & rhs) const { return(X == rhs.X && Y == rhs.Y); }
		constexpr bool operator!=(Point const & rhs) const { return(!(*this == rhs)); }
		constexpr bool operator<(Point const & rhs) const { return(X != rhs.X ? X < rhs.X : Y < rhs.Y); }
	};

	constexpr Point DIRS[4] = {
		{1, 0},		// 0: +x
		{0, 1},		// 1: +y
		{-1, 0},	// 2: -x
		{0, -1}		// 3: -y
	};

	enum class PieceId : uint8_t
	{
		PYARD01 = 0,
		PDECK01,
		PDECK02,
		PSLSH01,
		PSLSH03,
		PSLSH02,
		PNWCAR07,
		PNWCAR16,
		PNWCAR17,
		PSTMP01,
		PSNAG01,
		PEDGE01,
		PEDGE02,
		PEDGE03,
		PEDGE04,
		PSTMP02,
		PSTMP03,
		PSTMP04,
		PLOGF01,
		PLOGF02,
		PCUTB01,
		PCUTB02,
		PFIRE01,
		PSEED01,
		PSEED02,
		COUNT
	};

	constexpr std::size_t PIECE_COUNT = static_cast<std::size_t>(PieceId::COUNT);

	struct PieceSpec
	{
		PieceId Id;
		std::string_view Name;
		uint8_t Width;
		uint8_t Height;
		bool IsClosed;
		bool IsEdge;
		bool IsMachine;
		bool IsOptional;
		uint8_t MinCount;
		uint8_t MaxCount;
		uint8_t Weight;
		PieceId Sister;		// Directional partner when swapping X <-> Y; self if none.
	};

	constexpr PieceSpec PIECES[PIECE_COUNT] = {
		{PieceId::PYARD01,  "PYARD01",  2, 2, true,  false, true,  false, 1, 1,  0, PieceId::PYARD01},
		{PieceId::PDECK01,  "PDECK01",  2, 2, true,  false, false, false, 1, 2,  0, PieceId::PDECK02},
		{PieceId::PDECK02,  "PDECK02",  2, 2, true,  false, false, true,  0, 0,  0, PieceId::PDECK01},
		{PieceId::PSLSH01,  "PSLSH01",  2, 2, true,  false, false, false, 1, 2,  0, PieceId::PSLSH01},
		{PieceId::PSLSH03,  "PSLSH03",  2, 2, true,  false, false, false, 0, 1,  0, PieceId::PSLSH03},
		{PieceId::PSLSH02,  "PSLSH02",  1, 1, true,  false, false, false, 1, 3,  0, PieceId::PSLSH02},
		{PieceId::PNWCAR07, "PNWCAR07", 1, 1, true,  false, true,  false, 0, 1,  0, PieceId::PNWCAR07},
		{PieceId::PNWCAR16, "PNWCAR16", 1, 2, true,  false, true,  false, 0, 1,  0, PieceId::PNWCAR17},
		{PieceId::PNWCAR17, "PNWCAR17", 2, 1, true,  false, true,  true,  0, 0,  0, PieceId::PNWCAR16},
		{PieceId::PSTMP01,  "PSTMP01",  1, 1, true,  false, false, false, 0, 2,  0, PieceId::PSTMP01},
		{PieceId::PSNAG01,  "PSNAG01",  1, 1, true,  false, false, false, 1, 3,  0, PieceId::PSNAG01},
		{PieceId::PEDGE01,  "PEDGE01",  1, 1, true,  true,  false, false, 0, 0,  0, PieceId::PEDGE01},
		{PieceId::PEDGE02,  "PEDGE02",  1, 1, true,  true,  false, false, 0, 0,  0, PieceId::PEDGE02},
		{PieceId::PEDGE03,  "PEDGE03",  1, 1, true,  true,  false, false, 0, 0,  0, PieceId::PEDGE03},
		{PieceId::PEDGE04,  "PEDGE04",  1, 1, true,  true,  false, false, 0, 0,  0, PieceId::PEDGE04},
		{PieceId::PSTMP02,  "PSTMP02",  1, 1, false, false, false, false, 0, 0, 24, PieceId::PSTMP02},
		{PieceId::PSTMP03,  "PSTMP03",  1, 1, false, false, false, false, 0, 0, 18, PieceId::PSTMP03},
		{PieceId::PSTMP04,  "PSTMP04",  1, 1, false, false, false, false, 0, 0,  8, PieceId::PSTMP04},
		{PieceId::PLOGF01,  "PLOGF01",  1, 1, false, false, false, false, 0, 0,  6, PieceId::PLOGF01},
		{PieceId::PLOGF02,  "PLOGF02",  1, 1, false, false, false, false, 0, 0,  4, PieceId::PLOGF02},
		{PieceId::PCUTB01,  "PCUTB01",  1, 1, false, false, false, false, 0, 0, 10, PieceId::PCUTB01},
		{PieceId::PCUTB02,  "PCUTB02",  1, 1, false, false, false, false, 0, 0,  8, PieceId::PCUTB02},
		{PieceId::PFIRE01,  "PFIRE01",  1, 1, false, false, false, false, 0, 0,  8, PieceId::PFIRE01},
		{PieceId::PSEED01,  "PSEED01",  1, 1, false, false, false, false, 0, 0,  0, PieceId::PSEED02},
		{PieceId::PSEED02,  "PSEED02",  1, 1, false, false, false, false, 0, 0,  0, PieceId::PSEED01}
	};

	constexpr PieceSpec const & Spec_Of(PieceId id)
	{
		return(PIECES[static_cast<std::size_t>(id)]);
	}

	constexpr PieceId Sister_Of(PieceId id)
	{
		return(Spec_Of(id).Sister);
	}

	constexpr PieceId Turned_Piece(PieceId id, RMGSymmetry::Mode mode, int copy)
	{
		if (mode == RMGSymmetry::Mode::FourWay && (copy == 2 || copy == 3)) {
			return(Sister_Of(id));
		}
		return(id);
	}

	// Which optional directional sisters are loaded (all non-optional pieces must be loaded before calling Plan_Map).
	struct Availability
	{
		std::array<bool, PIECE_COUNT> Present{};

		static Availability All_Required(bool has_deck02 = false, bool has_car17 = false)
		{
			Availability avail;
			for (std::size_t i = 0; i < PIECE_COUNT; ++i) {
				avail.Present[i] = !PIECES[i].IsOptional;
			}
			avail.Present[static_cast<std::size_t>(PieceId::PDECK02)] = has_deck02;
			avail.Present[static_cast<std::size_t>(PieceId::PNWCAR17)] = has_car17;
			return(avail);
		}

		bool Has(PieceId id) const { return(Present[static_cast<std::size_t>(id)]); }

		bool Has_All_Required() const
		{
			for (std::size_t i = 0; i < PIECE_COUNT; ++i) {
				if (!PIECES[i].IsOptional && !Present[i]) {
					return(false);
				}
			}
			return(true);
		}
	};

	// LGCUT tile offset (0..12) from the four corners wholly inside the felled set, or -1 if outside.
	template<class HasCell>
	constexpr int Cut_Shape(HasCell && has_cell, int x, int y)
	{
		auto corner = [&](int ax, int ay) {
			for (int j = 0; j < 2; ++j) {
				for (int i = 0; i < 2; ++i) {
					if (!has_cell(x + ax - i, y + ay - j)) {
						return(false);
					}
				}
			}
			return(true);
		};
		int const mask = (corner(0, 0) ? 1 : 0) | (corner(1, 0) ? 2 : 0) | (corner(1, 1) ? 4 : 0) | (corner(0, 1) ? 8 : 0);
		switch (mask) {
			case 15:
			case 5:
			case 10: return(CUT_FLOOR);
			case 12: return(CUT_EDGE_SW);
			case 9:  return(CUT_EDGE_NW);
			case 3:  return(CUT_EDGE_NE);
			case 6:  return(CUT_EDGE_ES);
			case 4:  return(CUT_OUTER_S);
			case 8:  return(CUT_OUTER_W);
			case 1:  return(CUT_OUTER_N);
			case 2:  return(CUT_OUTER_E);
			case 14: return(CUT_INNER_ESW);
			case 13: return(CUT_INNER_NSW);
			case 11: return(CUT_INNER_NEW);
			case 7:  return(CUT_INNER_NES);
			default: return(-1);
		}
	}

	// Transforms an LGRUT piece index (0..19) for a symmetry copy, preserving the felled-ground offset (+10).
	constexpr int Turned_Rut(int piece, RMGSymmetry::Mode mode, int copy)
	{
		if (piece < 0 || piece >= 20 || copy == 0 || mode == RMGSymmetry::Mode::None) {
			return(piece);
		}
		constexpr int ROT180[10] = {0, 1, 4, 5, 2, 3, 7, 6, 9, 8};
		constexpr int SWAPXY[10] = {1, 0, 2, 5, 4, 3, 8, 9, 6, 7};
		int const base = piece >= RUT_FELLED_OFFSET ? RUT_FELLED_OFFSET : 0;
		int local = piece - base;
		if (copy == 1) {
			local = ROT180[local];
		} else if (copy == 2 && mode == RMGSymmetry::Mode::FourWay) {
			local = SWAPXY[local];
		} else if (copy == 3 && mode == RMGSymmetry::Mode::FourWay) {
			local = ROT180[SWAPXY[local]];
		}
		return(base + local);
	}

	// Per-cell flags on the planning grid.
	constexpr uint8_t CELL_VALID = 1u << 0;		// inside playable map area
	constexpr uint8_t CELL_FIRM  = 1u << 1;		// immutable blocker (rock, water, cliff, ramp, bridge, building, farm, rail, inviolate)
	constexpr uint8_t CELL_TREE  = 1u << 2;		// removable tree (closed for way check until felled)
	constexpr uint8_t CELL_ROAD  = 1u << 3;		// dirt road (rut anchor destination; never covered by closed pieces)
	constexpr uint8_t CELL_WOOD  = 1u << 4;		// forest floor or standing tree
	constexpr uint8_t CELL_TIB   = 1u << 5;		// Tiberium or Tiberium-spawning tree
	constexpr uint8_t CELL_USED  = 1u << 6;		// reserved by an earlier logging patch (prevents overlap without altering real shut state)

	enum FaultFlags : unsigned
	{
		FAULT_NONE       = 0u,
		FAULT_A          = 1u << 0,		// two-cell-wide way split
		FAULT_B          = 1u << 1,		// outside cell lost its two-cell-wide way
		FAULT_B_POCKET   = 1u << 2,		// outside cell shut into a small (<20) pocket
		FAULT_C          = 1u << 3,		// felled cell cannot exit to >=20 outside open cells
		FAULT_C_WIDE     = 1u << 4,		// landing lacks a two-cell-wide way out to outside land
		FAULT_D_CLOSED   = 1u << 5,		// landing or rut cell is shut
		FAULT_D_FAR      = 1u << 6,		// felled cell too close to start or Tiberium
		FAULT_D_ROAD     = 1u << 7,		// closed piece or edge tree placed on a dirt road
		FAULT_E_SYMMETRY = 1u << 8		// copy count mismatch, overlap, or asymmetric shut map
	};

	struct Board
	{
		int Width = 0;
		int Height = 0;
		std::vector<uint8_t> Flags;
		std::vector<int16_t> Heights;
		std::vector<Point> Starts;
		std::vector<Point> Tiberium;
		std::vector<Point> Sawmills;

		void Reset(int width, int height)
		{
			Width = width;
			Height = height;
			std::size_t const count = static_cast<std::size_t>(std::max(width, 0)) * static_cast<std::size_t>(std::max(height, 0));
			Flags.assign(count, 0u);
			Heights.assign(count, 0);
			Starts.clear();
			Tiberium.clear();
			Sawmills.clear();
		}

		bool In_Bounds(int x, int y) const
		{
			return(x >= 0 && y >= 0 && x < Width && y < Height);
		}

		std::size_t Index(int x, int y) const
		{
			return(static_cast<std::size_t>(y) * static_cast<std::size_t>(Width) + static_cast<std::size_t>(x));
		}

		uint8_t Flag_At(int x, int y) const
		{
			return(In_Bounds(x, y) ? Flags[Index(x, y)] : CELL_FIRM);
		}

		int16_t Height_At(int x, int y) const
		{
			return(In_Bounds(x, y) ? Heights[Index(x, y)] : static_cast<int16_t>(-32768));
		}

		bool Is_Shut(int x, int y) const
		{
			if (!In_Bounds(x, y)) return(true);
			uint8_t const f = Flags[Index(x, y)];
			return((f & CELL_VALID) == 0u || (f & (CELL_FIRM | CELL_TREE)) != 0u);
		}
	};

	enum class TileSet : uint8_t
	{
		CUT,	// HalfCliff::FURTHER_LOG_CUT (190)
		MUD,	// HalfCliff::FURTHER_LOG_MUD (191)
		RUT		// HalfCliff::FURTHER_LOG_RUT (192)
	};

	struct TilePut
	{
		int X = 0;
		int Y = 0;
		TileSet Set = TileSet::CUT;
		uint8_t Piece = 0;
		uint8_t SubTile = 0;
	};

	struct ObjectPut
	{
		int X = 0;
		int Y = 0;
		PieceId Id = PieceId::PSTMP02;
		uint8_t Width = 1;
		uint8_t Height = 1;
	};

	enum class AnchorKind : uint8_t
	{
		SAWMILL = 0,
		DIRT_ROAD = 1,
		FOREST_EDGE = 2
	};

	struct Patch
	{
		int X0 = 0;
		int Y0 = 0;
		int W = 0;
		int H = 0;
		int16_t Level = 0;
		int LandingX = 0;
		int LandingY = 0;
		bool IsOlder = false;
		AnchorKind Anchor = AnchorKind::FOREST_EDGE;
		std::vector<Point> Felled;
		std::vector<Point> Landing;
		std::vector<Point> Ruts;
		std::vector<Point> Keep;
		std::vector<Point> ClearCells;	// existing trees cleared on these cells
		std::vector<Point> Open;		// cells guaranteed open after applying patch
		std::vector<Point> Shut;		// cells shut after applying patch (closed pieces + edge trees)
		std::vector<Point> All;			// union of all cells touched by patch
		std::vector<TilePut> Tiles;
		std::vector<ObjectPut> Objects;
	};

	struct PlanReport
	{
		int WantedGroups = 0;
		int GroupsLaid = 0;
		int PatchesLaid = 0;
		int SawmillPatches = 0;
		int RoadPatches = 0;
		int EdgePatches = 0;
		int OlderPatches = 0;
		int ClosedObjects = 0;
		int LowObjects = 0;
		int SeedlingObjects = 0;
		int EdgeTrees = 0;
		int RejectedByProof = 0;
		int Looks = 1;			// How often it was looked for places: more than once only where none was found.
		int FlatPlaces = 0;		// Even and wooded enough for a small clearing, wherever they lie,
		int NearStarts = 0;		// those of them too near to a start,
		int NearTiberium = 0;	// and those too near to Tiberium.
		std::vector<Patch> Patches;
	};

	// Label result for iterative connected-components passes.
	struct LabelMap
	{
		int Width = 0;
		int Height = 0;
		int Count = 0;
		std::vector<int> Labels;
		std::vector<int> Sizes;		// index 1..Count

		int At(int x, int y) const
		{
			if (x < 0 || y < 0 || x >= Width || y >= Height) return(0);
			return(Labels[static_cast<std::size_t>(y) * static_cast<std::size_t>(Width) + static_cast<std::size_t>(x)]);
		}
	};

	// Labels every 2x2 open square inside a (w x h) boolean shut buffer. Output grid is (w - 1) x (h - 1).
	inline LabelMap Label_Wide(std::vector<uint8_t> const & shut, int w, int h)
	{
		LabelMap out;
		if (w < 2 || h < 2) return(out);
		out.Width = w - 1;
		out.Height = h - 1;
		std::size_t const total = static_cast<std::size_t>(out.Width) * static_cast<std::size_t>(out.Height);
		out.Labels.assign(total, 0);
		out.Sizes.assign(1, 0);
		std::vector<uint8_t> open(total, 0u);
		auto const is_shut = [&](int x, int y) {
			return(shut[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] != 0u);
		};
		for (int y = 0; y < out.Height; ++y) {
			for (int x = 0; x < out.Width; ++x) {
				if (!is_shut(x, y) && !is_shut(x + 1, y) && !is_shut(x, y + 1) && !is_shut(x + 1, y + 1)) {
					open[static_cast<std::size_t>(y) * static_cast<std::size_t>(out.Width) + static_cast<std::size_t>(x)] = 1u;
				}
			}
		}
		std::vector<int> stack;
		for (int y = 0; y < out.Height; ++y) {
			for (int x = 0; x < out.Width; ++x) {
				std::size_t const start = static_cast<std::size_t>(y) * static_cast<std::size_t>(out.Width) + static_cast<std::size_t>(x);
				if (open[start] == 0u || out.Labels[start] != 0) continue;
				int const id = ++out.Count;
				int size = 0;
				out.Labels[start] = id;
				stack.push_back(static_cast<int>(start));
				while (!stack.empty()) {
					int const cur = stack.back();
					stack.pop_back();
					++size;
					int const cx = cur % out.Width;
					int const cy = cur / out.Width;
					for (Point const & d : DIRS) {
						int const nx = cx + d.X;
						int const ny = cy + d.Y;
						if (nx < 0 || ny < 0 || nx >= out.Width || ny >= out.Height) continue;
						std::size_t const ni = static_cast<std::size_t>(ny) * static_cast<std::size_t>(out.Width) + static_cast<std::size_t>(nx);
						if (open[ni] != 0u && out.Labels[ni] == 0) {
							out.Labels[ni] = id;
							stack.push_back(static_cast<int>(ni));
						}
					}
				}
				out.Sizes.push_back(size);
			}
		}
		return(out);
	}

	// Labels every 1x1 open cell inside a (w x h) boolean shut buffer.
	inline LabelMap Label_One(std::vector<uint8_t> const & shut, int w, int h)
	{
		LabelMap out;
		if (w < 1 || h < 1) return(out);
		out.Width = w;
		out.Height = h;
		std::size_t const total = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
		out.Labels.assign(total, 0);
		out.Sizes.assign(1, 0);
		std::vector<int> stack;
		for (int y = 0; y < h; ++y) {
			for (int x = 0; x < w; ++x) {
				std::size_t const start = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
				if (shut[start] != 0u || out.Labels[start] != 0) continue;
				int const id = ++out.Count;
				int size = 0;
				out.Labels[start] = id;
				stack.push_back(static_cast<int>(start));
				while (!stack.empty()) {
					int const cur = stack.back();
					stack.pop_back();
					++size;
					int const cx = cur % w;
					int const cy = cur / w;
					for (Point const & d : DIRS) {
						int const nx = cx + d.X;
						int const ny = cy + d.Y;
						if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
						std::size_t const ni = static_cast<std::size_t>(ny) * static_cast<std::size_t>(w) + static_cast<std::size_t>(nx);
						if (shut[ni] == 0u && out.Labels[ni] == 0) {
							out.Labels[ni] = id;
							stack.push_back(static_cast<int>(ni));
						}
					}
				}
				out.Sizes.push_back(size);
			}
		}
		return(out);
	}

	// True if any two 2x2 places connected in `before` are disconnected in `after`.
	inline bool Splits(LabelMap const & before, LabelMap const & after)
	{
		if (before.Labels.size() != after.Labels.size()) return(true);
		std::vector<int> mapped(static_cast<std::size_t>(before.Count) + 1u, 0);
		std::size_t const n = before.Labels.size();
		for (std::size_t i = 0; i < n; ++i) {
			int const b = before.Labels[i];
			int const a = after.Labels[i];
			if (b > 0 && a > 0) {
				int & m = mapped[static_cast<std::size_t>(b)];
				if (m == 0) {
					m = a;
				} else if (m != a) {
					return(true);
				}
			}
		}
		return(false);
	}

	// Marks every cell of the (w x h) grid covered by at least one 2x2 open square in `wide`.
	inline std::vector<uint8_t> Covered(LabelMap const & wide, int w, int h)
	{
		std::vector<uint8_t> cov(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0u);
		for (int y = 0; y < wide.Height; ++y) {
			for (int x = 0; x < wide.Width; ++x) {
				if (wide.Labels[static_cast<std::size_t>(y) * static_cast<std::size_t>(wide.Width) + static_cast<std::size_t>(x)] > 0) {
					cov[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] = 1u;
					cov[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x + 1)] = 1u;
					cov[static_cast<std::size_t>(y + 1) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)] = 1u;
					cov[static_cast<std::size_t>(y + 1) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x + 1)] = 1u;
				}
			}
		}
		return(cov);
	}

	// Independent whole-map proof checking rules A, B, B-pocket, C, C-wide, D and E (mirrors way_check.py prove()).
	inline unsigned Prove_Group(
		Board const & board,
		std::vector<uint8_t> const & before_shut,
		std::vector<uint8_t> const & after_shut,
		std::vector<Patch> const & group,
		RMGSymmetry::Mode mode,
		int center_sum,
		bool check_distances = true,
		int from_start = FROM_START)
	{
		int const w = board.Width;
		int const h = board.Height;
		if (w < 2 || h < 2 || before_shut.size() != static_cast<std::size_t>(w) * static_cast<std::size_t>(h)
			|| after_shut.size() != before_shut.size()) {
			return(FAULT_A);
		}
		unsigned faults = FAULT_NONE;
		LabelMap const wide0 = Label_Wide(before_shut, w, h);
		LabelMap const wide1 = Label_Wide(after_shut, w, h);
		if (Splits(wide0, wide1)) {
			faults |= FAULT_A;
		}

		std::size_t const total = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
		std::vector<uint8_t> mine(total, 0u);
		std::vector<uint8_t> close(total, 0u);
		for (Patch const & p : group) {
			for (Point const & c : p.All) {
				if (board.In_Bounds(c.X, c.Y)) {
					mine[board.Index(c.X, c.Y)] = 1u;
					for (int dy = -2; dy <= 2; ++dy) {
						for (int dx = -2; dx <= 2; ++dx) {
							if (board.In_Bounds(c.X + dx, c.Y + dy)) {
								close[board.Index(c.X + dx, c.Y + dy)] = 1u;
							}
						}
					}
				}
			}
		}

		// Rule B: no open cell more than 2 cells away from the group loses its 2-cell-wide access.
		std::vector<uint8_t> const cov0 = Covered(wide0, w, h);
		std::vector<uint8_t> const cov1 = Covered(wide1, w, h);
		for (std::size_t i = 0; i < total; ++i) {
			if (cov0[i] != 0u && cov1[i] == 0u && close[i] == 0u && after_shut[i] == 0u) {
				faults |= FAULT_B;
				break;
			}
		}

		// Rule B pocket and Rule C: 1-cell-wide connectivity against >= MIN_POCKET_CELLS outside open cells.
		LabelMap const one0 = Label_One(before_shut, w, h);
		LabelMap const one1 = Label_One(after_shut, w, h);
		std::vector<int> outside_size(static_cast<std::size_t>(one1.Count) + 1u, 0);
		for (std::size_t i = 0; i < total; ++i) {
			int const id1 = one1.Labels[i];
			if (id1 > 0 && mine[i] == 0u) {
				++outside_size[static_cast<std::size_t>(id1)];
			}
		}
		for (std::size_t i = 0; i < total; ++i) {
			if (mine[i] != 0u) continue;
			int const id0 = one0.Labels[i];
			int const id1 = one1.Labels[i];
			if (id0 > 0 && id1 > 0 && one0.Sizes[static_cast<std::size_t>(id0)] >= MIN_POCKET_CELLS
				&& one1.Sizes[static_cast<std::size_t>(id1)] < MIN_POCKET_CELLS) {
				faults |= FAULT_B_POCKET;
				break;
			}
		}

		auto const is_outside_2x2 = [&](int x, int y) {
			return(mine[board.Index(x, y)] == 0u && mine[board.Index(x + 1, y)] == 0u
				&& mine[board.Index(x, y + 1)] == 0u && mine[board.Index(x + 1, y + 1)] == 0u);
		};
		std::vector<uint8_t> comp_reaches_out(static_cast<std::size_t>(wide1.Count) + 1u, 0u);
		for (int y = 0; y < wide1.Height; ++y) {
			for (int x = 0; x < wide1.Width; ++x) {
				int const id = wide1.At(x, y);
				if (id > 0 && is_outside_2x2(x, y)) {
					comp_reaches_out[static_cast<std::size_t>(id)] = 1u;
				}
			}
		}

		for (Patch const & p : group) {
			for (Point const & c : p.Felled) {
				if (!board.In_Bounds(c.X, c.Y)) {
					faults |= FAULT_C;
					continue;
				}
				std::size_t const idx = board.Index(c.X, c.Y);
				if (after_shut[idx] == 0u && outside_size[static_cast<std::size_t>(one1.Labels[idx])] < MIN_POCKET_CELLS) {
					faults |= FAULT_C;
				}
			}
			if (!p.Landing.empty()) {
				int const lx = p.LandingX;
				int const ly = p.LandingY;
				int const land_id = wide1.At(lx, ly);
				if (land_id == 0 || comp_reaches_out[static_cast<std::size_t>(land_id)] == 0u) {
					faults |= FAULT_C_WIDE;
				}
			}
			for (Point const & c : p.Landing) {
				if (!board.In_Bounds(c.X, c.Y) || after_shut[board.Index(c.X, c.Y)] != 0u) {
					faults |= FAULT_D_CLOSED;
				}
			}
			for (Point const & c : p.Ruts) {
				if (!board.In_Bounds(c.X, c.Y) || after_shut[board.Index(c.X, c.Y)] != 0u) {
					faults |= FAULT_D_CLOSED;
				}
			}
			for (Point const & c : p.All) {
				if (board.In_Bounds(c.X, c.Y) && (board.Flags[board.Index(c.X, c.Y)] & CELL_ROAD) != 0u
					&& after_shut[board.Index(c.X, c.Y)] != 0u) {
					faults |= FAULT_D_ROAD;
				}
			}
			if (check_distances) {
				for (Point const & c : p.Felled) {
					for (Point const & s : board.Starts) {
						if (std::max(std::abs(c.X - s.X), std::abs(c.Y - s.Y)) < from_start) {
							faults |= FAULT_D_FAR;
						}
					}
					for (Point const & t : board.Tiberium) {
						if (std::max(std::abs(c.X - t.X), std::abs(c.Y - t.Y)) < FROM_TIBERIUM) {
							faults |= FAULT_D_FAR;
						}
					}
				}
			}
		}

		// Rule E: symmetry copy count, non-overlap, and exact shut equivalence across all copies.
		int const copies = RMGSymmetry::Copy_Count(mode);
		if (copies > 1) {
			if (static_cast<int>(group.size()) != copies) {
				faults |= FAULT_E_SYMMETRY;
			} else {
				std::vector<uint8_t> seen(total, 0u);
				for (Patch const & p : group) {
					for (Point const & c : p.All) {
						if (!board.In_Bounds(c.X, c.Y) || seen[board.Index(c.X, c.Y)] != 0u) {
							faults |= FAULT_E_SYMMETRY;
						} else {
							seen[board.Index(c.X, c.Y)] = 1u;
						}
					}
				}
				Patch const & p0 = group[0];
				for (int copy = 1; copy < copies; ++copy) {
					for (Point const & c : p0.All) {
						RMGSymmetry::Point const tc = RMGSymmetry::Transform_Cell({c.X, c.Y}, center_sum, mode, copy);
						if (!board.In_Bounds(tc.X, tc.Y) || after_shut[board.Index(c.X, c.Y)] != after_shut[board.Index(tc.X, tc.Y)]) {
							faults |= FAULT_E_SYMMETRY;
						}
					}
				}
			}
		}
		return(faults);
	}

	namespace Detail
	{
		struct PrefixGrid
		{
			int W = 0;
			int H = 0;
			std::vector<int> Data;

			void Build(int w, int h, auto && pred)
			{
				W = w;
				H = h;
				Data.assign(static_cast<std::size_t>(w + 1) * static_cast<std::size_t>(h + 1), 0);
				for (int y = 0; y < h; ++y) {
					int row_sum = 0;
					for (int x = 0; x < w; ++x) {
						row_sum += pred(x, y) ? 1 : 0;
						Data[static_cast<std::size_t>(y + 1) * static_cast<std::size_t>(w + 1) + static_cast<std::size_t>(x + 1)] =
							Data[static_cast<std::size_t>(y) * static_cast<std::size_t>(w + 1) + static_cast<std::size_t>(x + 1)] + row_sum;
					}
				}
			}

			int Sum(int x0, int y0, int x1, int y1) const
			{
				if (x0 < 0 || y0 < 0 || x1 > W || y1 > H || x1 <= x0 || y1 <= y0) return(0);
				std::size_t const stride = static_cast<std::size_t>(W + 1);
				return(Data[static_cast<std::size_t>(y1) * stride + static_cast<std::size_t>(x1)]
					- Data[static_cast<std::size_t>(y0) * stride + static_cast<std::size_t>(x1)]
					- Data[static_cast<std::size_t>(y1) * stride + static_cast<std::size_t>(x0)]
					+ Data[static_cast<std::size_t>(y0) * stride + static_cast<std::size_t>(x0)]);
			}
		};

		// Exact Chebyshev distance BFS clamped to max_dist + 1.
		inline std::vector<int> Distance_Grid(int w, int h, std::vector<Point> const & seeds, int max_dist)
		{
			std::size_t const total = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
			std::vector<int> dist(total, max_dist + 1);
			std::queue<int> q;
			for (Point const & p : seeds) {
				if (p.X >= 0 && p.Y >= 0 && p.X < w && p.Y < h) {
					std::size_t const idx = static_cast<std::size_t>(p.Y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(p.X);
					if (dist[idx] != 0) {
						dist[idx] = 0;
						q.push(static_cast<int>(idx));
					}
				}
			}
			while (!q.empty()) {
				int const cur = q.front();
				q.pop();
				int const cx = cur % w;
				int const cy = cur / w;
				int const nd = dist[static_cast<std::size_t>(cur)] + 1;
				if (nd > max_dist) continue;
				for (int dy = -1; dy <= 1; ++dy) {
					for (int dx = -1; dx <= 1; ++dx) {
						if (dx == 0 && dy == 0) continue;
						int const nx = cx + dx;
						int const ny = cy + dy;
						if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
						std::size_t const ni = static_cast<std::size_t>(ny) * static_cast<std::size_t>(w) + static_cast<std::size_t>(nx);
						if (nd < dist[ni]) {
							dist[ni] = nd;
							q.push(static_cast<int>(ni));
						}
					}
				}
			}
			return(dist);
		}

		inline int Reach_Road(Board const & board, int x0, int y0, int w, int h, int side, int16_t level)
		{
			int const dx = DIRS[side].X;
			int const dy = DIRS[side].Y;
			int x = dx > 0 ? x0 + w : (dx < 0 ? x0 - 1 : x0 + w / 2);
			int y = dy > 0 ? y0 + h : (dy < 0 ? y0 - 1 : y0 + h / 2);
			for (int step = 0; step <= ROAD_LENGTH; ++step) {
				if (x < 2 || y < 2 || x >= board.Width - 2 || y >= board.Height - 2) {
					return(NO_ROAD);
				}
				int const px = x + std::abs(dy);
				int const py = y + std::abs(dx);
				uint8_t const f0 = board.Flag_At(x, y);
				uint8_t const f1 = board.Flag_At(px, py);
				if ((f0 & CELL_VALID) == 0u || (f0 & (CELL_FIRM | CELL_USED)) != 0u || board.Height_At(x, y) != level) {
					return(NO_ROAD);
				}
				if ((f1 & CELL_VALID) == 0u || (f1 & (CELL_FIRM | CELL_USED)) != 0u || board.Height_At(px, py) != level) {
					return(NO_ROAD);
				}
				if ((f0 & CELL_ROAD) != 0u) {
					return(step);
				}
				x += dx;
				y += dy;
			}
			return(NO_ROAD);
		}

		inline bool Is_Flat_Rect(Board const & board, int x0, int y0, int x1, int y1, int16_t level)
		{
			if (x0 < 2 || y0 < 2 || x1 > board.Width - 2 || y1 > board.Height - 2) return(false);
			for (int y = y0; y < y1; ++y) {
				for (int x = x0; x < x1; ++x) {
					if (board.Heights[board.Index(x, y)] != level) return(false);
				}
			}
			return(true);
		}

		// Are no more than so many cells round the clearing closed or on another level?
		inline bool Is_Rim_Good(Board const & board, PrefixGrid const & blocked, int x0, int y0, int x1, int y1, int16_t level, int faults)
		{
			if (x0 < 2 || y0 < 2 || x1 > board.Width - 2 || y1 > board.Height - 2) return(false);
			int const closed = blocked.Sum(x0, y0, x1, y1);
			if (closed > faults) return(false);
			int uneven = 0;
			for (int y = y0; y < y1; ++y) {
				for (int x = x0; x < x1; ++x) {
					if (board.Heights[board.Index(x, y)] != level && ++uneven > faults) return(false);
				}
			}
			return(true);
		}

		inline bool Is_Rect_Far(int x0, int y0, int w, int h, std::vector<Point> const & pts, int min_dist)
		{
			for (Point const & p : pts) {
				int const dx = std::max({x0 - p.X, p.X - (x0 + w - 1), 0});
				int const dy = std::max({y0 - p.Y, p.Y - (y0 + h - 1), 0});
				if (std::max(dx, dy) < min_dist) return(false);
			}
			return(true);
		}

		inline bool Is_Rect_Near(int x0, int y0, int w, int h, std::vector<Point> const & pts, int max_dist)
		{
			for (Point const & p : pts) {
				int const dx = std::max({x0 - p.X, p.X - (x0 + w - 1), 0});
				int const dy = std::max({y0 - p.Y, p.Y - (y0 + h - 1), 0});
				if (std::max(dx, dy) <= max_dist) return(true);
			}
			return(false);
		}

		inline void Sort_Unique(std::vector<Point> & pts)
		{
			std::sort(pts.begin(), pts.end());
			pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
		}

		inline bool Contains(std::vector<Point> const & sorted_pts, Point p)
		{
			return(std::binary_search(sorted_pts.begin(), sorted_pts.end(), p));
		}

		inline int Pick_Low_Piece(Stream & rng, bool is_older)
		{
			constexpr PieceId LOW_IDS[] = {
				PieceId::PSTMP02, PieceId::PSTMP03, PieceId::PSTMP04,
				PieceId::PLOGF01, PieceId::PLOGF02,
				PieceId::PCUTB01, PieceId::PCUTB02,
				PieceId::PFIRE01
			};
			int total = 0;
			for (PieceId id : LOW_IDS) {
				int weight = Spec_Of(id).Weight;
				if (is_older && id == PieceId::PFIRE01) weight *= 3;
				total += weight;
			}
			int roll = static_cast<int>(rng(static_cast<uint32_t>(total)));
			for (PieceId id : LOW_IDS) {
				int weight = Spec_Of(id).Weight;
				if (is_older && id == PieceId::PFIRE01) weight *= 3;
				roll -= weight;
				if (roll < 0) return(static_cast<int>(id));
			}
			return(static_cast<int>(PieceId::PSTMP02));
		}

		inline bool Build_Copy_Zero(
			Board const & board,
			std::vector<uint8_t> const & cur_shut,
			std::vector<int> const & tib_dist,
			Stream & rng,
			RMGSymmetry::Mode mode,
			Availability const & avail,
			AnchorKind anchor,
			int x0,
			int y0,
			int w,
			int h,
			int16_t level,
			Patch & out)
		{
			out = Patch();
			out.X0 = x0;
			out.Y0 = y0;
			out.W = w;
			out.H = h;
			out.Level = level;
			out.Anchor = anchor;

			int const mx = x0 + w / 2;
			int const my = y0 + h / 2;
			int side = 0;
			bool has_road = false;
			if (anchor == AnchorKind::FOREST_EDGE) {
				int best_wood = INT_MAX;
				int best_side = -1;
				for (int s = 0; s < 4; ++s) {
					int const dx = DIRS[s].X;
					int const dy = DIRS[s].Y;
					int wood = 0;
					for (int step = 1; step <= 2; ++step) {
						int const sx = dx > 0 ? x0 + w - 1 + step : (dx < 0 ? x0 - step : mx);
						int const sy = dy > 0 ? y0 + h - 1 + step : (dy < 0 ? y0 - step : my);
						if (!board.In_Bounds(sx, sy)) {
							wood = INT_MAX;
							break;
						}
						if ((board.Flag_At(sx, sy) & CELL_WOOD) != 0u) ++wood;
					}
					if (wood < best_wood) {
						best_wood = wood;
						best_side = s;
					}
				}
				if (best_side < 0) return(false);
				side = best_side;
			} else {
				int best_reach = NO_ROAD;
				for (int s = 0; s < 4; ++s) {
					int const r = Reach_Road(board, x0, y0, w, h, s, level);
					if (r < best_reach) {
						best_reach = r;
						side = s;
					}
				}
				if (best_reach > ROAD_LENGTH) return(false);
				has_road = true;
			}

			int const dx = DIRS[side].X;
			int const dy = DIRS[side].Y;
			int const lx = dx > 0 ? x0 + w - 5 : (dx < 0 ? x0 + 2 : mx - 1);
			int const ly = dy > 0 ? y0 + h - 5 : (dy < 0 ? y0 + 2 : my - 1);
			out.LandingX = lx;
			out.LandingY = ly;

			for (int y = y0; y < y0 + h; ++y) {
				for (int x = x0; x < x0 + w; ++x) {
					out.Felled.push_back({x, y});
				}
			}
			Sort_Unique(out.Felled);

			for (int j = 0; j < 3; ++j) {
				for (int i = 0; i < 3; ++i) {
					out.Landing.push_back({lx + i, ly + j});
				}
			}
			Sort_Unique(out.Landing);

			// Ruts run from the landing to the road (or end inside the felled patch on a forest-edge anchor).
			{
				int rx = lx + 1 + 2 * dx;
				int ry = ly + 1 + 2 * dy;
				if (has_road) {
					while (rx >= 1 && ry >= 1 && rx < board.Width - 1 && ry < board.Height - 1
						&& (board.Flag_At(rx, ry) & CELL_ROAD) == 0u) {
						out.Ruts.push_back({rx, ry});
						rx += dx;
						ry += dy;
					}
				} else {
					while (rx >= x0 && ry >= y0 && rx < x0 + w && ry < y0 + h) {
						out.Ruts.push_back({rx, ry});
						rx += dx;
						ry += dy;
					}
				}
			}

			out.Keep = out.Landing;
			for (Point const & r : out.Ruts) {
				out.Keep.push_back(r);
				out.Keep.push_back({r.X + std::abs(dy), r.Y + std::abs(dx)});
			}
			Sort_Unique(out.Keep);
			for (Point const & k : out.Keep) {
				uint8_t const f = board.Flag_At(k.X, k.Y);
				if ((f & CELL_VALID) == 0u || (f & (CELL_FIRM | CELL_USED)) != 0u || board.Height_At(k.X, k.Y) != level) {
					return(false);
				}
			}

			std::vector<Point> ring;
			for (int y = y0 - 2; y < y0 + h + 2; ++y) {
				for (int x = x0 - 2; x < x0 + w + 2; ++x) {
					if (x < x0 || x >= x0 + w || y < y0 || y >= y0 + h) {
						ring.push_back({x, y});
					}
				}
			}
			Sort_Unique(ring);

			// Second 3-cell-wide way out on a different side.
			int const gate = 1 + static_cast<int>(rng(2u));
			int const gside = (side + gate) % 4;
			int const gx = DIRS[gside].X;
			int const gy = DIRS[gside].Y;
			int const span = gx != 0 ? h : w;
			int const c = 1 + static_cast<int>(rng(static_cast<uint32_t>(span - 4)));
			std::vector<Point> gap;
			for (Point const & p : ring) {
				bool const on_x = gx != 0 && (p.X - mx) * gx > 0 && (p.X < x0 || p.X >= x0 + w) && p.Y >= y0 + c && p.Y < y0 + c + 3;
				bool const on_y = gy != 0 && (p.Y - my) * gy > 0 && (p.Y < y0 || p.Y >= y0 + h) && p.X >= x0 + c && p.X < x0 + c + 3;
				if (on_x || on_y) {
					uint8_t const f = board.Flag_At(p.X, p.Y);
					if ((f & CELL_VALID) == 0u || (f & (CELL_FIRM | CELL_USED)) != 0u || board.Height_At(p.X, p.Y) != level) {
						return(false);		// Only where the rim may have faults.
					}
					gap.push_back(p);
				}
			}
			Sort_Unique(gap);

			// Bounding box of the local way-check window around patch, ring and ruts.
			int wx0 = x0 - 2;
			int wy0 = y0 - 2;
			int wx1 = x0 + w + 2;
			int wy1 = y0 + h + 2;
			for (Point const & k : out.Keep) {
				wx0 = std::min(wx0, k.X);
				wy0 = std::min(wy0, k.Y);
				wx1 = std::max(wx1, k.X + 1);
				wy1 = std::max(wy1, k.Y + 1);
			}
			wx0 = std::max(0, wx0 - WAY_MARGIN);
			wy0 = std::max(0, wy0 - WAY_MARGIN);
			wx1 = std::min(board.Width, wx1 + WAY_MARGIN);
			wy1 = std::min(board.Height, wy1 + WAY_MARGIN);
			int const ww = wx1 - wx0;
			int const wh = wy1 - wy0;

			auto const win_idx = [&](int x, int y) {
				return(static_cast<std::size_t>(y - wy0) * static_cast<std::size_t>(ww) + static_cast<std::size_t>(x - wx0));
			};
			std::vector<uint8_t> base_shut(static_cast<std::size_t>(ww) * static_cast<std::size_t>(wh), 1u);
			for (int y = wy0; y < wy1; ++y) {
				for (int x = wx0; x < wx1; ++x) {
					base_shut[win_idx(x, y)] = cur_shut[board.Index(x, y)];
				}
			}
			LabelMap const base_wide = Label_Wide(base_shut, ww, wh);
			std::vector<uint8_t> shut = base_shut;

			// Fell existing trees inside the patch, the second way out, and the rut corridor.
			std::vector<Point> to_open = out.Felled;
			to_open.insert(to_open.end(), gap.begin(), gap.end());
			for (Point const & k : out.Keep) {
				if (Contains(ring, k) || std::find(out.Ruts.begin(), out.Ruts.end(), k) != out.Ruts.end()) {
					to_open.push_back(k);
				}
			}
			Sort_Unique(to_open);
			for (Point const & p : to_open) {
				if (board.In_Bounds(p.X, p.Y) && (board.Flag_At(p.X, p.Y) & CELL_FIRM) == 0u) {
					shut[win_idx(p.X, p.Y)] = 0u;
					if ((board.Flag_At(p.X, p.Y) & CELL_TREE) != 0u) {
						out.ClearCells.push_back(p);
					}
				}
			}

			// Edge trees two deep around the patch, skipping the two ways out, dirt roads, firm cells and height mismatches.
			// Keep the inner cut-edge ring first so any fallback skips optional outer-ring trees before inner ones.
			std::vector<Point> edge_near;
			std::vector<Point> edge_outer;
			for (Point const & p : ring) {
				bool const is_near = p.X >= x0 - 1 && p.X <= x0 + w && p.Y >= y0 - 1 && p.Y <= y0 + h;
				if (!is_near && ((p.X + p.Y) & 1) != 0) continue;
				if (Contains(gap, p) || Contains(out.Keep, p)) continue;
				uint8_t const f = board.Flag_At(p.X, p.Y);
				if ((f & CELL_VALID) == 0u || (f & (CELL_FIRM | CELL_USED | CELL_ROAD | CELL_TIB)) != 0u) continue;
				if (board.Height_At(p.X, p.Y) != level) continue;
				if (is_near) edge_near.push_back(p);
				else edge_outer.push_back(p);
			}
			Sort_Unique(edge_near);
			Sort_Unique(edge_outer);
			std::vector<Point> edge = edge_near;
			edge.insert(edge.end(), edge_outer.begin(), edge_outer.end());

			std::vector<uint8_t> taken(static_cast<std::size_t>(ww) * static_cast<std::size_t>(wh), 0u);
			auto const pick_edge_id = [&]() {
				return(static_cast<PieceId>(static_cast<int>(PieceId::PEDGE01) + static_cast<int>(rng(4u))));
			};

			// Mirror Prove_Group's FAULT_B_POCKET check locally so staggered outer-ring trees never trap 1-cell alcoves.
			std::size_t const win_total = static_cast<std::size_t>(ww) * static_cast<std::size_t>(wh);
			std::vector<uint8_t> mine_win(win_total, 0u);
			for (Point const & p : out.Felled) mine_win[win_idx(p.X, p.Y)] = 1u;
			for (Point const & p : gap) mine_win[win_idx(p.X, p.Y)] = 1u;
			for (Point const & p : out.Keep) mine_win[win_idx(p.X, p.Y)] = 1u;
			LabelMap const base_one = Label_One(base_shut, ww, wh);
			auto const creates_local_pocket = [&](std::vector<uint8_t> const & s) {
				LabelMap const one = Label_One(s, ww, wh);
				std::vector<uint8_t> touches_border(static_cast<std::size_t>(one.Count) + 1u, 0u);
				for (int x = 0; x < ww; ++x) {
					touches_border[static_cast<std::size_t>(one.At(x, 0))] = 1u;
					touches_border[static_cast<std::size_t>(one.At(x, wh - 1))] = 1u;
				}
				for (int y = 0; y < wh; ++y) {
					touches_border[static_cast<std::size_t>(one.At(0, y))] = 1u;
					touches_border[static_cast<std::size_t>(one.At(ww - 1, y))] = 1u;
				}
				for (std::size_t i = 0; i < win_total; ++i) {
					if (mine_win[i] != 0u) continue;
					int const id0 = base_one.Labels[i];
					int const id1 = one.Labels[i];
					if (id0 > 0 && id1 > 0 && base_one.Sizes[static_cast<std::size_t>(id0)] >= MIN_POCKET_CELLS
						&& one.Sizes[static_cast<std::size_t>(id1)] < MIN_POCKET_CELLS
						&& touches_border[static_cast<std::size_t>(id1)] == 0u) {
						return(true);
					}
				}
				return(false);
			};
			auto const edge_ok = [&](std::vector<uint8_t> const & s) {
				return(!Splits(base_wide, Label_Wide(s, ww, wh)) && !creates_local_pocket(s));
			};

			// Try placing all edge trees together first; if that splits a 2-cell way or traps a pocket, place them one by one.
			// Replacing an existing CELL_TREE does not change shut state, so it cannot split a way; queue it for ClearCells.
			std::vector<Point> placed_edge;
			{
				std::vector<uint8_t> run = shut;
				for (Point const & p : edge) {
					run[win_idx(p.X, p.Y)] = 1u;
				}
				if (edge_ok(run)) {
					shut.swap(run);
					placed_edge = edge;
				} else {
					for (Point const & p : edge) {
						std::size_t const wi = win_idx(p.X, p.Y);
						if (shut[wi] != 0u) {
							if ((board.Flag_At(p.X, p.Y) & CELL_TREE) != 0u) {
								placed_edge.push_back(p);
							}
							continue;
						}
						shut[wi] = 1u;
						if (edge_ok(shut)) {
							placed_edge.push_back(p);
						} else {
							shut[wi] = 0u;
						}
					}
				}
			}
			for (Point const & p : placed_edge) {
				if ((board.Flag_At(p.X, p.Y) & CELL_TREE) != 0u) {
					out.ClearCells.push_back(p);
				}
				taken[win_idx(p.X, p.Y)] = 1u;
				out.Objects.push_back({p.X, p.Y, pick_edge_id(), 1, 1});
			}
			Sort_Unique(out.ClearCells);

			LabelMap const inner_wide = Label_Wide(shut, ww, wh);
			bool const is_symmetric = mode != RMGSymmetry::Mode::None;
			bool const is_four_way = mode == RMGSymmetry::Mode::FourWay;

			// Closed pieces in exact logging_set.json order.
			constexpr PieceId CLOSED_ORDER[] = {
				PieceId::PYARD01, PieceId::PDECK01, PieceId::PSLSH01, PieceId::PSLSH03,
				PieceId::PSLSH02, PieceId::PNWCAR07, PieceId::PNWCAR16, PieceId::PSTMP01, PieceId::PSNAG01
			};
			for (PieceId id : CLOSED_ORDER) {
				PieceSpec const & spec = Spec_Of(id);
				if (is_symmetric && spec.IsMachine) continue;
				if (is_four_way && spec.Sister != spec.Id && !avail.Has(spec.Sister)) continue;
				int const count = rng.Range(spec.MinCount, spec.MaxCount);
				int const cw = spec.Width;
				int const ch = spec.Height;
				for (int n = 0; n < count; ++n) {
					for (int attempt = 0; attempt < CLOSED_TRIES; ++attempt) {
						int const px = x0 + 1 + static_cast<int>(rng(static_cast<uint32_t>(w - cw - 1)));
						int const py = y0 + 1 + static_cast<int>(rng(static_cast<uint32_t>(h - ch - 1)));
						bool blocked = false;
						for (int j = 0; j < ch && !blocked; ++j) {
							for (int i = 0; i < cw && !blocked; ++i) {
								if (taken[win_idx(px + i, py + j)] != 0u || Contains(out.Keep, {px + i, py + j})) {
									blocked = true;
								}
							}
						}
						if (blocked) continue;
						std::vector<uint8_t> trial = shut;
						for (int j = 0; j < ch; ++j) {
							for (int i = 0; i < cw; ++i) {
								trial[win_idx(px + i, py + j)] = 1u;
							}
						}
						LabelMap const lab = Label_Wide(trial, ww, wh);
						if (Splits(inner_wide, lab)) continue;
						std::vector<uint8_t> const cov = Covered(lab, ww, wh);
						bool hole = false;
						for (Point const & f : out.Felled) {
							std::size_t const fi = win_idx(f.X, f.Y);
							if (trial[fi] != 0u || cov[fi] != 0u) continue;
							bool has_exit = false;
							for (Point const & d : DIRS) {
								int const nx = f.X + d.X;
								int const ny = f.Y + d.Y;
								if (nx >= wx0 && ny >= wy0 && nx < wx1 && ny < wy1) {
									std::size_t const ni = win_idx(nx, ny);
									if (trial[ni] == 0u && cov[ni] != 0u) {
										has_exit = true;
										break;
									}
								}
							}
							if (!has_exit) {
								hole = true;
								break;
							}
						}
						if (hole) continue;
						shut.swap(trial);
						for (int j = 0; j < ch; ++j) {
							for (int i = 0; i < cw; ++i) {
								taken[win_idx(px + i, py + j)] = 1u;
							}
						}
						out.Objects.push_back({px, py, id, static_cast<uint8_t>(cw), static_cast<uint8_t>(ch)});
						break;
					}
				}
			}

			// Older patches (1 in 3) get two contiguous seedling rows (3..5 cells) and extra fireweed.
			out.IsOlder = (rng(OLDER_CHANCE_MOD) == 0u);
			if (out.IsOlder) {
				for (int row = 0; row < SEEDLING_ROWS; ++row) {
					bool const along_x = (rng(2u) == 0u);
					int const len = rng.Range(SEEDLING_MIN_LEN, SEEDLING_MAX_LEN);
					PieceId const sid = along_x ? PieceId::PSEED01 : PieceId::PSEED02;
					for (int attempt = 0; attempt < CLOSED_TRIES; ++attempt) {
						int const sx = x0 + static_cast<int>(rng(static_cast<uint32_t>(w - (along_x ? len - 1 : 0))));
						int const sy = y0 + static_cast<int>(rng(static_cast<uint32_t>(h - (along_x ? 0 : len - 1))));
						bool ok = true;
						for (int k = 0; k < len; ++k) {
							int const px = sx + (along_x ? k : 0);
							int const py = sy + (along_x ? 0 : k);
							if (taken[win_idx(px, py)] != 0u || Contains(out.Keep, {px, py})) {
								ok = false;
								break;
							}
						}
						if (!ok) continue;
						for (int k = 0; k < len; ++k) {
							int const px = sx + (along_x ? k : 0);
							int const py = sy + (along_x ? 0 : k);
							taken[win_idx(px, py)] = 1u;
							out.Objects.push_back({px, py, sid, 1, 1});
						}
						break;
					}
				}
			}

			// Low pieces on ~45% of free cells (halved within 12 cells of Tiberium so growth isn't smothered).
			for (Point const & f : out.Felled) {
				if (Contains(out.Keep, f) || taken[win_idx(f.X, f.Y)] != 0u) continue;
				int const chance = tib_dist[board.Index(f.X, f.Y)] <= TIBERIUM_THIN_REACH
					? (LOW_PIECES_PERCENT / 2)
					: LOW_PIECES_PERCENT;
				if (static_cast<int>(rng(100u)) < chance) {
					PieceId const lid = static_cast<PieceId>(Pick_Low_Piece(rng, out.IsOlder));
					taken[win_idx(f.X, f.Y)] = 1u;
					out.Objects.push_back({f.X, f.Y, lid, 1, 1});
				}
			}

			// Ground tiles: LGCUT, LGMUD (3x3), LGRUT.
			for (Point const & f : out.Felled) {
				int const shape = Cut_Shape([&](int qx, int qy) {
					return(qx >= x0 && qx < x0 + w && qy >= y0 && qy < y0 + h);
				}, f.X, f.Y);
				if (shape >= 0) {
					out.Tiles.push_back({f.X, f.Y, TileSet::CUT, static_cast<uint8_t>(shape), 0});
				}
			}
			for (int j = 0; j < 3; ++j) {
				for (int i = 0; i < 3; ++i) {
					out.Tiles.push_back({lx + i, ly + j, TileSet::MUD, 0, static_cast<uint8_t>(j * 3 + i)});
				}
			}
			for (std::size_t ri = 0; ri < out.Ruts.size(); ++ri) {
				Point const & rp = out.Ruts[ri];
				bool const is_felled = (rp.X >= x0 && rp.X < x0 + w && rp.Y >= y0 && rp.Y < y0 + h);
				bool const is_end = (!has_road && ri + 1u == out.Ruts.size());
				int piece = dx != 0 ? RUT_X : RUT_Y;
				if (is_end) {
					piece = dx > 0 ? RUT_END_XB : (dx < 0 ? RUT_END_XA : (dy > 0 ? RUT_END_YB : RUT_END_YA));
				}
				if (is_felled) {
					piece += RUT_FELLED_OFFSET;
				}
				out.Tiles.push_back({rp.X, rp.Y, TileSet::RUT, static_cast<uint8_t>(piece), 0});
			}

			// Collect `All`, `Open` and `Shut`.
			out.All = out.Felled;
			out.All.insert(out.All.end(), placed_edge.begin(), placed_edge.end());
			out.All.insert(out.All.end(), gap.begin(), gap.end());
			out.All.insert(out.All.end(), out.Keep.begin(), out.Keep.end());
			Sort_Unique(out.All);
			for (Point const & p : out.All) {
				if (shut[win_idx(p.X, p.Y)] != 0u) {
					out.Shut.push_back(p);
				} else {
					out.Open.push_back(p);
				}
			}
			return(true);
		}

		inline Patch Transform_Patch(Patch const & src, RMGSymmetry::Mode mode, int center_sum, int copy)
		{
			if (copy == 0 || mode == RMGSymmetry::Mode::None) {
				return(src);
			}
			Patch dst;
			dst.Level = src.Level;
			dst.IsOlder = src.IsOlder;
			dst.Anchor = src.Anchor;

			RMGSymmetry::Point const box_tl = RMGSymmetry::Transform_Footprint({src.X0, src.Y0}, src.W, src.H, center_sum, mode, copy);
			dst.X0 = box_tl.X;
			dst.Y0 = box_tl.Y;
			bool const swap_xy = (mode == RMGSymmetry::Mode::FourWay && (copy == 2 || copy == 3));
			dst.W = swap_xy ? src.H : src.W;
			dst.H = swap_xy ? src.W : src.H;

			RMGSymmetry::Point const land_tl = RMGSymmetry::Transform_Footprint({src.LandingX, src.LandingY}, 3, 3, center_sum, mode, copy);
			dst.LandingX = land_tl.X;
			dst.LandingY = land_tl.Y;

			auto map_pts = [&](std::vector<Point> const & in, std::vector<Point> & out, bool sort_it) {
				out.reserve(in.size());
				for (Point const & p : in) {
					RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell({p.X, p.Y}, center_sum, mode, copy);
					out.push_back({tp.X, tp.Y});
				}
				if (sort_it) Sort_Unique(out);
			};
			map_pts(src.Felled, dst.Felled, true);
			map_pts(src.Landing, dst.Landing, true);
			map_pts(src.Ruts, dst.Ruts, false);
			map_pts(src.Keep, dst.Keep, true);
			map_pts(src.ClearCells, dst.ClearCells, true);
			map_pts(src.Open, dst.Open, true);
			map_pts(src.Shut, dst.Shut, true);
			map_pts(src.All, dst.All, true);

			// Recompute LGCUT from transformed felled set, LGMUD from transformed 3x3 anchor, LGRUT via Turned_Rut.
			for (Point const & f : dst.Felled) {
				int const shape = Cut_Shape([&](int qx, int qy) {
					return(qx >= dst.X0 && qx < dst.X0 + dst.W && qy >= dst.Y0 && qy < dst.Y0 + dst.H);
				}, f.X, f.Y);
				if (shape >= 0) {
					dst.Tiles.push_back({f.X, f.Y, TileSet::CUT, static_cast<uint8_t>(shape), 0});
				}
			}
			for (int j = 0; j < 3; ++j) {
				for (int i = 0; i < 3; ++i) {
					dst.Tiles.push_back({dst.LandingX + i, dst.LandingY + j, TileSet::MUD, 0, static_cast<uint8_t>(j * 3 + i)});
				}
			}
			for (TilePut const & tp : src.Tiles) {
				if (tp.Set != TileSet::RUT) continue;
				RMGSymmetry::Point const tc = RMGSymmetry::Transform_Cell({tp.X, tp.Y}, center_sum, mode, copy);
				int const turned = Turned_Rut(tp.Piece, mode, copy);
				dst.Tiles.push_back({tc.X, tc.Y, TileSet::RUT, static_cast<uint8_t>(turned), 0});
			}

			dst.Objects.reserve(src.Objects.size());
			for (ObjectPut const & obj : src.Objects) {
				RMGSymmetry::Point const anchor = RMGSymmetry::Transform_Footprint({obj.X, obj.Y}, obj.Width, obj.Height, center_sum, mode, copy);
				PieceId const tid = Turned_Piece(obj.Id, mode, copy);
				uint8_t const tw = swap_xy ? obj.Height : obj.Width;
				uint8_t const th = swap_xy ? obj.Width : obj.Height;
				dst.Objects.push_back({anchor.X, anchor.Y, tid, tw, th});
			}
			return(dst);
		}
	} // namespace Detail

	// Plans 1..4 logged forest patches on `board` using pure integer math and the dedicated seed stream.
	// Symmetric maps lay all copies or none and omit machines (PYARD01, PNWCAR07, PNWCAR16, PNWCAR17).
	inline PlanReport Plan_Map(
		Board & board,
		uint32_t map_seed,
		RMGSymmetry::Mode mode,
		int center_sum,
		Availability const & avail,
		bool force_single_group = false)
	{
		PlanReport report;
		if (board.Width < 16 || board.Height < 16 || !avail.Has_All_Required()) {
			return(report);
		}
		Stream rng(map_seed);
		int const copies = RMGSymmetry::Copy_Count(mode);
		int const wanted_patches = force_single_group ? 1 : rng.Range(PATCHES_MIN, PATCHES_MAX);
		int const wanted_groups = std::max(1, (wanted_patches + copies - 1) / copies);
		report.WantedGroups = wanted_groups;

		std::size_t const total = static_cast<std::size_t>(board.Width) * static_cast<std::size_t>(board.Height);
		int valid_x0 = board.Width;
		int valid_y0 = board.Height;
		int valid_x1 = -1;
		int valid_y1 = -1;
		std::vector<uint8_t> cur_shut(total, 1u);
		for (int y = 0; y < board.Height; ++y) {
			for (int x = 0; x < board.Width; ++x) {
				std::size_t const idx = board.Index(x, y);
				cur_shut[idx] = board.Is_Shut(x, y) ? 1u : 0u;
				if ((board.Flags[idx] & CELL_VALID) != 0u) {
					valid_x0 = std::min(valid_x0, x);
					valid_y0 = std::min(valid_y0, y);
					valid_x1 = std::max(valid_x1, x);
					valid_y1 = std::max(valid_y1, y);
				}
			}
		}
		if (valid_x1 < valid_x0 || valid_y1 < valid_y0) {
			return(report);
		}

		std::vector<int> const tib_dist = Detail::Distance_Grid(board.Width, board.Height, board.Tiberium, TIBERIUM_THIN_REACH);
		Detail::PrefixGrid blocked_sum;
		Detail::PrefixGrid road_sum;
		Detail::PrefixGrid wood_sum;

		auto const rebuild_prefixes = [&]() {
			blocked_sum.Build(board.Width, board.Height, [&](int x, int y) {
				uint8_t const f = board.Flags[board.Index(x, y)];
				return((f & CELL_VALID) == 0u || (f & (CELL_FIRM | CELL_USED)) != 0u);
			});
			road_sum.Build(board.Width, board.Height, [&](int x, int y) {
				return((board.Flags[board.Index(x, y)] & CELL_ROAD) != 0u);
			});
			wood_sum.Build(board.Width, board.Height, [&](int x, int y) {
				return((board.Flags[board.Index(x, y)] & CELL_WOOD) != 0u);
			});
		};
		rebuild_prefixes();

		int from_start = FROM_START;
		int rim_faults = 0;			// percent
		int proofs_left = INT_MAX;
		auto const try_anchor_phase = [&](AnchorKind anchor, std::vector<Patch> & accepted_group) -> bool {
			if (anchor == AnchorKind::SAWMILL && board.Sawmills.empty()) return(false);
			int w0 = rng.Range(PATCH_SIZE_MIN, PATCH_SIZE_MAX);
			int h0 = rng.Range(DEPTH_MIN, DEPTH_MAX);
			if (rng(2u) != 0u) std::swap(w0, h0);
			int w1 = PATCH_SIZE_MIN;
			int h1 = DEPTH_MIN;
			if (rng(2u) != 0u) std::swap(w1, h1);
			std::array<Point, 2> sizes = {{{w0, h0}, {w1, h1}}};
			int const size_count = (w1 == w0 && h1 == h0) ? 1 : 2;

			for (int si = 0; si < size_count; ++si) {
				int const w = sizes[static_cast<std::size_t>(si)].X;
				int const h = sizes[static_cast<std::size_t>(si)].Y;
				if (board.Width <= w + 8 || board.Height <= h + 8) continue;

				int sx0 = std::max(4, valid_x0 + 2);
				int sx1 = std::min(board.Width - w - 4, valid_x1 - w - 1);
				int sy0 = std::max(4, valid_y0 + 2);
				int sy1 = std::min(board.Height - h - 4, valid_y1 - h - 1);
				if (anchor == AnchorKind::SAWMILL) {
					int mx0 = board.Sawmills[0].X;
					int mx1 = mx0;
					int my0 = board.Sawmills[0].Y;
					int my1 = my0;
					for (Point const & mill : board.Sawmills) {
						mx0 = std::min(mx0, mill.X);
						mx1 = std::max(mx1, mill.X);
						my0 = std::min(my0, mill.Y);
						my1 = std::max(my1, mill.Y);
					}
					sx0 = std::max(sx0, mx0 - SAWMILL_REACH - w);
					sx1 = std::min(sx1, mx1 + SAWMILL_REACH);
					sy0 = std::max(sy0, my0 - SAWMILL_REACH - h);
					sy1 = std::min(sy1, my1 + SAWMILL_REACH);
				}
				if (sx1 < sx0 || sy1 < sy0) continue;

				// On the second look include clearings between the first sample rows and columns.
				int const step = report.Looks == 1 && (sx1 - sx0 + 1 > 160 || sy1 - sy0 + 1 > 160) ? 2 : 1;
				std::vector<Point> candidates;
				for (int y0 = sy0; y0 <= sy1; y0 += step) {
					for (int x0 = sx0; x0 <= sx1; x0 += step) {
						int const rim_x0 = x0 - 2;
						int const rim_y0 = y0 - 2;
						int const rim_x1 = x0 + w + 2;
						int const rim_y1 = y0 + h + 2;
						int const rim_area = (rim_x1 - rim_x0) * (rim_y1 - rim_y0);

						if (blocked_sum.Sum(x0, y0, x0 + w, y0 + h) > 0) continue;
						if (rim_faults == 0 && blocked_sum.Sum(rim_x0, rim_y0, rim_x1, rim_y1) > 0) continue;
						if (road_sum.Sum(x0, y0, x0 + w, y0 + h) > 0) continue;
						int const wood = wood_sum.Sum(rim_x0, rim_y0, rim_x1, rim_y1);
						if (wood * 100 < WOOD_PERCENT * rim_area) continue;
						if (anchor == AnchorKind::SAWMILL && !Detail::Is_Rect_Near(x0, y0, w, h, board.Sawmills, SAWMILL_REACH)) continue;
						if (anchor == AnchorKind::FOREST_EDGE && wood >= rim_area) continue;

						int16_t const level = board.Height_At(x0, y0);
						if (rim_faults == 0) {
							if (!Detail::Is_Flat_Rect(board, rim_x0, rim_y0, rim_x1, rim_y1, level)) continue;
						} else if (!Detail::Is_Flat_Rect(board, x0, y0, x0 + w, y0 + h, level)
							|| !Detail::Is_Rim_Good(board, blocked_sum, rim_x0, rim_y0, rim_x1, rim_y1, level, (rim_area - w * h) * rim_faults / 100)) {
							continue;
						}
						bool const is_far = Detail::Is_Rect_Far(x0, y0, w, h, board.Starts, from_start);
						bool const is_off = Detail::Is_Rect_Far(x0, y0, w, h, board.Tiberium, FROM_TIBERIUM);
						if (report.GroupsLaid == 0 && report.Looks == 1 && anchor == AnchorKind::FOREST_EDGE && si == size_count - 1) {
							++report.FlatPlaces;
							report.NearStarts += is_far ? 0 : 1;
							report.NearTiberium += is_off ? 0 : 1;
						}
						if (!is_far || !is_off) continue;
						candidates.push_back({x0, y0});
					}
				}
				if (candidates.empty()) continue;

				for (std::size_t i = candidates.size(); i > 1; --i) {
					std::size_t const j = static_cast<std::size_t>(rng(static_cast<uint32_t>(i)));
					std::swap(candidates[i - 1], candidates[j]);
				}

				std::size_t const limit = std::min<std::size_t>(candidates.size(), static_cast<std::size_t>(TRIES));
				for (std::size_t ci = 0; ci < limit; ++ci) {
					int const x0 = candidates[ci].X;
					int const y0 = candidates[ci].Y;
					int16_t const level = board.Height_At(x0, y0);

					Patch p0;
					if (!Detail::Build_Copy_Zero(board, cur_shut, tib_dist, rng, mode, avail, anchor, x0, y0, w, h, level, p0)) {
						continue;
					}

					std::vector<Patch> group;
					group.reserve(static_cast<std::size_t>(copies));
					group.push_back(std::move(p0));
					bool copies_ok = true;
					for (int copy = 1; copy < copies; ++copy) {
						Patch pc = Detail::Transform_Patch(group[0], mode, center_sum, copy);
						if (!Detail::Is_Rect_Far(pc.X0, pc.Y0, pc.W, pc.H, board.Starts, from_start)
							|| !Detail::Is_Rect_Far(pc.X0, pc.Y0, pc.W, pc.H, board.Tiberium, FROM_TIBERIUM)) {
							copies_ok = false;
							break;
						}
						for (Point const & c : pc.All) {
							uint8_t const f = board.Flag_At(c.X, c.Y);
							if ((f & CELL_VALID) == 0u || (f & (CELL_FIRM | CELL_USED)) != 0u || board.Height_At(c.X, c.Y) != pc.Level) {
								copies_ok = false;
								break;
							}
						}
						if (!copies_ok) break;
						group.push_back(std::move(pc));
					}
					if (!copies_ok) continue;

					// Check copies do not overlap each other before running whole-map proof.
					std::vector<uint8_t> after_shut = cur_shut;
					std::vector<uint8_t> used_now(total, 0u);
					bool overlap = false;
					for (Patch const & p : group) {
						for (Point const & c : p.All) {
							std::size_t const idx = board.Index(c.X, c.Y);
							if (used_now[idx] != 0u) {
								overlap = true;
								break;
							}
							used_now[idx] = 1u;
						}
						if (overlap) break;
						for (Point const & c : p.Open) after_shut[board.Index(c.X, c.Y)] = 0u;
						for (Point const & c : p.Shut) after_shut[board.Index(c.X, c.Y)] = 1u;
					}
					if (overlap) continue;

					if (proofs_left-- <= 0) return(false);
					if (Prove_Group(board, cur_shut, after_shut, group, mode, center_sum, true, from_start) != FAULT_NONE) {
						++report.RejectedByProof;
						continue;
					}

					cur_shut.swap(after_shut);
					accepted_group = std::move(group);
					return(true);
				}
			}
			return(false);
		};

		for (int g = 0; g < wanted_groups; ++g) {
			std::vector<Patch> group;
			bool laid = try_anchor_phase(AnchorKind::SAWMILL, group);
			if (!laid) laid = try_anchor_phase(AnchorKind::DIRT_ROAD, group);
			if (!laid) laid = try_anchor_phase(AnchorKind::FOREST_EDGE, group);
			// A map of many players, hills and water has often no place that is good in every way: then one with a poorer rim,
			// and after that one a little nearer to a start.
			while (!laid && report.GroupsLaid == 0 && report.Looks < 3 && !force_single_group) {
				++report.Looks;
				rim_faults = RIM_FAULTS_PERCENT;
				proofs_left = PROOFS_AGAIN;
				from_start = report.Looks == 3 ? LEAST_FROM_START : FROM_START;
				laid = try_anchor_phase(AnchorKind::SAWMILL, group);
				if (!laid) laid = try_anchor_phase(AnchorKind::DIRT_ROAD, group);
				if (!laid) laid = try_anchor_phase(AnchorKind::FOREST_EDGE, group);
			}
			if (!laid) break;

			++report.GroupsLaid;
			for (Patch & p : group) {
				// Update board state: felled cells lose trees, closed cells become trees/firm, and reserve a gap for future patches.
				for (Point const & c : p.Open) {
					board.Flags[board.Index(c.X, c.Y)] &= static_cast<uint8_t>(~CELL_TREE);
				}
				for (Point const & c : p.Shut) {
					board.Flags[board.Index(c.X, c.Y)] |= CELL_TREE;
				}
				for (Point const & c : p.All) {
					for (int dy = -PATCH_GAP; dy <= PATCH_GAP; ++dy) {
						for (int dx = -PATCH_GAP; dx <= PATCH_GAP; ++dx) {
							if (board.In_Bounds(c.X + dx, c.Y + dy)) {
								board.Flags[board.Index(c.X + dx, c.Y + dy)] |= CELL_USED;
							}
						}
					}
				}
				++report.PatchesLaid;
				if (p.Anchor == AnchorKind::SAWMILL) ++report.SawmillPatches;
				else if (p.Anchor == AnchorKind::DIRT_ROAD) ++report.RoadPatches;
				else ++report.EdgePatches;
				if (p.IsOlder) ++report.OlderPatches;
				for (ObjectPut const & obj : p.Objects) {
					PieceSpec const & spec = Spec_Of(obj.Id);
					if (spec.IsEdge) ++report.EdgeTrees;
					else if (spec.IsClosed) ++report.ClosedObjects;
					else if (obj.Id == PieceId::PSEED01 || obj.Id == PieceId::PSEED02) ++report.SeedlingObjects;
					else ++report.LowObjects;
				}
				report.Patches.push_back(std::move(p));
			}
			rebuild_prefixes();
		}
		return(report);
	}
} // namespace RMGLogging
