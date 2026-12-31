/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Biome-aware frontal weather cycles, scripted/random starts, wind speed, and frontal heading.

#include "weathercycle.h"

#include <cstdio>
#include <cstring>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	using namespace WeatherCycle;
	int const TPM = 900; // 15 ticks/s * 60
	int const TPS = 15;

	// 1. 0% Temperate, Pacific Northwest, and Tokyo dust storms over 10,000 transitions each + frontal invariants across all biomes.
	{
		int temp_dust = 0;
		int pnw_dust = 0;
		int tokyo_dust = 0;
		int temp_rain = 0, pnw_rain = 0;
		int pnw_ion = 0, mut_ion = 0;
		bool clear_to_heavy_or_ion = false;
		bool heavy_to_clear = false;
		bool ion_to_clear = false;
		int tundra_bliz = 0, taiga_bliz = 0;
		int desert_warm_dust = 0, desert_night_dust = 0;

		for (int biome = BIOME_TUNDRA; biome <= BIOME_BADLANDS; ++biome) {
			for (int band = BAND_NIGHT; band <= BAND_DUSK; ++band) {
				int prev = SYS_CLEAR;
				for (unsigned k = 0; k < 2500u; ++k) {
					unsigned const roll = WeatherWind::Weather_Hash(static_cast<unsigned>(biome * 100 + band), k, 0xA11u);
					int const next = Next_System(prev, biome, band, true, roll);
					if (biome == BIOME_TEMPERATE && next == SYS_DUST) temp_dust++;
					if (biome == BIOME_PACIFICNW && next == SYS_DUST) pnw_dust++;
					if (biome == BIOME_TOKYO && next == SYS_DUST) tokyo_dust++;
					if (next == SYS_LIGHT || next == SYS_HEAVY) {
						if (biome == BIOME_TEMPERATE) temp_rain++;
						if (biome == BIOME_PACIFICNW) pnw_rain++;
					}
					if (next == SYS_ION) {
						if (biome == BIOME_PACIFICNW) pnw_ion++;
						if (biome == BIOME_MUTATED) mut_ion++;
					}
					if (prev == SYS_CLEAR && (next == SYS_HEAVY || next == SYS_ION || next == SYS_STORM)) clear_to_heavy_or_ion = true;
					if ((prev == SYS_HEAVY || prev == SYS_STORM) && next == SYS_CLEAR) heavy_to_clear = true;
					if (prev == SYS_ION && next == SYS_CLEAR) ion_to_clear = true;
					if (biome == BIOME_TUNDRA && next == SYS_DUST) tundra_bliz++;
					if (biome == BIOME_TAIGA && next == SYS_DUST) taiga_bliz++;
					if (biome == BIOME_DESERT && band == BAND_DAY && prev == SYS_CLEAR && next == SYS_DUST) desert_warm_dust++;
					if (biome == BIOME_DESERT && band == BAND_NIGHT && prev == SYS_CLEAR && next == SYS_DUST) desert_night_dust++;
					prev = next;
				}
			}
		}
		Check(temp_dust == 0, "Temperate never produces dust storms over 10,000 transitions");
		Check(pnw_dust == 0, "Pacific Northwest never produces dust storms either");
		Check(tokyo_dust == 0, "Tokyo Blue Zone never produces dust storms");
		Check(pnw_rain > temp_rain && System_Length_Ticks(SYS_LIGHT, BIOME_PACIFICNW, 0u, TPM) > System_Length_Ticks(SYS_LIGHT, BIOME_TEMPERATE, 0u, TPM),
			"it rains more often there than on Temperate, and longer");
		Check(Has_Own_Ion_Storms(BIOME_MUTATED) && Has_Own_Ion_Storms(BIOME_PACIFICNW) && !Has_Own_Ion_Storms(BIOME_TUNDRA) && !Has_Own_Ion_Storms(BIOME_TAIGA)
			&& !Has_Own_Ion_Storms(BIOME_TEMPERATE) && !Has_Own_Ion_Storms(BIOME_DESERT) && !Has_Own_Ion_Storms(BIOME_TOKYO) && !Has_Own_Ion_Storms(-1),
			"only Mutated and Pacific Northwest have ion storms of their own (Tokyo Blue Zone stays off on Auto)");
		Check(pnw_ion > 0 && pnw_ion < mut_ion, "Pacific Northwest gets rogue ion storms less often than Mutated");
		Check(!clear_to_heavy_or_ion, "Clear never jumps directly to Heavy, Storm, or Ion");
		Check(!heavy_to_clear, "Heavy/Storm never jumps directly to Clear");
		Check(!ion_to_clear, "Ion never jumps directly to Clear");
		Check(tundra_bliz > taiga_bliz, "Tundra produces more blizzards than Taiga");
		Check(desert_warm_dust > desert_night_dust, "Desert afternoon/day raises more dust storms than night");
	}

	// 2. Initial_System: campaign Clear, skirmish seeded random, StartWeather overrides.
	{
		bool campaign_always_clear = true;
		bool skirmish_saw_non_clear = false;
		bool skirmish_deterministic = true;
		for (unsigned seed = 1u; seed <= 64u; ++seed) {
			int t = 0, len = 0, inten = 0;
			Initial_System(BIOME_TEMPERATE, true, false, START_AUTO, seed, t, len, inten, TPM);
			if (t != SYS_CLEAR) campaign_always_clear = false;

			int t1 = 0, l1 = 0, i1 = 0, t2 = 0, l2 = 0, i2 = 0;
			Initial_System(BIOME_TEMPERATE, true, true, START_AUTO, seed, t1, l1, i1, TPM);
			Initial_System(BIOME_TEMPERATE, true, true, START_AUTO, seed, t2, l2, i2, TPM);
			if (t1 != t2 || l1 != l2 || i1 != i2) skirmish_deterministic = false;
			if (t1 != SYS_CLEAR) skirmish_saw_non_clear = true;
			if (t1 == SYS_DUST) skirmish_deterministic = false;
		}
		Check(campaign_always_clear, "campaign starts always begin in Clear");
		Check(skirmish_saw_non_clear, "skirmish random starts vary beyond Clear");
		Check(skirmish_deterministic, "skirmish random starts are deterministic and dust-free on Temperate");

		int t = 0, len = 0, inten = 0;
		Check(Start_Override_From_Name("Blizzard") == START_BLIZZARD && Start_Override_From_Name("ionstorm") == START_ION
			&& Start_Override_From_Name("Fog") == START_FOG && Start_Override_From_Name("rain") == START_LIGHT,
			"StartWeather names parse case-insensitively");
		Initial_System(BIOME_TUNDRA, true, false, START_BLIZZARD, 42u, t, len, inten, TPM);
		Check(t == SYS_DUST, "scripted Blizzard overrides campaign Clear on snow");
		Initial_System(BIOME_TEMPERATE, false, false, START_ION, 42u, t, len, inten, TPM);
		Check(t == SYS_HEAVY, "scripted Ion downgrades to Heavy when ion disallowed");
		Initial_System(BIOME_TEMPERATE, true, false, START_ION, 42u, t, len, inten, TPM);
		Check(t == SYS_ION, "scripted Ion starts in Ion when allowed");
		Initial_System(BIOME_DESERT, true, false, START_DUST, 42u, t, len, inten, TPM);
		Check(t == SYS_DUST, "scripted Dust starts in Dust on Desert");
		Initial_System(BIOME_TEMPERATE, true, false, START_FOG, 42u, t, len, inten, TPM);
		Check(t == SYS_CLEAR && len >= 3 * TPM, "scripted Fog starts in Clear system for opening fog veil");
		Initial_System(BIOME_PACIFICNW, true, false, START_BLIZZARD, 42u, t, len, inten, TPM);
		Check(t == SYS_HEAVY, "scripted Blizzard is heavy rain in the Pacific Northwest");
		Initial_System(BIOME_TOKYO, true, false, START_BLIZZARD, 42u, t, len, inten, TPM);
		Check(t == SYS_HEAVY, "scripted Blizzard is heavy rain in Tokyo");
		int t7 = 0, l7 = 0, i7 = 0;
		Initial_System(BIOME_BADLANDS + 1, true, true, START_AUTO, 7u, t7, l7, i7, TPM);
		Initial_System(BIOME_TEMPERATE, true, true, START_AUTO, 7u, t, len, inten, TPM);
		Check(t7 == t && l7 == len && i7 == inten, "an unknown biome starts as Temperate does");
	}

	// 3. Wind_Speed bounds, monotonicity with storm levels, determinism.
	{
		bool in_bounds = true;
		for (int f = 0; f < 5000; f += 73) {
			int const s = Wind_Speed(f, 12345u, 512, 400, 300, 200, false, TPS);
			if (s < 0 || s > 1024) in_bounds = false;
			if (s != Wind_Speed(f, 12345u, 512, 400, 300, 200, false, TPS)) in_bounds = false;
		}
		int const calm = Wind_Speed(300, 99u, 0, 0, 0, 0, false, TPS);
		int const rain = Wind_Speed(300, 99u, 850, 900, 0, 0, false, TPS);
		int const bliz = Wind_Speed(300, 99u, 1024, 880, 1024, 0, true, TPS);
		Check(in_bounds, "Wind_Speed stays in 0..1024 and is deterministic");
		Check(calm < rain && rain < bliz, "Wind_Speed increases from calm to rain to blizzard");
	}

	// 4. WeatherWind::Heading_Frontal bounds, continuity, periodic turns, Force_Label.
	{
		bool ok_bounds = true;
		for (int f = 0; f < 90 * TPS * 4; f += 15) {
			int const h = WeatherWind::Heading_Frontal(2, 777u, f, 90 * TPS, SYS_OVERCAST, SYS_CLEAR, (f % 1025));
			if (h < 0 || h >= 8192) ok_bounds = false;
		}
		int const e0 = WeatherWind::Heading_Frontal(2, 777u, 10 * TPS, 90 * TPS, SYS_CLEAR, SYS_CLEAR, 1024);
		int const e1 = WeatherWind::Heading_Frontal(2, 777u, 120 * TPS, 90 * TPS, SYS_CLEAR, SYS_CLEAR, 1024);
		Check(ok_bounds, "Heading_Frontal stays in 0..8191");
		Check(e0 != e1, "Heading_Frontal shifts across 90s epochs");
		int const h_a = WeatherWind::Heading_Frontal(2, 777u, 500, 90 * TPS, SYS_HEAVY, SYS_OVERCAST, 500);
		int const h_b = WeatherWind::Heading_Frontal(2, 777u, 500, 90 * TPS, SYS_HEAVY, SYS_OVERCAST, 501);
		int diff = std::abs(h_b - h_a);
		if (diff > 4096) diff = 8192 - diff;
		Check(diff <= 4, "Heading_Frontal varies continuously across ramp_t");
		Check(std::strcmp(WeatherWind::Force_Label(100), "Calm") == 0
			&& std::strcmp(WeatherWind::Force_Label(300), "Breeze") == 0
			&& std::strcmp(WeatherWind::Force_Label(500), "Windy") == 0
			&& std::strcmp(WeatherWind::Force_Label(700), "Gale") == 0
			&& std::strcmp(WeatherWind::Force_Label(950), "Storm") == 0,
			"Force_Label covers Calm/Breeze/Windy/Gale/Storm");
	}

	std::printf("%s (%d failure%s)\n", Failures == 0 ? "PASSED" : "FAILED", Failures, Failures == 1 ? "" : "s");
	return Failures == 0 ? 0 : 1;
}
