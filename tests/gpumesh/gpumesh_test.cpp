/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "crowdmath.h"
#include "hdterrain.h"
#include "memstats.h"
#include "meshbacks.h"
#include "meshcache.h"
#include "meshformat.h"
#include "meshpictures.h"
#include "meshpose.h"
#include "meshshadow.h"
#include "missionpreload.h"
#include "modelahead.h"
#include "readahead.h"
#include "soldieract.h"
#include "tsmfile.h"
#include "zstdfile.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

int Vehicle_Tests(void);		// vehicle_test.cpp
int Infantry3D_Tests(void);
int Tiberium3D_Tests(void);
int TibField_Tests(void);
int Building_Tests(void);		// building_test.cpp
int Walk_Feet_Tests(void);		// walkfeet_test.cpp

namespace {

int g_fails = 0;

void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++g_fails;
	}
}


void Test_Passerby_Motion(void)
{
	using namespace CrowdMath;
	// M1: Stop -> resume starts Walk_Cycles at 0.0 and advances only by per-frame delta (no 1-frame foot pop).
	WalkCycleState wrapped;
	Check(Walk_Cycles(wrapped, 0.70, true, true, true) == 0.0, "Fresh wrapped walk starts at 0.0");
	Check(std::abs(Walk_Cycles(wrapped, 0.80, true, false, true) - 0.10) < 1.0e-9, "Wrapped walk advances by delta");
	Check(Walk_Cycles(wrapped, 0.80, false, false, true) == 0.0, "Stopping resets accumulated cycles to 0.0");
	Check(Walk_Cycles(wrapped, 0.80, true, false, true) == 0.0, "Resuming in second half of stride starts at 0.0 (no jump)");
	Check(std::abs(Walk_Cycles(wrapped, 0.84, true, false, true) - 0.04) < 1.0e-9, "Next frame after resume advances smoothly");
	Check(std::abs(Walk_Cycles(wrapped, 0.04, true, false, true) - 0.24) < 1.0e-9, "Synced stride wraps forward across 1.0");
	// M2: High-speed wrapped advance delta = 0.60 (non-wrap and wrap) never freezes legs.
	WalkCycleState fast_w;
	Walk_Cycles(fast_w, 0.10, true, true, true);
	Check(std::abs(Walk_Cycles(fast_w, 0.70, true, false, true) - 0.60) < 1.0e-9, "Wrapped delta=0.60 advances without freezing");
	Check(std::abs(Walk_Cycles(fast_w, 0.30, true, false, true) - 1.20) < 1.0e-9, "Wrapped delta=0.60 across wrap advances without freezing");
	// Minor #2: Backward jitter deadband works even when LastRaw == 0.0 and never reverses or accumulates bounce-back.
	WalkCycleState jit;
	Walk_Cycles(jit, 0.0, true, true, true);
	Check(Walk_Cycles(jit, 0.99, true, false, true) == 0.0, "Backward jitter at 0.0 does not jump +0.99");
	Check(std::abs(Walk_Cycles(jit, 0.20, true, false, true) - 0.20) < 1.0e-9, "Forward step after 0.0 jitter advances cleanly");
	Check(std::abs(Walk_Cycles(jit, 0.19, true, false, true) - 0.20) < 1.0e-9, "Small interpolation jitter never reverses a stride");
	Check(std::abs(Walk_Cycles(jit, 0.20, true, false, true) - 0.20) < 1.0e-9, "Bounce-back after jitter adds zero phantom stride");
	// M1 & M2: Unwrapped GpuCrowds cycles never modulo-wrap even for delta > 0.5 or > 1.0, and resume cleanly at 0.0.
	WalkCycleState unwrapped;
	Check(Walk_Cycles(unwrapped, 7.85, false, false, false) == 0.0, "Stopped unwrapped passerby resets to 0.0");
	Check(Walk_Cycles(unwrapped, 7.85, true, false, false) == 0.0, "Resuming unwrapped ambient stride starts at 0.0");
	Check(std::abs(Walk_Cycles(unwrapped, 8.50, true, false, false) - 0.65) < 1.0e-9, "Unwrapped delta=0.65 never freezes");
	Check(std::abs(Walk_Cycles(unwrapped, 9.80, true, false, false) - 1.95) < 1.0e-9, "Unwrapped delta=1.30 never modulo-wraps");
	Check(std::abs(Walk_Cycles(unwrapped, 9.79, true, false, false) - 1.95) < 1.0e-9, "Unwrapped tiny backward jitter holds steady");
	Check(Walk_Cycles(unwrapped, 0.90, true, true, false) == 0.0, "Re-entering view restarts cleanly at 0.0");

	// M1 end-to-end: feed stop -> resume Walk_Cycles into SoldierFeet::Place and verify no 1-frame foot pop.
	{
		using namespace GpuMeshPose;
		InfantryAnim3D::ClipSet set;
		set.Valid = set.IsSkinned = set.Feet.Valid = true;
		set.NodeCount = INS_COUNT;
		set.Feet.Walk = { { 0.125f, 0.625f }, { 0.58f, 0.58f } };
		set.Clips[IA_READY] = { 0u, 1u, 0u, 1.0f };
		set.Clips[IA_WALK] = { 0u, 1u, InfantryAnim3D::CLIP_LOOPING, 6.0f };
		set.Frames.resize(1);
		InfantryAnim3D::Pose & rest = set.Frames[0];
		rest.NodeCount = INS_COUNT;
		rest.Nodes[INS_CHEST].T[2] = 11.0f;
		rest.Nodes[INS_HEAD].T[2] = 16.0f;
		for (int f = 0; f < 2; ++f) {
			rest.Nodes[SoldierFeet::THIGH[f]].T[2] = 10.0f;
			rest.Nodes[SoldierFeet::SHIN[f]].T[0] = 3.0f;
			rest.Nodes[SoldierFeet::SHIN[f]].T[2] = 6.0f;
			rest.Nodes[SoldierFeet::FOOT[f]].T[2] = 1.0f;
			for (auto & rim : set.Feet.Rim[f]) rim[2] = -1.0f;
		}
		WalkCycleState tracker;
		SoldierAct::Look look;
		SoldierAct::Seen seen;
		seen.Gait = InfantryAnim3D::Gait_For("CIV1", 9u, true);
		seen.Place = 0.2;
		seen.Dt = 0.016;
		// Stand waiting at curb.
		seen.Doing = seen.Next = IA_READY;
		seen.Walked = seen.Crawled = Walk_Cycles(tracker, 14.82, false, true, false);
		SoldierAct::Shown shown;
		SoldierAct::Show(look, set, seen, shown);
		Mat34 world[INS_COUNT];
		uint32_t mask = 0u;
		InfantryAnim3D::Build_Skinned_Matrices(shown.Figure, set.BindPos, shown.Flags, 0, 0, 0, 0, 0, 0, 0, false, world, mask);
		SoldierFeet::Place(look.Feet, set, shown.Feet, [](double, double) { return 0.0; }, world);
		// Resume walking with large unwrapped stride phase (14.82 -> 14.85).
		seen.Doing = seen.Next = IA_WALK;
		seen.Moves = true;
		seen.Walked = seen.Crawled = Walk_Cycles(tracker, 14.82, true, false, false);
		SoldierAct::Show(look, set, seen, shown);
		InfantryAnim3D::Build_Skinned_Matrices(shown.Figure, set.BindPos, shown.Flags, 0, 0, 0, 0, 0, 0, 0, false, world, mask);
		double const prev_seen = look.Feet.Seen;
		SoldierFeet::Place(look.Feet, set, shown.Feet, [](double, double) { return 0.0; }, world);
		double const on0 = shown.Feet.Cycles - prev_seen;
		Check(on0 >= 0.0 && on0 < 0.01, "Stop->resume enters SoldierFeet::Place with on==0 (no 1-frame teleport)");
		Check(look.Feet.Of[0].DrawnUp < 0.05 && look.Feet.Of[1].DrawnUp < 0.05, "Stop->resume frame 0 has no mid-air lift pop");
		// Next frame advances slightly (14.85).
		seen.Walked = seen.Crawled = Walk_Cycles(tracker, 14.85, true, false, false);
		SoldierAct::Show(look, set, seen, shown);
		double const on1 = shown.Feet.Cycles - look.Feet.Seen;
		Check(on1 > 0.0 && on1 < 0.1, "Stop->resume frame 1 advances smoothly with on < 0.1");
	}

	float const run = Stride_Radians_Per_Second(1.0f, true, 17u);
	Check(std::abs(Stride_Radians_Per_Second(1.5f, true, 17u) - 1.5f * run) < 1.0e-5f, "Flee cadence follows speed");
	Check(run != Stride_Radians_Per_Second(1.0f, true, 18u) && run == Stride_Radians_Per_Second(1.0f, true, 17u),
		"Equal-speed runners have individual repeatable strides");

	int waiting = 0;
	for (uint32_t id = 0; id < 128; ++id) {
		CrosswalkStart curb{ id, 1.0 };
		if (curb.Share(id, 1.11, true) == 0.0) ++waiting;
		double const moving = curb.Share(id, 1.221, true);
		Check(moving > 0.0 && moving <= 1.0 && moving == curb.Share(id, 1.221, true), "Leave by 220 ms with accessories");
		Check(curb.Share(id, 1.45, true) >= moving && curb.Share(id, 1.67, true) == 1.0, "Catch up to the crossing");
	}
	Check(waiting > 20 && waiting < 108, "The whole queue does not step off together");
	CrosswalkStart curb{ 17u, 1.0 };
	Check(curb.Share(18u, 1.001, true) == 1.0, "A reused actor slot never inherits the last wait");
	curb = { 17u, 1.0 };
	Check(curb.Share(17u, 1.001, false) == 1.0, "Panic cancels the wait immediately");
	curb.Stride = 59000.0;
	uint16_t const before = uint16_t(curb.Drawn_Stride(63400u, 4400.0, 1.0, 0.25) + 4400u);
	uint16_t const after = curb.Drawn_Stride(2264u, 4400.0, 0.0, 0.25);
	Check(before == 64500u && before == after, "A delayed sync stride interpolates continuously through wrap");

	bool first = false, second = false, left = false, right = false;
	float progress;
	for (int i = 0; i < 400; ++i) {
		double const seconds = i * 0.05;
		Idle const idle = Idle_Clip(17u, seconds, 15, 14, progress);
		first |= idle == Idle::First;
		second |= idle == Idle::Second;
		Check(idle == Idle::Ready ? progress < 0.0f : progress >= 0.0f && progress < 1.0f, "Timed idle progress is bounded");
		Check(Idle_Clip(17u, seconds, 0, 14, progress) != Idle::First, "Skip absent idle clips");
		left |= Glance(17u, seconds) < -0.2;
		right |= Glance(17u, seconds) > 0.2;
	}
	Check(first && second && left && right, "Waiting pedestrians use both idle clips and glance both ways");
	// Minor #3: Non-finite and negative seconds are safely guarded.
	for (double bad : { -5.0, -0.01, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity() }) {
		float p = 0.5f;
		Check(Idle_Clip(17u, bad, 15, 14, p) == Idle::Ready && p < 0.0f, "Idle_Clip guards negative/non-finite seconds");
		Check(Glance(17u, bad) == 0.0, "Glance guards negative/non-finite seconds");
	}

	using namespace GpuMeshPose;
	InfantryAnim3D::ClipSet clips;
	clips.Valid = true;
	clips.Frames.resize(3);
	clips.Clips[IA_READY].NumFrames = 1;
	clips.Clips[IA_IDLE2] = { 1u, 2u, 0u, 14.0f };
	clips.Frames[2].Nodes[IN_HEAD].T[2] = 4.0f;
	SoldierAct::Seen seen;
	seen.Doing = seen.Next = IA_IDLE2;
	seen.Count = 14;
	seen.Stage = 7.0;
	SoldierAct::Look soldier, passerby;
	SoldierAct::Shown pose;
	SoldierAct::Show(soldier, clips, seen, pose);
	Check(soldier.Act == IA_READY, "Ordinary infantry retain their quiet interval");
	seen.TimedIdle = true;
	SoldierAct::Show(passerby, clips, seen, pose);
	Check(passerby.Act == IA_IDLE2 && pose.Goal.Nodes[IN_HEAD].T[2] == 2.0f, "A short stop can show the timed crowd clip immediately");
}


std::vector<uint8_t> Make_Valid_Tsm(void)
{
	GpuMeshFormat::Header h;
	h.Magic = GpuMeshFormat::MAGIC;
	h.Version = GpuMeshFormat::VERSION;
	h.NodeCount = 2u;
	h.VertexCount = 3u;
	h.IndexCount = 3u;
	h.TexW = 2u;
	h.TexH = 2u;

	std::vector<uint8_t> buf;
	auto append = [&](void const * p, size_t n) {
		auto const * b = static_cast<uint8_t const *>(p);
		buf.insert(buf.end(), b, b + n);
	};
	append(&h, sizeof(h));

	GpuMeshFormat::NodeDesc n0 = {};
	std::strncpy(n0.Name, "pelvis", sizeof(n0.Name) - 1);
	n0.Parent = -1;
	n0.Pivot[2] = 14.5f;
	GpuMeshFormat::NodeDesc n1 = {};
	std::strncpy(n1.Name, "turret", sizeof(n1.Name) - 1);
	n1.Parent = 0;
	n1.Pivot[2] = 4.5f;
	append(&n0, sizeof(n0));
	append(&n1, sizeof(n1));

	GpuMeshFormat::Vertex verts[3] = {
		{ { 0, 0, 0 }, { 0, 0, 1 }, { 0, 0 }, 0u },
		{ { 1, 0, 0 }, { 0, 0, 1 }, { 1, 0 }, 1u },
		{ { 0, 1, 0 }, { 0, 0, 1 }, { 0, 1 }, 1u },
	};
	append(verts, sizeof(verts));

	uint32_t indices[3] = { 0u, 1u, 2u };
	append(indices, sizeof(indices));

	std::vector<uint8_t> tex(2u * 2u * 4u, 255u);
	append(tex.data(), tex.size());
	append(tex.data(), tex.size());
	return buf;
}

void Test_Tsm_Validation(void)
{
	auto good = Make_Valid_Tsm();
	GpuMeshFormat::Layout lay;
	Check(GpuMeshFormat::Validate_And_Parse(good.data(), good.size(), lay), "valid TSM1 parses");
	Check(lay.Hdr.NodeCount == 2u && lay.Hdr.VertexCount == 3u, "header counts match");

	// Reject truncated file.
	Check(!GpuMeshFormat::Validate_And_Parse(good.data(), good.size() - 1, lay), "reject truncated TSM1");

	// Reject bad magic.
	auto bad_magic = good;
	bad_magic[0] = 'X';
	Check(!GpuMeshFormat::Validate_And_Parse(bad_magic.data(), bad_magic.size(), lay), "reject bad magic");

	// Reject cyclic parent (node 0 parenting to itself).
	auto bad_parent = good;
	int32_t self_parent = 0;
	std::memcpy(bad_parent.data() + lay.NodesOffset + 16, &self_parent, sizeof(self_parent));
	Check(!GpuMeshFormat::Validate_And_Parse(bad_parent.data(), bad_parent.size(), lay), "reject self-parent node");

	// Reject out-of-range vertex node index.
	auto bad_node = good;
	uint32_t oob_node = 9u;
	std::memcpy(bad_node.data() + lay.VertsOffset + 32, &oob_node, sizeof(oob_node));
	Check(!GpuMeshFormat::Validate_And_Parse(bad_node.data(), bad_node.size(), lay), "reject OOB vertex node index");

	// The byte above the node is the number of a building's light.
	uint32_t const lit_node = 1u + GpuMeshFormat::LIGHTS_MAX * GpuMeshFormat::NODE_LIGHT;
	std::memcpy(bad_node.data() + lay.VertsOffset + 32, &lit_node, sizeof(lit_node));
	Check(GpuMeshFormat::Validate_And_Parse(bad_node.data(), bad_node.size(), lay), "a vertex of the last light");
	uint32_t const no_light = lit_node + GpuMeshFormat::NODE_LIGHT;
	std::memcpy(bad_node.data() + lay.VertsOffset + 32, &no_light, sizeof(no_light));
	Check(!GpuMeshFormat::Validate_And_Parse(bad_node.data(), bad_node.size(), lay), "reject a light past the last");

	// Reject out-of-range triangle index.
	auto bad_idx = good;
	uint32_t oob_idx = 5u;
	std::memcpy(bad_idx.data() + lay.IndicesOffset, &oob_idx, sizeof(oob_idx));
	Check(!GpuMeshFormat::Validate_And_Parse(bad_idx.data(), bad_idx.size(), lay), "reject OOB triangle index");

	// The optional third texture (detail map) and its header flag.
	Check(GpuMeshFormat::Validate_And_Parse(good.data(), good.size(), lay) && lay.DetailOffset == 0u, "two-map TSM1 has no detail map");
	size_t const flags_at = offsetof(GpuMeshFormat::Header, Flags);
	auto detail = good;
	detail[flags_at] = uint8_t(GpuMeshFormat::FLAG_DETAIL);
	Check(!GpuMeshFormat::Validate_And_Parse(detail.data(), detail.size(), lay), "reject the detail flag without its map");
	detail.insert(detail.end(), size_t(2u * 2u * 4u), uint8_t(128u));
	Check(GpuMeshFormat::Validate_And_Parse(detail.data(), detail.size(), lay), "three-map TSM1 parses");
	Check(lay.DetailOffset == good.size() && lay.TotalBytes == detail.size(), "the detail map follows the mask");
	detail[flags_at] = 0u;
	Check(!GpuMeshFormat::Validate_And_Parse(detail.data(), detail.size(), lay), "reject a third map without the flag");
	auto bad_flag = good;
	bad_flag[flags_at] = 4u;
	Check(!GpuMeshFormat::Validate_And_Parse(bad_flag.data(), bad_flag.size(), lay), "reject an unknown flag");
}

void Test_Titan_Kinematics_And_Depth(void)
{
	float const pivots[GpuMeshPose::TN_COUNT][3] = {
		{  0.0f,  0.0f, 14.5f },
		{  0.0f,  5.5f,  0.0f },
		{  4.3f,  0.1f, -5.8f },
		{ -3.9f,  0.0f, -6.2f },
		{  0.0f, -5.5f,  0.0f },
		{  4.3f, -0.1f, -5.8f },
		{ -3.9f,  0.0f, -6.2f },
		{ -0.8f,  0.0f,  4.5f },
		{  1.8f, -7.8f,  4.0f },
		{  5.5f,  0.0f,  0.2f },
	};
	int const parents[GpuMeshPose::TN_COUNT] = { -1, 0, 1, 2, 0, 4, 5, 0, 7, 8 };

	// Standing pose: ankle pivots sit at z = 2.5 (feet bottoms at z = 0).
	GpuMeshPose::TitanPoseInput idle;
	GpuMeshPose::Mat34 out0[GpuMeshPose::TN_COUNT];
	GpuMeshPose::Evaluate_Titan_Nodes(pivots, parents, idle, out0);
	float fx, fy, fz;
	out0[GpuMeshPose::TN_FOOT_L].Transform_Point(0.0f, 0.0f, -2.5f, fx, fy, fz);
	Check(std::fabs(fz) < 1.0e-3f, "standing foot sole rests at world z = 0");

	// Walk cycle periodicity: phase 0.0 == phase 1.0.
	GpuMeshPose::TitanPoseInput w0;
	w0.WalkWeight = 1.0f;
	w0.WalkPhase = 0.0f;
	GpuMeshPose::TitanPoseInput w1 = w0;
	w1.WalkPhase = 1.0f;
	GpuMeshPose::Mat34 mw0[GpuMeshPose::TN_COUNT], mw1[GpuMeshPose::TN_COUNT];
	GpuMeshPose::Evaluate_Titan_Nodes(pivots, parents, w0, mw0);
	GpuMeshPose::Evaluate_Titan_Nodes(pivots, parents, w1, mw1);
	for (int n = 0; n < GpuMeshPose::TN_COUNT; ++n) {
		for (int k = 0; k < 12; ++k) {
			Check(std::fabs(mw0[n].M[k] - mw1[n].M[k]) < 1.0e-4f, "walk cycle wraps cleanly");
		}
	}

	// Barrel recoil translates strictly backward along local -X.
	GpuMeshPose::TitanPoseInput rec;
	rec.Recoil = 1.0f;
	GpuMeshPose::Mat34 mrec[GpuMeshPose::TN_COUNT];
	GpuMeshPose::Evaluate_Titan_Nodes(pivots, parents, rec, mrec);
	float bx0, by0, bz0, bx1, by1, bz1;
	out0[GpuMeshPose::TN_BARREL].Transform_Point(0.0f, 0.0f, 0.0f, bx0, by0, bz0);
	mrec[GpuMeshPose::TN_BARREL].Transform_Point(0.0f, 0.0f, 0.0f, bx1, by1, bz1);
	Check(bx1 < bx0 - 3.5f, "barrel recoil shifts barrel backward");

	// Depth lift parity with voxdrsys.cpp: (4/3) * sin(60 deg) * z.
	float const lift = GpuMeshPose::Depth_Lift(21.35f);
	float const expected = (4.0f / 3.0f) * 0.8660254f * 21.35f;
	Check(std::fabs(lift - expected) < 1.0e-4f, "depth lift matches voxdrsys formula");

	// Normal encoder bounds.
	uint8_t const code = GpuMeshPose::Encode_View_Normal(0.0f, 0.0f, 1.0f);
	Check(code >= 1u && code <= 225u, "octahedral view normal code in [1, 225]");
}

using namespace GpuMeshPose;

constexpr int WALK_PARENTS[TN_COUNT] = { -1, 0, 1, 2, 0, 4, 5, 0, 7, 8 };
constexpr int WALK_STEPS = 240;

struct Rig
{
	char const * Name;
	float P[TN_COUNT][3];
	float Toe = 5.0f;		// Sole corners checked, ahead of and behind the ankle.
	float Heel = 5.0f;
};

// Proportions of the first model, of legs that are longer, shorter in the shin and offset, and the joints of titan_blueprint.json.
constexpr Rig RIGS[] = {
	{ "titan", { { 0, 0, 16 }, { 0, 5.8f, 0 }, { 3.4f, 0.1f, -6.8f }, { -3, 0, -7.2f }, { 0, -5.8f, 0 }, { 3.4f, -0.1f, -6.8f }, { -3, 0, -7.2f }, { -0.6f, 0, 3.6f }, { 1.8f, -8.4f, 2 }, { 7.2f, 0, 0 } } },
	{ "tall", { { 0.5f, 0, 21 }, { -0.4f, 6.5f, -1 }, { 4.5f, 0.6f, -7.5f }, { -5, 0.3f, -9.5f }, { -0.4f, -6.5f, -1 }, { 4.5f, -0.6f, -7.5f }, { -5, -0.3f, -9.5f }, { -0.6f, 0, 3.6f }, { 1.8f, -8.4f, 2 }, { 7.2f, 0, 0 } } },
	{ "final", { { -3.3f, 0, 14.18f }, { 0, 5.09f, 0 }, { 1.98f, 0, -3.32f }, { 0.62f, 0, -8.73f }, { 0, -5.09f, 0 }, { 1.98f, 0, -3.32f }, { 0.62f, 0, -8.73f }, { 1.2f, 0, 3.42f }, { 7, -8.05f, 0 }, { 10.1f, 0, 0 } }, 10.1f, 4.42f },
};
constexpr Rig const & FINAL_RIG = RIGS[2];
constexpr float MUZZLE_X = 8.2f;	// Ahead of the barrel joint.

struct Vec
{
	float X, Y, Z;
};

Vec At(Mat34 const & m, float x, float y, float z)
{
	Vec v;
	m.Transform_Point(x, y, z, v.X, v.Y, v.Z);
	return v;
}

float Dist(Vec a, Vec b)
{
	return std::sqrt((a.X - b.X) * (a.X - b.X) + (a.Y - b.Y) * (a.Y - b.Y) + (a.Z - b.Z) * (a.Z - b.Z));
}

float Sole_Depth(Rig const & r)
{
	return r.P[TN_PELVIS][2] + r.P[TN_THIGH_L][2] + r.P[TN_SHIN_L][2] + r.P[TN_FOOT_L][2];
}

// The sole's ends the pose code turns the foot over, on this rig's legs.
float Toe_Edge(Rig const & r)
{
	return TitanPoseInput().SoleToe * Titan_Leg_Scale(r.P, TITAN_LEG_PX);
}

float Heel_Edge(Rig const & r)
{
	return TitanPoseInput().SoleHeel * Titan_Leg_Scale(r.P, TITAN_LEG_PX);
}

bool Bones_Hold(Rig const & r, Mat34 const m[TN_COUNT], int style = GAIT_HEAVY)
{
	float const back = GAITS[std::clamp(style, 0, GAIT_COUNT - 1)].HullBack * Titan_Leg_Scale(r.P, GAIT_LEG_PX);
	for (int n = 0; n < TN_COUNT; ++n) {
		for (float v : m[n].M) {
			if (!std::isfinite(v)) {
				return false;
			}
		}
		// Every node sits on its pivot in its parent and stays a pure rotation.
		if (WALK_PARENTS[n] >= 0) {
			Mat34 const & parent = m[WALK_PARENTS[n]];
			Vec const want = At(parent, r.P[n][0], r.P[n][1], r.P[n][2]);
			Vec have = At(m[n], 0, 0, 0);
			if (n == TN_TURRET) {
				// Set back along its own heading (GaitStyleDesc::HullBack).
				have = At(m[n], back, 0, 0);
			}
			// Only the torso may leave it, straight up from the waist (GaitStyleDesc::Ride and Give, TITAN_GUN_TAIL, scaled by at most 8).
			float rise = 0.0f;
			if (n == TN_TURRET) {
				rise = (have.X - want.X) * parent.M[2] + (have.Y - want.Y) * parent.M[6] + (have.Z - want.Z) * parent.M[10];
				if (rise < -2.0e-3f || rise > 8.0f * (GAITS[GAIT_HEAVY].Ride + GAITS[GAIT_HEAVY].Give + TITAN_GUN_TAIL * TITAN_TAIL_PITCH) + 2.0e-3f) {
					return false;
				}
			}
			if (Dist(have, { want.X + rise * parent.M[2], want.Y + rise * parent.M[6], want.Z + rise * parent.M[10] }) > 2.0e-3f) {
				return false;
			}
		}
		for (int a = 0; a < 3; ++a) {
			for (int b = 0; b < 3; ++b) {
				float const dot = m[n].M[a * 4] * m[n].M[b * 4] + m[n].M[a * 4 + 1] * m[n].M[b * 4 + 1] + m[n].M[a * 4 + 2] * m[n].M[b * 4 + 2];
				if (std::fabs(dot - (a == b ? 1.0f : 0.0f)) > 1.0e-3f) {
					return false;
				}
			}
		}
	}
	return true;
}

// The knee is ahead of the line from hip to ankle.
bool Knees_Forward(Mat34 const m[TN_COUNT])
{
	for (int side = 0; side < 2; ++side) {
		Vec const hip = At(m[side ? TN_THIGH_R : TN_THIGH_L], 0, 0, 0);
		Vec const knee = At(m[side ? TN_SHIN_R : TN_SHIN_L], 0, 0, 0);
		Vec const ankle = At(m[side ? TN_FOOT_R : TN_FOOT_L], 0, 0, 0);
		float const cross = (knee.X - hip.X) * (hip.Z - ankle.Z) - (hip.Z - knee.Z) * (ankle.X - hip.X);
		if (cross <= 0.0f) {
			return false;
		}
	}
	return true;
}

void Test_Gait_Contact(Rig const & r, int style, float stride)
{
	GaitStyleDesc const & g = Gait_Style(style);
	float const depth = Sole_Depth(r);
	float slip = 0.0f, height = 0.0f, lowest = 1.0e9f, highest = 0.0f, move = 0.0f, turn = 0.0f;
	float body_low = 1.0e9f, body_high = -1.0e9f;
	bool bones = true, knees = true;

	TitanPoseInput in;
	in.WalkWeight = 1.0f;
	in.GaitStyle = style;
	in.StridePx = stride;

	Mat34 prev[TN_COUNT];
	Vec first[2][2];
	bool seen[2][2] = {};
	for (int i = -1; i <= WALK_STEPS; ++i) {
		in.WalkPhase = float(i) / float(WALK_STEPS);
		Mat34 m[TN_COUNT];
		Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, m);
		bones = bones && Bones_Hold(r, m, style);
		knees = knees && Knees_Forward(m);
		body_low = std::min(body_low, m[TN_PELVIS].M[11]);
		body_high = std::max(body_high, m[TN_PELVIS].M[11]);
		if (i >= 0) {
			for (int n = 0; n < TN_COUNT; ++n) {
				move = std::max(move, Dist(At(prev[n], 0, 0, 0), At(m[n], 0, 0, 0)));
				for (int k : { 0, 1, 2, 4, 5, 6, 8, 9, 10 }) {
					turn = std::max(turn, std::fabs(prev[n].M[k] - m[n].M[k]));
				}
			}
		}
		std::copy(m, m + TN_COUNT, prev);

		for (int side = 0; side < 2; ++side) {
			Mat34 const & foot = m[side ? TN_FOOT_R : TN_FOOT_L];
			Vec const corner[2] = { At(foot, r.Toe, 0, -depth), At(foot, -r.Heel, 0, -depth) };
			lowest = std::min({ lowest, corner[0].Z, corner[1].Z });
			highest = std::max(highest, std::min(corner[0].Z, corner[1].Z));
		}
	}

	// One whole stance per foot, the body moving on by StridePx per cycle.
	for (int side = 0; side < 2; ++side) {
		for (int i = 0; i <= 100; ++i) {
			float const walked = 0.5f * float(side) + g.Duty * 0.9999f * float(i) / 100.0f;
			in.WalkPhase = walked;
			Mat34 m[TN_COUNT];
			Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, m);
			Mat34 const & foot = m[side ? TN_FOOT_R : TN_FOOT_L];
			// A style that rolls off its foot keeps only the toe down once the heel has started to rise; one that lands on its heel
			// has only the heel down until the toe has come down too.
			float const stance = walked - 0.5f * float(side);
			bool const rolling = g.Push > 0.0f && stance > g.PushStart;
			bool const landing = g.Slap > 0.0f && stance < SLAP_TIME;
			for (int c = landing ? 1 : 0; c < (rolling ? 1 : 2); ++c) {
				Vec p = At(foot, c ? -Heel_Edge(r) : Toe_Edge(r), 0, -depth);
				p.X += stride * walked;
				if (!seen[side][c]) {
					seen[side][c] = true;
					first[side][c] = p;
				}
				slip = std::max(slip, std::hypot(p.X - first[side][c].X, p.Y - first[side][c].Y));
				height = std::max(height, std::fabs(p.Z));
			}
		}
	}

	std::printf("%-6s %-8s stride %4.1f: slip %.4f, stance height %.4f, lowest %.4f, sole lift %.2f, body %.2f..%.2f, step %.3f, turn %.3f\n",
		r.Name, g.Name, stride, slip, height, lowest, highest, body_low, body_high, move, turn);
	Check(slip < 0.05f, "planted sole does not slip");
	Check(height < 0.02f, "planted sole stays on the ground");
	Check(lowest > -0.02f, "no foot goes below the ground");
	Check(highest > 0.8f, "the swinging foot clears the ground");
	Check(bones, "bones keep their length and joints");
	Check(knees, "knees bend forward");
	// A swinging foot has to cover up to three times the ground speed, a long toe lifts the ankle quickly, and a short thigh turns further for both.
	Check(move < 0.35f + 0.01f * stride && turn < 0.0025f * std::max(stride, 40.0f), "neighbouring phases are continuous, the wrap included");
}

void Test_Gait_Styles(void)
{
	Check(Gait_Style(-1).Name == GAITS[0].Name && Gait_Style(99).Name == GAITS[0].Name, "unknown style falls back to Classic");
	for (Rig const & r : RIGS) {
		for (int style = 0; style < GAIT_TITAN_COUNT; ++style) {
			Check(GAITS[style].Duty > 0.5f && GAITS[style].Duty < 1.0f, "a foot is always planted");
			for (float stride : { 0.0f, 12.0f, 20.0f, 30.0f }) {
				Test_Gait_Contact(r, style, std::min(stride, Titan_Stride_Limit(r.P, style)));
			}
		}
	}

	// At the stride limit every style still plants its feet exactly; a longer stride is what gets shortened.
	for (Rig const & r : RIGS) {
		for (int style = 0; style < GAIT_TITAN_COUNT; ++style) {
			Test_Gait_Contact(r, style, Titan_Stride_Limit(r.P, style));
		}
	}

	// Phase 0 is sprite frame 0: left foot at its furthest forward, right foot well behind.
	for (int style = 0; style < GAIT_TITAN_COUNT; ++style) {
		TitanPoseInput in;
		in.WalkWeight = 1.0f;
		in.GaitStyle = style;
		Mat34 m[TN_COUNT];
		Evaluate_Titan_Nodes(RIGS[0].P, WALK_PARENTS, in, m);
		float const left = m[TN_FOOT_L].M[3];
		Check(left - m[TN_FOOT_R].M[3] > 7.0f, "left foot leads at phase 0");
		in.WalkPhase = 0.5f;
		Evaluate_Titan_Nodes(RIGS[0].P, WALK_PARENTS, in, m);
		Check(m[TN_FOOT_R].M[3] - m[TN_FOOT_L].M[3] > 7.0f, "right foot leads at phase 0.5");
	}

	/*
	 * Left foot of the 1999 walk seen from the side (facing 6), pixels behind its position in
	 * frame 0, frames 0-8 while it is on the ground.
	 */
	float const sprite_stride = 21.5f;	// Those frames move back 1.43 pixels each.
	float const sprite_back[9] = { 0, 1, 3, 5, 6, 8, 10, 11, 11 };
	float x0 = 0.0f;
	for (int f = 0; f < 9; ++f) {
		TitanPoseInput in;
		in.WalkWeight = 1.0f;
		in.StridePx = sprite_stride;
		in.WalkPhase = float(f) / 15.0f;
		Mat34 m[TN_COUNT];
		Evaluate_Titan_Nodes(RIGS[0].P, WALK_PARENTS, in, m);
		if (f == 0) {
			x0 = m[TN_FOOT_L].M[3];
		}
		Check(std::fabs((x0 - m[TN_FOOT_L].M[3]) - sprite_back[f]) < 1.5f, "Classic follows the sprite's left foot");
	}
}

void Test_Gait_Placement(void)
{
	Rig const & r = RIGS[0];
	float const depth = Sole_Depth(r);

	// Standing is the model's own pose whatever the style and phase.
	for (int style = 0; style < GAIT_TITAN_COUNT; ++style) {
		TitanPoseInput in;
		in.GaitStyle = style;
		in.WalkPhase = 0.37f;
		Mat34 m[TN_COUNT];
		Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, m);
		for (int n = 0; n < TN_COUNT; ++n) {
			for (int k : { 0, 5, 10 }) {
				Check(std::fabs(m[n].M[k] - 1.0f) < 1.0e-4f, "standing pose is unrotated");
			}
		}
	}

	// The whole gait follows yaw, slope and lift as one body; the torso and gun inputs still act.
	TitanPoseInput flat;
	flat.WalkWeight = 1.0f;
	flat.WalkPhase = 0.21f;
	flat.GaitStyle = GAIT_HEAVY;
	TitanPoseInput tilted = flat;
	tilted.BodyYawRad = 1.1f;
	tilted.BodyPitchRad = 0.3f;
	tilted.BodyRollRad = -0.2f;
	tilted.IdleLiftPx = 2.0f;
	Mat34 a[TN_COUNT], b[TN_COUNT];
	Evaluate_Titan_Nodes(r.P, WALK_PARENTS, flat, a);
	Evaluate_Titan_Nodes(r.P, WALK_PARENTS, tilted, b);
	Mat34 root = Multiply(Mat34::Translation(0, 0, 2.0f), Mat34::RotZ(1.1f));
	root = Multiply(root, Multiply(Mat34::RotY(-0.3f), Mat34::RotX(-0.2f)));
	for (int n = 0; n <= TN_TURRET; ++n) {		// The gun's mount levels itself (Test_Steady_Gun).
		Mat34 const want = Multiply(root, a[n]);
		for (int k = 0; k < 12; ++k) {
			Check(std::fabs(want.M[k] - b[n].M[k]) < 2.0e-3f, "yaw, slope and lift carry the whole walk");
		}
	}
	TitanPoseInput aim = flat;
	aim.TurretRelRad = 0.7f;
	aim.BarrelPitchRad = 0.25f;
	Evaluate_Titan_Nodes(r.P, WALK_PARENTS, aim, b);
	Check(b[TN_BARREL].M[8] > a[TN_BARREL].M[8] + 0.15f, "barrel pitch raises the muzzle while walking");
	Check(b[TN_TURRET].M[4] > a[TN_TURRET].M[4] + 0.5f, "turret turns while walking");

	// Blending in and out of the walk, any stride: finite, jointed, nothing below ground.
	for (Rig const & rig : RIGS) {
		float const d = Sole_Depth(rig);
		for (int style = 0; style < GAIT_TITAN_COUNT; ++style) {
			for (int stride = 0; stride <= 40; stride += 5) {
				for (int wi = 0; wi <= 10; ++wi) {
					bool ok = true;
					float lowest = 1.0e9f;
					for (int i = 0; i < 60; ++i) {
						TitanPoseInput in;
						in.GaitStyle = style;
						in.StridePx = float(stride);
						in.WalkWeight = float(wi) / 10.0f;
						in.WalkPhase = float(i) / 60.0f;
						Mat34 m[TN_COUNT];
						Evaluate_Titan_Nodes(rig.P, WALK_PARENTS, in, m);
						ok = ok && Bones_Hold(rig, m, style) && Knees_Forward(m);
						for (int foot : { int(TN_FOOT_L), int(TN_FOOT_R) }) {
							lowest = std::min({ lowest, At(m[foot], rig.Toe, 0, -d).Z, At(m[foot], -rig.Heel, 0, -d).Z });
						}
					}
					Check(ok, "walk blend is finite, jointed and knee-forward");
					Check(lowest > -0.02f, "walk blend keeps the feet above ground");
				}
			}
		}
	}

	// Nonsense pivots and inputs must still give finite, jointed poses.
	unsigned seed = 12345u;
	auto rnd = [&seed](float range) {
		seed = seed * 1103515245u + 12345u;
		return (float((seed >> 16) & 0x7fffu) / 16383.5f - 1.0f) * range;
	};
	bool ok = true;
	for (int i = 0; i < 20000; ++i) {
		Rig odd = r;
		for (auto & p : odd.P) {
			for (float & v : p) {
				v = (i % 5 == 0) ? 0.0f : v + rnd(i % 3 == 0 ? 20.0f : 3.0f);
			}
		}
		TitanPoseInput in;
		in.GaitStyle = i % 6 - 1;	// The unknown style and the Titan's five.
		in.StridePx = 20.0f + rnd(25.0f);
		in.WalkWeight = 0.5f + rnd(0.7f);
		in.WalkPhase = rnd(100.0f);
		Mat34 m[TN_COUNT];
		Evaluate_Titan_Nodes(odd.P, WALK_PARENTS, in, m);
		ok = ok && Bones_Hold(odd, m, in.GaitStyle);
	}
	TitanPoseInput bad;
	bad.WalkPhase = NAN;
	bad.StridePx = INFINITY;
	bad.WalkWeight = NAN;
	Evaluate_Titan_Nodes(r.P, WALK_PARENTS, bad, b);
	ok = ok && Bones_Hold(r, b);
	Check(ok, "odd pivots and inputs give finite, jointed poses");
	Check(depth > 0.0f, "ankle sits above the sole");
}

struct Range
{
	float Low = 1.0e9f;
	float High = -1.0e9f;

	void Add(float v)
	{
		Low = std::min(Low, v);
		High = std::max(High, v);
	}
	float Travel(void) const { return High - Low; }
};

// Rotation as Evaluate_Titan_Nodes builds it: RotY(pitch) * RotX(roll) * RotZ(yaw), degrees.
Vec Attitude(Mat34 const & m)
{
	float const deg = 180.0f / PI_F;
	return { std::atan2(m.M[2], m.M[10]) * deg, std::asin(std::clamp(-m.M[6], -1.0f, 1.0f)) * deg, std::atan2(m.M[4], m.M[5]) * deg };
}

float Knee_Bend(Mat34 const m[TN_COUNT], int thigh, int shin)
{
	Mat34 const bend = Multiply(Rotation_Inverse(m[thigh]), m[shin]);
	return std::atan2(bend.M[2], bend.M[0]) * 180.0f / PI_F;
}

/*
 * How much body the Heavy walk shows on the model's own joints (29.5 units tall). The film's Titan (MECHATAK, film/MOTION.md) falls
 * and rises 2.8 units, lowest when the rear heel lifts and highest at the strike, dips its nose 4 to 5 degrees and carries hips
 * and turret as one block; Heavy goes a little over all of that, and well over the film's sway and roll.
 */
void Test_Heavy_Body(void)
{
	Rig const & r = FINAL_RIG;
	TitanPoseInput in;
	in.WalkWeight = 1.0f;
	in.GaitStyle = GAIT_HEAVY;
	in.StridePx = Titan_Stride_Limit(r.P, GAIT_HEAVY);

	Range give, up, side, surge, pitch, roll, yaw, torso_up, torso_pitch, torso_roll, torso_yaw, gun_nod, top_side;
	float low_at = 0.0f, high_at = 0.0f, left_at = 0.0f, tip_at = 0.0f, torso_tip_at = 0.0f;
	float knee_jerk = 0.0f, body_jerk = 0.0f, mirror = 0.0f, hip_turn = 0.0f, strut_low = 1.0e9f;
	std::vector<Vec> path;
	std::vector<float> knee;
	for (int i = 0; i < WALK_STEPS; ++i) {
		in.WalkPhase = float(i) / float(WALK_STEPS);
		Mat34 m[TN_COUNT];
		Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, m);
		Vec const hips = At(m[TN_PELVIS], 0, 0, 0);
		Vec const p = Attitude(m[TN_PELVIS]);
		Vec const t = Attitude(m[TN_TURRET]);
		if (i < WALK_STEPS / 2) {
			low_at = hips.Z < up.Low ? in.WalkPhase : low_at;
			high_at = hips.Z > up.High ? in.WalkPhase : high_at;
		}
		// The side to which the top tips is the negative roll.
		tip_at = p.Y < roll.Low ? in.WalkPhase : tip_at;
		torso_tip_at = t.Y < torso_roll.Low ? in.WalkPhase : torso_tip_at;
		left_at = hips.Y > side.High ? in.WalkPhase : left_at;
		up.Add(hips.Z);
		side.Add(hips.Y);
		surge.Add(hips.X);
		pitch.Add(p.X);
		roll.Add(p.Y);
		yaw.Add(p.Z);
		torso_up.Add(At(m[TN_TURRET], 0, 0, 0).Z);
		give.Add(Dist(At(m[TN_PELVIS], r.P[TN_TURRET][0], r.P[TN_TURRET][1], r.P[TN_TURRET][2]), At(m[TN_TURRET], 0, 0, 0)));
		torso_pitch.Add(t.X);
		torso_roll.Add(t.Y);
		torso_yaw.Add(t.Z);
		gun_nod.Add(Attitude(m[TN_CRADLE]).X - t.X);
		top_side.Add(At(m[TN_TURRET], -6, 2, 17.4f).Y);
		path.push_back(hips);
		knee.push_back(Knee_Bend(m, TN_THIGH_L, TN_SHIN_L));
		hip_turn = std::max(hip_turn, -Attitude(Multiply(Rotation_Inverse(m[TN_PELVIS]), m[TN_THIGH_L])).X);
		strut_low = std::min(strut_low, At(m[TN_SHIN_L], -4.9f, 0, -9.2f).Z);	// Lower end of the strut, from the knee joint.

		// Half a cycle on, the other side does the same.
		in.WalkPhase += 0.5f;
		Mat34 half[TN_COUNT];
		Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, half);
		Vec const other = At(half[TN_PELVIS], 0, 0, 0);
		mirror = std::max({ mirror, std::fabs(other.Y + hips.Y), std::fabs(other.Z - hips.Z), std::fabs(Attitude(half[TN_TURRET]).Y + t.Y) });
	}
	for (int i = 0; i < WALK_STEPS; ++i) {
		int const b = (i + 1) % WALK_STEPS;
		int const c = (i + 2) % WALK_STEPS;
		knee_jerk = std::max(knee_jerk, std::fabs(knee[i] - 2.0f * knee[b] + knee[c]));
		body_jerk = std::max(body_jerk, std::fabs(path[i].Z - 2.0f * path[b].Z + path[c].Z));
	}
	std::printf("Heavy body: up %.2f, side %.2f, fore-aft %.2f units; pitch %.1f, roll %.1f, yaw %.1f deg; torso up %.2f, pitch %.1f, roll %.1f, yaw %.1f deg; "
		"top side %.2f units; gun nod %.1f deg; low %.3f, high %.3f, left %.3f, tip %.3f, torso tip %.3f; second differences knee %.2f deg, body %.3f; thigh raised %.1f deg from the hips\n",
		up.Travel(), side.Travel(), surge.Travel(), pitch.Travel(), roll.Travel(), yaw.Travel(), torso_up.Travel(), torso_pitch.Travel(), torso_roll.Travel(),
		torso_yaw.Travel(), top_side.Travel(), gun_nod.Travel(), low_at, high_at, left_at, tip_at, torso_tip_at, knee_jerk, body_jerk, hip_turn);
	Check(up.Travel() > 3.1f && up.Travel() < 3.9f, "Heavy body travels up and down as intended");
	Check(side.Travel() > 4.0f && side.Travel() < 6.4f, "Heavy body shifts sideways as intended");
	Check(roll.Travel() > 7.5f && roll.Travel() < 9.5f, "Heavy hips roll as intended");
	Check(yaw.Travel() > 8.0f && yaw.Travel() < 16.0f, "Heavy hips turn as intended");
	Check(hip_turn < 37.0f, "the raised thigh stays clear of the waist bowl and the lamp pods");
	Check(strut_low > 0.1f, "the strut behind the shin stays above the ground");
	Check(pitch.Travel() > 4.5f && pitch.Travel() < 6.5f, "Heavy body dips its nose");
	Check(torso_up.Travel() > 3.3f && torso_up.Travel() < 4.6f, "the turret falls and rises with the hips");
	Check(torso_pitch.Travel() > 4.0f && torso_pitch.Travel() < 6.5f, "the turret dips with the hips");
	Check(torso_roll.Travel() > 0.5f * roll.Travel() && torso_roll.Travel() < roll.Travel(), "the torso rolls with the hips, hardly damped");
	Check(torso_yaw.Travel() < 0.35f * yaw.Travel(), "the gun is spared most of the hip turn");
	float const ride = GAITS[GAIT_HEAVY].Ride * Titan_Leg_Scale(r.P, GAIT_LEG_PX);
	Check(std::fabs(give.Low - ride) < 0.01f && give.Travel() > 0.3f && give.Travel() < 0.8f, "the walking torso is carried above the waist and gives a little");
	{
		// A raised gun's rear end comes down, so the torso goes up by as much walking and by a part of it standing.
		TitanPoseInput aim = in;
		aim.BarrelPitchRad = 0.2f;
		for (float w : { 0.0f, 1.0f }) {
			in.WalkWeight = aim.WalkWeight = w;
			Mat34 level[TN_COUNT], raised[TN_COUNT];
			Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, level);
			Evaluate_Titan_Nodes(r.P, WALK_PARENTS, aim, raised);
			float const more = Dist(At(raised[TN_TURRET], 0, 0, 0), At(level[TN_TURRET], 0, 0, 0));
			Check(std::fabs(more - (w > 0.0f ? 1.0f : TITAN_TAIL_STAND) * TITAN_GUN_TAIL * Titan_Leg_Scale(r.P, TITAN_LEG_PX) * std::sin(0.2f)) < 2.0e-3f, "the torso makes room for a raised gun");
		}
	}
	Check(std::fabs(gun_nod.Travel() - torso_pitch.Travel()) < 0.2f, "the gun's mount moves against the hull as far as the hull dips");
	Check(low_at > 0.21f && low_at < 0.27f && high_at > 0.45f && high_at < 0.5f, "Heavy falls and rises when the film does");
	Check(left_at > 0.25f && left_at < 0.41f, "Heavy is furthest left over the left foot");
	Check(torso_tip_at > tip_at + 0.01f && torso_tip_at < tip_at + 0.08f, "the torso follows late");
	Check(knee_jerk < 2.0f && body_jerk < 0.03f, "no knee snap, no jolt of the body");
	Check(mirror < 2.0e-3f, "both steps are alike");

	// The gun stays on its line against the body that carries it, wherever the turret points.
	float worst = 0.0f;
	for (int a = 0; a < 16; ++a) {
		in.TurretRelRad = 2.0f * PI_F * float(a) / 16.0f;
		Range x, y, z;
		for (int i = 0; i < WALK_STEPS; ++i) {
			in.WalkPhase = float(i) / float(WALK_STEPS);
			Mat34 m[TN_COUNT];
			Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, m);
			Vec const muzzle = At(m[TN_BARREL], MUZZLE_X, 0, 0);
			Vec const mount = At(m[TN_TURRET], 0, 0, 0);
			x.Add(muzzle.X - mount.X);
			y.Add(muzzle.Y - mount.Y);
			z.Add(muzzle.Z - mount.Z);
		}
		worst = std::max({ worst, 0.5f * x.Travel(), 0.5f * y.Travel(), 0.5f * z.Travel() });
	}
	std::printf("Heavy muzzle wanders %.2f units either way against the turret mount\n", worst);
	Check(worst < 1.0f, "the gun wanders no more than about a unit from its line");

	// Coming in and out of the walk, a planted foot still rests on the ground: no leg is asked for more than its reach.
	float off_ground = 0.0f;
	in.TurretRelRad = 0.0f;
	for (int wi = 0; wi <= 20; ++wi) {
		in.WalkWeight = float(wi) / 20.0f;
		for (int i = 0; i < 100; ++i) {
			in.WalkPhase = SLAP_TIME + 0.999f * (Gait_Style(GAIT_HEAVY).Duty - SLAP_TIME) * float(i) / 99.0f;
			Mat34 m[TN_COUNT];
			Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, m);
			off_ground = std::max(off_ground, std::fabs(At(m[TN_FOOT_L], Toe_Edge(r), 0, -Sole_Depth(r)).Z));
		}
	}
	std::printf("Heavy planted foot off the ground while blending: %.3f\n", off_ground);
	Check(off_ground < 0.05f, "a planted foot stays down while the walk comes in and goes out");

	// Stalker and March carry none of this; Classic has its own body movement tested separately.
	for (int style : { int(GAIT_STALKER), int(GAIT_MARCH) }) {
		GaitStyleDesc const & g = GAITS[style];
		Check(g.Drop == 0.0f && g.RollLead == 0.0f && g.Dip == 0.0f && g.Carry == 0.0f && g.Lag == 0.0f && g.Give == 0.0f && g.Steady == 0.0f && g.Zig == 0.0f && g.Slap == 0.0f,
			"Stalker and March do not move the torso on their own");
	}
}

// Elevation, heading and roll of a node in the world, degrees.
Vec World_Aim(Mat34 const & m)
{
	float const deg = 180.0f / PI_F;
	return { std::atan2(m.M[8], std::hypot(m.M[0], m.M[4])) * deg, std::atan2(m.M[4], m.M[0]) * deg, std::atan2(m.M[9], m.M[10]) * deg };
}

void Test_Classic_Body_And_Arm(void)
{
	Rig const & r = FINAL_RIG;
	struct Measure
	{
		float Vert, Sway, Roll, Pitch, Twist, TurYaw, GunPitch, GunRoll, LowAt;
	};
	auto const measure = [&](int style) {
		TitanPoseInput in;
		in.WalkWeight = 1.0f;
		in.GaitStyle = style;
		in.StridePx = Titan_Stride_Limit(r.P, style);
		Range up, side, roll, pitch, twist, tur_yaw, gun_pitch, gun_roll;
		float low_at = 0.0f;
		for (int i = 0; i < WALK_STEPS; ++i) {
			in.WalkPhase = float(i) / float(WALK_STEPS);
			Mat34 m[TN_COUNT];
			Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, m);
			Vec const tur = At(m[TN_TURRET], 0, 0, 0);
			Vec const p = Attitude(m[TN_PELVIS]);
			Vec const t = Attitude(m[TN_TURRET]);
			Vec const g = World_Aim(m[TN_BARREL]);
			if (i < WALK_STEPS / 2 && tur.Z < up.Low) {
				low_at = in.WalkPhase;
			}
			up.Add(tur.Z);
			side.Add(At(m[TN_PELVIS], 0, 0, 0).Y);
			roll.Add(t.Y);
			pitch.Add(t.X);
			twist.Add(p.Z);
			tur_yaw.Add(t.Z);
			gun_pitch.Add(g.X);
			gun_roll.Add(g.Z);
		}
		return Measure{ up.Travel(), side.Travel(), roll.Travel(), pitch.Travel(), twist.Travel(), tur_yaw.Travel(), gun_pitch.Travel(), gun_roll.Travel(), low_at };
	};

	Measure const c = measure(GAIT_CLASSIC);
	Measure const h = measure(GAIT_HEAVY);
	std::printf("Classic: up %.2f, side %.2f, roll %.2f deg, pitch %.2f deg, twist %.2f deg, gun pitch %.2f / roll %.2f deg, low %.3f\n",
		c.Vert, c.Sway, c.Roll, c.Pitch, c.Twist, c.GunPitch, c.GunRoll, c.LowAt);

	GaitStyleDesc const & cg = GAITS[GAIT_CLASSIC];
	Check(GAIT_TITAN_COUNT == 5 && cg.Duty == 0.58f && cg.Lift == 1.8f && cg.Stride == 21.5f && cg.Push == 0.0f,
		"Classic keeps the original legs, step rate and stride with five Titan gaits");
	Check(c.Vert > 1.2f && c.Vert < 0.65f * h.Vert, "Classic vertical drop is alive and below Heavy");
	Check(c.Sway > 0.8f && c.Sway < 0.40f * h.Sway, "Classic lateral sway is alive and below Heavy");
	Check(c.Roll > 2.5f && c.Roll < 0.65f * h.Roll, "Classic hull roll is alive and below Heavy");
	Check(c.Pitch > 2.0f && c.Pitch < 0.70f * h.Pitch, "Classic hull pitch is alive and below Heavy");
	Check(c.Twist > 5.5f && c.Twist < 0.80f * h.Twist, "Classic hip twist is alive and below Heavy");
	Check(c.TurYaw < 0.25f * c.Twist, "turret cancels most hip twist");
	Check(c.LowAt > 0.08f && c.LowAt < 0.22f, "hull settles lowest shortly after footstrike");
	Check(c.GunPitch < 0.30f * c.Pitch && c.GunRoll < 0.30f * c.Roll, "Classic gun holds aim noticeably steadier than hull");

	// Split_Titan_Arm moves right-side arm components into TN_ARM and steadies arm and cannon cradle together.
	float pivots[TN_ARM_COUNT][3] = {};
	int parents[TN_ARM_COUNT] = {};
	for (int n = 0; n < TN_COUNT; ++n) {
		std::copy(r.P[n], r.P[n] + 3, pivots[n]);
		parents[n] = WALK_PARENTS[n];
	}
	std::vector<GpuMeshFormat::Vertex> verts;
	std::vector<uint32_t> indices;
	auto const add_tri = [&](float x0, float y0, float z0, float x1, float y1, float z1, float x2, float y2, float z2, uint32_t node) {
		uint32_t const base = uint32_t(verts.size());
		verts.push_back({ { x0, y0, z0 }, { 0, 0, 1 }, { 0, 0 }, node });
		verts.push_back({ { x1, y1, z1 }, { 0, 0, 1 }, { 1, 0 }, node });
		verts.push_back({ { x2, y2, z2 }, { 0, 0, 1 }, { 0, 1 }, node });
		indices.insert(indices.end(), { base, base + 1u, base + 2u });
	};
	add_tri(0.0f, -3.0f, 2.0f, 4.0f, 3.0f, 2.0f, 2.0f, 0.0f, 6.0f, uint32_t(TN_TURRET));
	add_tri(0.0f, -7.5f, 8.0f, 2.0f, -7.0f, 8.0f, 1.0f, -7.2f, 9.0f, uint32_t(TN_TURRET));
	add_tri(4.0f, -6.0f, 2.0f, 8.0f, -9.5f, 2.0f, 6.0f, -7.5f, 4.0f, uint32_t(TN_TURRET));
	int node_count = TN_COUNT;
	Check(Split_Titan_Arm(pivots, parents, node_count, verts.data(), verts.size(), indices.data(), indices.size()), "Split_Titan_Arm detects arm shell");
	Check(node_count == TN_ARM_COUNT && parents[TN_ARM] == TN_TURRET, "Split_Titan_Arm adds TN_ARM under turret");
	Check(verts[0].NodeIdx == uint32_t(TN_TURRET) && verts[3].NodeIdx == uint32_t(TN_TURRET) && verts[6].NodeIdx == uint32_t(TN_ARM),
		"only right-side arm shell moves to TN_ARM");

	float max_arm_gun_sep = 0.0f;
	float max_arm_pitch = 0.0f, max_hull_pitch = 0.0f;
	for (int i = 0; i < 60; ++i) {
		TitanPoseInput in;
		in.GaitStyle = GAIT_CLASSIC;
		in.WalkWeight = 1.0f;
		in.WalkPhase = float(i) / 60.0f;
		in.StridePx = Titan_Stride_Limit(r.P, GAIT_CLASSIC);
		in.TurretRelRad = 0.4f;
		in.BarrelPitchRad = 0.25f;
		Mat34 w[TN_ARM_COUNT];
		Evaluate_Rig_Nodes(RIG_TITAN, pivots, parents, in, w, node_count);
		Mat34 const rel = Multiply(Rotation_Inverse(w[TN_ARM]), w[TN_CRADLE]);
		Mat34 const want = Mat34::RotY(-in.BarrelPitchRad);
		for (int row = 0; row < 3; ++row) {
			for (int col = 0; col < 3; ++col) {
				max_arm_gun_sep = std::max(max_arm_gun_sep, std::fabs(rel.M[row * 4 + col] - want.M[row * 4 + col]));
			}
		}
		max_arm_pitch = std::max(max_arm_pitch, std::fabs(World_Aim(w[TN_ARM]).X));
		max_hull_pitch = std::max(max_hull_pitch, std::fabs(World_Aim(w[TN_TURRET]).X));
		Check(std::fabs(World_Aim(w[TN_BARREL]).X - in.BarrelPitchRad * 180.0f / PI_F) < 0.6f, "barrel keeps commanded pitch on steadied arm");
	}
	Check(max_arm_gun_sep < 1.0e-4f, "support arm and cannon cradle steady as one rigid unit");
	Check(max_arm_pitch < 0.30f * max_hull_pitch, "support arm is noticeably steadier than the hull");

	float d0 = 1.0f, p0 = 1.0f, r0 = 1.0f, dp = 0.0f, pp = 0.0f, rp = 0.0f, de = 1.0f, pe = 1.0f, re = 1.0f;
	Stop_Settle_Curve(0.0, d0, p0, r0);
	Stop_Settle_Curve(75.0, dp, pp, rp);
	Stop_Settle_Curve(STOP_SETTLE_MS, de, pe, re);
	Check(d0 == 0.0f && p0 == 0.0f && r0 == 0.0f, "stop settle begins continuously at zero");
	Check(dp > 0.9f && pp > 0.9f && rp > 0.4f, "stop settle dips crisply right after footplant");
	Check(de == 0.0f && pe == 0.0f && re == 0.0f, "stop settle ends at exact zero");
}

float Off(float a, float b)
{
	return std::fabs(std::remainder(a - b, 360.0f));
}

/*
 * The gun holds its aim in the world, whatever the body under it does: walking at any weight, turning, tilted by an idle move,
 * with the turret at any angle. Only its mount turns, about its own pivot (Bones_Hold), and it gives way softly past its range.
 */
void Test_Steady_Gun(void)
{
	Rig const & r = FINAL_RIG;
	float const deg = 180.0f / PI_F;
	float pitch = 0.0f, roll = 0.0f, yaw = 0.0f, hull = 0.0f, late = 0.0f;
	bool held = true;
	for (int a = 0; a < 16; ++a) {
		for (float up : { 0.0f, 0.3f }) {
			for (float weight : { 0.4f, 1.0f }) {
				Mat34 before[TN_COUNT];
				for (int i = 0; i <= WALK_STEPS; ++i) {
					TitanPoseInput in;
					in.GaitStyle = GAIT_HEAVY;
					in.WalkWeight = weight;
					in.WalkPhase = float(i) / float(WALK_STEPS);
					in.StridePx = Titan_Stride_Limit(r.P, GAIT_HEAVY);
					in.BodyYawRad = 0.4f + 0.7f * in.WalkPhase;
					in.TurretRelRad = 2.0f * PI_F * float(a) / 16.0f;
					in.BarrelPitchRad = up;
					Mat34 m[TN_COUNT];
					Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, m);
					held = held && Bones_Hold(r, m);
					Vec const gun = World_Aim(m[TN_BARREL]);
					pitch = std::max(pitch, Off(gun.X, up * deg));
					yaw = std::max(yaw, Off(gun.Y, (in.BodyYawRad + in.TurretRelRad) * deg));
					roll = std::max(roll, Off(gun.Z, 0.0f));
					hull = std::max(hull, Off(World_Aim(m[TN_TURRET]).X, 0.0f));
					if (i > 0) {
						late = std::max(late, Off(gun.X, World_Aim(before[TN_BARREL]).X));
					}
					std::copy(m, m + TN_COUNT, before);
				}
			}
		}
	}
	std::printf("Steady gun: off its aim by at most %.2f deg up or down, %.2f sideways, %.2f in roll, with the hull tipping %.1f; %.3f deg between pictures\n",
		pitch, yaw, roll, hull, late);
	Check(held, "the steadied gun stays on its pivot");
	Check(hull > 2.0f, "the hull under the gun does move");
	Check(pitch < 0.5f && yaw < 0.2f && roll < 0.5f, "the gun holds its aim in the world");
	Check(pitch > 0.05f, "the mount answers a moment late");
	Check(late < 0.05f, "the mount corrects smoothly");

	// Standing on an idle tilt it levels itself exactly while the tilt is small, and never turns past its range.
	for (float tilt = -0.6f; tilt < 0.601f; tilt += 0.05f) {
		TitanPoseInput in;
		in.GaitStyle = GAIT_HEAVY;
		in.BodyPitchRad = tilt;
		in.BodyRollRad = -0.5f * tilt;
		Mat34 m[TN_COUNT];
		Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, m);
		Mat34 const mount = Multiply(Rotation_Inverse(m[TN_TURRET]), m[TN_CRADLE]);
		Check(Bones_Hold(r, m), "the tilted gun stays on its pivot");
		Check(std::fabs(std::atan2(-mount.M[8], mount.M[0])) < MOUNT_PITCH.Most + 1.0e-4f && std::fabs(std::atan2(-mount.M[6], mount.M[5])) < MOUNT_ROLL.Most + 1.0e-4f
			&& std::fabs(std::asin(mount.M[4])) < MOUNT_YAW.Most + 1.0e-4f, "the mount stays inside its range");
		if (std::fabs(tilt) < 0.06f) {
			Check(std::fabs(World_Aim(m[TN_BARREL]).X) < 0.01f, "the gun is level on a small tilt");
		}
	}
	float last = 0.0f;
	for (float v = 0.001f; v < 1.0f; v += 0.001f) {
		float const now = Soft_Limit(v, MOUNT_PITCH);
		Check(now >= last && now - last < 0.00101f && Soft_Limit(-v, MOUNT_PITCH) == -now, "the mount's limit is smooth and even");
		last = now;
	}
}

// A shot: the barrel slides, the hull tips and goes back, the gun goes along with part of it, hips and legs stand still.
void Test_Shot(void)
{
	Rig const & r = FINAL_RIG;
	TitanPoseInput in;
	in.GaitStyle = GAIT_HEAVY;
	Mat34 rest[TN_COUNT], shot[TN_COUNT];
	Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, rest);
	in.Kick = 1.0f;
	Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, shot);
	for (int n = 0; n < TN_TURRET; ++n) {
		for (int k = 0; k < 12; ++k) {
			Check(rest[n].M[k] == shot[n].M[k], "hips and legs do not feel the shot");
		}
	}
	float const hull = World_Aim(shot[TN_TURRET]).X;
	float const gun = World_Aim(shot[TN_BARREL]).X;
	Check(hull > 3.5f && hull < 5.0f && gun > 2.0f && gun < 3.0f, "the hull tips nose up and the gun follows in part");
	Check(rest[TN_TURRET].M[3] - shot[TN_TURRET].M[3] > 0.5f, "the hull goes back");
	in.Kick = 0.0f;
	in.Recoil = 1.0f;
	Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, shot);
	Check(std::fabs(rest[TN_BARREL].M[3] - shot[TN_BARREL].M[3] - TITAN_RECOIL) < 0.01f, "the barrel runs back by the film's length");
	Check(std::fabs(shot[TN_BARREL].M[11] - rest[TN_BARREL].M[11]) < 1.0e-3f, "along its own axis");

	Check(Recoil_Curve(-1.0) == 0.0f && Recoil_Curve(1.0e6) == 0.0f && Recoil_Curve(65.0) > 0.999f && Recoil_Curve(600.0) == 0.0f, "recoil goes out and comes home");
	Check(Kick_Curve(0.0) == 0.0f && Kick_Curve(200.0) > 0.999f && Kick_Curve(750.0) == 0.0f, "the hull tips and settles");
	for (double ms = 0.0; ms < 800.0; ms += 1.0) {
		Check(std::fabs(Recoil_Curve(ms + 1.0) - Recoil_Curve(ms)) < 0.03f && std::fabs(Kick_Curve(ms + 1.0) - Kick_Curve(ms)) < 0.01f, "without a jump");
	}
}

// A model scaled by k takes the same angles and k times the lengths: nothing stays at the first model's size or is scaled twice.
void Test_Scale(void)
{
	float worst_turn = 0.0f, worst_move = 0.0f;
	for (Rig const & r : RIGS) {
		for (float k : { 0.8f, 1.35f, 2.0f }) {
			Rig big = r;
			for (auto & p : big.P) {
				for (float & v : p) {
					v *= k;
				}
			}
			for (int style = 0; style < GAIT_TITAN_COUNT; ++style) {
				float const limit = Titan_Stride_Limit(r.P, style);
				Check(std::fabs(Titan_Stride_Limit(big.P, style) - k * limit) < 1.0e-3f * limit, "the stride limit scales with the legs");
				for (int i = 0; i < 97; ++i) {
					TitanPoseInput in;
					in.GaitStyle = style;
					in.WalkPhase = float(i) / 97.0f;
					in.WalkWeight = (i % 3 == 0) ? 0.5f : 1.0f;
					in.StridePx = limit;
					in.TurretRelRad = 0.05f * float(i);
					in.BodyYawRad = 0.3f;
					in.BarrelPitchRad = 0.1f;
					in.BodyRollRad = 0.02f;
					in.Recoil = 0.6f;
					in.Kick = 0.8f;
					Mat34 a[TN_COUNT], b[TN_COUNT];
					Evaluate_Titan_Nodes(r.P, WALK_PARENTS, in, a);
					in.StridePx = k * limit;
					Evaluate_Titan_Nodes(big.P, WALK_PARENTS, in, b);
					for (int n = 0; n < TN_COUNT; ++n) {
						for (int c = 0; c < 12; ++c) {
							bool const length = c % 4 == 3;
							float const off = std::fabs(b[n].M[c] - (length ? k : 1.0f) * a[n].M[c]);
							(length ? worst_move : worst_turn) = std::max(length ? worst_move : worst_turn, off);
						}
					}
				}
			}
		}
	}
	std::printf("Scaled models: rotations differ by %.5f, lengths by %.4f units\n", worst_turn, worst_move);
	Check(worst_turn < 2.0e-3f && worst_move < 0.02f, "a scaled model walks the same walk, larger");
}

/*
 * The Wolverine and the Juggernaut, on synthetic pivots: proportions read off the sprites and Westwood's renders, and a second pair with
 * other bones. Every check goes by the rig's own gait row.
 */
struct WalkerCase
{
	char const * Name;
	RigKind Rig;
	float P[RIG_NODES_MAX][3];
	float Toe;		// Sole corners ahead of and behind the ankle, mesh units.
	float Heel;
};

constexpr WalkerCase WALKERS[] = {
	{ "wolverine", RIG_WOLVERINE, { { 0, 0, 11.5f }, { 0, 3.4f, -0.5f }, { 1.3f, 0.2f, -4.3f }, { -1.1f, 0.1f, -4.9f }, { 0, -3.4f, -0.5f }, { 1.3f, -0.2f, -4.3f }, { -1.1f, -0.1f, -4.9f },
		{ 0, 0, 2.5f }, { 0, 6.4f, 6.5f }, { -0.8f, 1, -5 }, { 5.5f, 0, -0.3f }, { 9.5f, 0, -0.3f }, { 0, -6.4f, 6.5f }, { -0.8f, -1, -5 }, { 5.5f, 0, -0.3f }, { 9.5f, 0, -0.3f } }, 4.0f, 2.2f },
	{ "wolverine2", RIG_WOLVERINE, { { -0.6f, 0, 14.2f }, { 0.3f, 4.1f, -1.2f }, { 2.2f, 0, -4.9f }, { -0.7f, 0.3f, -5.8f }, { 0.3f, -4.1f, -1.2f }, { 2.2f, 0, -4.9f }, { -0.7f, -0.3f, -5.8f },
		{ 0.4f, 0, 3.1f }, { -0.5f, 7.6f, 7.2f }, { 1.4f, 2.2f, -4.1f }, { 6.5f, 0.2f, 0.4f }, { 11.5f, 0.2f, 0.4f }, { -0.5f, -7.6f, 7.2f }, { 1.4f, -2.2f, -4.1f }, { 6.5f, -0.2f, 0.4f }, { 11.5f, -0.2f, 0.4f } }, 5.0f, 3.0f },
	{ "juggernaut", RIG_JUGGERNAUT, { { 0, 0, 16.5f }, { 0, 4.5f, -1 }, { -5.5f, 0.3f, -5 }, { 5, 0, -7.5f }, { 0, -4.5f, -1 }, { -5.5f, -0.3f, -5 }, { 5, 0, -7.5f },
		{ 0, 0, 3 }, { 8, 0, 4 }, { 9, 2.2f, 0 }, { 9, 0, 0 }, { 9, -2.2f, 0 }, { -8, 0, 1 } }, 6.5f, 3.0f },
	{ "juggernaut2", RIG_JUGGERNAUT, { { 1, 0, 19 }, { -0.8f, 5.6f, -0.4f }, { -3.6f, 0, -6.4f }, { 4.4f, 0.4f, -8.6f }, { -0.8f, -5.6f, -0.4f }, { -3.6f, 0, -6.4f }, { 4.4f, -0.4f, -8.6f },
		{ -0.5f, 0, 2.4f }, { 9, 0.6f, 5 }, { 7, 2.6f, 0.5f }, { 7, 0, 0.5f }, { 7, -2.6f, 0.5f }, { -9, 0, 2 } }, 8.0f, 4.0f },
};

struct WalkerPose
{
	Mat34 M[RIG_NODES_MAX];
};

WalkerPose Walk_Pose(WalkerCase const & w, TitanPoseInput in)
{
	float const size = Titan_Leg_Scale(w.P, TITAN_LEG_PX);
	in.SoleToe = w.Toe / size;
	in.SoleHeel = w.Heel / size;
	in.GaitStyle = Rig_Gait(w.Rig, GAIT_HEAVY);
	WalkerPose pose;
	Evaluate_Rig_Nodes(w.Rig, w.P, RIG_TABLE[w.Rig].Parents, in, pose.M);
	return pose;
}

float Stride_Of(WalkerCase const & w)
{
	return Titan_Stride_Limit(w.P, Rig_Gait(w.Rig, GAIT_HEAVY));
}

TitanPoseInput Walking(WalkerCase const & w, float phase, float weight = 1.0f)
{
	TitanPoseInput in;
	in.WalkWeight = weight;
	in.WalkPhase = phase;
	in.StridePx = Stride_Of(w);
	return in;
}

// Every node sits on its pivot in its parent and turns without stretching; the torso may ride up, the barrels slide in their housing and a flame has its size.
bool Joints_Hold(WalkerCase const & w, WalkerPose const & pose, float flash)
{
	GaitStyleDesc const & g = Gait_Style(Rig_Gait(w.Rig, 0));
	float const scale = Titan_Leg_Scale(w.P, GAIT_LEG_PX);
	for (int n = 0; n < RIG_TABLE[w.Rig].NodeCount; ++n) {
		Mat34 const & m = pose.M[n];
		for (float v : m.M) {
			if (!std::isfinite(v)) {
				return false;
			}
		}
		int const parent = RIG_TABLE[w.Rig].Parents[n];
		if (parent >= 0) {
			float slack = 2.0e-3f;
			if (n == TN_TURRET) {
				slack += scale * (g.Ride + g.Give + g.HullBack);
			} else if (w.Rig == RIG_WOLVERINE && (n == WN_BARRELS_L || n == WN_BARRELS_R)) {
				slack += WOLVERINE_JOLT * Titan_Leg_Scale(w.P, TITAN_LEG_PX);
			}
			if (Dist(At(pose.M[parent], w.P[n][0], w.P[n][1], w.P[n][2]), At(m, 0, 0, 0)) > slack) {
				return false;
			}
		}
		float const size = Is_Flash_Node(w.Rig, n) ? flash : 1.0f;
		for (int a = 0; a < 3; ++a) {
			for (int b = 0; b < 3; ++b) {
				float const dot = m.M[a * 4] * m.M[b * 4] + m.M[a * 4 + 1] * m.M[b * 4 + 1] + m.M[a * 4 + 2] * m.M[b * 4 + 2];
				if (std::fabs(dot - (a == b ? size * size : 0.0f)) > 1.0e-3f) {
					return false;
				}
			}
		}
	}
	return true;
}

// How far the knees stand on their own side of the line from hip to ankle: the smaller of both legs, below 0 when one bends the wrong way.
float Knee_Offset(WalkerCase const & w, WalkerPose const & pose)
{
	float const side = (w.Rig == RIG_JUGGERNAUT) ? -1.0f : 1.0f;
	float least = 1.0e9f;
	for (int leg = 0; leg < 2; ++leg) {
		Vec const hip = At(pose.M[leg ? TN_THIGH_R : TN_THIGH_L], 0, 0, 0);
		Vec const knee = At(pose.M[leg ? TN_SHIN_R : TN_SHIN_L], 0, 0, 0);
		Vec const ankle = At(pose.M[leg ? TN_FOOT_R : TN_FOOT_L], 0, 0, 0);
		float const cross = (knee.X - hip.X) * (hip.Z - ankle.Z) - (hip.Z - knee.Z) * (ankle.X - hip.X);
		least = std::min(least, side * cross / std::hypot(ankle.X - hip.X, ankle.Z - hip.Z));
	}
	return least;
}

void Test_Rig_Names(void)
{
	for (int k = 0; k < RIG_VEHICLE; ++k) {
		RigDesc const & rig = RIG_TABLE[k];
		char const * names[RIG_NODES_MAX];
		int parents[RIG_NODES_MAX];
		std::copy(rig.Nodes, rig.Nodes + RIG_NODES_MAX, names);
		std::copy(rig.Parents, rig.Parents + RIG_NODES_MAX, parents);
		auto find = [&](int count) { return Find_Rig(count, parents, [&](int n) { return names[n]; }); };
		Check(find(rig.NodeCount) == k, "a rig is known by its nodes");
		Check(find(rig.NodeCount - 1) == RIG_NONE, "a node too few is no rig");
		for (int n = 1; n < rig.NodeCount; ++n) {
			Check(parents[n] >= 0 && parents[n] < n, "a parent comes before its child");
		}
		std::swap(names[8], names[9]);
		Check(find(rig.NodeCount) == RIG_NONE, "nodes in another order are no rig");
		std::swap(names[8], names[9]);
		parents[8] = 0;
		Check(find(rig.NodeCount) == RIG_NONE, "nodes on another parent are no rig");
		parents[8] = rig.Parents[8];
		if (k == RIG_JUGGERNAUT) {
			parents[JN_PYLON] = JN_TURRET;
			Check(find(rig.NodeCount) == RIG_JUGGERNAUT, "the pylon may sit on the gun house");
		}
	}
	for (int option = 0; option < GAIT_TITAN_COUNT; ++option) {
		Check(Rig_Gait(RIG_TITAN, option) == option && Rig_Gait(RIG_WOLVERINE, option) == GAIT_WOLVERINE && Rig_Gait(RIG_JUGGERNAUT, option) == GAIT_JUGGERNAUT,
			"the player's gait governs the Titan alone");
	}
	Check(std::strcmp(GAITS[GAIT_WOLVERINE].Name, "Wolverine") == 0 && std::strcmp(GAITS[GAIT_JUGGERNAUT].Name, "Juggernaut") == 0, "each machine has its own row");

	struct V { float Pos[3]; uint32_t NodeIdx; };
	V const verts[] = { { { 4.0f, 0, -1.8f }, 3u }, { { -2.0f, 0, -1.8f }, 6u }, { { 6.0f, 0, 0.5f }, 3u }, { { 9.0f, 0, -9.0f }, 2u } };
	float toe = 1.0f, heel = 1.0f;
	Measure_Sole(verts, 4, WALKERS[0].P, toe, heel);
	float const size = Titan_Leg_Scale(WALKERS[0].P, TITAN_LEG_PX);
	Check(std::fabs(toe * size - 4.0f) < 1.0e-4f && std::fabs(heel * size - 2.0f) < 1.0e-4f, "the sole is what touches the ground");
}

void Test_Walker_Gait(WalkerCase const & w)
{
	GaitStyleDesc const & g = Gait_Style(Rig_Gait(w.Rig, 0));
	float const scale = Titan_Leg_Scale(w.P, GAIT_LEG_PX);
	float const stride = Stride_Of(w);
	float const depth = w.P[TN_PELVIS][2] + w.P[TN_THIGH_L][2] + w.P[TN_SHIN_L][2] + w.P[TN_FOOT_L][2];

	// Standing is the model's own pose.
	WalkerPose const stand = Walk_Pose(w, TitanPoseInput());
	Check(Joints_Hold(w, stand, 0.0f), "the standing machine is jointed");
	for (int n = 0; n < RIG_TABLE[w.Rig].NodeCount; ++n) {
		for (int k : { 0, 5, 10 }) {
			// A row that sets the feet elsewhere than the model does (FeetOn) bends the legs for it, and nothing else.
			bool const bent = g.FeetOn != 0.0f && (n == TN_THIGH_L || n == TN_SHIN_L || n == TN_THIGH_R || n == TN_SHIN_R);
			Check(Is_Flash_Node(w.Rig, n) || std::fabs(stand.M[n].M[k] - 1.0f) < (bent ? 0.05f : 1.0e-4f), "the standing machine is unrotated");
		}
	}
	Check(std::fabs(At(stand.M[TN_FOOT_L], 0, 0, -depth).Z) < 1.0e-3f, "the standing sole is on the ground");

	// One cycle: legs, hull and continuity.
	float lowest = 1.0e9f, highest = 0.0f, knee = 1.0e9f, move = 0.0f, turn = 0.0f;
	float feet = 0.0f, pitch = 0.0f, roll = 0.0f, yaw = 0.0f, side = 0.0f;
	int planted = 0;
	Range up, sway, hip_roll, hull_roll;
	bool joints = true;
	WalkerPose prev = Walk_Pose(w, Walking(w, -1.0f / float(WALK_STEPS)));
	for (int i = 0; i < WALK_STEPS; ++i) {
		WalkerPose const pose = Walk_Pose(w, Walking(w, float(i) / float(WALK_STEPS)));
		joints = joints && Joints_Hold(w, pose, 0.0f);
		knee = std::min(knee, Knee_Offset(w, pose));
		for (int n = 0; n < RIG_TABLE[w.Rig].NodeCount; ++n) {
			move = std::max(move, Dist(At(prev.M[n], 0, 0, 0), At(pose.M[n], 0, 0, 0)));
			for (int k : { 0, 1, 2, 4, 5, 6, 8, 9, 10 }) {
				turn = std::max(turn, std::fabs(prev.M[n].M[k] - pose.M[n].M[k]));
			}
		}
		prev = pose;
		for (int foot : { int(TN_FOOT_L), int(TN_FOOT_R) }) {
			float const toe = At(pose.M[foot], w.Toe, 0, -depth).Z;
			float const heel = At(pose.M[foot], -w.Heel, 0, -depth).Z;
			lowest = std::min({ lowest, toe, heel });
			highest = std::max(highest, std::min(toe, heel));
			// Against the hips, which the pelvis carries. By the toe and while planted: pushing off turns the foot about its toe and takes the ankle ahead.
			float phase = float(i) / float(WALK_STEPS) - (foot == TN_FOOT_R ? 0.5f : 0.0f);
			phase -= std::floor(phase);
			if (phase < g.Duty) {
				feet += At(pose.M[foot], w.Toe, 0, -depth).X - w.Toe - At(pose.M[TN_PELVIS], w.P[TN_THIGH_L][0], 0, w.P[TN_THIGH_L][2]).X;
				++planted;
			}
		}
		Vec const hull = Attitude(pose.M[TN_TURRET]);
		pitch += hull.X / float(WALK_STEPS);
		roll += hull.Y / float(WALK_STEPS);
		yaw += hull.Z / float(WALK_STEPS);
		side += pose.M[TN_PELVIS].M[7] / float(WALK_STEPS);
		up.Add(pose.M[TN_PELVIS].M[11]);
		sway.Add(pose.M[TN_PELVIS].M[7]);
		hip_roll.Add(Attitude(pose.M[TN_PELVIS]).Y);
		hull_roll.Add(hull.Y);
	}

	// Each stance, the machine moving on by a stride per cycle, blended in and out as well: the planted edge neither slides nor lifts.
	float slip = 0.0f, height = 0.0f;
	for (int leg = 0; leg < 2; ++leg) {
		Vec first[2];
		bool seen[2] = {};
		for (int i = 0; i <= 100; ++i) {
			float const stance = g.Duty * 0.9999f * float(i) / 100.0f;
			float const walked = 0.5f * float(leg) + stance;
			WalkerPose const pose = Walk_Pose(w, Walking(w, walked));
			for (int c = (g.Slap > 0.0f && stance < SLAP_TIME) ? 1 : 0; c < ((g.Push > 0.0f && stance > g.PushStart) ? 1 : 2); ++c) {
				Vec p = At(pose.M[leg ? TN_FOOT_R : TN_FOOT_L], c ? -w.Heel : w.Toe, 0, -depth);
				p.X += stride * walked;
				if (!seen[c]) {
					seen[c] = true;
					first[c] = p;
				}
				slip = std::max(slip, std::hypot(p.X - first[c].X, p.Y - first[c].Y));
				height = std::max(height, std::fabs(p.Z));
			}
		}
	}

	feet /= float(std::max(planted, 1));
	std::printf("%-11s stride %4.1f (leg %.2f): slip %.4f, stance height %.4f, lowest %.4f, lift %.2f; feet %+.2f from the hips; hull on average pitch %+.2f, roll %+.2f, yaw %+.2f deg; "
		"body up %.2f, sideways %.2f, hips roll %.1f, hull rolls %.1f deg; knee %.2f to its side; step %.3f, turn %.3f\n",
		w.Name, stride, scale * GAIT_LEG_PX, slip, height, lowest, highest, feet, pitch, roll, yaw, up.Travel(), sway.Travel(), hip_roll.Travel(), hull_roll.Travel(), knee, move, turn);
	Check(joints, "the walking machine keeps its joints");
	Check(slip < 0.02f, "the planted sole does not slide");
	Check(height < 0.02f, "the planted sole stays on the ground");
	Check(lowest > -0.02f, "no foot goes below the ground");
	Check(highest > 1.0f * scale, "the swinging foot clears the ground");
	Check(std::fabs(feet - (g.FeetOn - g.Trail) * scale) < 0.3f * scale, "the feet are carried where the row puts them");
	Check(std::fabs(pitch) < 0.1f && std::fabs(roll) < 0.1f && std::fabs(yaw) < 0.1f && std::fabs(side) < 0.05f * scale, "the hull is level and straight on average");
	Check(knee > 0.2f * scale, "the knees stay on their own side");
	Check(move < 0.35f + 0.01f * stride && turn < 0.0025f * std::max(stride, 40.0f), "neighbouring phases are continuous");
	Check(up.Travel() > 0.5f * scale && sway.Travel() > (w.Rig == RIG_WOLVERINE ? 1.0f : 2.0f) * scale, "the body moves with its steps");
	if (w.Rig == RIG_WOLVERINE) {
		Check(hull_roll.Travel() > 2.5f && hull_roll.Travel() < 5.0f && hull_roll.Travel() > 0.8f * hip_roll.Travel(), "the Wolverine's body rolls crisply with its hips (COUP film range)");
	} else {
		Check(hip_roll.Travel() > 3.0f && hull_roll.Travel() < 0.5f * hip_roll.Travel(), "the Juggernaut carries its gun house steadier than its hips");
	}

	// Coming in and out of the walk, stepping short, and bent for a leap: jointed, over the ground, knees on their side.
	for (float weight : { 0.0f, 0.2f, 0.5f, 0.8f, 1.0f }) {
		for (float reach : { 0.0f, 0.2f, 1.0f, 2.0f }) {
			for (float crouch : { 0.0f, 0.2f }) {
				bool ok = true;
				float low = 1.0e9f;
				for (int i = 0; i < 60; ++i) {
					TitanPoseInput in = Walking(w, float(i) / 60.0f, weight);
					in.StridePx *= reach;
					in.Crouch = crouch;
					WalkerPose const pose = Walk_Pose(w, in);
					ok = ok && Joints_Hold(w, pose, 0.0f) && Knee_Offset(w, pose) > 0.0f;
					for (int foot : { int(TN_FOOT_L), int(TN_FOOT_R) }) {
						low = std::min({ low, At(pose.M[foot], w.Toe, 0, -depth).Z, At(pose.M[foot], -w.Heel, 0, -depth).Z });
					}
				}
				Check(ok, "the blended walk is jointed, its knees on their side");
				Check(low > -0.02f, "the blended walk keeps the feet above the ground");
			}
		}
	}

	// A larger model takes the same angles and the lengths in proportion.
	WalkerCase big = w;
	for (auto & p : big.P) {
		for (float & v : p) {
			v *= 1.3f;
		}
	}
	big.Toe *= 1.3f;
	big.Heel *= 1.3f;
	float worst = 0.0f;
	for (int i = 0; i < 60; ++i) {
		TitanPoseInput in = Walking(w, float(i) / 60.0f);
		in.Shake = 0.7f;
		in.SpinRad = 0.3f;
		in.Flash = 1.0f;
		WalkerPose const a = Walk_Pose(w, in);
		in.StridePx = Stride_Of(big);
		WalkerPose const b = Walk_Pose(big, in);
		for (int n = 0; n < RIG_TABLE[w.Rig].NodeCount; ++n) {
			for (int k = 0; k < 12; ++k) {
				worst = std::max(worst, std::fabs(b.M[n].M[k] - (k % 4 == 3 ? 1.3f : 1.0f) * a.M[n].M[k]));
			}
		}
	}
	Check(worst < 0.01f, "a larger model walks the same walk");
}

// The guns hold their aim in the world while the machine walks, turns and tilts under them.
void Test_Walker_Guns(WalkerCase const & w)
{
	bool const wolverine = w.Rig == RIG_WOLVERINE;
	float const deg = 180.0f / PI_F;
	float pitch = 0.0f, yaw = 0.0f, roll = 0.0f, hull = 0.0f;
	Range elbow, rigid;
	for (float weight : { 0.4f, 1.0f }) {
		for (int i = 0; i < WALK_STEPS; ++i) {
			TitanPoseInput in = Walking(w, float(i) / float(WALK_STEPS), weight);
			in.BodyYawRad = 0.4f + 0.7f * in.WalkPhase;
			WalkerPose const pose = Walk_Pose(w, in);
			for (int node : { wolverine ? int(WN_GUN_L) : int(JN_CRADLE), wolverine ? int(WN_GUN_R) : int(JN_BARREL_L), wolverine ? int(WN_GUN_R) : int(JN_BARREL_R) }) {
				Vec const aim = World_Aim(pose.M[node]);
				pitch = std::max(pitch, std::fabs(aim.X));
				yaw = std::max(yaw, Off(aim.Y, in.BodyYawRad * deg));
				roll = std::max(roll, std::fabs(aim.Z));
			}
			hull = std::max({ hull, std::fabs(World_Aim(pose.M[TN_TURRET]).Z), std::fabs(World_Aim(pose.M[TN_PELVIS]).Z) });
			if (wolverine && weight == 1.0f) {
				// The elbow against the torso's joint, across the machine and up: as it is, and as an arm fixed to the torso would carry it.
				Mat34 const heading = Mat34::RotZ(-in.BodyYawRad);
				Vec const seat = At(pose.M[WN_TORSO], 0, 0, 0);
				Vec const now = At(pose.M[WN_GUN_L], 0, 0, 0);
				Vec const fixed = At(pose.M[WN_TORSO], w.P[WN_ARM_L][0] + w.P[WN_GUN_L][0], w.P[WN_ARM_L][1] + w.P[WN_GUN_L][1], w.P[WN_ARM_L][2] + w.P[WN_GUN_L][2]);
				Vec const a = At(heading, now.X - seat.X, now.Y - seat.Y, now.Z - seat.Z);
				Vec const b = At(heading, fixed.X - seat.X, fixed.Y - seat.Y, fixed.Z - seat.Z);
				elbow.Add(std::hypot(a.Y - (w.P[WN_ARM_L][1] + w.P[WN_GUN_L][1]), a.Z - (w.P[WN_ARM_L][2] + w.P[WN_GUN_L][2])));
				rigid.Add(std::hypot(b.Y - (w.P[WN_ARM_L][1] + w.P[WN_GUN_L][1]), b.Z - (w.P[WN_ARM_L][2] + w.P[WN_GUN_L][2])));
			}
		}
	}
	std::printf("%-11s guns off their aim by at most %.2f deg up or down, %.2f sideways, %.2f in roll, the body under them rolling %.1f\n", w.Name, pitch, yaw, roll, hull);
	Check(hull > 1.5f, "the body under the guns does move");
	if (wolverine) {
		// Wolverine guns keep tight roll & yaw stabilization while carrying the contralateral shoulder counter-swing pitch (~4 deg each way).
		Check(pitch > 2.5f && pitch < 6.0f && yaw < 0.5f && roll < 1.2f, "the Wolverine's guns stay level in roll/yaw with organic stride counter-swing");
		// Verify left and right guns swing fore-and-aft in contralateral opposition on left vs right footstrike.
		WalkerPose const left_strike = Walk_Pose(w, Walking(w, 0.0f));
		WalkerPose const right_strike = Walk_Pose(w, Walking(w, 0.5f));
		Check(left_strike.M[WN_GUN_R].M[3] > left_strike.M[WN_GUN_L].M[3] + 0.35f
			&& right_strike.M[WN_GUN_L].M[3] > right_strike.M[WN_GUN_R].M[3] + 0.35f,
			"contralateral arm counter-swing advances opposite gun on each footstrike");
	} else {
		Check(pitch < 0.5f && yaw < 0.5f && roll < 0.6f, "the guns hold their aim in the world");
	}

	// An idle tilt is taken out as well, within the range of the joints.
	for (float tilt : { -0.4f, -0.05f, 0.05f, 0.4f }) {
		TitanPoseInput in;
		in.BodyPitchRad = tilt;
		in.BodyRollRad = 0.5f * tilt;
		WalkerPose const pose = Walk_Pose(w, in);
		Check(Joints_Hold(w, pose, 0.0f), "the tilted machine keeps its joints");
		if (std::fabs(tilt) < 0.1f) {
			Vec const aim = World_Aim(pose.M[wolverine ? int(WN_GUN_L) : int(JN_CRADLE)]);
			float const steady_err = wolverine ? 0.85f : 0.05f;
			Check(std::fabs(aim.X) < steady_err && std::fabs(aim.Z) < steady_err, "a small tilt leaves the guns steadied");
		}
	}
}

// The Wolverine's burst: flames only while its sprite would show them, barrels that run up and coast down, a tremble that stays small.
void Test_Wolverine_Fire(void)
{
	WalkerCase const & w = WALKERS[0];
	int const shapes[8] = { 0, 0, -1, -1, 1, 1, -1, -1 };	// By FiringSyncDelay, which counts down from 7.
	for (int delay = 0; delay < 8; ++delay) {
		Check(Flash_Shape(delay / 2) == shapes[delay], "flames in the sprite's firing frames 0 and 2");
	}
	Check(Flash_Shape(-1) == -1 && Flash_Shape(4) == -1, "no flame in any other frame");

	for (float weight : { 0.0f, 1.0f }) {
		for (int i = 0; i < 24; ++i) {
			TitanPoseInput in = Walking(w, float(i) / 24.0f, weight);
			in.SpinRad = 0.4f * float(i);
			WalkerPose const idle = Walk_Pose(w, in);
			in.Flash = 1.0f;
			in.Shake = (i % 2) ? 1.0f : -1.0f;
			WalkerPose const first = Walk_Pose(w, in);
			in.FlashTurnRad = 0.5f * PI_F;
			WalkerPose const second = Walk_Pose(w, in);
			Check(Joints_Hold(w, idle, 0.0f) && Joints_Hold(w, first, 1.0f), "the firing machine keeps its joints");
			for (int flame : { int(WN_FLASH_L), int(WN_FLASH_R) }) {
				Vec const muzzle = At(idle.M[flame], 0, 0, 0);
				for (Vec const at : { At(idle.M[flame], 5, 0, 0), At(idle.M[flame], 0, 5, 0), At(idle.M[flame], 0, 0, 5) }) {
					Check(Dist(at, muzzle) == 0.0f, "without a shot the flame is a point on the muzzle");
				}
				Check(std::fabs(Dist(At(first.M[flame], 5, 0, 0), At(first.M[flame], 0, 0, 0)) - 5.0f) < 1.0e-3f, "a shot shows it whole");
				Check(Dist(At(first.M[flame], 5, 0, 0), At(second.M[flame], 5, 0, 0)) < 1.0e-3f, "both shapes point along the barrel");
				Check(Dist(At(first.M[flame], 0, 5, 0), At(second.M[flame], 0, 0, flame == WN_FLASH_L ? -5.0f : 5.0f)) < 1.0e-3f, "the second is a quarter turn on");
			}
			for (int n = 0; n <= WN_ARM_R; ++n) {
				if (n != WN_GUN_L && n != WN_BARRELS_L && n != WN_FLASH_L) {
					for (int k = 0; k < 12; ++k) {
						Check(idle.M[n].M[k] == first.M[n].M[k], "the burst moves nothing but the guns");
					}
				}
			}
			for (int gun : { int(WN_GUN_L), int(WN_GUN_R) }) {
				Check(std::fabs(World_Aim(first.M[gun]).X - World_Aim(idle.M[gun]).X) < 0.5f, "the tremble leaves the aim within half a degree");
			}
			// The clusters turn about their own barrels, against each other.
			Vec const axis = World_Aim(idle.M[WN_BARRELS_L]);
			Check(std::fabs(axis.X - World_Aim(idle.M[WN_GUN_L]).X) < 0.05f, "the cluster turns about its axis");
		}
	}

	float speed = 0.0f, turned = 0.0f, most = 0.0f, last = 0.0f;
	for (int ms = 0; ms < 4000; ms += 5) {
		bool const firing = ms < 530;
		float const step = Run_Spin(speed, firing, 5.0);
		Check(step >= 0.0f && std::fabs(step - last) < 0.0125f, "the spin has no jump");
		last = step;
		turned += step;
		most = std::max(most, speed);
	}
	Check(most > 0.95f * SPIN_FULL && most <= SPIN_FULL && speed == 0.0f, "the barrels run up while firing and come to rest");
	float once = 0.0f;
	float whole = Run_Spin(once, true, 100.0);
	float twice = 0.0f;
	float const parts = Run_Spin(twice, true, 40.0) + Run_Spin(twice, true, 60.0);
	Check(std::fabs(whole - parts) < 1.0e-4f && std::fabs(once - twice) < 1.0e-3f, "the spin does not depend on the picture rate");
	Check(Run_Spin(once, true, 0.0) == 0.0f && Run_Spin(once, false, -5.0) == 0.0f, "a pause holds it");
	std::printf("Wolverine burst: barrels reach %.1f rad/s and turn %.1f rad in all\n", most, turned);

	Check(Fire_Shake(0.0, 0.0) == 0.0f && Fire_Shake(0.0, 1.0e6) == 0.0f && Fire_Shake(500.0, 200.0) == 0.0f, "no tremble without fire");
	Range shake;
	for (int ms = 0; ms < 700; ++ms) {
		shake.Add(Fire_Shake(std::min(double(ms), 530.0), std::max(double(ms) - 530.0, 0.0)));
	}
	Check(shake.High > 0.9f && shake.High <= 1.0f && shake.Low < -0.9f && shake.Low >= -1.0f, "the tremble goes both ways");
}

// Odd pivots and inputs give finite poses for every rig.
void Test_Walker_Odd(void)
{
	unsigned seed = 4711u;
	auto rnd = [&seed](float range) {
		seed = seed * 1103515245u + 12345u;
		return (float((seed >> 16) & 0x7fffu) / 16383.5f - 1.0f) * range;
	};
	bool ok = true;
	for (int i = 0; i < 20000; ++i) {
		WalkerCase odd = WALKERS[i % 4];
		for (auto & p : odd.P) {
			for (float & v : p) {
				v = (i % 5 == 0) ? 0.0f : v + rnd(i % 3 == 0 ? 20.0f : 3.0f);
			}
		}
		TitanPoseInput in;
		in.WalkWeight = 0.5f + rnd(0.7f);
		in.WalkPhase = rnd(100.0f);
		in.StridePx = 20.0f + rnd(30.0f);
		in.BodyPitchRad = rnd(1.5f);
		in.BodyRollRad = rnd(1.5f);
		in.BodyYawRad = rnd(4.0f);
		in.Crouch = rnd(1.0f);
		in.Flash = 0.5f;
		in.Shake = rnd(1.0f);
		ok = ok && Joints_Hold(odd, Walk_Pose(odd, in), 0.5f);
	}
	TitanPoseInput bad;
	bad.WalkPhase = bad.WalkWeight = bad.SpinRad = bad.Flash = bad.FlashTurnRad = bad.Shake = bad.Crouch = NAN;
	bad.StridePx = INFINITY;
	for (WalkerCase const & w : WALKERS) {
		ok = ok && Joints_Hold(w, Walk_Pose(w, bad), 0.0f);
	}
	Check(ok, "odd pivots and inputs give finite, jointed walkers");
}

void Test_Filter_Mip_Roughness(void)
{
	constexpr int W = 4;
	constexpr int H = 4;
	size_t const chain_bytes = GpuMeshFormat::Mip_Chain_Bytes(W, H);
	size_t const l0_bytes = size_t(W) * size_t(H) * 4u;
	uint8_t const base_r = 64u;

	auto make_mask = [&]() {
		std::vector<uint8_t> m(chain_bytes, 0u);
		for (size_t i = 0; i < chain_bytes; i += 4u) {
			m[i + 0u] = 0u;
			m[i + 1u] = 0u;
			m[i + 2u] = base_r;
			m[i + 3u] = 255u;
		}
		return m;
	};

	// 1. Flat detail normal (128, 128) leaves mip-0 and mip-1 roughness unchanged.
	{
		std::vector<uint8_t> mask = make_mask();
		std::vector<uint8_t> detail(l0_bytes, 0u);
		for (size_t i = 0; i < l0_bytes; i += 4u) {
			detail[i + 0u] = 128u;
			detail[i + 1u] = 128u;
		}
		std::vector<uint8_t> used(size_t(W) * size_t(H), 1u);
		GpuMeshFormat::Filter_Mip_Roughness(mask.data(), detail.data(), used, W, H);
		Check(mask[2] == base_r, "flat detail keeps mip-0 roughness");
		Check(mask[l0_bytes + 2u] == base_r, "flat detail keeps mip-1 roughness");
	}

	// 2. Alternating high-slope detail normals leave mip-0 untouched and raise mip-1 roughness.
	{
		std::vector<uint8_t> mask = make_mask();
		std::vector<uint8_t> detail(l0_bytes, 0u);
		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				size_t const i = (size_t(y) * size_t(W) + size_t(x)) * 4u;
				detail[i + 0u] = ((x + y) & 1) ? 255u : 1u;
				detail[i + 1u] = 128u;
			}
		}
		std::vector<uint8_t> used(size_t(W) * size_t(H), 1u);
		GpuMeshFormat::Filter_Mip_Roughness(mask.data(), detail.data(), used, W, H);
		Check(mask[2] == base_r, "high-slope detail leaves mip-0 roughness untouched");
		uint8_t const m1 = mask[l0_bytes + 2u];
		Check(m1 > base_r && m1 <= 242u, "high-slope detail raises mip-1 roughness within cap");
	}

	// 3. Unused UV pixels do not pollute adjacent island roughness variance.
	{
		std::vector<uint8_t> mask = make_mask();
		std::vector<uint8_t> detail(l0_bytes, 0u);
		std::vector<uint8_t> used(size_t(W) * size_t(H), 0u);
		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				size_t const idx = size_t(y) * size_t(W) + size_t(x);
				if (x == 0 && y == 0) {
					used[idx] = 1u;
					detail[idx * 4u + 0u] = 128u;
					detail[idx * 4u + 1u] = 128u;
				} else {
					used[idx] = 0u;
					detail[idx * 4u + 0u] = ((x + y) & 1) ? 255u : 1u;
					detail[idx * 4u + 1u] = 128u;
				}
			}
		}
		GpuMeshFormat::Filter_Mip_Roughness(mask.data(), detail.data(), used, W, H);
		Check(mask[l0_bytes + 2u] == base_r, "unused UV pixels do not pollute mip-1 roughness");
	}
}

void Test_Shadow_Basis(void)
{
	// 1. Orthonormality and shift sign check on default angled sun.
	{
		GpuMeshShadow::Basis b;
		GpuMeshShadow::Build_Basis(-1.0f, 0.2f, 1.0f, b);
		float const uu = GpuMeshShadow::Dot(b.U, b.U);
		float const vv = GpuMeshShadow::Dot(b.V, b.V);
		float const ll = GpuMeshShadow::Dot(b.L, b.L);
		float const uv = GpuMeshShadow::Dot(b.U, b.V);
		float const ul = GpuMeshShadow::Dot(b.U, b.L);
		float const vl = GpuMeshShadow::Dot(b.V, b.L);
		Check(std::fabs(uu - 1.0f) < 1.0e-5f && std::fabs(vv - 1.0f) < 1.0e-5f && std::fabs(ll - 1.0f) < 1.0e-5f,
			"shadow basis axes are unit length");
		Check(std::fabs(uv) < 1.0e-5f && std::fabs(ul) < 1.0e-5f && std::fabs(vl) < 1.0e-5f,
			"shadow basis axes are mutually orthogonal");
		Check(std::fabs(b.ShadowShiftX - 1.0f) < 1.0e-5f && std::fabs(b.ShadowShiftY - (-0.1f)) < 1.0e-5f,
			"shadow shift matches sun projection on ground plane");
	}

	// 2. Low-sun clamping prevents unbounded ground shadows at dusk/dawn.
	{
		GpuMeshShadow::Basis b;
		GpuMeshShadow::Build_Basis(-10.0f, 0.0f, 0.01f, b);
		Check(b.L[2] >= GpuMeshShadow::MIN_SUN_Z - 1.0e-5f, "low sun clamps minimum Z");
		Check(std::fabs(b.ShadowShiftX) < 3.5f && std::isfinite(b.ShadowShiftY), "low sun keeps bounded finite shift");
	}

	// 3. Projection maps bounds cleanly into [0,1]x[0,1]x[0,1] with depth 0 closest to sun.
	{
		GpuMeshShadow::Basis b;
		GpuMeshShadow::Build_Basis(-1.0f, 0.2f, 1.0f, b);
		GpuMeshShadow::Bounds bounds;
		bounds.Expand_Box(100.0f, 200.0f, 0.0f, 260.0f, 340.0f, 80.0f);
		GpuMeshShadow::Finalize(b, bounds, 2048, false);
		Check(std::fabs(b.Uniforms[3][0] - 1.0f) < 1.0e-5f, "top-left origin mode encoded as 1");
		Check(b.Uniforms[3][2] > 0.0f && b.Uniforms[3][3] > 0.0f, "texel_world and bias are positive");
		auto project = [&](float x, float y, float z, float out[3]) {
			out[0] = b.Uniforms[0][0] * x + b.Uniforms[0][1] * y + b.Uniforms[0][2] * z + b.Uniforms[0][3];
			out[1] = b.Uniforms[1][0] * x + b.Uniforms[1][1] * y + b.Uniforms[1][2] * z + b.Uniforms[1][3];
			out[2] = b.Uniforms[2][0] * x + b.Uniforms[2][1] * y + b.Uniforms[2][2] * z + b.Uniforms[2][3];
		};
		float lo_p[3], hi_p[3];
		project(100.0f, 200.0f, 0.0f, lo_p);
		project(100.0f, 200.0f, 80.0f, hi_p);
		Check(lo_p[0] > 0.0f && lo_p[0] < 1.0f && lo_p[1] > 0.0f && lo_p[1] < 1.0f && lo_p[2] > 0.0f && lo_p[2] < 1.0f,
			"ground point projects inside shadow frustum");
		Check(hi_p[2] < lo_p[2], "higher point closer to sun has smaller depth");
	}

	// 4. ProjShadowMath direction at midday (1.0) and dusk/dawn (1.3) stretch.
	{
		float const dir_x = 0.9597f;
		float const dir_y = -0.2809f;
		float const k_iso = 0.86602540f;
		GpuMeshShadow::Basis b1, b13;
		GpuMeshShadow::Build_Basis(-k_iso * 1.0f * dir_x, -2.0f * k_iso * 1.0f * dir_y, 1.0f, b1);
		GpuMeshShadow::Build_Basis(-k_iso * 1.3f * dir_x, -2.0f * k_iso * 1.3f * dir_y, 1.0f, b13);
		Check(std::fabs(b1.ShadowShiftX - k_iso * dir_x) < 1.0e-5f
			&& std::fabs(b1.ShadowShiftY - k_iso * dir_y) < 1.0e-5f,
			"midday shadow shift matches ProjShadowMath direction");
		Check(std::fabs(b13.ShadowShiftX - 1.3f * k_iso * dir_x) < 1.0e-5f
			&& std::fabs(b13.ShadowShiftY - 1.3f * k_iso * dir_y) < 1.0e-5f,
			"dusk shadow shift matches 1.3x stretched ProjShadowMath direction");
		Check(std::fabs(b13.ShadowShiftX / b1.ShadowShiftX - 1.3f) < 1.0e-5f
			&& std::fabs(b13.ShadowShiftY / b1.ShadowShiftY - 1.3f) < 1.0e-5f,
			"shadow shift scales linearly by 1.3x stretch ratio");
	}
}

void Test_Shadow_Slope_Draping(void)
{
	float const flat_n[3] = { 0.0f, 0.0f, 1.0f };
	float const base_flat_key = 32400.0f;
	float const unit_bias = 2.0f;
	float const bld_bias = 4.0f;
	float const tank_climb = 0.86602540f * 16.0f + 8.0f;
	float const titan_climb = 0.86602540f * 30.0f + 8.0f;
	float const bld_climb = 0.86602540f * 50.0f + 8.0f;

	// 1. Flat ground: exact terrain_key - near_bias, zero over.
	{
		auto const r = GpuMeshShadow::Drape_Depth(15.0f, -2.0f, base_flat_key, unit_bias, base_flat_key, tank_climb, true, flat_n, false);
		Check(r.Draped && std::fabs(r.OwnKey - (base_flat_key - unit_bias)) < 1.0e-4f && std::fabs(r.Over) < 1.0e-4f,
			"flat ground drapes cleanly with zero over");
	}

	// 2. Steep uphill cardinal ramp SE (H = u: delta_h = +0.5*px + 1.0*py): e.g. px=30, py=4 -> delta_h=+19 px.
	{
		float const terrain_key = base_flat_key - 19.0f;
		auto const r = GpuMeshShadow::Drape_Depth(30.0f, 4.0f, base_flat_key, unit_bias, terrain_key, titan_climb, true, flat_n, false);
		Check(r.Draped && r.OwnKey < terrain_key && std::fabs(r.OwnKey - (terrain_key - unit_bias)) < 1.0e-4f,
			"steep uphill SE ramp drapes without clipping");
		Check(std::fabs(r.Over - 19.0f * 1.15470054f) < 1.0e-3f,
			"uphill ramp computes exact world height over caster");
	}

	// 3. Steep uphill SW ramp (H = v: delta_h = -0.5*px + 1.0*py): px=-18, py=8 -> delta_h=+17 px.
	{
		float const terrain_key = base_flat_key - 17.0f;
		auto const r = GpuMeshShadow::Drape_Depth(-18.0f, 8.0f, base_flat_key, unit_bias, terrain_key, titan_climb, true, flat_n, false);
		Check(r.Draped && r.OwnKey < terrain_key, "steep uphill SW ramp drapes without clipping");
	}

	// 4. Downhill Ramp 2 / Ramp 4 (delta_h = -0.5*px + 1.0*py): px=30, py=-5 -> delta_h=-20 px.
	{
		float const terrain_key = base_flat_key + 20.0f;
		auto const r = GpuMeshShadow::Drape_Depth(30.0f, -5.0f, base_flat_key, unit_bias, terrain_key, tank_climb, true, flat_n, false);
		Check(r.Draped && std::fabs(r.OwnKey - (terrain_key - unit_bias)) < 1.0e-4f && r.OwnKey < terrain_key,
			"downhill slope drapes cleanly onto lower terrain");
		Check(std::fabs(r.Over - (-20.0f * 1.15470054f)) < 1.0e-3f,
			"downhill slope computes negative world height over caster");
	}

	// 5. Ramp boundary transitions (flat unit onto adjacent uphill ramp; ramped unit off foot onto flat ground).
	{
		float const uphill_key = base_flat_key - 10.0f;
		auto const r_up = GpuMeshShadow::Drape_Depth(20.0f, 0.0f, base_flat_key, unit_bias, uphill_key, tank_climb, true, flat_n, false);
		Check(r_up.Draped && r_up.OwnKey < uphill_key, "flat-ground unit shadow drapes onto adjacent uphill ramp");

		float const flat_foot_key = base_flat_key + 10.0f;
		auto const r_dn = GpuMeshShadow::Drape_Depth(24.0f, -2.0f, base_flat_key, unit_bias, flat_foot_key, tank_climb, true, flat_n, false);
		Check(r_dn.Draped && std::fabs(r_dn.OwnKey - (flat_foot_key - unit_bias)) < 1.0e-4f,
			"downhill unit shadow clamps cleanly to flat ground past ramp foot");
	}

	// 6. SoftTerrain concave trough (+3.6 px) and convex crest (-3.6 px) directly under caster.
	{
		float const trough_key = base_flat_key - 3.6f;
		auto const r_trough = GpuMeshShadow::Drape_Depth(0.0f, 0.0f, base_flat_key, unit_bias, trough_key, tank_climb, true, flat_n, false);
		Check(r_trough.Draped && r_trough.OwnKey < trough_key, "SoftTerrain concave trough drapes without clipping");

		float const crest_key = base_flat_key + 3.6f;
		auto const r_crest = GpuMeshShadow::Drape_Depth(0.0f, 0.0f, base_flat_key, unit_bias, crest_key, tank_climb, true, flat_n, false);
		Check(r_crest.Draped && r_crest.OwnKey < crest_key, "SoftTerrain convex crest drapes cleanly");
	}

	// 7. Elevated bridge deck (4 levels = 48 px above river in _TerrainDepthTex): unit shadow stays on bridge deck.
	{
		float const river_key = base_flat_key + 48.0f;
		float const bridge_deck_key = base_flat_key - 1.0f;
		auto const r = GpuMeshShadow::Drape_Depth(20.0f, -2.0f, base_flat_key, unit_bias, river_key, tank_climb, true, flat_n, false);
		Check(!r.Draped && std::fabs(r.OwnKey - (base_flat_key - unit_bias)) < 1.0e-4f && r.OwnKey < bridge_deck_key,
			"unit on elevated bridge refuses river drop and passes depth test over bridge deck");
	}

	// 8. Foreground vertical cliffs (2-level +24 px at close range, 4-level +48 px at any range): must stay occluded.
	{
		float const cliff2_key = base_flat_key - 24.0f;
		auto const r2 = GpuMeshShadow::Drape_Depth(10.0f, 0.0f, base_flat_key, unit_bias, cliff2_key, tank_climb, true, flat_n, false);
		Check(!r2.Draped && r2.OwnKey > cliff2_key, "2-level foreground cliff occludes shadow behind it");

		float const cliff4_key = base_flat_key - 48.0f;
		auto const r4 = GpuMeshShadow::Drape_Depth(30.0f, 5.0f, base_flat_key, unit_bias, cliff4_key, tank_climb, true, flat_n, false);
		Check(!r4.Draped && r4.OwnKey > cliff4_key, "4-level foreground cliff occludes shadow behind it");
	}

	// 9. Occlusion ordering against ground overlays (Tiberium/low bridge = terrain_key - 1) and foreground units.
	{
		float const terrain_key = base_flat_key - 8.0f;
		float const overlay_key = terrain_key - 1.0f;
		float const fg_unit_key = terrain_key - 2.0f - 1.15470054f * 6.0f;
		auto const r = GpuMeshShadow::Drape_Depth(16.0f, 2.0f, base_flat_key, unit_bias, terrain_key, tank_climb, true, flat_n, false);
		Check(r.Draped && r.OwnKey < overlay_key && r.OwnKey > fg_unit_key,
			"draped shadow passes over Tiberium/low-bridge overlays while staying behind foreground units");
	}

	// 10. Building directional shadow map draping: uphill ramp and off-cliff drop supply exact Over height.
	{
		float const up_key = base_flat_key - 18.0f;
		auto const rb_up = GpuMeshShadow::Drape_Depth(30.0f, 4.0f, base_flat_key, bld_bias, up_key, bld_climb, true, flat_n, true);
		Check(rb_up.Draped && std::fabs(rb_up.OwnKey - (up_key - bld_bias)) < 1.0e-4f
			&& std::fabs(rb_up.Over - 18.0f * 1.15470054f) < 1.0e-3f,
			"building shadow drapes uphill and feeds exact terrain over to Mesh_Ground_Shadow");

		float const cliff_drop_key = base_flat_key + 48.0f;
		float const lower_unit_roof = cliff_drop_key - 2.0f - 1.15470054f * 10.0f;
		auto const rb_dn = GpuMeshShadow::Drape_Depth(36.0f, 8.0f, base_flat_key, bld_bias, cliff_drop_key, bld_climb, true, flat_n, true);
		Check(rb_dn.Draped && std::fabs(rb_dn.OwnKey - (cliff_drop_key - bld_bias)) < 1.0e-4f
			&& rb_dn.OwnKey > lower_unit_roof && std::fabs(rb_dn.Over - (-48.0f * 1.15470054f)) < 1.0e-3f,
			"building shadow drapes down 4-level cliff, feeds exact negative over, and stays under lower-ground unit roofs");
	}

	// 11. Planar fallback when terrain depth is unavailable: clamps over to [-24, 24] so slopes never explode.
	{
		float const ramp2_n[3] = { 0.0f, 0.376f, 0.927f };
		auto const rf = GpuMeshShadow::Drape_Depth(200.0f, -20.0f, base_flat_key, unit_bias, 0.0f, tank_climb, false, ramp2_n, false);
		Check(!rf.Draped && rf.Over >= -24.0f && rf.Over <= 24.0f,
			"planar fallback clamps over within [-24, 24] mesh units");
	}

	// 12. SoftTerrain DrawZAdjust invariant: offsetting DrawY and ZAdjust by -lift_px preserves terrain depth match.
	{
		float const py_base = 300.0f;
		float const h_base_px = 24.0f;
		int const zadj_base = -int(h_base_px) - 1;
		float const soft_mv_depth = 32767.0f - (py_base + h_base_px);
		for (int const lift_px : { -4, -2, 0, 2, 4 }) {
			float const draw_y = py_base - float(lift_px);
			int const draw_zadj = zadj_base - lift_px;
			float const flat_key = float(0x8000 + draw_zadj) - draw_y;
			Check(std::fabs(flat_key - soft_mv_depth) < 1.0e-4f,
				"SoftTerrain DrawZAdjust keeps caster flat_key locked to SoftTerrain mv.Depth");
		}
	}
}

void Test_Tsm2_Format(void)
{
	using namespace GpuMeshFormat;
	Check(Mip_Chain_Bytes_Fmt(2048, 2048, TEXFMT_BC7) == 5592432u, "2048x2048 BC7 mip chain matches bimg size");
	Check(Mip_Chain_Bytes_Fmt(2048, 2048, TEXFMT_BC1) == 2796216u, "2048x2048 BC1 mip chain matches bimg size");

	auto make_tsm2 = [](uint16_t w, uint16_t h, uint32_t flags, uint32_t version, bool has_detail) {
		Header hdr;
		hdr.Magic = MAGIC;
		hdr.Version = version;
		hdr.NodeCount = 1u;
		hdr.VertexCount = 3u;
		hdr.IndexCount = 3u;
		hdr.TexW = w;
		hdr.TexH = h;
		hdr.Flags = flags | (has_detail ? FLAG_DETAIL : 0u);
		TexFormat fmt = TEXFMT_RGBA8;
		size_t map_bytes = 0u;
		if (version == VERSION_2) {
			fmt = static_cast<TexFormat>((hdr.Flags & TEXFMT_MASK) >> TEXFMT_SHIFT);
			map_bytes = Mip_Chain_Bytes_Fmt(int(w), int(h), fmt);
		} else {
			map_bytes = size_t(w) * size_t(h) * 4u;
		}
		size_t const map_count = (has_detail ? 3u : 2u) + (((version == VERSION_2) && ((flags & FLAG_NIGHT) != 0u)) ? 1u : 0u);
		size_t const total = HEADER_BYTES + NODE_BYTES + 3u * VERTEX_BYTES + 3u * 4u + map_bytes * map_count;
		std::vector<uint8_t> buf(total, 0u);
		std::memcpy(buf.data(), &hdr, sizeof(hdr));
		NodeDesc nd = {};
		std::strcpy(nd.Name, "ROOT");
		nd.Parent = -1;
		std::memcpy(buf.data() + HEADER_BYTES, &nd, sizeof(nd));
		size_t const voff = HEADER_BYTES + NODE_BYTES;
		for (uint32_t i = 0; i < 3u; ++i) {
			Vertex v = {};
			v.Pos[0] = float(i);
			v.Normal[2] = 1.0f;
			v.NodeIdx = 0u;
			std::memcpy(buf.data() + voff + size_t(i) * VERTEX_BYTES, &v, sizeof(v));
		}
		uint32_t const idx[3] = { 0u, 1u, 2u };
		std::memcpy(buf.data() + voff + 3u * VERTEX_BYTES, idx, sizeof(idx));
		return buf;
	};

	Layout lay;
	// Valid 2-map and 3-map BC7 TSM2.
	std::vector<uint8_t> const b2 = make_tsm2(8, 8, FLAG_PREMIPPED | (uint32_t(TEXFMT_BC7) << TEXFMT_SHIFT), VERSION_2, false);
	Check(Validate_And_Parse(b2.data(), b2.size(), lay) && lay.PreMipped && lay.TexFmt == TEXFMT_BC7 && lay.DetailOffset == 0u && lay.NightOffset == 0u,
		"valid 2-map BC7 TSM2 parses");
	std::vector<uint8_t> const b3 = make_tsm2(8, 8, FLAG_PREMIPPED | (uint32_t(TEXFMT_BC7) << TEXFMT_SHIFT), VERSION_2, true);
	Check(Validate_And_Parse(b3.data(), b3.size(), lay) && lay.PreMipped && lay.TexFmt == TEXFMT_BC7 && lay.DetailOffset != 0u && lay.NightOffset == 0u,
		"valid 3-map BC7 TSM2 parses");
	// Valid 4-map BC7 TSM2 with embedded FLAG_NIGHT.
	std::vector<uint8_t> const b4 = make_tsm2(8, 8, FLAG_PREMIPPED | FLAG_NIGHT | (uint32_t(TEXFMT_BC7) << TEXFMT_SHIFT), VERSION_2, true);
	Check(Validate_And_Parse(b4.data(), b4.size(), lay) && lay.PreMipped && lay.TexFmt == TEXFMT_BC7
		&& lay.DetailOffset != 0u && lay.NightOffset == lay.DetailOffset + lay.MapBytes && lay.TotalBytes == b4.size(),
		"valid 4-map BC7 TSM2 with FLAG_NIGHT parses");
	// Reject truncated FLAG_NIGHT TSM2.
	Check(!Validate_And_Parse(b4.data(), b4.size() - 16u, lay), "rejects truncated FLAG_NIGHT TSM2");
	// Reject TSM1 with FLAG_NIGHT.
	std::vector<uint8_t> const bad_v1_night = make_tsm2(8, 8, FLAG_NIGHT, VERSION_1, false);
	Check(!Validate_And_Parse(bad_v1_night.data(), bad_v1_night.size(), lay), "rejects TSM1 with FLAG_NIGHT");

	// Reject non-multiple-of-4 BC7 dims.
	std::vector<uint8_t> const bad_dim = make_tsm2(6, 6, FLAG_PREMIPPED | (uint32_t(TEXFMT_BC7) << TEXFMT_SHIFT), VERSION_2, false);
	Check(!Validate_And_Parse(bad_dim.data(), bad_dim.size(), lay), "rejects non-multiple-of-4 BC7 TSM2");
	// Reject missing FLAG_PREMIPPED on TSM2.
	std::vector<uint8_t> const no_pm = make_tsm2(8, 8, (uint32_t(TEXFMT_BC7) << TEXFMT_SHIFT), VERSION_2, false);
	Check(!Validate_And_Parse(no_pm.data(), no_pm.size(), lay), "rejects TSM2 without FLAG_PREMIPPED");
	// Reject unknown TexFormat on TSM2.
	std::vector<uint8_t> const bad_fmt = make_tsm2(8, 8, FLAG_PREMIPPED | (9u << TEXFMT_SHIFT), VERSION_2, false);
	Check(!Validate_And_Parse(bad_fmt.data(), bad_fmt.size(), lay), "rejects TSM2 with unknown TexFormat");
	// Reject truncated TSM2.
	Check(!Validate_And_Parse(b2.data(), b2.size() - 16u, lay), "rejects truncated TSM2");
	// Reject TSM1 with FLAG_PREMIPPED.
	std::vector<uint8_t> const bad_v1 = make_tsm2(8, 8, FLAG_PREMIPPED, VERSION_1, false);
	Check(!Validate_And_Parse(bad_v1.data(), bad_v1.size(), lay), "rejects TSM1 with FLAG_PREMIPPED");
}

void Test_Mesh_Cache(void)
{
	using namespace GpuMeshCache;
	PendingMeta const pending[4] = {
		{ 10u, 1u, 1u },
		{ 12u, 2u, 5u },
		{ 12u, 5u, 4u },
		{ 12u, 5u, 2u },
	};
	Check(Pick_Next_Load(nullptr, 0u) == -1, "empty pending queue returns -1");
	Check(Pick_Next_Load(pending, 4u) == 3, "visible-first picks latest picture, then most hits, then earliest seq");

	ResidentMeta const res[5] = {
		{ 100u, 16u, true,  false },	// Eligible, oldest (victim).
		{ 50u,  16u, false, false },	// Invalid: skipped.
		{ 20u,  16u, true,  true  },	// Pinned: skipped.
		{ 800u, 16u, true,  false },	// Within grace period (current=1000, grace=600).
		{ 250u, 16u, true,  false },	// Eligible, newer than index 0.
	};
	Check(Pick_Lru_Victim(res, 5u, 1000u, 600u) == 0, "LRU victim skips invalid, pinned, and recent entries");
	Check(Pick_Lru_Victim(res, 5u, 600u, 600u) == -1, "LRU victim returns -1 when no eligible entry exceeds grace");
}

// A model as the loader treats it: up to three pictures, taken where they are there already and made where not.
struct SharedModel
{
	int Textures[3] = { GpuMeshPictures::NONE, GpuMeshPictures::NONE, GpuMeshPictures::NONE };
};

void Test_Shared_Pictures(void)
{
	using namespace GpuMeshPictures;
	Store store;
	int made = 0;
	std::vector<int> gone;
	auto const key = [](uint64_t which) { return Key{ { which, ~which }, 512, 512, 1 }; };
	auto const load = [&](std::vector<uint64_t> const & pictures, size_t fails_at = 9u) {
		SharedModel model;
		for (size_t k = 0; k < pictures.size() && k != fails_at; ++k) {
			model.Textures[k] = store.Take(key(pictures[k]));
			if (model.Textures[k] == NONE) {
				model.Textures[k] = 100 + made++;
				store.Add(key(pictures[k]), model.Textures[k], 10u);
			}
		}
		return model;
	};
	auto const unload = [&](SharedModel const & model) {
		size_t freed = 0u;
		for (int const texture : model.Textures) {
			size_t const bytes = (texture != NONE) ? store.Give_Back(texture) : 0u;
			if (bytes != 0u) gone.push_back(texture);
			freed += bytes;
		}
		return freed;
	};

	SharedModel const a = load({ 1u, 2u, 3u });
	Check(made == 3 && store.Bytes() == 30u && store.Saved() == 0u, "the first model makes all its pictures");
	SharedModel const b = load({ 4u, 2u, 3u });
	Check(made == 4 && b.Textures[1] == a.Textures[1] && b.Textures[2] == a.Textures[2], "a second one makes only what is not there");
	Check(store.Count() == 4u && store.Users() == 6u && store.Bytes() == 40u && store.Saved() == 20u, "a shared picture counts once in the budget");

	Check(unload(a) == 10u && gone.size() == 1u && gone[0] == a.Textures[0], "one user goes: only what no other one wears is free");
	SharedModel const again = load({ 1u, 2u, 3u });
	Check(made == 5 && again.Textures[1] == b.Textures[1], "it comes back to the pictures that stayed");

	int const before = made;
	SharedModel const half = load({ 5u, 2u, 6u }, 2u);		// The graphics card has no room for the third.
	Check(made == before + 1 && unload(half) == 10u && store.Bytes() == 40u && store.Users() == 6u, "a load that fails half way leaves all as it was");

	SharedModel const twice = load({ 7u, 7u });
	Check(twice.Textures[0] == twice.Textures[1] && unload(twice) == 10u, "one model with the same picture twice frees it once");

	Key other = key(2u);
	other.Format = 2;
	Check(store.Take(other) == NONE, "another format is another picture");
	other = key(2u);
	other.Width = 256;
	Check(store.Take(other) == NONE, "another size is another picture");
	other = key(2u);
	other.Hash[1] ^= 1u;
	Check(store.Take(other) == NONE, "both halves of the hash count");
	Check(store.Give_Back(9999) == 0u && store.Users() == 6u, "a texture of somebody else's is left alone");

	unload(b);
	unload(again);
	Check(store.Count() == 0u && store.Users() == 0u && store.Bytes() == 0u && store.Saved() == 0u, "after the last model nothing is left");
	std::sort(gone.begin(), gone.end());
	Check(int(gone.size()) == made && std::adjacent_find(gone.begin(), gone.end()) == gone.end(), "every texture is destroyed exactly once");
}

void Test_Walkers(void)
{
	Test_Rig_Names();
	for (WalkerCase const & w : WALKERS) {
		Test_Walker_Gait(w);
		Test_Walker_Guns(w);
	}
	Test_Wolverine_Fire();
	Test_Walker_Odd();
}

void Test_Building_Winding_And_Coplanar_Tie_Breaker(void)
{
	// 1. Exact vs_gpumesh.sc + Build_Ortho_Projection winding proof:
	// Front-facing outward-CCW world triangles map to det_ndc > 0 (CCW in Y-up NDC and CCW on
	// Y-down D3D11/D3D12/Vulkan render targets), so BGFX_STATE_CULL_CW culls strictly backfaces.
	auto project_ndc = [](float const p[3], float draw_x, float draw_y, float w, float h, float zoom, float out[2]) {
		float const rx = 0.70710678f * (p[0] + p[1]);
		float const ry = 0.70710678f * (-p[0] + p[1]);
		float const vx = rx;
		float const vy = 0.5f * ry + 0.86602540f * p[2];
		float const tact_x = draw_x + vx;
		float const tact_y = draw_y - vy;
		float const out_x = (zoom > 1.0f) ? (tact_x * zoom) : tact_x;
		float const out_y = (zoom > 1.0f) ? (tact_y * zoom) : tact_y;
		out[0] = (2.0f / w) * out_x - 1.0f;
		out[1] = -(2.0f / h) * out_y + 1.0f;
	};
	auto ndc_det = [&](float const p0[3], float const p1[3], float const p2[3], float zoom) {
		float c0[2], c1[2], c2[2];
		project_ndc(p0, 320.0f, 240.0f, 1280.0f, 720.0f, zoom, c0);
		project_ndc(p1, 320.0f, 240.0f, 1280.0f, 720.0f, zoom, c1);
		project_ndc(p2, 320.0f, 240.0f, 1280.0f, 720.0f, zoom, c2);
		return (c1[0] - c0[0]) * (c2[1] - c0[1]) - (c1[1] - c0[1]) * (c2[0] - c0[0]);
	};

	// Outward roof (+Z), front-facing walls (+X, -Y), and their opposite backfaces (-Z, -X, +Y).
	float const roof[3][3] = { { 0, 0, 10 }, { 10, 0, 10 }, { 0, 10, 10 } };
	float const wall_px[3][3] = { { 10, 0, 0 }, { 10, 10, 0 }, { 10, 0, 10 } };
	float const wall_ny[3][3] = { { 0, -10, 0 }, { 10, -10, 0 }, { 0, -10, 10 } };
	for (float const zoom : { 1.0f, 2.5f }) {
		Check(ndc_det(roof[0], roof[1], roof[2], zoom) > 0.0f, "front-facing roof (+Z) is CCW in NDC (kept by CULL_CW)");
		Check(ndc_det(roof[0], roof[2], roof[1], zoom) < 0.0f, "back-facing floor (-Z) is CW in NDC (culled by CULL_CW)");
		Check(ndc_det(wall_px[0], wall_px[1], wall_px[2], zoom) > 0.0f, "front-facing wall (+X) is CCW in NDC");
		Check(ndc_det(wall_px[0], wall_px[2], wall_px[1], zoom) < 0.0f, "back-facing wall (-X) is CW in NDC");
		Check(ndc_det(wall_ny[0], wall_ny[1], wall_ny[2], zoom) > 0.0f, "front-facing wall (-Y) is CCW in NDC");
		Check(ndc_det(wall_ny[0], wall_ny[2], wall_ny[1], zoom) < 0.0f, "back-facing wall (+Y) is CW in NDC");
	}

	// 2. Deterministic coplanar tie-breaker bounds, hardware LSB separation, and cross-pass consistency.
	constexpr int TIERS = 5;
	constexpr float STEP = 0.0045f;
	constexpr float MAX_BIAS = float(TIERS - 1) * STEP;
	Check(MAX_BIAS < 0.02f, "coplanar tie-breaker stays strictly below 0.02 key units");

	// VIEW_WORLD (D32F and D24S8 around depth 0.5): adjacent tiers strictly quantize to distinct depth values.
	float const base_key = 32768.0f - 240.0f - 1.15470054f * 12.0f;
	for (int t = 0; t + 1 < TIERS; ++t) {
		float const d0 = (base_key - float(t) * STEP + 0.25f) / 65535.0f;
		float const d1 = (base_key - float(t + 1) * STEP + 0.25f) / 65535.0f;
		Check(d1 < d0, "higher tie-breaker tier produces strictly smaller VIEW_WORLD depth");
		uint32_t const q0 = uint32_t(std::floor(double(d0) * 16777215.0 + 0.5));
		uint32_t const q1 = uint32_t(std::floor(double(d1) * 16777215.0 + 0.5));
		Check(q1 < q0, "adjacent tiers land on strictly distinct D24S8 depth steps in VIEW_WORLD");
	}

	// VIEW_ZOOM (D24S8 slab): adjacent tiers strictly exceed the 2/16777215 pass-2 offset, so the same
	// triangle wins in prepass, VIEW_WORLD color, VIEW_MATERIAL, and VIEW_ZOOM pass 1 & pass 2.
	for (float const keys_span : { 500.0f, 1500.0f, 4000.0f }) {
		float const key_scale = 0.96f / keys_span;
		float const slab = 0.88f / 4.0f;
		float const offset = 0.88f - slab;
		float const pass2_eps = 2.0f / 16777215.0f;
		float const z_tier0 = (0.5f + (0.0f - 0.0f) * key_scale) * slab + offset;
		float const z_tier1 = (0.5f + (0.0f - STEP) * key_scale) * slab + offset;
		Check(z_tier1 < z_tier0, "higher tie-breaker tier wins VIEW_ZOOM pass 1");
		Check(z_tier1 - pass2_eps < z_tier1, "winning tier passes VIEW_ZOOM pass 2 against its own depth");
		Check(z_tier0 - pass2_eps > z_tier1, "losing tier strictly fails VIEW_ZOOM pass 2 against winning tier depth");
	}

	// 3. 2D SAT coplanar overlap detector: separates exact duplicates and partial overlaps while ignoring edge-touching quads.
	auto sat_overlap = [](
		float ax0, float ay0, float ax1, float ay1, float ax2, float ay2,
		float bx0, float by0, float bx1, float by1, float bx2, float by2) {
		constexpr float eps = 1.0e-3f;
		float const px[6] = { ax0, ax1, ax2, bx0, bx1, bx2 };
		float const py[6] = { ay0, ay1, ay2, by0, by1, by2 };
		for (int tri = 0; tri < 2; ++tri) {
			int const o = tri * 3;
			for (int e = 0; e < 3; ++e) {
				int const i0 = o + e;
				int const i1 = o + ((e + 1) % 3);
				float nx = -(py[i1] - py[i0]);
				float ny = (px[i1] - px[i0]);
				float const len = std::sqrt(nx * nx + ny * ny);
				if (len < 1.0e-6f) continue;
				nx /= len;
				ny /= len;
				float const alo = std::min({ nx * ax0 + ny * ay0, nx * ax1 + ny * ay1, nx * ax2 + ny * ay2 });
				float const ahi = std::max({ nx * ax0 + ny * ay0, nx * ax1 + ny * ay1, nx * ax2 + ny * ay2 });
				float const blo = std::min({ nx * bx0 + ny * by0, nx * bx1 + ny * by1, nx * bx2 + ny * by2 });
				float const bhi = std::max({ nx * bx0 + ny * by0, nx * bx1 + ny * by1, nx * bx2 + ny * by2 });
				if (ahi <= blo + eps || bhi <= alo + eps) return false;
			}
		}
		return true;
	};
	Check(sat_overlap(0, 0, 10, 0, 0, 10, 0, 0, 10, 0, 0, 10), "exact duplicate coplanar triangles overlap");
	Check(sat_overlap(0, 0, 10, 0, 0, 10, 2, 2, 12, 2, 2, 12), "partially overlapping coplanar triangles overlap");
	Check(!sat_overlap(0, 0, 10, 0, 10, 10, 0, 0, 10, 10, 0, 10), "adjacent triangles sharing a quad diagonal do not overlap");
}

// Six outward squares of a box from a corner; one bit of `without` leaves a side out: +x, -x, +y, -y, +z, -z.
void Add_Box(std::vector<float> & places, std::vector<uint32_t> & nodes, std::vector<uint32_t> & triangles, float x, float y, float z, float size,
	uint32_t node, unsigned without)
{
	for (int side = 0; side < 6; ++side) {
		if ((without >> side) & 1u) continue;

		int const axis = side / 2;
		bool const far_side = (side % 2) == 0;
		uint32_t const first = uint32_t(nodes.size());
		for (int c = 0; c < 4; ++c) {
			float p[3] = {};
			p[axis] = far_side ? size : 0.0f;
			p[(axis + 1) % 3] = (c == 1 || c == 2) ? size : 0.0f;
			p[(axis + 2) % 3] = (c >= 2) ? size : 0.0f;
			places.insert(places.end(), { x + p[0], y + p[1], z + p[2] });
			nodes.push_back(node);
		}
		for (uint32_t const i : { 0u, 1u, 2u, 0u, 2u, 3u }) triangles.push_back(first + (far_side ? i : (4u - i) % 4u));
	}
}


void Test_Backs(void)
{
	std::vector<float> places;
	std::vector<uint32_t> nodes, triangles;
	auto shows = [&](unsigned body, bool part, unsigned part_without) {
		places.clear();
		nodes.clear();
		triangles.clear();
		Add_Box(places, nodes, triangles, 0.0f, 0.0f, 0.0f, 40.0f, 0u, body);
		if (part) Add_Box(places, nodes, triangles, 10.0f, 10.0f, 40.0f, 12.0f, 1u, part_without);
		return GpuMeshBacks::Shows(places, nodes, triangles);
	};
	Check(!shows(0u, false, 0u), "a closed box shows no backs");
	Check(shows(16u, false, 0u), "a box without its lid shows its inside");
	Check(!shows(32u, false, 0u), "a missing floor is not seen from the game's view");
	Check(!shows(2u, false, 0u) && shows(1u, false, 0u), "only a side that faces the viewer is missed");
	Check(!shows(0u, true, 0u), "a closed part on a closed body shows no backs");
	Check(shows(0u, true, 2u), "a part that turns shows the side it lacks sooner or later");
	Check(!shows(0u, true, 32u), "a part open below is not looked into");

	// One sheet, turned to the viewer and away.
	places = { 0.0f, 0.0f, 0.0f, 20.0f, 0.0f, 0.0f, 0.0f, 20.0f, 0.0f };
	nodes = { 0u, 0u, 0u };
	triangles = { 0u, 1u, 2u };
	Check(GpuMeshBacks::Share(places, triangles, GpuMeshBacks::VIEWER, GpuMeshBacks::BODY_PICTURE) == 0.0f, "a sheet turned to the viewer is its front");
	std::swap(triangles[1], triangles[2]);
	Check(GpuMeshBacks::Share(places, triangles, GpuMeshBacks::VIEWER, GpuMeshBacks::BODY_PICTURE) == 1.0f, "turned away it is all back");
}

void Test_Mip_Drop_And_Align64K(void)
{
	using namespace GpuMeshFormat;
	Check(Align_64K(0u) == 0u, "Align_64K(0) == 0");
	Check(Align_64K(1u) == 65536u, "Align_64K(1) == 64 KB");
	Check(Align_64K(65535u) == 65536u, "Align_64K(65535) == 64 KB");
	Check(Align_64K(65536u) == 65536u, "Align_64K(65536) == 64 KB");
	Check(Align_64K(65537u) == 131072u, "Align_64K(65537) == 128 KB");
	Check(Align_64K(Mip_Chain_Bytes_Fmt(2048, 2048, TEXFMT_BC7)) == 86u * 65536u, "2048 BC7 chain aligns to 86 x 64 KB");
	Check(Align_64K(Mip_Chain_Bytes_Fmt(1024, 1024, TEXFMT_BC7)) == 22u * 65536u, "1024 BC7 chain aligns to 22 x 64 KB");

	size_t off = 0u, keep = 0u;
	int nw = 0, nh = 0;
	Check(Drop_Mip_Levels(2048, 2048, TEXFMT_BC7, 1, off, nw, nh, keep) == 1, "2048 BC7 skips 1 mip");
	Check(nw == 1024 && nh == 1024 && off == Level_Bytes(2048, 2048, TEXFMT_BC7), "2048 BC7 skip 1 dims & offset");
	Check(keep == Mip_Chain_Bytes_Fmt(1024, 1024, TEXFMT_BC7) && off + keep == Mip_Chain_Bytes_Fmt(2048, 2048, TEXFMT_BC7), "2048 BC7 skip 1 exact tail bytes");

	Check(Drop_Mip_Levels(2048, 2048, TEXFMT_BC7, 2, off, nw, nh, keep) == 2 && nw == 512 && nh == 512
		&& keep == Mip_Chain_Bytes_Fmt(512, 512, TEXFMT_BC7), "2048 BC7 skip 2");
	Check(Drop_Mip_Levels(2048, 1024, TEXFMT_BC7, 1, off, nw, nh, keep) == 1 && nw == 1024 && nh == 512
		&& off + keep == Mip_Chain_Bytes_Fmt(2048, 1024, TEXFMT_BC7), "non-square 2048x1024 BC7 skip 1");
	// Small BC7 tail guard: 16x8 can skip once to 8x4, must stop before 4x2 so top level stays >= 4x4.
	Check(Drop_Mip_Levels(16, 8, TEXFMT_BC7, 5, off, nw, nh, keep) == 1 && nw == 8 && nh == 4
		&& keep == Mip_Chain_Bytes_Fmt(8, 4, TEXFMT_BC7), "16x8 BC7 stops at 8x4 keeping 4x2/2x1/1x1 tails");
	Check(Drop_Mip_Levels(4, 4, TEXFMT_BC7, 2, off, nw, nh, keep) == 0 && nw == 4 && nh == 4, "4x4 BC7 cannot drop further");
	Check(Drop_Mip_Levels(12, 12, TEXFMT_BC7, 1, off, nw, nh, keep) == 0 && nw == 12 && nh == 12, "12x12 BC7 stops before non-multiple-of-4 6x6");
	Check(Drop_Mip_Levels(24, 24, TEXFMT_BC7, 3, off, nw, nh, keep) == 1 && nw == 12 && nh == 12
		&& off + keep == Mip_Chain_Bytes_Fmt(24, 24, TEXFMT_BC7), "24x24 BC7 drops once to 12x12 then stops");
	Check(Drop_Mip_Levels(1024, 1024, TEXFMT_BC1, 1, off, nw, nh, keep) == 1 && nw == 512 && nh == 512
		&& keep == Mip_Chain_Bytes_Fmt(512, 512, TEXFMT_BC1), "BC1 skip 1 exact");
	Check(Drop_Mip_Levels(1024, 1024, TEXFMT_BC3, 1, off, nw, nh, keep) == 1 && nw == 512 && nh == 512
		&& keep == Mip_Chain_Bytes_Fmt(512, 512, TEXFMT_BC3), "BC3 skip 1 exact");
	Check(Drop_Mip_Levels(16, 8, TEXFMT_RGBA8, 4, off, nw, nh, keep) == 4 && nw == 1 && nh == 1
		&& keep == 4u && off + keep == Mip_Chain_Bytes_Fmt(16, 8, TEXFMT_RGBA8), "RGBA8 drops cleanly to 1x1");
}

void Test_Prefix_Validation(void)
{
	auto good = Make_Valid_Tsm();
	GpuMeshFormat::Layout lay;
	Check(GpuMeshFormat::Parse_Header_Layout(good.data(), GpuMeshFormat::HEADER_BYTES, good.size(), lay), "header parses against full size");
	Check(GpuMeshFormat::Validate_Geometry_Prefix(good.data(), lay.AlbedoOffset, lay), "prefix validates without reading textures");
	Check(!GpuMeshFormat::Validate_Geometry_Prefix(good.data(), lay.AlbedoOffset - 1u, lay), "truncated prefix rejected");
	Check(!GpuMeshFormat::Parse_Header_Layout(good.data(), GpuMeshFormat::HEADER_BYTES, good.size() - 1u, lay), "wrong full size rejected");
	auto bad_idx = good;
	uint32_t oob = 99u;
	std::memcpy(bad_idx.data() + lay.IndicesOffset, &oob, sizeof(oob));
	Check(!GpuMeshFormat::Validate_Geometry_Prefix(bad_idx.data(), lay.AlbedoOffset, lay), "prefix rejects OOB index");
}

void Test_Texel_Density(void)
{
	using namespace GpuMeshFormat;
	float const rest[1][3] = { { 0.0f, 0.0f, 0.0f } };
	// Right triangle of size 10x10 mesh units; UV span u_span x u_span on a 2048x2048 map.
	// Texels per 1x unit = u_span * 2048 / 10.
	auto make_quad = [](float size, float u_span, std::vector<Vertex> & v, std::vector<uint32_t> & idx) {
		uint32_t const base = uint32_t(v.size());
		v.push_back({ { 0, 0, 0 }, { 0, 0, 1 }, { 0, 0 }, 0u });
		v.push_back({ { size, 0, 0 }, { 0, 0, 1 }, { u_span, 0 }, 0u });
		v.push_back({ { size, size, 0 }, { 0, 0, 1 }, { u_span, u_span }, 0u });
		v.push_back({ { 0, size, 0 }, { 0, 0, 1 }, { 0, u_span }, 0u });
		idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
	};
	// 1) Normal building wall: 10 mesh units covering 0.05 UV of 2048 = 10.24 texels/1x-px -> at 8x/-0.45 reads mip 0.
	{
		std::vector<Vertex> v;
		std::vector<uint32_t> idx;
		make_quad(10.0f, 0.05f, v, idx);
		TexelDensity const d = Measure_Texel_Density(v.data(), v.size(), idx.data(), idx.size(), rest, 1u, 2048, 2048, 8.0f, -0.45f, 16.0f, true, true);
		Check(d.SkipLevels == 0, "10.24 texels/1x-px keeps mip 0");
		Check(std::fabs(d.MedianTexels - 1.28f) < 0.02f, "median texels per 8x pixel matches 10.24 / 8");
	}
	// 2) Oversampled mesh: 10 mesh units covering 0.20 UV of 2048 = 40.96 texels/1x-px -> 5.12 texels/8x-px -> lod 2.36 - 0.45 = 1.91 -> skips 1 level.
	{
		std::vector<Vertex> v;
		std::vector<uint32_t> idx;
		make_quad(10.0f, 0.20f, v, idx);
		TexelDensity const d = Measure_Texel_Density(v.data(), v.size(), idx.data(), idx.size(), rest, 1u, 2048, 2048, 8.0f, -0.45f, 16.0f, true, true);
		Check(d.SkipLevels == 1, "40.96 texels/1x-px skips mip 0 safely");
	}
	// 3) Mostly oversampled (99% area), but one real quad needs mip 0 -> must keep mip 0.
	{
		std::vector<Vertex> v;
		std::vector<uint32_t> idx;
		make_quad(100.0f, 2.0f, v, idx);	// 40.96 texels/1x-px, area 10000
		make_quad(1.0f, 0.004f, v, idx);	// 8.192 texels/1x-px, area 1 (each tri 0.5 >= MIN_SIG_AREA)
		TexelDensity const d = Measure_Texel_Density(v.data(), v.size(), idx.data(), idx.size(), rest, 1u, 2048, 2048, 8.0f, -0.45f, 16.0f, true, true);
		Check(d.SkipLevels == 0, "keeps mip 0 if even a few real triangles need it");
		Check(d.MedianTexels > 4.0f && d.P95Texels > 4.0f, "area-weighted median/p95 reflect dominant surface");
	}
}

void Test_Cache_Budget_And_Pressure(void)
{
	using namespace GpuMeshCache;
	// 1. Pending load priority: Urgent > non-spare > spare.
	{
		PendingMeta metas[4] = {
			{ 100u, 5u, 1u, false, true },	// spare
			{ 90u, 1u, 2u, false, false },	// normal
			{ 100u, 1u, 3u, false, false },	// newer normal
			{ 50u, 1u, 4u, true, false },	// urgent wreck
		};
		Check(Pick_Next_Load(metas, 4u) == 3, "urgent wreck jumps ahead of all other loads");
		metas[3].Urgent = false;
		Check(Pick_Next_Load(metas, 4u) == 2, "newest non-spare beats older normal and newer spare");
		metas[1].IsSpare = true;
		metas[2].IsSpare = true;
		metas[3].IsSpare = true;
		Check(Pick_Next_Load(metas, 4u) == 0, "among spares, newest/most-requested wins");
	}

	// 2. Tiered eviction: speculative never-drawn -> never-drawn -> drawn; pinned never evicted.
	{
		ResidentMeta r[4] = {
			{ 10u, 100u, true, false, false, false },	// drawn, oldest
			{ 50u, 100u, true, false, true, false },	// never-drawn (non-speculative)
			{ 80u, 100u, true, false, true, true },		// speculative never-drawn, newest
			{ 99u, 100u, true, true, true, true },		// pinned
		};
		Check(Pick_Evict_Victim(r, 4u, 100u, 10u, 10u, 5u) == 2, "speculative never-drawn evicted first");
		r[2].Valid = false;
		Check(Pick_Evict_Victim(r, 4u, 100u, 10u, 10u, 5u) == 1, "non-speculative never-drawn evicted before drawn");
		r[1].Valid = false;
		Check(Pick_Evict_Victim(r, 4u, 100u, 10u, 10u, 5u) == 0, "drawn model evicted last when idle");
		r[0].Valid = false;
		Check(Pick_Evict_Victim(r, 4u, 100u, 10u, 10u, 5u) == -1, "pinned model is never evicted");
	}

	// 3. Budget thresholds & spare room cap.
	constexpr int64_t GB = int64_t(1) << 30;
	constexpr size_t MB = size_t(1) << 20;
	Check(Compact_Aux_Maps_For_Budget(8 * GB) && Compact_Aux_Maps_For_Budget(12 * GB), "<= 12 GB drops 2048 aux mip 0");
	Check(!Compact_Aux_Maps_For_Budget(12 * GB + 1) && !Compact_Aux_Maps_For_Budget(16 * GB) && !Compact_Aux_Maps_For_Budget(0), "> 12 GB or unknown keeps 2048 aux mip 0");
	Check(!Has_Large_Card_Budget(8 * GB) && !Has_Large_Card_Budget(12 * GB), "8/12 GB cards do not have large-card preload budget");
	Check(Has_Large_Card_Budget(14 * GB) && Has_Large_Card_Budget(22 * GB), "16+ GB cards have large-card preload budget");
	Check(Has_Spare_Room(0u, 2u, 1000 * MB, 256 * MB, 2048 * MB, 128 * MB, SPECULATIVE_BUDGET_BYTES, false, SPECULATIVE_SPARE_MARGIN), "spare allowed when under cap minus margin");
	Check(!Has_Spare_Room(0u, 2u, 1000 * MB, 256 * MB, 2048 * MB, SPECULATIVE_BUDGET_BYTES - 16 * MB, SPECULATIVE_BUDGET_BYTES, false, SPECULATIVE_SPARE_MARGIN), "spare stops within churn margin of 256 MB cap");
	Check(!Has_Spare_Room(0u, 2u, 1000 * MB, 256 * MB, 2048 * MB, SPECULATIVE_BUDGET_BYTES, SPECULATIVE_BUDGET_BYTES, false), "spare stops at 256 MB unseen cap");
	Check(!Has_Spare_Room(0u, 2u, 1000 * MB, 256 * MB, 2048 * MB, 0u, SPECULATIVE_BUDGET_BYTES, true), "spare stops under card pressure");

	// 4. Card-pressure budget growth, settle time, sustained high-free release, and heap-step stability.
	{
		PressureState st;
		size_t const base = 2048 * MB;
		int64_t const low = Low_Free_Watermark(8 * GB);		// 1024 MB
		int64_t const high = High_Free_Watermark(8 * GB);	// 1536 MB
		// Plenty free (12 GB free on 24 GB card): unchanged.
		Check(Update_Pressure_Budget(st, 10u, 24 * GB, 12 * GB, 5500 * MB, 2000 * MB) == 5500 * MB && !st.Active, "plenty free leaves budget unchanged");
		// 8 GB card with 512 MB free (< 1024 MB low watermark): enters pressure and lowers budget below current models.
		size_t const lim1 = Update_Pressure_Budget(st, 20u, 8 * GB, 8 * GB - 512 * int64_t(MB), base, 1500 * MB);
		Check(st.Active && lim1 < 1500 * MB && lim1 >= MIN_PRESSURE_BUDGET_BYTES, "low card free lowers model budget");
		// In-flight release prevents over-lowering before DXGI reports lower usage, even if a 256 MB heap is allocated meanwhile.
		Note_Pressure_Release(st, 21u, 800 * MB);
		size_t const lim2 = Update_Pressure_Budget(st, 25u, 8 * GB, 8 * GB - 512 * int64_t(MB) + 256 * int64_t(MB), base, 700 * MB);
		Check(st.Active && lim2 == lim1, "in-flight releases survive upward heap step and avoid double-lowering");
		// Free climbs into deadband [1024 MB, 1536 MB): stays active without oscillating.
		size_t const lim3 = Update_Pressure_Budget(st, 30u, 8 * GB, 8 * GB - 1200 * int64_t(MB), base, 700 * MB);
		Check(st.Active && lim3 == lim1, "hysteresis deadband holds steady without oscillation");
		// Free jumps above high_free (1608 MB, as in run 2 pic 169): growth must wait for PRESSURE_SETTLE_FRAMES.
		// LastAdjustPicture was 20, so force a fresh lower at pic 40 first to test settle delay cleanly.
		PressureState sg;
		size_t const g0 = Update_Pressure_Budget(sg, 100u, 8 * GB, 8 * GB - 800 * int64_t(MB), base, 1500 * MB);
		Check(sg.Active && g0 < 1500 * MB, "pressure enters cleanly for settle-time test");
		int64_t const used_1608_free = 8 * GB - 1608 * int64_t(MB);
		for (unsigned f = 101u; f < 100u + PRESSURE_SETTLE_FRAMES; ++f) {
			size_t const wait_lim = Update_Pressure_Budget(sg, f, 8 * GB, used_1608_free, base, 1094 * MB);
			Check(sg.Active && wait_lim == g0, "growth waits for PRESSURE_SETTLE_FRAMES before raising limit");
		}
		// At settle step: Limit = min(base, models + (free - low)/2) = 1094 + (1608 - 1024)/2 = 1386 MB (NOT ratcheting to 2048 MB).
		size_t const expected_grown = 1094 * MB + size_t((1608 * int64_t(MB) - low) / 2);
		size_t const g1 = Update_Pressure_Budget(sg, 100u + PRESSURE_SETTLE_FRAMES, 8 * GB, used_1608_free, base, 1094 * MB);
		Check(sg.Active && g1 == expected_grown, "settled growth uses models + (free - low)/2");
		// Repeated settle steps at the same free/models must NOT ratchet Limit up toward base.
		for (unsigned f = 105u; f <= 160u; ++f) {
			size_t const gn = Update_Pressure_Budget(sg, f, 8 * GB, used_1608_free, base, 1094 * MB);
			Check(sg.Active && gn == expected_grown, "growth does not ratchet past models + (free - low)/2");
		}
		// Even when free jumps high enough that Limit reaches base_budget, Active (and SPARE-off) stays true until PRESSURE_RELEASE_FRAMES.
		int64_t const used_3000_free = 8 * GB - 3000 * int64_t(MB);
		size_t const g_base = Update_Pressure_Budget(sg, 170u, 8 * GB, used_3000_free, base, 1200 * MB);
		Check(sg.Active && g_base == base, "reaching base limit does not immediately re-enable SPARE");
		Check(!Has_Spare_Room(0u, 2u, 1200 * MB, 256 * MB, base, 0u, SPECULATIVE_BUDGET_BYTES, sg.Active), "SPARE stays off while pressure is held");
		// A 512 MB heap allocation dipping free below high_free resets the release countdown without turning Active off.
		int64_t const dip_used = 8 * GB - (high - 64 * int64_t(MB));
		Update_Pressure_Budget(sg, 300u, 8 * GB, dip_used, base, 1200 * MB);
		Check(sg.Active && sg.LastBelowHighPicture == 300u, "dip below high_free resets release timer");
		// Stay above high_free for PRESSURE_RELEASE_FRAMES - 1 pictures: still active.
		for (unsigned f = 301u; f < 300u + PRESSURE_RELEASE_FRAMES; ++f) {
			Update_Pressure_Budget(sg, f, 8 * GB, used_3000_free, base, 1200 * MB);
		}
		Check(sg.Active, "pressure remains active one picture before PRESSURE_RELEASE_FRAMES");
		// At picture 300 + PRESSURE_RELEASE_FRAMES: releases cleanly to base budget and re-enables SPARE.
		size_t const released = Update_Pressure_Budget(sg, 300u + PRESSURE_RELEASE_FRAMES, 8 * GB, used_3000_free, base, 1200 * MB);
		Check(!sg.Active && released == base, "sustained high free for PRESSURE_RELEASE_FRAMES releases pressure");
		Check(Has_Spare_Room(0u, 2u, 1200 * MB, 256 * MB, base, 0u, SPECULATIVE_BUDGET_BYTES, sg.Active), "SPARE resumes once pressure releases");
	}

	// 5. Unseen speculative share emptying: two-pass SPARE -> AHEAD eviction, plus AHEAD-only ageing (never SPARE).
	{
		ResidentMeta r[5] = {
			{ 100u, 20 * MB, true, false, true, true, false },	// never-drawn AHEAD, oldest (idle 1900)
			{ 200u, 20 * MB, true, false, true, true, true },	// never-drawn SPARE, older (idle 1800)
			{ 1950u, 20 * MB, true, false, true, true, false },	// never-drawn AHEAD, recently refreshed (idle 50)
			{ 50u, 20 * MB, true, false, false, false, false },	// drawn model (not speculative)
			{ 50u, 20 * MB, true, true, true, true, false },	// pinned AHEAD (e.g. WRECK_QUEUED)
		};
		// Pass 1 prefers stale SPARE (index 1) over even older AHEAD (index 0).
		Check(Pick_Speculative_Victim(r, 5u, 2000u, 300u) == 1, "speculative eviction pass 1 evicts stale SPARE first");
		// Once no SPARE remains, pass 2 evicts stale never-drawn AHEAD (index 0), skipping fresh AHEAD (index 2) and pinned (index 4).
		r[1].Valid = false;
		Check(Pick_Speculative_Victim(r, 5u, 2000u, 300u) == 0, "speculative eviction pass 2 evicts stale unseen AHEAD");
		r[0].Valid = false;
		Check(Pick_Speculative_Victim(r, 5u, 2000u, 300u) == -1, "recently refreshed AHEAD and pinned models are kept");

		// Idle ageing: ages out unrequested unseen AHEAD (>= 1800 frames) when share >= cap - margin, never ages SPARE.
		r[0].Valid = true;
		r[1].Valid = true;	// SPARE with idle 1800 (and even idle 5000 below) must NEVER be aged out.
		size_t const at_margin = SPECULATIVE_BUDGET_BYTES - SPECULATIVE_SPARE_MARGIN;
		Check(Pick_Aged_Ahead_Victim(r, 5u, 2000u, at_margin, SPECULATIVE_BUDGET_BYTES, SPECULATIVE_SPARE_MARGIN) == 0,
			"aged AHEAD victim selected when unseen share >= cap - margin");
		Check(Pick_Aged_Ahead_Victim(r, 5u, 2000u, at_margin - 1u, SPECULATIVE_BUDGET_BYTES, SPECULATIVE_SPARE_MARGIN) == -1,
			"no ageing once unseen share falls below cap - margin");
		r[0].Valid = false;
		// At picture 5000, r[2] (AHEAD, LastUsed=1950) has aged out (>= 1800) and is picked; once gone, r[1] (SPARE, idle 4800) is still never aged out.
		Check(Pick_Aged_Ahead_Victim(r, 5u, 5000u, at_margin, SPECULATIVE_BUDGET_BYTES, SPECULATIVE_SPARE_MARGIN) == 2,
			"other unseen AHEAD model ages out once idle >= 1800");
		r[2].Valid = false;
		Check(Pick_Aged_Ahead_Victim(r, 5u, 5000u, at_margin, SPECULATIVE_BUDGET_BYTES, SPECULATIVE_SPARE_MARGIN) == -1,
			"SPARE models are never aged out by idle AHEAD ageing");
	}

	// 6. Eviction target of a visible load under pressure vs AHEAD vs end-of-picture idle pass.
	{
		size_t const base = 2048 * MB;
		size_t const lowered = 1097 * MB;
		size_t const incoming = 5 * MB;
		// Visible (NOW) / wreck load under pressure: capped at active_budget + NOW_PRESSURE_HEADROOM_BYTES (256 MB),
		// preventing 8 GB cards from bypassing _Pressure.Limit back up to base_budget.
		Check(Now_Budget_Ceiling(lowered, base) == lowered + NOW_PRESSURE_HEADROOM_BYTES,
			"NOW pressure ceiling caps growth at active_budget + 256 MB");
		Check(Evict_Target_Bytes(lowered, base, incoming, true) == lowered + NOW_PRESSURE_HEADROOM_BYTES - incoming,
			"visible load under pressure targets min(base, active + 256 MB) - incoming");
		// When active_budget is within 256 MB of base_budget, ceiling stops at base_budget.
		size_t const near_base = base - 100 * MB;
		Check(Now_Budget_Ceiling(near_base, base) == base,
			"NOW pressure ceiling clamps at base_budget when active is within 256 MB");
		// AHEAD load under pressure: targets lowered - incoming.
		Check(Evict_Target_Bytes(lowered, base, incoming, false) == lowered - incoming,
			"AHEAD load under pressure targets active_budget - incoming");
		// End-of-picture idle pass (incoming == 0): targets lowered active budget.
		Check(Evict_Target_Bytes(lowered, base, 0u, false) == lowered,
			"end-of-picture idle pass targets lowered pressure budget");
		// Clamp at zero when incoming exceeds budget.
		Check(Evict_Target_Bytes(lowered, base, base + MB, true) == 0u,
			"eviction target clamps at zero when incoming exceeds budget");
	}

	// 7. UniqueReclaimableBytes-weighted eviction inside a tier (shared-only deferred behind unique).
	{
		ResidentMeta r[3] = {
			{ 10u, 10 * MB, true, false, false, false, false, 0u, 0u },			// oldest, fully shared (0 unique)
			{ 50u, 10 * MB, true, false, false, false, false, 2 * MB, 0u },		// idle 51, 2 MB unique (score 102)
			{ 70u, 10 * MB, true, false, false, false, false, 8 * MB, 0u },		// idle 31, 8 MB unique (score 248)
		};
		Check(Pick_Evict_Victim(r, 3u, 100u, 10u, 10u, 10u) == 2,
			"UniqueReclaimableBytes weighting picks highest (idle+1)*unique victim over shared-only");
		r[2].Valid = false;
		Check(Pick_Evict_Victim(r, 3u, 100u, 10u, 10u, 10u) == 1,
			"unique-VRAM model still beats older shared-only model");
		r[1].Valid = false;
		Check(Pick_Evict_Victim(r, 3u, 100u, 10u, 10u, 10u) == 0,
			"falls back to pure LRU when only shared-only models remain");
	}

	// 8. Mip-demotion eviction (Pick_Mip_Demote_Victim) for D3D12 tiled textures.
	{
		ResidentMeta r[4] = {
			{ 10u, 1 * MB, true, false, false, false, false, 1 * MB, 0u },			// no demotable high mips -> skipped
			{ 20u, 1 * MB, true, false, false, false, false, 1 * MB, 4 * MB },		// drawn, idle 81 * 4 MB = 324
			{ 60u, 1 * MB, true, false, false, false, false, 1 * MB, 12 * MB },		// drawn, idle 41 * 12 MB = 492
			{ 80u, 1 * MB, true, false, true, true, true, 1 * MB, 2 * MB },			// speculative unseen -> tier 2 wins first
		};
		Check(Pick_Mip_Demote_Victim(r, 4u, 100u, 10u, 10u, 5u) == 3,
			"mip demotion picks speculative never-drawn tier first");
		r[3].DemotableMipBytes = 0u;
		Check(Pick_Mip_Demote_Victim(r, 4u, 100u, 10u, 10u, 5u) == 2,
			"mip demotion within drawn tier picks highest (idle+1)*DemotableMipBytes");
		r[2].DemotableMipBytes = 0u;
		Check(Pick_Mip_Demote_Victim(r, 4u, 100u, 10u, 10u, 5u) == 1,
			"mip demotion picks remaining demotable drawn model");
		r[1].DemotableMipBytes = 0u;
		Check(Pick_Mip_Demote_Victim(r, 4u, 100u, 10u, 10u, 5u) == -1,
			"mip demotion returns -1 once no high mips remain");
	}

	// 9. Tier-scaled 3D model and speculative VRAM budgets (4K vs 1080p on 8 GB, and 12/16/24 GB tiers).
	{
		Check(Tier_Model_Vram_Budget(int64_t(7168) * int64_t(MB), 2160) == 1664u * MB, "8 GB 4K model budget = 1664 MB");
		Check(Tier_Model_Vram_Budget(int64_t(7168) * int64_t(MB), 1080) == 2048u * MB, "8 GB 1080p model budget = 2048 MB");
		Check(Tier_Model_Vram_Budget(int64_t(11264) * int64_t(MB), 2160) == 2560u * MB, "12 GB model budget = 2560 MB");
		Check(Tier_Model_Vram_Budget(int64_t(15360) * int64_t(MB), 2160) == 3840u * MB, "16 GB model budget = 3840 MB");
		Check(Tier_Model_Vram_Budget(int64_t(22528) * int64_t(MB), 2160) == 6144u * MB, "24 GB model budget = 6144 MB");

		Check(Tier_Speculative_Budget(int64_t(7168) * int64_t(MB), 2160) == 128u * MB, "8 GB 4K speculative budget = 128 MB");
		Check(Tier_Speculative_Budget(int64_t(7168) * int64_t(MB), 1080) == 256u * MB, "8 GB 1080p speculative budget = 256 MB");
		Check(Tier_Speculative_Budget(int64_t(11264) * int64_t(MB), 2160) == 256u * MB, "12 GB speculative budget = 256 MB");
		Check(Tier_Speculative_Budget(int64_t(15360) * int64_t(MB), 2160) == 768u * MB, "16 GB speculative budget = 768 MB");
		Check(Tier_Speculative_Budget(int64_t(22528) * int64_t(MB), 2160) == 1536u * MB, "24 GB speculative budget = 1536 MB");
	}
}

void Test_ModelAhead_And_MissionPreload(void)
{
	ModelAhead::Round r;
	r.Begin(1.0, 0, 0, 1000, 1000);
	r.Add(0, 100, 5.0f, false, false);	// far undamaged body (tier 3)
	r.Add(1, 101, 4.0f, true, false);	// far damaged (tier 2)
	r.Add(2, 102, 1.5f, false, false);	// near undamaged body (tier 1)
	r.Add(2, 202, 1.5f, false, true);	// near undamaged damage-ahead (tier 4, after far standing bodies)
	r.Add(3, 103, 1.8f, true, false);	// near damaged (tier 0)
	r.Add(4, 104, 0.5f, false, false);	// closer near undamaged body (tier 1)
	r.Add(4, 204, 0.5f, false, true);	// closer near undamaged damage-ahead (tier 4)
	r.Arrange();
	std::vector<int> ids;
	r.Go_On([&](ModelAhead::Spot const & s) { ids.push_back(s.Id); return true; });
	Check(ids.size() == 7u && ids[0] == 103 && ids[1] == 104 && ids[2] == 102 && ids[3] == 101 && ids[4] == 100 && ids[5] == 204 && ids[6] == 202,
		"ModelAhead orders near+damaged, near bodies, far+damaged, far bodies, then near damage-ahead");
}

void Test_Tsm3_Format_And_Reader(void)
{
	using namespace GpuMeshFormat;

	auto make_tsm2_buf = [](uint16_t w, uint16_t h, uint32_t flags, uint8_t seed) {
		Header hdr;
		hdr.Magic = MAGIC;
		hdr.Version = VERSION_2;
		hdr.NodeCount = 1u;
		hdr.VertexCount = 3u;
		hdr.IndexCount = 3u;
		hdr.TexW = w;
		hdr.TexH = h;
		hdr.Flags = flags;

		Layout lay;
		Check(Compute_Uncompressed_Layout(hdr, lay), "synthetic TSM2 header computes valid layout");
		std::vector<uint8_t> buf(lay.TotalBytes, 0u);
		std::memcpy(buf.data(), &hdr, sizeof(hdr));
		NodeDesc nd = {};
		std::strcpy(nd.Name, "ROOT");
		nd.Parent = -1;
		std::memcpy(buf.data() + lay.NodesOffset, &nd, sizeof(nd));
		for (uint32_t i = 0; i < 3u; ++i) {
			Vertex v = {};
			v.Pos[0] = float(i);
			v.Pos[1] = float(seed & 7u);
			v.Normal[2] = 1.0f;
			v.Uv[0] = float(i) * 0.25f;
			v.Uv[1] = 0.5f;
			v.NodeIdx = 0u;
			std::memcpy(buf.data() + lay.VertsOffset + size_t(i) * VERTEX_BYTES, &v, sizeof(v));
		}
		uint32_t const idx[3] = { 0u, 1u, 2u };
		std::memcpy(buf.data() + lay.IndicesOffset, idx, sizeof(idx));
		size_t const geom_end = Geometry_Prefix_Bytes(lay);
		for (size_t i = geom_end; i < buf.size(); ++i) {
			buf[i] = uint8_t((i * 37u + seed * 13u) & 0xFFu);
		}
		return buf;
	};

	auto encode_tsm3 = [](std::vector<uint8_t> const & tsm2, char const * ref_name,
		std::vector<uint8_t> const * ref_payload, uint64_t override_hash = 0ull, bool use_override_hash = false) {
		Layout lay;
		Check(Parse_Header_Layout(tsm2.data(), HEADER_BYTES, tsm2.size(), lay), "encode_tsm3 input parses as TSM2");
		Header hdr = lay.Hdr;
		hdr.Version = VERSION_3;
		size_t const geom_end = Geometry_Prefix_Bytes(lay);
		size_t const geom_bytes = geom_end - HEADER_BYTES;
		size_t const payload_bytes = lay.TotalBytes - geom_end;

		std::vector<uint8_t> comp_geom;
		Check(ZstdFile::Compress(tsm2.data() + HEADER_BYTES, geom_bytes, comp_geom, 3), "compress TSM3 geometry");

		std::vector<uint8_t> comp_payload;
		Tsm3Desc desc;
		desc.UncompGeomBytes = uint32_t(geom_bytes);
		desc.CompGeomBytes = uint32_t(comp_geom.size());
		desc.UncompPayloadBytes = uint32_t(payload_bytes);

		if (payload_bytes > 0u) {
			if (ref_name != nullptr && ref_name[0] != '\0' && ref_payload != nullptr) {
				std::strncpy(desc.RefName, ref_name, sizeof(desc.RefName) - 1u);
				desc.RefName[sizeof(desc.RefName) - 1u] = '\0';
				desc.RefPayloadHash = use_override_hash
					? override_hash
					: ZstdFile::Hash_Fnv1a64(ref_payload->data(), ref_payload->size());
				Check(ZstdFile::Compress_With_Prefix(tsm2.data() + geom_end, payload_bytes,
					ref_payload->data(), ref_payload->size(), comp_payload, 3), "compress TSM3 payload with refPrefix");
			} else {
				Check(ZstdFile::Compress(tsm2.data() + geom_end, payload_bytes, comp_payload, 3), "compress TSM3 payload");
			}
			desc.CompPayloadBytes = uint32_t(comp_payload.size());
		}

		std::vector<uint8_t> out(HEADER_BYTES + TSM3_DESC_BYTES + comp_geom.size() + comp_payload.size());
		std::memcpy(out.data(), &hdr, sizeof(hdr));
		std::memcpy(out.data() + HEADER_BYTES, &desc, sizeof(desc));
		std::memcpy(out.data() + HEADER_BYTES + TSM3_DESC_BYTES, comp_geom.data(), comp_geom.size());
		if (!comp_payload.empty()) {
			std::memcpy(out.data() + HEADER_BYTES + TSM3_DESC_BYTES + comp_geom.size(), comp_payload.data(), comp_payload.size());
		}
		return out;
	};

	auto payload_of = [](std::vector<uint8_t> const & tsm2) {
		Layout lay;
		Check(Parse_Header_Layout(tsm2.data(), HEADER_BYTES, tsm2.size(), lay), "payload_of parses TSM2");
		size_t const geom_end = Geometry_Prefix_Bytes(lay);
		return std::vector<uint8_t>(tsm2.begin() + std::ptrdiff_t(geom_end), tsm2.end());
	};

	auto write_bytes = [](std::filesystem::path const & p, std::vector<uint8_t> const & b) {
		std::ofstream f(p, std::ios::binary | std::ios::trunc);
		f.write(reinterpret_cast<char const *>(b.data()), std::streamsize(b.size()));
		Check(bool(f), "write temp test file");
	};

	// 1. FLAG_NO_TEX and FLAG_HALF_AUX layout validation.
	{
		Layout lay;
		std::vector<uint8_t> const no_tex = make_tsm2_buf(0, 0, FLAG_NO_TEX, 1);
		Check(Validate_And_Parse(no_tex.data(), no_tex.size(), lay)
			&& lay.MapBytes == 0u && lay.AuxMapBytes == 0u && lay.AlbedoOffset == 0u && lay.MaskOffset == 0u
			&& lay.DetailOffset == 0u && lay.NightOffset == 0u,
			"FLAG_NO_TEX TSM2 validates with zero map offsets");
		Check(Validate_Geometry_Prefix(no_tex.data(), Geometry_Prefix_Bytes(lay), lay), "FLAG_NO_TEX geometry prefix validates");
		Check(!Validate_Geometry_Prefix(no_tex.data(), Geometry_Prefix_Bytes(lay) - 1u, lay), "truncated FLAG_NO_TEX geometry prefix rejected");
		Vertex const * const vptr = reinterpret_cast<Vertex const *>(no_tex.data() + lay.VertsOffset);
		uint32_t const * const iptr = reinterpret_cast<uint32_t const *>(no_tex.data() + lay.IndicesOffset);
		TexelDensity const td = Measure_Texel_Density(vptr, lay.Hdr.VertexCount, iptr, lay.Hdr.IndexCount, nullptr, lay.Hdr.NodeCount, 0, 0, 8.0f, 0.0f);
		Check(td.SkipLevels == 0 && td.MinTexels == 0.0f, "Measure_Texel_Density handles FLAG_NO_TEX 0x0 cleanly");

		Header bad = lay.Hdr;
		bad.TexW = 4u;
		bad.TexH = 4u;
		Check(!Compute_Uncompressed_Layout(bad, lay), "FLAG_NO_TEX rejects non-zero dimensions");
		bad = lay.Hdr;
		bad.Flags = FLAG_NO_TEX | FLAG_DETAIL;
		Check(!Compute_Uncompressed_Layout(bad, lay), "FLAG_NO_TEX rejects FLAG_DETAIL");
		bad.Flags = FLAG_NO_TEX | FLAG_NIGHT;
		Check(!Compute_Uncompressed_Layout(bad, lay), "FLAG_NO_TEX rejects FLAG_NIGHT");
		bad.Flags = FLAG_NO_TEX | FLAG_HALF_AUX;
		Check(!Compute_Uncompressed_Layout(bad, lay), "FLAG_NO_TEX rejects FLAG_HALF_AUX");

		// FLAG_HALF_AUX with 4 maps (Albedo 16x16 BC7, Mask/Detail/Night 8x8 BC7).
		uint32_t const half_flags = FLAG_PREMIPPED | FLAG_DETAIL | FLAG_NIGHT | FLAG_HALF_AUX | (uint32_t(TEXFMT_BC7) << TEXFMT_SHIFT);
		std::vector<uint8_t> const half_tsm2 = make_tsm2_buf(16, 16, half_flags, 2);
		Check(Validate_And_Parse(half_tsm2.data(), half_tsm2.size(), lay)
			&& lay.MapBytes == Mip_Chain_Bytes_Fmt(16, 16, TEXFMT_BC7)
			&& lay.AuxW == 8u && lay.AuxH == 8u
			&& lay.AuxMapBytes == Mip_Chain_Bytes_Fmt(8, 8, TEXFMT_BC7)
			&& lay.MaskOffset == lay.AlbedoOffset + lay.MapBytes
			&& lay.DetailOffset == lay.MaskOffset + lay.AuxMapBytes
			&& lay.NightOffset == lay.DetailOffset + lay.AuxMapBytes
			&& lay.TotalBytes == lay.NightOffset + lay.AuxMapBytes,
			"FLAG_HALF_AUX 4-map BC7 TSM2 layout offsets and AuxMapBytes match");

		// Reject FLAG_HALF_AUX when mip 0 cannot drop to valid BC block dims or on TSM1.
		Header bad_half = lay.Hdr;
		bad_half.TexW = 4u;
		bad_half.TexH = 4u;
		Check(!Compute_Uncompressed_Layout(bad_half, lay), "FLAG_HALF_AUX rejects 4x4 BC7");
		bad_half.TexW = 12u;
		bad_half.TexH = 12u;
		Check(!Compute_Uncompressed_Layout(bad_half, lay), "FLAG_HALF_AUX rejects 12x12 BC7 (6x6 not mod-4)");
		bad_half.Version = VERSION_1;
		bad_half.TexW = 16u;
		bad_half.TexH = 16u;
		bad_half.Flags = FLAG_HALF_AUX;
		Check(!Compute_Uncompressed_Layout(bad_half, lay), "TSM1 rejects FLAG_HALF_AUX");
	}

	// 2. On-disk TSM3 round-trips (standalone, 1-hop, 2-hop, FLAG_NO_TEX, FLAG_HALF_AUX, prefix-only, and error rejection).
	std::filesystem::path const dir = std::filesystem::temp_directory_path() / "opents_tsm3_unit_test";
	std::error_code ec;
	std::filesystem::remove_all(dir, ec);
	std::filesystem::create_directories(dir, ec);
	TsmFile::Clear_Tsm_Prefix_Cache();

	uint32_t const bc7_full = FLAG_PREMIPPED | FLAG_DETAIL | FLAG_NIGHT | (uint32_t(TEXFMT_BC7) << TEXFMT_SHIFT);
	uint32_t const bc7_half = bc7_full | FLAG_HALF_AUX;

	std::vector<uint8_t> const base_tsm2 = make_tsm2_buf(16, 16, bc7_full, 1);
	std::vector<uint8_t> const base_payload = payload_of(base_tsm2);
	std::vector<uint8_t> child_tsm2 = base_tsm2;
	child_tsm2[child_tsm2.size() - 5u] ^= 0x5Au;
	std::vector<uint8_t> const child_payload = payload_of(child_tsm2);
	std::vector<uint8_t> grand_tsm2 = child_tsm2;
	grand_tsm2[grand_tsm2.size() - 17u] ^= 0x3Cu;
	std::vector<uint8_t> const grand_payload = payload_of(grand_tsm2);
	std::vector<uint8_t> great_tsm2 = grand_tsm2;
	great_tsm2[great_tsm2.size() - 29u] ^= 0xA5u;

	std::filesystem::path const p_base = dir / "BASE.TSM";
	std::filesystem::path const p_child = dir / "CHILD.TSM";
	std::filesystem::path const p_grand = dir / "GRAND.TSM";
	std::filesystem::path const p_great = dir / "GREAT.TSM";
	write_bytes(p_base, encode_tsm3(base_tsm2, nullptr, nullptr));
	write_bytes(p_child, encode_tsm3(child_tsm2, "BASE.TSM", &base_payload));
	write_bytes(p_grand, encode_tsm3(grand_tsm2, "CHILD.TSM", &child_payload));
	write_bytes(p_great, encode_tsm3(great_tsm2, "GRAND.TSM", &grand_payload));

	std::vector<uint8_t> got;
	Layout lay;
	// Standalone TSM3 round-trip.
	Check(TsmFile::Read_Tsm_File(p_base.string().c_str(), got) && got == base_tsm2
		&& Validate_And_Parse(got.data(), got.size(), lay),
		"TSM3 standalone round-trip matches TSM2 byte-for-byte");

	// 1-hop refPrefix with warm cache and cold cache + MemStats::MODEL_CACHE RAM tracking.
	Check(TsmFile::Read_Tsm_File(p_child.string().c_str(), got) && got == child_tsm2,
		"TSM3 1-hop refPrefix round-trip (warm cache)");
	Check(TsmFile::Prefix_Cache_Bytes() > 0u
		&& size_t(MemStats::Ram[MemStats::MODEL_CACHE].load(std::memory_order_relaxed)) == TsmFile::Prefix_Cache_Bytes(),
		"TsmFile PrefixCache RAM mirrors to MemStats::MODEL_CACHE");
	TsmFile::Clear_Tsm_Prefix_Cache();
	Check(TsmFile::Prefix_Cache_Bytes() == 0u
		&& MemStats::Ram[MemStats::MODEL_CACHE].load(std::memory_order_relaxed) == 0,
		"Clear_Tsm_Prefix_Cache zeroes MemStats::MODEL_CACHE");
	Check(TsmFile::Read_Tsm_File(p_child.string().c_str(), got) && got == child_tsm2,
		"TSM3 1-hop refPrefix round-trip (cold cache)");

	// 2-hop refPrefix (grandchild -> child -> base), cold and warm cache.
	TsmFile::Clear_Tsm_Prefix_Cache();
	Check(TsmFile::Read_Tsm_File(p_grand.string().c_str(), got) && got == grand_tsm2,
		"TSM3 2-hop refPrefix round-trip (cold cache)");
	Check(TsmFile::Read_Tsm_File(p_grand.string().c_str(), got) && got == grand_tsm2,
		"TSM3 2-hop refPrefix round-trip (warm cache)");

	// Depth > 2 (great -> grand -> child -> base) rejected with both warm and cold cache.
	Check(!TsmFile::Read_Tsm_File(p_great.string().c_str(), got),
		"TSM3 rejects depth > 2 ref chain (warm cache)");
	TsmFile::Clear_Tsm_Prefix_Cache();
	Check(!TsmFile::Read_Tsm_File(p_great.string().c_str(), got),
		"TSM3 rejects depth > 2 ref chain (cold cache)");

	// FLAG_HALF_AUX TSM3 standalone & 1-hop refPrefix round-trip.
	std::vector<uint8_t> const hbase_tsm2 = make_tsm2_buf(16, 16, bc7_half, 5);
	std::vector<uint8_t> const hbase_payload = payload_of(hbase_tsm2);
	std::vector<uint8_t> hchild_tsm2 = hbase_tsm2;
	hchild_tsm2[hchild_tsm2.size() - 3u] ^= 0x77u;
	std::filesystem::path const p_hbase = dir / "HBASE.TSM";
	std::filesystem::path const p_hchild = dir / "HCHILD.TSM";
	write_bytes(p_hbase, encode_tsm3(hbase_tsm2, nullptr, nullptr));
	write_bytes(p_hchild, encode_tsm3(hchild_tsm2, "HBASE.TSM", &hbase_payload));
	TsmFile::Clear_Tsm_Prefix_Cache();
	Check(TsmFile::Read_Tsm_File(p_hbase.string().c_str(), got) && got == hbase_tsm2
		&& Validate_And_Parse(got.data(), got.size(), lay) && lay.AuxW == 8u && lay.AuxH == 8u,
		"TSM3 FLAG_HALF_AUX standalone round-trip");
	Check(TsmFile::Read_Tsm_File(p_hchild.string().c_str(), got) && got == hchild_tsm2
		&& Validate_And_Parse(got.data(), got.size(), lay) && lay.AuxW == 8u && lay.AuxH == 8u,
		"TSM3 FLAG_HALF_AUX refPrefix round-trip");

	// FLAG_NO_TEX TSM3 round-trip.
	std::vector<uint8_t> const notex_tsm2 = make_tsm2_buf(0, 0, FLAG_NO_TEX, 9);
	std::filesystem::path const p_notex = dir / "NOTEX.TSM";
	write_bytes(p_notex, encode_tsm3(notex_tsm2, nullptr, nullptr));
	Check(TsmFile::Read_Tsm_File(p_notex.string().c_str(), got) && got == notex_tsm2
		&& Validate_And_Parse(got.data(), got.size(), lay) && lay.MapBytes == 0u,
		"TSM3 FLAG_NO_TEX round-trip");

	// Read_Tsm_Geometry_Prefix works on TSM3 even when ref file is missing/deleted!
	std::filesystem::path const p_orphan = dir / "ORPHAN.TSM";
	write_bytes(p_orphan, encode_tsm3(child_tsm2, "MISSING_BASE.TSM", &base_payload));
	Check(!TsmFile::Read_Tsm_File(p_orphan.string().c_str(), got), "TSM3 full read fails when ref file is missing");
	Check(TsmFile::Read_Tsm_Geometry_Prefix(p_orphan.string().c_str(), got, lay)
		&& got.size() == Geometry_Prefix_Bytes(lay)
		&& std::memcmp(got.data(), child_tsm2.data(), got.size()) == 0,
		"TSM3 Read_Tsm_Geometry_Prefix succeeds without reading payload or missing ref file");

	// Reject bad RefPayloadHash.
	std::filesystem::path const p_badhash = dir / "BADHASH.TSM";
	write_bytes(p_badhash, encode_tsm3(child_tsm2, "BASE.TSM", &base_payload,
		ZstdFile::Hash_Fnv1a64(base_payload.data(), base_payload.size()) ^ 1ull, true));
	Check(!TsmFile::Read_Tsm_File(p_badhash.string().c_str(), got), "TSM3 rejects mismatched RefPayloadHash");

	// Reject path-traversal RefName and unterminated RefName in Parse_Tsm3_Header.
	{
		std::vector<uint8_t> const raw_child = encode_tsm3(child_tsm2, "BASE.TSM", &base_payload);
		Tsm3Desc desc;
		for (char const * bad_ref : { "../BASE.TSM", "..\\BASE.TSM", "sub/BASE.TSM", "sub\\BASE.TSM", "C:BASE.TSM", "a..b.tsm", "." }) {
			std::vector<uint8_t> mut = raw_child;
			std::memcpy(&desc, mut.data() + HEADER_BYTES, sizeof(desc));
			std::memset(desc.RefName, 0, sizeof(desc.RefName));
			std::strncpy(desc.RefName, bad_ref, sizeof(desc.RefName) - 1u);
			std::memcpy(mut.data() + HEADER_BYTES, &desc, sizeof(desc));
			Check(!Parse_Tsm3_Header(mut.data(), mut.size(), mut.size(), lay, desc), "TSM3 rejects path-traversal RefName");
		}
		std::vector<uint8_t> non_nul = raw_child;
		std::memcpy(&desc, non_nul.data() + HEADER_BYTES, sizeof(desc));
		std::memset(desc.RefName, 'A', sizeof(desc.RefName));
		std::memcpy(non_nul.data() + HEADER_BYTES, &desc, sizeof(desc));
		Check(!Parse_Tsm3_Header(non_nul.data(), non_nul.size(), non_nul.size(), lay, desc), "TSM3 rejects non-NUL-terminated RefName");

		// Reject truncated TSM3 file.
		Check(!Parse_Tsm3_Header(raw_child.data(), raw_child.size() - 1u, raw_child.size() - 1u, lay, desc),
			"TSM3 rejects truncated file");
		std::filesystem::path const p_trunc = dir / "TRUNC.TSM";
		write_bytes(p_trunc, std::vector<uint8_t>(raw_child.begin(), raw_child.end() - 1));
		Check(!TsmFile::Read_Tsm_File(p_trunc.string().c_str(), got), "Read_Tsm_File rejects truncated TSM3");
	}

	// Reject cyclic refs (A -> B -> A and SELF -> SELF).
	{
		std::filesystem::path const p_ca = dir / "CYC_A.TSM";
		std::filesystem::path const p_cb = dir / "CYC_B.TSM";
		std::filesystem::path const p_self = dir / "SELF.TSM";
		write_bytes(p_ca, encode_tsm3(base_tsm2, "CYC_B.TSM", &base_payload));
		write_bytes(p_cb, encode_tsm3(base_tsm2, "CYC_A.TSM", &base_payload));
		write_bytes(p_self, encode_tsm3(base_tsm2, "SELF.TSM", &base_payload));
		TsmFile::Clear_Tsm_Prefix_Cache();
		Check(!TsmFile::Read_Tsm_File(p_ca.string().c_str(), got), "TSM3 rejects 2-node cyclic ref");
		Check(!TsmFile::Read_Tsm_File(p_self.string().c_str(), got), "TSM3 rejects self-referential ref");
	}

	TsmFile::Clear_Tsm_Prefix_Cache();
	std::filesystem::remove_all(dir, ec);
}

void Test_Hdp_Zstd_And_ReadAhead(void)
{
	using namespace HdTerrain;

	auto write_u16 = [](uint8_t * p, uint16_t v) {
		p[0] = uint8_t(v & 0xFFu);
		p[1] = uint8_t((v >> 8) & 0xFFu);
	};
	auto write_u32 = [](uint8_t * p, uint32_t v) {
		p[0] = uint8_t(v & 0xFFu);
		p[1] = uint8_t((v >> 8) & 0xFFu);
		p[2] = uint8_t((v >> 16) & 0xFFu);
		p[3] = uint8_t((v >> 24) & 0xFFu);
	};

	// 1. Parse_Hdp_Index for HDP_VERSION_ZSTD (4): MipCount==1 allowed on IsExtra<=1, rejected on IsExtra==2 & v3.
	auto make_hdp_index = [&](uint16_t version, uint8_t is_extra, uint8_t mip_count, uint16_t w1x, uint16_t h1x,
		uint32_t b0, uint32_t b1, uint32_t b2, uint64_t & out_file_size) {
		std::vector<uint8_t> idx(HDP_HEADER_BYTES + HDP_ENTRY_BYTES, 0u);
		std::memcpy(idx.data(), HDP_MAGIC, 4);
		write_u16(idx.data() + 4, version);
		write_u16(idx.data() + 6, uint16_t(SCALE));
		write_u32(idx.data() + 8, 1u);
		uint8_t * const e = idx.data() + HDP_HEADER_BYTES;
		std::memcpy(e, "TEST.TEM", 8);
		write_u16(e + 24, 0u);
		e[26] = is_extra;
		e[27] = mip_count;
		write_u16(e + 28, w1x);
		write_u16(e + 30, h1x);
		write_u32(e + 32, uint32_t(idx.size()));
		write_u32(e + 36, b0);
		write_u32(e + 40, b1);
		write_u32(e + 44, b2);
		out_file_size = uint64_t(idx.size()) + uint64_t(b0) + uint64_t(b1) + uint64_t(b2);
		return idx;
	};

	std::vector<HdpEntryRef> entries;
	uint64_t fsz = 0u;
	auto idx_mip1 = make_hdp_index(HDP_VERSION_ZSTD, 0, 1, 48, 24, 1000, 0, 0, fsz);
	Check(Parse_Hdp_Index(idx_mip1.data(), idx_mip1.size(), fsz, HDP_VERSION_ZSTD, entries)
		&& entries.size() == 1u && entries[0].MipCount == 1u && entries[0].MipBytes[0] == 1000u,
		"HDP v4 accepts MipCount==1 diamond RGBA tile");

	auto idx_ext_mip1 = make_hdp_index(HDP_VERSION_ZSTD, 1, 1, 64, 48, 1200, 0, 0, fsz);
	Check(Parse_Hdp_Index(idx_ext_mip1.data(), idx_ext_mip1.size(), fsz, HDP_VERSION_ZSTD, entries)
		&& entries.size() == 1u && entries[0].MipCount == 1u,
		"HDP v4 accepts MipCount==1 extra RGBA tile");

	auto idx_gmap_mip3 = make_hdp_index(HDP_VERSION_ZSTD, 2, 3, 48, 24, 800, 300, 100, fsz);
	Check(Parse_Hdp_Index(idx_gmap_mip3.data(), idx_gmap_mip3.size(), fsz, HDP_VERSION_ZSTD, entries)
		&& entries.size() == 1u && entries[0].MipCount == 3u,
		"HDP v4 accepts MipCount==3 ground map");

	auto idx_gmap_mip1 = make_hdp_index(HDP_VERSION_ZSTD, 2, 1, 48, 24, 800, 0, 0, fsz);
	Check(!Parse_Hdp_Index(idx_gmap_mip1.data(), idx_gmap_mip1.size(), fsz, HDP_VERSION_ZSTD, entries),
		"HDP v4 rejects MipCount==1 on IsExtra==2 ground map");

	auto idx_mip1_bad = make_hdp_index(HDP_VERSION_ZSTD, 0, 1, 48, 24, 1000, 16, 0, fsz);
	Check(!Parse_Hdp_Index(idx_mip1_bad.data(), idx_mip1_bad.size(), fsz, HDP_VERSION_ZSTD, entries),
		"HDP v4 rejects MipCount==1 with non-zero MipBytes[1]");

	auto idx_v3_mip1 = make_hdp_index(HDP_VERSION_PACKED, 0, 1, 48, 24, 1000, 0, 0, fsz);
	Check(!Parse_Hdp_Index(idx_v3_mip1.data(), idx_v3_mip1.size(), fsz, HDP_VERSION_PACKED, entries),
		"HDP v3 still rejects MipCount==1");

	// 2. Unfilter_Png_Sub_Rgba8 and alpha-weighted Box_Downsample_2x_Rgba8 math.
	{
		constexpr int W = 16;
		constexpr int H = 8;
		std::vector<uint8_t> orig(size_t(W) * size_t(H) * 4u);
		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				size_t const o = (size_t(y) * size_t(W) + size_t(x)) * 4u;
				orig[o + 0] = uint8_t((x * 17 + y * 31) & 0xFF);
				orig[o + 1] = uint8_t((x * 9 + y * 53 + 7) & 0xFF);
				orig[o + 2] = uint8_t((x * 41 + y * 13 + 19) & 0xFF);
				// Leave top-left 2x2 block fully transparent to exercise a_sum == 0.
				orig[o + 3] = (x < 2 && y < 2) ? 0u : uint8_t(64 + ((x + y) & 3) * 60);
			}
		}
		std::vector<uint8_t> filtered = orig;
		for (int y = 0; y < H; ++y) {
			size_t const row = size_t(y) * size_t(W) * 4u;
			for (size_t x = size_t(W) * 4u; x-- > 4u; ) {
				filtered[row + x] = uint8_t(orig[row + x] - orig[row + x - 4u]);
			}
		}
		std::vector<uint8_t> restored = filtered;
		Unfilter_Png_Sub_Rgba8(restored.data(), W, H);
		Check(restored == orig, "Unfilter_Png_Sub_Rgba8 inverts PNG Sub row filter bit-for-bit");

		std::vector<uint8_t> expected_s1(size_t(W / 2) * size_t(H / 2) * 4u, 0xCCu);
		std::vector<uint8_t> expected_s2(size_t(W / 4) * size_t(H / 4) * 4u, 0xCCu);
		Box_Downsample_2x_Rgba8(orig.data(), W, H, expected_s1.data());
		Box_Downsample_2x_Rgba8(expected_s1.data(), W / 2, H / 2, expected_s2.data());
		Check(expected_s1[0] == 0u && expected_s1[1] == 0u && expected_s1[2] == 0u && expected_s1[3] == 0u,
			"Box_Downsample_2x_Rgba8 zeros RGB when 2x2 alpha sum is 0");

		// 3. ReadAhead end-to-end with Zstd-compressed PNG-Sub mip0-only stream (HitUnpacked + HitPacked).
		std::vector<uint8_t> zstd_stream;
		Check(ZstdFile::Compress(filtered.data(), filtered.size(), zstd_stream, 3), "compress mip0-only tile with Zstd");

		std::filesystem::path const tmp = std::filesystem::temp_directory_path() / "opents_hdp_zstd_readahead.bin";
		{
			std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
			f.write(reinterpret_cast<char const *>(zstd_stream.data()), std::streamsize(zstd_stream.size()));
		}
		auto unpack_zstd = [](char * to, int size, char const * from, int from_size) -> int {
			return ZstdFile::Decompress_Exact(
				reinterpret_cast<uint8_t const *>(from), size_t(from_size),
				reinterpret_cast<uint8_t *>(to), size_t(size)) ? size : -1;
		};

		ReadAhead::Part part;
		part.File = 0u;
		part.At = 0u;
		part.Id = 0;
		part.W4x = uint16_t(W);
		part.H4x = uint16_t(H);
		part.Size[0] = uint32_t(zstd_stream.size());
		part.Size[1] = 0u;
		part.Size[2] = 0u;
		part.Raw[0] = uint32_t(orig.size());
		part.Raw[1] = uint32_t(expected_s1.size());
		part.Raw[2] = uint32_t(expected_s2.size());
		part.UnpackNow = true;

		ReadAhead ra;
		ra.Start_Tiered({ ReadAhead::FileSlice{ tmp, 0u } }, { part }, 1024ull * 1024ull, 1024ull * 1024ull, 1, unpack_zstd, 1, false);
		for (int i = 0; i < 200 && !ra.Is_Unpacked(0); ++i) {
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}
		Check(ra.Is_Unpacked(0), "ReadAhead tiered worker unpacked mip0-only Zstd record");

		std::vector<uint8_t> out0(orig.size()), out1(expected_s1.size()), out2(expected_s2.size());
		Check(ra.Copy(0, 0, out0.data(), uint32_t(out0.size()), unpack_zstd) == ReadAhead::CopyResult::HitUnpacked && out0 == orig,
			"ReadAhead HitUnpacked stream 0 matches original 4x RGBA8");
		Check(ra.Copy(0, 1, out1.data(), uint32_t(out1.size()), unpack_zstd) == ReadAhead::CopyResult::HitUnpacked && out1 == expected_s1,
			"ReadAhead HitUnpacked stream 1 matches alpha-weighted 2x downsample");
		Check(ra.Copy(0, 2, out2.data(), uint32_t(out2.size()), unpack_zstd) == ReadAhead::CopyResult::HitUnpacked && out2 == expected_s2,
			"ReadAhead HitUnpacked stream 2 matches alpha-weighted 1x downsample");

		// Drop unpacked RAM -> verify HitPacked RAM path generates bit-exact streams 0, 1, 2.
		ra.Drop_Unpacked(0, false);
		std::fill(out0.begin(), out0.end(), 0u);
		std::fill(out1.begin(), out1.end(), 0u);
		std::fill(out2.begin(), out2.end(), 0u);
		Check(ra.Copy(0, 0, out0.data(), uint32_t(out0.size()), unpack_zstd) == ReadAhead::CopyResult::HitPacked && out0 == orig,
			"ReadAhead HitPacked stream 0 unfilters PNG Sub cleanly");
		Check(ra.Copy(0, 1, out1.data(), uint32_t(out1.size()), unpack_zstd) == ReadAhead::CopyResult::HitPacked && out1 == expected_s1,
			"ReadAhead HitPacked stream 1 generates 2x downsample cleanly");
		Check(ra.Copy(0, 2, out2.data(), uint32_t(out2.size()), unpack_zstd) == ReadAhead::CopyResult::HitPacked && out2 == expected_s2,
			"ReadAhead HitPacked stream 2 generates 1x downsample cleanly");
		ra.Stop();
		std::error_code ec;
		std::filesystem::remove(tmp, ec);
	}
}

}	// namespace

int main(void)
{
	Test_Passerby_Motion();
	Test_Tsm_Validation();
	Test_Tsm2_Format();
	Test_Tsm3_Format_And_Reader();
	Test_Hdp_Zstd_And_ReadAhead();
	Test_Mesh_Cache();
	Test_Shared_Pictures();
	Test_Filter_Mip_Roughness();
	Test_Shadow_Basis();
	Test_Shadow_Slope_Draping();
	Test_Titan_Kinematics_And_Depth();
	Test_Gait_Styles();
	Test_Gait_Placement();
	Test_Heavy_Body();
	Test_Classic_Body_And_Arm();
	Test_Steady_Gun();
	Test_Shot();
	Test_Scale();
	Test_Walkers();
	Test_Building_Winding_And_Coplanar_Tie_Breaker();
	Test_Backs();
	Test_Mip_Drop_And_Align64K();
	Test_Prefix_Validation();
	Test_Texel_Density();
	Test_Cache_Budget_And_Pressure();
	Test_ModelAhead_And_MissionPreload();
	{
		using namespace MissionPreload;
		Check(Should_Preload_Team(true, false), "local team preloads");
		Check(Should_Preload_Team(false, true), "action-referenced global team preloads");
		Check(!Should_Preload_Team(false, false), "unreferenced global team skipped");
		Check(Should_Preload_Infantry_Side(0, false, false) && Should_Preload_Infantry_Side(0, false, true), "unknown house preloads both sides");
		Check(Should_Preload_Infantry_Side(1, true, true) && !Should_Preload_Infantry_Side(1, true, false), "Nod house preloads Nod variant only");
		std::unordered_set<TypeSideKey, TypeSideHash> seen;
		int dummy_a = 1, dummy_b = 2;
		Check(Mark_Seen(seen, &dummy_a, false), "first insert succeeds");
		Check(!Mark_Seen(seen, &dummy_a, false), "duplicate insert rejected");
		Check(Mark_Seen(seen, &dummy_a, true), "opposite faction inserts separately");
		Check(Mark_Seen(seen, &dummy_b, false), "other type inserts separately");
		Check(!Mark_Seen(seen, nullptr, false), "null pointer rejected");
		Check(Should_Stream_Next_Stage(true, true, 0, 4), "streams next stage when near and spare");
		Check(!Should_Stream_Next_Stage(false, true, 0, 4), "far building does not stream next stage");
		Check(!Should_Stream_Next_Stage(true, false, 0, 4), "no spare budget skips next stage");
		Check(!Should_Stream_Next_Stage(true, true, 3, 4), "final stage has no next stage");
		Check(Should_Stream_Rubble(true, true, true, true, 0, 4), "LeaveRubble building streams rubble near view");
		Check(Should_Stream_Rubble(true, true, true, false, 2, 4), "heavily damaged building streams rubble");
		Check(!Should_Stream_Rubble(true, true, true, false, 0, 4), "healthy non-LeaveRubble skips rubble");
		Check(!Should_Stream_Rubble(true, true, false, true, 3, 4), "entry without rubble model skipped");
	}
	g_fails += Vehicle_Tests();
	g_fails += Walk_Feet_Tests();
	g_fails += Building_Tests();
	g_fails += Infantry3D_Tests();
	g_fails += Tiberium3D_Tests();
	g_fails += TibField_Tests();
	if (g_fails != 0) {
		std::fprintf(stderr, "%d test(s) failed\n", g_fails);
		return 1;
	}
	std::printf("gpumesh tests passed\n");
	return 0;
}
