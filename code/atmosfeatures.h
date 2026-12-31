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

// The atmosphere options of the Temperate, Pacific Northwest and Desert environments, one bit per Option. None changes
// anything on the Mutated or the snow environments. Picture only: nothing here is saved, hashed or read by the simulation.
// With the atmosphere off (a bench run's ShotWx mode 0) none of them draws (Active_Mask).
namespace AtmosFeatures
{
	enum Option : int {
		OPT_HAZE = 0,	// Air: a thin standing aerial haze in the environment's colour.
		OPT_MIST,		// Air: low mist banks at dawn (Temperate).
		OPT_SAND,		// Air: fine sand skittering along the ground with the gusts (Desert).
		OPT_RELIEF,		// Ground: a light and shade split grade in the environment's own colours, as on Mutated.
		OPT_PATCHES,	// Ground: large still patches of ground colour (damp on Temperate, bleached on Desert).
		OPT_GLOW,		// Ground: Tiberium glow lifted by day, as on Mutated.
		OPT_DEW,		// Ground: dew wets the ground at dawn and dries by mid morning (Temperate).
		OPT_DUST,		// Ground: a film of dust on vehicles and structures by day (Desert).
		OPT_COUNT
	};

	/// Every option on, as the game draws them.
	constexpr unsigned ALL_MASK = (1u << OPT_COUNT) - 1u;

	struct OptionInfo {
		bool Ground;
		bool Temperate;			// Shows on the Temperate and the Pacific Northwest environments ...
		bool Desert;			// ... on the Desert one ...
		bool Urban;				// ... and on clean Blue-Zone Tokyo (no swamp patches or mutated Tiberium daytime glow).
		float Strength;			// Its strength: 1 is the look the owner chose (100 percent).
	};

	constexpr float STRENGTH_HAZE = 1.0f;
	constexpr float STRENGTH_MIST = 1.0f;
	constexpr float STRENGTH_SAND = 1.0f;
	constexpr float STRENGTH_RELIEF = 1.0f;
	constexpr float STRENGTH_PATCHES = 1.0f;
	constexpr float STRENGTH_GLOW = 1.0f;
	constexpr float STRENGTH_DEW = 1.0f;
	constexpr float STRENGTH_DUST = 1.0f;

	inline OptionInfo const & Info(int option)
	{
		static OptionInfo const table[OPT_COUNT] = {
			{false, true,  true,  true,  STRENGTH_HAZE},
			{false, true,  false, true,  STRENGTH_MIST},
			{false, false, true,  false, STRENGTH_SAND},
			{true,  true,  true,  true,  STRENGTH_RELIEF},
			{true,  true,  true,  false, STRENGTH_PATCHES},
			{true,  true,  true,  false, STRENGTH_GLOW},
			{true,  true,  false, true,  STRENGTH_DEW},
			{true,  false, true,  false, STRENGTH_DUST},
		};
		return table[std::clamp(option, 0, static_cast<int>(OPT_COUNT) - 1)];
	}

	constexpr unsigned Bit(Option option)
	{
		return 1u << static_cast<unsigned>(option);
	}

	/// Is the option switched on in the mask and shown in this environment?
	inline bool On(unsigned mask, Option option, Atmosphere::Env env)
	{
		if ((mask & Bit(option)) == 0) {
			return false;
		}
		OptionInfo const & info = Info(option);
		bool const green = (env == Atmosphere::ENV_TEMPERATE || env == Atmosphere::ENV_PACIFICNW);
		return (green && info.Temperate) || ((env == Atmosphere::ENV_DESERT || env == Atmosphere::ENV_BADLANDS) && info.Desert) || (env == Atmosphere::ENV_TOKYO && info.Urban);
	}

	/// The options in force under an atmosphere mode: none with it off.
	constexpr unsigned Active_Mask(unsigned mask, int atmosphere_mode)
	{
		return atmosphere_mode > 0 ? (mask & ALL_MASK) : 0u;
	}

	/// The one hour every option reads: the hour of the drawn world (IonStormClass::Render_Daylight_Look's look.Hour,
	/// the sun's and the shadows' hour), from the day clock's position 0..65535; noon without a day clock.
	inline float Feature_Hour(bool hourly, int day_u)
	{
		return hourly ? static_cast<float>(day_u) * 24.0f / 65536.0f : 12.0f;
	}

	constexpr float HAZE_TEMPERATE = 0.035f;
	constexpr float HAZE_DESERT = 0.045f;
	constexpr float MIST_LEVEL = 0.55f;		// Dawn mist banks at full dawn.
	constexpr float SAND_LEVEL = 0.38f;		// Sand drift in a full gust.

	inline void Put_Dusting(Atmosphere::State & s, Atmosphere::Kind kind, float level)
	{
		level = std::clamp(level, 0.0f, 1.0f);
		if (level <= 0.0f) {
			return;
		}
		int const slot = (s.Dust[0] == Atmosphere::KIND_NONE || s.DustLevel[0] <= 0.0f) ? 0 : 1;
		s.Dust[slot] = kind;
		s.DustLevel[slot] = level;
	}

	/// Air options: changes the atmosphere at an hour, before a director's storm takes its share. Atmosphere off keeps it.
	inline void Apply_Air(unsigned mask, Atmosphere::Env env, Atmosphere::Mode mode, float hour, Atmosphere::State & s)
	{
		using namespace Atmosphere;
		if (mask == 0 || mode == MODE_OFF) {
			return;
		}
		float mix[4];
		Daypart_Mix(hour, mix);
		float const scale = Get_Mode_Scale(mode).DustScale;
		if (On(mask, OPT_HAZE, env)) {
			static float const temperate[3] = {0.60f, 0.68f, 0.80f};
			static float const desert[3] = {0.80f, 0.64f, 0.44f};
			static float const coast[3] = {0.66f, 0.76f, 0.72f};
			static float const tokyo[3] = {0.68f, 0.76f, 0.88f};
			float const * rgb = (env == ENV_DESERT || env == ENV_BADLANDS) ? desert : ((env == ENV_PACIFICNW) ? coast : ((env == ENV_TOKYO) ? tokyo : temperate));
			float const base_haze = (env == ENV_DESERT || env == ENV_BADLANDS) ? HAZE_DESERT : ((env == ENV_TOKYO) ? 0.025f : HAZE_TEMPERATE);
			float const haze = std::clamp(base_haze * scale * STRENGTH_HAZE, 0.0f, 0.3f);
			if (s.Fog < haze) {
				float const share = s.Fog / (s.Fog + haze);
				for (int c = 0; c < 3; c++) {
					s.FogRgb[c] = rgb[c] + (s.FogRgb[c] - rgb[c]) * share;
				}
				s.Fog = haze;
			}
			s.HazeFog = std::max(s.HazeFog, haze);
		}
		if (On(mask, OPT_MIST, env)) {
			Kind const mist_kind = (env == ENV_PACIFICNW) ? KIND_RIVER_FOG : ((env == ENV_TOKYO) ? KIND_HARBOR_MIST : KIND_GROUND_MIST);
			Put_Dusting(s, mist_kind, MIST_LEVEL * (mix[0] + 0.4f * mix[3]) * scale * STRENGTH_MIST);
		}
		if (On(mask, OPT_SAND, env)) {
			Put_Dusting(s, KIND_SAND_DRIFT, SAND_LEVEL * (0.4f + 0.6f * s.Gust) * (1.0f - 0.80f * mix[3]) * scale * STRENGTH_SAND);
		}
	}

	constexpr float RELIEF_SHARE = 0.55f;	// Relief's grade at strength 1.
	constexpr float PATCH_SHARE = 0.35f;	// Patches at strength 1, with Relief or without.
	constexpr float PATCH_PX = 900.0f;		// Size of a patch, map pixels.
	constexpr float PATCH_CUT = 0.52f;
	constexpr int GROUND_PARAMS = 16;		// gpupost.h GPU_GROUND_VEC4 * 4.

	/// Relief and Patches for the normal scene program (fs_worldfx_scene.sc u_fxGround): fills the layout and returns
	/// true when either draws. day_mix: Atmosphere::Daypart_Mix at the drawn hour. keep: the share a director's storm
	/// leaves (Atmosphere::State StormKeep). Each has its own share, so Patches alone brings no grade.
	inline bool Ground_Params(unsigned mask, Atmosphere::Env env, float const (&day_mix)[4], unsigned seed, float keep,
		float (&p)[GROUND_PARAMS])
	{
		using namespace Atmosphere;
		for (float & v : p) {
			v = 0.0f;
		}
		bool const relief = On(mask, OPT_RELIEF, env);
		bool const patches = On(mask, OPT_PATCHES, env);
		if (!relief && !patches) {
			return false;
		}
		bool const desert = (env == ENV_DESERT || env == ENV_BADLANDS);
		float const night = std::clamp(day_mix[3], 0.0f, 1.0f);
		keep = std::clamp(keep, 0.0f, 1.0f);
		static float const gap_temperate[3] = {1.10f, 1.05f, 0.92f};
		static float const gap_desert[3] = {1.16f, 1.03f, 0.84f};
		static float const gap_coast[3] = {1.03f, 1.07f, 0.97f};
		static float const gap_tokyo[3] = {1.08f, 1.02f, 0.92f};
		float const * gap = desert ? gap_desert : ((env == ENV_PACIFICNW) ? gap_coast : ((env == ENV_TOKYO) ? gap_tokyo : gap_temperate));
		static float const damp[3] = {0.84f, 0.93f, 0.80f};
		static float const bleach[3] = {1.14f, 1.10f, 1.02f};
		if (relief) {
			p[0] = std::clamp(RELIEF_SHARE * STRENGTH_RELIEF, 0.0f, 1.0f) * keep;
			p[1] = 0.50f;
			p[2] = 1.0f - 0.85f * night;
		}
		if (patches) {
			p[3] = std::clamp(PATCH_SHARE * STRENGTH_PATCHES, 0.0f, 1.0f) * keep;
		}
		for (int c = 0; c < 3; c++) {
			p[4 + c] = gap[c];
			p[8 + c] = desert ? bleach[c] : damp[c];
		}
		p[11] = PATCH_CUT;
		p[12] = 64.0f * Unit(Hash3(seed, 4u, 0x5A11u));
		p[13] = 64.0f * Unit(Hash3(seed, 5u, 0x5A11u));
		p[14] = 1.0f / PATCH_PX;
		p[15] = 1.5f * (1.0f - 0.5f * night) * STRENGTH_PATCHES;
		return p[0] > 0.0f || p[3] > 0.0f;
	}

	/// Tiberium glow share (ion.cpp Render_Tiberium_Share) at a night level 0..1: lifted by day, as on Mutated.
	inline float Glow_Share(unsigned mask, Atmosphere::Env env, float night)
	{
		return On(mask, OPT_GLOW, env) ? 1.0f + 0.5f * STRENGTH_GLOW * (1.0f - std::clamp(night, 0.0f, 1.0f)) : 1.0f;
	}

	/// The least wetness of the ground at an hour: dew at dawn.
	inline float Dew_Wet(unsigned mask, Atmosphere::Env env, float hour)
	{
		if (!On(mask, OPT_DEW, env)) {
			return 0.0f;
		}
		float mix[4];
		Atmosphere::Daypart_Mix(hour, mix);
		return std::clamp(0.5f * mix[0] * STRENGTH_DEW, 0.0f, 1.0f);
	}

	/// The least dust film on vehicles and structures at an hour: subtle clear-day baseline so units
	/// stay crisp in fair desert weather while active dust storms/gusts carry full accumulation.
	inline float Dust_Film(unsigned mask, Atmosphere::Env env, float hour)
	{
		if (!On(mask, OPT_DUST, env)) {
			return 0.0f;
		}
		float mix[4];
		Atmosphere::Daypart_Mix(hour, mix);
		return std::clamp((0.06f * mix[1] + 0.03f * (mix[0] + mix[2])) * STRENGTH_DUST, 0.0f, 1.0f);
	}
}
