/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The size of an explosion's shock front from the impact of the hit that made it (shockmath.h).

#include "shockmath.h"

#include <cmath>
#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// Front reach in pixels as Draw_Fire_Ring draws it (RING_BASE_PX + RING_PX_PER_PX x K x PX_PER_K, capped).
float Reach(float k)
{
	return std::fmin(220.0f, 24.0f + 1.25f * k * 100.0f);
}

}

int main()
{
	using namespace ShockMath;

	// Weapons of the stock rules (damage, warhead Spread) and the K of the art Combat_Anim picks for them.
	float const titan = Impact_Share(Blast_Weight(70, 3));		// 120mm, AP: S_CLSN30, K 0.62.
	float const rpg = Impact_Share(Blast_Weight(110, 3));		// RPGTower, RPG: S_CLSN58, K 1.24.
	float const artillery = Impact_Share(Blast_Weight(150, 6));	// 155mm, ARTYHE: EXPLOLRG, K 0.77.
	float const bomb = Impact_Share(Blast_Weight(160, 512));	// Bomb, ORCAHE: EXPLOLRG, K 0.77.
	float const cluster = Impact_Share(Blast_Weight(130, 4));	// MultiLauncher, HE: EXPLOMED, K 0.61.
	float const plasma = Impact_Share(Blast_Weight(120, 0));	// CyCannon, PlasmaWH (Spread 0): EXPLOLRG, K 0.77.

	Check(titan == 0.0f && rpg == 0.0f, "a Titan shell and an RPG tower hit draw the smallest front");
	Check(artillery == 1.0f && bomb == 1.0f, "artillery and bombs keep the front their art gives them");
	Check(cluster > 0.5f && cluster < 1.0f, "a cluster missile lies between");
	Check(plasma == 0.0f, "Spread 0 counts as a narrow spread, not none");
	Check(Blast_Weight(100, 0) > 0.0f && Blast_Weight(100, 0) < Blast_Weight(100, 1), "Spread 0 weighs less than Spread 1");
	Check(Blast_Weight(-50, 3) == 0.0f, "a repair or heal weighs nothing");
	Check(Blast_Weight(150, 6) == Blast_Weight(150, 4) && Blast_Weight(150, 512) == Blast_Weight(150, 4), "Spread counts up to 4");

	Check(Ring_K(0.77f, 1.0f) == 0.77f && Ring_K(1.24f, 1.0f) == 1.24f, "a full share draws exactly the art's own size");
	Check(Ring_Strength(1.0f) == 1.0f, "a full share keeps the full strength");
	Check(Ring_K(1.24f, 0.0f) == K_SMALL && Ring_K(0.62f, 0.0f) == K_SMALL, "no share draws the smallest size whatever the art");
	Check(Ring_K(0.3f, 0.0f) == 0.3f, "art smaller than the smallest front is not enlarged");
	Check(Ring_Strength(0.0f) == STRENGTH_SMALL, "no share keeps the small strength");
	Check(Ring_K(0.9f, 0.5f) > K_SMALL && Ring_K(0.9f, 0.5f) < 0.9f, "a part share lies between");

	// The owner's complaint: the RPG tower drew a larger front than artillery, the Titan nearly as large.
	Check(Reach(Ring_K(1.24f, rpg)) < 0.6f * Reach(Ring_K(0.77f, artillery)), "an RPG hit's front is well under an artillery shell's");
	Check(Reach(Ring_K(0.62f, titan)) < 0.7f * Reach(0.62f), "a Titan hit's front is well under its old size");
	Check(Reach(Ring_K(0.77f, artillery)) == Reach(0.77f), "an artillery shell's front is unchanged");

	std::printf("%s\n", Failures == 0 ? "All shock front checks passed." : "Some shock front checks FAILED.");
	return Failures == 0 ? 0 : 1;
}
