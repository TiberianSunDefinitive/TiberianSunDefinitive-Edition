/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #257 (Multi-Engineer threshold, EngineerDamage=, and Firestorm defaults).

#include "engineermulti.h"

#include <cmath>
#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main(void)
{
	using namespace EngineerMulti;

	Check(DEFAULT_CAPTURE_LEVEL == 0.25f, "default EngineerCaptureLevel is 0.25");
	Check(std::fabs(DEFAULT_DAMAGE - (1.0f / 3.0f)) < 1e-6f, "default EngineerDamage is one third");

	// Should_Damage governs Per_Cell_Process, What_Action cursor, and Derrick_AI uniformly.
	Check(Should_Damage(true, false, 1.0, DEFAULT_CAPTURE_LEVEL), "multi-engineer damages full-health destructible building");
	Check(Should_Damage(true, false, 0.26, DEFAULT_CAPTURE_LEVEL), "multi-engineer damages building slightly above capture level");
	Check(!Should_Damage(true, false, 0.25, DEFAULT_CAPTURE_LEVEL), "multi-engineer captures instead of damaging at capture threshold");
	Check(!Should_Damage(true, false, 0.15, DEFAULT_CAPTURE_LEVEL), "multi-engineer captures below capture threshold");
	Check(!Should_Damage(false, false, 1.0, DEFAULT_CAPTURE_LEVEL), "disabled multi-engineer never deals pre-capture damage");
	Check(!Should_Damage(true, true, 1.0, DEFAULT_CAPTURE_LEVEL), "indestructible building skips pre-capture damage and captures cleanly");
	Check(Should_Damage(true, false, 0.50, 0.40f), "custom EngineerCaptureLevel raises threshold above red condition");
	Check(!Should_Damage(true, false, 0.40, 0.40f), "building at custom EngineerCaptureLevel is immediately capturable");

	// Sequential engineer hits on a 1000-HP building under stock (0.25f, 1/3) rules.
	int hp = 1000;
	int const max_hp = 1000;
	int hits = 0;
	while (Should_Damage(true, false, static_cast<double>(hp) / max_hp, DEFAULT_CAPTURE_LEVEL) && hits < 10) {
		int const dmg = Damage_Amount(hp, max_hp, DEFAULT_CAPTURE_LEVEL, DEFAULT_DAMAGE);
		hp -= dmg;
		hits++;
	}
	Check(hits == 3 && hp == 125 && hp > 0, "three stock multi-engineers reduce 1000 HP building to 125 HP floor without destroying it");
	Check(!Should_Damage(true, false, static_cast<double>(hp) / max_hp, DEFAULT_CAPTURE_LEVEL), "fourth engineer sees building inside capture range");

	// Custom EngineerDamage= overrides the hardcoded damage ratio.
	Check(Damage_Amount(1000, 1000, 0.25f, 0.50f) == 500, "EngineerDamage=0.5 deals half max strength on initial hit");
	Check(Damage_Amount(400, 1000, 0.25f, 0.50f) == 275, "subsequent EngineerDamage=0.5 caps at floor_hp (125) to preserve structure");
	Check(Damage_Amount(0, 1000, 0.25f, 0.50f) == 0, "dead building takes zero engineer damage");
	Check(Damage_Amount(500, 0, 0.25f, 0.50f) == 0, "invalid zero max strength returns zero damage");
	Check(Damage_Amount(500, 1000, 0.25f, 0.0f) == 0, "zero EngineerDamage returns zero damage");

	// Firestorm normalization restores pre-Firestorm pair iff FIRESTRM.INI's unused (1.0f, 0.0f) overwrote it.
	{
		float cap = 1.0f;
		float dmg = 0.0f;
		Check(Normalize_Firestorm_Defaults(DEFAULT_CAPTURE_LEVEL, DEFAULT_DAMAGE, cap, dmg), "Firestorm (1.0, 0.0) pair is recognized as sentinel");
		Check(cap == DEFAULT_CAPTURE_LEVEL && std::fabs(dmg - DEFAULT_DAMAGE) < 1e-6f, "Firestorm sentinel restores pre-Firestorm defaults");
	}
	{
		float cap = 1.0f;
		float dmg = 0.0f;
		Check(Normalize_Firestorm_Defaults(0.35f, 0.20f, cap, dmg), "Firestorm sentinel restores custom RULES.INI values");
		Check(cap == 0.35f && dmg == 0.20f, "modded RULES.INI values survive FIRESTRM.INI");
	}
	{
		float cap = 0.50f;
		float dmg = 0.25f;
		Check(!Normalize_Firestorm_Defaults(DEFAULT_CAPTURE_LEVEL, DEFAULT_DAMAGE, cap, dmg), "non-sentinel Firestorm pair is not overwritten");
		Check(cap == 0.50f && dmg == 0.25f, "custom Firestorm EngineerCaptureLevel/Damage persist");
	}
	{
		float cap = 1.0f;
		float dmg = 0.50f;
		Check(!Normalize_Firestorm_Defaults(DEFAULT_CAPTURE_LEVEL, DEFAULT_DAMAGE, cap, dmg), "capture=1.0 with non-zero damage is preserved");
	}

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
