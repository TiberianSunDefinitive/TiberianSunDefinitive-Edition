/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "collapsemath.h"
#include "collapsesurf.h"
#include "meshpose.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

/*
 * How a building's model breaks (render only, no engine types). Cut makes the pieces, once, as the file is loaded: a second body beside
 * the standing one, broken along ragged surfaces. Fall says where each piece is at a moment after the building's death, from the four
 * ways a structure collapses and their times (collapsemath.h, collapsesurf.h).
 *
 * Mesh units: x right and down on the screen, y right and up, z up; about 33.94 to a cell.
 */
namespace GpuMeshWreck {

using CollapseMath::Hash01;
using GpuMeshPose::Mat34;

inline constexpr int PIECES_MAX = 24;		// As many as one draw has matrices.
inline constexpr int POINTS = 26;			// Of each piece: its outermost in as many directions.
inline constexpr float APRON = 1.5f;		// What lies no higher is the paving round it, which stays where it is.
inline constexpr float LONGEST = 12.0f;		// No edge of a wreck's face is longer, so that a break can be ragged.
inline constexpr float WHOLE = 7.0f;		// A fitting no larger than this stays in one piece.
inline constexpr float SMALLEST = 9.0f;		// No piece is cut that is smaller than this in two of its ways.
inline constexpr float WELD = 0.05f;
inline constexpr uint32_t CUT_SEED = 0x51u;

struct Piece
{
	int Node = 0;							// Of the standing body: what it rides on until it breaks off.
	float Share = 0.0f;						// Of the whole surface.
	float Centre[3] = {};					// Both about that node.
	float Points[POINTS][3] = {};
};

struct Pieces
{
	int Count = 0;
	Piece List[PIECES_MAX];
};


namespace Detail {

typedef std::array<float, 3> Vec;

struct Bounds
{
	Vec Lo = { 1.0e9f, 1.0e9f, 1.0e9f };
	Vec Hi = { -1.0e9f, -1.0e9f, -1.0e9f };

	void Take(Vec const & p)
	{
		for (int c = 0; c < 3; ++c) {
			Lo[c] = std::min(Lo[c], p[c]);
			Hi[c] = std::max(Hi[c], p[c]);
		}
	}
};

inline uint64_t Edge(uint32_t a, uint32_t b)
{
	return (uint64_t(std::min(a, b)) << 32) | std::max(a, b);
}

/// The body while it is cut: its vertices, their places with every node at rest, and its faces.
template<class Vertex>
struct Work
{
	std::vector<Vertex> & Verts;
	std::vector<Vec> At;
	std::vector<uint32_t> Index;

	/// A vertex between two others, which it takes the bone and the light of from the first.
	uint32_t Between(uint32_t a, uint32_t b, float share)
	{
		Vertex v = Verts[a];
		Vertex const & w = Verts[b];
		Vec p;
		for (int c = 0; c < 3; ++c) {
			p[c] = At[a][c] + (At[b][c] - At[a][c]) * share;
			v.Pos[c] += (w.Pos[c] - v.Pos[c]) * share;
			v.Normal[c] += (w.Normal[c] - v.Normal[c]) * share;
		}
		v.UvNode[0] += (w.UvNode[0] - v.UvNode[0]) * share;
		v.UvNode[1] += (w.UvNode[1] - v.UvNode[1]) * share;
		Verts.push_back(v);
		At.push_back(p);
		return uint32_t(Verts.size() - 1u);
	}

	float Length_2(uint32_t a, uint32_t b) const
	{
		float const x = At[a][0] - At[b][0], y = At[a][1] - At[b][1], z = At[a][2] - At[b][2];
		return x * x + y * y + z * z;
	}

	/// Cuts every edge longer than LONGEST at its middle, by the edge alone, so that two faces that share one still meet.
	void Subdivide(void)
	{
		std::unordered_map<uint64_t, uint32_t> middles;
		std::vector<uint32_t> out;
		out.reserve(Index.size() * 2u);
		std::vector<std::array<uint32_t, 3>> left;
		for (size_t i = 0; i + 2u < Index.size(); i += 3u) {
			left.push_back({ Index[i], Index[i + 1u], Index[i + 2u] });
			bool const flat = std::max({ At[Index[i]][2], At[Index[i + 1u]][2], At[Index[i + 2u]][2] }) <= APRON;
			while (!left.empty()) {
				std::array<uint32_t, 3> const f = left.back();
				left.pop_back();
				float const len[3] = { Length_2(f[0], f[1]), Length_2(f[1], f[2]), Length_2(f[2], f[0]) };
				int const k = (len[0] >= len[1] && len[0] >= len[2]) ? 0 : ((len[1] >= len[2]) ? 1 : 2);
				if (flat || !(len[k] > LONGEST * LONGEST)) {
					out.insert(out.end(), f.begin(), f.end());
					continue;
				}
				uint32_t const a = f[size_t(k)], b = f[size_t((k + 1) % 3)], c = f[size_t((k + 2) % 3)];
				auto const [at, fresh] = middles.try_emplace(Edge(a, b), 0u);
				if (fresh) {
					at->second = Between(std::min(a, b), std::max(a, b), 0.5f);
				}
				left.push_back({ at->second, b, c });
				left.push_back({ a, at->second, c });
			}
		}
		Index.swap(out);
	}

	/// For each face the number of what it hangs together with: by place, within one node.
	std::vector<uint32_t> Connected(uint32_t & count) const
	{
		typedef std::array<int32_t, 4> Key;
		std::vector<std::pair<Key, uint32_t>> order(Verts.size());
		for (size_t i = 0; i < Verts.size(); ++i) {
			for (int c = 0; c < 3; ++c) {
				order[i].first[size_t(c)] = int32_t(std::floor(At[i][size_t(c)] / WELD + 0.5f));
			}
			order[i].first[3] = int32_t(Verts[i].UvNode[2] + 0.5f);
			order[i].second = uint32_t(i);
		}
		std::sort(order.begin(), order.end());
		std::vector<uint32_t> place(Verts.size()), up;
		for (size_t i = 0; i < order.size(); ++i) {
			if (i == 0u || order[i].first != order[i - 1u].first) {
				up.push_back(uint32_t(up.size()));
			}
			place[order[i].second] = uint32_t(up.size() - 1u);
		}
		auto const top = [&](uint32_t i) {
			while (up[i] != i) {
				up[i] = up[up[i]];
				i = up[i];
			}
			return i;
		};
		for (size_t i = 0; i + 2u < Index.size(); i += 3u) {
			up[top(place[Index[i + 1u]])] = top(place[Index[i]]);
			up[top(place[Index[i + 2u]])] = top(place[Index[i]]);
		}
		std::vector<uint32_t> number(up.size(), UINT32_MAX), out;
		count = 0u;
		for (size_t i = 0; i + 2u < Index.size(); i += 3u) {
			uint32_t & n = number[top(place[Index[i]])];
			if (n == UINT32_MAX) {
				n = count++;
			}
			out.push_back(n);
		}
		return out;
	}
};

/// The break: a ragged surface across a piece's longest way.
struct Break
{
	int Axis = 0;
	float At = 0.0f, Rough = 0.0f, Phase = 0.0f;

	float Side(Vec const & p) const
	{
		float const a = p[size_t((Axis + 1) % 3)], b = p[size_t((Axis + 2) % 3)];
		return p[size_t(Axis)] - At - Rough * (0.5f * std::sin(0.35f * a + Phase) + 0.3f * std::sin(0.9f * b + 1.7f * Phase)
			+ 0.35f * std::sin(2.3f * a + 3.1f * Phase + 1.9f * b));
	}
};

}	// namespace Detail


/*
 * Cuts a body into pieces. Vertex is the renderer's: Pos about the node in UvNode[2], Normal, and the place on the maps in UvNode[0] and
 * [1]; rest is where the nodes stand. Afterwards UvNode[2] is the piece, and no corner belongs to two of them. Runs on the loader's thread.
 */
template<class Vertex>
void Cut(std::vector<Vertex> & verts, std::vector<uint32_t> & indices, float const (*rest)[3], Pieces & out)
{
	using Detail::Bounds;
	using Detail::Vec;
	out = Pieces();
	Detail::Work<Vertex> work{ verts, {}, {} };
	work.At.resize(verts.size());
	int nodes = 0;
	for (size_t i = 0; i < verts.size(); ++i) {
		int const node = int(verts[i].UvNode[2] + 0.5f);
		nodes = std::max(nodes, node + 1);
		for (size_t c = 0; c < 3u; ++c) {
			work.At[i][c] = verts[i].Pos[c] + rest[node][c];
		}
	}
	if (nodes > PIECES_MAX) {
		return;
	}
	// The underside of what lies on the ground is never seen, and would show as the paving tips.
	for (size_t i = 0; i + 2u < indices.size(); i += 3u) {
		uint32_t const * const f = &indices[i];
		if (std::max({ work.At[f[0]][2], work.At[f[1]][2], work.At[f[2]][2] }) > APRON
			|| verts[f[0]].Normal[2] + verts[f[1]].Normal[2] + verts[f[2]].Normal[2] >= -1.5f) {
			work.Index.insert(work.Index.end(), f, f + 3);
		}
	}
	work.Subdivide();

	uint32_t groups = 0u;
	std::vector<uint32_t> group = work.Connected(groups);
	std::vector<Bounds> extent(groups);
	for (size_t i = 0; i < work.Index.size(); ++i) {
		extent[group[i / 3u]].Take(work.At[work.Index[i]]);
	}
	std::vector<uint8_t> fitting(groups);
	std::vector<Vec> middle(groups);
	for (size_t g = 0; g < groups; ++g) {
		Bounds const & b = extent[g];
		fitting[g] = std::max({ b.Hi[0] - b.Lo[0], b.Hi[1] - b.Lo[1], b.Hi[2] - b.Lo[2] }) <= WHOLE || b.Hi[2] <= APRON;
		for (size_t c = 0; c < 3u; ++c) {
			middle[g][c] = 0.5f * (b.Lo[c] + b.Hi[c]);
		}
	}

	std::vector<uint32_t> faces[PIECES_MAX];
	Bounds box[PIECES_MAX];
	bool whole[PIECES_MAX] = {};
	int count = 0;
	auto const measure = [&](int p) {
		box[p] = Bounds();
		for (uint32_t const f : faces[p]) {
			for (uint32_t k = 0; k < 3u; ++k) {
				box[p].Take(work.At[work.Index[f * 3u + k]]);
			}
		}
	};
	{
		int piece_of[PIECES_MAX];
		std::fill(piece_of, piece_of + PIECES_MAX, -1);
		bool used[PIECES_MAX] = {};
		for (size_t i = 0; i < work.Index.size(); i += 3u) {
			used[int(verts[work.Index[i]].UvNode[2] + 0.5f)] = true;
		}
		for (int n = 0; n < nodes; ++n) {
			if (used[n]) {
				out.List[count].Node = n;
				piece_of[n] = count++;
			}
		}
		for (size_t i = 0; i < work.Index.size(); i += 3u) {
			faces[piece_of[int(verts[work.Index[i]].UvNode[2] + 0.5f)]].push_back(uint32_t(i / 3u));
		}
		for (int p = 0; p < count; ++p) {
			measure(p);
		}
	}

	while (count > 0 && count < PIECES_MAX) {
		int from = -1;
		float most = 0.0f;
		for (int p = 0; p < count; ++p) {
			float d[3] = { box[p].Hi[0] - box[p].Lo[0], box[p].Hi[1] - box[p].Lo[1], box[p].Hi[2] - box[p].Lo[2] };
			float const size = d[0] * d[1] + d[1] * d[2] + d[2] * d[0];
			std::sort(d, d + 3);
			if (!whole[p] && d[1] > SMALLEST && size > most) {
				most = size;
				from = p;
			}
		}
		if (from < 0) {
			break;
		}
		Detail::Break cut;
		float const d[3] = { box[from].Hi[0] - box[from].Lo[0], box[from].Hi[1] - box[from].Lo[1], 1.15f * (box[from].Hi[2] - box[from].Lo[2]) };
		cut.Axis = (d[0] >= d[1] && d[0] >= d[2]) ? 0 : ((d[1] >= d[2]) ? 1 : 2);
		float const low = box[from].Lo[size_t(cut.Axis)];
		float const length = box[from].Hi[size_t(cut.Axis)] - low;
		cut.Phase = 6.2831853f * Hash01(CUT_SEED, uint32_t(count));
		cut.Rough = 0.05f * length + 0.8f;
		cut.At = low + length * (0.42f + 0.16f * Hash01(CUT_SEED, 64u + uint32_t(count)));

		std::vector<uint32_t> keep, go;
		std::unordered_map<uint64_t, uint32_t> crossed;
		auto const cross = [&](uint32_t a, uint32_t b, float side_a, float side_b) {
			auto const [at, fresh] = crossed.try_emplace(Detail::Edge(a, b), 0u);
			if (fresh) {
				float const share = side_a / (side_a - side_b);
				at->second = (a < b) ? work.Between(a, b, share) : work.Between(b, a, 1.0f - share);
			}
			return at->second;
		};
		for (uint32_t const f : faces[from]) {
			uint32_t const g = group[f];
			if (fitting[g]) {
				(cut.Side(middle[g]) > 0.0f ? go : keep).push_back(f);
				continue;
			}
			uint32_t const v[3] = { work.Index[f * 3u], work.Index[f * 3u + 1u], work.Index[f * 3u + 2u] };
			float const side[3] = { cut.Side(work.At[v[0]]), cut.Side(work.At[v[1]]), cut.Side(work.At[v[2]]) };
			int const over = int(side[0] > 0.0f) + int(side[1] > 0.0f) + int(side[2] > 0.0f);
			if (over == 0 || over == 3) {
				(over == 3 ? go : keep).push_back(f);
				continue;
			}
			// One corner is alone on its side: it keeps the face, and what is left over makes two.
			int a = 0;
			while ((side[a] > 0.0f) != (over == 1)) {
				++a;
			}
			int const b = (a + 1) % 3, c = (a + 2) % 3;
			uint32_t const ab = cross(v[a], v[b], side[a], side[b]);
			uint32_t const ca = cross(v[c], v[a], side[c], side[a]);
			work.Index[f * 3u] = v[a];
			work.Index[f * 3u + 1u] = ab;
			work.Index[f * 3u + 2u] = ca;
			(over == 1 ? go : keep).push_back(f);
			uint32_t const rest_of[6] = { ab, v[b], v[c], ab, v[c], ca };
			for (int k = 0; k < 2; ++k) {
				(over == 1 ? keep : go).push_back(uint32_t(work.Index.size() / 3u));
				work.Index.insert(work.Index.end(), rest_of + 3 * k, rest_of + 3 * k + 3);
				group.push_back(g);
			}
		}
		if (keep.empty() || go.empty()) {
			whole[from] = true;		// Nothing but fittings on one side: it stays as it is.
			continue;
		}
		faces[from].swap(keep);
		faces[count].swap(go);
		out.List[count].Node = out.List[from].Node;
		measure(from);
		measure(count);
		++count;
	}

	// Corners of its own for each piece, its middle and its outermost points.
	std::vector<Vertex> cut_verts;
	std::vector<uint32_t> cut_indices, own(verts.size());
	cut_verts.reserve(verts.size() + verts.size() / 4u);
	cut_indices.reserve(work.Index.size());
	float total = 0.0f;
	for (int p = 0; p < count; ++p) {
		Piece & piece = out.List[p];
		std::fill(own.begin(), own.end(), UINT32_MAX);
		float farthest[POINTS];
		std::fill(farthest, farthest + POINTS, -1.0e30f);
		for (uint32_t const f : faces[p]) {
			float q[3][3];
			for (uint32_t k = 0; k < 3u; ++k) {
				uint32_t const i = work.Index[f * 3u + k];
				std::copy(verts[i].Pos, verts[i].Pos + 3, q[k]);
				if (own[i] == UINT32_MAX) {
					own[i] = uint32_t(cut_verts.size());
					cut_verts.push_back(verts[i]);
					cut_verts.back().UvNode[2] = float(p);
					for (int dir = 0, slot = 0; dir < 27; ++dir) {
						if (dir == 13) {
							continue;		// No direction.
						}
						float const out_there = float(dir % 3 - 1) * q[k][0] + float((dir / 3) % 3 - 1) * q[k][1] + float(dir / 9 - 1) * q[k][2];
						if (out_there > farthest[slot]) {
							farthest[slot] = out_there;
							std::copy(q[k], q[k] + 3, piece.Points[slot]);
						}
						++slot;
					}
				}
				cut_indices.push_back(own[i]);
			}
			float const e[3] = { q[1][0] - q[0][0], q[1][1] - q[0][1], q[1][2] - q[0][2] };
			float const g[3] = { q[2][0] - q[0][0], q[2][1] - q[0][1], q[2][2] - q[0][2] };
			float const n[3] = { e[1] * g[2] - e[2] * g[1], e[2] * g[0] - e[0] * g[2], e[0] * g[1] - e[1] * g[0] };
			float const area = 0.5f * std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
			piece.Share += area;
			for (int c = 0; c < 3; ++c) {
				piece.Centre[c] += area * (q[0][c] + q[1][c] + q[2][c]) / 3.0f;
			}
		}
		for (float & c : piece.Centre) {
			c /= std::max(piece.Share, 1.0e-6f);
		}
		total += piece.Share;
	}
	for (int p = 0; p < count; ++p) {
		out.List[p].Share /= std::max(total, 1.0e-6f);
	}
	out.Count = count;
	verts.swap(cut_verts);
	indices.swap(cut_indices);
}


/// Seconds after the building's death, of the collapse style in force (option "Collapse style", 0 the classic one).
struct Times
{
	float Release = 0.0f;			// It shakes until then.
	float Blow = 0.0f;				// Blowout: the pieces fly.
	float Tip = 0.0f;				// Topple: the part above the break starts to turn ...
	float Impact = 0.0f;			// ... and hits the ground.
	float Sink = 0.0f;				// The heap starts to go into the ground,
	float Gone = 0.0f;				// and is out of sight.
};

inline Times Times_Of(CollapseMath::Mode mode, CollapseMath::Kind kind, int style, bool tower, bool c4)
{
	namespace Look = CollapseMath::Look;
	Times t;
	t.Release = Look::DELAY_S;
	if (style == 0) {
		t.Blow = c4 ? Look::BLOWOUT_PRE_C4_S : Look::BLOWOUT_PRE_S;
		t.Tip = Look::TOPPLE_DELAY_S;
		t.Impact = t.Tip + Look::TOPPLE_FALL_S;
		switch (mode) {
			case CollapseMath::COLLAPSE_BLOWOUT: t.Gone = t.Blow + Look::BLOWOUT_CHUNK_LIFE_S; break;
			case CollapseMath::COLLAPSE_TOPPLE: t.Gone = t.Impact + Look::TOPPLE_SETTLE_S + 0.6f; break;
			case CollapseMath::COLLAPSE_IMPLODE: t.Gone = Look::IMPLODE_COOK_S + Look::IMPLODE_BUCKLE_S + 0.3f; break;
			default: t.Gone = Look::DELAY_S + Look::STAGGER_S[kind] + Look::DROP_S[kind] / (1.0f + Look::SPEED_SPREAD); break;
		}
		t.Sink = t.Gone - 0.9f;
		return t;
	}
	CollapseSurf::Box box;
	box.Variant = (style == 2) ? CollapseSurf::VARIANT_FALL : CollapseSurf::VARIANT_CRUSH;
	box.Mode = int(mode);
	box.MaxTall = tower ? 1000.0f : 0.0f;
	t.Blow = 0.55f * Look::DELAY_S;
	t.Tip = CollapseSurf::Topple_Tip_Start();
	t.Impact = CollapseSurf::Topple_Impact_Time(box);
	t.Sink = CollapseSurf::Sink_Start(box);
	t.Gone = t.Sink + CollapseSurf::SINK_S;
	return t;
}


/*
 * One building's fall. Make reads how it stood; Pose then gives a matrix for each piece. All of it follows from the seed and the time, so
 * it is the same at any frame rate. Heavy: everything speeds up with gravity, and what lands stays, tilted, in a heap that the ground takes.
 */
class Fall
{
public:
	static constexpr float DEG = 0.017453293f;
	static constexpr float GRAVITY = 240.0f;		// Mesh units a second squared.
	static constexpr float BLOW_GRAVITY = 300.0f;
	static constexpr float TIP_ANGLE = 82.0f * DEG;

	/// The nodes of the standing body as it was last drawn, about its draw point. hidden: pieces not to be shown.
	void Make(Pieces const & pieces, Mat34 const * nodes, unsigned hidden, CollapseMath::Mode mode, Times const & times, uint32_t seed)
	{
		Count = pieces.Count;
		Hidden = hidden;
		How = mode;
		T = times;
		Seed = seed;
		Split = 0.0f;
		UpperCount = 0;
		float lo[3] = { 1.0e9f, 1.0e9f, 1.0e9f }, hi[3] = { -1.0e9f, -1.0e9f, -1.0e9f };
		for (int i = 0; i < Count; ++i) {
			Piece const & from = pieces.List[i];
			Part & p = Parts[i];
			p = Part();
			p.Stood = nodes[from.Node];
			p.Share = from.Share;
			p.Stood.Transform_Point(from.Centre[0], from.Centre[1], from.Centre[2], p.C[0], p.C[1], p.C[2]);
			for (int k = 0; k < POINTS; ++k) {
				float at[3];
				p.Stood.Transform_Point(from.Points[k][0], from.Points[k][1], from.Points[k][2], at[0], at[1], at[2]);
				for (int c = 0; c < 3; ++c) {
					p.Off[k][c] = at[c] - p.C[c];
					if (at[2] > -1.0f && Shown(i)) {
						lo[c] = std::min(lo[c], at[c]);
						hi[c] = std::max(hi[c], at[c]);
					}
				}
				p.Top = std::max(p.Top, p.Off[k][2]);
			}
			if (p.C[2] + p.Top <= 0.0f) {
				Hidden |= 1u << i;		// Under the ground, as the parts of a building that goes up.
			}
		}
		if (lo[0] > hi[0]) {
			Count = 0;
			return;
		}
		for (int c = 0; c < 2; ++c) {
			Middle[c] = 0.5f * (lo[c] + hi[c]);
			Half[c] = std::max(0.5f * (hi[c] - lo[c]), 4.0f);
		}
		Height = std::max(hi[2], 6.0f);
		if (How == CollapseMath::COLLAPSE_TOPPLE) {
			Find_Upper();
		}
		for (int i = 0; i < Count; ++i) {
			if (Shown(i)) {
				Plan(i);
			}
		}
	}

	/// How far each piece has moved from where it stood, about the draw point. False when all of it is gone.
	bool Pose(float t, Mat34 * out) const
	{
		if (Count == 0 || t >= T.Gone) {
			return false;
		}
		float shake[2] = {};
		Shake(t, shake);
		Mat34 tipped = Mat34::Identity();
		if (UpperCount > 0) {
			float const u = std::clamp((t - T.Tip) / (T.Impact - T.Tip), 0.0f, 1.0f);
			tipped = Tipped(u);
			tipped.M[11] += std::max(-0.5f - Lowest(tipped), 0.0f);
		}
		for (int i = 0; i < Count; ++i) {
			if (!Shown(i)) {
				out[i] = Mat34();
				continue;
			}
			Part const & p = Parts[i];
			Mat34 turn = Mat34::Identity();
			float c[3] = { p.C[0], p.C[1], p.C[2] };
			float const since = t - p.Start;
			if (p.Kind == UPPER) {
				turn = Turn_Of(tipped);
				tipped.Transform_Point(p.C[0], p.C[1], p.C[2], c[0], c[1], c[2]);
			}
			if (since > 0.0f) {
				switch (p.Kind) {
					case UPPER: {
						float const u = std::min(since / p.Time, 1.0f);
						float const q = u * u;
						float const x = std::min(since / 0.22f, 1.0f);
						turn = GpuMeshPose::Multiply(Turned(p.Axis, p.Angle * q), turn);
						c[0] = p.Landed[0] + p.Move[0] * q;
						c[1] = p.Landed[1] + p.Move[1] * q;
						c[2] = p.Landed[2] - p.Drop * q + 2.2f * (0.4f + 0.6f * H(i, 6)) * 4.0f * x * (1.0f - x) * (1.0f - 0.5f * q);
						break;
					}
					case DOWN: {
						float const u = std::min(since / p.Time, 1.0f);
						float const q = u * u;
						turn = GpuMeshPose::Multiply(Mat34::RotZ(p.Yaw * q), Turned(p.Axis, p.Angle * q));
						c[0] += p.Move[0] * q;
						c[1] += p.Move[1] * q;
						c[2] -= p.Drop * q;
						break;
					}
					case BLOWN: {
						// Out and down, one bounce, a short slide.
						float const a = std::min(since, p.Hit);
						float const b = std::clamp(since - p.Hit, 0.0f, p.Hop);
						float const e = std::clamp((since - p.Hit - p.Hop) / 0.30f, 0.0f, 1.0f);
						float const way = a + 0.45f * b + 0.35f * 0.30f * (e - 0.5f * e * e);
						turn = Turned(p.Axis, p.Angle * std::min(since / p.Spin, 1.0f));
						float const lies = -Low(p, turn);
						float const z = (b <= 0.0f) ? p.C[2] + p.Up * a - 0.5f * BLOW_GRAVITY * a * a : lies + p.Back * b - 0.5f * BLOW_GRAVITY * b * b;
						float const settled = (b + 0.3f * e) / (p.Hop + 0.3f);
						c[0] += p.Move[0] * way;
						c[1] += p.Move[1] * way;
						c[2] = std::max(z, lies) - p.Bury * settled * settled;
						break;
					}
					default:
						break;
				}
			}
			float const sinks = T.Sink + 0.22f * H(i, 8) * (T.Gone - T.Sink);
			if (t > sinks) {
				float const u = (t - sinks) / (T.Gone - sinks);
				if (p.Kind == FLAT) {
					turn = Turned(p.Axis, p.Angle * u);		// So that its edges go one after another.
				}
				c[2] -= (p.Rise + 1.5f) * u * u;
			}
			Mat34 move = turn;
			float x = 0.0f, y = 0.0f, z = 0.0f;
			turn.Rotate_Vec(p.C[0], p.C[1], p.C[2], x, y, z);
			move.M[3] = c[0] - x + (since <= 0.0f ? shake[0] : 0.0f);
			move.M[7] = c[1] - y + (since <= 0.0f ? shake[1] : 0.0f);
			move.M[11] = c[2] - z;
			out[i] = move;
		}
		return true;
	}

	/// How far the whole of it is shaken before anything breaks.
	void Shake(float t, float (&out)[2]) const
	{
		out[0] = out[1] = 0.0f;
		if (t > 0.02f && t < T.Release) {
			float const u = (t - 0.02f) / (T.Release - 0.02f);
			float const a = 0.8f * std::sin(GpuMeshPose::PI_F * u) * (0.45f + 0.55f * u);
			float const phase = 6.2831853f * Hash01(Seed, 333u);
			out[0] = std::sin(67.0f * t + phase) * a;
			out[1] = std::cos(53.0f * t + phase * 1.3f) * a;
		}
	}

	/// When the first piece may move: until then it stands whole, and its lights go out by then.
	float Breaks_At(void) const
	{
		switch (How) {
			case CollapseMath::COLLAPSE_BLOWOUT: return T.Blow;
			case CollapseMath::COLLAPSE_TOPPLE: return T.Tip;
			case CollapseMath::COLLAPSE_IMPLODE: return 0.65f * T.Release;
			default: return T.Release;
		}
	}

	/// The piece nearest to a place on the standing body, which what was a model of its own rides on. -1: none.
	int Nearest(float x, float y, float z) const
	{
		int best = -1;
		float least = 1.0e30f;
		for (int i = 0; i < Count; ++i) {
			float const dx = Parts[i].C[0] - x, dy = Parts[i].C[1] - y, dz = Parts[i].C[2] - z;
			float const d = dx * dx + dy * dy + 0.25f * dz * dz;
			if (Shown(i) && Parts[i].Kind != FLAT && d < least) {
				least = d;
				best = i;
			}
		}
		return best;
	}

	int Size(void) const
	{
		return Count;
	}

	/// The pieces that are not to be drawn.
	unsigned Left_Out(void) const
	{
		return Hidden;
	}

	/// How a piece stood. Where it is: Pose, times this.
	Mat34 const & Stood(int piece) const
	{
		return Parts[piece].Stood;
	}

	Times const & When(void) const
	{
		return T;
	}

private:
	enum KindType { DOWN, FLAT, UPPER, BLOWN };

	struct Part
	{
		KindType Kind = DOWN;
		Mat34 Stood = Mat34::Identity();
		float C[3] = {};
		float Off[POINTS][3] = {};
		float Share = 0.0f;
		float Top = 0.0f;			// Of its points over its middle.
		float Axis[3] = { 1.0f, 0.0f, 0.0f };
		float Angle = 0.0f, Yaw = 0.0f;
		float Move[2] = {};			// Blown: a second; the others: altogether.
		float Landed[3] = {};
		float Drop = 0.0f;
		float Start = 0.0f, Time = 1.0f;
		float Up = 0.0f, Spin = 1.0f, Hit = 0.0f, Back = 0.0f, Hop = 0.0f, Bury = 0.0f;
		float Rise = 0.0f;			// Its highest point in the heap: so far it goes down at the end.
	};

	bool Shown(int i) const
	{
		return ((Hidden >> i) & 1u) == 0u;
	}

	float H(int i, int k) const
	{
		return Hash01(Seed, uint32_t(977 * i + k + 7));
	}

	static Mat34 Turned(float const axis[3], float angle)
	{
		float const s = std::sin(angle), c = std::cos(angle), t = 1.0f - c;
		float const x = axis[0], y = axis[1], z = axis[2];
		return Mat34{ { t * x * x + c, t * x * y - s * z, t * x * z + s * y, 0.0f, t * x * y + s * z, t * y * y + c, t * y * z - s * x, 0.0f,
			t * x * z - s * y, t * y * z + s * x, t * z * z + c, 0.0f } };
	}

	static Mat34 Turn_Of(Mat34 const & m)
	{
		Mat34 r = m;
		r.M[3] = r.M[7] = r.M[11] = 0.0f;
		return r;
	}

	static float Low(Part const & p, Mat34 const & turn)
	{
		float low = 1.0e9f;
		for (float const (&q)[3] : p.Off) {
			low = std::min(low, turn.M[8] * q[0] + turn.M[9] * q[1] + turn.M[10] * q[2]);
		}
		return low;
	}

	static float High(Part const & p, Mat34 const & turn)
	{
		float high = -1.0e9f;
		for (float const (&q)[3] : p.Off) {
			high = std::max(high, turn.M[8] * q[0] + turn.M[9] * q[1] + turn.M[10] * q[2]);
		}
		return high;
	}

	/// The part above the break, turned about its hinge: it falls as a whole.
	Mat34 Tipped(float u) const
	{
		float const axis[3] = { -Way[1], Way[0], 0.0f };
		Mat34 m = Turned(axis, TIP_ANGLE * u * u);
		float x = 0.0f, y = 0.0f, z = 0.0f;
		m.Rotate_Vec(Hinge[0], Hinge[1], Hinge[2], x, y, z);
		float const toward = 8.0f * u * u * GpuMeshPose::INV_SQRT2;		// The viewer, so that it falls before its stump.
		m.M[3] = Hinge[0] + toward - x;
		m.M[7] = Hinge[1] - toward - y;
		m.M[11] = Hinge[2] - UpperDrop * u * u * u - z;
		return m;
	}

	float Lowest(Mat34 const & m) const
	{
		float low = 1.0e9f;
		for (int i = 0; i < Count; ++i) {
			if (Parts[i].Kind == UPPER && Shown(i)) {
				float x = 0.0f, y = 0.0f, z = 0.0f;
				m.Transform_Point(Parts[i].C[0], Parts[i].C[1], Parts[i].C[2], x, y, z);
				low = std::min(low, z + Low(Parts[i], m));
			}
		}
		return low;
	}

	void Find_Upper(void)
	{
		Split = Height * (0.34f + 0.12f * Hash01(Seed, 51u));		// As collapsesurf.h, Topple_Split_Z and Topple_Side.
		Way[0] = Way[1] = (Hash01(Seed, 99u) < 0.5f ? -1.0f : 1.0f) * GpuMeshPose::INV_SQRT2;
		float middle[2] = {}, weight = 0.0f;
		for (int i = 0; i < Count; ++i) {
			Part & p = Parts[i];
			if (Shown(i) && p.C[2] > Split) {
				p.Kind = UPPER;
				++UpperCount;
				weight += p.Share;
				middle[0] += p.Share * p.C[0];
				middle[1] += p.Share * p.C[1];
			}
		}
		if (UpperCount == 0) {
			return;
		}
		middle[0] /= std::max(weight, 1.0e-6f);
		middle[1] /= std::max(weight, 1.0e-6f);
		float reach = 0.0f;
		for (int i = 0; i < Count; ++i) {
			for (float const (&q)[3] : Parts[i].Off) {
				if (Parts[i].Kind == UPPER) {
					reach = std::max(reach, (Parts[i].C[0] + q[0] - middle[0]) * Way[0] + (Parts[i].C[1] + q[1] - middle[1]) * Way[1]);
				}
			}
		}
		Hinge[0] = middle[0] + Way[0] * 0.45f * reach;
		Hinge[1] = middle[1] + Way[1] * 0.45f * reach;
		Hinge[2] = Split;
		UpperDrop = 0.0f;
		UpperDrop = Lowest(Tipped(1.0f)) + 1.0f;
	}

	void Plan(int i)
	{
		Part & p = Parts[i];
		float const rx = (p.C[0] - Middle[0]) / Half[0], ry = (p.C[1] - Middle[1]) / Half[1];
		float const edge = std::min(std::max(std::fabs(rx), std::fabs(ry)), 1.0f);
		float const far_out = std::sqrt(rx * rx + ry * ry);
		float const any = 6.2831853f * H(i, 0);
		float const out[2] = { far_out > 0.12f ? rx / far_out : std::cos(any), far_out > 0.12f ? ry / far_out : std::sin(any) };
		float const narrow = std::min(Half[0], Half[1]);
		float tall = Height;
		float level = std::clamp(p.C[2] / tall, 0.0f, 1.0f);
		p.Axis[0] = -out[1];
		p.Axis[1] = out[0];
		p.Axis[2] = 0.0f;

		if (p.Kind == UPPER) {
			Mat34 lands = Tipped(1.0f);
			lands.M[11] += std::max(-0.5f - Lowest(lands), 0.0f);
			lands.Transform_Point(p.C[0], p.C[1], p.C[2], p.Landed[0], p.Landed[1], p.Landed[2]);
			float const a = 6.2831853f * H(i, 1);
			p.Axis[0] = std::cos(a);
			p.Axis[1] = std::sin(a);
			p.Angle = (6.0f + 16.0f * H(i, 2)) * DEG;
			Mat34 const lies = GpuMeshPose::Multiply(Turned(p.Axis, p.Angle), Turn_Of(lands));
			float const high = High(p, lies);
			p.Rise = std::min(high - Low(p, lies), 3.0f + 0.12f * tall + 5.0f * H(i, 3));
			p.Drop = p.Landed[2] - std::min(p.Rise - high, p.Landed[2]);
			float const along = (H(i, 4) * 2.0f - 0.6f) * 4.0f;
			float const aside = (H(i, 5) * 2.0f - 1.0f) * 3.0f * GpuMeshPose::INV_SQRT2;
			p.Move[0] = Way[0] * along + aside;
			p.Move[1] = Way[1] * along - aside;
			p.Start = T.Impact;
			p.Time = std::max(std::sqrt(2.0f * p.Drop / GRAVITY), 0.22f);
			return;
		}
		if (How == CollapseMath::COLLAPSE_BLOWOUT && !(p.C[2] < 0.2f * tall && edge < 0.6f) && p.C[2] + Low(p, Mat34::Identity()) > -2.0f) {
			Plan_Blown(i, out, edge, level);
			return;
		}
		if (p.C[2] + p.Top < 2.0f * APRON) {
			p.Kind = FLAT;
			p.Start = T.Sink;
			p.Angle = (H(i, 1) < 0.5f ? 4.0f : -4.0f) * DEG;
			float reach = 0.0f;
			for (float const (&q)[3] : p.Off) {
				reach = std::max(reach, std::sqrt(q[0] * q[0] + q[1] * q[1]));
			}
			p.Rise = p.C[2] + p.Top + 4.0f * DEG * reach;
			return;
		}
		bool const stump = How == CollapseMath::COLLAPSE_TOPPLE;
		if (stump) {
			tall = std::max(Split, 6.0f);
			level = std::min(level * Height / tall, 1.0f);
		}
		float const heap = std::min((3.0f + 0.11f * tall) * (0.45f + 0.55f * H(i, 2)) * (1.15f - 0.55f * edge), 0.42f * (p.C[2] + p.Top) + 0.5f);
		float inward = 0.0f;
		if (How == CollapseMath::COLLAPSE_IMPLODE) {
			// The outer walls lean in over what falls between them.
			p.Start = 0.65f * T.Release + 0.30f * edge + 0.16f * (1.0f - level) + 0.09f * H(i, 1);
			p.Angle = -(12.0f + 32.0f * H(i, 3) * edge + 14.0f * edge) * std::min(level * 4.0f, 1.0f) * DEG;
			inward = p.C[2] * std::sin(-p.Angle) * 0.7f + 0.06f * narrow * edge;
		} else {
			// The upper parts drop first.
			p.Start = (stump ? T.Impact - 0.18f : T.Release + 0.05f) + 0.40f * (1.0f - level) + 0.10f * H(i, 1);
			if (level > 0.45f) {
				p.Angle = -(9.0f + 14.0f * H(i, 3)) * DEG;
				inward = 0.10f * narrow * edge + 1.0f;
			} else {
				p.Angle = (5.0f + 11.0f * H(i, 3)) * DEG;
				inward = -(1.0f + 2.0f * H(i, 4));
			}
		}
		p.Yaw = (H(i, 5) - 0.5f) * 14.0f * DEG;
		p.Move[0] = -out[0] * inward;
		p.Move[1] = -out[1] * inward;
		Mat34 const lies = Turned(p.Axis, p.Angle);
		float const low = Low(p, lies), high = High(p, lies), size = high - low;
		float const z = std::min(size > heap ? heap - high : 0.5f * (heap - size) - low, p.C[2]);
		p.Drop = p.C[2] - z;
		p.Rise = z + high;
		p.Time = std::max(std::sqrt(2.0f * p.Drop / GRAVITY), 0.25f);
	}

	/// Thrown outward: it comes to rest the way it lies lowest.
	void Plan_Blown(int i, float const out[2], float edge, float level)
	{
		Part & p = Parts[i];
		p.Kind = BLOWN;
		float size[3];
		for (int c = 0; c < 3; ++c) {
			float lo = 1.0e9f, hi = -1.0e9f;
			for (float const (&q)[3] : p.Off) {
				lo = std::min(lo, q[c]);
				hi = std::max(hi, q[c]);
			}
			size[c] = hi - lo;
		}
		int const thin = (size[0] <= size[1] && size[0] <= size[2]) ? 0 : ((size[1] <= size[2]) ? 1 : 2);
		if (thin != 2) {
			// A wall turns over its foot.
			float const axis[2] = { thin == 1 ? -1.0f : 0.0f, thin == 0 ? 1.0f : 0.0f };
			float const sign = (axis[0] * p.Axis[0] + axis[1] * p.Axis[1] >= 0.0f) ? 1.0f : -1.0f;
			p.Axis[0] = axis[0] * sign;
			p.Axis[1] = axis[1] * sign;
		}
		float best = 1.0e9f;
		int const first = int(3.0f * H(i, 1)) % 3;
		for (int k = 0; k < 3; ++k) {
			float const angle = (90.0f * float(1 + (first + k) % 3) + (H(i, 2) - 0.5f) * 24.0f) * DEG;
			Mat34 const lies = Turned(p.Axis, angle);
			float const high = High(p, lies) - Low(p, lies);
			if (high < 0.9f * best) {
				best = high;
				p.Angle = angle;
			}
		}
		float const heavy = 1.0f - 0.35f * std::min(p.Share / 0.1f, 1.0f);
		float const speed = (14.0f + 30.0f * H(i, 3)) * (0.70f + 0.30f * edge) * heavy;
		float const aside = (H(i, 4) - 0.5f) * 14.0f;
		p.Move[0] = out[0] * speed - out[1] * aside;
		p.Move[1] = out[1] * speed + out[0] * aside;
		p.Up = (26.0f + 70.0f * H(i, 5)) * (0.35f + 0.65f * level) * heavy;
		// Turning, it touches the ground when its lowest corner does.
		float const over_ground = std::max(p.C[2] + Low(p, Mat34::Identity()), 0.0f);
		float const flight = (p.Up + std::sqrt(p.Up * p.Up + 2.0f * BLOW_GRAVITY * over_ground)) / BLOW_GRAVITY;
		float reach = 0.0f;
		for (float const (&q)[3] : p.Off) {
			reach = std::max(reach, std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]));
		}
		p.Spin = std::max(1.15f * flight, p.Angle * reach / 180.0f);		// A big one near the ground is not flung round.
		for (p.Hit = 0.4f * flight; p.Hit < flight + 1.0f; p.Hit += 1.0f / 120.0f) {		// Later than that when it tips over flat.
			float const z = p.C[2] + p.Up * p.Hit - 0.5f * BLOW_GRAVITY * p.Hit * p.Hit;
			if (z + Low(p, Turned(p.Axis, p.Angle * std::min(p.Hit / p.Spin, 1.0f))) <= 0.0f) {
				break;
			}
		}
		p.Back = std::clamp(CollapseMath::Look::BLOWOUT_BOUNCE * (BLOW_GRAVITY * p.Hit - p.Up), 4.0f, 46.0f);
		p.Hop = 2.0f * p.Back / BLOW_GRAVITY;
		p.Start = T.Blow + 0.05f * H(i, 6);
		p.Rise = High(p, Turned(p.Axis, p.Angle)) - Low(p, Turned(p.Axis, p.Angle));
		p.Bury = 0.30f * p.Rise;
	}

	Part Parts[PIECES_MAX];
	int Count = 0;
	unsigned Hidden = 0u;
	CollapseMath::Mode How = CollapseMath::COLLAPSE_SINK;
	Times T;
	uint32_t Seed = 0u;
	float Middle[2] = {}, Half[2] = {};
	float Height = 0.0f;
	float Split = 0.0f;
	int UpperCount = 0;
	float Way[2] = {}, Hinge[3] = {}, UpperDrop = 0.0f;
};

}	// namespace GpuMeshWreck
