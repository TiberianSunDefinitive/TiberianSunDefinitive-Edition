/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks what a tile of a tunnel set is: every piece of the stock sets and of the further ones, and that nothing else is one.

#include "tunnelset.h"

#include <cstdio>

using namespace TunnelSet;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

}

int main(void)
{
	Check(Way_In(OPEN_WEST) == 2 && Way_In(OPEN_NORTH) == 4 && Way_In(OPEN_EAST) == 6 && Way_In(OPEN_SOUTH) == 0, "a mouth is entered away from the side it opens to");
	Check(Way_In(SIDE_OF_EAST) == -1 && Way_In(NO_PIECE) == -1, "a side piece has no way in");

	bool are_beds = true;
	bool are_pieces = true;
	for (int further = 0; further < HalfCliff::FURTHER_COUNT; further++) {
		bool const is_road = further == HalfCliff::FURTHER_LIT_ROAD_TUNNELS || further == HalfCliff::FURTHER_ROCK_ROAD_TUNNELS;
		bool const is_rail = further == HalfCliff::FURTHER_STONE_RAIL_TUNNELS || further == HalfCliff::FURTHER_LIT_RAIL_TUNNELS
			|| (further >= HalfCliff::FURTHER_ERAIL_TUNA_MAX && further <= HalfCliff::FURTHER_TOKYO_RAIL_TUN_HALF);
		are_beds = are_beds && Bed_Of_Further(further) == (is_road ? Bed::ROAD : is_rail ? Bed::RAIL : Bed::NONE);
		for (int piece = -1; piece <= FLOORS; piece++) {
			Tile const tile = In_Further(further, piece);
			bool const is_there = (is_road || is_rail) && piece >= 0 && piece < FLOORS;
			are_pieces = are_pieces && tile.Is_Tunnel() == is_there && tile.Is_Floor() == is_there && (!is_there || tile.Piece == piece);
		}
	}
	Check(are_beds, "sets 115-116 hold road tunnels, 117-118 and 215-222 rail tunnels, no other further set any");
	Check(are_pieces, "four floors in each and nothing else");
	Check(Bed_Of_Further(-1) == Bed::NONE, "a tile of no further set is none");

	bool are_wide = true;
	bool are_right = true;
	for (int further = HalfCliff::FURTHER_LIT_ROAD_TUNNELS; further <= HalfCliff::FURTHER_LIT_RAIL_TUNNELS; further++) {
		Shape const shape = Shape_Of_Further(further);
		are_wide = are_wide && shape.Lanes == (further == HalfCliff::FURTHER_LIT_ROAD_TUNNELS ? 2 : 1);
		for (int floor = 0; floor < FLOORS; floor++) {
			int cells = 0;
			int high = 0;
			for (int row = -3; row <= OUTSIDE; row++) {
				for (int along = -1; along <= shape.Wide(); along++) {
					cells += shape.Has_Cell(floor, row, along) ? 1 : 0;
					high += shape.Has_Cell(floor, row, along) && shape.Is_High(floor, row, along) ? 1 : 0;
					are_right = are_right && !(shape.Has_Cell(floor, row, along) && row == Shape::Row_In(floor) && !shape.Is_Lane(along));
				}
			}
			bool const is_front = Shape::Is_Open_To_View(floor);
			are_right = are_right && cells == (is_front ? 2 : 1) * shape.Wide() + shape.Lanes && high == (is_front ? 2 : shape.Wide());
		}
	}
	Check(are_wide, "two lanes in the lit road tunnel, one in the others");
	Check(are_right, "a mouth covers the cliff it replaces and the cells where its lanes go in");

	Check(In_Named(Bed::ROAD, 500, 500).Piece == OPEN_WEST && In_Named(Bed::ROAD, 500, 503).Piece == OPEN_SOUTH && In_Named(Bed::RAIL, 500, 502).Is == Bed::RAIL, "a named set holds the four floors");
	Check(!In_Named(Bed::ROAD, 500, 504).Is_Tunnel() && !In_Named(Bed::ROAD, 500, 499).Is_Tunnel() && !In_Named(Bed::ROAD, -1, 2).Is_Tunnel(), "and nothing beside them, or without its key");

	Check(By_File("TUNNEX01", 0).Piece == SIDE_OF_EAST && By_File("tunnex02", 1).Piece == SIDE_OF_SOUTH, "the stock side pieces go by their files");
	Check(By_File("TUNNET01", 0).Is == Bed::RAIL && By_File("TUNNEL03", 2).Is == Bed::ROAD && By_File("DTUNN02", 1).Is == Bed::ROAD, "the stock floors as well");
	Check(!By_File("TUNNET01", 0).Is_Floor(), "a floor known by its file alone gets no tube of its own");
	Check(!By_File("CLIFF01", 0).Is_Tunnel() && !By_File("TUN", 0).Is_Tunnel() && !By_File("", 0).Is_Tunnel() && !By_File(nullptr, 0).Is_Tunnel(), "other files are none");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILED");
	return Failures == 0 ? 0 : 1;
}
