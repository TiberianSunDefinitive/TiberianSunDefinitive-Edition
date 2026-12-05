/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cmath>
#include <cstring>

/*
 * Turning wheels on voxel vehicles (docs/_triage/plan-voxel-animation.md, W1). A model listed here ships
 * variants <IMAGE>WH01.VXL .. <IMAGE>WHnn.VXL beside its own VXL: the whole model with every wheel turned by
 * k / (nn + 1) of a turn, made offline by modernization/tools/vxlmotion/wheels.py. The vehicle is drawn with the
 * variant its rolled distance reaches, so the model stays one section and the section sort is untouched.
 * Presentation only: the rolled distance is render memory and the simulation never sees the variants.
 */
namespace WheelSpin
{
	static constexpr int MAX_VARIANTS = 32;	// The variant shares the 5 bits the voxel image key keeps for the HVA frame.

	// Rolling radius in leptons of the wheels of a model that ships variants, 0 for any other model.
	inline double Radius_Leptons(char const * image)
	{
		struct Entry { char const * Name; double Radius; };
		static Entry const table[] = {
			{ "BGGY", 36.0 },	// Attack Buggy: tyres 9 voxels across.
			{ "PICK", 24.0 },	// Pickup truck: tyres 6 voxels across.
		};
		if (image == nullptr) {
			return(0.0);
		}
		for (Entry const & e : table) {
			if (_stricmp(image, e.Name) == 0) {
				return(e.Radius);
			}
		}
		return(0.0);
	}

	// The variant, 0..count-1, of wheels that have rolled the signed distance (leptons, forward positive).
	inline int Variant(double rolled, double radius, int count)
	{
		if (count <= 1 || radius <= 0.0) {
			return(0);
		}
		double const turns = rolled / (2.0 * 3.14159265358979323846 * radius);
		double const step = std::floor((turns - std::floor(turns)) * double(count));
		int const variant = int(step);
		return((variant < 0) ? 0 : ((variant >= count) ? count - 1 : variant));
	}
}
