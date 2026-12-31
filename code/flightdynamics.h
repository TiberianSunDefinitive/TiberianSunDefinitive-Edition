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
 * Pure deterministic fixed-point flight dynamics and render-only 3D attitude math.
 * Simulation functions use integer Q8/Q12 arithmetic with zero transcendental calls
 * so every peer in a lockstep match agrees bit-for-bit. Attitude helpers use floats
 * strictly for presentation and must never feed back into simulation state.
 */
namespace FlightDynamics
{
	inline constexpr int Q8 = 256;
	inline constexpr int Q12 = 4096;
	inline constexpr int SEPARATION_RADIUS = 320;
	inline constexpr int DOCK_ATTEN_DIST = 384;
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

	enum class CraftKind : uint8_t {
		VTOL = 0,
		HTOL = 1,
		Dropship = 2,
		Jumpjet = 3,
		HunterSeeker = 4,
	};

	struct SimParams {
		int AccelPermille;
		int BrakePermille;
		int TurnSpeedBleedPermille;
		int MinTurnSpeedPermille;
		int VerticalAccelQ8;
		int MaxClimbQ8;
		int MaxDescentQ8;
		int WindSensitivityPermille;
		int SeparationStrengthQ8;
	};

	struct AttitudeInput {
		CraftKind Kind = CraftKind::VTOL;
		bool IsLanding = false;
		bool IsTakingOff = false;
		bool IsLoaded = false;
		double FwdSpeedLep = 0.0;
		double LatSpeedLep = 0.0;
		double VertSpeedLep = 0.0;
		double FwdAccelLep = 0.0;
		double YawDelta16 = 0.0;
		double MaxSpeedLep = 1.0;
		float TypePitchRad = 0.0f;
		float TypeRollRad = 0.0f;
		float WindGust01 = 0.0f;
		double PhaseSec = 0.0;
	};

	struct AttitudeResult {
		float PitchRad = 0.0f;
		float RollRad = 0.0f;
	};

	/// Deterministic integer square root for 64-bit non-negative inputs.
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

	/// World XY forward unit vector in Q12 for DirType::Raw (0 = North (0,-1), 16384 = East (1,0)).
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

	inline SimParams Params_For(CraftKind kind, bool is_loaded)
	{
		switch (kind) {
			case CraftKind::HTOL:
				return(SimParams{190, 220, 320, 620, 768, 20 * Q8, 24 * Q8, 60, 896});
			case CraftKind::Dropship:
				return(SimParams{280, 340, 0, 0, 640, 16 * Q8, 48 * Q8, 0, 0});
			case CraftKind::Jumpjet:
				return(SimParams{230, 300, 0, 0, 640, 16 * Q8, 16 * Q8, 140, 512});
			case CraftKind::HunterSeeker:
				return(SimParams{1000, 1000, 0, 0, 1024, 30 * Q8, 30 * Q8, 0, 0});
			case CraftKind::VTOL:
			default:
				if (is_loaded) {
					return(SimParams{135, 190, 0, 0, 768, 10 * Q8, 32 * Q8, 100, 768});
				}
				return(SimParams{210, 280, 0, 0, 768, 20 * Q8, 50 * Q8, 100, 768});
		}
	}

	/// Deterministic altitude stratification offset (-32, -16, 0, +16, +32 leptons).
	inline int Altitude_Band_Offset(int object_id)
	{
		int const slot = ((object_id % 5) + 5) % 5;
		return((slot - 2) * 16);
	}

	// Only the caller's pair of IDs is available before the separation vectors are summed.
	inline bool (*Share_Hover_Cell)(int, int) = nullptr;

	inline void Accumulate_Separation_Q8(
		int self_id,
		int other_id,
		int dx_from_other,
		int dy_from_other,
		int strength_q8,
		int & acc_x_q8,
		int & acc_y_q8)
	{
		if (strength_q8 <= 0) {
			return;
		}
		if (Share_Hover_Cell != nullptr && Share_Hover_Cell(self_id, other_id)) {
			strength_q8 /= 8;
		}
		if (dx_from_other == 0 && dy_from_other == 0) {
			int const lo_id = std::min(self_id, other_id);
			int const hi_id = std::max(self_id, other_id);
			uint16_t const tie_dir = static_cast<uint16_t>((((lo_id * 73) + (hi_id * 31)) & 0xFF) << 8);
			int fx = 0;
			int fy = 0;
			Heading_Unit_Q12(tie_dir, fx, fy);
			int const sign = (self_id < other_id) ? -1 : 1;
			acc_x_q8 += (fx * strength_q8 * sign) / Q12;
			acc_y_q8 += (fy * strength_q8 * sign) / Q12;
			return;
		}

		int64_t const d2 = int64_t(dx_from_other) * dx_from_other + int64_t(dy_from_other) * dy_from_other;
		int64_t const r2 = int64_t(SEPARATION_RADIUS) * SEPARATION_RADIUS;
		if (d2 >= r2) {
			return;
		}
		int const dist = std::max(1, Isqrt64(d2));
		int const weight = static_cast<int>((int64_t(SEPARATION_RADIUS - dist) * strength_q8) / SEPARATION_RADIUS);
		acc_x_q8 += static_cast<int>((int64_t(dx_from_other) * weight) / dist);
		acc_y_q8 += static_cast<int>((int64_t(dy_from_other) * weight) / dist);
	}

	inline void Clamp_Vector_Q8(int & vx_q8, int & vy_q8, int max_mag_q8)
	{
		if (max_mag_q8 <= 0) {
			vx_q8 = 0;
			vy_q8 = 0;
			return;
		}
		int const mag = Isqrt64(int64_t(vx_q8) * vx_q8 + int64_t(vy_q8) * vy_q8);
		if (mag > max_mag_q8) {
			vx_q8 = static_cast<int>((int64_t(vx_q8) * max_mag_q8) / mag);
			vy_q8 = static_cast<int>((int64_t(vy_q8) * max_mag_q8) / mag);
		}
	}

	inline void Compute_Wind_Push_Q8(
		CraftKind kind,
		int wind_dir8,
		int wind_speed_1024,
		int max_speed_lep,
		bool is_loaded,
		int & out_wx_q8,
		int & out_wy_q8)
	{
		out_wx_q8 = 0;
		out_wy_q8 = 0;
		if (wind_speed_1024 < WIND_CALM_THRESHOLD || max_speed_lep <= 0) {
			return;
		}
		SimParams const p = Params_For(kind, is_loaded);
		if (p.WindSensitivityPermille <= 0) {
			return;
		}
		int const clamped_wind = std::min(wind_speed_1024, 1024);
		int const gust_norm = clamped_wind - WIND_CALM_THRESHOLD;
		int64_t const push_mag_q8 = (int64_t(max_speed_lep) * Q8 * p.WindSensitivityPermille * gust_norm) / (1000LL * (1024 - WIND_CALM_THRESHOLD));
		uint16_t const dir16 = static_cast<uint16_t>((wind_dir8 & 7) << 13);
		int fx = 0;
		int fy = 0;
		Heading_Unit_Q12(dir16, fx, fy);
		out_wx_q8 = static_cast<int>((int64_t(fx) * push_mag_q8) / Q12);
		out_wy_q8 = static_cast<int>((int64_t(fy) * push_mag_q8) / Q12);
	}

	inline void Step_Horizontal(
		CraftKind kind,
		bool is_loaded,
		uint16_t facing16,
		int yaw_delta16,
		int desired_speed_lep,
		int dist_to_dest_lep,
		bool landing_or_docking,
		bool takeoff_roll,
		int sep_x_q8,
		int sep_y_q8,
		int wind_x_q8,
		int wind_y_q8,
		int & vx_q8,
		int & vy_q8,
		int & out_step_x,
		int & out_step_y,
		int & rem_x_q8,
		int & rem_y_q8)
	{
		if (kind == CraftKind::HunterSeeker || takeoff_roll) {
			int fx = 0;
			int fy = 0;
			Heading_Unit_Q12(facing16, fx, fy);
			vx_q8 = static_cast<int>((int64_t(fx) * desired_speed_lep * Q8) / Q12);
			vy_q8 = static_cast<int>((int64_t(fy) * desired_speed_lep * Q8) / Q12);
			rem_x_q8 = 0;
			rem_y_q8 = 0;
			int const tx = vx_q8;
			int const ty = vy_q8;
			out_step_x = tx / Q8;
			out_step_y = ty / Q8;
			rem_x_q8 = tx - out_step_x * Q8;
			rem_y_q8 = ty - out_step_y * Q8;
			return;
		}

		SimParams const p = Params_For(kind, is_loaded);
		int effective_speed_lep = std::max(0, desired_speed_lep);
		if (kind == CraftKind::HTOL && effective_speed_lep > 0 && p.TurnSpeedBleedPermille > 0) {
			int const abs_yaw = std::min(std::abs(yaw_delta16), 2048);
			int const bleed = (p.TurnSpeedBleedPermille * abs_yaw) / 2048;
			int const scale_pm = std::max(p.MinTurnSpeedPermille, 1000 - bleed);
			int const scaled_q8 = (effective_speed_lep * Q8 * scale_pm) / 1000;
			effective_speed_lep = std::max(1, (scaled_q8 + Q8 / 2) / Q8);
		}

		int fx = 0;
		int fy = 0;
		Heading_Unit_Q12(facing16, fx, fy);
		int tvx_q8 = static_cast<int>((int64_t(fx) * effective_speed_lep * Q8) / Q12);
		int tvy_q8 = static_cast<int>((int64_t(fy) * effective_speed_lep * Q8) / Q12);

		int adj_sep_x = sep_x_q8;
		int adj_sep_y = sep_y_q8;
		int adj_wind_x = wind_x_q8;
		int adj_wind_y = wind_y_q8;
		if (landing_or_docking) {
			if (dist_to_dest_lep <= 0) {
				adj_sep_x = adj_sep_y = adj_wind_x = adj_wind_y = 0;
			} else if (dist_to_dest_lep < DOCK_ATTEN_DIST) {
				adj_sep_x = static_cast<int>((int64_t(adj_sep_x) * dist_to_dest_lep) / DOCK_ATTEN_DIST);
				adj_sep_y = static_cast<int>((int64_t(adj_sep_y) * dist_to_dest_lep) / DOCK_ATTEN_DIST);
				adj_wind_x = static_cast<int>((int64_t(adj_wind_x) * dist_to_dest_lep) / DOCK_ATTEN_DIST);
				adj_wind_y = static_cast<int>((int64_t(adj_wind_y) * dist_to_dest_lep) / DOCK_ATTEN_DIST);
			}
		}

		tvx_q8 += adj_sep_x + adj_wind_x;
		tvy_q8 += adj_sep_y + adj_wind_y;

		int const prev_speed_q8 = Isqrt64(int64_t(vx_q8) * vx_q8 + int64_t(vy_q8) * vy_q8);
		int const desired_q8 = effective_speed_lep * Q8;
		int alpha = (desired_q8 < prev_speed_q8) ? p.BrakePermille : p.AccelPermille;
		if (landing_or_docking && dist_to_dest_lep < DOCK_ATTEN_DIST) {
			int const clamped_d = std::max(0, dist_to_dest_lep);
			int const dock_alpha = 850 - ((850 - alpha) * clamped_d) / DOCK_ATTEN_DIST;
			alpha = std::max(alpha, dock_alpha);
		}
		alpha = std::clamp(alpha, 1, 1000);

		vx_q8 += static_cast<int>((int64_t(tvx_q8 - vx_q8) * alpha) / 1000);
		vy_q8 += static_cast<int>((int64_t(tvy_q8 - vy_q8) * alpha) / 1000);

		int const base_max_q8 = std::max(effective_speed_lep, 1) * Q8;
		int const max_allowed_q8 = std::max(prev_speed_q8, static_cast<int>((int64_t(base_max_q8) * 1250) / 1000));
		Clamp_Vector_Q8(vx_q8, vy_q8, max_allowed_q8);

		if (desired_speed_lep == 0 && landing_or_docking && std::abs(vx_q8) < 32 && std::abs(vy_q8) < 32) {
			vx_q8 = 0;
			vy_q8 = 0;
			rem_x_q8 = 0;
			rem_y_q8 = 0;
		}

		int const tx = rem_x_q8 + vx_q8;
		int const ty = rem_y_q8 + vy_q8;
		out_step_x = tx / Q8;
		out_step_y = ty / Q8;
		rem_x_q8 = tx - out_step_x * Q8;
		rem_y_q8 = ty - out_step_y * Q8;
	}

	inline void Step_Vertical(
		CraftKind kind,
		bool is_loaded,
		bool is_landing,
		bool is_taking_off,
		bool is_retreating_dropship,
		int cur_z,
		int ground_z,
		int ahead_max_ground_z,
		int desired_agl,
		int & vz_q8,
		int & rem_z_q8,
		int & out_new_z)
	{
		(void)is_taking_off;
		SimParams const p = Params_For(kind, is_loaded);
		int const base_ground = is_landing ? ground_z : std::max(ground_z, ahead_max_ground_z);
		int target_z = base_ground + std::max(0, desired_agl);
		if (is_retreating_dropship && !is_landing) {
			target_z = std::max(cur_z, target_z);
		}

		int const err_z = target_z - cur_z;
		if (std::abs(err_z) <= 2 && std::abs(vz_q8) <= p.VerticalAccelQ8) {
			vz_q8 = 0;
			rem_z_q8 = 0;
			out_new_z = std::max(ground_z, target_z);
			return;
		}

		int max_down_q8 = p.MaxDescentQ8;
		if (is_landing && err_z < 0) {
			int const stop_cap_q8 = std::max(2 * Q8, Isqrt64(2LL * p.VerticalAccelQ8 * int64_t(-err_z) * Q8));
			max_down_q8 = std::min(max_down_q8, stop_cap_q8);
			if (kind == CraftKind::Dropship) {
				max_down_q8 = std::min(max_down_q8, std::min(48, (-err_z) / 20 + 10) * Q8);
			}
		}
		int const target_vz_q8 = std::clamp(err_z * 64, -max_down_q8, p.MaxClimbQ8);
		if (vz_q8 < target_vz_q8) {
			vz_q8 = std::min(target_vz_q8, vz_q8 + p.VerticalAccelQ8);
		} else if (vz_q8 > target_vz_q8) {
			vz_q8 = std::max(target_vz_q8, vz_q8 - p.VerticalAccelQ8);
		}

		int const tz = rem_z_q8 + vz_q8;
		int const step_z = tz / Q8;
		rem_z_q8 = tz - step_z * Q8;
		out_new_z = cur_z + step_z;

		if (out_new_z < ground_z || (is_landing && desired_agl == 0 && out_new_z <= ground_z + 4)) {
			out_new_z = ground_z;
			vz_q8 = 0;
			rem_z_q8 = 0;
		}
	}

	// Presentation sink for the existing crash record. Never read back by flight physics.
	inline void (*Note_Crash_Bank)(int, int) = nullptr;

	inline void Step_Crash(
		int current_rot,
		bool unpowered,
		int & vx_q8,
		int & vy_q8,
		int & vz_q8,
		int & rem_x_q8,
		int & rem_y_q8,
		int & rem_z_q8,
		int & out_dx,
		int & out_dy,
		int & out_dz)
	{
		int const side = (current_rot >= 0) ? 1 : -1;
		vx_q8 = (vx_q8 * 98) / 100;
		vy_q8 = (vy_q8 * 98) / 100;

		int const ax = std::clamp((side * -vy_q8) / 28, -192, 192);
		int const ay = std::clamp((side * vx_q8) / 28, -192, 192);
		vx_q8 += ax;
		vy_q8 += ay;

		// Unpowered (EMP / ion storm) craft drop sharply like stock Riser += 3 so stunned craft cannot ride out the fall.
		int const gravity_q8 = unpowered ? 768 : 320 + std::clamp(-vz_q8 / 16, 0, 192);
		int const term_vz_q8 = unpowered ? (-40 * Q8) : (-24 * Q8);
		vz_q8 = std::max(vz_q8 - gravity_q8, term_vz_q8);

		int const tx = rem_x_q8 + vx_q8;
		int const ty = rem_y_q8 + vy_q8;
		int const tz = rem_z_q8 + vz_q8;
		out_dx = tx / Q8;
		out_dy = ty / Q8;
		out_dz = tz / Q8;
		rem_x_q8 = tx - out_dx * Q8;
		rem_y_q8 = ty - out_dy * Q8;
		rem_z_q8 = tz - out_dz * Q8;
	}

	/// Render-only target attitude: +PitchRad pitches nose down, +RollRad rolls right wing down.
	inline AttitudeResult Compute_Target_Attitude(AttitudeInput const & in)
	{
		AttitudeResult out;
		double const max_spd = std::max(in.MaxSpeedLep, 1.0);
		double const fwd_ratio = std::clamp(in.FwdSpeedLep / max_spd, -0.5, 1.3);
		double const omega = in.YawDelta16 * (2.0 * PI / 65536.0);

		if (in.Kind == CraftKind::HTOL) {
			double const path_pitch = -std::atan2(in.VertSpeedLep, std::max(std::abs(in.FwdSpeedLep), 6.0)) * 0.85;
			out.PitchRad = static_cast<float>(std::clamp(path_pitch, -0.42, 0.32));

			double const turn_norm = (std::max(0.0, in.FwdSpeedLep) * omega) / max_spd;
			double const bank = std::atan(turn_norm * 10.0);
			out.RollRad = static_cast<float>(std::clamp(bank, -0.72, 0.72));
		} else {
			double const base_pitch = (in.TypePitchRad > 0.0f ? in.TypePitchRad : 0.14f) * std::max(0.0, fwd_ratio);
			double const accel_pitch = in.FwdAccelLep * (in.Kind == CraftKind::Dropship ? 0.045 : 0.055);
			double const climb_pitch = -std::atan2(in.VertSpeedLep, std::max(std::abs(in.FwdSpeedLep), 4.0)) * 0.25;
			double const pitch = base_pitch + accel_pitch + climb_pitch;
			out.PitchRad = static_cast<float>(std::clamp(pitch, -0.38, 0.34));

			double const max_bank = (in.Kind == CraftKind::Dropship) ? 0.24 : (in.IsLoaded ? 0.32 : 0.48);
			double const turn_gain = (in.Kind == CraftKind::Dropship) ? 5.0 : (in.IsLoaded ? 6.0 : 8.5);
			double const bank_turn = std::atan(((std::max(0.0, in.FwdSpeedLep) * omega) / max_spd) * turn_gain);
			double const bank_slide = (in.LatSpeedLep / max_spd) * 0.22;
			out.RollRad = static_cast<float>(std::clamp(bank_turn + bank_slide, -max_bank, max_bank));
		}

		float const gust = std::clamp(in.WindGust01, 0.0f, 1.0f);
		if (gust > 0.01f && !in.IsLanding && !in.IsTakingOff && in.Kind != CraftKind::Dropship) {
			float const p_turb = static_cast<float>(std::sin(in.PhaseSec * 2.7) * 0.025 * gust);
			float const r_turb = static_cast<float>(std::sin(in.PhaseSec * 3.9 + 1.1) * 0.040 * gust);
			out.PitchRad += p_turb;
			out.RollRad += r_turb;
		}
		return(out);
	}

	inline AttitudeResult Smooth_Attitude(AttitudeResult const & current, AttitudeResult const & target, float dt_sec, float rate_hz)
	{
		float const dt = std::clamp(dt_sec, 0.0f, 0.1f);
		if (dt <= 0.0f || rate_hz <= 0.0f) {
			return(current);
		}
		float const blend = 1.0f - std::exp(-rate_hz * dt);
		return(AttitudeResult{
			current.PitchRad + (target.PitchRad - current.PitchRad) * blend,
			current.RollRad + (target.RollRad - current.RollRad) * blend,
		});
	}
}
