/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #554 (WeaponType SingleBurstReport=).

#include "burstsound.h"

#include <array>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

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

// Mirrors TechnoClass::Fire_At burst update ordering before Sound_Effect().
std::vector<bool> Simulate_Fire_Loop(bool single_burst_report, int weapon_burst, int & burst_index, int shots)
{
	std::vector<bool> played;
	played.reserve(static_cast<std::size_t>(shots));
	for (int s = 0; s < shots; ++s) {
		int const pre = burst_index;
		burst_index++;
		if (weapon_burst > 0) {
			burst_index %= weapon_burst;
		}
		played.push_back(BurstSound::Should_Play_Report(single_burst_report, weapon_burst, pre, false));
	}
	return played;
}

void Test_Omitted_Default(void)
{
	bool all_true = true;
	for (int burst : {1, 2, 3, 5}) {
		int idx = 0;
		for (bool p : Simulate_Fire_Loop(false, burst, idx, burst * 2)) {
			all_true = all_true && p;
		}
	}
	Check(all_true, "default SingleBurstReport=no plays Report on every burst shot");
}

void Test_Opted_In_Bursts(void)
{
	// Burst=3 across 2 full bursts (6 shots): plays on shots 0 and 3 only.
	{
		int idx = 0;
		std::vector<bool> const got = Simulate_Fire_Loop(true, 3, idx, 6);
		std::vector<bool> const want{true, false, false, true, false, false};
		Check(got == want, "Burst=3 plays Report only on first shot of each burst");
	}

	// Burst=2 across 2 full bursts (4 shots).
	{
		int idx = 0;
		std::vector<bool> const got = Simulate_Fire_Loop(true, 2, idx, 4);
		std::vector<bool> const want{true, false, true, false};
		Check(got == want, "Burst=2 plays Report only on first shot of each burst");
	}

	// Burst=1 and degenerate Burst=0 always play even with non-zero leftover index.
	Check(BurstSound::Should_Play_Report(true, 1, 0, false)
		&& BurstSound::Should_Play_Report(true, 1, 1, false)
		&& BurstSound::Should_Play_Report(true, 1, 2, false),
		"Burst=1 always plays even with non-zero BurstIndex");
	Check(BurstSound::Should_Play_Report(true, 0, 2, false),
		"degenerate Burst=0 always plays");

	// Mid-burst target loss without reset finishes partial burst before replaying.
	{
		int idx = 1;
		std::vector<bool> const got = Simulate_Fire_Loop(true, 3, idx, 3);
		std::vector<bool> const want{false, false, true};
		Check(got == want, "resumed partial burst stays silent until next burst");
	}

	// Mid-burst target loss with reset plays immediately on next shot.
	{
		int idx = 1;
		idx = 0;
		std::vector<bool> const got = Simulate_Fire_Loop(true, 3, idx, 2);
		std::vector<bool> const want{true, false};
		Check(got == want, "reset burst index plays immediately on next shot");
	}

	// Weapon switch from Burst=3 (BurstIndex=2) to Burst=2 wraps cleanly (2 % 2 == 0).
	Check(BurstSound::Should_Play_Report(true, 2, 2, false),
		"switching from Burst=3 (index 2) to Burst=2 plays Report");

	// Tertiary weapon slot always plays regardless of shared BurstIndex.
	Check(BurstSound::Should_Play_Report(true, 3, 1, true)
		&& BurstSound::Should_Play_Report(true, 3, 2, true),
		"tertiary weapon slot always plays Report");
}

void Test_Source_Contracts(void)
{
	std::string const techno_cpp = Read_File("code/techno.cpp");
	std::string const weapon_cpp = Read_File("code/weapon.cpp");
	Check(!techno_cpp.empty() && !weapon_cpp.empty(),
		"techno.cpp and weapon.cpp are readable");

	std::size_t const pre_pos = techno_cpp.find("int const pre_shot_burst_index = BurstIndex;");
	std::size_t const inc_pos = techno_cpp.find("BurstIndex++;", pre_pos == std::string::npos ? 0 : pre_pos);
	std::size_t const call_pos = techno_cpp.find("BurstSound::Should_Play_Report(", pre_pos == std::string::npos ? 0 : pre_pos);
	Check(pre_pos != std::string::npos && inc_pos != std::string::npos && call_pos != std::string::npos
		&& pre_pos < inc_pos && inc_pos < call_pos,
		"TechnoClass::Fire_At captures pre_shot_burst_index before BurstIndex++");

	std::string const crc_body = Extract_Function_Body(weapon_cpp, "void WeaponTypeClass::Compute_CRC(");
	std::string const ser_body = Extract_Function_Body(weapon_cpp, "void WeaponTypeClass::Serialize(");
	Check(!crc_body.empty() && crc_body.find("IsSingleBurstReport") == std::string::npos,
		"WeaponTypeClass::Compute_CRC excludes local IsSingleBurstReport");
	Check(!ser_body.empty() && ser_body.find("IsSingleBurstReport") == std::string::npos,
		"WeaponTypeClass::Serialize leaves saved layout unchanged");
}

}

int main(void)
{
	Test_Omitted_Default();
	Test_Opted_In_Bursts();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
