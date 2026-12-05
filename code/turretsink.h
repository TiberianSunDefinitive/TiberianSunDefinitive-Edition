/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "turretsinklogic.h"


class BuildingClass;
class ShapeSet;


/*
 * Sinking laser turrets (prototype; modernization/docs/sinking_laser_turrets.md). With nothing to
 * shoot at, a Nod Laser Turret lowers into its base: the voxel turret retracts into the pylon, then the
 * pylon goes down by its build-up frames played backward. An enemy near, a target or damage raises it.
 *
 * Presentation only: the state here is kept per building on the drawing side, advanced on the game clock
 * from what the drawing reads of the game, and never saved, checksummed or read by the simulation.
 * Targeting, firing, health, selection and power are unchanged. Options.SinkingLaserTurrets switches it.
 */
namespace TurretSink
{
	/*
	 * Advances the turret's state to the frame being drawn. Called once per drawn frame, on the game thread,
	 * for each turret in or near the view (tactical.cpp Refresh_Changed_Building_Bodies).
	 */
	void Update(BuildingClass const * building);

	// Whether the building is drawn by this module (option on, a type with a profile).
	bool Applies(BuildingClass const * building);

	// The pose for the frame being drawn; the raised pose when the building does not apply.
	TurretSinkLogic::Pose Pose(BuildingClass const * building);

	/*
	 * Replaces the body shape and frame the building would be drawn with by its lowered ones. shape and frame
	 * come in as the game's own (Get_Image_Data, Shape_Number). Returns true when either was changed.
	 */
	bool Body(BuildingClass const * building, ShapeSet const *& shape, int & frame);

	// Screen pixels (zoom 1) from the building's draw point down to the line the voxel turret is clipped at.
	int Turret_Foot(BuildingClass const * building);

	// Forgets every turret. Called when a scenario is cleared and after a load.
	void Clear(void);

	// Bench only (viewdiag.cpp SinkTune): replaces the profile's turret travel and foot line.
	void Bench_Tune(int turret_pixels, int foot);

	// Bench only (viewdiag.cpp SinkForce): holds every turret at this sink amount; below 0 turns it off.
	void Bench_Force(float sink);
}
