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
class ObjectClass;

/*
 * How an aircraft leans as it is drawn: the way it flies (airmotion.h, RenderInterp::Flight_Pose) and the kick of its shots, in real time.
 * Nothing here is saved, checksummed, or read by the simulation.
 */
namespace FlightAttitude
{
	void Note_Fire(ObjectClass const * object, float kick_rad);

	// Nose down and right side down, radians. False, with nothing set, while frame checksums are taken and for a hunter-seeker.
	bool Compute_Pose(AircraftClass const & air, float & out_pitch_rad, float & out_roll_rad);

	void Clear(void);
}
