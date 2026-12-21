/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #425 (VoxelAnimType StopSound=).

#include "vanimsound.h"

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

std::string Extract_Function_Body(std::string const & source, std::string const & signature)
{
	std::size_t const start = source.find(signature);
	if (start == std::string::npos) {
		return {};
	}
	std::size_t const open = source.find('{', start);
	if (open == std::string::npos) {
		return {};
	}
	int depth = 0;
	for (std::size_t i = open; i < source.size(); ++i) {
		if (source[i] == '{') {
			++depth;
		} else if (source[i] == '}') {
			--depth;
			if (depth == 0) {
				return source.substr(open, i - open + 1);
			}
		}
	}
	return {};
}

struct VoxelAnimSim {
	bool HasType = true;
	bool IsActive = true;
	bool IsInLimbo = false;
	bool GameActive = true;
	bool ScenarioInit = false;
	VocType ExpireSound = VOC_NONE;
	VocType StopSound = VOC_METEOR1;
	int ExpirePlays = 0;
	int StopPlays = 0;
	VocType LastStopSound = VOC_NONE;

	void Delete_Me(void)
	{
		VoxelAnimSound::RemovalState const state{
			HasType,
			IsActive,
			IsInLimbo,
			GameActive,
			ScenarioInit,
			HasType ? StopSound : VOC_NONE
		};
		if (VoxelAnimSound::Should_Play_Stop_Sound(state)) {
			LastStopSound = StopSound;
			StopPlays++;
		}
		IsInLimbo = true;
		IsActive = false;
	}

	void Expire(bool over_water, bool above_bridge)
	{
		if (!over_water || above_bridge) {
			if (ExpireSound != VOC_NONE) {
				ExpirePlays++;
			}
		}
		Delete_Me();
	}

	void Explicit_Kill(void)
	{
		Delete_Me();
	}

	void Init_Clear_Destroy(void)
	{
		// Init_Clear calls delete directly and skips Delete_Me().
		IsInLimbo = true;
		IsActive = false;
	}
};

void Test_Guard_Predicate(void)
{
	VoxelAnimSound::RemovalState const valid{
		.HasType = true,
		.IsActive = true,
		.IsInLimbo = false,
		.GameActive = true,
		.ScenarioInit = false,
		.StopSound = VOC_METHIT1
	};
	Check(VoxelAnimSound::Should_Play_Stop_Sound(valid),
		"active unlimboed voxel anim with StopSound plays");

	{
		auto s = valid;
		s.StopSound = VOC_NONE;
		Check(!VoxelAnimSound::Should_Play_Stop_Sound(s),
			"omitted StopSound (VOC_NONE) is silent");
	}
	{
		auto s = valid;
		s.IsInLimbo = true;
		Check(!VoxelAnimSound::Should_Play_Stop_Sound(s),
			"failed creation or limboed voxel anim is silent");
	}
	{
		auto s = valid;
		s.HasType = false;
		Check(!VoxelAnimSound::Should_Play_Stop_Sound(s),
			"null Class pointer is silent");
	}
	{
		auto s = valid;
		s.IsActive = false;
		Check(!VoxelAnimSound::Should_Play_Stop_Sound(s),
			"inactive voxel anim is silent");
	}
	{
		auto s = valid;
		s.ScenarioInit = true;
		Check(!VoxelAnimSound::Should_Play_Stop_Sound(s),
			"ScenarioInit / load path is silent");
	}
	{
		auto s = valid;
		s.GameActive = false;
		Check(!VoxelAnimSound::Should_Play_Stop_Sound(s),
			"GameActive false teardown path is silent");
	}
}

void Test_Removal_Lifecycles(void)
{
	// Repeated Delete_Me plays once.
	{
		VoxelAnimSim anim;
		anim.Delete_Me();
		anim.Delete_Me();
		Check(anim.StopPlays == 1 && anim.LastStopSound == VOC_METEOR1,
			"repeated Delete_Me plays StopSound exactly once");
	}

	// Normal expiry over land/bridge plays both ExpireSound and StopSound once.
	{
		VoxelAnimSim land;
		land.ExpireSound = VOC_METHIT1;
		land.Expire(false, false);
		Check(land.ExpirePlays == 1 && land.StopPlays == 1,
			"expiry over land plays ExpireSound and StopSound once each");

		VoxelAnimSim bridge;
		bridge.ExpireSound = VOC_METHIT1;
		bridge.Expire(true, true);
		Check(bridge.ExpirePlays == 1 && bridge.StopPlays == 1,
			"expiry above bridge plays ExpireSound and StopSound once each");
	}

	// Expiry over water skips ExpireSound and plays StopSound once.
	{
		VoxelAnimSim water;
		water.ExpireSound = VOC_METHIT1;
		water.Expire(true, false);
		Check(water.ExpirePlays == 0 && water.StopPlays == 1,
			"expiry over water skips ExpireSound and plays StopSound once");
	}

	// Explicit IsToDie skips ExpireSound and plays StopSound once.
	{
		VoxelAnimSim killed;
		killed.ExpireSound = VOC_METHIT1;
		killed.Explicit_Kill();
		Check(killed.ExpirePlays == 0 && killed.StopPlays == 1,
			"explicit removal skips ExpireSound and plays StopSound once");
	}

	// Init_Clear destroys directly without Delete_Me.
	{
		VoxelAnimSim cleared;
		cleared.Init_Clear_Destroy();
		Check(cleared.StopPlays == 0 && cleared.ExpirePlays == 0,
			"Init_Clear teardown remains silent");
	}
}

void Test_Source_Contracts(void)
{
	std::string const vanim_cpp = Read_File("code/vanim.cpp");
	std::string const vanimtype_cpp = Read_File("code/vanimtype.cpp");
	Check(!vanim_cpp.empty() && !vanimtype_cpp.empty(),
		"vanim.cpp and vanimtype.cpp are readable");

	std::string const delete_body = Extract_Function_Body(vanim_cpp, "void VoxelAnimClass::Delete_Me(");
	std::size_t const guard_pos = delete_body.find("VoxelAnimSound::Should_Play_Stop_Sound");
	std::size_t const base_pos = delete_body.find("BASECLASS::Delete_Me()");
	Check(guard_pos != std::string::npos && base_pos != std::string::npos && guard_pos < base_pos,
		"VoxelAnimClass::Delete_Me guards StopSound before BASECLASS::Delete_Me()");

	std::string const clear_body = Extract_Function_Body(vanim_cpp, "void VoxelAnimClass::Init_Clear(");
	Check(clear_body.find("delete VoxelAnims[0]") != std::string::npos
		&& clear_body.find("Delete_Me") == std::string::npos,
		"VoxelAnimClass::Init_Clear deletes directly without Delete_Me");

	std::string const crc_body = Extract_Function_Body(vanimtype_cpp, "void VoxelAnimTypeClass::Compute_CRC(");
	std::string const ser_body = Extract_Function_Body(vanimtype_cpp, "void VoxelAnimTypeClass::Serialize(");
	Check(!crc_body.empty() && crc_body.find("StopSound") == std::string::npos,
		"VoxelAnimTypeClass::Compute_CRC excludes local StopSound");
	Check(!ser_body.empty() && ser_body.find("StopSound") == std::string::npos,
		"VoxelAnimTypeClass::Serialize leaves saved layout unchanged");
}

}

int main(void)
{
	Test_Guard_Predicate();
	Test_Removal_Lifecycles();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
