/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class AircraftClass;
class FlyLocomotionClass;
class ObjectClass;

/*
 * Render-only continuous 3D pitch, roll, bank-into-turn, VTOL flare, turbulence,
 * and firing recoil state for aircraft. Nothing here is saved, checksummed, or
 * read by the simulation.
 */
namespace FlightAttitude
{
	void Note_Fire(ObjectClass const * object, float kick_rad);

	bool Compute_Pose(
		AircraftClass const & air,
		FlyLocomotionClass const & fly,
		float & out_pitch_rad,
		float & out_roll_rad);

	void Clear(void);
}
