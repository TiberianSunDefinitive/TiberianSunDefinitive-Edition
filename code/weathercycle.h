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
#include <cctype>
#include <cstring>

#include "weatherwind.h"

namespace WeatherCycle {

// Matches ion.cpp WSYS_* ordering.
enum System {
	SYS_CLEAR = 0,
	SYS_OVERCAST = 1,
	SYS_LIGHT = 2,
	SYS_HEAVY = 3,
	SYS_ION = 4,
	SYS_DUST = 5,
	SYS_STORM = 6
};

enum StartOverride {
	START_AUTO = 0,
	START_CLEAR = 1,
	START_OVERCAST = 2,
	START_LIGHT = 3,
	START_HEAVY = 4,
	START_STORM = 5,
	START_DUST = 6,
	START_BLIZZARD = 7,
	START_ION = 8,
	START_FOG = 9
};

// Matches Atmosphere::Env ordering.
enum Biome {
	BIOME_TUNDRA = 0,
	BIOME_TAIGA = 1,
	BIOME_TEMPERATE = 2,
	BIOME_DESERT = 3,
	BIOME_MUTATED = 4,
	BIOME_PACIFICNW = 5,
	BIOME_TOKYO = 6,
	BIOME_BADLANDS = 7
};

/// Do the ion storms of the weather cycle come in this environment without the map or the lobby asking for them?
constexpr bool Has_Own_Ion_Storms(int environment)
{
	return environment == BIOME_MUTATED || environment == BIOME_PACIFICNW;
}

enum DayBand {
	BAND_NIGHT = 0,
	BAND_DAWN = 1,
	BAND_DAY = 2,
	BAND_DUSK = 3
};

inline int Day_Band(int day_u)
{
	int const u = ((day_u % 65536) + 65536) % 65536;
	int const minute = (u * 1440) / 65536;
	if (minute >= 5 * 60 && minute < 8 * 60) return BAND_DAWN;
	if (minute >= 8 * 60 && minute < 17 * 60) return BAND_DAY;
	if (minute >= 17 * 60 && minute < 20 * 60) return BAND_DUSK;
	return BAND_NIGHT;
}

inline bool Equals_NoCase(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) return false;
	while (*a != '\0' && *b != '\0') {
		if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) {
			return false;
		}
		++a;
		++b;
	}
	return *a == '\0' && *b == '\0';
}

inline int Start_Override_From_Name(char const * name)
{
	if (name == nullptr || name[0] == '\0' || Equals_NoCase(name, "Auto")) return START_AUTO;
	if (Equals_NoCase(name, "Clear") || Equals_NoCase(name, "None")) return START_CLEAR;
	if (Equals_NoCase(name, "Overcast") || Equals_NoCase(name, "Cloudy")) return START_OVERCAST;
	if (Equals_NoCase(name, "Light") || Equals_NoCase(name, "Rain") || Equals_NoCase(name, "Snow") || Equals_NoCase(name, "Drizzle")) return START_LIGHT;
	if (Equals_NoCase(name, "Heavy")) return START_HEAVY;
	if (Equals_NoCase(name, "Storm") || Equals_NoCase(name, "Thunderstorm")) return START_STORM;
	if (Equals_NoCase(name, "Dust") || Equals_NoCase(name, "DustStorm") || Equals_NoCase(name, "Sandstorm")) return START_DUST;
	if (Equals_NoCase(name, "Blizzard")) return START_BLIZZARD;
	if (Equals_NoCase(name, "Ion") || Equals_NoCase(name, "IonStorm")) return START_ION;
	if (Equals_NoCase(name, "Fog") || Equals_NoCase(name, "Mist")) return START_FOG;
	return START_AUTO;
}

inline bool Is_Snow_Biome(int biome)
{
	return biome == BIOME_TUNDRA || biome == BIOME_TAIGA;
}

inline int System_Length_Ticks(int type, int biome, unsigned roll, int ticks_per_minute)
{
	int const tpm = std::max(ticks_per_minute, 1);
	int lo = 3, hi = 7;
	switch (type) {
		case SYS_CLEAR:
			lo = (biome == BIOME_DESERT) ? 4 : 3;
			hi = (biome == BIOME_DESERT) ? 8 : 7;
			break;
		case SYS_OVERCAST:
			lo = 2;
			hi = 4;
			break;
		case SYS_LIGHT:
			lo = (biome == BIOME_PACIFICNW) ? 4 : 3;
			hi = (biome == BIOME_PACIFICNW) ? 9 : ((biome == BIOME_TAIGA) ? 7 : 6);
			break;
		case SYS_HEAVY:
		case SYS_STORM:
			lo = 2;
			hi = 4;
			break;
		case SYS_ION:
			lo = 2;
			hi = 3;
			break;
		case SYS_DUST:
			lo = 2;
			hi = (biome == BIOME_DESERT || biome == BIOME_TUNDRA) ? 4 : 3;
			break;
		default:
			break;
	}
	int const span = std::max(hi - lo, 0) * tpm;
	return lo * tpm + static_cast<int>(roll % static_cast<unsigned>(span + 1));
}

inline int Pick_Weighted(unsigned roll, int const (&weights)[7])
{
	int total = 0;
	for (int i = 0; i < 7; ++i) {
		total += std::max(weights[i], 0);
	}
	if (total <= 0) return SYS_CLEAR;
	int pick = static_cast<int>(roll % static_cast<unsigned>(total));
	for (int i = 0; i < 7; ++i) {
		int const w = std::max(weights[i], 0);
		if (pick < w) return i;
		pick -= w;
	}
	return SYS_CLEAR;
}

inline void Initial_System(int biome, bool allow_ion, bool allow_random_start, int start_override,
	unsigned seed, int & out_type, int & out_len_ticks, int & out_intensity, int ticks_per_minute)
{
	int const tpm = std::max(ticks_per_minute, 1);
	if (biome < BIOME_TUNDRA || biome > BIOME_BADLANDS) biome = BIOME_TEMPERATE;
	bool const snow = Is_Snow_Biome(biome);

	if (start_override != START_AUTO) {
		switch (start_override) {
			case START_CLEAR:
				out_type = SYS_CLEAR;
				out_len_ticks = 3 * tpm + static_cast<int>(WeatherWind::Weather_Hash(seed, 0, 0x1E57u) % static_cast<unsigned>(2 * tpm + 1));
				out_intensity = 1024;
				return;
			case START_OVERCAST: out_type = SYS_OVERCAST; break;
			case START_LIGHT:    out_type = SYS_LIGHT;    break;
			case START_HEAVY:    out_type = SYS_HEAVY;    break;
			case START_STORM:    out_type = SYS_STORM;    break;
			case START_DUST:     out_type = snow ? SYS_OVERCAST : SYS_DUST; break;
			case START_BLIZZARD: out_type = snow ? SYS_DUST : SYS_HEAVY; break;
			case START_ION:      out_type = allow_ion ? SYS_ION : SYS_HEAVY; break;
			case START_FOG:
				out_type = SYS_CLEAR;
				out_len_ticks = 3 * tpm + static_cast<int>(WeatherWind::Weather_Hash(seed, 0, 0xF061u) % static_cast<unsigned>(2 * tpm + 1));
				out_intensity = 1024;
				return;
			default:
				out_type = SYS_CLEAR;
				break;
		}
		out_len_ticks = System_Length_Ticks(out_type, biome, WeatherWind::Weather_Hash(seed, 0, 0xB220u), tpm);
		out_intensity = 768 + static_cast<int>(WeatherWind::Weather_Hash(seed, 0, 0xC330u) % 257u);
		return;
	}

	if (!allow_random_start) {
		out_type = SYS_CLEAR;
		out_len_ticks = 3 * tpm + static_cast<int>(WeatherWind::Weather_Hash(seed, 0, 0x1E57u) % static_cast<unsigned>(2 * tpm));
		out_intensity = 1024;
		return;
	}

	unsigned const roll = WeatherWind::Weather_Hash(seed, 0, 0x57A17u) % 100u;
	int const r = static_cast<int>(roll);
	switch (biome) {
		case BIOME_BADLANDS:
		case BIOME_DESERT:
			if (r < 55) out_type = SYS_CLEAR;
			else if (r < 75) out_type = SYS_OVERCAST;
			else if (r < 95) out_type = SYS_DUST;
			else out_type = SYS_LIGHT;
			break;
		case BIOME_TUNDRA:
			if (r < 30) out_type = SYS_CLEAR;
			else if (r < 60) out_type = SYS_OVERCAST;
			else if (r < 85) out_type = SYS_LIGHT;
			else out_type = SYS_DUST;
			break;
		case BIOME_TAIGA:
			if (r < 35) out_type = SYS_CLEAR;
			else if (r < 70) out_type = SYS_OVERCAST;
			else if (r < 92) out_type = SYS_LIGHT;
			else out_type = SYS_HEAVY;
			break;
		case BIOME_MUTATED:
			if (r < 25) out_type = SYS_CLEAR;
			else if (r < 60) out_type = SYS_OVERCAST;
			else if (r < 85) out_type = SYS_LIGHT;
			else out_type = SYS_HEAVY;
			break;
		case BIOME_PACIFICNW:
			if (r < 20) out_type = SYS_CLEAR;
			else if (r < 58) out_type = SYS_OVERCAST;
			else if (r < 92) out_type = SYS_LIGHT;
			else out_type = SYS_HEAVY;
			break;
		case BIOME_TOKYO:
			if (r < 34) out_type = SYS_CLEAR;
			else if (r < 66) out_type = SYS_OVERCAST;
			else if (r < 90) out_type = SYS_LIGHT;
			else out_type = SYS_HEAVY;
			break;
		case BIOME_TEMPERATE:
		default:
			if (r < 45) out_type = SYS_CLEAR;
			else if (r < 75) out_type = SYS_OVERCAST;
			else if (r < 93) out_type = SYS_LIGHT;
			else out_type = SYS_HEAVY;
			break;
	}
	int const base_len = System_Length_Ticks(out_type, biome, WeatherWind::Weather_Hash(seed, 0, 0xB221u), tpm);
	int const min_len = 2 * tpm;
	int const max_len = 5 * tpm;
	out_len_ticks = std::clamp(base_len, min_len, max_len);
	out_intensity = (out_type == SYS_CLEAR) ? 1024 : (700 + static_cast<int>(WeatherWind::Weather_Hash(seed, 0, 0xC331u) % 325u));
}

// Frontal, biome- and diurnal-aware Markov transitions.
// Guaranteed invariants:
//   - Temperate, Pacific Northwest, and Tokyo never transition to SYS_DUST.
//   - SYS_CLEAR never jumps directly to SYS_HEAVY / SYS_ION / SYS_STORM.
//   - SYS_HEAVY / SYS_STORM / SYS_ION never jump directly to SYS_CLEAR.
inline int Next_System(int prev, int biome, int day_band, bool allow_ion, unsigned roll)
{
	if (biome < BIOME_TUNDRA || biome > BIOME_BADLANDS) biome = BIOME_TEMPERATE;
	bool const snow = Is_Snow_Biome(biome);
	bool const warm_half = (day_band == BAND_DAY || day_band == BAND_DUSK);
	int w[7] = { 0, 0, 0, 0, 0, 0, 0 };

	switch (prev) {
		case SYS_CLEAR:
			if (biome == BIOME_TEMPERATE) {
				w[SYS_OVERCAST] = warm_half ? 68 : 60;
				w[SYS_CLEAR]    = warm_half ? 32 : 40;
			} else if (biome == BIOME_DESERT || biome == BIOME_BADLANDS) {
				w[SYS_CLEAR]    = warm_half ? 38 : 54;
				w[SYS_OVERCAST] = 30;
				w[SYS_DUST]     = warm_half ? 32 : 16;
			} else if (biome == BIOME_TUNDRA) {
				w[SYS_OVERCAST] = 65;
				w[SYS_CLEAR]    = 35;
			} else if (biome == BIOME_TAIGA) {
				w[SYS_OVERCAST] = 62;
				w[SYS_CLEAR]    = 38;
			} else if (biome == BIOME_PACIFICNW) {
				w[SYS_OVERCAST] = 74;
				w[SYS_CLEAR]    = 26;
			} else if (biome == BIOME_TOKYO) {
				w[SYS_OVERCAST] = warm_half ? 62 : 66;
				w[SYS_CLEAR]    = warm_half ? 38 : 34;
			} else { // BIOME_MUTATED
				w[SYS_OVERCAST] = 64;
				w[SYS_CLEAR]    = warm_half ? 20 : 28;
				w[SYS_DUST]     = warm_half ? 16 : 8;
			}
			break;

		case SYS_OVERCAST:
			if (biome == BIOME_TEMPERATE) {
				w[SYS_CLEAR] = warm_half ? 24 : 30;
				w[SYS_LIGHT] = 42;
				w[SYS_HEAVY] = warm_half ? 26 : 20;
				w[SYS_ION]   = allow_ion ? 8 : 0;
			} else if (biome == BIOME_DESERT || biome == BIOME_BADLANDS) {
				w[SYS_CLEAR] = warm_half ? 40 : 48;
				w[SYS_LIGHT] = biome == BIOME_BADLANDS ? 20 : 16;
				w[SYS_HEAVY] = (biome == BIOME_BADLANDS ? 8 : 0) + (warm_half ? 10 : 6);
				w[SYS_DUST]  = warm_half ? 28 : 22;
				w[SYS_ION]   = allow_ion ? 6 : 0;
			} else if (biome == BIOME_TUNDRA) {
				w[SYS_CLEAR] = 16;
				w[SYS_LIGHT] = 38;
				w[SYS_HEAVY] = 22;
				w[SYS_DUST]  = warm_half ? 16 : 18;
				w[SYS_ION]   = allow_ion ? 8 : 0;
			} else if (biome == BIOME_TAIGA) {
				w[SYS_CLEAR] = 18;
				w[SYS_LIGHT] = 46;
				w[SYS_HEAVY] = 22;
				w[SYS_DUST]  = 8;
				w[SYS_ION]   = allow_ion ? 6 : 0;
			} else if (biome == BIOME_PACIFICNW) {
				w[SYS_CLEAR] = 14;
				w[SYS_LIGHT] = 56;
				w[SYS_HEAVY] = 24;
				w[SYS_ION]   = allow_ion ? 6 : 0;
			} else if (biome == BIOME_TOKYO) {
				w[SYS_CLEAR] = 26;
				w[SYS_LIGHT] = 44;
				w[SYS_HEAVY] = 24;
				w[SYS_ION]   = allow_ion ? 6 : 0;
			} else { // BIOME_MUTATED
				w[SYS_CLEAR] = 14;
				w[SYS_LIGHT] = 34;
				w[SYS_HEAVY] = warm_half ? 26 : 22;
				w[SYS_DUST]  = 12;
				w[SYS_ION]   = allow_ion ? 14 : 0;
			}
			break;

		case SYS_LIGHT:
			if (biome == BIOME_TEMPERATE) {
				w[SYS_OVERCAST] = 52;
				w[SYS_HEAVY]    = warm_half ? 32 : 24;
				w[SYS_CLEAR]    = warm_half ? 16 : 24;
			} else if (biome == BIOME_DESERT || biome == BIOME_BADLANDS) {
				w[SYS_OVERCAST] = 50;
				w[SYS_CLEAR]    = 36;
				w[SYS_HEAVY]    = warm_half ? 14 : 10;
			} else if (biome == BIOME_TUNDRA) {
				w[SYS_OVERCAST] = 40;
				w[SYS_HEAVY]    = 30;
				w[SYS_DUST]     = 16;
				w[SYS_CLEAR]    = 14;
			} else if (biome == BIOME_TAIGA) {
				w[SYS_OVERCAST] = 46;
				w[SYS_HEAVY]    = 32;
				w[SYS_DUST]     = 6;
				w[SYS_CLEAR]    = 16;
			} else if (biome == BIOME_PACIFICNW) {
				w[SYS_OVERCAST] = 46;
				w[SYS_LIGHT]    = 14;
				w[SYS_HEAVY]    = 28;
				w[SYS_CLEAR]    = 12;
			} else if (biome == BIOME_TOKYO) {
				w[SYS_OVERCAST] = 48;
				w[SYS_HEAVY]    = 26;
				w[SYS_CLEAR]    = 26;
			} else { // BIOME_MUTATED
				w[SYS_OVERCAST] = 42;
				w[SYS_HEAVY]    = warm_half ? 36 : 30;
				w[SYS_ION]      = allow_ion ? 10 : 0;
				w[SYS_CLEAR]    = 12;
			}
			break;

		case SYS_HEAVY:
		case SYS_STORM:
			if (snow) {
				w[SYS_LIGHT]    = (biome == BIOME_TAIGA) ? 44 : 34;
				w[SYS_OVERCAST] = 28;
				w[SYS_DUST]     = (biome == BIOME_TUNDRA) ? 28 : 16;
				w[SYS_ION]      = allow_ion ? 10 : 0;
			} else if (biome == BIOME_MUTATED) {
				w[SYS_LIGHT]    = 40;
				w[SYS_OVERCAST] = 40;
				w[SYS_ION]      = allow_ion ? 20 : 0;
			} else if (biome == BIOME_PACIFICNW) {
				w[SYS_LIGHT]    = 61;
				w[SYS_OVERCAST] = 34;
				w[SYS_ION]      = allow_ion ? 5 : 0;
			} else if (biome == BIOME_TOKYO) {
				w[SYS_LIGHT]    = 50;
				w[SYS_OVERCAST] = 44;
				w[SYS_ION]      = allow_ion ? 6 : 0;
			} else {
				w[SYS_LIGHT]    = 48;
				w[SYS_OVERCAST] = 42;
				w[SYS_ION]      = allow_ion ? 10 : 0;
			}
			break;

		case SYS_DUST:
			if (snow) {
				w[SYS_HEAVY]    = 58;
				w[SYS_OVERCAST] = 42;
			} else {
				w[SYS_CLEAR]    = 52;
				w[SYS_OVERCAST] = 48;
			}
			break;

		case SYS_ION:
		default:
			w[SYS_OVERCAST] = 58;
			w[SYS_LIGHT]    = 42;
			break;
	}

	return Pick_Weighted(roll, w);
}

// Deterministic wind speed 0..1024 with dual-scale integer smoothstep gusts.
inline int Wind_Speed(int frame, unsigned seed, int cloud, int precip, int dust, int ion, bool snow, int ticks_per_second)
{
	int const tps = std::max(ticks_per_second, 1);
	int const c = std::clamp(cloud, 0, 1024);
	int const p = std::clamp(precip, 0, 1024);
	int const d = std::clamp(dust, 0, 1024);
	int const i = std::clamp(ion, 0, 1024);
	int base = 180 + (c * 120) / 1024 + (p * 240) / 1024 + (d * (snow ? 560 : 520)) / 1024 + (i * 480) / 1024;
	base = std::clamp(base, 0, 1024);

	int const f = std::max(frame, 0);
	auto gust_noise = [seed](int frame_val, int period, unsigned salt) {
		int const ep = frame_val / period;
		int const t = WeatherWind::Weather_Smooth(((frame_val % period) * 1024) / period);
		int const a = static_cast<int>(WeatherWind::Weather_Hash(seed, static_cast<unsigned>(ep), salt) & 1023u);
		int const b = static_cast<int>(WeatherWind::Weather_Hash(seed, static_cast<unsigned>(ep + 1), salt) & 1023u);
		return a + ((b - a) * t) / 1024;
	};
	int const g1 = gust_noise(f, 12 * tps, 0x6057u);
	int const g2 = gust_noise(f, 31 * tps, 0x6058u);
	int const gust = (g1 * 6 + g2 * 4) / 10; // 0..1023
	// Envelope 780..1240 permille (calmer in lulls, brisker in gusts).
	int const env_pm = 780 + (gust * 460) / 1024;
	return std::clamp((base * env_pm) / 1000, 0, 1024);
}

} // namespace WeatherCycle
