/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "railfx.h"

#include <cmath>
#include <cstdio>

namespace {

int g_Assertions = 0;
int g_Failures = 0;

void Check(bool cond, char const * expr, int line)
{
	g_Assertions++;
	if (!cond) {
		std::printf("FAIL line %d: %s\n", line, expr);
		g_Failures++;
	}
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

void Test_Acoustic_Curves(void)
{
	RailFX::AcousticMix const loco_idle = RailFX::Loco_Acoustic_Curve(0.0f);
	RailFX::AcousticMix const loco_mid = RailFX::Loco_Acoustic_Curve(0.5f);
	RailFX::AcousticMix const loco_full = RailFX::Loco_Acoustic_Curve(1.0f);
	RailFX::AcousticMix const loco_clamp_low = RailFX::Loco_Acoustic_Curve(-0.5f);
	RailFX::AcousticMix const loco_clamp_high = RailFX::Loco_Acoustic_Curve(2.0f);

	CHECK(loco_idle.Gain > 0.3f && loco_idle.Gain < 0.5f);
	CHECK(loco_idle.Gain < loco_mid.Gain && loco_mid.Gain < loco_full.Gain);
	CHECK(loco_idle.Pitch < loco_mid.Pitch && loco_mid.Pitch < loco_full.Pitch);
	CHECK(std::fabs(loco_full.Gain - 1.0f) < 1.0e-4f);
	CHECK(std::fabs(loco_clamp_low.Gain - loco_idle.Gain) < 1.0e-5f);
	CHECK(std::fabs(loco_clamp_high.Pitch - loco_full.Pitch) < 1.0e-5f);

	RailFX::AcousticMix const car_stop = RailFX::Car_Acoustic_Curve(0.0f);
	RailFX::AcousticMix const car_creep = RailFX::Car_Acoustic_Curve(0.015f);
	RailFX::AcousticMix const car_mid = RailFX::Car_Acoustic_Curve(0.5f);
	RailFX::AcousticMix const car_full = RailFX::Car_Acoustic_Curve(1.0f);

	CHECK(car_stop.Gain == 0.0f);
	CHECK(car_creep.Gain == 0.0f);
	CHECK(car_mid.Gain > 0.4f && car_mid.Gain < car_full.Gain);
	CHECK(std::fabs(car_full.Gain - 1.0f) < 1.0e-4f);
	CHECK(car_stop.Pitch < car_mid.Pitch && car_mid.Pitch < car_full.Pitch);
}

void Test_Bridge_And_Tunnel(void)
{
	RailFX::AcousticMix const no_bridge = RailFX::Bridge_Resonance(false, 1.0f);
	RailFX::AcousticMix const bridge_idle = RailFX::Bridge_Resonance(true, 0.0f);
	RailFX::AcousticMix const bridge_fast = RailFX::Bridge_Resonance(true, 1.0f);

	CHECK(std::fabs(no_bridge.Gain - 1.0f) < 1.0e-5f);
	CHECK(std::fabs(no_bridge.Pitch - 1.0f) < 1.0e-5f);
	CHECK(bridge_idle.Gain > 1.0f && bridge_fast.Gain > bridge_idle.Gain);
	CHECK(bridge_fast.Pitch > bridge_idle.Pitch && bridge_idle.Pitch > 1.0f);

	float const open_muffle = RailFX::Tunnel_Muffle_Factor(false, false);
	float const mouth_muffle = RailFX::Tunnel_Muffle_Factor(false, true);
	float const inside_muffle = RailFX::Tunnel_Muffle_Factor(true, false);
	float const both_muffle = RailFX::Tunnel_Muffle_Factor(true, true);

	CHECK(open_muffle == 0.0f);
	CHECK(mouth_muffle > 0.0f && mouth_muffle < inside_muffle);
	CHECK(inside_muffle > 0.5f && inside_muffle <= 1.0f);
	CHECK(std::fabs(both_muffle - inside_muffle) < 1.0e-5f);

	float const g_open = RailFX::Apply_Tunnel_Muffle(1.0f, open_muffle);
	float const g_mouth = RailFX::Apply_Tunnel_Muffle(1.0f, mouth_muffle);
	float const g_inside = RailFX::Apply_Tunnel_Muffle(1.0f, inside_muffle);
	CHECK(std::fabs(g_open - 1.0f) < 1.0e-5f);
	CHECK(g_mouth < g_open && g_inside < g_mouth && g_inside > 0.1f);
	CHECK(RailFX::Tunnel_Muffle_Pitch(inside_muffle) < RailFX::Tunnel_Muffle_Pitch(mouth_muffle));

	RailFX::AcousticMix const open_mix = RailFX::Combine_Train_Mix(true, 0.8f, false, false, false);
	RailFX::AcousticMix const bridge_mix = RailFX::Combine_Train_Mix(true, 0.8f, true, false, false);
	RailFX::AcousticMix const tunnel_mix = RailFX::Combine_Train_Mix(true, 0.8f, false, true, false);
	CHECK(bridge_mix.Gain > open_mix.Gain);
	CHECK(bridge_mix.Pitch > open_mix.Pitch);
	CHECK(tunnel_mix.Gain < open_mix.Gain);
	CHECK(tunnel_mix.Pitch < open_mix.Pitch);
}

void Test_Crossing_Pulse(void)
{
	float a = 1.0f, b = 1.0f;
	RailFX::Crossing_Pulse(0.25, false, a, b);
	CHECK(a == 0.0f && b == 0.0f);

	// Mid first half of 1.15 Hz cycle (period ~0.8696 s): lamp A bright, lamp B off.
	RailFX::Crossing_Pulse(0.20, true, a, b);
	CHECK(a > 0.9f && a <= 1.0f);
	CHECK(b == 0.0f);

	// Mid second half of 1.15 Hz cycle: lamp B bright, lamp A off.
	RailFX::Crossing_Pulse(0.65, true, a, b);
	CHECK(a == 0.0f);
	CHECK(b > 0.9f && b <= 1.0f);

	// Negative time and large time stay bounded in [0, 1] and mutually exclusive.
	RailFX::Crossing_Pulse(-0.20, true, a, b);
	CHECK(a >= 0.0f && a <= 1.0f && b >= 0.0f && b <= 1.0f);
	CHECK(!(a > 0.0f && b > 0.0f));

	RailFX::Crossing_Pulse(12345.67, true, a, b);
	CHECK(a >= 0.0f && a <= 1.0f && b >= 0.0f && b <= 1.0f);
	CHECK(!(a > 0.0f && b > 0.0f));

	// WarnStartFrame phase-locked 1.15 Hz pulse starts cleanly on lamp A right after WarnStartFrame.
	RailFX::Crossing_Pulse_From_Warn_Frame(10.0, 150u, 15, false, a, b);
	CHECK(a == 0.0f && b == 0.0f);
	// Frame 150 at 15 FPS = 10.0 s; +0.20 s elapsed => first half (lamp A bright, lamp B off).
	RailFX::Crossing_Pulse_From_Warn_Frame(10.20, 150u, 15, true, a, b);
	CHECK(a > 0.9f && b == 0.0f);
	// +0.65 s elapsed => second half (lamp B bright, lamp A off).
	RailFX::Crossing_Pulse_From_Warn_Frame(10.65, 150u, 15, true, a, b);
	CHECK(a == 0.0f && b > 0.9f);

	// Sim-epoch clock parity across late-game save-loads: (Frame - behind) / 15.0 stays aligned with WarnStartFrame.
	auto sim_seconds = [](int frame, double behind) {
		return std::max(0.0, (static_cast<double>(frame) - behind) / 15.0);
	};
	// Late-game save loaded in a fresh process at Frame 15003 (WarnStartFrame=15000, behind=0.0 => +0.20 s).
	RailFX::Crossing_Pulse_From_Warn_Frame(sim_seconds(15003, 0.0), 15000u, 15, true, a, b);
	CHECK(a > 0.9f && b == 0.0f);
	// Frame 15010 (behind=0.25 => +0.65 s elapsed) => second half (lamp B bright, lamp A off).
	RailFX::Crossing_Pulse_From_Warn_Frame(sim_seconds(15010, 0.25), 15000u, 15, true, a, b);
	CHECK(a == 0.0f && b > 0.9f);
	// Frame 0 with positive behind clamps cleanly to 0.0 without NaN or negative wrap.
	RailFX::Crossing_Pulse_From_Warn_Frame(sim_seconds(0, 0.5), 0u, 15, true, a, b);
	CHECK(a >= 0.0f && a <= 1.0f && b == 0.0f);
}

void Test_Crossing_Approach(void)
{
	// Moving east toward crossing 8 cells east -> true.
	CHECK(RailFX::Is_Approaching_Crossing(20, 30, 1.0f, 0.0f, 0.6f, 28, 30));
	// Exactly at 12 cells -> true.
	CHECK(RailFX::Is_Approaching_Crossing(20, 30, 1.0f, 0.0f, 0.6f, 32, 30));
	// Beyond 12 cells -> false.
	CHECK(!RailFX::Is_Approaching_Crossing(20, 30, 1.0f, 0.0f, 0.6f, 33, 30));
	// Moving away (west) from crossing east of loco -> false.
	CHECK(!RailFX::Is_Approaching_Crossing(20, 30, -1.0f, 0.0f, 0.6f, 25, 30));
	// Perpendicular track -> false.
	CHECK(!RailFX::Is_Approaching_Crossing(20, 30, 0.0f, 1.0f, 0.6f, 26, 30));
	// Stopped locomotive -> false.
	CHECK(!RailFX::Is_Approaching_Crossing(20, 30, 1.0f, 0.0f, 0.0f, 22, 30));
	// Occupying crossing while moving -> true.
	CHECK(RailFX::Is_Approaching_Crossing(20, 30, 1.0f, 0.0f, 0.4f, 20, 30));
	// Diagonal approach within cone -> true.
	CHECK(RailFX::Is_Approaching_Crossing(20, 30, 0.707f, 0.707f, 0.5f, 26, 35));
}

void Test_Curve_Spark_And_Exhaust(void)
{
	CHECK(!RailFX::Is_Curve_Rail_Overlay(4, 5, 12));
	CHECK(RailFX::Is_Curve_Rail_Overlay(5, 5, 12));
	CHECK(RailFX::Is_Curve_Rail_Overlay(12, 5, 12));
	CHECK(!RailFX::Is_Curve_Rail_Overlay(13, 5, 12));

	// Deterministic visual hash stays in [0, 1) and repeats identically.
	float const h1 = RailFX::Visual_Hash(42u, 99u);
	float const h2 = RailFX::Visual_Hash(42u, 99u);
	CHECK(h1 == h2 && h1 >= 0.0f && h1 < 1.0f);

	// No sparks on straight flat track or when slow.
	CHECK(!RailFX::Spark_Should_Emit(7u, 100u, 0.9f, false, false));
	CHECK(!RailFX::Spark_Should_Emit(7u, 100u, 0.2f, true, true));

	// Brisk locomotive on curve emits sparks over a window of buckets.
	int spark_hits = 0;
	for (uint32_t t = 0; t < 40; ++t) {
		if (RailFX::Spark_Should_Emit(7u, t, 0.9f, true, false)) {
			spark_hits++;
		}
	}
	CHECK(spark_hits > 0 && spark_hits < 40);

	// Exhaust does not fire when stopped, does fire deterministically while moving.
	CHECK(!RailFX::Exhaust_Should_Emit(7u, 10u, 0.0f));
	int exhaust_hits = 0;
	for (uint32_t t = 0; t < 40; ++t) {
		if (RailFX::Exhaust_Should_Emit(7u, t, 0.7f)) {
			exhaust_hits++;
		}
	}
	CHECK(exhaust_hits > 0 && exhaust_hits < 40);
}

void Test_Event_Limiter(void)
{
	RailFX::EventLimiter lim;
	uint64_t const unit_a = 101ULL;
	uint64_t const unit_b = 102ULL;
	uint64_t const cell_k = RailFX::Pack_Cell_Key(40, 55);

	// First horn allowed.
	CHECK(lim.Allow(RailFX::RailEventKind::Horn, unit_a, 1000ULL));
	// Immediate repeat on same unit blocked.
	CHECK(!lim.Allow(RailFX::RailEventKind::Horn, unit_a, 1500ULL));
	// Different unit within global cooldown blocked.
	CHECK(!lim.Allow(RailFX::RailEventKind::Horn, unit_b, 2000ULL));
	// Different unit after global cooldown allowed.
	CHECK(lim.Allow(RailFX::RailEventKind::Horn, unit_b, 4000ULL));
	// Original unit still within unit cooldown blocked.
	CHECK(!lim.Allow(RailFX::RailEventKind::Horn, unit_a, 8000ULL));
	// Original unit after unit cooldown allowed.
	CHECK(lim.Allow(RailFX::RailEventKind::Horn, unit_a, 12000ULL));

	// Crossing bell independent from horn cooldown.
	CHECK(lim.Allow(RailFX::RailEventKind::CrossingBell, cell_k, 12000ULL));
	CHECK(!lim.Allow(RailFX::RailEventKind::CrossingBell, cell_k, 14000ULL));
	CHECK(lim.Allow(RailFX::RailEventKind::CrossingBell, cell_k, 17000ULL));

	// Brake cooldown independent from horn and crossing bell.
	CHECK(lim.Allow(RailFX::RailEventKind::Brake, unit_a, 17000ULL));
	CHECK(!lim.Allow(RailFX::RailEventKind::Brake, unit_a, 19000ULL));
	CHECK(lim.Allow(RailFX::RailEventKind::Brake, unit_a, 23000ULL));

	// StationChime cooldown independent from horn, bell, and brake.
	CHECK(lim.Allow(RailFX::RailEventKind::StationChime, cell_k, 23000ULL));
	CHECK(!lim.Allow(RailFX::RailEventKind::StationChime, cell_k, 24000ULL));
	CHECK(lim.Allow(RailFX::RailEventKind::StationChime, cell_k, 30000ULL));

	// Reset clears all cooldowns.
	lim.Reset();
	CHECK(lim.Allow(RailFX::RailEventKind::Horn, unit_a, 100ULL));
	CHECK(lim.Allow(RailFX::RailEventKind::CrossingBell, cell_k, 100ULL));
	CHECK(lim.Allow(RailFX::RailEventKind::Brake, unit_a, 100ULL));
	CHECK(lim.Allow(RailFX::RailEventKind::StationChime, cell_k, 100ULL));
}

} // namespace

int main(void)
{
	Test_Acoustic_Curves();
	Test_Bridge_And_Tunnel();
	Test_Crossing_Pulse();
	Test_Crossing_Approach();
	Test_Curve_Spark_And_Exhaust();
	Test_Event_Limiter();

	std::printf("RailFXTest: %d assertions, %d failures\n", g_Assertions, g_Failures);
	return g_Failures == 0 ? 0 : 1;
}
