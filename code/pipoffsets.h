/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "point.h"
#include "rtti.hh"

namespace PipOffsets {

inline constexpr Point2D HD_GROUP_TEXT_DELTA(3, 5);

struct Values
{
	Point2D UnitGroupNumberOffset = Point2D(-4, -4);
	Point2D UnitWithPipGroupNumberOffset = Point2D(-4, -8);
	Point2D UnitSpecialPipOffset = Point2D(0, -8);
	Point2D UnitVeterancyPipOffset = Point2D(10, 6);

	Point2D InfantryGroupNumberOffset = Point2D(-4, -4);
	Point2D InfantryWithPipGroupNumberOffset = Point2D(-4, -8);
	Point2D InfantrySpecialPipOffset = Point2D(0, -8);
	Point2D InfantryVeterancyPipOffset = Point2D(5, 2);

	Point2D BuildingGroupNumberOffset = Point2D(-4, -4);
	Point2D BuildingWithPipGroupNumberOffset = Point2D(-4, -8);
	Point2D BuildingSpecialPipOffset = Point2D(0, -8);
	Point2D BuildingVeterancyPipOffset = Point2D(10, 6);

	Point2D AircraftGroupNumberOffset = Point2D(-4, -4);
	Point2D AircraftWithPipGroupNumberOffset = Point2D(-4, -8);
	Point2D AircraftSpecialPipOffset = Point2D(0, -8);
	Point2D AircraftVeterancyPipOffset = Point2D(10, 6);
};

inline constexpr Point2D Hd_Group_Text_Offset(Point2D const & base) noexcept
{
	return base + HD_GROUP_TEXT_DELTA;
}

inline constexpr Point2D Group_Number(Values const & values, RTTIType rtti, bool has_pips) noexcept
{
	switch (rtti) {
		case RTTI_INFANTRY:
		case RTTI_INFANTRYTYPE:
			return has_pips ? values.InfantryWithPipGroupNumberOffset : values.InfantryGroupNumberOffset;

		case RTTI_BUILDING:
		case RTTI_BUILDINGTYPE:
			return has_pips ? values.BuildingWithPipGroupNumberOffset : values.BuildingGroupNumberOffset;

		case RTTI_AIRCRAFT:
		case RTTI_AIRCRAFTTYPE:
			return has_pips ? values.AircraftWithPipGroupNumberOffset : values.AircraftGroupNumberOffset;

		default:
			return has_pips ? values.UnitWithPipGroupNumberOffset : values.UnitGroupNumberOffset;
	}
}

inline constexpr Point2D Special_Pip(Values const & values, RTTIType rtti) noexcept
{
	switch (rtti) {
		case RTTI_INFANTRY:
		case RTTI_INFANTRYTYPE:
			return values.InfantrySpecialPipOffset;

		case RTTI_BUILDING:
		case RTTI_BUILDINGTYPE:
			return values.BuildingSpecialPipOffset;

		case RTTI_AIRCRAFT:
		case RTTI_AIRCRAFTTYPE:
			return values.AircraftSpecialPipOffset;

		default:
			return values.UnitSpecialPipOffset;
	}
}

inline constexpr Point2D Veterancy_Pip(Values const & values, RTTIType rtti) noexcept
{
	switch (rtti) {
		case RTTI_INFANTRY:
		case RTTI_INFANTRYTYPE:
			return values.InfantryVeterancyPipOffset;

		case RTTI_BUILDING:
		case RTTI_BUILDINGTYPE:
			return values.BuildingVeterancyPipOffset;

		case RTTI_AIRCRAFT:
		case RTTI_AIRCRAFTTYPE:
			return values.AircraftVeterancyPipOffset;

		default:
			return values.UnitVeterancyPipOffset;
	}
}

}
