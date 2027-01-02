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

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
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

/*
 * Pure, engine-free offline-cooker & runtime shared geometry metadata builders for TSM4 CompMeta.
 * Used identically by gpumesh.cpp and tools/tsm_compress/tsm4_pack.cpp so cooked metadata matches
 * runtime computation bit-for-bit.
 */
namespace GpuMeshMeta {

inline constexpr int COPLANAR_TIERS = 5;
inline constexpr float COPLANAR_BIAS_STEP = 0.0045f;
inline constexpr float COPLANAR_DIST_MAX = 0.018f;
inline constexpr float COPLANAR_NORMAL_DOT = 0.995f;
inline constexpr float COPLANAR_OVERLAP_EPS = 1.0e-3f;
inline constexpr float CULL_MAX_INVERTED_SHARE = 0.005f;
inline constexpr int64_t COPLANAR_PAIR_BUDGET = 4000000;
inline constexpr float SHADOW_TOP_AREA = 0.99f;
inline constexpr float REACH_SPARE = 6.0f;

inline bool Name_Equals_Ascii_CI(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) return false;
	size_t i = 0;
	for (; a[i] != '\0' && b[i] != '\0'; ++i) {
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
			return false;
		}
	}
	return a[i] == '\0' && b[i] == '\0';
}

inline bool Tri_Overlap_2D(
	float ax0, float ay0, float ax1, float ay1, float ax2, float ay2,
	float bx0, float by0, float bx1, float by1, float bx2, float by2)
{
	float const eps = COPLANAR_OVERLAP_EPS;
	float const aminx = std::min({ ax0, ax1, ax2 }), amaxx = std::max({ ax0, ax1, ax2 });
	float const bminx = std::min({ bx0, bx1, bx2 }), bmaxx = std::max({ bx0, bx1, bx2 });
	if (amaxx <= bminx + eps || bmaxx <= aminx + eps) {
		return false;
	}
	float const aminy = std::min({ ay0, ay1, ay2 }), amaxy = std::max({ ay0, ay1, ay2 });
	float const bminy = std::min({ by0, by1, by2 }), bmaxy = std::max({ by0, by1, by2 });
	if (amaxy <= bminy + eps || bmaxy <= aminy + eps) {
		return false;
	}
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
			if (len < 1.0e-6f) {
				continue;
			}
			nx /= len;
			ny /= len;
			float const a0 = nx * ax0 + ny * ay0, a1 = nx * ax1 + ny * ay1, a2 = nx * ax2 + ny * ay2;
			float const b0 = nx * bx0 + ny * by0, b1 = nx * bx1 + ny * by1, b2 = nx * bx2 + ny * by2;
			float const alo = std::min({ a0, a1, a2 }), ahi = std::max({ a0, a1, a2 });
			float const blo = std::min({ b0, b1, b2 }), bhi = std::max({ b0, b1, b2 });
			if (ahi <= blo + eps || bhi <= alo + eps) {
				return false;
			}
		}
	}
	return true;
}

inline bool Should_Cull_Building_Mesh(uint32_t node_count, char const * const * node_names,
	float const (*rest_pos)[3], uint8_t const * body_node_map,
	GpuMeshFormat::Vertex const * verts, size_t vert_count,
	uint32_t const * indices, size_t index_count)
{
	for (uint32_t n = 0; n < node_count; ++n) {
		if (Name_Equals_Ascii_CI(node_names[n], "cloth")
			|| Name_Equals_Ascii_CI(node_names[n], "flag")
			|| Name_Equals_Ascii_CI(node_names[n], "mount")) {
			return false;
		}
	}
	double total_area = 0.0;
	double inverted_area = 0.0;
	for (size_t t = 0; t + 2 < index_count; t += 3) {
		GpuMeshFormat::Vertex const & a = verts[indices[t]];
		GpuMeshFormat::Vertex const & b = verts[indices[t + 1]];
		GpuMeshFormat::Vertex const & c = verts[indices[t + 2]];
		float const e1x = b.Pos[0] - a.Pos[0], e1y = b.Pos[1] - a.Pos[1], e1z = b.Pos[2] - a.Pos[2];
		float const e2x = c.Pos[0] - a.Pos[0], e2y = c.Pos[1] - a.Pos[1], e2z = c.Pos[2] - a.Pos[2];
		float const fx = e1y * e2z - e1z * e2y;
		float const fy = e1z * e2x - e1x * e2z;
		float const fz = e1x * e2y - e1y * e2x;
		float const fl = std::sqrt(fx * fx + fy * fy + fz * fz);
		if (fl < 1.0e-6f) {
			continue;
		}
		total_area += double(fl);
		float const anx = a.Normal[0] + b.Normal[0] + c.Normal[0];
		float const any = a.Normal[1] + b.Normal[1] + c.Normal[1];
		float const anz = a.Normal[2] + b.Normal[2] + c.Normal[2];
		float const al = std::sqrt(anx * anx + any * any + anz * anz);
		if (al > 1.0e-6f && (fx * anx + fy * any + fz * anz) < -0.25f * fl * al) {
			inverted_area += double(fl);
		}
	}
	if (total_area <= 0.0 || inverted_area > double(CULL_MAX_INVERTED_SHARE) * total_area) {
		return false;
	}
	std::vector<float> places;
	std::vector<uint32_t> nodes;
	places.reserve(vert_count * 3u);
	nodes.reserve(vert_count);
	for (size_t i = 0; i < vert_count; ++i) {
		GpuMeshFormat::Vertex const & v = verts[i];
		uint32_t const vn = v.NodeIdx % GpuMeshFormat::NODE_LIGHT;
		for (int c = 0; c < 3; ++c) places.push_back(rest_pos[vn][c] + v.Pos[c]);
		nodes.push_back(body_node_map != nullptr ? uint32_t(body_node_map[vn]) : vn);
	}
	std::vector<uint32_t> tris(indices, indices + index_count);
	return !GpuMeshBacks::Shows(places, nodes, tris);
}

// Computes deterministic per-triangle coplanar tie-breaker tiers (0..4). Returns false if all tiers are 0 (out_tiers left empty).
inline bool Compute_Coplanar_Tiers(GpuMeshFormat::Vertex const * verts, size_t vert_count,
	uint32_t const * indices, size_t index_count, bool cull_backfaces, uint8_t const * body_node,
	std::vector<uint8_t> & out_tiers)
{
	out_tiers.clear();
	size_t const tri_count = index_count / 3u;
	if (verts == nullptr || indices == nullptr || vert_count == 0u || tri_count < 2u) {
		return false;
	}
	struct TriPlane
	{
		uint32_t Tri = 0;
		uint64_t NormKey = 0;
		float Nx = 0.0f, Ny = 0.0f, Nz = 0.0f, D = 0.0f, Cd = 0.0f;
		uint8_t AxisU = 0, AxisV = 1;
		float U0 = 0.0f, V0 = 0.0f, U1 = 0.0f, V1 = 0.0f, U2 = 0.0f, V2 = 0.0f;
		float MinU = 0.0f, MaxU = 0.0f, MinV = 0.0f, MaxV = 0.0f;
	};
	std::vector<TriPlane> planes;
	planes.reserve(tri_count);
	for (size_t t = 0; t < tri_count; ++t) {
		GpuMeshFormat::Vertex const & a = verts[indices[t * 3u + 0u]];
		GpuMeshFormat::Vertex const & b = verts[indices[t * 3u + 1u]];
		GpuMeshFormat::Vertex const & c = verts[indices[t * 3u + 2u]];
		float const e1x = b.Pos[0] - a.Pos[0], e1y = b.Pos[1] - a.Pos[1], e1z = b.Pos[2] - a.Pos[2];
		float const e2x = c.Pos[0] - a.Pos[0], e2y = c.Pos[1] - a.Pos[1], e2z = c.Pos[2] - a.Pos[2];
		float fx = e1y * e2z - e1z * e2y;
		float fy = e1z * e2x - e1x * e2z;
		float fz = e1x * e2y - e1y * e2x;
		float const fl = std::sqrt(fx * fx + fy * fy + fz * fz);
		if (fl < 1.0e-6f) {
			continue;
		}
		fx /= fl;
		fy /= fl;
		fz /= fl;
		float const d = fx * a.Pos[0] + fy * a.Pos[1] + fz * a.Pos[2];
		float cnx = fx, cny = fy, cnz = fz, cd = d;
		if (!cull_backfaces) {
			bool const flip = (std::fabs(cnx) > 1.0e-3f) ? (cnx < 0.0f)
				: ((std::fabs(cny) > 1.0e-3f) ? (cny < 0.0f) : (cnz < 0.0f));
			if (flip) {
				cnx = -cnx;
				cny = -cny;
				cnz = -cnz;
				cd = -cd;
			}
		}
		int const held = int(a.NodeIdx % GpuMeshFormat::NODE_LIGHT);
		uint64_t const node = uint64_t(body_node != nullptr ? int(body_node[held]) : held) & 0xFFu;
		uint64_t const qnx = uint64_t(std::clamp(int(std::floor(cnx * 16.0f + 0.5f)) + 32, 0, 64)) & 0xFFu;
		uint64_t const qny = uint64_t(std::clamp(int(std::floor(cny * 16.0f + 0.5f)) + 32, 0, 64)) & 0xFFu;
		uint64_t const qnz = uint64_t(std::clamp(int(std::floor(cnz * 16.0f + 0.5f)) + 32, 0, 64)) & 0xFFu;

		float const ax = std::fabs(fx), ay = std::fabs(fy), az = std::fabs(fz);
		uint8_t au = 0, av = 1;
		if (ax >= ay && ax >= az) {
			au = 1;
			av = 2;
		} else if (ay >= az) {
			au = 0;
			av = 2;
		}
		TriPlane tp;
		tp.Tri = uint32_t(t);
		tp.NormKey = (node << 24) | (qnx << 16) | (qny << 8) | qnz;
		tp.Nx = fx;
		tp.Ny = fy;
		tp.Nz = fz;
		tp.D = d;
		tp.Cd = cd;
		tp.AxisU = au;
		tp.AxisV = av;
		tp.U0 = a.Pos[au]; tp.V0 = a.Pos[av];
		tp.U1 = b.Pos[au]; tp.V1 = b.Pos[av];
		tp.U2 = c.Pos[au]; tp.V2 = c.Pos[av];
		tp.MinU = std::min({ tp.U0, tp.U1, tp.U2 });
		tp.MaxU = std::max({ tp.U0, tp.U1, tp.U2 });
		tp.MinV = std::min({ tp.V0, tp.V1, tp.V2 });
		tp.MaxV = std::max({ tp.V0, tp.V1, tp.V2 });
		planes.push_back(tp);
	}
	if (planes.size() < 2u) {
		return false;
	}
	std::sort(planes.begin(), planes.end(), [](TriPlane const & a, TriPlane const & b) {
		if (a.NormKey != b.NormKey) return a.NormKey < b.NormKey;
		if (a.Cd != b.Cd) return a.Cd < b.Cd;
		return a.Tri < b.Tri;
	});

	std::vector<std::pair<uint32_t, uint32_t>> edges;
	int64_t budget = COPLANAR_PAIR_BUDGET;
	size_t const n = planes.size();
	size_t bi = 0;
	while (bi < n && budget > 0) {
		size_t bj = bi + 1;
		while (bj < n && planes[bj].NormKey == planes[bi].NormKey) {
			++bj;
		}
		if (bj - bi >= 2u) {
			for (size_t a = bi; a < bj && budget > 0; ++a) {
				TriPlane const & ta = planes[a];
				for (size_t b = a + 1; b < bj; ++b) {
					TriPlane const & tb = planes[b];
					if (tb.Cd - ta.Cd > COPLANAR_DIST_MAX) {
						break;
					}
					if (--budget <= 0) {
						break;
					}
					if (tb.MaxU <= ta.MinU + COPLANAR_OVERLAP_EPS || ta.MaxU <= tb.MinU + COPLANAR_OVERLAP_EPS) {
						continue;
					}
					if (tb.MaxV <= ta.MinV + COPLANAR_OVERLAP_EPS || ta.MaxV <= tb.MinV + COPLANAR_OVERLAP_EPS) {
						continue;
					}
					float const ndot = ta.Nx * tb.Nx + ta.Ny * tb.Ny + ta.Nz * tb.Nz;
					if (cull_backfaces ? (ndot < COPLANAR_NORMAL_DOT) : (std::fabs(ndot) < COPLANAR_NORMAL_DOT)) {
						continue;
					}
					float const dd = (ndot >= 0.0f) ? std::fabs(ta.D - tb.D) : std::fabs(ta.D + tb.D);
					if (dd > COPLANAR_DIST_MAX) {
						continue;
					}
					if (ta.AxisU != tb.AxisU || ta.AxisV != tb.AxisV) {
						continue;
					}
					if (Tri_Overlap_2D(ta.U0, ta.V0, ta.U1, ta.V1, ta.U2, ta.V2,
						tb.U0, tb.V0, tb.U1, tb.V1, tb.U2, tb.V2)) {
						uint32_t const lo = std::min(ta.Tri, tb.Tri);
						uint32_t const hi = std::max(ta.Tri, tb.Tri);
						edges.emplace_back(lo, hi);
					}
				}
			}
		}
		bi = bj;
	}
	if (edges.empty()) {
		return false;
	}

	std::unordered_map<uint32_t, std::vector<uint32_t>> adj;
	std::vector<uint32_t> active;
	for (auto const & e : edges) {
		auto & la = adj[e.first];
		if (la.empty()) active.push_back(e.first);
		la.push_back(e.second);
		auto & lb = adj[e.second];
		if (lb.empty()) active.push_back(e.second);
		lb.push_back(e.first);
	}
	std::sort(active.begin(), active.end());

	out_tiers.assign(tri_count, 0u);
	std::vector<uint8_t> colored(tri_count, 0u);
	bool any_nonzero = false;
	for (uint32_t const t : active) {
		uint32_t used_mask = 0u;
		for (uint32_t const nb : adj[t]) {
			if (colored[nb] != 0u && out_tiers[nb] < 32u) {
				used_mask |= (1u << out_tiers[nb]);
			}
		}
		int pick = 0;
		while (pick < 31 && ((used_mask >> pick) & 1u) != 0u) {
			++pick;
		}
		if (pick >= COPLANAR_TIERS) {
			pick %= COPLANAR_TIERS;
		}
		out_tiers[t] = uint8_t(pick);
		colored[t] = 1u;
		if (pick > 0) {
			any_nonzero = true;
		}
	}
	if (!any_nonzero) {
		out_tiers.clear();
		return false;
	}
	return true;
}

inline void Compute_Support_26(GpuMeshFormat::Vertex const * verts, std::vector<uint32_t> const & which, float (&out_support)[GpuMeshFormat::TSM4_SUPPORT_POINTS][3])
{
	float best[GpuMeshFormat::TSM4_SUPPORT_POINTS];
	std::fill(best, best + GpuMeshFormat::TSM4_SUPPORT_POINTS, -1.0e30f);
	for (uint32_t const i : which) {
		GpuMeshFormat::Vertex const & v = verts[i];
		int k = 0;
		for (int dir = 0; dir < 27; ++dir) {
			if (dir == 13) continue;
			float const dx = float(dir % 3 - 1);
			float const dy = float((dir / 3) % 3 - 1);
			float const dz = float(dir / 9 - 1);
			float const d = dx * v.Pos[0] + dy * v.Pos[1] + dz * v.Pos[2];
			if (d > best[k]) {
				best[k] = d;
				out_support[k][0] = v.Pos[0];
				out_support[k][1] = v.Pos[1];
				out_support[k][2] = v.Pos[2];
			}
			++k;
		}
	}
}

inline void Compute_Shadow_Parts(uint32_t node_count, int const * parents, float const (*pivots)[3],
	GpuMeshFormat::Vertex const * verts, size_t vert_count, uint32_t const * indices, size_t index_count,
	bool is_building, bool is_walker, std::function<bool(int)> const & is_flash_node,
	bool skip_low_bldg, std::vector<GpuMeshFormat::Tsm4ShadowPart> & out_parts)
{
	out_parts.clear();
	if (node_count == 0u || verts == nullptr || indices == nullptr || vert_count == 0u || index_count < 3u) {
		return;
	}
	struct Piece
	{
		int Node = 0;
		std::vector<uint32_t> Corners;
		float Size = 0.0f;
	};
	auto const middle = [&](std::vector<uint32_t> const & corners, size_t face, int axis) {
		return (verts[corners[face]].Pos[axis] + verts[corners[face + 1]].Pos[axis] + verts[corners[face + 2]].Pos[axis]) / 3.0f;
	};
	auto const measure = [&](Piece & piece) {
		float lo[3] = { 1.0e9f, 1.0e9f, 1.0e9f };
		float hi[3] = { -1.0e9f, -1.0e9f, -1.0e9f };
		for (uint32_t const i : piece.Corners) {
			for (int k = 0; k < 3; ++k) {
				lo[k] = std::min(lo[k], verts[i].Pos[k]);
				hi[k] = std::max(hi[k], verts[i].Pos[k]);
			}
		}
		float const d[3] = { hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2] };
		piece.Size = d[0] * d[1] + d[1] * d[2] + d[2] * d[0];
	};

	float base_z[GpuMeshFormat::MAX_NODES] = {};
	for (uint32_t n = 0; n < node_count; ++n) {
		base_z[n] = pivots[n][2] + ((parents[n] >= 0) ? base_z[parents[n]] : 0.0f);
	}
	std::vector<Piece> pieces(node_count);
	for (size_t t = 0; t + 2 < index_count; t += 3) {
		GpuMeshFormat::Vertex const & va = verts[indices[t]];
		GpuMeshFormat::Vertex const & vb = verts[indices[t + 1]];
		GpuMeshFormat::Vertex const & vc = verts[indices[t + 2]];
		uint32_t const na = va.NodeIdx % GpuMeshFormat::NODE_LIGHT;
		uint32_t const nb = vb.NodeIdx % GpuMeshFormat::NODE_LIGHT;
		uint32_t const nc = vc.NodeIdx % GpuMeshFormat::NODE_LIGHT;
		if (skip_low_bldg && is_building
			&& base_z[na] + va.Pos[2] < 1.5f
			&& base_z[nb] + vb.Pos[2] < 1.5f
			&& base_z[nc] + vc.Pos[2] < 1.5f) {
			continue;
		}
		Piece & piece = pieces[na];
		piece.Corners.push_back(indices[t]);
		piece.Corners.push_back(indices[t + 1]);
		piece.Corners.push_back(indices[t + 2]);
	}
	for (uint32_t n = 0; n < node_count; ++n) {
		pieces[n].Node = int(n);
	}
	pieces.erase(std::remove_if(pieces.begin(), pieces.end(), [&](Piece const & piece) {
		return piece.Corners.empty() || (is_flash_node && is_flash_node(piece.Node));
	}), pieces.end());

	if (!is_walker) {
		for (Piece & piece : pieces) {
			measure(piece);
		}
		while (pieces.size() < size_t(GpuMeshFormat::TSM4_SHADOW_PARTS_MAX)) {
			auto const big = std::max_element(pieces.begin(), pieces.end(), [](Piece const & a, Piece const & b) { return a.Size < b.Size; });
			if (big == pieces.end() || big->Size <= 0.0f) {
				break;
			}
			float lo[3] = { 1.0e9f, 1.0e9f, 1.0e9f };
			float hi[3] = { -1.0e9f, -1.0e9f, -1.0e9f };
			for (size_t t = 0; t < big->Corners.size(); t += 3) {
				for (int k = 0; k < 3; ++k) {
					lo[k] = std::min(lo[k], middle(big->Corners, t, k));
					hi[k] = std::max(hi[k], middle(big->Corners, t, k));
				}
			}
			int axis = (hi[1] - lo[1] > hi[0] - lo[0]) ? 1 : 0;
			axis = (hi[2] - lo[2] > hi[axis] - lo[axis]) ? 2 : axis;
			float const cut = 0.5f * (lo[axis] + hi[axis]);
			Piece halves[2];
			for (size_t t = 0; t < big->Corners.size(); t += 3) {
				std::vector<uint32_t> & corners = halves[(middle(big->Corners, t, axis) > cut) ? 1 : 0].Corners;
				corners.insert(corners.end(), big->Corners.begin() + std::ptrdiff_t(t), big->Corners.begin() + std::ptrdiff_t(t) + 3);
			}
			if (halves[0].Corners.empty() || halves[1].Corners.empty()) {
				big->Size = 0.0f;
				continue;
			}
			halves[0].Node = halves[1].Node = big->Node;
			measure(halves[0]);
			measure(halves[1]);
			*big = std::move(halves[0]);
			pieces.push_back(std::move(halves[1]));
		}
	}

	out_parts.reserve(pieces.size());
	for (Piece const & piece : pieces) {
		GpuMeshFormat::Tsm4ShadowPart part;
		part.Node = piece.Node;
		Compute_Support_26(verts, piece.Corners, part.Support);
		out_parts.push_back(part);
	}
}

inline void Compute_Surface_Grid(uint32_t node_count, float const (*rest_pos)[3], bool is_skinned,
	GpuMeshFormat::Vertex const * verts, size_t vert_count, uint32_t const * indices, size_t index_count,
	std::function<bool(uint32_t)> const & is_solid_node,
	bool & out_valid, float (&out_lo)[2], float (&out_hi)[2], float (&out_z)[GpuMeshFormat::TSM4_SURFACE_DIM * GpuMeshFormat::TSM4_SURFACE_DIM])
{
	out_valid = false;
	out_lo[0] = out_lo[1] = 0.0f;
	out_hi[0] = out_hi[1] = 0.0f;
	constexpr int N = int(GpuMeshFormat::TSM4_SURFACE_DIM);
	std::fill(out_z, out_z + N * N, -1.0f);
	if (verts == nullptr || indices == nullptr || vert_count == 0u || index_count < 3u) {
		return;
	}
	float slo[2] = { 1.0e9f, 1.0e9f };
	float shi[2] = { -1.0e9f, -1.0e9f };
	for (size_t i = 0; i < vert_count; ++i) {
		uint32_t const n = verts[i].NodeIdx % GpuMeshFormat::NODE_LIGHT;
		if (n >= node_count || !is_solid_node(n)) continue;
		float const wx = (is_skinned ? 0.0f : rest_pos[n][0]) + verts[i].Pos[0];
		float const wy = (is_skinned ? 0.0f : rest_pos[n][1]) + verts[i].Pos[1];
		slo[0] = std::min(slo[0], wx);
		shi[0] = std::max(shi[0], wx);
		slo[1] = std::min(slo[1], wy);
		shi[1] = std::max(shi[1], wy);
	}
	if (!(slo[0] < shi[0] && slo[1] < shi[1])) {
		return;
	}
	out_valid = true;
	out_lo[0] = slo[0];
	out_lo[1] = slo[1];
	out_hi[0] = shi[0];
	out_hi[1] = shi[1];
	float const inv_dx = float(N) / std::max(shi[0] - slo[0], 0.1f);
	float const inv_dy = float(N) / std::max(shi[1] - slo[1], 0.1f);
	auto const splat = [&](float x, float y, float z) {
		int const gx = std::clamp(int(std::floor((x - slo[0]) * inv_dx)), 0, N - 1);
		int const gy = std::clamp(int(std::floor((y - slo[1]) * inv_dy)), 0, N - 1);
		float & cell = out_z[gy * N + gx];
		if (z > cell) cell = z;
	};
	auto const vert_pos = [&](uint32_t vi, float p[3]) {
		uint32_t const n = verts[vi].NodeIdx % GpuMeshFormat::NODE_LIGHT;
		for (int c = 0; c < 3; ++c) {
			p[c] = (is_skinned ? 0.0f : rest_pos[n][c]) + verts[vi].Pos[c];
		}
	};
	for (size_t t = 0; t + 2 < index_count; t += 3) {
		uint32_t const i0 = indices[t], i1 = indices[t + 1], i2 = indices[t + 2];
		uint32_t const n0 = verts[i0].NodeIdx % GpuMeshFormat::NODE_LIGHT;
		uint32_t const n1 = verts[i1].NodeIdx % GpuMeshFormat::NODE_LIGHT;
		uint32_t const n2 = verts[i2].NodeIdx % GpuMeshFormat::NODE_LIGHT;
		if (!is_solid_node(n0) || !is_solid_node(n1) || !is_solid_node(n2)) continue;
		float a[3], b[3], c[3];
		vert_pos(i0, a); vert_pos(i1, b); vert_pos(i2, c);
		splat(a[0], a[1], a[2]);
		splat(b[0], b[1], b[2]);
		splat(c[0], c[1], c[2]);
		splat((a[0] + b[0] + c[0]) / 3.0f, (a[1] + b[1] + c[1]) / 3.0f, (a[2] + b[2] + c[2]) / 3.0f);
		float const ax = (a[0] - slo[0]) * inv_dx, ay = (a[1] - slo[1]) * inv_dy;
		float const bx = (b[0] - slo[0]) * inv_dx, by = (b[1] - slo[1]) * inv_dy;
		float const cx = (c[0] - slo[0]) * inv_dx, cy = (c[1] - slo[1]) * inv_dy;
		float const denom = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
		if (std::fabs(denom) < 1.0e-5f) continue;
		int const x0 = std::clamp(int(std::floor(std::min({ ax, bx, cx }))), 0, N - 1);
		int const x1 = std::clamp(int(std::floor(std::max({ ax, bx, cx }))), 0, N - 1);
		int const y0 = std::clamp(int(std::floor(std::min({ ay, by, cy }))), 0, N - 1);
		int const y1 = std::clamp(int(std::floor(std::max({ ay, by, cy }))), 0, N - 1);
		float const inv_d = 1.0f / denom;
		for (int gy = y0; gy <= y1; ++gy) {
			float const py = float(gy) + 0.5f;
			for (int gx = x0; gx <= x1; ++gx) {
				float const px = float(gx) + 0.5f;
				float const u = ((px - ax) * (cy - ay) - (py - ay) * (cx - ax)) * inv_d;
				float const v = ((bx - ax) * (py - ay) - (by - ay) * (px - ax)) * inv_d;
				if (u >= -0.02f && v >= -0.02f && u + v <= 1.02f) {
					float const z = a[2] * (1.0f - u - v) + b[2] * u + c[2] * v;
					float & cell = out_z[gy * N + gx];
					if (z > cell) cell = z;
				}
			}
		}
	}
}

}	// namespace GpuMeshMeta
