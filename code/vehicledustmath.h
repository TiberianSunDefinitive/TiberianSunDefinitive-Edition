/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure classification, surface palette, lighting, and massing coalescence math
// for non-sync vehicle movement dust and hover downwash. Compiled standalone by
// tests/vehicledust without engine headers.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace VehicleDustMath
{
	enum SpeedKind : int {
		SPEED_KIND_OTHER = 0,
		SPEED_KIND_WHEEL = 1,
		SPEED_KIND_TRACK = 2,
		SPEED_KIND_AMPHIBIOUS = 3,
		SPEED_KIND_HOVER = 4,
		SPEED_KIND_FLOAT = 5
	};

	enum SurfaceKind : int {
		SURF_NONE = 0,
		SURF_DIRT = 1,
		SURF_SAND = 2,
		SURF_GRASS = 3,
		SURF_TIBERIUM = 4,
		SURF_WEEDS = 5,
		SURF_ROAD = 6,
		SURF_ICE = 7,
		SURF_SNOW = 8
	};

	// Matches TechnoTypeClass::_Scale_To_256 for INI Speed= comparisons against MaxSpeed.
	inline constexpr int Scale_Speed_To_256(int ini_speed) noexcept
	{
		int const clamped = (ini_speed < 0) ? 0 : ((ini_speed > 100) ? 100 : ini_speed);
		int const scaled = (clamped * 256) / 100;
		return (scaled > 255) ? 255 : scaled;
	}

	inline constexpr int TRACK_FAST_SPEED_256 = Scale_Speed_To_256(6);	// Speed=6 -> 15.

	inline constexpr float WHEEL_K = 1.00f;
	inline constexpr float TRACK_FAST_K = 0.58f;
	inline constexpr float TRACK_HEAVY_K = 0.34f;
	inline constexpr float HARVEST_K = 0.30f;
	inline constexpr float PIVOT_K = 0.28f;

	inline constexpr float EMIT_MARGIN_PX = 240.0f;

	inline constexpr float CONVOY_VEIL_A = 0.28f;
	inline constexpr float CONVOY_VEIL_R0_PX = 24.0f;
	inline constexpr float CONVOY_VEIL_R1_PX = 46.0f;
	inline constexpr float CONVOY_VEIL_LIFE_S = 1.75f;

	struct VehicleProfile
	{
		float Strength = 0.0f;
		float LoftScale = 1.0f;
		bool Eligible = false;
		bool CanPivotDust = false;
	};

	inline VehicleProfile Classify_Vehicle(
		bool considered_vehicle,
		bool is_train,
		bool is_limpet,
		bool is_flyer,
		bool is_hover_or_float,
		bool is_walker,
		bool can_leave_marks,
		bool suppress_dry_dust,
		bool is_harvester,
		SpeedKind speed_kind,
		int max_speed_256) noexcept
	{
		VehicleProfile out{};
		if (!considered_vehicle || is_train || is_limpet || is_flyer || is_hover_or_float
			|| is_walker || !can_leave_marks || suppress_dry_dust) {
			return out;
		}
		if (is_harvester) {
			out.Strength = HARVEST_K;
			out.LoftScale = 0.65f;
			out.Eligible = true;
			out.CanPivotDust = (speed_kind == SPEED_KIND_TRACK || speed_kind == SPEED_KIND_AMPHIBIOUS);
			return out;
		}
		if (speed_kind == SPEED_KIND_WHEEL) {
			out.Strength = WHEEL_K;
			out.LoftScale = 1.05f;
			out.Eligible = true;
			return out;
		}
		if (speed_kind == SPEED_KIND_TRACK || speed_kind == SPEED_KIND_AMPHIBIOUS) {
			bool const fast = (max_speed_256 >= TRACK_FAST_SPEED_256);
			out.Strength = fast ? TRACK_FAST_K : TRACK_HEAVY_K;
			out.LoftScale = fast ? 0.85f : 0.55f;
			out.Eligible = true;
			out.CanPivotDust = true;
			return out;
		}
		return out;
	}

	struct EmitterOffsets
	{
		float BackLeptons = 70.0f;
		float LateralLeptons = 40.0f;	// Signed: >0 right (+64 Dir256), <0 left (+192 Dir256).
		bool SingleStream = false;
	};

	inline EmitterOffsets Emitter_Layout(short gauge_left, short gauge_right, int max_size_px, int side_bit) noexcept
	{
		EmitterOffsets out{};
		out.BackLeptons = (max_size_px > 0)
			? std::clamp(46.0f + static_cast<float>(max_size_px) * 0.72f, 54.0f, 106.0f)
			: 70.0f;

		int const span = std::abs(static_cast<int>(gauge_left) - static_cast<int>(gauge_right));
		if (span <= 6) {
			out.SingleStream = true;
			// Gauge convention: positive = left, negative = right; negate so positive means right.
			out.LateralLeptons = -0.5f * static_cast<float>(static_cast<int>(gauge_left) + static_cast<int>(gauge_right));
			return out;
		}

		float const half_span = std::clamp(0.5f * static_cast<float>(span), 22.0f, 92.0f);
		out.LateralLeptons = (side_bit != 0) ? half_span : -half_span;
		return out;
	}

	struct SlipBoost
	{
		float StrengthMul = 1.0f;
		float OutwardSpeedLpt = 0.0f;
		int OutwardSign = 0;	// +1 throw right of travel, -1 throw left of travel.
	};

	// signed_turn_dir256: signed shortest Dir256 heading delta this tick (-128..127; >0 turning clockwise/right).
	inline SlipBoost Slip_Response(int signed_turn_dir256, float speed_lpt, float min_speed_lpt) noexcept
	{
		SlipBoost out{};
		int const mag = std::abs(signed_turn_dir256);
		if (mag < 2 || speed_lpt < min_speed_lpt) {
			return out;
		}
		float const turn_k = std::clamp(static_cast<float>(mag - 1) / 9.0f, 0.0f, 1.0f);
		float const spd_k = std::clamp(speed_lpt / 16.0f, 0.35f, 1.0f);
		float const slip = turn_k * spd_k;
		out.StrengthMul = 1.0f + 0.35f * slip;
		out.OutwardSpeedLpt = 26.0f * slip;
		// Turning clockwise (+delta) throws roost toward the left (-1), and vice versa.
		out.OutwardSign = (signed_turn_dir256 > 0) ? -1 : 1;
		return out;
	}

	struct SurfaceStyle
	{
		float R = 0.62f;
		float G = 0.55f;
		float B = 0.42f;
		float AlphaScale = 0.0f;
		bool IsSnow = false;
		bool Emits = false;
	};

	inline SurfaceStyle Surface_Look(SurfaceKind kind) noexcept
	{
		switch (kind) {
			case SURF_SNOW:
				return SurfaceStyle{ 0.92f, 0.94f, 0.98f, 0.52f, true, true };
			case SURF_ICE:
				return SurfaceStyle{ 0.88f, 0.92f, 0.97f, 0.26f, true, true };
			case SURF_SAND:
				return SurfaceStyle{ 0.72f, 0.63f, 0.46f, 1.12f, false, true };
			case SURF_GRASS:
				return SurfaceStyle{ 0.54f, 0.46f, 0.34f, 0.78f, false, true };
			case SURF_TIBERIUM:
				return SurfaceStyle{ 0.54f, 0.61f, 0.41f, 0.92f, false, true };
			case SURF_WEEDS:
				return SurfaceStyle{ 0.63f, 0.52f, 0.37f, 0.95f, false, true };
			case SURF_ROAD:
				return SurfaceStyle{ 0.60f, 0.56f, 0.50f, 0.22f, false, true };
			case SURF_DIRT:
				return SurfaceStyle{ 0.62f, 0.55f, 0.42f, 1.00f, false, true };
			default:
				return SurfaceStyle{};
		}
	}

	struct ShadedDust
	{
		float R = 0.0f;
		float G = 0.0f;
		float B = 0.0f;
		float AlphaMul = 1.0f;
	};

	// Combines global day/dusk/night terrain shade, warm low-sun chromaticity (dusk/dawn), and local lamp pools.
	inline ShadedDust Shade_Lit_Dust(
		float const base_rgb[3],
		float const night_shade[3],
		bool sun_active,
		float const sun_rgb[3],
		float cell_shade) noexcept
	{
		float const night_luma = std::clamp(
			0.30f * night_shade[0] + 0.59f * night_shade[1] + 0.11f * night_shade[2],
			0.0f, 1.5f);
		float const local_shade = std::clamp(cell_shade, 0.0f, 1.5f);
		float const lamp_lift = std::max(0.0f, local_shade - night_luma) * 0.72f;

		float sun_chroma[3] = { 1.0f, 1.0f, 1.0f };
		if (sun_active) {
			float const sun_luma = std::max(0.30f * sun_rgb[0] + 0.59f * sun_rgb[1] + 0.11f * sun_rgb[2], 0.10f);
			float const sun_share = 0.35f * std::clamp(night_luma, 0.0f, 1.0f);
			for (int c = 0; c < 3; ++c) {
				float const norm = std::clamp(sun_rgb[c] / sun_luma, 0.75f, 1.35f);
				sun_chroma[c] = 1.0f + (norm - 1.0f) * sun_share;
			}
		}

		ShadedDust out{};
		float const lit_rgb[3] = {
			std::clamp((night_shade[0] + lamp_lift) * sun_chroma[0], 0.08f, 1.35f),
			std::clamp((night_shade[1] + lamp_lift) * sun_chroma[1], 0.08f, 1.35f),
			std::clamp((night_shade[2] + lamp_lift) * sun_chroma[2], 0.08f, 1.35f)
		};
		out.R = std::clamp(base_rgb[0] * lit_rgb[0], 0.0f, 1.0f);
		out.G = std::clamp(base_rgb[1] * lit_rgb[1], 0.0f, 1.0f);
		out.B = std::clamp(base_rgb[2] * lit_rgb[2], 0.0f, 1.0f);

		float const eff_luma = std::clamp(night_luma + lamp_lift, 0.0f, 1.0f);
		out.AlphaMul = std::clamp(0.45f + 0.55f * eff_luma, 0.45f, 1.0f);
		return out;
	}

	// Water spray/foam brightness at dusk and night (matches AmphibFX's 0.28 floor so wakes never glow white at night).
	inline float Water_Night_Shade(float night_luma, float cell_shade) noexcept
	{
		float const eff = std::max(std::clamp(night_luma, 0.0f, 1.2f), std::clamp(cell_shade, 0.0f, 1.2f) * 0.85f);
		return std::clamp(0.28f + 0.72f * eff, 0.25f, 1.0f);
	}

	inline constexpr bool In_View_Margin(float sx, float sy, float view_w, float view_h, float margin_px) noexcept
	{
		return sx >= -margin_px && sy >= -margin_px
			&& sx <= view_w + margin_px && sy <= view_h + margin_px;
	}

	inline constexpr int Ring_Newest_Index(int head, int pool, int step) noexcept
	{
		if (pool <= 0) {
			return 0;
		}
		int const h = ((head % pool) + pool) % pool;
		int const s = ((step % pool) + pool) % pool;
		return (h + pool - 1 - s) % pool;
	}

	struct MassResponse
	{
		bool EmitPuff = true;
		float AlphaScale = 1.0f;
		float SizeScale = 1.0f;
		float LoftScale = 1.0f;
	};

	// Throttles interior puff spam in massed columns while keeping crisp roost plumes on perimeter/flank vehicles.
	inline MassResponse Evaluate_Massing(int effective_density, bool is_perimeter, float unit_hash_01) noexcept
	{
		MassResponse out{};
		if (effective_density <= 2) {
			return out;
		}
		float const root = std::sqrt(static_cast<float>(effective_density));
		float const keep = is_perimeter
			? std::clamp(1.85f / root, 0.50f, 1.00f)
			: std::clamp(1.35f / root, 0.22f, 0.82f);
		out.EmitPuff = (unit_hash_01 <= keep);
		out.AlphaScale = is_perimeter
			? std::clamp(1.30f / root, 0.55f, 0.95f)
			: std::clamp(1.10f / root, 0.30f, 0.82f);
		out.SizeScale = is_perimeter ? 1.12f : 0.95f;
		out.LoftScale = is_perimeter ? 0.95f : 0.55f;
		return out;
	}

	inline float Convoy_Veil_Strength(int bucket_vehicle_count) noexcept
	{
		if (bucket_vehicle_count < 3) {
			return 0.0f;
		}
		return std::clamp(0.38f + 0.20f * std::sqrt(static_cast<float>(bucket_vehicle_count - 2)), 0.38f, 0.88f);
	}

	inline float Hover_Mass_Scale(int local_hover_count) noexcept
	{
		if (local_hover_count <= 1) {
			return 1.0f;
		}
		return 1.0f / std::sqrt(1.0f + 0.55f * static_cast<float>(local_hover_count - 1));
	}

	// Fixed-capacity screen-space occupancy grid (96x48 px buckets covering up to 4608x2304 px + margin).
	struct MassGrid
	{
		static constexpr int COLS = 48;
		static constexpr int ROWS = 48;
		static constexpr float CELL_W_PX = 96.0f;
		static constexpr float CELL_H_PX = 48.0f;

		struct Bucket
		{
			uint16_t Vehicles = 0;
			uint16_t Hovers = 0;
			float SumX = 0.0f;
			float SumY = 0.0f;
			float SumZ = 0.0f;
			float SumR = 0.0f;
			float SumG = 0.0f;
			float SumB = 0.0f;
			float SumAlpha = 0.0f;
			uint16_t SnowVotes = 0;
		};

		Bucket Cells[ROWS][COLS]{};

		void Clear(void) noexcept
		{
			std::memset(Cells, 0, sizeof(Cells));
		}

		static bool To_Bucket(float sx, float sy, int & bx, int & by) noexcept
		{
			bx = static_cast<int>(std::floor((sx + EMIT_MARGIN_PX) / CELL_W_PX));
			by = static_cast<int>(std::floor((sy + EMIT_MARGIN_PX) / CELL_H_PX));
			return bx >= 0 && bx < COLS && by >= 0 && by < ROWS;
		}

		void Add_Vehicle(
			float sx,
			float sy,
			float wx,
			float wy,
			float wz,
			float r,
			float g,
			float b,
			float alpha_k,
			bool is_snow) noexcept
		{
			int bx = 0, by = 0;
			if (!To_Bucket(sx, sy, bx, by)) {
				return;
			}
			Bucket & cell = Cells[by][bx];
			if (cell.Vehicles < 65000u) {
				cell.Vehicles++;
			}
			cell.SumX += wx;
			cell.SumY += wy;
			cell.SumZ += wz;
			cell.SumR += r;
			cell.SumG += g;
			cell.SumB += b;
			cell.SumAlpha += alpha_k;
			if (is_snow) {
				cell.SnowVotes++;
			}
		}

		void Add_Hover(float sx, float sy) noexcept
		{
			int bx = 0, by = 0;
			if (!To_Bucket(sx, sy, bx, by)) {
				return;
			}
			Bucket & cell = Cells[by][bx];
			if (cell.Hovers < 65000u) {
				cell.Hovers++;
			}
		}

		int Count_At(int bx, int by) const noexcept
		{
			if (bx < 0 || bx >= COLS || by < 0 || by >= ROWS) {
				return 0;
			}
			return static_cast<int>(Cells[by][bx].Vehicles);
		}

		// Returns local convoy density around (sx, sy) and whether the aft or lateral side is open (perimeter unit).
		int Query_Vehicle_Neighborhood(float sx, float sy, float aft_sx, float aft_sy, bool & out_is_perimeter) const noexcept
		{
			int bx = 0, by = 0;
			if (!To_Bucket(sx, sy, bx, by)) {
				out_is_perimeter = true;
				return 1;
			}
			int const own = Count_At(bx, by);
			int const n = Count_At(bx, by - 1);
			int const s = Count_At(bx, by + 1);
			int const w = Count_At(bx - 1, by);
			int const e = Count_At(bx + 1, by);
			int const effective = own + (n + s + w + e + 1) / 2;

			int const step_aft_x = (aft_sx > 0.35f) ? 1 : ((aft_sx < -0.35f) ? -1 : 0);
			int const step_aft_y = (aft_sy > 0.35f) ? 1 : ((aft_sy < -0.35f) ? -1 : 0);
			int const aft_count = (step_aft_x != 0 || step_aft_y != 0)
				? Count_At(bx + step_aft_x, by + step_aft_y)
				: 0;
			int const lat_x = -step_aft_y;
			int const lat_y = step_aft_x;
			bool const flank_open = (lat_x != 0 || lat_y != 0)
				&& (Count_At(bx + lat_x, by + lat_y) == 0 || Count_At(bx - lat_x, by - lat_y) == 0);
			out_is_perimeter = (aft_count == 0) || flank_open;
			return std::max(1, effective);
		}

		int Query_Hover_Density(float sx, float sy) const noexcept
		{
			int bx = 0, by = 0;
			if (!To_Bucket(sx, sy, bx, by)) {
				return 1;
			}
			int total = static_cast<int>(Cells[by][bx].Hovers);
			int neighbors = 0;
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					if (dx == 0 && dy == 0) {
						continue;
					}
					int const nx = bx + dx;
					int const ny = by + dy;
					if (nx >= 0 && nx < COLS && ny >= 0 && ny < ROWS) {
						neighbors += static_cast<int>(Cells[ny][nx].Hovers);
					}
				}
			}
			return std::max(1, total + (neighbors + 1) / 2);
		}
	};
}
