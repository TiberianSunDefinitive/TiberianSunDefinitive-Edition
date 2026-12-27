/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How far a tank drives on the map that is being made (rmgtravel.h).

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "cell.h"
#include "globals.h"
#include "inline.h"
#include "rmgplace.h"
#include "rmgtravel.h"

#include "ramp.hh"

#include <algorithm>
#include <climits>
#include <vector>


namespace RMGTravel
{

using namespace RMGPlace;


std::vector<Footing> Look_At_Footing(void)
{
	std::vector<Footing> footing((size_t)MapCellStride * MapCellStride);
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (!My_In_Radar(cptr->CellID) || !Map.In_Local_Radar(cptr->CellID)) {
			continue;
		}
		LandType const land = cptr->Land_Type();
		Footing & own = footing[Index(cptr->CellID)];
		own.IsBridge = cptr->Is_Bridge_Here();
		own.IsOpen = (own.IsBridge || (!Is_Land_Closed(land) && land != LAND_TUNNEL)) && cptr->Cell_Building() == NULL && cptr->Cell_Terrain(false) == NULL;
		own.IsSteep = cptr->Ramp > RAMP_SOUTH;
		own.Height = cptr->Height;
	}
	return(footing);
}


bool Is_Step(Footing const & from, Footing const & to)
{
	return(to.IsOpen && (from.IsBridge || to.IsBridge || abs(to.Height - from.Height) <= (from.IsSteep || to.IsSteep ? 2 : 1)));
}


std::vector<int> Distances_From(Cell const & start, std::vector<Footing> const & footing, std::vector<Link> const & links)
{
	int round = 8;
	for (Link const & link : links) {
		round = std::max(round, link.Cost + 1);
	}

	std::vector<int> distances(footing.size(), -1);
	std::vector<std::vector<Cell>> waiting(round);
	waiting[0].push_back(start);
	distances[Index(start)] = 0;
	int left = 1;
	auto reach = [&](Cell const & next, int then) {
		if (distances[Index(next)] < 0 || then < distances[Index(next)]) {
			distances[Index(next)] = then;
			waiting[then % round].push_back(next);
			left++;
		}
	};
	for (int now = 0; left > 0; now++) {
		std::vector<Cell> & cells = waiting[now % round];
		for (size_t i = 0; i < cells.size(); i++, left--) {
			Cell const cell = cells[i];
			if (distances[Index(cell)] != now) {
				continue;
			}
			for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell const next = Adjacent_Cell(cell, (FacingType)dir);
				if (My_In_Radar(next) && Is_Step(footing[Index(cell)], footing[Index(next)])) {
					reach(next, now + ((dir & 1) != 0 ? 7 : 5));
				}
			}
			for (Link const & link : links) {
				if (link.From == cell && footing[Index(link.To)].IsOpen) {
					reach(link.To, now + link.Cost);
				}
			}
		}
		cells.clear();
	}
	return(distances);
}


void Travel::Measure(void)
{
	Measure(Look_At_Footing(), std::vector<Link>(), false);
}


void Travel::Measure(std::vector<Footing> const & footing, std::vector<Link> const & links, bool is_with_nearest)
{
	Starts = Start_Cells();
	Far.clear();
	Reached.assign(footing.size(), 0);
	Nearest.assign(is_with_nearest ? Starts.size() : 0, 0);
	std::vector<int> least(is_with_nearest ? footing.size() : 0, INT_MAX);
	std::vector<signed char> of(least.size(), -1);
	for (int index = 0; index < (int)Starts.size(); index++) {
		std::vector<int> const distances = Distances_From(Starts[index], footing, links);
		for (Cell const & other : Starts) {
			Far.push_back(distances[RMGPlace::Index(other)]);
		}
		for (size_t i = 0; i < distances.size(); i++) {
			Reached[i] += distances[i] >= 0 ? 1 : 0;
			if (is_with_nearest && distances[i] >= 0 && distances[i] <= least[i]) {
				of[i] = (signed char)(distances[i] == least[i] ? -1 : index);		// As far from two starts: nobody's.
				least[i] = distances[i];
			}
		}
	}
	for (signed char index : of) {
		if (index >= 0) {
			Nearest[index]++;
		}
	}
	Most = *std::max_element(Reached.begin(), Reached.end());
}


bool Travel::Is_Reached(Cell const & cell) const
{
	return(My_In_Radar(cell) && Reached[Index(cell)] == Most);
}

}
