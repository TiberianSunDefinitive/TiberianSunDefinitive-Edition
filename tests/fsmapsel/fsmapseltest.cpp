/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins when a won Firestorm mission leads to the mission selection map, which map names are
// Firestorm missions, when CABAL stops speaking on the Nod map, and which briefing voices play.

#include <cmath>
#include <cstdio>

#include "fsmapsel.h"
#include "opsmapdress.h"

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");

	if (!condition) {
		Failures++;
	}
}


bool Near(double a, double b, double within)
{
	return(std::fabs(a - b) <= within);
}


// Great-circle degrees between two places, as the map's Arc_Degrees.
double Arc(double lat0, double lon0, double lat1, double lon1)
{
	double const d = OpsMapDress::PI_VALUE / 180.0;
	double const c = std::sin(lat0 * d) * std::sin(lat1 * d) + std::cos(lat0 * d) * std::cos(lat1 * d) * std::cos((lon1 - lon0) * d);
	return(std::acos(c < -1.0 ? -1.0 : (c > 1.0 ? 1.0 : c)) / d);
}


// The operations map's dress (menu stage 2): the calm turn, GDI18's frame, the Nod target ink, the title beside
// the emblem, the list rows.
void Check_Ops_Dress(void)
{
	using namespace OpsMapDress;

	// The curve: 0 to 1, rising all the way, speed 0 at both ends, symmetric, no overshoot.
	bool rising = true;
	bool inside = true;
	double last = Sine(0.0);
	for (int i = 1; i <= 100; i++) {
		double const v = Sine(i / 100.0);
		if (v < last) rising = false;
		if (v < 0.0 || v > 1.0) inside = false;
		last = v;
	}
	Check(Sine(0.0) == 0.0 && Near(Sine(1.0), 1.0, 1e-12), "calm turn: starts at 0 and lands at 1");
	Check(rising && inside, "calm turn: rises all the way, never overshoots");
	Check(Near(Sine(0.5), 0.5, 1e-12) && Near(Sine(0.25), 1.0 - Sine(0.75), 1e-12), "calm turn: sine in-out, symmetric");
	Check((Sine(1.0) - Sine(0.999)) / 0.001 < 0.01 && (Sine(0.001) - Sine(0.0)) / 0.001 < 0.01, "calm turn: speed 0 at both ends");
	Check(Near((Sine(0.5005) - Sine(0.4995)) / 0.001, PI_VALUE / 2.0, 1e-3), "calm turn: peak speed pi/2 x the mean");
	Check(Sine(-1.0) == 0.0 && Sine(2.0) == 1.0, "calm turn: clamped outside the flight");

	// The time: 1.2-6.5 s, growing with the way.
	double const start = 3840.0 / 64.0;		// ZOOM_START
	double const closest = 3840.0 / 46.0;		// ZOOM_MAX
	Check(Flight_Seconds(0.0, start, start) == FLIGHT_MIN, "flight time: no way at all takes 1.2 s");
	Check(Flight_Seconds(2.0, start, start) == FLIGHT_MIN, "flight time: a step inside a theatre takes 1.2 s");
	Check(Flight_Seconds(180.0, start, closest) == FLIGHT_MAX, "flight time: half the world takes 6.5 s at most");
	bool grows = true;
	double was = 0.0;
	for (int d = 0; d <= 180; d += 5) {
		double const t = Flight_Seconds((double)d, start, closest);
		if (t < was || t < FLIGHT_MIN || t > FLIGHT_MAX) grows = false;
		was = t;
	}
	Check(grows, "flight time: within 1.2-6.5 s and longer for a longer way");
	double const gdi18 = Flight_Seconds(Arc(14.09, -86.08, 69.913, 22.858), start, closest);
	Check(gdi18 > 3.8 && gdi18 < 5.0, "flight time: GDI17 to GDI18 (83 degrees) about 4.2 s, was 2.5 s");
	Check(Flight_Seconds(1.0, 3840.0 / 320.0, closest) > FLIGHT_MIN, "flight time: a big zoom change takes its own time");
	Check(Near(Flight_Seconds(40.0, start, closest), Flight_Seconds(40.0, closest, start), 1e-9), "flight time: the same both ways");

	// GDI18 frames Hammerfest alone; the stage before and the other stages keep the mission just won.
	double const distant = Arc(14.09, -86.08, 69.913, 22.858);
	Check(distant > 80.0 && distant < 86.0, "GDI18: Bay Islands to Hammerfest is about 83 degrees");
	Check(!Frame_Keeps_Last("GDI18", distant), "GDI18: frames its choice alone, not mid-Atlantic");
	Check(!Frame_Keeps_Last("gdi18", distant), "GDI18: the stage label is matched without case");
	Check(Frame_Keeps_Last("GDI18", 12.0), "GDI18: a near last mission would still be framed");
	Check(Frame_Keeps_Last("NOD06", distant), "other far stages are listed, not reframed (open choice 35)");
	Check(Frame_Keeps_Last("GDI17", 10.0), "a near last mission is framed with the choices");
	Check(Frame_Keeps_Last(nullptr, distant), "no stage label keeps today's frame");
	Check(Frame_Keeps_Last("GDI18", -1.0), "no choices keeps the last mission");

	// Nod's target is the house colour purple.
	Check(NOD_TARGET_INK == 0xB914FF, "Nod target ink is #B914FF");

	// The title 16 css right of the emblem, the capitals' middle on the emblem's middle (preview numbers x 2).
	TitleType const ops = Title_Beside(OPS_EMBLEM_X, OPS_EMBLEM_Y, OPS_EMBLEM_H, OPS_EMBLEM_H, 44.0f);
	Check(Near(ops.X, 372.0, 0.01) && Near(ops.Top, 115.0, 0.01), "operations map (GDI): title at 186 css, top 57.5 css");
	TitleType const opsnod = Title_Beside(OPS_EMBLEM_X, OPS_EMBLEM_Y, OPS_EMBLEM_H * 298.0f / 248.0f, OPS_EMBLEM_H, 44.0f);
	Check(Near(opsnod.X, 2.0 * (80.0 + 90.0 * 298.0 / 248.0 + 16.0), 0.01), "operations map (Nod): title after the wider emblem");
	Check(Near(ops.Top + 22.0 + TITLE_INK, OPS_EMBLEM_Y + OPS_EMBLEM_H / 2.0, 0.01) && Near(OPS_EMBLEM_Y + OPS_EMBLEM_H / 2.0, 138.0, 0.01),
		"operations map: capitals' middle on the emblem's middle (69 css)");
	TitleType const tour = Title_Beside(TOUR_EMBLEM_X, TOUR_EMBLEM_Y, TOUR_EMBLEM_H, TOUR_EMBLEM_H, 44.0f);
	Check(Near(tour.X, 400.0, 0.01) && Near(tour.Top, 125.0, 0.01), "tour (GDI): title at 200 css, top 62.5 css");
	TitleType const tournod = Title_Beside(TOUR_EMBLEM_X, TOUR_EMBLEM_Y, TOUR_EMBLEM_H * 298.0f / 248.0f, TOUR_EMBLEM_H, 44.0f);
	Check(Near(tournod.X, 442.0, 1.0), "tour (Nod): title at 221 css");

	// The list rows without the mission line: 62 css at most.
	Check(LIST_ROW_MAX == 124.0f, "operations list rows: 62 css at most");
}

}


int main()
{
	Check(Firestorm_Map_Shown(true, true, true), "Firestorm map, skip flag, option on: shown");
	Check(!Firestorm_Map_Shown(false, true, true), "Firestorm map, skip flag, option off: skipped");
	Check(!Firestorm_Map_Shown(true, false, true), "base game map with skip flag keeps skipping");
	Check(Firestorm_Map_Shown(false, false, false), "a map without the skip flag shows the map");
	Check(Firestorm_Map_Shown(false, true, false), "a Firestorm map without the skip flag shows the map");

	Check(Firestorm_Mission_Number("FSGDI01") == 1, "FSGDI01 is mission 1");
	Check(Firestorm_Mission_Number("fsnod09.map") == 9, "fsnod09.map is mission 9");
	Check(Firestorm_Mission_Number("GDI5A") == 0, "GDI5A is not a Firestorm mission");
	Check(Firestorm_Mission_Number("FSGDI") == 0, "a name with no number is not a mission");
	Check(Firestorm_Mission_Number(nullptr) == 0, "no name is not a mission");

	Check(!Firestorm_Cabal_Hostile("FSNOD04"), "CABAL still speaks for Nod mission 4");
	Check(Firestorm_Cabal_Hostile("FSNOD05"), "CABAL has turned by Nod mission 5");
	Check(Firestorm_Cabal_Hostile("FSNOD09"), "CABAL is hostile in Nod mission 9");
	Check(!Firestorm_Cabal_Hostile("FSGDI08"), "GDI missions never change speaker");
	Check(!Firestorm_Cabal_Hostile(nullptr), "no map, no change");

	Check(Firestorm_Map_Brief_Shown("FSGDI02.MAP"), "FSGDI02 shows the map briefing panel");
	Check(Firestorm_Map_Brief_Shown("fsnod05"), "fsnod05 shows the map briefing panel");
	Check(Firestorm_Map_Brief_Shown("GDI2A.MAP"), "base game mission keeps its map briefing panel");
	Check(Firestorm_Map_Brief_Shown(nullptr), "non-Firestorm fallback keeps the briefing panel");

	Check(Briefing_Voice_Allowed("GDI-01.AUD", false), "an original voice over always plays");
	Check(!Briefing_Voice_Allowed("Speech\\EVA\\FSMAP_GDI02.wav", true), "Firestorm map EVA line stays disabled");
	Check(!Briefing_Voice_Allowed("Speech\\CABAL\\FSMAP_NOD02.wav", true), "Firestorm map CABAL line stays disabled");
	Check(!Briefing_Voice_Allowed("Speech\\EVA\\MISSION_WIN.wav", false), "a loose EVA line follows the announcer option");
	Check(Briefing_Voice_Allowed("Speech\\EVA\\MISSION_WIN.wav", true), "a loose EVA line plays with the option on");
	Check(!Briefing_Voice_Allowed("", true), "an empty name never plays");
	Check(!Briefing_Voice_Allowed(nullptr, true), "no name never plays");

	Check_Ops_Dress();

	std::printf("%s\n", Failures == 0 ? "All checks passed" : "Some checks failed");
	return(Failures == 0 ? 0 : 1);
}
