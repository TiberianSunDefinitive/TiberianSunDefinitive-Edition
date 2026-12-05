/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Where a voxel barrel's muzzle is, read from the barrel model itself (TechnoClass::Fire_Coord).
 *
 * A sprite-bodied unit with a voxel barrel (the Titan) draws the barrel where its model and motion
 * file put it, pivoting for elevation about the FireFLH point (unit.cpp, Unit_Draw_Shape). Its art
 * FireFLH does not describe that barrel: MMCHBARL sits about 59 leptons higher than FLH Z 100, so a
 * muzzle placed from the FLH hangs below the drawn barrel. The muzzle is the centre of the model's
 * far end (largest X) taken through the model's motion matrix (frame 0, already in voxel scale);
 * one voxel-space unit is 8 leptons, as the draw code's FLH / 8 and TurretOffset / 8 show.
 */
namespace BarrelTip
{
	int const LEPTONS_PER_UNIT = 8;

	struct Point
	{
		float X;
		float Y;
		float Z;
	};

	// The muzzle in leptons of the barrel's draw frame: lo and hi are the layer's bounds, m its 3 x 4 motion matrix.
	inline Point Muzzle(Point const & lo, Point const & hi, float const (&m)[3][4])
	{
		float const x = hi.X;
		float const y = 0.5f * (lo.Y + hi.Y);
		float const z = 0.5f * (lo.Z + hi.Z);
		Point p;
		p.X = (m[0][0] * x + m[0][1] * y + m[0][2] * z + m[0][3]) * LEPTONS_PER_UNIT;
		p.Y = (m[1][0] * x + m[1][1] * y + m[1][2] * z + m[1][3]) * LEPTONS_PER_UNIT;
		p.Z = (m[2][0] * x + m[2][1] * y + m[2][2] * z + m[2][3]) * LEPTONS_PER_UNIT;
		return(p);
	}

	// The muzzle as an offset from the elevation pivot (pivot_x ahead, pivot_z up, on the barrel's centre line).
	inline Point From_Pivot(Point const & muzzle, float pivot_x, float pivot_z)
	{
		Point p;
		p.X = muzzle.X - pivot_x;
		p.Y = muzzle.Y;
		p.Z = muzzle.Z - pivot_z;
		return(p);
	}
}
