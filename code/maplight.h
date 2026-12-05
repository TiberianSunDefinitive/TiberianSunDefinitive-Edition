/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A map's own [Lighting] under the day and night clock (docs: modernization/docs/gpu_lighting.md
// section 20.9). The map's ambient and tint are the light of one hour, the anchor; every other hour
// is that light moved by the hour table's change from the anchor hour, so a coloured mission keeps its
// colours at its own hour and its undertone at every other. Integer only: the results are saved and
// part of the sync check.

#pragma once

#include <algorithm>
#include <cstdint>

namespace MapLight {

int const NIGHT_FLOOR = 28;		// Ambient percent the clock never darkens a map below, unless the map itself is darker (GDI 8 is 0.28).
int const DAY_CEILING = 85;		// Ambient percent the clock never brightens a map above, unless the map itself is brighter.
int const NEUTRAL_SPREAD = 2;	// Tint points between the strongest and weakest channel that still count as no colour.
int const KEEP_UNDERTONE = 500;	// Permille of the map's own colour, along its own direction, that every hour keeps.


// Does the tint carry no colour of its own? Such a map is lit by the hour table alone, as before.
inline bool Is_Neutral(int const tint[3])
{
	int const hi = std::max(tint[0], std::max(tint[1], tint[2]));
	int const lo = std::min(tint[0], std::min(tint[1], tint[2]));
	return(hi - lo <= NEUTRAL_SPREAD);
}


// The hour a coloured map's lighting belongs to, as a day fraction 0..65535: a warm map is an evening
// (18:00 when it is dark, 16:30 otherwise), a dark or cool one a night (21:00), any other a day
// (day_u, picked by the caller). For a neutral tint this is the hour the clock has always started at.
inline int Anchor_U(int ambient, int red, int blue, int day_u)
{
	if (red >= blue + 8) {
		return(((ambient <= 45 ? 18 * 60 : 16 * 60 + 30) * 65536) / 1440);
	}
	if (ambient <= 45 || (blue >= red + 8 && ambient < 75)) {
		return((21 * 60 * 65536) / 1440);
	}
	return(day_u);
}


// The ambient at an hour of light light_now (permille, the hour table's), for a map authored at
// ambient percent at an hour of light light_anchor: the same ratio as the hours, kept between the
// night floor and the day ceiling (each moved out to the map's own value when that lies beyond it).
inline int Ambient(int authored, int light_now, int light_anchor)
{
	long long const v = (static_cast<long long>(authored) * light_now + std::max(light_anchor, 1) / 2) / std::max(light_anchor, 1);
	int const lo = std::min(authored, NIGHT_FLOOR);
	int const hi = std::max(authored, DAY_CEILING);
	return(std::clamp(static_cast<int>(v), lo, hi));
}


/*
 * The tint at an hour whose colour is hour_now (percent, neutral 100), for a map authored with tint
 * at an hour of colour hour_anchor. The hour's change is the ratio of the two colours. Its brightness
 * part applies in full; its colour part is scaled down just enough that the result keeps at least
 * KEEP_UNDERTONE of the map's own colour along that colour's direction. A neutral map takes the change
 * in full. At the anchor hour the result is the authored tint. kept, when given, receives the share of
 * the colour part applied, permille.
 */
inline void Tint(int const tint[3], int const hour_now[3], int const hour_anchor[3], int out[3], int * kept = nullptr)
{
	long long ratio[3];
	for (int c = 0; c < 3; c++) {
		ratio[c] = (static_cast<long long>(std::max(hour_now[c], 1)) * 1000 + std::max(hour_anchor[c], 1) / 2) / std::max(hour_anchor[c], 1);
	}
	long long const mean = (ratio[0] + ratio[1] + ratio[2]) / 3;
	long long const sum = std::max(tint[0] + tint[1] + tint[2], 1);
	long long change[3];
	long long own[3];
	long long dot = 0;
	long long norm = 0;
	for (int c = 0; c < 3; c++) {
		change[c] = ratio[c] - mean;
		own[c] = (3LL * tint[c] * 1000) / sum - 1000;
		dot += own[c] * change[c];
		norm += own[c] * own[c];
	}
	long long keep = 1000;
	if (dot < 0) {
		keep = std::min(1000LL, (static_cast<long long>(1000 - KEEP_UNDERTONE) * norm) / -dot);
	}
	if (kept != nullptr) {
		*kept = static_cast<int>(keep);
	}
	for (int c = 0; c < 3; c++) {
		long long const scale = mean * 1000 + keep * change[c];
		out[c] = std::max(1, static_cast<int>((static_cast<long long>(tint[c]) * scale + 500000) / 1000000));
	}
}

}
