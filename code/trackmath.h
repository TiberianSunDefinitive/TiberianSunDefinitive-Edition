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
#include <cstring>

/*
 * Pure render-only math for vehicle ground tracks (partsys.cpp, options.cpp, shellsetup.cpp).
 * Keeps track quality settings, knot emission, sub-pixel projection, per-corner ramp depth,
 * and shared-vertex mitered strip geometry free of engine types so unit tests can verify them.
 */
namespace TrackMath
{
	enum Quality : int
	{
		QUALITY_OFF = 0,
		QUALITY_STANDARD = 1,
		QUALITY_HIGH = 2,
		QUALITY_COUNT = 3
	};

	enum Surface : uint8_t
	{
		SURFACE_SOIL = 0,
		SURFACE_PAVED = 1,
		SURFACE_BRIDGE = 2,
		SURFACE_SNOW = 3
	};

	static constexpr int QUALITY_DEFAULT = QUALITY_HIGH;

	static constexpr float MIN_SEG_LEPTONS = 96.0f;		// On a straight run; the live tail reaches from the last joint to the vehicle.
	static constexpr float TURN_SEG_GENTLE_LEPTONS = 10.0f;
	static constexpr float TURN_SEG_SHARP_LEPTONS = 6.0f;
	static constexpr int TURN_STEP_GENTLE_DIR256 = 3;
	static constexpr int TURN_STEP_SHARP_DIR256 = 8;
	static constexpr float SURFACE_SPLIT_LEPTONS = 6.0f;
	static constexpr float LIVE_MIN_LEPTONS = 1.5f;
	static constexpr float STOP_COMMIT_LEPTONS = 4.0f;
	static constexpr float MAX_CHAIN_LEPTONS = 192.0f;
	static constexpr int MAX_CHAIN_GAP_FRAMES = 1;		// Every vehicle is looked at each tick: one without a look breaks its track.
	static constexpr int MAX_TURN_DIR256 = 64;
	static constexpr int PIVOT_STEP_DIR256 = 12;
	static constexpr float REVERSAL_DOT = -0.15f;

	static constexpr double CELL_LEPTON_D = 256.0;
	static constexpr double HALF_TILE_W_D = 24.0;
	static constexpr double HALF_TILE_H_D = 12.0;
	static constexpr double LEVEL_LEPTON_D = 104.0;
	static constexpr double LEVEL_PIXEL_D = 12.0;
	static constexpr double Z_PX_PER_LEPTON = LEVEL_PIXEL_D / LEVEL_LEPTON_D;

	static constexpr float DEPTH_MARGIN_FLAT = 3.5f;
	static constexpr float DEPTH_MARGIN_SLOPE = 6.5f;
	static constexpr float HOLD_SHARE = 0.35f;
	static constexpr float PLAIN_SNOW_ALPHA = 0.39f;	// A flat strip on snow at its strongest.
	static constexpr double MAX_DROP_LEPTONS = 1.5 * LEVEL_LEPTON_D;	// A corner whose ground lies further off than this is past the brink of a cliff.

	inline int Clamp_Quality(int q)
	{
		return std::clamp(q, static_cast<int>(QUALITY_OFF), static_cast<int>(QUALITY_HIGH));
	}

	inline char const * Quality_Name(int q)
	{
		switch (Clamp_Quality(q)) {
			case QUALITY_OFF: return "Off";
			case QUALITY_STANDARD: return "Standard";
			default: return "High";
		}
	}

	inline int Quality_From_Name(char const * name)
	{
		if (name == nullptr || *name == '\0') {
			return QUALITY_DEFAULT;
		}
		auto eq = [](char const * a, char const * b) {
			while (*a && *b) {
				char ca = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a + ('a' - 'A')) : *a;
				char cb = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b + ('a' - 'A')) : *b;
				if (ca != cb) return false;
				++a;
				++b;
			}
			return *a == '\0' && *b == '\0';
		};
		if (eq(name, "off") || eq(name, "none") || eq(name, "0")) {
			return QUALITY_OFF;
		}
		if (eq(name, "standard") || eq(name, "low") || eq(name, "classic") || eq(name, "1")) {
			return QUALITY_STANDARD;
		}
		return QUALITY_HIGH;
	}

	inline int Cycle_Quality(int current, int direction)
	{
		int const step = (direction < 0) ? -1 : 1;
		return ((Clamp_Quality(current) + step) % QUALITY_COUNT + QUALITY_COUNT) % QUALITY_COUNT;
	}

	inline int Abs_Turn_Dir256(int prev_facing, int curr_facing)
	{
		int const delta = static_cast<int>(static_cast<int8_t>(static_cast<uint8_t>((curr_facing - prev_facing) & 0xFF)));
		return (delta < 0) ? -delta : delta;
	}

	// Arc length swept by the outer tread during an in-place pivot (0 for single-strip vehicles).
	inline float Pivot_Arc_Leptons(int abs_turn_dir256, int left_off, int right_off)
	{
		if (left_off == right_off || abs_turn_dir256 <= 0) {
			return 0.0f;
		}
		float const max_off = static_cast<float>(std::max(std::abs(left_off), std::abs(right_off)));
		return max_off * (static_cast<float>(abs_turn_dir256) * (6.283185307179586f / 256.0f));
	}

	inline bool Cell_Blocks_Tracks(bool on_bridge, bool is_water, bool is_tunnel, bool is_rock, bool is_cliff, int ramp)
	{
		if (on_bridge) {
			return false;
		}
		if (is_water || is_tunnel || is_rock) {
			return true;
		}
		// Steep rock faces carry no ramp; drivable cliff and half-cliff ramps carry a non-zero ramp and passable land.
		return is_cliff && ramp == 0;
	}

	inline bool Is_Reversal(float prev_dx, float prev_dy, float dx, float dy)
	{
		float const p2 = prev_dx * prev_dx + prev_dy * prev_dy;
		float const d2 = dx * dx + dy * dy;
		if (p2 < 1.0f || d2 < 1.0f) {
			return false;
		}
		float const dot = prev_dx * dx + prev_dy * dy;
		return dot < REVERSAL_DOT * std::sqrt(p2 * d2);
	}

	inline float Min_Segment_Distance(int abs_turn_dir256, bool slope_or_surface_changed)
	{
		float dist = MIN_SEG_LEPTONS;
		if (abs_turn_dir256 >= TURN_STEP_SHARP_DIR256) {
			dist = std::min(dist, TURN_SEG_SHARP_LEPTONS);
		} else if (abs_turn_dir256 >= TURN_STEP_GENTLE_DIR256) {
			dist = std::min(dist, TURN_SEG_GENTLE_LEPTONS);
		}
		if (slope_or_surface_changed) {
			dist = std::min(dist, SURFACE_SPLIT_LEPTONS);
		}
		return dist;
	}

	inline float Fade_Factor(int remaining, int initial)
	{
		if (initial <= 0 || remaining <= 0) {
			return 0.0f;
		}
		float const u = 1.0f - static_cast<float>(std::min(remaining, initial)) / static_cast<float>(initial);
		if (u <= HOLD_SHARE) {
			return 1.0f;
		}
		float const t = std::clamp((u - HOLD_SHARE) / (1.0f - HOLD_SHARE), 0.0f, 1.0f);
		return 1.0f - t;
	}

	inline double Ground_Row_At_Zero(double wx, double wy, double tac_pixel_y)
	{
		return (wx + wy) * (HALF_TILE_H_D / CELL_LEPTON_D) - tac_pixel_y;
	}

	inline void Project_World(double wx, double wy, double wz, double tac_pixel_x, double tac_pixel_y, float & out_vx, float & out_vy)
	{
		out_vx = static_cast<float>((wx - wy) * (HALF_TILE_W_D / CELL_LEPTON_D) - tac_pixel_x);
		out_vy = static_cast<float>((wx + wy) * (HALF_TILE_H_D / CELL_LEPTON_D) - wz * Z_PX_PER_LEPTON - tac_pixel_y);
	}

	inline float Corner_Depth_Direct(double ground_y0, bool have_tile_depth, int tile_stored_depth, float margin)
	{
		float const analytic = 32768.0f - static_cast<float>(ground_y0);
		float const base = have_tile_depth ? std::min(analytic, static_cast<float>(tile_stored_depth)) : analytic;
		return std::clamp(base - margin, 1.0f, 65534.0f);
	}

	inline float Corner_Depth_Cfx_Offset(float depth_direct, float view_y)
	{
		return depth_direct - (32768.0f - view_y);
	}

	// Outer lateral AA pad in leptons, derived solely from contact width so shared miter endpoints match bit-for-bit.
	inline float Outer_Pad_Leptons(float contact_leptons)
	{
		return std::clamp(contact_leptons * 0.35f, 8.0f, 16.0f);
	}

	// Wider lateral pad on snow (High mode) so sculpted drifted snow pillows and outer cast shadows never clip.
	inline float Snow_Outer_Pad_Leptons(float contact_leptons)
	{
		return std::clamp(contact_leptons * 0.85f, 16.0f, 32.0f);
	}

	// Progressive snow-drift fill-in age (0 fresh .. 1 drifted shut), accelerated mildly during active snowfall/blizzard.
	inline float Snow_Drift_Age(int remaining, int initial, float snowfall)
	{
		if (initial <= 0 || remaining <= 0) {
			return 1.0f;
		}
		float const raw = 1.0f - static_cast<float>(std::min(remaining, initial)) / static_cast<float>(initial);
		float const rate = 1.0f + 0.35f * std::clamp(snowfall, 0.0f, 1.0f);
		return std::clamp(raw * rate, 0.0f, 1.0f);
	}

	// Signed turn-plow bias (-1..+1): positive piles snow on +u (left/outside of right turn), negative on -u (right/outside of left turn).
	inline float Turn_Plow_Bias(double heading0_rad, double heading1_rad)
	{
		double const d_rad = std::remainder(heading1_rad - heading0_rad, 6.283185307179586);
		return std::clamp(static_cast<float>(-d_rad * 3.5), -1.0f, 1.0f);
	}

	struct StripGroundCorners
	{
		double X[4] = {};	// 0: start-right, 1: start-left, 2: end-left, 3: end-right.
		double Y[4] = {};
		float U[4] = {};	// Signed cross-strip coordinate (-1..+1 at contact edges, +/- (1+pad) at outer quad edges).
		float PadRatio = 0.0f;
		bool Folded = false;
	};

	// Builds the four ground-plane lepton corners of one contact strip from knot 0 to knot 1.
	// Adjacent segments sharing (c, rad) produce identical edge coordinates for seamless mitering.
	inline StripGroundCorners Build_Strip_Ground(
		double c0_x, double c0_y, double heading0_rad,
		double c1_x, double c1_y, double heading1_rad,
		float offset_leptons, float contact_leptons,
		bool wide_snow = false)
	{
		StripGroundCorners out;
		float const half_w = std::max(contact_leptons * 0.5f, 3.0f);
		float const pad = wide_snow ? Snow_Outer_Pad_Leptons(contact_leptons) : Outer_Pad_Leptons(contact_leptons);
		float const extent = half_w + pad;
		out.PadRatio = pad / half_w;
		float const u_edge = 1.0f + out.PadRatio;
		out.U[0] = -u_edge;
		out.U[1] = u_edge;
		out.U[2] = u_edge;
		out.U[3] = -u_edge;

		double const lx0 = -std::sin(heading0_rad);
		double const ly0 = -std::cos(heading0_rad);
		double const lx1 = -std::sin(heading1_rad);
		double const ly1 = -std::cos(heading1_rad);

		double const off_r = static_cast<double>(offset_leptons - extent);
		double const off_l = static_cast<double>(offset_leptons + extent);

		out.X[0] = c0_x + lx0 * off_r;
		out.Y[0] = c0_y + ly0 * off_r;
		out.X[1] = c0_x + lx0 * off_l;
		out.Y[1] = c0_y + ly0 * off_l;
		out.X[2] = c1_x + lx1 * off_l;
		out.Y[2] = c1_y + ly1 * off_l;
		out.X[3] = c1_x + lx1 * off_r;
		out.Y[3] = c1_y + ly1 * off_r;

		// Guard against a bowtie quad when a tight inner pivot sweeps one edge backward past its start.
		double const mx = c1_x - c0_x;
		double const my = c1_y - c0_y;
		double const mlen = std::hypot(mx, my);
		if (mlen > 0.5) {
			double const r_dot = (out.X[3] - out.X[0]) * mx + (out.Y[3] - out.Y[0]) * my;
			double const l_dot = (out.X[2] - out.X[1]) * mx + (out.Y[2] - out.Y[1]) * my;
			if (r_dot <= 0.0 || l_dot <= 0.0) {
				out.Folded = true;
				double const p0x = c0_x + lx0 * static_cast<double>(offset_leptons);
				double const p0y = c0_y + ly0 * static_cast<double>(offset_leptons);
				double const p1x = c1_x + lx1 * static_cast<double>(offset_leptons);
				double const p1y = c1_y + ly1 * static_cast<double>(offset_leptons);
				double const sdx = p1x - p0x;
				double const sdy = p1y - p0y;
				double const slen = std::hypot(sdx, sdy);
				double nx = lx1;
				double ny = ly1;
				if (slen > 0.5) {
					nx = sdy / slen;
					ny = -sdx / slen;
					if (nx * lx1 + ny * ly1 < 0.0) {
						nx = -nx;
						ny = -ny;
					}
				}
				double const ext = static_cast<double>(extent);
				out.X[0] = p0x - nx * ext;
				out.Y[0] = p0y - ny * ext;
				out.X[1] = p0x + nx * ext;
				out.Y[1] = p0y + ny * ext;
				out.X[2] = p1x + nx * ext;
				out.Y[2] = p1y + ny * ext;
				out.X[3] = p1x - nx * ext;
				out.Y[3] = p1y - ny * ext;
			}
		}
		return out;
	}

	// Signed projection of the screen-space sun direction onto the strip's +u (vehicle left) screen axis (-1..+1).
	inline float Sun_Across(double heading_rad, float sun_ground_x, float sun_ground_y)
	{
		float const sl = std::hypot(sun_ground_x, sun_ground_y);
		if (sl < 0.05f) {
			return 0.0f;
		}
		float const ux = sun_ground_x / sl;
		float const uy = sun_ground_y / sl;
		float const lx = static_cast<float>(-std::sin(heading_rad));
		float const ly = static_cast<float>(-std::cos(heading_rad));
		float const sx = (lx - ly) * 2.0f;	// Screen aspect 2:1 (24 px/cell across vs 12 px/cell down).
		float const sy = (lx + ly);
		float const len = std::hypot(sx, sy);
		if (len < 1.0e-4f) {
			return 0.0f;
		}
		return std::clamp((sx * ux + sy * uy) / len, -1.0f, 1.0f);
	}
}
