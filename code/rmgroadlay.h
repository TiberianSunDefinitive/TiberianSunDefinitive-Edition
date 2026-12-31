/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgroads.h"

#include "cell.h"
#include "rect.h"

#include <vector>

namespace RMGTravel { struct Travel; }

// Roads for the passes of the random map generator (rmgroads.cpp): what one may begin and end with, looking for its way
// over the map, and laying it. The rules are in rmgroads.h.
//
// A pass gathers gates for both ends, fills in an Order, and gets a Plan or none. Nothing is on the map before Lay_Road,
// so a pass can plan several things and lay them only when all of them have found a place. On a symmetric map a plan holds
// the road of one side, on ground that is free on every side, and Lay_Road lays it on all of them.
//
// Roads may be laid before the hills are raised as well as after them: the ground under them and round them stays level.

namespace RMGRoads
{
	// Does the theater in use have the pieces of such a road?
	bool Is_Kind_There(Kind kind);

	// Availability of the three modern road sets (103 NRD2, 104 NRD1, 105 FPTH) in the active theater.
	struct Sets
	{
		bool HasWide = false;
		bool HasNarrow = false;
		bool HasPath = false;

		static Sets From_Theater(void);

		bool Ready(void) const
		{
			return(HasWide && HasNarrow && HasPath);
		}
	};

	// The road on a cell, if it is one of those the pieces belong to: At is the upper corner of its piece, Open are the
	// sides on which it goes on. The pieces of road at the narrow elevated bridges count, for they join all others.
	struct Road
	{
		Kind Is = Kind::NARROW;
		Cell At;
		unsigned Open = 0;
		bool IsSlope = false;
		Size Extent = {};
		bool IsAtBridge = false;		// a piece at an elevated bridge
	};

	bool Find_Road(Cell const & cell, Road & road);

	// A place for an end piece, with its upper corner here, that the road leaves by one of these sides.
	void Add_Ends(std::vector<Gate> & gates, Cell const & at, unsigned sides = ALL_SIDES, int cost = 0);

	// The road begins here with its first piece and runs towards this side. What lies behind it has to be open to it.
	void Add_Open(std::vector<Gate> & gates, Cell const & at, int side, int cost = 0);

	// All cells in an area that are road, whatever it is made of. Bridges and the ways on sea walls are left out.
	std::vector<Cell> Roads_In(Rect const & area);

	// Every place where one of these roads takes one more of its own kind: its ends go on or round a corner, a straight
	// piece becomes a tee, a tee a crossing.
	void Add_Joints(std::vector<Gate> & gates, Kind kind, std::vector<Cell> const & roads, int cost = 0);

	// Every place beside those of another kind, the dirt roads for one: an end piece, or the piece of a footpath that
	// widens there. A road of one lane opens straight onto one of two lanes.
	void Add_Beside_Roads(std::vector<Gate> & gates, Kind kind, std::vector<Cell> const & roads, int cost = 0);

	// What a road is wanted for. It takes the cheapest way from any gate of From to any of To.
	struct Order
	{
		Kind Is = Kind::NARROW;
		std::vector<Gate> From;
		std::vector<Gate> To;
		std::vector<Cell> KeepOff;		// cells it may not touch
		std::vector<Cell> Liked;		// where there are any, it runs over these as far as it can
		std::vector<Cell> ByCliff;		// cells it may use although a cliff stands right beside them
		int Least = 4;				// how long it may be, in cells from end to end
		int Most = 60;
		bool AlongCliffs = false;		// allow level ground inside the building setback with a clear verge
		bool MayLeave = false;		// it may run on beyond the edge of the playable map
		bool AllowWaterBridges = false;		// allow cardinal 2..8-cell water crossings with timber bridges
	};

	// Try buildings, bridge heads and real departures across the edge if there is no road nearby.
	bool Plan_To_Anchor(Order & order, Cell const & center, int reach, RMGTravel::Travel const & travel, Plan & plan);

	bool Plan_Road(Order const & order, Plan & plan);

	// The cells of a planned road, on every side of a symmetric map.
	std::vector<Cell> Cells_Of(Plan const & plan);

	// Lays the road, keeps later passes off its cells, and gives them back.
	std::vector<Cell> Lay_Road(Plan const & plan);
}
