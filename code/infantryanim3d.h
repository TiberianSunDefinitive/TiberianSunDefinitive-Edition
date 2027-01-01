/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "jumpjetpack.h"
#include "meshpose.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

/*
 * Binary animation clip format (.TSA, "TSA1" v1) and pure-math evaluator for real-time 3D
 * infantry (HD\Infantry\<UNIT>.TSA). Supports both legacy 12-node rigid infantry rigs and
 * 19-bone GPU-skinned infantry rigs baked directly from figure.py / motion.py / acts.py.
 * Pure header: no engine or bgfx types; unit-tested standalone.
 */
namespace InfantryAnim3D {

inline constexpr uint32_t MAGIC = 0x31415354u;		// "TSA1" little-endian.
inline constexpr uint32_t VERSION = 1u;
inline constexpr uint32_t NODE_COUNT = uint32_t(GpuMeshPose::IN_COUNT);
inline constexpr uint32_t SKIN_NODE_COUNT = uint32_t(GpuMeshPose::INS_COUNT);
inline constexpr uint32_t MAX_NODES = uint32_t(GpuMeshPose::SKIN_NODES_MAX);
inline constexpr uint32_t CLIP_DO_COUNT = uint32_t(GpuMeshPose::IA_STRUGGLE + 1);
inline constexpr uint32_t MAX_FRAMES = 4096u;

inline constexpr uint32_t HEADER_FLAG_SKIN    = 1u << 0;

inline constexpr uint16_t CLIP_LOOPING        = 1u << 0;
inline constexpr uint16_t CLIP_AIM_OVERLAY    = 1u << 1;
inline constexpr uint16_t CLIP_BREATHE        = 1u << 2;
inline constexpr uint16_t CLIP_HOLD_END       = 1u << 3;
inline constexpr uint16_t CLIP_FULL_BEAT_SPAN = 1u << 4;
inline constexpr uint16_t CLIP_DUAL_RECOIL    = 1u << 5;

inline constexpr size_t HEADER_BYTES = 24u;
inline constexpr size_t CLIP_DESC_BYTES = 16u;
inline constexpr size_t NODE_POSE_BYTES = 28u;
inline constexpr size_t FRAME_HEADER_BYTES = 8u;
inline constexpr size_t FRAME_BYTES = FRAME_HEADER_BYTES + size_t(NODE_COUNT) * NODE_POSE_BYTES;

inline constexpr size_t Frame_Bytes_For(uint32_t node_count)
{
	return FRAME_HEADER_BYTES + size_t(node_count) * NODE_POSE_BYTES;
}

struct Header
{
	uint32_t Magic = 0;
	uint32_t Version = 0;
	uint32_t NodeCount = 0;
	uint32_t ClipCount = 0;
	uint32_t FrameCount = 0;
	uint32_t Flags = 0;
};

struct ClipDesc
{
	uint32_t FirstFrame = 0;
	uint16_t NumFrames = 0;
	uint16_t Flags = 0;
	float Beats = 1.0f;
	uint32_t Reserved = 0;
};

struct NodePose
{
	float Q[4] = { 0.0f, 0.0f, 0.0f, 1.0f };	// Unit quaternion (x, y, z, w).
	float T[3] = { 0.0f, 0.0f, 0.0f };			// Un-yawed OpenTS mesh-space translation.
};

struct Pose
{
	uint32_t HideMask = 0u;
	float YawDeltaRad = 0.0f;
	uint32_t NodeCount = NODE_COUNT;
	NodePose Nodes[MAX_NODES];
};

// Runtime offsets to the authored clips, in radians and cycles. The clip set is shared by every instance.
struct InfantryGaitProfile
{
	enum class Style { STANDARD, RIFLE, LIGHT, HEAVY, SUPPORT, MUTANT, BRISK, STROLL, SHUFFLE, CARRY, MECHANICAL };
	Style Kind = Style::STANDARD;
	double Cadence = 1.0;
	float WalkLean = 0.0f;
	float WalkRoll = 0.0f;
	float Lean = 0.0f;
	float HeadTilt = 0.0f;
	float HeadYaw = 0.0f;
	float Swing = 1.0f;
	float Sway = 1.0f;
	float BreathRate = 0.0f;
	float BreathOffset = 0.0f;

	float Breath_Phase(double seconds) const
	{
		return BreathRate == 0.0f ? 0.0f : float(seconds * BreathRate) + BreathOffset;
	}
};


inline InfantryGaitProfile Gait_For(std::string_view model, uint32_t id, bool civilian, bool cyborg = false)
{
	using Style = InfantryGaitProfile::Style;
	char name[32];
	size_t const length = std::min(model.size(), sizeof(name));
	uint32_t seed = 2166136261u;
	for (size_t i = 0; i < length; ++i) {
		char const c = model[i];
		name[i] = c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c;
		seed = (seed ^ uint8_t(name[i])) * 16777619u;
	}
	std::string_view const type(name, length);
	seed ^= id;
	auto const sample = [seed](uint32_t channel) {
		uint32_t x = seed + channel * 0x9e3779b9u;
		x = (x ^ (x >> 16)) * 0x7feb352du;
		x = (x ^ (x >> 15)) * 0x846ca68bu;
		return float((x ^ (x >> 16)) >> 8) / 16777216.0f;
	};

	InfantryGaitProfile gait;
	if (cyborg || type == "CYBORG" || type == "CYC2") gait.Kind = Style::MECHANICAL;
	else if (type.starts_with("E1") || type == "ELITE" || type == "CMDNOD" || type == "TKPOLC") gait.Kind = Style::RIFLE;
	else if (type == "E2" || type.starts_with("GHOST") || type == "UMAGON" || type == "CHAMSPY") gait.Kind = Style::LIGHT;
	else if (type == "E3" || type == "WEEDGUY" || type == "RIOT" || type == "TOXIN" || type == "TKFIRE") gait.Kind = Style::HEAVY;
	else if (type.starts_with("ENGINEER") || type == "NENG" || type == "MEDIC" || type == "MMEDIC" || type == "MHIJACK"
		|| type == "TKPARA" || type == "TKMANT") gait.Kind = Style::SUPPORT;
	else if (type.starts_with("MUTANT") || type == "MGRUNT" || type == "MWMN" || type == "JAKE") gait.Kind = Style::MUTANT;
	else if (civilian || type.starts_with("CIV") || type.starts_with("TKCIV")) {
		constexpr Style styles[] = { Style::BRISK, Style::STROLL, Style::SHUFFLE, Style::CARRY };
		gait.Kind = styles[int(4.0f * sample(0))];
	}

	float constexpr degree = GpuMeshPose::PI_F / 180.0f;
	auto const walk = [&](double pace, float lean, float roll, float swing, float sway) {
		gait.Cadence = 1.0 + pace + (0.09 - std::abs(pace)) * (2.0 * sample(1) - 1.0);
		gait.WalkLean = degree * lean;
		gait.WalkRoll = degree * roll;
		gait.Swing = swing + (0.15f - std::abs(swing - 1.0f)) * (2.0f * sample(5) - 1.0f);
		gait.Sway = sway + (0.15f - std::abs(sway - 1.0f)) * (2.0f * sample(6) - 1.0f);
	};
	switch (gait.Kind) {
	case Style::RIFLE:      walk( 0.000,  1.0f, 0.4f, 0.96f, 0.96f); break;
	case Style::LIGHT:      walk( 0.015,  2.4f, 0.6f, 1.07f, 0.99f); break;
	case Style::HEAVY:      walk(-0.015,  2.0f, 1.5f, 0.91f, 1.07f); break;
	case Style::SUPPORT:    walk(-0.005, -0.8f, 0.5f, 0.94f, 0.98f); break;
	case Style::MUTANT:     walk(-0.010,  2.5f, 1.8f, 1.04f, 1.10f); break;
	case Style::BRISK:      walk( 0.015,  2.0f, 0.6f, 1.09f, 0.96f); break;
	case Style::STROLL:     walk(-0.015, -1.5f, 1.2f, 1.02f, 1.07f); break;
	case Style::SHUFFLE:    walk( 0.018,  1.2f, 0.3f, 0.90f, 0.92f); break;
	case Style::CARRY:      walk(-0.005,  0.5f, 0.7f, 0.97f, 1.04f); break;
	case Style::MECHANICAL: walk( 0.000,  0.0f, 0.0f, 0.95f, 0.95f); break;
	default:                walk( 0.000,  0.0f, 0.0f, 1.00f, 1.00f); break;
	}
	gait.Lean = degree * 2.5f * (2.0f * sample(2) - 1.0f);
	gait.HeadTilt = degree * 3.0f * (2.0f * sample(3) - 1.0f);
	gait.HeadYaw = degree * 3.0f * (2.0f * sample(4) - 1.0f);
	if (gait.Kind != Style::MECHANICAL) {
		gait.BreathRate = 1.7f + 0.8f * sample(7);
		gait.BreathOffset = 2.0f * GpuMeshPose::PI_F * sample(8);
	}
	return gait;
}


inline constexpr int SOLE_POINTS = 12;

// When the feet carry him in a clip he goes by, the right one first.
struct FootGait
{
	float Touch[2] = {};	// Where in the clip the foot comes down, 0 .. 1,
	float Duty[2] = {};		// and for how much of it he stands on it.
};

// The feet of a skinned soldier, the right one first, measured once (soldierfeet.h).
struct FootShape
{
	bool Valid = false;
	float Rim[2][SOLE_POINTS][3] = {};	// Round each sole, in the bind pose,
	float Mid[2][3] = {};				// and its middle.
	FootGait Walk;
	FootGait Crawl;						// Of one who stays on his feet when he is prone.
};

// How a clip that fires holds the weapon, measured once (soldieract.h). Phases of the clip, 0 .. 1.
struct FireShape
{
	bool Aims = false;		// The weapon points ahead in all of it: an aimed shot, not a throw or a cure.
	float Hold = 1.0f;		// The calm aim,
	float Aside = 0.0f;		// how far to the left the weapon points in it, radians;
	float Kick = 1.0f;		// the shot,
	float Calm = 1.0f;		// the kick is over,
	float Seconds = 0.0f;	// and how long it takes.
};

struct ClipSet
{
	bool Valid = false;
	bool IsSkinned = false;
	uint32_t NodeCount = NODE_COUNT;
	float BindPos[MAX_NODES][3] = {};	// Accumulated bind-pose joint origins from the paired .TSM (for skinned rigs).
	ClipDesc Clips[CLIP_DO_COUNT];
	std::vector<Pose> Frames;
	FootShape Feet;
	bool HasTip = false;
	float Tip[3] = {};					// The end of the weapon's barrel, as its node has it.
	FireShape Fire;						// Of the shot standing,
	FireShape FireProne;				// lying
	FireShape FireFly;					// and in the air.
	JumpjetPack::Nozzles Pack;			// Of the jets on his back.
	bool Lies = false;					// Prone he lies: a jump jet stands and a civilian runs.
	bool Falls = false;					// The clips for lying down and getting up lead from one to the other;
	bool Rises = false;					// others are only a pose.
};

static_assert(sizeof(Header) == HEADER_BYTES, "TSA1 header must be 24 bytes");
static_assert(sizeof(ClipDesc) == CLIP_DESC_BYTES, "TSA1 clip desc must be 16 bytes");
static_assert(sizeof(NodePose) == NODE_POSE_BYTES, "TSA1 node pose must be 28 bytes");

inline float Finite_Or_Zero(float v)
{
	return std::isfinite(v) ? v : 0.0f;
}

inline bool Normalize_Quat(float q[4])
{
	float const n2 = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
	if (!std::isfinite(n2) || n2 < 1.0e-10f) {
		q[0] = q[1] = q[2] = 0.0f;
		q[3] = 1.0f;
		return false;
	}
	float const inv = 1.0f / std::sqrt(n2);
	for (int i = 0; i < 4; ++i) q[i] *= inv;
	return true;
}

inline void Slerp_Quat(float const a[4], float const b[4], float t, float out[4])
{
	float dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
	float b2[4] = { b[0], b[1], b[2], b[3] };
	if (dot < 0.0f) {
		dot = -dot;
		for (int i = 0; i < 4; ++i) b2[i] = -b2[i];
	}
	dot = std::clamp(dot, 0.0f, 1.0f);
	if (dot > 0.9995f) {
		for (int i = 0; i < 4; ++i) out[i] = a[i] + (b2[i] - a[i]) * t;
		Normalize_Quat(out);
		return;
	}
	float const theta = std::acos(dot);
	float const sin_t = std::sin(theta);
	float const wa = std::sin((1.0f - t) * theta) / sin_t;
	float const wb = std::sin(t * theta) / sin_t;
	for (int i = 0; i < 4; ++i) out[i] = wa * a[i] + wb * b2[i];
	Normalize_Quat(out);
}

inline GpuMeshPose::Mat34 Quat_To_Mat34(float const q[4], float const t[3])
{
	float const x = q[0], y = q[1], z = q[2], w = q[3];
	GpuMeshPose::Mat34 m;
	m.M[0]  = 1.0f - 2.0f * (y * y + z * z);
	m.M[1]  = 2.0f * (x * y - z * w);
	m.M[2]  = 2.0f * (x * z + y * w);
	m.M[3]  = t[0];
	m.M[4]  = 2.0f * (x * y + z * w);
	m.M[5]  = 1.0f - 2.0f * (x * x + z * z);
	m.M[6]  = 2.0f * (y * z - x * w);
	m.M[7]  = t[1];
	m.M[8]  = 2.0f * (x * z - y * w);
	m.M[9]  = 2.0f * (y * z + x * w);
	m.M[10] = 1.0f - 2.0f * (x * x + y * y);
	m.M[11] = t[2];
	return m;
}

inline bool Validate_And_Parse(uint8_t const * data, size_t size, ClipSet & out)
{
	out = ClipSet();
	if (data == nullptr || size < HEADER_BYTES) {
		return false;
	}
	Header h;
	std::memcpy(&h, data, sizeof(h));
	if (h.Magic != MAGIC || h.Version != VERSION) {
		return false;
	}
	bool const rigid_ok = (h.NodeCount == NODE_COUNT && h.Flags == 0u);
	bool const skin_ok = (h.NodeCount == SKIN_NODE_COUNT && h.Flags == HEADER_FLAG_SKIN);
	if ((!rigid_ok && !skin_ok) || h.ClipCount != CLIP_DO_COUNT) {
		return false;
	}
	if (h.FrameCount == 0u || h.FrameCount > MAX_FRAMES) {
		return false;
	}
	size_t const frame_bytes = Frame_Bytes_For(h.NodeCount);
	size_t const expected = HEADER_BYTES + size_t(h.ClipCount) * CLIP_DESC_BYTES + size_t(h.FrameCount) * frame_bytes;
	if (size != expected) {
		return false;
	}

	out.NodeCount = h.NodeCount;
	out.IsSkinned = skin_ok;

	size_t off = HEADER_BYTES;
	bool any_clip = false;
	for (uint32_t i = 0; i < CLIP_DO_COUNT; ++i) {
		ClipDesc d;
		std::memcpy(&d, data + off, sizeof(d));
		off += CLIP_DESC_BYTES;
		if (d.NumFrames > 0u) {
			if (uint64_t(d.FirstFrame) + uint64_t(d.NumFrames) > uint64_t(h.FrameCount)) {
				return false;
			}
			if (!std::isfinite(d.Beats) || d.Beats <= 0.0f) {
				return false;
			}
			any_clip = true;
		}
		out.Clips[i] = d;
	}
	if (!any_clip) {
		return false;
	}

	out.Frames.resize(h.FrameCount);
	for (uint32_t f = 0; f < h.FrameCount; ++f) {
		Pose & pose = out.Frames[f];
		pose.NodeCount = h.NodeCount;
		std::memcpy(&pose.HideMask, data + off, 4u);
		std::memcpy(&pose.YawDeltaRad, data + off + 4u, 4u);
		off += FRAME_HEADER_BYTES;
		if (!std::isfinite(pose.YawDeltaRad) || std::fabs(pose.YawDeltaRad) > 32.0f) {
			return false;
		}
		for (uint32_t n = 0; n < h.NodeCount; ++n) {
			NodePose np;
			std::memcpy(&np, data + off, sizeof(np));
			off += NODE_POSE_BYTES;
			for (int c = 0; c < 4; ++c) {
				if (!std::isfinite(np.Q[c])) return false;
			}
			for (int c = 0; c < 3; ++c) {
				if (!std::isfinite(np.T[c]) || std::fabs(np.T[c]) > 1024.0f) return false;
			}
			if (((pose.HideMask >> n) & 1u) == 0u) {
				if (!Normalize_Quat(np.Q)) return false;
			} else {
				np.Q[0] = np.Q[1] = np.Q[2] = 0.0f;
				np.Q[3] = 1.0f;
				np.T[0] = np.T[1] = np.T[2] = 0.0f;
			}
			pose.Nodes[n] = np;
		}
	}

	out.Valid = true;
	return true;
}

inline void Blend_Poses(Pose const & a, Pose const & b, float t, Pose & out)
{
	float const w = std::clamp(Finite_Or_Zero(t), 0.0f, 1.0f);
	uint32_t const count = std::min({ a.NodeCount, b.NodeCount, MAX_NODES });
	out.NodeCount = count;
	out.HideMask = 0u;
	out.YawDeltaRad = a.YawDeltaRad + w * std::remainder(b.YawDeltaRad - a.YawDeltaRad, 2.0f * GpuMeshPose::PI_F);
	for (uint32_t n = 0; n < count; ++n) {
		bool const ha = ((a.HideMask >> n) & 1u) != 0u;
		bool const hb = ((b.HideMask >> n) & 1u) != 0u;
		if (ha && hb) {
			out.HideMask |= 1u << n;
			out.Nodes[n] = NodePose();
		} else if (ha) {
			if (w < 0.5f) out.HideMask |= 1u << n;
			out.Nodes[n] = b.Nodes[n];
		} else if (hb) {
			if (w >= 0.5f) out.HideMask |= 1u << n;
			out.Nodes[n] = a.Nodes[n];
		} else {
			Slerp_Quat(a.Nodes[n].Q, b.Nodes[n].Q, w, out.Nodes[n].Q);
			for (int c = 0; c < 3; ++c) {
				out.Nodes[n].T[c] = a.Nodes[n].T[c] + (b.Nodes[n].T[c] - a.Nodes[n].T[c]) * w;
			}
		}
	}
}

inline ClipDesc const * Find_Clip(ClipSet const & set, int do_type)
{
	if (!set.Valid || set.Frames.empty()) {
		return nullptr;
	}
	if (do_type >= 0 && do_type < int(CLIP_DO_COUNT) && set.Clips[do_type].NumFrames > 0u) {
		return &set.Clips[do_type];
	}
	if (set.Clips[GpuMeshPose::IA_READY].NumFrames > 0u) {
		return &set.Clips[GpuMeshPose::IA_READY];
	}
	return nullptr;
}

inline bool Sample_Clip(ClipSet const & set, int do_type, float phase, Pose & out, uint16_t * out_flags = nullptr)
{
	ClipDesc const * const c = Find_Clip(set, do_type);
	if (c == nullptr) {
		return false;
	}
	if (out_flags != nullptr) {
		*out_flags = c->Flags;
	}
	if (c->NumFrames == 1u) {
		out = set.Frames[c->FirstFrame];
		return true;
	}
	float const p_raw = Finite_Or_Zero(phase);
	uint32_t i0 = 0u, i1 = 0u;
	float frac = 0.0f;
	if ((c->Flags & CLIP_LOOPING) != 0u) {
		float p = p_raw - std::floor(p_raw);
		if (p < 0.0f || p >= 1.0f) p = 0.0f;
		float const u = p * float(c->NumFrames);
		int const k = int(std::floor(u)) % int(c->NumFrames);
		i0 = uint32_t(k < 0 ? k + int(c->NumFrames) : k);
		i1 = (i0 + 1u) % uint32_t(c->NumFrames);
		frac = u - std::floor(u);
	} else {
		float const p = std::clamp(p_raw, 0.0f, 1.0f);
		float const u = p * float(c->NumFrames - 1u);
		i0 = uint32_t(std::clamp(int(std::floor(u)), 0, int(c->NumFrames) - 1));
		i1 = std::min(i0 + 1u, uint32_t(c->NumFrames - 1u));
		frac = std::clamp(u - float(i0), 0.0f, 1.0f);
	}
	Blend_Poses(set.Frames[c->FirstFrame + i0], set.Frames[c->FirstFrame + i1], frac, out);
	return true;
}

// The whole body turned, and leaning by pitch (forward) and roll (to the right) about its hips.
inline GpuMeshPose::Mat34 Body_Basis(float yaw_rad, float pitch_rad, float roll_rad, GpuMeshPose::Mat34 const & hips)
{
	using GpuMeshPose::Mat34;
	Mat34 const turn = Mat34::RotZ(Finite_Or_Zero(yaw_rad));
	float const pitch = Finite_Or_Zero(pitch_rad);
	float const roll = Finite_Or_Zero(roll_rad);
	if (pitch == 0.0f && roll == 0.0f) {
		return turn;
	}
	Mat34 const lean = GpuMeshPose::Multiply(Mat34::RotY(pitch), Mat34::RotX(roll));
	return GpuMeshPose::Multiply(turn, GpuMeshPose::Multiply(Mat34::Translation(hips.M[3], hips.M[7], hips.M[11]),
		GpuMeshPose::Multiply(lean, Mat34::Translation(-hips.M[3], -hips.M[7], -hips.M[11]))));
}

inline void Build_World_Matrices(
	Pose const & pose,
	uint16_t clip_flags,
	float yaw_rad,
	float pitch_rad,
	float roll_rad,
	float aim_pitch_rad,
	float recoil,
	float breathe_phase,
	float glance_rad,
	bool legless,
	GpuMeshPose::Mat34 world[GpuMeshPose::IN_COUNT],
	uint32_t & out_hide_mask,
	float twist_rad = 0.0f)
{
	using namespace GpuMeshPose;
	uint32_t hide = pose.HideMask;
	if (legless) {
		hide |= (1u << IN_THIGH_L) | (1u << IN_SHIN_L) | (1u << IN_THIGH_R) | (1u << IN_SHIN_R);
	}
	out_hide_mask = hide;

	Mat34 local[IN_COUNT];
	for (int n = 0; n < IN_COUNT; ++n) {
		local[n] = ((hide >> n) & 1u) ? Mat34() : Quat_To_Mat34(pose.Nodes[n].Q, pose.Nodes[n].T);
	}

	auto const apply_about = [&](Mat34 const & rot, float const pivot[3], float dz, std::initializer_list<int> nodes) {
		Mat34 const delta = Multiply(
			Mat34::Translation(pivot[0], pivot[1], pivot[2] + dz),
			Multiply(rot, Mat34::Translation(-pivot[0], -pivot[1], -pivot[2])));
		for (int n : nodes) {
			if (((hide >> n) & 1u) == 0u) {
				local[n] = Multiply(delta, local[n]);
			}
		}
	};

	// Subtle living breath and standing look-around on Ready/Guard without breaking two-handed grips.
	if ((clip_flags & CLIP_BREATHE) != 0u && ((hide >> IN_TORSO) & 1u) == 0u) {
		float const b = std::sin(Finite_Or_Zero(breathe_phase));
		float const g = std::clamp(Finite_Or_Zero(glance_rad), -0.65f, 0.65f);
		float const tp[3] = { local[IN_TORSO].M[3], local[IN_TORSO].M[7], local[IN_TORSO].M[11] };
		apply_about(Multiply(Mat34::RotZ(0.35f * g), Mat34::RotY(0.018f * b)), tp, 0.08f * b,
			{ IN_TORSO, IN_HEAD, IN_UARM_L, IN_FARM_L, IN_UARM_R, IN_FARM_R, IN_WEAPON });
		if (((hide >> IN_HEAD) & 1u) == 0u) {
			float const hp[3] = { local[IN_HEAD].M[3], local[IN_HEAD].M[7], local[IN_HEAD].M[11] };
			apply_about(Multiply(Mat34::RotZ(0.65f * g), Mat34::RotY(-0.012f * b)), hp, 0.0f, { IN_HEAD });
		}
	}

	// Live aim elevation overlay when firing uphill/downhill or at aircraft: rotates torso, arms and weapon together.
	if ((clip_flags & CLIP_AIM_OVERLAY) != 0u && ((hide >> IN_TORSO) & 1u) == 0u) {
		float const aim = std::clamp(Finite_Or_Zero(aim_pitch_rad), -1.1f, 1.1f);
		if (std::fabs(aim) > 0.002f) {
			float const tp[3] = { local[IN_TORSO].M[3], local[IN_TORSO].M[7], local[IN_TORSO].M[11] };
			apply_about(Mat34::RotY(-aim), tp, 0.0f,
				{ IN_TORSO, IN_HEAD, IN_UARM_L, IN_FARM_L, IN_UARM_R, IN_FARM_R, IN_WEAPON });
		}
	}

	// The upper body turned farther than the hips, as it comes round to a target before the legs.
	if (std::fabs(twist_rad) > 0.001f && ((hide >> IN_TORSO) & 1u) == 0u) {
		float const tp[3] = { local[IN_TORSO].M[3], local[IN_TORSO].M[7], local[IN_TORSO].M[11] };
		apply_about(Mat34::RotZ(twist_rad), tp, 0.0f,
			{ IN_TORSO, IN_HEAD, IN_UARM_L, IN_FARM_L, IN_UARM_R, IN_FARM_R, IN_WEAPON });
	}

	// Subtle live barrel kick synced with Fire_At shots and muzzle flashes along the weapon's own forward axis.
	float const rec = std::clamp(Finite_Or_Zero(recoil), 0.0f, 1.0f);
	if (rec > 0.001f && ((hide >> IN_WEAPON) & 1u) == 0u) {
		float const kick = -0.55f * rec;
		local[IN_WEAPON].M[3]  += kick * local[IN_WEAPON].M[0];
		local[IN_WEAPON].M[7]  += kick * local[IN_WEAPON].M[4];
		local[IN_WEAPON].M[11] += kick * local[IN_WEAPON].M[8];
	}

	Mat34 const basis = Body_Basis(yaw_rad + Finite_Or_Zero(pose.YawDeltaRad), pitch_rad, roll_rad, local[IN_PELVIS]);
	for (int n = 0; n < IN_COUNT; ++n) {
		world[n] = ((hide >> n) & 1u) ? Mat34() : Multiply(basis, local[n]);
	}
}

/*
 * Builds 19-bone GPU skinning matrices (mapping bind-pose model space -> world space) from a
 * skinned TSA1 pose and the mesh's accumulated bind-pose joint origins (bind_pos[19][3]).
 * For legless Cyborgs, collapses the 6 leg bones cleanly onto world-space hip stumps anchored
 * to the pelvis so upper-thigh skin weights taper smoothly without tearing or floating parts.
 */
inline void Build_Skinned_Matrices(
	Pose const & pose,
	float const (*bind_pos)[3],
	uint16_t clip_flags,
	float yaw_rad,
	float pitch_rad,
	float roll_rad,
	float aim_pitch_rad,
	float recoil,
	float breathe_phase,
	float glance_rad,
	bool legless,
	GpuMeshPose::Mat34 world[GpuMeshPose::INS_COUNT],
	uint32_t & out_hide_mask,
	float twist_rad = 0.0f)
{
	using namespace GpuMeshPose;
	uint32_t constexpr leg_bits =
		(1u << INS_THIGH_R) | (1u << INS_SHIN_R) | (1u << INS_FOOT_R) |
		(1u << INS_THIGH_L) | (1u << INS_SHIN_L) | (1u << INS_FOOT_L);
	uint32_t hide = pose.HideMask;
	bool const legs_gone = legless || ((hide & ((1u << INS_SHIN_R) | (1u << INS_SHIN_L))) != 0u);
	if (legs_gone) {
		hide |= leg_bits;
	}
	out_hide_mask = hide;

	Mat34 local[INS_COUNT];
	for (int n = 0; n < INS_COUNT; ++n) {
		local[n] = ((hide >> n) & 1u) ? Mat34() : Quat_To_Mat34(pose.Nodes[n].Q, pose.Nodes[n].T);
	}

	auto const apply_about = [&](Mat34 const & rot, float const pivot[3], float dz, std::initializer_list<int> nodes) {
		Mat34 const delta = Multiply(
			Mat34::Translation(pivot[0], pivot[1], pivot[2] + dz),
			Multiply(rot, Mat34::Translation(-pivot[0], -pivot[1], -pivot[2])));
		for (int n : nodes) {
			if (((hide >> n) & 1u) == 0u) {
				local[n] = Multiply(delta, local[n]);
			}
		}
	};

	auto const upper_nodes = {
		int(INS_CHEST), int(INS_HEAD),
		int(INS_UARM_R), int(INS_FARM_R), int(INS_HAND_R), int(INS_FING_R),
		int(INS_UARM_L), int(INS_FARM_L), int(INS_HAND_L), int(INS_FING_L),
		int(INS_WEAPON), int(INS_WEAPON_L)
	};

	if ((clip_flags & CLIP_BREATHE) != 0u && ((hide >> INS_CHEST) & 1u) == 0u) {
		float const b = std::sin(Finite_Or_Zero(breathe_phase));
		float const g = std::clamp(Finite_Or_Zero(glance_rad), -0.65f, 0.65f);
		float const tp[3] = { local[INS_CHEST].M[3], local[INS_CHEST].M[7], local[INS_CHEST].M[11] };
		apply_about(Multiply(Mat34::RotZ(0.35f * g), Mat34::RotY(0.018f * b)), tp, 0.08f * b, upper_nodes);
		if (((hide >> INS_HEAD) & 1u) == 0u) {
			float const hp[3] = { local[INS_HEAD].M[3], local[INS_HEAD].M[7], local[INS_HEAD].M[11] };
			apply_about(Multiply(Mat34::RotZ(0.65f * g), Mat34::RotY(-0.012f * b)), hp, 0.0f, { int(INS_HEAD) });
		}
	}

	if ((clip_flags & CLIP_AIM_OVERLAY) != 0u && ((hide >> INS_CHEST) & 1u) == 0u) {
		float const aim = std::clamp(Finite_Or_Zero(aim_pitch_rad), -1.1f, 1.1f);
		if (std::fabs(aim) > 0.002f) {
			float const tp[3] = { local[INS_CHEST].M[3], local[INS_CHEST].M[7], local[INS_CHEST].M[11] };
			apply_about(Mat34::RotY(-aim), tp, 0.0f, upper_nodes);
		}
	}

	// The upper body turned farther than the hips, as it comes round to a target before the legs.
	if (std::fabs(twist_rad) > 0.001f && ((hide >> INS_CHEST) & 1u) == 0u) {
		float const tp[3] = { local[INS_CHEST].M[3], local[INS_CHEST].M[7], local[INS_CHEST].M[11] };
		apply_about(Mat34::RotZ(twist_rad), tp, 0.0f, upper_nodes);
	}

	float const rec = std::clamp(Finite_Or_Zero(recoil), 0.0f, 1.0f);
	if (rec > 0.001f) {
		float const kick = -0.55f * rec;
		if (((hide >> INS_WEAPON) & 1u) == 0u) {
			local[INS_WEAPON].M[3]  += kick * local[INS_WEAPON].M[0];
			local[INS_WEAPON].M[7]  += kick * local[INS_WEAPON].M[4];
			local[INS_WEAPON].M[11] += kick * local[INS_WEAPON].M[8];
		}
		if ((clip_flags & CLIP_DUAL_RECOIL) != 0u && ((hide >> INS_WEAPON_L) & 1u) == 0u) {
			local[INS_WEAPON_L].M[3]  += kick * local[INS_WEAPON_L].M[0];
			local[INS_WEAPON_L].M[7]  += kick * local[INS_WEAPON_L].M[4];
			local[INS_WEAPON_L].M[11] += kick * local[INS_WEAPON_L].M[8];
		}
	}

	Mat34 const basis = Body_Basis(yaw_rad + Finite_Or_Zero(pose.YawDeltaRad), pitch_rad, roll_rad, local[INS_PELVIS]);

	for (int n = 0; n < INS_COUNT; ++n) {
		if (((hide >> n) & 1u) != 0u) {
			world[n] = Mat34();
			continue;
		}
		Mat34 m = Multiply(basis, local[n]);
		if (bind_pos != nullptr) {
			float rx = 0.0f, ry = 0.0f, rz = 0.0f;
			m.Rotate_Vec(bind_pos[n][0], bind_pos[n][1], bind_pos[n][2], rx, ry, rz);
			m.M[3]  -= rx;
			m.M[7]  -= ry;
			m.M[11] -= rz;
		}
		world[n] = m;
	}

	if (legs_gone && ((hide >> INS_PELVIS) & 1u) == 0u && bind_pos != nullptr) {
		auto const collapse_leg = [&](int thigh, int shin, int foot) {
			float const sb[3] = {
				bind_pos[thigh][0] + 0.16f * (bind_pos[shin][0] - bind_pos[thigh][0]),
				bind_pos[thigh][1] + 0.16f * (bind_pos[shin][1] - bind_pos[thigh][1]),
				bind_pos[thigh][2] + 0.16f * (bind_pos[shin][2] - bind_pos[thigh][2])
			};
			float sx = 0.0f, sy = 0.0f, sz = 0.0f;
			world[INS_PELVIS].Transform_Point(sb[0], sb[1], sb[2], sx, sy, sz);
			Mat34 stump = {};
			stump.M[3] = sx;
			stump.M[7] = sy;
			stump.M[11] = sz;
			world[thigh] = stump;
			world[shin] = stump;
			world[foot] = stump;
		};
		collapse_leg(INS_THIGH_R, INS_SHIN_R, INS_FOOT_R);
		collapse_leg(INS_THIGH_L, INS_SHIN_L, INS_FOOT_L);
	}
}

}	// namespace InfantryAnim3D
