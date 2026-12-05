/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The muzzle of a voxel barrel is read from the barrel model (barreltip.h), not from the art FLH.

#include "barreltip.h"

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
	// MMCHBARL.VXL (the Titan's barrel): bounds and frame 0 of MMCHBARL.HVA, translation already in voxel scale.
	BarrelTip::Point const lo = { -7.3735948f, -2.8030589f, -4.8687267f };
	BarrelTip::Point const hi = { 26.163029f, 2.8205225f, 1.9104521f };
	float const titan[3][4] = { { 1.0f, 0.0f, 0.0f, 5.613f }, { 0.0f, 1.0f, 0.0f, -7.547f }, { 0.0f, 0.0f, 1.0f, 21.354f } };
	BarrelTip::Point const m = BarrelTip::Muzzle(lo, hi, titan);
	Check(Near(m.X, 254.2f, 0.5f), "the Titan's muzzle is the barrel's far end, 254 leptons out");
	Check(Near(m.Y, -60.0f, 0.5f), "it is on the barrel's centre line, 60 leptons to the side");
	Check(Near(m.Z, 158.9f, 0.5f), "and 159 leptons up, not at its art FLH height of 100");
	Check(m.Z - 100.0f > 50.0f, "the FLH muzzle was more than 50 leptons below the drawn barrel");

	// The draw pivots the barrel about FLH / 8 * 8 (250, 100 -> 248, 96).
	BarrelTip::Point const r = BarrelTip::From_Pivot(m, 248.0f, 96.0f);
	Check(Near(r.X, 6.2f, 0.5f) && Near(r.Y, -60.0f, 0.5f) && Near(r.Z, 62.9f, 0.5f), "the muzzle from the elevation pivot");

	// A rotated motion matrix (a quarter turn about Z) carries the far end round with it.
	float const turned[3][4] = { { 0.0f, -1.0f, 0.0f, 0.0f }, { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 1.0f, 2.0f } };
	BarrelTip::Point const box_lo = { 0.0f, -1.0f, -1.0f };
	BarrelTip::Point const box_hi = { 10.0f, 1.0f, 1.0f };
	BarrelTip::Point const t = BarrelTip::Muzzle(box_lo, box_hi, turned);
	Check(Near(t.X, 0.0f, 0.01f) && Near(t.Y, 80.0f, 0.01f) && Near(t.Z, 16.0f, 0.01f), "the matrix turns and lifts the muzzle (8 leptons a unit)");

	std::printf("%s\n", Failures == 0 ? "all checks passed" : "CHECKS FAILED");
	return(Failures == 0 ? 0 : 1);
}
