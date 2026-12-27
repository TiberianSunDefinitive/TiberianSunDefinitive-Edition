/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "colorlut.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-74s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	using namespace ColorLut;

	// 1. Identity cube + RGBA8 strip packing + CPU trilinear lookup accuracy.
	{
		Cube const & id = Identity_Cube();
		float max_err = 0.0f;
		for (int i = 0; i <= 10; ++i) {
			float const r = static_cast<float>(i) / 10.0f;
			for (int j = 0; j <= 10; ++j) {
				float const g = static_cast<float>(j) / 10.0f;
				float const b = static_cast<float>((i + j) % 11) / 10.0f;
				float out[3];
				Sample_Cpu(id, r, g, b, out);
				max_err = std::max(max_err, std::fabs(out[0] - r));
				max_err = std::max(max_err, std::fabs(out[1] - g));
				max_err = std::max(max_err, std::fabs(out[2] - b));
			}
		}
		Check(max_err < 1.0e-5f, "identity 3D LUT trilinear lookup is exact");

		std::uint8_t strip[STRIP_BYTES];
		Pack_Strip_Rgba8(id, strip);
		bool corners_ok = (strip[0] == 0 && strip[1] == 0 && strip[2] == 0 && strip[3] == 255);
		int const white_px = ((SIZE - 1) * STRIP_W + (SIZE - 1) * SIZE + (SIZE - 1)) * 4;
		corners_ok = corners_ok && (strip[white_px] == 255 && strip[white_px + 1] == 255 && strip[white_px + 2] == 255 && strip[white_px + 3] == 255);
		Check(corners_ok, "256x16 RGBA8 strip layout places black and white corners exactly");
	}

	// 2. All Original TS presets keep pure black exact (shroud safety) and stay finite in [0, 1].
	{
		bool bounds_ok = true;
		for (int p = PRESET_TEMPERATE_DAWN; p < PRESET_COUNT; ++p) {
			Cube const c = Build_Preset(static_cast<Preset>(p), 0.5f);
			float blk[3];
			Sample_Cpu(c, 0.0f, 0.0f, 0.0f, blk);
			if (blk[0] > 1.0e-5f || blk[1] > 1.0e-5f || blk[2] > 1.0e-5f) bounds_ok = false;
			for (float v : c.Data) {
				if (!std::isfinite(v) || v < 0.0f || v > 1.0f) bounds_ok = false;
			}
		}
		Check(bounds_ok, "all Original TS LUT presets keep pure black exact and stay in [0, 1]");
	}

	// 3. Snow Day highlight shoulder prevents high-albedo snowpack clipping while cooling shadows.
	{
		Cube const snow_day = Build_Preset(PRESET_SNOW_DAY, 0.0f);
		float shad[3], snow_hi[3];
		Sample_Cpu(snow_day, 0.18f, 0.18f, 0.18f, shad);
		Sample_Cpu(snow_day, 0.94f, 0.94f, 0.94f, snow_hi);
		Check(shad[2] > shad[0], "Snow Day LUT cools drift shadows toward glacial blue-slate");
		Check(snow_hi[0] < 0.94f && snow_hi[0] > 0.84f, "Snow Day LUT shoulder prevents bright snowpack from clipping flat");
	}

	// 4. Night shadow-floor rescue & Riparius/Vinifera Tiberium hue protection.
	{
		Cube const tem_night = Build_Preset(PRESET_TEMPERATE_NIGHT, 0.4f);
		float dark_ground[3], green_tib[3], blue_tib[3];
		Sample_Cpu(tem_night, 0.08f, 0.08f, 0.08f, dark_ground);
		Sample_Cpu(tem_night, 0.18f, 0.82f, 0.22f, green_tib);
		Sample_Cpu(tem_night, 0.20f, 0.56f, 0.88f, blue_tib);
		Check(dark_ground[2] > dark_ground[0] && dark_ground[1] > 0.075f, "Temperate Night LUT rescues dark ground toward silver-teal");
		Check(green_tib[1] > green_tib[0] + 0.50f && green_tib[1] > green_tib[2] + 0.45f, "Riparius green Tiberium hue stays vivid under night LUT");
		Check(blue_tib[2] > blue_tib[0] + 0.55f, "Vinifera blue Tiberium hue stays cool cyan-blue without violet wash");
	}

	// 5. .cube round-trip and N^3 -> 16^3 resampling.
	{
		Cube const orig = Build_Preset(PRESET_TEMPERATE_DUSK, 0.0f);
		std::string const txt = Format_Cube(orig, "TEM Dusk");
		Cube parsed;
		bool ok = Parse_Cube(txt.c_str(), txt.size(), parsed);
		float max_diff = 0.0f;
		for (int i = 0; i < CUBE_ENTRIES * 3; ++i) {
			max_diff = std::max(max_diff, std::fabs(orig.Data[i] - parsed.Data[i]));
		}
		Check(ok && max_diff < 2.0e-5f, "16^3 .cube format and parser round-trip within 2e-5");

		char const * small_cube =
			"TITLE \"2x2x2 Identity\"\n"
			"LUT_3D_SIZE 2\n"
			"0.0 0.0 0.0\n1.0 0.0 0.0\n"
			"0.0 1.0 0.0\n1.0 1.0 0.0\n"
			"0.0 0.0 1.0\n1.0 0.0 1.0\n"
			"0.0 1.0 1.0\n1.0 1.0 1.0\n";
		Cube resampled;
		bool ok2 = Parse_Cube(small_cube, std::strlen(small_cube), resampled);
		float mid[3];
		Sample_Cpu(resampled, 0.4f, 0.6f, 0.2f, mid);
		Check(ok2 && std::fabs(mid[0] - 0.4f) < 1.0e-4f && std::fabs(mid[1] - 0.6f) < 1.0e-4f && std::fabs(mid[2] - 0.2f) < 1.0e-4f,
			"2^3 .cube resamples cleanly to 16^3");
	}

	// 6. Environment gating: Original TS biomes active, ENV_PACIFICNW untouched (Strength == 0).
	{
		Atmosphere::State st;
		st.StormKeep = 1.0f;
		LookParams const pnw = Evaluate(Atmosphere::ENV_PACIFICNW, st, 12.0f, 0.0f, 0.0f, 0.0f);
		LookParams const tem = Evaluate(Atmosphere::ENV_TEMPERATE, st, 18.0f, 0.6f, 0.4f, 0.0f);
		LookParams const sno = Evaluate(Atmosphere::ENV_TAIGA, st, 22.0f, 0.8f, 0.5f, 0.0f);
		Check(pnw.Strength == 0.0f, "ENV_PACIFICNW keeps LutStrength == 0 (zero regression)");
		Check(tem.Strength > 0.70f && tem.WetContrast > 0.10f && tem.QuantKey != 0, "ENV_TEMPERATE evaluates active dusk + wet LUT");
		Check(sno.Strength > 0.70f && sno.Wet == 0.0f && sno.QuantKey != tem.QuantKey, "ENV_TAIGA evaluates active snow LUT without rain-asphalt wetness");
	}


	// 7. Tokyo Autumn Blue-Zone LUT presets & environment gating.
	{
		Atmosphere::State const st = Atmosphere::Evaluate(Atmosphere::ENV_TOKYO, Atmosphere::MODE_VARIED, 0, 7u, Atmosphere::Clock(), Atmosphere::Override());
		LookParams const tky_day = Evaluate(Atmosphere::ENV_TOKYO, st, 12.0f, 0.0f, 0.0f, 0.0f);
		LookParams const tky_rain_night = Evaluate(Atmosphere::ENV_TOKYO, st, 22.0f, 0.9f, 0.8f, 0.0f);
		Check(tky_day.Strength > 0.75f && tky_rain_night.NeonProtect > tky_day.NeonProtect
			&& tky_rain_night.WetContrast > 0.7f && tky_day.QuantKey != tky_rain_night.QuantKey,
			"Tokyo 3D LUT is active and scales neon protection and wetness cleanly");
	}

	return (Failures == 0) ? 0 : 1;
}
