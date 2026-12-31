/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"
#include "matrix3d.h"
#include "meshpose.h"

class FootClass;
class TechnoClass;
class UnitClass;
struct GpuMeshInstance;

/*
 * The ground a vehicle is drawn on and how it stands there (hullrest.h). The rules know a slope by its cell: their matrix, which shots
 * start from, tips a vehicle over within three ticks as its middle crosses the edge, and too far. Drawing only: nothing here is read by
 * the simulation, saved or sent.
 */
namespace HullGround
{
	/// The height of the ground at a place as it is drawn, leptons: with the smoothed terrain and the decks of low bridges.
	double Height(Coord const & at);

	/// How much higher than this place, its own, the picture of a unit is drawn, leptons (Tactical::Draw_Objects).
	double Lift(TechnoClass const & object, Coord const & at);

	/// Is the ground level as far as this from a place, in leptons? The cells it reaches are taken whole.
	bool Is_Level(Coord const & at, int reach);

	struct Stand
	{
		bool Applies = false;			// It is on its wheels or tracks: this goes for the slope of its locomotor.
		bool Level = true;				// And nothing of what follows is needed.
		Matrix3D Ground = Matrix3D(true);	// Tips an upright machine onto the ground,
		float Rise = 0.0f;				// whose middle stands so much higher than its draw point, mesh units,
		float GroundRise = 0.0f;		// and the ground's plane under it so much.
		float WheelRise[GpuMeshPose::RIG_NODES_MAX] = {};	// Of each of its wheels on the hull, mesh units.
	};

	/// How a vehicle stands that is drawn as this model. Asked where its facing is drawn smoothly (VoxelFacing::Scope).
	void Find(UnitClass const & unit, char const * model, Stand & stand);

	/*
	 * The same for one that goes into the ground there or comes out of it, tilt quarter turns nose down (DigPose::Pose). What the plane of the
	 * ground cuts off it is not to be seen.
	 */
	void Dig_In(UnitClass const & unit, char const * model, float tilt, Stand & stand);

	/// How far a vehicle that comes down from a cliff leap at this pitch, nose up, is raised to stand on its nose rather than in the ground, mesh units.
	float Nose_Rise(UnitClass const & unit, char const * model, float pitch);

	/// The slope under a machine on legs as the shadow and the soles take it, in the place of its locomotor's; false where that is right.
	bool Under_Legs(FootClass const & object, Matrix3D & slope);

	/// Where the ground round a machine that stays upright is not level, its shadow is laid on that ground (shadowground.h). Good until the next call.
	void Lay_Shadow(TechnoClass const & object, GpuMeshInstance & inst);

	/// What of a machine that sinks is under the water is not to be seen, and the rest is as near as if it stood on it.
	void Cut_At_Water(TechnoClass const & object, GpuMeshInstance & inst);
}
