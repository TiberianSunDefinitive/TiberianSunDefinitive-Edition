/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "gpumaterial.h"
#include "structlights.h"
#include "tc32/tc32.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static int _Failures = 0;

static void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::printf("FAIL: %s\n", msg);
		++_Failures;
	}
}

static bool Near(float a, float b, float eps = 0.02f)
{
	return(std::fabs(a - b) <= eps);
}

int main()
{
	// 1. Achromatic dark glass stays exact GpuWindowLook::RGB (PNW/Temperate parity).
	{
		float r = 0, g = 0, b = 0, w = 0;
		float const ns = Structure_Pane_Classify_Texel(28, 32, 36, 200, false, r, g, b, w);
		Check(ns == 0.0f, "achromatic dark glass has zero neon share");
		Check(Near(r, GpuWindowLook::RGB[0]) && Near(g, GpuWindowLook::RGB[1]) && Near(b, GpuWindowLook::RGB[2]),
			"achromatic dark glass emits exact GpuWindowLook::RGB");
		Check(Near(w, 200.0f / 255.0f, 0.005f), "achromatic dark glass weight is unboosted");
	}

	// 2. Saturated magenta, cyan, and crimson neon emit true colored spill with boosted weight.
	{
		float r = 0, g = 0, b = 0, w = 0;
		float ns = Structure_Pane_Classify_Texel(240, 20, 210, 200, false, r, g, b, w);
		Check(ns == 1.0f, "magenta neon has full neon share");
		Check(r > 0.95f && g < 0.12f && b > 0.82f, "magenta neon preserves magenta hue");
		Check(w > (200.0f / 255.0f) * 1.80f, "magenta neon boosts spill weight");

		ns = Structure_Pane_Classify_Texel(20, 230, 250, 200, false, r, g, b, w);
		Check(ns == 1.0f && r < 0.12f && g > 0.88f && b > 0.95f, "cyan neon preserves cyan hue");

		ns = Structure_Pane_Classify_Texel(245, 24, 38, 200, false, r, g, b, w);
		Check(ns == 1.0f && r > 0.95f && g < 0.12f && b < 0.20f, "crimson neon preserves crimson hue");
	}

	// 3. FF_NEON flag forces neon classification even on white-hot LED boards.
	{
		float r = 0, g = 0, b = 0, w = 0;
		float const ns = Structure_Pane_Classify_Texel(250, 248, 245, 220, true, r, g, b, w);
		Check(ns == 1.0f, "force_neon overrides achromatic white LED");
		Check(r > 0.96f && g > 0.96f && b > 0.95f, "white LED keeps cool white instead of warm yellow");
		Check(w > (220.0f / 255.0f) * 1.80f, "force_neon boosts spill weight");
	}

	// 4. Smooth transition inside NEON_CHROMA[0..1].
	{
		float const s = GpuWindowLook::Neon_Share(0.19f, 0.0f, 0.0f);
		Check(s > 0.4f && s < 0.6f, "midpoint chroma yields smoothstepped neon share ~0.5");
	}

	// 5. EM_NEON sits cleanly above EM_PANES + EM_LAMP + unit range [0..1].
	{
		Check(GpuMaterialLook::EM_NEON == 8.0f && GpuMaterialLook::EM_PANES == 4.0f, "EM_NEON bit packing matches shader");
	}

	// 6. TC32 FF_NEON / FL_ANY_NEON serialize/parse round-trip.
	{
		tc32::Tc32File src;
		src.version = 1;
		src.flags = tc32::FL_ANY_EMISSIVE | tc32::FL_ANY_NEON;
		src.canvas_w = 4;
		src.canvas_h = 4;
		src.scale = 1;
		tc32::Tc32Frame fr;
		fr.x = 0; fr.y = 0; fr.w = 2; fr.h = 2;
		fr.flags = tc32::FF_PRESENT | tc32::FF_HAS_EMISSIVE | tc32::FF_NEON;
		fr.rgba = { 240, 20, 210, 255,  20, 230, 250, 255,  245, 24, 38, 255,  28, 32, 36, 255 };
		fr.emissive = { 255, 255, 255, 0 };
		src.frames.push_back(fr);

		std::vector<uint8_t> const bytes = src.Serialize();
		tc32::Tc32File dst;
		std::string err;
		bool const ok = dst.Parse(bytes.data(), bytes.size(), err);
		Check(ok, err.empty() ? "tc32 round-trip parse succeeded" : err.c_str());
		if (ok) {
			Check((dst.flags & tc32::FL_ANY_NEON) != 0, "FL_ANY_NEON preserved");
			Check(dst.frames.size() == 1 && (dst.frames[0].flags & tc32::FF_NEON) != 0, "FF_NEON preserved");
			Check((dst.frames[0].flags & tc32::FF_PANES) == 0, "FF_NEON stays distinct from FF_PANES");
		}
	}

	if (_Failures != 0) {
		std::printf("NeonLightTest: %d failure(s)\n", _Failures);
		return(1);
	}
	std::printf("NeonLightTest: all checks passed\n");
	return(0);
}
