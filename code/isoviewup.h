/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "matrix3d.h"
#include "vector3.h"
#include "voxel.h"

#include <cmath>

namespace IsoView
{
	// The isometric view's world "up" in screen coordinates (y = cos, z = sin of elevation).
	inline void View_Up(float & y, float & z)
	{
		Vector3 const s = Get_Isometric_View_Matrix().Rotate_Vector(Vector3(0, 0, 1));
		float const l = std::sqrt(s.Y * s.Y + s.Z * s.Z);
		if (l < 1.0e-6f) {
			y = 0.866f;
			z = 0.5f;
			return;
		}
		y = s.Y / l;
		z = std::fabs(s.Z) / l;
	}
}
