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
#include "meshspecial.h"
#include "meshvehicle.h"

#include <algorithm>
#include <cmath>
#include <cstring>

/*
 * Poses of the machines that deploy. The game makes a building of such a machine and draws it from pictures; as a model it stays the
 * machine that drove there and unfolds (vehicle3d.h). DEPLOY_TABLE has a row for each, with the function that poses its nodes. A
 * building whose machine has no row, or whose model lacks the nodes the row asks for, keeps its pictures. Presentation only, no
 * engine or bgfx types.
 */
namespace GpuMeshPose {

inline constexpr int DEPLOY_BARRELS = 3;

struct DeployPoseInput
{
	float Share = 1.0f;					// 0 as it drives or stands, 1 deployed.
	float YawRad = 0.0f;				// Of the gun against the hull, to the left positive.
	float PitchRad = 0.0f;				// The elevation the game asks of the barrels, upward positive.
	float Recoil[DEPLOY_BARRELS] = {};	// How far each barrel of the row has run back, 0 .. 1.
	float Kick = 0.0f;					// How far the shot has rocked the machine, 0 .. 1.
	float TimeSec = 0.0f;				// Seconds running (paused with the game): Limpet lens/bob, StealthGen pulse.
	float StartHeight = 0.0f;			// Mesh units over the ground when a hovering machine begins deploying.
};

/*
 * A machine's pose. node holds the numbers in the file of the row's Nodes, in their order. local comes with every node on its joint, as
 * the machine stands, and goes back with each node's place against its parent, the joint included: L[n] of the machine's deploy.py.
 */
using DeployPose = void (*)(int const * node, float const (*pivots)[3], DeployPoseInput const & in, Mat34 * local);

struct DeployRow
{
	char const * Model;
	RigKind Rig;
	DeployPose Pose;
	float AimFrom;							// The share from which on the gun turns and rises; before, hull and deck are in its way.
	float (*RunBack)(double ms);			// Recoil and Kick this long after a shot.
	float (*Rock)(double ms);
	float Muzzle[3];						// The middle of a barrel's mouth from the joint of its node: ahead, left, up.
	char const * Barrels[DEPLOY_BARRELS];	// Left, middle, right; a single gun is the first.
	float RockShare[DEPLOY_BARRELS];		// How much of Kick each barrel's shot gives.
	int Burst[DEPLOY_BARRELS];				// The barrel each shot of a burst leaves.
	char const * Nodes[RIG_NODES_MAX];		// What a model that can deploy has besides its rig's own nodes.
	bool CutGround = false;					// Cut everything below z 0 (the Tick Tank digs into the ground).
	char const * TallNode = nullptr;		// Shadow height override for gunless deployed machines (LPST, ICBM, SGEN, DEFENDER).
	float TallPoint[3] = {};
	float (*BeltWay)(float share) = nullptr;	// Forward belt travel in mesh units at share (the Tick Tank digs in under power).
};

inline float Zero_Curve(double) { return 0.0f; }

// The Artillery's nodes in the order of its row. In the file they may stand in another one.
enum ArtilleryNode : int
{
	AN_TURRET = 0,			// Turns on the ring,
	AN_LIFT = 1,			// rises until the gun is free of the deck,
	AN_CRADLE = 2,			// raises the gun,
	AN_BARREL = 3,			// which runs out, and back at a shot.
	AN_STAY_L = 4,			// The arm that comes out at the side, the bar out of it, the round foot.
	AN_ROD_L = 5,
	AN_FOOT_L = 6,
	AN_STAY_R = 7,
	AN_ROD_R = 8,
	AN_FOOT_R = 9,
	AN_STAY_FLANK = 10,		// The four jacks on the flanks, their covers, and the two posts under the rear.
	AN_FLANK_DOORS = 11,
	AN_STAY_REAR = 12
};

// A joint's way over the share: eased from one key to the next, still before the first and after the last.
struct DeployKey
{
	float Share;
	float Value;
};

template<size_t COUNT>
inline float Deploy_Track(DeployKey const (&keys)[COUNT], float share)
{
	if (share <= keys[0].Share) {
		return keys[0].Value;
	}
	for (size_t k = 1; k < COUNT; ++k) {
		if (share < keys[k].Share) {
			DeployKey const & from = keys[k - 1];
			DeployKey const & to = keys[k];
			return from.Value + (to.Value - from.Value) * Smooth_Step((share - from.Share) / (to.Share - from.Share));
		}
	}
	return keys[COUNT - 1].Value;
}

/*
 * The Artillery, as tools/vehicle_3d/artillery/deploy.py has it. The keys follow the 16 pictures of the 1999 build-up; lengths in
 * pixels, angles in degrees.
 */
inline constexpr DeployKey ARTY_DOORS[] = { { 0.00f, 0.0f }, { 0.08f, 1.2f } };												// The covers on the flanks slide forward,
inline constexpr DeployKey ARTY_FLANK[] = { { 0.06f, 0.0f }, { 0.50f, -1.6f } };											// the jacks under them go down.
inline constexpr DeployKey ARTY_OUT[] = { { 0.00f, 0.0f }, { 0.36f, 5.2f } };												// The arm at each side comes out between the belts,
inline constexpr DeployKey ARTY_UP[] = { { 0.12f, 0.0f }, { 0.38f, 1.1f }, { 0.46f, 1.1f }, { 0.84f, -0.515f } };			// is raised and set down,
inline constexpr DeployKey ARTY_TILT[] = { { 0.14f, 0.0f }, { 0.38f, 8.0f }, { 0.46f, 8.0f }, { 0.84f, -18.0f } };			// its outer end first up, then down.
inline constexpr DeployKey ARTY_ROD[] = { { 0.08f, 0.0f }, { 0.42f, 4.898f } };												// The bar runs out of it,
inline constexpr DeployKey ARTY_FOOT[] = { { 0.20f, 0.0f }, { 0.46f, -65.0f }, { 0.84f, -90.0f } };							// and the round foot turns flat.
inline constexpr DeployKey ARTY_REAR[] = { { 0.76f, 0.0f }, { 1.00f, -2.9f } };												// The posts under the rear.
inline constexpr DeployKey ARTY_LIFT[] = { { 0.28f, 0.0f }, { 0.54f, 2.0f } };												// The gun rises off the deck
inline constexpr DeployKey ARTY_RUN[] = { { 0.50f, 0.0f }, { 0.96f, 11.0f } };												// and runs forward on its cradle.
inline constexpr float ARTY_GROUND = -1.4f;			// What the belts stand on, against the hull's joint.
inline constexpr float ARTY_RISE = 4.4f;			// The gun rises further by this much from level to upright: room for its rear end.
inline constexpr float ARTY_RECOIL = 2.6f;			// Its run back, level
inline constexpr float ARTY_RECOIL_HIGH = 2.0f;		// and upright.
inline constexpr float ARTY_NOD = 0.5f;				// The hull's end toward the target lifts by this many degrees at a shot.

// How far the Artillery's gun has run back this long after a shot, 0..1: slower home than Recoil_Curve, as for a gun of its size.
inline float Artillery_Run_Back(double ms)
{
	double const out = 70.0;
	double const still = 150.0;
	double const home = 1600.0;
	if (!(ms > 0.0)) {
		return 0.0f;
	}
	if (ms < out) {
		return float(ms / out);
	}
	return (ms < still) ? 1.0f : 1.0f - Smooth_Step(float((ms - still) / home));
}

inline void Pose_Deployed_Artillery(int const * node, float const (*)[3], DeployPoseInput const & in, Mat34 * local)
{
	constexpr float DEGREES = PI_F / 180.0f;
	float const share = std::clamp(in.Share, 0.0f, 1.0f);
	float const pitch = std::clamp(in.PitchRad, 0.0f, 0.5f * PI_F);
	float const high = pitch / (0.5f * PI_F);
	float const recoil = std::clamp(in.Recoil[0], 0.0f, 1.0f);
	auto const joint = [&](int part) -> Mat34 & { return local[node[part]]; };
	auto const shift = [&](int part, float x, float y, float z) { joint(part) = Multiply(joint(part), Mat34::Translation(x, y, z)); };

	// The hull nods about the ground under its middle.
	float const nod = -ARTY_NOD * DEGREES * recoil * recoil * recoil * std::cos(in.YawRad);
	local[0] = Multiply(local[0], Multiply(Mat34::Translation(-ARTY_GROUND * std::sin(nod), 0.0f, ARTY_GROUND * (1.0f - std::cos(nod))), Mat34::RotY(nod)));

	joint(AN_TURRET) = Multiply(joint(AN_TURRET), Mat34::RotZ(in.YawRad));
	shift(AN_LIFT, 0.0f, 0.0f, Deploy_Track(ARTY_LIFT, share) + ARTY_RISE * high);
	joint(AN_CRADLE) = Multiply(joint(AN_CRADLE), Mat34::RotY(-pitch));
	shift(AN_BARREL, Deploy_Track(ARTY_RUN, share) - recoil * (ARTY_RECOIL + (ARTY_RECOIL_HIGH - ARTY_RECOIL) * high), 0.0f, 0.0f);

	shift(AN_STAY_FLANK, 0.0f, 0.0f, Deploy_Track(ARTY_FLANK, share));
	shift(AN_FLANK_DOORS, Deploy_Track(ARTY_DOORS, share), 0.0f, 0.0f);
	shift(AN_STAY_REAR, 0.0f, 0.0f, Deploy_Track(ARTY_REAR, share));

	// The arms at the sides, each the other's mirror image. The foot's turn is one against the hull.
	float const tilt = Deploy_Track(ARTY_TILT, share);
	float const foot = Deploy_Track(ARTY_FOOT, share);
	for (int side = 0; side < 2; ++side) {
		float const s = (side == 0) ? 1.0f : -1.0f;
		int const stay = (side == 0) ? AN_STAY_L : AN_STAY_R;
		int const rod = (side == 0) ? AN_ROD_L : AN_ROD_R;
		int const sole = (side == 0) ? AN_FOOT_L : AN_FOOT_R;
		shift(stay, 0.0f, s * Deploy_Track(ARTY_OUT, share), Deploy_Track(ARTY_UP, share));
		joint(stay) = Multiply(joint(stay), Mat34::RotX(s * tilt * DEGREES));
		shift(rod, 0.0f, s * Deploy_Track(ARTY_ROD, share), 0.0f);
		joint(sole) = Multiply(joint(sole), Mat34::RotX(s * (foot - tilt) * DEGREES));
	}
}

/*
 * The Juggernaut, as tools/vehicle_3d/juggernaut/deploy.py has it: the rear support swings down, the hull sinks between its legs and
 * leans back on it, and the guns, drawn in at first, run out. Angles in radians.
 */
struct DeployPart
{
	float From;
	float To;

	float Done(float share) const { return Smooth_Step((share - From) / (To - From)); }
};

inline constexpr DeployPart JUGG_DRAW = { 0.02f, 0.28f };		// The barrels are drawn in,
inline constexpr DeployPart JUGG_SWING = { 0.12f, 0.52f };		// the support swings down about its hinge,
inline constexpr DeployPart JUGG_SINK = { 0.28f, 0.62f };		// the hull sinks,
inline constexpr DeployPart JUGG_REACH = { 0.46f, 0.70f };		// the support's rod runs out to the ground,
inline constexpr DeployPart JUGG_RUN = { 0.60f, 0.96f };		// and the barrels run out again.
inline constexpr float JUGG_HULL_BACK = 0.92f;					// Way of the hull's joint, and how far its nose goes up.
inline constexpr float JUGG_HULL_DOWN = 4.26f;
inline constexpr float JUGG_HULL_TILT = 0.0893f;
inline constexpr float JUGG_PYLON_TURN = 1.6450f;
inline constexpr float JUGG_PYLON_OUT = 3.177f;
inline constexpr float JUGG_ARM[2] = { -0.5f, 0.866f };			// Way of the rod out of the folded support: ahead, up.
inline constexpr float JUGG_GUNS_IN = 5.0f;
inline constexpr float JUGG_RAISE = 2.40f;						// Raised, the guns' mount stands this far ahead, clear of roof and beam,
inline constexpr float JUGG_RAISE_BY = 0.70f;					// and is there at this elevation.
inline constexpr float JUGG_RECOIL = 7.0f;						// A barrel's run back.
inline constexpr float JUGG_ROCK = 0.030f;						// A shot tips the gun house,
inline constexpr float JUGG_ROCK_BACK = 0.30f;					// pushes it back on its ring,
inline constexpr float JUGG_PUSH = 0.45f;						// and the hull along the support, whose rod gives way as much.

// The nodes have the numbers of JuggernautNode, and those of the legs the numbers every walker has (TitanNode).
inline void Pose_Deployed_Juggernaut(int const *, float const (*pivots)[3], DeployPoseInput const & in, Mat34 * local)
{
	float const share = std::clamp(in.Share, 0.0f, 1.0f);
	float const kick = std::clamp(in.Kick, 0.0f, 1.0f);
	float const sink = JUGG_SINK.Done(share);
	float const reach = JUGG_REACH.Done(share);
	float const drawn = JUGG_DRAW.Done(share) - JUGG_RUN.Done(share);
	auto const at = [&](int n) { return Mat34::Translation(pivots[n][0], pivots[n][1], pivots[n][2]); };

	// The hull. A shot pushes it back along the rear support, as far as the guns point ahead; the support's foot stays where it is.
	float const tilt = JUGG_HULL_TILT * sink;
	float const turn = JUGG_PYLON_TURN * JUGG_SWING.Done(share);
	float const push = JUGG_PUSH * kick * reach * std::max(std::cos(in.YawRad), 0.0f);
	float const c = std::cos(turn + tilt);
	float const s = std::sin(turn + tilt);
	float const px = pivots[0][0] - JUGG_HULL_BACK * sink + push * (JUGG_ARM[0] * c - JUGG_ARM[1] * s);
	float const pz = pivots[0][2] - JUGG_HULL_DOWN * sink + push * (JUGG_ARM[0] * s + JUGG_ARM[1] * c);
	Mat34 const hull_rot = Mat34::RotY(-tilt);
	local[0] = Multiply(Mat34::Translation(px, pivots[0][1], pz), hull_rot);

	// The rear support: its turn and the hull's tilt together lay the foot flat.
	float const out = JUGG_PYLON_OUT * reach - push;
	local[JN_PYLON] = Multiply(at(JN_PYLON), Mat34::RotY(-turn));
	local[JN_PYLON_FOOT] = Multiply(at(JN_PYLON_FOOT), Mat34::Translation(JUGG_ARM[0] * out, 0.0f, JUGG_ARM[1] * out));

	// The legs: the ankles stay where they stand and the soles stay level; the knees give, as in the walk.
	for (int const thigh : { int(TN_THIGH_L), int(TN_THIGH_R) }) {
		int const shin = thigh + 1;
		int const foot = thigh + 2;
		float const * const hip = pivots[thigh];
		float const wx = pivots[0][0] + hip[0] + pivots[shin][0] + pivots[foot][0] - px;
		float const wz = pivots[0][2] + hip[2] + pivots[shin][2] + pivots[foot][2] - pz;
		float const dx = std::cos(tilt) * wx + std::sin(tilt) * wz - hip[0];		// From the hip to the ankle, in the hull's frame.
		float const dy = pivots[shin][1] + pivots[foot][1];
		float const dz = -std::sin(tilt) * wx + std::cos(tilt) * wz - hip[2];
		Mat34 thigh_rot;
		Mat34 shin_rot;
		float bend;
		Solve_Leg(Measure_Leg(pivots[shin], pivots[foot]), pivots[shin], pivots[foot], dx, dy, dz, thigh_rot, shin_rot, bend);
		local[thigh] = Multiply(at(thigh), thigh_rot);
		local[shin] = Multiply(at(shin), Mat34::RotY(bend));
		local[foot] = Multiply(at(foot), Rotation_Inverse(Multiply(hull_rot, shin_rot)));
	}

	// The gun house turns on its ring; a shot tips it against its own heading.
	local[JN_TURRET] = Multiply(at(JN_TURRET), Multiply(Multiply(Mat34::RotZ(in.YawRad), Mat34::RotY(-JUGG_ROCK * kick)), Mat34::Translation(-JUGG_ROCK_BACK * kick, 0.0f, 0.0f)));

	// The guns. The game asks an elevation over the horizon: the hull's tilt in their direction comes off it. They never sink into the house.
	float const up = std::clamp(in.PitchRad - tilt * std::cos(in.YawRad), 0.0f, 0.5f * PI_F);
	float const cx = pivots[JN_CRADLE][0] + JUGG_RAISE * Smooth_Step(up / JUGG_RAISE_BY);
	float const cz = pivots[JN_CRADLE][2];
	local[JN_CRADLE] = Multiply(Mat34::Translation(cx, pivots[JN_CRADLE][1], cz), Mat34::RotY(-up));
	for (int k = 0; k < DEPLOY_BARRELS; ++k) {
		local[JN_BARREL_L + k] = Multiply(at(JN_BARREL_L + k), Mat34::Translation(-JUGG_GUNS_IN * drawn - JUGG_RECOIL * std::clamp(in.Recoil[k], 0.0f, 1.0f), 0.0f, 0.0f));
	}

	// The elevating cylinders reach from their eye in the house to their fork on the mount, wherever that is: both halves turn and are pushed together alike.
	float const * const eye = pivots[JN_ELEV_SLEEVE];
	float const * const fork = pivots[JN_ELEV_ROD];
	float const ex = pivots[JN_CRADLE][0] + fork[0] - eye[0];
	float const ez = pivots[JN_CRADLE][2] + fork[2] - eye[2];
	float const fx = cx + std::cos(up) * fork[0] - std::sin(up) * fork[2] - eye[0];
	float const fz = cz + std::sin(up) * fork[0] + std::cos(up) * fork[2] - eye[2];
	float const swung = std::atan2(fz, fx) - std::atan2(ez, ex);
	Mat34 const reached = Stretch_XZ(ex, ez, std::hypot(fx, fz) / std::max(std::hypot(ex, ez), 1.0e-6f));
	local[JN_ELEV_SLEEVE] = Multiply(at(JN_ELEV_SLEEVE), Multiply(Mat34::RotY(-swung), reached));
	local[JN_ELEV_ROD] = Multiply(at(JN_ELEV_ROD), Multiply(Mat34::RotY(-(swung - up)), reached));
}

/*
 * Sensor Array (LPST / NLPST), as tools/vehicle_3d/sensorarray/deploy.py has it.
 */
inline constexpr float SA_BOOM_UP = 0.5f * PI_F;
inline constexpr float SA_COVER_OPEN = 105.8f * (PI_F / 180.0f);
inline constexpr float SA_HEAD_FROM = 0.86f;
inline constexpr float SA_TURN_SECONDS = 8.0f;
inline constexpr float SA_AXIS[2] = { 0.5865f, -3.611f };
inline constexpr float SA_TUBE[3] = { 1.2765f, -3.68f, 2.162f };
inline constexpr float SA_PANEL_FLAT[3] = { -1.449f, 0.5175f, 1.2765f };
inline constexpr float SA_PANEL_UP[3] = { -0.9315f, 0.0f, 2.415f };
inline constexpr float SA_CLEAR[2] = { -1.15f, -1.15f };
inline constexpr float SA_RAM_END[2] = { 12.486f, -2.806f };
inline constexpr float SA_THIN_END[2] = { 8.386f, -2.806f };
inline constexpr float SA_LEG_OUT[2] = { 1.0f / 0.88f, 1.0f / 0.3f };
inline constexpr float SA_LEG_DOWN = 0.6f;

enum SensorArrayNode : int
{
	SAN_COVER = 0, SAN_BOOM, SAN_RAM, SAN_RAMS_THIN, SAN_HEAD, SAN_DISH, SAN_LEGS_L, SAN_LEGS_R
};

inline void Pose_Deployed_SensorArray(int const * node, float const (*pivots)[3], DeployPoseInput const & in, Mat34 * local)
{
	auto const part = [](float share, float a, float b) { return Smooth_Step((share - a) / (b - a)); };
	float const share = std::clamp(in.Share, 0.0f, 1.0f);
	float const leg_x = part(share, 0.00f, 0.16f);
	float const leg_y = part(share, 0.08f, 0.29f);
	float const leg_z = part(share, 0.28f, 0.40f);
	float const cover = part(share, 0.10f, 0.36f);
	float const nod = part(share, 0.33f, 0.50f);
	float const boom = part(share, 0.42f, 0.86f);
	float const turn = std::remainder(in.YawRad, 2.0f * PI_F) * Smooth_Step((share - SA_HEAD_FROM) / (1.0f - SA_HEAD_FROM));
	float const b = SA_BOOM_UP * boom;

	int const i_cov = node[SAN_COVER];
	int const i_boom = node[SAN_BOOM];
	int const i_ram = node[SAN_RAM];
	int const i_thin = node[SAN_RAMS_THIN];
	int const i_head = node[SAN_HEAD];
	int const i_dish = node[SAN_DISH];
	local[i_cov] = Multiply(local[i_cov], Mat34::RotY(SA_COVER_OPEN * cover));
	local[i_boom] = Multiply(local[i_boom], Mat34::RotY(-b));

	auto const pose_ram = [&](int i, float s_end, float t_end) {
		float const ox = pivots[i_boom][0] - pivots[i][0];
		float const oz = pivots[i_boom][2] - pivots[i][2];
		float const ex = ox + s_end;
		float const ez = oz + t_end;
		float const fx = ox + s_end * std::cos(b) - t_end * std::sin(b);
		float const fz = oz + s_end * std::sin(b) + t_end * std::cos(b);
		float const ang = std::atan2(fz, fx) - std::atan2(ez, ex);
		local[i] = Multiply(local[i], Multiply(Mat34::RotY(-ang), Stretch_XZ(ex, ez, std::hypot(fx, fz) / std::max(std::hypot(ex, ez), 1.0e-6f))));
	};
	pose_ram(i_ram, SA_RAM_END[0], SA_RAM_END[1]);
	pose_ram(i_thin, SA_THIN_END[0], SA_THIN_END[1]);

	local[i_head] = Multiply(local[i_head], Multiply(Mat34::RotY(b),
		Multiply(Mat34::Translation(SA_AXIS[0], SA_AXIS[1], 0.0f),
			Multiply(Mat34::RotZ(turn), Mat34::Translation(-SA_AXIS[0], -SA_AXIS[1], 0.0f)))));

	float const off = part(nod, 0.00f, 0.30f);
	float const back = part(nod, 0.62f, 0.97f);
	float const out = part(nod, 0.30f, 0.60f);
	float const up = part(nod, 0.42f, 1.00f);
	float const aside = part(nod, 0.50f, 0.72f);
	float const r_nod = part(nod, 0.15f, 0.55f);
	float const px = SA_PANEL_FLAT[0] + (SA_PANEL_UP[0] - SA_PANEL_FLAT[0]) * back + SA_CLEAR[0] * (off - back);
	float const py = SA_PANEL_FLAT[1] + (SA_PANEL_UP[1] - SA_PANEL_FLAT[1]) * off + SA_CLEAR[1] * (off - aside);
	float const pz = SA_PANEL_FLAT[2] + (SA_PANEL_UP[2] - SA_PANEL_FLAT[2]) * out;
	local[i_dish] = Multiply(Mat34::Translation(SA_TUBE[0], SA_TUBE[1], SA_TUBE[2]),
		Multiply(Mat34::RotY(0.5f * PI_F * (1.0f - up)),
			Multiply(Mat34::Translation(px, py, pz),
				Multiply(Mat34::RotX(-0.5f * PI_F * r_nod), Mat34::RotY(-0.5f * PI_F)))));

	Mat34 const leg_scale = { {
		1.0f + (SA_LEG_OUT[0] - 1.0f) * leg_x, 0, 0, 0,
		0, 1.0f + (SA_LEG_OUT[1] - 1.0f) * leg_y, 0, 0,
		0, 0, 1, 0
	} };
	Mat34 const leg_m = Multiply(Mat34::Translation(0.0f, 0.0f, -SA_LEG_DOWN * leg_z), leg_scale);
	local[node[SAN_LEGS_L]] = Multiply(local[node[SAN_LEGS_L]], leg_m);
	local[node[SAN_LEGS_R]] = Multiply(local[node[SAN_LEGS_R]], leg_m);
}

/*
 * Limpet Drone (LIMPED / DLIMPET), as tools/vehicle_3d/limpet/deploy.py has it.
 */
enum LimpetNode : int
{
	LN_LEG_1 = 0, LN_LEG_2, LN_LEG_3, LN_LEG_4, LN_EGG_1, LN_EGG_2, LN_EGG_3, LN_LAMP, LN_STROBE, LN_EYE_W, LN_EYE_G
};

inline constexpr DeployKey LP_HIGH[] = { { 0.00f, 1.0f }, { 0.30f, 0.0f } };
inline constexpr DeployKey LP_RING[] = { { 0.04f, 11.1f }, { 0.32f, 12.7f }, { 0.46f, 12.7f }, { 0.70f, 0.0f } };
inline constexpr DeployKey LP_LEG[] = { { 0.02f, -7.0f }, { 0.19f, 0.0f }, { 0.46f, 62.0f }, { 0.58f, 64.0f }, { 0.75f, 90.0f } };
inline constexpr DeployKey LP_EGG_1[] = { { 0.75f, 0.0f }, { 0.90f, -4.50f } };
inline constexpr DeployKey LP_EGG_2[] = { { 0.82f, 0.0f }, { 0.95f, -2.85f } };
inline constexpr DeployKey LP_EGG_3[] = { { 0.88f, 0.0f }, { 1.00f, -1.50f } };
inline constexpr DeployKey LP_LAMP[] = { { 0.80f, 0.0f }, { 0.87f, -1.40f } };

inline float Limpet_Leg_Reach(float deg)
{
	constexpr float DEGREES = PI_F / 180.0f;
	float const c = std::cos(deg * DEGREES);
	float const s = std::sin(deg * DEGREES);
	return std::max(10.1f * c + 3.5f * s, 1.95f * c + 3.90f * s);
}

inline void Pose_Deployed_Limpet(int const * node, float const (*)[3], DeployPoseInput const & in, Mat34 * local)
{
	constexpr float DEGREES = PI_F / 180.0f;
	constexpr float FOOT = 12.85f - 1.75f;
	constexpr float TICK = 0.035f;
	constexpr float BOB = 0.45f;
	constexpr float SWING = 1.4f;
	constexpr float PERIOD = 2.6f;
	constexpr float EYE = 2.0f;
	float const share = std::clamp(in.Share, 0.0f, 1.0f);
	float const t = in.TimeSec / TICK;
	float const w = 2.0f * PI_F * in.TimeSec / PERIOD;
	float const still = 1.0f - Smooth_Step(share / 0.08f);
	float const leg = Deploy_Track(LP_LEG, share);
	float const up = (share <= 0.0f) ? in.StartHeight
		: std::max(Deploy_Track(LP_RING, share), Limpet_Leg_Reach(leg) - 1.75f) - FOOT + in.StartHeight * Deploy_Track(LP_HIGH, share);
	local[0] = Multiply(local[0], Mat34::Translation(0.0f, 0.0f, up + BOB * std::sin(w) * still));
	float const out = leg + 7.0f + SWING * 0.5f * (1.0f - std::cos(w)) * still;
	local[node[LN_LEG_1]] = Multiply(local[node[LN_LEG_1]], Mat34::RotY(-out * DEGREES));
	local[node[LN_LEG_2]] = Multiply(local[node[LN_LEG_2]], Mat34::RotX(out * DEGREES));
	local[node[LN_LEG_3]] = Multiply(local[node[LN_LEG_3]], Mat34::RotY(out * DEGREES));
	local[node[LN_LEG_4]] = Multiply(local[node[LN_LEG_4]], Mat34::RotX(-out * DEGREES));
	local[node[LN_EGG_1]] = Multiply(local[node[LN_EGG_1]], Mat34::Translation(0.0f, 0.0f, Deploy_Track(LP_EGG_1, share)));
	local[node[LN_EGG_2]] = Multiply(local[node[LN_EGG_2]], Mat34::Translation(0.0f, 0.0f, Deploy_Track(LP_EGG_2, share)));
	local[node[LN_EGG_3]] = Multiply(local[node[LN_EGG_3]], Mat34::Translation(0.0f, 0.0f, Deploy_Track(LP_EGG_3, share)));
	float const lamp_ang = std::fmod(24.0f * t, 120.0f);
	local[node[LN_LAMP]] = Multiply(local[node[LN_LAMP]], Multiply(Mat34::Translation(0.0f, 0.0f, Deploy_Track(LP_LAMP, share)), Mat34::RotZ(lamp_ang * DEGREES)));
	int const st_phase = int(t) % 10;
	float const strobe_deg = (share < 0.8f && (st_phase == 3 || st_phase == 4)) ? 0.0f : 60.0f;
	local[node[LN_STROBE]] = Multiply(local[node[LN_STROBE]], Mat34::RotZ(strobe_deg * DEGREES));
	float f = 9.0f;
	if (share >= 1.0f) {
		f = std::fmod(in.TimeSec / (3.0f * TICK), 10.0f);
		if (f < 0.0f) {
			f += 10.0f;
		}
	}
	local[node[LN_EYE_W]] = Multiply(local[node[LN_EYE_W]], Mat34::Translation(0.0f, 0.0f, (f < 2.0f) ? EYE : 0.0f));
	local[node[LN_EYE_G]] = Multiply(local[node[LN_EYE_G]], Mat34::Translation(0.0f, 0.0f, (f >= 2.0f && f < 7.0f) ? EYE : 0.0f));
}

/*
 * Dug-in Tick Tank (TTNK / GATICK), as tools/vehicle_3d/ticktank/deploy.py has it.
 */
enum TickTankNode : int
{
	TTN_BASE = 0, TTN_TURRET, TTN_BARREL, TTN_MAST, TTN_ROD, TTN_ROLLER,
	TTN_COVER_L, TTN_COVER_R, TTN_LEAF_L, TTN_LEAF_R, TTN_HATCH, TTN_EARTH
};

inline constexpr float TT_KEYS[8][13] = {
	{ 0, 4.5f, 12, 20.5f, 30, 39.5f, 49, 58.5f, 68, 77, 84.5f, 89, 90 },
	{ 0, 0.5f, 1.0f, 1.3f, 1.2f, 0.7f, 0.1f, -0.6f, -1.3f, -1.9f, -2.2f, -2.4f, -2.4f },
	{ 0, -0.1f, -0.4f, -0.9f, -1.6f, -2.2f, -2.5f, -2.8f, -3.1f, -3.4f, -3.7f, -3.9f, -4.0f },
	{ 8, 8.0f, 7.0f, 3.5f, -1.5f, -6.5f, -10.8f, -14, -16.8f, -18.4f, -18.85f, -18.72f, -18.66f },
	{ 8, 10.2f, 13.2f, 16.0f, 18.3f, 20.0f, 20.6f, 20.0f, 17.5f, 13.8f, 10.4f, 8.4f, 8.0f },
	{ 0, 1, 3, 5, 6, 6, 5, 3, 1, 0, 0, 0, 0 },
	{ 7.6f, 6.3f, 3.2f, 0.38f, -1.6f, -5.2f, -8.8f, -11.6f, -13.5f, -14.3f, -14.7f, -14.9f, -14.9f },
	{ 3.7f, 4.5f, 7.2f, 10.4f, 13.5f, 14.5f, 15.35f, 15.9f, 15.45f, 12.7f, 9.8f, 7.6f, 7.2f }
};

inline float TickTank_Curve(int row, float share)
{
	float const * k = TT_KEYS[row];
	float const x = std::clamp(share, 0.0f, 1.0f) * 12.0f;
	int const i = std::min(int(x), 11);
	float const t = x - float(i);
	float const m0 = (i == 0) ? 0.0f : 0.5f * (k[i + 1] - k[i - 1]);
	float const m1 = (i == 11) ? 0.0f : 0.5f * (k[i + 2] - k[i]);
	return k[i] + (k[i + 1] - k[i]) * t * t * (3.0f - 2.0f * t) + m0 * t * (1.0f - t) * (1.0f - t) - m1 * t * t * (1.0f - t);
}

inline constexpr DeployKey TT_SINK[] = { { 0.01f, 0.0f }, { 0.06f, 0.32f } };
inline constexpr DeployKey TT_PART[] = { { 0.06f, 0.0f }, { 0.13f, 0.66f } };
inline constexpr DeployKey TT_LEAF[] = { { 0.34f, 0.0f }, { 0.56f, 88.0f }, { 0.58f, 88.0f }, { 0.68f, 93.0f } };
inline constexpr DeployKey TT_STOW[] = { { 0.58f, 0.0f }, { 0.68f, 0.22f } };
inline constexpr DeployKey TT_HATCH[] = { { 0.84f, 0.0f }, { 0.98f, 1.0f } };
inline constexpr DeployKey TT_EARTH[] = { { 0.08f, 0.0f }, { 0.62f, 2.4f } };
inline constexpr DeployKey TT_ROLLER[] = { { 0.02f, 0.0f }, { 0.70f, 720.0f } };
inline constexpr DeployKey TT_BELT[] = { { 0.00f, 0.0f }, { 0.70f, 34.0f } };

inline float TickTank_Belt_Way(float share) { return Deploy_Track(TT_BELT, share); }

inline Mat34 TickTank_Leaf_Rot(float deg)
{
	constexpr float DEGREES = PI_F / 180.0f;
	constexpr float X = -0.56f;
	constexpr float Z = -0.828f;
	float const c = std::cos(deg * DEGREES);
	float const s = std::sin(deg * DEGREES);
	float const k = 1.0f - c;
	Mat34 r = { {
		c + X * X * k, -Z * s, X * Z * k, 0.0f,
		Z * s, c, -X * s, 0.0f,
		X * Z * k, X * s, c + Z * Z * k, 0.0f
	} };
	return r;
}

inline void Pose_Deployed_TickTank(int const * node, float const (*)[3], DeployPoseInput const & in, Mat34 * local)
{
	constexpr float DEGREES = PI_F / 180.0f;
	constexpr float HINGE_X = 3.2f, HINGE_Z = -0.5f;
	constexpr float RISE = 2.0f;
	constexpr float LEAN = 46.55f;
	constexpr float KICK = 2.0f;
	constexpr float HATCH_X = -3.785f, HATCH_Z = 2.796f;
	float const share = std::clamp(in.Share, 0.0f, 1.0f);
	float const pitch_deg = in.PitchRad * (180.0f / PI_F);
	float const recoil = std::clamp(in.Recoil[0], 0.0f, 1.0f);
	float const nose = TickTank_Curve(0, share);
	float const up = nose - TickTank_Curve(5, share);
	float const a = up * DEGREES;
	float const c = std::cos(a), s = std::sin(a);
	float const rise = RISE * Smooth_Step((-22.5f - pitch_deg) / (-22.5f - (-33.75f))) * Smooth_Step((share - 0.9f) / 0.1f);
	float const rx = TickTank_Curve(3, share) - s * rise;
	float const rz = TickTank_Curve(4, share) + c * rise;
	float const hx = rx + c * HINGE_X - s * HINGE_Z;
	float const hz = rz + s * HINGE_X + c * HINGE_Z;
	float const cx = TickTank_Curve(6, share);
	float const cz = TickTank_Curve(7, share) + 0.8f * rise;
	float const lean = std::atan2(hz - cz, hx - cx) * (180.0f / PI_F);
	float const down = Deploy_Track(TT_SINK, share);
	float const part = Deploy_Track(TT_PART, share);
	float const leaf = Deploy_Track(TT_LEAF, share);
	float const hatch = Deploy_Track(TT_HATCH, share);
	float const stow = Deploy_Track(TT_STOW, share);

	local[0] = Multiply(local[0], Multiply(Mat34::Translation(TickTank_Curve(1, share), 0.0f, TickTank_Curve(2, share)), Mat34::RotY(nose * DEGREES)));
	local[node[TTN_BASE]] = Multiply(local[node[TTN_BASE]], Multiply(Mat34::Translation(rx - 8.0f, 0.0f, rz - 8.0f), Mat34::RotY(-up * DEGREES)));
	local[node[TTN_TURRET]] = Multiply(local[node[TTN_TURRET]], Mat34::RotZ(in.YawRad));
	local[node[TTN_BARREL]] = Multiply(local[node[TTN_BARREL]], Multiply(Mat34::Translation(-std::cos(in.PitchRad) * KICK * recoil, 0.0f, -std::sin(in.PitchRad) * KICK * recoil), Mat34::RotY(-in.PitchRad)));
	local[node[TTN_MAST]] = Multiply(local[node[TTN_MAST]], Multiply(Mat34::Translation(cx - 7.6f, 0.0f, cz - 3.7f), Mat34::RotY((LEAN - lean) * DEGREES)));
	local[node[TTN_ROD]] = Multiply(local[node[TTN_ROD]], Multiply(Mat34::Translation(hx - 11.2f, 0.0f, hz - 7.5f), Mat34::RotY((LEAN - lean) * DEGREES)));
	local[node[TTN_ROLLER]] = Multiply(local[node[TTN_ROLLER]], Mat34::RotY(Deploy_Track(TT_ROLLER, share) * DEGREES));
	local[node[TTN_COVER_L]] = Multiply(local[node[TTN_COVER_L]], Mat34::Translation(-0.75f * down, part, -down));
	local[node[TTN_COVER_R]] = Multiply(local[node[TTN_COVER_R]], Mat34::Translation(-0.75f * down, -part, -down));
	local[node[TTN_LEAF_L]] = Multiply(local[node[TTN_LEAF_L]], Multiply(Mat34::Translation(0.0f, stow, 0.0f), TickTank_Leaf_Rot(-leaf)));
	local[node[TTN_LEAF_R]] = Multiply(local[node[TTN_LEAF_R]], Multiply(Mat34::Translation(0.0f, -stow, 0.0f), TickTank_Leaf_Rot(leaf)));
	local[node[TTN_HATCH]] = Multiply(local[node[TTN_HATCH]], Mat34::Translation(HATCH_X * hatch, 0.0f, HATCH_Z * hatch));
	local[node[TTN_EARTH]] = Multiply(local[node[TTN_EARTH]], Mat34::Translation(0.0f, 0.0f, Deploy_Track(TT_EARTH, share)));
}

/*
 * Missile Launcher (ICBM / GAICBM), as tools/vehicle_3d/icbm/deploy.py has it.
 */
enum ICBMNode : int
{
	ICN_W1 = 0, ICN_W2, ICN_W3, ICN_W4, ICN_W5, ICN_W6, ICN_W7, ICN_W8,
	ICN_FRAME, ICN_MISSILE, ICN_CLAWS, ICN_RAM_CYL, ICN_RAM_ROD, ICN_ARMS, ICN_FEET
};

inline void Pose_Deployed_ICBM(int const * node, float const (*pivots)[3], DeployPoseInput const & in, Mat34 * local)
{
	auto const part = [](float share, float a, float b) { return Smooth_Step((share - a) / (b - a)); };
	auto const slant = [](float a, float b) {
		Mat34 m = { { 1, 0, 0, 0,  0, 1, 0, 0,  b, 0, 1, a } };
		return m;
	};
	constexpr float FRONT = 6.3875f, REAR = -26.9297f;
	constexpr float REACH = 1.10f, GAP = 0.6665f, LIFT = 0.35f;
	constexpr float UPRIGHT = 0.5f * PI_F, JAWS = 1.17f;
	constexpr float ROD0 = 13.8481f, ROD1 = 24.7618f, ROD_MORE = 0.24f;
	static constexpr float AXLE[8] = { 23.8126f, 17.9872f, 12.1618f, 1.4308f, -4.5479f, -10.5266f, -16.4031f, -22.3307f };

	float const share = std::clamp(in.Share, 0.0f, 1.0f);
	float const rf = LIFT * part(share, 0.35f, 0.44f);
	float const rr = LIFT * part(share, 0.49f, 0.58f);
	float const hb = (rf - rr) / (FRONT - REAR);
	float const ha = rf - hb * FRONT;
	local[0] = slant(ha, hb);
	for (int i = 0; i < 8; ++i) {
		int const wi = node[ICN_W1 + i];
		local[wi] = Mat34::Translation(AXLE[i], 0.0f, pivots[wi][2] - ha - hb * AXLE[i]);
	}
	Mat34 arms_m = Mat34::Identity();
	arms_m.M[5] = 1.0f + (REACH - 1.0f) * part(share, 0.00f, 0.30f);
	local[node[ICN_ARMS]] = arms_m;
	float const df = GAP * part(share, 0.10f, 0.35f) + rf;
	float const dr = GAP * part(share, 0.26f, 0.49f) + rr;
	float const fb = (df - dr) / (FRONT - REAR);
	float const fa = df - fb * FRONT;
	local[node[ICN_FEET]] = slant(-fa, -fb);

	int const fi = node[ICN_FRAME];
	int const ci = node[ICN_RAM_CYL];
	int const ri = node[ICN_RAM_ROD];
	float const turn = UPRIGHT * part(share, 0.58f, 0.945f);
	local[fi] = Multiply(Mat34::Translation(pivots[fi][0], pivots[fi][1], pivots[fi][2]), Mat34::RotY(-turn));
	Mat34 claws_m = Mat34::Identity();
	claws_m.M[5] = 1.0f + (JAWS - 1.0f) * part(share, 0.935f, 1.0f);
	local[node[ICN_CLAWS]] = claws_m;

	float const c = std::cos(turn), s = std::sin(turn);
	float const x = pivots[ci][0], z = pivots[ci][2];
	float const dx = pivots[fi][0] + c * x - s * z - pivots[ri][0];
	float const dz = pivots[fi][2] + s * x + c * z - pivots[ri][2];
	float const line = std::atan2(dz, dx);
	float const len = std::hypot(dx, dz);
	local[ci] = Multiply(Mat34::Translation(pivots[ci][0], pivots[ci][1], pivots[ci][2]), Mat34::RotY(-(line - turn)));
	Mat34 rod_scale = Mat34::Identity();
	rod_scale.M[0] = 1.0f + ROD_MORE * (len - ROD0) / (ROD1 - ROD0);
	local[ri] = Multiply(Multiply(Mat34::Translation(pivots[ri][0], pivots[ri][1], pivots[ri][2]), Mat34::RotY(-line)), rod_scale);
}

/*
 * Mobile Stealth Generator (SGEN / MSTL), as tools/vehicle_3d/stealthgen/deploy.py has it.
 */
enum StealthGenNode : int
{
	SGN_DRUM = 0, SGN_CAB, SGN_SHELL_1, SGN_SHELL_2, SGN_WHEEL_1, SGN_WHEEL_2L, SGN_WHEEL_2R,
	SGN_WHEEL_3L, SGN_WHEEL_3R, SGN_COVER_L, SGN_COVER_R, SGN_APRON_1, SGN_APRON_2
};

inline constexpr float SGEN_GLOW_AT[3] = { -7.4f, -0.80f, 9.0f };
inline constexpr float SGEN_GLOW_PERIOD = 1.4f;
inline constexpr DeployKey SG_GLOW[] = { { 0.70f, 0.0f }, { 0.86f, 1.0f }, { 0.98f, 0.55f } };
inline constexpr DeployKey SG_CAB_ON[] = { { 0.00f, 0.0f }, { 0.16f, 1.30f } };
inline constexpr DeployKey SG_CAB_DOWN[] = { { 0.05f, 0.0f }, { 0.27f, -4.73f } };
inline constexpr DeployKey SG_SHELL_1[] = { { 0.20f, 0.0f }, { 0.35f, 11.5f }, { 0.45f, 9.0f } };
inline constexpr DeployKey SG_SHELL_2[] = { { 0.35f, 0.0f }, { 0.51f, 11.5f }, { 0.61f, 9.0f } };
inline constexpr DeployKey SG_PULL_2[] = { { 0.17f, 0.0f }, { 0.36f, 4.40f } };
inline constexpr DeployKey SG_PULL_3[] = { { 0.29f, 0.0f }, { 0.48f, 4.40f } };
inline constexpr DeployKey SG_COVER_OUT[] = { { 0.42f, 0.0f }, { 0.54f, 1.80f } };
inline constexpr DeployKey SG_COVER_UP[] = { { 0.42f, 0.0f }, { 0.60f, -0.60f } };
inline constexpr DeployKey SG_COVER_TURN[] = { { 0.45f, 0.0f }, { 0.62f, 65.0f } };
inline constexpr DeployKey SG_DRUM_TURN[] = { { 0.32f, 0.0f }, { 0.86f, 180.0f } };
inline constexpr DeployKey SG_APRON_OUT[] = { { 0.55f, 0.0f }, { 0.67f, 6.50f } };
inline constexpr DeployKey SG_APRON_LEVEL[] = { { 0.63f, 0.0f }, { 0.75f, 48.7f } };
inline constexpr DeployKey SG_SKIRT_OUT[] = { { 0.71f, 0.0f }, { 0.83f, 5.45f } };
inline constexpr DeployKey SG_SKIRT_LONG[] = { { 0.72f, 1.0f }, { 0.84f, 1.370f } };
inline constexpr DeployKey SG_SKIRT_WIDE[] = { { 0.75f, 1.0f }, { 0.86f, 1.714f } };
inline constexpr DeployKey SG_SKIRT_TURN[] = { { 0.79f, 0.0f }, { 0.93f, 51.5f } };

inline float StealthGen_Glow(float share, float seconds)
{
	if (share < 1.0f) {
		return Deploy_Track(SG_GLOW, share);
	}
	return 0.55f + (1.0f - 0.55f) * (0.5f - 0.5f * std::cos(2.0f * PI_F * seconds / SGEN_GLOW_PERIOD));
}

inline void Pose_Deployed_StealthGen(int const * node, float const (*)[3], DeployPoseInput const & in, Mat34 * local)
{
	constexpr float DEGREES = PI_F / 180.0f;
	constexpr float LIE_RAD = 38.7f * DEGREES;
	constexpr float SHELL_UP = 0.028f;
	constexpr float WHEEL_R = 2.86f;
	float const c_lie = std::cos(LIE_RAD), s_lie = std::sin(LIE_RAD);
	float const s = std::clamp(in.Share, 0.0f, 1.0f);
	auto const add = [&](int part, Mat34 const & m) { local[node[part]] = Multiply(local[node[part]], m); };

	float const on = Deploy_Track(SG_CAB_ON, s);
	add(SGN_CAB, Mat34::Translation(on, 0.0f, Deploy_Track(SG_CAB_DOWN, s)));
	add(SGN_WHEEL_1, Multiply(Mat34::Translation(on, 0.0f, 0.0f), Mat34::RotY(on / WHEEL_R)));
	float const a = Deploy_Track(SG_SHELL_1, s);
	float const b = Deploy_Track(SG_SHELL_2, s);
	add(SGN_SHELL_1, Multiply(Mat34::Translation(0.0f, 0.0f, SHELL_UP * a), Mat34::RotY(a * DEGREES)));
	add(SGN_SHELL_2, Multiply(Mat34::Translation(0.0f, 0.0f, SHELL_UP * b), Mat34::RotY(b * DEGREES)));
	add(SGN_DRUM, Mat34::RotY(Deploy_Track(SG_DRUM_TURN, s) * DEGREES));

	float const p2 = Deploy_Track(SG_PULL_2, s);
	float const p3 = Deploy_Track(SG_PULL_3, s);
	float const co = Deploy_Track(SG_COVER_OUT, s);
	float const cu = Deploy_Track(SG_COVER_UP, s);
	float const ct = Deploy_Track(SG_COVER_TURN, s) * DEGREES;
	add(SGN_WHEEL_2L, Mat34::Translation(0.0f, -p2, 0.0f));
	add(SGN_WHEEL_2R, Mat34::Translation(0.0f, p2, 0.0f));
	add(SGN_WHEEL_3L, Mat34::Translation(0.0f, -p3, 0.0f));
	add(SGN_WHEEL_3R, Mat34::Translation(0.0f, p3, 0.0f));
	add(SGN_COVER_L, Multiply(Mat34::Translation(0.0f, co, cu), Mat34::RotX(-ct)));
	add(SGN_COVER_R, Multiply(Mat34::Translation(0.0f, -co, cu), Mat34::RotX(ct)));

	float const ao = Deploy_Track(SG_APRON_OUT, s);
	add(SGN_APRON_1, Multiply(Mat34::Translation(0.0f, ao * c_lie, ao * s_lie), Mat34::RotX(-Deploy_Track(SG_APRON_LEVEL, s) * DEGREES)));
	float const so = Deploy_Track(SG_SKIRT_OUT, s);
	float const k = Deploy_Track(SG_SKIRT_LONG, s) - 1.0f;
	float const wide = Deploy_Track(SG_SKIRT_WIDE, s);
	Mat34 const draw_out = { {
		wide, 0, 0, 0,
		0, 1.0f + k * c_lie * c_lie, k * c_lie * s_lie, 0,
		0, k * c_lie * s_lie, 1.0f + k * s_lie * s_lie, 0
	} };
	add(SGN_APRON_2, Multiply(Multiply(Mat34::Translation(0.0f, so * c_lie, so * s_lie), Mat34::RotX(-Deploy_Track(SG_SKIRT_TURN, s) * DEGREES)), draw_out));
}

// Placeholder for DEPLOY_TABLE: Pose_Nodes evaluates RIG_CORE_DEFENDER directly via CoreDefender::Evaluate_Fold.
inline void Pose_Deployed_CoreDefender(int const *, float const (*)[3], DeployPoseInput const &, Mat34 *) {}

inline constexpr DeployRow DEPLOY_TABLE[] = {
	{ "ART2", RIG_VEHICLE, Pose_Deployed_Artillery, 0.70f, Artillery_Run_Back, Kick_Curve, { 30.4f, 0.0f, 5.45f },
		{ "barrel", nullptr, nullptr }, { 0.0f, 0.0f, 0.0f }, { 0, 0, 0 },			// Its nod goes by its recoil, not by Kick.
		{ "turret", "lift", "cradle", "barrel", "stay_l", "rod_l", "foot_l", "stay_r", "rod_r", "foot_r", "stay_flank", "flank_doors", "stay_rear" } },
	{ "JUGGER", RIG_JUGGERNAUT, Pose_Deployed_Juggernaut, 0.60f, Recoil_Curve, Kick_Curve, { 14.9f, 0.0f, 0.0f },
		{ "barrel_l", "barrel_m", "barrel_r" }, { 1.0f, 0.7f, 1.0f }, { 0, 2, 1 },
		{ "pylon_foot", "elev_sleeve", "elev_rod" } },
	{ "LPST", RIG_VEHICLE, Pose_Deployed_SensorArray, SA_HEAD_FROM, Zero_Curve, Zero_Curve, { 0.0f, 0.0f, 0.0f },
		{ nullptr, nullptr, nullptr }, { 0.0f, 0.0f, 0.0f }, { 0, 0, 0 },
		{ "cover", "boom", "ram", "rams_thin", "head", "dish", "legs_l", "legs_r" },
		false, "head", { 0.0f, 0.0f, 7.2f } },
	{ "NLPST", RIG_VEHICLE, Pose_Deployed_SensorArray, SA_HEAD_FROM, Zero_Curve, Zero_Curve, { 0.0f, 0.0f, 0.0f },
		{ nullptr, nullptr, nullptr }, { 0.0f, 0.0f, 0.0f }, { 0, 0, 0 },
		{ "cover", "boom", "ram", "rams_thin", "head", "dish", "legs_l", "legs_r" },
		false, "head", { 0.0f, 0.0f, 7.2f } },
	{ "LIMPED", RIG_VEHICLE, Pose_Deployed_Limpet, 1.0f, Zero_Curve, Zero_Curve, { 0.0f, 0.0f, 0.0f },
		{ nullptr, nullptr, nullptr }, { 0.0f, 0.0f, 0.0f }, { 0, 0, 0 },
		{ "leg_1", "leg_2", "leg_3", "leg_4", "egg_1", "egg_2", "egg_3", "lamp", "strobe", "eye_w", "eye_g" },
		false, "eye_w", { 0.0f, 0.0f, 2.0f } },
	{ "TTNK", RIG_VEHICLE, Pose_Deployed_TickTank, 0.80f, Recoil_Curve, Zero_Curve, { TTNK_GUN[0], TTNK_GUN[1], TTNK_GUN[2] },
		{ "barrel", nullptr, nullptr }, { 0.0f, 0.0f, 0.0f }, { 0, 0, 0 },
		{ "base", "turret", "barrel", "mast", "rod", "roller", "cover_l", "cover_r", "leaf_l", "leaf_r", "hatch", "earth" },
		true, nullptr, {}, TickTank_Belt_Way },
	{ "ICBM", RIG_VEHICLE, Pose_Deployed_ICBM, 1.0f, Zero_Curve, Zero_Curve, { 0.0f, 0.0f, 0.0f },
		{ nullptr, nullptr, nullptr }, { 0.0f, 0.0f, 0.0f }, { 0, 0, 0 },
		{ "wheel_1", "wheel_2", "wheel_3", "wheel_4", "wheel_5", "wheel_6", "wheel_7", "wheel_8",
		  "frame", "missile", "claws", "ram_cyl", "ram_rod", "arms", "feet" },
		false, "missile", { 78.3f, 0.0f, 0.0f } },
	{ "SGEN", RIG_VEHICLE, Pose_Deployed_StealthGen, 1.0f, Zero_Curve, Zero_Curve, { 0.0f, 0.0f, 0.0f },
		{ nullptr, nullptr, nullptr }, { 0.0f, 0.0f, 0.0f }, { 0, 0, 0 },
		{ "drum", "cab", "shell_1", "shell_2", "wheel_1", "wheel_2l", "wheel_2r",
		  "wheel_3l", "wheel_3r", "cover_l", "cover_r", "apron_1", "apron_2" },
		false, "drum", { 0.0f, 0.0f, 9.0f } },
	{ "DEFENDER", RIG_CORE_DEFENDER, Pose_Deployed_CoreDefender, 1.0f, Zero_Curve, Zero_Curve, { 0.0f, 0.0f, 0.0f },
		{ nullptr, nullptr, nullptr }, { 0.0f, 0.0f, 0.0f }, { 0, 0, 0 },
		{ nullptr },
		false, "torso", { 0.0f, 0.0f, 42.0f } },
};

inline DeployRow const * Find_Deploy(char const * model)
{
	return Find_Row(DEPLOY_TABLE, model, [](DeployRow const &) { return true; });
}

// The numbers of the row's Nodes among a model's count nodes, by their names (name(n), a C string). False when the model is of another rig or one is missing.
template<class NameAt>
inline bool Find_Deploy_Nodes(DeployRow const & row, RigKind rig, int count, NameAt name, int (&node)[RIG_NODES_MAX])
{
	auto const number = [&](char const * wanted) {
		for (int n = 0; n < count; ++n) {
			if (std::strcmp(name(n), wanted) == 0) {
				return n;
			}
		}
		return -1;
	};
	bool all = rig == row.Rig;
	for (int k = 0; k < RIG_NODES_MAX; ++k) {
		node[k] = (row.Nodes[k] != nullptr) ? number(row.Nodes[k]) : -1;
		all = all && (row.Nodes[k] == nullptr || node[k] >= 0);
	}
	for (char const * barrel : row.Barrels) {
		all = all && (barrel == nullptr || number(barrel) >= 0);
	}
	return all;
}

/*
 * How far a build-up has come, 0 .. 1: it shows count pictures from start on, each for rate ticks, of which timer are left. It is over
 * when the last one comes up.
 */
inline float Build_Up_Share(int stage, int timer, int rate, int start, int count)
{
	if (count <= 1 || rate <= 0) {
		return 1.0f;
	}
	float const shown = 1.0f - std::clamp(float(timer) / float(rate), 0.0f, 1.0f);
	return std::clamp((float(stage - start) + shown) / float(count - 1), 0.0f, 1.0f);
}

/*
 * Whether the pictures of a build-up still count for nothing: they start over when the construction mission begins, and it begins one tick
 * after it has taken the place of the building's former one. In between the last picture of a run before may still be up.
 */
inline bool Build_Up_Waits(bool is_queued, bool is_current, int mission_status)
{
	return is_queued || (is_current && mission_status == 0);
}

// How much of its turn and elevation the gun has at this share. The game may fold a machine up before its gun is home; the model takes it home first.
inline float Aim_Share(DeployRow const & row, float share)
{
	return Smooth_Step((share - row.AimFrom) / (1.0f - row.AimFrom));
}

// How a deployed machine stands at one tick, and between two of them.
struct DeployStep
{
	float Share = 1.0f;
	float Yaw = 0.0f;
	float Pitch = 0.0f;
};

inline DeployStep Step_Between(DeployStep const & from, DeployStep const & to, float part)
{
	DeployStep step;
	step.Share = from.Share + (to.Share - from.Share) * part;
	step.Yaw = from.Yaw + std::remainder(to.Yaw - from.Yaw, 2.0f * PI_F) * part;
	step.Pitch = from.Pitch + (to.Pitch - from.Pitch) * part;
	return step;
}

// Recoil and Kick this long after each barrel's last shot, milliseconds.
inline void Deploy_Recoil(DeployRow const & row, double const (&since)[DEPLOY_BARRELS], DeployPoseInput & in)
{
	in.Kick = 0.0f;
	for (int k = 0; k < DEPLOY_BARRELS; ++k) {
		in.Recoil[k] = row.RunBack(since[k]);
		in.Kick = std::max(in.Kick, row.RockShare[k] * row.Rock(since[k]));
	}
}

/*
 * The nodes of a machine that deploys, about its draw point. base is how each stands against its parent apart from that: the joint, the
 * hull's heading in the root, and what is left of the last step the machine took. The pose is laid on top of it. Answers how far it
 * moves a node at the most, besides turning the joints the node hangs on.
 */
inline float Evaluate_Deployed_Nodes(DeployRow const & row, int const * node, float const (*pivots)[3], int const * parents, int count, DeployPoseInput const & in,
	Mat34 const * base, Mat34 * out_world, VehicleParts const * wheel_parts = nullptr)
{
	Mat34 local[RIG_NODES_MAX];
	float moved[RIG_NODES_MAX] = {};
	float most = 0.0f;
	for (int n = 0; n < count; ++n) {
		local[n] = Mat34::Translation(pivots[n][0], pivots[n][1], pivots[n][2]);
	}
	row.Pose(node, pivots, in, local);
	for (int n = 0; n < count; ++n) {
		float const x = local[n].M[3] - pivots[n][0];
		float const y = local[n].M[7] - pivots[n][1];
		float const z = local[n].M[11] - pivots[n][2];
		moved[n] = std::sqrt(x * x + y * y + z * z) + ((parents[n] >= 0) ? moved[parents[n]] : 0.0f);
		most = std::max(most, moved[n]);
		if (wheel_parts != nullptr && wheel_parts->Role[n] == ROLE_WHEEL) {
			// Keep the wheel's initial roll without rotating its vertical or fore-aft deployment shift.
			Mat34 const base_rot = { { base[n].M[0], base[n].M[1], base[n].M[2], 0, base[n].M[4], base[n].M[5], base[n].M[6], 0, base[n].M[8], base[n].M[9], base[n].M[10], 0 } };
			Mat34 const local_rot = { { local[n].M[0], local[n].M[1], local[n].M[2], 0, local[n].M[4], local[n].M[5], local[n].M[6], 0, local[n].M[8], local[n].M[9], local[n].M[10], 0 } };
			local[n] = Multiply(Mat34::Translation(local[n].M[3], local[n].M[7], local[n].M[11]), Multiply(base_rot, local_rot));
		} else {
			local[n] = Multiply(base[n], Multiply(Mat34::Translation(-pivots[n][0], -pivots[n][1], -pivots[n][2]), local[n]));
		}
	}
	To_World(local, parents, count, out_world);
	return most;
}

}	// namespace GpuMeshPose
