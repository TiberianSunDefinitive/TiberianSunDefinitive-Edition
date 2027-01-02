/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies render-only Tokyo Blue-Zone vehicle specialty beacons, patlites, andon signs, and underglow.

#include "tokyovehlight.h"

#include <cmath>
#include <cstdio>

namespace {

int Failures = 0;

void Check(bool ok, char const * what)
{
	std::printf("%-72s %s\n", what, ok ? "ok" : "FAILED");
	if (!ok) {
		Failures++;
	}
}

}	// namespace

int main()
{
	using namespace TokyoVehLight;

	for (char const * s : { "TKKOBV", "TKSHOB", "TKAMBU", "TKTAXI", "TKSHTL", "TKCLNR", "TKMAIV" }) {
		Check(Has_Specialty_Lights(s), "specialty Tokyo vehicle recognized");
	}
	Check(Is_Street_Hover("TKTAXI") && Is_Street_Hover("TKSHTL")
		&& Is_Street_Hover("tktaxi") && Is_Street_Hover("tkshtl"),
		"Is_Street_Hover recognizes TKTAXI and TKSHTL case-insensitively");
	Check(!Is_Street_Hover("HVR") && !Is_Street_Hover("TKKOBV") && !Is_Street_Hover("TKSEDN")
		&& !Is_Street_Hover("TKCLNR") && !Is_Street_Hover(nullptr),
		"Is_Street_Hover excludes military hovercraft and non-hover street cars");
	for (char const * c : { "TKKBOX", "TKKTR", "TKKEI", "TKDELV", "TKSEDN", "TKHATC", "TKMPV", "TKCPEX", "TKCVAN", "TKCROS", "CAR", "HVR" }) {
		Result const r = Evaluate(c, 12.5, 42u, 1.0f, 1.0f, true, false);
		Check(!Has_Specialty_Lights(c) && r.Count == 0, "non-specialty vehicle emits zero specialty lights");
	}

	// EMP blackout kills all specialty emitters.
	for (char const * s : { "TKKOBV", "TKSHOB", "TKAMBU", "TKTAXI", "TKSHTL", "TKCLNR", "TKMAIV" }) {
		Result const r = Evaluate(s, 5.2, 7u, 1.0f, 0.0f, true, false);
		Check(r.Count == 0, "EMP blackout suppresses specialty vehicle emitters");
	}

	// TKKOBV alternating crimson/blue roof patlite + rear responder beacon.
	{
		Result const r0 = Evaluate("TKKOBV", 0.08, 0u, 1.0f, 1.0f, true, false);
		Result const r1 = Evaluate("TKKOBV", 0.35, 0u, 1.0f, 1.0f, true, false);
		Check(r0.Count == 3 && r0.Emitters[0].R > 0.9f && r0.Emitters[1].B > 0.9f && r0.Emitters[2].FwdLeptons < -40,
			"TKKOBV emits crimson left patlite, blue right patlite, and rear blue beacon");
		Check(r0.Emitters[0].FlareStrength > r0.Emitters[1].FlareStrength && r1.Emitters[1].FlareStrength > r1.Emitters[0].FlareStrength,
			"TKKOBV left/right patlite pods alternate out of phase");
		Result const r_calm = Evaluate("TKKOBV", 0.08, 0u, 1.0f, 1.0f, true, true);
		Check(!r_calm.Emitters[0].Streak && !r_calm.Emitters[1].Streak, "TKKOBV disables harsh strobe streaks in calm mode");
	}

	// TKSHOB dual alternating crimson fire lightbar.
	{
		Result const r0 = Evaluate("TKSHOB", 0.07, 0u, 1.0f, 1.0f, true, false);
		Result const r1 = Evaluate("TKSHOB", 0.30, 0u, 1.0f, 1.0f, true, false);
		Check(r0.Count == 2 && r0.Emitters[0].R > 0.9f && r0.Emitters[1].R > 0.9f && r0.Emitters[0].GroundStrength > 0.05f,
			"TKSHOB emits dual vermilion/crimson fire-rescue roof flashes + ground wash");
		Check((r0.Emitters[0].FlareStrength > r0.Emitters[1].FlareStrength) != (r1.Emitters[0].FlareStrength > r1.Emitters[1].FlareStrength),
			"TKSHOB fire lightbar alternates cleanly");
	}

	// TKAMBU alternating crimson/ice-white fore LED patlite + aft crimson roof beacon.
	{
		Result const r0 = Evaluate("TKAMBU", 0.07, 0u, 1.0f, 1.0f, true, false);
		Result const r1 = Evaluate("TKAMBU", 0.31, 0u, 1.0f, 1.0f, true, false);
		Check(r0.Count == 3 && r0.Emitters[0].R > 0.9f && r0.Emitters[1].B > 0.9f && r0.Emitters[2].FwdLeptons < -70,
			"TKAMBU emits fore crimson/white EMS patlite and aft crimson roof warning bar");
		Check((r0.Emitters[0].FlareStrength > r0.Emitters[1].FlareStrength) != (r1.Emitters[0].FlareStrength > r1.Emitters[1].FlareStrength),
			"TKAMBU fore crimson/white EMS pods alternate cleanly");
	}

	// TKTAXI warm amber andon + cyan hover underglow; TKSHTL cyan underglow + dual lightblades.
	{
		Result const tx = Evaluate("TKTAXI", 3.0, 12u, 1.0f, 1.0f, true, false);
		Check(tx.Count == 2 && tx.Emitters[0].R > 0.9f && tx.Emitters[0].G > 0.6f && tx.Emitters[0].HeightLeptons > 50
			&& tx.Emitters[1].B > 0.9f && tx.Emitters[1].GroundReach > 100.0f,
			"TKTAXI pairs warm amber dorsal andon with cyan hover-skirt underglow");
		Result const sh = Evaluate("TKSHTL", 3.0, 12u, 1.0f, 1.0f, true, false);
		Check(sh.Count == 3 && sh.Emitters[0].B > 0.9f && sh.Emitters[0].GroundReach > 150.0f
			&& sh.Emitters[1].FwdLeptons > 100 && sh.Emitters[2].FwdLeptons < -100,
			"TKSHTL pairs cyan hover underglow with fore/aft lightblade flares");
	}

	// TKCLNR UV/cyan apron + drums + amber strobe; TKMAIV Doctor Yellow amber strobe.
	{
		Result const cl = Evaluate("TKCLNR", 4.1, 19u, 1.0f, 1.0f, true, false);
		Check(cl.Count == 3 && cl.Emitters[0].B > 0.9f && cl.Emitters[0].GroundStrength > 0.1f
			&& cl.Emitters[1].FwdLeptons < -50 && cl.Emitters[2].R > 0.9f && cl.Emitters[2].G > 0.5f,
			"TKCLNR emits forward UV/cyan apron glow, aft drum flare, and amber work strobe");
		Result const mv = Evaluate("TKMAIV", 4.1, 19u, 1.0f, 1.0f, true, false);
		Check(mv.Count == 1 && mv.Emitters[0].R > 0.9f && mv.Emitters[0].G > 0.6f && mv.Emitters[0].HeightLeptons >= 80,
			"TKMAIV emits Doctor Yellow amber inspection strobe");
	}

	// Bounds sanity across all specialty vehicles and dusk/night levels.
	bool all_valid = true;
	for (char const * s : { "TKKOBV", "TKSHOB", "TKAMBU", "TKTAXI", "TKSHTL", "TKCLNR", "TKMAIV" }) {
		for (float night : { 0.0f, 0.4f, 1.0f }) {
			Result const r = Evaluate(s, 7.3, 99u, night, 1.0f, true, false);
			if (r.Count <= 0 || r.Count > MAX_EMITTERS) all_valid = false;
			for (int i = 0; i < r.Count; i++) {
				Emitter const & e = r.Emitters[i];
				if (e.R < 0.0f || e.R > 1.0f || e.G < 0.0f || e.G > 1.0f || e.B < 0.0f || e.B > 1.0f
					|| e.FlareStrength < 0.0f || e.FlareStrength > 1.0f
					|| e.GroundStrength < 0.0f || e.GroundStrength > 1.0f) {
					all_valid = false;
				}
			}
		}
	}
	Check(all_valid, "all Tokyo specialty emitter channels stay within [0, 1]");

	// Rear_Facing_Gain(int facing_dir256): exact isometric camera-occlusion attenuation for rear bumper flares.
	// Dir256: 0=N, 32=NE, 64=E, 96=SE (toward camera -> rear occluded), 128=S, 160=SW, 192=W, 224=NW (away -> rear visible).
	{
		float const g_nw = Rear_Facing_Gain(224);
		float const g_n  = Rear_Facing_Gain(0);
		float const g_w  = Rear_Facing_Gain(192);
		float const g_se = Rear_Facing_Gain(96);
		float const g_s  = Rear_Facing_Gain(128);
		float const g_e  = Rear_Facing_Gain(64);
		float const g_ne = Rear_Facing_Gain(32);
		float const g_sw = Rear_Facing_Gain(160);
		Check(g_nw > 0.99f && g_n > 0.99f && g_w > 0.99f,
			"Rear_Facing_Gain returns ~1.0 when vehicle faces NW/N/W (rear faces camera)");
		Check(g_se < 0.01f && g_s < 0.01f && g_e < 0.01f,
			"Rear_Facing_Gain fades to 0.0 when vehicle faces SE/S/E (rear occluded by hood)");
		Check(g_ne > 0.05f && g_ne < 0.50f && std::fabs(g_ne - g_sw) < 1.0e-4f,
			"Rear_Facing_Gain is symmetric and softly attenuated on NE/SW broadside profiles");
		Check(std::fabs(Rear_Facing_Gain(-32) - g_nw) < 1.0e-5f
			&& std::fabs(Rear_Facing_Gain(256 + 96) - g_se) < 1.0e-5f,
			"Rear_Facing_Gain wraps negative and >= 256 angles cleanly mod 256");

		bool range_ok = true;
		for (int d = -256; d <= 512; ++d) {
			float const g = Rear_Facing_Gain(d);
			if (!std::isfinite(g) || g < 0.0f || g > 1.0f) {
				range_ok = false;
			}
		}
		Check(range_ok, "Rear_Facing_Gain stays finite and within [0, 1] across all angles");
	}

	// Blinker_Wave: crisp 1.4 Hz active/off turn-signal duty cycle and calm-mode softening.
	{
		float const on_v = Blinker_Wave(0.15, 1.40f, 0.0f, false);
		float const off_v = Blinker_Wave(0.55, 1.40f, 0.0f, false);
		float const calm_min = Blinker_Wave(0.75 / 0.70, 0.70f, 0.0f, true);
		Check(on_v > 0.95f && off_v < 0.01f, "Blinker_Wave alternates cleanly between full-on and off");
		Check(calm_min >= 0.19f && calm_min <= 1.0f, "Blinker_Wave softens cleanly in calm mode");
	}

	std::printf("%s\n", Failures == 0 ? "all checks passed" : "CHECKS FAILED");
	return Failures == 0 ? 0 : 1;
}
