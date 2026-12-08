/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "conquer.h"
#include "savestamps.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_Text(char const * rel_path)
{
	std::string full = std::string(SOURCE_ROOT) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	std::ostringstream ss;
	ss << file.rdbuf();
	return(ss.str());
}

}	// namespace

int main(void)
{
	Check(SaveStamps::Wave_2000 == 0x000244u && SaveStamps::Newest >= SaveStamps::Wave_2000,
		"SaveStamps::Wave_2000 is 0x000244 and at or below Newest");

	int min_x = 12, max_x = -4;
	DestructionShake::Normalize_Bounds(min_x, max_x);
	Check(min_x == -4 && max_x == 12, "inverted shake bounds swap to min <= max");

	int min_clamp = -500, max_clamp = 500;
	DestructionShake::Normalize_Bounds(min_clamp, max_clamp);
	Check(min_clamp == -DestructionShake::MAX_ABS_OFFSET && max_clamp == DestructionShake::MAX_ABS_OFFSET,
		"extreme shake bounds clamp cleanly");

	int rng_calls = 0;
	auto fake_rng = [&rng_calls](int lo, int hi) -> int {
		rng_calls++;
		return((rng_calls & 1) ? hi : lo);
	};

	DestructionShake::State state;
	DestructionShake::Trigger(state, 3, false, -8, 8, -8, 8, true, 100u, fake_rng);
	Check(state.RemainingSteps == 0 && rng_calls == 0, "CanShakeScreen=no suppresses shake and RNG draws");

	DestructionShake::Trigger(state, 3, true, -8, 8, -8, 8, false, 100u, fake_rng);
	Check(state.RemainingSteps == 0 && rng_calls == 0, "disabled shake option or checksum mode suppresses RNG draws");

	DestructionShake::Trigger(state, 2, true, 10, 4, -6, -2, true, 1000u, fake_rng);
	int dx = 0, dy = 0;
	DestructionShake::Read_Offset(state, true, dx, dy);
	Check(state.RemainingSteps == 2 * DestructionShake::STEPS_PER_SHAKE
		&& dx >= 4 && dx <= 10 && dy >= -6 && dy <= -2 && rng_calls == 2,
		"trigger produces normalized bounds offset using RNG");

	int const prev_calls = rng_calls;
	DestructionShake::Step_If_Due(state, true, 1010u, fake_rng);
	Check(rng_calls == prev_calls && state.RemainingSteps == 4, "step before interval holds steady offset");

	DestructionShake::Step_If_Due(state, true, 1000u + DestructionShake::STEP_INTERVAL_MS, fake_rng);
	Check(state.RemainingSteps == 3 && rng_calls == prev_calls + 2, "step after interval rolls next offset");

	DestructionShake::Read_Offset(state, false, dx, dy);
	Check(dx == 0 && dy == 0, "Read_Offset zeroes when disallowed");

	for (int s = 0; s < 10; s++) {
		DestructionShake::Step_If_Due(state, true, 1200u + static_cast<unsigned>(s) * DestructionShake::STEP_INTERVAL_MS, fake_rng);
	}
	DestructionShake::Read_Offset(state, true, dx, dy);
	Check(state.RemainingSteps == 0 && dx == 0 && dy == 0, "shake settles cleanly to zero");

	DestructionShake::Trigger(state, 4, true, -8, 8, -8, 8, true, 5000u, fake_rng);
	state.Clear();
	DestructionShake::Read_Offset(state, true, dx, dy);
	Check(state.RemainingSteps == 0 && dx == 0 && dy == 0, "Clear stops active shake on scenario exit");

	std::string const conquer = Read_Text("code/conquer.cpp");
	std::string const gscreen = Read_Text("code/gscreen.cpp");
	std::string const building = Read_Text("code/building.cpp");
	std::string const unit = Read_Text("code/unit.cpp");
	std::string const backend = Read_Text("code/bgfxbackend.cpp");

	Check(conquer.find("NonCriticalRandomNumber") != std::string::npos
		&& conquer.find("Clear_Destruction_Shake()") != std::string::npos
		&& conquer.find("Map.ScreenX") == std::string::npos
		&& conquer.find("Scen->RandomNumber") == std::string::npos,
		"conquer.cpp drives render-only DestructionShake via NonCriticalRandomNumber");
	Check(building.find("Shake_The_Screen(shakes, Class)") != std::string::npos
		&& unit.find("Shake_The_Screen(shakes, Class)") != std::string::npos,
		"building.cpp and unit.cpp pass Class to Shake_The_Screen");
	Check(gscreen.find("Backend_Set_World_Shake") != std::string::npos
		&& gscreen.find("Clear_Destruction_Shake()") != std::string::npos,
		"gscreen.cpp forwards shake to backend and clears on Init_Clear");
	Check(backend.find("void Backend_Set_World_Shake(int shake_x, int shake_y)") != std::string::npos
		&& backend.find("_WorldX + _WorldShakeX") != std::string::npos,
		"bgfxbackend.cpp offsets world view by shake while keeping unshaken viewport scissor");

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
