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
 * Sun shadows on the ground (docs/gpu_lighting.md section 27): render-only helpers that need no engine types, so a
 * test can run them. The terrain shader (fs_gputerrain.sc, "Sun shadow") repeats Horizon_Slope and Occlusion, and
 * the per-object shade of the sprite pass calls them directly; keep the constants and the arithmetic equal.
 *
 * The sun is the one the painted unit shadows follow: a direction fixed on the map, a shadow length per unit of
 * height set by the hour's stretch and a darkness set by the hour's shadow darkness (ion.cpp DAYLIGHT_ROWS). The
 * ground heights are the per-cell ground map of the light pass (R16, leptons x GPU_LIGHT_OCC_SCALE).
 */
namespace SunShadow
{
	// Map units: a cell is 256 leptons.
	inline constexpr float CELL_LEPTONS = 256.0f;
	inline constexpr float OCC_SCALE = 16.0f;			// gpulight.h GPU_LIGHT_OCC_SCALE.

	// The painted shadow direction on the screen (gpusprite.cpp PAINTED_SHADOW_DIR_X, _Y).
	inline constexpr float PAINTED_DIR_X = 0.9597f;
	inline constexpr float PAINTED_DIR_Y = -0.2809f;

	// Tuning constants (docs/gpu_lighting.md section 27.6).
	inline constexpr float TAN_REF = 1.0f;				// Horizontal shadow length per unit of height at the reference sun (stretch 1).
	inline constexpr float DARK_REF = 0.5f;				// Darkness the baked art assumes (a darkening blit removes half).
	inline constexpr float MARCH_START = 64.0f;			// Leptons from the pixel to the first sample.
	inline constexpr float MARCH_STEP = 128.0f;			// Leptons between samples.
	inline constexpr int MARCH_STEPS = 10;				// 5 cells: an 8 level cliff at stretch 1.3 shades 4.2 cells.
	inline constexpr float BIAS = 96.0f;				// Leptons the occluder must stand above the pixel's cell: a ramp (104) shades nothing.
	inline constexpr float SOFT = 0.3f;					// Half width of the edge, in units of the threshold slope.
	inline constexpr float SPRITE_SHARE = 0.8f;			// Share of the darkness an object standing in the shadow takes.
	inline constexpr float FACTOR_MIN = 0.35f;			// The terrain colour is never scaled below this.

	struct State
	{
		bool On = false;
		float SunX = 0.0f;			// Map direction toward the sun (unit), the opposite of the way shadows fall.
		float SunY = 1.0f;
		float Tan = TAN_REF;		// Shadow length per unit of height now.
		float TanRef = TAN_REF;
		float Dark = DARK_REF;		// Share of the light a shadow removes now.
		float DarkRef = DARK_REF;
	};

	/// Map direction (unit) of a shadow that falls along screen direction (dx, dy): X = (Gx + Gy) / 2, Y = (Gy - Gx) / 2 with G = (dx, 2 dy).
	inline void Map_Dir_From_Screen(float dx, float dy, float & mx, float & my)
	{
		float const gx = dx;
		float const gy = 2.0f * dy;
		float const x = (gx + gy) * 0.5f;
		float const y = (gy - gx) * 0.5f;
		float const l = std::sqrt(x * x + y * y);
		if (l < 1.0e-6f) {
			mx = 0.0f;
			my = -1.0f;
			return;
		}
		mx = x / l;
		my = y / l;
	}

	/// The shared state from the hour's darkness and stretch (the values GpuSprite_Set_Painted_Shadow takes).
	inline State Make_State(bool on, float dark, float stretch)
	{
		State s;
		s.On = on;
		float mx, my;
		Map_Dir_From_Screen(PAINTED_DIR_X, PAINTED_DIR_Y, mx, my);
		s.SunX = -mx;
		s.SunY = -my;
		s.Tan = TAN_REF * std::clamp(stretch, 0.25f, 4.0f);
		s.TanRef = TAN_REF;
		s.Dark = std::clamp(dark, 0.0f, 0.95f);
		s.DarkRef = DARK_REF;
		return s;
	}

	/// Length of the shadow a caster of this height throws, in leptons.
	inline float Shadow_Length(State const & s, float height_leptons)
	{
		return std::max(height_leptons, 0.0f) * s.Tan;
	}

	struct Field
	{
		int W = 0;
		int H = 0;
		uint16_t const * Cells = nullptr;	// Row-major, leptons x OCC_SCALE.
	};

	inline float Cell_Height(Field const & f, int x, int y)
	{
		x = std::clamp(x, 0, f.W - 1);
		y = std::clamp(y, 0, f.H - 1);
		return static_cast<float>(f.Cells[static_cast<size_t>(y) * static_cast<size_t>(f.W) + static_cast<size_t>(x)]) * (1.0f / OCC_SCALE);
	}

	/// Bilinear height in leptons at a position in cells (cell c covers [c, c + 1), its value sits at its centre), edges clamped as the texture is.
	inline float Height_At(Field const & f, float cx, float cy)
	{
		float const fx = cx - 0.5f;
		float const fy = cy - 0.5f;
		float const ix = std::floor(fx);
		float const iy = std::floor(fy);
		float const tx = fx - ix;
		float const ty = fy - iy;
		int const x = static_cast<int>(ix);
		int const y = static_cast<int>(iy);
		float const a = Cell_Height(f, x, y);
		float const b = Cell_Height(f, x + 1, y);
		float const c = Cell_Height(f, x, y + 1);
		float const d = Cell_Height(f, x + 1, y + 1);
		return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
	}

	/// The steepest slope (rise over run, leptons) up toward the sun from a pixel at (cx, cy) cells, as high as its own cell's ground. 0 on level ground.
	/// own_h is the least height the pixel's own ground has (leptons): the field holds zero for a cell the shroud test hides, a drawn tile of one (the map's top rows, a cell just revealed before the field catches up) must not see its neighbours as a rise. The terrain shader passes the tile's height.
	inline float Horizon_Slope(Field const & f, float cx, float cy, State const & s, float own_h = 0.0f)
	{
		float const h0 = std::max(Height_At(f, std::floor(cx) + 0.5f, std::floor(cy) + 0.5f), own_h);
		float best = 0.0f;
		for (int i = 0; i < MARCH_STEPS; ++i) {
			float const d = MARCH_START + MARCH_STEP * static_cast<float>(i);
			float const dc = d * (1.0f / CELL_LEPTONS);
			float const h = Height_At(f, cx + s.SunX * dc, cy + s.SunY * dc);
			best = std::max(best, (h - h0 - BIAS) / d);
		}
		return best;
	}

	inline float Smooth(float e0, float e1, float x)
	{
		float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	/// Share of the pixel in shadow for a sun whose shadows are `tan` long per unit of height: the ray to the sun climbs 1 / tan per unit run.
	inline float Occlusion(float slope, float tan)
	{
		return Smooth(1.0f - SOFT, 1.0f + SOFT, slope * tan);
	}

	/// Scale for the ground colour: today's picture (the art, with its baked shadows) at the reference sun, the difference from it otherwise.
	inline float Ground_Factor(State const & s, float slope)
	{
		float const now = Occlusion(slope, s.Tan);
		float const ref = Occlusion(slope, s.TanRef);
		float const f = (1.0f - s.Dark * now) / (1.0f - s.DarkRef * ref);
		// Never above 1: the ground art carries no reference shadow to lift (a lift drew a bright strip along the foot of a cliff that runs along the sun).
		return std::clamp(f, FACTOR_MIN, 1.0f);
	}

	/// Colour scale of a sprite standing in a shadow: no baked shadow to reconcile, so the shadow's own darkness.
	inline float Sprite_Shade(State const & s, float slope)
	{
		return 1.0f - s.Dark * SPRITE_SHARE * Occlusion(slope, s.Tan);
	}

	/// Share of the colour removed, as the sprite pass takes it (0 lit).
	inline float Sprite_Deficit(State const & s, Field const & f, float cx, float cy)
	{
		if (!s.On || f.Cells == nullptr || f.W <= 0 || f.H <= 0) {
			return 0.0f;
		}
		return 1.0f - Sprite_Shade(s, Horizon_Slope(f, cx, cy, s));
	}

	/// The terrain shader's three vec4 uniforms (u_sunShadow).
	inline void Pack_Uniforms(State const & s, float out[12])
	{
		out[0] = s.On ? 1.0f : 0.0f;
		out[1] = s.SunX;
		out[2] = s.SunY;
		out[3] = 0.0f;
		out[4] = s.Tan;
		out[5] = s.TanRef;
		out[6] = s.Dark;
		out[7] = s.DarkRef;
		out[8] = MARCH_START;
		out[9] = MARCH_STEP;
		out[10] = BIAS;
		out[11] = SOFT;
	}
}
