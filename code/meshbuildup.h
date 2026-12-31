/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshformat.h"
#include "meshpose.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

/*
 * How a building model goes up (.TSB, "TSB1" v1, beside the .TSM of the body it belongs to): the body's vertices sorted into the
 * parts that move by themselves, and each part's place at evenly spaced moments of the 1999 build-up. The body is not a copy: it
 * is the finished building's own mesh, so nothing changes when the last part is home. Pure header: no engine or bgfx types.
 */
namespace GpuMeshBuildUp {

inline constexpr uint32_t MAGIC = 0x31425354u;		// "TSB1" little-endian.
inline constexpr uint16_t VERSION = 1u;
inline constexpr uint16_t FLAG_CUT = 1u << 0;		// A height per pose above which nothing is there yet.
inline constexpr uint32_t MAX_POSES = 256u;

// What waits under the ground is left out up to this depth: no finished body reaches farther down than a quarter of a unit.
inline constexpr float GROUND[4] = { 0.0f, 0.0f, 1.0f, 0.25f };

struct Header
{
	uint32_t Magic = 0;
	uint16_t Version = 0;
	uint16_t Flags = 0;
	uint32_t VertexCount = 0;
	uint32_t PositionHash = 0;		// Position_Hash of the body the track was made for.
	uint16_t BodyNodes = 0;			// The nodes of the .TSM,
	uint16_t NodeCount = 0;			// and with those added so that no node holds two parts.
	uint16_t PartCount = 0;
	uint16_t PoseCount = 0;
	// uint8_t Source[NodeCount], Part[NodeCount], VertexNode[VertexCount], padding to 4 bytes,
	// float Pose[PoseCount][PartCount][12] (all zero: not there yet), float Cut[PoseCount] with FLAG_CUT (below 0: none).
};

static_assert(sizeof(Header) == 24, "TSB1 header must be 24 bytes");
static_assert(sizeof(GpuMeshPose::Mat34) == 48, "TSB1 poses are 3x4 float matrices");

struct Track
{
	uint32_t NodeCount = 0;
	uint32_t PartCount = 0;
	uint32_t PoseCount = 0;			// 0: the body has no track.
	uint8_t Source[GpuMeshFormat::MAX_NODES] = {};	// The body's node each one was split from; its own number for the body's.
	uint8_t Part[GpuMeshFormat::MAX_NODES] = {};
	std::vector<uint8_t> VertexNode;
	std::vector<GpuMeshPose::Mat34> Poses;
	std::vector<float> Cut;

	bool Valid(void) const { return PoseCount != 0u; }
};

// FNV-1a over the bytes of every position, so that a track is never laid on a body that was exported again.
inline uint32_t Position_Hash(GpuMeshFormat::Vertex const * verts, size_t count)
{
	uint32_t hash = 0x811C9DC5u;
	for (size_t i = 0; i < count; ++i) {
		uint8_t bytes[sizeof(verts[i].Pos)];
		std::memcpy(bytes, verts[i].Pos, sizeof(bytes));
		for (uint8_t const b : bytes) {
			hash = (hash ^ b) * 0x01000193u;
		}
	}
	return hash;
}

// False, and no track, when the file is damaged or belongs to another body.
inline bool Validate_And_Parse(uint8_t const * data, size_t size, GpuMeshFormat::Vertex const * verts, size_t vert_count,
	uint32_t body_nodes, uint32_t max_nodes, Track & out)
{
	out = Track();
	Header h;
	if (data == nullptr || size < sizeof(h)) {
		return false;
	}
	std::memcpy(&h, data, sizeof(h));
	if (h.Magic != MAGIC || h.Version != VERSION || (h.Flags & ~FLAG_CUT) != 0 || h.VertexCount != vert_count
		|| h.BodyNodes != body_nodes || h.NodeCount < h.BodyNodes || h.NodeCount > std::min(max_nodes, GpuMeshFormat::MAX_NODES)
		|| h.PartCount == 0u || h.PartCount > h.NodeCount || h.PoseCount < 2u || h.PoseCount > MAX_POSES) {
		return false;
	}
	size_t const nodes_at = sizeof(h);
	size_t const verts_at = nodes_at + size_t(h.NodeCount) * 2u;
	size_t const poses_at = (verts_at + vert_count + 3u) & ~size_t(3);
	size_t const pose_count = size_t(h.PoseCount) * h.PartCount;
	size_t const cut_at = poses_at + pose_count * sizeof(GpuMeshPose::Mat34);
	bool const has_cut = (h.Flags & FLAG_CUT) != 0;
	if (size != cut_at + (has_cut ? size_t(h.PoseCount) * sizeof(float) : 0u)) {
		return false;
	}

	Track track;
	track.NodeCount = h.NodeCount;
	track.PartCount = h.PartCount;
	for (uint32_t n = 0; n < h.NodeCount; ++n) {
		track.Source[n] = data[nodes_at + n];
		track.Part[n] = data[nodes_at + h.NodeCount + n];
		if (track.Part[n] >= h.PartCount || track.Source[n] >= h.BodyNodes || (n < h.BodyNodes && track.Source[n] != n)) {
			return false;
		}
	}
	track.VertexNode.assign(data + verts_at, data + verts_at + vert_count);
	for (size_t i = 0; i < vert_count; ++i) {
		uint32_t const n = track.VertexNode[i];
		if (n >= h.NodeCount || track.Source[n] != verts[i].NodeIdx) {
			return false;
		}
	}
	if (Position_Hash(verts, vert_count) != h.PositionHash) {
		return false;
	}
	track.Poses.resize(pose_count);
	std::memcpy(track.Poses.data(), data + poses_at, pose_count * sizeof(GpuMeshPose::Mat34));
	for (GpuMeshPose::Mat34 const & pose : track.Poses) {
		if (!std::all_of(pose.M, pose.M + 12, [](float v) { return std::isfinite(v); })) {
			return false;
		}
	}
	if (has_cut) {
		track.Cut.resize(h.PoseCount);
		std::memcpy(track.Cut.data(), data + cut_at, track.Cut.size() * sizeof(float));
		if (!std::all_of(track.Cut.begin(), track.Cut.end(), [](float v) { return std::isfinite(v); })) {
			return false;
		}
	}
	track.PoseCount = h.PoseCount;
	out = std::move(track);
	return true;
}

// Whether any part is there at this share of the build-up.
inline bool Shows_Anything(Track const & track, float share)
{
	uint32_t const at = std::min(uint32_t(std::clamp(share, 0.0f, 1.0f) * float(track.PoseCount - 1u)), track.PoseCount - 1u);
	GpuMeshPose::Mat34 const * const first = track.Poses.data() + size_t(at) * track.PartCount;
	return std::any_of(first, first + track.PartCount, [](GpuMeshPose::Mat34 const & m) { return std::any_of(m.M, m.M + 12, [](float v) { return v != 0.0f; }); });
}

/*
 * Takes the nodes of the finished body to where they are at this share of the build-up, 0 .. 1. Answers which of them are not there
 * yet, one bit each. floor is GpuMeshInstance::Floor: the ground, or while the building is cut off at a height, that height.
 */
inline unsigned Pose_Nodes(Track const & track, float share, GpuMeshPose::Mat34 * world, float (&floor)[4])
{
	float const at = std::clamp(share, 0.0f, 1.0f) * float(track.PoseCount - 1u);
	uint32_t const from = std::min(uint32_t(at), track.PoseCount - 2u);
	float const part = at - float(from);
	auto const there = [](GpuMeshPose::Mat34 const & m) { return std::any_of(m.M, m.M + 12, [](float v) { return v != 0.0f; }); };

	unsigned missing = 0u;
	for (uint32_t n = 0; n < track.NodeCount; ++n) {
		GpuMeshPose::Mat34 const & a = track.Poses[size_t(from) * track.PartCount + track.Part[n]];
		GpuMeshPose::Mat34 const & b = track.Poses[size_t(from + 1u) * track.PartCount + track.Part[n]];
		// A part comes and goes with a pose, not between two.
		if (!there(part < 1.0f ? a : b)) {
			missing |= 1u << n;
			continue;
		}
		GpuMeshPose::Mat34 pose = part < 1.0f ? a : b;
		if (part < 1.0f && there(b)) {
			for (int k = 0; k < 12; ++k) {
				pose.M[k] += (b.M[k] - a.M[k]) * part;
			}
		}
		world[n] = GpuMeshPose::Multiply(pose, world[n]);
	}

	std::copy(GROUND, GROUND + 4, floor);
	if (!track.Cut.empty()) {
		float const a = track.Cut[from];
		float const b = track.Cut[from + 1u];
		float const cut = part >= 1.0f || a < 0.0f ? (part < 1.0f ? a : b) : (b < 0.0f ? a : a + (b - a) * part);
		if (cut >= 0.0f) {
			floor[2] = -1.0f;
			floor[3] = cut;
		}
	}
	return missing;
}

}	// namespace GpuMeshBuildUp
