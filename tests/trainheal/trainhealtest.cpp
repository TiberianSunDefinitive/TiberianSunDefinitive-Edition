/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "trainheal.h"

#include <cstdio>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

} // namespace


int main()
{
	double const rate = 0.016;
	int const tpm = 900;
	int const interval = TechnoSelfHeal::Heal_Interval_Ticks(rate, tpm);
	Check(interval == 14, "Heal_Interval_Ticks matches Rule->RepairRate * TICKS_PER_MINUTE (14)");
	Check(TechnoSelfHeal::Heal_Interval_Ticks(0.0, tpm) == 1, "Zero repair rate safely clamps heal interval to >= 1");

	// 1. Trains slowly auto-heal past ConditionYellow all the way to MaxStrength without INI SelfHealing=yes.
	Check(TechnoSelfHeal::Should_Heal_Now(true, false, false, 100, 400, 0.25, 0.5, 28, rate, tpm),
		"Damaged train below yellow heals on repair tick");
	Check(TechnoSelfHeal::Should_Heal_Now(true, false, false, 280, 400, 0.70, 0.5, 28, rate, tpm),
		"Damaged train above ConditionYellow continues slow auto-heal");
	Check(TechnoSelfHeal::Should_Heal_Now(true, false, false, 399, 400, 0.9975, 0.5, 42, rate, tpm),
		"Train heals final HP up to 100% MaxStrength");
	Check(!TechnoSelfHeal::Should_Heal_Now(true, false, false, 400, 400, 1.0, 0.5, 42, rate, tpm),
		"Full-strength train stops auto-healing");
	Check(!TechnoSelfHeal::Should_Heal_Now(true, false, false, 0, 400, 0.0, 0.5, 42, rate, tpm),
		"Destroyed train (0 HP) does not auto-heal");
	Check(!TechnoSelfHeal::Should_Heal_Now(true, false, false, 200, 400, 0.5, 0.5, 29, rate, tpm),
		"Train skips self-heal between periodic repair ticks");

	// 2. Non-train units preserve stock SelfHealing=yes / ABILITY_SELF_HEAL ConditionYellow ceiling.
	Check(!TechnoSelfHeal::Should_Heal_Now(false, false, false, 100, 400, 0.25, 0.5, 28, rate, tpm),
		"Standard unit without self-heal does not heal");
	Check(TechnoSelfHeal::Should_Heal_Now(false, true, false, 200, 400, 0.50, 0.5, 28, rate, tpm),
		"SelfHealing=yes unit heals at or below ConditionYellow");
	Check(!TechnoSelfHeal::Should_Heal_Now(false, true, false, 220, 400, 0.55, 0.5, 28, rate, tpm),
		"SelfHealing=yes unit still caps above ConditionYellow");
	Check(!TechnoSelfHeal::Should_Heal_Now(false, false, true, 220, 400, 0.55, 0.5, 28, rate, tpm),
		"Veterancy ABILITY_SELF_HEAL still caps above ConditionYellow");

	std::printf("\n%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
