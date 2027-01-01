/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "infantryanim3d.h"
#include "meshformat.h"
#include "meshpose.h"
#include "soldieract.h"

#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

namespace {
using namespace GpuMeshPose;

// Parent-relative offsets in mesh units. The sole lies five units below the knee.
constexpr float pivots[IN_COUNT][3] = {
	{0,0,10}, {0,0,1}, {0,0,6}, {0,2,5}, {0,0,-3}, {0,-2,5}, {0,0,-3},
	{3,0,0}, {0,1,0}, {0,0,-5}, {0,-1,0}, {0,0,-5}
};

bool Rigid(Mat34 const & m)
{
	for (float x : m.M) if (!std::isfinite(x)) return false;
	for (int i = 0; i < 3; ++i) {
		for (int j = i; j < 3; ++j) {
			float dot = 0;
			for (int k = 0; k < 3; ++k) dot += m.M[i*4+k] * m.M[j*4+k];
			if (std::abs(dot - float(i == j)) > 0.001f) return false;
		}
	}
	return true;
}

std::vector<uint8_t> Build_Sample_Tsa(void)
{
	using namespace InfantryAnim3D;
	// 3 frames: 0 = Ready, 1..2 = 2-frame Walk loop (with frame 2 hiding weapon to test HideMask).
	Header h;
	h.Magic = MAGIC;
	h.Version = VERSION;
	h.NodeCount = NODE_COUNT;
	h.ClipCount = CLIP_DO_COUNT;
	h.FrameCount = 3u;
	h.Flags = 0u;

	ClipDesc descs[CLIP_DO_COUNT] = {};
	descs[IA_READY] = { 0u, 1u, CLIP_LOOPING | CLIP_BREATHE, 1.0f, 0u };
	descs[IA_WALK]  = { 1u, 2u, CLIP_LOOPING, 6.0f, 0u };
	descs[IA_FIRE]  = { 0u, 1u, CLIP_HOLD_END | CLIP_AIM_OVERLAY, 1.0f, 0u };

	std::vector<uint8_t> out(HEADER_BYTES + CLIP_DO_COUNT * CLIP_DESC_BYTES + 3u * FRAME_BYTES, 0u);
	std::memcpy(out.data(), &h, sizeof(h));
	std::memcpy(out.data() + HEADER_BYTES, descs, sizeof(descs));

	auto write_frame = [&](uint32_t idx, uint32_t hmask, float yaw_d, float rot_z, float tx) {
		size_t off = HEADER_BYTES + CLIP_DO_COUNT * CLIP_DESC_BYTES + size_t(idx) * FRAME_BYTES;
		std::memcpy(out.data() + off, &hmask, 4u);
		std::memcpy(out.data() + off + 4u, &yaw_d, 4u);
		off += FRAME_HEADER_BYTES;
		float const sz = std::sin(rot_z * 0.5f);
		float const cz = std::cos(rot_z * 0.5f);
		for (uint32_t n = 0; n < NODE_COUNT; ++n) {
			NodePose np;
			np.Q[0] = 0.0f; np.Q[1] = 0.0f; np.Q[2] = sz; np.Q[3] = cz;
			np.T[0] = tx; np.T[1] = 0.0f; np.T[2] = float(n) + 1.0f;
			std::memcpy(out.data() + off, &np, sizeof(np));
			off += NODE_POSE_BYTES;
		}
	};
	write_frame(0u, 0u, 0.0f, 0.0f, 0.0f);
	write_frame(1u, 0u, 0.0f, 0.2f, 2.0f);
	write_frame(2u, 1u << IN_WEAPON, 0.4f, -0.2f, -2.0f);
	return out;
}
}

int Infantry3D_Tests()
{
	int failed = 0;
	auto check = [&](bool ok, char const * what) {
		if (!ok) { ++failed; std::printf("Infantry: %s\n", what); }
	};
	{
		using namespace InfantryAnim3D;
		using Style = InfantryGaitProfile::Style;
		auto const kind = [](char const * name) { return Gait_For(name, 42u, false).Kind; };
		for (char const * name : { "e1gdi", "E1NOD", "ELITE", "CMDNOD", "TKPOLC" }) check(kind(name) == Style::RIFLE, "rifle walk");
		for (char const * name : { "E2", "GHOST", "UMAGON", "CHAMSPY" }) check(kind(name) == Style::LIGHT, "light walk");
		for (char const * name : { "E3", "WEEDGUY", "RIOT", "TOXIN", "TKFIRE" }) check(kind(name) == Style::HEAVY, "heavy walk");
		for (char const * name : { "ENGINEERNOD", "ENGINEERGDI", "NENG", "MEDIC", "MMEDIC", "MHIJACK", "TKPARA", "TKMANT" }) check(kind(name) == Style::SUPPORT, "utility walk");
		for (char const * name : { "MUTANT3", "MGRUNT", "MWMN", "JAKE" }) check(kind(name) == Style::MUTANT, "mutant walk");
		for (char const * name : { "CYBORG", "CYC2" }) {
			auto const g = Gait_For(name, 7u, false);
			check(g.Kind == Style::MECHANICAL && g.Breath_Phase(0.0) == 0.0f && g.Breath_Phase(13.0) == 0.0f, "no mechanical breathing");
		}
		{
			auto const custom_cyborg = Gait_For("CUSTOMBOT", 11u, false, true);
			check(custom_cyborg.Kind == Style::MECHANICAL && custom_cyborg.Breath_Phase(5.0) == 0.0f, "IsCyborg flag enforces mechanical gait");
			check(Gait_For("TKPOLC", 11u, true).Kind == Style::RIFLE, "uniformed Tokyo responders keep responder gait even with IsCivilian");
		}

		FootGait const feet = { { 0.125f, 0.625f }, { 0.62f, 0.62f } };
		int starts[32] = {};
		int styles[4] = {};
		double slow = 1.0, fast = 1.0;
		for (uint32_t id = 0; id < 1024; ++id) {
			double const phase = SoldierFeet::Walk_Start(feet, id / 1024.0);
			++starts[int(phase * 32)];
			auto const g = Gait_For("CIV2", id, true);
			auto const again = Gait_For("civ2", id, true);
			check(g.Cadence == again.Cadence && g.Kind == again.Kind && g.HeadYaw == again.HeadYaw, "stable gait per model and ID");
			check(g.Cadence >= 0.91 && g.Cadence <= 1.09 && g.Swing >= 0.85f && g.Swing <= 1.15f
				&& g.Sway >= 0.85f && g.Sway <= 1.15f && g.BreathRate >= 1.7f && g.BreathRate <= 2.5f, "bounded motion");
			check(std::abs(g.Lean) <= PI_F / 72 && std::abs(g.HeadTilt) <= PI_F / 60 && std::abs(g.HeadYaw) <= PI_F / 60, "small posture offsets");
			if (g.Kind >= Style::BRISK && g.Kind <= Style::CARRY) ++styles[int(g.Kind) - int(Style::BRISK)];
			slow = std::min(slow, g.Cadence);
			fast = std::max(fast, g.Cadence);
		}
		for (int n : starts) check(n == 32, "double support does not compress the start phase");
		for (int n : styles) check(n > 150, "all four civilian walks occur on the same model");
		check(slow < 0.93 && fast > 1.07, "identical ground speeds drift apart in phase");

		// Moving-clip IA_WALK fixture so posed[f].Mid.X != 0 exercises reciprocal stride reach (extra != 0).
		ClipSet set;
		set.Valid = set.IsSkinned = set.Feet.Valid = true;
		set.NodeCount = INS_COUNT;
		set.Feet.Walk = feet;
		set.Clips[IA_READY] = { 0u, 1u, 0u, 1.0f };
		set.Clips[IA_WALK] = { 1u, 24u, CLIP_LOOPING, 6.0f };
		set.Frames.resize(25);
		auto fill_pose = [&](Pose & p, float foot_x0, float foot_x1) {
			p.NodeCount = INS_COUNT;
			p.Nodes[INS_CHEST].T[2] = 11.0f;
			p.Nodes[INS_HEAD].T[2] = 16.0f;
			p.Nodes[INS_WEAPON].T[0] = 4.0f;
			float const fx[2] = { foot_x0, foot_x1 };
			for (int f = 0; f < 2; ++f) {
				p.Nodes[SoldierFeet::THIGH[f]].T[2] = 10.0f;
				p.Nodes[SoldierFeet::SHIN[f]].T[0] = 3.0f + 0.5f * fx[f];
				p.Nodes[SoldierFeet::SHIN[f]].T[2] = 6.0f;
				p.Nodes[SoldierFeet::FOOT[f]].T[0] = fx[f];
				p.Nodes[SoldierFeet::FOOT[f]].T[2] = 1.0f;
			}
		};
		fill_pose(set.Frames[0], 0.0f, 0.0f);
		for (int k = 0; k < 24; ++k) {
			double const ph = double(k) / 24.0;
			float const x0 = float(3.0 * std::cos(2.0 * SoldierFeet::PI * (ph - 0.125)));
			float const x1 = float(3.0 * std::cos(2.0 * SoldierFeet::PI * (ph - 0.625)));
			fill_pose(set.Frames[1 + k], x0, x1);
		}
		for (int f = 0; f < 2; ++f) {
			for (auto & rim : set.Feet.Rim[f]) rim[2] = -1.0f;
		}
		double max_reach[2] = {};
		int cidx = 0;
		for (double cadence : { slow, fast }) {
			SoldierAct::Look look;
			SoldierAct::Seen seen;
			seen.Doing = seen.Next = IA_WALK;
			seen.Gait = Gait_For("E1GDI", 15u, false);
			seen.Gait.Cadence = cadence;
			seen.Dt = 0.01;
			double last[2] = {};
			bool held[2] = {};
			int plants = 0;
			for (int i = 0; i < 401; ++i) {
				seen.Walked = i * seen.Dt;
				SoldierAct::Shown shown;
				SoldierAct::Show(look, set, seen, shown);
				auto & ask = shown.Feet;
				ask.X = 6.0 * seen.Walked;
				check(std::abs(ask.Cycles * ask.Stride - seen.Walked) < 1.0e-9 &&
					std::abs(ask.Phase - SoldierFeet::Part(0.125 + seen.Walked * cadence)) < 1.0e-9, "clip and foot solver share cadence");
				Mat34 world[INS_COUNT];
				uint32_t mask = 0;
				Build_Skinned_Matrices(shown.Figure, set.BindPos, shown.Flags, 0, 0, 0, 0, 0, 0, 0, false, world, mask);
				SoldierFeet::Place(look.Feet, set, ask, [](double, double) { return 0.0; }, world);
				for (int f = 0; f < 2; ++f) {
					double const rel_x = world[SoldierFeet::FOOT[f]].M[3];
					double const x = ask.X + rel_x;
					bool const down = look.Feet.Of[f].Now == SoldierFeet::Foot::DOWN;
					if (down && held[f]) check(std::abs(x - last[f]) < 0.0001, "planted sole does not slide at either cadence limit");
					if (down && !held[f]) {
						++plants;
						if (i > 40) max_reach[cidx] = std::max(max_reach[cidx], rel_x);
					}
					held[f] = down;
					last[f] = x;
				}
				for (int hand : { INS_HAND_R, INS_HAND_L }) {
					auto const hand_at = SoldierFeet::Apply(world[hand], set.BindPos[hand]);
					auto const gun_at = SoldierFeet::Apply(world[INS_WEAPON], set.BindPos[INS_WEAPON]);
					check(std::abs(SoldierFeet::Length(gun_at - hand_at) - 4.0) < 0.0001, "posture keeps the two-handed grip");
				}
			}
			check(plants >= 7, "both feet complete repeated steps");
			++cidx;
		}
		check(max_reach[0] > max_reach[1] + 0.25, "slower cadence reaches farther forward via reciprocal extra stride");

		// M3: STANDS -> WALKS never puts both feet in SWINGS simultaneously across Duty = 0.46..0.62 and all start phases.
		bool both_airborne = false;
		for (float duty : { 0.46f, 0.50f, 0.55f, 0.62f }) {
			ClipSet dset = set;
			dset.Feet.Walk = { { 0.125f, 0.625f }, { duty, duty } };
			for (int p = 0; p < 64; ++p) {
				SoldierAct::Look look;
				SoldierAct::Seen seen;
				seen.Gait = Gait_For("CIV1", uint32_t(p + 1), true);
				seen.Gait.Cadence = 1.0;
				seen.Place = double(p) / 64.0;
				seen.Dt = 0.015;
				// Stand on both feet first.
				seen.Doing = seen.Next = IA_READY;
				seen.Walked = 0.0;
				SoldierAct::Shown shown;
				SoldierAct::Show(look, dset, seen, shown);
				Mat34 world[INS_COUNT];
				uint32_t mask = 0;
				Build_Skinned_Matrices(shown.Figure, dset.BindPos, shown.Flags, 0, 0, 0, 0, 0, 0, 0, false, world, mask);
				SoldierFeet::Place(look.Feet, dset, shown.Feet, [](double, double) { return 0.0; }, world);
				// Transition STANDS -> WALKS and step through a full stride cycle.
				seen.Doing = seen.Next = IA_WALK;
				seen.Moves = true;
				for (int step = 0; step < 30; ++step) {
					seen.Walked = step * 0.015;
					SoldierAct::Show(look, dset, seen, shown);
					shown.Feet.X = 6.0 * seen.Walked;
					Build_Skinned_Matrices(shown.Figure, dset.BindPos, shown.Flags, 0, 0, 0, 0, 0, 0, 0, false, world, mask);
					SoldierFeet::Place(look.Feet, dset, shown.Feet, [](double, double) { return 0.0; }, world);
					if (look.Feet.Of[0].Now == SoldierFeet::Foot::SWINGS && look.Feet.Of[1].Now == SoldierFeet::Foot::SWINGS) {
						both_airborne = true;
					}
				}
			}
		}
		check(!both_airborne, "STANDS -> WALKS keeps at least one foot planted across Duty 0.46..0.62");
	}
	auto name = [](int n) { return INFANTRY_NODES[n]; };
	check(Find_Rig(IN_COUNT, INFANTRY_PARENTS, name) == RIG_INFANTRY, "rig");
	check(Find_Rig(IN_COUNT - 1, INFANTRY_PARENTS, name) == RIG_NONE, "incomplete rig");
	auto skin_name = [](int n) { return INFANTRY_SKIN_NODES[n]; };
	check(Find_Rig(INS_COUNT, INFANTRY_SKIN_PARENTS, skin_name) == RIG_INFANTRY, "skinned infantry rig");
	check(Find_Rig(INS_COUNT - 1, INFANTRY_SKIN_PARENTS, skin_name) == RIG_NONE, "incomplete skinned rig");
	Mat34 w[IN_COUNT];
	InfantryPoseInput input;
	auto pose = [&] {
		Evaluate_Infantry_Nodes(pivots, INFANTRY_PARENTS, input, w);
		for (auto const & node : w) check(Rigid(node), "finite orthonormal transform");
	};
	for (int action = 0; action <= IA_STRUGGLE; ++action) {
		input.DoType = action;
		for (int i = 0; i <= 16; ++i) {
			input.Phase = float(i) / 16;
			pose();
			if (action == IA_PRONE || action == IA_CRAWL) check(w[0].M[11] >= 2 && w[0].M[11] <= 5, "prone height");
		}
	}
	input = {};
	pose();
	for (int shin : {IN_SHIN_L, IN_SHIN_R}) check(std::abs(w[shin].M[11] - 5*w[shin].M[10]) < 0.001f, "sole");
	input.DoType = IA_WALK;
	auto foot_x = [&](int n) { return w[n].M[3] - 5*w[n].M[2]; };
	auto foot_z = [&](int n) { return w[n].M[11] - 5*w[n].M[10]; };
	pose();
	float const left = foot_x(IN_SHIN_L), right = foot_x(IN_SHIN_R);
	input.Phase = 0.5f;
	pose();
	check(left > 1 && right < -1 && std::abs(left - foot_x(IN_SHIN_R)) < 0.001f
		&& std::abs(right - foot_x(IN_SHIN_L)) < 0.001f, "stride exchange");
	// Verify swing foot lifts while stance foot stays planted (no moonwalking).
	input.Phase = 0.25f;
	pose();
	check(foot_z(IN_SHIN_R) > foot_z(IN_SHIN_L) + 1.0f, "right foot swings high while left stance planted");
	input.Phase = 0.75f;
	pose();
	check(foot_z(IN_SHIN_L) > foot_z(IN_SHIN_R) + 1.0f, "left foot swings high while right stance planted");

	input = {};
	input.DoType = IA_FIRE;
	pose();
	float const x = w[IN_WEAPON].M[3];
	input.FireRecoil = 1;
	pose();
	check(w[IN_WEAPON].M[3] < x, "weapon recoil");
	input.Legless = true;
	pose();
	for (int n : {IN_SHIN_L, IN_SHIN_R}) check(std::memcmp(&w[n], &w[n-1], sizeof(Mat34)) == 0, "collapsed shin");
	for (float bad : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
		input = {bad, bad, bad, IA_READY, bad, bad, bad, bad, bad};
		pose();
	}
	float cyborg_pivots[IN_COUNT][3];
	std::memcpy(cyborg_pivots, pivots, sizeof(pivots));
	cyborg_pivots[0][2] = 13.5f;
	cyborg_pivots[IN_SHIN_L][2] = cyborg_pivots[IN_SHIN_R][2] = -6.75f;
	input = {};
	input.DoType = IA_PRONE;
	Evaluate_Infantry_Nodes(cyborg_pivots, INFANTRY_PARENTS, input, w);
	check(w[0].M[11] > 4.5f && w[0].M[11] <= 6.2f, "scaled prone height");
	input = {};
	input.DoType = IA_WALK;
	Evaluate_Infantry_Nodes(cyborg_pivots, INFANTRY_PARENTS, input, w);
	for (auto const & node : w) check(Rigid(node), "cyborg walk transform");
	float const cleft = w[IN_SHIN_L].M[3] - 6.75f * w[IN_SHIN_L].M[2];
	float const cright = w[IN_SHIN_R].M[3] - 6.75f * w[IN_SHIN_R].M[2];
	input.Phase = 0.5f;
	Evaluate_Infantry_Nodes(cyborg_pivots, INFANTRY_PARENTS, input, w);
	check(std::abs(cleft - (w[IN_SHIN_R].M[3] - 6.75f * w[IN_SHIN_R].M[2])) < 0.001f
		&& std::abs(cright - (w[IN_SHIN_L].M[3] - 6.75f * w[IN_SHIN_L].M[2])) < 0.001f, "cyborg stride symmetry");

	// InfantryAnim3D (.TSA) clip format, validation, SLERP sampling, crossfade, and overlays.
	{
		using namespace InfantryAnim3D;
		std::vector<uint8_t> bytes = Build_Sample_Tsa();
		ClipSet set;
		check(Validate_And_Parse(bytes.data(), bytes.size(), set) && set.Valid, "tsa valid parse");

		// Reject truncated and bad-magic buffers.
		ClipSet bad;
		check(!Validate_And_Parse(bytes.data(), bytes.size() - 4u, bad), "tsa reject truncated");
		std::vector<uint8_t> corrupt = bytes;
		corrupt[0] ^= 0xFFu;
		check(!Validate_And_Parse(corrupt.data(), corrupt.size(), bad), "tsa reject bad magic");

		// Sample looping Walk clip at midpoint: translation interpolates halfway, hidden node does not lerp to zero.
		Pose p0, p_mid, p1;
		uint16_t flags = 0u;
		check(Sample_Clip(set, IA_WALK, 0.0f, p0, &flags) && (flags & CLIP_LOOPING), "tsa sample walk 0");
		check(Sample_Clip(set, IA_WALK, 0.25f, p_mid, &flags), "tsa sample walk mid");
		check(Sample_Clip(set, IA_WALK, 0.5f, p1, &flags), "tsa sample walk 0.5");
		check(std::abs(p_mid.Nodes[IN_PELVIS].T[0]) < 0.01f, "tsa slerp/lerp midpoint");
		check((p1.HideMask & (1u << IN_WEAPON)) != 0u, "tsa hide mask preserved");
		check(std::abs(p_mid.Nodes[IN_WEAPON].T[0] - 2.0f) < 0.01f, "tsa hidden node keeps visible transform");

		// Crossfade and world matrix assembly produce finite orthonormal matrices for all visible nodes.
		Pose blended;
		Blend_Poses(p0, p1, 0.4f, blended);
		Mat34 wm[IN_COUNT];
		uint32_t hmask = 0u;
		Build_World_Matrices(blended, CLIP_BREATHE | CLIP_AIM_OVERLAY, 0.7f, 0.0f, 0.0f, 0.35f, 0.8f, 1.2f, 0.25f, false, wm, hmask);
		for (int n = 0; n < IN_COUNT; ++n) {
			if (((hmask >> n) & 1u) == 0u) check(Rigid(wm[n]), "tsa rigid world matrix");
		}
		// Aim pitch pitches weapon upward (+Z) while recoil pulls weapon back along barrel axis.
		Mat34 wm_level[IN_COUNT], wm_up[IN_COUNT], wm_rec[IN_COUNT];
		Pose ready;
		Sample_Clip(set, IA_FIRE, 0.0f, ready, &flags);
		Build_World_Matrices(ready, flags, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, wm_level, hmask);
		Build_World_Matrices(ready, flags, 0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f, false, wm_up, hmask);
		Build_World_Matrices(ready, flags, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, false, wm_rec, hmask);
		check(wm_up[IN_WEAPON].M[8] > 0.4f, "tsa aim pitch raises barrel");
		check(wm_rec[IN_WEAPON].M[3] < wm_level[IN_WEAPON].M[3] - 0.4f, "tsa recoil kicks weapon back");
		// Legless flag hides all four leg nodes.
		Build_World_Matrices(ready, 0u, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true, wm, hmask);
		uint32_t const leg_bits = (1u << IN_THIGH_L) | (1u << IN_SHIN_L) | (1u << IN_THIGH_R) | (1u << IN_SHIN_R);
		check((hmask & leg_bits) == leg_bits, "tsa legless hides all legs");

		// 19-bone skinned TSA1 + FLAG_SKIN mesh format validation and skinning math check.
		{
			Header sh;
			sh.Magic = MAGIC;
			sh.Version = VERSION;
			sh.NodeCount = SKIN_NODE_COUNT;
			sh.ClipCount = CLIP_DO_COUNT;
			sh.FrameCount = 1u;
			sh.Flags = HEADER_FLAG_SKIN;
			ClipDesc sdescs[CLIP_DO_COUNT] = {};
			sdescs[IA_READY] = { 0u, 1u, CLIP_LOOPING | CLIP_BREATHE | CLIP_AIM_OVERLAY, 1.0f, 0u };
			size_t const sfbytes = Frame_Bytes_For(SKIN_NODE_COUNT);
			std::vector<uint8_t> sbuf(HEADER_BYTES + CLIP_DO_COUNT * CLIP_DESC_BYTES + sfbytes, 0u);
			std::memcpy(sbuf.data(), &sh, sizeof(sh));
			std::memcpy(sbuf.data() + HEADER_BYTES, sdescs, sizeof(sdescs));
			size_t off = HEADER_BYTES + CLIP_DO_COUNT * CLIP_DESC_BYTES + FRAME_HEADER_BYTES;
			float bind_pos[INS_COUNT][3] = {};
			for (int n = 0; n < INS_COUNT; ++n) {
				bind_pos[n][0] = 0.0f;
				bind_pos[n][1] = (n >= INS_UARM_L && n <= INS_FOOT_L) ? 2.0f : ((n >= INS_UARM_R && n <= INS_FOOT_R) ? -2.0f : 0.0f);
				bind_pos[n][2] = 12.0f - float(n % 4) * 3.0f;
				NodePose np;
				np.Q[0] = 0.0f; np.Q[1] = 0.0f; np.Q[2] = 0.0f; np.Q[3] = 1.0f;
				np.T[0] = bind_pos[n][0]; np.T[1] = bind_pos[n][1]; np.T[2] = bind_pos[n][2];
				std::memcpy(sbuf.data() + off, &np, sizeof(np));
				off += NODE_POSE_BYTES;
			}
			ClipSet sset;
			check(Validate_And_Parse(sbuf.data(), sbuf.size(), sset) && sset.Valid && sset.IsSkinned && sset.NodeCount == SKIN_NODE_COUNT, "skinned tsa parse");
			Pose sp;
			uint16_t sf = 0u;
			check(Sample_Clip(sset, IA_READY, 0.0f, sp, &sf), "skinned tsa sample");
			Mat34 sw[INS_COUNT];
			uint32_t sm = 0u;
			// Identity pose must map every bind_pos[n] onto itself (zero drift).
			Build_Skinned_Matrices(sp, bind_pos, 0u, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, false, sw, sm);
			for (int n = 0; n < INS_COUNT; ++n) {
				check(Rigid(sw[n]), "skinned identity rigid");
				float ox, oy, oz;
				sw[n].Transform_Point(bind_pos[n][0], bind_pos[n][1], bind_pos[n][2], ox, oy, oz);
				check(std::abs(ox - bind_pos[n][0]) < 1e-4f && std::abs(oy - bind_pos[n][1]) < 1e-4f && std::abs(oz - bind_pos[n][2]) < 1e-4f, "skinned bind point fixed");
			}
			// Legless mode collapses all 6 leg bones to the hip stumps and hides them in mask.
			Build_Skinned_Matrices(sp, bind_pos, 0u, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, true, sw, sm);
			uint32_t const sleg = (1u << INS_THIGH_R) | (1u << INS_SHIN_R) | (1u << INS_FOOT_R)
				| (1u << INS_THIGH_L) | (1u << INS_SHIN_L) | (1u << INS_FOOT_L);
			check((sm & sleg) == sleg, "skinned legless mask");
			check(sw[INS_SHIN_R].M[0] == 0.0f && sw[INS_SHIN_R].M[5] == 0.0f && sw[INS_SHIN_R].M[10] == 0.0f, "skinned legless zero rotation");
			check(std::abs(sw[INS_SHIN_R].M[7] - bind_pos[INS_THIGH_R][1]) < 1e-4f, "skinned legless stump anchored to hip");

			// Verify GpuMeshFormat::FLAG_SKIN validation (accepts valid, rejects out-of-range bone or zero weight).
			GpuMeshFormat::Header mh;
			mh.Magic = GpuMeshFormat::MAGIC;
			mh.Version = GpuMeshFormat::VERSION_1;
			mh.NodeCount = INS_COUNT;
			mh.VertexCount = 3u;
			mh.IndexCount = 3u;
			mh.TexW = 4u;
			mh.TexH = 4u;
			mh.Flags = GpuMeshFormat::FLAG_SKIN | GpuMeshFormat::FLAG_DETAIL;
			size_t const map_b = 4u * 4u * 4u;
			size_t const total = GpuMeshFormat::HEADER_BYTES + INS_COUNT * GpuMeshFormat::NODE_BYTES
				+ 3u * GpuMeshFormat::VERTEX_BYTES + 3u * 4u + 3u * map_b + 3u * GpuMeshFormat::SKIN_BYTES;
			std::vector<uint8_t> mbuf(total, 0u);
			std::memcpy(mbuf.data(), &mh, sizeof(mh));
			for (int n = 0; n < INS_COUNT; ++n) {
				GpuMeshFormat::NodeDesc nd = {};
				std::strncpy(nd.Name, INFANTRY_SKIN_NODES[n], sizeof(nd.Name) - 1u);
				nd.Parent = INFANTRY_SKIN_PARENTS[n];
				std::memcpy(mbuf.data() + GpuMeshFormat::HEADER_BYTES + size_t(n) * GpuMeshFormat::NODE_BYTES, &nd, sizeof(nd));
			}
			size_t const ioff = GpuMeshFormat::HEADER_BYTES + INS_COUNT * GpuMeshFormat::NODE_BYTES + 3u * GpuMeshFormat::VERTEX_BYTES;
			uint32_t const idx[3] = { 0u, 1u, 2u };
			std::memcpy(mbuf.data() + ioff, idx, sizeof(idx));
			size_t const soff = ioff + sizeof(idx) + 3u * map_b;
			for (int v = 0; v < 3; ++v) {
				GpuMeshFormat::SkinWeights swg = { { 0, 1, 0, 0 }, { 200, 55, 0, 0 } };
				std::memcpy(mbuf.data() + soff + size_t(v) * GpuMeshFormat::SKIN_BYTES, &swg, sizeof(swg));
			}
			GpuMeshFormat::Layout mlay;
			check(GpuMeshFormat::Validate_And_Parse(mbuf.data(), mbuf.size(), mlay) && mlay.SkinOffset == soff, "tsm flag_skin valid");
			std::vector<uint8_t> mbad = mbuf;
			mbad[soff] = 99u; // bone out of range
			check(!GpuMeshFormat::Validate_And_Parse(mbad.data(), mbad.size(), mlay), "tsm flag_skin reject bad bone");
			std::vector<uint8_t> mzero = mbuf;
			std::memset(mzero.data() + soff + 4u, 0, 4u); // zero weights
			check(!GpuMeshFormat::Validate_And_Parse(mzero.data(), mzero.size(), mlay), "tsm flag_skin reject zero weights");
		}

		// Verify live shipped .TSA files if present in C:\Westwood\SUN\HD\Infantry\.
		for (char const * unit : { "E1GDI", "E1NOD", "E2", "E3", "ENGINEERGDI", "ENGINEERNOD",
			"MEDIC", "JUMPJET", "WEEDGUY", "CYBORG", "CYC2" }) {
			char path[256];
			std::snprintf(path, sizeof(path), "C:\\Westwood\\SUN\\HD\\Infantry\\%s.TSA", unit);
			if (FILE * fp = std::fopen(path, "rb")) {
				std::fseek(fp, 0, SEEK_END);
				long const sz = std::ftell(fp);
				std::fseek(fp, 0, SEEK_SET);
				std::vector<uint8_t> live(size_t(std::max(0L, sz)));
				bool const got = sz > 0 && std::fread(live.data(), 1, live.size(), fp) == live.size();
				std::fclose(fp);
				ClipSet live_set;
				check(got && Validate_And_Parse(live.data(), live.size(), live_set) && live_set.Valid, "live tsa parse");
				for (int dt = 0; dt < int(CLIP_DO_COUNT); ++dt) {
					for (float ph : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }) {
						Pose sp;
						uint16_t sf = 0u;
						check(Sample_Clip(live_set, dt, ph, sp, &sf), "live tsa sample");
						Mat34 sw[SKIN_NODES_MAX];
						uint32_t sm = 0u;
						if (live_set.IsSkinned) {
							Build_Skinned_Matrices(sp, live_set.BindPos, sf, 0.3f, 0.0f, 0.0f, 0.2f, 0.5f, 1.0f, 0.2f, false, sw, sm);
						} else {
							Build_World_Matrices(sp, sf, 0.3f, 0.0f, 0.0f, 0.2f, 0.5f, 1.0f, 0.2f, false, sw, sm);
						}
						for (uint32_t n = 0; n < live_set.NodeCount; ++n) {
							if (((sm >> n) & 1u) == 0u) check(Rigid(sw[n]), "live tsa rigid");
						}
					}
				}
			}
		}
	}
	return failed;
}
