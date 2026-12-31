/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "meshpose.h"
#include "tiberium3d.h"
#include <cstdio>

int Tiberium3D_Tests()
{
	using namespace GpuMeshPose;
	int failed = 0;
	auto check = [&](bool ok, char const * what) {
		if (!ok) { ++failed; std::printf("Tiberium: %s\n", what); }
	};
	using Tiberium3D::Visual_Species;
	check(Visual_Species(TIBERIUM_RIPARIUS, "Blue") == 0, "Riparius stays green");
	check(Visual_Species(TIBERIUM_VINIFERA, "Red") == 1, "Vinifera stays blue");
	check(Visual_Species(TIBERIUM_CRUENTUS, nullptr) == 1, "stock Cruentus");
	check(Visual_Species(TIBERIUM_CRUENTUS, "NeonBlue") == 1, "blue Cruentus");
	check(Visual_Species(TIBERIUM_CRUENTUS, "DarkRed") == 2, "red overrides Cruentus");
	check(Visual_Species(TIBERIUM_ABOREUS, nullptr) == 0, "stock Aboreus");
	check(Visual_Species(TIBERIUM_ABOREUS, "Cyan") == 1, "cyan Aboreus");
	check(Visual_Species(TIBERIUM_ABOREUS, "BLUE") == 1, "blue Aboreus");
	check(Visual_Species(TIBERIUM_ABOREUS, "RED") == 2, "red Aboreus");
	int const root[] = {-1};
	check(Find_Rig(1, root, [](int) { return "ROOT"; }) == RIG_TIBERIUM, "root");
	check(Find_Rig(1, root, [](int) { return "hull"; }) == RIG_VEHICLE, "vehicle");
	for (int species = 0; species < 3; ++species) {
		int seen = 0;
		for (int i = -64; i < 64; ++i) {
			auto const a = Evaluate_Tiberium_Cluster(i, 13, species, 1, 0, 0, false, false, true);
			auto const b = Evaluate_Tiberium_Cluster(i, 13, species, 11, 2, 1, true, true, false);
			check(a.Variant == b.Variant && a.Yaw == b.Yaw && a.Yaw >= 0 && a.Yaw < 2*PI_F, "stable orientation");
			seen |= 1 << a.Variant;
		}
		check(seen == (species == 2 ? 3 : 15), "variant coverage");
	}
	float previous = 0;
	for (int i = 0; i <= 11; ++i) {
		float const s = Evaluate_Tiberium_Cluster(2, 3, 0, i, 0, 0, false, false, true).Scale;
		check(s > previous && s >= 0.32f && s <= 1 && (i || s == 0.32f), "growth");
		previous = s;
	}
	check(previous == 1, "mature");
	for (int ramp = 1; ramp <= 4; ++ramp) {
		auto const p = Evaluate_Tiberium_Cluster(1, 2, 0, 1, ramp, 0, false, false, true);
		auto const m = p.Tilt.M;
		float const d = m[0]*(m[5]*m[10]-m[6]*m[9]) - m[1]*(m[4]*m[10]-m[6]*m[8]) + m[2]*(m[4]*m[9]-m[5]*m[8]);
		check(std::abs(d-1) < 0.0001f && m[10] < 1, "proper ramp rotation");
	}
	auto light = [](float night, bool ion, bool fog, bool glow) {
		return Evaluate_Tiberium_Cluster(1, 2, 0, 1, 0, night, ion, fog, glow).FixtureScale;
	};
	float const day = light(0, false, false, true);
	check(light(1, false, false, true) > day && light(0, true, false, true) < day
		&& light(0, false, true, true) < day && light(1, false, false, false) == 0, "emission");
	return failed;
}
