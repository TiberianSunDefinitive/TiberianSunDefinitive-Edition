/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #353 (IdleRate, StartIdleFrame and IdleFrames).

#include "unitidle.h"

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

void Test_Should_Advance(void)
{
	Check(!UnitIdle::Should_Advance(0, false, 0u), "idle_rate=0 disables advancement");
	Check(!UnitIdle::Should_Advance(-3, false, 0u), "negative idle_rate disables advancement");
	Check(!UnitIdle::Should_Advance(4, true, 8u), "moving unit pauses idle advancement");
	Check(!UnitIdle::Should_Advance(4, false, 5u), "stationary unit waits for interval");
	Check(UnitIdle::Should_Advance(4, false, 8u), "stationary unit advances on interval multiple");
}

void Test_Select_Frame(void)
{
	Check(UnitIdle::Select_Frame(-1, 0, 10, 6, 2, 7u, 100) == 23,
		"unset idle range falls back to StartWalkFrame and WalkFrames");
	Check(UnitIdle::Select_Frame(40, 4, 10, 6, 3, 5u, 100) == 53,
		"custom idle range cycles within facing slice");
	Check(UnitIdle::Select_Frame(40, 0, 10, 0, 0, 1u, 100) == -1,
		"zero IdleFrames and WalkFrames returns -1 safely");
	Check(UnitIdle::Select_Frame(40, 4, 10, 6, -1, 0u, 100) == -1,
		"negative facing returns -1 safely");
	Check(UnitIdle::Select_Frame(-1, 4, -1, 6, 0, 0u, 100) == -1,
		"negative resolved start frame returns -1 safely");
	Check(UnitIdle::Select_Frame(90, 4, 0, 4, 2, 0u, 96) == -1,
		"out-of-bounds candidate returns -1 safely");
	Check(UnitIdle::Select_Frame(0, 4, 0, 4, 0, 3u, 0) == 3,
		"unknown shape count (0) skips upper-bound rejection");
}

void Test_Source_Contracts(void)
{
	std::string const techtype = Read_File("code/techtype.cpp");
	std::size_t const rules_pos = techtype.find("IdleRate = ini.Get_Int(Name(), \"IdleRate\", IdleRate);");
	std::size_t const art_pos = techtype.find("IdleRate = ArtINI.Get_Int(Graphic_Name(), \"IdleRate\", IdleRate);");
	std::string const tech_crc = Slice_Function(techtype, "void TechnoTypeClass::Compute_CRC", "void TechnoTypeClass::Serialize");
	std::string const tech_ser = Slice_Function(techtype, "void TechnoTypeClass::Serialize", "HRESULT STDMETHODCALLTYPE TechnoTypeClass::GetClassID");
	Check(rules_pos != std::string::npos && art_pos != std::string::npos && art_pos > rules_pos
		&& tech_crc.find("IdleRate") == std::string::npos
		&& tech_ser.find("IdleRate") == std::string::npos,
		"techtype.cpp reads IdleRate from RULES then ArtINI without CRC/Serialize");

	std::string const unittype = Read_File("code/unittype.cpp");
	std::string const unit_crc = Slice_Function(unittype, "void UnitTypeClass::Compute_CRC", "void UnitTypeClass::Serialize");
	std::string const unit_ser = Slice_Function(unittype, "void UnitTypeClass::Serialize", "UnitTypeClass * UnitTypeClass::Find_Or_Make");
	Check(unittype.find("StartIdleFrame = ArtINI.Get_Int(Graphic_Name(), \"StartIdleFrame\", StartIdleFrame);") != std::string::npos
		&& unittype.find("IdleFrames = ArtINI.Get_Int(Graphic_Name(), \"IdleFrames\", IdleFrames);") != std::string::npos
		&& unittype.find("BASECLASS::Read_Local_Idle_Art(art_ini);") != std::string::npos
		&& unit_crc.find("StartIdleFrame") == std::string::npos && unit_crc.find("IdleFrames") == std::string::npos
		&& unit_ser.find("StartIdleFrame") == std::string::npos && unit_ser.find("IdleFrames") == std::string::npos,
		"unittype.cpp reads StartIdleFrame/IdleFrames and chains IdleRate without CRC/Serialize");

	std::string const foot = Read_File("code/foot.cpp");
	std::string const foot_ser = Slice_Function(foot, "void FootClass::Serialize", "void FootClass::Compute_CRC");
	std::string const foot_crc = Slice_Function(foot, "void FootClass::Compute_CRC", "bool FootClass::Can_Player_Move");
	Check(foot.find("UnitIdle::Should_Advance(TClass->IdleRate") != std::string::npos
		&& foot.find("IdleFrameCounter++;") != std::string::npos
		&& foot_ser.find("IdleFrameCounter") == std::string::npos
		&& foot_crc.find("IdleFrameCounter") == std::string::npos,
		"foot.cpp advances IdleFrameCounter locally without CRC/Serialize");

	std::string const unit = Read_File("code/unit.cpp");
	std::string const draw_shape = Slice_Function(unit, "void UnitClass::Unit_Draw_Shape", "void UnitClass::Draw_It");
	std::size_t const firing_pos = draw_shape.find("if (FiringSyncDelay >= 0)");
	std::size_t const death_pos = draw_shape.find("if (DeathCounter >= 0)");
	std::size_t const idle_pos = draw_shape.find("} else if (Class->IdleRate > 0)");
	std::string const draw_voxel = Slice_Function(unit, "void UnitClass::Unit_Draw_Voxel", "DirType UnitClass::Sprite_Barrel_Pitch");
	Check(!draw_shape.empty() && !draw_voxel.empty()
		&& firing_pos != std::string::npos && death_pos != std::string::npos && idle_pos != std::string::npos
		&& firing_pos < idle_pos && death_pos < idle_pos
		&& draw_voxel.find("IdleRate") == std::string::npos && draw_voxel.find("IdleFrameCounter") == std::string::npos,
		"unit.cpp keeps firing/death priority ahead of IdleRate and leaves Unit_Draw_Voxel alone");

	std::string const rules = Read_File("code/rules.cpp");
	Check(rules.find("list[i]->Read_Local_Idle_Rules(ini);") != std::string::npos
		&& rules.find("list[i]->Read_Local_Idle_Art(ArtINI);") != std::string::npos,
		"rules.cpp restores IdleRate rules then ArtINI");
}

}

int main(void)
{
	Test_Should_Advance();
	Test_Select_Frame();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
