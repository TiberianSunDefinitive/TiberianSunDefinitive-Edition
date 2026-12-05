/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "atmosphere.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

// The Mutated environment's moving light (fs_worldfx_scene.sc Mutated_Light): drifting cloud layers fixed to the
// ground whose gaps let amber light through, whose shade is violet and whose edges are coloured, green toxic patches
// that swell and fade, and an ion charge's violet flicker. Picture only: a pure function of the day part, the
// atmosphere's event, the game time and a seed; nothing here is saved or read by the simulation.
namespace MutatedLook
{
	// The looks the owner chose between ([Benchmark] MutatedLook). Shafts is the default: the owner's choice of 2026-12-05
	// ("I kinda want v2."); the other two stay selectable by the bench key.
	enum Variant : int {
		VARIANT_FILTERED = 0,	// Light filtered through a moving cloud field: amber gaps, violet shade, coloured edges.
		VARIANT_SPLIT,			// A split tone by light and shade (amber light, green middle, violet shade) in slow colour fields, little cloud shade.
		VARIANT_SHAFTS,			// Denser, darker cloud with coloured light shafts where it breaks. The default.
		VARIANT_COUNT
	};
	constexpr Variant VARIANT_DEFAULT = VARIANT_SHAFTS;	// What plays with no bench key.

	// Sizes of the fields on the ground, map pixels (one noise unit), and how fast they drift with the wind, px per game second.
	constexpr float LAYER_A_PX = 2100.0f;	// The cloud banks.
	constexpr float LAYER_B_PX = 780.0f;	// Smaller, faster cloud under them.
	constexpr float TOXIC_PX = 1300.0f;		// Green toxic patches near the ground.
	constexpr float LAYER_A_SPEED = 14.0f;
	constexpr float LAYER_B_SPEED = 27.0f;
	constexpr float TOXIC_SPEED = 5.0f;
	constexpr float LAYER_B_VEER = 0.35f;	// The lower layer's heading off the wind, radians.
	constexpr float SHAFT_STEP_PX = 150.0f;	// Distance between the taps of a light shaft toward the sun.

	struct Input {
		float DayMix[4] = {0.0f, 1.0f, 0.0f, 0.0f};	// Dawn, day, dusk, night (Atmosphere::Daypart_Mix).
		float Hour = 12.0f;
		Atmosphere::Kind Event = Atmosphere::KIND_NONE;
		float EventLevel = 0.0f;					// 0..1 after its ramps.
		double Seconds = 0.0;						// Game seconds.
		std::uint32_t Seed = 0;
		float StormKeep = 1.0f;						// How much of the atmosphere a director's storm leaves, 1 none .. 0.
		Variant Look = VARIANT_DEFAULT;
	};

	// Colours are multiplies on the picture at full share; luma about 1 for light, below 1 for shade.
	struct Look {
		float Strength = 0.0f;		// 0 draws nothing.
		float Cover = 0.0f;			// Share of the ground under cloud, 0..1.
		float Soft = 0.08f;			// Half width of a cloud edge in noise density: wide, so no edge is a line.
		float Split = 0.0f;			// Share of light and shade taken from the picture's own tones instead of the clouds.
		float GapRgb[3] = {1.0f, 1.0f, 1.0f};
		float GapGain = 0.0f;
		float ShadeRgb[3] = {1.0f, 1.0f, 1.0f};
		float ShadeDepth = 0.0f;
		float EdgeRgb[3] = {1.0f, 1.0f, 1.0f};
		float EdgeGain = 0.0f;
		float ToxicRgb[3] = {1.0f, 1.0f, 1.0f};
		float ToxicGain = 0.0f;
		float ToxicCut = 0.6f;		// Noise level where a toxic patch begins: lower, larger patches.
		float Flicker = 0.0f;		// Ion charge's violet flicker now, 0..1.
		float FlickerRgb[3] = {1.0f, 1.0f, 1.0f};
		float ShaftGain = 0.0f;
		float ShaftRgb[3] = {0.0f, 0.0f, 0.0f};	// Light added in the air where a shaft passes (on lit ground only).
		float ShaftDir[2] = {0.0f, -1.0f};		// Toward the sun on the ground plane (x, 2y screen axes), unit length.
		float MidRgb[3] = {1.0f, 1.0f, 1.0f};	// The green of the middle tones.
		float MidGain = 0.0f;
	};

	inline float Lerp(float a, float b, float t)
	{
		return a + (b - a) * t;
	}

	inline void Mix4(float const (&mix)[4], float const (&rgb)[4][3], float out[3])
	{
		for (int c = 0; c < 3; c++) {
			out[c] = mix[0] * rgb[0][c] + mix[1] * rgb[1][c] + mix[2] * rgb[2][c] + mix[3] * rgb[3][c];
		}
	}

	inline void Toward(float rgb[3], float const target[3], float share)
	{
		share = std::clamp(share, 0.0f, 1.0f);
		for (int c = 0; c < 3; c++) {
			rgb[c] = Lerp(rgb[c], target[c], share);
		}
	}

	/// The ion charge's flicker at a time: short violet pulses a few times a second at random, 0 most of the time.
	inline float Ion_Flicker(double seconds, std::uint32_t seed)
	{
		double const beat = seconds * 6.0;
		double const k = std::floor(beat);
		float const f = static_cast<float>(beat - k);
		std::uint32_t const bucket = static_cast<std::uint32_t>(static_cast<long long>(k) & 0x7FFFFFFF);
		float const r = Atmosphere::Unit(Atmosphere::Hash3(seed, bucket, 0x91u));
		if (r >= 0.22f) {
			return 0.0f;
		}
		float const peak = 0.55f + 0.45f * Atmosphere::Unit(Atmosphere::Hash3(seed, bucket, 0x92u));
		float const fall = 1.0f - f;
		return peak * fall * fall;
	}

	/// The look now. Pure.
	inline Look Evaluate(Input const & in)
	{
		using namespace Atmosphere;
		Look o;
		int const variant = std::clamp(static_cast<int>(in.Look), 0, static_cast<int>(VARIANT_COUNT) - 1);
		float const keep = std::clamp(in.StormKeep, 0.0f, 1.0f);
		if (keep <= 0.0f) {
			return o;
		}
		float const sec = static_cast<float>(std::fmod(std::max(in.Seconds, 0.0), 86400.0));
		float const night = std::clamp(in.DayMix[3], 0.0f, 1.0f);
		float const level = std::clamp(in.EventLevel, 0.0f, 1.0f);

		// By day part: dawn, day, dusk, night.
		static float const gap[4][3] = {{1.24f, 1.04f, 0.80f}, {1.18f, 1.08f, 0.82f}, {1.28f, 1.00f, 0.74f}, {1.04f, 1.00f, 1.16f}};
		static float const shade[4][3] = {{0.90f, 0.76f, 1.00f}, {0.90f, 0.80f, 0.98f}, {0.90f, 0.72f, 1.00f}, {0.88f, 0.72f, 0.98f}};
		static float const edge[4][3] = {{1.20f, 0.96f, 1.10f}, {1.04f, 1.16f, 0.84f}, {1.18f, 0.92f, 1.14f}, {0.94f, 1.10f, 1.12f}};
		static float const toxic[4][3] = {{0.86f, 1.16f, 0.84f}, {0.84f, 1.16f, 0.86f}, {0.86f, 1.14f, 0.86f}, {0.80f, 1.26f, 0.88f}};
		static float const shaft[4][3] = {{0.16f, 0.10f, 0.04f}, {0.14f, 0.11f, 0.05f}, {0.18f, 0.09f, 0.04f}, {0.05f, 0.05f, 0.09f}};
		Mix4(in.DayMix, gap, o.GapRgb);
		Mix4(in.DayMix, shade, o.ShadeRgb);
		Mix4(in.DayMix, edge, o.EdgeRgb);
		Mix4(in.DayMix, toxic, o.ToxicRgb);
		Mix4(in.DayMix, shaft, o.ShaftRgb);
		o.FlickerRgb[0] = 1.06f;
		o.FlickerRgb[1] = 0.84f;
		o.FlickerRgb[2] = 1.30f;
		o.MidRgb[0] = 0.95f;
		o.MidRgb[1] = 1.07f;
		o.MidRgb[2] = 0.94f;

		// The air breathes without any event: a cloud bank passing and a green bloom swelling over about a minute.
		float const breath = Noise(sec / 55.0f, in.Seed, 0x5101u);
		float const swell = Noise(sec / 38.0f, in.Seed, 0x5102u);
		float cover = 0.46f + 0.28f * (breath - 0.5f);
		float gap_gain = Lerp(1.0f, 0.6f, night);
		float shade_depth = 1.0f;
		float edge_gain = 1.0f;
		float toxic_gain = (0.45f + 0.55f * swell) * Lerp(1.0f, 1.4f, night);
		float toxic_cut = 0.64f - 0.12f * swell;

		switch (in.Event) {
			case KIND_SPORE_BLOOM:
				toxic_gain += 0.9f * level;
				toxic_cut -= 0.16f * level;
				break;
			case KIND_TIB_GAS:
				toxic_gain += 0.5f * level;
				cover += 0.10f * level;
				break;
			case KIND_TIB_HAZE:
				toxic_gain += 0.6f * level;
				cover += 0.15f * level;
				gap_gain *= 1.0f - 0.4f * level;
				break;
			case KIND_ION_CHARGE: {
				static float const violet[3] = {1.10f, 0.86f, 1.26f};
				Toward(o.EdgeRgb, violet, 0.8f * level);
				o.Flicker = level * Ion_Flicker(in.Seconds, in.Seed);
				break;
			}
			case KIND_RAIN:
				cover += 0.30f * level;
				gap_gain *= 1.0f - 0.5f * level;
				shade_depth *= 1.0f + 0.2f * level;
				break;
			case KIND_CRYSTAL_DUST: {
				static float const cyan[3] = {0.86f, 1.12f, 1.18f};
				Toward(o.EdgeRgb, cyan, 0.8f * level);
				edge_gain += 0.3f * level;
				break;
			}
			default:
				break;
		}

		switch (variant) {
			case VARIANT_SPLIT:
				o.Split = 0.8f;
				shade_depth *= 0.55f;
				gap_gain *= 0.8f;
				edge_gain *= 0.4f;
				o.MidGain = 1.0f;
				break;
			case VARIANT_SHAFTS:
				o.Split = 0.1f;
				cover += 0.14f;
				shade_depth *= 1.25f;
				gap_gain *= 1.2f;
				o.ShaftGain = 1.0f;
				o.MidGain = 0.3f;
				break;
			default:
				o.Split = 0.25f;
				o.MidGain = 0.5f;
				break;
		}

		// Toward the sun: from the east in the morning, the west in the evening, overhead at night (no shafts then).
		float const lean = std::clamp((in.Hour - 12.0f) / 6.0f, -1.0f, 1.0f);
		float const dx = -0.6f * lean;
		float const dy = -1.0f;
		float const len = std::sqrt(dx * dx + dy * dy);
		o.ShaftDir[0] = dx / len;
		o.ShaftDir[1] = dy / len;
		o.ShaftGain *= 1.0f - 0.7f * night;

		o.Cover = std::clamp(cover, 0.05f, 0.85f);
		o.GapGain = std::clamp(gap_gain, 0.0f, 1.5f);
		o.ShadeDepth = std::clamp(shade_depth, 0.0f, 1.5f);
		o.EdgeGain = std::clamp(edge_gain, 0.0f, 1.5f);
		o.ToxicGain = std::clamp(toxic_gain, 0.0f, 2.0f);
		o.ToxicCut = std::clamp(toxic_cut, 0.3f, 0.8f);
		o.Strength = keep;
		return o;
	}

	/// The heading of a layer on the ground plane (x, 2y screen axes) from the wind's screen direction, turned by veer.
	inline void Layer_Heading(float screen_x, float screen_y, float veer, float out[2])
	{
		float gx = screen_x;
		float gy = 2.0f * screen_y;
		float const len = std::sqrt(gx * gx + gy * gy);
		if (len < 1.0e-6f) {
			gx = 1.0f;
			gy = 0.0f;
		} else {
			gx /= len;
			gy /= len;
		}
		float const c = std::cos(veer);
		float const s = std::sin(veer);
		out[0] = gx * c - gy * s;
		out[1] = gx * s + gy * c;
	}
}
