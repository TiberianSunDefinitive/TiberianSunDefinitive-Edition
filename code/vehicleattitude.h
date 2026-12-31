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

class UnitClass;

/*
 * Render-only 3D suspension spring oscillator, throttle squat, brake dive, cornering roll,
 * crest heave, slick-surface slip yaw, and azimuthal weapon-fire hull recoil for ground
 * vehicles and 3D walkers. Never saved, checksummed, or read by the simulation.
 */
namespace VehicleAttitude
{
	struct Pose
	{
		float PitchRad = 0.0f;
		float RollRad = 0.0f;
		float HeaveVox = 0.0f;
		float SlipYawRad = 0.0f;
		float BarrelRecoilVox = 0.0f;
		bool Active = false;
	};

	void Note_Fire(UnitClass const * unit, DirType fire_dir, float weapon_damage);

	bool Compute_Pose(UnitClass const & unit, Pose & out_pose);

	void Forget(int id);
	void Clear(void);
}
