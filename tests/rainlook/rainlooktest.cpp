/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "rainlook.h"
#include "gputerrain.h"

#include <cmath>
#include <cstdio>

static int _Failures = 0;

static void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::printf("FAIL: %s\n", msg);
		++_Failures;
	}
}

static void Check_Near(float a, float b, float eps, char const * msg)
{
	if (std::fabs(a - b) > eps) {
		std::printf("FAIL: %s (got %.6f, expected %.6f)\n", msg, a, b);
		++_Failures;
	}
}

int main()
{
	// 1. Non-Tokyo theatres keep exact baseline GpuSurfaceLook & GpuWaterLook constants (zero regression).
	RainLook::PaveProfile const stock_pave = RainLook::Pave_Look(false);
	Check_Near(stock_pave.Darken, GpuSurfaceLook::PAVE_DARKEN, 1e-6f, "stock PAVE_DARKEN unchanged");
	Check_Near(stock_pave.Saturate, GpuSurfaceLook::PAVE_SATURATE, 1e-6f, "stock PAVE_SATURATE unchanged");
	Check_Near(stock_pave.Sheen, GpuSurfaceLook::PAVE_SHEEN, 1e-6f, "stock PAVE_SHEEN unchanged");
	Check_Near(stock_pave.FilmMin, GpuSurfaceLook::PAVE_FILM_MIN, 1e-6f, "stock PAVE_FILM_MIN unchanged");
	Check_Near(stock_pave.RainSheen, GpuSurfaceLook::PAVE_RAIN_SHEEN, 1e-6f, "stock PAVE_RAIN_SHEEN unchanged");
	Check_Near(stock_pave.RippleSheen, 0.0f, 1e-6f, "stock asphalt ripple sheen stays 0");
	Check_Near(stock_pave.Light, GpuSurfaceLook::PAVE_LIGHT, 1e-6f, "stock PAVE_LIGHT unchanged");

	RainLook::WaterRingProfile const stock_wr = RainLook::Water_Rings(false);
	Check_Near(stock_wr.Slope, GpuWaterLook::RING, 1e-6f, "stock RING unchanged");
	Check_Near(stock_wr.Density, GpuWaterLook::RING_DENSITY, 1e-6f, "stock RING_DENSITY unchanged");
	Check_Near(stock_wr.Cell, GpuWaterLook::RING_CELL, 1e-6f, "stock RING_CELL unchanged");

	// 2. Tokyo wet-city profile deepens soaked asphalt, boosts puddle/neon reflections, and reaches tall signs.
	RainLook::PaveProfile const tky_pave = RainLook::Pave_Look(true);
	Check(tky_pave.Darken > stock_pave.Darken * 2.0f && tky_pave.Darken <= 0.35f, "Tokyo soaked asphalt noticeably darker without black-crush");
	Check(tky_pave.Sheen > stock_pave.Sheen && tky_pave.RainSheen > stock_pave.RainSheen * 2.0f, "Tokyo wet asphalt sheen & active-rain sheen stronger");
	Check(tky_pave.RippleSheen > 0.15f && tky_pave.RippleSheen <= 0.35f, "Tokyo live raindrop ripple glint enabled on wet asphalt");
	Check(tky_pave.Light >= 0.95f && tky_pave.PointGlare >= 1.0f, "Tokyo wet asphalt light reflection & point glare boosted");

	RainLook::ReflectProfile const stock_refl = RainLook::Reflect_Look(false);
	RainLook::ReflectProfile const tky_refl = RainLook::Reflect_Look(true);
	Check(tky_refl.PaveShare > stock_refl.PaveShare * 1.5f, "Tokyo wet-puddle planar mirror stronger");
	Check(tky_refl.ShortReach >= 150.0f && tky_refl.ShortReach > stock_refl.ShortReach * 2.0f, "Tokyo wet-pavement reflection reach tall enough for mid-rise neon signs");
	Check(tky_refl.PaveRipple > stock_refl.PaveRipple && tky_refl.PaveRipple <= 0.7f, "Tokyo wet-pavement reflections ripple in falling rain");
	Check(tky_refl.NeonPunch >= 0.95f && tky_refl.WaterShare > stock_refl.WaterShare, "Tokyo neon reflection punch & canal reflections boosted");

	RainLook::WaterRingProfile const tky_wr = RainLook::Water_Rings(true);
	Check(tky_wr.Density > stock_wr.Density && tky_wr.Cell < stock_wr.Cell, "Tokyo canals carry denser, tighter raindrop rings");
	Check(tky_wr.LightGlintScale > 1.2f && tky_wr.LightSharpScale < 0.85f, "Tokyo canals produce richer shimmering neon light ribbons");

	// 3. Night rain streak visibility: never collapses to invisible ghosts at night ambient = 0.20.
	RainLook::StreakProfile const night_stock = RainLook::Rain_Streaks(1.0f, 0.20f, false);
	RainLook::StreakProfile const night_tky = RainLook::Rain_Streaks(1.0f, 0.20f, true);
	RainLook::StreakProfile const day_tky = RainLook::Rain_Streaks(1.0f, 1.00f, true);
	Check(night_tky.DropsAt4K > night_stock.DropsAt4K && night_tky.DropsAt4K <= 10000.0f, "Tokyo downpour denser while staying well within 16384 particle pool");
	Check(night_tky.RainLum >= 0.50f && night_tky.HeadAlpha >= 0.58f, "Tokyo night rain streaks stay visibly backlit by urban neon");
	Check(night_stock.RainLum * night_stock.HeadAlpha > 0.16f, "Global night rain streaks clearly visible (fixes ~5.7% pre-audit floor)");
	Check(day_tky.RainLum >= night_tky.RainLum && day_tky.HeadAlpha >= night_tky.HeadAlpha, "Day rain luminance/alpha monotonic with ambient");
	Check(night_tky.WetFromAtmoScale * 0.70f >= 0.80f, "Atmospheric rain drives Tokyo streets to deeply soaked wetness");

	// 4. Emissive neon reflection boost: matte concrete stays 0.0, vivid magenta/cyan/warm storefront neon punches high.
	Check_Near(RainLook::Neon_Reflect_Factor(0.24f, 0.25f, 0.27f, 1.0f), 0.0f, 1e-5f, "dark matte concrete gets zero neon reflection boost");
	Check_Near(RainLook::Neon_Reflect_Factor(0.70f, 0.70f, 0.70f, 1.0f), 0.0f, 1e-5f, "achromatic grey wall gets zero chroma neon boost");
	Check(RainLook::Neon_Reflect_Factor(0.95f, 0.12f, 0.80f, 1.0f) > 0.95f, "magenta neon sign gets full Fresnel reflection punch");
	Check(RainLook::Neon_Reflect_Factor(0.10f, 0.90f, 0.98f, 1.0f) > 0.95f, "cyan neon sign gets full Fresnel reflection punch");
	Check(RainLook::Neon_Reflect_Factor(0.96f, 0.78f, 0.45f, 1.0f) > 0.90f, "warm illuminated storefront gets strong reflection punch");

	// 5. Point-light wet-asphalt glare stretches toward the camera (+X, +Y in map axes) and decays behind/laterally.
	float const glare_front = RainLook::Point_Pave_Glare_Factor(180.0f, 180.0f, tky_pave.PointGlare, 0.85f);
	float const glare_behind = RainLook::Point_Pave_Glare_Factor(-180.0f, -180.0f, tky_pave.PointGlare, 0.85f);
	float const glare_side = RainLook::Point_Pave_Glare_Factor(180.0f, -180.0f, tky_pave.PointGlare, 0.85f);
	float const glare_off = RainLook::Point_Pave_Glare_Factor(180.0f, 180.0f, 0.0f, 0.85f);
	Check(glare_front > 2.2f, "forward wet-road point-light specular glare significantly boosts neon/lamp reflection");
	Check_Near(glare_behind, 1.0f, 1e-5f, "no false glare behind point light");
	Check_Near(glare_side, 1.0f, 1e-5f, "glare stays narrowly focused toward the camera");
	Check_Near(glare_off, 1.0f, 1e-5f, "zero glare gain leaves reflection untouched");

	if (_Failures != 0) {
		std::printf("RainLookTest: %d failure(s)\n", _Failures);
		return 1;
	}
	std::printf("RainLookTest: all checks passed\n");
	return 0;
}
