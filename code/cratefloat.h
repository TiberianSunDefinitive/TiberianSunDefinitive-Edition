/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a crate drawn as a model lies in water: how deep, and how it rides up and down. Pure; for drawing only.

#pragma once

#include "meshpose.h"

#include <cmath>


namespace CrateFloat {

inline constexpr float LINE_PX = 7.0f;			// The water's height over the lowest point of the crate at rest, tactical pixels.
inline constexpr float RIDE_PX = 0.5f;			// It rides so far up and down,
inline constexpr double RIDE_SECONDS = 3.0;		// once in this time,
inline constexpr float ROLL = 0.045f;			// and rolls so far (radians) to either side,
inline constexpr double ROLL_SECONDS = 4.1;
inline constexpr double PITCH_SECONDS = 5.3;	// with another time for each way, so that it does not repeat itself soon.
inline constexpr float MIDDLE[3] = { 4.5f, -6.6f, 9.73f };	// Of CRATE3D, mesh units.


inline float Wave(double seconds, double period, double start)
{
	return(float(std::sin(6.283185307179586 * (std::fmod(seconds / period, 1.0) + start))));
}


/// The crate's place about its draw point. x, y: its cell, so that two crates do not ride as one.
inline GpuMeshPose::Mat34 Pose(double seconds, int x, int y)
{
	double const start = double((unsigned(x) * 37u + unsigned(y) * 101u) & 255u) / 256.0;
	float const roll = ROLL * Wave(seconds, ROLL_SECONDS, start * 3.0);
	float const pitch = ROLL * Wave(seconds, PITCH_SECONDS, start * 5.0);
	float const ride = RIDE_PX / GpuMeshPose::SIN_60 * Wave(seconds, RIDE_SECONDS, start);
	GpuMeshPose::Mat34 const turn = GpuMeshPose::Multiply(GpuMeshPose::Mat34::RotX(roll), GpuMeshPose::Mat34::RotY(pitch));
	GpuMeshPose::Mat34 const place = GpuMeshPose::Mat34::Translation(MIDDLE[0], MIDDLE[1], MIDDLE[2] + ride);
	return(GpuMeshPose::Multiply(GpuMeshPose::Multiply(place, turn), GpuMeshPose::Mat34::Translation(-MIDDLE[0], -MIDDLE[1], -MIDDLE[2])));
}

}
