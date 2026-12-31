/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "_rect.h"
#include "turretsinklogic.h"


class BuildingClass;
class Point2D;
class ShapeSet;
namespace GpuMeshRigs { struct RigInput; }


/*
 * Sinking laser turrets (modernization/docs/sinking_laser_turrets.md). With nothing to shoot at, a Nod
 * Laser Turret lowers into its base; an enemy near, a target or damage raises it. The voxel turret retracts
 * into the pylon and the pylon goes down by its build-up frames played backward.
 * While the HD artwork is on and has the pictures of its lift (a body for every step and the gun as a picture
 * of its own, NTLASRUP/NALASRUP and LASERGUN, all with true-colour twins) the gun folds and rides the lift
 * instead, a door closes over it, the gun is drawn on the line to what it fires at, and its beam comes out of
 * its lens.
 *
 * Presentation only: the state here is kept per building on the drawing side, advanced on the game clock
 * from what the drawing reads of the game, and never saved, checksummed or read by the simulation.
 * Targeting, firing, health, selection and power are unchanged.
 */
namespace TurretSink
{
	/*
	 * Advances the turret's state to the frame being drawn. Called once per drawn frame, on the game thread,
	 * for each turret in or near the view (tactical.cpp Refresh_Changed_Building_Bodies).
	 */
	void Update(BuildingClass const * building);

	// Whether the building is drawn by this module (a type with a profile, not in the Classic visual mode).
	bool Applies(BuildingClass const * building);

	// The pose for the frame being drawn; the raised pose when the building does not apply.
	TurretSinkLogic::Pose Pose(BuildingClass const * building);

	/*
	 * Replaces the body shape and frame the building would be drawn with by its lowered ones. shape and frame
	 * come in as the game's own (Get_Image_Data, Shape_Number). Returns true when either was changed.
	 */
	bool Body(BuildingClass const * building, ShapeSet const *& shape, int & frame);

	/*
	 * The gun's picture, for a turret drawn with the pictures of its lift. False for any other and while nothing of
	 * the gun shows. It is drawn at the voxel turret's place with ZGRAD_90DEG; zadjust is its depth offset over the
	 * structure's, for a draw against the building z-shape (zshaped) or one without it.
	 */
	bool Gun(BuildingClass const * building, bool zshaped, ShapeSet const *& shape, int & frame, int & zadjust);

	// Draws that picture (BuildingClass::Draw_Extras, with its arguments). The voxel turret is hidden by the pose then.
	void Draw_Gun(BuildingClass const * building, Point2D const & xy, Rect const & rect);

	/*
	 * How the parts of its 3D model stand (building3d.h), which moves without the steps of the pictures. The model stands in for them where the
	 * building has a body with a lift; everything else of this module then goes on as with them.
	 */
	void Rig(BuildingClass const * building, GpuMeshRigs::RigInput & rig);

	/*
	 * Where a beam fired by the building with this ID starts, in view pixels at zoom 1: the lens of its gun as it is drawn. gun is how
	 * that stands, for TurretSinkLogic::Beam_Parts. False for any other building and for the voxel turret, whose beams start where the shot does.
	 * It still answers for a turret destroyed while its beam burns.
	 */
	bool Lens(int building_id, float & x, float & y, TurretSinkLogic::GunPose & gun);

	// Whether Lens would answer for it.
	bool Has_Lens(int building_id);

	// Screen pixels (zoom 1) from the building's draw point down to the line the voxel turret is clipped at.
	int Turret_Foot(BuildingClass const * building);

	// Forgets every turret and type; the pictures stay. Called when a scenario is cleared and after a load.
	void Clear(void);

	// Bench only (viewdiag.cpp SinkTune): replaces the profile's turret travel and foot line.
	void Bench_Tune(int turret_pixels, int foot);

	// Bench only (viewdiag.cpp SinkForce): holds every turret at this sink amount; below 0 turns it off.
	void Bench_Force(float sink);
}
