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
 * Moving parts of the building models that the game's own state drives and not a clock alone: a turret on its lift, doors, missiles, the
 * carriage of a refinery's loader. Mesh units: 33.9411 are one cell side, x to cell east, y to cell north, z up. What moves, and how fast, is
 * what the 1999 animations show. Presentation only, no engine types; buildingrigs.h reads the state.
 */
namespace GpuMeshRigs
{

using GpuMeshPose::Mat34;

inline constexpr float ROOT2 = 1.4142135623730950488f;
inline constexpr float UPRIGHT = 0.86602540378443864676f;	// Screen pixels a mesh unit of height takes.
inline constexpr float TURN = 6.28318530717958647692f;
inline constexpr float TICK = 1.0f / 15.0f;					// Seconds.


struct RigInput
{
	// The laser turret's lift: its step between 0, lowered, and 54, ready (turretsinklogic.h); the gun's heading in 64ths of a turn
	// counter-clockwise from cell east, its pitch in 32nds, up positive, and its kick, 0 .. 1.
	float LiftStep = 54.0f;
	float GunHeading = 48.0f;
	float GunPitch = 0.0f;
	float GunKick = 0.0f;

	float SamDoors = 0.0f;				// 0 shut .. 1 open.
	float SamLoad[4] = { 1.0f, 1.0f, 1.0f, 1.0f };	// 0 the missile has left, 1 it lies behind its door.
	float SiloPicture = -1.0f;			// How far NAMISL_A has run, in its pictures; below 0 it does not.
	float Tank = 0.0f;					// How far a harvester's tank is inside the refinery, 0 .. 1.
};


inline float Ease(float way)
{
	way = std::clamp(way, 0.0f, 1.0f);
	return way * way * (3.0f - 2.0f * way);
}


inline float Turns(float seconds, float period)
{
	float const way = seconds / period;
	return TURN * (way - std::floor(way));
}


inline float Radians(float degrees)
{
	return degrees * (TURN / 360.0f);
}


// x, y, z: the edge a door hangs on, a unit vector.
inline Mat34 Turn_About(float x, float y, float z, float angle)
{
	float const c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
	return Mat34{ {
		t * x * x + c, t * x * y - s * z, t * x * z + s * y, 0.0f,
		t * x * y + s * z, t * y * y + c, t * y * z - s * x, 0.0f,
		t * x * z - s * y, t * y * z + s * x, t * z * z + c, 0.0f
	} };
}


/*
 * The laser turret. The doors slide apart over the first 20 steps, the lift comes up a pixel a step from 10 to 40, first straight and then
 * along the lean of the pylon, and the gun levels and runs its barrel out over the rest. The ring is ahead of the barrel.
 */
inline constexpr float LIFT_FLOOR[4] = { 0.0f, 0.0f, 1.0f, 1.2f };	// What of it is lower than this is under the ground (GpuMeshInstance::Floor).

inline bool Pose_Lift(std::string_view node, RigInput const & rig, Mat34 & rot, float (&move)[3])
{
	float const step = std::clamp(rig.LiftStep, 0.0f, 54.0f);
	float const level = (step - 40.0f) / 14.0f;
	float const reach = Ease(1.25f * level);
	float const pitch = step < 54.0f ? 80.0f * (1.0f - Ease((level - 0.12f) / 0.88f)) : rig.GunPitch * (360.0f / 32.0f);

	if (node == "door_near" || node == "door_far") {
		float const q = std::min(step, 20.0f);
		float const open = (q < 3.0f ? q * q / 6.0f : (q < 16.0f ? q - 1.5f : 16.5f - (20.0f - q) * (20.0f - q) / 8.0f)) / 16.5f;
		move[1] = (node == "door_near" ? 3.7f : -4.15f) * ROOT2 * (1.0f - open);
	} else if (node == "lift") {
		float const down = std::clamp(40.0f - step, 0.0f, 30.0f);
		float const straight = std::clamp(down - 8.0f, 0.0f, 6.0f);
		float const lean = 0.30f * (std::min(down, 8.0f) + straight - straight * straight / 12.0f);
		move[0] = -0.13f * lean * ROOT2;
		move[1] = 0.87f * lean * ROOT2;
		move[2] = -down / UPRIGHT;
	} else if (node == "yoke") {
		rot = Mat34::RotZ(rig.GunHeading * TURN / 64.0f);
	} else if (node == "gun") {
		rot = Mat34::RotY(-Radians(pitch));
	} else if (node == "barrel") {
		move[0] = -5.2f * (1.0f - reach) - 0.68f * std::clamp(rig.GunKick, 0.0f, 1.0f);
	} else if (node == "ring") {
		move[0] = -11.4f * (1.0f - reach);
	} else if (node == "tail") {
		// The bellows between gun and yoke are pressed together as the gun stands up.
		float const wide = 1.0f - 0.55f * std::clamp((pitch - 25.0f) / 45.0f, 0.0f, 1.0f);
		for (int row = 0; row < 3; ++row) rot.M[row * 4] *= wide;
	} else {
		return false;
	}
	return true;
}


/*
 * MWAR_D has 12 pictures: in the first five steps the bay door swings up on its upper edge until it lies flat, in the other six it slides
 * into the roof. open: how much of the way is done, 0 .. 1. A picture stands for the middle of its share.
 */
inline void Bay_Door(float open, float & swing, float & retract)
{
	float const picture = std::clamp(12.0f * open - 0.5f, 0.0f, 11.0f);
	swing = std::min(picture / 5.0f, 1.0f);
	retract = std::max((picture - 5.0f) / 6.0f, 0.0f);
}


// The missiles light the bay in the sixth picture alone.
inline float Silo_Flash(float picture)
{
	return picture < 0.0f ? 0.0f : std::clamp(2.0f - 2.0f * std::fabs(picture - 5.5f), 0.0f, 1.0f);
}


/*
 * The four boxes of the SAM site. 1999 shows no doors: how they go is the study's, when is this. They open for a target and stay open for a
 * moment after a shot, each shot takes one missile, and the next is pushed in as the launcher finishes reloading.
 */
struct SamBattery
{
	static constexpr float OPENS = 16.0f / 30.0f;		// Seconds.
	static constexpr float SHUTS = 20.0f / 30.0f;
	static constexpr float LINGERS = 1.5f;
	static constexpr float RELOADS = 0.4f;

	float Way = 0.0f;
	float Load[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	float Since = LINGERS;		// Seconds since the last shot.
	int Next = 0;

	// seconds since the last picture; rearm: until it can fire again; fired: a missile has left since then.
	void Step(float seconds, bool aims, bool fired, float rearm)
	{
		if (seconds > 0.5f || seconds < 0.0f) {
			// It was out of view: whatever moved has come to its place.
			*this = SamBattery{};
			Way = aims ? 1.0f : 0.0f;
			seconds = 0.0f;
		}
		Since = std::min(Since + seconds, LINGERS);
		if (fired) {
			static constexpr int ORDER[] = { 1, 2, 0, 3 };
			Load[ORDER[Next]] = 0.0f;
			Next = (Next + 1) % 4;
			Since = 0.0f;
			Way = 1.0f;
		} else if (rearm <= RELOADS) {
			for (float & load : Load) load = std::min(load + seconds / RELOADS, 1.0f);
		}
		bool const open = aims || Since < LINGERS;
		Way = std::clamp(Way + (open ? seconds / OPENS : -seconds / SHUTS), 0.0f, 1.0f);
	}

	void Read(RigInput & rig) const
	{
		rig.SamDoors = Ease(Way);
		for (int i = 0; i < 4; ++i) rig.SamLoad[i] = Ease(Load[i]);
	}
};


// The doors of the missile silo over the pictures of NAMISL_A, degrees, and how far its missiles rise with the picture of the shot.
inline float Silo_Doors(float picture)
{
	static constexpr float ANGLES[] = { 0.0f, 24.0f, 48.0f, 68.0f, 78.0f, 84.0f, 78.0f, 68.0f, 48.0f, 24.0f, 0.0f };
	float const at = std::clamp(picture - 0.5f, 0.0f, 10.0f);
	int const i = std::min(int(at), 9);
	return std::lerp(ANGLES[i], ANGLES[i + 1], at - float(i));
}


inline float Silo_Missiles(float picture)
{
	float const off = std::fabs(picture - 5.5f);
	return off < 1.0f ? std::lerp(3.25f, 1.17f, off) : 1.17f * std::max(2.0f - off, 0.0f);
}


/*
 * How a part of a building stands: its own turn and how far it is moved from its place. seconds: the building's clock, which stands while it
 * has no power (turns: whether it runs at all). False for a part that is not one of these; then neither is touched.
 */
inline bool Pose_Part(std::string_view id, std::string_view node, RigInput const & rig, float open, float seconds, bool turns, Mat34 & rot, float (&move)[3])
{
	if (id == "NALASR") {
		return Pose_Lift(node, rig, rot, move);
	}
	if (id == "MWAR") {
		if (node == "door") {
			float swing, retract;
			Bay_Door(open, swing, retract);
			rot = Mat34::RotY(-Radians(88.0f * swing));
			move[0] = -24.0f * retract;
			move[2] = 1.6f * swing;
			return true;
		}
		if (node == "fan_front" || node == "fan_rear") {
			// The five pictures of MWAR_A bring one of the five blades to the place of the next.
			if (turns) rot = Mat34::RotZ(-Turns(seconds, 50.0f * TICK));
			return true;
		}
		return false;
	}
	if (id == "NAMISL") {
		if (node.starts_with("door_")) {
			float const angle = rig.SiloPicture < 0.0f ? 0.0f : Radians(Silo_Doors(rig.SiloPicture));
			float const side = node == "door_bl" ? 0.0f : (node == "door_f" ? 0.8660254f : -0.8660254f);
			float const along = node == "door_bl" ? -1.0f : 0.5f;
			rot = Turn_About(side, along, 0.0f, angle);
			return true;
		}
		if (node.starts_with("missile")) {
			if (rig.SiloPicture >= 0.0f) move[2] = Silo_Missiles(rig.SiloPicture);
			return true;
		}
		return false;
	}
	if (id == "NASAM") {
		if (node.size() == 6 && node.starts_with("door_")) {
			// The first and the third hang on a slanted side of their opening, the others on its upper edge.
			if (node[5] == '1') rot = Turn_About(0.51815f, -0.64969f, -0.55626f, 1.850049f * rig.SamDoors);
			else if (node[5] == '3') rot = Turn_About(0.52245f, -0.64223f, -0.56088f, 1.850049f * rig.SamDoors);
			else rot = Mat34::RotY(-2.373648f * rig.SamDoors);
			return true;
		}
		if (node.size() == 9 && node.starts_with("missile_") && node[8] >= '1' && node[8] <= '4') {
			// It lies back while its door is shut; a new one is pushed through from behind.
			move[0] = 2.0f * rig.SamDoors - 7.0f * (1.0f - rig.SamLoad[node[8] - '1']);
			return true;
		}
		return false;
	}
	if (id == "GAREFN") {
		// The carriage goes to meet the tank and grips it, then the tank takes it along (vehicle3d.cpp, Draw_Tank: the same way).
		float const meet = Ease(rig.Tank / 0.15f);
		if (node == "carriage") {
			move[0] = -4.47f * meet - 22.63f * rig.Tank;
			return true;
		}
		if (node == "grip_l" || node == "grip_r") {
			move[1] = (node == "grip_l" ? 2.15f : -2.15f) * meet;
			return true;
		}
		return false;
	}
	if (id == "GAHPAD") {
		if (node != "cloth") return false;
		// The wind sock on its mast. The wind needs no power.
		float const way = Turns(seconds, 160.0f / 30.0f);
		rot = Mat34::RotZ(Radians(6.7f * std::sin(way) - 2.3f * std::sin(3.0f * way) + 2.4f * std::sin(5.0f * way)));
		return true;
	}
	return false;
}


/*
 * Which part of the model moves as one of the game's animations does: that one is not drawn over a model that has the part. Null for any
 * other. layer: the animation's name, upper case.
 */
inline char const * Part_Of_Layer(std::string_view id, std::string_view layer)
{
	if (id == "NAMISL" && (layer == "NAMISL_A" || layer == "NAMISL_AD")) return "door_f";
	if (id == "GADROP" && layer == "GADROP_A") return "dish";
	return nullptr;
}


/*
 * The stairs in front of the Hand of Nod, which come up out of the ground: u to the right of their middle line and t along it, out of the
 * building, in the units the model was drawn in (ROOT2 mesh units each).
 */
namespace Stairs
{
	inline constexpr float CROWN = 13.35f;		// Where the uppermost step is on the ground.
	inline constexpr float SLOPE = 1.12f / 2.40f;
	inline constexpr float HALF_STEP = 0.34f;	// The middle line of the steps lies this much under their edges.

	// Mesh units.
	inline void Place(float t, float & x, float & y)
	{
		x = (25.55f + 0.5547f * t) * ROOT2;
		y = (-17.2f - 0.83205f * t) * ROOT2;
	}

	// How far under the ground the steps are there, mesh units.
	inline float Depth(float t)
	{
		return std::max((CROWN - t) * SLOPE + HALF_STEP, 0.0f) * ROOT2;
	}

	/*
	 * A soldier who comes out appears in the open cell before the door and walks a cell south. He is drawn on the stairs instead, from
	 * inside the shaft up to its edge, and then comes back to where he is.
	 */
	inline constexpr float DOOR_X = 36.77f;		// Where he appears, mesh units.
	inline constexpr float DOOR_Y = -19.80f;
	inline constexpr float FIRST = -6.0f;		// Where he is drawn then, along the stairs,
	inline constexpr float PACE = 0.95f;		// and how much farther with each mesh unit he walks.
	inline constexpr float LEAVES = 14.0f;		// From here on he comes back to his own way,
	inline constexpr float BACK = 32.0f;		// and here he is there.

	struct Step
	{
		float X = 0.0f, Y = 0.0f;	// From his own place, mesh units.
		float Down = 0.0f;			// Under the ground, mesh units.
		float Turn = 0.0f;			// From the way south, radians counter-clockwise.
	};

	// x, y: his own place. late: 0, or up to 1 for one who has not got on and is brought back all the same.
	inline Step Climb(float x, float y, float late)
	{
		auto const at = [late](float px, float py) {
			float const walked = DOOR_Y - py;
			float const t = FIRST + PACE * std::max(walked, 0.0f);
			float const own = std::max(Ease((walked - LEAVES) / (BACK - LEAVES)), Ease(late));
			Step step;
			Place(t, step.X, step.Y);
			step.X = (step.X - px) * (1.0f - own);
			step.Y = (step.Y - py) * (1.0f - own);
			step.Down = Depth(t) * (1.0f - own);
			return step;
		};
		Step step = at(x, y);
		Step const next = at(x, y - 0.5f);
		step.Turn = std::remainder(std::atan2(next.Y - 0.5f - step.Y, next.X - step.X) + 0.25f * TURN, TURN);
		return step;
	}
}

}	// namespace GpuMeshRigs
