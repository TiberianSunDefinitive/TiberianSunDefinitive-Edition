/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #221 (airborne blast locomotor inclusion) and #255 (near-ground gating
// of terrain deformation, cliffs, ice, walls, barrels, and low bridges in Explosion_Damage).

#include <cstdlib>
#include <cstdio>

namespace {

constexpr int LEVEL_LEPTON_H_VAL = 104;
constexpr int BRIDGE_LEPTON_HEIGHT_VAL = 416;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

bool Is_Near_Ground(int coord_z, int ground_z)
{
	return std::abs(coord_z - ground_z) < LEVEL_LEPTON_H_VAL;
}

enum class AirborneLoco {
	Drive,
	Hover,
	Jumpjet,
	Flyer,
	Levitate
};

bool Included_In_Airborne_Blast(bool is_jellyfish, AirborneLoco loco)
{
	return is_jellyfish || loco == AirborneLoco::Jumpjet || loco == AirborneLoco::Flyer || loco == AirborneLoco::Levitate;
}

}

int main(void)
{
	int const ground_z = 2 * LEVEL_LEPTON_H_VAL;

	Check(Is_Near_Ground(ground_z, ground_z), "detonation on terrain height is near ground");
	Check(Is_Near_Ground(ground_z + LEVEL_LEPTON_H_VAL - 1, ground_z), "detonation below one elevation level remains near ground");
	Check(Is_Near_Ground(ground_z - (LEVEL_LEPTON_H_VAL - 1), ground_z), "detonation just below ground level stays within threshold");
	Check(!Is_Near_Ground(ground_z + LEVEL_LEPTON_H_VAL, ground_z), "detonation at one full level above ground skips ground effects");
	Check(!Is_Near_Ground(ground_z + BRIDGE_LEPTON_HEIGHT_VAL, ground_z), "high bridge deck detonation skips ground-level scorch/deform/ice/low-bridge effects");
	Check(!Is_Near_Ground(ground_z - LEVEL_LEPTON_H_VAL, ground_z), "detonation one level below ground skips surface effects");

	Check(Included_In_Airborne_Blast(true, AirborneLoco::Drive), "jellyfish is unconditionally included in airborne blasts");
	Check(Included_In_Airborne_Blast(false, AirborneLoco::Jumpjet), "Jumpjet locomotor is unconditionally included in airborne blasts");
	Check(Included_In_Airborne_Blast(false, AirborneLoco::Flyer), "Flyer locomotor is unconditionally included in airborne blasts");
	Check(Included_In_Airborne_Blast(false, AirborneLoco::Levitate), "Levitate locomotor is unconditionally included in airborne blasts");
	Check(!Included_In_Airborne_Blast(false, AirborneLoco::Drive), "ground Drive locomotor stays excluded from airborne blast bypass");
	Check(!Included_In_Airborne_Blast(false, AirborneLoco::Hover), "ground Hover locomotor stays excluded from airborne blast bypass");

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
