/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "roadsignals.h"

#include "_map.h"
#include "cell.h"
#include "globals.h"
#include "halfcliff.h"
#include "isotype.h"
#include "map.h"
#include "railtraffic.h"
#include "renderinterp.h"
#include "scenario.h"
#include "terrain.h"
#include "terrtype.h"

#include <cmath>

namespace {

	constexpr int FIRST_MEETING = 6;	// Pieces 6 to 10 of a road set are those where three or four arms meet.
	constexpr int LAST_MEETING = 10;
	constexpr int FIRST_ZEBRA = 4;		// Pieces 4 and 5 of a crosswalk set are the zebras between junctions, along x and along y.
	constexpr int PAVED_MEETING = 2;


	bool Is_Tokyo_Green_Wave(void)
	{
		return Scen != nullptr && Scen->Theater == THEATER_TOKYO;
	}


	TrafficSignal::Site Site_At(int x, int y)
	{
		Cell const at(x, y);
		if (!Map.In_Radar(at)) {
			return TrafficSignal::Site();
		}
		CellClass const & cell = Map[at];
		int width = 0;
		int height = 0;
		int const set = IsometricTileTypeClass::Further_Set(cell.ITType);
		if (set >= 0) {
			int const piece = static_cast<int>(cell.ITType) - HalfCliff::FURTHER_SETS[set].FirstTile;
			if (set == HalfCliff::FURTHER_WIDE_ROADS && piece >= FIRST_MEETING && piece <= LAST_MEETING) {
				width = height = 2;
			} else if (HalfCliff::Is_Crosswalk_Set(set) && (piece == FIRST_ZEBRA || piece == FIRST_ZEBRA + 1)) {
				int const lanes = set == HalfCliff::FURTHER_WIDE_CROSSWALKS ? 2 : 1;
				width = piece == FIRST_ZEBRA ? 1 : lanes;
				height = piece == FIRST_ZEBRA ? lanes : 1;
			}
		} else if (IsometricTileTypeClass::PavedRoads != ISOTILE_INVALID && cell.ITType == IsometricTileTypeClass::PavedRoads + PAVED_MEETING) {
			width = height = 3;
		}
		if (width == 0 || cell.SubTile >= width * height) {
			return TrafficSignal::Site();
		}
		return { x - cell.SubTile % width, y - cell.SubTile / width, width, height };
	}


	TrafficSignal::Pole Pole_At(int x, int y)
	{
		Cell const at(x, y);
		if (!Map.In_Radar(at)) {
			return TrafficSignal::Pole();
		}
		for (ObjectClass const * object = Map[at].Cell_Terrain(); object != nullptr; object = object->Next) {
			if (object->RTTI != RTTI_TERRAIN) {
				continue;
			}
			TerrainTypeClass const * const type = static_cast<TerrainClass const *>(object)->Class;
			if (type != nullptr && type->Has_Traffic_Signal()) {
				return { type->TrafficSignalMode, type->Name() };
			}
		}
		return TrafficSignal::Pole();
	}

} // namespace


std::int64_t RoadSignals::Shown_Tick(void)
{
	return static_cast<std::int64_t>(std::floor(static_cast<double>(Frame) - RenderInterp::Behind()));
}


bool RoadSignals::Pole_Frame(TerrainTypeClass const & type, Cell const & at, std::int64_t tick, int & frame)
{
	if (type.TrafficSignalMode == TrafficSignal::Mode::RAIL_BLOCK) {
		frame = TrafficSignal::Rail_Block_Frame(RailTraffic::Query_Block_Aspect_At(at), 3);
		return true;
	}
	TrafficSignal::Pole const pole = { type.TrafficSignalMode, type.Name() };
	TrafficSignal::Site const site = TrafficSignal::Site_Of_Pole(pole, at.X, at.Y, Site_At);
	if (!site.Is_Any()) {
		return false;
	}
	bool const tokyo_wave = Is_Tokyo_Green_Wave();
	frame = TrafficSignal::Is_Walk_Mode(pole.Kind) ? TrafficSignal::Walk_Signal(site.X, site.Y, tick, tokyo_wave).Frame
		: TrafficSignal::Cross_Signal(site.X, site.Y,
			pole.Kind == TrafficSignal::Mode::CYCLE_EW ? TrafficSignal::Axis::ALONG_X : TrafficSignal::Axis::ALONG_Y, tick, tokyo_wave).Frame;
	return true;
}


bool RoadSignals::Car_Must_Wait(Cell const & at, int dx, int dy, std::int64_t tick)
{
	return TrafficSignal::Car_Must_Wait(at.X, at.Y, dx, dy, tick, Site_At, Pole_At, Is_Tokyo_Green_Wave());
}


bool RoadSignals::Walker_Must_Wait(int x, int y, int dx, int dy, int ticks_per_cell, std::int64_t tick, int speed)
{
	return TrafficSignal::Walker_Must_Wait(x, y, dx, dy, ticks_per_cell, tick, Site_At, Pole_At, speed, Is_Tokyo_Green_Wave());
}


bool RoadSignals::Has_Stop_Sign(Cell const & at, int dx, int dy)
{
	if ((dx == 0) == (dy == 0)) {
		return false;
	}
	// Driver's left curb in isometric Tokyo LHT is (dy, -dx).
	Cell const curb(static_cast<short>(at.X + dy), static_cast<short>(at.Y - dx));
	if (!Map.In_Radar(curb)) {
		return false;
	}
	for (ObjectClass const * object = Map[curb].Cell_Terrain(); object != nullptr; object = object->Next) {
		if (object->RTTI != RTTI_TERRAIN) {
			continue;
		}
		TerrainTypeClass const * const type = static_cast<TerrainClass const *>(object)->Class;
		if (type != nullptr && TrafficSignal::Stop_Sign_Matches_Approach(type->Name(), dx, dy)) {
			return true;
		}
	}
	return false;
}
