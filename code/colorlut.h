/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// ColorLut: real-time 16x16x16 3D colour-grading LUTs packed as a 256x16 RGBA8
// 2D strip for fs_worldfx_scene.sc (s_fxLut). Presentation only: nothing here
// is saved, hashed, or read by the simulation.

#pragma once

#include "atmosphere.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace ColorLut {

constexpr int SIZE = 16;
constexpr int STRIP_W = SIZE * SIZE;			// 256
constexpr int STRIP_H = SIZE;					// 16
constexpr int STRIP_BYTES = STRIP_W * STRIP_H * 4;	// 16384 bytes (RGBA8)
constexpr int CUBE_ENTRIES = SIZE * SIZE * SIZE;	// 4096

struct Cube {
	float Data[CUBE_ENTRIES * 3] = {};
	// Keep RGB dry for foreground pixels. Strip alpha carries the inverse of this mask.
	std::uint8_t WetAsphalt[CUBE_ENTRIES] = {};
};

enum Preset {
	PRESET_IDENTITY = 0,
	PRESET_TEMPERATE_DAWN,
	PRESET_TEMPERATE_DAY,
	PRESET_TEMPERATE_DUSK,
	PRESET_TEMPERATE_NIGHT,
	PRESET_DESERT_DAWN,
	PRESET_DESERT_DAY,
	PRESET_DESERT_DUSK,
	PRESET_DESERT_NIGHT,
	PRESET_MUTATED_DAWN,
	PRESET_MUTATED_DAY,
	PRESET_MUTATED_DUSK,
	PRESET_MUTATED_NIGHT,
	PRESET_SNOW_DAWN,
	PRESET_SNOW_DAY,
	PRESET_SNOW_DUSK,
	PRESET_SNOW_NIGHT,
	PRESET_TOKYO_DAWN,
	PRESET_TOKYO_DAY,
	PRESET_TOKYO_DUSK,
	PRESET_TOKYO_NIGHT,
	PRESET_COUNT
};

struct LookParams {
	float Strength = 0.0f;			// 0 = off, 0..1 active blend.
	float NeonProtect = 0.0f;		// 0..1: bright saturated neon/Tiberium fog punch-through & hue preservation.
	float WetContrast = 0.0f;		// 0..1: wet-asphalt dark-mid contrast depth during rain/wet nights.
	float DayMix[4] = {0.0f, 1.0f, 0.0f, 0.0f};	// Dawn, Day, Dusk, Night weights.
	float Wet = 0.0f;				// 0..1: rain/wetness modulation baked into the blended strip.
	int QuantKey = 0;				// Quantized cache key for lazy GPU strip uploads.
};

inline float Clamp01(float x)
{
	return std::clamp(x, 0.0f, 1.0f);
}

inline float Smooth(float e0, float e1, float x)
{
	float const t = Clamp01((e1 > e0) ? ((x - e0) / (e1 - e0)) : 0.0f);
	return t * t * (3.0f - 2.0f * t);
}

inline float Srgb_To_Linear(float s)
{
	s = Clamp01(s);
	return (s <= 0.04045f) ? (s / 12.92f) : std::pow((s + 0.055f) / 1.055f, 2.4f);
}

inline float Linear_To_Srgb(float l)
{
	l = Clamp01(l);
	return (l <= 0.0031308f) ? (l * 12.92f) : (1.055f * std::pow(l, 1.0f / 2.4f) - 0.055f);
}

inline int Index(int r, int g, int b)
{
	return ((b * SIZE + g) * SIZE + r) * 3;
}

struct BandGrade {
	float Shadow[3];		// Shadow band multiplier.
	float Mid[3];			// Midtone band multiplier.
	float High[3];			// Highlight band multiplier.
	float Contrast;			// Subtle filmic S-curve contrast (-0.2 .. +0.3).
	float Shoulder;			// Highlight rolloff softness (0 .. 0.35).
	float WarmPop;			// Selective warm ochre/foliage chroma lift without tinting grey/tan units (0 .. 0.20).
	float NeonHold;			// How strongly bright high-chroma neon/Tiberium resists tinting (0 .. 0.90).
	float NeonPop;			// Subtle chroma lift on bright Tiberium/emissives (0 .. 0.20).
	float ShadowLift;		// Subtle dark floor rescue (-0.01 .. +0.015 linear) so night elevation stays readable.
};

inline BandGrade Preset_Grade(Preset preset)
{
	switch (preset) {
		// Temperate Yellow-Zone Wasteland: cool slate-olive crevices, neutral wasteland ochre midtones
		// (preserving GDI gold & Nod red/grey), amber sunset rolloff, rescued silver-teal night floor.
		case PRESET_TEMPERATE_DAWN:
			return {{0.93f, 0.97f, 1.06f}, {1.00f, 1.00f, 1.00f}, {1.05f, 1.01f, 0.95f}, 0.06f, 0.14f, 0.04f, 0.72f, 0.04f, 0.001f};
		case PRESET_TEMPERATE_DAY:
			return {{0.95f, 0.98f, 1.04f}, {1.00f, 1.00f, 0.99f}, {1.03f, 1.01f, 0.97f}, 0.07f, 0.12f, 0.05f, 0.70f, 0.04f, 0.000f};
		case PRESET_TEMPERATE_DUSK:
			return {{0.88f, 0.93f, 1.10f}, {1.01f, 0.99f, 0.98f}, {1.08f, 1.00f, 0.91f}, 0.08f, 0.22f, 0.06f, 0.78f, 0.06f, 0.002f};
		case PRESET_TEMPERATE_NIGHT:
			return {{0.87f, 0.95f, 1.09f}, {0.94f, 0.98f, 1.05f}, {0.98f, 1.00f, 1.03f}, 0.07f, 0.14f, 0.00f, 0.84f, 0.09f, 0.005f};

		// Desert / Sun-Scorched Badlands: mineral canyon shadows, soft sandstone highlight shoulder, deep indigo nights.
		case PRESET_DESERT_DAWN:
			return {{0.92f, 0.95f, 1.07f}, {1.01f, 1.00f, 0.99f}, {1.06f, 1.01f, 0.94f}, 0.07f, 0.18f, 0.05f, 0.72f, 0.04f, 0.001f};
		case PRESET_DESERT_DAY:
			return {{0.95f, 0.97f, 1.04f}, {1.01f, 1.00f, 0.99f}, {1.03f, 1.01f, 0.96f}, 0.08f, 0.20f, 0.05f, 0.70f, 0.04f, 0.000f};
		case PRESET_DESERT_DUSK:
			return {{0.87f, 0.90f, 1.12f}, {1.01f, 0.99f, 0.97f}, {1.09f, 0.99f, 0.90f}, 0.09f, 0.24f, 0.06f, 0.78f, 0.06f, 0.002f};
		case PRESET_DESERT_NIGHT:
			return {{0.86f, 0.93f, 1.11f}, {0.93f, 0.97f, 1.06f}, {0.97f, 0.99f, 1.04f}, 0.07f, 0.14f, 0.00f, 0.84f, 0.08f, 0.005f};

		// Mutated Red/Yellow Zone: deep bruised-slate xeno shadows, intense bioluminescent Tiberium clarity.
		case PRESET_MUTATED_DAWN:
			return {{0.92f, 0.98f, 1.04f}, {0.99f, 1.01f, 0.99f}, {1.04f, 1.02f, 0.94f}, 0.07f, 0.16f, 0.03f, 0.82f, 0.07f, 0.002f};
		case PRESET_MUTATED_DAY:
			return {{0.94f, 0.99f, 1.03f}, {0.99f, 1.01f, 0.99f}, {1.02f, 1.02f, 0.95f}, 0.08f, 0.15f, 0.03f, 0.80f, 0.07f, 0.001f};
		case PRESET_MUTATED_DUSK:
			return {{0.89f, 0.95f, 1.07f}, {1.00f, 1.00f, 0.98f}, {1.06f, 1.01f, 0.91f}, 0.08f, 0.22f, 0.04f, 0.85f, 0.09f, 0.002f};
		case PRESET_MUTATED_NIGHT:
			return {{0.88f, 0.97f, 1.06f}, {0.94f, 0.99f, 1.03f}, {0.97f, 1.01f, 1.01f}, 0.07f, 0.15f, 0.00f, 0.88f, 0.11f, 0.005f};

		// Sub-Arctic Snow (Taiga & Tundra): glacial cobalt-blue drift shadows, generous highlight shoulder
		// so sunlit sastrugi snowpack never clips flat white, and readable moonlit silver-blue nights.
		case PRESET_SNOW_DAWN:
			return {{0.90f, 0.96f, 1.09f}, {0.99f, 1.00f, 1.02f}, {1.05f, 1.01f, 0.96f}, 0.05f, 0.22f, 0.02f, 0.74f, 0.05f, 0.001f};
		case PRESET_SNOW_DAY:
			return {{0.92f, 0.97f, 1.07f}, {0.99f, 1.00f, 1.01f}, {1.01f, 1.01f, 1.00f}, 0.05f, 0.24f, 0.00f, 0.72f, 0.04f, 0.000f};
		case PRESET_SNOW_DUSK:
			return {{0.86f, 0.93f, 1.12f}, {0.99f, 0.99f, 1.01f}, {1.07f, 1.00f, 0.93f}, 0.06f, 0.26f, 0.03f, 0.78f, 0.06f, 0.002f};
		case PRESET_SNOW_NIGHT:
			return {{0.85f, 0.94f, 1.12f}, {0.93f, 0.98f, 1.07f}, {0.96f, 0.99f, 1.04f}, 0.06f, 0.18f, 0.00f, 0.85f, 0.09f, 0.005f};

		case PRESET_TOKYO_DAWN:
			return {
				{0.92f, 0.96f, 1.07f},
				{1.00f, 1.00f, 1.01f},
				{1.07f, 1.01f, 0.95f},
				0.07f, 0.14f, 0.10f, 0.65f, 0.05f, 0.000f
			};
		case PRESET_TOKYO_DAY:
			return {
				{0.94f, 0.97f, 1.05f},
				{1.00f, 1.00f, 1.00f},
				{1.04f, 1.01f, 0.96f},
				0.08f, 0.10f, 0.14f, 0.60f, 0.04f, 0.000f
			};
		case PRESET_TOKYO_DUSK:
			return {
				{0.86f, 0.90f, 1.13f},
				{1.01f, 0.99f, 0.98f},
				{1.09f, 0.99f, 0.90f},
				0.09f, 0.24f, 0.12f, 0.74f, 0.06f, 0.000f
			};
		case PRESET_TOKYO_NIGHT:
			return {
				{0.84f, 0.91f, 1.11f},
				{0.93f, 0.97f, 1.06f},
				{0.98f, 0.99f, 1.03f},
				0.09f, 0.12f, 0.04f, 0.84f, 0.11f, -0.002f
			};
		case PRESET_IDENTITY:
		default:
			return {{1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
	}
}

inline void Env_Presets(Atmosphere::Env env, Preset out_presets[4])
{
	switch (env) {
		case Atmosphere::ENV_TEMPERATE:
			out_presets[0] = PRESET_TEMPERATE_DAWN;
			out_presets[1] = PRESET_TEMPERATE_DAY;
			out_presets[2] = PRESET_TEMPERATE_DUSK;
			out_presets[3] = PRESET_TEMPERATE_NIGHT;
			break;
		case Atmosphere::ENV_DESERT:
			out_presets[0] = PRESET_DESERT_DAWN;
			out_presets[1] = PRESET_DESERT_DAY;
			out_presets[2] = PRESET_DESERT_DUSK;
			out_presets[3] = PRESET_DESERT_NIGHT;
			break;
		case Atmosphere::ENV_MUTATED:
			out_presets[0] = PRESET_MUTATED_DAWN;
			out_presets[1] = PRESET_MUTATED_DAY;
			out_presets[2] = PRESET_MUTATED_DUSK;
			out_presets[3] = PRESET_MUTATED_NIGHT;
			break;
		case Atmosphere::ENV_TUNDRA:
		case Atmosphere::ENV_TAIGA:
			out_presets[0] = PRESET_SNOW_DAWN;
			out_presets[1] = PRESET_SNOW_DAY;
			out_presets[2] = PRESET_SNOW_DUSK;
			out_presets[3] = PRESET_SNOW_NIGHT;
			break;
		case Atmosphere::ENV_TOKYO:
			out_presets[0] = PRESET_TOKYO_DAWN;
			out_presets[1] = PRESET_TOKYO_DAY;
			out_presets[2] = PRESET_TOKYO_DUSK;
			out_presets[3] = PRESET_TOKYO_NIGHT;
			break;
		default:
			for (int i = 0; i < 4; ++i) {
				out_presets[i] = PRESET_IDENTITY;
			}
			break;
	}
}

/// Evaluates one sRGB [0..1]^3 sample through a filmic BandGrade in linear light.
inline void Eval_Grade(BandGrade const & g, float sr, float sg, float sb, float wet, float out[3])
{
	sr = Clamp01(sr);
	sg = Clamp01(sg);
	sb = Clamp01(sb);

	if (sr <= 1.0e-6f && sg <= 1.0e-6f && sb <= 1.0e-6f) {
		out[0] = out[1] = out[2] = 0.0f;
		return;
	}

	float const s_hi = std::max({sr, sg, sb});
	float const s_lo = std::min({sr, sg, sb});
	float const s_chroma = s_hi - s_lo;
	float const s_lum = 0.299f * sr + 0.587f * sg + 0.114f * sb;

	// Emissive / Riparius green / Vinifera blue / house-colour protection mask.
	float const neon_mask = Smooth(0.20f, 0.48f, s_chroma) * Smooth(0.22f, 0.52f, s_hi);
	float const green_tib = Smooth(0.10f, 0.24f, sg - std::max(sr, sb)) * Smooth(0.20f, 0.44f, s_lum);
	float const blue_tib = Smooth(0.10f, 0.24f, sb - std::max(sr, sg * 0.85f)) * Smooth(0.16f, 0.42f, s_lum);
	float const tib_mask = std::max(green_tib, blue_tib);
	float const protect = Clamp01(std::max(neon_mask, tib_mask) * g.NeonHold);

	float c[3] = { Srgb_To_Linear(sr), Srgb_To_Linear(sg), Srgb_To_Linear(sb) };
	float const orig[3] = { c[0], c[1], c[2] };

	float const w_shad = 1.0f - Smooth(0.02f, 0.38f, s_lum);
	float const w_high = Smooth(0.42f, 0.92f, s_lum);
	float const w_mid = Clamp01(1.0f - w_shad - w_high);

	float const wet_k = Clamp01(wet);

	// Scale shadow lift gently to zero right at s_lum == 0 so shroud pure black stays exact 0.
	float const lift_gate = Smooth(0.008f, 0.055f, s_lum) * w_shad * (1.0f - protect);
	for (int ch = 0; ch < 3; ++ch) {
		float const wheel = g.Shadow[ch] * w_shad + g.Mid[ch] * w_mid + g.High[ch] * w_high;
		float const eff_wheel = 1.0f + (wheel - 1.0f) * (1.0f - protect);
		c[ch] = std::max(c[ch] * eff_wheel + g.ShadowLift * lift_gate, 0.0f);
	}

	float const contrast = 0.5f * (g.Contrast + 0.035f * wet_k);
	if (std::fabs(contrast) > 1.0e-5f) {
		float const llin = std::max(0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2], 1.0e-5f);
		float const ls = Linear_To_Srgb(Clamp01(llin));
		float const scurve = ls * ls * (3.0f - 2.0f * ls);
		float const ls_out = ls + (scurve - ls) * contrast * (1.0f - 0.65f * protect);
		float const llin_out = Srgb_To_Linear(Clamp01(ls_out));
		float const scale = std::clamp(llin_out / llin, 0.5f, 1.8f);
		for (int ch = 0; ch < 3; ++ch) {
			c[ch] *= scale;
		}
	}

	if (g.WarmPop > 1.0e-4f) {
		float const warm_band = Smooth(0.14f, 0.34f, sr - sb) * Smooth(0.06f, 0.22f, sr - sg * 0.78f)
			* Smooth(0.24f, 0.44f, s_chroma) * (1.0f - 0.5f * tib_mask);
		if (warm_band > 1.0e-4f) {
			float const llin = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
			float const boost = 1.0f + 0.5f * g.WarmPop * warm_band;
			c[0] = std::max(llin + (c[0] - llin) * boost * 1.02f, 0.0f);
			c[1] = std::max(llin + (c[1] - llin) * boost, 0.0f);
			c[2] = std::max(llin + (c[2] - llin) * boost * 0.98f, 0.0f);
		}
	}

	float const em_mask = std::max(neon_mask, tib_mask);
	if (g.NeonPop > 1.0e-4f && em_mask > 1.0e-4f) {
		float const llin = 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
		float const pop = 1.0f + g.NeonPop * em_mask * (1.0f + 0.30f * wet_k);
		for (int ch = 0; ch < 3; ++ch) {
			float const mixed = c[ch] + (orig[ch] - c[ch]) * (0.25f * em_mask);
			c[ch] = std::max(llin + (mixed - llin) * pop, 0.0f);
		}
	}

	if (g.Shoulder > 1.0e-4f) {
		float const knee = 0.88f;
		for (int ch = 0; ch < 3; ++ch) {
			if (c[ch] > knee) {
				float const over = c[ch] - knee;
				float const keep_em = 1.0f - 0.65f * protect;
				c[ch] = knee + over / (1.0f + over * (g.Shoulder * 1.6f * keep_em));
			}
		}
	}

	for (int ch = 0; ch < 3; ++ch) {
		out[ch] = Linear_To_Srgb(Clamp01(c[ch]));
	}
}

inline Cube Build_Preset(Preset preset, float wet = 0.0f)
{
	Cube cube;
	if (preset == PRESET_IDENTITY && wet <= 1.0e-4f) {
		for (int b = 0; b < SIZE; ++b) {
			for (int g = 0; g < SIZE; ++g) {
				for (int r = 0; r < SIZE; ++r) {
					int const idx = Index(r, g, b);
					cube.Data[idx + 0] = static_cast<float>(r) / static_cast<float>(SIZE - 1);
					cube.Data[idx + 1] = static_cast<float>(g) / static_cast<float>(SIZE - 1);
					cube.Data[idx + 2] = static_cast<float>(b) / static_cast<float>(SIZE - 1);
				}
			}
		}
		return cube;
	}
	BandGrade const grade = Preset_Grade(preset);
	float const inv = 1.0f / static_cast<float>(SIZE - 1);
	for (int b = 0; b < SIZE; ++b) {
		float const sb = static_cast<float>(b) * inv;
		for (int g = 0; g < SIZE; ++g) {
			float const sg = static_cast<float>(g) * inv;
			for (int r = 0; r < SIZE; ++r) {
				float const sr = static_cast<float>(r) * inv;
				Eval_Grade(grade, sr, sg, sb, wet, &cube.Data[Index(r, g, b)]);
			}
		}
	}
	return cube;
}

inline Cube const & Identity_Cube()
{
	static Cube const cube = Build_Preset(PRESET_IDENTITY, 0.0f);
	return cube;
}

inline Cube Blend_Daypart_Cubes(Cube const (&cubes)[4], float const day_mix[4], float wet = 0.0f)
{
	Cube out;
	float w[4];
	float sum = 0.0f;
	for (int i = 0; i < 4; ++i) {
		w[i] = std::max(day_mix[i], 0.0f);
		sum += w[i];
	}
	if (sum <= 1.0e-5f) {
		w[0] = 0.0f; w[1] = 1.0f; w[2] = 0.0f; w[3] = 0.0f;
	} else {
		for (int i = 0; i < 4; ++i) w[i] /= sum;
	}
	float const wet_k = Clamp01(wet);
	float const inv = 1.0f / static_cast<float>(SIZE - 1);
	for (int b = 0; b < SIZE; ++b) {
		float const sb = static_cast<float>(b) * inv;
		for (int g = 0; g < SIZE; ++g) {
			float const sg = static_cast<float>(g) * inv;
			for (int r = 0; r < SIZE; ++r) {
				float const sr = static_cast<float>(r) * inv;
				int const idx = Index(r, g, b);
				float rgb[3] = { 0.0f, 0.0f, 0.0f };
				for (int i = 0; i < 4; ++i) {
					if (w[i] <= 0.0f) continue;
					rgb[0] += cubes[i].Data[idx + 0] * w[i];
					rgb[1] += cubes[i].Data[idx + 1] * w[i];
					rgb[2] += cubes[i].Data[idx + 2] * w[i];
				}
				if (wet_k > 0.005f) {
					float const s_hi = std::max({sr, sg, sb});
					float const s_lo = std::min({sr, sg, sb});
					float const s_chroma = s_hi - s_lo;
					float const s_lum = 0.299f * sr + 0.587f * sg + 0.114f * sb;
					float const asphalt = wet_k * (1.0f - Smooth(0.08f, 0.24f, s_chroma))
						* (1.0f - Smooth(0.30f, 0.65f, s_lum));
					// The scene shader applies this once, after it knows the pixel's material.
					out.WetAsphalt[idx / 3] = static_cast<std::uint8_t>(std::lround(asphalt * 255.0f));
				}
				out.Data[idx + 0] = Clamp01(rgb[0]);
				out.Data[idx + 1] = Clamp01(rgb[1]);
				out.Data[idx + 2] = Clamp01(rgb[2]);
			}
		}
	}
	return out;
}

inline void Pack_Strip_Rgba8(Cube const & cube, std::uint8_t out[STRIP_BYTES])
{
	for (int g = 0; g < SIZE; ++g) {
		for (int b = 0; b < SIZE; ++b) {
			for (int r = 0; r < SIZE; ++r) {
				int const src = Index(r, g, b);
				int const x = b * SIZE + r;
				int const dst = (g * STRIP_W + x) * 4;
				out[dst + 0] = static_cast<std::uint8_t>(std::lround(Clamp01(cube.Data[src + 0]) * 255.0f));
				out[dst + 1] = static_cast<std::uint8_t>(std::lround(Clamp01(cube.Data[src + 1]) * 255.0f));
				out[dst + 2] = static_cast<std::uint8_t>(std::lround(Clamp01(cube.Data[src + 2]) * 255.0f));
				out[dst + 3] = static_cast<std::uint8_t>(255u - cube.WetAsphalt[src / 3]);
			}
		}
	}
}

inline void Sample_Cpu(Cube const & cube, float r, float g, float b, float out[3])
{
	float const fr = Clamp01(r) * static_cast<float>(SIZE - 1);
	float const fg = Clamp01(g) * static_cast<float>(SIZE - 1);
	float const fb = Clamp01(b) * static_cast<float>(SIZE - 1);
	int const r0 = std::min(static_cast<int>(std::floor(fr)), SIZE - 1);
	int const g0 = std::min(static_cast<int>(std::floor(fg)), SIZE - 1);
	int const b0 = std::min(static_cast<int>(std::floor(fb)), SIZE - 1);
	int const r1 = std::min(r0 + 1, SIZE - 1);
	int const g1 = std::min(g0 + 1, SIZE - 1);
	int const b1 = std::min(b0 + 1, SIZE - 1);
	float const tr = fr - static_cast<float>(r0);
	float const tg = fg - static_cast<float>(g0);
	float const tb = fb - static_cast<float>(b0);

	for (int ch = 0; ch < 3; ++ch) {
		float const c000 = cube.Data[Index(r0, g0, b0) + ch];
		float const c100 = cube.Data[Index(r1, g0, b0) + ch];
		float const c010 = cube.Data[Index(r0, g1, b0) + ch];
		float const c110 = cube.Data[Index(r1, g1, b0) + ch];
		float const c001 = cube.Data[Index(r0, g0, b1) + ch];
		float const c101 = cube.Data[Index(r1, g0, b1) + ch];
		float const c011 = cube.Data[Index(r0, g1, b1) + ch];
		float const c111 = cube.Data[Index(r1, g1, b1) + ch];
		float const c00 = c000 + (c100 - c000) * tr;
		float const c10 = c010 + (c110 - c010) * tr;
		float const c01 = c001 + (c101 - c001) * tr;
		float const c11 = c011 + (c111 - c011) * tr;
		float const c0 = c00 + (c10 - c00) * tg;
		float const c1 = c01 + (c11 - c01) * tg;
		out[ch] = c0 + (c1 - c0) * tb;
	}
}

inline bool Parse_Cube(char const * text, std::size_t len, Cube & out)
{
	if (text == nullptr || len == 0) {
		return false;
	}
	int n = 0;
	std::vector<float> vals;
	std::size_t pos = 0;
	while (pos < len) {
		std::size_t end = pos;
		while (end < len && text[end] != '\n' && text[end] != '\r') {
			++end;
		}
		std::size_t line_start = pos;
		while (line_start < end && (text[line_start] == ' ' || text[line_start] == '\t')) {
			++line_start;
		}
		std::size_t line_len = end - line_start;
		if (line_len > 0 && text[line_start] != '#') {
			std::string line(text + line_start, line_len);
			if (line.rfind("LUT_3D_SIZE", 0) == 0) {
				int parsed = 0;
				if (std::sscanf(line.c_str(), "LUT_3D_SIZE %d", &parsed) == 1 && parsed >= 2 && parsed <= 65) {
					n = parsed;
					vals.reserve(static_cast<std::size_t>(n) * static_cast<std::size_t>(n) * static_cast<std::size_t>(n) * 3u);
				} else {
					return false;
				}
			} else if (line.rfind("TITLE", 0) == 0 || line.rfind("DOMAIN_MIN", 0) == 0 || line.rfind("DOMAIN_MAX", 0) == 0) {
			} else if (line.rfind("LUT_1D_SIZE", 0) == 0) {
				return false;
			} else {
				float r = 0.0f, g = 0.0f, b = 0.0f;
				if (std::sscanf(line.c_str(), "%f %f %f", &r, &g, &b) == 3) {
					if (!std::isfinite(r) || !std::isfinite(g) || !std::isfinite(b)) {
						return false;
					}
					vals.push_back(Clamp01(r));
					vals.push_back(Clamp01(g));
					vals.push_back(Clamp01(b));
				}
			}
		}
		pos = end;
		while (pos < len && (text[pos] == '\n' || text[pos] == '\r')) {
			++pos;
		}
	}
	if (n < 2) {
		return false;
	}
	std::size_t const expected = static_cast<std::size_t>(n) * static_cast<std::size_t>(n) * static_cast<std::size_t>(n) * 3u;
	if (vals.size() != expected) {
		return false;
	}
	std::memset(out.WetAsphalt, 0, sizeof(out.WetAsphalt));
	if (n == SIZE) {
		std::memcpy(out.Data, vals.data(), sizeof(out.Data));
		return true;
	}
	auto at = [&](int ri, int gi, int bi, int ch) -> float {
		return vals[static_cast<std::size_t>(((bi * n + gi) * n + ri) * 3 + ch)];
	};
	float const scale = static_cast<float>(n - 1) / static_cast<float>(SIZE - 1);
	for (int b = 0; b < SIZE; ++b) {
		float const fb = static_cast<float>(b) * scale;
		int const b0 = std::min(static_cast<int>(std::floor(fb)), n - 1);
		int const b1 = std::min(b0 + 1, n - 1);
		float const tb = fb - static_cast<float>(b0);
		for (int g = 0; g < SIZE; ++g) {
			float const fg = static_cast<float>(g) * scale;
			int const g0 = std::min(static_cast<int>(std::floor(fg)), n - 1);
			int const g1 = std::min(g0 + 1, n - 1);
			float const tg = fg - static_cast<float>(g0);
			for (int r = 0; r < SIZE; ++r) {
				float const fr = static_cast<float>(r) * scale;
				int const r0 = std::min(static_cast<int>(std::floor(fr)), n - 1);
				int const r1 = std::min(r0 + 1, n - 1);
				float const tr = fr - static_cast<float>(r0);
				int const dst = Index(r, g, b);
				for (int ch = 0; ch < 3; ++ch) {
					float const c00 = at(r0, g0, b0, ch) + (at(r1, g0, b0, ch) - at(r0, g0, b0, ch)) * tr;
					float const c10 = at(r0, g1, b0, ch) + (at(r1, g1, b0, ch) - at(r0, g1, b0, ch)) * tr;
					float const c01 = at(r0, g0, b1, ch) + (at(r1, g0, b1, ch) - at(r0, g0, b1, ch)) * tr;
					float const c11 = at(r0, g1, b1, ch) + (at(r1, g1, b1, ch) - at(r0, g1, b1, ch)) * tr;
					float const c0 = c00 + (c10 - c00) * tg;
					float const c1 = c01 + (c11 - c01) * tg;
					out.Data[dst + ch] = Clamp01(c0 + (c1 - c0) * tb);
				}
			}
		}
	}
	return true;
}

inline std::string Format_Cube(Cube const & cube, char const * title)
{
	std::string out;
	out.reserve(CUBE_ENTRIES * 28 + 128);
	out += "TITLE \"";
	out += (title != nullptr && title[0] != '\0') ? title : "OpenTS LUT";
	out += "\"\n";
	out += "LUT_3D_SIZE 16\n";
	out += "DOMAIN_MIN 0.0 0.0 0.0\n";
	out += "DOMAIN_MAX 1.0 1.0 1.0\n";
	char buf[64];
	for (int b = 0; b < SIZE; ++b) {
		for (int g = 0; g < SIZE; ++g) {
			for (int r = 0; r < SIZE; ++r) {
				int const idx = Index(r, g, b);
				std::snprintf(buf, sizeof(buf), "%.6f %.6f %.6f\n",
					cube.Data[idx + 0], cube.Data[idx + 1], cube.Data[idx + 2]);
				out += buf;
			}
		}
	}
	return out;
}

inline bool Is_Supported_Env(Atmosphere::Env env)
{
	return env == Atmosphere::ENV_TEMPERATE
		|| env == Atmosphere::ENV_DESERT
		|| env == Atmosphere::ENV_MUTATED
		|| env == Atmosphere::ENV_TUNDRA
		|| env == Atmosphere::ENV_TAIGA
		|| env == Atmosphere::ENV_TOKYO;
}

/// Evaluates whether an Original TS environment uses the 3D colour LUT pass and computes its blend parameters.
inline LookParams Evaluate(Atmosphere::Env env, Atmosphere::State const & st, float hour, float wet, float precip, float ion)
{
	LookParams out;
	if (!Is_Supported_Env(env)) {
		return out;
	}
	float const keep = Clamp01(st.StormKeep * (1.0f - Clamp01(ion)));
	Atmosphere::Daypart_Mix(hour, out.DayMix);
	float const night = out.DayMix[3];
	float const dusk = out.DayMix[2];
	bool const is_snow = (env == Atmosphere::ENV_TUNDRA || env == Atmosphere::ENV_TAIGA);
	float const eff_wet = is_snow ? 0.0f : Clamp01(std::max(wet, precip));

	bool const is_tokyo = (env == Atmosphere::ENV_TOKYO);
	out.Strength = Clamp01((is_tokyo ? 0.45f : (is_snow ? 0.40f : 0.38f)) * keep);
	out.NeonProtect = Clamp01((0.45f + 0.55f * std::max(night, 0.70f * dusk)) * keep);
	out.WetContrast = Clamp01(eff_wet * ((is_tokyo ? 0.45f : 0.40f) + 0.55f * std::max(night, 0.50f * dusk)) * keep);
	out.Wet = eff_wet;

	int const env_bits = std::clamp(static_cast<int>(env), 0, 7);
	int const q0 = static_cast<int>(std::lround(out.DayMix[0] * 32.0f));
	int const q1 = static_cast<int>(std::lround(out.DayMix[1] * 32.0f));
	int const q2 = static_cast<int>(std::lround(out.DayMix[2] * 32.0f));
	int const q3 = static_cast<int>(std::lround(out.DayMix[3] * 32.0f));
	int const qw = static_cast<int>(std::lround(out.Wet * 16.0f));
	out.QuantKey = 1 + (env_bits | (q0 << 3) | (q1 << 9) | (q2 << 15) | (q3 << 21) | (qw << 27));
	return out;
}

} // namespace ColorLut
