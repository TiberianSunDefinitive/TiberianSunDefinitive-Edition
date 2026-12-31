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

/*
 * How a machine on legs comes down when it is destroyed: from exactly the pose it was last drawn in, it staggers, its legs give way
 * and its body topples to one side and lies on the ground; the Reaper sinks between its folding legs. The feet stay where they stood
 * as long as the legs reach them, every joint stays closed, and whatever hangs in the air comes down. Drawing only. Pure maths on the
 * nodes that were shown, no engine types; tests/walkerwreck and the audit's film program use it as the engine does.
 */
namespace WalkerWreck
{
	using GpuMeshPose::Mat34;

	constexpr int LEGS_MAX = 4;
	constexpr int NODES_MAX = 32;

	struct Leg
	{
		int Thigh = -1;		// Its origin is the hip,
		int Shin = -1;		// the knee,
		int Foot = -1;		// and the ankle. Without one, the shin ends in a tip:
		float Tip[3] = {};
	};

	struct Arm
	{
		int Joint = -1;			// Turns about this node's origin
		unsigned Which = 0;		// and is made of these.
		bool Back = true;		// Its end points back to the feet as it falls, so that the ground turns it on with the fall; or it points anywhere.
	};

	struct Plan
	{
		int Legs = 0;				// 0: no machine this knows.
		Leg Of[LEGS_MAX];
		unsigned Hull = 0;			// The nodes that ride on the hips, one bit each,
		unsigned Upper = 0;			// those above the waist,
		int Waist = -1;				// whose joint is this node's origin,
		Arm Arms[2];				// The body does not lie on these: they give way.
		float Fall = 0.0f;			// How far it topples, radians,
		float Slump = 0.0f;			// how much farther the part above the waist,
		float Droop = 0.0f;			// and the arms.
		float Aside = 0.0f;			// The hips go this far to that side, mesh units.
		float Ahead[2] = {};		// It topples this much of a right angle towards its front, at the least and at the most.
		float Draw = 0.0f;			// Share of the way to the hips that the feet are drawn in as the legs fold.
		float Drag = 0.0f;			// Share of the fall that turns the feet with it.
		float Knee = 0.0f;			// A knee stays this high over the ground,
		float Dent = 0.0f;			// and the body lies this deep in it.
		float Start = 0.0f;			// Seconds of the game from the hit to the fall,
		float Down = 1.0f;			// and to the ground.
	};

	inline Plan Plan_Of(GpuMeshPose::RigKind rig, int nodes, float const (*pivots)[3])
	{
		Plan plan;
		auto const biped = [&plan](int left, int right) {
			plan.Legs = 2;
			plan.Of[0].Thigh = left;
			plan.Of[1].Thigh = right;
			for (int leg = 0; leg < 2; ++leg) {
				plan.Of[leg].Shin = plan.Of[leg].Thigh + 1;
				plan.Of[leg].Foot = plan.Of[leg].Thigh + 2;
			}
			plan.Start = 0.32f;		// The look's own WALKER_STAGGER_S and WALKER_COLLAPSE_S (vehicledeathmath.h).
			plan.Down = 1.35f;
			plan.Drag = 0.35f;
			plan.Ahead[1] = 0.05f;		// Any more, and it stands propped on its gun.
			plan.Knee = 2.0f;
			plan.Dent = 1.0f;
		};
		unsigned const all = (nodes >= 32) ? ~0u : (1u << std::max(nodes, 0)) - 1u;
		switch (rig) {
			case GpuMeshPose::RIG_TITAN:
			case GpuMeshPose::RIG_WOLVERINE:
			case GpuMeshPose::RIG_JUGGERNAUT:
				if (nodes < 8 || nodes > NODES_MAX) {
					return(plan);
				}
				biped(1, 4);
				plan.Hull = 1u;
				if (rig == GpuMeshPose::RIG_JUGGERNAUT && nodes > 13) {
					plan.Hull |= 3u << 12;		// The pylon it leans on when deployed.
				}
				plan.Upper = all & ~(plan.Hull | 0x7Eu);
				plan.Waist = 7;
				plan.Fall = (rig == GpuMeshPose::RIG_JUGGERNAUT) ? 1.36f : 1.40f;
				plan.Slump = 0.10f;
				plan.Aside = (rig == GpuMeshPose::RIG_WOLVERINE) ? 6.0f : 9.0f;
				if (rig == GpuMeshPose::RIG_WOLVERINE && nodes >= 16) {
					plan.Ahead[1] = 0.25f;
					plan.Arms[0] = Arm{ 8, 0xFu << 8 };
					plan.Arms[1] = Arm{ 12, 0xFu << 12 };
				}
				break;

			case GpuMeshPose::RIG_CORE_DEFENDER:
				if (nodes < 13 || nodes > NODES_MAX) {
					return(plan);
				}
				biped(7, 10);
				plan.Hull = 1u;
				plan.Upper = 0x7Eu;		// The gun and the shells are only there while it folds up.
				plan.Waist = 1;
				plan.Arms[0] = Arm{ 3, 3u << 3 };
				plan.Arms[1] = Arm{ 5, 3u << 5 };
				plan.Fall = 1.40f;
				plan.Slump = 0.10f;
				plan.Aside = 14.0f;
				plan.Knee = 4.0f;
				break;

			case GpuMeshPose::RIG_REAPER: {
				if (nodes < 16 || nodes > NODES_MAX || pivots == nullptr) {
					return(plan);
				}
				plan.Legs = 4;
				plan.Hull = 1u;
				float const scale = std::clamp(pivots[1][2] / 12.0f, 0.1f, 8.0f);		// Reaper_Scale (meshvehicle.h).
				for (int leg = 0; leg < 4; ++leg) {
					int const link = 4 + 3 * leg;
					plan.Hull |= 1u << link;
					plan.Of[leg].Thigh = link + 1;
					plan.Of[leg].Shin = link + 2;
					// Built standing, its tips are on the ground on the diagonals, 16.9 from the middle (REAPER_STAND).
					float const stand = 16.9f * scale * GpuMeshPose::INV_SQRT2;
					float const tip[3] = { (leg < 2) ? stand : -stand, ((leg & 1) == 0) ? stand : -stand, 0.0f };
					for (int k = 0; k < 3; ++k) {
						plan.Of[leg].Tip[k] = tip[k] - pivots[0][k] - pivots[link][k] - pivots[link + 1][k] - pivots[link + 2][k];
					}
				}
				plan.Upper = 0xEu;
				plan.Waist = 1;
				plan.Arms[0] = Arm{ 2, 1u << 2, false };
				plan.Arms[1] = Arm{ 3, 1u << 3, false };
				plan.Fall = 0.35f;
				plan.Slump = 0.95f;
				plan.Droop = 0.45f;
				plan.Aside = 2.0f * scale;
				plan.Ahead[0] = 0.6f;
				plan.Ahead[1] = 1.0f;
				plan.Draw = 0.30f;
				plan.Knee = 1.5f * scale;
				plan.Dent = 0.5f * scale;
				plan.Start = 0.20f;
				plan.Down = 2.2f;		// Its count of 64 ticks runs 4.3 seconds.
				break;
			}

			default:
				break;
		}
		return(plan);
	}

	struct V3
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
	};
	inline V3 operator+(V3 const & a, V3 const & b) { return V3{ a.X + b.X, a.Y + b.Y, a.Z + b.Z }; }
	inline V3 operator-(V3 const & a, V3 const & b) { return V3{ a.X - b.X, a.Y - b.Y, a.Z - b.Z }; }
	inline V3 operator*(V3 const & a, float k) { return V3{ a.X * k, a.Y * k, a.Z * k }; }
	inline float Dot(V3 const & a, V3 const & b) { return a.X * b.X + a.Y * b.Y + a.Z * b.Z; }
	inline V3 Cross(V3 const & a, V3 const & b) { return V3{ a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X }; }
	inline float Length(V3 const & a) { return std::sqrt(Dot(a, a)); }
	inline V3 Unit(V3 const & a, V3 const & otherwise)
	{
		float const n = Length(a);
		return (n > 1.0e-5f) ? a * (1.0f / n) : otherwise;
	}
	inline V3 Origin(Mat34 const & m) { return V3{ m.M[3], m.M[7], m.M[11] }; }
	inline V3 Turned(Mat34 const & m, V3 const & v)
	{
		V3 r;
		m.Rotate_Vec(v.X, v.Y, v.Z, r.X, r.Y, r.Z);
		return r;
	}
	inline void Move_To(Mat34 & m, V3 const & at) { m.M[3] = at.X; m.M[7] = at.Y; m.M[11] = at.Z; }

	// A turn about an axis of length 1 through the origin.
	inline Mat34 About(V3 const & a, float angle)
	{
		float const c = std::cos(angle);
		float const s = std::sin(angle);
		float const k = 1.0f - c;
		return Mat34{ {
			c + k * a.X * a.X, k * a.X * a.Y - s * a.Z, k * a.X * a.Z + s * a.Y, 0.0f,
			k * a.Y * a.X + s * a.Z, c + k * a.Y * a.Y, k * a.Y * a.Z - s * a.X, 0.0f,
			k * a.Z * a.X - s * a.Y, k * a.Z * a.Y + s * a.X, c + k * a.Z * a.Z, 0.0f } };
	}

	// The shortest turn from one direction to another, or this share of it.
	inline Mat34 Arc(V3 const & from, V3 const & to, float share = 1.0f)
	{
		V3 const axis = Cross(from, to);
		float const s = Length(axis);
		if (s < 1.0e-6f) {
			return Mat34::Identity();
		}
		return About(axis * (1.0f / s), std::atan2(s, Dot(from, to)) * share);
	}

	// The turn that takes a bone and the axis its knee turns about, at right angles to each other, to where both are now.
	inline Mat34 Bone_Turn(V3 const & bone0, V3 const & hinge0, V3 const & bone, V3 const & hinge)
	{
		V3 const third0 = Cross(bone0, hinge0);
		V3 const third = Cross(bone, hinge);
		return Mat34{ {
			bone.X * bone0.X + hinge.X * hinge0.X + third.X * third0.X, bone.X * bone0.Y + hinge.X * hinge0.Y + third.X * third0.Y, bone.X * bone0.Z + hinge.X * hinge0.Z + third.X * third0.Z, 0.0f,
			bone.Y * bone0.X + hinge.Y * hinge0.X + third.Y * third0.X, bone.Y * bone0.Y + hinge.Y * hinge0.Y + third.Y * third0.Y, bone.Y * bone0.Z + hinge.Y * hinge0.Z + third.Y * third0.Z, 0.0f,
			bone.Z * bone0.X + hinge.Z * hinge0.X + third.Z * third0.X, bone.Z * bone0.Y + hinge.Z * hinge0.Y + third.Z * third0.Y, bone.Z * bone0.Z + hinge.Z * hinge0.Z + third.Z * third0.Z, 0.0f } };
	}

	// The same machine, turned by this about one point and set down with that point at another.
	inline Mat34 Carried(Mat34 const & turn, Mat34 const & node, V3 const & about, V3 const & to)
	{
		Mat34 r = Multiply(turn, node);
		Move_To(r, to + Turned(turn, Origin(node) - about));
		return r;
	}

	struct Fall
	{
		float Heading = 0.0f;				// Which way it topples, radians counter-clockwise from the mesh's x axis.
		float Up[3] = { 0.0f, 0.0f, 1.0f };	// The ground's upward normal,
		float Over = 0.0f;					// and how high over it the nodes' origin is.
		float Phase = 0.0f;					// Of the shudder, 0 .. 1.
	};

	// Side is -1 or 1; lean, 0 .. 1, how much towards the front as well.
	inline float Heading_Of(Plan const & plan, Mat34 const * shown, float side, float lean)
	{
		Mat34 const & body = shown[std::max(plan.Waist, 0)];
		float const ahead = std::atan2(body.M[4], body.M[0]);
		return ahead + side * 0.5f * GpuMeshPose::PI_F * (1.0f - plan.Ahead[0] - (plan.Ahead[1] - plan.Ahead[0]) * std::clamp(lean, 0.0f, 1.0f));
	}

	// How far it has fallen, 0 .. 1, with a small jolt as it strikes the ground.
	inline float Fallen(Plan const & plan, float seconds)
	{
		float const u = std::clamp((seconds - plan.Start) / std::max(plan.Down - plan.Start, 0.05f), 0.0f, 1.0f);
		float const since = seconds - plan.Down;
		float const jolt = (since > 0.0f && since < 0.24f) ? 0.035f * std::sin(GpuMeshPose::PI_F * since / 0.24f) : 0.0f;
		return u * u - jolt;
	}

	/*
	 * The nodes this many seconds of the game after the hit. extent(nodes, which, up, low, high) gives how far these nodes reach
	 * above the plane of that normal through the origin (GpuMesh_Extent).
	 */
	template<typename Extent>
	inline void Pose(Plan const & plan, Mat34 const * shown, int count, Fall const & how, float seconds, Extent && extent, Mat34 * out)
	{
		std::copy(shown, shown + count, out);
		if (plan.Legs <= 0 || seconds <= 0.0f) {
			return;
		}
		V3 const zenith{ 0.0f, 0.0f, 1.0f };
		V3 const up{ how.Up[0], how.Up[1], std::max(how.Up[2], 0.2f) };
		V3 const way{ std::cos(how.Heading), std::sin(how.Heading), 0.0f };
		V3 const axis{ -way.Y, way.X, 0.0f };
		auto const ground = [&how, &up](V3 const & at) { return -how.Over - (up.X * at.X + up.Y * at.Y) / up.Z; };
		// The lowest of these nodes over the ground.
		auto const clear = [&](unsigned which) {
			float low = 0.0f;
			float high = 0.0f;
			extent(out, which, how.Up, low, high);
			return how.Over + low;
		};

		float const fallen = Fallen(plan, seconds);
		float const landed = std::clamp(seconds / 0.30f, 0.0f, 1.0f);		// What was lifted is down.
		float const quake = 0.045f * std::min(seconds / 0.06f, 1.0f) * std::max(1.0f - seconds / std::max(plan.Down, 0.1f), 0.0f)
			* std::sin(50.0f * seconds + 6.2831853f * how.Phase);

		// Hips and trunk.
		Mat34 const turn = Multiply(Arc(zenith, Unit(up, zenith), std::clamp(fallen, 0.0f, 1.0f)), About(axis, plan.Fall * fallen + quake));
		V3 const hips = Origin(shown[0]);
		float const stood = hips.Z - ground(hips);
		V3 at = hips + way * (plan.Aside * fallen);
		at.Z += ground(at) - ground(hips) - stood * fallen;
		V3 waist = at;
		Mat34 const upper = Multiply(About(axis, plan.Slump * fallen), turn);
		if (plan.Waist >= 0) {
			waist = at + Turned(turn, Origin(shown[plan.Waist]) - hips);
		}
		for (int n = 0; n < count; ++n) {
			if ((plan.Hull >> n) & 1u) {
				out[n] = Carried(turn, shown[n], hips, at);
			} else if ((plan.Upper >> n) & 1u) {
				out[n] = Carried(upper, shown[n], Origin(shown[plan.Waist]), waist);
			}
		}
		auto const swing = [out, count](Arm const & arm, V3 const & about, float angle) {
			V3 const joint = Origin(out[arm.Joint]);
			Mat34 const by = About(about, angle);
			for (int n = 0; n < count; ++n) {
				if ((arm.Which >> n) & 1u) {
					out[n] = Carried(by, out[n], joint, joint);
				}
			}
		};
		unsigned const body = (plan.Hull | plan.Upper) & ((count >= 32) ? ~0u : (1u << count) - 1u);
		float const dent = plan.Dent * std::clamp(fallen, 0.0f, 1.0f);
		float const raise = std::max(-(clear(body & ~(plan.Arms[0].Which | plan.Arms[1].Which)) + dent), 0.0f);
		for (int n = 0; n < count; ++n) {
			if ((body >> n) & 1u) {
				out[n].M[11] += raise;
			}
		}
		at.Z += raise;
		for (Arm const & arm : plan.Arms) {
			if (arm.Joint < 0 || arm.Joint >= count) {
				continue;
			}
			if (plan.Droop != 0.0f) {
				Mat34 const & m = out[arm.Joint];
				swing(arm, Unit(V3{ m.M[1], m.M[5], m.M[9] }, zenith), plan.Droop * fallen);
			}
			if (clear(arm.Which) + dent < 0.0f) {
				// Under the ground: up it goes, by no more than it has to.
				Mat34 kept[NODES_MAX];
				std::copy(out, out + count, kept);
				auto const turned = [&](V3 const & about, float angle) {
					std::copy(kept, kept + count, out);
					swing(arm, about, angle);
					return clear(arm.Which) + dent;
				};
				V3 about = axis;
				if (!arm.Back) {
					// The level axis about which its lowest point rises fastest.
					float const least = turned(axis, 0.0f);
					about = Unit(V3{ turned(V3{ 1.0f, 0.0f, 0.0f }, 0.01f) - least, turned(V3{ 0.0f, 1.0f, 0.0f }, 0.01f) - least, 0.0f }, axis);
				}
				auto const under = [&](float angle) { return turned(about, angle) < 0.0f; };
				constexpr float STEP = 0.2f;
				float angle = STEP;
				while (angle < 2.2f && under(angle)) {
					angle += STEP;
				}
				float low = angle - STEP;
				for (int half = 0; half < 5; ++half) {
					float const mid = 0.5f * (low + angle);
					(under(mid) ? low : angle) = mid;
				}
				under(angle);
			}
		}

		for (int k = 0; k < plan.Legs; ++k) {
			Leg const & leg = plan.Of[k];
			if (leg.Thigh < 0 || leg.Shin >= count || leg.Foot >= count) {
				continue;
			}
			V3 const hip0 = Origin(shown[leg.Thigh]);
			V3 const knee0 = Origin(shown[leg.Shin]);
			V3 ankle0;
			if (leg.Foot >= 0) {
				ankle0 = Origin(shown[leg.Foot]);
			} else {
				shown[leg.Shin].Transform_Point(leg.Tip[0], leg.Tip[1], leg.Tip[2], ankle0.X, ankle0.Y, ankle0.Z);
			}
			float const thigh = Length(knee0 - hip0);
			float const shin = Length(ankle0 - knee0);
			float const reach = Length(ankle0 - hip0);
			float const longest = std::max(0.998f * (thigh + shin), reach);
			float const shortest = std::min(1.03f * std::fabs(thigh - shin) + 0.2f, reach);
			V3 const hip = at + Turned(turn, hip0 - hips);

			// The foot, flat on the ground and turned a little with the fall.
			V3 ankle = ankle0;
			float sole = 0.0f;
			if (leg.Foot >= 0) {
				Mat34 & foot = out[leg.Foot];
				V3 const top = Unit(V3{ foot.M[2], foot.M[6], foot.M[10] }, zenith);
				foot = Multiply(Multiply(About(axis, plan.Drag * plan.Fall * std::max(fallen, 0.0f)), Arc(top, Unit(up, zenith), landed)), foot);
				Move_To(foot, V3{ ankle0.X, ankle0.Y, 0.0f });
				sole = -clear(1u << leg.Foot) - ground(ankle0);
			}
			ankle.Z += (ground(ankle0) + sole - ankle0.Z) * landed * landed;

			// Out of its reach it is dragged along, and pushed out where the body comes down on it.
			V3 to = ankle - hip;
			if (plan.Draw > 0.0f) {
				V3 const drawn = V3{ to.X, to.Y, 0.0f } * (-plan.Draw * std::max(fallen, 0.0f));
				ankle.Z += ground(ankle + drawn) - ground(ankle);
				ankle = ankle + drawn;
				to = ankle - hip;
			}
			float flat = std::hypot(to.X, to.Y);
			// Ground too far below the hips to be reached yet: it hangs over it rather than dart in under them.
			float const spread = 0.7f * std::clamp(1.0f - fallen, 0.0f, 1.0f) * std::min(flat, longest);
			float const deepest = std::sqrt(longest * longest - spread * spread);
			if (-to.Z > deepest) {
				ankle.Z = hip.Z - deepest;
				to.Z = -deepest;
			}
			float const far2 = longest * longest - to.Z * to.Z;
			float const near2 = shortest * shortest - to.Z * to.Z;
			float want = flat;
			if (flat * flat > far2) {
				want = std::sqrt(std::max(far2, 0.0f));
			} else if (flat * flat < near2) {
				want = std::sqrt(near2);
			}
			if (want != flat) {
				V3 const out_way = (flat > 1.0e-3f) ? V3{ to.X / flat, to.Y / flat, 0.0f } : way;
				V3 const moved{ hip.X + out_way.X * want, hip.Y + out_way.Y * want, 0.0f };
				ankle.Z += (ground(moved) - ground(ankle)) * landed * landed;
				ankle.X = moved.X;
				ankle.Y = moved.Y;
				to = ankle - hip;
			}
			float const apart = std::clamp(Length(to), std::fabs(thigh - shin) + 1.0e-3f, thigh + shin - 1.0e-4f);
			V3 const line = Unit(to, V3{ 0.0f, 0.0f, -1.0f });

			// The knee keeps the side it was bent to, as the hips carry it, but gives way to the ground as far as that takes no jump.
			V3 const line0 = Unit(ankle0 - hip0, V3{ 0.0f, 0.0f, -1.0f });
			V3 const bent0 = (knee0 - hip0) - line0 * Dot(knee0 - hip0, line0);
			V3 const front{ shown[0].M[0], shown[0].M[4], shown[0].M[8] };
			V3 const bend0 = Unit(bent0, Unit(front - line0 * Dot(front, line0), zenith));
			V3 bend = Turned(turn, bend0);
			bend = Unit(bend - line * Dot(bend, line), zenith);
			float const along = (thigh * thigh - shin * shin + apart * apart) / (2.0f * apart);
			float const out_by = std::sqrt(std::max(thigh * thigh - along * along, 0.0f));
			V3 knee = hip + line * along + bend * out_by;
			V3 const rise = Unit(zenith - line * Dot(zenith, line), bend);
			float const floor = std::min(plan.Knee, knee0.Z - ground(knee0));
			float const deep = ground(knee) + floor - knee.Z;
			if (deep > 0.0f && out_by > 0.01f) {
				bend = Unit(bend + rise * std::min(deep / out_by, 0.8f), bend);
				knee = hip + line * along + bend * out_by;
			}

			// The knee is a hinge: its axis goes along with both bones, so neither can roll over about its own length.
			V3 const foot_at = hip + line * apart;
			V3 const hinge0 = Cross(line0, bend0);
			V3 const hinge = Cross(line, bend);
			out[leg.Thigh] = Multiply(Bone_Turn(Unit(knee0 - hip0, line0), hinge0, Unit(knee - hip, line), hinge), shown[leg.Thigh]);
			Move_To(out[leg.Thigh], hip);
			out[leg.Shin] = Multiply(Bone_Turn(Unit(ankle0 - knee0, line0), hinge0, Unit(foot_at - knee, line), hinge), shown[leg.Shin]);
			Move_To(out[leg.Shin], knee);
			if (leg.Foot >= 0) {
				Move_To(out[leg.Foot], foot_at);
			}
		}
	}
}
