/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// An alpha image drawn as light (alphalight.h): the profile read from the image, the light's shape, the day share.

#include "alphalight.h"

#include <cmath>
#include <cstdio>
#include <vector>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

/*
 * ALPHATST.SHP (TIBSUN.MIX, TSTLAMP's alpha image): 278 x 139, one uncompressed frame, bytes 127 .. 207. Its mean byte
 * per ring about the centre (ring radius in screen x and twice screen y), rings 0 .. 140, measured from the file; every
 * ring beyond is 127. The fixture image is built from these rings.
 */
static float const AlphatstRings[] = {
	207.0f, 206.5f, 206.1f, 206.0f, 205.6f, 204.7f, 204.6f, 204.4f, 203.9f, 203.5f, 203.2f, 202.7f, 202.7f, 202.2f, 201.9f,
	201.5f, 201.2f, 200.4f, 200.5f, 200.0f, 199.7f, 199.4f, 198.9f, 198.5f, 198.4f, 197.6f, 197.5f, 197.2f, 196.8f, 196.5f,
	196.2f, 195.6f, 195.4f, 194.9f, 194.6f, 194.3f, 193.9f, 193.6f, 193.4f, 192.7f, 192.4f, 192.2f, 191.6f, 191.5f, 191.1f,
	190.6f, 190.4f, 189.9f, 189.4f, 189.3f, 188.8f, 188.6f, 188.4f, 187.8f, 187.5f, 187.2f, 186.6f, 186.4f, 186.0f, 185.6f,
	185.4f, 185.0f, 184.5f, 184.4f, 183.9f, 183.5f, 183.3f, 182.7f, 182.5f, 182.1f, 181.6f, 181.4f, 181.1f, 180.5f, 180.4f,
	179.9f, 179.5f, 179.3f, 178.8f, 178.5f, 178.2f, 177.6f, 177.5f, 177.1f, 176.7f, 176.4f, 176.1f, 175.5f, 175.4f, 174.8f,
	174.5f, 174.2f, 173.8f, 173.5f, 173.2f, 172.7f, 172.5f, 172.0f, 171.6f, 171.4f, 171.0f, 170.6f, 170.4f, 169.8f, 169.5f,
	169.2f, 168.7f, 168.5f, 168.2f, 167.7f, 167.5f, 167.0f, 166.5f, 166.4f, 165.9f, 165.6f, 165.4f, 164.8f, 164.5f, 164.2f,
	163.6f, 163.5f, 163.1f, 162.6f, 162.5f, 162.0f, 161.5f, 161.4f, 160.9f, 160.5f, 159.8f, 152.2f, 149.2f, 145.9f, 144.2f,
	140.2f, 138.1f, 134.1f, 132.3f, 128.2f, 127.0f
};

static int const W = 278;
static int const H = 139;

static std::vector<unsigned char> Alphatst_Fixture(void)
{
	std::vector<unsigned char> img(size_t(W) * size_t(H), 127);
	float const cx = W * 0.5f - 0.5f;
	float const cy = H * 0.5f - 0.5f;
	int const rings = int(sizeof(AlphatstRings) / sizeof(AlphatstRings[0]));
	for (int y = 0; y < H; y++) {
		for (int x = 0; x < W; x++) {
			int const b = int(std::hypot(float(x) - cx, 2.0f * (float(y) - cy)));
			float const v = (b < rings) ? AlphatstRings[b] : 127.0f;
			img[size_t(y) * W + x] = static_cast<unsigned char>(std::lround(v));
		}
	}
	return img;
}

int main()
{
	using namespace AlphaLight;
	float const cx = W * 0.5f - 0.5f;
	float const cy = H * 0.5f - 0.5f;

	// The profile of ALPHATST (design-light2-2223.md: lift 0.629, rim 1018 leptons, cone 0.394 in the game's log).
	std::vector<unsigned char> img = Alphatst_Fixture();
	Profile const p = Read_Profile(img.data(), W, H, cx, cy);
	std::printf("ALPHATST fixture: valid=%d lift=%.4f rim=%.1f cone=%.4f\n", p.Valid ? 1 : 0, p.Lift, p.RimLeptons, p.Cone);
	Check(p.Valid, "ALPHATST is a light");
	Check(std::fabs(p.Lift - 0.629f) < 0.005f, "its lift at the centre is 0.629 (x1.63)");
	Check(std::fabs(p.RimLeptons - 1018.0f) < 16.0f, "its rim is at 1018 leptons (135 screen pixels)");
	Check(std::fabs(p.Cone - 0.394f) < 0.01f, "its cone at the rim keeps 0.394 of the lift");

	// Not lights: a darkening byte anywhere, a flat image, a tiny spot, nothing.
	std::vector<unsigned char> dark = img;
	dark[0] = 120;
	Check(!Read_Profile(dark.data(), W, H, cx, cy).Valid, "an image with a byte under 127 (darkening) stays an alpha image");
	std::vector<unsigned char> flat(size_t(W) * size_t(H), 127);
	Check(!Read_Profile(flat.data(), W, H, cx, cy).Valid, "a flat 127 image is not a light");
	std::vector<unsigned char> spot(size_t(W) * size_t(H), 127);
	spot[size_t(69) * W + 139] = 200;
	Check(!Read_Profile(spot.data(), W, H, cx, cy).Valid, "a spot a few pixels wide is not a light");
	Check(!Read_Profile(nullptr, W, H, cx, cy).Valid, "no data is not a light");

	// The shape: 1 at the centre, the cone at rim - edge, 0 from rim + edge, never rising, value and slope continuous.
	float const reach = Reach(p);
	float const rim = p.RimLeptons / reach;
	float const edge = 0.5f * p.RimLeptons * EDGE_SHARE / reach;
	Check(std::fabs(reach - p.RimLeptons * 1.25f) < 0.01f, "the reach is the rim plus half the fade");
	Check(std::fabs(Diffuse_Profile(0.0f, rim, edge, p.Cone) - 1.0f) < 1e-6f, "the light is 1 at the centre");
	float const at_lo = Diffuse_Profile(rim - edge, rim, edge, p.Cone);
	float const cone_lo = 1.0f - (1.0f - p.Cone) * (rim - edge) / rim;
	Check(std::fabs(at_lo - cone_lo) < 1e-5f, "at rim - edge the light is the image's cone");
	Check(Diffuse_Profile(rim + edge, rim, edge, p.Cone) == 0.0f && Diffuse_Profile(1.0f, rim, edge, p.Cone) == 0.0f, "from rim + edge on the light is 0");
	float const at_rim = Diffuse_Profile(rim, rim, edge, p.Cone);
	Check(std::fabs(at_rim - 0.5f * p.Cone) < 1e-4f, "at the old rim the light is half the cone, as the image's rim");
	bool monotone = true;
	float max_step = 0.0f;
	float max_slope_jump = 0.0f;
	float const h = 1.0e-4f;
	float prev = Diffuse_Profile(0.0f, rim, edge, p.Cone);
	float prev_slope = 0.0f;
	for (int i = 1; i <= 10000; i++) {
		float const r = float(i) * h;
		float const v = Diffuse_Profile(r, rim, edge, p.Cone);
		if (v > prev + 1e-7f) {
			monotone = false;
		}
		float const slope = (v - prev) / h;
		if (i > 1) {
			max_slope_jump = std::max(max_slope_jump, std::fabs(slope - prev_slope) * h);
		}
		max_step = std::max(max_step, std::fabs(v - prev));
		prev = v;
		prev_slope = slope;
	}
	Check(monotone, "the light never rises with distance");
	Check(max_step < 1e-3f, "no step in its value anywhere (finite difference under 1e-3)");
	Check(max_slope_jump < 1e-3f, "no kink in its slope anywhere (change of slope per step under 1e-3)");
	// The image's own rim fell from its cone to nothing in 9 of 135 pixels; the light's fade is EDGE_SHARE of the rim wide.
	float const image_drop = (AlphatstRings[131] - 127.0f) / (AlphatstRings[0] - 127.0f) / (9.0f / 135.0f);
	float light_steepest = 0.0f;
	for (int i = 0; i < 1000; i++) {
		float const r0 = rim * 0.75f + (rim * 0.5f) * float(i) / 1000.0f;
		float const r1 = r0 + rim * 0.5f / 1000.0f;
		light_steepest = std::max(light_steepest, (Diffuse_Profile(r0, rim, edge, p.Cone) - Diffuse_Profile(r1, rim, edge, p.Cone)) / ((r1 - r0) / rim));
	}
	std::printf("steepest fall per rim radius: image %.2f, light %.2f\n", image_drop, light_steepest);
	Check(light_steepest < 0.4f * image_drop, "the light's steepest fall is under 0.4 of the image's rim");

	// The day share: all of the lift at night and in daylight below the remap's knee, less on a cell lit past it.
	Check(std::fabs(Remap_Curve(1.0f) - 0.5f) < 1e-6f, "the remap puts daylight at the middle of the table");
	Check(std::fabs(Remap_Curve(1.55f) - 0.775f) < 1e-6f && Remap_Curve(3.0f) < 1.0f, "the remap's knee is at 1.55 and stays below the top");
	Check(std::fabs(Day_Share(60, p.Lift) - 1.0f) < 1e-6f, "at night (shade 60) the light keeps its whole lift");
	Check(Day_Share(127, p.Lift) > 0.97f, "at daylight (shade 127) it keeps nearly all of it");
	Check(Day_Share(170, p.Lift) < Day_Share(127, p.Lift) && Day_Share(170, p.Lift) > 0.5f, "on a cell lit past daylight it keeps less");
	Check(std::fabs(Day_Share(170, 0.0f) - 1.0f) < 1e-6f, "no lift: nothing to scale");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
