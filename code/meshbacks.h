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
#include <vector>

/*
 * Whether a model shows the back of a surface: hardware culling would leave a hole there. A model of closed shells does not,
 * one with a single sheet, a missing lid or a torn wall does.
 */
namespace GpuMeshBacks {

constexpr float VIEWER[3] = { 0.6123724f, -0.6123724f, 0.5f };	// The game's fixed view, from the mesh.
constexpr float NEARER = 1.0f;			// A back this much nearer than the front behind it is seen, mesh units.
constexpr float BODY_SHARE = 0.002f;	// Backs a body may show before it is drawn from both sides.
constexpr float PART_SHARE = 0.02f;		// The same for a part that moves, seen from any side.
constexpr int BODY_PICTURE = 384;		// Pixels a side, at most one for a mesh unit.
constexpr int PART_PICTURE = 48;
constexpr int PART_ROUND = 8;			// How many sides a part that moves is looked at from.

/*
 * The share of what shows of some triangles, seen from a direction, that is the back of a surface. places holds x, y, z of every
 * vertex; toward is a unit vector to the viewer; the picture is at most `size` pixels a side.
 */
inline float Share(std::vector<float> const & places, std::vector<uint32_t> const & triangles, float const (&toward)[3], int size)
{
	if (triangles.size() < 3u || size < 1) return 0.0f;

	float const flat = std::sqrt(toward[0] * toward[0] + toward[1] * toward[1]);
	float const right[3] = { (flat > 1.0e-4f) ? -toward[1] / flat : 1.0f, (flat > 1.0e-4f) ? toward[0] / flat : 0.0f, 0.0f };
	float const up[3] = { toward[1] * right[2] - toward[2] * right[1], toward[2] * right[0] - toward[0] * right[2],
		toward[0] * right[1] - toward[1] * right[0] };
	std::vector<float> seen(places.size());
	float lo[2] = { 1.0e30f, 1.0e30f }, hi[2] = { -1.0e30f, -1.0e30f };
	for (uint32_t const v : triangles) {
		float const * const p = &places[size_t(v) * 3u];
		float * const s = &seen[size_t(v) * 3u];
		s[0] = p[0] * right[0] + p[1] * right[1] + p[2] * right[2];
		s[1] = p[0] * up[0] + p[1] * up[1] + p[2] * up[2];
		s[2] = p[0] * toward[0] + p[1] * toward[1] + p[2] * toward[2];
		for (int c = 0; c < 2; ++c) {
			lo[c] = std::min(lo[c], s[c]);
			hi[c] = std::max(hi[c], s[c]);
		}
	}
	float const span = std::max(std::max(hi[0] - lo[0], hi[1] - lo[1]), 1.0e-3f);
	float const scale = (size < BODY_PICTURE) ? float(size) / span : std::min(1.0f, float(size) / span);
	int const wide = std::min(size, int((hi[0] - lo[0]) * scale) + 1), tall = std::min(size, int((hi[1] - lo[1]) * scale) + 1);
	constexpr float FAR_AWAY = -1.0e30f;
	std::vector<float> front(size_t(wide) * size_t(tall), FAR_AWAY), back(front);
	for (size_t t = 0; t + 2u < triangles.size(); t += 3u) {
		float x[3], y[3], z[3];
		for (int c = 0; c < 3; ++c) {
			float const * const s = &seen[size_t(triangles[t + size_t(c)]) * 3u];
			x[c] = (s[0] - lo[0]) * scale;
			y[c] = (s[1] - lo[1]) * scale;
			z[c] = s[2];
		}
		float const area = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
		if (std::fabs(area) < 1.0e-7f) continue;

		std::vector<float> & picture = (area > 0.0f) ? front : back;
		int const x0 = std::max(0, int(std::ceil(std::min({ x[0], x[1], x[2] }) - 0.5f)));
		int const x1 = std::min(wide - 1, int(std::floor(std::max({ x[0], x[1], x[2] }) - 0.5f)));
		int const y0 = std::max(0, int(std::ceil(std::min({ y[0], y[1], y[2] }) - 0.5f)));
		int const y1 = std::min(tall - 1, int(std::floor(std::max({ y[0], y[1], y[2] }) - 0.5f)));
		for (int py = y0; py <= y1; ++py) {
			for (int px = x0; px <= x1; ++px) {
				float const cx = float(px) + 0.5f, cy = float(py) + 0.5f;
				float const a = ((x[1] - cx) * (y[2] - cy) - (y[1] - cy) * (x[2] - cx)) / area;
				float const b = ((x[2] - cx) * (y[0] - cy) - (y[2] - cy) * (x[0] - cx)) / area;
				float const c = 1.0f - a - b;
				if (a < 0.0f || b < 0.0f || c < 0.0f) continue;

				float & nearest = picture[size_t(py) * size_t(wide) + size_t(px)];
				nearest = std::max(nearest, a * z[0] + b * z[1] + c * z[2]);
			}
		}
	}
	size_t shown = 0, backs = 0;
	for (size_t i = 0; i < front.size(); ++i) {
		if (front[i] == FAR_AWAY && back[i] == FAR_AWAY) continue;

		++shown;
		if (back[i] > front[i] + NEARER) ++backs;
	}
	return (shown > 0u) ? float(backs) / float(shown) : 0.0f;
}


// Whether the building shows backs as it rests, or one of its parts does from some side as it moves. nodes holds every vertex's node; node 0 is the body.
inline bool Shows(std::vector<float> const & places, std::vector<uint32_t> const & nodes, std::vector<uint32_t> const & triangles)
{
	if (Share(places, triangles, VIEWER, BODY_PICTURE) > BODY_SHARE) return true;

	uint32_t last = 0;
	for (uint32_t const v : triangles) last = std::max(last, nodes[v]);
	std::vector<uint32_t> part;
	for (uint32_t n = 1; n <= last; ++n) {
		part.clear();
		for (size_t t = 0; t + 2u < triangles.size(); t += 3u) {
			if (nodes[triangles[t]] == n) part.insert(part.end(), triangles.begin() + std::ptrdiff_t(t), triangles.begin() + std::ptrdiff_t(t) + 3);
		}
		for (int i = 0; i < PART_ROUND; ++i) {
			for (float const rise : { 0.1f, 0.5f, 0.8f }) {
				float const flat = std::sqrt(1.0f - rise * rise), turn = 6.2831853f * (float(i) + 0.5f) / float(PART_ROUND);
				float const toward[3] = { flat * std::cos(turn), flat * std::sin(turn), rise };
				if (Share(places, part, toward, PART_PICTURE) > PART_SHARE) return true;
			}
		}
	}
	return false;
}

}	// namespace GpuMeshBacks
