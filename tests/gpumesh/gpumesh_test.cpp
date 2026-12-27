/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "meshcache.h"
#include "meshformat.h"
#include "meshpose.h"
#include "meshshadow.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <vector>

int Vehicle_Tests(void);		// vehicle_test.cpp
int Building_Tests(void);		// building_test.cpp

namespace {

int g_fails = 0;

void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++g_fails;
	}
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

	// The other styles carry none of this.
	for (int style : { int(GAIT_CLASSIC), int(GAIT_STALKER), int(GAIT_MARCH) }) {
		GaitStyleDesc const & g = GAITS[style];
		Check(g.Drop == 0.0f && g.RollLead == 0.0f && g.Dip == 0.0f && g.Carry == 0.0f && g.Lag == 0.0f && g.Give == 0.0f && g.Steady == 0.0f && g.Zig == 0.0f && g.Slap == 0.0f,
			"only Heavy moves the torso on its own");
	}
}

// Elevation, heading and roll of a node in the world, degrees.
Vec World_Aim(Mat34 const & m)
{
	float const deg = 180.0f / PI_F;
	return { std::atan2(m.M[8], std::hypot(m.M[0], m.M[4])) * deg, std::atan2(m.M[4], m.M[0]) * deg, std::atan2(m.M[9], m.M[10]) * deg };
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
	Check(up.Travel() > 0.5f * scale && sway.Travel() > 2.0f * scale, "the body moves with its steps");
	if (w.Rig == RIG_WOLVERINE) {
		Check(hull_roll.Travel() > 5.0f && hull_roll.Travel() > 0.8f * hip_roll.Travel(), "the Wolverine's body swaggers with its hips");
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
	Check(pitch < 0.5f && yaw < 0.5f && roll < 0.6f, "the guns hold their aim in the world");
	if (wolverine) {
		std::printf("%-11s elbow wanders %.2f units from its level place, %.2f with a fixed arm\n", w.Name, elbow.High, rigid.High);
		Check(elbow.High <= rigid.High + 1.0e-3f, "the upper arm never carries the elbow further off");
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
			Check(std::fabs(aim.X) < 0.05f && std::fabs(aim.Z) < 0.05f, "a small tilt leaves the guns level");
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
				Check(std::fabs(World_Aim(first.M[gun]).X) < 0.5f, "the tremble leaves the aim within half a degree");
			}
			// The clusters turn about their own barrels, against each other.
			Vec const axis = World_Aim(idle.M[WN_BARRELS_L]);
			Check(std::fabs(axis.X) < 0.5f, "the cluster turns about its axis");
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

}	// namespace

int main(void)
{
	Test_Tsm_Validation();
	Test_Tsm2_Format();
	Test_Mesh_Cache();
	Test_Filter_Mip_Roughness();
	Test_Shadow_Basis();
	Test_Titan_Kinematics_And_Depth();
	Test_Gait_Styles();
	Test_Gait_Placement();
	Test_Heavy_Body();
	Test_Steady_Gun();
	Test_Shot();
	Test_Scale();
	Test_Walkers();
	g_fails += Vehicle_Tests();
	g_fails += Building_Tests();
	if (g_fails != 0) {
		std::fprintf(stderr, "%d test(s) failed\n", g_fails);
		return 1;
	}
	std::printf("gpumesh tests passed\n");
	return 0;
}
