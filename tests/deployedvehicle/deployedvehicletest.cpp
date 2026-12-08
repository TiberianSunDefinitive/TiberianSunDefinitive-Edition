/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

// Deployed vehicle classification, voice seed preservation, and cameo fallback rules.

#include "deployedvehicle.h"

#include <cstdio>

namespace {

using namespace DeployedVehicle;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

void Test_Deployed_Vehicle_Classification(void)
{
	Check(Is_Deployed_Vehicle_Flags(true, true, false), "deployed vehicle building qualifies");
	Check(!Is_Deployed_Vehicle_Flags(true, true, true), "construction yard is excluded");
	Check(!Is_Deployed_Vehicle_Flags(true, false, false), "ordinary building is excluded");
	Check(!Is_Deployed_Vehicle_Flags(false, true, false), "mobile unit is not a deployed building");
}

void Test_Voice_Seed_Preservation(void)
{
	int const unit_id = 42;
	unsigned const original_seed = Effective_Voice_Seed(-1, unit_id);
	Check(original_seed == 42u, "fresh unit hashes its own ID");

	int const deployed_seed = Carry_Voice_Seed(-1, unit_id);
	Check(deployed_seed == 42, "deploying freezes the initial unit ID into VoiceSeed");
	Check(Effective_Voice_Seed(deployed_seed, 999) == original_seed, "deployed building with new ID hashes original seed");

	int const reundeployed_seed = Carry_Voice_Seed(deployed_seed, 999);
	Check(reundeployed_seed == 42, "undeploying preserves the frozen VoiceSeed");
	Check(Effective_Voice_Seed(reundeployed_seed, 1234) == original_seed, "undeployed unit with third ID keeps original seed");

	int const map_placed_building_seed = Carry_Voice_Seed(-1, 77);
	Check(map_placed_building_seed == 77, "pre-placed deployed building freezes its ID on first undeploy");
}

void Test_Cameo_Fallback(void)
{
	Check(!Has_Explicit_Cameo_Name(nullptr), "null cameo name is not explicit");
	Check(!Has_Explicit_Cameo_Name(""), "empty cameo name is not explicit");
	Check(!Has_Explicit_Cameo_Name("XXICON"), "XXICON placeholder is not explicit");
	Check(!Has_Explicit_Cameo_Name("xxicon"), "lowercase xxicon placeholder is not explicit");
	Check(Has_Explicit_Cameo_Name("DLMPICON"), "DLMPICON is an explicit cameo");
	Check(Has_Explicit_Cameo_Name("XXICON2"), "longer name starting with XXICON is explicit");
	Check(Has_Explicit_Cameo_Name("XXICO"), "shorter name than XXICON is explicit");

	Check(Should_Use_Originator_Cameo(true, true, false, ""), "GATICK/GAARTY/MSTL with empty cameo fall back");
	Check(Should_Use_Originator_Cameo(true, true, false, "XXICON"), "deployed vehicle with XXICON falls back");
	Check(!Should_Use_Originator_Cameo(true, true, false, "DLMPICON"), "DLIMPET keeps its own explicit cameo");
	Check(!Should_Use_Originator_Cameo(true, true, true, ""), "construction yard never falls back");
	Check(!Should_Use_Originator_Cameo(true, false, false, ""), "normal building never falls back");
	Check(!Should_Use_Originator_Cameo(false, true, false, ""), "non-building never falls back");
}

}

int main(void)
{
	Test_Deployed_Vehicle_Classification();
	Test_Voice_Seed_Preservation();
	Test_Cameo_Fallback();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
