/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The Mutated environment's moving light (mutatedlook.h).

#include "mutatedlook.h"

#include <cmath>
#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-84s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static float Luma(float const rgb[3])
{
	return 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2];
}

static MutatedLook::Input At(float hour, double seconds, MutatedLook::Variant variant = MutatedLook::VARIANT_FILTERED)
{
	MutatedLook::Input in;
	Atmosphere::Daypart_Mix(hour, in.DayMix);
	in.Hour = hour;
	in.Seconds = seconds;
	in.Seed = 77u;
	in.Look = variant;
	return in;
}

int main()
{
	using namespace MutatedLook;
	using Atmosphere::Kind;

	Look const noon = Evaluate(At(12.0f, 100.0));
	Look const dusk = Evaluate(At(19.0f, 100.0));
	Look const night = Evaluate(At(1.0f, 100.0));
	Check(noon.Strength == 1.0f, "the look is on in calm weather");
	Check(noon.GapRgb[0] > noon.GapRgb[2] + 0.2f && Luma(noon.GapRgb) > 1.03f, "light through the gaps is amber and brighter");
	Check(noon.ShadeRgb[2] > noon.ShadeRgb[1] && noon.ShadeRgb[0] > noon.ShadeRgb[1] && Luma(noon.ShadeRgb) < 0.9f, "shade is violet and darker");
	Check(noon.ToxicRgb[1] > noon.ToxicRgb[0] + 0.2f && noon.ToxicRgb[1] > noon.ToxicRgb[2] + 0.2f, "toxic patches are green");
	Check(dusk.GapRgb[0] - dusk.GapRgb[2] > noon.GapRgb[0] - noon.GapRgb[2], "dusk light is deeper amber than noon's");
	Check(dusk.ShadeRgb[2] - dusk.ShadeRgb[1] > noon.ShadeRgb[2] - noon.ShadeRgb[1], "dusk shade is more purple than noon's");
	Check(night.GapRgb[2] > night.GapRgb[0] && night.GapGain < noon.GapGain, "night gaps are faint lilac, not amber");
	Check(noon.ToxicGain == 0.0f && noon.MidGain == 0.0f && night.ToxicGain > 0.10f, "calm daytime leaves zero green toxic blotch or midtone wash; faint ground luminescence shows at night");
	Check(Luma(noon.ShadeRgb) >= 0.42f && Luma(noon.ShadeRgb) <= 0.60f && Luma(noon.GapRgb) <= 1.15f, "light and shade stay within reading range");
	Check(noon.Soft < 0.05f, "cloud bank edges are sharp");

	// Over a few minutes the cloud cover and night ground luminescence breathe smoothly from one frame to the next.
	float lo = 1.0f;
	float hi = 0.0f;
	float tlo = 9.0f;
	float thi = 0.0f;
	float step = 0.0f;
	Look prev = Evaluate(At(12.0f, 0.0));
	for (int f = 1; f <= 15 * 180; f++) {
		Look const now = Evaluate(At(12.0f, f / 15.0));
		Look const now_night = Evaluate(At(1.0f, f / 15.0));
		lo = std::fmin(lo, now.Cover);
		hi = std::fmax(hi, now.Cover);
		tlo = std::fmin(tlo, now_night.ToxicGain);
		thi = std::fmax(thi, now_night.ToxicGain);
		step = std::fmax(step, std::fabs(now.Cover - prev.Cover));
		prev = now;
	}
	Check(hi - lo > 0.08f, "the cloud cover changes over a few minutes");
	Check(thi - tlo > 0.05f, "the night ground luminescence swells and fades");
	Check(step < 0.002f, "no jump between frames");
	Check(Evaluate(At(12.0f, 300.0)).Cover == Evaluate(At(12.0f, 300.0)).Cover, "the look is a pure function of time");

	// Events.
	auto with = [](Kind kind, float level, double seconds = 100.0) {
		Input in = At(12.0f, seconds);
		in.Event = kind;
		in.EventLevel = level;
		return Evaluate(in);
	};
	Check(with(Atmosphere::KIND_SPORE_BLOOM, 1.0f).ToxicGain > noon.ToxicGain + 0.5f && with(Atmosphere::KIND_SPORE_BLOOM, 1.0f).ToxicCut < noon.ToxicCut, "a spore bloom swells the green patches");
	Check(with(Atmosphere::KIND_RAIN, 1.0f).Cover > noon.Cover + 0.2f && with(Atmosphere::KIND_RAIN, 1.0f).GapGain < noon.GapGain, "rain closes the cloud and dims the amber gaps");
	Check(with(Atmosphere::KIND_TIB_HAZE, 1.0f).ToxicGain > noon.ToxicGain, "thick haze greens the ground");
	Check(with(Atmosphere::KIND_CRYSTAL_DUST, 1.0f).EdgeRgb[2] > noon.EdgeRgb[2], "crystal dust turns the cloud edges cyan");
	int flickers = 0;
	int dark = 0;
	for (int f = 0; f < 15 * 60; f++) {
		Look const l = with(Atmosphere::KIND_ION_CHARGE, 1.0f, f / 15.0);
		if (l.Flicker > 0.05f) {
			flickers++;
		} else {
			dark++;
		}
	}
	Check(flickers > 30 && dark > flickers, "ion charge flickers violet now and then, dark most of the time");
	Check(noon.Flicker == 0.0f, "no flicker without an ion charge");
	Check(with(Atmosphere::KIND_ION_CHARGE, 1.0f).EdgeRgb[2] > noon.EdgeRgb[2], "ion charge turns the cloud edges violet");

	// A director's storm owns the sky.
	Input storm = At(12.0f, 100.0);
	storm.StormKeep = 0.0f;
	Check(Evaluate(storm).Strength == 0.0f, "a full storm takes the look away");
	storm.StormKeep = 0.5f;
	Check(Evaluate(storm).Strength == 0.5f, "a rising storm thins it");

	// Variants differ clearly. Option B (Red Zone Rust & Ash) defaults to clean VARIANT_FILTERED; bench variants stay selectable.
	Check(Input{}.Look == VARIANT_FILTERED && VARIANT_DEFAULT == VARIANT_FILTERED, "the clean Red Zone filtered look is the default");
	Check(Evaluate(At(12.0f, 100.0, VARIANT_DEFAULT)).ShaftGain == 0.0f, "the default look retires legacy dark-blotch shafts");
	Look const split = Evaluate(At(12.0f, 100.0, VARIANT_SPLIT));
	Look const shafts = Evaluate(At(12.0f, 100.0, VARIANT_SHAFTS));
	Check(noon.ShaftGain == 0.0f && split.ShaftGain == 0.0f && shafts.ShaftGain > 0.5f, "only the shafts bench variant draws legacy shafts");
	Check(split.Split > noon.Split + 0.3f && split.ShadeDepth < noon.ShadeDepth, "the split-tone variant shades by the picture's tones, not by cloud");
	Check(shafts.Cover > noon.Cover && shafts.ShadeDepth > noon.ShadeDepth, "the shafts variant has denser, darker cloud");
	Check(shafts.ShadeDepth >= 1.45f && with(Atmosphere::KIND_RAIN, 1.0f).ShadeDepth <= 1.85f, "shafts shade depth reaches deeper contrast within cap");
	Input bad = At(12.0f, 100.0);
	bad.Look = static_cast<Variant>(9);
	Check(Evaluate(bad).ShaftGain == shafts.ShaftGain, "an out-of-range variant is clamped");
	Check(std::fabs(shafts.ShaftDir[0] * shafts.ShaftDir[0] + shafts.ShaftDir[1] * shafts.ShaftDir[1] - 1.0f) < 1.0e-4f, "the shaft heading has unit length");
	Check(Evaluate(At(8.0f, 100.0, VARIANT_SHAFTS)).ShaftDir[0] > 0.0f && Evaluate(At(16.0f, 100.0, VARIANT_SHAFTS)).ShaftDir[0] < 0.0f, "shafts lean from the morning sun to the evening sun");

	float h[2];
	Layer_Heading(1.0f, 0.5f, 0.0f, h);
	Check(std::fabs(h[0] - h[1]) < 1.0e-5f && std::fabs(h[0] * h[0] + h[1] * h[1] - 1.0f) < 1.0e-5f, "a layer heading is the wind on the ground plane");
	Layer_Heading(0.0f, 0.0f, 0.0f, h);
	Check(h[0] == 1.0f && h[1] == 0.0f, "no wind falls back to a heading");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
