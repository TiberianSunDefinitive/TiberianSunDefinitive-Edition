/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "infantryanim3d.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

/*
 * The limp body of a dead soldier: his model's own joints, moved by what killed him, by his weight and by the ground. Rigid parts held
 * together by position (XPBD with small steps). For drawing only: floating point, and nothing the simulation may read. No engine types;
 * unit-tested. Places are in mesh units and in the mesh's axes (x east, y north, z up) from a fixed origin, time is in ticks.
 */
namespace Ragdoll
{
	using GpuMeshPose::Mat34;

	inline constexpr int SUBSTEPS = 10;
	inline constexpr float STEP = 1.0f / static_cast<float>(SUBSTEPS);
	inline constexpr float GRAVITY = 0.30f;
	inline constexpr float WATER_KEEP = 0.75f;			// Of his speed, each tick in water,
	inline constexpr int GUN_TICKS = 30;				// A weapon left on the shore stays this long after him.
	inline constexpr float WATER_GRAVITY = 0.55f;		// which has him go down about two units a tick.
	inline constexpr float WALL_STEP = 6.9f;			// Half a level: ground this much higher is a wall.
	inline constexpr float FASTEST = 14.0f;
	inline constexpr float FASTEST_TURN = 1.6f;
	inline constexpr float REST_SPEED = 0.06f;
	inline constexpr int REST_TICKS = 6;
	inline constexpr float SETTLED_SPEED = 0.12f;		// Once he has lain a while, a slope moves him less and less.
	inline constexpr float SETTLED_MORE = 0.005f;
	inline constexpr int SETTLE_TICKS = 30;
	inline constexpr int TICKS_MOST = 220;				// He lies still by then, whatever he hangs on.
	inline constexpr float HUMAN_CHEST = 5.93f;			// From the chest's joint to the head's; bigger builds are measured by it.

	struct Vec
	{
		float X = 0.0f;
		float Y = 0.0f;
		float Z = 0.0f;
	};

	inline Vec operator+(Vec const & a, Vec const & b) {return(Vec{a.X + b.X, a.Y + b.Y, a.Z + b.Z});}
	inline Vec operator-(Vec const & a, Vec const & b) {return(Vec{a.X - b.X, a.Y - b.Y, a.Z - b.Z});}
	inline Vec operator*(Vec const & a, float s) {return(Vec{a.X * s, a.Y * s, a.Z * s});}
	inline float Dot(Vec const & a, Vec const & b) {return(a.X * b.X + a.Y * b.Y + a.Z * b.Z);}
	inline Vec Cross(Vec const & a, Vec const & b) {return(Vec{a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X});}
	inline float Length(Vec const & a) {return(std::sqrt(Dot(a, a)));}
	inline Vec Unit(Vec const & a, Vec const & otherwise)
	{
		float const length = Length(a);
		return((length > 1.0e-5f) ? a * (1.0f / length) : otherwise);
	}

	struct Quat
	{
		float X = 0.0f;
		float Y = 0.0f;
		float Z = 0.0f;
		float W = 1.0f;
	};

	inline Quat operator*(Quat const & a, Quat const & b)
	{
		return(Quat{
			a.W * b.X + a.X * b.W + a.Y * b.Z - a.Z * b.Y,
			a.W * b.Y - a.X * b.Z + a.Y * b.W + a.Z * b.X,
			a.W * b.Z + a.X * b.Y - a.Y * b.X + a.Z * b.W,
			a.W * b.W - a.X * b.X - a.Y * b.Y - a.Z * b.Z});
	}
	inline Quat Back(Quat const & q) {return(Quat{-q.X, -q.Y, -q.Z, q.W});}
	inline Vec Rotate(Quat const & q, Vec const & v)
	{
		Vec const u{q.X, q.Y, q.Z};
		Vec const t = Cross(u, v) * 2.0f;
		return(v + t * q.W + Cross(u, t));
	}
	inline Quat Unit(Quat const & q)
	{
		float raw[4] = {q.X, q.Y, q.Z, q.W};
		InfantryAnim3D::Normalize_Quat(raw);
		return(Quat{raw[0], raw[1], raw[2], raw[3]});
	}
	inline Quat About(Vec const & axis, float angle)
	{
		float const s = std::sin(0.5f * angle);
		return(Quat{axis.X * s, axis.Y * s, axis.Z * s, std::cos(0.5f * angle)});
	}
	// Turned a little by this vector, as long as the angle.
	inline Quat Turned(Quat const & q, Vec const & by)
	{
		Quat const d = Quat{by.X, by.Y, by.Z, 0.0f} * q;
		return(Unit(Quat{q.X + 0.5f * d.X, q.Y + 0.5f * d.Y, q.Z + 0.5f * d.Z, q.W + 0.5f * d.W}));
	}
	inline Quat Between(Quat const & a, Quat const & b, float share)
	{
		float const from[4] = {a.X, a.Y, a.Z, a.W};
		float const to[4] = {b.X, b.Y, b.Z, b.W};
		float out[4];
		InfantryAnim3D::Slerp_Quat(from, to, share, out);
		return(Quat{out[0], out[1], out[2], out[3]});
	}

	// The ground under a place.
	struct Ground
	{
		float Z = 0.0f;
		Vec Up{0.0f, 0.0f, 1.0f};
		float Grip = 0.85f;
		bool Solid = false;			// A structure, a wall or the end of the map.
		bool Water = false;			// Z is its surface.
	};

	enum PartID : int
	{
		PELVIS, CHEST, HEAD, UARM_R, FARM_R, UARM_L, FARM_L, THIGH_R, SHIN_R, THIGH_L, SHIN_L, GUN, GUN_2, PART_COUNT
	};

	inline constexpr int PARENTS[PART_COUNT] = {-1, PELVIS, CHEST, CHEST, UARM_R, CHEST, UARM_L, PELVIS, THIGH_R, PELVIS, THIGH_L, -1, -1};
	inline constexpr float MASSES[PART_COUNT] = {14.0f, 22.0f, 6.0f, 4.0f, 3.0f, 4.0f, 3.0f, 9.0f, 6.0f, 9.0f, 6.0f, 3.0f, 3.0f};

	// The part a node of either rig moves with.
	inline int Part_Of(int node, bool skinned)
	{
		using namespace GpuMeshPose;
		static constexpr int SKINNED[INS_COUNT] = {PELVIS, CHEST, HEAD, UARM_R, FARM_R, FARM_R, FARM_R, THIGH_R, SHIN_R, SHIN_R,
			UARM_L, FARM_L, FARM_L, FARM_L, THIGH_L, SHIN_L, SHIN_L, GUN, GUN_2};
		static constexpr int JOINTED[IN_COUNT] = {PELVIS, CHEST, HEAD, UARM_L, FARM_L, UARM_R, FARM_R, GUN, THIGH_L, SHIN_L, THIGH_R, SHIN_R};
		static_assert(IN_UARM_L == 3 && IN_FARM_L == 4 && IN_UARM_R == 5 && IN_FARM_R == 6 && IN_WEAPON == 7
			&& IN_THIGH_L == 8 && IN_SHIN_L == 9 && IN_THIGH_R == 10 && IN_SHIN_R == 11);
		return(skinned ? SKINNED[node] : JOINTED[node]);
	}

	// A model's outermost points by node, in the node's own axes from its joint.
	struct Shape
	{
		bool IsSkinned = false;
		int NodeCount = 0;
		uint32_t Worn = 0;			// Weapon nodes that hang on his back: a jet pack.
		std::vector<Vec> Points[InfantryAnim3D::MAX_NODES];
	};

	struct Part
	{
		bool IsHere = false;
		Vec X;						// Its middle.
		Quat Q;						// Its first node's turn.
		Vec V;
		Vec W;
		Vec WasX;					// Before this small step.
		Quat WasQ;
		Vec OldX;					// Before this tick, to draw between the two.
		Quat OldQ;

		float InvMass = 0.0f;
		float InvAcross = 0.0f;		// Turning across its length, and about it.
		float InvAlong = 0.0f;
		Vec Axis;
		std::vector<Vec> Points;	// From its middle, in its own axes.

		Vec AtParent;				// The joint, from the parent's middle and from its own.
		Vec AtSelf;
		Vec Bone;					// To its far end.
		Quat Held;					// Its turn against the parent when he was last seen.
		float Slack = 0.0f;			// What that was beyond the joint's limit. Goes away.

		Ground Under;
		Vec UnderAt;
		bool IsIn = false;			// In water.

		Vec FreeAt;					// Where he was last outside every wall,
		bool IsLoose = false;		// unless he has been in one from the start.
		bool IsFenced = false;		// A wall is there: he gets no farther against this direction.
		Vec FenceAt;
		Vec FenceOut;

		Mat34 Turn(void) const
		{
			float const q[4] = {Q.X, Q.Y, Q.Z, Q.W};
			float const none[3] = {0.0f, 0.0f, 0.0f};
			return(InfantryAnim3D::Quat_To_Mat34(q, none));
		}

		Vec Spun(Vec const & turn) const		// What a turning push does to it.
		{
			Vec const along = Rotate(Q, Axis);
			return(turn * InvAcross + along * (Dot(along, turn) * (InvAlong - InvAcross)));
		}
	};

	inline Vec Apply(Mat34 const & m, Vec const & v)
	{
		Vec out;
		m.Rotate_Vec(v.X, v.Y, v.Z, out.X, out.Y, out.Z);
		return(out);
	}

	class Doll
	{
		public:
			bool Is_Set(void) const {return(Parts[PELVIS].IsHere);}
			bool Is_Still(void) const {return(StillTicks >= REST_TICKS);}
			bool Has_Landed(void) const {return(LandedTick >= 0);}
			int Landed_Tick(void) const {return(LandedTick);}
			int Water_Tick(void) const {return(WaterTick);}
			Vec const & Water_Place(void) const {return(WaterAt);}		// Where his trunk or his head first did.
			bool Fell_In(void) const {return(WaterTick - FirstTick > 2);}		// Else he lay or stood there already.
			bool Is_Wet(void) const {return(IsWet);}					// Some part of him is in water, which stands this high.
			float Water_Level(void) const {return(WaterLevel);}
			int Under_Tick(void) const {return(UnderTick);}				// When the last of him was under it. His weapon may still show.
			bool Is_Sunk(void) const {return(IsSunk);}
			float Strain(int part) const {return(PARENTS[part] >= 0 ? Length(Beyond(part, 0.0f)) : 0.0f);}		// How far that joint is beyond its limit.
			int Age(void) const {return(Ticks);}
			Part const & Get(int part) const {return(Parts[part]);}

			/*
			 * As he was last seen: this pose with its facing, standing at this place, all of him moving at this speed and turning about
			 * his middle. chance is any number of his own; his limbs do not all fly alike.
			 */
			void Start(Shape const & shape, InfantryAnim3D::Pose const & pose, uint32_t hide, float yaw, Vec const & at, Vec const & speed, Vec const & spin, unsigned chance);

			// One tick. ground_at(place) tells the Ground there.
			template<class GroundAt> void Tick(GroundAt ground_at);

			// He falls again when the ground has gone from under him, or the ice.
			template<class GroundAt> void Look_Down(GroundAt ground_at)
			{
				if (Is_Set() && Is_Still() && !IsSunk) {
					Ground const now = ground_at(Parts[PELVIS].X);
					if (now.Water != RestGround.Water || std::fabs(now.Z - RestGround.Z) > 1.5f) {
						StillTicks = 0;
						LandedTick = -1;
						FirstTick = Ticks;
					}
				}
			}

			// Where his hips are, this share of a tick after the last one but one.
			Vec Middle(float share) const {return(Parts[PELVIS].OldX + (Parts[PELVIS].X - Parts[PELVIS].OldX) * share);}
			Vec Speed(void) const {return(Parts[PELVIS].V);}

			// Every node of the model, from this place.
			void Shown(float share, Vec const & from, InfantryAnim3D::Pose & out) const;

		private:
			struct Touch
			{
				int Which = 0;
				Vec Arm;
				float Push = 0.0f;
				float Closing = 0.0f;
			};

			Part Parts[PART_COUNT];
			int NodeCount = 0;
			uint32_t Hide = 0;
			int NodePart[InfantryAnim3D::MAX_NODES] = {};
			Vec NodeAt[InfantryAnim3D::MAX_NODES];		// From the part's middle, in its axes.
			Quat NodeTurn[InfantryAnim3D::MAX_NODES];
			float Scale = 1.0f;
			float Apart[4] = {};		// What keeps his arms out of his trunk and his legs out of each other.
			int Ticks = 0;
			int FirstTick = 0;			// Of this fall.
			int StillTicks = 0;
			int LandedTick = -1;
			int WaterTick = -1;
			int UnderTick = -1;
			bool IsWet = false;
			float WaterLevel = 0.0f;
			Vec WaterAt;
			bool IsSunk = false;
			Ground RestGround;
			std::vector<Touch> Touches;

			static float Angle(Vec const & a, Vec const & b) {return(std::acos(std::clamp(Dot(a, b), -1.0f, 1.0f)));}

			void Turn_Apart(Part & parent, Part & child, Vec const & by)
			{
				float const angle = Length(by);
				if (angle < 1.0e-5f) {
					return;
				}
				Vec const axis = by * (1.0f / angle);
				float const a = Dot(axis, parent.Spun(axis));
				float const b = Dot(axis, child.Spun(axis));
				float const most = std::min(angle, 0.12f) / (a + b);
				parent.Q = Turned(parent.Q, parent.Spun(axis) * -most);
				child.Q = Turned(child.Q, child.Spun(axis) * most);
			}

			void Hold_Joint(Part & parent, Part & child)
			{
				Vec const a = Rotate(parent.Q, parent_arm(child));
				Vec const b = Rotate(child.Q, child.AtSelf);
				Vec const gap = (child.X + b) - (parent.X + a);
				float const wide = Length(gap);
				if (wide < 1.0e-6f) {
					return;
				}
				Vec const n = gap * (1.0f / wide);
				Vec const an = Cross(a, n);
				Vec const bn = Cross(b, n);
				float const give = parent.InvMass + Dot(an, parent.Spun(an)) + child.InvMass + Dot(bn, child.Spun(bn));
				float const push = wide / give;
				parent.X = parent.X + n * (push * parent.InvMass);
				child.X = child.X - n * (push * child.InvMass);
				parent.Q = Turned(parent.Q, parent.Spun(an) * push);
				child.Q = Turned(child.Q, child.Spun(bn) * -push);
			}
			static Vec const & parent_arm(Part const & child) {return(child.AtParent);}

			// How far this joint is beyond its limit, and the turn that would bring the child back.
			Vec Beyond(int which, float slack) const;
			void Hold_Limits(int which);
			void Keep_Apart(int a, int b, float least);
			void Meet_Ground(void);
			void Rub(void);
			void Damp(float calm);
	};

	inline void Doll::Start(Shape const & shape, InfantryAnim3D::Pose const & pose, uint32_t hide, float yaw, Vec const & at, Vec const & speed, Vec const & spin, unsigned chance)
	{
		using namespace GpuMeshPose;
		*this = Doll{};
		NodeCount = std::min(shape.NodeCount, static_cast<int>(pose.NodeCount));
		Hide = pose.HideMask | hide;

		// Every node as he stood there.
		Quat const facing = About(Vec{0.0f, 0.0f, 1.0f}, yaw + pose.YawDeltaRad);
		Vec place[InfantryAnim3D::MAX_NODES];
		Quat turn[InfantryAnim3D::MAX_NODES];
		int first[PART_COUNT];
		std::fill(first, first + PART_COUNT, -1);
		for (int n = 0; n < NodeCount; n++) {
			InfantryAnim3D::NodePose const & node = pose.Nodes[n];
			place[n] = at + Rotate(facing, Vec{node.T[0], node.T[1], node.T[2]});
			turn[n] = facing * Quat{node.Q[0], node.Q[1], node.Q[2], node.Q[3]};
		}
		for (int n = 0; n < NodeCount; n++) {
			int part = Part_Of(n, shape.IsSkinned);
			if (((Hide >> n) & 1u) != 0u) {
				NodePart[n] = -1;
				continue;
			}
			if (((shape.Worn >> n) & 1u) != 0u) {
				part = CHEST;
			}
			NodePart[n] = part;
			if (first[part] < 0) {
				first[part] = n;
			}
		}
		Scale = Length(place[shape.IsSkinned ? int(INS_HEAD) : int(IN_HEAD)] - place[shape.IsSkinned ? int(INS_CHEST) : int(IN_TORSO)]) / HUMAN_CHEST;
		Scale = std::clamp(Scale, 0.6f, 2.5f);

		for (int p = 0; p < PART_COUNT; p++) {
			int const main = first[p];
			if (main < 0 || (PARENTS[p] >= 0 && !Parts[PARENTS[p]].IsHere)) {
				continue;
			}
			Part & part = Parts[p];
			part.IsHere = true;
			part.Q = turn[main];
			Quat const undo = Back(part.Q);

			std::vector<Vec> points;		// From the joint, in the part's axes.
			for (int n = 0; n < NodeCount; n++) {
				if (NodePart[n] != p || (n != main && p == CHEST)) {
					continue;				// A jet pack's wings would hold him off the ground.
				}
				for (Vec const & v : shape.Points[n]) {
					points.push_back(Rotate(undo, place[n] - place[main] + Rotate(turn[n], v)));
				}
			}
			if (points.empty()) {
				points = {Vec{0.5f, 0.0f, 0.0f}, Vec{-0.5f, 0.0f, 0.0f}, Vec{0.0f, 0.5f, 0.0f}, Vec{0.0f, -0.5f, 0.0f}, Vec{0.0f, 0.0f, 0.5f}, Vec{0.0f, 0.0f, -0.5f}};
			}
			Vec low = points[0], high = points[0];
			for (Vec const & v : points) {
				low = Vec{std::min(low.X, v.X), std::min(low.Y, v.Y), std::min(low.Z, v.Z)};
				high = Vec{std::max(high.X, v.X), std::max(high.Y, v.Y), std::max(high.Z, v.Z)};
			}
			Vec const middle = (low + high) * 0.5f;
			part.X = place[main] + Rotate(part.Q, middle);

			Vec far_end;
			for (Vec const & v : points) {
				Vec const from = v - middle;
				if (Length(from) > Length(far_end)) {
					far_end = from;
				}
				if (std::none_of(part.Points.begin(), part.Points.end(), [&from](Vec const & other) {return(Length(other - from) < 0.4f);})) {
					part.Points.push_back(from);
				}
			}
			bool const is_limb = p >= UARM_R;
			part.Axis = is_limb ? Unit(far_end, Vec{0.0f, 0.0f, 1.0f}) : Vec{0.0f, 0.0f, 1.0f};
			float along = 0.0f, across = 0.0f;
			for (Vec const & v : part.Points) {
				float const far_along = Dot(v, part.Axis);
				along = std::max(along, std::fabs(far_along));
				across = std::max(across, Length(v - part.Axis * far_along));
			}
			along = std::max(along * 2.0f, 1.0f);
			across = std::max(across * 0.8f, 0.5f);
			float const mass = MASSES[p] * Scale * Scale * Scale;
			float const inertia_across = mass * (3.0f * across * across + along * along) / 12.0f;
			float const inertia_along = std::max(0.5f * mass * across * across, 0.35f * inertia_across);
			part.InvMass = 1.0f / mass;
			part.InvAcross = 1.0f / inertia_across;
			part.InvAlong = 1.0f / inertia_along;

			for (int n = 0; n < NodeCount; n++) {
				if (NodePart[n] == p) {
					NodeAt[n] = Rotate(undo, place[n] - part.X);
					NodeTurn[n] = undo * turn[n];
				}
			}
			part.AtSelf = middle * -1.0f;
			part.Bone = Unit(middle, Vec{0.0f, 0.0f, -1.0f});
			if (PARENTS[p] >= 0) {
				Part & parent = Parts[PARENTS[p]];
				part.AtParent = Rotate(Back(parent.Q), place[main] - parent.X);
				part.Held = Back(parent.Q) * part.Q;
				if (p == FARM_R || p == FARM_L || p == SHIN_R || p == SHIN_L) {
					parent.Bone = Unit(Rotate(Back(parent.Q), place[main] - place[first[PARENTS[p]]]), parent.Bone);
				}
			}
		}
		for (int n = 0; n < NodeCount; n++) {
			if (NodePart[n] >= 0 && !Parts[NodePart[n]].IsHere) {
				Hide |= 1u << n;
				NodePart[n] = -1;
			}
		}
		if (!Is_Set()) {
			return;
		}

		// Beyond what its limits allow is how he may stand, but not how he may lie.
		for (int p = 0; p < PART_COUNT; p++) {
			if (Parts[p].IsHere && PARENTS[p] >= 0) {
				Parts[p].Slack = Length(Beyond(p, 0.0f));
			}
		}
		auto const apart = [this](int a, int b, float least) {
			return((Parts[a].IsHere && Parts[b].IsHere) ? std::min(least * Scale, 0.95f * Length(Parts[a].X - Parts[b].X)) : 0.0f);
		};
		Apart[0] = apart(FARM_R, CHEST, 3.8f);
		Apart[1] = apart(FARM_L, CHEST, 3.8f);
		Apart[2] = apart(THIGH_R, THIGH_L, 3.0f);
		Apart[3] = apart(SHIN_R, SHIN_L, 2.6f);

		Vec middle;
		float mass = 0.0f;
		for (Part const & part : Parts) {
			if (part.IsHere) {
				middle = middle + part.X * (1.0f / part.InvMass);
				mass += 1.0f / part.InvMass;
			}
		}
		middle = middle * (1.0f / mass);
		unsigned seed = chance * 2654435761u + 12345u;
		auto const any = [&seed]() {
			seed = seed * 1664525u + 1013904223u;
			return(static_cast<float>(static_cast<int>(seed >> 16) - 32768) / 32768.0f);
		};
		float const wild = 0.30f * Length(speed);
		for (int p = 0; p < PART_COUNT; p++) {
			Part & part = Parts[p];
			if (part.IsHere) {
				bool const is_limb = p >= UARM_R;
				part.V = speed + Cross(spin, part.X - middle);
				part.W = spin;
				if (is_limb) {
					part.V = part.V + Vec{any(), any(), any()} * wild;
				}
			}
			part.OldX = part.WasX = part.X;
			part.OldQ = part.WasQ = part.Q;
		}
	}

	inline Vec Doll::Beyond(int which, float slack) const
	{
		Part const & child = Parts[which];
		Part const & parent = Parts[PARENTS[which]];
		Vec const bone = Rotate(child.Q, child.Bone);

		auto const cone = [&](Vec const & middle, float most) {
			Vec const to = Rotate(parent.Q, middle);
			float const angle = Angle(bone, to);
			return((angle > most + slack) ? Unit(Cross(bone, to), Rotate(parent.Q, Vec{0.0f, 1.0f, 0.0f})) * (angle - most - slack) : Vec{});
		};
		auto const twist = [&](float most) {
			Quat const change = Back(parent.Q) * child.Q * Back(child.Held);
			Vec const about = Rotate(Back(parent.Q), bone);
			float angle = 2.0f * std::atan2(change.X * about.X + change.Y * about.Y + change.Z * about.Z, change.W);
			angle = std::remainder(angle, 2.0f * GpuMeshPose::PI_F);
			return(bone * (std::clamp(angle, -most, most) - angle));
		};
		auto const ball = [&](float most) {
			Quat rel = child.Q * Back(parent.Q);
			if (rel.W < 0.0f) {
				rel = Quat{-rel.X, -rel.Y, -rel.Z, -rel.W};
			}
			Vec const axis{rel.X, rel.Y, rel.Z};
			float const angle = 2.0f * std::atan2(Length(axis), rel.W);
			return((angle > most + slack) ? Unit(axis, Vec{}) * (most + slack - angle) : Vec{});
		};

		switch (which) {
			case CHEST:
				return(ball(0.60f));
			case HEAD:
				return(ball(0.85f));
			case UARM_R:
			case UARM_L:
				// His arms reach forward and out, not through his back.
				return(cone(Unit(Vec{0.55f, (which == UARM_R) ? -0.65f : 0.65f, -0.30f}, Vec{}), 1.65f) + twist(1.2f));
			case FARM_R:
			case FARM_L:
				return(cone(parent.Bone, 2.45f) + twist(0.7f));
			case THIGH_R:
			case THIGH_L:
				return(cone(Unit(Vec{0.62f, (which == THIGH_R) ? -0.15f : 0.15f, -0.77f}, Vec{}), 1.20f) + twist(0.6f));
			case SHIN_R:
			case SHIN_L: {
				// A knee bends one way only.
				Vec const hinge = Rotate(parent.Q, Vec{0.0f, 1.0f, 0.0f});
				Vec const own = Rotate(child.Q, Vec{0.0f, 1.0f, 0.0f});
				Vec const thigh = Rotate(parent.Q, Vec{0.0f, 0.0f, -1.0f});
				Vec const shin = Rotate(child.Q, Vec{0.0f, 0.0f, -1.0f});
				float const bend = std::atan2(Dot(Cross(thigh, shin), hinge), Dot(thigh, shin));
				float const wanted = (bend < -2.3f) ? 2.4f : std::clamp(bend, 0.03f - slack, 2.4f + slack);
				float const change = std::remainder(wanted - bend, 2.0f * GpuMeshPose::PI_F);
				return(Cross(own, hinge) + hinge * change);
			}
			default:
				return(Vec{});
		}
	}

	inline void Doll::Hold_Limits(int which)
	{
		Turn_Apart(Parts[PARENTS[which]], Parts[which], Beyond(which, Parts[which].Slack));
	}

	inline void Doll::Keep_Apart(int a, int b, float least)
	{
		if (least <= 0.0f) {
			return;
		}
		Part & one = Parts[a];
		Part & two = Parts[b];
		Vec const between = one.X - two.X;
		float const gap = Length(between);
		if (gap < least && gap > 1.0e-3f) {
			Vec const push = between * (std::min(least - gap, 0.15f) / (gap * (one.InvMass + two.InvMass)));
			one.X = one.X + push * one.InvMass;
			two.X = two.X - push * two.InvMass;
		}
	}

	inline void Doll::Meet_Ground(void)
	{
		Touches.clear();
		for (int p = 0; p < PART_COUNT; p++) {
			Part & part = Parts[p];
			if (part.IsHere && part.IsFenced) {
				float const beyond = Dot(part.FenceOut, part.X - part.FenceAt);
				if (beyond < 0.0f) {
					part.X = part.X - part.FenceOut * std::max(beyond, -0.4f);
				}
			}
			if (!part.IsHere || part.Under.Water) {
				continue;
			}
			Vec const & up = part.Under.Up;
			for (Vec const & point : part.Points) {
				Vec const arm = Rotate(part.Q, point);
				float const over = Dot(up, part.X + arm - part.UnderAt);
				if (over >= 0.0f) {
					continue;
				}
				Vec const lever = Cross(arm, up);
				float const push = std::min(-over, 0.5f) / (part.InvMass + Dot(lever, part.Spun(lever)));
				float const closing = Dot(up, part.V + Cross(part.W, arm));
				part.X = part.X + up * (push * part.InvMass);
				part.Q = Turned(part.Q, part.Spun(lever) * push);
				Touches.push_back(Touch{p, arm, push, closing});
			}
		}
	}

	// The ground takes his speed.
	inline void Doll::Rub(void)
	{
		for (Touch const & touch : Touches) {
			Part & part = Parts[touch.Which];
			Vec const & up = part.Under.Up;
			auto const shove = [&part, &touch](Vec const & along, float change, float most) {
				Vec const lever = Cross(touch.Arm, along);
				float const give = part.InvMass + Dot(lever, part.Spun(lever));
				float const push = std::clamp(change / give, -most, most);
				part.V = part.V + along * (push * part.InvMass);
				part.W = part.W + part.Spun(lever) * push;
			};
			Vec speed = part.V + Cross(part.W, touch.Arm);
			float const rising = Dot(up, speed);
			float const bounce = (touch.Closing < -1.2f) ? -0.12f * touch.Closing : 0.0f;
			shove(up, bounce - rising, 1.0e9f);
			speed = part.V + Cross(part.W, touch.Arm);
			Vec const slide = speed - up * Dot(up, speed);
			float const fast = Length(slide);
			if (fast > 1.0e-4f) {
				shove(slide * (1.0f / fast), -fast, part.Under.Grip * touch.Push / STEP);
			}
		}
	}

	// Flesh is no hinge: his joints lose their swing.
	inline void Doll::Damp(float calm)
	{
		for (int p = 0; p < PART_COUNT; p++) {
			if (!Parts[p].IsHere || PARENTS[p] < 0) {
				continue;
			}
			Part & child = Parts[p];
			Part & parent = Parts[PARENTS[p]];
			Vec const apart = child.W - parent.W;
			float const fast = Length(apart);
			if (fast > 1.0e-5f) {
				Vec const axis = apart * (1.0f / fast);
				float const push = fast * calm / (Dot(axis, parent.Spun(axis)) + Dot(axis, child.Spun(axis)));
				parent.W = parent.W + parent.Spun(axis) * push;
				child.W = child.W - child.Spun(axis) * push;
			}
		}
	}

	template<class GroundAt>
	void Doll::Tick(GroundAt ground_at)
	{
		for (Part & part : Parts) {
			part.OldX = part.X;
			part.OldQ = part.Q;
		}
		if (!Is_Set() || Is_Still() || IsSunk) {
			return;
		}
		Ticks++;

		IsWet = false;
		// The ground each part is over in this tick. What is much higher is a wall to it.
		for (Part & part : Parts) {
			if (!part.IsHere) {
				continue;
			}
			auto const is_wall = [&part](Ground const & ground) {return(ground.Solid || (!ground.Water && ground.Z > part.X.Z + WALL_STEP));};
			Vec const next = part.X + Vec{part.V.X, part.V.Y, 0.0f};
			// Where his trunk goes under, the shore does not hold the rest of him.
			bool const goes_under = WaterTick >= 0 && &part < &Parts[GUN];
			auto const ground_for = [this, &ground_at, goes_under](Vec const & at) {
				Ground ground = ground_at(at);
				if (goes_under && !ground.Solid && std::fabs(ground.Z - WaterAt.Z) < WALL_STEP) {
					ground.Water = true;
					ground.Z = WaterAt.Z;
				}
				return(ground);
			};
			Ground const here = ground_for(part.X);
			Ground const there = ground_for(next);
			bool const is_in = is_wall(here);
			if (Ticks == 1) {
				part.IsLoose = is_in;
			}
			part.IsLoose = part.IsLoose && is_in;
			part.IsFenced = !part.IsLoose && (is_in || is_wall(there));
			if (!is_in) {
				part.FreeAt = part.X;
			}
			part.Under = part.IsFenced ? here : there;
			part.UnderAt = part.IsFenced ? part.X : next;
			if (part.IsFenced) {
				Vec const back = is_in ? (part.FreeAt - part.X) : (part.V * -1.0f);
				part.FenceOut = Unit(Vec{back.X, back.Y, 0.0f}, Vec{});
				part.FenceAt = part.FreeAt;
				part.V.X *= -0.2f;
				part.V.Y *= -0.2f;
			}
			float low = 0.0f;
			for (Vec const & point : part.Points) {
				low = std::min(low, Rotate(part.Q, point).Z);
			}
			if (is_in) {
				part.Under.Z = std::min({part.Under.Z, Parts[PELVIS].Under.Z, part.X.Z + low});		// Its floor does not lift him.
			}
			part.UnderAt.Z = part.Under.Z;
			part.IsIn = part.Under.Water && part.X.Z + low <= part.Under.Z;
			if (part.IsIn && (!IsWet || part.Under.Z > WaterLevel)) {
				IsWet = true;
				WaterLevel = part.Under.Z;
			}
			part.Slack *= 0.85f;
			if (part.IsIn && WaterTick < 0 && &part <= &Parts[HEAD]) {
				WaterTick = Ticks;
				WaterAt = Vec{part.X.X, part.X.Y, part.Under.Z};
			}
		}

		float const water_keep = std::pow(WATER_KEEP, STEP);
		int const lain = (LandedTick >= 0) ? (Ticks - LandedTick) : 0;
		float const keep = std::pow((LandedTick < 0) ? 0.995f : ((lain < 25) ? 0.96f : 0.85f), STEP);
		float const calm = (LandedTick < 0) ? 0.03f : ((lain < 25) ? 0.08f : 0.25f);
		bool landed = false;

		for (int step = 0; step < SUBSTEPS; step++) {
			for (Part & part : Parts) {
				if (!part.IsHere) {
					continue;
				}
				part.WasX = part.X;
				part.WasQ = part.Q;
				part.V.Z -= (part.IsIn ? WATER_GRAVITY : GRAVITY) * STEP;
				part.V = part.V * (part.IsIn ? water_keep : 1.0f);
				part.W = part.W * (part.IsIn ? water_keep : keep);
				part.X = part.X + part.V * STEP;
				part.Q = Turned(part.Q, part.W * STEP);
			}
			for (int p = 0; p < PART_COUNT; p++) {
				if (Parts[p].IsHere && PARENTS[p] >= 0) {
					Hold_Limits(p);
					Hold_Joint(Parts[PARENTS[p]], Parts[p]);
				}
			}
			Keep_Apart(FARM_R, CHEST, Apart[0]);
			Keep_Apart(FARM_L, CHEST, Apart[1]);
			Keep_Apart(THIGH_R, THIGH_L, Apart[2]);
			Keep_Apart(SHIN_R, SHIN_L, Apart[3]);
			Meet_Ground();
			landed = landed || std::any_of(Touches.begin(), Touches.end(), [](Touch const & touch) {return(touch.Which <= HEAD);});

			for (Part & part : Parts) {
				if (!part.IsHere) {
					continue;
				}
				part.V = (part.X - part.WasX) * (1.0f / STEP);
				Quat change = part.Q * Back(part.WasQ);
				float const twice = ((change.W < 0.0f) ? -2.0f : 2.0f) / STEP;
				part.W = Vec{change.X, change.Y, change.Z} * twice;
				float const fast = Length(part.V);
				if (fast > FASTEST) {
					part.V = part.V * (FASTEST / fast);
				}
				float const turning = Length(part.W);
				if (turning > FASTEST_TURN) {
					part.W = part.W * (FASTEST_TURN / turning);
				}
			}
			Rub();
			Damp(calm);
		}

		if (landed && LandedTick < 0) {
			LandedTick = Ticks;
		}

		// Nothing of him looks out of the water any more; or he lies still.
		bool all_in = true;
		bool has_gun = false;
		float fastest = 0.0f;
		for (int p = 0; p < PART_COUNT; p++) {
			Part & part = Parts[p];
			if (!part.IsHere) {
				continue;
			}
			float high = 0.0f;
			for (Vec const & point : part.Points) {
				high = std::max(high, Rotate(part.Q, point).Z);
			}
			bool const is_under = part.Under.Water && part.X.Z + high < part.Under.Z;
			if (p < GUN) {
				all_in = all_in && is_under;
			} else if (is_under) {
				part.IsHere = false;
				for (int n = 0; n < NodeCount; n++) {
					Hide |= (NodePart[n] == p) ? (1u << n) : 0u;
				}
				continue;
			} else {
				has_gun = true;
			}
			fastest = std::max({fastest, Length(part.X - part.OldX), 2.0f * Length(part.W)});
		}
		if (all_in && UnderTick < 0) {
			UnderTick = Ticks;
		}
		IsSunk = all_in && (!has_gun || Ticks - UnderTick >= GUN_TICKS);
		int const settled = (LandedTick >= 0) ? (Ticks - LandedTick - SETTLE_TICKS) : -1;
		float const slow = (settled < 0) ? REST_SPEED : (SETTLED_SPEED + SETTLED_MORE * static_cast<float>(settled));
		StillTicks = (fastest < slow) ? (StillTicks + 1) : 0;
		if (Has_Landed() && Ticks - FirstTick >= TICKS_MOST) {
			StillTicks = REST_TICKS;
		}
		if (Is_Still()) {
			for (Part & part : Parts) {
				part.V = part.W = Vec{};
			}
			RestGround = ground_at(Parts[PELVIS].X);
		}
	}

	inline void Doll::Shown(float share, Vec const & from, InfantryAnim3D::Pose & out) const
	{
		out = InfantryAnim3D::Pose{};
		out.NodeCount = static_cast<uint32_t>(NodeCount);
		out.HideMask = Hide;
		Vec x[PART_COUNT];
		Quat q[PART_COUNT];
		for (int p = 0; p < PART_COUNT; p++) {
			Part const & part = Parts[p];
			if (!part.IsHere) {
				continue;
			}
			q[p] = Between(part.OldQ, part.Q, share);
			if (PARENTS[p] < 0) {
				x[p] = part.OldX + (part.X - part.OldX) * share;
			} else {		// From the joint, so that his limbs keep their length.
				x[p] = x[PARENTS[p]] + Rotate(q[PARENTS[p]], part.AtParent) - Rotate(q[p], part.AtSelf);
			}
		}
		for (int n = 0; n < NodeCount; n++) {
			int const p = NodePart[n];
			if (p < 0) {
				continue;
			}
			Quat const turn = q[p] * NodeTurn[n];
			Vec const at = x[p] + Rotate(q[p], NodeAt[n]) - from;
			InfantryAnim3D::NodePose & node = out.Nodes[n];
			node.Q[0] = turn.X;
			node.Q[1] = turn.Y;
			node.Q[2] = turn.Z;
			node.Q[3] = turn.W;
			node.T[0] = at.X;
			node.T[1] = at.Y;
			node.T[2] = at.Z;
		}
	}
}
