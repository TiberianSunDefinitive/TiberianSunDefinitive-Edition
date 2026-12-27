/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Land beyond the playable edge (see edgescenery.h for the overview).

#include "always.h"
#include "edgescenery.h"

#include "_map.h"
#include "_tactica.h"
#include "cell.h"
#include "globals.h"
#include "goptions.h"
#include "mapbounds.h"
#include "session.h"
#include "shroudproxy.h"
#include "taction.h"
#include "tactical.h"
#include "vector.h"
#include "video.h"


namespace {

unsigned _Open = 0;							// The open sides, MapBounds::Side_Bit.
MapBounds::CellArea _Area;					// The playable area the sides belong to.


MapBounds::Box Box_Of(Rect const & rect)
{
	return(MapBounds::Box{ rect.X, rect.Y, rect.Width, rect.Height });
}

}	// namespace


void EdgeScenery::Refresh(void)
{
	_Open = 0;
	if (!Map.IsEdgeScenery || !Options.EdgeScenery || Debug_Map || !Video_Shroud_Overlay_Available()) {
		return;
	}

	// Everything the playable area has covered so far or can cover once a trigger springs.
	MapBounds::Box whole = MapBounds::Union(Box_Of(Map.SceneryRect), Box_Of(Map.LocalRect));
	for (int index = 0; index < Actions.Count(); index++) {
		TActionClass const * action = Actions[index];
		if (action != NULL && action->Action == TACTION_RESIZE_PLAYER_VIEW) {
			whole = MapBounds::Union(whole, Box_Of(Map.Clip_Local_Rect(action->TriggerRect)));
		}
	}
	_Area = MapBounds::Play_Cells(Map.PlayRect.Width, Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height);
	_Open = MapBounds::Open_Sides(Box_Of(Map.LocalRect), whole);
}


void EdgeScenery::Option_Changed(void)
{
	Refresh();
	if (TacticalMap != NULL && Map.PlayRect.Is_Valid()) {
		TacticalMap->Set_Tactical_Position(TacticalMap->Get_Tactical_Position());
	}
}


unsigned EdgeScenery::Open_Sides(void)
{
	return(_Open);
}


bool EdgeScenery::Shows(Cell const & cell)
{
	return(_Open != 0 && Map.In_Radar(cell) && (MapBounds::Sides_Past(_Area, cell.X, cell.Y) & ~_Open) == 0);
}


bool EdgeScenery::To_Rim(int & x, int & y)
{
	if (_Open == 0 || !MapBounds::Rim_Cell(_Area, _Open, x, y)) {
		return(false);
	}
	// Raised ground on the first rows is never explored itself; a cell further down stands for it.
	ShroudProxy::Stand_In(x, y, [](int cx, int cy, bool height_aware) {
		return(Map.In_Local_Radar(Cell(cx, cy), height_aware));
	});
	return(true);
}


Cell EdgeScenery::Rim_Of(Cell const & cell)
{
	int x = cell.X;
	int y = cell.Y;
	To_Rim(x, y);
	return(Cell(x, y));
}


bool EdgeScenery::Is_Uncovered(Cell const & cell)
{
	int x = cell.X;
	int y = cell.Y;
	if (!Map.In_Local_Radar(cell, true) && !(Map.In_Radar(cell) && To_Rim(x, y))) {
		return(false);
	}
	return(Session.ObiWan || Map[Cell(x, y)].IsMapped);
}
