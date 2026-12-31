/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The sun and moon glint on water by the clock (waterglint.h).

#include "waterglint.h"

#include <cmath>
#include <cstdio>

using namespace WaterGlint;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-90s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static float const MOON = 0.9f;			// GpuWaterLook::MOON_GLINT, PATH_SHARP and GLINT_SHARP.
static float const PATH_POWER = 14.0f;
static float const SPARKLE_POWER = 220.0f;

// The light and shadow length of ion.cpp DAYLIGHT_ROWS.
static void Table(float hour, float & night, float & low)
{
	static float const rows[][3] = { { 0, 400, 1 }, { 4.5f, 400, 1 }, { 5, 500, 1 }, { 6, 700, 1.3f }, { 7.5f, 880, 1.15f }, { 9, 1000, 1 },
		{ 15, 1000, 1 }, { 16.5f, 950, 1.12f }, { 18, 750, 1.3f }, { 19, 550, 1 }, { 20, 400, 1 }, { 24, 400, 1 } };
	int i = 0;
	while (i + 2 < 12 && rows[i + 1][0] <= hour) {
		i++;
	}
	float const t = (hour - rows[i][0]) / (rows[i + 1][0] - rows[i][0]);
	night = (1000.0f - (rows[i][1] + (rows[i + 1][1] - rows[i][1]) * t)) / 600.0f;
	low = (rows[i][2] + (rows[i + 1][2] - rows[i][2]) * t - 1.0f) / 0.3f;
}

static Look At(float hour, int phase, float weather = 0.0f)
{
	Input in;
	in.Hourly = true;
	in.Hour = hour;
	in.Phase = phase;
	in.MoonLight = Lunar::Lit(phase);
	in.Weather = weather;
	Table(hour, in.Night, in.LowSun);
	return(Evaluate(in, MOON));
}

static float Before(float hour, int phase)
{
	float night = 0.0f;
	float low = 0.0f;
	Table(hour, night, low);
	return(std::max(low * (1.0f - night), MOON * Lunar::Lit(phase) * night));
}

static float Mirror(Lobe const & lobe, float const refl[3], float power)
{
	return(std::pow(std::clamp(Dot(refl, lobe.Dir) * lobe.Spread + 1.0f - lobe.Spread, 0.0f, 1.0f), power));
}

// The mean reflection over calm waves: a normal spread of slopes.
static float Mean(Lobe const & lobe, float power, float slope)
{
	double sum = 0.0;
	double weight = 0.0;
	for (int i = -60; i <= 60; i++) {
		for (int j = -60; j <= 60; j++) {
			float const gx = static_cast<float>(i) / 60.0f;
			float const gy = static_cast<float>(j) / 60.0f;
			float const w = std::exp(-(gx * gx + gy * gy) / (2.0f * slope * slope));
			float const n = 1.0f / std::sqrt(1.0f + gx * gx + gy * gy);
			float const normal[3] = { -gx * n, -gy * n, n };
			float const view[3] = { 0.0f, 0.7071f, 0.7071f };
			float const d = 2.0f * Dot(normal, view);
			float const refl[3] = { d * normal[0] - view[0], d * normal[1] - view[1], d * normal[2] - view[2] };
			sum += static_cast<double>(w) * static_cast<double>(Mirror(lobe, refl, power));
			weight += w;
		}
	}
	return(static_cast<float>(sum / weight));
}

int main()
{
	Look const noon = At(12.0f, Lunar::PHASE_FULL);
	bool exact = true;
	for (int c = 0; c < 3; c++) {
		exact = exact && noon.Sparkle.Dir[c] == NOON[c] && noon.Path.Dir[c] == NOON[c];
	}
	Check(exact && noon.Sparkle.Spread == 1.0f && noon.Sparkle.Gain == 1.0f && noon.PathStrength == 0.0f && noon.Cover == 1.0f, "a clear noon is as before");

	Input still;
	still.Night = 0.7f;
	still.Hour = 3.0f;
	still.LowSun = 1.0f;
	still.Weather = 1.0f;
	Look const fixed = Evaluate(still, MOON);
	Check(fixed.Path.Dir[0] == NOON[0] && fixed.Path.Spread == 1.0f && fixed.Sparkle.Gain == 1.0f && fixed.Cover == 1.0f && fixed.Band == 0.0f
		&& std::fabs(fixed.PathStrength - MOON * 0.7f) < 1.0e-6f, "without the clock nothing moves");

	bool height = true;
	bool level = true;
	bool amount = true;
	float low_az = 10.0f;
	float high_az = -10.0f;
	float const level_noon = std::pow(Dot(NOON, LEVEL), PATH_POWER);
	for (int i = -50; i <= 50; i++) {
		float const s = static_cast<float>(i) / 50.0f;
		Lobe const path = Path_Lobe(s);
		Lobe const sparkle = Sparkle_Lobe(s);
		height = height && path.Dir[2] <= NOON[2] && path.Dir[2] > 0.2f && std::fabs(Dot(path.Dir, path.Dir) - Dot(NOON, NOON)) < 0.001f;
		level = level && Mirror(path, LEVEL, PATH_POWER) * path.Gain <= level_noon * 1.001f && Mirror(sparkle, LEVEL, SPARKLE_POWER) < 0.001f;
		float const az = std::atan2(path.Dir[0], -path.Dir[1]);
		low_az = std::min(low_az, az);
		high_az = std::max(high_az, az);
		if (i % 10 == 0) {
			for (float slope : { 0.12f, 0.16f, 0.2f }) {
				float const p = Mean(path, PATH_POWER, slope) * path.Gain / Mean(Path_Lobe(0.0f), PATH_POWER, slope);
				float const q = Mean(sparkle, SPARKLE_POWER, slope) * sparkle.Gain / Mean(Sparkle_Lobe(0.0f), SPARKLE_POWER, slope);
				if (p > 1.2f || p < 0.7f || q > 1.3f) {
					std::printf("  s %.1f slope %.2f path %.2f sparkles %.2f\n", s, slope, p, q);
					amount = false;
				}
			}
		}
	}
	Check(height, "the light never stands higher than at noon");
	Check(level, "level water never gets brighter than under the noon direction");
	Check(amount, "calm waves carry about as much glint wherever the light stands");
	float const swing = (high_az - low_az) * 57.2958f;
	Check(swing > 25.0f && swing < 30.0f, "the light swings 25 to 30 degrees in all");

	bool turns = true;
	bool steps = true;
	bool brighter = false;
	bool handover = true;
	float sharpest = 0.0f;
	for (int phase = 0; phase < Lunar::PHASE_COUNT; phase++) {
		Look last = At(23.0f + 59.0f / 60.0f, phase);
		for (int minute = 0; minute < 24 * 60; minute++) {
			float const hour = static_cast<float>(minute) / 60.0f;
			Look const look = At(hour, phase);
			float const angle = std::acos(std::min(Dot(look.Path.Dir, last.Path.Dir) / Dot(NOON, NOON), 1.0f));
			float const visible = std::min(look.PathStrength, last.PathStrength);
			if (visible > 0.004f && angle > 0.01f) {
				std::printf("  phase %d minute %d turns %.3f at %.3f\n", phase, minute, angle, visible);
				turns = false;
			}
			if (std::max(look.PathStrength, last.PathStrength) > 0.03f && angle > 0.05f) {
				handover = false;
			}
			// The sparkles go with the daylight, which is gone from 20:00 to 04:30.
			float night = 0.0f;
			float low = 0.0f;
			Table(hour, night, low);
			float const turn = std::acos(std::min(Dot(look.Sparkle.Dir, last.Sparkle.Dir) / Dot(NOON, NOON), 1.0f));
			turns = turns && (night > 0.999f || turn < 0.01f);
			float const step = std::fabs(look.PathStrength - last.PathStrength);
			sharpest = std::max(sharpest, step);
			steps = steps && step < 0.04f;
			brighter = brighter || look.PathStrength > Before(hour, phase) + 1.0e-4f;
			last = look;
		}
	}
	std::printf("  largest change of strength in a minute %.4f\n", sharpest);
	Check(turns, "no jump in direction while the glint shows, at any minute and phase");
	Check(handover, "sun and moon hand over in the dark");
	Check(steps, "no jump in strength, at any minute and phase");
	Check(!brighter, "the path is never stronger than before at the same hour and phase");

	Check(At(23.0f, Lunar::PHASE_FULL).PathStrength > 0.7f, "a full moon glitters at 23:00");
	float const quarter = At(21.0f, Lunar::PHASE_FIRST_QUARTER).PathStrength;
	Check(quarter > 0.3f && quarter <= 0.45f, "a first quarter gives half of it at 21:00");
	Check(At(2.0f, Lunar::PHASE_FIRST_QUARTER).PathStrength == 0.0f, "and has set by 02:00");
	Check(At(22.0f, Lunar::PHASE_LAST_QUARTER).PathStrength == 0.0f && At(3.0f, Lunar::PHASE_LAST_QUARTER).PathStrength > 0.3f,
		"a last quarter rises at midnight");
	bool dark = true;
	for (int h = 20; h < 28; h++) {
		dark = dark && At(static_cast<float>(h % 24), Lunar::PHASE_NEW).PathStrength == 0.0f;
	}
	Check(dark, "a new moon leaves none");

	float const overcast = At(12.0f, Lunar::PHASE_FULL, 1.0f).Cover;
	Check(overcast >= 0.15f && overcast <= 0.25f && Cover(5.0f) == overcast && Cover(0.5f) > overcast, "heavy weather keeps about a fifth");

	float lowest = 10.0f;
	float highest = 0.0f;
	bool average = true;
	for (float s : { -0.86f, 0.0f, 0.86f }) {
		for (float aspect : { 1.0f, 16.0f / 9.0f, 21.0f / 9.0f }) {
			float dir[3];
			Arc(s, dir);
			float dx = 0.0f;
			float dy = 0.0f;
			Band_Direction(dir, 1000.0f * aspect, 1000.0f, dx, dy);
			average = average && dx < 0.0f && dy < 0.0f;
			float sum = 0.0f;
			for (int y = 0; y <= 40; y++) {
				for (int x = 0; x <= 40; x++) {
					float const w = Band_Weight(static_cast<float>(x - 20) / 20.0f, static_cast<float>(y - 20) / 20.0f, dx, dy, BAND);
					lowest = std::min(lowest, w);
					highest = std::max(highest, w);
					sum += w / (41.0f * 41.0f);
				}
			}
			std::printf("  band average %.3f\n", sum);
			average = average && sum > 0.93f && sum < 1.07f;
		}
	}
	std::printf("  band %.2f to %.2f\n", lowest, highest);
	Check(lowest >= 0.6f && highest <= 1.3f, "the light path weighs 0.6 to 1.3");
	Check(average, "and 1 on average over the view, at every aspect");

	// Water light diffusion: SunUp, MoonStrength, virtual telephoto view cone, and GGX localization.
	Check(At(6.0f, Lunar::PHASE_FULL).SunUp > 0.99f && At(12.0f, Lunar::PHASE_FULL).SunUp > 0.99f
		&& At(18.0f, Lunar::PHASE_FULL).SunUp > 0.99f && At(23.0f, Lunar::PHASE_FULL).SunUp == 0.0f,
		"SunUp is full from 06:00 through 18:00 and zero at full night");
	Check(At(12.0f, Lunar::PHASE_FULL).MoonStrength == 0.0f && At(18.0f, Lunar::PHASE_FULL).MoonStrength == 0.0f
		&& At(23.0f, Lunar::PHASE_FULL).MoonStrength > 0.85f && At(23.0f, Lunar::PHASE_NEW).MoonStrength == 0.0f
		&& At(2.0f, Lunar::PHASE_FIRST_QUARTER).MoonStrength == 0.0f,
		"MoonStrength follows lunar phase and rise/set with zero daytime leak");

	bool diff_smooth = true;
	for (int phase = 0; phase < Lunar::PHASE_COUNT; phase++) {
		Look prev = At(23.0f + 59.0f / 60.0f, phase);
		for (int minute = 0; minute < 24 * 60; minute++) {
			Look const cur = At(static_cast<float>(minute) / 60.0f, phase);
			if (std::fabs(cur.SunUp - prev.SunUp) > 0.04f || std::fabs(cur.MoonStrength - prev.MoonStrength) > 0.04f) {
				diff_smooth = false;
			}
			prev = cur;
		}
	}
	Check(diff_smooth, "SunUp and MoonStrength have no jumps at any minute or moon phase");

	bool cone_ok = true;
	for (float s : { -6.0f / 7.0f, 0.0f, 6.0f / 7.0f }) {
		float ldir[3];
		Arc(s, ldir);
		float const ll = std::sqrt(Dot(ldir, ldir));
		ldir[0] /= ll;
		ldir[1] /= ll;
		ldir[2] /= ll;
		float best_ggx = 0.0f;
		float worst_ggx = 1.0f;
		for (int iy = -10; iy <= 10; iy++) {
			for (int ix = -10; ix <= 10; ix++) {
				float vdir[3];
				View_Dir(static_cast<float>(ix) * 0.1f, static_cast<float>(iy) * 0.1f, DIFF_FOV_Y, 16.0f / 9.0f, vdir);
				float const vlen = std::sqrt(Dot(vdir, vdir));
				if (std::fabs(vlen - 1.0f) > 1.0e-4f || vdir[2] <= 0.0f) {
					cone_ok = false;
				}
				float h[3] = { ldir[0] + vdir[0], ldir[1] + vdir[1], ldir[2] + vdir[2] };
				float const hl = std::sqrt(Dot(h, h));
				float const g = Ggx_Norm(std::clamp(h[2] / hl, 0.0f, 1.0f), 0.19f);
				best_ggx = std::max(best_ggx, g);
				worst_ggx = std::min(worst_ggx, g);
			}
		}
		if (best_ggx < 0.85f || worst_ggx > 0.05f) {
			cone_ok = false;
		}
	}
	Check(cone_ok, "virtual telephoto GGX cone peaks inside the viewport and falls cleanly to corners");

	std::printf("%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
