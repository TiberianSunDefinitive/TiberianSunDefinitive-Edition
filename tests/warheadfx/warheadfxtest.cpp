/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #348 (CombatLightSize) and #349 (ShakeX/Y warhead keys).

#include "conquer.h"
#include "warheadfx.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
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
	std::string raw((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	std::string lf;
	lf.reserve(raw.size());
	for (char c : raw) {
		if (c != '\r') {
			lf.push_back(c);
		}
	}
	return lf;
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

void Test_Sanitize_Light_Size(void)
{
	double const nan = std::numeric_limits<double>::quiet_NaN();
	double const inf = std::numeric_limits<double>::infinity();
	Check(WarheadFX::Sanitize_Light_Size(-0.5) == 0.0, "negative CombatLightSize sanitizes to 0");
	Check(WarheadFX::Sanitize_Light_Size(0.0) == 0.0, "zero CombatLightSize stays 0");
	Check(WarheadFX::Sanitize_Light_Size(nan) == 0.0, "NaN CombatLightSize sanitizes to 0");
	Check(WarheadFX::Sanitize_Light_Size(inf) == 0.0, "+Inf CombatLightSize sanitizes to 0");
	Check(WarheadFX::Sanitize_Light_Size(0.5) == 0.5, "0.5 CombatLightSize passes through");
	Check(WarheadFX::Sanitize_Light_Size(1.0) == 1.0, "1.0 CombatLightSize passes through");
	Check(WarheadFX::Sanitize_Light_Size(2.5) == 1.0, "CombatLightSize above 1 clamps to 1");
}

void Test_Flash_Size(void)
{
	double const nan = std::numeric_limits<double>::quiet_NaN();
	Check(WarheadFX::Flash_Size(10, 0.0) == 21, "legacy flash clamps small damage up to 21");
	Check(WarheadFX::Flash_Size(200, 0.0) == 50, "legacy flash computes damage / 4 inside range");
	Check(WarheadFX::Flash_Size(500, 0.0) == 63, "legacy flash clamps large damage to 63");
	Check(WarheadFX::Flash_Size(100, -1.0) == 25, "negative CombatLightSize keeps legacy formula");
	Check(WarheadFX::Flash_Size(100, nan) == 25, "NaN CombatLightSize keeps legacy formula");

	Check(WarheadFX::Flash_Size(500, 0.001) == 0, "tiny positive CombatLightSize rounds to 0 without floor of 21");
	Check(WarheadFX::Flash_Size(500, 0.01) == 1, "small positive CombatLightSize (0.01) gives 1 without floor of 21");
	Check(WarheadFX::Flash_Size(10, 0.5) == 32, "half-scale CombatLightSize gives 32");
	Check(WarheadFX::Flash_Size(10, 1.0) == 63, "full CombatLightSize gives 63");
	Check(WarheadFX::Flash_Size(10, 2.5) == 63, "CombatLightSize above 1 clamps to 63");
}

void Test_Screen_Shake(void)
{
	Check(!WarheadFX::Has_Screen_Shake(0, 0, 0, 0), "all-zero shake bounds are inactive");
	Check(WarheadFX::Has_Screen_Shake(4, 0, 0, 0), "single-axis X shake is active");
	Check(WarheadFX::Has_Screen_Shake(0, 0, -5, 0), "negative single-axis Y shake is active");
	Check(WarheadFX::Has_Screen_Shake(8, -2, 0, 0), "reversed X shake range is active");

	int rng_calls = 0;
	auto fake_rng = [&rng_calls](int lo, int hi) -> int {
		rng_calls++;
		return (rng_calls & 1) ? hi : lo;
	};

	DestructionShake::State state{};
	DestructionShake::Trigger(state, 1, true, 10, -4, 0, 0, true, 100u, fake_rng);
	int dx = 0;
	int dy = 0;
	DestructionShake::Read_Offset(state, true, dx, dy);
	Check(rng_calls == 2 && dx >= -4 && dx <= 10 && dy == 0,
		"reversed X range with zero Y shakes strictly on X within [-4, 10]");

	DestructionShake::Trigger(state, 1, true, -2, 2, -12, -6, true, 110u, fake_rng);
	Check(state.MinX == -4 && state.MaxX == 10 && state.MinY == -12 && state.MaxY == 0,
		"concurrent warhead shakes widen active X/Y bounds");

	int const calls_before = rng_calls;
	DestructionShake::Trigger(state, 1, true, -8, 8, -8, 8, false, 120u, fake_rng);
	DestructionShake::Read_Offset(state, false, dx, dy);
	Check(rng_calls == calls_before && state.RemainingSteps == 0 && dx == 0 && dy == 0,
		"disabled shake skips RNG draws and clears active state");
}

void Test_Source_Contracts(void)
{
	std::string const combat = Read_File("code/combat.cpp");
	Check(combat.find("WarheadFX::Flash_Size(damage, (warhead != NULL) ? warhead->CombatLightSize : 0.0)") != std::string::npos,
		"combat.cpp routes Combat_Lighting flash size through WarheadFX::Flash_Size");

	std::string const conquer = Read_File("code/conquer.cpp");
	Check(conquer.find("void Shake_For_Warhead(WarheadTypeClass const * warhead)") != std::string::npos
		&& conquer.find("WarheadFX::Has_Screen_Shake") != std::string::npos
		&& conquer.find("DestructionShake::Trigger") != std::string::npos,
		"conquer.cpp defines Shake_For_Warhead using DestructionShake::Trigger");
	Check(conquer.find("Map.ScreenX") == std::string::npos
		&& conquer.find("Scen->RandomNumber") == std::string::npos,
		"conquer.cpp keeps screen shake free of Map.ScreenX and Scen->RandomNumber");

	std::string const bullet = Read_File("code/bullet.cpp");
	Check(bullet.find("if (Warhead != NULL) {\n\t\tShake_For_Warhead(Warhead);\n\t}") != std::string::npos,
		"bullet.cpp triggers Shake_For_Warhead unconditionally on viewport visibility");

	std::string const warhead = Read_File("code/warhead.cpp");
	std::string const crc = Slice_Function(warhead, "void WarheadTypeClass::Compute_CRC", "void WarheadTypeClass::Serialize");
	std::string const ser = Slice_Function(warhead, "void WarheadTypeClass::Serialize", "int WarheadTypeClass::Split_Damage");
	Check(!crc.empty() && !ser.empty(), "located WarheadTypeClass CRC and Serialize");
	for (char const * key : {"CombatLightSize", "ShakeXlo", "ShakeXhi", "ShakeYlo", "ShakeYhi"}) {
		Check(warhead.find(std::string("\"") + key + "\"") != std::string::npos
			&& crc.find(key) == std::string::npos
			&& ser.find(key) == std::string::npos,
			"warhead key read from INI and excluded from CRC and Serialize");
	}
	Check(warhead.find("void WarheadTypeClass::Read_Local_Presentation") != std::string::npos,
		"warhead.cpp defines Read_Local_Presentation");

	std::string const rules = Read_File("code/rules.cpp");
	Check(rules.find("Warheads[i]->Read_Local_Presentation(ini);") != std::string::npos,
		"rules.cpp restores warhead presentation keys in Restore_Local_Presentation");
}

}

int main(void)
{
	Test_Sanitize_Light_Size();
	Test_Flash_Size();
	Test_Screen_Shake();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
