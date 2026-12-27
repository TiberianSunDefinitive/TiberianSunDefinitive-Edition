/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Matching a dirt road piece to its image on the other part of a mirrored random map. A road is two cells wide and a
// piece's connection names the cell of the first lane only, which a turned map puts on the other side of the road.

#pragma once

#include "rmgsymmetry.h"

namespace RMGRoad
{
	// Where a road leaves a piece: the first lane's cell and the facing it leaves by (FacingType's order).
	struct Link
	{
		int X = 0;
		int Y = 0;
		int Facing = 0;
	};

	constexpr int MAX_LINKS = 4;

	// From the image of a connection's cell to the first lane's cell of the image road, by copy (1 to 3) and by the
	// facing of the connection before it is turned.
	constexpr RMGSymmetry::Point LANE_SHIFT[3][8] = {
		{{-1, 0}, {1, -1}, {0, -1}, {1, 1}, {-1, 0}, {1, -1}, {0, -1}, {1, 1}},
		{{0, 0}, {1, -1}, {0, 0}, {0, 0}, {0, 0}, {1, -1}, {0, 0}, {0, 0}},
		{{0, -1}, {0, 0}, {-1, 0}, {1, 1}, {0, -1}, {0, 0}, {-1, 0}, {1, 1}}
	};

	constexpr Link Image_Link(Link const & link, int center_sum, RMGSymmetry::Mode mode, int copy)
	{
		if (mode == RMGSymmetry::Mode::None || copy < 1 || copy >= RMGSymmetry::Copy_Count(mode)) {
			return(link);
		}
		RMGSymmetry::Point const cell = RMGSymmetry::Transform_Cell({link.X, link.Y}, center_sum, mode, copy);
		RMGSymmetry::Point const shift = LANE_SHIFT[copy - 1][link.Facing];
		return(Link{cell.X + shift.X, cell.Y + shift.Y, RMGSymmetry::Transform_Facing(link.Facing, mode, copy)});
	}

	// Does a piece, whose links are given from its own top left cell, connect at exactly the wanted cells and facings?
	// If so origin is where it has to lie.
	constexpr bool Fits(Link const wanted[], int wanted_count, Link const piece[], int piece_count, RMGSymmetry::Point & origin)
	{
		if (wanted_count != piece_count || wanted_count <= 0) {
			return(false);
		}
		for (int i = 0; i < wanted_count; i++) {
			bool found = false;
			for (int k = 0; k < piece_count && !found; k++) {
				if (piece[k].Facing != wanted[i].Facing) {
					continue;
				}
				RMGSymmetry::Point const at{wanted[i].X - piece[k].X, wanted[i].Y - piece[k].Y};
				if (i > 0 && !(at == origin)) {
					return(false);
				}
				origin = at;
				found = true;
			}
			if (!found) {
				return(false);
			}
		}
		return(true);
	}
}
