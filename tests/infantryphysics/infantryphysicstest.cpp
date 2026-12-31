/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "infantryphysics.h"
#include "ragdoll.h"
#include "thrownbody.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace
{
	int Failures = 0;

	void Check(bool cond, char const * what)
	{
		std::printf("%-72s %s\n", what, cond ? "ok" : "FAILED");
		if (!cond) {
			Failures++;
		}
	}

	int Simulate_Slide_Distance(bool is_ice, int wet_or_snow)
	{
		InfantryPhysics::KnockbackState s;
		s.VxQ8 = 18 * InfantryPhysics::Q8;
		s.Phase = InfantryPhysics::PHASE_SLIDE;
		s.Mode = InfantryPhysics::MODE_IMPACT;
		s.MaxTicks = InfantryPhysics::MAX_KNOCKBACK_TICKS;
		InfantryPhysics::StepTerrain t;
		t.GroundZ = 0;
		t.IsIce = is_ice;
		t.WetOrSnow01024 = wet_or_snow;
		int x = 0;
		int y = 0;
		int z = 0;
		while (s.Phase != InfantryPhysics::PHASE_DONE) {
			auto r = InfantryPhysics::Step_Knockback_Tick(s, x, y, z, t);
			x = r.NewX;
			y = r.NewY;
			z = r.NewZ;
		}
		return(x);
	}

	bool Near(float a, float b, float most = 0.001f)
	{
		return(std::fabs(a - b) <= most);
	}

	// The body of a dead soldier thrown by a blast (thrownbody.h).
	void Test_Thrown_Body(void)
	{
		using namespace ThrownBody;

		Death death;
		Check(Is_Thrown(death), "a soldier the blast deletes at once is thrown");
		death.InfantryDeath = 2;
		Check(Is_Thrown(death), "a soldier with a death sequence is thrown");
		death.InfantryDeath = 4;
		Check(!Is_Thrown(death), "a burning soldier is not thrown");
		death.InfantryDeath = 5;
		Check(!Is_Thrown(death), "an electrocuted soldier is not thrown");
		death = Death();
		death.Tumbles = true;
		Check(!Is_Thrown(death), "a jumpjet shot out of the air falls by itself");
		death = Death();
		death.Webbed = true;
		Check(!Is_Thrown(death), "a webbed soldier stays in his web");
		death = Death();
		death.InPod = true;
		Check(!Is_Thrown(death), "a soldier in a falling pod stays in it");

		Check(Near(Rise(30.0f, 0.0f, 16.0f), 33.0f, 0.01f) && Near(Rise(4.0f, 0.0f, 16.0f), 16.0f) && Near(Rise(80.0f, 0.0f, 16.0f), RISE_MOST),
			"a dead man rises with his speed, up to a limit");

		auto const flat = [](float, float, bool) {return(Ground());};
		Place start;
		start.X = 128.0f;
		start.Y = 128.0f;

		Flight const plain = Fly(start, 30.0f, 0.0f, 33.0f, flat);
		Place const lies = plain.Path.back();
		Check(plain.Touch >= 8 && plain.Rest() > plain.Touch && plain.Rest() < 60, "a full blast carries him for a while and ends");
		Check(Near(lies.Z, 0.0f) && lies.X > start.X + 256.0f && Near(lies.Y, start.Y) && !plain.Sunk, "he comes to rest on the ground, a cell or more away");
		Check(Near(plain.At(0.0f).X, start.X) && Near(plain.At(1000.0f).X, lies.X) && Near(plain.At(2.5f).X, 0.5f * (plain.Path[2].X + plain.Path[3].X), 0.01f),
			"the place between two ticks lies between theirs");
		auto const ice = [](float, float, bool) {Ground g; g.Ice = true; return(g);};
		auto const wet = [](float, float, bool) {Ground g; g.Wet = true; return(g);};
		float const on_ice = Fly(start, 30.0f, 0.0f, 33.0f, ice).Path.back().X;
		float const on_wet = Fly(start, 30.0f, 0.0f, 33.0f, wet).Path.back().X;
		Check(on_ice > on_wet && on_wet > lies.X, "a body slides ice > wet > dry");

		auto const lake = [](float x, float, bool) {Ground g; g.Water = x >= 256.0f; return(g);};
		Flight const drowned = Fly(start, 30.0f, 0.0f, 33.0f, lake);
		Check(drowned.Sunk && drowned.Path.back().X >= 256.0f && Near(drowned.Path.back().Z, -SINK_DEPTH, 0.01f) && drowned.Rest() == drowned.Touch + SINK_TICKS,
			"in water he goes under where he came down");
		Check(!Fly(start, -30.0f, 0.0f, 33.0f, lake).Sunk, "water he does not reach does nothing");

		auto const wall = [](float x, float, bool) {Ground g; g.Solid = x >= 256.0f; return(g);};
		Flight const stopped = Fly(start, 30.0f, 0.0f, 33.0f, wall);
		bool outside = true;
		for (Place const & place : stopped.Path) {
			outside = outside && place.X < 256.0f;
		}
		Check(outside && Near(stopped.Path.back().Z, 0.0f) && stopped.Path.back().X > start.X, "a wall stops him in front of it, on the ground");
		start.X = 300.0f;
		Check(Fly(start, -30.0f, 0.0f, 33.0f, wall).Path.back().X < 256.0f, "he gets out of a solid cell he was killed in");
		start.X = 128.0f;

		auto const cliff = [](float x, float, bool) {Ground g; g.Z = (x >= 256.0f) ? -416.0f : 0.0f; return(g);};
		Flight const dropped = Fly(start, 30.0f, 0.0f, 33.0f, cliff);
		Check(Near(dropped.Path.back().Z, -416.0f) && dropped.Touch > plain.Touch, "over a cliff's edge he falls to its foot");
		auto const heights = [](float x, float, bool) {Ground g; g.Z = (x >= 256.0f) ? 416.0f : 0.0f; return(g);};
		Check(Fly(start, 30.0f, 0.0f, 33.0f, heights).Path.back().X < 256.0f, "a cliff's face stops him");

		auto const bridge = [](float x, float, bool on_bridge) {Ground g; g.Bridge = on_bridge && x < 384.0f; g.Z = g.Bridge ? 416.0f : 0.0f; g.Water = !g.Bridge; return(g);};
		start.Z = 416.0f;
		start.Bridge = true;
		Flight const on_deck = Fly(start, 4.0f, 0.0f, 4.4f, bridge);
		Flight const off_deck = Fly(start, 30.0f, 0.0f, 33.0f, bridge);
		Check(!on_deck.Sunk && on_deck.Path.back().Bridge && Near(on_deck.Path.back().Z, 416.0f), "he stays on the deck he comes down on");
		Check(off_deck.Sunk && !off_deck.Path.back().Bridge, "past the deck's edge he falls into the water");

	}

	// The limp body of a soldier with a model (ragdoll.h).
	struct Model
	{
		Ragdoll::Shape Shape;
		InfantryAnim3D::Pose Stands;
	};

	Model Make_Model(bool skinned)
	{
		using namespace GpuMeshPose;
		static float const SKIN[INS_COUNT][3] = {
			{0.0f, 0.0f, 12.7f}, {0.3f, 0.0f, 14.5f}, {0.3f, 0.0f, 20.4f},
			{-0.3f, -2.9f, 19.0f}, {-0.2f, -4.8f, 16.3f}, {1.2f, -6.7f, 13.6f}, {1.5f, -7.4f, 12.5f},
			{0.0f, -1.5f, 12.1f}, {0.3f, -2.1f, 6.9f}, {0.2f, -2.4f, 1.6f},
			{-0.3f, 2.9f, 19.0f}, {-0.2f, 4.8f, 16.3f}, {1.2f, 6.7f, 13.6f}, {1.5f, 7.4f, 12.5f},
			{0.0f, 1.5f, 12.1f}, {0.3f, 2.1f, 6.9f}, {0.2f, 2.4f, 1.6f},
			{1.2f, -6.7f, 13.6f}, {-2.1f, 0.0f, 17.0f}};
		static float const JOINT[IN_COUNT][3] = {
			{0.0f, 0.0f, 12.1f}, {0.3f, 0.0f, 14.5f}, {0.4f, 0.0f, 20.5f}, {-0.3f, 2.9f, 19.0f}, {-0.3f, 3.2f, 15.7f},
			{-0.3f, -2.9f, 19.0f}, {-0.3f, -3.2f, 15.7f}, {4.1f, -1.8f, 15.5f},
			{0.1f, 1.7f, 12.1f}, {0.1f, 1.7f, 6.9f}, {0.1f, -1.7f, 12.1f}, {0.1f, -1.7f, 6.9f}};
		// Half sizes and middles of boxes round the parts of the body, in Ragdoll::PartID's order.
		static float const HALF[Ragdoll::PART_COUNT][3] = {{2.0f, 2.2f, 1.6f}, {2.2f, 2.6f, 3.4f}, {1.8f, 1.8f, 2.0f}, {1.2f, 1.2f, 2.0f}, {1.0f, 1.0f, 1.8f},
			{1.2f, 1.2f, 2.0f}, {1.0f, 1.0f, 1.8f}, {1.6f, 1.5f, 3.0f}, {1.4f, 1.1f, 2.8f}, {1.6f, 1.5f, 3.0f}, {1.4f, 1.1f, 2.8f}, {5.5f, 0.5f, 1.2f}, {1.0f, 8.0f, 1.0f}};
		static float const HIGH[Ragdoll::PART_COUNT] = {0.4f, 3.2f, 1.9f, -1.6f, -1.6f, -1.6f, -1.6f, -2.8f, -2.8f, -2.8f, -2.8f, 0.0f, 0.0f};

		Model model;
		model.Shape.IsSkinned = skinned;
		model.Shape.NodeCount = skinned ? int(INS_COUNT) : int(IN_COUNT);
		model.Shape.Worn = skinned ? (1u << INS_WEAPON_L) : 0u;
		model.Stands.NodeCount = static_cast<uint32_t>(model.Shape.NodeCount);
		bool seen[Ragdoll::PART_COUNT] = {};
		for (int n = 0; n < model.Shape.NodeCount; n++) {
			float const * const at = skinned ? SKIN[n] : JOINT[n];
			std::copy(at, at + 3, model.Stands.Nodes[n].T);
			int const part = Ragdoll::Part_Of(n, skinned);
			bool const is_first = !seen[part];
			seen[part] = true;
			for (int corner = 0; corner < 8; corner++) {
				float const size = is_first ? 1.0f : 0.4f;
				model.Shape.Points[n].push_back(Ragdoll::Vec{
					((corner & 1) ? size : -size) * HALF[part][0], ((corner & 2) ? size : -size) * HALF[part][1],
					((corner & 4) ? size : -size) * HALF[part][2] + (is_first ? HIGH[part] : 0.0f)});
			}
		}
		return(model);
	}

	struct Course
	{
		Ragdoll::Doll Doll;
		int Rested = -1;			// The tick he came to lie still or went under in.
		int Under = -1;
		float Deepest = 0.0f;		// The farthest any part came under the ground, once he lay.
		float Farthest = -1.0e9f;	// East.
		float Gap = 0.0f;			// The farthest a joint came apart,
		float Strain = 0.0f;		// and was beyond its limit once he lay.
		bool KneesRight = true;
		bool Finite = true;
	};

	template<class GroundAt>
	Course Drop(Model const & model, Ragdoll::Vec const & speed, Ragdoll::Vec const & spin, unsigned chance, GroundAt ground_at, uint32_t hide = 0u, int ticks = 260)
	{
		using namespace Ragdoll;
		Course course;
		course.Doll.Start(model.Shape, model.Stands, hide, 0.7f, Vec{}, speed, spin, chance);
		for (int t = 1; t <= ticks; t++) {
			course.Doll.Tick(ground_at);
			InfantryAnim3D::Pose shown;
			course.Doll.Shown(0.5f, Vec{}, shown);
			for (int n = 0; n < model.Shape.NodeCount; n++) {
				if (((shown.HideMask >> n) & 1u) != 0u) {
					continue;
				}
				InfantryAnim3D::NodePose const & node = shown.Nodes[n];
				course.Finite = course.Finite && std::isfinite(node.T[0]) && std::isfinite(node.T[1]) && std::isfinite(node.T[2]) && std::isfinite(node.Q[3]);
				course.Farthest = std::max(course.Farthest, node.T[0]);
			}
			for (int shin : {int(SHIN_R), int(SHIN_L)}) {
				if (course.Doll.Get(shin).IsHere && t > 20) {
					Part const & a = course.Doll.Get(PARENTS[shin]);
					Part const & b = course.Doll.Get(shin);
					Vec const over = Rotate(a.Q, Vec{0.0f, 1.0f, 0.0f});
					Vec const thigh = Rotate(a.Q, Vec{0.0f, 0.0f, -1.0f});
					Vec const down = Rotate(b.Q, Vec{0.0f, 0.0f, -1.0f});
					float const bend = std::atan2(Dot(Cross(thigh, down), over), Dot(thigh, down));
					course.KneesRight = course.KneesRight && bend > -0.45f && bend < 2.75f;
				}
			}
			for (int p = 0; p < GUN; p++) {
				if (PARENTS[p] >= 0 && course.Doll.Get(p).IsHere) {
					Part const & child = course.Doll.Get(p);
					Part const & parent = course.Doll.Get(PARENTS[p]);
					course.Gap = std::max(course.Gap, Length(child.X + Rotate(child.Q, child.AtSelf) - parent.X - Rotate(parent.Q, child.AtParent)));
				}
			}
			course.Under = course.Doll.Under_Tick();
			if (course.Rested < 0 && (course.Doll.Is_Still() || course.Doll.Is_Sunk())) {
				course.Rested = t;
			}
		}
		for (int p = 0; p < PART_COUNT; p++) {
			Part const & part = course.Doll.Get(p);
			if (!part.IsHere) {
				continue;
			}
			course.Strain = std::max(course.Strain, course.Doll.Strain(p));
			for (Vec const & point : part.Points) {
				Vec const at = part.X + Rotate(part.Q, point);
				Ground const under = ground_at(part.X);
				course.Deepest = std::max(course.Deepest, -Dot(under.Up, at - Vec{part.X.X, part.X.Y, under.Z}));
			}
		}
		return(course);
	}

	void Test_Ragdoll(void)
	{
		using namespace Ragdoll;
		auto const flat = [](Vec const &) {return(Ground());};
		Vec const speed{2.4f, 0.8f, 2.7f};
		Vec const spin{-0.05f, 0.18f, 0.03f};

		for (bool const skinned : {false, true}) {
			std::string const rig = skinned ? " (19 joints)" : " (12 joints)";
			Model const model = Make_Model(skinned);
			auto const check = [&rig](bool cond, char const * what) {Check(cond, (what + rig).c_str());};

			Doll fresh;
			fresh.Start(model.Shape, model.Stands, 0u, 0.7f, Vec{}, speed, spin, 5u);
			InfantryAnim3D::Pose shown;
			fresh.Shown(0.0f, Vec{}, shown);
			bool same = shown.NodeCount == model.Stands.NodeCount && shown.HideMask == 0u;
			for (int n = 0; n < model.Shape.NodeCount; n++) {
				float const * const t = model.Stands.Nodes[n].T;
				same = same && Near(shown.Nodes[n].T[0], std::cos(0.7f) * t[0] - std::sin(0.7f) * t[1], 0.01f)
					&& Near(shown.Nodes[n].T[1], std::sin(0.7f) * t[0] + std::cos(0.7f) * t[1], 0.01f) && Near(shown.Nodes[n].T[2], t[2], 0.01f)
					&& Near(shown.Nodes[n].Q[2], std::sin(0.35f), 0.01f) && Near(shown.Nodes[n].Q[3], std::cos(0.35f), 0.01f);
			}
			check(same, "a body starts exactly as the soldier stood");

			Course const thrown = Drop(model, speed, spin, 5u, flat);
			check(thrown.Finite && thrown.Doll.Has_Landed() && thrown.Rested > thrown.Doll.Landed_Tick() && thrown.Rested < 120, "he flies, comes down and lies still");
			check(thrown.Doll.Middle(1.0f).X > 25.0f && thrown.Doll.Middle(1.0f).Z < 5.0f && thrown.Deepest < 0.6f, "he lies on the ground, not in it");
			check(thrown.Doll.Get(CHEST).X.Z < 6.0f && thrown.Doll.Get(HEAD).X.Z < 6.0f, "nobody ends up sitting");
			check(thrown.Gap < 1.0f && thrown.Strain < 0.05f && thrown.KneesRight, "his joints hold, within their limits, and his knees bend one way");
			check(Length(thrown.Doll.Get(GUN).X - thrown.Doll.Get(FARM_R).X) > 5.0f, "his weapon leaves his hand");

			Course const again = Drop(model, speed, spin, 5u, flat);
			Course const other = Drop(model, speed, spin, 6u, flat);
			check(Length(again.Doll.Middle(1.0f) - thrown.Doll.Middle(1.0f)) == 0.0f && Length(other.Doll.Get(SHIN_L).X - thrown.Doll.Get(SHIN_L).X) > 0.1f,
				"the same soldier falls the same way, another one does not");

			auto const slope = [](Vec const & at) {Ground g; g.Z = 0.38f * at.X; g.Up = Unit(Vec{-0.38f, 0.0f, 1.0f}, Vec{}); return(g);};
			Course const up = Drop(model, speed, spin, 5u, slope);
			Course const down = Drop(model, Vec{-2.4f, 0.8f, 2.7f}, Vec{0.05f, -0.18f, 0.0f}, 5u, slope);
			check(up.Rested > 0 && down.Rested > 0 && up.Deepest < 0.7f && down.Deepest < 0.7f && up.Rested < 150 && down.Rested < 150, "he comes to rest on a slope, along it");

			auto const lake = [](Vec const & at) {Ground g; g.Water = at.X > 8.0f; return(g);};
			Course const drowned = Drop(model, speed, spin, 5u, lake);
			check(drowned.Under > 0 && drowned.Under - drowned.Doll.Water_Tick() <= 14 && !drowned.Doll.Has_Landed(), "in water he goes under as soon as he touches it");
			check(!Drop(model, Vec{-2.4f, 0.0f, 2.7f}, spin, 5u, lake).Doll.Is_Sunk(), "water he does not reach does nothing");

			// Along a shore: whoever's trunk reaches the water goes under whole, everyone else lies on land.
			bool all_under = true;
			bool all_rest = true;
			int in_water = 0;
			for (unsigned k = 0; k < 120; k++) {
				float const line = 4.0f + static_cast<float>(k % 31);
				auto const shore = [line](Vec const & at) {Ground g; g.Water = at.X > line; return(g);};
				Course const any = Drop(model, Vec{0.6f + 0.1f * static_cast<float>(k % 23), 0.4f, 0.8f + 0.1f * static_cast<float>(k % 27)},
					Vec{0.2f * std::sin(static_cast<float>(k)), 0.25f, 0.0f}, k, shore);
				if (any.Doll.Water_Tick() >= 0) {
					in_water++;
					all_under = all_under && any.Doll.Is_Sunk() && any.Under - any.Doll.Water_Tick() <= 14;
				} else {
					all_rest = all_rest && any.Doll.Is_Still() && any.Rested < 150;
				}
			}
			check(in_water > 40 && in_water < 120 && all_under && all_rest, "nobody hangs on the shore's edge");

			auto const wall = [](Vec const & at) {Ground g; g.Solid = at.X > 24.0f; return(g);};
			Course const stopped = Drop(model, speed, spin, 5u, wall);
			check(stopped.Doll.Middle(1.0f).X < 26.0f && stopped.Rested > 0, "a wall stops him");
			auto const cliff = [](Vec const & at) {Ground g; g.Z = (at.X > 24.0f) ? 55.0f : 0.0f; return(g);};
			check(Drop(model, speed, spin, 5u, cliff).Doll.Middle(1.0f).Z < 6.0f, "a cliff's face stops him");
			auto const rock = [](Vec const & at) {Ground g; g.Z = (at.X > 3.0f) ? 55.0f : 0.0f; return(g);};
			Course const foot = Drop(model, Vec{}, Vec{}, 5u, rock);
			bool climbs = false;
			for (int p = 0; p < PART_COUNT; p++) {
				climbs = climbs || (foot.Doll.Get(p).IsHere && foot.Doll.Get(p).X.Z > 8.0f);
			}
			check(!climbs, "at a cliff's foot nothing of him climbs it");
			auto const edge = [](Vec const & at) {Ground g; g.Z = (at.X > 24.0f) ? -55.0f : 0.0f; return(g);};
			Course const fallen = Drop(model, speed, spin, 5u, edge);
			check(fallen.Doll.Middle(1.0f).Z < -49.0f && fallen.Doll.Middle(1.0f).Z > -55.5f && fallen.Rested > 0, "over an edge he falls to its foot");

			Course ice = Drop(model, speed, spin, 5u, flat);
			ice.Doll.Look_Down(flat);
			check(ice.Doll.Is_Still(), "he stays down while the ground does");
			auto const melted = [](Vec const &) {Ground g; g.Water = true; return(g);};
			ice.Doll.Look_Down(melted);
			for (int t = 0; t < 20; t++) {
				ice.Doll.Tick(melted);
			}
			check(ice.Doll.Is_Sunk(), "he sinks when the ice under him goes");

			// Whatever hits him, he stays in one piece and comes to rest.
			bool whole = true;
			int slowest = 0;
			for (unsigned k = 0; k < 120; k++) {
				float const angle = 0.37f * static_cast<float>(k);
				float const fast = 0.03f * static_cast<float>(k % 100);
				Vec const blow{fast * std::cos(angle), fast * std::sin(angle), 0.02f * static_cast<float>(k)};
				Vec const turn{0.3f * std::sin(angle * 3.0f), 0.3f * std::cos(angle * 2.0f), 0.2f * std::sin(angle)};
				Course const any = (k & 1) ? Drop(model, blow, turn, k, slope) : Drop(model, blow, turn, k, flat);
				whole = whole && any.Finite && any.Rested > 0 && any.Gap < 1.0f && any.Strain < 0.05f && any.KneesRight && any.Deepest < 0.1f;
				slowest = std::max(slowest, any.Rested);
			}
			check(whole && slowest < 230, "a hundred other blows leave him whole and at rest");
		}

		Model const skin = Make_Model(true);
		Course const pack = Drop(skin, speed, spin, 5u, flat);
		Check(!pack.Doll.Get(GUN_2).IsHere && pack.Doll.Get(GUN).IsHere, "a jet pack stays on his back");
		uint32_t const legs = (1u << GpuMeshPose::INS_THIGH_R) | (1u << GpuMeshPose::INS_SHIN_R) | (1u << GpuMeshPose::INS_FOOT_R)
			| (1u << GpuMeshPose::INS_THIGH_L) | (1u << GpuMeshPose::INS_SHIN_L) | (1u << GpuMeshPose::INS_FOOT_L);
		Course const legless = Drop(skin, speed, spin, 5u, flat, legs);
		InfantryAnim3D::Pose shown;
		legless.Doll.Shown(1.0f, Vec{}, shown);
		Check(shown.HideMask == legs && legless.Finite && legless.Rested > 0 && !legless.Doll.Get(SHIN_R).IsHere, "a cyborg without legs falls without them");
	}

	std::string Read_Source_File(char const * rel_path)
	{
		std::filesystem::path const root = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path();
		std::ifstream file(root / rel_path, std::ios::binary);
		std::ostringstream out;
		out << file.rdbuf();
		return(out.str());
	}

	std::string Slice_Between(std::string const & src, char const * start_marker, char const * end_marker)
	{
		std::size_t const s = src.find(start_marker);
		if (s == std::string::npos) {
			return(std::string());
		}
		std::size_t const e = src.find(end_marker, s + std::strlen(start_marker));
		return(e == std::string::npos ? src.substr(s) : src.substr(s, e - s));
	}
}

int main()
{
	using namespace InfantryPhysics;

	// Heading_Unit_Q12 matches TS Dir256 world axes.
	int fx = 0, fy = 0;
	Heading_Unit_Q12(0, fx, fy);
	Check(fx == 0 && fy == -Q12, "Dir256 north points (0, -Q12)");
	Heading_Unit_Q12(64, fx, fy);
	Check(fx == Q12 && fy == 0, "Dir256 east points (Q12, 0)");
	Heading_Unit_Q12(128, fx, fy);
	Check(fx == 0 && fy == Q12, "Dir256 south points (0, Q12)");
	Heading_Unit_Q12(192, fx, fy);
	Check(fx == -Q12 && fy == 0, "Dir256 west points (-Q12, 0)");

	// Mass overrides avoid HARV Weight=1 and Bike-vs-Mammoth paradoxes.
	int const harv_mass = Effective_Vehicle_Mass(100, 1000, false, true, true, false);
	int const mcv_mass = Effective_Vehicle_Mass(150, 1000, false, true, true, false);
	int const titan_mass = Effective_Vehicle_Mass(300, 400, false, false, true, true);
	int const bike_mass = Effective_Vehicle_Mass(50, 150, false, false, false, false);
	int const train_mass = Effective_Vehicle_Mass(390, 2000, true, false, true, false);
	Check(harv_mass >= 3800 && mcv_mass >= 3800 && titan_mass > bike_mass && train_mass == 5000,
		"effective mass orders train > harv/mcv > titan > bike");

	// Heavy crusher centerline hit is a reliable one-pass kill.
	VehicleContactInput center;
	center.VehX = 1000;
	center.VehY = 1000;
	center.Dir256 = 64; // East
	center.SpeedLpt = 6;
	center.VehMass = titan_mass;
	center.IsCrusher = true;
	center.SolX = 1060;
	center.SolY = 1010;
	center.SolMaxHp = 125;
	center.SolCurHp = 125;
	ContactResult const center_res = Evaluate_Vehicle_Contact(center);
	Check(center_res.Kind == ContactKind::UnderHullCrush && center_res.Damage >= center.SolCurHp && center_res.IsUnderHull,
		"crusher centerline overrun yields lethal under-hull crush");

	// Heavy crusher fender hit deflects laterally and leaves full-HP E1 alive.
	VehicleContactInput fender = center;
	fender.SolY = 1095; // +95 right of East travel axis
	ContactResult const fender_res = Evaluate_Vehicle_Contact(fender);
	Check(fender_res.Kind == ContactKind::KineticRam && fender_res.Damage > 0 && fender_res.Damage < fender.SolCurHp
		&& fender_res.Impulse.VyQ8 > std::abs(fender_res.Impulse.VxQ8),
		"crusher fender strike deflects laterally without 1-hit kill");

	// Fast non-crusher Bike rams E1 laterally with recoil, and bounces off Cyborg.
	VehicleContactInput bike_e1;
	bike_e1.VehX = 1000;
	bike_e1.VehY = 1000;
	bike_e1.Dir256 = 64;
	bike_e1.SpeedLpt = 12;
	bike_e1.VehMass = bike_mass;
	bike_e1.SolX = 1080;
	bike_e1.SolY = 1020;
	bike_e1.SolMaxHp = 125;
	bike_e1.SolCurHp = 125;
	ContactResult const bike_e1_res = Evaluate_Vehicle_Contact(bike_e1);
	Check(bike_e1_res.Kind == ContactKind::KineticRam && bike_e1_res.Damage >= 25 && bike_e1_res.Damage <= 55
		&& bike_e1_res.VehicleSpeedKeepPermille >= 680 && bike_e1_res.VehicleSpeedKeepPermille <= 750
		&& bike_e1_res.RockPermille >= 700,
		"fast bike rams infantry laterally with speed dip and rock");

	VehicleContactInput bike_cyb = bike_e1;
	bike_cyb.IsCrushable = false;
	bike_cyb.IsCyborg = true;
	bike_cyb.SolMaxHp = 300;
	bike_cyb.SolCurHp = 300;
	ContactResult const bike_cyb_res = Evaluate_Vehicle_Contact(bike_cyb);
	Check(bike_cyb_res.Kind == ContactKind::KineticRam && bike_cyb_res.Damage <= 18
		&& bike_cyb_res.VehicleSpeedKeepPermille == 450 && bike_cyb_res.RockPermille == 1000,
		"light vehicle bounces hard off uncrushable cyborg");

	VehicleContactInput bike_slow = bike_e1;
	bike_slow.SpeedLpt = 2;
	Check(Evaluate_Vehicle_Contact(bike_slow).Kind == ContactKind::None, "slow non-crusher does not ram enemy");

	// Heavy crusher shoves Cyborg rather than instant-deleting.
	VehicleContactInput tank_cyb = center;
	tank_cyb.IsCrushable = false;
	tank_cyb.IsCyborg = true;
	tank_cyb.SolMaxHp = 300;
	tank_cyb.SolCurHp = 300;
	ContactResult const tank_cyb_res = Evaluate_Vehicle_Contact(tank_cyb);
	Check(tank_cyb_res.Kind == ContactKind::KineticRam && tank_cyb_res.Damage >= 35 && tank_cyb_res.Damage <= 75
		&& tank_cyb_res.Impulse.StunFrames >= 20,
		"crusher shoves and stuns cyborg instead of instant kill");

	// Allied nudge produces zero damage and zero stun.
	VehicleContactInput ally = center;
	ally.IsAlly = true;
	ally.SolX = 1064;
	ally.SolY = 1000;
	ContactResult const ally_res = Evaluate_Vehicle_Contact(ally);
	Check(ally_res.Kind == ContactKind::AlliedNudge && ally_res.Damage == 0 && ally_res.Impulse.StunFrames == 0
		&& ally_res.Impulse.Mode == MODE_NUDGE && ally_res.Impulse.Phase == PHASE_SLIDE
		&& ally_res.Impulse.VzQ8 == 0 && ally_res.Impulse.VyQ8 != 0,
		"allied vehicle nudge deals zero damage and shifts laterally");

	// Allied nudge runs grounded across multiple ticks with no teleport jump.
	KnockbackState nudge_sim = ally_res.Impulse;
	StepTerrain nudge_flat;
	int nx = 0, ny = 0, nz = 0;
	int nudge_ticks = 0, max_step_xy = 0;
	bool all_grounded = true;
	while (nudge_sim.Phase != PHASE_DONE && nudge_ticks < 64) {
		StepResult const r = Step_Knockback_Tick(nudge_sim, nx, ny, nz, nudge_flat);
		int const sdx = r.NewX - nx;
		int const sdy = r.NewY - ny;
		int const step_xy = Isqrt(int64_t(sdx) * sdx + int64_t(sdy) * sdy);
		if (step_xy > max_step_xy) max_step_xy = step_xy;
		if (r.NewZ != 0) all_grounded = false;
		nx = r.NewX;
		ny = r.NewY;
		nz = r.NewZ;
		nudge_ticks++;
	}
	int const total_lat = std::abs(ny);
	Check(nudge_ticks >= 10 && max_step_xy <= 16 && all_grounded && total_lat >= 70 && total_lat <= 180,
		"allied nudge steps smoothly on the ground without teleporting");

	// Blast knockback eligibility and deterministic zero-distance tie-break.
	KnockbackState blast_he{};
	BlastInput he;
	he.IsRocker = true;
	he.RawStrength = 100;
	he.DistanceLeptons = 64;
	he.RangeLeptons = 256;
	he.Dx = 64;
	he.Dy = 0;
	Check(Evaluate_Blast_Impulse(he, blast_he) && blast_he.VxQ8 > 0 && blast_he.VyQ8 == 0,
		"rocker HE blast pushes soldier radially outward");

	BlastInput he_far = he;
	he_far.DistanceLeptons = 256;
	KnockbackState blast_far{};
	Check(Evaluate_Blast_Impulse(he_far, blast_far) && blast_far.VxQ8 < blast_he.VxQ8,
		"blast knockback falls off with distance");

	BlastInput he_zero = he;
	he_zero.Dx = 0;
	he_zero.Dy = 0;
	he_zero.TieSeed = 11;
	KnockbackState z1{}, z2{};
	Check(Evaluate_Blast_Impulse(he_zero, z1) && Evaluate_Blast_Impulse(he_zero, z2) && z1.VxQ8 == z2.VxQ8 && z1.VyQ8 == z2.VyQ8,
		"zero-distance blast tie-break is deterministic");

	BlastInput rifle;
	rifle.IsOrganic = true;
	rifle.RawStrength = 25;
	KnockbackState rifle_out{};
	Check(!Evaluate_Blast_Impulse(rifle, rifle_out), "organic rifle splash does not knock back");

	BlastInput fire = he;
	fire.IsFire = true;
	Check(!Evaluate_Blast_Impulse(fire, rifle_out), "fire warhead excluded from auto knockback");

	BlastInput emp = he;
	emp.IsEM = true;
	Check(!Evaluate_Blast_Impulse(emp, rifle_out), "EMP warhead excluded from auto knockback");

	// Wall slam and cliff fall damage.
	Check(Compute_Wall_Slam_Damage(16 * Q8, MODE_IMPACT, 1000) > 0 && Compute_Wall_Slam_Damage(16 * Q8, MODE_NUDGE, 1000) == 0,
		"wall slam hurts impacts and spares allied nudges");
	Check(Compute_Fall_Damage(LEVEL_LEPTONS, LEVEL_LEPTONS, 125) == 0
		&& Compute_Fall_Damage(2 * LEVEL_LEPTONS, LEVEL_LEPTONS, 125) > 0
		&& Compute_Fall_Damage(4 * LEVEL_LEPTONS, LEVEL_LEPTONS, 125) >= 125,
		"cliff fall damage scales across 1, 2, and 4 levels");

	// Surface slide ordering: ice > mud/snow > dry.
	int const dry_dist = Simulate_Slide_Distance(false, 0);
	int const mud_dist = Simulate_Slide_Distance(false, 512);
	int const ice_dist = Simulate_Slide_Distance(true, 0);
	Check(ice_dist > mud_dist && mud_dist > dry_dist, "slide distance orders ice > mud > dry");

	// Termination bound.
	KnockbackState bound;
	bound.VxQ8 = 34 * Q8;
	bound.VzQ8 = 16 * Q8;
	bound.Phase = PHASE_AIR;
	bound.Mode = MODE_BLAST;
	bound.MaxTicks = 48;
	StepTerrain flat;
	int steps = 0;
	int x = 0, y = 0, z = 0;
	while (bound.Phase != PHASE_DONE && steps < 64) {
		auto r = Step_Knockback_Tick(bound, x, y, z, flat);
		x = r.NewX;
		y = r.NewY;
		z = r.NewZ;
		steps++;
	}
	Check(bound.Phase == PHASE_DONE && steps <= MAX_KNOCKBACK_TICKS, "knockback terminates within MAX_KNOCKBACK_TICKS");

	Test_Thrown_Body();
	Test_Ragdoll();

	// Whether a body is thrown depends on this computer's options, so nothing the simulation reads may follow from it.
	std::string const combat_cpp = Read_Source_File("code/combat.cpp");
	Check(combat_cpp.find("want_kb = Rule->IsInfantryPhysics && is_soldier;") != std::string::npos
		&& combat_cpp.find("} else if (want_kb && fx_result != RESULT_DESTROYED") != std::string::npos,
		"combat.cpp knocks living soldiers back only with the rule on");

	// Default-off rules contract & move-order preservation across knockback and allied vehicle warnings.
	std::string const rules_cpp = Read_Source_File("code/rules.cpp");
	std::string const rules_init = Slice_Between(rules_cpp, "IsRankedRandomStartPositions = false;", "Apply_Definitive_Wheeled_Defaults();");
	Check(rules_init.find("IsInfantryPhysics = false;") != std::string::npos
		&& rules_init.find("ini.Get_Bool(\"General\", \"InfantryPhysics\", false)") != std::string::npos
		&& rules_init.find("IsInfantryPhysics = Rulesets::Is_Definitive()") == std::string::npos,
		"rules.cpp defaults IsInfantryPhysics to false unless explicitly opted in");

	std::string const foot_cpp = Read_Source_File("code/foot.cpp");
	std::string const link_kb = Slice_Between(foot_cpp, "bool FootClass::Link_Knockback", "bool FootClass::Is_Docked_For_Repair");
	Check(link_kb.find("(state.Mode == InfantryPhysics::MODE_NUDGE) ? Locomotion->Destination() : COORD_NONE") == std::string::npos
		&& link_kb.find("Coord resume_dest = Locomotion->Destination();") != std::string::npos
		&& link_kb.find("inf->MoveFireCell") != std::string::npos,
		"FootClass::Link_Knockback preserves resume_dest for all non-fatal knockback modes");

	std::string const kb_cpp = Read_Source_File("code/knockback.cpp");
	std::string const kb_move = Slice_Between(kb_cpp, "void STDMETHODCALLTYPE KnockbackLocomotionClass::Move_To", "void STDMETHODCALLTYPE KnockbackLocomotionClass::Stop_Moving");
	std::string const kb_land = Slice_Between(kb_cpp, "void KnockbackLocomotionClass::Land", "LayerType STDMETHODCALLTYPE KnockbackLocomotionClass::In_Which_Layer");
	Check(kb_move.find("ResumeDest = to;") != std::string::npos
		&& kb_move.find("if (State.Mode == InfantryPhysics::MODE_NUDGE)") == std::string::npos,
		"KnockbackLocomotionClass::Move_To records ResumeDest across all knockback modes");
	std::size_t const land_resume_pos = kb_land.find("Piggybacker->Move_To(ResumeDest);");
	std::size_t const land_stun_pos = kb_land.find("State.StunFrames");
	Check(land_resume_pos != std::string::npos && land_stun_pos != std::string::npos && land_resume_pos < land_stun_pos,
		"KnockbackLocomotionClass::Land restores ResumeDest before applying post-landing StunFrames");

	std::string const unit_cpp = Read_Source_File("code/unit.cpp");
	std::string const step_aside = Slice_Between(unit_cpp, "static bool Has_Active_Or_Queued_Move_Order", "MoveType UnitClass::Can_Enter_Cell");
	std::string const proc_coll = Slice_Between(unit_cpp, "void UnitClass::Process_Infantry_Collisions", "void UnitClass::Overrun_Square");
	Check(step_aside.find("NavQueue.Count()") != std::string::npos
		&& step_aside.find("RouteQueue.Count()") != std::string::npos
		&& step_aside.find("MoveFireCell") != std::string::npos
		&& proc_coll.find("inf->Scatter(PositionCoord, true, false)") == std::string::npos
		&& proc_coll.find("inf->Scatter(PositionCoord, false, false)") != std::string::npos,
		"unit.cpp protects allied infantry with active/queued move orders from forced scatter");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
