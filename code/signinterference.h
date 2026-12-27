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

// Presentation-only interference calculator for city screens (ScreenNoise=yes) and
// neon signage (NeonFlicker=yes) during Ion Storm / Ion Cannon events and EMP effects.
// Pure function of read-only state; never touches simulation state or RNG.
namespace SignInterference
{
	constexpr int MODE_SCREEN_NOISE = 0;
	constexpr int MODE_NEON_FLICKER = 1;

	constexpr int ION_LEVEL_START = 160;
	constexpr int ION_LEVEL_FULL = 1024;
	constexpr float ION_BLAST_RADIUS_CELLS = 18.0f;
	constexpr float EMP_EDGE_CELLS = 3.0f;

	struct Inputs
	{
		bool IonStormActive = false;
		int IonLevel = 0;                  // IonStormClass::Weather_Ion_Level(), 0..1024
		float IonBlastDistCells = 9999.0f; // Distance to nearest active IonBlastClass in cells
		int BuildingStunFrames = 0;        // owner->StunDuration (>0 under EMP stun)
		float EmpDistCells = 9999.0f;      // Distance to nearest active EMPulseClass center in cells
		float EmpSpreadCells = 0.0f;       // Spread radius of that EMPulseClass in cells
	};

	struct State
	{
		float Strength = 0.0f;             // 0..1 total interference strength
		bool IsEmp = false;                // true if EMP stun or active EMP pulse dominates
	};

	constexpr State Evaluate(Inputs const & in)
	{
		float ion_s = 0.0f;
		if (in.IonStormActive) {
			ion_s = 0.88f;
		} else if (in.IonLevel > ION_LEVEL_START) {
			float const t = static_cast<float>(in.IonLevel - ION_LEVEL_START)
				/ static_cast<float>(ION_LEVEL_FULL - ION_LEVEL_START);
			ion_s = 0.22f + 0.64f * std::clamp(t, 0.0f, 1.0f);
		}

		if (in.IonBlastDistCells < ION_BLAST_RADIUS_CELLS) {
			float const near_b = 1.0f - std::clamp(in.IonBlastDistCells / ION_BLAST_RADIUS_CELLS, 0.0f, 1.0f);
			ion_s = std::max(ion_s, 0.35f + 0.65f * near_b);
		}

		float emp_s = 0.0f;
		if (in.BuildingStunFrames > 0) {
			emp_s = 1.0f;
		} else if (in.EmpSpreadCells > 0.0f) {
			float const outer = in.EmpSpreadCells + EMP_EDGE_CELLS;
			if (in.EmpDistCells <= in.EmpSpreadCells) {
				emp_s = 0.96f;
			} else if (in.EmpDistCells < outer) {
				float const edge = 1.0f - (in.EmpDistCells - in.EmpSpreadCells) / EMP_EDGE_CELLS;
				emp_s = 0.35f + 0.60f * std::clamp(edge, 0.0f, 1.0f);
			}
		}

		State out;
		out.Strength = std::clamp(std::max(ion_s, emp_s), 0.0f, 1.0f);
		out.IsEmp = emp_s > 0.0f && emp_s >= ion_s;
		return out;
	}

	// Packs strength (0..1), EMP flag (+2), and ReduceFlashes flag (+4) into p1 of GPU_FX_SIGN_FX.
	constexpr float Pack_Param(State const & st, bool reduce_flashes)
	{
		return std::clamp(st.Strength, 0.0f, 1.0f)
			+ (st.IsEmp ? 2.0f : 0.0f)
			+ (reduce_flashes ? 4.0f : 0.0f);
	}
}
