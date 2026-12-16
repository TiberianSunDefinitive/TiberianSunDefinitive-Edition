/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The holotable main page's fixed rectangles (menu stage 2, round 7): the menu column's rows, the W3N bar and
// the profile stack. Design units (one unit is one pixel at 3840 x 2160, the preview's CSS px x 2).

#pragma once

#include <vector>

namespace HoloColumn {

struct RectType {
	float X, Y, W, H;
};

float const X = 160.0f;
float const W = 1120.0f;
float const TOP = 340.0f;
float const TIER1_H = 112.0f;		// a first-tier row without its description line
float const TIER2_H = 92.0f;
float const TIER3_H = 112.0f;		// QUIT
float const RECORD_H = 76.0f;		// the RECORD caption and its hairline, before the first tier-2 row
float const QUIT_GAP = 48.0f;		// the rule above QUIT


inline float Row_Height(int tier)
{
	return(tier == 1 ? TIER1_H : (tier == 2 ? TIER2_H : TIER3_H));
}


// The rows of the column for their tiers in order (1 tall, 2 the record group, 3 QUIT).
inline std::vector<RectType> Rows(std::vector<int> const & tiers)
{
	std::vector<RectType> rows;
	float y = TOP;
	for (size_t index = 0; index < tiers.size(); index++) {
		int const tier = tiers[index];
		if (tier == 2 && (index == 0 || tiers[index - 1] == 1)) y += RECORD_H;
		if (tier == 3) y += QUIT_GAP;
		float const h = Row_Height(tier);
		rows.push_back({X, y, W, h});
		y += h;
	}
	return(rows);
}


// The W3N bar under the planet, over the card strip (720-1840 x 772-828 CSS).
inline RectType News_Rect(void)
{
	return(RectType{1440.0f, 1544.0f, 2240.0f, 112.0f});
}


// The profile stack (1130.5-1840 x 48-104 CSS): one row of five cells.
enum CellType {
	CELL_ANNOUNCER,
	CELL_PROFILE,
	CELL_AFFILIATION,
	CELL_RECORD,
	CELL_CLOCK,
	CELL_COUNT
};

float const STACK_RIGHT = 3680.0f;
float const STACK_Y = 96.0f;
float const STACK_H = 112.0f;
float const CELL_W[CELL_COUNT] = {256.0f, 388.0f, 295.0f, 280.0f, 200.0f};

// The announcer's ten-click duel is hit on this cell.
int const DUEL_CELL = CELL_ANNOUNCER;


inline RectType Stack_Rect(void)
{
	float w = 0.0f;
	for (float const cw : CELL_W) w += cw;
	return(RectType{STACK_RIGHT - w, STACK_Y, w, STACK_H});
}


inline RectType Stack_Cell(int cell)
{
	float x = Stack_Rect().X;
	for (int i = 0; i < cell && i < CELL_COUNT; i++) x += CELL_W[i];
	return(RectType{x, STACK_Y, cell >= 0 && cell < CELL_COUNT ? CELL_W[cell] : 0.0f, STACK_H});
}

}
