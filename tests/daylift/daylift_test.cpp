/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "daylift.h"

#include <cmath>
#include <cstdio>

static int Failures = 0;


static void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}


static float Luma(float const (&rgb)[3])
{
	return 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2];
}


int main(void)
{
	DayLiftStruct plain;
	float row[4];
	plain.Row(1.0f, row);
	float same[3] = { 0.9f, 0.4f, 0.1f };
	DayLiftStruct::Apply(row, same);
	Check(!plain.Is_On() && std::fabs(same[0] - 0.9f) < 1e-5f && std::fabs(same[1] - 0.4f) < 1e-5f && std::fabs(same[2] - 0.1f) < 1e-5f,
		"a theatre without the two keys keeps its colours");

	DayLiftStruct lift;
	lift.Set(1.10f, 1.16f);
	lift.Row(0.0f, row);
	float night[3] = { 0.9f, 0.4f, 0.1f };
	DayLiftStruct::Apply(row, night);
	Check(lift.Is_On() && std::fabs(night[0] - 0.9f) < 1e-5f && std::fabs(night[2] - 0.1f) < 1e-5f, "nothing is lifted at night");

	lift.Row(1.0f, row);
	float grey[3] = { 80.0f / 255.0f, 80.0f / 255.0f, 80.0f / 255.0f };
	DayLiftStruct::Apply(row, grey);
	Check(std::fabs(grey[0] * 255.0f - (70.0f + (88.0f - 70.0f) * 1.16f)) < 0.01f, "the gain, then the contrast round the middle");

	float hue[3] = { 0.20f, 0.40f, 0.10f };
	DayLiftStruct::Apply(row, hue);
	Check(std::fabs(hue[1] / hue[0] - 2.0f) < 1e-4f && std::fabs(hue[1] / hue[2] - 4.0f) < 1e-4f && Luma(hue) > 0.30f, "the hue stays");

	float last = -1.0f;
	bool rising = true;
	bool in_range = true;
	for (int i = 0; i <= 255; i++) {
		float v[3] = { float(i) / 255.0f, float(i) / 255.0f, float(i) / 255.0f };
		DayLiftStruct::Apply(row, v);
		rising = rising && v[0] >= last;
		in_range = in_range && v[0] >= 0.0f && v[0] < 1.06f;
		last = v[0];
	}
	Check(rising && in_range, "a brighter colour never gets darker than a darker one, and white hardly passes white");

	lift.Set(9.0f, 0.0f);
	Check(lift.Gain == 2.0f && lift.Contrast == 0.5f, "a control file cannot blow the picture out");
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
