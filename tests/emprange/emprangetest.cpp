/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #277 (EMP ActionOutOfRange and inclusive boundary).

#include "emprange.h"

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

std::string Slice_Function(std::string const & src, char const * start_marker, char const * end_marker)
{
	std::size_t const start = src.find(start_marker);
	if (start == std::string::npos) {
		return {};
	}
	std::size_t const end = src.find(end_marker, start);
	if (end == std::string::npos) {
		return src.substr(start);
	}
	return src.substr(start, end - start);
}

void Test_Range_Boundary(void)
{
	Check(EmpRange::Is_In_Range(3, 3, 5), "inside range returns true");
	Check(EmpRange::Is_In_Range(5, 0, 5), "exact cardinal boundary returns true");
	Check(EmpRange::Is_In_Range(3, 4, 5), "exact diagonal boundary returns true");
	Check(!EmpRange::Is_In_Range(5, 1, 5), "just outside cardinal boundary returns false");
	Check(!EmpRange::Is_In_Range(4, 4, 5), "just outside diagonal boundary returns false");
	Check(EmpRange::Is_In_Range(0, 0, 0), "zero range matches same cell");
	Check(!EmpRange::Is_In_Range(1, 0, 0), "zero range rejects adjacent cell");
	Check(!EmpRange::Is_In_Range(0, 0, -1), "negative range returns false");
}

void Test_Resolve_Action(void)
{
	Check(EmpRange::Resolve_Action(true, ACTION_ION_CANNON, ACTION_SUPPORT_NO) == ACTION_ION_CANNON,
		"in-range uses configured Action");
	Check(EmpRange::Resolve_Action(false, ACTION_ION_CANNON, ACTION_SUPPORT_NO) == ACTION_SUPPORT_NO,
		"out-of-range uses configured ActionOutOfRange");
	Check(EmpRange::Resolve_Action(true, ACTION_NONE, ACTION_SUPPORT_NO) == ACTION_EMPULSE,
		"ACTION_NONE in-range falls back to ACTION_EMPULSE");
	Check(EmpRange::Resolve_Action(false, ACTION_ION_CANNON, ACTION_NONE) == ACTION_EMPULSE_RANGE,
		"ACTION_NONE out-of-range falls back to ACTION_EMPULSE_RANGE");
}

void Test_Source_Contracts(void)
{
	std::string const supr = Read_File("code/suprtype.cpp");
	std::string const crc = Slice_Function(supr, "void SuperWeaponTypeClass::Compute_CRC", "int SuperWeaponTypeClass::Fetch_Heap_ID");
	std::string const ser = Slice_Function(supr, "void SuperWeaponTypeClass::Serialize", "RTTIType SuperWeaponTypeClass::Fetch_RTTI");
	Check(supr.find("ActionOutOfRange = ini.Get_ActionType(IniName, \"ActionOutOfRange\", ActionOutOfRange);") != std::string::npos
		&& supr.find("SuperWeaponTypeClass::Can_Target_EM_Pulse") != std::string::npos
		&& supr.find("EmpRange::Is_In_Range") != std::string::npos
		&& supr.find("EmpRange::Resolve_Action") != std::string::npos
		&& crc.find("ActionOutOfRange") == std::string::npos
		&& ser.find("ActionOutOfRange") == std::string::npos,
		"suprtype.cpp wires ActionOutOfRange and Can_Target_EM_Pulse without CRC/Serialize");

	std::string const display = Read_File("code/display.cpp");
	Check(display.find("armed->Type == SUPER_EM_PULSE") != std::string::npos
		&& display.find("!armed->Can_Target_EM_Pulse(cell, object)") != std::string::npos,
		"display.cpp gates EMP firing on Can_Target_EM_Pulse");

	std::string const rules = Read_File("code/rules.cpp");
	Check(rules.find("SuperWeaponTypes[i]->Read_Local_Presentation(ini);") != std::string::npos,
		"rules.cpp restores ActionOutOfRange in Restore_Local_Presentation");
}

}

int main(void)
{
	Test_Range_Boundary();
	Test_Resolve_Action();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
