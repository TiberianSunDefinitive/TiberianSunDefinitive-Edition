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
#include <vector>

/*
 * An alpha image drawn as light by the GPU light pass (GPU_LIGHT_DIFFUSE), kept free of engine types so the tests can
 * run it. Render-only.
 *
 * In TS an object's alpha image (rules AlphaImage=, TSTLAMP's ALPHATST) multiplies the light level under it, byte 127
 * being x1.0 (AlphaShapeClass::Calculate_Brightness_Table). Drawn that way it is one screen-space factor over the ground
 * and over every sprite in it, with the image's own hard rim. The GPU world view draws a brightening image as a light
 * instead: the image's cone, read from the image, faded out to nothing by a smoothstep centred on the image's rim.
 */
namespace AlphaLight {

	/*
	 * Width of the whole fade at the rim, as a share of the rim's radius (owner's choice among 0.25, 0.5 and 1.0;
	 * design-light2-2223.md section 3.4). The fade is centred on the image's old rim, so the light keeps its size.
	 */
	constexpr float EDGE_SHARE = 0.5f;

	// Screen x pixels of an alpha image to leptons along a ground circle (x = (X - Y) x 24 / 256).
	constexpr float PIXEL_LEPTONS = 256.0f / (24.0f * 1.41421356f);

	struct Profile {
		bool Valid = false;			// A brightening image with a cone this reads.
		float Lift = 0.0f;			// The centre's multiplier less one (ALPHATST 0.629: x1.63).
		float RimLeptons = 0.0f;	// Where the image falls to half its cone (ALPHATST about 1018).
		float Cone = 1.0f;			// The cone's value at the rim, as a share of the centre's lift (ALPHATST about 0.39).
	};

	/*
	 * Reads an alpha image's light: the mean byte per ring about the image's centre (cx, cy in the frame's pixels), the
	 * ring radius taken in screen x and twice screen y so a ring is a circle on the ground. A least squares cone over the
	 * inner 70 percent of the lit radius, the rim where the image falls below half that cone. Valid only for a brightening
	 * image: no byte under 127, a centre above 128, a lit radius of 8 pixels or more. Anything else stays an alpha image.
	 */
	inline Profile Read_Profile(unsigned char const * data, int width, int height, float cx, float cy)
	{
		Profile p;
		if (data == nullptr || width <= 0 || height <= 0) {
			return p;
		}
		int const bins = 1024;
		std::vector<double> sum(bins, 0.0), cnt(bins, 0.0);
		int vmin = 255, vmax = 0;
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width; x++) {
				int const v = data[y * width + x];
				vmin = std::min(vmin, v);
				vmax = std::max(vmax, v);
				int const bin = static_cast<int>(std::hypot(static_cast<float>(x) - cx, 2.0f * (static_cast<float>(y) - cy)));
				if (bin < bins) {
					sum[bin] += v;
					cnt[bin] += 1.0;
				}
			}
		}
		auto mean = [&](int b) { return (cnt[b] > 0.0) ? sum[b] / cnt[b] : 127.0; };
		int outer = 0;
		for (int b = 1; b < bins; b++) {
			if (cnt[b] > 0.0 && mean(b) > 127.5) {
				outer = b;
			}
		}
		if (vmin < 127 || vmax <= 131 || outer < 8) {
			return p;
		}
		double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0, n = 0.0;
		for (int b = 0; b <= outer * 7 / 10; b++) {
			if (cnt[b] <= 0.0) {
				continue;
			}
			double const m = mean(b);
			sx += b * cnt[b];
			sy += m * cnt[b];
			sxx += static_cast<double>(b) * b * cnt[b];
			sxy += static_cast<double>(b) * m * cnt[b];
			n += cnt[b];
		}
		double const den = n * sxx - sx * sx;
		double const slope = (den > 0.0) ? (n * sxy - sx * sy) / den : 0.0;
		double const a = (n > 0.0) ? (sy - slope * sx) / n : 127.0;
		if (a <= 128.0) {
			return p;
		}
		int rim = outer;
		for (int b = outer / 2; b <= outer; b++) {
			double const cone = a + slope * b;
			if (cnt[b] > 0.0 && mean(b) - 127.0 < 0.5 * (cone - 127.0)) {
				rim = b;
				break;
			}
		}
		p.Valid = true;
		p.Lift = static_cast<float>((a - 127.0) / 127.0);
		p.RimLeptons = static_cast<float>(rim) * PIXEL_LEPTONS;
		p.Cone = std::clamp(static_cast<float>((a + slope * rim - 127.0) / (a - 127.0)), 0.0f, 1.0f);
		return p;
	}

	/*
	 * The light's shape at r = distance / reach: the image's own cone (1 at the centre, cone at the rim) faded out by a
	 * smoothstep centred on the rim, edge wide on each side (rim and edge as shares of the reach). Value and slope are
	 * continuous everywhere. fs_worldlight.sc Diffuse_Profile is the same function.
	 */
	inline float Diffuse_Profile(float r, float rim, float edge, float cone)
	{
		float const c = 1.0f - (1.0f - cone) * r / ((rim > 1.0e-3f) ? rim : 1.0e-3f);
		float const lo = rim - edge;
		float const hi = rim + edge;
		float t = (hi > lo) ? (r - lo) / (hi - lo) : ((r < rim) ? 0.0f : 1.0f);
		t = std::clamp(t, 0.0f, 1.0f);
		float const fade = 1.0f - t * t * (3.0f - 2.0f * t);
		return ((c > 0.0f) ? c : 0.0f) * fade;
	}

	// The light's reach for a profile: the rim plus half the fade, so the fade is centred on the old rim.
	inline float Reach(Profile const & p, float edge_share = EDGE_SHARE)
	{
		return p.RimLeptons * (1.0f + 0.5f * edge_share);
	}

	/*
	 * The CPU's alpha lighting remap (alphalighting.cpp AlphaLightingRemapClass): the band, as a share of the table, for
	 * a light level c (shade x alpha, 1 = daylight): linear to 1.55, then a soft knee into the highlight band.
	 */
	inline float Remap_Curve(float c)
	{
		if (c <= 1.55f) {
			return 0.5f * c;
		}
		return 0.775f + 0.225f * (1.0f - std::exp(-(c - 1.55f) / 0.45f));
	}

	/*
	 * How much of its lift the image gave at the lamp, at the cell shade there (0..254, 127 daylight), against the lift
	 * itself: the remap's knee compressed a bright cell's lift, so the disc gave less by day than by night. 1 at night.
	 */
	inline float Day_Share(int shade, float lift)
	{
		if (lift <= 0.0f) {
			return 1.0f;
		}
		float const s = static_cast<float>(std::max(shade, 1)) / 127.0f;
		float const eff = Remap_Curve(s * (1.0f + lift)) / Remap_Curve(s) - 1.0f;
		return std::clamp(eff / lift, 0.0f, 1.0f);
	}
}
