/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #256 (auto-target retention across lasting fire legality and range).

#include "autotarget.h"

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

AutoTarget::TargetContext Ground_Context(void)
{
	AutoTarget::TargetContext ctx;
	ctx.HasTarget = true;
	ctx.TargetOnGround = true;
	ctx.Primary = { true, false, true, false, true };
	return ctx;
}

}

int main(void)
{
	using namespace AutoTarget;

	// Missing target cannot be retained.
	{
		TargetContext ctx = Ground_Context();
		ctx.HasTarget = false;
		ctx.KeepsPlayerAttack = true;
		Check(!Can_Retain_Auto_Target(ctx), "empty target slot is never retained");
	}

	// Player-ordered attack is always kept regardless of illegality or range.
	{
		TargetContext ctx = Ground_Context();
		ctx.KeepsPlayerAttack = true;
		ctx.Truce = true;
		ctx.UnsensedCloak = true;
		ctx.HealedFriendly = true;
		ctx.TargetInAir = true;
		ctx.TargetOnGround = false;
		ctx.RequireRange = true;
		ctx.Primary.InRange = false;
		Check(Can_Retain_Auto_Target(ctx), "player attack order retains target across all non-player illegality checks");
	}

	// Lasting target-level illegalities clear auto-target.
	{
		TargetContext ctx = Ground_Context();
		ctx.Truce = true;
		Check(!Can_Retain_Auto_Target(ctx), "truce drops auto-acquired target");

		ctx = Ground_Context();
		ctx.UnsensedCloak = true;
		Check(!Can_Retain_Auto_Target(ctx), "unsensed cloaked target drops auto-acquired target");

		ctx = Ground_Context();
		ctx.HealedFriendly = true;
		Check(!Can_Retain_Auto_Target(ctx), "fully healed friendly drops auto-acquired healer target");
	}

	// Airborne target legality across weapon slots.
	{
		TargetContext ctx;
		ctx.HasTarget = true;
		ctx.TargetInAir = true;
		ctx.Primary = { true, false, true, false, true };
		Check(!Can_Retain_Auto_Target(ctx), "non-AA unit drops airborne auto-target");

		ctx.Secondary = { true, true, false, false, true };
		Check(Can_Retain_Auto_Target(ctx), "unit with AA secondary retains airborne auto-target");
	}

	// Ground target vs AA-only unit.
	{
		TargetContext ctx;
		ctx.HasTarget = true;
		ctx.TargetOnGround = true;
		ctx.Primary = { true, true, false, false, true };
		Check(!Can_Retain_Auto_Target(ctx), "AA-only unit drops ground auto-target");

		ctx.Secondary = { true, false, true, false, true };
		Check(Can_Retain_Auto_Target(ctx), "unit with anti-ground secondary retains ground auto-target");
	}

	// Ion storm suppression.
	{
		TargetContext ctx = Ground_Context();
		ctx.IonStormActive = true;
		ctx.Primary.IonSensitive = true;
		Check(!Can_Retain_Auto_Target(ctx), "ion-sensitive weapon drops auto-target during ion storm");

		ctx.Secondary = { true, false, true, false, true };
		Check(Can_Retain_Auto_Target(ctx), "non-ion-sensitive secondary retains auto-target during ion storm");
	}

	// Range and legality must hold on the SAME usable weapon slot under THREAT_RANGE.
	{
		TargetContext ctx;
		ctx.HasTarget = true;
		ctx.TargetOnGround = true;
		ctx.RequireRange = true;
		ctx.Primary = { true, false, true, false, false };
		ctx.Secondary = { true, true, false, false, true };
		Check(!Can_Retain_Auto_Target(ctx), "legal-but-out-of-range primary plus in-range-AA-only secondary drops ground target");

		ctx.RequireRange = false;
		Check(Can_Retain_Auto_Target(ctx), "area threat without THREAT_RANGE keeps target while closing distance");
	}

	// Non-independent tertiary weapon slot participation.
	{
		TargetContext ctx;
		ctx.HasTarget = true;
		ctx.TargetInAir = true;
		ctx.RequireRange = true;
		ctx.Primary = { true, false, true, false, true };
		ctx.Tertiary = { true, true, false, false, true };
		ctx.CheckTertiary = false;
		Check(!Can_Retain_Auto_Target(ctx), "independent tertiary slot is not consulted for TarCom retention");

		ctx.CheckTertiary = true;
		Check(Can_Retain_Auto_Target(ctx), "dependent AA tertiary slot in range retains airborne auto-target");
	}

	// Unarmed or unequipped slots drop auto-target.
	{
		TargetContext ctx;
		ctx.HasTarget = true;
		ctx.TargetOnGround = true;
		Check(!Can_Retain_Auto_Target(ctx), "unit with no equipped weapons drops auto-target");
	}

	// Bare ground cell treated as TargetOnGround=true, plus dependent 3rd-slot ground/flyer checks.
	{
		TargetContext ctx;
		ctx.HasTarget = true;
		ctx.TargetInAir = false;
		ctx.TargetOnGround = true;
		ctx.Primary = { true, true, false, false, true };
		Check(!Can_Retain_Auto_Target(ctx), "AA-only unit drops bare ground cell target");

		ctx.Primary = { true, false, true, false, true };
		Check(Can_Retain_Auto_Target(ctx), "ground-only unit retains bare ground cell target");

		ctx.TargetInAir = true;
		ctx.TargetOnGround = false;
		ctx.CheckTertiary = true;
		ctx.Tertiary = { true, true, false, false, true };
		Check(Can_Retain_Auto_Target(ctx), "dependent AA tertiary slot retains flyer target");

		ctx.CheckTertiary = false;
		Check(!Can_Retain_Auto_Target(ctx), "independent tertiary AA slot does not retain flyer target");
	}

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
