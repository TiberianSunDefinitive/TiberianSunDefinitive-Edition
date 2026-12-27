/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The sky cloud layer (skyclouds.h): strength by weather, drift, parallax and zoom growth, wisp texture.

#include "skyclouds.h"
#include "cloudnoise.h"

#include <cmath>
#include <cstdio>
#include <vector>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Near(double a, double b, double eps = 1e-5)
{
	return std::fabs(a - b) <= eps;
}

// The texture coordinate at a view pixel, unwrapped against a reference so a whole repeat does not hide a shift.
static double U_At(float const uv[6], double x, double y)
{
	return uv[0] + uv[1] * x + uv[2] * y;
}

static double V_At(float const uv[6], double x, double y)
{
	return uv[3] + uv[4] * x + uv[5] * y;
}

static double Wrapped_Delta(double a, double b)
{
	double d = b - a;
	return d - std::round(d);
}

int main()
{
	using namespace SkyClouds;

	// Strength by weather.
	{
		Inputs in;
		Check(Evaluate(in).Alpha == 0.0f, "clear skies have no cloud layer");
		in.Cover = 0.35f;
		float const partial = Evaluate(in).Alpha;
		Check(partial > 0.0f && partial <= 0.3f, "partial cover shows it, largely see-through");

		in.Night = 1.0f;
		Check(Evaluate(in).Alpha <= partial * 0.2f && Evaluate(in).Alpha > 0.0f, "night leaves it barely there");
		in.Night = 0.0f;

		in.Ion = 1.0f;
		Check(Evaluate(in).Alpha == 0.0f, "a full ion storm owns the sky");
		in.Ion = 0.0f;
		in.Dust = 1.0f;
		Check(Evaluate(in).Alpha == 0.0f, "a full dust storm or blizzard owns the sky");
		in.Dust = 0.0f;
		in.Precip = 1.0f;
		Check(Evaluate(in).Alpha == 0.0f, "heavy rain or snow owns the sky");
		in.Precip = 0.0f;
		in.Cover = 1.0f;
		Check(Evaluate(in).Alpha < partial * 0.2f, "full overcast leaves little of it");
		in.Cover = 0.35f;
		in.Fog = 0.3f;
		Check(Evaluate(in).Alpha < partial * 0.25f, "a fog bank thins it");
		in.Fog = 0.0f;
		in.Mutated = true;
		Look const m = Evaluate(in);
		Check(m.Alpha < partial && m.Alpha > 0.0f, "Mutated maps cut it back");
		Check(m.Rgb[1] > m.Rgb[2], "Mutated maps tint it rather than white");
		in.Mutated = false;
		in.Zoom = 4.0f;
		Check(Evaluate(in).Alpha < partial * 0.6f, "zoomed in, the camera sinks toward the layer and it thins");
		in.Zoom = 1.0f;
		in.Gain = 0.0f;
		Check(Evaluate(in).Alpha == 0.0f, "developer weather slider at zero draws nothing");
		in.Gain = 1.0f;

		in.Sun[0] = 1.25f;
		in.Sun[1] = 0.95f;
		in.Sun[2] = 0.7f;
		in.SunStrength = 0.5f;
		Look const dusk = Evaluate(in);
		Check(dusk.Rgb[0] > dusk.Rgb[2], "a dusk sun warms the layer");
		Check(dusk.Rgb[1] < Evaluate(Inputs()).Rgb[1], "a weak sun greys it");
		in.Cover = 0.70f;
		float const plain_over = Evaluate(in).Alpha;
		in.Coastal = true;
		Look const coast_dusk = Evaluate(in);
		Check(coast_dusk.Alpha > plain_over && (coast_dusk.Rgb[0] - coast_dusk.Rgb[2]) > (dusk.Rgb[0] - dusk.Rgb[2]),
			"coastal marine clouds persist further into overcast and warm more strongly at sunset");
		in.Coastal = false;
	}

	// Drift, parallax and zoom growth.
	{
		float base[6];
		float later[6];
		Layer_Uv(1000.0, 800.0, 10.0, 1.0f, 0.0f, 1.0f, 1700.0, 1000.0, base);
		Layer_Uv(1000.0, 800.0, 20.0, 1.0f, 0.0f, 1.0f, 1700.0, 1000.0, later);
		// East wind: along = a, so the pattern slides toward +a; at a fixed pixel u falls by WIND * 10 / TILE_ALONG.
		Check(Near(Wrapped_Delta(U_At(base, 100, 100), U_At(later, 100, 100)), -WIND * 10.0 / TILE_ALONG), "drifts downwind on the game clock");
		Check(Near(Wrapped_Delta(V_At(base, 100, 100), V_At(later, 100, 100)), 0.0), "no drift across the wind");
		Check(Near(base[1], later[1]) && Near(base[2], later[2]), "the clock does not change the scale");

		float paused[6];
		Layer_Uv(1000.0, 800.0, 10.0, 1.0f, 0.0f, 1.0f, 1700.0, 1000.0, paused);
		Check(Near(paused[0], base[0]) && Near(paused[3], base[3]), "same clock, same picture (stands still while paused)");

		// Scroll the view by 120 px east: the ground's texture coordinates would move by the ground rate; the sky's by 1 + PARALLAX of it.
		float ground0[6], ground1[6], sky0[6], sky1[6];
		Layer_Uv(1000.0, 800.0, 10.0, 1.0f, 0.0f, 1.0f, 1700.0, 1000.0, ground0, 0.0);
		Layer_Uv(1120.0, 800.0, 10.0, 1.0f, 0.0f, 1.0f, 1700.0, 1000.0, ground1, 0.0);
		Layer_Uv(1000.0, 800.0, 10.0, 1.0f, 0.0f, 1.0f, 1700.0, 1000.0, sky0);
		Layer_Uv(1120.0, 800.0, 10.0, 1.0f, 0.0f, 1.0f, 1700.0, 1000.0, sky1);
		double const ground_shift = Wrapped_Delta(U_At(ground0, 0, 0), U_At(ground1, 0, 0));
		double const sky_shift = Wrapped_Delta(U_At(sky0, 0, 0), U_At(sky1, 0, 0));
		Check(std::fabs(ground_shift) > 1e-4 && Near(sky_shift / ground_shift, 1.0 + PARALLAX, 1e-3), "a scroll moves the layer 1 + PARALLAX times the ground");

		// Zoom: the centre keeps its place in the pattern; the texture scale follows the ground.
		float z1[6], z4[6];
		Layer_Uv(1000.0, 800.0, 10.0, 1.0f, 0.0f, 1.0f, 500.0, 300.0, z1);
		Layer_Uv(1000.0, 800.0, 10.0, 1.0f, 0.0f, 4.0f, 500.0, 300.0, z4);
		Check(Near(Wrapped_Delta(U_At(z1, 500, 300), U_At(z4, 500, 300)), 0.0, 1e-4)
			&& Near(Wrapped_Delta(V_At(z1, 500, 300), V_At(z4, 500, 300)), 0.0, 1e-4), "zoom growth is taken about the shown centre");
		Check(Near(z1[1] / z4[1], Zoom_Growth(4.0f), 1e-4) && Near(Zoom_Growth(4.0f), 1.0), "the layer scales with the ground");
		Check(Near(Zoom_Growth(1.0f), 1.0) && Near(Zoom_Growth(0.5f), 1.0), "no growth at 1x");

		/*
		 * A zoom settling at 2x on a 3400 x 2064 area: the shown part (1700 x 1032) sat at (850, 516) inside the drawn view,
		 * then the drawn view shrinks to it and its top left moves there. The picture stays; so must the layer over the ground.
		 */
		{
			double const tac_x = 1000.0;
			double const tac_y = 800.0;
			double const off_x = 850.0;
			double const off_y = 516.0;
			float before[6], after[6];
			Layer_Uv(tac_x, tac_y, 10.0, 0.6f, 0.8f, 2.0f, off_x + 850.0, off_y + 516.0, before, PARALLAX, off_x, off_y);
			Layer_Uv(tac_x + off_x, tac_y + off_y, 10.0, 0.6f, 0.8f, 2.0f, 850.0, 516.0, after);
			bool same = true;
			for (double gx = 0.0; gx <= 1700.0; gx += 425.0) {
				for (double gy = 0.0; gy <= 1032.0; gy += 258.0) {
					same = same && Near(Wrapped_Delta(U_At(before, off_x + gx, off_y + gy), U_At(after, gx, gy)), 0.0, 1e-4)
						&& Near(Wrapped_Delta(V_At(before, off_x + gx, off_y + gy), V_At(after, gx, gy)), 0.0, 1e-4);
				}
			}
			Check(same, "a resize of the drawn view under a still picture leaves the layer over the same ground");
			float rest[6], rest_old[6];
			Layer_Uv(tac_x, tac_y, 10.0, 0.6f, 0.8f, 2.0f, 850.0, 516.0, rest, PARALLAX, 0.0, 0.0);
			Layer_Uv(tac_x, tac_y, 10.0, 0.6f, 0.8f, 2.0f, 850.0, 516.0, rest_old);
			Check(rest[0] == rest_old[0] && rest[3] == rest_old[3], "at rest (no offset) the layer is where it always was");
		}

		// The layer lies on the 2:1 ground plane: its scale across the screen is twice that down it, as the tiles are.
		float any[6];
		Layer_Uv(0.0, 0.0, 0.0, 1.0f, 0.0f, 1.0f, 0.0, 0.0, any);
		Check(Near(any[2], 2.0 * any[1]) && Near(any[5], -2.0 * any[4]), "laid on the isometric ground plane");

		// A north wind turns the 'along' axis with it, so the drift still runs downwind.
		float n0[6], n1[6];
		Layer_Uv(0.0, 0.0, 0.0, 0.0f, 1.0f, 1.0f, 0.0, 0.0, n0);
		Layer_Uv(0.0, 0.0, 10.0, 0.0f, 1.0f, 1.0f, 0.0, 0.0, n1);
		Check(Near(Wrapped_Delta(U_At(n0, 0, 0), U_At(n1, 0, 0)), -WIND * 10.0 / TILE_ALONG), "drift follows a turned wind");
	}

	// Wisp texture.
	{
		std::vector<unsigned char> alpha(CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE);
		Build_Wisps(CloudNoise256, CLOUD_NOISE_SIZE, alpha.data());
		int open = 0;
		int dense = 0;
		long long sum = 0;
		for (unsigned char a : alpha) {
			open += a < 8 ? 1 : 0;
			dense += a > 200 ? 1 : 0;
			sum += a;
		}
		int const total = CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE;
		std::printf("  wisps: %.1f%% open, %.1f%% dense, mean %.1f\n", 100.0 * open / total, 100.0 * dense / total, (double)sum / total);
		Check(open > total / 4, "most of the sky shows through");
		Check(dense > 0 && dense < total / 5, "some dense cores, not a sheet");
		// Across the wrap the steps between neighbours are no larger than inside the texture.
		int const n = CLOUD_NOISE_SIZE;
		double seam = 0.0;
		double inner = 0.0;
		for (int i = 0; i < n; i++) {
			seam += std::abs(alpha[i * n] - alpha[i * n + n - 1]) + std::abs(alpha[i] - alpha[(n - 1) * n + i]);
			inner += std::abs(alpha[i * n + n / 2] - alpha[i * n + n / 2 - 1]) + std::abs(alpha[(n / 2) * n + i] - alpha[(n / 2 - 1) * n + i]);
		}
		std::printf("  wisps: mean step across the wrap %.2f, across the middle %.2f\n", seam / (2 * n), inner / (2 * n));
		Check(seam <= inner * 1.5 + 2.0 * n, "tiles without a seam");
	}

	// Integrated UV drift continuity across a 90-degree wind shift far from map origin.
	{
		DriftState ds;
		double const tac_x = 12000.0;
		double const tac_y = 8000.0;
		float uv0[6], uv1[6];
		Step_Drift(ds, 100.0, 1.0f, 0.0f, WIND);
		Step_Drift(ds, 100.0 + 1.0 / 15.0, 1.0f, 0.0f, WIND);
		Layer_Uv_Integrated(tac_x, tac_y, ds, 1.0f, 0.0f, 1.0f, 800.0, 450.0, uv0);
		// Instant 90-degree wind turn at the next tick: no pivot snap anywhere on screen.
		Step_Drift(ds, 100.0 + 2.0 / 15.0, 0.0f, 1.0f, WIND);
		Layer_Uv_Integrated(tac_x, tac_y, ds, 0.0f, 1.0f, 1.0f, 800.0, 450.0, uv1);
		double const du = std::fabs(Wrapped_Delta(U_At(uv0, 100.0, 100.0), U_At(uv1, 100.0, 100.0)));
		double const dv = std::fabs(Wrapped_Delta(V_At(uv0, 100.0, 100.0), V_At(uv1, 100.0, 100.0)));
		Check(du < 1e-4 && dv < 1e-3, "integrated UV drift has no pivot snap on 90-degree wind turn");
	}

	std::printf("%s (%d failure%s)\n", Failures == 0 ? "PASSED" : "FAILED", Failures, Failures == 1 ? "" : "s");
	return Failures == 0 ? 0 : 1;
}
