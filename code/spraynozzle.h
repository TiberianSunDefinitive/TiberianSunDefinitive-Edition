/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshpose.h"

#include <algorithm>

/*
 * The jet a soldier sprays from a hand-held weapon. The rules throw it from one place for a soldier who stands and one who lies, measured
 * on the 1999 sheet; on the screen it leaves the nozzle of his model. Drawing only: which place the rules use, and what is hit, stays.
 */
namespace SprayNozzle
{
	constexpr float MESH_PER_LEPTON = 33.9411255f / 256.0f;
	constexpr int HELD_TICKS = 16;			// So long after a shot the jet still leaves the weapon; what is in the air later keeps its way.

	/// How far apart two places of a soldier are on the screen, tactical px at normal zoom: from where the rules throw the jet, in leptons
	/// about his own place (south is positive), to the nozzle, in mesh units about his draw point.
	inline void Offset(float const (&nozzle)[3], int const (&thrown)[3], float (&px)[2])
	{
		float const x = nozzle[0] - float(thrown[0]) * MESH_PER_LEPTON;
		float const y = nozzle[1] + float(thrown[1]) * MESH_PER_LEPTON;
		float const z = nozzle[2] - float(thrown[2]) * MESH_PER_LEPTON;
		px[0] = GpuMeshPose::INV_SQRT2 * (x + y);
		px[1] = -(0.5f * GpuMeshPose::INV_SQRT2 * (y - x) + GpuMeshPose::SIN_60 * z);
	}

	/// The share of it at a point of the jet, 0 at the weapon .. 1 at its end: straight from the nozzle to where the rules have it end.
	inline float Share(float age) { return 1.0f - std::clamp(age, 0.0f, 1.0f); }
}
