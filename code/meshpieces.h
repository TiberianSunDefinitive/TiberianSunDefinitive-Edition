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
 * How the parts of the Otani-Lincoln and civilian tech structures move: the two Tiberium silos, the war factory, the offshore platform
 * and the machine shop. Presentation only, no engine types. The lengths are metres; the bodies are built with METRE mesh units to one.
 */
namespace MeshPieces {

using GpuMeshPose::Mat34;

inline constexpr float METRE = 5.8519249f;	// A cell is 5.8 of them.

inline constexpr float FACTORY_PERIOD = 3.6923f;	// Seconds: GAOLLW_P, 16 pictures at rate 260.
inline constexpr float SHOP_PERIOD = 1.5789f;		// CAMACH_C2, 10 pictures at rate 380.
inline constexpr float WORK_RAMP = 0.9474f;			// CAMACH_C1 and _C3, 6 pictures at rate 380: the way to work and back.
inline constexpr float TABLE_TURN = 6.4f;			// Four rounds of CAMACH_D.
inline constexpr float STORE_SETTLES = 1.2f;		// Seconds in which most of a change of the store shows.

struct Motion
{
	float Fill = 0.0f;				// How full the store is.
	float Door = 0.0f;				// 0 closed .. 1 open.
	float Spin = 0.0f;				// Seconds the powered machines have run.
	float Work = 0.0f;				// 0 at rest .. 1 at work.
	float WorkTime = 0.0f;			// Seconds of work.
	float Table = 0.0f;				// Turns the shop's table has made.
	bool Broken = false;			// Half its health or less.
};


// Brings the machines of a building to work and back to rest.
struct WorkRamp
{
	float Level = 0.0f;
	float Seconds = 0.0f;
	float Turns = 0.0f;

	void Step(float dt, bool working)
	{
		float const d = std::isfinite(dt) ? std::clamp(dt, 0.0f, 0.15f) : 0.0f;
		Turns = std::fmod(Turns + d * Level / TABLE_TURN, 1.0f);
		Level = std::clamp(Level + (working ? d : -d) / WORK_RAMP, 0.0f, 1.0f);
		if (Level > 0.0f) {
			Seconds = std::fmod(Seconds + d, 3600.0f);
		} else {
			Seconds = 0.0f;
		}
	}
};


// What a store shows: a load that comes in or is spent at once runs in or out.
struct StoreLevel
{
	float Shown = -1.0f;

	float Step(float dt, float held)
	{
		float const target = std::isfinite(held) ? std::clamp(held, 0.0f, 1.0f) : 0.0f;
		if (Shown < 0.0f) {
			Shown = target;
		} else {
			float const d = std::isfinite(dt) ? std::clamp(dt, 0.0f, 0.15f) : 0.0f;
			Shown += (target - Shown) * (1.0f - std::exp(-d * 2.0f / STORE_SETTLES));
			if (std::fabs(target - Shown) < 0.0005f) Shown = target;
		}
		return Shown;
	}
};


inline float Radians(float degrees)
{
	return degrees * (GpuMeshPose::PI_F / 180.0f);
}


inline float Turn(float phase)
{
	return std::sin(2.0f * GpuMeshPose::PI_F * phase);
}


inline float Part(float x)
{
	return x - std::floor(x);
}


inline float Smooth(float from, float to, float x)
{
	float const t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


inline float Mix(float a, float b, float share)
{
	return a + (b - a) * share;
}


inline Mat34 Scaled(float x, float y, float z)
{
	Mat34 m = Mat34::Identity();
	m.M[0] = x;
	m.M[5] = y;
	m.M[10] = z;
	return m;
}


// About a line through the origin.
inline Mat34 About(float x, float y, float z, float angle)
{
	float const c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
	return Mat34 { {
		t * x * x + c, t * x * y - s * z, t * x * z + s * y, 0.0f,
		t * x * y + s * z, t * y * y + c, t * y * z - s * x, 0.0f,
		t * x * z - s * y, t * y * z + s * x, t * z * z + c, 0.0f } };
}


// A motion told in the frame of an arm that points `heading` degrees off the x axis.
inline Mat34 Along(float heading, Mat34 const & motion)
{
	float const a = Radians(heading);
	return GpuMeshPose::Multiply(GpuMeshPose::Multiply(Mat34::RotZ(a), motion), Mat34::RotZ(-a));
}


// What stands in the store at 0, a quarter, half, three quarters and full.
inline float Course(float const (&row)[5], float fill)
{
	float const x = std::clamp(fill, 0.0f, 1.0f) * 4.0f;
	int const i = std::min(int(x), 3);
	return Mix(row[i], row[i + 1], x - float(i));
}


struct NodeList
{
	int Count;
	float const (*Pivots)[3];
	char const * const * Names;

	int Find(std::string_view name) const
	{
		for (int i = 0; i < Count; ++i) {
			if (Names[i] != nullptr && name == Names[i]) return i;
		}
		return -1;
	}
};


/*
 * The blue silo. Its three cylinders come up out of their wells one after the other, each with the seal of its well swinging down over it,
 * and the liquid in them goes with the store. What is still in a well lies below the ground and is cut off there.
 */
namespace BlueSilo {

inline constexpr float FLUSH = 2.0f * METRE;	// The rim of a cylinder that is all the way down.
inline constexpr float SEAL_OPEN = 68.0f;		// How far a seal stands off while the well is shut.
inline constexpr float LIFT[3][5] = { { 0, 1, 1, 1, 1 }, { 0, 0, 0.79f, 1, 1 }, { 0, 0, 1, 1, 1 } };
inline constexpr float LEVEL[3][5] = { { 0, 0.75f, 0.80f, 0.93f, 1 }, { 0, 0, 0.58f, 0.89f, 1 }, { 0, 0, 0.82f, 0.91f, 1 } };


inline void Pose(NodeList const & nodes, Motion const & in, int i, std::string_view name, Mat34 & move)
{
	if (name == "spill") {
		move.M[11] = -1.6f * METRE * (1.0f - Smooth(0.0f, 0.15f, in.Fill));
		return;
	}
	int const k = name.empty() ? -1 : name.back() - '0';
	if (k < 0 || k > 2) return;
	float const lift = Smooth(0.0f, 1.0f, Course(LIFT[k], in.Fill));
	float const level = Course(LEVEL[k], in.Fill);
	float const * const at = nodes.Pivots[i];
	char digit[] = "silo_0";
	digit[5] = char('0' + k);
	if (name.starts_with("silo_")) {
		move.M[11] = (FLUSH - at[2]) * (1.0f - lift);
	} else if (name.starts_with("seal_")) {
		int const silo = nodes.Find(digit);
		if (silo < 0) return;
		float const x = nodes.Pivots[silo][0] - at[0], y = nodes.Pivots[silo][1] - at[1];
		float const length = std::max(std::hypot(x, y), 0.001f);
		move = About(-y / length, x / length, 0.0f, Radians(SEAL_OPEN) * (1.0f - Smooth(0.5f, 0.95f, lift)));
	} else if (name.starts_with("liquid_")) {
		move = Scaled(1.0f, 1.0f, std::max(level, 0.001f));
	} else if (name.starts_with("top_")) {
		char column[] = "liquid_0";
		column[7] = digit[5];
		int const liquid = nodes.Find(column);
		if (liquid >= 0) move.M[11] = (level - 1.0f) * (at[2] - nodes.Pivots[liquid][2]);
	}
}

}	// namespace BlueSilo


/*
 * The green silo. Its pods widen up to their waist and narrow from there, so the liquid stands in slices; the topmost that has any is
 * squeezed down to the level. The surface is one sheet for all pods, as wide as they are at that height.
 */
namespace GreenSilo {

inline constexpr float POD_TOP = 5.55f, POD_WAIST = 2.48f;	// Heights.
inline constexpr float WAIST = 4.66f, WALL = 0.12f;			// From the middle to the outside of a pod's waist, and what the liquid keeps off it.
inline constexpr float WIDENS = 0.648f, NARROWS = -0.244f;	// For each metre of height.
inline constexpr float SHEET = 0.15f;						// Of the surface's own thickness.
inline constexpr float CLEAR = 0.03f;						// How far it lies over the slice below.


inline void Pose(NodeList const & nodes, Motion const & in, int i, std::string_view name, Mat34 & move)
{
	int const first = nodes.Find("slice_00");
	if (first < 0) return;
	float const bottom = nodes.Pivots[first][2];
	float const level = Mix(bottom, POD_TOP * METRE, std::clamp(in.Fill, 0.0f, 1.0f));
	if (name.starts_with("slice_")) {
		float const low = nodes.Pivots[i][2];
		float const high = (i + 1 < nodes.Count && nodes.Names[i + 1] != nullptr && std::string_view(nodes.Names[i + 1]).starts_with("slice_"))
			? nodes.Pivots[i + 1][2] : POD_TOP * METRE;
		float const share = std::clamp((level - low) / std::max(high - low, 0.001f), 0.0f, 1.0f);
		move = share > 0.0f ? Scaled(1.0f, 1.0f, share) : Scaled(0.0f, 0.0f, 0.0f);
	} else if (name == "crust") {
		float const height = level / METRE - POD_WAIST;
		float const wide = (WAIST + height * (height < 0.0f ? WIDENS : NARROWS) - WALL) / (WAIST - WALL);
		move = in.Fill > 0.002f ? Scaled(wide, wide, SHEET) : Scaled(0.0f, 0.0f, 0.0f);
		move.M[11] = level + CLEAR * METRE - nodes.Pivots[i][2];
	}
}

}	// namespace GreenSilo


/*
 * The war factory. The two leaves of its gate run into their jambs. While a vehicle is built the hoist goes up and down in the shaft on its
 * three cables, and four arms weld round it; at rest the arms hang down the wall and the hoist waits at the bottom.
 */
namespace Factory {

inline constexpr float LEAF = 4.55f;				// Width of a leaf.
inline constexpr float HOIST_BUILT = 14.0f, HOIST_LOW = 11.65f, HOIST_RISE = 2.35f, HOIST_REST = 7.6f;
inline constexpr float CABLE_TOP = 16.05f, CABLE_FOOT = 0.48f;	// The foot: above the hoist.
inline constexpr float ARMS[4] = { 68.0f, 152.0f, 232.0f, 322.0f };	// Where they stand round the shaft, degrees.
inline constexpr float ARM_REST = 78.0f;


inline float Phase(Motion const & in)
{
	return Part(in.WorkTime / FACTORY_PERIOD);
}


// How bright an arm's arc burns, 0 .. 1.
inline float Arc(Motion const & in, int arm)
{
	float const p = Part(Phase(in) + 0.25f * float(arm));
	auto during = [p](float from, float to) { return Smooth(from, from + 0.02f, p) * (1.0f - Smooth(to - 0.02f, to, p)); };
	float const burns = in.Broken ? (arm % 2 == 0 ? during(0.0f, 0.28f) : 0.0f) : std::max(during(0.0f, 0.38f), during(0.55f, 0.72f));
	return burns * Smooth(0.85f, 1.0f, in.Work);
}


inline void Pose(NodeList const & nodes, Motion const & in, int i, std::string_view name, Mat34 & move)
{
	float const slide = LEAF * std::clamp(in.Door, 0.0f, 1.0f);
	if (name == "door_l" || name == "door_r") {
		move = Scaled(std::max(1.0f - slide / LEAF, 0.004f), 1.0f, 1.0f);
	} else if (name == "edge_l" || name == "edge_r") {
		move.M[3] = (name == "edge_l" ? -slide : slide) * METRE;
	} else if (name == "hoist" || name == "cables") {
		float const height = Mix(HOIST_REST, HOIST_LOW + HOIST_RISE * (0.5f - 0.5f * Turn(Phase(in) + 0.25f)), Smooth(0.0f, 1.0f, in.Work));
		if (name == "hoist") {
			move.M[11] = (height - HOIST_BUILT) * METRE;
		} else {
			move = Scaled(1.0f, 1.0f, (CABLE_TOP - height - CABLE_FOOT) / (CABLE_TOP - HOIST_BUILT - CABLE_FOOT));
		}
	} else if (name.starts_with("arm_")) {
		int const arm = std::clamp(name.back() - '0', 0, 3);
		float const p = Phase(in) + 0.25f * float(arm);
		float const work = Smooth(0.0f, 1.0f, in.Work);
		float const pitch = Mix(ARM_REST, -14.0f + 18.0f * std::sin(2.0f * GpuMeshPose::PI_F * p + 0.5f), work);
		move = Along(ARMS[arm] + 180.0f, GpuMeshPose::Multiply(Mat34::RotZ(Radians(12.0f * Turn(p) * work)), Mat34::RotY(Radians(pitch))));
	}
}

}	// namespace Factory


// The offshore platform: three fans, and the deck crane that swings slowly over the tanks.
namespace Platform {

inline constexpr float FAN_TURN = 1.2f;				// Seconds.
inline constexpr float CRANE_SWING = 11.0f;			// Degrees to either side ...
inline constexpr float CRANE_PERIOD = 26.0f;		// ... and back, seconds.


inline void Pose(Motion const & in, std::string_view name, Mat34 & move)
{
	if (name.starts_with("fan_")) {
		move = Mat34::RotZ(-2.0f * GpuMeshPose::PI_F * Part(in.Spin / FAN_TURN + 0.31f * float(name.back() - '0')));
	} else if (name == "crane" && !in.Broken) {
		move = Mat34::RotZ(Radians(CRANE_SWING * Turn(Part(in.Spin / CRANE_PERIOD))));
	}
}

}	// namespace Platform


/*
 * The machine shop. Four arms stand folded over the corners, breathing a little; for a repair they reach over the pad, work and weld in
 * turn, and fold up again. In the wreck they hang as they were hit.
 */
namespace Shop {

// How an arm stands, degrees and metres: the pedestal's turn and lift, boom, head, elbow, forearm up and across, and the ram's reach.
struct Stand
{
	float Yaw, Lift, Boom, Head, Elbow, Fore, Across, Ram;
};

inline constexpr Stand BUILT = { 0.0f, 0.14f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.10f };
inline constexpr Stand FOLDED[4] = {
	{ 8.0f, 0.14f, 102.0f, -52.0f, -84.0f, -28.0f, 0.0f, 0.10f },
	{ -8.0f, 0.18f, 104.0f, -50.0f, -82.0f, -26.0f, 0.0f, 0.10f },
	{ 6.0f, 0.20f, 105.0f, -50.0f, -82.0f, -26.0f, 0.0f, 0.10f },
	{ -6.0f, 0.12f, 102.0f, -52.0f, -84.0f, -28.0f, 0.0f, 0.10f },
};
inline constexpr Stand REACHING[4] = {
	{ -14.0f, 0.42f, 62.0f, -40.0f, -48.0f, -34.0f, 12.0f, 0.56f },
	{ -22.0f, 0.64f, 78.0f, -26.0f, -52.0f, -30.0f, 16.0f, 0.58f },
	{ 16.0f, 0.68f, 82.0f, -34.0f, -54.0f, -38.0f, -12.0f, 0.64f },
	{ 18.0f, 0.34f, 54.0f, -16.0f, -68.0f, -22.0f, -14.0f, 0.40f },
};
inline constexpr Stand HIT[4] = {
	{ 18.0f, 0.14f, 14.0f, -36.0f, -54.0f, -18.0f, 16.0f, 0.12f },
	{ -24.0f, 0.32f, 52.0f, -68.0f, -44.0f, -8.0f, -18.0f, 0.24f },
	{ 30.0f, 0.46f, 86.0f, -96.0f, -14.0f, 22.0f, 12.0f, 0.42f },
	{ -6.0f, 0.18f, 32.0f, -48.0f, -46.0f, -40.0f, -8.0f, 0.18f },
};
inline constexpr float SWING_YAW = 22.0f, SWING_LIFT = 0.16f, SWING_BOOM = 13.5f, SWING_HEAD = 16.0f, SWING_ELBOW = 20.0f,
	SWING_FORE = 16.0f, SWING_ACROSS = 12.0f, SWING_RAM = 0.22f;
inline constexpr float BREATH = 1.5f, BREATH_PERIOD = 6.0f * 900.0f / 220.0f / 15.0f;	// CAMACH_A.


inline int Arm(char side)
{
	return side == 'e' ? 0 : (side == 'n' ? 1 : (side == 'w' ? 2 : 3));
}


inline float Phase(Motion const & in, int arm)
{
	return Part(in.WorkTime / SHOP_PERIOD + 0.25f * float(arm));
}


inline float Arc(Motion const & in, int arm)
{
	float const p = Phase(in, arm);
	return Smooth(0.0f, 0.03f, p) * (1.0f - Smooth(0.47f, 0.5f, p)) * Smooth(0.9f, 1.0f, in.Work);
}


inline Stand Stands(Motion const & in, int arm)
{
	Stand const & rest = in.Broken ? HIT[arm] : FOLDED[arm];
	Stand const & over = REACHING[arm];
	float const work = Smooth(0.0f, 1.0f, in.Work);
	float const p = Phase(in, arm);
	float const s = Turn(p), c = Turn(p + 0.25f);
	float const breath = in.Broken ? 0.0f : BREATH * Turn(Part(in.Spin / BREATH_PERIOD + 0.25f * float(arm)));
	return Stand {
		Mix(rest.Yaw + breath, over.Yaw + SWING_YAW * s, work),
		Mix(rest.Lift, over.Lift + SWING_LIFT * c, work),
		Mix(rest.Boom + breath, over.Boom + SWING_BOOM * c, work),
		Mix(rest.Head, over.Head + SWING_HEAD * s, work),
		Mix(rest.Elbow, over.Elbow + SWING_ELBOW * c, work),
		Mix(rest.Fore, over.Fore + SWING_FORE * s, work),
		Mix(rest.Across, over.Across + SWING_ACROSS * c, work),
		Mix(rest.Ram, over.Ram + SWING_RAM * s, work) };
}


inline void Pose(Motion const & in, std::string_view name, Mat34 & move)
{
	if (name == "table") {
		if (!in.Broken) move = Mat34::RotZ(2.0f * GpuMeshPose::PI_F * in.Table);
		return;
	}
	size_t const cut = name.rfind('_');
	if (cut == std::string_view::npos || cut + 2 != name.size()) return;
	std::string_view const joint = name.substr(0, cut);
	int const arm = Arm(name.back());
	float const heading = 90.0f * float(arm) + 180.0f;
	Stand const at = Stands(in, arm);
	Mat34 turn = Mat34::Identity();
	if (joint == "slew") {
		turn = Mat34::RotZ(Radians(at.Yaw));
		turn.M[11] = (at.Lift - BUILT.Lift) * METRE;
	} else if (joint == "boom") {
		turn = Mat34::RotY(-Radians(at.Boom));
	} else if (joint == "head") {
		turn = Mat34::RotY(-Radians(at.Head));
	} else if (joint == "elbow") {
		turn = Mat34::RotY(-Radians(at.Elbow));
		turn.M[3] = (at.Ram - BUILT.Ram) * METRE;
	} else if (joint == "fore") {
		turn = GpuMeshPose::Multiply(Mat34::RotZ(Radians(at.Across)), Mat34::RotY(-Radians(at.Fore)));
	} else {
		return;
	}
	move = Along(heading, turn);
}

}	// namespace Shop


enum PieceType { PIECE_NONE, PIECE_BLUE_SILO, PIECE_GREEN_SILO, PIECE_FACTORY, PIECE_PLATFORM, PIECE_SHOP };


inline PieceType Piece(std::string_view id)
{
	if (id.starts_with("CAOSLO")) return PIECE_BLUE_SILO;
	if (id.starts_with("CASILO")) return PIECE_GREEN_SILO;
	if (id == "GAOLLW") return PIECE_FACTORY;
	if (id.starts_with("CAPLAT")) return PIECE_PLATFORM;
	if (id == "CAMACH") return PIECE_SHOP;
	return PIECE_NONE;
}


// What the green silo shows while no player holds it: the pictures of it were always about this full.
inline constexpr float UNCLAIMED_FILL = 0.7f;


// Poses the parts of one of these structures; false for any other.
inline bool Pose(std::string_view id, int count, int const * parents, float const (*pivots)[3], char const * const * names, Motion const & in, Mat34 * world)
{
	PieceType const piece = Piece(id);
	if (piece == PIECE_NONE || parents == nullptr || pivots == nullptr || names == nullptr) return false;
	NodeList const nodes { count, pivots, names };
	for (int i = 0; i < count; ++i) {
		std::string_view const name(names[i] != nullptr ? names[i] : "");
		Mat34 move = Mat34::Identity();
		switch (piece) {
			case PIECE_BLUE_SILO: BlueSilo::Pose(nodes, in, i, name, move); break;
			case PIECE_GREEN_SILO: GreenSilo::Pose(nodes, in, i, name, move); break;
			case PIECE_FACTORY: Factory::Pose(nodes, in, i, name, move); break;
			case PIECE_PLATFORM: Platform::Pose(in, name, move); break;
			default: Shop::Pose(in, name, move); break;
		}
		for (int axis = 0; axis < 3; ++axis) move.M[4 * axis + 3] += pivots[i][axis];
		int const p = parents[i];
		world[i] = (p >= 0 && p < i) ? GpuMeshPose::Multiply(world[p], move) : move;
	}
	return true;
}

}	// namespace MeshPieces
