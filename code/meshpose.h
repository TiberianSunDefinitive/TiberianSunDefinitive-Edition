/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

/*
 * Pure kinematics, isometric projection, and depth-lift arithmetic for real-time 3D vehicles
 * and bipedal walkers (Titan, Wolverine, Juggernaut). Presentation-only, no engine or bgfx types, unit-tested.
 */
namespace GpuMeshPose {

inline constexpr float PI_F = 3.14159265358979323846f;
inline constexpr float SIN_60 = 0.86602540378443864676f;
inline constexpr float COS_60 = 0.5f;
inline constexpr float INV_SQRT2 = 0.70710678118654752440f;
// Exact match to voxdrsys.cpp Prepare_Gpu_Section: (4/3) * up.Y where up.Y = sin(60 deg).
inline constexpr float LIFT_PER_WORLD_Z = (4.0f / 3.0f) * SIN_60;

// Row-major 3x4 affine transform (matches Matrix3D layout: p' = R*p + t).
struct Mat34
{
	float M[12];	// Row 0: [0..3], Row 1: [4..7], Row 2: [8..11].

	static Mat34 Identity(void)
	{
		Mat34 r = { { 1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, 0 } };
		return r;
	}

	static Mat34 Translation(float x, float y, float z)
	{
		Mat34 r = Identity();
		r.M[3] = x;
		r.M[7] = y;
		r.M[11] = z;
		return r;
	}

	static Mat34 RotX(float rad)
	{
		float const c = std::cos(rad);
		float const s = std::sin(rad);
		Mat34 r = { { 1, 0, 0, 0,  0, c, -s, 0,  0, s, c, 0 } };
		return r;
	}

	static Mat34 RotY(float rad)
	{
		float const c = std::cos(rad);
		float const s = std::sin(rad);
		Mat34 r = { { c, 0, s, 0,  0, 1, 0, 0,  -s, 0, c, 0 } };
		return r;
	}

	static Mat34 RotZ(float rad)
	{
		float const c = std::cos(rad);
		float const s = std::sin(rad);
		Mat34 r = { { c, -s, 0, 0,  s, c, 0, 0,  0, 0, 1, 0 } };
		return r;
	}

	void Transform_Point(float x, float y, float z, float & ox, float & oy, float & oz) const
	{
		ox = M[0] * x + M[1] * y + M[2] * z + M[3];
		oy = M[4] * x + M[5] * y + M[6] * z + M[7];
		oz = M[8] * x + M[9] * y + M[10] * z + M[11];
	}

	void Rotate_Vec(float x, float y, float z, float & ox, float & oy, float & oz) const
	{
		ox = M[0] * x + M[1] * y + M[2] * z;
		oy = M[4] * x + M[5] * y + M[6] * z;
		oz = M[8] * x + M[9] * y + M[10] * z;
	}
};

inline Mat34 Multiply(Mat34 const & a, Mat34 const & b)
{
	Mat34 r;
	for (int row = 0; row < 3; ++row) {
		float const a0 = a.M[row * 4 + 0];
		float const a1 = a.M[row * 4 + 1];
		float const a2 = a.M[row * 4 + 2];
		float const a3 = a.M[row * 4 + 3];
		r.M[row * 4 + 0] = a0 * b.M[0] + a1 * b.M[4] + a2 * b.M[8];
		r.M[row * 4 + 1] = a0 * b.M[1] + a1 * b.M[5] + a2 * b.M[9];
		r.M[row * 4 + 2] = a0 * b.M[2] + a1 * b.M[6] + a2 * b.M[10];
		r.M[row * 4 + 3] = a0 * b.M[3] + a1 * b.M[7] + a2 * b.M[11] + a3;
	}
	return r;
}

// Exact match to voxel.cpp Init_Voxel_Matrices: Rotate_X(-60 deg) * Rotate_Z(-45 deg).
inline Mat34 Isometric_View(void)
{
	return Multiply(Mat34::RotX(-PI_F / 3.0f), Mat34::RotZ(-PI_F / 4.0f));
}

// Pose inputs of every walker rig (RigKind).
struct TitanPoseInput
{
	float BodyYawRad = 0.0f;		// 16-bit smooth facing in As_Radian32 convention (0 = +X).
	float TurretRelRad = 0.0f;		// SecondaryFacing - BodyYaw + idle turret offset.
	float BarrelPitchRad = 0.0f;	// Positive pitches barrel upward.
	float Recoil = 0.0f;			// How far the barrel has run back, 0..1 of TITAN_RECOIL.
	float Kick = 0.0f;				// How far the shot has tipped the hull, 0..1 of TITAN_KICK.
	float WalkPhase = 0.0f;			// Periodic stride phase in [0, 1).
	float WalkWeight = 0.0f;		// 0 = standing idle, 1 = full stride.
	float BodyPitchRad = 0.0f;		// Slope or idle pitch.
	float BodyRollRad = 0.0f;		// Lean or idle roll.
	float IdleLiftPx = 0.0f;		// Vertical lift in world units.
	float StridePx = 20.0f;			// Ground distance of one full cycle (both steps), world units.
	int GaitStyle = 0;				// Index into GAITS (GaitStyleId); out of range = Classic.
	float SoleToe = 10.1f;			// Sole reach ahead of the ankle pivot on a TITAN_LEG_PX leg, scaled with the model's own.
	float SoleHeel = 4.42f;			// Sole reach behind the ankle pivot, likewise.
	bool HasRootMatrix = false;		// RIG_VEHICLE: use RootMatrix directly (exact Locomotion Draw_Matrix).
	Mat34 RootMatrix = Mat34::Identity();

	// Not the Titan's.
	float SpinRad = 0.0f;			// How far the Wolverine's barrel clusters have turned.
	float Flash = 0.0f;				// Size of its muzzle flames, 0 = none.
	float FlashTurnRad = 0.0f;		// Their turn about the barrel.
	float Shake = 0.0f;				// The guns' tremble while they fire, -1..1 of WOLVERINE_SHAKE (Fire_Shake).
	float Crouch = 0.0f;			// Hips lowered over planted feet, share of the leg, standing or walking (leapfx.h).
};

enum GaitStyleId : int
{
	GAIT_CLASSIC = 0,
	GAIT_HEAVY = 1,
	GAIT_STALKER = 2,
	GAIT_MARCH = 3,
	GAIT_V2HEAVY = 4,
	GAIT_TITAN_COUNT = 5,		// The styles above are the Titan's to choose from; each other rig walks its own.
	GAIT_WOLVERINE = 5,
	GAIT_JUGGERNAUT = 6,
	GAIT_COUNT = 7
};

/*
 * One walking style. Shared phase convention: the left foot strikes (furthest forward) at phase 0
 * and the right foot at 0.5, which is where frames 0 and 7.5 of the 1999 sprite have them.
 * Lengths are for a leg GAIT_LEG_PX high from ankle to hip and scale with the model's own leg.
 */
struct GaitStyleDesc
{
	char const * Name;
	float Duty;			// Share of the cycle a foot is planted, > 0.5.
	float Lift;			// Peak sole clearance in swing.
	float LiftPeak;		// Swing time (0..1) of that peak.
	float Crisp;		// 0 = foot is set down softly, 1 = accelerates into the plant.
	float ToeOff;		// Toe-down pitch after the heel leaves, radians.
	float ToeUp;		// Toe-up pitch before the plant, radians.
	float Crouch;		// Constant pelvis drop.
	float Bob;			// Pelvis drop centred on each strike.
	float Settle;		// Pelvis drop following each strike, with a small rebound.
	float Sway;			// Pelvis shift over the stance foot.
	float Roll;			// Pelvis lean toward the stance foot, radians.
	float Surge;		// Pelvis fore-aft shift, twice a cycle.
	float Lean;			// Constant forward pelvis pitch, radians.
	float Twist;		// Pelvis yaw following the leading leg, radians.
	float TorsoRock;	// Fore-aft torso rock, twice a cycle, radians.
	float Counter;		// Share of the pelvis rotation the torso takes back out.
	float Stride;		// Longest ground distance of a cycle walked without a deep squat; faster machines step quicker.
	float Drop;			// Pelvis fall onto the planted leg and back, one smooth wave per step.
	float Low;			// Phase after each strike at which that wave is lowest.
	float RollLead;		// How far the roll runs ahead of the sway, share of a cycle.
	float Dip;			// Nose-down pitch of the pelvis at each strike and as much nose-up between them, radians.
	float Carry;		// Share of Counter the torso gives up in roll and dip, so the upper body leans with the hips.
	float Lag;			// How late the torso follows the pelvis, share of a cycle.
	float Give;			// How far the torso rides up on the waist between the strikes; it is down on it when the thighs are highest.
	float Steady;		// Share of the body's nod, roll and turn the gun's mount takes back out, so the gun keeps its aim in the world.
	float Push;			// Heel rise at the end of the stance, the foot rolling over its planted toe, radians. 0 = the foot leaves flat.
	float PushStart;	// Phase after the strike at which that heel starts to rise.
	float Trail;		// How far the feet are carried behind the hips, so the machine pushes off instead of reaching out.
	float Zig;			// Third harmonic of the Drop wave: 0 = a cosine, 1/9 = nearly the film's straight fall and rise with a hard turn.
	float Slap;			// Toe-up pitch at the strike, radians: the heel lands first and the toe comes down over SLAP_TIME.
	float Ride;			// How far the torso is carried above its seat on the waist while walking, so the gun turns clear of the bent knees.
	float FeetOn = 0.0f;	// Feet carried ahead of the model's own stance, standing and walking.
	float HullBack = 0.0f;	// Upper body set back on the waist.
	float Wide = 0.0f;		// Each foot set this much further out.
	float Sit = 0.0f;		// Constant pelvis drop, standing and walking.
};

inline constexpr float GAIT_LEG_PX = 14.0f;
inline constexpr float SLAP_TIME = 0.05f;			// Share of the cycle the toe takes to come down.

/*
 * Lengths taken from the Titan itself, for a leg TITAN_LEG_PX high from ankle to hip; like the gait's they scale with the model's leg.
 * The gun's recoil and the hull's answer are those of Westwood's film (MECHATAK).
 */
inline constexpr float TITAN_LEG_PX = 12.05f;
inline constexpr float TITAN_RECOIL = 6.8f;			// The barrel's run back into its housing.
inline constexpr float TITAN_KICK = 0.070f;			// Nose-up tip of the hull at a shot, radians.
inline constexpr float TITAN_KICK_BACK = 0.7f;		// How far the hull is pushed back on the waist at the same time.
inline constexpr float TITAN_KICK_GUN = 0.62f;		// Share of that tip the gun goes along with.
inline constexpr float TITAN_GUN_TAIL = 5.8f;		// How far the gun reaches back from its pivot; raising it lowers that end towards the knees.
inline constexpr float TITAN_TAIL_PITCH = 0.30f;	// Elevation up to which the torso makes room for that, radians.
inline constexpr float TITAN_TAIL_STAND = 0.30f;	// Share of that room a standing machine needs.
inline constexpr float TITAN_RIDE_WEIGHT = 0.35f;	// WalkWeight at which the torso is all the way up; the first short steps already lift the knees.
// How far the gun's mount turns against the turret to hold the aim: freely up to Free, never beyond Most, radians.
struct MountRange
{
	float Free;
	float Most;
};
inline constexpr MountRange MOUNT_PITCH = { 0.080f, 0.140f };
inline constexpr MountRange MOUNT_YAW = { 0.025f, 0.050f };
inline constexpr MountRange MOUNT_ROLL = { 0.070f, 0.100f };
inline constexpr float MOUNT_LATE = 0.012f;			// The mount answers the body this late, share of a cycle.

// The Wolverine's guns turn on the elbows and its upper arms on the shoulders, both freer than a cannon's mount.
inline constexpr MountRange ELBOW_PITCH = { 0.140f, 0.220f };
inline constexpr MountRange ELBOW_YAW = { 0.100f, 0.160f };
inline constexpr MountRange ELBOW_ROLL = { 0.140f, 0.220f };
inline constexpr MountRange SHOULDER_SWING = { 0.120f, 0.200f };
inline constexpr float WOLVERINE_SHAKE = 0.004f;		// Tremble of a firing gun about its elbow, radians.
inline constexpr float WOLVERINE_JOLT = 0.22f;			// How far its barrels are pushed back with each tremble, for a TITAN_LEG_PX leg.
inline constexpr double SHAKE_PERIOD_MS = 62.0;
inline constexpr float SPIN_FULL = 21.0f;				// Turn of a firing barrel cluster, radians a second.
inline constexpr float SPIN_STILL = 0.25f;				// Slower than this it has stopped.
inline constexpr double SPIN_UP_MS = 80.0;				// Time constants of its run up and its run down.
inline constexpr double SPIN_DOWN_MS = 420.0;

/*
 * Heavy walks Westwood's film stride, about three quarters of the machine's height. It gets there by pushing off a rolling foot behind it:
 * reaching out in front instead would drive the strut behind the shin into the ground, and a thigh raised more than about 33 degrees puts
 * the knee plate into the waist bowl (into the lamp pod from about 50). The other three leave the foot flat and keep the 21.5 pixels of the
 * 1999 walk for the same reason.
 * V2Heavy is the Titan's later walk ("V2 heavy on v4"): long slow steps, a settle after each strike, sway and roll over the planted foot.
 * The Wolverine's and the Juggernaut's rows start from it. The Wolverine is lighter and quicker and swaggers as in Westwood's film (COUP): body and
 * hips roll as one, the guns stay level. The Juggernaut is the heaviest: longest on both feet, the gun house level, and it comes down after
 * every step. Its knees fold up behind it, so a foot that rolled off the toe or was lifted high would drive them into the hips.
 */
inline constexpr GaitStyleDesc GAITS[GAIT_COUNT] = {
	// Name     Duty   Lift  Peak   Crisp ToeOff ToeUp  Crouch Bob   Settle Sway  Roll    Surge Lean   Twist  Rock    Counter Stride
	//			Drop  Low    RollLead Dip   Carry  Lag    Give  Steady  Push   Start  Trail Zig    Slap   Ride
	{ "Classic", 0.58f, 1.8f, 0.45f, 0.4f, 0.28f, 0.00f, 0.0f, 1.2f, 0.0f, 0.0f, 0.000f, 0.0f, 0.00f, 0.00f, 0.000f, 0.80f, 21.5f,
				0.0f, 0.00f, 0.00f, 0.000f, 0.00f, 0.00f, 0.0f, 0.0f, 0.00f, 0.00f, 0.0f, 0.00f, 0.00f, 0.00f },
	{ "Heavy",   0.60f, 1.8f, 0.45f, 0.8f, 0.00f, 0.00f, 0.0f, 0.0f, 0.0f, 2.8f, 0.070f, 0.6f, 0.00f, 0.10f, 0.000f, 0.90f, 31.5f,
				4.1f, 0.24f, 0.17f, 0.050f, 0.95f, 0.03f, 0.5f, 1.0f, 0.55f, 0.14f, 5.9f, 0.06f, 0.15f, 1.55f },
	{ "Stalker", 0.60f, 1.2f, 0.50f, 0.0f, 0.18f, 0.10f, 1.4f, 0.1f, 0.0f, 0.3f, 0.000f, 0.0f, 0.08f, 0.08f, 0.000f, 1.00f, 22.0f,
				0.0f, 0.00f, 0.00f, 0.000f, 0.00f, 0.00f, 0.0f, 0.0f, 0.00f, 0.00f, 0.0f, 0.00f, 0.00f, 0.00f },
	{ "March",   0.54f, 2.6f, 0.52f, 1.0f, 0.16f, 0.10f, 0.2f, 0.8f, 0.0f, 0.4f, 0.015f, 0.0f, 0.00f, 0.00f, 0.045f, 0.85f, 21.5f,
				0.0f, 0.00f, 0.00f, 0.000f, 0.00f, 0.00f, 0.0f, 0.0f, 0.00f, 0.00f, 0.0f, 0.00f, 0.00f, 0.00f },
	{ "V2Heavy", 0.58f, 2.1f, 0.45f, 0.8f, 0.20f, 0.00f, 0.09f, 0.3f, 1.2f, 2.0f, 0.055f, 0.5f, 0.00f, 0.00f, 0.000f, 0.75f, 33.8f,
				0.0f, 0.00f, 0.00f, 0.000f, 0.00f, 0.00f, 0.0f, 1.0f, 0.28f, 0.20f, 1.8f, 0.00f, 0.00f, 1.60f, 0.0f, 2.5f, 0.0f, 0.0f },
	{ "Wolverine", 0.56f, 2.4f, 0.34f, 0.7f, 0.16f, 0.04f, 0.10f, 0.0f, 0.6f, 1.2f, 0.055f, 0.4f, 0.00f, 0.05f, 0.000f, 0.50f, 32.4f,
				1.8f, 0.05f, 0.03f, 0.030f, 0.90f, 0.02f, 0.4f, 1.0f, 0.55f, 0.16f, -0.8f, 0.08f, 0.00f, 0.40f, -2.6f, 0.0f, 0.0f, 0.0f },
	{ "Juggernaut", 0.62f, 1.7f, 0.45f, 0.9f, 0.10f, 0.00f, 0.10f, 0.3f, 2.1f, 2.0f, 0.055f, 0.4f, 0.00f, 0.00f, 0.000f, 0.65f, 35.0f,
				0.0f, 0.00f, 0.00f, 0.000f, 0.00f, 0.00f, 0.0f, 1.0f, 0.10f, 0.34f, 1.1f, 0.00f, 0.00f, 0.00f, 0.0f, 0.0f, 0.0f, 0.0f },
};

inline GaitStyleDesc const & Gait_Style(int style)
{
	return GAITS[(style >= 0 && style < GAIT_COUNT) ? style : 0];
}

// Node indices matching build_titan.py NODES order. 0 to 6, the hips and the legs, are the same in every rig.
enum TitanNode : int
{
	TN_PELVIS = 0,
	TN_THIGH_L = 1,
	TN_SHIN_L = 2,
	TN_FOOT_L = 3,
	TN_THIGH_R = 4,
	TN_SHIN_R = 5,
	TN_FOOT_R = 6,
	TN_TURRET = 7,
	TN_CRADLE = 8,
	TN_BARREL = 9,
	TN_COUNT = 10
};

enum WolverineNode : int
{
	WN_TORSO = 7,
	WN_ARM_L = 8,			// Upper arm, from the shoulder.
	WN_GUN_L = 9,			// Everything from the elbow on.
	WN_BARRELS_L = 10,
	WN_FLASH_L = 11,
	WN_ARM_R = 12,
	WN_GUN_R = 13,
	WN_BARRELS_R = 14,
	WN_FLASH_R = 15,
	WN_COUNT = 16
};

enum JuggernautNode : int
{
	JN_TURRET = 7,			// The gun house.
	JN_CRADLE = 8,			// The triple gun's mount.
	JN_BARREL_L = 9,
	JN_BARREL_M = 10,
	JN_BARREL_R = 11,
	JN_PYLON = 12,			// The folded rear support, on the pelvis or the gun house.
	JN_COUNT = 13,

	// Only a model that can deploy has these as well (meshdeploy.h). Walking, they ride with their parents.
	JN_PYLON_FOOT = 13,		// The support's rod and foot.
	JN_ELEV_SLEEVE = 14,	// The guns' elevating cylinders: the half on the house and the one on the mount.
	JN_ELEV_ROD = 15,
	JN_DEPLOY_COUNT = 16
};

inline constexpr int RIG_NODES_MAX = 16;

enum RigKind : int
{
	RIG_NONE = -1,
	RIG_TITAN = 0,
	RIG_WOLVERINE = 1,
	RIG_JUGGERNAUT = 2,
	RIG_COUNT = 3,				// The walkers above, the rigs of RIG_TABLE. The three below have their poses in meshvehicle.h.
	RIG_VEHICLE = 3,			// Any machine on a hull: its nodes have their parts by name.
	RIG_MAMMOTH = 4,			// The Mammoth Mk. II on its four legs.
	RIG_REAPER = 5,				// The Cyborg Reaper on its four.
	RIG_CORE_DEFENDER = 6,		// The Core Defender on its two (meshspecial.h).
	RIG_BUILDING = 7			// Real-time 3D building meshes (meshbuilding.h).
};

enum VehicleNodeRole : uint8_t
{
	VROLE_RIDE = 0,
	VROLE_TURRET = 1,
	VROLE_BARREL = 2
};

struct RigDesc
{
	char const * Name;
	int NodeCount;						// Of those that walk; Nodes and Parents name the Juggernaut's further ones too (JN_DEPLOY_COUNT).
	int Gait;							// The row it walks by; the Titan's is the player's choice.
	float SoleToe, SoleHeel;			// TitanPoseInput's, where the model's own soles are not measured (Measure_Sole).
	char const * Nodes[RIG_NODES_MAX];
	int Parents[RIG_NODES_MAX];
};

inline constexpr RigDesc RIG_TABLE[RIG_COUNT] = {
	{ "Titan", TN_COUNT, GAIT_V2HEAVY, 10.1f, 4.42f,
		{ "pelvis", "thigh_l", "shin_l", "foot_l", "thigh_r", "shin_r", "foot_r", "turret", "cannon_cradle", "barrel" },
		{ -1, 0, 1, 2, 0, 4, 5, 0, 7, 8 } },
	{ "Wolverine", WN_COUNT, GAIT_WOLVERINE, 5.2f, 2.9f,
		{ "pelvis", "thigh_l", "shin_l", "foot_l", "thigh_r", "shin_r", "foot_r", "torso", "arm_l", "gun_l", "barrels_l", "flash_l",
			"arm_r", "gun_r", "barrels_r", "flash_r" },
		{ -1, 0, 1, 2, 0, 4, 5, 0, 7, 8, 9, 9, 7, 12, 13, 13 } },
	{ "Juggernaut", JN_COUNT, GAIT_JUGGERNAUT, 6.3f, 2.9f,
		{ "pelvis", "thigh_l", "shin_l", "foot_l", "thigh_r", "shin_r", "foot_r", "turret", "cannon_cradle", "barrel_l", "barrel_m", "barrel_r", "pylon",
			"pylon_foot", "elev_sleeve", "elev_rod" },
		{ -1, 0, 1, 2, 0, 4, 5, 0, 7, 8, 8, 8, 0, 12, 7, 8 } },
};

// The Mammoth Mk. II: legs front left, front right, rear left, rear right, then what sits on the body.
enum MammothNode : int
{
	MN_BODY = 0,
	MN_LEGS = 1,			// Thigh, shin and foot of each leg in turn.
	MN_HEAD = 13,
	MN_RAIL_L = 14,
	MN_RAIL_R = 15,
	MN_COUNT = 16
};

inline constexpr char const * MAMMOTH_NODES[MN_COUNT] = { "body", "thigh_fl", "shin_fl", "foot_fl", "thigh_fr", "shin_fr", "foot_fr",
	"thigh_rl", "shin_rl", "foot_rl", "thigh_rr", "shin_rr", "foot_rr", "head", "rail_l", "rail_r" };
inline constexpr int MAMMOTH_PARENTS[MN_COUNT] = { -1, 0, 1, 2, 0, 4, 5, 0, 7, 8, 0, 10, 11, 0, 0, 0 };

// The Cyborg Reaper: what sits on the hip, then its legs front left, front right, rear left, rear right. The foot is one piece with the shin.
enum ReaperNode : int
{
	RN_HULL = 0,
	RN_TORSO = 1,
	RN_ARM_L = 2,			// Shoulder shield, arm and launcher.
	RN_ARM_R = 3,
	RN_LEGS = 4,			// Hip link, thigh and shin of each leg in turn.
	RN_COUNT = 16
};

inline constexpr char const * REAPER_NODES[RN_COUNT] = { "hull", "torso", "arm_l", "arm_r", "hip_fl", "thigh_fl", "shin_fl",
	"hip_fr", "thigh_fr", "shin_fr", "hip_rl", "thigh_rl", "shin_rl", "hip_rr", "thigh_rr", "shin_rr" };
inline constexpr int REAPER_PARENTS[RN_COUNT] = { -1, 0, 1, 1, 0, 4, 5, 0, 7, 8, 0, 10, 11, 0, 13, 14 };

// The Core Defender (tools/vehicle_3d/coredefender/rig.py): 13 articulated body nodes plus 3 fold-only nodes under hull.
enum CoreDefenderNode : int
{
	CDN_HULL = 0,
	CDN_TORSO = 1,
	CDN_BLADE = 2,
	CDN_UPPER_L = 3,
	CDN_FORE_L = 4,
	CDN_UPPER_R = 5,
	CDN_FORE_R = 6,
	CDN_THIGH_L = 7,
	CDN_SHIN_L = 8,
	CDN_FOOT_L = 9,
	CDN_THIGH_R = 10,
	CDN_SHIN_R = 11,
	CDN_FOOT_R = 12,
	CDN_GUN = 13,
	CDN_SHELL_L = 14,
	CDN_SHELL_R = 15,
	CDN_COUNT = 16
};

inline constexpr char const * CORE_DEFENDER_NODES[CDN_COUNT] = {
	"hull", "torso", "blade", "upper_l", "fore_l", "upper_r", "fore_r",
	"thigh_l", "shin_l", "foot_l", "thigh_r", "shin_r", "foot_r",
	"gun", "shell_l", "shell_r"
};
inline constexpr int CORE_DEFENDER_PARENTS[CDN_COUNT] = { -1, 0, 1, 1, 3, 1, 5, 0, 7, 8, 0, 10, 11, 0, 0, 0 };
inline constexpr char const * VEHICLE_ROOT = "hull";

inline char const * Rig_Name(RigKind rig)
{
	switch (rig) {
		case RIG_VEHICLE:
			return "vehicle";
		case RIG_MAMMOTH:
			return "Mammoth";
		case RIG_REAPER:
			return "Reaper";
		case RIG_CORE_DEFENDER:
			return "Core Defender";
		case RIG_BUILDING:
			return "building";
		default:
			return (rig >= 0 && rig < RIG_COUNT) ? RIG_TABLE[rig].Name : "none";
	}
}

// A two-legged walker, posed by Evaluate_Rig_Nodes.
inline bool Is_Walker(RigKind rig)
{
	return rig >= 0 && rig < RIG_COUNT;
}

// A model has just these nodes, each under its parent.
template<class NameAt, size_t COUNT>
inline bool Has_Nodes(int count, int const * parents, NameAt name, char const * const (&nodes)[COUNT], int const (&under)[COUNT])
{
	bool same = count == int(COUNT);
	for (int n = 0; same && n < count; ++n) {
		same = std::strcmp(name(n), nodes[n]) == 0 && parents[n] == under[n];
	}
	return same;
}

// The rig whose nodes these are, by number, name (name(n), a C string) and parent; RIG_NONE for any other model.
template<class NameAt>
inline RigKind Find_Rig(int count, int const * parents, NameAt name)
{
	for (int k = 0; k < RIG_VEHICLE; ++k) {
		RigDesc const & rig = RIG_TABLE[k];
		bool same = count == rig.NodeCount || (k == RIG_JUGGERNAUT && count == JN_DEPLOY_COUNT);
		for (int n = 0; same && n < count; ++n) {
			bool const on_house = k == RIG_JUGGERNAUT && n == JN_PYLON && parents[n] == JN_TURRET;
			same = std::strcmp(name(n), rig.Nodes[n]) == 0 && (parents[n] == rig.Parents[n] || on_house);
		}
		if (same) {
			return RigKind(k);
		}
	}
	if (Has_Nodes(count, parents, name, MAMMOTH_NODES, MAMMOTH_PARENTS)) {
		return RIG_MAMMOTH;
	}
	// Before the vehicles, whose root has the same name.
	if (Has_Nodes(count, parents, name, REAPER_NODES, REAPER_PARENTS)) {
		return RIG_REAPER;
	}
	if (Has_Nodes(count, parents, name, CORE_DEFENDER_NODES, CORE_DEFENDER_PARENTS)) {
		return RIG_CORE_DEFENDER;
	}
	if (count >= 1 && count <= RIG_NODES_MAX && parents[0] == -1 && std::strcmp(name(0), VEHICLE_ROOT) == 0) {
		return RIG_VEHICLE;
	}
	return RIG_NONE;
}

// The gait row a rig walks by; titan_style is the player's choice, which governs the Titan alone.
inline int Rig_Gait(RigKind rig, int titan_style)
{
	return (rig == RIG_WOLVERINE || rig == RIG_JUGGERNAUT) ? RIG_TABLE[rig].Gait : titan_style;
}

// The node is a muzzle flame: it glows, comes and goes, and casts no shadow.
inline bool Is_Flash_Node(RigKind rig, int node)
{
	return rig == RIG_WOLVERINE && (node == WN_FLASH_L || node == WN_FLASH_R);
}

inline float Smooth_Step(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

// Smooth hump: 0 up to a, 1 at b, 0 again from c on.
inline float Smooth_Bump(float t, float a, float b, float c)
{
	return (t < b) ? Smooth_Step((t - a) / (b - a)) : 1.0f - Smooth_Step((t - b) / (c - b));
}

// The value itself up to the range's free part, then ever slower towards its end.
inline float Soft_Limit(float v, MountRange const & range)
{
	float const over = std::fabs(v) - range.Free;
	if (over <= 0.0f) {
		return v;
	}
	float const spare = range.Most - range.Free;
	return std::copysign(range.Free + spare * (1.0f - std::exp(-over / spare)), v);
}

// How far the barrel has run back this long after a shot, 0..1: out at once, home at a nearly steady speed.
inline float Recoil_Curve(double ms)
{
	double const out = 65.0;
	double const home = 530.0;
	if (!(ms >= 0.0) || ms >= out + home) {
		return 0.0f;
	}
	if (ms < out) {
		return std::sin(float(ms / out) * 0.5f * PI_F);
	}
	float const t = float((ms - out) / home);
	return 1.0f - 0.5f * (t + Smooth_Step(t));
}

// How far the shot has tipped the hull, 0..1.
inline float Kick_Curve(double ms)
{
	return (ms >= 0.0 && ms < 750.0) ? Smooth_Bump(float(ms), 0.0f, 200.0f, 750.0f) : 0.0f;
}

/*
 * The flame a firing sprite of the Wolverine shows: SMECH's firing frames (FiringSyncDelay / 2) 0 and 2 have one, of two different
 * shapes; -1 = none.
 */
inline int Flash_Shape(int firing_frame)
{
	return (firing_frame == 0) ? 0 : ((firing_frame == 2) ? 1 : -1);
}

// Runs a barrel cluster on by ms: it takes speed quickly while firing and coasts down slowly after. Returns how far it turned, radians.
inline float Run_Spin(float & speed, bool firing, double ms)
{
	if (!(ms > 0.0)) {
		return 0.0f;
	}
	double const target = firing ? double(SPIN_FULL) : 0.0;
	double const tau = firing ? SPIN_UP_MS : SPIN_DOWN_MS;
	double const off = double(speed) - target;
	double const left = std::exp(-ms / tau);
	double const turned = (target * ms + off * tau * (1.0 - left)) / 1000.0;
	speed = float(target + off * left);
	if (!firing && speed < SPIN_STILL) {
		speed = 0.0f;
	}
	return float(turned);
}

// The guns' tremble this long after they opened fire, -1..1; it dies away in the same time after they stop.
inline float Fire_Shake(double ms_firing, double ms_since)
{
	if (!(ms_firing >= 0.0) || !(ms_since >= 0.0) || ms_since > 140.0) {
		return 0.0f;
	}
	float const env = Smooth_Step(float(ms_firing / 60.0)) * (1.0f - Smooth_Step(float(ms_since / 140.0)));
	return env * float(std::sin(2.0 * double(PI_F) * std::fmod(ms_firing + ms_since, SHAKE_PERIOD_MS) / SHAKE_PERIOD_MS));
}

inline Mat34 Rotation_Inverse(Mat34 const & m)
{
	Mat34 r = { { m.M[0], m.M[4], m.M[8], 0,  m.M[1], m.M[5], m.M[9], 0,  m.M[2], m.M[6], m.M[10], 0 } };
	return r;
}

// Where one foot is in its own cycle; s = 0 is the strike.
struct FootPath
{
	float X;		// Fore-aft offset from the standing ankle, in strides.
	float Lift;		// Sole clearance, 0..1 of the style's lift.
	float ToeOff;	// 0..1 of the style's toe-off pitch.
	float ToeUp;	// 0..1 of the style's toe-up pitch.
	float Push;		// 0..1 of the style's heel rise.
	float Slap;		// 0..1 of the style's toe-up pitch at the strike.
};

inline FootPath Evaluate_Foot_Path(GaitStyleDesc const & g, float s)
{
	s -= std::floor(s);
	FootPath f = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	// The heel is highest just after the toe leaves and the foot is level again well before it lands.
	f.Push = Smooth_Bump(s, g.PushStart, g.Duty + 0.10f * (1.0f - g.Duty), g.Duty + 0.70f * (1.0f - g.Duty));
	if (s < g.Duty) {
		// Planted: the sole moves back under the body by exactly the ground covered.
		f.X = 0.5f * g.Duty - s;
		f.Slap = 1.0f - Smooth_Step(s / SLAP_TIME);
		return f;
	}
	// Swing: a cubic that leaves and meets the ground at ground speed.
	float const span = 1.0f - g.Duty;
	float const u = (s - g.Duty) / span;
	float const u2 = u * u;
	float const u3 = u2 * u;
	f.X = g.Duty * (3.0f * u2 - 2.0f * u3 - 0.5f) - span * (2.0f * u3 - 3.0f * u2 + u);
	if (u < g.LiftPeak) {
		f.Lift = Smooth_Step(u / g.LiftPeak);
	} else {
		float const t = (u - g.LiftPeak) / (1.0f - g.LiftPeak);
		f.Lift = 1.0f - (g.Crisp * t * t + (1.0f - g.Crisp) * Smooth_Step(t));
	}
	f.ToeOff = Smooth_Bump(u, 0.0f, 0.24f, 0.72f);
	f.ToeUp = Smooth_Bump(u, 0.50f, 0.80f, 1.0f);
	f.Slap = Smooth_Step((u - 0.45f) / 0.45f);
	return f;
}

// The turn that takes direction a to b the short way, by no more than range allows.
inline Mat34 Swing_To(float const a[3], float const b[3], MountRange const & range)
{
	float n[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
	float const sine = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
	float const cosine = a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
	if (!(sine > 1.0e-6f)) {
		return Mat34::Identity();
	}
	float const angle = Soft_Limit(std::atan2(sine, cosine), range);
	float const c = std::cos(angle);
	float const s = std::sin(angle);
	float const t = 1.0f - c;
	float const x = n[0] / sine, y = n[1] / sine, z = n[2] / sine;
	Mat34 r = { { t * x * x + c, t * x * y - s * z, t * x * z + s * y, 0,  t * x * y + s * z, t * y * y + c, t * y * z - s * x, 0,
		t * x * z - s * y, t * y * z + s * x, t * z * z + c, 0 } };
	return r;
}

/*
 * How a gun turns on its mount to keep its aim: heading yaw and elevation pitch in the world, level across, whatever the attitude of the
 * body that carries it (its rotation in the world). It gives way softly at the end of its range.
 */
inline Mat34 Hold_Aim(Mat34 const & body, float yaw_rad, float pitch_rad, float steady, MountRange const & pitch_range, MountRange const & yaw_range,
	MountRange const & roll_range)
{
	Mat34 const aim = Multiply(Mat34::RotZ(yaw_rad), Mat34::RotY(-pitch_rad));
	Mat34 const need = Multiply(Rotation_Inverse(body), aim);
	float const pitch = std::remainder(std::atan2(-need.M[8], need.M[0]) + pitch_rad, 2.0f * PI_F);
	float const yaw = std::asin(std::clamp(need.M[4], -1.0f, 1.0f));
	float const roll = std::atan2(-need.M[6], need.M[5]);
	return Multiply(Mat34::RotY(Soft_Limit(steady * pitch, pitch_range) - pitch_rad),
		Multiply(Mat34::RotZ(Soft_Limit(steady * yaw, yaw_range)), Mat34::RotX(Soft_Limit(steady * roll, roll_range))));
}

// Which way a leg's knee points at rest: 1 forward (or straight), -1 backward.
inline float Knee_Side(float const * knee, float const * ankle)
{
	return (knee[2] * ankle[0] - knee[0] * ankle[2] < 0.0f) ? -1.0f : 1.0f;
}

// Longest hip to ankle distance a leg is solved to, short of a locked knee; the standing leg when that is straighter.
inline float Leg_Reach(float const * knee, float const * ankle)
{
	float const l1 = std::max(std::hypot(knee[0], knee[2]), 1.0e-3f);
	float const l2 = std::max(std::hypot(ankle[0], ankle[2]), 1.0e-3f);
	float const rest = std::hypot(knee[0] + ankle[0], knee[2] + ankle[2]);
	return std::max(0.985f * (l1 + l2), std::min(rest, 0.9999f * (l1 + l2)));
}

// Mean height from ankle to hip over the given one, the factor every length of the pose is scaled by.
inline float Titan_Leg_Scale(float const (*pivots)[3], float leg_px)
{
	float height = 0.0f;
	for (int i : { TN_SHIN_L, TN_FOOT_L, TN_SHIN_R, TN_FOOT_R }) {
		height += -0.5f * pivots[i][2];
	}
	return std::clamp(height / leg_px, 0.1f, 8.0f);
}

/*
 * The longest StridePx a style walks with on these legs: its natural stride, or less if the legs cannot plant it. A longer one is shortened in the pose, so a
 * caller that runs the phase by ground distance divides by no more than this, or the planted feet slide.
 */
inline float Stride_Limit(float const (*pivots)[3], GaitStyleDesc const & g)
{
	float const reach = std::min(Leg_Reach(pivots[TN_SHIN_L], pivots[TN_FOOT_L]), Leg_Reach(pivots[TN_SHIN_R], pivots[TN_FOOT_R]));
	float const natural = g.Stride * Titan_Leg_Scale(pivots, GAIT_LEG_PX);
	return std::min(natural, 0.90f * reach / (0.5f * g.Duty + 0.02f));
}

inline float Titan_Stride_Limit(float const (*pivots)[3], int style)
{
	return Stride_Limit(pivots, Gait_Style(style));
}

/*
 * The sole's reach ahead of and behind the ankle, from the vertices of a model's feet (Pos relative to its node, NodeIdx), as the pose
 * takes it: for a TITAN_LEG_PX leg. The Titan keeps its own.
 */
template<class Vertex>
inline void Measure_Sole(Vertex const * verts, size_t count, float const (*pivots)[3], float & toe, float & heel)
{
	float const size = Titan_Leg_Scale(pivots, TITAN_LEG_PX);
	float ahead = 0.0f;
	float behind = 0.0f;
	for (int foot : { int(TN_FOOT_L), int(TN_FOOT_R) }) {
		float lowest = 1.0e9f;
		for (size_t i = 0; i < count; ++i) {
			if (int(verts[i].NodeIdx) == foot) {
				lowest = std::min(lowest, verts[i].Pos[2]);
			}
		}
		for (size_t i = 0; i < count; ++i) {
			if (int(verts[i].NodeIdx) == foot && verts[i].Pos[2] < lowest + 0.35f * size) {
				ahead = std::max(ahead, verts[i].Pos[0]);
				behind = std::max(behind, -verts[i].Pos[0]);
			}
		}
	}
	if (ahead > 0.0f && behind > 0.0f) {
		toe = ahead / size;
		heel = behind / size;
	}
}

// The body's rhythm at a phase angle. Weight_Side is +1 with the weight on the left foot, -1 on the right; Step_Wave is +1 at the
// given phase after either strike and -1 half a step later.
inline float Weight_Side(GaitStyleDesc const & g, float at)
{
	float const c = std::cos(at - PI_F * g.Duty);
	return c * (1.5f - 0.5f * c * c);
}

inline float Step_Wave(float at, float peak)
{
	return std::cos(2.0f * at - 4.0f * PI_F * peak);
}

// What the solver of hips and legs hands on to a rig's upper body.
struct WalkBody
{
	GaitStyleDesc const & Gait;
	float Weight;		// WalkWeight, checked.
	float Theta;		// Phase angle.
	float Scale;		// Leg over GAIT_LEG_PX.
	float Size;			// Leg over TITAN_LEG_PX.
	Mat34 Root;			// The machine's ground plane in the world.
	Mat34 ToPelvis;		// Undoes the pelvis rotation.

	// Attitude of the torso in the machine's ground plane at a phase angle: it takes back part of the pelvis rotation and follows the rest late.
	Mat34 Torso_At(float at) const
	{
		GaitStyleDesc const & g = Gait;
		float const w = Weight;
		float const lead = 2.0f * PI_F * g.RollLead;
		float const follow = 1.0f - g.Counter;
		float const follow_tilt = 1.0f - g.Counter * (1.0f - g.Carry);
		float const late = at - 2.0f * PI_F * g.Lag;
		Mat34 const rot = Multiply(Mat34::RotY(w * (follow * g.Lean + follow_tilt * g.Dip * Step_Wave(late, 0.5f * g.Low))),
			Multiply(Mat34::RotX(-w * follow_tilt * g.Roll * Weight_Side(g, late + lead)), Mat34::RotZ(-w * follow * g.Twist * std::cos(late))));
		return Multiply(rot, Mat34::RotY(w * g.TorsoRock * std::cos(2.0f * at - 0.9f)));
	}

	/*
	 * Upper torso: a mass on the waist, node TN_TURRET of every rig. It sinks a little after each strike, then it turns in 360 degrees.
	 * tail is the room made for a raised gun.
	 */
	void Seat_Torso(Mat34 & torso, float turret_rel, float tail) const
	{
		GaitStyleDesc const & g = Gait;
		float const w = Weight;
		float const up = Smooth_Step(w / TITAN_RIDE_WEIGHT);
		torso.M[11] += up * Scale * g.Ride + w * Scale * g.Give * (0.5f - 0.5f * Step_Wave(Theta - 2.0f * PI_F * g.Lag, g.Low)) + tail;
		torso = Multiply(torso, Multiply(ToPelvis, Torso_At(Theta)));
		torso = Multiply(torso, Mat34::RotZ(turret_rel));
		if (g.HullBack != 0.0f) {
			// Set back along its own heading: the waist is round about this axis, so the hull clears it at every angle.
			torso.M[3] -= g.HullBack * Scale * torso.M[0];
			torso.M[7] -= g.HullBack * Scale * torso.M[4];
			torso.M[11] -= g.HullBack * Scale * torso.M[8];
		}
	}
};

// A leg's two bones, measured in the leg's own plane.
struct LegBones
{
	float L1, L2;			// Bone lengths.
	float Side;				// Sideways offset hip to ankle inside that plane's frame.
	float Reach;			// Longest hip to ankle distance used, short of a locked knee.
	float Knee;				// 1 = the knee points forward, -1 = backward.
};

inline LegBones Measure_Leg(float const * knee, float const * ankle)
{
	return { std::max(std::hypot(knee[0], knee[2]), 1.0e-3f), std::max(std::hypot(ankle[0], ankle[2]), 1.0e-3f), knee[1] + ankle[1],
		Leg_Reach(knee, ankle), Knee_Side(knee, ankle) };
}

/*
 * The analytic two-bone solve: the turns of thigh and shin that bring the ankle to (dx, dy, dz) from the hip, in the frame of
 * the body that carries the leg. shin_rot is the shin's turn in that frame, bend the knee's own.
 */
inline void Solve_Leg(LegBones const & l, float const * knee, float const * ankle, float dx, float dy, float dz, Mat34 & thigh_rot, Mat34 & shin_rot, float & bend)
{
	// Tip the leg's plane sideways until it holds the ankle.
	float const down = std::sqrt(std::max(dy * dy + dz * dz - l.Side * l.Side, 1.0e-6f));
	float const tip = std::atan2(dz, dy) - std::atan2(-down, l.Side);

	// Angles run from straight down toward +X. The knee takes the solution on its own side.
	float const dist = std::clamp(std::hypot(dx, down), std::fabs(l.L1 - l.L2) + 1.0e-4f, 0.99995f * (l.L1 + l.L2));
	float const aim = std::atan2(dx, down);
	float const cos_hip = (l.L1 * l.L1 + dist * dist - l.L2 * l.L2) / (2.0f * l.L1 * dist);
	float const thigh = aim + l.Knee * std::acos(std::clamp(cos_hip, -1.0f, 1.0f));
	float const shin = std::atan2(dist * std::sin(aim) - l.L1 * std::sin(thigh), dist * std::cos(aim) - l.L1 * std::cos(thigh));
	float const hip_y = std::atan2(knee[0], -knee[2]) - thigh;
	float const shin_y = std::atan2(ankle[0], -ankle[2]) - shin;

	thigh_rot = Multiply(Mat34::RotX(tip), Mat34::RotY(hip_y));
	shin_rot = Multiply(Mat34::RotX(tip), Mat34::RotY(shin_y));
	bend = shin_y - hip_y;
}

/*
 * Hips and legs of every rig: the local transforms of nodes 0 to 6 from their pivots and the pose inputs. The feet are placed
 * first, on the ground plane under the unit; the pelvis moves above them and each leg is then solved from the hip to the ankle
 * with the knee on the side it has at rest. Body pitch, roll and lift move that ground plane with the whole machine.
 * Standing (WalkWeight 0) is the model's own pose.
 */
inline WalkBody Solve_Walk(float const (*pivots)[3], GaitStyleDesc const & g, TitanPoseInput const & in, Mat34 * local)
{
	float const w = std::isfinite(in.WalkWeight) ? std::clamp(in.WalkWeight, 0.0f, 1.0f) : 0.0f;
	float const raw_phase = std::isfinite(in.WalkPhase) ? in.WalkPhase : 0.0f;
	float const phase = raw_phase - std::floor(raw_phase);
	float const theta = phase * 2.0f * PI_F;
	float const stride = std::isfinite(in.StridePx) ? std::max(in.StridePx, 0.0f) : 0.0f;

	struct Leg : LegBones
	{
		int Thigh, Shin, Foot;
		float Rest[3];			// Standing ankle.
		float Ankle[3];
		float Pitch;			// Foot pitch against the ground, positive = toe down.
	};
	Leg legs[2] = {};
	for (int side = 0; side < 2; ++side) {
		Leg & l = legs[side];
		l.Thigh = (side == 0) ? TN_THIGH_L : TN_THIGH_R;
		l.Shin = (side == 0) ? TN_SHIN_L : TN_SHIN_R;
		l.Foot = (side == 0) ? TN_FOOT_L : TN_FOOT_R;
		float const * const knee = pivots[l.Shin];
		float const * const ankle = pivots[l.Foot];
		static_cast<LegBones &>(l) = Measure_Leg(knee, ankle);
		for (int k = 0; k < 3; ++k) {
			l.Rest[k] = pivots[TN_PELVIS][k] + pivots[l.Thigh][k] + knee[k] + ankle[k];
		}
	}
	float const scale = Titan_Leg_Scale(pivots, GAIT_LEG_PX);
	float const size = Titan_Leg_Scale(pivots, TITAN_LEG_PX);
	float const sole_toe = std::max(in.SoleToe, 0.0f) * size;
	float const sole_heel = std::max(in.SoleHeel, 0.0f) * size;

	// Feet, on the ground plane.
	for (int side = 0; side < 2; ++side) {
		Leg & l = legs[side];
		FootPath const f = Evaluate_Foot_Path(g, phase + 0.5f * float(side));
		float const toe_off = w * (g.ToeOff * f.ToeOff + g.Push * f.Push);
		float const slap = w * g.Slap * f.Slap;
		float const toe_up = w * g.ToeUp * f.ToeUp + slap;
		l.Pitch = toe_off - toe_up;
		// A stride longer than the legs can span is shortened, everything else is exact.
		float const span = std::min(stride, Stride_Limit(pivots, g));
		// The stride is centred under the hip, where it asks least of the legs, wherever the model stands its feet.
		l.Ankle[0] = l.Rest[0] + w * (span * f.X - pivots[l.Shin][0] - pivots[l.Foot][0] - g.Trail * scale);
		if (g.Push > 0.0f) {
			// The foot turns over its toe, which stays where it was planted.
			l.Ankle[0] += sole_toe * (1.0f - std::cos(toe_off)) + l.Rest[2] * std::sin(toe_off);
		}
		// Landing, it turns over the heel in the same way.
		l.Ankle[0] -= sole_heel * (1.0f - std::cos(slap)) + l.Rest[2] * std::sin(slap);
		if (g.FeetOn != 0.0f) {
			l.Ankle[0] += g.FeetOn * scale;
		}
		l.Ankle[1] = l.Rest[1];
		if (g.Wide != 0.0f) {
			l.Ankle[1] += (side == 0 ? g.Wide : -g.Wide) * scale;
		}
		// The pitched foot is carried on its lowest edge.
		l.Ankle[2] = w * g.Lift * scale * f.Lift + l.Rest[2] * std::cos(l.Pitch)
			+ std::sin(toe_off) * sole_toe + std::sin(toe_up) * sole_heel;
	}

	// Pelvis carriage.
	auto const Drop_Wave = [&g](float at) {
		float const c = Step_Wave(at, g.Low);
		return (c + g.Zig * c * (4.0f * c * c - 3.0f)) / (1.0f + g.Zig);
	};
	float const over_left = Weight_Side(g, theta);
	float const lead = 2.0f * PI_F * g.RollLead;
	float const step = 2.0f * phase - std::floor(2.0f * phase);
	float const strike = 0.5f + 0.5f * std::cos(2.0f * theta);
	float const settle = Smooth_Bump(step, 0.0f, 0.16f, 0.46f) + 0.3f * Smooth_Bump(step, 0.34f, 0.54f, 0.86f);

	Mat34 const pelvis_rot = Multiply(Mat34::RotY(w * (g.Lean + g.Dip * Step_Wave(theta, 0.5f * g.Low))),
		Multiply(Mat34::RotX(-w * g.Roll * Weight_Side(g, theta + lead)), Mat34::RotZ(-w * g.Twist * std::cos(theta))));
	float const px = pivots[TN_PELVIS][0] - w * g.Surge * scale * std::cos(2.0f * theta - 0.6f);
	float const py = pivots[TN_PELVIS][1] + w * g.Sway * scale * over_left;
	float drop = scale * (g.Crouch + g.Bob * strike * strike + g.Settle * settle + g.Drop * (0.5f + 0.5f * Drop_Wave(theta)));

	// The body also comes down as far as the longer of the two legs needs, eased by a soft minimum.
	{
		float const soft = 0.35f * scale;
		float sum = 1.0f;
		for (Leg const & l : legs) {
			float hx, hy, hz;
			pelvis_rot.Rotate_Vec(pivots[l.Thigh][0], pivots[l.Thigh][1], pivots[l.Thigh][2], hx, hy, hz);
			float const dx = l.Ankle[0] - (px + hx);
			float const dy = l.Ankle[1] - (py + hy);
			float const r2 = l.Reach * l.Reach + l.Side * l.Side;
			float const top = l.Ankle[2] - hz + std::sqrt(std::max(r2 - dx * dx - dy * dy, 0.02f * r2));
			float const need = (pivots[TN_PELVIS][2] - top) - drop;
			sum += std::exp(std::clamp(need / soft, -40.0f, 40.0f));
		}
		drop += soft * std::log(sum);
	}
	float pz = pivots[TN_PELVIS][2] - w * drop;
	if (g.Sit != 0.0f) {
		pz -= g.Sit * scale;
	}
	if (in.Crouch > 0.0f) {
		pz -= std::min(in.Crouch, 0.5f) * GAIT_LEG_PX * scale;
	}

	// Ground plane of the machine: +X forward, +Y left, +Z up, origin at the draw point.
	Mat34 root = Mat34::Translation(0.0f, 0.0f, in.IdleLiftPx);
	root = Multiply(root, Mat34::RotZ(in.BodyYawRad));
	root = Multiply(root, Mat34::RotY(-in.BodyPitchRad));
	root = Multiply(root, Mat34::RotX(in.BodyRollRad));

	for (int i = 0; i < TN_TURRET; ++i) {
		local[i] = Mat34::Translation(pivots[i][0], pivots[i][1], pivots[i][2]);
	}
	local[TN_PELVIS] = Multiply(root, Multiply(Mat34::Translation(px, py, pz), pelvis_rot));

	// Legs: analytic two-bone solve in the pelvis frame.
	Mat34 const to_pelvis = Rotation_Inverse(pelvis_rot);
	for (Leg const & l : legs) {
		float dx, dy, dz;
		to_pelvis.Rotate_Vec(l.Ankle[0] - px, l.Ankle[1] - py, l.Ankle[2] - pz, dx, dy, dz);
		dx -= pivots[l.Thigh][0];
		dy -= pivots[l.Thigh][1];
		dz -= pivots[l.Thigh][2];

		Mat34 thigh_rot;
		Mat34 shin_rot;
		float bend = 0.0f;
		Solve_Leg(l, pivots[l.Shin], pivots[l.Foot], dx, dy, dz, thigh_rot, shin_rot, bend);
		local[l.Thigh] = Multiply(local[l.Thigh], thigh_rot);
		local[l.Shin] = Multiply(local[l.Shin], Mat34::RotY(bend));
		// The foot keeps its own pitch against the ground whatever the leg above it does.
		local[l.Foot] = Multiply(local[l.Foot], Multiply(Rotation_Inverse(Multiply(pelvis_rot, shin_rot)), Mat34::RotY(l.Pitch)));
	}

	return { g, w, theta, scale, size, root, to_pelvis };
}

// Accumulates world matrices in topological order (parents[i] < i guaranteed by the validator).
inline void To_World(Mat34 const * local, int const * parents, int count, Mat34 * out_world)
{
	for (int i = 0; i < count; ++i) {
		int const p = parents[i];
		out_world[i] = (p >= 0) ? Multiply(out_world[p], local[i]) : local[i];
	}
}

// The Titan's upper body: a turret with a cannon at its side.
inline void Pose_Titan(WalkBody const & walk, TitanPoseInput const & in, Mat34 * local)
{
	GaitStyleDesc const & g = walk.Gait;
	float const size = walk.Size;
	float const recoil = std::isfinite(in.Recoil) ? std::clamp(in.Recoil, 0.0f, 1.0f) : 0.0f;
	float const kick = std::isfinite(in.Kick) ? std::clamp(in.Kick, 0.0f, 1.0f) : 0.0f;
	float const raised = std::isfinite(in.BarrelPitchRad) ? std::clamp(in.BarrelPitchRad, 0.0f, TITAN_TAIL_PITCH) : 0.0f;
	float const up = Smooth_Step(walk.Weight / TITAN_RIDE_WEIGHT);
	float const tail = (g.Ride > 0.0f) ? TITAN_GUN_TAIL * size * std::sin(raised) * (TITAN_TAIL_STAND + (1.0f - TITAN_TAIL_STAND) * up) : 0.0f;
	walk.Seat_Torso(local[TN_TURRET], in.TurretRelRad, tail);
	// A shot tips the hull back against the way the gun points; hips and legs stand still.
	local[TN_TURRET] = Multiply(local[TN_TURRET], Multiply(Mat34::RotY(-TITAN_KICK * kick), Mat34::Translation(-TITAN_KICK_BACK * size * kick, 0.0f, 0.0f)));

	/*
	 * The cannon hangs in a stabilised mount. It turns about its own pivot by what the body under it nods, rolls and turns, so the
	 * barrel stays on its aim in the world: the turret's heading and the commanded elevation. It answers a moment late and
	 * gives way softly where the mount ends.
	 */
	Mat34 mount = Mat34::RotY(-in.BarrelPitchRad);
	if (g.Steady > 0.0f) {
		Mat34 const body = Multiply(walk.Root, Multiply(walk.Torso_At(walk.Theta - 2.0f * PI_F * MOUNT_LATE), Mat34::RotZ(in.TurretRelRad)));
		mount = Hold_Aim(body, in.BodyYawRad + in.TurretRelRad, in.BarrelPitchRad, g.Steady, MOUNT_PITCH, MOUNT_YAW, MOUNT_ROLL);
	}
	local[TN_CRADLE] = Multiply(local[TN_CRADLE], Multiply(Mat34::RotY((1.0f - TITAN_KICK_GUN) * TITAN_KICK * kick), mount));

	// The 120mm barrel runs straight back into its housing.
	local[TN_BARREL] = Multiply(local[TN_BARREL], Mat34::Translation(-TITAN_RECOIL * size * recoil, 0.0f, 0.0f));
}

/*
 * The Wolverine's: a torso without a turret and an arm with a gun on either side. The gun keeps its heading and stays level in the
 * world by turning on the elbow. The upper arm swings on the shoulder to where the elbow would be on a level torso, as far as an arm of
 * its length gets there, so the elbow moves less than the shoulder and no joint opens.
 */
inline void Pose_Wolverine(float const (*pivots)[3], WalkBody const & walk, TitanPoseInput const & in, Mat34 * local)
{
	GaitStyleDesc const & g = walk.Gait;
	walk.Seat_Torso(local[WN_TORSO], 0.0f, 0.0f);

	float const spin = std::isfinite(in.SpinRad) ? in.SpinRad : 0.0f;
	float const flash = std::isfinite(in.Flash) ? std::clamp(in.Flash, 0.0f, 1.0f) : 0.0f;
	float const turn = std::isfinite(in.FlashTurnRad) ? in.FlashTurnRad : 0.0f;
	float const shake = std::isfinite(in.Shake) ? std::clamp(in.Shake, -1.0f, 1.0f) : 0.0f;
	Mat34 const late = walk.Torso_At(walk.Theta - 2.0f * PI_F * MOUNT_LATE);
	Mat34 const level = Rotation_Inverse(late);
	for (int side = 0; side < 2; ++side) {
		int const arm = (side == 0) ? WN_ARM_L : WN_ARM_R;
		int const gun = arm + 1;
		int const barrels = arm + 2;
		int const flame = arm + 3;
		float const mirror = (side == 0) ? 1.0f : -1.0f;

		Mat34 swing = Mat34::Identity();
		if (g.Steady > 0.0f) {
			float rest[3], want[3];
			for (int k = 0; k < 3; ++k) {
				rest[k] = pivots[arm][k] + pivots[gun][k];
			}
			level.Rotate_Vec(rest[0], rest[1], rest[2], want[0], want[1], want[2]);
			for (int k = 0; k < 3; ++k) {
				want[k] = pivots[gun][k] + g.Steady * (want[k] - rest[k]);
			}
			swing = Swing_To(pivots[gun], want, SHOULDER_SWING);
		}
		local[arm] = Multiply(local[arm], swing);

		Mat34 hold = Mat34::RotY(-in.BarrelPitchRad);
		if (g.Steady > 0.0f) {
			hold = Hold_Aim(Multiply(walk.Root, late), in.BodyYawRad, in.BarrelPitchRad, g.Steady, ELBOW_PITCH, ELBOW_YAW, ELBOW_ROLL);
		}
		hold = Multiply(hold, Mat34::RotY(-WOLVERINE_SHAKE * mirror * shake));
		local[gun] = Multiply(local[gun], Multiply(Rotation_Inverse(swing), hold));

		local[barrels] = Multiply(local[barrels], Mat34::Translation(-WOLVERINE_JOLT * walk.Size * std::fabs(shake), 0.0f, 0.0f));
		local[barrels] = Multiply(local[barrels], Mat34::RotX(mirror * spin));
		local[flame] = Multiply(local[flame], Mat34::RotX(mirror * turn));
		for (int k : { 0, 1, 2, 4, 5, 6, 8, 9, 10 }) {
			local[flame].M[k] *= flash;
		}
	}
}

// The Juggernaut's: a gun house on the hips and the triple gun in one stabilised mount. The barrels and the folded pylon ride along.
inline void Pose_Juggernaut(WalkBody const & walk, TitanPoseInput const & in, Mat34 * local)
{
	GaitStyleDesc const & g = walk.Gait;
	walk.Seat_Torso(local[JN_TURRET], in.TurretRelRad, 0.0f);
	Mat34 mount = Mat34::RotY(-in.BarrelPitchRad);
	if (g.Steady > 0.0f) {
		Mat34 const body = Multiply(walk.Root, Multiply(walk.Torso_At(walk.Theta - 2.0f * PI_F * MOUNT_LATE), Mat34::RotZ(in.TurretRelRad)));
		mount = Hold_Aim(body, in.BodyYawRad + in.TurretRelRad, in.BarrelPitchRad, g.Steady, MOUNT_PITCH, MOUNT_YAW, MOUNT_ROLL);
	}
	local[JN_CRADLE] = Multiply(local[JN_CRADLE], mount);
}

// Every node of a rig against its parent, walking by the row g. local holds RIG_TABLE[rig].NodeCount of them.
inline void Pose_Rig(RigKind rig, float const (*pivots)[3], GaitStyleDesc const & g, TitanPoseInput const & in, Mat34 * local)
{
	int const count = RIG_TABLE[rig].NodeCount;
	for (int i = TN_TURRET; i < count; ++i) {
		local[i] = Mat34::Translation(pivots[i][0], pivots[i][1], pivots[i][2]);
	}
	WalkBody const walk = Solve_Walk(pivots, g, in, local);
	switch (rig) {
		case RIG_WOLVERINE:
			Pose_Wolverine(pivots, walk, in, local);
			break;
		case RIG_JUGGERNAUT:
			Pose_Juggernaut(walk, in, local);
			break;
		default:
			Pose_Titan(walk, in, local);
			break;
	}
}

// World-space 3x4 transforms of all nodes of a rig, walking by the row g. out_world holds RIG_TABLE[rig].NodeCount of them.
inline void Evaluate_Rig_Nodes(RigKind rig, float const (*pivots)[3], int const * parents, GaitStyleDesc const & g, TitanPoseInput const & in, Mat34 * out_world)
{
	Mat34 local[RIG_NODES_MAX];
	Pose_Rig(rig, pivots, g, in, local);
	To_World(local, parents, RIG_TABLE[rig].NodeCount, out_world);
}

inline void Evaluate_Rig_Nodes(RigKind rig, float const (*pivots)[3], int const * parents, TitanPoseInput const & in, Mat34 * out_world)
{
	Evaluate_Rig_Nodes(rig, pivots, parents, Gait_Style(in.GaitStyle), in, out_world);
}

inline void Evaluate_Titan_Nodes(float const pivots[TN_COUNT][3], int const parents[TN_COUNT], TitanPoseInput const & in, Mat34 out_world[TN_COUNT])
{
	Evaluate_Rig_Nodes(RIG_TITAN, pivots, parents, in, out_world);
}

// Non-walker rigid/turreted vehicles & rolling stock (RIG_VEHICLE): root "hull", optional "turret" and "barrel".
inline void Evaluate_Vehicle_Nodes(int count, float const (*pivots)[3], int const * parents, uint8_t const * roles, TitanPoseInput const & in, Mat34 * out_world)
{
	if (count < 1 || count > RIG_NODES_MAX) {
		return;
	}
	Mat34 local[RIG_NODES_MAX];
	if (in.HasRootMatrix) {
		local[0] = in.RootMatrix;
	} else {
		local[0] = Multiply(Mat34::Translation(0.0f, 0.0f, in.IdleLiftPx),
			Multiply(Mat34::RotZ(in.BodyYawRad), Multiply(Mat34::RotY(-in.BodyPitchRad), Mat34::RotX(in.BodyRollRad))));
	}
	for (int i = 1; i < count; ++i) {
		Mat34 m = Mat34::Translation(pivots[i][0], pivots[i][1], pivots[i][2]);
		uint8_t const role = (roles != nullptr) ? roles[i] : uint8_t(VROLE_RIDE);
		if (role == VROLE_TURRET) {
			m = Multiply(m, Mat34::RotZ(in.TurretRelRad));
		} else if (role == VROLE_BARREL) {
			m = Multiply(m, Multiply(Mat34::RotY(-in.BarrelPitchRad), Mat34::Translation(-2.0f * in.Recoil, 0.0f, 0.0f)));
		}
		local[i] = m;
	}
	To_World(local, parents, count, out_world);
}

// Converts a 3D world height z (over object ground origin) to the engine's depth lift units.
inline float Depth_Lift(float world_z)
{
	return LIFT_PER_WORLD_Z * world_z;
}

// Encodes a view-space unit normal into the engine's octahedral 15x15 code (1..225, voxtc.h).
inline uint8_t Encode_View_Normal(float nx, float ny, float nz)
{
	float const s = std::fabs(nx) + std::fabs(ny) + std::fabs(nz);
	if (s < 1.0e-5f) {
		return 0u;
	}
	float ox = nx / s;
	float oy = ny / s;
	if (nz < 0.0f) {
		float const tx = ox;
		ox = (1.0f - std::fabs(oy)) * (tx >= 0.0f ? 1.0f : -1.0f);
		oy = (1.0f - std::fabs(tx)) * (oy >= 0.0f ? 1.0f : -1.0f);
	}
	int const ix = std::clamp(int(std::lround((ox * 0.5f + 0.5f) * 14.0f)), 0, 14);
	int const iy = std::clamp(int(std::lround((oy * 0.5f + 0.5f) * 14.0f)), 0, 14);
	return uint8_t(1 + iy * 15 + ix);
}

}	// namespace GpuMeshPose
