/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #470 (UI.INI [Pips] offsets).

#include "pipoffsets.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_File(char const * relative_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + relative_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		return {};
	}
	return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

void Test_Defaults(void)
{
	PipOffsets::Values const v{};

	for (RTTIType rtti : {RTTI_UNIT, RTTI_INFANTRY, RTTI_BUILDING, RTTI_AIRCRAFT,
		RTTI_UNITTYPE, RTTI_INFANTRYTYPE, RTTI_BUILDINGTYPE, RTTI_AIRCRAFTTYPE, RTTI_NONE}) {
		Check(PipOffsets::Group_Number(v, rtti, false) == Point2D(-4, -4),
			"default group number offset without pips is (-4, -4)");
		Check(PipOffsets::Group_Number(v, rtti, true) == Point2D(-4, -8),
			"default group number offset with pips is (-4, -8)");
		Check(PipOffsets::Special_Pip(v, rtti) == Point2D(0, -8),
			"default special pip offset is (0, -8)");
	}

	Check(PipOffsets::Veterancy_Pip(v, RTTI_INFANTRY) == Point2D(5, 2)
		&& PipOffsets::Veterancy_Pip(v, RTTI_INFANTRYTYPE) == Point2D(5, 2),
		"default infantry veterancy offset is (5, 2)");
	Check(PipOffsets::Veterancy_Pip(v, RTTI_UNIT) == Point2D(10, 6)
		&& PipOffsets::Veterancy_Pip(v, RTTI_BUILDING) == Point2D(10, 6)
		&& PipOffsets::Veterancy_Pip(v, RTTI_AIRCRAFT) == Point2D(10, 6)
		&& PipOffsets::Veterancy_Pip(v, RTTI_NONE) == Point2D(10, 6),
		"default non-infantry veterancy offset is (10, 6)");

	Check(PipOffsets::Hd_Group_Text_Offset(Point2D(-4, -4)) == Point2D(-1, 1),
		"HD group text delta maps (-4, -4) to (-1, 1)");
	Check(PipOffsets::Hd_Group_Text_Offset(Point2D(-4, -8)) == Point2D(-1, -3),
		"HD group text delta maps (-4, -8) to (-1, -3)");
	Check(PipOffsets::Hd_Group_Text_Offset(Point2D(2, -5)) == Point2D(5, 0),
		"HD group text delta applies (3, 5) to custom offsets");
}

void Test_Overrides(void)
{
	PipOffsets::Values v{};
	v.UnitGroupNumberOffset = Point2D(1, 2);
	v.UnitWithPipGroupNumberOffset = Point2D(3, 4);
	v.UnitSpecialPipOffset = Point2D(5, 6);
	v.UnitVeterancyPipOffset = Point2D(7, 8);

	v.InfantryGroupNumberOffset = Point2D(11, 12);
	v.InfantryWithPipGroupNumberOffset = Point2D(13, 14);
	v.InfantrySpecialPipOffset = Point2D(15, 16);
	v.InfantryVeterancyPipOffset = Point2D(17, 18);

	v.BuildingGroupNumberOffset = Point2D(21, 22);
	v.BuildingWithPipGroupNumberOffset = Point2D(23, 24);
	v.BuildingSpecialPipOffset = Point2D(25, 26);
	v.BuildingVeterancyPipOffset = Point2D(27, 28);

	v.AircraftGroupNumberOffset = Point2D(31, 32);
	v.AircraftWithPipGroupNumberOffset = Point2D(33, 34);
	v.AircraftSpecialPipOffset = Point2D(35, 36);
	v.AircraftVeterancyPipOffset = Point2D(37, 38);

	Check(PipOffsets::Group_Number(v, RTTI_UNIT, false) == Point2D(1, 2)
		&& PipOffsets::Group_Number(v, RTTI_UNITTYPE, true) == Point2D(3, 4)
		&& PipOffsets::Special_Pip(v, RTTI_UNIT) == Point2D(5, 6)
		&& PipOffsets::Veterancy_Pip(v, RTTI_UNITTYPE) == Point2D(7, 8),
		"unit object and type overrides resolve separately");

	Check(PipOffsets::Group_Number(v, RTTI_INFANTRY, false) == Point2D(11, 12)
		&& PipOffsets::Group_Number(v, RTTI_INFANTRYTYPE, true) == Point2D(13, 14)
		&& PipOffsets::Special_Pip(v, RTTI_INFANTRY) == Point2D(15, 16)
		&& PipOffsets::Veterancy_Pip(v, RTTI_INFANTRYTYPE) == Point2D(17, 18),
		"infantry object and type overrides resolve separately");

	Check(PipOffsets::Group_Number(v, RTTI_BUILDING, false) == Point2D(21, 22)
		&& PipOffsets::Group_Number(v, RTTI_BUILDINGTYPE, true) == Point2D(23, 24)
		&& PipOffsets::Special_Pip(v, RTTI_BUILDING) == Point2D(25, 26)
		&& PipOffsets::Veterancy_Pip(v, RTTI_BUILDINGTYPE) == Point2D(27, 28),
		"building object and type overrides resolve separately");

	Check(PipOffsets::Group_Number(v, RTTI_AIRCRAFT, false) == Point2D(31, 32)
		&& PipOffsets::Group_Number(v, RTTI_AIRCRAFTTYPE, true) == Point2D(33, 34)
		&& PipOffsets::Special_Pip(v, RTTI_AIRCRAFT) == Point2D(35, 36)
		&& PipOffsets::Veterancy_Pip(v, RTTI_AIRCRAFTTYPE) == Point2D(37, 38),
		"aircraft object and type overrides resolve separately");

	Check(PipOffsets::Group_Number(v, RTTI_TERRAIN, false) == Point2D(1, 2)
		&& PipOffsets::Special_Pip(v, RTTI_TERRAIN) == Point2D(5, 6)
		&& PipOffsets::Veterancy_Pip(v, RTTI_TERRAIN) == Point2D(7, 8),
		"unknown RTTI falls back to unit offsets");
}

void Test_Source_Contracts(void)
{
	std::string const uicontrol = Read_File("code/uicontrol.cpp");
	Check(uicontrol.find("char const * const PIPS = \"Pips\";") != std::string::npos,
		"uicontrol.cpp defines PIPS section literal");

	char const * const keys[16] = {
		"UnitGroupNumberOffset", "UnitWithPipGroupNumberOffset", "UnitSpecialPipOffset", "UnitVeterancyPipOffset",
		"InfantryGroupNumberOffset", "InfantryWithPipGroupNumberOffset", "InfantrySpecialPipOffset", "InfantryVeterancyPipOffset",
		"BuildingGroupNumberOffset", "BuildingWithPipGroupNumberOffset", "BuildingSpecialPipOffset", "BuildingVeterancyPipOffset",
		"AircraftGroupNumberOffset", "AircraftWithPipGroupNumberOffset", "AircraftSpecialPipOffset", "AircraftVeterancyPipOffset"
	};
	bool all_from_pips = true;
	for (char const * key : keys) {
		std::string const expected = std::string("ini.Get_Point(PIPS, \"") + key + "\"";
		std::string const wrong = std::string("INGAME, \"") + key + "\"";
		if (uicontrol.find(expected) == std::string::npos || uicontrol.find(wrong) != std::string::npos) {
			all_from_pips = false;
		}
	}
	Check(all_from_pips, "uicontrol.cpp reads all 16 pip offset keys from [Pips] not [Ingame]");

	std::string const techno = Read_File("code/techno.cpp");
	Check(techno.find("UIControls.Special_Pip_Offset(RTTI)") != std::string::npos
		&& techno.find("UIControls.Veterancy_Pip_Offset(RTTI)") != std::string::npos
		&& techno.find("UIControls.Group_Number_Offset(RTTI, has_pips)") != std::string::npos
		&& techno.find("PipOffsets::Hd_Group_Text_Offset(group_offset)") != std::string::npos,
		"techno.cpp routes special, veterancy, group and HD group offsets through UIControls");
}

}

int main(void)
{
	Test_Defaults();
	Test_Overrides();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
