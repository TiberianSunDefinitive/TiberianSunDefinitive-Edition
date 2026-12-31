/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

/*
 * Pure deterministic fixed-point ground vehicle dynamics (Q8/Q12 integer math, zero
 * transcendental calls) and render-only 3D suspension/attitude/recoil math. Simulation
 * helpers guarantee bit-exact lockstep agreement across peers; presentation helpers use
 * floats strictly for drawing and must never feed back into simulation state.
 */
namespace VehicleDynamics
{
	inline constexpr int Q8 = 256;
	inline constexpr int Q12 = 4096;
	inline constexpr int MAX_HOVER_DRIFT_LEP = 40;
	inline constexpr int MAX_HOVER_DRIFT_Q8 = MAX_HOVER_DRIFT_LEP * Q8;
	inline constexpr int HOVER_DOCK_ATTEN_LEP = 192;
	inline constexpr int WIND_CALM_THRESHOLD = 220;
	inline constexpr double PI = 3.14159265358979323846;

	// round(sin(i * 2*pi / 256) * 4096), index 0 = North/0 deg, 64 = East/90 deg.
	inline constexpr int16_t SIN_LUT_256[256] = {
		    0,  101,  201,  301,  401,  501,  601,  700,  799,  897,  995, 1092, 1189, 1285, 1380, 1474,
		 1567, 1660, 1751, 1842, 1931, 2019, 2106, 2191, 2276, 2359, 2440, 2520, 2598, 2675, 2751, 2824,
		 2896, 2967, 3035, 3102, 3166, 3229, 3290, 3349, 3406, 3461, 3513, 3564, 3612, 3659, 3703, 3745,
		 3784, 3822, 3857, 3889, 3920, 3948, 3973, 3996, 4017, 4036, 4052, 4065, 4076, 4085, 4091, 4095,
		 4096, 4095, 4091, 4085, 4076, 4065, 4052, 4036, 4017, 3996, 3973, 3948, 3920, 3889, 3857, 3822,
		 3784, 3745, 3703, 3659, 3612, 3564, 3513, 3461, 3406, 3349, 3290, 3229, 3166, 3102, 3035, 2967,
		 2896, 2824, 2751, 2675, 2598, 2520, 2440, 2359, 2276, 2191, 2106, 2019, 1931, 1842, 1751, 1660,
		 1567, 1474, 1380, 1285, 1189, 1092,  995,  897,  799,  700,  601,  501,  401,  301,  201,  101,
		    0, -101, -201, -301, -401, -501, -601, -700, -799, -897, -995,-1092,-1189,-1285,-1380,-1474,
		-1567,-1660,-1751,-1842,-1931,-2019,-2106,-2191,-2276,-2359,-2440,-2520,-2598,-2675,-2751,-2824,
		-2896,-2967,-3035,-3102,-3166,-3229,-3290,-3349,-3406,-3461,-3513,-3564,-3612,-3659,-3703,-3745,
		-3784,-3822,-3857,-3889,-3920,-3948,-3973,-3996,-4017,-4036,-4052,-4065,-4076,-4085,-4091,-4095,
		-4096,-4095,-4091,-4085,-4076,-4065,-4052,-4036,-4017,-3996,-3973,-3948,-3920,-3889,-3857,-3822,
		-3784,-3745,-3703,-3659,-3612,-3564,-3513,-3461,-3406,-3349,-3290,-3229,-3166,-3102,-3035,-2967,
		-2896,-2824,-2751,-2675,-2598,-2520,-2440,-2359,-2276,-2191,-2106,-2019,-1931,-1842,-1751,-1660,
		-1567,-1474,-1380,-1285,-1189,-1092, -995, -897, -799, -700, -601, -501, -401, -301, -201, -101,
	};

	enum class ChassisKind : uint8_t {
		LightWheeled = 0,
		Motorcycle = 1,
		HeavyWheeled = 2,
		Tracked = 3,
		Hover = 4,
		Walker = 5,
	};

	enum class SurfaceKind : uint8_t {
		Road = 0,
		Clear = 1,
		Rough = 2,
		MudOrSnow = 3,
		Ice = 4,
	};

	struct DriveStepInput {
		ChassisKind Chassis = ChassisKind::Tracked;
		int CurSpeedQ8 = 0;
		int FlatTargetQ8 = Q8;			// Terrain + health speed target without instant hill cut.
		int GradeDeltaLep = 0;			// destheight - unitheight in leptons (1 level = 104).
		int UphillRuleQ8 = 128;			// Rule->TrackedUphill / WheeledUphill scaled by Q8.
		int DownhillRuleQ8 = 282;		// Rule->TrackedDownhill / WheeledDownhill scaled by Q8.
		int EffectiveWeightQ8 = 3 * Q8;	// Weight + cargo load scaled by Q8.
		int SurfaceMuQ8 = Q8;			// Surface friction coefficient scaled by Q8.
		int TrackCapQ8 = Q8;			// Curved-track speed cap scaled by Q8.
		int StopDistLep = -1;			// Distance to final stop coord, or -1 if not stopping.
		int SlowdownDistance = 256;
		bool IsCrushing = false;
		bool IsSinking = false;
	};

	struct SuspensionParams {
		float OmegaN = 12.0f;			// Undamped natural angular frequency (rad/s).
		float Zeta = 0.55f;				// Damping ratio (<1 underdamped for authentic spring settle).
		float MaxPitchRad = 0.14f;
		float MaxRollRad = 0.14f;
		float MaxHeaveVox = 1.6f;
		float SquatGain = 0.040f;		// Nose-up pitch under positive acceleration.
		float DiveGain = 0.055f;		// Nose-down pitch under braking.
		float TurnRollGain = 0.06f;		// Roll in response to lateral cornering acceleration.
		float RecoilGain = 1.0f;		// Multiplier on weapon-fire hull angular impulse.
		float JounceGain = 0.35f;		// Rough terrain micro-jounce amplitude.
		float SlipYawMaxRad = 0.0f;		// Render-only oversteer slip angle on slick surfaces.
		bool LeanIntoTurn = false;		// True for motorcycles and hovercraft.
	};

	struct SuspensionInput {
		ChassisKind Chassis = ChassisKind::Tracked;
		SurfaceKind Surface = SurfaceKind::Clear;
		float SurfaceMu01 = 1.0f;
		double FwdSpeedLep = 0.0;
		double FwdAccelLep = 0.0;
		double YawDelta16 = 0.0;
		double MaxSpeedLep = 1.0;
		bool IsReverse = false;
		bool IsPowered = true;
		bool IsHoverResting = false;
		float WindGust01 = 0.0f;
		double PhaseSec = 0.0;
	};

	struct SuspensionState {
		float PitchRad = 0.0f;
		float PitchVel = 0.0f;
		float RollRad = 0.0f;
		float RollVel = 0.0f;
		float HeaveVox = 0.0f;
		float HeaveVel = 0.0f;
		float SlipYawRad = 0.0f;
		float BarrelRecoilVox = 0.0f;
	};

	// Deterministic integer square root for non-negative 64-bit inputs.
	inline int Isqrt64(int64_t n)
	{
		if (n <= 0) {
			return(0);
		}
		uint64_t value = static_cast<uint64_t>(n);
		uint64_t res = 0;
		uint64_t bit = uint64_t(1) << 62;
		while (bit > value) {
			bit >>= 2;
		}
		while (bit != 0) {
			if (value >= res + bit) {
				value -= res + bit;
				res = (res >> 1) + bit;
			} else {
				res >>= 1;
			}
			bit >>= 2;
		}
		return(static_cast<int>(res));
	}

	inline constexpr int Delta16(int from, int to)
	{
		return(static_cast<int>(static_cast<short>(static_cast<unsigned short>(to - from))));
	}

	// World XY forward unit vector in Q12 for DirType::Raw (0 = North (0,-1), 16384 = East (1,0)).
	inline void Heading_Unit_Q12(uint16_t facing16, int & out_fx, int & out_fy)
	{
		uint32_t const idx = (facing16 >> 8) & 0xFFu;
		uint32_t const next = (idx + 1u) & 0xFFu;
		int const frac = static_cast<int>(facing16 & 0xFFu);

		int const s0 = SIN_LUT_256[idx];
		int const s1 = SIN_LUT_256[next];
		int const c0 = SIN_LUT_256[(idx + 64u) & 0xFFu];
		int const c1 = SIN_LUT_256[(next + 64u) & 0xFFu];

		out_fx = s0 + ((s1 - s0) * frac) / 256;
		out_fy = -(c0 + ((c1 - c0) * frac) / 256);
	}

	// Dynamic effective weight in Q8 (256 = 1.0): Harvesters gain up to +45% at full ore,
	// transports gain up to +25% at full passenger load.
	inline int Effective_Weight_Q8(int base_weight_q8, int cargo_fill_q8, bool is_harvester, bool is_transport)
	{
		int const base = std::clamp(base_weight_q8, Q8 / 2, 10 * Q8);
		int const fill = std::clamp(cargo_fill_q8, 0, Q8);
		int bonus_q8 = 0;
		if (is_harvester && fill > 0) {
			bonus_q8 = static_cast<int>((int64_t(base) * 115 * fill) / (Q8 * Q8));
		} else if (is_transport && fill > 0) {
			bonus_q8 = static_cast<int>((int64_t(base) * 64 * fill) / (Q8 * Q8));
		}
		return(std::clamp(base + bonus_q8, Q8 / 2, 12 * Q8));
	}

	// Surface friction coefficient in Q8 (256 = 1.0 baseline clear ground).
	inline int Surface_Friction_Q8(SurfaceKind surface, int wetness_0_1000, int snow_0_1000)
	{
		switch (surface) {
			case SurfaceKind::Road:
				return(290);
			case SurfaceKind::Ice:
				return(104);
			case SurfaceKind::Rough: {
				int const weather = std::clamp(std::max(wetness_0_1000, snow_0_1000), 0, 1000);
				return(224 - (weather * 48) / 1000);
			}
			case SurfaceKind::MudOrSnow: {
				int const weather = std::clamp(std::max(wetness_0_1000, snow_0_1000), 0, 1000);
				return(232 - (weather * 64) / 1000);
			}
			case SurfaceKind::Clear:
			default: {
				int const weather = std::clamp(std::max(wetness_0_1000, snow_0_1000), 0, 1000);
				return(256 - (weather * 56) / 1000);
			}
		}
	}

	// Per-tick longitudinal acceleration and braking step in Q8 speed fraction,
	// scaled by archetype, effective mass, and surface traction.
	inline void Accel_Brake_Step_Q8(
		ChassisKind chassis,
		int eff_weight_q8,
		int surface_mu_q8,
		int & out_accel_q8,
		int & out_brake_q8)
	{
		int const w = std::clamp(eff_weight_q8, Q8 / 2, 12 * Q8);
		int const mu = std::clamp(surface_mu_q8, 80, 320);

		int base_accel = 18;
		int base_brake = 38;
		switch (chassis) {
			case ChassisKind::Motorcycle:
				base_accel = 34;
				base_brake = 62;
				break;
			case ChassisKind::LightWheeled:
				base_accel = 28;
				base_brake = 54;
				break;
			case ChassisKind::HeavyWheeled:
				base_accel = 18;
				base_brake = 38;
				break;
			case ChassisKind::Tracked:
			default:
				base_accel = 20;
				base_brake = 44;
				break;
		}

		// Inverse square-root mass scaling around Weight = 1.0 (Q8 = 256).
		int const mass_root_q8 = std::max(181, Isqrt64(int64_t(w) * Q8));
		int const mass_accel = std::max(4, static_cast<int>((int64_t(base_accel) * Q8) / mass_root_q8));
		int const mass_brake = std::max(8, static_cast<int>((int64_t(base_brake) * Q8) / mass_root_q8));

		// Traction scales launch and stopping authority while keeping a deterministic floor.
		out_accel_q8 = std::max(3, (mass_accel * (128 + mu / 2)) / Q8);
		out_brake_q8 = std::max(5, (mass_brake * (88 + (mu * 168) / Q8)) / Q8);
	}

	// Tracked curved-track speed cap in Q8 (1..2 straight, 3..12 curves).
	inline int Track_Turn_Cap_Q8(int tracknum, int eff_weight_q8, int surface_mu_q8)
	{
		if (tracknum <= 2 || tracknum >= 13) {
			return(Q8);
		}
		int const w = std::clamp(eff_weight_q8, Q8, 12 * Q8);
		int const mu = std::clamp(surface_mu_q8, 96, 290);
		bool const tight = (tracknum == 5 || tracknum == 6 || tracknum == 9 || tracknum == 10);
		int base = tight ? 192 : 222;
		int const mass_pen = std::clamp(((w - Q8) * (tight ? 18 : 12)) / (5 * Q8), 0, 24);
		int const slip_pen = (mu < Q8) ? (((Q8 - mu) * (tight ? 28 : 18)) / Q8) : 0;
		return(std::clamp(base - mass_pen - slip_pen, tight ? 140 : 172, Q8));
	}

	// Wheeled car-mode stopping distance scaled by surface traction (shorter on road, longer on ice/mud).
	inline int Wheeled_Stop_Distance(int base_stop_dist, int surface_mu_q8, int eff_weight_q8)
	{
		int const mu = std::clamp(surface_mu_q8, 104, 290);
		int const w = std::clamp(eff_weight_q8, Q8 / 2, 12 * Q8);
		int const mass_scale_q8 = std::clamp(224 + (w * 32) / Q8, 232, 352);
		int64_t const scaled = (int64_t(base_stop_dist) * Q8 * mass_scale_q8) / (int64_t(mu) * Q8);
		return(static_cast<int>(std::clamp<int64_t>(scaled, 160, 640)));
	}

	// Wheeled car-mode cornering fraction scaled by sqrt(mu) on slick surfaces.
	inline int Wheeled_Corner_Cap_Q8(int base_corner_q8, int surface_mu_q8, int floor_q8)
	{
		int const mu = std::clamp(surface_mu_q8, 104, 290);
		int const grip_root_q8 = Isqrt64(int64_t(mu) * Q8);
		int const scaled = static_cast<int>((int64_t(base_corner_q8) * grip_root_q8) / Q8);
		return(std::clamp(scaled, std::max(72, floor_q8 - 24), Q8));
	}

	// Deterministic per-tick longitudinal speed update for DriveLocomotionClass with momentum-carry
	// grade physics, tracked turn-bleed, surface traction, and smooth final-cell braking.
	inline int Step_Drive_Speed_Q8(DriveStepInput const & in)
	{
		if (in.IsSinking) {
			return(std::min(in.CurSpeedQ8, 26));
		}
		if (in.IsCrushing) {
			return(std::min(in.FlatTargetQ8, 51));
		}

		int const flat_target = std::clamp(in.FlatTargetQ8, 32, Q8);
		int const w = std::clamp(in.EffectiveWeightQ8, Q8 / 2, 12 * Q8);
		int const mu = std::clamp(in.SurfaceMuQ8, 96, 290);

		int accel_q8 = 0;
		int brake_q8 = 0;
		Accel_Brake_Step_Q8(in.Chassis, w, mu, accel_q8, brake_q8);

		// Compute steady-state grade target and grade pull/assist.
		int grade_target = flat_target;
		int grade_drag_q8 = 0;
		int grade_boost_q8 = 0;
		if (in.GradeDeltaLep > 0) {
			int const sev_q8 = std::clamp((in.GradeDeltaLep * Q8) / 104, 128, 512);
			int const rule_up = std::clamp(in.UphillRuleQ8, 96, Q8);
			// Heavy/loaded units lose up to an extra 14% steady uphill climb speed.
			int const mass_lug_q8 = std::clamp(256 - ((std::max(0, w - 2 * Q8) * 36) / (4 * Q8)), 216, 256);
			grade_target = static_cast<int>((int64_t(flat_target) * rule_up * mass_lug_q8) / (Q8 * Q8));
			grade_target = std::clamp(grade_target, std::min(92, flat_target), flat_target);
			grade_drag_q8 = std::clamp(4 + static_cast<int>((int64_t(w) * sev_q8) / (Q8 * 72)), 4, 26);
		} else if (in.GradeDeltaLep < 0) {
			int const sev_q8 = std::clamp((-in.GradeDeltaLep * Q8) / 104, 128, 512);
			int const rule_dn = std::clamp(in.DownhillRuleQ8, Q8, 320);
			grade_target = static_cast<int>((int64_t(flat_target) * rule_dn) / Q8);
			grade_target = std::clamp(grade_target, flat_target, 308);
			grade_boost_q8 = std::clamp(2 + static_cast<int>((int64_t(w) * sev_q8) / (Q8 * 160)), 2, 12);
		}

		// Apply curved-track cap and final-cell braking envelope.
		int const cap = std::clamp(in.TrackCapQ8, 0, Q8);
		int target = std::min(grade_target, cap);
		bool braking_for_stop = false;
		if (in.StopDistLep >= 0 && in.StopDistLep < in.SlowdownDistance) {
			int const stop_span = std::max(1, static_cast<int>((int64_t(in.SlowdownDistance) * Q8) / std::max(mu, 128)));
			int const stop_cap = std::max(56, Isqrt64((int64_t(in.StopDistLep) * 65536) / stop_span));
			if (stop_cap < target) {
				target = stop_cap;
				braking_for_stop = true;
			}
		}

		int cur = std::clamp(in.CurSpeedQ8, 0, 320);
		if (cur < target) {
			int step_up = accel_q8 + grade_boost_q8;
			if (in.GradeDeltaLep > 0) {
				step_up = std::max(2, (accel_q8 * 170) / Q8);
			} else if (in.Chassis == ChassisKind::Tracked && cur > 0 && !braking_for_stop) {
				step_up += accel_q8 / 3;
			}
			cur = std::min(target, cur + step_up);
		} else if (cur > target) {
			int step_dn = brake_q8;
			// Uphill momentum carry: bleed down against gravity instead of slamming brakes,
			// unless also braking for a corner or final stop.
			if (in.GradeDeltaLep > 0 && !braking_for_stop && target >= grade_target) {
				step_dn = std::min(brake_q8, grade_drag_q8);
			}
			cur = std::max(target, cur - std::max(2, step_dn));
		}

		return(std::clamp(cur, std::min(32, cap), 320));
	}

	// Approximate downhill heading (16-bit binary angle, 0 = North) for TS cell ramps 1..20.
	// Returns -1 on flat ground (ramp 0) or unknown ramp indices.
	inline int Ramp_Downhill_Dir16(int ramp)
	{
		switch (ramp) {
			case 1:  return(0x6000);	// SE downhill
			case 2:  return(0xA000);	// SW downhill
			case 3:  return(0xE000);	// NW downhill
			case 4:  return(0x2000);	// NE downhill
			case 5:  return(0x8000);	// S
			case 6:  return(0xC000);	// W
			case 7:  return(0x0000);	// N
			case 8:  return(0x4000);	// E
			case 9:  return(0x8000);
			case 10: return(0xC000);
			case 11: return(0x0000);
			case 12: return(0x4000);
			case 13: return(0x6000);
			case 14: return(0xA000);
			case 15: return(0xE000);
			case 16: return(0x2000);
			case 17: return(0x0000);
			case 18: return(0x4000);
			case 19: return(0x8000);
			case 20: return(0xC000);
			default: return(-1);
		}
	}

	// Deterministic sub-cell cushion drift update for HoverLocomotionClass.
	// Keeps drift strictly within MAX_HOVER_DRIFT_LEP of the reserved cell track and
	// smoothly zeroes offset inside HOVER_DOCK_ATTEN_LEP of arrival or on bridges/docks.
	inline void Step_Hover_Drift_Q8(
		uint16_t move_dir16,
		uint16_t prev_move_dir16,
		bool has_prev_dir,
		int speed_lep,
		int dist_to_dest_lep,
		bool is_powered,
		int ramp,
		int wind_dir8,
		int wind_speed_1024,
		bool suppress_drift,
		int & io_drift_x_q8,
		int & io_drift_y_q8,
		int & out_dx_lep,
		int & out_dy_lep)
	{
		int const old_x_lep = io_drift_x_q8 / Q8;
		int const old_y_lep = io_drift_y_q8 / Q8;

		if (suppress_drift) {
			io_drift_x_q8 = (io_drift_x_q8 * 160) / Q8;
			io_drift_y_q8 = (io_drift_y_q8 * 160) / Q8;
			if (std::abs(io_drift_x_q8) < 64) io_drift_x_q8 = 0;
			if (std::abs(io_drift_y_q8) < 64) io_drift_y_q8 = 0;
		} else {
			int add_x_q8 = 0;
			int add_y_q8 = 0;

			if (is_powered && speed_lep > 0) {
				if (has_prev_dir) {
					int const dyaw = std::clamp(Delta16(prev_move_dir16, move_dir16), -8192, 8192);
					if (std::abs(dyaw) > 128) {
						int fx = 0;
						int fy = 0;
						Heading_Unit_Q12(move_dir16, fx, fy);
						// Right-hand unit normal is (-fy, fx); positive dyaw (right turn) flings craft left (-right).
						int const rx = -fy;
						int const ry = fx;
						int const impulse_q8 = static_cast<int>((int64_t(-dyaw) * speed_lep * 36) / 8192);
						add_x_q8 += static_cast<int>((int64_t(rx) * impulse_q8) / Q12);
						add_y_q8 += static_cast<int>((int64_t(ry) * impulse_q8) / Q12);
					}
				}
				if (wind_speed_1024 > WIND_CALM_THRESHOLD) {
					int const gust = std::min(wind_speed_1024, 1024) - WIND_CALM_THRESHOLD;
					int const push_q8 = (gust * 260) / (1024 - WIND_CALM_THRESHOLD);
					uint16_t const wdir16 = static_cast<uint16_t>((wind_dir8 & 7) << 13);
					int wx = 0;
					int wy = 0;
					Heading_Unit_Q12(wdir16, wx, wy);
					add_x_q8 += static_cast<int>((int64_t(wx) * push_q8) / Q12);
					add_y_q8 += static_cast<int>((int64_t(wy) * push_q8) / Q12);
				}
			} else if (!is_powered && ramp != 0) {
				int const down16 = Ramp_Downhill_Dir16(ramp);
				if (down16 >= 0) {
					int dx = 0;
					int dy = 0;
					Heading_Unit_Q12(static_cast<uint16_t>(down16), dx, dy);
					add_x_q8 += (dx * 420) / Q12;
					add_y_q8 += (dy * 420) / Q12;
				}
			}

			int const damp = is_powered ? 216 : 232;
			io_drift_x_q8 = (io_drift_x_q8 * damp) / Q8 + add_x_q8;
			io_drift_y_q8 = (io_drift_y_q8 * damp) / Q8 + add_y_q8;

			int cap_q8 = MAX_HOVER_DRIFT_Q8;
			if (dist_to_dest_lep >= 0 && dist_to_dest_lep < HOVER_DOCK_ATTEN_LEP) {
				cap_q8 = static_cast<int>((int64_t(MAX_HOVER_DRIFT_Q8) * dist_to_dest_lep) / HOVER_DOCK_ATTEN_LEP);
			}
			int const mag = Isqrt64(int64_t(io_drift_x_q8) * io_drift_x_q8 + int64_t(io_drift_y_q8) * io_drift_y_q8);
			if (mag > cap_q8) {
				if (cap_q8 <= 0) {
					io_drift_x_q8 = 0;
					io_drift_y_q8 = 0;
				} else {
					io_drift_x_q8 = static_cast<int>((int64_t(io_drift_x_q8) * cap_q8) / mag);
					io_drift_y_q8 = static_cast<int>((int64_t(io_drift_y_q8) * cap_q8) / mag);
				}
			}
			if (std::abs(io_drift_x_q8) < 24 && add_x_q8 == 0) io_drift_x_q8 = 0;
			if (std::abs(io_drift_y_q8) < 24 && add_y_q8 == 0) io_drift_y_q8 = 0;
		}

		out_dx_lep = (io_drift_x_q8 / Q8) - old_x_lep;
		out_dy_lep = (io_drift_y_q8 / Q8) - old_y_lep;
	}

	// Deterministic walker stride-cadence + grade/footing speed multiplier in permille (1000 = 1.0).
	// Average cadence across the 8-tick cycle is exactly 1000 so flat-ground transit times stay balanced.
	inline int Mech_Speed_Permille(int total_frames_walked, int grade_delta_lep, int surface_mu_q8, bool is_heavy_walker)
	{
		static constexpr int GAIT_LIGHT[8] = { 910, 970, 1060, 1090, 1030, 960, 930, 1050 };
		static constexpr int GAIT_HEAVY[8] = { 860, 950, 1090, 1140, 1050, 930, 900, 1080 };
		int const phase = ((total_frames_walked % 8) + 8) % 8;
		int const gait_pm = is_heavy_walker ? GAIT_HEAVY[phase] : GAIT_LIGHT[phase];

		int grade_pm = 1000;
		if (grade_delta_lep > 0) {
			grade_pm = is_heavy_walker ? 820 : 860;
		} else if (grade_delta_lep < 0) {
			grade_pm = 1070;
		}

		int const mu = std::clamp(surface_mu_q8, 96, 290);
		int const footing_pm = std::clamp(780 + (mu * 220) / Q8, 840, 1020);
		int64_t const combined = (int64_t(gait_pm) * grade_pm * footing_pm) / 1000000LL;
		return(static_cast<int>(std::clamp<int64_t>(combined, 650, 1250)));
	}

	// ---- Presentation-only suspension, recoil, and slip math (floats, never sim-read) ----

	inline SuspensionParams Suspension_For(ChassisKind chassis)
	{
		switch (chassis) {
			case ChassisKind::Motorcycle:
				return(SuspensionParams{16.5f, 0.62f, 0.16f, 0.61f, 1.4f, 0.055f, 0.075f, 0.46f, 0.65f, 0.35f, 0.16f, true});
			case ChassisKind::LightWheeled:
				return(SuspensionParams{14.0f, 0.52f, 0.13f, 0.11f, 1.5f, 0.048f, 0.068f, 0.075f, 0.85f, 0.45f, 0.22f, false});
			case ChassisKind::HeavyWheeled:
				return(SuspensionParams{10.5f, 0.48f, 0.11f, 0.10f, 1.3f, 0.040f, 0.058f, 0.070f, 0.70f, 0.35f, 0.14f, false});
			case ChassisKind::Hover:
				return(SuspensionParams{7.5f, 0.45f, 0.15f, 0.21f, 1.6f, -0.055f, -0.070f, 0.19f, 0.90f, 0.20f, 0.12f, true});
			case ChassisKind::Walker:
				return(SuspensionParams{10.0f, 0.58f, 0.12f, 0.10f, 1.0f, 0.025f, 0.035f, 0.025f, 1.05f, 0.15f, 0.0f, false});
			case ChassisKind::Tracked:
			default:
				return(SuspensionParams{9.5f, 0.50f, 0.13f, 0.11f, 1.2f, 0.036f, 0.055f, 0.042f, 1.00f, 0.28f, 0.05f, false});
		}
	}

	// Projects weapon recoil along turret/fire direction relative to hull heading into
	// hull pitch velocity (nose-up on forward fire) and roll velocity (tips away on broadside).
	inline void Project_Recoil_Impulse(
		uint16_t body_facing16,
		uint16_t fire_facing16,
		float impulse_rad_s,
		float & out_pitch_vel,
		float & out_roll_vel)
	{
		double const rel_rad = static_cast<double>(Delta16(body_facing16, fire_facing16)) * (2.0 * PI / 65536.0);
		// Forward fire (rel=0): nose kicks up (+pitch). Broadside right (+pi/2): rolls left (+roll).
		out_pitch_vel = static_cast<float>(std::cos(rel_rad)) * impulse_rad_s;
		out_roll_vel = static_cast<float>(std::sin(rel_rad)) * impulse_rad_s * 1.15f;
	}

	/*
	 * A walker's springs. They run on the clock, this much faster than their own frequency says: a dip that lasts longer than a step
	 * would swim over the feet. And they are told only that the machine sets off or stops, not the ticks it loses at every cell or the
	 * uneven pace of its gait, which would make it nod all the way.
	 */
	inline constexpr float WALKER_SPRING_PACE = 3.0f;
	inline constexpr float WALKER_SET_OFF = 0.40f;		// Nose up, radians a second: about a degree at its highest.
	inline constexpr float WALKER_STOP = 0.46f;			// Nose down.

	inline void Note_Walker(SuspensionState & state, bool & walks, bool now, bool reverse)
	{
		if (now != walks) {
			float const push = now ? WALKER_SET_OFF : -WALKER_STOP;
			state.PitchVel = std::clamp(state.PitchVel + (reverse ? -push : push), -2.4f, 2.4f);
			walks = now;
		}
	}

	inline void Step_Spring(float & pos, float & vel, float target, float dt, float omega_n, float zeta, float limit)
	{
		if (dt <= 0.0f) {
			return;
		}
		int const steps = (dt > 0.02f) ? 3 : 1;
		float const h = dt / static_cast<float>(steps);
		float const k = omega_n * omega_n;
		float const c = 2.0f * zeta * omega_n;
		for (int i = 0; i < steps; ++i) {
			float const acc = k * (target - pos) - c * vel;
			vel += acc * h;
			pos += vel * h;
		}
		if (pos > limit) {
			pos = limit;
			if (vel > 0.0f) vel = 0.0f;
		} else if (pos < -limit) {
			pos = -limit;
			if (vel < 0.0f) vel = 0.0f;
		}
	}

	inline void Compute_Target_Suspension(
		SuspensionInput const & in,
		float & out_pitch_rad,
		float & out_roll_rad,
		float & out_heave_vox,
		float & out_slip_yaw_rad)
	{
		SuspensionParams const p = Suspension_For(in.Chassis);
		double const max_spd = std::max(1.0, in.MaxSpeedLep);
		double const spd_frac = std::clamp(in.FwdSpeedLep / max_spd, 0.0, 1.35);
		double const accel_norm = std::clamp(in.FwdAccelLep / std::max(2.0, max_spd * 0.28), -1.5, 1.5);

		if (in.Chassis == ChassisKind::Hover && (!in.IsPowered || in.IsHoverResting)) {
			out_pitch_rad = 0.0f;
			out_roll_rad = 0.0f;
			out_heave_vox = 0.0f;
			out_slip_yaw_rad = 0.0f;
			return;
		}

		// Squat on acceleration, dive on braking (Hover uses negative gains: pitches nose-down under thrust, flares up braking).
		float pitch = 0.0f;
		if (accel_norm >= 0.0) {
			pitch = static_cast<float>(accel_norm) * p.SquatGain;
		} else {
			pitch = static_cast<float>(accel_norm) * p.DiveGain;
		}
		if (in.Chassis == ChassisKind::Hover) {
			// Powered hovercraft holds a slight forward nose-down cruise tilt.
			pitch -= static_cast<float>(spd_frac) * 0.055f;
		}
		if (in.IsReverse) {
			pitch = -pitch;
		}

		// Lateral acceleration from speed * yaw rate (same physical law as BodyLean::Roll).
		double const signed_yaw = in.IsReverse ? -in.YawDelta16 : in.YawDelta16;
		double const omega = signed_yaw * (2.0 * PI / 65536.0);
		double const lat = (in.FwdSpeedLep * omega * 232.0) / (max_spd * max_spd);
		float roll = static_cast<float>(std::atan(std::tan(static_cast<double>(p.TurnRollGain)) * lat));
		if (p.LeanIntoTurn) {
			roll = -roll;
		}

		// Wind buffeting on powered hovercraft in storms.
		if (in.Chassis == ChassisKind::Hover && in.WindGust01 > 0.05f) {
			float const gust = std::clamp(in.WindGust01, 0.0f, 1.0f);
			roll += std::sin(static_cast<float>(in.PhaseSec * 2.9)) * 0.035f * gust;
			pitch += std::cos(static_cast<float>(in.PhaseSec * 2.1)) * 0.025f * gust;
		}

		// Subtle rough-terrain micro-jounce when moving fast off road.
		float heave = 0.0f;
		if (spd_frac > 0.15 && in.Surface != SurfaceKind::Road && in.Chassis != ChassisKind::Hover) {
			float const roughness = (in.Surface == SurfaceKind::Rough) ? 1.0f
				: (in.Surface == SurfaceKind::MudOrSnow) ? 0.70f : 0.35f;
			float const wave1 = std::sin(static_cast<float>(in.PhaseSec * 13.0));
			float const wave2 = std::cos(static_cast<float>(in.PhaseSec * 19.3));
			heave = (wave1 * 0.65f + wave2 * 0.35f) * p.JounceGain * roughness * static_cast<float>(spd_frac);
			pitch += wave2 * 0.014f * roughness * static_cast<float>(spd_frac);
		}

		// Render-only oversteer slip yaw when cornering fast on ice or wet mud.
		float slip_yaw = 0.0f;
		if (p.SlipYawMaxRad > 0.0f && spd_frac > 0.25 && in.SurfaceMu01 < 0.85f) {
			float const slick = std::clamp((0.85f - in.SurfaceMu01) / 0.45f, 0.0f, 1.0f);
			slip_yaw = std::clamp(static_cast<float>(-lat) * 0.16f * slick, -p.SlipYawMaxRad, p.SlipYawMaxRad);
		}

		out_pitch_rad = std::clamp(pitch, -p.MaxPitchRad, p.MaxPitchRad);
		out_roll_rad = std::clamp(roll, -p.MaxRollRad, p.MaxRollRad);
		out_heave_vox = std::clamp(heave, -p.MaxHeaveVox, p.MaxHeaveVox);
		out_slip_yaw_rad = slip_yaw;
	}

	inline void Step_Suspension(
		SuspensionState & state,
		SuspensionInput const & in,
		float dt_sec)
	{
		SuspensionParams const p = Suspension_For(in.Chassis);
		float target_pitch = 0.0f;
		float target_roll = 0.0f;
		float target_heave = 0.0f;
		float target_slip = 0.0f;
		Compute_Target_Suspension(in, target_pitch, target_roll, target_heave, target_slip);

		if (dt_sec > 0.0f) {
			Step_Spring(state.PitchRad, state.PitchVel, target_pitch, dt_sec, p.OmegaN, p.Zeta, p.MaxPitchRad);
			Step_Spring(state.RollRad, state.RollVel, target_roll, dt_sec, p.OmegaN * 0.95f, p.Zeta, p.MaxRollRad);
			Step_Spring(state.HeaveVox, state.HeaveVel, target_heave, dt_sec, p.OmegaN * 1.15f, p.Zeta + 0.08f, p.MaxHeaveVox);

			float const slip_alpha = 1.0f - std::exp(-8.5f * dt_sec);
			state.SlipYawRad += (target_slip - state.SlipYawRad) * slip_alpha;

			state.BarrelRecoilVox *= std::exp(-11.0f * dt_sec);
			if (std::fabs(state.BarrelRecoilVox) < 0.03f) {
				state.BarrelRecoilVox = 0.0f;
			}
		}
	}
}
