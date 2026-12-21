/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "bridgehealth.h"

#include <climits>
#include <cstdio>
#include <limits>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	// Uninitialized counter bootstraps to max_health.
	auto h1 = BridgeHealth::Apply_Hit(0, 1000, 300, 1.0, false);
	Check(!h1.TriggerDamageStep && h1.RemainingHealth == 700, "first hit bootstraps from max_health and subtracts damage");

	auto h2 = BridgeHealth::Apply_Hit(h1.RemainingHealth, 1000, 500, 1.0, false);
	Check(!h2.TriggerDamageStep && h2.RemainingHealth == 200, "second hit accumulates damage");

	auto h3 = BridgeHealth::Apply_Hit(h2.RemainingHealth, 1000, 200, 1.0, false);
	Check(h3.TriggerDamageStep && h3.RemainingHealth == 1000, "lethal hit triggers step and resets counter to max_health");

	// Armor modifier scaling: 0, fractional, >1, non-finite, negative.
	auto immune = BridgeHealth::Apply_Hit(500, 1000, 999, 0.0, false);
	Check(!immune.TriggerDamageStep && immune.RemainingHealth == 500, "zero armor modifier prevents damage");

	auto neg_mod = BridgeHealth::Apply_Hit(500, 1000, 999, -0.5, false);
	Check(!neg_mod.TriggerDamageStep && neg_mod.RemainingHealth == 500, "negative armor modifier prevents damage");

	auto frac = BridgeHealth::Apply_Hit(100, 1000, 10, 0.01, false);
	Check(!frac.TriggerDamageStep && frac.RemainingHealth == 99, "tiny positive scaled damage floors to 1");

	auto double_dmg = BridgeHealth::Apply_Hit(1000, 1000, 300, 2.0, false);
	Check(!double_dmg.TriggerDamageStep && double_dmg.RemainingHealth == 400, "armor modifier > 1.0 amplifies damage");

	auto nan_mod = BridgeHealth::Apply_Hit(1000, 1000, 250, std::numeric_limits<double>::quiet_NaN(), false);
	Check(!nan_mod.TriggerDamageStep && nan_mod.RemainingHealth == 750, "NaN armor modifier falls back to 1.0");

	// Ion cannon always triggers a damage step and resets counter.
	auto ion = BridgeHealth::Apply_Hit(1000, 1000, 1, 0.0, true);
	Check(ion.TriggerDamageStep && ion.RemainingHealth == 1000, "ion cannon triggers step regardless of armor or health");

	// Zero/negative damage is a no-op; huge scaled damage caps cleanly.
	auto zero = BridgeHealth::Apply_Hit(400, 1000, 0, 1.0, false);
	Check(!zero.TriggerDamageStep && zero.RemainingHealth == 400, "zero damage leaves health unchanged");

	auto huge = BridgeHealth::Apply_Hit(500, 1000, INT_MAX, 10.0, false);
	Check(huge.TriggerDamageStep && huge.RemainingHealth == 1000, "overflowing scaled damage triggers step safely");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
