/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "face.h"
#include "sun.h"

class Matrix3D;
class Vector3;
class Coord;

struct VPLHeaderStruct
{
	/*
	 * These bound the range of palette indices, inclusive, that are set aside for the house
	 * color remap. A color inside the range is only ever shaded to another remap color, so
	 * a voxel keeps its owner's color however dark it is drawn.
	 */
	int RemapStart;
	int RemapEnd;

	/*
	 * This is the number of brightness steps the shading tables hold, each step being a
	 * full palette worth of entries stored after the colors.
	 */
	int LUTCount;

	/// Unused
	int Unused;
};

Matrix3D Get_Isometric_View_Matrix(void);
void Init_Voxel_Matrices(void);

void Get_Screen_Slope_Matrix(int ramp, Matrix3D & matrix);
Matrix3D Get_Slope_Matrix(int ramp);

void Get_Screen_Slope_Transition_Matrix(int oldramp, int newramp, Matrix3D & matrix, double time);
Matrix3D Get_Slope_Transition_Matrix(int oldramp, int newramp, double time);

void Apply_Light_Transform(Matrix3D & matrix, int axis, int angle);
Vector3 Get_Light_Vector(Dir256 dir, int);

void Clear_Voxel_Indexes(void);

Matrix3D Get_Bounce_Matrix(FacingType facing);


class ObjectClass;
class TechnoClass;

/*
 * Render-only smooth rotation for voxel units and aircraft.
 *
 * The simulation keeps facings at 16-bit resolution (DirType) and turns them by ROT every
 * tick, but Westwood drew every voxel at the nearest of 32 facings (11.25 degree steps),
 * keyed the image cache by that Dir32 and drew turrets at Dir32 too. Inside a Scope (opened
 * by the unit/aircraft voxel draw for the object being drawn), the locomotors' Draw_Matrix /
 * Shadow_Matrix ask Apply for the angle instead:
 *  - the facing is RenderInterp's between-tick interpolation of the sim facing (16 bit);
 *  - a cached pose (key != -1) snaps to CACHED_FACINGS (128, 2.8 degree steps) and folds
 *    that index into the key in place of the Dir32;
 *  - an uncached pose (key == -1: tilting vehicles, aircraft bodies) uses the exact angle;
 *  - turrets (always uncached) use the exact interpolated turret facing (Turret_Relative).
 * Outside a Scope, with a NULL key (the FLH/fire-coordinate path asks Draw_Matrix(NULL)),
 * in the classic visual mode and while a frame checksum is taken, everything is exactly the
 * classic Dir32 path. Nothing here writes sim state.
 */
namespace VoxelFacing
{
	enum { CACHED_FACINGS = 128 };

	class Scope
	{
		public:
			explicit Scope(TechnoClass const * object);
			~Scope(void);
			Scope(Scope const &) = delete;
			Scope & operator = (Scope const &) = delete;

		private:
			bool WasActive;
			ObjectClass const * WasObject;
			unsigned short WasBody;
			unsigned short WasTurret;
	};

	/*
	 * Is smooth rotation on (modern visual mode and no frame checksum)?
	 */
	bool Is_Smooth(void);

	/*
	 * The angle (radians, As_Radian32 convention) to draw a facing of the object at, folding
	 * the facing index into *key the way the locomotors fold Dir32 (key = key * N | index).
	 * "secondary" picks SecondaryFacing (aircraft body) instead of PrimaryFacing.
	 */
	double Apply(ObjectClass const * object, bool secondary, DirType const & sim, int * key);

	/*
	 * The turret's angle relative to the body angle last applied for this object.
	 */
	double Turret_Relative(TechnoClass const * object);

	/*
	 * Exact angle of a 16-bit facing in the As_Radian32 convention, for uncached draws
	 * of objects that RenderInterp does not track (building turrets).
	 */
	double Exact_Radian(DirType const & facing);
}
