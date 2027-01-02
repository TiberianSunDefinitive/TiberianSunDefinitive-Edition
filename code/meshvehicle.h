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
#include <cstdint>
#include <cstring>

/*
 * Poses of the real-time 3D machines that are no two-legged walkers: anything that stands on a hull (RIG_VEHICLE: tanks,
 * hovercraft, aircraft) and the four-legged Mammoth Mk. II and Cyborg Reaper (RIG_MAMMOTH, RIG_REAPER). The hull's place comes
 * ready from the drawer, the matrix its 1999 voxel would be drawn with, so the model stands where the voxel does. What moves on
 * it, and the feet under it, follow the ground the drawn machine really covers. Presentation only, no engine or bgfx types,
 * unit-tested.
 */
namespace GpuMeshPose {

/*
 * What the nodes of a RIG_VEHICLE model are, by their names. A node of any other name rides with its parent.
 *   turret            turns with the game's turret; without one, as on the Artillery until it has deployed (meshdeploy.h), it lies still
 *   cradle            elevates with the gun's pitch on the hull or turret; a barrel under it recoils straight back without pitching again
 *   barrel            pitches about its pivot's Y axis (unless parented to cradle) and runs back at a shot
 *   elev_sleeve, elev_rod  twin equilibrator cylinders tracking between the hull/turret eye and the cradle fork in XZ
 *   wheel_*           rolls about its pivot's Y axis by the ground covered
 *   steer_l, steer_r  yaw while the machine turns
 *   fan_*             spin about their pivot's Z axis
 *   tailfan_*         spin about their pivot's Y axis, as a wheel stands
 *   drum_u, drum_l    a crusher's two rollers, turning about their pivots' Y axes against each other (rollerfx.h)
 *   harv_rake, stock_rake   GDI and Nod intake hinges carrying a conveyor
 *   ore_green_a/b, ore_blue_a/b  two alternating loads in the field's color
 *   flash*            a joint without geometry where a muzzle flame would stand
 */
enum NodeRole : uint8_t
{
	ROLE_RIDE,
	ROLE_TURRET,
	ROLE_CRADLE,
	ROLE_BARREL,
	ROLE_ELEV_SLEEVE,
	ROLE_ELEV_ROD,
	ROLE_WHEEL,
	ROLE_STEER,
	ROLE_FAN,
	ROLE_TAILFAN,
	ROLE_DRUM_UPPER,
	ROLE_DRUM_LOWER,
	ROLE_RAKE,
	ROLE_STOCK_RAKE,
	ROLE_GREEN_A,
	ROLE_GREEN_B,
	ROLE_BLUE_A,
	ROLE_BLUE_B,
	ROLE_FLASH,
	ROLE_PICKUP,		// The Orca harvester's collector,
	ROLE_VANES,			// the vanes under its lift fans
	ROLE_CARRIAGE		// and the axles its wheels hang on.
};

inline bool Name_Starts(char const * name, char const * with)
{
	return std::strncmp(name, with, std::strlen(with)) == 0;
}

inline bool Name_Equals_CI(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) {
		return false;
	}
	while (*a != '\0' && *b != '\0') {
		char ca = *a++;
		char cb = *b++;
		if (ca >= 'A' && ca <= 'Z') ca = char(ca - 'A' + 'a');
		if (cb >= 'A' && cb <= 'Z') cb = char(cb - 'A' + 'a');
		if (ca != cb) {
			return false;
		}
	}
	return *a == *b;
}

inline bool Is_Transport_Door_Node(char const * name)
{
	return Name_Equals_CI(name, "ramp")
		|| Name_Equals_CI(name, "rear_door")
		|| Name_Equals_CI(name, "door")
		|| Name_Equals_CI(name, "hatch")
		|| Name_Equals_CI(name, "rear_ramp")
		|| Name_Equals_CI(name, "rear_hatch")
		|| Name_Equals_CI(name, "front_ramp")
		|| Name_Equals_CI(name, "front_door")
		|| Name_Equals_CI(name, "bow_ramp");
}

inline NodeRole Node_Role(char const * name)
{
	if (std::strcmp(name, "turret") == 0) {
		return ROLE_TURRET;
	}
	if (std::strcmp(name, "cradle") == 0) {
		return ROLE_CRADLE;
	}
	if (std::strcmp(name, "barrel") == 0) {
		return ROLE_BARREL;
	}
	if (std::strcmp(name, "elev_sleeve") == 0) {
		return ROLE_ELEV_SLEEVE;
	}
	if (std::strcmp(name, "elev_rod") == 0) {
		return ROLE_ELEV_ROD;
	}
	if (Name_Starts(name, "wheel_")) {
		return ROLE_WHEEL;
	}
	if (std::strcmp(name, "steer_l") == 0 || std::strcmp(name, "steer_r") == 0) {
		return ROLE_STEER;
	}
	if (Name_Starts(name, "fan_")) {
		return ROLE_FAN;
	}
	if (Name_Starts(name, "tailfan_")) {
		return ROLE_TAILFAN;
	}
	if (std::strcmp(name, "drum_u") == 0) {
		return ROLE_DRUM_UPPER;
	}
	if (std::strcmp(name, "drum_l") == 0) {
		return ROLE_DRUM_LOWER;
	}
	if (std::strcmp(name, "harv_rake") == 0) {
		return ROLE_RAKE;
	}
	if (std::strcmp(name, "stock_rake") == 0) {
		return ROLE_STOCK_RAKE;
	}
	if (std::strcmp(name, "ore_green_a") == 0) {
		return ROLE_GREEN_A;
	}
	if (std::strcmp(name, "ore_green_b") == 0) {
		return ROLE_GREEN_B;
	}
	if (std::strcmp(name, "ore_blue_a") == 0) {
		return ROLE_BLUE_A;
	}
	if (std::strcmp(name, "ore_blue_b") == 0) {
		return ROLE_BLUE_B;
	}
	if (std::strcmp(name, "pickup") == 0) {
		return ROLE_PICKUP;
	}
	if (std::strcmp(name, "vanes_f") == 0 || std::strcmp(name, "vanes_a") == 0) {
		return ROLE_VANES;
	}
	if (std::strcmp(name, "carriage") == 0) {
		return ROLE_CARRIAGE;
	}
	return Name_Starts(name, "flash") ? ROLE_FLASH : ROLE_RIDE;
}

inline constexpr int FAN_BLADES = 12;		// The closest blades of nearly every fan in a ring,
inline constexpr int ROTOR_BLADES = 5;		// and those of a rotor in the open, the Harpy's.

// A lift duct: the ring round a fan that lies flat. Its jet comes out of the mouth on the ring's underside.
struct Duct
{
	int Node = -1;							// The fan's.
	float Down = 0.0f;						// From the fan's hub to the ring's lower edge.
	float Radius = 0.0f;
};

// What the loader measures of a RIG_VEHICLE model once.
struct VehicleParts
{
	NodeRole Role[RIG_NODES_MAX] = {};
	float Radius[RIG_NODES_MAX] = {};		// A wheel's, mesh units.
	float Side[RIG_NODES_MAX] = {};			// How far left of the hull's middle a wheel or a fan stands; an axle pair in one node: 0.
	bool ReverseRotor[RIG_NODES_MAX] = {};
	float Wheelbase = 0.0f;					// From the steered wheels to the others.
	bool WheelsSteer = false;				// No steering nodes: its wheels are turned each by itself (Wheel_Angle).
	float Ahead[RIG_NODES_MAX] = {};		// How far ahead of the hull's middle a wheel stands,
	bool Whole[RIG_NODES_MAX] = {};			// and whether the node is an axle with both its wheels.
	float RearAxle = 0.0f;					// Where the wheels behind the middle stand, on the mean.
	float BeltY[2] = {};					// Middle of the left and the right belt, left positive.
	float BeltSign[2] = { 1.0f, 1.0f };		// 1 = the links' way runs back along the ground, -1 = forward.
	float BeltPitch = 0.0f;					// 0 = no belts.
	bool HasTurret = false;
	bool HasCradle = false;
	int EmpNode = -1;
	int CradleNode = -1;
	int ElevSleeveNode = -1;
	int ElevRodNode = -1;
	bool HasBarrel = false;
	bool HasFans = false;
	bool HasDrums = false;
	bool HasConveyor = false;
	bool HasRotor = false;					// A fan that lies flat with no ring round it. It stands still while its machine stands.
	bool HasTransportDoor = false;			// Optional rear ramp / door hinge node(s) mounted on the hull.
	unsigned TransportDoorNodes = 0u;		// Bitmask of hull-mounted rear door/ramp nodes rotated by TransportDoor.
	int Blades = FAN_BLADES;
	float Low = 0.0f;						// Its lowest point as it stands, from the draw point.
	float MidX = 0.0f;						// The middle of its outline from above, without its rotors, from the draw point.
	float MidY = 0.0f;
	// Ground-contact footprint (belts or wheels), mesh units; left positive.
	float ContactRearX = 0.0f;
	float ContactFrontX = 0.0f;
	float ContactLeftY = 0.0f;
	float ContactRightY = 0.0f;
	float ContactWidth = 0.0f;
	bool HasContact = false;
	static constexpr int DUCTS_MAX = 4;
	Duct Ducts[DUCTS_MAX];					// In the order of the model's nodes.
	int DuctCount = 0;
};

// The bounds of a centred rotor with odd blade count can lie either side of the mast.
inline bool Is_Open_Rotor(char const * node)
{
	return std::strcmp(node, "fan_main4") == 0 || std::strcmp(node, "fan_main5") == 0
		|| std::strcmp(node, "fan_fore3") == 0 || std::strcmp(node, "fan_aft3") == 0;
}

/*
 * The lift ducts of a model: its fans that lie flat (fan_*, not the one in the tail) and how far under each the ring round it ends.
 * The ring is what the machine has round the fan's rim; its lower edge is taken over eight parts of the round and is the third
 * highest of them, so that neither a strut below the ring nor a gap in it is taken for the edge. A fan with nothing round it is a
 * rotor: it blows no jet.
 */
template<class NameAt, class Vertex>
inline void Measure_Ducts(int count, float const (*base)[3], NameAt name, Vertex const * verts, size_t vert_count, VehicleParts & out)
{
	for (int n = 0; n < count && out.DuctCount < VehicleParts::DUCTS_MAX; ++n) {
		if (out.Role[n] != ROLE_FAN || std::strcmp(name(n), "fan_tail") == 0) {
			continue;
		}
		// Named open rotors can overlap the fuselage or each other without becoming lift ducts.
		if (Is_Open_Rotor(name(n))) {
			out.HasRotor = true;
			out.Blades = name(n)[std::strlen(name(n)) - 1] - '0';
			out.ReverseRotor[n] = std::strcmp(name(n), "fan_aft3") == 0;
			continue;
		}
		Duct duct;
		duct.Node = n;
		for (size_t i = 0; i < vert_count; ++i) {
			if (int(verts[i].NodeIdx) == n) {
				duct.Radius = std::max(duct.Radius, std::hypot(verts[i].Pos[0], verts[i].Pos[1]));
			}
		}
		float edge[8] = {};
		for (size_t i = 0; i < vert_count; ++i) {
			int const m = int(verts[i].NodeIdx);
			if (m >= count || out.Role[m] == ROLE_FAN || out.Role[m] == ROLE_TAILFAN) {
				continue;
			}
			float const x = base[m][0] + verts[i].Pos[0] - base[n][0];
			float const y = base[m][1] + verts[i].Pos[1] - base[n][1];
			float const out_by = std::hypot(x, y);
			if (out_by < 0.8f * duct.Radius || out_by > 1.15f * duct.Radius + 0.5f) {
				continue;
			}
			int const part = int(std::floor((std::atan2(y, x) / PI_F + 1.0f) * 4.0f)) & 7;
			edge[part] = std::max(edge[part], base[n][2] - base[m][2] - verts[i].Pos[2]);
		}
		std::sort(edge, edge + 8);
		duct.Down = edge[2];
		if (duct.Down <= 0.0f) {
			out.HasRotor = true;
			out.Blades = ROTOR_BLADES;
			continue;
		}
		out.Ducts[out.DuctCount++] = duct;
	}
}

/*
 * Reads the parts off the nodes and the vertices (Pos relative to its node, NodeIdx). ways holds three floats a vertex, or is
 * null for a model without belts; pitch is the length of a link.
 */
template<class NameAt, class Vertex>
inline void Measure_Vehicle(int count, int const * parents, float const (*pivots)[3], NameAt name, Vertex const * verts, size_t vert_count,
	float const * ways, float pitch, VehicleParts & out)
{
	out = VehicleParts();
	float base[RIG_NODES_MAX][3] = {};
	count = std::min(count, RIG_NODES_MAX);
	for (int n = 0; n < count; ++n) {
		out.Role[n] = (n == 0) ? ROLE_RIDE : Node_Role(name(n));
		out.HasTurret = out.HasTurret || out.Role[n] == ROLE_TURRET;
		if (Name_Starts(name(n), "coil") || Name_Starts(name(n), "shield")) {
			out.EmpNode = n;
		} else if (out.EmpNode < 0 && (out.Role[n] == ROLE_TURRET || Name_Starts(name(n), "dish"))) {
			out.EmpNode = n;
		}
		if (out.Role[n] == ROLE_CRADLE && out.CradleNode < 0) {
			out.HasCradle = true;
			out.CradleNode = n;
		} else if (out.Role[n] == ROLE_ELEV_SLEEVE && out.ElevSleeveNode < 0) {
			out.ElevSleeveNode = n;
		} else if (out.Role[n] == ROLE_ELEV_ROD && out.ElevRodNode < 0) {
			out.ElevRodNode = n;
		}
		out.HasBarrel = out.HasBarrel || out.Role[n] == ROLE_BARREL;
		out.HasFans = out.HasFans || out.Role[n] == ROLE_FAN || out.Role[n] == ROLE_TAILFAN;
		out.HasConveyor = out.HasConveyor || out.Role[n] == ROLE_RAKE || out.Role[n] == ROLE_STOCK_RAKE;
		out.HasDrums = out.HasDrums || out.Role[n] == ROLE_DRUM_UPPER || out.Role[n] == ROLE_DRUM_LOWER;
		for (int k = 0; k < 3; ++k) {
			base[n][k] = pivots[n][k] + ((parents[n] >= 0) ? base[parents[n]][k] : 0.0f);
		}
	}
	for (int n = 1; n < count; ++n) {
		if (out.Role[n] != ROLE_RIDE || !Is_Transport_Door_Node(name(n))) {
			continue;
		}
		bool hull_mounted = true;
		int anc = parents[n];
		for (int guard = 0; anc >= 0 && anc < count && guard < RIG_NODES_MAX; ++guard) {
			if (out.Role[anc] != ROLE_RIDE) {
				hull_mounted = false;
				break;
			}
			anc = parents[anc];
		}
		if (hull_mounted) {
			out.TransportDoorNodes |= (1u << unsigned(n));
			out.HasTransportDoor = true;
		}
	}

	float lo[RIG_NODES_MAX];
	float hi[RIG_NODES_MAX];
	std::fill(lo, lo + RIG_NODES_MAX, 1.0e9f);
	std::fill(hi, hi + RIG_NODES_MAX, -1.0e9f);
	float ground[2] = { 1.0e9f, 1.0e9f };		// Lowest link of each belt.
	double belt_y[2] = {};
	int belt_n[2] = {};
	float low = 1.0e9f;
	float plan[4] = { 1.0e9f, 1.0e9f, -1.0e9f, -1.0e9f };
	auto const Is_Link = [ways](size_t i) {
		return ways != nullptr && (ways[i * 3] != 0.0f || ways[i * 3 + 1] != 0.0f || ways[i * 3 + 2] != 0.0f);
	};
	for (size_t i = 0; i < vert_count; ++i) {
		int const n = int(verts[i].NodeIdx);
		if (n >= count) {
			continue;
		}
		out.Radius[n] = std::max(out.Radius[n], std::hypot(verts[i].Pos[0], verts[i].Pos[2]));
		float const y = base[n][1] + verts[i].Pos[1];
		lo[n] = std::min(lo[n], y);
		hi[n] = std::max(hi[n], y);
		low = std::min(low, base[n][2] + verts[i].Pos[2]);
		if (out.Role[n] != ROLE_FAN && out.Role[n] != ROLE_TAILFAN) {
			float const x = base[n][0] + verts[i].Pos[0];
			plan[0] = std::min(plan[0], x);
			plan[1] = std::min(plan[1], y);
			plan[2] = std::max(plan[2], x);
			plan[3] = std::max(plan[3], y);
		}
		if (Is_Link(i)) {
			int const belt = (y > 0.0f) ? 0 : 1;
			ground[belt] = std::min(ground[belt], base[n][2] + verts[i].Pos[2]);
			belt_y[belt] += double(y);
			belt_n[belt]++;
		}
	}

	out.Low = (low < 1.0e9f) ? low : 0.0f;
	if (plan[2] >= plan[0]) {
		out.MidX = 0.5f * (plan[0] + plan[2]);
		out.MidY = 0.5f * (plan[1] + plan[3]);
	}
	Measure_Ducts(count, base, name, verts, vert_count, out);

	float steered = 0.0f;
	float driven = 0.0f;
	int steer_count = 0;
	int driven_count = 0;
	int paired_count = 0;
	int rear_count = 0;
	for (int n = 0; n < count; ++n) {
		if (hi[n] >= lo[n]) {
			out.Side[n] = 0.5f * (lo[n] + hi[n]);
			// Both wheels of an axle in one node, or one in the middle.
			if (std::fabs(out.Side[n]) < 0.5f || Is_Open_Rotor(name(n))) {
				out.Side[n] = 0.0f;
			}
		}
		if (out.Role[n] == ROLE_WHEEL) {
			out.Ahead[n] = base[n][0];
			out.Whole[n] = lo[n] < -2.5f && hi[n] > 2.5f;
			paired_count += (out.Whole[n] || std::fabs(out.Side[n]) > 2.5f) ? 1 : 0;
			if (base[n][0] < 0.0f) {
				out.RearAxle += base[n][0];
				rear_count++;
			}
		}
		if (out.Role[n] == ROLE_STEER) {
			steered += base[n][0];
			steer_count++;
		} else if (out.Role[n] == ROLE_WHEEL && (parents[n] < 0 || out.Role[parents[n]] != ROLE_STEER)) {
			driven += base[n][0];
			driven_count++;
		}
	}
	out.RearAxle /= float(std::max(rear_count, 1));
	if (steer_count > 0) {
		float const apart = steered / float(steer_count) - ((driven_count > 0) ? driven / float(driven_count) : 0.0f);
		out.Wheelbase = (std::fabs(apart) > 4.0f) ? apart : std::copysign(20.0f, apart);
	}

	// The run on the ground goes backward under a machine that drives forward, whichever way round the model counts its links.
	float belt_lo_y[2] = { 1.0e9f, 1.0e9f };
	float belt_hi_y[2] = { -1.0e9f, -1.0e9f };
	float belt_min_x = 1.0e9f;
	float belt_max_x = -1.0e9f;
	bool have_belt_patch = false;
	if (ways != nullptr && pitch > 0.0f && belt_n[0] + belt_n[1] > 0) {
		out.BeltPitch = pitch;
		double along[2] = {};
		for (size_t i = 0; i < vert_count; ++i) {
			int const n = int(verts[i].NodeIdx);
			if (n >= count || !Is_Link(i)) {
				continue;
			}
			float const px = base[n][0] + verts[i].Pos[0];
			float const py = base[n][1] + verts[i].Pos[1];
			float const pz = base[n][2] + verts[i].Pos[2];
			int const belt = (py > 0.0f) ? 0 : 1;
			if (pz < ground[belt] + 0.35f * pitch) {
				along[belt] += double(ways[i * 3]);
				belt_lo_y[belt] = std::min(belt_lo_y[belt], py);
				belt_hi_y[belt] = std::max(belt_hi_y[belt], py);
				belt_min_x = std::min(belt_min_x, px);
				belt_max_x = std::max(belt_max_x, px);
				have_belt_patch = true;
			}
		}
		for (int belt = 0; belt < 2; ++belt) {
			out.BeltY[belt] = (belt_n[belt] > 0) ? float(belt_y[belt] / double(belt_n[belt])) : 0.0f;
			out.BeltSign[belt] = (along[belt] > 0.0) ? -1.0f : 1.0f;
		}
	}
	// Road wheels in a belt and those of a machine on a single track stay as they are.
	out.WheelsSteer = steer_count == 0 && paired_count > 0 && (out.BeltPitch <= 0.0f || out.HasConveyor);
	// A conveyor moves on the rake. Its links leave no tracks on the ground.
	if (have_belt_patch && !out.HasConveyor) {
		out.HasContact = true;
		out.ContactRearX = belt_min_x;
		out.ContactFrontX = belt_max_x;
		out.ContactLeftY = (belt_hi_y[0] >= belt_lo_y[0]) ? 0.5f * (belt_lo_y[0] + belt_hi_y[0]) : out.BeltY[0];
		out.ContactRightY = (belt_hi_y[1] >= belt_lo_y[1]) ? 0.5f * (belt_lo_y[1] + belt_hi_y[1]) : out.BeltY[1];
		int w_count = 0;
		float w_sum = 0.0f;
		for (int belt = 0; belt < 2; ++belt) {
			if (belt_hi_y[belt] >= belt_lo_y[belt]) {
				w_sum += std::max(belt_hi_y[belt] - belt_lo_y[belt], 1.0f);
				++w_count;
			}
		}
		out.ContactWidth = (w_count > 0) ? (w_sum / float(w_count)) : 2.0f;
	} else {
		float left_sum = 0.0f, right_sum = 0.0f, w_sum = 0.0f;
		int left_n = 0, right_n = 0, w_n = 0;
		float wx_min = 1.0e9f, wx_max = -1.0e9f;
		bool any_wheel = false;
		for (int n = 0; n < count; ++n) {
			if (out.Role[n] != ROLE_WHEEL || hi[n] < lo[n]) {
				continue;
			}
			float const bottom = base[n][2] - out.Radius[n];
			if (bottom > out.Low + 2.5f) {
				continue;
			}
			any_wheel = true;
			wx_min = std::min(wx_min, base[n][0]);
			wx_max = std::max(wx_max, base[n][0]);
			float const span = hi[n] - lo[n];
			if (std::fabs(out.Side[n]) < 0.5f && span > 6.0f) {
				float l_lo = 1.0e9f, l_hi = -1.0e9f, r_lo = 1.0e9f, r_hi = -1.0e9f;
				for (size_t i = 0; i < vert_count; ++i) {
					if (int(verts[i].NodeIdx) != n) {
						continue;
					}
					float const py = base[n][1] + verts[i].Pos[1];
					if (py > 0.0f) { l_lo = std::min(l_lo, py); l_hi = std::max(l_hi, py); }
					else { r_lo = std::min(r_lo, py); r_hi = std::max(r_hi, py); }
				}
				if (l_hi >= l_lo) { left_sum += 0.5f * (l_lo + l_hi); ++left_n; w_sum += std::max(l_hi - l_lo, 1.0f); ++w_n; }
				if (r_hi >= r_lo) { right_sum += 0.5f * (r_lo + r_hi); ++right_n; w_sum += std::max(r_hi - r_lo, 1.0f); ++w_n; }
			} else if (out.Side[n] > 0.5f) {
				left_sum += out.Side[n]; ++left_n; w_sum += std::max(span, 1.0f); ++w_n;
			} else if (out.Side[n] < -0.5f) {
				right_sum += out.Side[n]; ++right_n; w_sum += std::max(span, 1.0f); ++w_n;
			} else {
				w_sum += std::max(span, 1.0f); ++w_n;
			}
		}
		if (any_wheel) {
			out.HasContact = true;
			out.ContactRearX = wx_min;
			out.ContactFrontX = wx_max;
			out.ContactLeftY = (left_n > 0) ? (left_sum / float(left_n)) : 0.0f;
			out.ContactRightY = (right_n > 0) ? (right_sum / float(right_n)) : 0.0f;
			out.ContactWidth = (w_n > 0) ? (w_sum / float(w_n)) : 2.0f;
		}
	}
}

// k times as long in the direction (x, z), and as it was across it.
inline Mat34 Stretch_XZ(float x, float z, float k)
{
	float const length = std::max(std::hypot(x, z), 1.0e-6f);
	x /= length;
	z /= length;
	k -= 1.0f;
	Mat34 r = { { 1.0f + k * x * x, 0, k * x * z, 0,  0, 1, 0, 0,  k * x * z, 0, 1.0f + k * z * z, 0 } };
	return r;
}

/*
 * The ground a drawn machine has covered. A wheel or a belt y mesh units left of the middle has rolled Dist - Turned * y, so the
 * two sides run differently in a turn and against each other in one on the spot.
 */
struct GroundCovered
{
	double Dist = 0.0;			// Along the machine's heading, forward positive, mesh units.
	double Turned = 0.0;		// Turned to the left, radians, never wrapped.
	double Held[2] = {};		// What the left and the right belt show less than they have run (DriveMotion::Hold_Belts), mesh units.

	double At(float y) const
	{
		return Dist - Turned * double(y);
	}
};

// Both houses use HARV, including its temporary HORV graphic at the refinery.
inline char const * Harvester_Look(char const * model, bool nod)
{
	if (std::strcmp(model, "HARV") == 0) {
		return nod ? "NHARV" : model;
	}
	if (std::strcmp(model, "HORV") == 0) {
		return nod ? "NHORV" : model;
	}
	return nullptr;
}

// The model of the tank that an emptied harvester lacks.
inline char const * Harvester_Tank(char const * empty)
{
	if (std::strcmp(empty, "HORV") == 0) {
		return "HARV_TANK";
	}
	return std::strcmp(empty, "NHORV") == 0 ? "NHARV_TANK" : nullptr;
}

// Two scoops per cycle. The chain stops at its current link when the rake lifts.
struct HarvestMotion
{
	float Reach = 0.0f;
	float Turn = 0.0f;
	bool Gathering = false;
	bool Blue = false;

	void Advance(double ms, bool working, bool blue)
	{
		if (ms <= 0.0) {
			return;
		}
		Gathering = working;
		Blue = working && blue;
		float const step = float(ms / 300.0);
		Reach = std::clamp(Reach + (working ? step : -step), 0.0f, 1.0f);
		if (working) {
			Turn = std::fmod(Turn + 2.0f * PI_F * float(ms / 1600.0), 2.0f * PI_F);
		}
	}

	float Rake(bool stock) const
	{
		float const bite = std::sin(2.0f * Turn);
		return stock ? Reach * (-0.02f + 0.095f * bite) : -0.16f + Reach * (0.07f + 0.125f * bite);
	}

	// The crystal pivots mark the pickup point. Each batch travels twelve links up the tray.
	Mat34 Crystals(NodeRole role, bool stock) const
	{
		bool const blue = role == ROLE_BLUE_A || role == ROLE_BLUE_B;
		if (!Gathering || Blue != blue) {
			return Mat34{};
		}
		bool const second = role == ROLE_GREEN_B || role == ROLE_BLUE_B;
		float const phase = std::fmod(Turn / (2.0f * PI_F) + (second ? 0.5f : 0.0f), 1.0f);
		float size = Reach * std::min(1.0f, 6.0f * std::min(phase, 1.0f - phase));
		// The stock truck feeds under a low overhang. Crush the load as it enters the throat.
		if (stock) {
			size *= std::clamp(1.0f - 2.4f * (phase - 0.41f), 0.25f, 1.0f);
		}
		Mat34 m = Mat34::Translation((stock ? -6.9f : -5.7f) * phase, 0.0f, (stock ? 3.53f : 3.75f) * phase);
		m.M[0] = m.M[5] = m.M[10] = size;
		return m;
	}

	float Belt() const
	{
		float const links = 12.0f * Turn / (2.0f * PI_F);
		return links - std::floor(links);
	}
};

struct VehiclePoseInput
{
	float EmpCharge = -1.0f;			// 0 .. 1; under 0 it has none.
	float EmpKick = 0.0f;
	Mat34 Hull = Mat34::Identity();		// Of the hull's voxel, from the draw point (Unit_Draw_Voxel's main_matrix).
	Mat34 Turret = Mat34::Identity();	// Of the turret's voxel, whose origin is on the turret's axis.
	bool HasTurret = false;				// Without one the turret node stays as the model has it.
	float TurretX = 0.0f;				// Where that axis is on the hull (art.ini TurretOffset, mesh units).
	float BarrelPitchRad = 0.0f;		// Upward positive, against the turret.
	float BarrelBack = 0.0f;			// The barrel's run back, mesh units.
	GroundCovered Ground;
	HarvestMotion Harvest;
	float SteerRad = 0.0f;				// Of the steered wheels, to the left positive.
	float Bend = 0.0f;					// Of the curve it drives (DriveMotion::Bend), for wheels that have no steering nodes,
	bool BothEnds = false;				// which turn at both ends of a machine that the game turns on the spot.
	float FanRad = 0.0f;
	float DrumRad = 0.0f;				// Of the crusher's drums, in the way they work.
	float PickupRad = 0.0f;				// AirHarv::Flight_Parts.
	float VaneRad = 0.0f;
	float WheelLift = 0.0f;
	float WheelRise[RIG_NODES_MAX] = {};	// Of each wheel by itself, over uneven ground (hullrest.h).
	float TransportDoor = 0.0f;			// 0 closed .. 1 fully lowered ramp / door (visual-only).
	float TransportDoorOpenRad = 0.0f;	// Hull-specific full-open RotY angle (radians; negative folds aft & down, positive folds forward & down; 0 = -TRANSPORT_DOOR_OPEN_RAD).
};

// The Mobile EMP's coil climbs out of its well as it charges and is thrown down by the pulse. The well hides its foot up to 2.4 mesh units.
inline constexpr float EMP_COIL_DOWN = -3.5f;
inline constexpr float EMP_COIL_UP = 1.5f;
inline constexpr float EMP_COIL_FALL = 0.12f;		// Seconds.

inline constexpr float TRANSPORT_DOOR_OPEN_RAD = 108.0f * (PI_F / 180.0f);
inline constexpr float TRANSPORT_DOOR_MIN_OPEN_RAD = -125.0f * (PI_F / 180.0f);
inline constexpr float TRANSPORT_DOOR_MAX_OPEN_RAD = -85.0f * (PI_F / 180.0f);
inline constexpr float TRANSPORT_DOOR_FRONT_MIN_OPEN_RAD = 25.0f * (PI_F / 180.0f);
inline constexpr float TRANSPORT_DOOR_FRONT_MAX_OPEN_RAD = 125.0f * (PI_F / 180.0f);

// Ground-contact full-open RotY angle (negative, folding aft and down onto GroundZ + 0.25) matching shaderfx.cpp's rear ramp geometry.
inline float Transport_Door_Full_Open_Rad(float hinge_z, float top_z, float ground_z)
{
	float const ramp_len = std::max(top_z - hinge_z, 4.5f);
	float const drop_z = std::max(hinge_z - (ground_z + 0.25f), 0.20f);
	float const max_drop_rad = 0.5f * PI_F + std::asin(std::clamp(drop_z / ramp_len, 0.02f, 0.78f));
	return std::clamp(-max_drop_rad, TRANSPORT_DOOR_MIN_OPEN_RAD, TRANSPORT_DOOR_MAX_OPEN_RAD);
}

inline float Transport_Door_Rad(float open, float full_open_rad = -TRANSPORT_DOOR_OPEN_RAD)
{
	float const target = (full_open_rad > 0.0f)
		? std::clamp(full_open_rad, TRANSPORT_DOOR_FRONT_MIN_OPEN_RAD, TRANSPORT_DOOR_FRONT_MAX_OPEN_RAD)
		: std::clamp(full_open_rad, TRANSPORT_DOOR_MIN_OPEN_RAD, TRANSPORT_DOOR_MAX_OPEN_RAD);
	return target * std::clamp(open, 0.0f, 1.0f);
}

// Where a rolling thing of that size stands, 0 .. 1 of a turn or of a link.
inline float Share_Of(double covered, double length)
{
	double const turns = covered / std::max(length, 1.0e-3);
	return float(turns - std::floor(turns));
}

// How far each belt's links are on their way to the next one's place, left and right, 0 .. 1.
inline void Belt_Phases(VehicleParts const & parts, GroundCovered const & ground, float out[2])
{
	for (int belt = 0; belt < 2; ++belt) {
		double const shown = ground.At(parts.BeltY[belt]) - ground.Held[belt];
		out[belt] = (parts.BeltPitch > 0.0f) ? Share_Of(double(parts.BeltSign[belt]) * shown, double(parts.BeltPitch)) : 0.0f;
	}
}

/*
 * The curve a machine rolls round in where the game turns it on the spot (driveturn.h), mesh units. On belts the inner one all but stands.
 * On wheels they are hard over; the axle that cannot slide sideways is taken near the middle, for a machine that went round its real rear
 * axle would come out of the turn far ahead of its place in the game. parts is null for one that has no model.
 */
inline constexpr float WHEEL_CIRCLE = 14.0f;
inline constexpr float WHEEL_AXLE = 5.0f;

inline void Turning_Circle(VehicleParts const * parts, bool on_wheels, float & radius, float & axle)
{
	bool const belts = (parts != nullptr && parts->HasContact) ? parts->BeltPitch > 0.0f && !parts->HasConveyor : !on_wheels;
	float const gauge = (belts && parts != nullptr && parts->HasContact) ? std::fabs(parts->BeltY[0] - parts->BeltY[1]) : 18.0f;
	radius = belts ? std::clamp(0.66f * gauge, 9.0f, 13.0f) : WHEEL_CIRCLE;
	axle = belts ? 0.0f : WHEEL_AXLE;
}

/*
 * How far a wheel without a steering node is turned to the left on a curve, bend being 1 / its radius, to the left positive: along its own
 * circle about the point the machine goes round. A road vehicle goes round its rear axle and steers in front. One that can turn in its
 * own length steers at both ends. An axle in one piece swings its wheels fore and aft, so it turns less.
 */
inline constexpr float WHEEL_LOCK = 0.66f;
inline constexpr float WHEEL_LOCK_REAR = 0.38f;
inline constexpr float WHEEL_LOCK_WHOLE = 0.26f;

inline float Wheel_Angle(VehicleParts const & parts, int n, float bend, bool both_ends)
{
	if (!parts.WheelsSteer || bend == 0.0f || (!both_ends && parts.Ahead[n] <= 0.0f)) {
		return 0.0f;
	}
	float const ahead = parts.Ahead[n] - (both_ends ? -WHEEL_AXLE : parts.RearAxle);
	float const beside = std::max(1.0f - bend * parts.Side[n], 0.35f);
	float const lock = parts.Whole[n] ? WHEEL_LOCK_WHOLE : (parts.Ahead[n] > 0.0f) ? WHEEL_LOCK : WHEEL_LOCK_REAR;
	return std::clamp(std::atan(bend * ahead / beside), -lock, lock);
}

inline void Vehicle_Belt_Phases(VehicleParts const & parts, VehiclePoseInput const & in, float out[2])
{
	if (parts.HasConveyor) {
		out[0] = out[1] = in.Harvest.Belt();
	} else {
		Belt_Phases(parts, in.Ground, out);
	}
}

inline void Evaluate_Vehicle_Nodes(VehicleParts const & parts, float const (*pivots)[3], int const * parents, int count, VehiclePoseInput const & in, Mat34 * out_world)
{
	for (int n = 0; n < count && n < RIG_NODES_MAX; ++n) {
		Mat34 const joint = Mat34::Translation(pivots[n][0], pivots[n][1], pivots[n][2]);
		Mat34 const & parent = (parents[n] >= 0) ? out_world[parents[n]] : in.Hull;
		switch (parts.Role[n]) {
			case ROLE_TURRET:
				if (in.HasTurret) {
					// The game's own turret matrix, taken to this node's place on the hull: it turns about the axis the voxel turns about. The
					// Tick Tank's turret hangs on its base, so its own pivot says only where it stands on that.
					float at[3] = { -in.TurretX, 0.0f, 0.0f };
					for (int k = n; k >= 0; k = parents[k]) {
						for (int c = 0; c < 3; ++c) {
							at[c] += pivots[k][c];
						}
					}
					out_world[n] = Multiply(in.Turret, Mat34::Translation(at[0], at[1], at[2]));
				} else {
					out_world[n] = Multiply(parent, joint);
				}
				break;
			case ROLE_CRADLE:
				out_world[n] = Multiply(Multiply(parent, joint), Mat34::RotY(-in.BarrelPitchRad));
				break;
			case ROLE_BARREL:
				if (parents[n] >= 0 && parts.Role[parents[n]] == ROLE_CRADLE) {
					out_world[n] = Multiply(Multiply(parent, joint), Mat34::Translation(-in.BarrelBack, 0.0f, 0.0f));
				} else {
					out_world[n] = Multiply(Multiply(parent, joint), Multiply(Mat34::RotY(-in.BarrelPitchRad), Mat34::Translation(-in.BarrelBack, 0.0f, 0.0f)));
				}
				break;
			case ROLE_ELEV_SLEEVE:
			case ROLE_ELEV_ROD:
				if (parts.HasCradle && parts.CradleNode >= 0 && parts.ElevSleeveNode >= 0 && parts.ElevRodNode >= 0) {
					int const ci = parts.CradleNode;
					int const si = parts.ElevSleeveNode;
					int const ri = parts.ElevRodNode;
					float const up = in.BarrelPitchRad;
					float const * const eye = pivots[si];
					float const * const fork = pivots[ri];
					float const ex = pivots[ci][0] + fork[0] - eye[0];
					float const ez = pivots[ci][2] + fork[2] - eye[2];
					float const fx = pivots[ci][0] + std::cos(up) * fork[0] - std::sin(up) * fork[2] - eye[0];
					float const fz = pivots[ci][2] + std::sin(up) * fork[0] + std::cos(up) * fork[2] - eye[2];
					float const swung = std::atan2(fz, fx) - std::atan2(ez, ex);
					Mat34 const reached = Stretch_XZ(ex, ez, std::hypot(fx, fz) / std::max(std::hypot(ex, ez), 1.0e-6f));
					float const ang = (parts.Role[n] == ROLE_ELEV_SLEEVE) ? -swung : -(swung - up);
					out_world[n] = Multiply(Multiply(parent, joint), Multiply(Mat34::RotY(ang), reached));
				} else {
					out_world[n] = Multiply(parent, joint);
				}
				break;
			case ROLE_PICKUP:
				out_world[n] = Multiply(Multiply(parent, joint), Mat34::RotY(in.PickupRad));
				break;
			case ROLE_VANES:
				out_world[n] = Multiply(Multiply(parent, joint), Mat34::RotY(in.VaneRad));
				break;
			case ROLE_CARRIAGE:
				out_world[n] = Multiply(Multiply(parent, joint), Mat34::Translation(0.0f, 0.0f, in.WheelLift));
				break;
			case ROLE_WHEEL: {
				Mat34 const rolled = Mat34::RotY(2.0f * PI_F * Share_Of(in.Ground.At(parts.Side[n]), 2.0 * double(PI_F) * double(std::max(parts.Radius[n], 0.1f))));
				float const angle = Wheel_Angle(parts, n, in.Bend, in.BothEnds);
				out_world[n] = Multiply(Multiply(parent, joint), (angle != 0.0f) ? Multiply(Mat34::RotZ(angle), rolled) : rolled);
				for (int k = 0; k < 3; ++k) {
					out_world[n].M[4 * k + 3] += parent.M[4 * k + 2] * (in.WheelLift + in.WheelRise[n]);
				}
				break;
			}
			case ROLE_STEER:
				out_world[n] = Multiply(Multiply(parent, joint), Mat34::RotZ(in.SteerRad));
				break;
			case ROLE_FAN:
				// Fans on opposite sides run against each other.
				out_world[n] = Multiply(Multiply(parent, joint), Mat34::RotZ((parts.ReverseRotor[n] || parts.Side[n] < 0.0f) ? -in.FanRad : in.FanRad));
				break;
			case ROLE_TAILFAN:
				out_world[n] = Multiply(Multiply(parent, joint), Mat34::RotY((parts.Side[n] < 0.0f) ? -in.FanRad : in.FanRad));
				break;
			case ROLE_RAKE:
			case ROLE_STOCK_RAKE:
				out_world[n] = Multiply(Multiply(parent, joint), Mat34::RotY(in.Harvest.Rake(parts.Role[n] == ROLE_STOCK_RAKE)));
				break;
			case ROLE_GREEN_A:
			case ROLE_GREEN_B:
			case ROLE_BLUE_A:
			case ROLE_BLUE_B: {
				bool const stock = parents[n] >= 0 && parts.Role[parents[n]] == ROLE_STOCK_RAKE;
				out_world[n] = Multiply(Multiply(parent, joint), in.Harvest.Crystals(parts.Role[n], stock));
				break;
			}
			case ROLE_DRUM_UPPER:
				// The upper one's front comes down and the lower one's up: both take what lies before them into the gap.
				out_world[n] = Multiply(Multiply(parent, joint), Mat34::RotY(in.DrumRad));
				break;
			case ROLE_DRUM_LOWER:
				out_world[n] = Multiply(Multiply(parent, joint), Mat34::RotY(-in.DrumRad));
				break;
			default:
				if ((parts.TransportDoorNodes & (1u << unsigned(n))) != 0u && in.TransportDoor > 0.0f) {
					float const full_rad = (in.TransportDoorOpenRad != 0.0f) ? in.TransportDoorOpenRad : -TRANSPORT_DOOR_OPEN_RAD;
					out_world[n] = Multiply(Multiply(parent, joint), Mat34::RotY(Transport_Door_Rad(in.TransportDoor, full_rad)));
				} else {
					out_world[n] = Multiply(parent, joint);
				}
				break;
		}
		if (n == parts.EmpNode && in.EmpCharge >= 0.0f) {
			out_world[n] = Multiply(out_world[n], Mat34::Translation(0, 0, EMP_COIL_DOWN + (EMP_COIL_UP - EMP_COIL_DOWN) * in.EmpCharge - in.EmpKick));
		} else if (n == 0 && parts.EmpNode < 0 && (in.EmpKick != 0 || in.EmpCharge > 0.8f)) {
			// The single-piece Mobile EMP rocks on its suspension.
			out_world[n] = Multiply(out_world[n], Mat34::RotY(0.065f * in.EmpKick - 0.04f * std::max(0.0f, in.EmpCharge - 0.8f)));
		}
	}
}

inline constexpr float STEER_MOST = 0.52f;			// The steered wheels' full lock, radians.
inline constexpr double STEER_EASE_MS = 140.0;		// The wheels come round in this time,
inline constexpr double STEER_EASE_WAY = 3.0;		// or on this way, whichever is sooner: a machine that sets off into a turn has them over at once.
inline constexpr double BEND_MOST = 1.0 / 11.0;

/*
 * Turns of the fans, radians a second. Blades are all alike, so the eye joins each with the nearest one of the next picture: a fan
 * that moves on by half the way between two blades from picture to picture flickers, by more it seems to run slowly backward, and
 * by the whole way it stands. In flight the closest blades move on by a third of that way at 60 pictures a second; faster pictures
 * only make it smoother. In slower ones the fan is held back to FAN_STEP_MOST of that way a picture.
 */
inline constexpr float Fan_Flight(int blades)
{
	return 2.0f * PI_F * 60.0f / (3.0f * float(blades));
}

inline constexpr float FAN_FLIGHT = Fan_Flight(FAN_BLADES);
inline constexpr float FAN_IDLE = 3.5f;				// Of a machine that stands with its engine running.
inline constexpr double FAN_STEP_MOST = 0.42;
inline constexpr double BELT_STEP_MOST = 0.42;		// The same of a belt, whose links are all alike too.
inline constexpr double FAN_DOWN_MS = 1800.0;

// What moves on a machine, carried from picture to picture.
struct DriveMotion
{
	GroundCovered Ground;
	float Steer = 0.0f;
	float Bend = 0.0f;			// Of the curve it drives, 1 / mesh units, to the left positive.
	double FanRad = 0.0;
	double FanSpeed = 0.0;

	/*
	 * One picture on: the ground covered since the last one along the heading (mesh units, backward negative), the turn to the left
	 * (radians), the time (ms, 0 while the game stands still) and the speed the fans, which have so many blades, are to have.
	 */
	void Advance(double forward, double turned, double ms, float wheelbase, double fan_speed, int blades = FAN_BLADES)
	{
		Ground.Dist += forward;
		Ground.Turned += turned;
		if (ms <= 0.0) {
			return;
		}
		if (wheelbase != 0.0f && (std::fabs(forward) > 1.0e-4 || std::fabs(turned) > 1.0e-5)) {
			// The front wheels stand along the circle the machine drives; for one that hardly advances they lock over.
			double const arc = double(wheelbase) * turned;
			double const along = (std::fabs(forward) > 0.05 * std::fabs(arc)) ? forward : 0.05 * std::fabs(arc);
			double const want = std::clamp(std::atan(arc / ((along != 0.0) ? along : 1.0)), -double(STEER_MOST), double(STEER_MOST));
			Steer += float((want - double(Steer)) * Eased(forward, turned, ms));
		}
		if (std::fabs(forward) > 1.0e-4 || std::fabs(turned) > 1.0e-5) {
			double const along = std::copysign(std::max(std::fabs(forward), std::fabs(turned)), forward);
			Bend += float((std::clamp(turned / along, -BEND_MOST, BEND_MOST) - double(Bend)) * Eased(forward, turned, ms));
		}
		FanSpeed = std::max(FanSpeed, fan_speed);
		double const tau = FAN_DOWN_MS;
		double const off = FanSpeed - fan_speed;
		double const left = std::exp(-ms / tau);
		double const step = (fan_speed * ms + off * tau * (1.0 - left)) / 1000.0;
		FanRad = std::remainder(FanRad + std::min(step, FAN_STEP_MOST * 2.0 * double(PI_F) / double(blades)), 2.0 * double(PI_F));
		FanSpeed = fan_speed + off * left;
	}

	/*
	 * After Advance, with the same two. A belt that runs on by half a link or more from picture to picture seems to stand or to run
	 * backward: what is over BELT_STEP_MOST of a link is not shown.
	 */
	void Hold_Belts(VehicleParts const & parts, double forward, double turned)
	{
		if (parts.BeltPitch <= 0.0f || parts.HasConveyor) {
			return;
		}
		double const most = BELT_STEP_MOST * double(parts.BeltPitch);
		for (int belt = 0; belt < 2; ++belt) {
			double const run = forward - turned * double(parts.BeltY[belt]);
			Ground.Held[belt] += run - std::clamp(run, -most, most);
		}
	}

private:
	// The share of the way to where they are to stand that the wheels come round in a picture.
	static double Eased(double forward, double turned, double ms)
	{
		double const way = std::max(std::fabs(forward), 8.0 * std::fabs(turned));
		return 1.0 - std::exp(-std::max(ms / STEER_EASE_MS, way / STEER_EASE_WAY));
	}
};

/*
 * The Mammoth Mk. II's walk. A foot is set down on one place of the ground and stays there, whatever the machine above it does,
 * until it is lifted to the next. The order of the steps is that of 1999 (HMEC.HVA): a front foot and the rear foot across from it
 * come down almost together, the front one first, then the other two; between the pairs the machine stands on all four.
 */
inline constexpr float MAMMOTH_LEG_PX = 16.86f;		// Thigh and shin of the 1999 model; the lengths below scale with the model's own.
inline constexpr float MAMMOTH_STRIDE = 20.0f;		// Ground covered by one cycle of all four feet.
inline constexpr float MAMMOTH_SIDE_STRIDE = 6.0f;	// And its most sideways: turning on the spot longer steps would cross the feet and lay the thighs into the body.
inline constexpr float MAMMOTH_DUTY = 0.70f;		// Share of the cycle a foot is planted.
inline constexpr float MAMMOTH_QUICK = 0.18f;		// The shortest swing, of a foot that is late.
inline constexpr float MAMMOTH_FARTHEST = 0.42f;	// Left this much of a stride behind (a turn has become a walk), a foot is lifted before its time.
inline constexpr float MAMMOTH_STRIKE[4] = { 0.45f, 0.95f, 0.0f, 0.50f };	// When each foot is set down: front left, front right, rear left, rear right.
inline constexpr float MAMMOTH_FIRST = 0.575f;		// Reset phase, in the middle of a stand on all four feet.
inline constexpr float MAMMOTH_LIFT = 2.2f;			// A foot's clearance in swing: 1.8 to 2.5 in 1999.
inline constexpr float MAMMOTH_LIFT_PEAK = 0.42f;	// Share of the swing at which it is highest.
inline constexpr float MAMMOTH_SPREAD = 0.4f;		// The middle of a foot's stand lies this much outside its hip, fore and aft.
inline constexpr float MAMMOTH_TOE = 0.04f;			// The toe hangs as the foot leaves the ground, radians.
inline constexpr float MAMMOTH_SOLE = 6.3f;			// The sole's reach ahead of and behind the ankle.
inline constexpr float MAMMOTH_SWAY = 0.16f;		// Share of the way to the middle of the standing feet the body leans over.
inline constexpr float MAMMOTH_ROLL = 0.008f;		// Its lean for each pixel of that, radians.
inline constexpr float MAMMOTH_CROUCH = 0.5f;		// The body is carried this much lower than the model stands, so that long steps hardly move it.
inline constexpr float MAMMOTH_SETTLE = 11.0f;		// Speed the body sinks at when a foot comes down, mesh units a second.
inline constexpr float MAMMOTH_FOLLOW = 0.62f;		// Share of the ground's slope the body takes; the legs make up for the rest.
inline constexpr float MAMMOTH_RECOIL = 1.285f;		// The railguns' run back: 1.5 units on the finished model, more would bare the pod's neck inside its gun.
inline constexpr float MAMMOTH_KICK = 0.030f;		// Nose-up tip of the body at a shot, radians.
inline constexpr float MAMMOTH_KICK_BACK = 1.1f;
inline constexpr double MAMMOTH_HOLD_MS = 140.0;	// Movement stays movement for this long, over ticks that move nothing.
inline constexpr double MAMMOTH_DOWN_MS = 110.0;		// A machine that stops sets a foot in the air down in this time at the most,
inline constexpr double MAMMOTH_FIRST_MS = 110.0;		// and one that sets off swings its first foot this quickly, or at twice the pace of a slow walk.
inline constexpr double MAMMOTH_WAIT_MS = 200.0;		// That foot goes on at this pace while the ground under it has hardly moved.
inline constexpr double MAMMOTH_SWING_MS = 80.0;		// A turn does not hurry a swing beyond this, which a straight walk may.
inline constexpr double MAMMOTH_CYCLE_MS = 260.0;		// Nor all four feet: its steps get longer instead,
inline constexpr float MAMMOTH_SIDE_FARTHEST = 14.0f;	// up to this.
inline constexpr double MAMMOTH_STILL_PACE = 3.0;		// The body comes to rest this much sooner than it follows the walk.
inline constexpr double MAMMOTH_PART_MS = 17.0;
inline constexpr double MAMMOTH_JUMP = 34.0;		// Moved farther than this between two pictures it was set down elsewhere.

/*
 * A type may have a second model, <name>_2, that some of its machines are drawn as (vehicle3d.h, Look). Which of them, the number says
 * that the game has given each: it is the same on every computer and is kept in a saved game, so a machine has its look for life and
 * all players see the same one. How many of how many have the second look; a type that is not listed: every other one.
 */
struct LookShare
{
	char const * Model;
	unsigned Second, Of;
};

inline constexpr LookShare LOOK_SHARES[] = {
	{ "ORCA", 2u, 3u },			// The shark's mouth is on the first.
	{ "ORCAB", 1u, 2u },
};
inline constexpr char LOOK_SECOND[] = "_2";

inline bool Second_Look(char const * model, int id)
{
	unsigned second = 1u;
	unsigned of = 2u;
	for (LookShare const & share : LOOK_SHARES) {
		if (std::strcmp(share.Model, model) == 0) {
			second = share.Second;
			of = share.Of;
		}
	}
	// Numbers given one after another, or in steps, must not make a pattern: each bit of the number changes about half of these (the end of MurmurHash3).
	uint32_t h = uint32_t(id);
	h ^= h >> 16;
	h *= 0x85EBCA6Bu;
	h ^= h >> 13;
	h *= 0xC2B2AE35u;
	h ^= h >> 16;
	return uint32_t((uint64_t(h) * of) >> 32) < second;
}

// A model's row in a table of them by name: its own, or for a second look without one its type's.
template<class Row, size_t COUNT, class Fits>
inline Row const * Find_Row(Row const (&table)[COUNT], char const * model, Fits fits)
{
	Row const * type = nullptr;
	for (Row const & row : table) {
		if (!Name_Starts(model, row.Model) || !fits(row)) {
			continue;
		}
		char const * const rest = model + std::strlen(row.Model);
		if (*rest == '\0') {
			return &row;
		}
		if (std::strcmp(rest, LOOK_SECOND) == 0) {
			type = &row;
		}
	}
	return type;
}

/*
 * Where the shots of a model leave it, in the frame of the node that carries the gun: the left and the right barrel or launcher,
 * and for one with several tubes the first of them, how many there are across and up and how far apart. The rules' own points
 * are the 1999 voxels' and lie beside these guns.
 */
struct MuzzlePlace
{
	char const * Model;
	bool Railgun;
	char const * Node[2];
	float X, Y[2], Z;
	int Across, Up;
	float StepAcross[2], StepUp;
	bool Singles = false;		// Fires one shot at a time: the sides take turns from shot to shot, not within a burst.
	int Slot = -1;				// Only the primary (0), the secondary (1) or the tertiary (3) weapon's, where they leave it at different places.
};

/*
 * Where the Tick Tank's gun ends, from the pivot of its barrel (ahead, left, up): tools/vehicle_3d/ticktank/MEASURE.md. The left of its
 * two guns, the thick one with the slotted muzzle, is the cannon; the thin one stays silent. A model without a node "barrel" does not
 * ask: its shots leave from the rules' own point.
 */
inline constexpr float TTNK_GUN[3] = { 11.9f, 4.62f, 0.0f };

/*
 * Where the twin guns of the Attack Buggy turn: on the head of their stand, and the bar between them they tip about. The voxel's guns
 * are part of its hull, so art.ini has no TurretOffset for them.
 */
inline constexpr float BGGY_STAND = -7.83f;
inline constexpr float BGGY_PIN = -7.674f;

// The axis a model's turret turns about, mesh units ahead of the middle of its hull; by_rules is where art.ini has it for the voxel.
inline float Turret_Axis(char const * model, float by_rules)
{
	return (model != nullptr && Name_Starts(model, "BGGY")) ? BGGY_STAND : by_rules;
}

inline constexpr MuzzlePlace MUZZLE_PLACES[] = {
	// Both rails use the same tube row for a simultaneous pair.
	{ "HMEC", true, { "rail_l", "rail_r" }, 13.4f, { 0.0f, 0.0f }, -1.7f, 1, 2, { 0.0f, 0.0f }, 3.4f },
	{ "HMEC", false, { "head", "head" }, 14.52f, { -0.47f, -0.47f }, -10.82f, 1, 1, { 0.0f, 0.0f }, 0.0f, false, 3 },		// The small gun under its nose.
	{ "HMEC", false, { "body", "body" }, -10.5f, { 12.2f, -12.2f }, 30.6f, 2, 1, { 2.3f, -2.3f }, 0.0f },
	{ "MMCH", false, { "barrel", "barrel" }, 15.1f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f },
	{ "SMECH", false, { "gun_l", "gun_r" }, 12.44f, { -0.62f, 0.62f }, -0.01f, 1, 1, { 0.0f, 0.0f }, 0.0f, true },		// Where its flames sit: their own nodes shrink to nothing between shots.
	{ "SONIC", false, { "turret", "turret" }, 14.1f, { 0.0f, 0.0f }, 3.4f, 1, 1, { 0.0f, 0.0f }, 0.0f },
	{ "HVR", false, { "barrel", "barrel" }, 3.3f, { 3.1f, -3.1f }, 5.25f, 4, 2, { 2.07f, -2.07f }, 2.3f },
	{ "ORCA", false, { "hull", "hull" }, 6.8f, { 5.56f, -5.56f }, 3.66f, 2, 2, { 2.62f, -2.62f }, 2.42f },
	{ "ORCAB", false, { "hull", "hull" }, 1.0f, { 2.2f, -2.2f }, 1.0f, 1, 1, { 0.0f, 0.0f }, 0.0f, true },		// Its bombs hang in the belly of either look: the hull hides them until they have
	{ "ORCAB_2", false, { "hull", "hull" }, 3.0f, { 2.2f, -2.2f }, -0.2f, 1, 1, { 0.0f, 0.0f }, 0.0f, true },	// fallen clear of it, and the second look's open fan shows none.
	{ "TTNK", false, { "barrel", "barrel" }, TTNK_GUN[0], { TTNK_GUN[1], TTNK_GUN[1] }, TTNK_GUN[2], 1, 1, { 0.0f, 0.0f }, 0.0f },
	{ "BIKE", false, { "hull", "hull" }, -5.1f, { 6.79f, -6.79f }, 12.42f, 1, 1, { 0.0f, 0.0f }, 0.0f, true },
	{ "STNK", false, { "hull", "hull" }, 4.45f, { 0.74f, -0.74f }, 11.35f, 2, 1, { 2.26f, -2.26f }, 0.0f },
	{ "SUBTANK", false, { "flash_l", "flash_r" }, 0.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f },
	{ "REPAIR", false, { "lamp", "lamp" }, 0.510f, { 0.0f, 0.0f }, -0.178f, 1, 1, { 0.0f, 0.0f }, 0.0f },		// Tip of the articulated welding lamp.
	{ "BGGY", false, { "barrel", "barrel" }, -0.6f - BGGY_PIN, { 1.9f, -1.9f }, 0.4f, 1, 1, { 0.0f, 0.0f }, 0.0f, true },
	{ "HELI", false, { "flash_l", "flash_r" }, 0.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f },
	{ "TRUCK2", false, { "flash", "flash" }, 0.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f, true },
	{ "HIND", false, { "flash", "flash" }, 0.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f, true },
	{ "APACHE", false, { "hull", "hull" }, 3.55f, { 5.86f, -5.86f }, 4.64f, 1, 1, { 0.0f, 0.0f }, 0.0f, true },
	{ "SCRIN", false, { "hull", "hull" }, 16.2f, { 6.38f, -6.38f }, 1.7f, 1, 1, { 0.0f, 0.0f }, 0.0f, true },
	{ "REAPER", false, { "arm_l", "arm_r" }, 6.69f, { 7.48f, -7.48f }, -7.69f, 1, 1, { 0.0f, 0.0f }, 0.0f, false, 0 },	// Its rockets, out of the ring of hollows in the launcher's head,
	{ "REAPER", false, { "arm_l", "arm_r" }, 9.19f, { 7.48f, -7.48f }, -7.8f, 1, 1, { 0.0f, 0.0f }, 0.0f, true, 1 },	// and its web, off the point of it.
	{ "DEFENDER", false, { "fore_r", "fore_l" }, 33.2f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f },		// Right shot first (tick 8), then left (tick 3).
	{ "TD1TNK", false, { "barrel", "barrel" }, 10.40f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f },
	{ "3TNK", false, { "flash_l", "flash_r" }, 0.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f },
	{ "TD2TNK", false, { "flash", "flash" }, 0.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f },
	{ "TD4TNK", false, { "flash_l", "flash_r" }, 0.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f, false, 0 },
	{ "TD4TNK", false, { "turret", "turret" }, -2.4f, { 9.46f, -9.46f }, 2.23f, 2, 3, { 1.37f, -1.37f }, 1.20f, false, 1 },
	{ "4TNK", false, { "flash_l", "flash_r" }, 0.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f, false, 0 },
	{ "4TNK", false, { "turret", "turret" }, -2.4f, { 9.46f, -9.46f }, 2.23f, 2, 3, { 1.37f, -1.37f }, 1.20f, false, 1 },
	{ "TDJEEP", false, { "barrel", "barrel" }, 7.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f },
	{ "TDM113", false, { "barrel", "barrel" }, 7.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f },
	{ "TDMLRS", false, { "barrel", "barrel" }, 16.1f, { 1.87f, -1.87f }, 4.07f, 3, 2, { 1.6f, -1.6f }, 1.63f },
	{ "TDARTY", false, { "flash", "flash" }, 0.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f },
	{ "TDFTNK", false, { "flash_l", "flash_r" }, 0.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f },
	{ "FTNK", false, { "flash_l", "flash_r" }, 0.0f, { 0.0f, 0.0f }, 0.0f, 1, 1, { 0.0f, 0.0f }, 0.0f },
};

/*
 * The lamps of the models that lie more than two pixels beside those of their voxels (vehiclelights_data.h, vehiclelamps_data.h):
 * ahead, half the way between the two of a pair or how far left of the middle the one is, and up, from the draw point of the model
 * at rest. Each goes where the node it sits on goes (Lamp_Points). A lamp that is not named here, one at height 0, is where the
 * voxel has it, and on the hull.
 */
struct LampSpot
{
	float X = 0.0f;
	float Y = 0.0f;
	float Z = 0.0f;
	bool One = false;
	bool OnTurret = false;		// On the node "turret", and turned as the game's turret while the model was not drawn.
	char const * Node = nullptr;	// The node it is on, where that is neither the turret nor the hull.
};

struct LampPlace
{
	char const * Model;
	LampSpot Head;				// An aircraft's landing light.
	LampSpot Tail;
	LampSpot Wing;				// Its red and its green light.
};

inline constexpr LampPlace LAMP_PLACES[] = {
	{ "APC", { 20.2f, 4.4f, 11.1f }, { -17.4f, 10.2f, 8.4f } },
	{ "APCW", { 20.2f, 4.4f, 4.8f }, { -17.4f, 10.2f, 2.1f } },
	{ "MCV", { 23.9f, 7.2f, 4.2f, true } },		// Two close together, in the cab on its left.
	{ "NMCV", { 23.9f, 7.2f, 4.2f, true } },		// This and NLPST: Nod's own, of the same shape.
	{ "HVR", { 17.8f, 6.0f, 2.6f }, { -18.0f, 10.5f, 4.6f } },
	{ "LPST", { 19.2f, 4.4f, 6.7f }, { -19.45f, 3.47f, 4.34f, true } },
	{ "NLPST", { 19.2f, 4.4f, 6.7f }, { -19.45f, 3.47f, 4.34f, true } },
	{ "SONIC", { 25.2f, 5.1f, 7.3f }, { -22.5f, 6.8f, 5.5f } },
	{ "HMEC", { 32.0f, 0.25f, 14.8f, true, false, "head" } },
	{ "MMCH", { 9.3f, 6.0f, 29.0f, false, true }, { -15.9f, 5.6f, 26.9f, false, true } },
	{ "SMECH", { -1.5f, -5.6f, 25.55f, true, false, "torso" } },
	{ "JUGGER", { 1.4f, 0.0f, 28.4f, true, true } },		// Under the slit of the cab.
	{ "DEFENDER", { 14.4f, 0.0f, 77.8f, true, false, "torso" } },
	{ "REAPER", { 0.5f, 0.0f, 15.3f, true, false, "torso" } },
	{ "BGGY", { 14.4f, 4.4f, 7.2f } },
	{ "SGEN", {}, { -19.5f, 4.2f, 12.4f } },
	{ "MWAR_NOD", { 22.9f, 3.3f, 9.1f } },
	{ "SUBTANK", { 18.8f, 13.3f, 7.0f }, { -22.1f, 5.7f, 12.0f } },
	{ "TTNK", { 11.9f, 7.25f, 8.5f } },
	{ "BIKE", { 11.5f, 0.0f, 11.3f, true }, { -15.2f, 0.0f, 11.7f, true } },
	{ "WEED", { 13.4f, 2.0f, 6.1f, true } },		// Two work lamps close together, left of the middle.
	{ "ART2", { 11.4f, 11.4f, 5.0f } },		// The white ones; those farther ahead are amber markers.
	{ "HARV", { 19.7f, 5.5f, 13.0f }, { -21.1f, 7.5f, 6.5f } },		// From here to M_EMP, and the JUGGER above: no lamps modelled, so the corners of the cab and of the frame.
	{ "HORV", { 19.7f, 5.5f, 13.0f }, { -21.1f, 7.5f, 6.5f } },
	{ "NHARV", { 20.1f, 5.5f, 13.0f }, { -21.1f, 7.5f, 7.0f } },
	{ "NHORV", { 20.1f, 5.5f, 13.0f }, { -21.1f, 7.5f, 7.0f } },
	{ "STNK", { 16.8f, 11.0f, 5.5f }, { -18.6f, 11.0f, 5.0f } },
	{ "SAPC", { 16.2f, 6.0f, 10.0f }, { -15.4f, 5.5f, 6.0f } },
	{ "M_EMP", { 17.2f, 11.0f, 7.0f }, { -19.2f, 11.0f, 7.0f } },
	{ "REPAIR", { 8.65f, 3.2f, 10.14f, true } },
	{ "CAR", { 14.5f, 3.8f, 5.0f }, { -14.2f, 4.0f, 5.2f } },
	{ "PICK", { 13.9f, 4.4f, 6.5f }, { -16.1f, 5.5f, 6.3f } },
	{ "BUS", { 21.5f, 4.7f, 5.0f }, { -22.2f, 4.3f, 7.0f } },
	{ "WINI", { 14.4f, 4.3f, 5.1f }, { -15.4f, 5.8f, 5.4f } },
	{ "TRUCKA", { 15.6f, 4.2f, 5.0f }, { -19.2f, 4.2f, 4.3f } },
	{ "TRUCKB", { 15.6f, 4.2f, 5.0f }, { -19.2f, 4.2f, 4.3f } },
	{ "ICBM", { 38.4f, 4.2f, 6.2f }, { -29.4f, 4.4f, 5.1f } },
	{ "MONOENG", { 24.3f, 4.9f, 5.9f }, { -25.1f, 5.1f, 4.8f } },
	{ "MONOCAR", {}, { -24.9f, 5.1f, 4.8f } },
	{ "CARGOCAR", {}, { -24.9f, 5.1f, 4.8f, true } },		// The other is behind the ladder.
	{ "TKSHNK", { 22.0f, 4.9f, 6.0f }, { -25.2f, 5.1f, 5.0f } },
	{ "TKCOMM", { 25.4f, 5.5f, 5.2f }, { -25.1f, 5.4f, 4.9f } },
	{ "TKPASS", {}, { -24.9f, 5.0f, 4.8f } },
	{ "TKDOUB", {}, { -24.9f, 5.0f, 4.8f } },
	{ "TKCONT", {}, { -25.6f, 5.4f, 4.6f } },
	{ "TKTANK", {}, { -25.6f, 5.4f, 4.6f } },
	{ "TKARMD", {}, { -24.8f, 5.4f, 4.8f } },
	{ "TKMAINT", { 24.9f, 5.6f, 5.2f }, { -25.6f, 5.3f, 4.6f } },
	{ "TKKBOX", { 12.2f, 3.0f, 5.7f }, { -12.0f, 5.0f, 9.2f } },
	{ "TKKOBV", { 12.3f, 3.8f, 5.7f }, { -12.0f, 5.0f, 9.2f } },
	{ "TKKTR", { 12.9f, 4.1f, 5.2f }, { -12.6f, 4.5f, 3.7f } },
	{ "TKSHOB", { 16.1f, 4.6f, 5.2f }, { -15.5f, 5.5f, 5.2f } },
	{ "TKKEI", { 10.9f, 0.0f, 4.7f, true }, { -10.5f, 0.0f, 5.8f, true } },
	{ "TKTAXI", { 11.6f, 4.3f, 2.6f }, { -12.6f, 4.3f, 2.6f } },
	{ "TKDELV", { 7.7f, 0.7f, 8.8f }, { -7.7f, 3.2f, 11.3f } },
	{ "TKCLNR", { 16.4f, 3.9f, 3.1f }, { -15.0f, 3.5f, 5.6f } },
	{ "TKMAIV", { 12.5f, 2.2f, 4.8f }, { -9.7f, 3.4f, 6.3f } },
	{ "TKSHTL", { 19.7f, 1.9f, 5.1f }, { -19.7f, 1.9f, 5.1f } },
	{ "TKSEDN", { 15.3f, 5.2f, 4.6f }, { -15.2f, 4.7f, 4.9f } },
	{ "TKHATC", { 13.6f, 4.1f, 4.9f }, { -13.5f, 5.2f, 6.0f } },
	{ "TKMPV", { 17.2f, 5.1f, 6.2f }, { -17.1f, 4.0f, 6.5f } },
	{ "TKCPEX", { 15.7f, 4.8f, 4.0f }, { -15.8f, 4.2f, 4.5f } },
	{ "TKCVAN", { 16.5f, 5.5f, 5.2f }, { -16.5f, 5.7f, 5.9f } },
	{ "TKCROS", { 13.5f, 4.4f, 5.4f }, { -13.2f, 4.8f, 3.9f } },
	{ "TKAMBU", { 16.7f, 5.6f, 5.1f }, { -16.9f, 5.8f, 5.8f } },
	{ "JPEMU1", { 25.8f, 4.5f, 8.86f }, { -25.4f, 4.3f, 4.74f } },
	{ "JPEMU2", {}, { -25.4f, 5.2f, 5.2f } },
	{ "JPLOC1", { 25.5f, 5.2f, 4.9f }, { -25.2f, 4.9f, 4.6f } },
	{ "JPEXP1", { 24.5f, 4.6f, 6.0f }, { -25.4f, 5.1f, 5.1f } },
	{ "JPEXP2", {}, { -25.4f, 5.1f, 5.1f } },
	{ "JPFRTL", { 25.1f, 6.1f, 5.3f }, { -24.8f, 5.0f, 4.6f } },
	{ "JPFRTC", {}, { -25.6f, 4.5f, 4.7f } },
	{ "JPFRTT", {}, { -25.5f, 4.3f, 4.7f } },
	{ "HELI", { 20.88f, -0.40f, 5.28f, true }, { -23.56f, 0.0f, 8.64f, true }, { 7.04f, 7.60f, 5.20f } },
	{ "HIND", { 19.50f, -0.85f, 3.64f, true }, { -10.53f, 0.0f, 8.71f, true }, { 3.77f, 8.32f, 5.59f } },
	{ "TRAN", { 19.47f, 1.12f, 3.17f }, { -19.47f, 1.72f, 8.32f } },
	{ "ORCA", {}, {}, { 5.3f, 12.6f, 4.7f } },
	{ "FHAWK", { 17.8f, 0.0f, 3.22f, true }, { -17.3f, 0.0f, 7.10f, true }, { -9.3f, 19.15f, 3.78f } },
	{ "ORCAB", {}, { 6.6f, 0.0f, 11.1f, true }, { 6.5f, 13.6f, 6.3f } },
	{ "ORCAB_2", { 14.9f, -0.4f, 2.35f, true }, {}, { 0.8f, 17.4f, 4.1f } },
	{ "ORCATRAN", { 34.5f, 4.0f, 5.3f } },
	{ "DSHP", {}, { -52.5f, 0.0f, 18.1f, true }, { 16.4f, 22.0f, 19.9f } },		// On the axis the fore engines tilt about.
	{ "SCRIN", {}, { -10.6f, 5.4f, 1.9f } },
	{ "MNTK", { 22.8f, 10.3f, 16.9f, false, false, "hood" }, { -39.9f, 11.0f, 15.7f } },
	{ "TD1TNK", { 13.06f, 5.15f, 7.00f }, { -17.01f, 4.94f, 9.05f } },
	{ "3TNK", { 15.17f, 6.11f, 7.22f }, { -16.69f, 7.53f, 5.59f } },
	{ "TRUCK2", { 16.32f, 4.14f, 6.58f }, { -13.67f, 4.53f, 8.09f } },
	{ "TRUK", { 19.03f, 3.67f, 7.39f }, { -19.72f, 4.89f, 5.07f } },
	{ "MNLY", { 16.38f, 6.16f, 9.96f }, { -15.69f, 6.64f, 7.94f } },
	{ "MRJ", { 17.11f, 5.87f, 9.55f }, { -18.20f, 8.38f, 7.43f } },
	{ "TD2TNK", { 13.2f, 4.1f, 7.1f }, { -20.0f, 6.9f, 7.7f } },
	{ "TD4TNK", { 15.25f, 2.55f, 6.75f }, { -20.80f, 9.72f, 5.85f } },
	{ "4TNK", { 15.25f, 2.55f, 6.75f }, { -20.80f, 9.72f, 5.85f } },
	{ "TDJEEP", { 15.4f, 3.2f, 5.0f }, { -15.8f, 6.2f, 6.0f } },
	{ "TDM113", { 11.85f, 7.7f, 13.4f }, { -13.8f, 8.0f, 13.2f } },
	{ "TDMLRS", { 14.6f, 4.6f, 8.5f }, { -17.1f, 7.4f, 5.8f } },
	{ "TDARTY", { 12.55f, 6.55f, 7.73f }, { -17.04f, 7.38f, 5.77f } },
	{ "TDFTNK", { 7.0f, 0.0f, 10.45f, true }, { -12.7f, 6.95f, 5.6f } },
	{ "FTNK", { 7.0f, 0.0f, 10.45f, true }, { -12.7f, 6.95f, 5.6f } },
};

// Where each ground vehicle's exhaust leaves its 3D model (+X forward, +Y left, +Z up, mesh units).
enum ExhaustStyle : uint8_t
{
	EXHAUST_DEFAULT = 0,
	EXHAUST_NONE,
	EXHAUST_STACK,
	EXHAUST_REAR,
	EXHAUST_SIDE,
};

struct ExhaustPlace
{
	char const * Model;
	ExhaustStyle Style;
	float X, Y, Z;
	bool Pair;
	float Scale;
};

inline constexpr ExhaustPlace EXHAUST_PLACES[] = {
	{ "TRUCKA", EXHAUST_STACK, 3.5f, -5.5f, 18.0f, false, 1.0f },
	{ "TRUCKB", EXHAUST_STACK, 3.5f, -5.5f, 18.0f, false, 1.0f },
	{ "WEED", EXHAUST_STACK, 1.85f, 2.35f, 11.2f, false, 0.9f },
	{ "TDARTY", EXHAUST_SIDE, 1.7f, -7.0f, 7.67f, false, 1.05f },
	{ "TTNK", EXHAUST_SIDE, -4.5f, 6.07f, 11.5f, true, 0.95f },
	{ "BUS", EXHAUST_REAR, -23.0f, 3.4f, 1.15f, false, 0.95f },
	{ "TDMLRS", EXHAUST_STACK, 3.35f, -6.3f, 10.9f, false, 0.85f },
	{ "MWAR_NOD", EXHAUST_STACK, -9.95f, 0.0f, 18.7f, false, 1.25f },
	{ "SGEN", EXHAUST_STACK, -6.5f, 6.2f, 9.7f, true, 0.95f },
	{ "TD1TNK", EXHAUST_REAR, -17.5f, 4.5f, 9.5f, true, 0.85f },
	{ "3TNK", EXHAUST_REAR, -16.6f, 0.0f, 5.81f, false, 1.14f },
	{ "TRUK", EXHAUST_STACK, 3.80f, -5.31f, 16.01f, false, 0.74f },
	{ "MNLY", EXHAUST_STACK, 2.52f, 5.32f, 14.50f, false, 0.70f },
	{ "MRJ", EXHAUST_REAR, -18.18f, 0.0f, 8.37f, false, 0.67f },
	{ "TD2TNK", EXHAUST_REAR, -19.5f, 5.5f, 8.2f, true, 1.0f },
	{ "TD4TNK", EXHAUST_REAR, -20.5f, 7.5f, 9.0f, true, 1.25f },
	{ "4TNK", EXHAUST_REAR, -20.5f, 7.5f, 9.0f, true, 1.25f },
	{ "TDJEEP", EXHAUST_REAR, -16.0f, 4.2f, 3.5f, false, 0.55f },
	{ "TDM113", EXHAUST_SIDE, 1.5f, -7.8f, 12.0f, false, 0.8f },
	{ "TDFTNK", EXHAUST_REAR, -15.5f, 5.0f, 8.8f, true, 0.9f },
	{ "FTNK", EXHAUST_REAR, -15.5f, 5.0f, 8.8f, true, 0.9f },
	{ "MCV", EXHAUST_STACK, -12.0f, 7.5f, 14.5f, true, 1.35f },
	{ "NMCV", EXHAUST_STACK, -12.0f, 7.5f, 14.5f, true, 1.35f },
	{ "HARV", EXHAUST_STACK, -18.5f, 5.8f, 16.0f, true, 1.25f },
	{ "HORV", EXHAUST_STACK, -18.5f, 5.8f, 16.0f, true, 1.25f },
	{ "NHARV", EXHAUST_STACK, -18.5f, 5.8f, 16.0f, true, 1.25f },
	{ "NHORV", EXHAUST_STACK, -18.5f, 5.8f, 16.0f, true, 1.25f },
	{ "APC", EXHAUST_REAR, -19.5f, 5.0f, 10.5f, true, 0.85f },
	{ "SONIC", EXHAUST_REAR, -22.0f, 6.2f, 9.0f, true, 1.05f },
	{ "ART2", EXHAUST_REAR, -20.5f, 6.5f, 8.0f, true, 1.1f },
	{ "LPST", EXHAUST_REAR, -19.2f, 4.2f, 7.2f, true, 0.95f },
	{ "NLPST", EXHAUST_REAR, -19.2f, 4.2f, 7.2f, true, 0.95f },
	{ "REPAIR", EXHAUST_REAR, -12.5f, 4.0f, 8.5f, true, 0.85f },
	{ "SUBTANK", EXHAUST_REAR, -23.0f, 6.0f, 11.0f, true, 1.15f },
	{ "SAPC", EXHAUST_REAR, -15.0f, 4.5f, 8.0f, true, 0.9f },
	{ "M_EMP", EXHAUST_REAR, -18.5f, 5.2f, 9.5f, true, 1.05f },
	{ "ICBM", EXHAUST_STACK, 16.0f, 6.0f, 14.0f, true, 1.25f },
	{ "MNTK", EXHAUST_REAR, -39.0f, 11.5f, 18.0f, true, 1.45f },
	{ "BGGY", EXHAUST_REAR, -16.2f, 3.6f, 4.2f, false, 0.55f },
	{ "BIKE", EXHAUST_REAR, -15.5f, 1.4f, 6.2f, false, 0.45f },
	{ "CAR", EXHAUST_REAR, -15.2f, 3.2f, 2.5f, false, 0.5f },
	{ "PICK", EXHAUST_REAR, -16.5f, 3.8f, 3.0f, false, 0.55f },
	{ "WINI", EXHAUST_REAR, -15.8f, 3.8f, 2.6f, false, 0.65f },
	{ "STNK", EXHAUST_REAR, -17.5f, 5.0f, 5.2f, true, 0.6f },
	{ "MONOENG", EXHAUST_NONE, 0.0f, 0.0f, 0.0f, false, 0.0f },
	{ "MONOCAR", EXHAUST_NONE, 0.0f, 0.0f, 0.0f, false, 0.0f },
	{ "CARGOCAR", EXHAUST_NONE, 0.0f, 0.0f, 0.0f, false, 0.0f },
	{ "HVR", EXHAUST_NONE, 0.0f, 0.0f, 0.0f, false, 0.0f },
	{ "LIMPED", EXHAUST_NONE, 0.0f, 0.0f, 0.0f, false, 0.0f },
	{ "GGHUNT", EXHAUST_NONE, 0.0f, 0.0f, 0.0f, false, 0.0f },
	{ "LANDMINE", EXHAUST_NONE, 0.0f, 0.0f, 0.0f, false, 0.0f },
	{ "APCW", EXHAUST_NONE, 0.0f, 0.0f, 0.0f, false, 0.0f },
};

inline ExhaustPlace const * Find_Exhaust(char const * model)
{
	return (model != nullptr) ? Find_Row(EXHAUST_PLACES, model, [](ExhaustPlace const &) { return true; }) : nullptr;
}

/*
 * Measured doorway / ramp geometry of ground transports in TSM mesh units (+X forward, -X rear, +Y left, +Z up).
 * Front == false: stern ramp folding aft (-X, negative RotY). SAPC and TDM113 lean slightly when shut; GroundZ tunes how far they open.
 * Front == true: bow ramp folding forward (+X, positive RotY), measured on the sloping bow plate with LeanX = TopX - HingeX.
 */
struct TransportDoorPlace
{
	char const * Model;
	float HingeX;
	float HalfWidth;
	float HingeZ;
	float TopZ;
	float GroundZ;
	float LeanX = 0.0f;
	bool Front = false;
};

inline constexpr TransportDoorPlace TRANSPORT_DOOR_PLACES[] = {
	{ "APC",     14.26f, 3.70f, 4.35f,  9.18f,  0.00f, 4.70f, true  },
	{ "APCW",    16.39f, 3.55f, 0.20f,  2.84f,  0.00f, 2.57f, true  },
	{ "SAPC",   -15.42f, 4.42f, 5.10f,  9.56f,  2.29f, 0.00f, false },
	{ "TDM113", -13.05f, 5.62f, 3.05f, 14.32f,  0.40f, 0.00f, false },
	{ "MNTK",   -39.92f, 6.20f, 7.42f, 20.80f,  0.15f, 0.00f, false },
};

inline TransportDoorPlace const * Find_Transport_Door(char const * model)
{
	return (model != nullptr) ? Find_Row(TRANSPORT_DOOR_PLACES, model, [](TransportDoorPlace const &) { return true; }) : nullptr;
}

inline float Transport_Door_Full_Open_Rad(TransportDoorPlace const & place)
{
	if (!place.Front && place.LeanX == 0.0f) {
		return Transport_Door_Full_Open_Rad(place.HingeZ, place.TopZ, place.GroundZ);
	}
	float const dir = place.Front ? 1.0f : -1.0f;
	float const up = std::max(place.TopZ - place.HingeZ, 0.5f);
	float const along = dir * place.LeanX;
	float const ramp_len = std::max(std::hypot(along, up), 3.0f);
	float const lean_rad = std::atan2(along, up);
	float const drop_z = place.HingeZ - (place.GroundZ + 0.25f);
	float const below_horiz = std::asin(std::clamp(drop_z / ramp_len, -0.25f, 0.78f));
	float const swing = (0.5f * PI_F - lean_rad) + below_horiz;
	if (place.Front) {
		return std::clamp(swing, TRANSPORT_DOOR_FRONT_MIN_OPEN_RAD, TRANSPORT_DOOR_FRONT_MAX_OPEN_RAD);
	}
	return std::clamp(-swing, TRANSPORT_DOOR_MIN_OPEN_RAD, TRANSPORT_DOOR_MAX_OPEN_RAD);
}

// True when a straight visual step-out slide from the door to a passenger at local hull (rel_x, rel_y)
// stays on the door's side of the hull without cutting across the body.
inline bool Transport_Exit_Slide_Clear(TransportDoorPlace const & place, float rel_x, float rel_y)
{
	float const out_sign = place.Front ? 1.0f : -1.0f;
	float const door_top_x = place.HingeX + place.LeanX;
	float const ahead = out_sign * (rel_x - place.HingeX);
	if (ahead < 0.0f) {
		return false;
	}
	return ahead >= 0.35f * std::fabs(rel_y) && out_sign * rel_x >= out_sign * door_top_x - 2.0f;
}

inline float Transport_Door_Rad(float open, TransportDoorPlace const & place)
{
	return Transport_Door_Rad(open, Transport_Door_Full_Open_Rad(place));
}

inline float Transport_Door_Rad(float open, TransportDoorPlace const * place)
{
	return (place != nullptr) ? Transport_Door_Rad(open, *place) : Transport_Door_Rad(open);
}

inline constexpr float TRANSPORT_DOOR_OPEN_S = 0.14f;
inline constexpr float TRANSPORT_DOOR_HOLD_S = 0.55f;
inline constexpr float TRANSPORT_DOOR_CLOSE_IDLE_S = 0.26f;
inline constexpr float TRANSPORT_DOOR_CLOSE_MOVE_S = 0.16f;

/*
 * Presentation-only rear transport door timing curve (never locks vehicle movement):
 * opens in ~0.14s (smooth cubic ease-out), holds ~0.55s from last board/exit event,
 * closes smoothly in ~0.26s when stationary or ~0.16s while moving, and reopens smoothly
 * without snapping if re-triggered while closing.
 */
struct TransportDoorMotion
{
	enum Phase : uint8_t
	{
		PHASE_CLOSED = 0,
		PHASE_OPENING = 1,
		PHASE_HOLDING = 2,
		PHASE_CLOSING = 3
	};

	Phase State = PHASE_CLOSED;
	float Open = 0.0f;
	float StartOpen = 0.0f;
	float Elapsed = 0.0f;
	float CloseProgress = 0.0f;

	bool Active(void) const
	{
		return State != PHASE_CLOSED || Open > 1.0e-4f;
	}

	static float Ease_Out_Cubic(float u)
	{
		float const t = std::clamp(u, 0.0f, 1.0f);
		float const inv = 1.0f - t;
		return 1.0f - inv * inv * inv;
	}

	static float Ease_Close(float u)
	{
		float const t = std::clamp(u, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	void Trigger(void)
	{
		if (State == PHASE_HOLDING || (State == PHASE_OPENING && Open >= 0.9999f)) {
			State = PHASE_HOLDING;
			Open = 1.0f;
			Elapsed = 0.0f;
			CloseProgress = 0.0f;
			return;
		}
		if (State == PHASE_OPENING) {
			return;
		}
		StartOpen = std::clamp(Open, 0.0f, 1.0f);
		Elapsed = 0.0f;
		CloseProgress = 0.0f;
		if (StartOpen >= 0.9999f) {
			State = PHASE_HOLDING;
			Open = 1.0f;
		} else {
			State = PHASE_OPENING;
		}
	}

	void Advance(float dt_s, bool moving)
	{
		if (dt_s <= 0.0f || State == PHASE_CLOSED) {
			return;
		}
		constexpr float EPS = 1.0e-5f;
		float rem = dt_s;
		if (State == PHASE_OPENING) {
			float const span = std::max(1.0f - StartOpen, 1.0e-4f);
			float const open_dur = TRANSPORT_DOOR_OPEN_S * (0.35f + 0.65f * span);
			float const need = std::max(open_dur - Elapsed, 0.0f);
			if (rem + EPS < need) {
				Elapsed += rem;
				Open = StartOpen + (1.0f - StartOpen) * Ease_Out_Cubic(Elapsed / open_dur);
				return;
			}
			rem = std::max(0.0f, rem - need);
			Open = 1.0f;
			State = PHASE_HOLDING;
			Elapsed = 0.0f;
		}
		if (State == PHASE_HOLDING) {
			float const need = std::max(TRANSPORT_DOOR_HOLD_S - Elapsed, 0.0f);
			if (rem + EPS < need) {
				Elapsed += rem;
				Open = 1.0f;
				return;
			}
			rem = std::max(0.0f, rem - need);
			State = PHASE_CLOSING;
			StartOpen = 1.0f;
			CloseProgress = 0.0f;
			Elapsed = 0.0f;
		}
		if (State == PHASE_CLOSING) {
			if (rem <= 0.0f && CloseProgress <= 0.0f) {
				Open = StartOpen;
				return;
			}
			float const close_dur = std::max(moving ? TRANSPORT_DOOR_CLOSE_MOVE_S : TRANSPORT_DOOR_CLOSE_IDLE_S, 1.0e-4f);
			float const need = std::max((1.0f - CloseProgress) * close_dur, 0.0f);
			if (rem + EPS >= need) {
				CloseProgress = 1.0f;
				Open = 0.0f;
				StartOpen = 0.0f;
				Elapsed = 0.0f;
				State = PHASE_CLOSED;
				return;
			}
			CloseProgress = std::clamp(CloseProgress + rem / close_dur, 0.0f, 1.0f);
			Open = StartOpen * (1.0f - Ease_Close(CloseProgress));
		}
	}
};

// How far a model's barrel node runs back at a shot (mesh units).
inline float Barrel_Recoil_Scale(char const * model)
{
	if (model != nullptr) {
		if (Name_Starts(model, "TDJEEP") || Name_Starts(model, "TDM113") || Name_Starts(model, "BGGY")) {
			return 0.4f;
		}
		if (Name_Starts(model, "TDMLRS") || Name_Starts(model, "HVR")) {
			return 0.5f;
		}
		if (Name_Starts(model, "TD1TNK") || Name_Starts(model, "TTNK")) {
			return 2.0f;
		}
		if (Name_Starts(model, "3TNK") || Name_Starts(model, "TD2TNK") || Name_Starts(model, "TD4TNK") || Name_Starts(model, "4TNK")) {
			return 2.5f;
		}
		if (Name_Starts(model, "TDARTY")) {
			return 2.6f;
		}
	}
	return 3.0f;
}

inline LampPlace const * Find_Lamps(char const * model)
{
	return Find_Row(LAMP_PLACES, model, [](LampPlace const &) { return true; });
}

/*
 * Where the lamps of this spot are on a model whose nodes were drawn like this, from its draw point: the left and the right one, or
 * twice the one there is. node is the one they sit on; aim is where that points, radians from ahead to the left.
 */
inline void Lamp_Points(LampSpot const & spot, int node, int const * parents, float const (*pivots)[3], Mat34 const * nodes,
	float (&left)[3], float (&right)[3], float & aim)
{
	float rest[3] = {};
	for (int n = node; n >= 0; n = parents[n]) {
		for (int c = 0; c < 3; ++c) {
			rest[c] += pivots[n][c];
		}
	}
	Mat34 const & at = nodes[node];
	at.Transform_Point(spot.X - rest[0], spot.Y - rest[1], spot.Z - rest[2], left[0], left[1], left[2]);
	at.Transform_Point(spot.X - rest[0], (spot.One ? spot.Y : -spot.Y) - rest[1], spot.Z - rest[2], right[0], right[1], right[2]);
	aim = std::atan2(at.M[4], at.M[0]);
}

// Projects a mesh-space lamp point relative to the model's tactical draw point into fs_worldlight flare coordinates (at = floor(gl_FragCoord) - view).
inline void Project_Lamp_Px(float draw_x, float draw_y, float const (&at)[3], float (&out_px)[2])
{
	float const rx = INV_SQRT2 * (at[0] + at[1]);
	float const ry = INV_SQRT2 * (-at[0] + at[1]);
	out_px[0] = draw_x + rx - 0.5f;
	out_px[1] = draw_y - (0.5f * ry + SIN_60 * at[2]) - 0.5f;
}

/*
 * How far a machine is raised that would stand in the ground: its lowest point, and the height its draw point has over the ground. A
 * belly half a unit deep still shows whole (gpumesh.cpp, NEAR_BIAS); the voxels were painted over the ground however deep they went.
 */
inline constexpr float STAND_DEEP = 0.5f;

inline float Stand_Lift(float low, float height)
{
	return std::max(-STAND_DEEP - low - height, 0.0f);
}

/*
 * The gun whose turn it is, the left (0) or the right (1), and its tube's turn in out_shot. fired counts what the model has shot;
 * of a burst the first shot leaves on the left and the second on the right, as TechnoClass::Fire_Coord has it.
 */
inline int Muzzle_Side(MuzzlePlace const & place, int burst, unsigned fired, unsigned & out_shot)
{
	out_shot = fired / 2u;
	// Paired rails are requested twice with opposite burst parity, independent of the shot counter.
	return place.Singles ? int(fired & 1u) : (burst & 1);
}

// Slot is the weapon's, 0 the primary one.
inline MuzzlePlace const * Find_Muzzle(char const * model, bool railgun, int slot = 0)
{
	return Find_Row(MUZZLE_PLACES, model, [railgun, slot](MuzzlePlace const & place) { return place.Railgun == railgun && (place.Slot < 0 || place.Slot == slot); });
}

// The mouth of the tube whose turn it is. Neighbours do not follow each other: the upper and the lower row take turns, and the row is walked in twos.
inline void Muzzle_Point(MuzzlePlace const & place, int side, unsigned shot, float out[3])
{
	unsigned const across = unsigned(place.Across);
	unsigned const up = unsigned(place.Up);
	unsigned const row = shot % up;
	unsigned const k = (shot / up) % across;
	unsigned const column = (across > 2u) ? (k * 2u) % across + ((across % 2u == 0u) ? (k * 2u) / across : 0u) : k;
	out[0] = place.X;
	out[1] = place.Y[side & 1] + float(column) * place.StepAcross[side & 1];
	out[2] = place.Z + float(row) * place.StepUp;
}

/*
 * The share of a shot's shift to its muzzle that is left after some way: all of it at the muzzle, none from the end on, and leaving
 * slowly at both ends so the path shows no kink.
 */
inline float Shift_Left(double way, double end)
{
	double const u = (end > 0.0) ? std::clamp(way / end, 0.0, 1.0) : 1.0;
	return float(1.0 - u * u * (3.0 - 2.0 * u));
}

// The inverse of a turn and a move.
inline Mat34 Rigid_Inverse(Mat34 const & m)
{
	Mat34 out = Rotation_Inverse(m);
	out.Rotate_Vec(-m.M[3], -m.M[7], -m.M[11], out.M[3], out.M[7], out.M[11]);
	return out;
}

/*
 * The ground under a wreck as fs_gpumesh.sc asks for it: a pixel's place right of and below the draw point and the height there of what
 * it shows give a value below 0 under the ground. Up is the ground's normal, over how high the draw point is over it, spare how
 * deep something may reach in and still show.
 */
inline void Floor_Plane(float const up[3], float over, float spare, float out[4])
{
	out[0] = INV_SQRT2 * (up[0] + up[1]);
	out[1] = (up[0] - up[1]) / INV_SQRT2;
	out[2] = up[2] + (up[0] - up[1]) * SIN_60 / INV_SQRT2;
	out[3] = up[2] * over + spare;
}

// How far a loose part is lifted whose low edge lies this deep under the ground: what only leans digs in a little, what has turned
// over lies on top.
inline float Set_Down_Lift(float under, float height)
{
	return (under <= 0.0f) ? 0.0f : under * std::min(0.4f + under / std::max(height, 1.0f), 1.0f);
}

/*
 * What lies under a Carryall. A model's depth is that of its true form, and the two run into each other there: a load hangs where its
 * voxel does, half inside the carrier, and a Titan reaches up through one that comes down on it. The voxels are painted, the carrier
 * last. So the carrier and what is under it take their depth from the upright plane through their draw points, as a painted picture
 * does, with a little of their own depth on it, and the planes stand some rows apart. They keep their place between all else that way.
 */
struct Stacked
{
	float Weight = 0.0f;		// 0: the model's own depth.
	float Step = 0.0f;			// Rows nearer than the upright plane.
	float Height = 0.0f;		// Pixels over the ground, which hides nothing of either.
};

inline constexpr float STACK_DEPTH = 0.1732f;		// Depth keys per pixel toward the viewer that a model keeps, of 0.57735.
inline constexpr float STACK_UNDER = -7.0f;
inline constexpr float STACK_OVER = 9.0f;
inline constexpr float STACK_OVER_VOXEL = 23.0f;	// Over a load without a model, whose voxels have their whole depth.
inline constexpr float STACK_CLEAR = 15.0f;			// Rows, for the lowest corner not to run into the ground before the draw point.
inline constexpr float STACK_DROP = 14.0f;			// Pixels that a load hangs under its carrier's draw point (UnitClass::Draw_It), at the carrier's height by its depth.

// How far a carrier so many leptons beside a machine and so many pixels over it is its carrier to be, or has just been.
inline float Stack_Weight(double apart, float over)
{
	return (over <= 0.0f) ? 0.0f : float(std::clamp((352.0 - apart) / 192.0, 0.0, 1.0)) * std::clamp((100.0f - over) / 20.0f, 0.0f, 1.0f);
}

// The carrier's draw point is higher on the picture by its height over the machine, and an upright plane comes nearer by a third of that.
inline float Stack_Over(float over)
{
	return STACK_OVER + over / 3.0f;
}

// On the hook: at the plane of its carrier, which the drop would bring it in front of.
inline Stacked Stack_Load(float height)
{
	return { 1.0f, STACK_UNDER - 4.0f / 3.0f * STACK_DROP, height - 4.0f / 3.0f * STACK_DROP };
}

// What that adds to a point's nearness: y pixels below the draw point and vz toward the viewer (gpumesh_common.sh, Mesh_Stacked).
inline float Stacked_Nearer(Stacked const & s, float y, float vz)
{
	return s.Weight * (s.Step + (STACK_DEPTH - 0.57735027f) * vz - 0.23333f * y);
}

// And what keeps it over the ground (Mesh_Stacked_Clear).
inline float Stacked_Clear(Stacked const & s, float y)
{
	return s.Weight * std::max(4.0f / 3.0f * y + STACK_CLEAR - s.Height, 0.0f);
}

// How much nearer than an upright picture at the draw point this point of a model is, in depth keys (fs_gpumesh.sc, own_key): a row
// of the picture is one, and height counts by what the point's own rise in the picture does not take back.
inline float Key_Front(float x, float y, float z)
{
	return 0.5f * INV_SQRT2 * (x - y) + (LIFT_PER_WORLD_Z - SIN_60) * z;
}

// A loose part of a wreck: turned about its joint and moved, both in the hull's frame, and carried by the hull.
inline Mat34 Part_Frame(Mat34 const & hull, Mat34 const & joint, float yaw, float pitch, float roll, float x, float y, float z)
{
	Mat34 const turn = Multiply(Mat34::RotZ(yaw), Multiply(Mat34::RotY(pitch), Mat34::RotX(roll)));
	return Multiply(hull, Multiply(Mat34::Translation(joint.M[3] + x, joint.M[7] + y, joint.M[11] + z),
		Multiply(turn, Mat34::Translation(-joint.M[3], -joint.M[7], -joint.M[11]))));
}

struct MammothPoseInput
{
	Mat34 Hull = Mat34::Identity();		// As VehiclePoseInput's.
	float Slope[3] = { 0.0f, 0.0f, 1.0f };	// The ground's upward normal in the hull's frame.
	float FootX[4] = {};				// Each ankle over the ground, in the hull's frame.
	float FootY[4] = {};
	float FootYaw[4] = {};
	float FootLift[4] = {};				// 0 .. 1 of MAMMOTH_LIFT.
	float FootToe[4] = {};				// 0 .. 1 of MAMMOTH_TOE.
	float Sway[2] = {};					// The body's shift forward and to the left, mesh units for a MAMMOTH_LEG_PX leg.
	float Heave = 0.0f;					// And its settle, down negative.
	float HeadYaw = 0.0f;
	float HeadPitch = 0.0f;				// Nose down positive.
	float Recoil[2] = {};				// The left and the right railgun's run back, 0 .. 1.
	float Kick = 0.0f;					// 0 .. 1 of MAMMOTH_KICK.
	float FootGround[4] = {};			// The ground's height under each ankle in the hull's frame, where the drawer knows it better
	bool HasFootGround = false;			// than the slope does.
	float Pitch = 0.0f;					// The body's own, nose up and leaning to the left positive (an idle animation's).
	float Roll = 0.0f;
};

// Thigh and shin of the model over MAMMOTH_LEG_PX.
inline float Mammoth_Scale(float const (*pivots)[3])
{
	float length = 0.0f;
	for (int leg = 0; leg < 4; ++leg) {
		int const thigh = MN_LEGS + 3 * leg;
		length += 0.25f * (std::hypot(pivots[thigh + 1][0], pivots[thigh + 1][2]) + std::hypot(pivots[thigh + 2][0], pivots[thigh + 2][2]));
	}
	return std::clamp(length / MAMMOTH_LEG_PX, 0.1f, 8.0f);
}

// The middle of each foot's stand and the ankle's height over its sole, from the model's joints in the hull's frame.
inline void Mammoth_Stands(float const (*pivots)[3], float (*stand)[3])
{
	float const scale = Mammoth_Scale(pivots);
	for (int leg = 0; leg < 4; ++leg) {
		int const thigh = MN_LEGS + 3 * leg;
		stand[leg][0] = pivots[MN_BODY][0] + pivots[thigh][0] + ((leg < 2) ? MAMMOTH_SPREAD : -MAMMOTH_SPREAD) * scale;
		stand[leg][1] = pivots[MN_BODY][1] + pivots[thigh][1] + pivots[thigh + 1][1] + pivots[thigh + 2][1];
		stand[leg][2] = pivots[MN_BODY][2] + pivots[thigh][2] + pivots[thigh + 1][2] + pivots[thigh + 2][2];
	}
}

// The feet's places and the body's rhythm, carried from picture to picture. The world's axes are the mesh's: x east, y north, mesh units.
struct MammothWalk
{
	struct Foot
	{
		double X = 0.0, Y = 0.0, Yaw = 0.0;		// Where it stands on the ground, or where it left it.
		bool Down = true;
		double From = 0.0;						// Its share of the cycle when it was lifted,
		double Length = 1.0, Done = 0.0;		// how much of the cycle its swing takes and how much of that is over.
		double Gone = 0.0;						// How far the cycle itself has gone on since.
		bool First = false;						// The step that sets the machine off.
	};

	Foot Feet[4];
	double X = 0.0, Y = 0.0, Yaw = 0.0;
	double Phase = double(MAMMOTH_FIRST);
	double Way[4][2] = {};			// How far the ground under each foot moves in a cycle, in the hull's frame.
	double WayYaw = 0.0;
	double Run = 0.0;				// 1 while it moves, 0 when it stands.
	double Reach = 1.0;				// The length of its steps now over a straight walk's.
	double SinceMoved = 1.0e6;
	double Heave = 0.0, HeaveSpeed = 0.0;
	double Sway[2] = {}, SwaySpeed[2] = {};
	double Nod = 0.0;
	double Scale = 1.0;
	float Stand[4][3] = {};
	bool Started = false;

	double Own_Phase(int leg) const
	{
		double const s = Phase - double(MAMMOTH_STRIKE[leg]);
		return s - std::floor(s);
	}

	// A place in the hull's frame as one in the world, and back.
	void To_Ground(double bx, double by, double & wx, double & wy) const
	{
		double const c = std::cos(Yaw), s = std::sin(Yaw);
		wx = X + c * bx - s * by;
		wy = Y + s * bx + c * by;
	}

	void From_Ground(double wx, double wy, double & bx, double & by) const
	{
		double const c = std::cos(Yaw), s = std::sin(Yaw);
		bx = c * (wx - X) + s * (wy - Y);
		by = -s * (wx - X) + c * (wy - Y);
	}

	// Where a foot belongs at its share s of the cycle: the ground carries it back from half a stand ahead.
	double Due(int leg, int axis, double s) const
	{
		return double(Stand[leg][axis]) + (s - 0.5 * double(MAMMOTH_DUTY)) * Way[leg][axis];
	}

	// Where a foot is now, in the hull's frame, and how much of its swing is over.
	void Place(int leg, double & bx, double & by, double & yaw, double & u) const
	{
		Foot const & foot = Feet[leg];
		From_Ground(foot.X, foot.Y, bx, by);
		yaw = std::remainder(foot.Yaw - Yaw, 2.0 * double(PI_F));
		u = 0.0;
		if (foot.Down) {
			return;
		}
		u = std::clamp(foot.Done / foot.Length, 0.0, 1.0);
		double at = foot.From + foot.Length;		// Its share of the cycle when it comes down.
		at -= std::floor(at + 1.0e-9);
		// It leaves its old place and meets the new one at the ground's own speed: the new one still comes nearer while the machine moves.
		double const e = u * u * (3.0 - 2.0 * u);
		double const ahead = std::max(foot.Length - foot.Gone, 0.0) * Run;
		bx += (Due(leg, 0, at) - ahead * Way[leg][0] - bx) * e;
		by += (Due(leg, 1, at) - ahead * Way[leg][1] - by) * e;
		yaw += ((at - 0.5 * double(MAMMOTH_DUTY) - ahead) * WayYaw - yaw) * e;
	}

	// Stands it on all four feet here.
	void Reset(float const (*pivots)[3], double x, double y, double yaw)
	{
		*this = MammothWalk();
		Scale = double(Mammoth_Scale(pivots));
		Mammoth_Stands(pivots, Stand);
		X = x;
		Y = y;
		Yaw = yaw;
		for (int leg = 0; leg < 4; ++leg) {
			Way[leg][0] = -0.6 * double(MAMMOTH_STRIDE) * Scale;
			To_Ground(Due(leg, 0, Own_Phase(leg)), Due(leg, 1, Own_Phase(leg)), Feet[leg].X, Feet[leg].Y);
			Feet[leg].Yaw = yaw;
		}
		Started = true;
	}

	/*
	 * One picture on. ms is 0 while the game stands still; on_spot is how much of a cycle an idle animation steps in place; carried
	 * holds the legs as they are while the machine is lifted through the air. hold_ms: movement stays movement for this long, over ticks
	 * that move nothing; 0 for a machine that is known to have stopped.
	 */
	void Advance(float const (*pivots)[3], double x, double y, double yaw, double ms, double on_spot, bool carried, double hold_ms = MAMMOTH_HOLD_MS)
	{
		if (!Started || std::hypot(x - X, y - Y) > MAMMOTH_JUMP) {
			Reset(pivots, x, y, yaw);
			return;
		}
		// A long picture is walked in short parts, so the feet are lifted and set down at the same places at any picture rate.
		int const parts = std::clamp(int(std::ceil(ms / MAMMOTH_PART_MS)), 1, 16);
		double const from[3] = { X, Y, Yaw };
		double const turn = std::remainder(yaw - Yaw, 2.0 * double(PI_F));
		for (int k = 1; k <= parts; ++k) {
			double const share = double(k) / double(parts);
			Advance_Part(from[0] + (x - from[0]) * share, from[1] + (y - from[1]) * share, from[2] + turn * share, ms / double(parts), on_spot / double(parts), carried, hold_ms);
		}
	}

private:
	// Lifts a foot. It comes down for the next stand, or into this one where there is time for it.
	void Lift(int leg, bool due)
	{
		Foot & foot = Feet[leg];
		double const s = Own_Phase(leg);
		double const swing = 1.0 - double(MAMMOTH_DUTY);
		foot.Down = false;
		foot.First = false;
		foot.From = s;
		foot.Done = 0.0;
		foot.Gone = 0.0;
		foot.Length = due ? std::max(1.0 - s, double(MAMMOTH_QUICK)) : ((s + swing > double(MAMMOTH_DUTY)) ? 1.0 - s : swing);
	}

	void Advance_Part(double x, double y, double yaw, double ms, double on_spot, bool carried, double hold_ms)
	{
		double const turned = std::remainder(yaw - Yaw, 2.0 * double(PI_F));
		double held[4][2];
		for (int leg = 0; leg < 4; ++leg) {
			From_Ground(Feet[leg].X, Feet[leg].Y, held[leg][0], held[leg][1]);
		}

		// How far the ground went by under each foot's stand; the one it went farthest under sets the pace.
		double went[4][2];
		double travel = 0.0;
		{
			double from[4][2];
			for (int leg = 0; leg < 4; ++leg) {
				To_Ground(double(Stand[leg][0]), double(Stand[leg][1]), from[leg][0], from[leg][1]);
			}
			X = x;
			Y = y;
			Yaw = yaw;
			for (int leg = 0; leg < 4; ++leg) {
				From_Ground(from[leg][0], from[leg][1], went[leg][0], went[leg][1]);
				went[leg][0] -= double(Stand[leg][0]);
				went[leg][1] -= double(Stand[leg][1]);
				travel = std::max(travel, std::hypot(went[leg][0], went[leg][1]));
			}
		}
		if (carried) {
			for (int leg = 0; leg < 4; ++leg) {
				To_Ground(held[leg][0], held[leg][1], Feet[leg].X, Feet[leg].Y);
				Feet[leg].Yaw += turned;
			}
			Run = 0.0;
			SinceMoved = 1.0e6;
			return;
		}

		bool const steps = travel > 1.0e-3;
		double step = 0.0;
		if (steps) {
			double side = 0.0;
			for (int leg = 0; leg < 4; ++leg) {
				side = std::max(side, std::abs(went[leg][1]) / travel);
			}
			// To the side its steps are short, but not so short that the feet would whirl in a quick turn.
			double const aside = std::clamp(travel / Scale * side * MAMMOTH_CYCLE_MS / std::max(ms, 1.0), double(MAMMOTH_SIDE_STRIDE), double(MAMMOTH_SIDE_FARTHEST));
			Reach = std::min(1.0, aside / (double(MAMMOTH_STRIDE) * std::max(side, 1.0e-3)));
		}
		double const stride = double(MAMMOTH_STRIDE) * Scale * Reach;
		bool airborne = false;
		for (Foot const & foot : Feet) {
			airborne = airborne || !foot.Down;
		}
		bool const sets_off = steps && Run <= 0.0 && !airborne;
		if (steps) {
			SinceMoved = 0.0;
			step = travel / stride;
			// One that sets off takes the new way at once.
			double const take = sets_off ? 1.0 : 1.0 - std::exp(-std::max(ms, 1.0) / 110.0);
			for (int leg = 0; leg < 4; ++leg) {
				for (int k = 0; k < 2; ++k) {
					Way[leg][k] += (went[leg][k] / step - Way[leg][k]) * take;
				}
			}
			WayYaw += (-turned / step - WayYaw) * take;
		} else {
			SinceMoved += ms;
		}
		bool const moving = steps || SinceMoved < hold_ms;
		if (!moving && on_spot > 0.0) {
			// Idle steps on the spot: the feet go up and come down where they belong.
			step = on_spot;
			for (int leg = 0; leg < 4; ++leg) {
				Way[leg][0] *= std::exp(-ms / 200.0);
				Way[leg][1] *= std::exp(-ms / 200.0);
			}
			WayYaw *= std::exp(-ms / 200.0);
		}
		Run = sets_off ? 1.0 : Run + std::clamp((moving ? 1.0 : 0.0) - Run, -ms / MAMMOTH_DOWN_MS, ms / 60.0);
		step = std::min(step, 0.25);

		if (sets_off) {
			// The foot that stands farthest back on the way goes in this very picture, and the others after it as ever.
			int first = 0;
			double farthest = -1.0e9;
			for (int leg = 0; leg < 4; ++leg) {
				double bx, by;
				From_Ground(Feet[leg].X, Feet[leg].Y, bx, by);
				double const way = std::max(std::hypot(Way[leg][0], Way[leg][1]), 1.0e-6);
				double const back = ((bx - double(Stand[leg][0])) * Way[leg][0] + (by - double(Stand[leg][1])) * Way[leg][1]) / way;
				if (back > farthest) {
					farthest = back;
					first = leg;
				}
			}
			Phase = double(MAMMOTH_STRIKE[first]) + double(MAMMOTH_DUTY);
			Phase -= std::floor(Phase);
			Lift(first, true);
			Feet[first].First = true;
		}
		// The cycle goes with the first step, not with the ground, until that foot is down: it is a short step, and the next foot follows it soon.
		for (Foot const & foot : Feet) {
			if (moving && !foot.Down && foot.First) {
				step = std::max({ step, std::min(2.0 * step, foot.Length * ms / MAMMOTH_FIRST_MS), foot.Length * ms / MAMMOTH_WAIT_MS });
				break;
			}
		}
		Phase += step;
		Phase -= std::floor(Phase);

		int lifted = 0;
		double const straight = travel / (double(MAMMOTH_STRIDE) * Scale);
		for (Foot & foot : Feet) {
			if (foot.Down) {
				continue;
			}
			lifted++;
			double swing = std::min(step, std::max(foot.Length * ms / MAMMOTH_SWING_MS, straight));
			if (!moving && on_spot <= 0.0) {
				swing = foot.Length * ms / MAMMOTH_DOWN_MS;		// Stopped: a foot in the air is still set down, at once.
			}
			foot.Done += swing;
			foot.Gone += step;
		}
		double weight = 0.0;
		double middle[2] = {};
		double home[2] = {};
		for (int leg = 0; leg < 4; ++leg) {
			Foot & foot = Feet[leg];
			double const s = Own_Phase(leg);
			if (!foot.Down && foot.Done >= foot.Length) {
				// Set down where the swing led it, which is where the ground then carries it back from.
				double tx, ty, tyaw, u;
				Place(leg, tx, ty, tyaw, u);
				foot.Down = true;
				lifted--;
				To_Ground(tx, ty, foot.X, foot.Y);
				foot.Yaw = Yaw + tyaw;
				HeaveSpeed -= double(MAMMOTH_SETTLE) * (0.4 + 0.6 * std::min(Run, 1.0)) * Reach;
			}
			double bx, by;
			From_Ground(foot.X, foot.Y, bx, by);
			if (foot.Down && lifted < 2 && (moving || on_spot > 0.0)) {
				bool const due = s >= double(MAMMOTH_DUTY);
				bool const left = std::hypot(bx - double(Stand[leg][0]), by - double(Stand[leg][1])) > double(MAMMOTH_FARTHEST) * stride;
				if (due || left) {
					Lift(leg, due);
					lifted++;
				}
			}
			double const stands = foot.Down ? 1.0 : 0.0;
			weight += stands;
			middle[0] += stands * (bx - double(Stand[leg][0]));
			middle[1] += stands * by;
			home[1] += 0.25 * double(Stand[leg][1]);
		}

		// The body leans over the feet that stand and gives a little under each step: two damped springs.
		if (ms > 0.0) {
			double const want[2] = { (weight > 0.0) ? middle[0] / weight / Scale : 0.0, (weight > 0.0) ? (middle[1] / weight - home[1]) / Scale : 0.0 };
			double const pace = moving ? 1.0 : MAMMOTH_STILL_PACE;
			int const parts = std::clamp(int(std::ceil(ms * pace / 8.0)), 1, 32);
			double const dt = std::min(ms, 250.0) * pace / 1000.0 / double(parts);
			for (int k = 0; k < parts; ++k) {
				for (int axis = 0; axis < 2; ++axis) {
					double const pull = 36.0 * (double(MAMMOTH_SWAY) * want[axis] - Sway[axis]) - 11.0 * SwaySpeed[axis];
					SwaySpeed[axis] += pull * dt;
					Sway[axis] += SwaySpeed[axis] * dt;
				}
				HeaveSpeed += (-150.0 * Heave - 13.0 * HeaveSpeed) * dt;
				Heave += HeaveSpeed * dt;
			}
			// The rigid head follows hull yaw and settles vertically with each impact.
			Nod += (Heave - Nod) * (1.0 - std::exp(-ms / 90.0));
		}
	}

public:
	void Pose(MammothPoseInput & in) const
	{
		for (int leg = 0; leg < 4; ++leg) {
			double bx, by, yaw, u;
			Place(leg, bx, by, yaw, u);
			double lift = 0.0;
			double toe = 0.0;
			if (!Feet[leg].Down) {
				double const peak = double(MAMMOTH_LIFT_PEAK);
				if (u < peak) {
					lift = double(Smooth_Step(float(u / peak)));
				} else {
					double const t = (u - peak) / (1.0 - peak);
					lift = 1.0 - t * t * t;
				}
				toe = double(Smooth_Bump(float(u), 0.0f, 0.26f, 0.80f));
			}
			in.FootX[leg] = float(bx);
			in.FootY[leg] = float(by);
			in.FootYaw[leg] = float(yaw);
			in.FootLift[leg] = float(lift * (0.5 + 0.5 * Reach));
			in.FootToe[leg] = float(toe);
		}
		in.Sway[0] = float(Sway[0]);
		in.Sway[1] = float(Sway[1]);
		in.Heave = float(Heave);
		in.HeadYaw = 0.0f;
		in.HeadPitch = float(0.035 * (Heave - Nod));
	}
};

/*
 * World transforms of the Mammoth's 16 nodes. The feet are placed first, each on the ground under it; the body moves above them,
 * level but for its share of the slope, and comes down as far as the longest reaching leg needs; each leg is then solved from
 * hip to ankle with the walkers' solver, all four knees bending backward as on the 1999 machine.
 */
inline void Evaluate_Mammoth_Nodes(float const (*pivots)[3], int const * parents, MammothPoseInput const & in, Mat34 * out_world)
{
	float const scale = Mammoth_Scale(pivots);
	float stand[4][3];
	Mammoth_Stands(pivots, stand);
	float const nz = std::max(in.Slope[2], 0.2f);
	float const slope_x = -in.Slope[0] / nz;		// The ground's climb forward and to the left.
	float const slope_y = -in.Slope[1] / nz;
	Mat34 const ground = Multiply(Mat34::RotY(-std::atan(slope_x)), Mat34::RotX(std::atan(slope_y)));

	float ankle[4][3];
	for (int leg = 0; leg < 4; ++leg) {
		float const toe = std::clamp(in.FootToe[leg], 0.0f, 1.0f) * MAMMOTH_TOE;
		ankle[leg][0] = in.FootX[leg];
		ankle[leg][1] = in.FootY[leg];
		// The hanging toe is carried clear of the ground.
		ankle[leg][2] = stand[leg][2] + std::clamp(in.FootLift[leg], 0.0f, 1.0f) * MAMMOTH_LIFT * scale + std::sin(toe) * MAMMOTH_SOLE * scale
			+ (in.HasFootGround ? in.FootGround[leg] : slope_x * in.FootX[leg] + slope_y * in.FootY[leg]);
	}

	float const kick = std::clamp(in.Kick, 0.0f, 1.0f);
	Mat34 const body_rot = Multiply(Mat34::RotY(-std::atan(MAMMOTH_FOLLOW * slope_x) - MAMMOTH_KICK * kick + MAMMOTH_ROLL * 0.5f * in.Sway[0] - in.Pitch),
		Mat34::RotX(std::atan(MAMMOTH_FOLLOW * slope_y) - MAMMOTH_ROLL * in.Sway[1] + in.Roll));
	float const px = pivots[MN_BODY][0] + scale * (in.Sway[0] - MAMMOTH_KICK_BACK * kick);
	float const py = pivots[MN_BODY][1] + scale * in.Sway[1];

	LegBones bones[4];
	float drop = 0.0f;
	{
		// How far the body must come down for each leg to reach its foot, eased by a soft minimum.
		float const soft = 0.30f * scale;
		float sum = std::exp(MAMMOTH_CROUCH * scale / soft);
		for (int leg = 0; leg < 4; ++leg) {
			int const thigh = MN_LEGS + 3 * leg;
			LegBones & l = bones[leg];
			l = Measure_Leg(pivots[thigh + 1], pivots[thigh + 2]);
			l.Knee = -1.0f;
			l.Reach = 0.985f * (l.L1 + l.L2);
			float hx, hy, hz;
			body_rot.Rotate_Vec(pivots[thigh][0], pivots[thigh][1], pivots[thigh][2], hx, hy, hz);
			float const dx = ankle[leg][0] - (px + hx);
			float const dy = ankle[leg][1] - (py + hy);
			float const r2 = l.Reach * l.Reach + l.Side * l.Side;
			float const top = ankle[leg][2] - hz + std::sqrt(std::max(r2 - dx * dx - dy * dy, 0.02f * r2));
			sum += std::exp(std::clamp((pivots[MN_BODY][2] - top) / soft, -40.0f, 40.0f));
		}
		drop = soft * std::log(sum);
	}
	float const pz = pivots[MN_BODY][2] - drop + scale * std::min(in.Heave, 0.0f);

	Mat34 local[MN_COUNT];
	for (int n = 0; n < MN_COUNT; ++n) {
		local[n] = Mat34::Translation(pivots[n][0], pivots[n][1], pivots[n][2]);
	}
	local[MN_BODY] = Multiply(in.Hull, Multiply(Mat34::Translation(px, py, pz), body_rot));

	Mat34 const to_body = Rotation_Inverse(body_rot);
	for (int leg = 0; leg < 4; ++leg) {
		int const thigh = MN_LEGS + 3 * leg;
		float dx, dy, dz;
		to_body.Rotate_Vec(ankle[leg][0] - px, ankle[leg][1] - py, ankle[leg][2] - pz, dx, dy, dz);
		Mat34 thigh_rot;
		Mat34 shin_rot;
		float bend = 0.0f;
		Solve_Leg(bones[leg], pivots[thigh + 1], pivots[thigh + 2], dx - pivots[thigh][0], dy - pivots[thigh][1], dz - pivots[thigh][2], thigh_rot, shin_rot, bend);
		local[thigh] = Multiply(local[thigh], thigh_rot);
		local[thigh + 1] = Multiply(local[thigh + 1], Mat34::RotY(bend));
		// The foot lies flat on the ground and keeps its heading there whatever the leg above it does.
		Mat34 const sole = Multiply(ground, Multiply(Mat34::RotZ(in.FootYaw[leg]), Mat34::RotY(std::clamp(in.FootToe[leg], 0.0f, 1.0f) * MAMMOTH_TOE)));
		local[thigh + 2] = Multiply(local[thigh + 2], Multiply(Rotation_Inverse(Multiply(body_rot, shin_rot)), sole));
	}

	local[MN_HEAD] = Multiply(local[MN_HEAD], Multiply(Mat34::RotZ(in.HeadYaw), Mat34::RotY(in.HeadPitch + 0.5f * MAMMOTH_KICK * kick)));
	for (int side = 0; side < 2; ++side) {
		int const rail = MN_RAIL_L + side;
		local[rail] = Multiply(local[rail], Mat34::Translation(-MAMMOTH_RECOIL * scale * std::clamp(in.Recoil[side], 0.0f, 1.0f), 0.0f, 0.0f));
	}
	To_World(local, parents, MN_COUNT, out_world);
}

/*
 * The Cyborg Reaper: four legs that reach out from its hip, a trunk and two arms that are launchers from the elbow on. The numbers and
 * the pose are those of tools/vehicle_3d/reaper/walk.py, which also placed the model's joints: at rest every node stands as it was
 * built. The walk is the 1999 sprite's of twelve frames: front left with rear right and front right with rear left, the rear foot a
 * little later. Lengths are the model's own at its natural size, angles are rises: nose, trunk and arm up are positive.
 */
inline constexpr float REAPER_DEG = PI_F / 180.0f;
inline constexpr float REAPER_WAIST[3] = { 0.1f, 0.0f, 12.0f };			// The trunk's joint on the hull,
inline constexpr float REAPER_SHOULDER[3] = { 0.7f, 5.72f, 8.43f };		// and the left arm's on the trunk.
inline constexpr float REAPER_HIP_OUT = 3.0f;		// The four hip joints lie on the diagonals this far from the middle,
inline constexpr float REAPER_HIP_UP = 6.33f;		// and this high.
inline constexpr float REAPER_LINKS[3] = { 5.28f, 7.2f, 9.84f };		// Hip to pin, pin to knee, knee to ankle.
inline constexpr float REAPER_TIP[2] = { 13.34298f, -3.07005f };		// The foot's tip from the knee, along the shin and across it.
inline constexpr float REAPER_STAND = 16.9f;		// The tips of a standing machine lie on the diagonals this far from the middle.
inline constexpr float REAPER_COXA = -30.0f * REAPER_DEG;		// The hip link's rise as it stands,
inline constexpr float REAPER_COXA_OUT = 2.0f * REAPER_DEG;		// more of it for each unit the foot is farther out,
inline constexpr float REAPER_COXA_UP = 5.0f * REAPER_DEG;		// for each unit it is higher,
inline constexpr float REAPER_COXA_LOW = -46.0f * REAPER_DEG;	// and its limits.
inline constexpr float REAPER_COXA_HIGH = -10.0f * REAPER_DEG;
inline constexpr float REAPER_COXA_FOLDED = -65.0f * REAPER_DEG;	// How far it gives way to a foot that comes too close.
inline constexpr float REAPER_FOLD = 0.05f;			// Thigh and shin are folded no closer than this to flat upon each other.

inline constexpr float REAPER_STRIDE = 20.7f;		// Ground covered by one cycle: Speed 5 at a frame a tick.
inline constexpr float REAPER_DUTY = 0.56f;			// Share of the cycle a foot is planted.
inline constexpr float REAPER_STRIKE[4] = { 0.93f, 0.43f, 0.52f, 0.02f };	// When each foot is set down: front left, front right, rear left, rear right.
inline constexpr float REAPER_MIDDLE[2][2] = { { 14.7f, 14.2f }, { -14.9f, 14.2f } };	// The middle of a front and of a rear foot's stand on the left.
inline constexpr float REAPER_WIDE = 4.0f;			// A swinging foot goes this much farther round the hip, so that its knee clears the bowl,
inline constexpr float REAPER_LIFT = 5.0f;			// and rises this high.
inline constexpr float REAPER_BOB = 1.0f;			// The hull rises by this and leans to the left by this at phase TOP, once a cycle.
inline constexpr float REAPER_SWAY = 0.42f;
inline constexpr float REAPER_TOP = 0.46f;
inline constexpr float REAPER_ROLL = 1.6f * REAPER_DEG;		// The trunk with it: over to that side, and nose down when it is low.
inline constexpr float REAPER_NOD = 1.4f * REAPER_DEG;
inline constexpr float REAPER_SWING = 4.0f * REAPER_DEG;	// The arms against each other.
inline constexpr float REAPER_WALK_LOW = 0.35f;		// A walking hull is carried this much lower.
inline constexpr float REAPER_FOLLOW = 0.35f;		// Share of the ground's slope the body takes; the legs make up for the rest.

inline constexpr float REAPER_BREATH = 0.10f;		// Standing it breathes: the hull, the trunk and the arms.
inline constexpr float REAPER_BREATH_TRUNK = 0.35f * REAPER_DEG;
inline constexpr float REAPER_BREATH_ARMS = 0.6f * REAPER_DEG;
inline constexpr double REAPER_BREATH_MS = 4000.0;
inline constexpr float REAPER_KICK_ARM = 9.0f * REAPER_DEG;		// A shot throws its arm up and the trunk and the hull back.
inline constexpr float REAPER_KICK_TRUNK = 3.0f * REAPER_DEG;
inline constexpr float REAPER_KICK_BACK = 0.35f;
inline constexpr float REAPER_CROUCH = 2.1f;		// Before a leap the hull sinks between the planted feet and back,
inline constexpr float REAPER_CROUCH_BACK = 0.3f;
inline constexpr float REAPER_CROUCH_NOSE = 3.0f * REAPER_DEG;
inline constexpr float REAPER_CROUCH_TRUNK = -14.0f * REAPER_DEG;	// the trunk leans forward and the arms go down.
inline constexpr float REAPER_CROUCH_ARMS = -14.0f * REAPER_DEG;
inline constexpr float REAPER_AIR_NOSE = 10.0f * REAPER_DEG;	// In the air: nose up at first and as much down in the end.
inline constexpr float REAPER_AIR_TRUNK = -10.0f * REAPER_DEG;
inline constexpr float REAPER_AIR_ARMS = 14.0f * REAPER_DEG;
// The left tips from the middle of the hips at the start, half way and at the end of the flight: the rear legs push off, all
// four are drawn up, the front ones reach for the ground.
inline constexpr float REAPER_AIR_FEET[2][3][3] = {
	{ { 13.0f, 13.0f, -4.0f }, { 14.5f, 14.0f, -1.0f }, { 18.5f, 12.5f, -6.5f } },
	{ { -19.5f, 11.0f, -7.0f }, { -16.0f, 13.0f, -3.0f }, { -13.5f, 12.5f, -4.5f } },
};

struct ReaperPoseInput
{
	Mat34 Hull = Mat34::Identity();		// Upright at its heading, from the draw point on the ground.
	float Slope[3] = { 0.0f, 0.0f, 1.0f };	// The ground's upward normal in the hull's frame.
	float Phase = 0.0f;					// Of the walk, 0 .. 1.
	float Walk = 0.0f;					// 0 = it stands, 1 = it walks.
	float Aim = 0.0f;					// The launchers' rise over their level at rest, radians: -15 to 30 degrees are clear of the body.
	float Recoil[2] = {};				// The left and the right arm's, 0 .. 1.
	float Crouch = 0.0f;				// 0 .. 1, before a leap and after it.
	float Air = 0.0f;					// 0 .. 1: the feet hang from the hull,
	float Leap = 0.5f;					// 0 .. 1 of the flight behind it.
	float Floor = -1000.0f;				// The height of the ground below, where no hanging foot goes under.
	float Breath = 0.0f;				// 0 .. 1 of a breath.
	bool HasFeet = false;				// Without the places below it stands as the model was built.
	float FootX[4] = {};				// Each tip over the ground, in the hull's frame, mesh units,
	float FootY[4] = {};
	float FootLift[4] = {};				// how high it is lifted,
	float FootGround[4] = {};			// and the ground's height there.
};

// The model's size over the one its numbers are for.
inline float Reaper_Scale(float const (*pivots)[3])
{
	return std::clamp(pivots[RN_TORSO][2] / REAPER_WAIST[2], 0.1f, 8.0f);
}

/*
 * A leg in its own upright plane: how far its three links rise to bring the tip r out from the hip joint and z above it, knee
 * up. Where the walk on level ground takes a foot, the hip link rises as walk.py has it; on a slope it goes farther, to where
 * thigh and shin can reach.
 */
inline void Solve_Reaper_Leg(float r, float z, float (&rise)[3])
{
	float const hip = REAPER_LINKS[0];
	float const thigh = REAPER_LINKS[1];
	float const shin = std::hypot(REAPER_TIP[0], REAPER_TIP[1]);	// From the knee straight to the tip.
	float const nearest = shin - thigh + REAPER_FOLD;
	float const farthest = 0.9995f * (thigh + shin);
	float const reach = std::max(std::hypot(r, z), 1.0e-3f);
	float const to_tip = std::atan2(z, r);
	// The hip link's angle to the line from the hip to the tip at which its pin is this far from the tip.
	auto const apart = [hip, reach](float way) {
		return std::acos(std::clamp((hip * hip + reach * reach - way * way) / (2.0f * hip * reach), -1.0f, 1.0f));
	};
	float const widest = apart(farthest);
	rise[0] = std::clamp(REAPER_COXA + REAPER_COXA_OUT * (r - (REAPER_STAND - REAPER_HIP_OUT)) + REAPER_COXA_UP * (z + REAPER_HIP_UP),
		REAPER_COXA_LOW, REAPER_COXA_HIGH);
	rise[0] = std::clamp(rise[0], to_tip - widest, to_tip + widest);
	if (std::hypot(r - hip * std::cos(rise[0]), z - hip * std::sin(rise[0])) < nearest) {
		rise[0] = std::max(to_tip - apart(nearest), REAPER_COXA_FOLDED);
	}
	float const x = r - hip * std::cos(rise[0]);
	float const y = z - hip * std::sin(rise[0]);
	float const way = std::clamp(std::hypot(x, y), nearest, farthest);
	float const to = std::atan2(y, x);
	rise[1] = to + std::acos(std::clamp((thigh * thigh + way * way - shin * shin) / (2.0f * thigh * way), -1.0f, 1.0f));
	rise[2] = std::atan2(way * std::sin(to) - thigh * std::sin(rise[1]), way * std::cos(to) - thigh * std::cos(rise[1]))
		- std::atan2(REAPER_TIP[1], REAPER_TIP[0]);
}

/*
 * World transforms of the Reaper's 16 nodes. The body moves as the walk, the shot and the leap have it; each leg is then solved
 * from the hip to the place its foot stands at, or hangs at in the air.
 */
inline void Evaluate_Reaper_Nodes(float const (*pivots)[3], ReaperPoseInput const & in, Mat34 * out_world)
{
	float const scale = Reaper_Scale(pivots);
	float const walk = std::clamp(in.Walk, 0.0f, 1.0f);
	float const wave = std::cos(2.0f * PI_F * (in.Phase - REAPER_TOP));
	float const crouch = Smooth_Step(in.Crouch);
	float const air = std::clamp(in.Air, 0.0f, 1.0f);
	float const leap = std::clamp(in.Leap, 0.0f, 1.0f);
	float const breath = std::sin(2.0f * PI_F * in.Breath) * (1.0f - walk) * (1.0f - crouch);
	float const kick = 0.5f * (in.Recoil[0] + in.Recoil[1]);

	float const nz = std::max(in.Slope[2], 0.2f);
	Mat34 const tilt = Multiply(Mat34::RotY(std::atan(REAPER_FOLLOW * in.Slope[0] / nz)), Mat34::RotX(-std::atan(REAPER_FOLLOW * in.Slope[1] / nz)));
	Mat34 hull = Multiply(tilt, Mat34::RotY(-(REAPER_AIR_NOSE * air * std::cos(PI_F * leap) + REAPER_CROUCH_NOSE * crouch)));
	// The middle of the hips, about which the hull tilts.
	float const hips[3] = {
		-REAPER_CROUCH_BACK * crouch - REAPER_KICK_BACK * kick,
		REAPER_SWAY * walk * wave,
		REAPER_HIP_UP + walk * (REAPER_BOB * (0.5f + 0.5f * wave) - REAPER_WALK_LOW) - REAPER_CROUCH * crouch + REAPER_BREATH * breath
	};
	float up[3];
	hull.Rotate_Vec(0.0f, 0.0f, REAPER_HIP_UP, up[0], up[1], up[2]);
	for (int k = 0; k < 3; ++k) {
		hull.M[k * 4 + 3] = hips[k] - up[k];
	}

	Mat34 node[RN_COUNT];
	node[RN_HULL] = hull;
	float const trunk = REAPER_NOD * walk * wave + REAPER_CROUCH_TRUNK * crouch + REAPER_AIR_TRUNK * air + REAPER_KICK_TRUNK * kick + REAPER_BREATH_TRUNK * breath;
	node[RN_TORSO] = Multiply(Multiply(hull, Mat34::Translation(REAPER_WAIST[0], REAPER_WAIST[1], REAPER_WAIST[2])),
		Multiply(Mat34::RotX(-REAPER_ROLL * walk * wave), Mat34::RotY(-trunk)));
	for (int arm = 0; arm < 2; ++arm) {
		float const side = (arm == 0) ? 1.0f : -1.0f;
		float const rise = in.Aim + REAPER_SWING * walk * side * wave + REAPER_CROUCH_ARMS * crouch + REAPER_AIR_ARMS * air + REAPER_KICK_ARM * in.Recoil[arm]
			+ REAPER_BREATH_ARMS * breath;
		node[RN_ARM_L + arm] = Multiply(Multiply(node[RN_TORSO], Mat34::Translation(REAPER_SHOULDER[0], side * REAPER_SHOULDER[1], REAPER_SHOULDER[2])),
			Mat34::RotY(-rise));
	}

	float rest[3];
	Solve_Reaper_Leg(REAPER_STAND - REAPER_HIP_OUT, -REAPER_HIP_UP, rest);
	Mat34 const to_hull = Rigid_Inverse(hull);
	for (int leg = 0; leg < 4; ++leg) {
		float const ahead = (leg < 2) ? INV_SQRT2 : -INV_SQRT2;
		float const aside = ((leg & 1) == 0) ? INV_SQRT2 : -INV_SQRT2;
		float tip[3] = { REAPER_STAND * ahead, REAPER_STAND * aside, (in.FootLift[leg] + in.FootGround[leg]) / scale };
		if (in.HasFeet) {
			tip[0] = in.FootX[leg] / scale;
			tip[1] = in.FootY[leg] / scale;
		}
		if (air > 0.0f) {
			float const (&path)[3][3] = REAPER_AIR_FEET[leg / 2];
			int const part = (leap < 0.5f) ? 0 : 1;
			float const u = Smooth_Step(2.0f * leap - float(part));
			float hang[3];
			for (int k = 0; k < 3; ++k) {
				hang[k] = path[part][k] + (path[part + 1][k] - path[part][k]) * u;
			}
			float to[3];
			hull.Rotate_Vec(hang[0], (aside > 0.0f) ? hang[1] : -hang[1], hang[2], to[0], to[1], to[2]);
			for (int k = 0; k < 3; ++k) {
				tip[k] += (hips[k] + to[k] - tip[k]) * Smooth_Step(air);
			}
			tip[2] = std::max(tip[2], in.Floor / scale);
		}

		float joint[3] = { REAPER_HIP_OUT * ahead, REAPER_HIP_OUT * aside, REAPER_HIP_UP };
		float at[3];
		to_hull.Transform_Point(tip[0], tip[1], tip[2], at[0], at[1], at[2]);
		float const heading = std::atan2(at[1] - joint[1], at[0] - joint[0]);
		float const built = std::atan2(aside, ahead);
		float rise[3];
		Solve_Reaper_Leg(std::hypot(at[0] - joint[0], at[1] - joint[1]), at[2] - joint[2], rise);
		for (int link = 0; link < 3; ++link) {
			node[RN_LEGS + 3 * leg + link] = Multiply(Multiply(hull, Mat34::Translation(joint[0], joint[1], joint[2])),
				Multiply(Mat34::RotZ(heading), Multiply(Mat34::RotY(rest[link] - rise[link]), Mat34::RotZ(-built))));
			float const out = REAPER_LINKS[link] * std::cos(rise[link]);
			joint[0] += out * std::cos(heading);
			joint[1] += out * std::sin(heading);
			joint[2] += REAPER_LINKS[link] * std::sin(rise[link]);
		}
	}

	for (int n = 0; n < RN_COUNT; ++n) {
		for (int k = 0; k < 3; ++k) {
			node[n].M[k * 4 + 3] *= scale;
		}
		out_world[n] = Multiply(in.Hull, node[n]);
	}
}

inline constexpr double REAPER_QUICK = 0.2;			// Share of a cycle: with less time than this left before its strike a foot stays down.
inline constexpr double REAPER_STOOD = 0.25;		// It is not lifted again before the cycle has gone on by this.
inline constexpr double REAPER_FARTHEST = 6.4;		// Left this far from the middle of its stand (a turn has become a walk), a foot is lifted before its time.
inline constexpr double REAPER_HURRY = 1.6;			// Two feet in the air come down this much sooner for a third that is left behind.
inline constexpr double REAPER_HOLD_MS = 90.0;		// Movement stays movement for this long, over ticks that move nothing.
inline constexpr double REAPER_UP_MS = 150.0;		// The stand becomes a walk in this time,
inline constexpr double REAPER_DOWN_MS = 120.0;		// and the walk a stand.
inline constexpr double REAPER_LAND_MS = 90.0;		// A machine that stops sets its feet in the air down in this time,
inline constexpr double REAPER_HOME_MS = 115.0;		// and draws the others back under it in this.
inline constexpr double REAPER_FIRST_MS = 120.0;	// The first two feet of one that sets off swing this quickly, or at twice the pace of a slow walk,
inline constexpr double REAPER_WAIT_MS = 200.0;		// and go on at this pace while the ground under them has hardly moved.
inline constexpr double REAPER_SWING_MS = 47.0;		// A turn makes no swing shorter than this.
inline constexpr double REAPER_REST_MS = 0.0;		// It stands this long before it draws two feet back under it,
inline constexpr double REAPER_ASTRAY = 1.0;		// if one of them is this far from where it stands at rest.
inline constexpr double REAPER_PART_MS = 17.0;
inline constexpr double REAPER_JUMP = 34.0;			// Moved farther than this between two pictures it was set down elsewhere.
inline constexpr double REAPER_SHORTER = 1.5;		// On a slope its feet stand and step closer to the hip, by this for all that the ground's normal loses in height.
inline constexpr double REAPER_TURN = 0.0070;		// Radians a millisecond it turns by at the most,
inline constexpr double REAPER_TURN_MS = 45.0;		// slower as the rest of the turn takes less than this.

// Where the walk starts: front left and rear right go at once, or the other two.
inline constexpr double REAPER_FIRST[2] = { 0.62, 0.115 };

// The drawn heading after ms more. The game's own is where it is to be at once, for this machine has no rate of turn in the rules.
inline double Reaper_Turn(double yaw, double to, double ms)
{
	double const left = std::remainder(to - yaw, 2.0 * double(PI_F));
	double const most = ms * std::min(REAPER_TURN, std::abs(left) / REAPER_TURN_MS);
	return yaw + std::clamp(left, -most, most);
}

// What its feet do in this picture.
enum ReaperHold : int
{
	REAPER_STANDS,			// They stand on the ground, and step as it goes by.
	REAPER_LIMP,			// It has no power: a foot in the air comes down, and none is drawn back under it.
	REAPER_HANGS,			// They keep their places under the hull.
	REAPER_LEAPS			// They hang in the air and will come down where the leap ends.
};

/*
 * The Reaper's feet, carried from picture to picture as the Mammoth's are: one is set down on a place of the ground and stays
 * there, whatever the machine above it does, until it is lifted to the next. The world's axes are the mesh's: x east, y north,
 * mesh units.
 */
struct ReaperWalk
{
	struct Foot
	{
		double X = 0.0, Y = 0.0;				// Where it stands on the ground, or where it left it.
		bool Down = true;
		double From = 0.0;						// Its share of the cycle when it was lifted,
		double Length = 1.0, Done = 1.0;		// how much of the cycle its swing takes and how much of that is over; on the ground, how much it has stood.
		double Round[2] = {};					// How far round the hip it is carried, in the hull's frame,
		bool Early = true;						// most of it in the first half of the swing or in the second,
		double Height = 0.0;					// and how high.
		double Gone = 0.0;						// How far the cycle has gone on since it was lifted.
		bool First = false;						// The step that sets the machine off.
	};

	Foot Feet[4];
	double X = 0.0, Y = 0.0, Yaw = 0.0;
	double Phase = REAPER_FIRST[0];
	double Way[4][2] = {};			// How far the ground under each foot moves in a cycle, in the hull's frame.
	double Run = 0.0;				// 1 while it moves, 0 when it stands.
	double SinceMoved = 1.0e6;
	double Still = 0.0;				// Milliseconds that it has stood on all four.
	double Breath = 0.0;
	double Scale = 1.0;
	double Spread = 1.0;			// Of its feet, below 1 on a slope.
	bool Started = false;

	double Own_Phase(int leg) const
	{
		double const s = Phase - double(REAPER_STRIKE[leg]);
		return s - std::floor(s);
	}

	// A place in the hull's frame as one in the world, and back.
	void To_Ground(double bx, double by, double & wx, double & wy) const
	{
		double const c = std::cos(Yaw), s = std::sin(Yaw);
		wx = X + c * bx - s * by;
		wy = Y + s * bx + c * by;
	}

	void From_Ground(double wx, double wy, double & bx, double & by) const
	{
		double const c = std::cos(Yaw), s = std::sin(Yaw);
		bx = c * (wx - X) + s * (wy - Y);
		by = -s * (wx - X) + c * (wy - Y);
	}

	// The middle of a foot's stand: of a machine at rest, of one that walks, or between them.
	double Middle(int leg, int axis, double run) const
	{
		double const side = (axis == 1 && (leg & 1) != 0) ? -1.0 : 1.0;
		double const rest = double(REAPER_STAND) * double(INV_SQRT2) * ((axis == 0 && leg >= 2) ? -1.0 : 1.0);
		return side * Scale * Spread * (rest + (double(REAPER_MIDDLE[leg / 2][axis]) - rest) * run);
	}

	// How far a planted foot is from the middle of its stand.
	double Astray(int leg, double run) const
	{
		double bx, by;
		From_Ground(Feet[leg].X, Feet[leg].Y, bx, by);
		return std::hypot(bx - Middle(leg, 0, run), by - Middle(leg, 1, run));
	}

	// Where a foot belongs at its share s of the cycle: the ground carries it back from half a stand ahead.
	double Due(int leg, int axis, double s, double run) const
	{
		return Middle(leg, axis, run) + (s - 0.5 * double(REAPER_DUTY)) * Way[leg][axis] * run;
	}

	// Its share of the cycle when a swing ends.
	static double Lands(Foot const & foot)
	{
		double const at = foot.From + foot.Length;
		return at - std::floor(at + 1.0e-9);
	}

	// Where a foot is now, in the hull's frame, and how high.
	void Place(int leg, double & bx, double & by, double & lift) const
	{
		Foot const & foot = Feet[leg];
		From_Ground(foot.X, foot.Y, bx, by);
		lift = 0.0;
		if (foot.Down) {
			return;
		}
		double const u = std::clamp(foot.Done / foot.Length, 0.0, 1.0);
		// It leaves its old place and meets the new one at the ground's own speed: the new one still comes nearer while the machine moves.
		double const e = u * u * (3.0 - 2.0 * u);
		double const ahead = std::max(foot.Length - foot.Gone, 0.0) * Run;
		double const at = Lands(foot);
		double const wide = 0.5 - 0.5 * std::cos(2.0 * double(PI_F) * std::pow(foot.Early ? u : 1.0 - u, 0.8));
		bx += (Due(leg, 0, at, Run) - ahead * Way[leg][0] - bx) * e + foot.Round[0] * wide;
		by += (Due(leg, 1, at, Run) - ahead * Way[leg][1] - by) * e + foot.Round[1] * wide;
		lift = foot.Height * std::pow(std::max(std::sin(double(PI_F) * u), 0.0), 1.3);
	}

	// Stands it on all four feet here.
	void Reset(float const (*pivots)[3], double x, double y, double yaw)
	{
		double const breath = Breath;
		*this = ReaperWalk();
		Breath = breath;
		Scale = double(Reaper_Scale(pivots));
		X = x;
		Y = y;
		Yaw = yaw;
		for (int leg = 0; leg < 4; ++leg) {
			To_Ground(Middle(leg, 0, 0.0), Middle(leg, 1, 0.0), Feet[leg].X, Feet[leg].Y);
		}
		Started = true;
	}

	/*
	 * One picture on. ms is 0 while the game stands still; on_spot is how much of a cycle an idle animation steps in place;
	 * level is the height of the ground's upward normal, 1 where it is flat. hold_ms: movement stays movement for this long, over ticks
	 * that move nothing; 0 for a machine that is known to have stopped.
	 */
	void Advance(float const (*pivots)[3], double x, double y, double yaw, double ms, double on_spot, ReaperHold hold, double level = 1.0, double hold_ms = REAPER_HOLD_MS)
	{
		if (!Started || std::hypot(x - X, y - Y) > REAPER_JUMP) {
			Reset(pivots, x, y, yaw);
			return;
		}
		Spread = std::clamp(1.0 - REAPER_SHORTER * (1.0 - level), 0.5, 1.0);
		if (hold == REAPER_STANDS) {
			Breath += ms / REAPER_BREATH_MS;
			Breath -= std::floor(Breath);
		}
		// A long picture is walked in short parts, so the feet are lifted and set down at the same places at any picture rate.
		int const parts = std::clamp(int(std::ceil(ms / REAPER_PART_MS)), 1, 16);
		double const from[3] = { X, Y, Yaw };
		double const turn = std::remainder(yaw - Yaw, 2.0 * double(PI_F));
		for (int k = 1; k <= parts; ++k) {
			double const share = double(k) / double(parts);
			Advance_Part(from[0] + (x - from[0]) * share, from[1] + (y - from[1]) * share, from[2] + turn * share, ms / double(parts), on_spot / double(parts), hold, hold_ms);
		}
	}

	void Pose(ReaperPoseInput & in) const
	{
		in.Phase = float(Phase);
		in.Walk = Smooth_Step(float(Run));
		in.Breath = float(Breath);
		in.HasFeet = Started;
		for (int leg = 0; leg < 4; ++leg) {
			double bx, by, lift;
			Place(leg, bx, by, lift);
			in.FootX[leg] = float(bx);
			in.FootY[leg] = float(by);
			in.FootLift[leg] = float(lift);
		}
	}

private:
	void Hold_Under(double x, double y, double yaw, ReaperHold hold)
	{
		double held[4][2];
		for (int leg = 0; leg < 4; ++leg) {
			From_Ground(Feet[leg].X, Feet[leg].Y, held[leg][0], held[leg][1]);
		}
		X = x;
		Y = y;
		Yaw = yaw;
		for (int leg = 0; leg < 4; ++leg) {
			Foot & foot = Feet[leg];
			if (hold == REAPER_LEAPS) {
				float const (&end)[3] = REAPER_AIR_FEET[leg / 2][2];
				held[leg][0] = Scale * double(end[0]);
				held[leg][1] = Scale * double(((leg & 1) == 0) ? end[1] : -end[1]);
				foot.Down = true;
			}
			To_Ground(held[leg][0], held[leg][1], foot.X, foot.Y);
		}
		Run = 0.0;
		SinceMoved = 1.0e6;
		Still = 0.0;
	}

	// Lifts a foot for a swing of this share of the cycle.
	void Lift(int leg, double length, double run)
	{
		Foot & foot = Feet[leg];
		double bx, by;
		From_Ground(foot.X, foot.Y, bx, by);
		foot.Down = false;
		foot.From = Own_Phase(leg);
		foot.Length = length;
		foot.Done = 0.0;
		foot.Gone = 0.0;
		foot.First = false;
		double const at = Lands(foot);
		double const to[2] = { Due(leg, 0, at, run) - bx, Due(leg, 1, at, run) - by };
		double const out[2] = { Middle(leg, 0, run), Middle(leg, 1, run) };
		double const way = std::hypot(to[0], to[1]);
		double const share = std::min(way / (0.5 * double(REAPER_STRIDE) * double(REAPER_DUTY) * Scale), 1.0);		// Of a long step.
		// Round on the far side from the machine's middle, most of it where the foot passes closest to the hip.
		double const across[2] = { -to[1], to[0] };
		double const side = (across[0] * out[0] + across[1] * out[1] < 0.0) ? -1.0 : 1.0;
		for (int k = 0; k < 2; ++k) {
			foot.Round[k] = (way > 1.0e-6) ? side * across[k] / way * double(REAPER_WIDE) * Scale * share : 0.0;
		}
		foot.Early = to[0] * out[0] + to[1] * out[1] > 0.0;
		foot.Height = double(REAPER_LIFT) * Scale * (0.5 + 0.5 * share);
	}

	void Advance_Part(double x, double y, double yaw, double ms, double on_spot, ReaperHold hold, double hold_ms)
	{
		if (hold == REAPER_HANGS || hold == REAPER_LEAPS) {
			Hold_Under(x, y, yaw, hold);
			return;
		}

		// How far the ground went by under each foot's stand; the one it went farthest under sets the pace.
		double went[4][2];
		double travel = 0.0;
		double const marched = std::hypot(x - X, y - Y);
		{
			double from[4][2];
			for (int leg = 0; leg < 4; ++leg) {
				To_Ground(Middle(leg, 0, 1.0), Middle(leg, 1, 1.0), from[leg][0], from[leg][1]);
			}
			X = x;
			Y = y;
			Yaw = yaw;
			for (int leg = 0; leg < 4; ++leg) {
				From_Ground(from[leg][0], from[leg][1], went[leg][0], went[leg][1]);
				went[leg][0] -= Middle(leg, 0, 1.0);
				went[leg][1] -= Middle(leg, 1, 1.0);
				travel = std::max(travel, std::hypot(went[leg][0], went[leg][1]));
			}
		}

		double step = 0.0;
		bool const steps = travel > 1.0e-3;
		bool const sets_off = steps && SinceMoved >= hold_ms && Run <= 0.0;
		if (steps) {
			// One that starts takes the new way at once.
			double const take = (Run > 0.0) ? 1.0 - std::exp(-std::max(ms, 1.0) / 110.0) : 1.0;
			SinceMoved = 0.0;
			step = travel / (double(REAPER_STRIDE) * Scale * Spread);
			for (int leg = 0; leg < 4; ++leg) {
				for (int k = 0; k < 2; ++k) {
					Way[leg][k] += (went[leg][k] / step - Way[leg][k]) * take;
				}
			}
		} else {
			SinceMoved += ms;
		}
		int lifted = 0;
		for (Foot const & foot : Feet) {
			lifted += foot.Down ? 0 : 1;
		}
		bool const moving = steps || SinceMoved < hold_ms;
		bool const marks = !moving && on_spot > 0.0 && hold == REAPER_STANDS;		// Idle steps on the spot: the feet go up and come down where they belong.
		if (marks) {
			step = on_spot;
		}
		step = std::min(step, 0.25);
		double const goal = moving ? 1.0 : 0.0;
		Run += std::clamp(goal - Run, -ms / REAPER_DOWN_MS, ms / REAPER_UP_MS);

		// The cycle goes with the first step, not with the ground, until those feet are down: it is a short step, and the next feet follow soon.
		for (Foot const & foot : Feet) {
			if (moving && !foot.Down && foot.First) {
				step = std::max({ step, std::min(2.0 * step, foot.Length * ms / REAPER_FIRST_MS), foot.Length * ms / REAPER_WAIT_MS });
				break;
			}
		}
		Phase += step;
		Phase -= std::floor(Phase);
		bool behind = false;
		for (int leg = 0; leg < 4; ++leg) {
			behind = behind || (Feet[leg].Down && Astray(leg, goal) > REAPER_FARTHEST * Scale * Spread);
		}
		double const hurry = step * ((moving && lifted > 1 && behind) ? REAPER_HURRY : 1.0);
		double const straight = marched / (double(REAPER_STRIDE) * Scale * Spread);
		for (int leg = 0; leg < 4; ++leg) {
			Foot & foot = Feet[leg];
			// A quick turn does not hurry a swing beyond what the eye can follow; a quick march may.
			double swings = foot.Down ? step : std::min(hurry, std::max(foot.Length * ms / REAPER_SWING_MS, straight));
			if (!foot.Down && !moving && !marks) {
				swings = foot.Length * ms / ((Run > 0.0) ? REAPER_LAND_MS : REAPER_HOME_MS);		// Stopped: a foot in the air is still set down, at once.
			}
			foot.Done += swings;
			foot.Gone += step;
			if (!foot.Down && foot.Done >= foot.Length) {
				double bx, by, lift;
				Place(leg, bx, by, lift);
				To_Ground(bx, by, foot.X, foot.Y);
				foot.Down = true;
				foot.Done = 0.0;
				lifted--;
			}
		}

		if (moving || marks) {
			Still = 0.0;
			while (lifted < 2) {
				// Of those whose turn it is, or that are left behind, the one farthest from its hip goes first.
				int next = -1;
				double farthest = -1.0;
				for (int leg = 0; leg < 4; ++leg) {
					if (!Feet[leg].Down) {
						continue;
					}
					double const s = Own_Phase(leg);
					bool const due = s >= double(REAPER_DUTY) && 1.0 - s >= REAPER_QUICK && Feet[leg].Done >= REAPER_STOOD;
					if (!due && Astray(leg, goal) <= REAPER_FARTHEST * Scale * Spread) {
						continue;
					}
					double bx, by;
					From_Ground(Feet[leg].X, Feet[leg].Y, bx, by);
					double const hip = double(REAPER_HIP_OUT) * double(INV_SQRT2) * Scale;
					double const out = std::hypot(bx - ((leg < 2) ? hip : -hip), by - (((leg & 1) == 0) ? hip : -hip));
					if (out > farthest) {
						next = leg;
						farthest = out;
					}
				}
				if (next < 0) {
					break;
				}
				// It comes down for the next stand, or into this one where there is time for it.
				double const s = Own_Phase(next);
				double const swing = 1.0 - double(REAPER_DUTY);
				Lift(next, (s + swing > double(REAPER_DUTY)) ? std::max(1.0 - s, REAPER_QUICK) : swing, goal);
				if (sets_off) {
					// It goes in this very picture.
					Feet[next].First = true;
					Feet[next].Done = std::max(step, Feet[next].Length * ms / REAPER_WAIT_MS);
				}
				lifted++;
			}
			return;
		}
		if (lifted > 0) {
			Still = 0.0;
			return;
		}
		if (Run <= 0.0) {
			Phase = REAPER_FIRST[(Phase >= 0.5) ? 0 : 1];		// The two that have not gone last.
		}

		// It stands on all four: what the walk or a leap left astray goes home, two feet across from each other at a time.
		Still += ms;
		if (Still < REAPER_REST_MS || hold == REAPER_LIMP) {
			return;
		}
		int worst = 0;
		for (int leg = 1; leg < 4; ++leg) {
			worst = (Astray(leg, 0.0) > Astray(worst, 0.0)) ? leg : worst;
		}
		if (Astray(worst, 0.0) > REAPER_ASTRAY * Scale) {
			for (int leg : { worst, 3 - worst }) {
				if (Astray(leg, 0.0) > 0.25 * REAPER_ASTRAY * Scale) {
					Lift(leg, 1.0 - double(REAPER_DUTY), 0.0);
				}
			}
		}
	}
};

/*
 * A model shown as an upright picture. The voxel of a machine under its cloak is one picture whose depth rises by a third of a row for
 * every row above its lowest one. One that digs is such a picture too, cut off at the ground beforehand (GpuMeshInstance::CardDug).
 */
inline constexpr float CARD_NEARER = 2.0f;		// Keys. The ground keeps nothing of its lowest row, as with the models' own depth.

/*
 * The last row of a voxel's picture under its draw point, from how far the corners of its box reach in the view: the machine itself does not
 * get there, and the picture has four rows more (VoxelDrawSystem::Render_Gpu). The ground cuts the model where it cuts the voxel only if
 * both count their depth from the same row.
 */
inline int Picture_Last_Row(float top, float bottom)
{
	int const height = int(bottom - top);
	return int(0.5f * (top + bottom)) - (height + 8) / 2 + height + 7;
}

// The depth key of the row y of a picture whose lowest row is bottom. base: 0x8000 + the object's z adjust.
inline float Card_Key(float base, float bottom, float y)
{
	return base - bottom - (bottom - y) / 3.0f;
}

// How far the corners of one node reach: along its own axes, and in the view (left, top, right, bottom) while it is not turned.
struct NodeSpan
{
	float Lo[3] = { 1.0e9f, 1.0e9f, 1.0e9f };
	float Hi[3] = { -1.0e9f, -1.0e9f, -1.0e9f };
	float Seen[4] = { 1.0e9f, 1.0e9f, -1.0e9f, -1.0e9f };

	static void Widen(float box[4], float x, float y, float z)
	{
		float const right = INV_SQRT2 * (x + y);
		float const down = 0.5f * INV_SQRT2 * (x - y) - 0.8660254f * z;
		box[0] = std::min(box[0], right);
		box[1] = std::min(box[1], down);
		box[2] = std::max(box[2], right);
		box[3] = std::max(box[3], down);
	}

	void Take(float const at[3])
	{
		for (int k = 0; k < 3; ++k) {
			Lo[k] = std::min(Lo[k], at[k]);
			Hi[k] = std::max(Hi[k], at[k]);
		}
		Widen(Seen, at[0], at[1], at[2]);
	}

	// Widens a box in the view until it holds the node as it stands; a turned one by the corners of its own box. row: its matrix.
	void Add_To(float box[4], float const (* row)[4]) const
	{
		if (Lo[0] > Hi[0]) {
			return;
		}
		bool turned = false;
		for (int k = 0; k < 9; ++k) {
			turned = turned || std::fabs(row[k / 3][k % 3] - ((k % 4 == 0) ? 1.0f : 0.0f)) > 1.0e-5f;
		}
		if (!turned) {
			float at[4] = { 1.0e9f, 1.0e9f, -1.0e9f, -1.0e9f };
			Widen(at, row[0][3], row[1][3], row[2][3]);
			box[0] = std::min(box[0], at[0] + Seen[0]);
			box[1] = std::min(box[1], at[1] + Seen[1]);
			box[2] = std::max(box[2], at[0] + Seen[2]);
			box[3] = std::max(box[3], at[1] + Seen[3]);
			return;
		}
		for (int corner = 0; corner < 8; ++corner) {
			float const p[3] = { (corner & 1) ? Hi[0] : Lo[0], (corner & 2) ? Hi[1] : Lo[1], (corner & 4) ? Hi[2] : Lo[2] };
			float at[3];
			for (int k = 0; k < 3; ++k) {
				at[k] = row[k][0] * p[0] + row[k][1] * p[1] + row[k][2] * p[2] + row[k][3];
			}
			Widen(box, at[0], at[1], at[2]);
		}
	}

	// The same for what stands on the ground: only the part of the node between it and the height tall.
	void Add_Foot(float box[4], float const (* row)[4], float tall) const
	{
		if (Lo[0] > Hi[0]) {
			return;
		}
		float at[8][3];
		float low = 1.0e9f;
		for (int corner = 0; corner < 8; ++corner) {
			float const p[3] = { (corner & 1) ? Hi[0] : Lo[0], (corner & 2) ? Hi[1] : Lo[1], (corner & 4) ? Hi[2] : Lo[2] };
			for (int k = 0; k < 3; ++k) {
				at[corner][k] = row[k][0] * p[0] + row[k][1] * p[1] + row[k][2] * p[2] + row[k][3];
			}
			low = std::min(low, at[corner][2]);
		}
		if (low >= tall) {
			return;
		}
		for (float const (& corner)[3] : at) {
			Widen(box, corner[0], corner[1], std::clamp(corner[2], 0.0f, tall));
		}
	}
};

/*
 * How much nearer than its row says a plane of the ground is in the view so far right of and below one of its points, whose own key is
 * right: as whichever of the ground and a thing that high is nearer. fs_gpumesh.sc has the same for a shadow. up: its upward normal.
 */
inline float Ground_Nearer(float const up[3], float right, float down)
{
	float const over = -(INV_SQRT2 * right * (up[0] + up[1]) + down * (up[0] - up[1]) / INV_SQRT2)
		/ std::max(up[2] + (up[0] - up[1]) * SIN_60 / INV_SQRT2, 0.2f);
	return std::max(SIN_60 * over, over / SIN_60);
}

// Places for pictures of different sizes in one square texture, filled in rows; the highest ones have to come first.
struct CardShelf
{
	int Size = 0;
	int X = 0;
	int Y = 0;
	int High = 0;

	bool Place(int width, int height, int & x, int & y)
	{
		if (width > Size || height > Size) {
			return false;
		}
		if (X + width > Size) {
			X = 0;
			Y += High;
			High = 0;
		}
		if (Y + height > Size) {
			return false;
		}
		x = X;
		y = Y;
		X += width;
		High = std::max(High, height);
		return true;
	}
};

}	// namespace GpuMeshPose
