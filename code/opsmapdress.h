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
#include <cstring>

// The operations map's dress on the flat map (menu stage 2, readings 56, 63, 65, 66, 71, 80). No engine
// dependencies, so a test can pin the numbers.

namespace OpsMapDress {

double const PI_VALUE = 3.14159265358979323846;

// The calm turn (reading 56): one sine in-out, speed 0 at both ends, no overshoot.
inline double Sine(double t)
{
	t = std::clamp(t, 0.0, 1.0);
	return(0.5 - 0.5 * cos(PI_VALUE * t));
}

// Seconds of the turn between two views, d degrees apart, from zoom0 to zoom1 design units a degree. The
// preview's rule, with the planet's radius in css px replaced by the flat map's scale (a degree is zoom / 2 css
// px): the mean turn rate stays under 30 degrees a second, the aim's peak speed on the screen near 1100 css px a
// second, and a pure zoom change takes its own time; 1.2 to 6.5 s.
double const FLIGHT_MIN = 1.2;
double const FLIGHT_MAX = 6.5;

inline double Flight_Seconds(double degrees, double zoom0, double zoom1)
{
	degrees = std::max(degrees, 0.0);
	zoom0 = std::max(zoom0, 1e-3);
	zoom1 = std::max(zoom1, 1e-3);
	double const travel = degrees * sqrt(zoom0 * zoom1) / 2.0;	// css px on the screen
	double const turn = 1.0 + degrees / 30.0;
	double const pace = PI_VALUE / 2.0 * travel / 1100.0;
	double const zoom = 0.6 + fabs(log(zoom1 / zoom0)) / 0.9;
	return(std::clamp(std::max(turn, std::max(pace, zoom)), FLIGHT_MIN, FLIGHT_MAX));
}

// The view of a stage frames its choices and the mission just won. Where that mission lies far from every choice the
// frame aims between them (GDI18: Bay Islands and Hammerfest, 83 degrees apart, framed mid-Atlantic), so those stages
// frame their choices alone (reading 63). Only GDI18 is reframed by the owner's word; 13 other stages have the same
// fault and are listed, not changed (proposal 12.9, open choice 35).
double const FAR_DEGREES = 30.0;

inline bool Reframed_Stage(char const * label)
{
	static char const * const STAGES[] = {"GDI18"};
	if (label == nullptr) return(false);
	for (char const * stage : STAGES) {
		if (_stricmp(label, stage) == 0) return(true);
	}
	return(false);
}

// Does the frame take the mission just won? nearest: degrees from it to the nearest choice (negative: no choice).
inline bool Frame_Keeps_Last(char const * stage, double nearest)
{
	return(nearest < 0.0 || nearest <= FAR_DEGREES || !Reframed_Stage(stage));
}

// A region on offer (reading 66): GDI green, Nod purple (the house colour "Purple", open choice 37's default).
unsigned const NOD_TARGET_INK = 0xB914FF;

// The faction emblem in place of the game logo, with the title 16 css (32 design units) right of it and the middle of
// its capitals on the emblem's middle (readings 71, 80). Top is the top of the title's line box at line height 1;
// the capitals' middle lies 1 design unit below the box's middle.
float const TITLE_GAP = 32.0f;
float const TITLE_INK = 1.0f;

struct TitleType
{
	float X;
	float Top;
};

inline TitleType Title_Beside(float emblem_x, float emblem_y, float emblem_w, float emblem_h, float size)
{
	TitleType title;
	title.X = emblem_x + emblem_w + TITLE_GAP;
	title.Top = emblem_y + emblem_h / 2.0f - size / 2.0f - TITLE_INK;
	return(title);
}

// The emblem's place: the operations map's at the game logo's (80, 24, 90 high in css), the tour's (80, 22, 104 high).
float const OPS_EMBLEM_X = 160.0f;
float const OPS_EMBLEM_Y = 48.0f;
float const OPS_EMBLEM_H = 180.0f;
float const TOUR_EMBLEM_X = 160.0f;
float const TOUR_EMBLEM_Y = 44.0f;
float const TOUR_EMBLEM_H = 208.0f;

// The operations list's rows without the mission line (reading 58, open choice 33): at most 62 css.
float const LIST_ROW_MAX = 124.0f;

} // namespace OpsMapDress
