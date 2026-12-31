/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

/*
 * The movements of an animal's model, from the .TSC beside its .TSM. A body without bones bends everywhere, so a clip holds
 * where every point of the skin is at each of its moments. Little endian, one after the other:
 *
 *   Header
 *   ClipEntry x Clips
 *   8 bytes x Frames            what the light makes of it: red, green and blue (128 = as painted), how much of it shows, how
 *                               strongly its own light shines (255 = all), three spare
 *   uint16 x Verts              which point each vertex of the .TSM is
 *   uint8 x Points, padded to 4 which part of its shadow each point belongs to
 *   int16 x 3 x Points x Frames places, Lo .. Lo + Span for -32767 .. 32767
 *   int8 x 2 x Points x Frames  normals, octahedral
 *   uint8 x Points x Frames     only with FLAG_FLESH: how far the skin has parted there and shows what is under it
 *
 * Mesh units (33.9411 to a cell's side), the animal looks along +x and z is up. Free of game types.
 */
namespace CreatureClip {

constexpr uint32_t FLAG_FLESH = 1;
constexpr uint32_t FLAG_FLASH = 2;	// With FLAG_FLESH: it does not part but lights up in that colour.
constexpr uint32_t FLAG_WATER = 4;	// It swims: what is below 0 is under water, fades with its depth and throws no shadow.
constexpr int PARTS_MAX = 24;
constexpr uint8_t NO_PART = 255;		// Throws no shadow: a spark, a flame.
constexpr uint32_t POINTS_MAX = 16384;
constexpr uint32_t FRAMES_MAX = 2048;
constexpr uint32_t CLIPS_MAX = 64;
constexpr size_t LOOK_BYTES = 8;

struct Header
{
	char Magic[4];
	uint16_t Points;
	uint16_t Verts;
	uint16_t Frames;
	uint16_t Clips;
	uint32_t Flags;
	float Lo[3];
	float Span[3];
	float Down;			// How far below the draw point it stands, tactical px.
	float Flesh[3];		// The colour under the skin.
};
static_assert(sizeof(Header) == 56);

struct ClipEntry
{
	char Role[8];		// Padded with zeros.
	uint16_t First;
	uint16_t Count;
	float Seconds;
	float Travel;		// The ground its feet cover in one round, mesh units; 0 for what does not step.
	uint32_t Loops;
};
static_assert(sizeof(ClipEntry) == 24);

struct Set
{
	std::vector<uint8_t> Bytes;		// The whole file; empty without one.
	Header Head = {};
	std::vector<ClipEntry> Clips;
	std::vector<uint16_t> PointOf;	// Of each vertex.
	std::vector<uint8_t> PartOf;	// Of each point.
	size_t LooksAt = 0;
	size_t PlacesAt = 0;
	size_t NormalsAt = 0;
	size_t FleshAt = 0;				// 0 without.

	bool Valid(void) const { return(!Bytes.empty()); }

	ClipEntry const * Find(char const * role) const
	{
		for (ClipEntry const & clip : Clips) {
			if (std::strncmp(clip.Role, role, sizeof(clip.Role)) == 0) {
				return(&clip);
			}
		}
		return(nullptr);
	}
};

struct Point
{
	float Pos[3];
	float Normal[3];
	float Flesh;
};

// An animal as it stands at one moment.
struct Pose
{
	std::vector<Point> Points;
	float Tint[3] = { 1.0f, 1.0f, 1.0f };
	float Shows = 1.0f;
	float Glow = 1.0f;
};


/// <summary>
/// Reads a clip file. The model it lies beside has vertex_count vertices.
/// </summary>
/// <returns>bool; is every number in it within its bounds? If not, set is left without clips.</returns>
inline bool Parse(std::vector<uint8_t> && bytes, size_t vertex_count, Set & set)
{
	set = Set();
	Header head;
	if (bytes.size() < sizeof(head)) {
		return(false);
	}
	std::memcpy(&head, bytes.data(), sizeof(head));
	if (std::memcmp(head.Magic, "TSC1", 4) != 0 || head.Points == 0 || head.Points > POINTS_MAX || head.Verts != vertex_count
		|| head.Frames == 0 || head.Frames > FRAMES_MAX || head.Clips == 0 || head.Clips > CLIPS_MAX) {
		return(false);
	}
	float const * const numbers = head.Lo;
	for (int i = 0; i < 3; ++i) {
		if (!std::isfinite(numbers[i]) || std::fabs(numbers[i]) > 1000.0f || !std::isfinite(head.Span[i]) || head.Span[i] <= 0.0f || head.Span[i] > 2000.0f
			|| !std::isfinite(head.Flesh[i])) {
			return(false);
		}
	}
	if (!std::isfinite(head.Down) || std::fabs(head.Down) > 100.0f) {
		return(false);
	}
	size_t const all = size_t(head.Points) * head.Frames;
	size_t const clips_at = sizeof(Header);
	size_t const looks_at = clips_at + sizeof(ClipEntry) * head.Clips;
	size_t const map_at = looks_at + LOOK_BYTES * head.Frames;
	size_t const parts_at = map_at + sizeof(uint16_t) * head.Verts;
	size_t const places_at = (parts_at + head.Points + 3u) & ~size_t(3);
	size_t const normals_at = places_at + 6u * all;
	size_t const flesh_at = normals_at + 2u * all;
	if (bytes.size() != flesh_at + ((head.Flags & FLAG_FLESH) ? all : 0u)) {
		return(false);
	}

	std::vector<ClipEntry> clips(head.Clips);
	std::memcpy(clips.data(), bytes.data() + clips_at, clips.size() * sizeof(ClipEntry));
	for (ClipEntry const & clip : clips) {
		if (clip.Count == 0 || size_t(clip.First) + clip.Count > head.Frames || !std::isfinite(clip.Seconds) || clip.Seconds < 0.0f
			|| !std::isfinite(clip.Travel) || clip.Travel < 0.0f) {
			return(false);
		}
	}
	std::vector<uint16_t> point_of(head.Verts);
	std::memcpy(point_of.data(), bytes.data() + map_at, point_of.size() * sizeof(uint16_t));
	for (uint16_t const point : point_of) {
		if (point >= head.Points) {
			return(false);
		}
	}
	std::vector<uint8_t> part_of(bytes.begin() + std::ptrdiff_t(parts_at), bytes.begin() + std::ptrdiff_t(parts_at + head.Points));
	for (uint8_t const part : part_of) {
		if (part >= PARTS_MAX && part != NO_PART) {
			return(false);
		}
	}
	set.Head = head;
	set.Clips = std::move(clips);
	set.PointOf = std::move(point_of);
	set.PartOf = std::move(part_of);
	set.LooksAt = looks_at;
	set.PlacesAt = places_at;
	set.NormalsAt = normals_at;
	set.FleshAt = (head.Flags & FLAG_FLESH) ? flesh_at : 0u;
	set.Bytes = std::move(bytes);
	return(true);
}


/// <summary>
/// The body at a share of a clip, 0 to 1: between the two kept moments next to it. A loop runs on past its end, any other
/// clip rests on its last moment.
/// </summary>
inline void Sample(Set const & set, ClipEntry const & clip, float share, Pose & out)
{
	int const count = int(clip.Count);
	int one = 0;
	int two = 0;
	float mix = 0.0f;
	if (clip.Loops != 0) {
		float const at = (share - std::floor(share)) * float(count);
		one = std::clamp(int(at), 0, count - 1);
		two = (one + 1) % count;
		mix = at - float(one);
	} else {
		float const at = std::clamp(share, 0.0f, 1.0f) * float(count - 1);
		one = std::clamp(int(at), 0, count - 1);
		two = std::min(one + 1, count - 1);
		mix = at - float(one);
	}
	mix = std::clamp(mix, 0.0f, 1.0f);
	size_t const frames[2] = { size_t(clip.First) + size_t(one), size_t(clip.First) + size_t(two) };
	float const weight[2] = { 1.0f - mix, mix };
	size_t const points = set.Head.Points;

	float look[5] = {};
	for (int k = 0; k < 2; ++k) {
		uint8_t const * const from = set.Bytes.data() + set.LooksAt + LOOK_BYTES * frames[k];
		for (int c = 0; c < 5; ++c) {
			look[c] += weight[k] * float(from[c]);
		}
	}
	for (int c = 0; c < 3; ++c) {
		out.Tint[c] = look[c] / 128.0f;
	}
	out.Shows = look[3] / 255.0f;
	out.Glow = look[4] / 255.0f;

	int16_t const * places[2];
	int8_t const * normals[2];
	uint8_t const * flesh[2] = {};
	for (int k = 0; k < 2; ++k) {
		places[k] = reinterpret_cast<int16_t const *>(set.Bytes.data() + set.PlacesAt) + frames[k] * points * 3u;
		normals[k] = reinterpret_cast<int8_t const *>(set.Bytes.data() + set.NormalsAt) + frames[k] * points * 2u;
		if (set.FleshAt != 0u) {
			flesh[k] = set.Bytes.data() + set.FleshAt + frames[k] * points;
		}
	}
	float const step[3] = { set.Head.Span[0] / 65534.0f, set.Head.Span[1] / 65534.0f, set.Head.Span[2] / 65534.0f };
	out.Points.resize(points);
	for (size_t p = 0; p < points; ++p) {
		Point & point = out.Points[p];
		for (int c = 0; c < 3; ++c) {
			float const at = weight[0] * float(places[0][p * 3u + c]) + weight[1] * float(places[1][p * 3u + c]);
			point.Pos[c] = set.Head.Lo[c] + (at + 32767.0f) * step[c];
			point.Normal[c] = 0.0f;
		}
		for (int k = 0; k < 2; ++k) {
			float x = float(normals[k][p * 2u]) / 127.0f;
			float y = float(normals[k][p * 2u + 1u]) / 127.0f;
			float const z = 1.0f - std::fabs(x) - std::fabs(y);
			float const under = std::max(-z, 0.0f);
			x -= (x >= 0.0f) ? under : -under;
			y -= (y >= 0.0f) ? under : -under;
			float const scale = weight[k] / std::max(std::sqrt(x * x + y * y + z * z), 1.0e-4f);
			point.Normal[0] += x * scale;
			point.Normal[1] += y * scale;
			point.Normal[2] += z * scale;
		}
		point.Flesh = (flesh[0] != nullptr) ? (weight[0] * float(flesh[0][p]) + weight[1] * float(flesh[1][p])) / 255.0f : 0.0f;
	}
}


// Makes pose what lies share of the way from another one to it. Nothing happens between two different bodies.
inline void Blend(Pose const & from, float share, Pose & pose)
{
	if (from.Points.size() != pose.Points.size() || share >= 1.0f) {
		return;
	}
	float const w = std::max(share, 0.0f);
	for (size_t p = 0; p < pose.Points.size(); ++p) {
		Point const & a = from.Points[p];
		Point & b = pose.Points[p];
		for (int c = 0; c < 3; ++c) {
			b.Pos[c] = a.Pos[c] + (b.Pos[c] - a.Pos[c]) * w;
			b.Normal[c] = a.Normal[c] + (b.Normal[c] - a.Normal[c]) * w;
		}
		b.Flesh = a.Flesh + (b.Flesh - a.Flesh) * w;
	}
	for (int c = 0; c < 3; ++c) {
		pose.Tint[c] = from.Tint[c] + (pose.Tint[c] - from.Tint[c]) * w;
	}
	pose.Shows = from.Shows + (pose.Shows - from.Shows) * w;
	pose.Glow = from.Glow + (pose.Glow - from.Glow) * w;
}

}	// namespace CreatureClip
