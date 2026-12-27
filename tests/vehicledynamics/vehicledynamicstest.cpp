/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "vehicledynamics.h"

#include <cmath>
#include <cstdio>

namespace
{
	int g_Failures = 0;

	void Check(bool ok, char const * msg)
	{
		if (!ok) {
			std::printf("FAIL: %s\n", msg);
			++g_Failures;
		}
	}
}


int main(void)
{
	using namespace VehicleDynamics;

	// 1. Dynamic effective mass: empty vs loaded Harvester and APC.
	int const harv_empty = Effective_Weight_Q8(896, 0, true, false);		// 3.5
	int const harv_full = Effective_Weight_Q8(896, Q8, true, false);		// ~5.07
	Check(harv_empty == 896, "Empty harvester keeps base weight");
	Check(harv_full > 1250 && harv_full < 1350, "Full harvester gains ~45% mass");
	int const apc_empty = Effective_Weight_Q8(768, 0, false, true);
	int const apc_full = Effective_Weight_Q8(768, Q8, false, true);
	Check(apc_full > apc_empty && apc_full == 960, "Full transport gains +25% mass");

	// 2. Surface traction hierarchy: Road > Clear > Rough > Wet/Snow > Ice.
	int const mu_road = Surface_Friction_Q8(SurfaceKind::Road, 0, 0);
	int const mu_clear = Surface_Friction_Q8(SurfaceKind::Clear, 0, 0);
	int const mu_rough = Surface_Friction_Q8(SurfaceKind::Rough, 0, 0);
	int const mu_mud = Surface_Friction_Q8(SurfaceKind::MudOrSnow, 800, 0);
	int const mu_ice = Surface_Friction_Q8(SurfaceKind::Ice, 0, 0);
	Check(mu_road > mu_clear && mu_clear > mu_rough && mu_rough > mu_mud && mu_mud > mu_ice,
		"Friction hierarchy strictly ordered Road > Clear > Rough > Mud > Ice");

	// 3. Mass and traction scaling for acceleration and braking.
	int acc_buggy = 0, brk_buggy = 0;
	int acc_tank = 0, brk_tank = 0;
	int acc_harv_full = 0, brk_harv_full = 0;
	int acc_ice = 0, brk_ice = 0;
	Accel_Brake_Step_Q8(ChassisKind::LightWheeled, Q8, mu_clear, acc_buggy, brk_buggy);
	Accel_Brake_Step_Q8(ChassisKind::Tracked, 896, mu_clear, acc_tank, brk_tank);
	Accel_Brake_Step_Q8(ChassisKind::Tracked, harv_full, mu_clear, acc_harv_full, brk_harv_full);
	Accel_Brake_Step_Q8(ChassisKind::LightWheeled, Q8, mu_ice, acc_ice, brk_ice);
	Check(acc_buggy > acc_tank && acc_tank > acc_harv_full, "Light wheeled accelerates faster than tank, faster than loaded harvester");
	Check(brk_buggy > brk_ice && acc_buggy > acc_ice, "Ice reduces both acceleration and braking authority");

	// 4. Wheeled stopping distance & cornering cap on Road vs Ice.
	int const stop_road = Wheeled_Stop_Distance(256, mu_road, Q8);
	int const stop_ice = Wheeled_Stop_Distance(256, mu_ice, Q8);
	Check(stop_ice > stop_road * 2, "Wheeled stopping distance is >2x longer on ice than on paved road");
	int const corn_road = Wheeled_Corner_Cap_Q8(200, mu_road, 112);
	int const corn_ice = Wheeled_Corner_Cap_Q8(200, mu_ice, 112);
	Check(corn_road > corn_ice, "Wheeled corner speed cap drops on ice");

	// 5. Tracked curved-track turn bleed.
	int const cap_straight = Track_Turn_Cap_Q8(1, 896, mu_clear);
	int const cap_gentle = Track_Turn_Cap_Q8(3, 896, mu_clear);
	int const cap_tight = Track_Turn_Cap_Q8(5, 896, mu_clear);
	int const cap_tight_ice = Track_Turn_Cap_Q8(5, 896, mu_ice);
	Check(cap_straight == Q8 && cap_gentle < cap_straight && cap_tight < cap_gentle && cap_tight_ice < cap_tight,
		"Tracked turn cap drops monotonically straight > gentle > tight > tight on ice");

	// 6. Momentum-carry hill torque: fast light vehicle bleeds smoothly instead of instant 50% snap.
	DriveStepInput hill{};
	hill.Chassis = ChassisKind::LightWheeled;
	hill.CurSpeedQ8 = Q8;
	hill.FlatTargetQ8 = Q8;
	hill.GradeDeltaLep = 104;
	hill.UphillRuleQ8 = 128;
	hill.DownhillRuleQ8 = 307;
	hill.EffectiveWeightQ8 = Q8;
	hill.SurfaceMuQ8 = mu_clear;
	hill.TrackCapQ8 = Q8;
	hill.StopDistLep = -1;
	int const tick1 = Step_Drive_Speed_Q8(hill);
	Check(tick1 < Q8 && tick1 > 220, "Light vehicle carries momentum into uphill rise instead of instant 50% cut");

	// Heavy loaded harvester lugs further on sustained climb than empty harvester.
	int spd_empty = Q8;
	int spd_full = Q8;
	for (int t = 0; t < 40; ++t) {
		DriveStepInput he = hill;
		he.Chassis = ChassisKind::Tracked;
		he.CurSpeedQ8 = spd_empty;
		he.EffectiveWeightQ8 = harv_empty;
		spd_empty = Step_Drive_Speed_Q8(he);

		DriveStepInput hf = he;
		hf.CurSpeedQ8 = spd_full;
		hf.EffectiveWeightQ8 = harv_full;
		spd_full = Step_Drive_Speed_Q8(hf);
	}
	Check(spd_full < spd_empty && spd_full >= 92, "Loaded harvester settles slower on sustained climb without stalling");

	// 7. Smooth final-cell stopping envelope decelerates cleanly without hitting zero.
	DriveStepInput stop_in = hill;
	stop_in.Chassis = ChassisKind::Tracked;
	stop_in.GradeDeltaLep = 0;
	stop_in.EffectiveWeightQ8 = 896;
	stop_in.CurSpeedQ8 = Q8;
	stop_in.StopDistLep = 128;
	int const stop_t1 = Step_Drive_Speed_Q8(stop_in);
	stop_in.CurSpeedQ8 = stop_t1;
	stop_in.StopDistLep = 24;
	int const stop_t2 = Step_Drive_Speed_Q8(stop_in);
	Check(stop_t1 < Q8 && stop_t2 < stop_t1 && stop_t2 >= 56, "Final-cell braking decelerates smoothly and keeps settle floor");

	// 8. Hovercraft sub-cell cushion drift: outward corner fling, strict clamp, docking attenuation, downhill unpowered slide.
	int hx = 0, hy = 0, dx = 0, dy = 0;
	for (int t = 0; t < 15; ++t) {
		Step_Hover_Drift_Q8(0x4000, 0x2000, true, 16, 600, true, 0, 0, 0, false, hx, hy, dx, dy);
	}
	int const drift_mag = Isqrt64(int64_t(hx) * hx + int64_t(hy) * hy);
	Check(drift_mag > 2 * Q8 && drift_mag <= MAX_HOVER_DRIFT_Q8, "Hover turn builds bounded outward cushion drift");
	// Near destination, drift attenuates cleanly to zero.
	for (int t = 0; t < 20; ++t) {
		Step_Hover_Drift_Q8(0x4000, 0x4000, true, 10, 0, true, 0, 0, 0, false, hx, hy, dx, dy);
	}
	Check(hx == 0 && hy == 0, "Hover drift zeroes cleanly at arrival");

	// Unpowered hovercraft on ramp slides downhill.
	int uhx = 0, uhy = 0, udx = 0, udy = 0;
	for (int t = 0; t < 10; ++t) {
		Step_Hover_Drift_Q8(0x0000, 0x0000, false, 0, 500, false, 5, 0, 0, false, uhx, uhy, udx, udy);
	}
	Check(uhy > 0, "Unpowered hovercraft on south-sloping ramp drifts southward");

	// 9. Walker gait cadence averages exactly 1000 on level clear ground and slows uphill.
	int sum_light = 0;
	int sum_heavy = 0;
	for (int f = 0; f < 8; ++f) {
		sum_light += Mech_Speed_Permille(f, 0, mu_clear, false);
		sum_heavy += Mech_Speed_Permille(f, 0, mu_clear, true);
	}
	Check(sum_light == 8000 && sum_heavy == 8000, "Walker gait cadence has exact 1.000 cycle average on level clear ground");
	Check(Mech_Speed_Permille(0, 104, mu_clear, true) < Mech_Speed_Permille(0, 0, mu_clear, true), "Heavy walker slows uphill");
	Check(Mech_Speed_Permille(0, -104, mu_clear, true) > Mech_Speed_Permille(0, 0, mu_clear, true), "Heavy walker speeds up downhill");

	// 10. Azimuthal weapon-fire hull recoil projection.
	float pv = 0.0f, rv = 0.0f;
	Project_Recoil_Impulse(0x0000, 0x0000, 1.0f, pv, rv);
	Check(pv > 0.95f && std::fabs(rv) < 0.05f, "Forward shot pitches nose up with zero roll");
	Project_Recoil_Impulse(0x0000, 0x4000, 1.0f, pv, rv);
	Check(std::fabs(pv) < 0.05f && rv > 1.0f, "Right broadside shot rolls hull left away from muzzle");
	Project_Recoil_Impulse(0x0000, 0xC000, 1.0f, pv, rv);
	Check(std::fabs(pv) < 0.05f && rv < -1.0f, "Left broadside shot rolls hull right away from muzzle");

	// 11. Damped suspension oscillator responds to impulse, overshoots/damps, and settles to zero.
	SuspensionState s{};
	s.PitchVel = 1.4f;
	s.BarrelRecoilVox = 2.5f;
	SuspensionInput si{};
	si.Chassis = ChassisKind::Tracked;
	si.MaxSpeedLep = 16.0;
	float peak_pitch = 0.0f;
	for (int i = 0; i < 180; ++i) {
		Step_Suspension(s, si, 1.0f / 60.0f);
		peak_pitch = std::max(peak_pitch, s.PitchRad);
	}
	Check(peak_pitch > 0.04f && std::fabs(s.PitchRad) < 0.002f && s.BarrelRecoilVox == 0.0f,
		"Damped spring suspension kicks on firing impulse and settles back to rest");

	// Hovercraft leans into right turn and pitches nose-down under forward speed.
	SuspensionInput hi{};
	hi.Chassis = ChassisKind::Hover;
	hi.FwdSpeedLep = 16.0;
	hi.MaxSpeedLep = 16.0;
	hi.YawDelta16 = 1200.0;
	float hp = 0.0f, hr = 0.0f, hh = 0.0f, hsy = 0.0f;
	Compute_Target_Suspension(hi, hp, hr, hh, hsy);
	Check(hp < -0.03f && hr < -0.02f, "Hovercraft pitches nose-down in cruise and banks inward into right turn");

	// Wheeled vehicle develops slip yaw on ice while cornering fast.
	SuspensionInput wi{};
	wi.Chassis = ChassisKind::LightWheeled;
	wi.Surface = SurfaceKind::Ice;
	wi.SurfaceMu01 = 0.40f;
	wi.FwdSpeedLep = 22.0;
	wi.MaxSpeedLep = 24.0;
	wi.YawDelta16 = 1600.0;
	float wp = 0.0f, wr = 0.0f, wh = 0.0f, wsy = 0.0f;
	Compute_Target_Suspension(wi, wp, wr, wh, wsy);
	Check(wr > 0.01f && std::fabs(wsy) > 0.01f, "Wheeled car rolls out of right turn and shows oversteer slip yaw on ice");

	if (g_Failures == 0) {
		std::printf("PASS: VehicleDynamicsTest\n");
	}
	return(g_Failures == 0 ? 0 : 1);
}
