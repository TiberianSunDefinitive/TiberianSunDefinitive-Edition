/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshpose.h"

#include <algorithm>
#include <cmath>
#include <string_view>

/*
 * The Construction Yard's crane at work, once for every building that is placed (BANIM_PRODUCTION, GACNST_D in 1999): a crate comes out
 * of the bay, the grab sets it down on the pad, it opens, its steel goes, and the grab takes the empty crate back.
 *
 * The motion is that of the study work/concepts/structure_motion/production/yard.py, ending B (--pullback), in its frames: the bay lights
 * up in frame 13 and the crane is at rest again in frame 129. All of it is rigid parts on the yard's own axes, in mesh units. The crane's
 * parts are nodes of the yard's bodies, the crate and the steel those of GACNST_CRATE.TSM.
 */
namespace YardCrane
{

inline constexpr char const * CRATE_FILE = "GACNST_CRATE.TSM";

inline constexpr float FIRST = 13.0f, LAST = 129.0f;			// Frames of the study.
inline constexpr float CRATE_FROM = 21.0f, CRATE_TO = 128.0f;	// In view so long; before and after it stands behind the wall of the bay.
inline constexpr float STEEL_TO = 94.0f;

inline constexpr float BOOM[3] = { 18.668f, -30.547f, 9.93f };	// Where the boom turns, and from there to the sheave.
inline constexpr float ARM[3] = { -34.931f, -1.697f, 15.473f };
inline constexpr float SILL = 0.98149546f;						// Top of the pad.
inline constexpr float ON_PAD = SILL + 0.012f;
inline constexpr float PAD_FLOOR[4] = { 0.0f, 0.0f, 1.0f, -0.97f };	// The steel goes down into the pad: what of it is under the slab is not drawn (GpuMeshInstance::Floor).
inline constexpr float HOOK = 22.30f;							// From the crate's ground to the sheave that holds it.
inline constexpr float PARK[3] = { 3.0f, -4.68f, 1.12f };		// Where a crate comes from.
inline constexpr float FALLS_TOP = -2.44f, FALLS_LOW = -7.36f;	// The ropes, below the sheave.

struct Point { float X, Y, Z; };

inline float Ease(float a, float b, float t)
{
	float const u = std::clamp((t - a) / (b - a), 0.0f, 1.0f);
	return u * u * (3.0f - 2.0f * u);
}

struct Key { float At, Value; };

template<int N> float Track(float t, Key const (&keys)[N])
{
	for (int i = 1; i < N; ++i) {
		if (t <= keys[i].At) return std::lerp(keys[i - 1].Value, keys[i].Value, Ease(keys[i - 1].At, keys[i].At, t));
	}
	return keys[N - 1].Value;
}

// The sheave where the boom reaches so far (Y) and so high (Z), and how the boom stands for it.
inline Point Sheave(float y, float z, GpuMeshPose::Mat34 * boom = nullptr)
{
	float const length = std::sqrt(ARM[0] * ARM[0] + ARM[1] * ARM[1] + ARM[2] * ARM[2]);
	float const dy = y - BOOM[1], dz = z - BOOM[2];
	float const x = BOOM[0] - std::sqrt(std::max(length * length - dy * dy - dz * dz, 0.0f));
	if (boom != nullptr) {
		float const pitch = std::asin(dz / length) - std::asin(ARM[2] / length);
		*boom = GpuMeshPose::Multiply(GpuMeshPose::Multiply(GpuMeshPose::Mat34::RotZ(std::atan2(-dy, BOOM[0] - x)), GpuMeshPose::Mat34::RotY(pitch)),
			GpuMeshPose::Mat34::RotZ(-std::atan2(-ARM[1], -ARM[0])));
	}
	return { x, y, z };
}

struct Pose
{
	GpuMeshPose::Mat34 Boom = GpuMeshPose::Mat34::Identity();
	float Wind = 0.0f;			// How far the ropes are taken up.
	float Jaws = 0.0f;			// How far each hook is open (rad).
	Point Crate = {};
	float Side[2] = {};			// How far the left and the right half of the crate are folded down (rad).
	float Lap = 0.0f;			// The lap over the crate's end seam, back from its place.
	Point Steel = {};
	bool CrateShown = false, SteelShown = false;
};

// share: how much of the picture's run is over, 0 .. 1.
inline Pose At(float share)
{
	float const f = std::lerp(FIRST, LAST, std::clamp(share, 0.0f, 1.0f));
	float const rest_y = BOOM[1] + ARM[1], rest_z = BOOM[2] + ARM[2];
	Point const pickup = Sheave(-19.12f, 21.48f), landing = Sheave(-35.1f, 21.48f);

	Pose out;
	float const y = f <= 103.0f
		? Track(f, { { 13, rest_y }, { 32, pickup.Y }, { 36, pickup.Y }, { 45, landing.Y } })
		: Track(f, { { 103, landing.Y }, { 113, pickup.Y }, { 115, pickup.Y }, { 129, rest_y } });
	float z = f <= 103.0f
		? Track(f, { { 13, rest_z }, { 19.8f, 21.97f }, { 29, 21.48f }, { 36, 21.48f }, { 39.5f, 22.05f }, { 45, landing.Z } })
		: Track(f, { { 103, landing.Z }, { 109, 22.05f }, { 113, 21.48f }, { 122.8f, 21.96f }, { 129, rest_z } });
	float const rise = Ease(47, 53, f) - Ease(92, 99, f);
	z += 6.12f * rise;
	Point const tip = Sheave(y, z, &out.Boom);

	float const floor = HOOK + ON_PAD, lift = HOOK + PARK[2];
	float height = f <= 103.0f
		? Track(f, { { 13, rest_z }, { 21, 24.95f }, { 32, 24.52f }, { 35, lift }, { 36, lift }, { 39.5f, HOOK + 2.30f }, { 45, floor } })
		: Track(f, { { 103, floor }, { 109, HOOK + 2.30f }, { 113, lift }, { 115, lift }, { 119, 24.8f }, { 122, 24.93f }, { 129, rest_z } });
	height += 8.07f * rise;
	out.Wind = std::max(height - z, 0.0f);

	out.Jaws = (f <= 92.0f
		? Track(f, { { 13, 0 }, { 26, 18 }, { 34, 18 }, { 36, 0 }, { 45, 0 }, { 47, 20 }, { 52, 41 } })
		: Track(f, { { 92, 41 }, { 99, 20 }, { 103, 0 }, { 113, 0 }, { 115, 18 }, { 121, 18 }, { 129, 0 } })) * GpuMeshPose::PI_F / 180.0f;

	// Round the right side of the bay's mouth, in front of the crates that are stacked there.
	auto const from_bay = [&](float u) {
		return Point { PARK[0] + (pickup.X - PARK[0]) * Ease(0.0f, 0.46f, u),
			PARK[1] - 3.10f * Ease(0.0f, 0.27f, u) + (pickup.Y - PARK[1] + 3.10f) * Ease(0.46f, 1.0f, u), PARK[2] };
	};
	Point const down = { landing.X, landing.Y, ON_PAD };
	if (f < 36.0f) out.Crate = from_bay((f - 21.0f) / 14.0f);
	else if (f <= 45.0f || (f >= 103.0f && f <= 113.0f)) out.Crate = { tip.X, tip.Y, height - HOOK };
	else if (f > 113.0f) out.Crate = from_bay((128.0f - f) / 13.0f);
	else out.Crate = down;

	// The left half closes a little after the right one; both leave a gap until the steel is past them.
	float const open = Ease(53, 63, f), gap_l = 11.0f / 90.0f, gap_r = 10.0f / 90.0f;
	out.Side[0] = 0.5f * GpuMeshPose::PI_F * open * Track(f, { { 75, 1 }, { 84, gap_l }, { 87, gap_l }, { 92, 0 } });
	out.Side[1] = 0.5f * GpuMeshPose::PI_F * open * Track(f, { { 74, 1 }, { 84, gap_r }, { 87, gap_r }, { 92, 0 } });
	out.Lap = 1.55f * (1.0f - Ease(79, 84, f));

	out.Steel = f > 84.0f ? Point { down.X, down.Y, down.Z - 8.27f * Ease(84, 94, f) } : out.Crate;
	out.CrateShown = f > CRATE_FROM && f < CRATE_TO;
	out.SteelShown = out.CrateShown && f < STEEL_TO;
	return out;
}

// A node's turn and move from its place at rest; false for a part that stands still.
inline bool Pose_Part(Pose const & pose, std::string_view name, GpuMeshPose::Mat34 & rot, float (&move)[3])
{
	auto const to = [&](Point const & at) {
		move[0] = at.X;
		move[1] = at.Y;
		move[2] = at.Z;
	};
	if (name == "boom") {
		rot = pose.Boom;
	} else if (name == "claw") {
		// It hangs plumb: the boom's turn undone.
		for (int r = 0; r < 3; ++r) {
			for (int c = 0; c < 3; ++c) rot.M[r * 4 + c] = pose.Boom.M[c * 4 + r];
		}
	} else if (name == "falls") {
		rot.M[10] = 1.0f - pose.Wind / (FALLS_TOP - FALLS_LOW);
	} else if (name == "block") {
		move[2] = pose.Wind;
	} else if (name == "jaw_r" || name == "jaw_l") {
		rot = GpuMeshPose::Mat34::RotY(name == "jaw_r" ? -pose.Jaws : pose.Jaws);
	} else if (name == "crate") {
		to(pose.Crate);
	} else if (name == "side_l") {
		rot = GpuMeshPose::Mat34::RotY(-pose.Side[0]);
	} else if (name == "side_r") {
		rot = GpuMeshPose::Mat34::RotY(pose.Side[1]);
	} else if (name == "lap") {
		move[0] = pose.Lap;
	} else if (name == "steel") {
		to(pose.Steel);
	} else {
		return false;
	}
	return true;
}

}	// namespace YardCrane
