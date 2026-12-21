/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "bluetibmath.h"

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
	using namespace BlueTibMath;

	// Species classification honors explicit color scheme names and stock slot defaults.
	{
		Check(!Is_Blue_Tiberium(0, "NeonGreen"), "Riparius NeonGreen is not Blue Tiberium");
		Check(Is_Blue_Tiberium(1, "NeonBlue"), "Cruentus NeonBlue is Blue Tiberium");
		Check(Is_Blue_Tiberium(2, "NeonBlue"), "Vinifera NeonBlue is Blue Tiberium");
		Check(Is_Blue_Tiberium(3, "NeonBlue"), "Aboreus with NeonBlue scheme is Blue Tiberium");
		Check(!Is_Blue_Tiberium(3, "NeonRed"), "Modded NeonRed Aboreus is not treated as Blue Tiberium");
		Check(Is_Blue_Tiberium(2, nullptr), "Vinifera slot 2 defaults to Blue Tiberium when unnamed");
		Check(!Is_Blue_Tiberium(0, ""), "Riparius slot 0 defaults to non-blue when unnamed");
	}

	// Single-stage Cruentus crystals (FrameCount = 1, OverlayData = 0) can detonate and clear their cell.
	{
		CellDetonationSpec const mono = Evaluate_Cell_Detonation(0, 1, 10, 100);
		Check(mono.CanDetonate && mono.ClearsCell, "single-stage Cruentus crystal detonates and clears its cell");
		Check(mono.BlastDamage == 200, "single-stage Cruentus crystal deals heavy 200-point shatter damage");
		Check(mono.GuaranteedShards == 2, "single-stage Cruentus crystal launches at least 2 shards");
		Check(Can_Neighbor_Propagate(0, 1, true), "single-stage Cruentus neighbor accepts chain propagation");
		Check(!Can_Neighbor_Propagate(0, 1, false), "classic chain propagation skips OverlayData 0");
	}

	// Multi-stage Blue Tiberium cells stop at stage 0 (no infinite loop) and scale damage cleanly.
	{
		CellDetonationSpec const bare = Evaluate_Cell_Detonation(0, 12, 100, 100);
		Check(!bare.CanDetonate, "stage-0 multi-stage Blue Tiberium does not re-detonate infinitely");

		CellDetonationSpec const stage1 = Evaluate_Cell_Detonation(1, 12, 100, 100);
		Check(stage1.CanDetonate && stage1.ConsumedLevels == 1 && stage1.BlastDamage == 100,
			"stage-1 Vinifera consumes 1 stage down to 0 and deals 100 damage");

		CellDetonationSpec const ripe = Evaluate_Cell_Detonation(11, 12, 100, 100);
		Check(ripe.CanDetonate && ripe.ConsumedLevels == 6 && ripe.BlastDamage == 600,
			"ripe stage-11 Vinifera consumes 6 stages and deals 600 damage");
		Check(ripe.TriggerChancePercent == 95 && ripe.GuaranteedShards == 1,
			"ripe stage-11 Vinifera hits 95% trigger chance and guarantees shard toss");
		Check(ripe.NeighborDelayMinTicks == 4 && ripe.NeighborDelayMaxTicks == 16,
			"neighbor propagation runs on tight rolling-wave delay");
	}

	// Harvester blast plan preserves green-only behavior and scales Blue Tiberium loads.
	{
		int const green_only[4] = { 28, 0, 0, 0 };
		int const powers[4] = { 4, 10, 100, 10 };
		bool const blue_flags[4] = { false, true, true, true };

		HarvesterBlastPlan const green = Evaluate_Harvester_Load(green_only, powers, blue_flags, 4, 28);
		Check(!green.HasBlueLoad, "pure green harvester load does not trigger Blue Tiberium blast plan");
		Check(green.BlastRadiusLeptons == BASE_HARV_BLAST_LEPTONS && green.EffectiveBlastPower == 112,
			"pure green harvester keeps stock 1.5-cell radius and 112 power");
		Check(green.ShardCount == 0 && green.SecondaryBlastCount == 0,
			"pure green harvester launches no blue shards or secondary blasts");

		int const half_blue[4] = { 14, 0, 14, 0 };
		HarvesterBlastPlan const mixed = Evaluate_Harvester_Load(half_blue, powers, blue_flags, 4, 28);
		Check(mixed.HasBlueLoad && mixed.BlueAmount == 14 && mixed.TotalAmount == 28,
			"mixed green/blue harvester load tracks blue share accurately");
		Check(mixed.BlastRadiusLeptons == 576,
			"half-blue harvester expands blast radius halfway to 2.25 cells (576 leptons)");
		Check(mixed.ShardCount == 5 && mixed.SecondaryBlastCount == 4,
			"half-blue harvester launches 5 shards and 4 secondary perimeter blasts");

		int const full_blue[4] = { 0, 0, 28, 0 };
		HarvesterBlastPlan const full = Evaluate_Harvester_Load(full_blue, powers, blue_flags, 4, 28);
		Check(full.HasBlueLoad && full.BlastRadiusLeptons == MAX_HARV_BLAST_LEPTONS,
			"full 28-bail Vinifera harvester reaches 3.0-cell blast radius (768 leptons)");
		Check(full.EffectiveBlastPower == 2800 && full.ShardCount == 8 && full.SecondaryBlastCount == 6,
			"full 28-bail Vinifera harvester deals 2800 power, 8 shards, and 6 secondary blasts");
		Check(full.ScreenShake == 10 && full.VisualScale > 1.80f,
			"full Blue Tiberium harvester peaks screen shake and visual scale");

		int const cruentus_load[4] = { 0, 28, 0, 0 };
		HarvesterBlastPlan const cru = Evaluate_Harvester_Load(cruentus_load, powers, blue_flags, 4, 28);
		Check(cru.HasBlueLoad && cru.EffectiveBlastPower == 28 * 35,
			"Cruentus/Aboreus blue cargo receives minimum 35 explosive power per bail");

		Check(Ignited_Scatter_Cells(0) == 0 && Ignited_Scatter_Cells(5) == 3 && Ignited_Scatter_Cells(9) == 5,
			"half of spilled Blue Tiberium cells ignite while the rest remain around the crater");
	}

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
