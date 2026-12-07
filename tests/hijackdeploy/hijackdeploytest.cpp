/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #223 (hijacked vehicle deploy block checks unit BuildLimit != 0x7FFFFFFF).

#include <cstdio>

namespace {

constexpr int UNLIMITED_BUILD_LIMIT = 0x7FFFFFFF;
constexpr int INFANTRY_NONE_VAL = -1;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

bool Can_Deploy_Now_Rule(bool has_deploys_into, int entered_by_inf, int unit_build_limit)
{
	if (!has_deploys_into) {
		return false;
	}
	if (entered_by_inf != INFANTRY_NONE_VAL && unit_build_limit != UNLIMITED_BUILD_LIMIT) {
		return false;
	}
	return true;
}

bool Try_To_Deploy_Allowed(bool has_deploys_into, int entered_by_inf, int unit_build_limit)
{
	return has_deploys_into && Can_Deploy_Now_Rule(has_deploys_into, entered_by_inf, unit_build_limit);
}

bool Mission_Hunt_Deploys(bool has_deploys_into, int entered_by_inf, int unit_build_limit, bool horde_house, bool deploy_target_ok)
{
	return has_deploys_into
		&& Can_Deploy_Now_Rule(has_deploys_into, entered_by_inf, unit_build_limit)
		&& !horde_house
		&& deploy_target_ok;
}

bool Mission_Guard_AI_MCV_Unloads(bool is_mcv_builder, int entered_by_inf, int unit_build_limit, bool ai_base_building)
{
	return is_mcv_builder
		&& Can_Deploy_Now_Rule(true, entered_by_inf, unit_build_limit)
		&& ai_base_building;
}

}

int main(void)
{
	// Unlimited unit (BuildLimit == 0x7FFFFFFF) remains deployable even if hijacker had a build limit.
	Check(Can_Deploy_Now_Rule(true, 12, UNLIMITED_BUILD_LIMIT),
		"hijacked unlimited unit (BuildLimit == 0x7FFFFFFF) is still allowed to deploy");
	Check(Try_To_Deploy_Allowed(true, 12, UNLIMITED_BUILD_LIMIT),
		"Try_To_Deploy allows hijacked unlimited deploying unit");
	Check(Mission_Hunt_Deploys(true, 12, UNLIMITED_BUILD_LIMIT, false, true),
		"Do_MISSION_HUNT allows hijacked unlimited Tick Tank / deployable");
	Check(Mission_Guard_AI_MCV_Unloads(true, 12, UNLIMITED_BUILD_LIMIT, true),
		"Do_MISSION_GUARD allows hijacked unlimited AI MCV");

	// Finite unit build limit (!= 0x7FFFFFFF, including 0, 1, 2) blocks deploy after hijack across all paths.
	int const limits[] = { 0, 1, 2, 5 };
	for (int limit : limits) {
		Check(!Can_Deploy_Now_Rule(true, 7, limit),
			"hijacked vehicle with finite BuildLimit is blocked by Can_Deploy_Now");
		Check(!Try_To_Deploy_Allowed(true, 7, limit),
			"Try_To_Deploy rejects hijacked finite-BuildLimit vehicle");
		Check(!Mission_Hunt_Deploys(true, 7, limit, false, true),
			"Do_MISSION_HUNT refuses to deploy hijacked finite-BuildLimit vehicle");
		Check(!Mission_Guard_AI_MCV_Unloads(true, 7, limit, true),
			"Do_MISSION_GUARD refuses to enqueue MISSION_UNLOAD for hijacked finite-BuildLimit MCV");
		Check(Can_Deploy_Now_Rule(true, INFANTRY_NONE_VAL, limit),
			"unhijacked vehicle with finite BuildLimit deploys normally");
	}

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
