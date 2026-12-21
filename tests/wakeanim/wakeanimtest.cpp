/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #352 (moving and idle wake animations).

#include "wakeanim.h"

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

void Test_Wake_Rules(void)
{
	// Effective rate sanitization.
	Check(WakeAnim::Effective_Rate(1) == 1, "rate 1 kept");
	Check(WakeAnim::Effective_Rate(4) == 4, "rate 4 kept");
	Check(WakeAnim::Effective_Rate(0) == 10, "rate 0 falls back to 10");
	Check(WakeAnim::Effective_Rate(-7) == 10, "negative rate falls back to 10");

	// Moving wake.
	Check(WakeAnim::Should_Spawn_Moving_Wake(true, 0, 10, false, true, false, false, true), "frame 0 spawns default wake");
	Check(!WakeAnim::Should_Spawn_Moving_Wake(true, 5, 10, false, true, false, false, true), "frame 5 skips default rate 10");
	Check(WakeAnim::Should_Spawn_Moving_Wake(true, 10, 10, false, true, false, false, true), "frame 10 spawns default wake");
	Check(WakeAnim::Should_Spawn_Moving_Wake(true, 4, 4, false, true, false, false, true), "custom rate 4 spawns at frame 4");
	Check(WakeAnim::Should_Spawn_Moving_Wake(true, 7, 1, false, true, false, false, true), "custom rate 1 spawns every frame");
	Check(WakeAnim::Should_Spawn_Moving_Wake(true, 20, 0, false, true, false, false, true), "invalid rate 0 uses fallback 10");
	Check(!WakeAnim::Should_Spawn_Moving_Wake(false, 0, 1, false, true, false, false, true), "stationary unit spawns no moving wake");
	Check(!WakeAnim::Should_Spawn_Moving_Wake(true, 0, 1, true, true, false, false, true), "unit on bridge spawns no moving wake");
	Check(!WakeAnim::Should_Spawn_Moving_Wake(true, 0, 1, false, false, false, false, true), "unit on land spawns no moving wake");
	Check(!WakeAnim::Should_Spawn_Moving_Wake(true, 0, 1, false, true, false, false, false), "null anim spawns no moving wake");
	Check(WakeAnim::Should_Spawn_Moving_Wake(true, 0, 1, false, true, true, false, true), "cloaked unit keeps moving wake when hide off");
	Check(!WakeAnim::Should_Spawn_Moving_Wake(true, 0, 1, false, true, true, true, true), "cloaked unit hides moving wake when hide on");
	Check(WakeAnim::Should_Spawn_Moving_Wake(true, 0, 1, false, true, false, true, true), "uncloaked unit spawns moving wake when hide on");

	// Idle wake.
	Check(WakeAnim::Should_Show_Idle_Wake(true, false, false, false, true, false, false, true, 0), "stationary on water shows idle wake");
	Check(!WakeAnim::Should_Show_Idle_Wake(false, false, false, false, true, false, false, true, 0), "inactive unit hides idle wake");
	Check(!WakeAnim::Should_Show_Idle_Wake(true, true, false, false, true, false, false, true, 0), "limbo unit hides idle wake");
	Check(!WakeAnim::Should_Show_Idle_Wake(true, false, true, false, true, false, false, true, 0), "moving unit hides idle wake");
	Check(!WakeAnim::Should_Show_Idle_Wake(true, false, false, true, true, false, false, true, 0), "unit on bridge hides idle wake");
	Check(!WakeAnim::Should_Show_Idle_Wake(true, false, false, false, false, false, false, true, 0), "unit on land hides idle wake");
	Check(!WakeAnim::Should_Show_Idle_Wake(true, false, false, false, true, false, false, true, 12), "airborne unit hides idle wake");
	Check(!WakeAnim::Should_Show_Idle_Wake(true, false, false, false, true, false, false, false, 0), "null idle anim hides idle wake");
	Check(WakeAnim::Should_Show_Idle_Wake(true, false, false, false, true, true, false, true, 0), "cloaked unit keeps idle wake when hide off");
	Check(!WakeAnim::Should_Show_Idle_Wake(true, false, false, false, true, true, true, true, 0), "cloaked unit hides idle wake when hide on");
}

void Test_Source_Contracts(void)
{
	std::string const ut = Read_File("code/unittype.cpp");
	std::string const resolver = Slice_Function(ut, "static AnimTypeClass const * Resolve_Anim_By_Name", "UnitTypeClass::UnitTypeClass");
	std::string const crc = Slice_Function(ut, "void UnitTypeClass::Compute_CRC", "int UnitTypeClass::Fetch_Heap_ID");
	std::string const ser = Slice_Function(ut, "void UnitTypeClass::Serialize", "void UnitTypeClass::Post_Load");
	Check(resolver.find("AnimTypeClass::From_Name") != std::string::npos
		&& resolver.find("Find_Or_Make") == std::string::npos
		&& ut.find("\"WakeAnim\"") != std::string::npos
		&& ut.find("\"WakeAnimRate\"") != std::string::npos
		&& ut.find("\"IdleWakeAnim\"") != std::string::npos
		&& ut.find("\"HideWakeWhenCloaked\"") != std::string::npos
		&& crc.find("WakeAnim") == std::string::npos && crc.find("IdleWakeAnim") == std::string::npos
		&& ser.find("WakeAnim") == std::string::npos && ser.find("IdleWakeAnim") == std::string::npos,
		"unittype.cpp resolves wake anims without Find_Or_Make, CRC, or Serialize");

	std::string const rules = Read_File("code/rules.cpp");
	Check(rules.find("UnitTypes[i]->WakeAnim = nullptr;") != std::string::npos
		&& rules.find("UnitTypes[i]->IdleWakeAnim = nullptr;") != std::string::npos
		&& rules.find("UnitTypes[i]->HideWakeWhenCloaked = false;") != std::string::npos,
		"rules.cpp resets wake animation fields in Restore_Local_Presentation");

	std::string const drive = Read_File("code/drive.cpp");
	Check(drive.find("WakeAnim::Should_Spawn_Moving_Wake(") != std::string::npos,
		"drive.cpp routes moving wake spawning through WakeAnim");

	std::string const unit = Read_File("code/unit.cpp");
	std::string const dtor = Slice_Function(unit, "UnitClass::~UnitClass(void)", "void UnitClass::Init");
	std::string const limbo = Slice_Function(unit, "bool UnitClass::Limbo(void)", "UnitClass::Mission_Guard_Area");
	std::string const detach = Slice_Function(unit, "void UnitClass::Detach(", "void UnitClass::Record_The_Kill");
	std::string const ai = Slice_Function(unit, "void UnitClass::AI(void)", "void UnitClass::Draw_It");
	std::string const unit_ser = Slice_Function(unit, "void UnitClass::Serialize", "void UnitClass::Post_Load");
	Check(ai.find("WakeAnim::Should_Show_Idle_Wake(") != std::string::npos
		&& ai.find("existing->xObject == this && existing->Class == Class->IdleWakeAnim") != std::string::npos
		&& dtor.find("IdleWake") != std::string::npos
		&& limbo.find("IdleWake") != std::string::npos
		&& detach.find("if (IdleWake == target)") != std::string::npos
		&& unit_ser.find("IdleWake") == std::string::npos,
		"unit.cpp adopts existing idle wakes, cleans up on dtor/Limbo/Detach, and skips Serialize");
}

}

int main(void)
{
	Test_Wake_Rules();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
