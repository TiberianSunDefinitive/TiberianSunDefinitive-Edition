/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "wallsight.h"

#include "_map.h"
#include "_rules.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "globals.h"
#include "house.h"
#include "map.h"
#include "overtype.h"
#include "rules.h"
#include "techno.h"
#include "techtype.h"
#include "wallline.h"

#include <cstdlib>

namespace
{
	bool Is_Wall(int x, int y)
	{
		CellClass const & cell = Map[Cell(x, y)];
		return(cell.Overlay != OVERLAY_NONE && OverlayTypes[cell.Overlay]->IsWall);
	}
}


bool WallSight::Applies(TechnoClass const * looker)
{
	if (!Rule->WallsBlockSight || looker == NULL) {
		return(false);
	}
	if (looker->RTTI != RTTI_UNIT && looker->RTTI != RTTI_INFANTRY) {
		return(false);
	}
	return(!looker->In_Air() && !looker->TClass->IsSeesOverWalls);
}


bool WallSight::Any_Wall_Near(Cell const & center, int radius)
{
	for (int y = center.Y - radius; y <= center.Y + radius; y++) {
		for (int x = center.X - radius; x <= center.X + radius; x++) {
			if (Map.In_Radar(Cell(x, y)) && Is_Wall(x, y)) {
				return(true);
			}
		}
	}
	return(false);
}


bool WallSight::Blocked(Cell const & from, Cell const & to, HouseClass const * house)
{
	auto const blocks = [house](int x, int y) {
		if (!Is_Wall(x, y)) {
			return(false);
		}
		return(WallLine::Wall_Blocks(true, house != NULL && house->Is_Ally(Map[Cell(x, y)].Owner)));
	};
	return(WallLine::Crosses(from.X, from.Y, to.X, to.Y, blocks) && !Sensor_Covers(to, house));
}


bool WallSight::Sensor_Covers(Cell const & cell, HouseClass const * house)
{
	if (house == NULL || !Map.In_Radar(cell)) {
		return(false);
	}
	CellClass const & cellptr = Map[cell];
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * other = Houses[index];
		if (other != NULL && house->Is_Ally(other) && cellptr.Is_Sensed(other->HeapID)) {
			return(true);
		}
	}
	return(false);
}


int WallSight::Sensor_Aim(TechnoClass const * firer, int error)
{
	if (Rule->SensorArrayAccuracy <= 0 || firer == NULL || error == 0) {
		return(error);
	}
	if (!Sensor_Covers(firer->Center_Coord().As_Cell(), firer->House)) {
		return(error);
	}
	return((error * (100 - Rule->SensorArrayAccuracy)) / 100);
}


void WallSight::Reveal_Sensor_Range(BuildingClass const * array)
{
	if (!Rule->SensorArrayReveal || array == NULL || PlayerPtr == NULL || array->House == NULL) {
		return;
	}
	if (array->House != PlayerPtr && !(Rule->IsAllyReveal && array->House->Is_Ally(PlayerPtr))) {
		return;
	}
	int const radius = array->Class->CloakRadiusInCells;
	Cell const origin = array->Center_Coord().As_Cell();
	for (int y = -radius; y <= radius; y++) {
		for (int x = -radius; x <= radius; x++) {
			if (x * x + y * y >= radius * radius) {
				continue;
			}
			Cell const cell(origin.X + x, origin.Y + y);
			if (!Map.In_Radar(cell)) {
				continue;
			}
			CellClass const & cellptr = Map[cell];
			if (!cellptr.IsMapped || !cellptr.IsVisible) {
				Map.Map_Cell(cell, PlayerPtr);
			}
		}
	}
}
