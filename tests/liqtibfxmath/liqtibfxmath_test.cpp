/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "liqtibfxmath.h"

#include <cmath>
#include <cstdio>

namespace
{

int Failures = 0;

void Check(bool ok, char const * expr, int line)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
		++Failures;
	}
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

void Test_Aoe_And_Implosion_Pinch(void)
{
	CHECK(LiqTibFxMath::Full_Radius_Px(0) == 0.0f);
	float const r11 = LiqTibFxMath::Full_Radius_Px(LiqTibFxMath::DEFAULT_RADIUS_CELLS);
	CHECK(std::fabs(r11 - 373.34f) < 0.05f);

	// Sub-critical implosion pulls inward over 0..IMPLOSION_FRAMES before exothermic eruption.
	float const p0 = LiqTibFxMath::Implosion_Pinch_Share(0.0f);
	float const p1 = LiqTibFxMath::Implosion_Pinch_Share(1.75f);
	float const p2 = LiqTibFxMath::Implosion_Pinch_Share(3.4f);
	CHECK(p0 > p1 && p1 > p2 && p2 > 0.05f);
	CHECK(LiqTibFxMath::Implosion_Pinch_Share(LiqTibFxMath::IMPLOSION_FRAMES) == 0.0f);

	// Exothermic flash peaks right around implosion release (~3.4 frames) and respects ReduceFlashes <= 0.50.
	CHECK(LiqTibFxMath::Emerald_Flash_Intensity(3.4f, false) > 0.92f);
	for (int i = 0; i <= 48; ++i) {
		float const rf = LiqTibFxMath::Emerald_Flash_Intensity(static_cast<float>(i) * 0.5f, true);
		CHECK(rf >= 0.0f && rf <= 0.5001f);
	}
}

void Test_Emerald_Shockwave_Reaches_Full_Aoe(void)
{
	float prev = LiqTibFxMath::Shock_Radius_Share(0.0f);
	for (int i = 1; i <= 60; ++i) {
		float const age = static_cast<float>(i) * (LiqTibFxMath::SHOCK_TOTAL_FRAMES / 60.0f);
		float const cur = LiqTibFxMath::Shock_Radius_Share(age);
		CHECK(cur >= prev - 1.0e-6f);
		CHECK(cur <= 1.0001f);
		prev = cur;
	}
	CHECK(std::fabs(LiqTibFxMath::Shock_Radius_Share(LiqTibFxMath::SHOCK_ARRIVAL_FRAMES) - 1.0f) < 1.0e-5f);
	CHECK(LiqTibFxMath::Catalyst_Ripple_Share(2.0f) == 0.0f);
	CHECK(LiqTibFxMath::Catalyst_Ripple_Share(24.0f) > 0.95f);
}

void Test_3D_Sky_Pillar_And_Catalyst_Wave(void)
{
	float prev_h = LiqTibFxMath::Plume_Height_Px(373.34f, LiqTibFxMath::PLUME_START_FRAME);
	float prev_w = LiqTibFxMath::Plume_Half_Width_Px(373.34f, LiqTibFxMath::PLUME_START_FRAME);
	for (int f = 8; f <= 215; f += 5) {
		float const h = LiqTibFxMath::Plume_Height_Px(373.34f, static_cast<float>(f));
		float const w = LiqTibFxMath::Plume_Half_Width_Px(373.34f, static_cast<float>(f));
		CHECK(h >= prev_h - 1.0e-4f);
		CHECK(w >= prev_w - 1.0e-4f);
		prev_h = h;
		prev_w = w;
	}
	CHECK(prev_h > 360.0f);
	CHECK(prev_w > 190.0f);

	int prev_lep = 0;
	for (int s = 0; s <= LiqTibFxMath::BLAST_STEPS; ++s) {
		int const lep = LiqTibFxMath::Blast_Band_Radius_Leptons(s, 11);
		CHECK(lep >= prev_lep);
		prev_lep = lep;
	}
	CHECK(prev_lep == 11 * 256);
	CHECK(LiqTibFxMath::Blast_Damage_At_Ratio(1.01f, 1950) == 0);

	// Fallout seeding stays strictly inside dist_ratio <= 0.66.
	int stage = 0;
	CHECK(!LiqTibFxMath::Should_Seed_Fallout_Crystal(0.80f, 123u, stage));
	CHECK(LiqTibFxMath::Should_Seed_Fallout_Crystal(0.22f, 100u, stage) && stage >= 1 && stage <= 4);
}

void Test_Tactical_Harvester_And_Silo_Rupture(void)
{
	// Empty harvesters and empty silos never trigger a Tiberium rupture.
	CHECK(!LiqTibFxMath::Evaluate_Storage_Rupture(0, 0, 28, false).Active);
	CHECK(!LiqTibFxMath::Evaluate_Storage_Rupture(0, 0, 150, true).Active);

	// Full Blue Harvester is larger, bluer, and throws more jets/shards than an Explosive Green Harvester,
	// while remaining tactically restrained (~1.3..3.1 cells vs 11-cell superweapon demo).
	auto const green_harv = LiqTibFxMath::Evaluate_Storage_Rupture(28, 0, 28, false);
	auto const blue_harv = LiqTibFxMath::Evaluate_Storage_Rupture(28, 28, 28, false);
	CHECK(green_harv.Active && !green_harv.HasBlue && green_harv.BlueVisualMix == 0.0f);
	CHECK(blue_harv.Active && blue_harv.HasBlue && std::fabs(blue_harv.BlueVisualMix - 1.0f) < 1.0e-5f);
	CHECK(blue_harv.DomeRadiusCells > green_harv.DomeRadiusCells);
	CHECK(green_harv.DomeRadiusCells >= 1.25f && blue_harv.DomeRadiusCells <= 3.15f);
	CHECK(blue_harv.LiquidJetCount > green_harv.LiquidJetCount);
	CHECK(blue_harv.CrystalShardCount > green_harv.CrystalShardCount);

	// Mixed Green + Blue Silo (e.g. 75% Green, 25% Blue) blends dual visual mix and vents taller than a Harvester of equal radius.
	auto const mixed_silo = LiqTibFxMath::Evaluate_Storage_Rupture(100, 25, 100, true, false);
	CHECK(mixed_silo.Active && mixed_silo.IsSilo && mixed_silo.HasBlue);
	CHECK(mixed_silo.BlueVisualMix > 0.60f && mixed_silo.BlueVisualMix < 0.85f);
	CHECK(mixed_silo.DomeRadiusCells >= 1.5f && mixed_silo.DomeRadiusCells <= 2.9f);
	CHECK(std::fabs(LiqTibFxMath::Rupture_Shock_Share(mixed_silo.ShockArrivalFrames, mixed_silo.ShockArrivalFrames) - 1.0f) < 1.0e-5f);
}

} // namespace

int main(void)
{
	Test_Aoe_And_Implosion_Pinch();
	Test_Emerald_Shockwave_Reaches_Full_Aoe();
	Test_3D_Sky_Pillar_And_Catalyst_Wave();
	Test_Tactical_Harvester_And_Silo_Rupture();
	if (Failures != 0) {
		std::fprintf(stderr, "%d liquid tiberium fx math check(s) failed.\n", Failures);
		return 1;
	}
	return 0;
}
