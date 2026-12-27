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
#include <cstdint>
#include <string_view>
#include <vector>

class CCINIClass;
class CellClass;

// How high the drawn rock of a mountain stands over the cells of its block: a mountain's cells lie on the level of the
// ground round it, only its picture is high. The theater's control file gives one character a cell, [MountainHeights].
//
// The rock slopes (halfcliff.h) are here too. Their cells have the heights of a cliff, a sheer step; their rock comes down
// it, so the light takes the cell on the rim for lower than it is and the one at the foot for higher ([SlopeHeights]).
//
// For the light and the shadows alone. The simulation keeps the height of the cell.

namespace RockRise
{
	constexpr int NONE = -1;				// a slot of the block without a tile
	constexpr int WRONG = -2;				// a character that is no height
	constexpr int SEEN_MAX = 39;			// levels: the highest ground the light's height maps hold (16 bits, 104 leptons a level, 16 steps a lepton)

	/// Levels one character stands for: 0 to 9 and A to Z are 0 to 35, '-' is a slot without a tile.
	constexpr int Level_Of(char c)
	{
		if (c >= '0' && c <= '9') return(c - '0');
		if (c >= 'A' && c <= 'Z') return(c - 'A' + 10);
		return(c == '-' ? NONE : WRONG);
	}

	/// Reads the levels of a block's slots. False when the line does not hold one height for each slot.
	inline bool Parse(std::string_view text, int slots, std::vector<std::int8_t> & levels)
	{
		levels.clear();
		if (slots <= 0 || text.size() != static_cast<std::size_t>(slots)) {
			return(false);
		}
		for (char const c : text) {
			int const level = Level_Of(c);
			if (level == WRONG) {
				levels.clear();
				return(false);
			}
			levels.push_back(static_cast<std::int8_t>(level));
		}
		return(true);
	}

	/// Level up to which a cell is filled with rock or ground: `rock` levels over the block's ground, which lies `tile` levels below the cell. Never below the cell.
	constexpr int Seen_Level(int cell, int tile, int rock)
	{
		if (rock < 0) {
			return(cell);
		}
		return(std::max(cell, std::min(cell - tile + rock, SEEN_MAX)));
	}

	/// The same for a slope, whose rock may lie lower than its cell.
	constexpr int Slope_Level(int cell, int tile, int rock)
	{
		return(rock < 0 ? cell : std::clamp(cell - tile + rock, 0, SEEN_MAX));
	}

	/// The rock of a slope whose line the control file does not give. tile: the cell's level in its piece, drop: the height of the whole slope, 0 for a foot.
	constexpr int Slope_Default(int tile, int drop)
	{
		if (drop <= 0) return(tile);
		return(tile <= 0 ? 1 : drop > 2 ? tile - 1 : tile);
	}

	/*
	 * The sun shadow's ground map marks the cells of mountain blocks in the lowest bit of their height, a sixteenth of a
	 * lepton: between four of them its fine field slopes instead of standing up as a cliff (sunshadow.h Fine_Mix).
	 */
	constexpr std::uint16_t MARK = 1;

	constexpr std::uint16_t Marked(std::uint16_t code) { return(static_cast<std::uint16_t>(code | MARK)); }
	constexpr std::uint16_t Unmarked(std::uint16_t code) { return(static_cast<std::uint16_t>(code & ~MARK)); }
}


void RockRise_Read(CCINIClass const & ini, char const * theater);
bool RockRise_Any(void);
bool RockRise_Is_Block(int tile);
int RockRise_Level(CellClass const & cell);
