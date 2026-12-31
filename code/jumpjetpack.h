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

/*
 * The two nozzles of the pack on a jump jet soldier's back, found in his model when it is loaded, so that the jets leave it wherever
 * the pack goes with him (shaderfx.cpp Draw_Jumpjets; tests/jumpjetpack). Mesh axes: x ahead, y to the left, z up. Render-only.
 */
namespace JumpjetPack {

struct Nozzles
{
	bool Valid = false;
	float At[2][3] = {};		// The middle of each mouth in the bind pose, the left one first,
	float Radius[2] = {};		// and its radius.
};

constexpr float RIM = 0.7f;			// So far above the lowest point of a nozzle its mouth reaches.
constexpr float MIDDLE = 0.5f;		// A pack hangs behind the middle of the back; a second weapon, which has the same node, does not.

/*
 * The lowest thing on each side of a pack is its nozzle. rest: where the pack's node and the chest's are in the bind pose.
 * each(i, node, at) tells the node and the place of a vertex.
 */
template <typename Vertex>
Nozzles Measure(std::size_t count, int pack, float const (&rest)[3], float const (&chest)[3], Vertex const & each)
{
	Nozzles out;
	if (std::fabs(rest[1]) > MIDDLE || rest[0] >= chest[0]) return out;
	float low[2] = { 1.0e6f, 1.0e6f };
	auto const walk = [&](auto const & use) {
		for (std::size_t i = 0; i < count; ++i) {
			int node = -1;
			float at[3] = {};
			each(i, node, at);
			if (node == pack && at[1] != rest[1]) use(at[1] > rest[1] ? 0 : 1, at);
		}
	};
	walk([&](int side, float const (&at)[3]) { low[side] = std::min(low[side], at[2]); });
	if (low[0] > 1.0e5f || low[1] > 1.0e5f) return out;
	float from[2][2] = { { 1.0e6f, 1.0e6f }, { 1.0e6f, 1.0e6f } };
	float to[2][2] = { { -1.0e6f, -1.0e6f }, { -1.0e6f, -1.0e6f } };
	walk([&](int side, float const (&at)[3]) {
		if (at[2] >= low[side] + RIM) return;
		for (int c = 0; c < 2; ++c) {
			from[side][c] = std::min(from[side][c], at[c]);
			to[side][c] = std::max(to[side][c], at[c]);
		}
	});
	for (int side = 0; side < 2; ++side) {
		out.At[side][0] = 0.5f * (from[side][0] + to[side][0]);
		out.At[side][1] = 0.5f * (from[side][1] + to[side][1]);
		out.At[side][2] = low[side];
		out.Radius[side] = 0.25f * (to[side][0] - from[side][0] + to[side][1] - from[side][1]);
	}
	out.Valid = true;
	return out;
}

}	// namespace JumpjetPack
