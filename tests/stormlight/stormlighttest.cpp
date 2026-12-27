/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks which theatres bring an ion storm of their own, and that the Pacific Northwest's comes out yellow-olive.

#include "stormlight.h"

#include "ionaurora.h"

#include <climits>
#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-80s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

}

int main()
{
	Check(StormLight::For_Theater(THEATER_TEMPERATE) == nullptr && StormLight::For_Theater(THEATER_SNOW) == nullptr && StormLight::For_Theater(THEATER_NONE) == nullptr,
		"the other theatres keep the storm their maps give them");
	StormLight::Tint const * const own = StormLight::For_Theater(THEATER_PACIFICNW);
	Check(own != nullptr, "the Pacific Northwest has a storm of its own");
	if (own == nullptr) return 1;

	Check(StormLight::Is_Theaters(THEATER_PACIFICNW, own->Red, own->Green, own->Blue), "a map without storm light has the theatre's");
	Check(StormLight::Is_Theaters(THEATER_PACIFICNW, own->Red - 1, own->Green, own->Blue - 1), "a map file may bring its numbers back a percent off");
	Check(!StormLight::Is_Theaters(THEATER_PACIFICNW, 162, 125, 34), "a map with the amber storm of the stock file keeps the usual bolts");
	Check(!StormLight::Is_Theaters(THEATER_PACIFICNW, 0, 0, 0) && !StormLight::Is_Theaters(THEATER_PACIFICNW, INT_MAX, INT_MIN, INT_MAX), "so does one with nonsense in it");
	Check(!StormLight::Is_Theaters(THEATER_TEMPERATE, own->Red, own->Green, own->Blue), "elsewhere the same colour changes nothing");

	bool within = true;
	for (int ambient : {INT_MIN, -1, 0, 20, 50, 85, 100, 140, INT_MAX}) {
		within = within && StormLight::Ambient(ambient) >= 30 && StormLight::Ambient(ambient) <= 60;
	}
	Check(within, "the storm is neither black nor bright, whatever the map's light");
	Check(StormLight::Ambient(100) == 60 && StormLight::Ambient(80) == 48, "it takes two fifths of a day's light");

	int const tint[3] = {own->Red, own->Green, own->Blue};
	float cast[3];
	IonAurora::Grade_Amber(tint, cast);
	float usual[3];
	IonAurora::Grade_Level(IonAurora::GRADE_AMBER, usual);
	Check(cast[1] > cast[0] && cast[1] < cast[0] * 1.1f, "its cast on the scene has as much green as red");
	Check(cast[2] < cast[0] * 0.4f, "and little blue");
	Check(cast[1] / cast[0] > usual[1] / usual[0], "it is greener than the amber of the other storms");

	typedef StormLight::SplitLook Split;
	auto luma = [](float const * rgb) { return 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2]; };
	float light[3];
	Split::Level(Split::LIGHT, 1.0f, light);
	float shade[3];
	Split::Level(Split::SHADE, 1.0f, shade);
	Check(luma(light) > 0.999f && luma(light) < 1.001f && luma(shade) > 0.999f && luma(shade) < 1.001f, "light and shadow of the storm change the colour, the gains the brightness");
	Check(light[0] > light[1] && light[1] > light[2] * 1.8f, "its light is ochre");
	Check(shade[1] >= shade[0] && shade[2] > light[2], "its shadow is olive, with more blue than the light");
	Check(Split::FROM < Split::TO && Split::LIGHT_GAIN > Split::SHADE_GAIN, "lit ground is brighter than shaded ground");
	Check(Split::Range(0.0f) == 1.0f && Split::Range(1.0f) < 1.0f && Split::Range(1.0f) > 0.0f && Split::Range(0.5f) < Split::Range(0.2f), "at night less light is enough to count as lit");
	Check(Split::Range(7.0f) == Split::Range(1.0f) && Split::Range(-3.0f) == 1.0f, "and no hour takes it out of its range");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return Failures == 0 ? 0 : 1;
}
