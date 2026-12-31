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
 * The Tiberium field haze and sparks of the GPU world view, as pure functions (presentation only; tests/tibglow).
 *
 * Haze: every Tiberium cell, plant and crystal cliff in view is splatted as a wide soft bell into a grid of SCALE composite
 * pixels a sample (gpupost.cpp, fs_haze_splat.sc). The sum under a point is how dense the field is round it, measured over
 * about three cells each way; the resolve (fs_haze_resolve.sc) shapes that density with a tight ground-hugging core and, step
 * by step up through the air over the field, domain-warped rolling mist banks and finer rising vapor plumes that thin out
 * upward, drift with the wind and lean downwind, while keeping each species' own colour. What stands in the haze covers what
 * is behind and below it.
 *
 * Sparks: each Tiberium cell and glowing plant has a slot on its own cycle; a cycle lights a spark with a chance, and the
 * spark lives a short part of the cycle (shaderfx.cpp Tiberium_Spark).
 */
namespace TibGlowLook {
	static constexpr int SCALE = 8;					// Composite pixels per glow sample, each axis.
	static constexpr int RX = 18;					// Bell half width in samples (144 px, three cells) ...
	static constexpr int RY = 9;					// ... and half height (72 px, three cells).
	static constexpr float CELL_SAMPLES = 576.0f / float(SCALE * SCALE);	// One cell's diamond (48 x 24 px) in samples.
	static constexpr float GROWN = 256.0f;			// A grown Tiberium cell's weight.
	static constexpr float FULL = GROWN * (3.14159265f * float(RX) * float(RY) / 4.0f) / CELL_SAMPLES;	// The sum under a field of grown cells.
	static constexpr float CURVE = 1.0f;			// Level = (1 - exp(-CURVE x)) / (1 - exp(-CURVE)), x = sum / FULL.
	static constexpr float WHITEN = 0.07f;			// Slight pale lift on bright plume crests and dense core, keeping species colour.
	static constexpr float BREATH = 0.08f;			// Breathing depth, either way.
	static constexpr float BREATH_CELLS = 7.0f;		// Size of the parts of a field that breathe together, in cells.
	static constexpr float BREATH_RATE = 0.045f;	// Noise drift a game second (a part swells and settles over about 15 s).
	static constexpr float DAY = 0.085f;			// Peak strength by day ...
	static constexpr float NIGHT = 0.46f;			// ... and at full night (screen blend, x the ion storm's Tiberium share).
	static constexpr float HAZE_WARP_SAMPLES = 3.0f;	// Curl offset of the density lookup (samples, scaled by reach).
	static constexpr float HAZE_MIST_HEIGHT = 24.0f;	// How high the mist reaches above the field (composite pixels, two levels) ...
	static constexpr float HAZE_PLUME_HEIGHT = 36.0f;	// ... and the plumes, three levels.
	static constexpr float HAZE_LEAN = 0.5f;			// How far a plume leans downwind per pixel of height, per unit of wind (1: a fair breeze) ...
	static constexpr float HAZE_LEAN_MAX = 1.0f;		// ... and at most, in a storm.
	static constexpr float HAZE_CORE_EXP = 1.85f;		// Steepness of the ground-hugging core so the perimeter stays wispy.
	static constexpr float HAZE_CORE_DAY = 0.05f;		// Ground core share by day ...
	static constexpr float HAZE_CORE_NIGHT = 0.24f;		// ... and at night.
	static constexpr float HAZE_BANK_DAY = 0.85f;		// Rolling ground mist bank share by day ...
	static constexpr float HAZE_BANK_NIGHT = 0.68f;		// ... and at night.
	static constexpr float HAZE_WISP_DAY = 1.15f;		// Buoyant airborne haze plume share by day ...
	static constexpr float HAZE_WISP_NIGHT = 0.52f;		// ... and at night.
	static constexpr float HAZE_FLOOR = 0.85f;				// What the floor of a dense field keeps of the core and the mist at night, so that the crystals stand out. The plumes lose half as much.
	static constexpr float HAZE_BANK_CRYSTAL_SPARE = 0.80f;	// Share of low ground mist spared on HD crystals (core keeps 0.95).
	static constexpr float HAZE_AIR_CRYSTAL_SPARE = 0.45f;	// Share of airborne haze spared on HD crystals so vapor drifts across them.
}

namespace TibGlow {

	// The bell at an offset in samples from its source: 1 at the source, falling smoothly to 0 at the rim (fs_haze_splat.sc).
	inline float Bell(float dx, float dy)
	{
		float const nx = dx / float(TibGlowLook::RX);
		float const ny = dy / float(TibGlowLook::RY);
		float const t = 1.0f - (nx * nx + ny * ny);
		return (t > 0.0f) ? t * t * t : 0.0f;
	}

	// The glow level for a summed weight (fs_haze_resolve.sc): 0 at none, 1 over a field of grown cells.
	inline float Level(float sum)
	{
		float const x = std::max(sum, 0.0f) / TibGlowLook::FULL;
		float const k = TibGlowLook::CURVE;
		return (1.0f - std::exp(-k * x)) / (1.0f - std::exp(-k));
	}

	// The glow's peak strength (0..1) at a night level 0 (day) .. 1 (full night).
	inline float Peak(float night)
	{
		return TibGlowLook::DAY + (TibGlowLook::NIGHT - TibGlowLook::DAY) * std::clamp(night, 0.0f, 1.0f);
	}

	// The haze's lean on the screen, pixels a pixel of height, for the wind in screen axes (x right, y down).
	inline void Haze_Lean(float wind_x, float wind_y, float (&lean)[2])
	{
		float const speed = std::sqrt(wind_x * wind_x + wind_y * wind_y);
		float const share = std::min(TibGlowLook::HAZE_LEAN, TibGlowLook::HAZE_LEAN_MAX / std::max(speed, 0.001f));
		lean[0] = wind_x * share;
		lean[1] = wind_y * share;
	}

	// How far outside the view the haze grid must reach, in samples: a pixel sees the air over ground this far off.
	inline int Haze_Guard(float reach)
	{
		namespace L = TibGlowLook;
		return 1 + static_cast<int>(std::ceil(L::HAZE_WARP_SAMPLES * reach + L::HAZE_PLUME_HEIGHT * (1.0f + L::HAZE_LEAN_MAX) / float(L::SCALE)));
	}

	// Combined haze level before Peak(night) and breathing (fs_haze_resolve.sc): compact ground core plus rolling mist and rising wisps.
	inline float Haze_Mix(float lvl_raw, float lvl_mist, float billow, float wisp, float night)
	{
		namespace L = TibGlowLook;
		float const n = std::clamp(night, 0.0f, 1.0f);
		float const core = std::pow(std::max(lvl_raw, 0.0f), L::HAZE_CORE_EXP) * (L::HAZE_CORE_DAY + (L::HAZE_CORE_NIGHT - L::HAZE_CORE_DAY) * n);
		float const bank_w = L::HAZE_BANK_DAY + (L::HAZE_BANK_NIGHT - L::HAZE_BANK_DAY) * n;
		float const wisp_w = L::HAZE_WISP_DAY + (L::HAZE_WISP_NIGHT - L::HAZE_WISP_DAY) * n;
		float const mist = std::max(lvl_mist, 0.0f) * (std::clamp(billow, 0.0f, 1.0f) * bank_w + std::clamp(wisp, 0.0f, 1.0f) * wisp_w);
		return core + mist;
	}

	// 0 .. 1 from two integers (the same mix as ShaderFX::Hash).
	inline float Hash01(uint32_t a, uint32_t b)
	{
		uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
		h ^= h >> 16;
		h *= 0x85EBCA6Bu;
		h ^= h >> 13;
		h *= 0xC2B2AE35u;
		h ^= h >> 16;
		return static_cast<float>(h & 0xFFFFFFu) / 16777216.0f;
	}

	struct Spark {
		bool Lit = false;
		float Age = 0.0f;		// 0 .. 1 over its life.
		uint32_t Key = 0;		// The slot and cycle, for the spark's own place and look.
	};

	/*
	 * A spark slot at time now (seconds): its cycle lasts period + span x a hash of the slot, the cycle lights a spark with
	 * the given chance, and the spark lives life x (0.7 .. 1.3) seconds from the cycle's start.
	 */
	inline Spark Spark_Slot(uint32_t slot, float now, float chance, float period, float span, float life)
	{
		Spark s;
		if (chance <= 0.0f || period <= 0.0f || life <= 0.0f) {
			return s;
		}
		float const cycle_s = period + span * Hash01(slot, 61u);
		float const phase = now / cycle_s + Hash01(slot, 62u);
		float const whole = std::floor(phase);
		s.Key = slot ^ (static_cast<uint32_t>(static_cast<int64_t>(whole)) * 0x9E3779B9u);
		if (Hash01(s.Key, 63u) >= chance) {
			return s;
		}
		float const own = life * (0.7f + 0.6f * Hash01(s.Key, 64u));
		float const age = (phase - whole) * cycle_s / own;
		if (age >= 1.0f) {
			return s;
		}
		s.Lit = true;
		s.Age = age;
		return s;
	}

	// How bright a spark is at its age: quick to light, slow to go out.
	inline float Spark_Envelope(float age)
	{
		float const a = std::clamp(age, 0.0f, 1.0f);
		return std::min(a / 0.12f, 1.0f) * std::pow(1.0f - a, 1.5f);
	}
}
