/*
 * The two kinds of railway in Tokyo (groundrail.h).
 */

#include "always.h"

#include "groundrail.h"

#include "_map.h"
#include "cell.h"
#include "elevrail.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "map.h"
#include "overtype.h"
#include "scenario.h"
#include "shapeset.h"

#include <unordered_set>
#include <vector>

namespace {

	enum { FRAME_CROSSING_Y = 26, FRAME_CROSSING_X = 27 };		// The first twelve frames are the twelve pieces, these the level crossings.

	OverlayType _TwoRails = OVERLAY_NONE;
	std::unordered_set<int> _Monorail;


	int Key(Cell const & at)
	{
		return((int(at.Y) << 16) | (int(at.X) & 0xFFFF));
	}


	bool Is_Road(int x, int y)
	{
		Cell const at(x, y);
		return(Map.Is_Valid(at) && (Map[at].Land_Type() == LAND_ROAD || Map[at].Is_Tile_Narrow_Road()));
	}
}


void GroundRail::Read_Map(void)
{
	_TwoRails = OVERLAY_NONE;
	_Monorail.clear();
	if (Scen == NULL || Scen->Theater != THEATER_TOKYO) {
		return;
	}
	_TwoRails = OverlayTypeClass::From_Name("JPRAIL");
	if (_TwoRails == OVERLAY_NONE) {
		return;
	}

	std::vector<Cell> open;
	Map.For_Each_Cell([&open](CellClass const & cell) {
		if ((ElevRail::Is_Elevated_Ramp(cell.Overlay) && ElevRail::Ramp_Step(cell.OverlayData) == 0)
			|| HalfCliff::Is_ElevRail_Tunnel(IsometricTileTypeClass::Further_Set(cell.ITType))) {
			open.push_back(cell.CellID);
		}
	});
	while (!open.empty()) {
		Cell const at = open.back();
		open.pop_back();
		for (int y = at.Y - 1; y <= at.Y + 1; y++) {
			for (int x = at.X - 1; x <= at.X + 1; x++) {
				Cell const next(x, y);
				if (Map.Is_Valid(next) && Map[next].Land_Type() == LAND_RAILROAD && !ElevRail::Is_Elevated_Rail(Map[next].Overlay)
					&& _Monorail.insert(Key(next)).second) {
					open.push_back(next);
				}
			}
		}
	}
}


bool GroundRail::Look(CellClass const & cell, ShapeSet const * & shape, int & frame)
{
	if (_TwoRails == OVERLAY_NONE || cell.Overlay < OVERLAY_TRAIN_01 || cell.Overlay > OVERLAY_TRAIN_12 || Scen == NULL || Scen->Theater != THEATER_TOKYO
		|| _TwoRails >= OverlayTypes.Count() || _Monorail.count(Key(cell.CellID)) != 0) {
		return(false);
	}
	ShapeSet const * const rails = (ShapeSet const *)OverlayTypes[_TwoRails]->Get_Image_Data();
	if (rails == NULL || rails->Get_Count() <= FRAME_CROSSING_X) {
		return(false);
	}

	int const x = cell.CellID.X;
	int const y = cell.CellID.Y;
	shape = rails;
	frame = int(cell.Overlay) - int(OVERLAY_TRAIN_01);
	if (cell.Overlay == OVERLAY_TRAIN_03 && Is_Road(x - 1, y) && Is_Road(x + 1, y)) {
		frame = FRAME_CROSSING_Y;
	} else if (cell.Overlay == OVERLAY_TRAIN_04 && Is_Road(x, y - 1) && Is_Road(x, y + 1)) {
		frame = FRAME_CROSSING_X;
	}
	return(true);
}
