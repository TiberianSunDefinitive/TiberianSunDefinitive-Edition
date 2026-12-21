/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// HDR10 output: when it is on, paper white and peak, and the PQ encoding of the SDR frame.

#include "hdrencode.h"

#include <cmath>
#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


bool Near(float a, float b, float tolerance)
{
	return(std::fabs(a - b) <= tolerance);
}

}


int main()
{
	using namespace HdrEncode;

	// When HDR10 is used.
	Check(Wanted(MODE_AUTO, true, true), "auto follows a display in HDR mode");
	Check(!Wanted(MODE_AUTO, false, true), "auto stays SDR on an SDR display");
	Check(Wanted(MODE_ON, false, true), "on forces HDR10 on an SDR display");
	Check(!Wanted(MODE_OFF, true, true), "off stays SDR on an HDR display");
	Check(!Wanted(MODE_ON, true, false), "a renderer without HDR10 never gets it");
	Check(Wanted(7, true, true) && !Wanted(-3, false, true), "an unknown setting reads as auto");

	// Paper white and peak.
	Check(Paper_White(0, 240.0f) == 240.0f, "paper white 0 takes Windows' SDR white level");
	Check(Paper_White(0, 0.0f) == DEFAULT_PAPER_WHITE, "no SDR white level: the default paper white");
	Check(Paper_White(160, 240.0f) == 160.0f, "a chosen paper white wins");
	Check(Paper_White(5000, 0.0f) == MAX_PAPER_WHITE && Paper_White(10, 0.0f) == MIN_PAPER_WHITE, "paper white is clamped");
	Check(Peak(0, 1015.0f, 200.0f) == 1015.0f, "peak 0 takes the display's peak");
	Check(Peak(0, 0.0f, 200.0f) == DEFAULT_PEAK, "no reported peak: the default peak");
	Check(Peak(PEAK_OFF, 1015.0f, 200.0f) == 200.0f, "peak off is paper white (no expansion)");
	Check(DEFAULT_PEAK_SETTING == PEAK_DISPLAY && Peak(DEFAULT_PEAK_SETTING, 465.0f, 240.0f) == 465.0f, "by default bright world pixels rise to the display's peak");
	Check(Peak(600, 1015.0f, 200.0f) == 600.0f, "a chosen peak wins");
	Check(Peak(400, 1015.0f, 480.0f) == 480.0f, "the peak is never below paper white");

	// Choice stepping.
	// Paper white at Windows' white (240): one step goes to the next level up or down, never to 80 (the owner's log of
	// 2026-12-12 23:15:53 and 23:15:56: one step up from Windows went to 80 nits).
	Check(Step_Paper_White(0, 1, 240.0f) == 240, "paper white steps up from Windows' white to the choice at its level");
	Check(Step_Paper_White(0, -1, 240.0f) == 200, "paper white steps down from Windows' white to the next dimmer choice");
	Check(Step_Paper_White(240, 1, 240.0f) == 280 && Step_Paper_White(240, -1, 240.0f) == 0, "the choice at Windows' level has Windows below it");
	Check(Step_Paper_White(200, 1, 240.0f) == 0, "the next dimmer choice steps up to Windows' white");
	Check(Step_Paper_White(400, 1, 240.0f) == 80 && Step_Paper_White(80, -1, 240.0f) == 400, "paper white wraps only at the ends");
	Check(Step_Paper_White(0, 1, 0.0f) == 200 && Step_Paper_White(0, -1, 0.0f) == 160, "unknown Windows white sits at the default level");
	Check(Step_Paper_White(210, 1, 240.0f) == 0 && Step_Paper_White(390, 1, 240.0f) == 80, "paper white steps from the nearest level");
	Check(Step_Paper_White(0, 1, 330.0f) == 400 && Step_Paper_White(0, -1, 330.0f) == 320, "Windows' white between two choices");
	// Peak: Off first, the display's peak where its level is.
	Check(Step_Peak(0, 1, 500.0f, 240.0f) == 600 && Step_Peak(0, -1, 500.0f, 240.0f) == 400, "peak steps from the display's peak to its neighbours");
	Check(Step_Peak(PEAK_OFF, 1, 500.0f, 240.0f) == 400 && Step_Peak(PEAK_OFF, -1, 500.0f, 240.0f) == 4000, "peak off is the lowest level");
	Check(Step_Peak(4000, 1, 500.0f, 240.0f) == PEAK_OFF, "peak wraps at the end");
	Check(Step_Peak(0, 1, 1015.0f, 240.0f) == 1500 && Step_Peak(0, -1, 1015.0f, 240.0f) == 1000, "a brighter display's peak sits higher");

	// The PQ curve against published code values (ITU-R BT.2100 table points).
	Check(Near(Pq_Encode(0.0f), 0.0f, 1.0e-6f), "PQ: 0 nits is code 0");
	Check(Near(Pq_Encode(100.0f), 0.5081f, 0.0005f), "PQ: 100 nits is code 0.508");
	Check(Near(Pq_Encode(1000.0f), 0.7518f, 0.0005f), "PQ: 1000 nits is code 0.752");
	Check(Near(Pq_Encode(10000.0f), 1.0f, 1.0e-5f), "PQ: 10000 nits is code 1");
	bool round = true;
	for (float nits = 0.5f; nits < 10000.0f; nits *= 1.37f) {
		round = round && Near(Pq_Decode(Pq_Encode(nits)), nits, nits * 1.0e-3f);
	}
	Check(round, "PQ decode inverts PQ encode");

	// The colour conversion keeps white white and grey grey.
	float const white[3] = { 1.0f, 1.0f, 1.0f };
	float wide[3];
	Bt709_To_Bt2020(white, wide);
	Check(Near(wide[0], 1.0f, 1.0e-4f) && Near(wide[1], 1.0f, 1.0e-4f) && Near(wide[2], 1.0f, 1.0e-4f), "BT.709 white is BT.2020 white");
	float const red[3] = { 1.0f, 0.0f, 0.0f };
	Bt709_To_Bt2020(red, wide);
	Check(wide[0] < 1.0f && wide[1] > 0.0f && wide[2] > 0.0f, "BT.709 red lies inside BT.2020");

	// Interface and world below the knee stay at their SDR level, scaled to paper white.
	float pq[3];
	Encode_Pixel(255, 255, 255, 0.0f, 200.0f, 1000.0f, pq);
	Check(Near(Pq_Decode(pq[0]), 200.0f, 0.5f) && Near(Pq_Decode(pq[2]), 200.0f, 0.5f), "interface white is shown at paper white");
	Encode_Pixel(128, 128, 128, 1.0f, 200.0f, 1000.0f, pq);
	Check(Near(Pq_Decode(pq[1]), Srgb_To_Linear(128.0f / 255.0f) * 200.0f, 0.1f), "a world mid grey is not raised");
	Encode_Pixel(255, 255, 255, 1.0f, 200.0f, 1000.0f, pq);
	Check(Near(Pq_Decode(pq[1]), 1000.0f, 1.0f), "world white is raised to the peak");
	Encode_Pixel(255, 255, 255, 1.0f, 200.0f, 200.0f, pq);
	Check(Near(Pq_Decode(pq[1]), 200.0f, 0.5f), "peak at paper white raises nothing");
	Encode_Pixel(250, 120, 40, 1.0f, 200.0f, 1000.0f, pq);
	float const back[3] = { Pq_Decode(pq[0]), Pq_Decode(pq[1]), Pq_Decode(pq[2]) };
	Check(back[0] > back[1] && back[1] > back[2], "a raised highlight keeps its hue order");

	// The expansion is continuous and rises steadily.
	bool smooth = Near(Expand(KNEE + 1.0e-4f, 1.0f, 200.0f, 1000.0f), KNEE + 1.0e-4f, 1.0e-3f);
	float last = 0.0f;
	for (float m = 0.0f; m <= 1.0f; m += 1.0f / 256.0f) {
		float const level = Expand(m, 1.0f, 200.0f, 1000.0f);
		smooth = smooth && level >= last;
		last = level;
	}
	Check(smooth, "the expansion starts at the knee and never falls");
	Check(Near(Expand(1.0f, 0.5f, 200.0f, 1000.0f), 1.0f + 0.5f * 4.0f, 1.0e-5f), "a half-world pixel is raised half way");

	// Lightning flashes: what the flash itself brightens is shown as in SDR, at paper white.
	bool same = true;
	for (float m = 0.0f; m <= 1.0f; m += 1.0f / 256.0f) {
		same = same && Near(Expand_Flashed(m, m, 1.0f, 240.0f, 465.0f), Expand(m, 1.0f, 240.0f, 465.0f), 1.0e-5f);
	}
	Check(same, "no flash (the same pixel before and after): the plain expansion");
	float const grey = Srgb_To_Linear(150.0f / 255.0f);
	Check(Expand_Flashed(1.0f, grey, 1.0f, 240.0f, 465.0f) == 1.0f, "ground a flash turns white stays at paper white");
	Check(Near(Expand_Flashed(Srgb_To_Linear(200.0f / 255.0f), Srgb_To_Linear(160.0f / 255.0f), 1.0f, 240.0f, 465.0f),
		Srgb_To_Linear(200.0f / 255.0f), 1.0e-6f), "ground a flash brightens below white is not raised");
	float const snow = Srgb_To_Linear(245.0f / 255.0f);
	float const lifted = Expand(snow, 1.0f, 240.0f, 465.0f);
	float const flashed = Expand_Flashed(1.0f, snow, 1.0f, 240.0f, 465.0f);
	Check(flashed >= lifted && flashed <= 465.0f / 240.0f + 1.0e-6f, "a lifted pixel keeps its lift through a flash, never above the peak");
	Check(Expand_Flashed(1.0f, 1.0f, 0.0f, 240.0f, 465.0f) == 1.0f, "the interface is never raised under a flash");
	Check(Expand_Flashed(0.5f, 0.0f, 1.0f, 240.0f, 465.0f) == 0.5f, "black lit by a flash is not raised");
	float const shrouded = Srgb_To_Linear(200.0f / 255.0f);
	Check(Expand_Flashed(shrouded, 1.0f, 1.0f, 240.0f, 465.0f) == shrouded, "a pixel darkened after the copy (shroud) is not lifted by its past");
	bool never_above_plain = true;
	for (float m = 0.0f; m <= 1.0f; m += 1.0f / 64.0f) {
		for (float b = 0.0f; b <= 1.0f; b += 1.0f / 64.0f) {
			never_above_plain = never_above_plain && Expand_Flashed(m, b, 1.0f, 240.0f, 465.0f) <= Expand(m, 1.0f, 240.0f, 465.0f) + 1.0e-6f;
		}
	}
	Check(never_above_plain, "a flash frame is never raised above the plain expansion");
	bool interface_exact = true;
	for (float m = 0.0f; m <= 1.0f; m += 1.0f / 255.0f) {
		for (float b = 0.0f; b <= 1.0f; b += 1.0f / 51.0f) {
			interface_exact = interface_exact && Expand_Flashed(m, b, 0.0f, 240.0f, 500.0f) == m;
		}
	}
	Check(interface_exact, "an interface pixel under a flash takes exactly its level without a flash");

	// Snow theatre keeps diffuse snow below blowout: raised knee (0.90) and capped ratio (1.45x paper white).
	Check(Expand(0.85f, 1.0f, 280.0f, 1000.0f, true) == 0.85f, "snow HDR does not expand pixels below 0.90 knee");
	Check(Near(Expand(1.0f, 1.0f, 280.0f, 1000.0f, true), 1.45f, 1.0e-5f), "snow HDR caps expansion at 1.45x paper white");
	Check(Near(Expand_Flashed(1.0f, 0.95f, 1.0f, 280.0f, 1000.0f, true), Expand(0.95f, 1.0f, 280.0f, 1000.0f, true) / 0.95f, 1.0e-4f),
		"snow HDR flash path honors snow knee and cap");

	std::printf("%s\n", Failures == 0 ? "All HDR encode tests passed." : "HDR encode tests FAILED.");
	return Failures == 0 ? 0 : 1;
}
