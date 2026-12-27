/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "nukefxmath.h"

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

void Test_Aoe_Matches_Emp_Scale(void)
{
	CHECK(NukeFxMath::Full_Radius_Px(0) == 0.0f);
	CHECK(NukeFxMath::Full_Radius_Px(-4) == 0.0f);

	// 11-cell nuke demo radius matches 11-cell EM Pulse horizontal pixel radius (11 * 33.94 = 373.34 px).
	float const r11 = NukeFxMath::Full_Radius_Px(NukeFxMath::DEFAULT_RADIUS_CELLS);
	CHECK(std::fabs(r11 - 373.34f) < 0.05f);
}

void Test_Reentry_And_Bhangmeter_Double_Flash(void)
{
	CHECK(NukeFxMath::Reentry_Progress(-20.0f) < 0.0f);
	CHECK(std::fabs(NukeFxMath::Reentry_Progress(-NukeFxMath::REENTRY_FRAMES) - 0.0f) < 1.0e-5f);
	CHECK(NukeFxMath::Reentry_Progress(-7.0f) > 0.45f && NukeFxMath::Reentry_Progress(-7.0f) < 0.55f);
	CHECK(NukeFxMath::Reentry_Progress(0.0f) < 0.0f);

	// Normal mode exhibits classic two-peak bhangmeter double-flash: peak 1 -> hydrodynamic valley -> thermal peak 2.
	float const p1 = NukeFxMath::Double_Flash_Intensity(0.8f, false);
	float const valley = NukeFxMath::Double_Flash_Intensity(4.0f, false);
	float const p2 = NukeFxMath::Double_Flash_Intensity(8.5f, false);
	CHECK(p1 > 0.90f);
	CHECK(valley < 0.48f);
	CHECK(p2 > 0.85f);
	CHECK(p1 > valley + 0.40f);
	CHECK(p2 > valley + 0.40f);
	CHECK(NukeFxMath::Double_Flash_Intensity(NukeFxMath::FLASH_FRAMES, false) == 0.0f);

	// Reduced-flashes mode caps flash intensity <= 0.50 and eliminates the rapid double-flash dip.
	for (int i = 0; i <= 52; ++i) {
		float const age = static_cast<float>(i) * 0.5f;
		float const rf = NukeFxMath::Double_Flash_Intensity(age, true);
		CHECK(rf >= 0.0f && rf <= 0.5001f);
	}
	float const rf_early = NukeFxMath::Double_Flash_Intensity(3.0f, true);
	float const rf_mid = NukeFxMath::Double_Flash_Intensity(4.0f, true);
	CHECK(rf_mid >= rf_early * 0.95f);
}

void Test_Mach_Wave_Reaches_Full_Effect_Area(void)
{
	float prev = NukeFxMath::Mach_Blast_Radius_Share(0.0f);
	CHECK(prev >= 0.09f && prev <= 0.12f);
	for (int i = 1; i <= 60; ++i) {
		float const age = static_cast<float>(i) * (NukeFxMath::MACH_TOTAL_FRAMES / 60.0f);
		float const cur = NukeFxMath::Mach_Blast_Radius_Share(age);
		CHECK(cur >= prev - 1.0e-6f);
		CHECK(cur <= 1.0001f);
		prev = cur;
	}
	CHECK(std::fabs(NukeFxMath::Mach_Blast_Radius_Share(NukeFxMath::MACH_ARRIVAL_FRAMES) - 1.0f) < 1.0e-5f);
	CHECK(std::fabs(NukeFxMath::Mach_Blast_Radius_Share(NukeFxMath::MACH_TOTAL_FRAMES) - 1.0f) < 1.0e-5f);

	// Wilson condensation vapor cloud flashes transiently in the early transonic expansion and then evaporates.
	CHECK(NukeFxMath::Wilson_Vapor_Envelope(0.5f) == 0.0f);
	CHECK(NukeFxMath::Wilson_Vapor_Envelope(6.5f) > 0.90f);
	CHECK(NukeFxMath::Wilson_Vapor_Envelope(17.0f) == 0.0f);
}

void Test_Fireball_Dome_And_Rising_Mushroom_Plume(void)
{
	// Core fireball stays bounded (~44% of full AOE) and lifts smoothly into the emerging mushroom cloud.
	CHECK(NukeFxMath::Fireball_Radius_Share(15.0f) > 0.38f && NukeFxMath::Fireball_Radius_Share(15.0f) < 0.48f);
	CHECK(NukeFxMath::Fireball_Lift_Px(373.34f, 8.0f) == 0.0f);
	CHECK(NukeFxMath::Fireball_Lift_Px(373.34f, 40.0f) > 85.0f);
	CHECK(NukeFxMath::Fireball_Envelope(12.0f) > 0.95f);
	CHECK(NukeFxMath::Fireball_Envelope(NukeFxMath::FIREBALL_FRAMES) == 0.0f);

	// Seamless overlap during fireball-to-mushroom handoff around age 22..36 frames.
	CHECK(NukeFxMath::Fireball_Envelope(28.0f) > 0.25f);
	CHECK(NukeFxMath::Plume_Envelope(28.0f) > 0.90f);

	// Dome apex lift never exceeds the north-limb non-folding bound.
	float const mid_zn = std::sqrt(1.0f - NukeFxMath::MID_RING_RHO * NukeFxMath::MID_RING_RHO);
	for (int i = 0; i <= 20; ++i) {
		float const u = static_cast<float>(i) / 20.0f;
		float const lift = NukeFxMath::Dome_Apex_Lift_Px(373.34f, u);
		CHECK((1.0f - mid_zn) * lift < (1.0f - NukeFxMath::MID_RING_RHO) * 373.34f * 0.5f);
	}

	// Mushroom cloud height and crown width grow monotonically across the full rise.
	float prev_h = NukeFxMath::Plume_Height_Px(373.34f, NukeFxMath::PLUME_START_FRAME);
	float prev_w = NukeFxMath::Plume_Half_Width_Px(373.34f, NukeFxMath::PLUME_START_FRAME);
	CHECK(prev_h > 80.0f);
	for (int f = 10; f <= 210; f += 5) {
		float const h = NukeFxMath::Plume_Height_Px(373.34f, static_cast<float>(f));
		float const w = NukeFxMath::Plume_Half_Width_Px(373.34f, static_cast<float>(f));
		CHECK(h >= prev_h - 1.0e-4f);
		CHECK(w >= prev_w - 1.0e-4f);
		prev_h = h;
		prev_w = w;
	}
	CHECK(prev_h > 300.0f);
	CHECK(prev_w > 170.0f);
}

void Test_Synchronized_Radial_Blast_Damage_Wave(void)
{
	constexpr int R = 11;
	int prev_lep = 0;
	for (int s = 0; s <= NukeFxMath::BLAST_STEPS; ++s) {
		int const lep = NukeFxMath::Blast_Band_Radius_Leptons(s, R);
		CHECK(lep >= prev_lep);
		prev_lep = lep;
	}
	// Final blast step reaches exact 11 * 256 = 2816 leptons (100% of the effect area).
	CHECK(prev_lep == R * 256);

	// Damage attenuates monotonically from Ground Zero to outer perimeter and drops strictly to 0 outside R.
	int const d_core = NukeFxMath::Blast_Damage_At_Ratio(0.0f, 1400);
	int const d_mid = NukeFxMath::Blast_Damage_At_Ratio(0.5f, 1400);
	int const d_edge = NukeFxMath::Blast_Damage_At_Ratio(1.0f, 1400);
	int const d_out = NukeFxMath::Blast_Damage_At_Ratio(1.01f, 1400);
	CHECK(d_core == 1400);
	CHECK(d_core > d_mid && d_mid > d_edge);
	CHECK(d_edge >= 180);
	CHECK(d_out == 0);
}

} // namespace

int main(void)
{
	Test_Aoe_Matches_Emp_Scale();
	Test_Reentry_And_Bhangmeter_Double_Flash();
	Test_Mach_Wave_Reaches_Full_Effect_Area();
	Test_Fireball_Dome_And_Rising_Mushroom_Plume();
	Test_Synchronized_Radial_Blast_Damage_Wave();
	if (Failures != 0) {
		std::fprintf(stderr, "%d nuke fx math check(s) failed.\n", Failures);
		return 1;
	}
	return 0;
}
