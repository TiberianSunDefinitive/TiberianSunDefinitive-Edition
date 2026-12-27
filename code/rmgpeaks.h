/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "mapbounds.h"
#include "rmgedge.h"

#include <algorithm>
#include <cstdlib>

// Contract constants, populated tile tables, and pure placement helpers for the Pacific Northwest
// high mountain massifs and glaciers (MountainSet places 49..120, wave 8400).
// Whole numbers only; every random choice comes from the caller's roll(min, max).

namespace RMGPeaks
{
	constexpr int PLACE_FIRST = 49;
	constexpr int PLACE_LAST = 120;
	constexpr int PLACE_USED_MAX = 114;

	constexpr int MAX_SUMMIT_PLUS_GROUND = 35;	// [MountainHeights] stops at 35 levels.
	constexpr int EDGE_ROW = 14;				// Summit lies 14 rows past the first playable row (Past_Of).
	constexpr int TOP_MARGIN = 25;				// Upper margin in cells when a massif is wanted.
	constexpr int NO_TREE_HALF_COLS = 39;		// Suppress map trees in columns -39..39 beyond the upper edge.
	constexpr int MAX_GIANTS_BESIDE = 2;		// At most two legacy giants beside a massif, none in front.

	constexpr int START_DISTANCE = 14;			// Cells kept between closed massif cells and starts.
	constexpr int FIELD_DISTANCE = 8;			// Cells kept between closed massif cells and Tiberium fields.
	constexpr int WAY_DISTANCE = 6;				// Cells kept between closed massif cells and ways / other ranges.

	constexpr int DEFAULT_CHANCE = 0;
	constexpr int DEFAULT_CASCADES_WEIGHT = 40;
	constexpr int DEFAULT_OLYMPICS_WEIGHT = 35;
	constexpr int DEFAULT_GARIBALDI_WEIGHT = 25;

	constexpr unsigned RNG_SALT = 0x5045414Bu;	// "PEAK"

	enum class Family : int
	{
		NONE = -1,
		CASCADES = 0,
		OLYMPICS = 1,
		GARIBALDI = 2,
		COUNT = 3
	};

	struct TileSpec
	{
		int Place;		// 1-based place in MountainSet (PMount<Place>).
		int X;			// Offset from summit cell.
		int Y;
		int Width;
		int Height;
	};

	struct FamilySpec
	{
		Family Id;
		char const * Name;
		int MaxHeight;
		TileSpec const * Tiles;
		int TileCount;
	};

	// Exact built tile boxes from work/pnw/peaks/{pilot,olympics,garibaldi}/pieces/set.json.
	// Sparse slots inside 49..114 (52, 59..60, 64, 66, 69..78, 83..84, 89..90, 95..96, 101..102, 107..108)
	// are intentionally unpopulated.
	constexpr TileSpec CASCADES_TILES[] = {
		{ 49, -27,  -2, 16, 16 },
		{ 50, -18,  14,  7,  6 },
		{ 51, -11,   8, 10, 13 },
		{ 53, -18, -21, 16, 16 },
		{ 54, -21,  -5, 16, 16 },
		{ 55,  -2, -20, 15, 15 },
		{ 56,  -5,  -5, 16, 16 },
		{ 57,  -7,  11, 14,  6 },
		{ 58,  11,  -5, 11, 16 },
		{ 61,  -2, -27, 10, 16 },
		{ 62,   8, -23, 10, 16 },
		{ 63,  12,  -7,  7,  5 },
		{ 65,   5,   4, 16, 11 },
	};

	constexpr TileSpec OLYMPICS_TILES[] = {
		{ 67,   9,   4,  7,  5 },
		{ 68,   5,   9,  9, 13 },
		{ 79, -27,  -3,  7, 15 },
		{ 80, -20,  -7, 16, 16 },
		{ 81, -20,   9, 16, 13 },
		{ 82,  -4,   6, 14, 16 },
		{ 85, -16, -15,  8, 16 },
		{ 86,  -8, -18, 16, 16 },
		{ 87,  -8,  -2, 16, 15 },
		{ 88,   8,  -4,  8, 13 },
		{ 91,  -5, -28, 15, 16 },
		{ 92,   1, -12,  9,  9 },
		{ 93,  10, -20, 13, 16 },
		{ 94,  10,  -4, 10,  7 },
	};

	constexpr TileSpec GARIBALDI_TILES[] = {
		{  97, -26,  -5, 16, 16 },
		{  98, -22,  11, 16, 10 },
		{  99, -10,   3,  8,  8 },
		{ 100,  -6,  11, 14, 14 },
		{ 103, -18, -13, 16, 16 },
		{ 104,  -9,   3, 16, 14 },
		{ 105,  -2,  -4,  7,  7 },
		{ 106,   7,   5,  6,  6 },
		{ 109,  -7, -28, 16, 12 },
		{ 110, -10, -16, 16, 16 },
		{ 111,   9, -21,  7,  5 },
		{ 112,   6, -16, 16, 16 },
		{ 113,   3,   0, 14, 11 },
		{ 114,  22,  -8,  2,  3 },
	};

	constexpr FamilySpec FAMILIES[(int)Family::COUNT] = {
		{ Family::CASCADES,  "cascades",  30, CASCADES_TILES,  (int)(sizeof(CASCADES_TILES) / sizeof(CASCADES_TILES[0])) },
		{ Family::OLYMPICS,  "olympics",  26, OLYMPICS_TILES,  (int)(sizeof(OLYMPICS_TILES) / sizeof(OLYMPICS_TILES[0])) },
		{ Family::GARIBALDI, "garibaldi", 27, GARIBALDI_TILES, (int)(sizeof(GARIBALDI_TILES) / sizeof(GARIBALDI_TILES[0])) },
	};

	constexpr FamilySpec const & Spec_Of(Family family)
	{
		return(FAMILIES[std::clamp((int)family, 0, (int)Family::COUNT - 1)]);
	}

	constexpr bool Is_Peak_Place(int place)
	{
		return(place >= PLACE_FIRST && place <= PLACE_LAST);
	}

	constexpr Family Family_Of_Place(int place)
	{
		for (int f = 0; f < (int)Family::COUNT; f++) {
			for (int i = 0; i < FAMILIES[f].TileCount; i++) {
				if (FAMILIES[f].Tiles[i].Place == place) {
					return(FAMILIES[f].Id);
				}
			}
		}
		return(Family::NONE);
	}

	constexpr bool Is_Populated_Place(int place)
	{
		return(Family_Of_Place(place) != Family::NONE);
	}

	constexpr bool Is_Sparse_Gap(int place)
	{
		return(Is_Peak_Place(place) && !Is_Populated_Place(place));
	}

	constexpr bool Fits_Height(int peak_height, int ground_level)
	{
		return(peak_height >= 0 && ground_level >= 0 && peak_height + ground_level <= MAX_SUMMIT_PLUS_GROUND);
	}

	constexpr bool Is_No_Tree_Column(int col, int summit_col, int above_rows)
	{
		int const d = col - summit_col;
		return(above_rows > 0 && (d < 0 ? -d : d) <= NO_TREE_HALF_COLS);
	}

	constexpr bool Overlaps_Front_Columns(int min_col, int max_col, int summit_col)
	{
		return(max_col >= summit_col - NO_TREE_HALF_COLS && min_col <= summit_col + NO_TREE_HALF_COLS);
	}

	constexpr int Summit_Sum(MapBounds::CellArea const & area, int ground_level)
	{
		return(area.FirstRow + ground_level - EDGE_ROW);
	}

	constexpr void Summit_Cell(MapBounds::CellArea const & area, int ground_level, int col, int & sx, int & sy)
	{
		int const sum = Summit_Sum(area, ground_level);
		if (((sum ^ col) & 1) != 0) {
			col += (col < area.LastColumn) ? 1 : -1;
		}
		sx = (sum + col) / 2;
		sy = (sum - col) / 2;
	}

	constexpr bool Has_Peak_Margin(int local_width, int local_height, int most_sum, RMGEdge::Margins & out)
	{
		RMGEdge::Margins margins = RMGEdge::Margins_For(local_width, local_height, most_sum);
		margins.Top = TOP_MARGIN;
		if (local_width + local_height + margins.Sum() > most_sum) {
			return(false);
		}
		out = margins;
		return(true);
	}

	template<class Roll>
	Family Pick_Family(int const weights[(int)Family::COUNT], bool const available[(int)Family::COUNT], Roll && roll)
	{
		int total = 0;
		for (int i = 0; i < (int)Family::COUNT; i++) {
			if (available[i] && weights[i] > 0) {
				total += weights[i];
			}
		}
		if (total <= 0) {
			return(Family::NONE);
		}
		int pick = (int)roll(0, total - 1);
		for (int i = 0; i < (int)Family::COUNT; i++) {
			if (!available[i] || weights[i] <= 0) {
				continue;
			}
			pick -= weights[i];
			if (pick < 0) {
				return((Family)i);
			}
		}
		return(Family::NONE);
	}
}
