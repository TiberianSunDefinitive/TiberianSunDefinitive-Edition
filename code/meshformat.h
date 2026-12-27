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
#include <vector>

/*
 * Binary format and untrusted-file validator for cooked real-time 3D vehicle meshes
 * (HD\Vehicles\<NAME>.TSM). Pure header: no engine or bgfx types; unit-tested standalone.
 */
namespace GpuMeshFormat {

inline constexpr uint32_t MAGIC = 0x314D5354u;	// "TSM1" little-endian.
inline constexpr uint32_t VERSION_1 = 1u;
inline constexpr uint32_t VERSION_2 = 2u;
inline constexpr uint32_t VERSION = VERSION_1;
inline constexpr uint32_t MAX_NODES = 32u;
inline constexpr uint32_t MAX_VERTS = 65536u;
inline constexpr uint32_t MAX_INDICES = 196608u;
inline constexpr uint32_t MAX_TEX_DIM = 2048u;

enum TexFormat : uint32_t
{
	TEXFMT_RGBA8 = 0u,
	TEXFMT_BC7   = 1u,
	TEXFMT_BC3   = 2u,
	TEXFMT_BC1   = 3u,
};

/*
 * Header flags. FLAG_DETAIL: a third texture follows the mask (R, G the detail normal along u and v, 128 = flat; B metal).
 * FLAG_TRACK: the model has running belts. After the maps, at the very end of the file, stand three floats for every vertex: the
 * way from this link of the belt to the next one, mesh units, zero for what is no belt. The header's last word then holds the
 * pitch of a link, a float. The shader adds the way times the belt's phase (0 .. 1 of a link), which looks like an endless run.
 * VERSION_2 adds FLAG_PREMIPPED (maps contain full mip chains down to 1x1) and TEXFMT_MASK bits encoding TexFormat.
 */
inline constexpr uint32_t FLAG_DETAIL = 1u;
inline constexpr uint32_t FLAG_TRACK = 2u;
inline constexpr uint32_t FLAG_PREMIPPED = 4u;
inline constexpr uint32_t FLAG_NIGHT = 8u;
inline constexpr uint32_t TEXFMT_SHIFT = 4u;
inline constexpr uint32_t TEXFMT_MASK = 0xF0u;
inline constexpr uint32_t FLAGS_KNOWN = FLAG_DETAIL | FLAG_TRACK;
inline constexpr uint32_t FLAGS_V1_KNOWN = FLAG_DETAIL | FLAG_TRACK;
inline constexpr uint32_t FLAGS_V2_KNOWN = FLAG_DETAIL | FLAG_TRACK | FLAG_PREMIPPED | FLAG_NIGHT | TEXFMT_MASK;

inline constexpr size_t HEADER_BYTES = 32u;
inline constexpr size_t NODE_BYTES = 32u;		// char name[16], int32 parent, float pivot[3].
inline constexpr size_t VERTEX_BYTES = 36u;		// float pos[3], normal[3], uv[2], uint32 node.
inline constexpr size_t WAY_BYTES = 12u;		// float way[3], only with FLAG_TRACK.
inline constexpr float TRACK_PITCH_MAX = 64.0f;	// A link is shorter than any machine.

// The largest file the limits above allow: four pre-mipped 2048x2048 RGBA8 chains and the largest mesh, with belts.
inline constexpr size_t FILE_BYTES_MAX = HEADER_BYTES + MAX_NODES * NODE_BYTES + size_t(MAX_VERTS) * (VERTEX_BYTES + WAY_BYTES)
	+ size_t(MAX_INDICES) * 4u + 4u * size_t(22369620u);

inline size_t Level_Bytes(int w, int h, TexFormat fmt)
{
	if (w <= 0 || h <= 0) {
		return 0u;
	}
	if (fmt == TEXFMT_RGBA8) {
		return size_t(w) * size_t(h) * 4u;
	}
	size_t const bx = size_t((w + 3) / 4);
	size_t const by = size_t((h + 3) / 4);
	size_t const block_bytes = (fmt == TEXFMT_BC1) ? 8u : 16u;
	return bx * by * block_bytes;
}

inline size_t Mip_Chain_Bytes_Fmt(int w, int h, TexFormat fmt)
{
	if (w <= 0 || h <= 0) {
		return 0u;
	}
	size_t total = 0u;
	for (;;) {
		total += Level_Bytes(w, h, fmt);
		if (w == 1 && h == 1) {
			return total;
		}
		w = std::max(1, w / 2);
		h = std::max(1, h / 2);
	}
}

struct Header
{
	uint32_t Magic = 0;
	uint32_t Version = 0;
	uint32_t NodeCount = 0;
	uint32_t VertexCount = 0;
	uint32_t IndexCount = 0;
	uint16_t TexW = 0;
	uint16_t TexH = 0;
	uint32_t Flags = 0;
	uint32_t Reserved = 0;		// With FLAG_TRACK the pitch of a link, a float's bits (Layout::TrackPitch).
};

struct NodeDesc
{
	char Name[16];
	int32_t Parent = -1;
	float Pivot[3] = { 0.0f, 0.0f, 0.0f };
};

struct Vertex
{
	float Pos[3];
	float Normal[3];
	float Uv[2];
	uint32_t NodeIdx;
};

struct Layout
{
	Header Hdr;
	size_t NodesOffset = 0;
	size_t VertsOffset = 0;
	size_t IndicesOffset = 0;
	size_t AlbedoOffset = 0;
	size_t MaskOffset = 0;
	size_t DetailOffset = 0;	// 0 when the file has no detail map.
	size_t NightOffset = 0;		// 0 when the file has no embedded night emission map (TSM2 FLAG_NIGHT).
	size_t TrackOffset = 0;		// 0 when the model has no belts.
	float TrackPitch = 0.0f;	// Mesh units; 0 without belts.
	bool PreMipped = false;		// True for TSM2 pre-mipped chains.
	TexFormat TexFmt = TEXFMT_RGBA8;
	size_t MapBytes = 0;		// Byte length of each stored texture map.
	size_t TotalBytes = 0;
};

static_assert(sizeof(Header) == HEADER_BYTES, "TSM1 header must be 32 bytes");
static_assert(sizeof(NodeDesc) == NODE_BYTES, "TSM1 node must be 32 bytes");
static_assert(sizeof(Vertex) == VERTEX_BYTES, "TSM1 vertex must be 36 bytes");

inline bool Is_Finite_F32(float v)
{
	return std::isfinite(v) && std::fabs(v) <= 1024.0f;
}

inline bool Validate_And_Parse(uint8_t const * data, size_t size, Layout & out)
{
	if (data == nullptr || size < HEADER_BYTES || size > FILE_BYTES_MAX) {
		return false;
	}
	Header h;
	std::memcpy(&h, data, sizeof(h));
	if (h.Magic != MAGIC || (h.Version != VERSION_1 && h.Version != VERSION_2)) {
		return false;
	}
	if (h.NodeCount == 0u || h.NodeCount > MAX_NODES) {
		return false;
	}
	if (h.VertexCount == 0u || h.VertexCount > MAX_VERTS) {
		return false;
	}
	if (h.IndexCount < 3u || h.IndexCount > MAX_INDICES || (h.IndexCount % 3u) != 0u) {
		return false;
	}
	if (h.TexW == 0u || h.TexH == 0u || h.TexW > MAX_TEX_DIM || h.TexH > MAX_TEX_DIM) {
		return false;
	}
	bool pre_mipped = false;
	TexFormat tex_fmt = TEXFMT_RGBA8;
	size_t tex_bytes = 0u;
	if (h.Version == VERSION_1) {
		if ((h.Flags & ~FLAGS_V1_KNOWN) != 0u) {
			return false;
		}
		tex_bytes = size_t(h.TexW) * size_t(h.TexH) * 4u;
	} else {
		if ((h.Flags & ~FLAGS_V2_KNOWN) != 0u || (h.Flags & FLAG_PREMIPPED) == 0u) {
			return false;
		}
		uint32_t const raw_fmt = (h.Flags & TEXFMT_MASK) >> TEXFMT_SHIFT;
		if (raw_fmt > uint32_t(TEXFMT_BC1)) {
			return false;
		}
		tex_fmt = static_cast<TexFormat>(raw_fmt);
		if (tex_fmt != TEXFMT_RGBA8 && ((h.TexW % 4u) != 0u || (h.TexH % 4u) != 0u)) {
			return false;
		}
		pre_mipped = true;
		tex_bytes = Mip_Chain_Bytes_Fmt(int(h.TexW), int(h.TexH), tex_fmt);
	}

	size_t const nodes_bytes = size_t(h.NodeCount) * NODE_BYTES;
	size_t const verts_bytes = size_t(h.VertexCount) * VERTEX_BYTES;
	size_t const idx_bytes = size_t(h.IndexCount) * sizeof(uint32_t);

	out.Hdr = h;
	out.PreMipped = pre_mipped;
	out.TexFmt = tex_fmt;
	out.MapBytes = tex_bytes;
	out.NodesOffset = HEADER_BYTES;
	out.VertsOffset = out.NodesOffset + nodes_bytes;
	out.IndicesOffset = out.VertsOffset + verts_bytes;
	out.AlbedoOffset = out.IndicesOffset + idx_bytes;
	out.MaskOffset = out.AlbedoOffset + tex_bytes;
	bool const has_detail = (h.Flags & FLAG_DETAIL) != 0u;
	bool const has_night = (h.Version == VERSION_2) && ((h.Flags & FLAG_NIGHT) != 0u);
	out.DetailOffset = has_detail ? out.MaskOffset + tex_bytes : 0u;
	size_t after_maps = out.MaskOffset + tex_bytes * (has_detail ? 2u : 1u);
	out.NightOffset = has_night ? after_maps : 0u;
	if (has_night) {
		after_maps += tex_bytes;
	}
	out.TotalBytes = after_maps;
	out.TrackOffset = 0u;
	out.TrackPitch = 0.0f;
	if ((h.Flags & FLAG_TRACK) != 0u) {
		std::memcpy(&out.TrackPitch, &h.Reserved, sizeof(out.TrackPitch));
		if (!std::isfinite(out.TrackPitch) || out.TrackPitch < 0.01f || out.TrackPitch > TRACK_PITCH_MAX) {
			return false;
		}
		out.TrackOffset = out.TotalBytes;
		out.TotalBytes += size_t(h.VertexCount) * WAY_BYTES;
	}

	if (out.TotalBytes != size) {
		return false;
	}

	// Validate node hierarchy (acyclic, parent strictly precedes child) and finite pivots.
	for (uint32_t i = 0; i < h.NodeCount; ++i) {
		NodeDesc nd;
		std::memcpy(&nd, data + out.NodesOffset + size_t(i) * NODE_BYTES, sizeof(nd));
		if (nd.Parent < -1 || nd.Parent >= int32_t(i)) {
			return false;
		}
		if (!Is_Finite_F32(nd.Pivot[0]) || !Is_Finite_F32(nd.Pivot[1]) || !Is_Finite_F32(nd.Pivot[2])) {
			return false;
		}
	}

	// Validate vertices: finite geometry and in-range node indices.
	for (uint32_t i = 0; i < h.VertexCount; ++i) {
		Vertex v;
		std::memcpy(&v, data + out.VertsOffset + size_t(i) * VERTEX_BYTES, sizeof(v));
		if (v.NodeIdx >= h.NodeCount) {
			return false;
		}
		if (!Is_Finite_F32(v.Pos[0]) || !Is_Finite_F32(v.Pos[1]) || !Is_Finite_F32(v.Pos[2])
			|| !Is_Finite_F32(v.Normal[0]) || !Is_Finite_F32(v.Normal[1]) || !Is_Finite_F32(v.Normal[2])
			|| !std::isfinite(v.Uv[0]) || !std::isfinite(v.Uv[1])) {
			return false;
		}
	}

	// A link moves on by about its own pitch; anything longer is no way to the next one.
	for (uint32_t i = 0; out.TrackOffset != 0u && i < h.VertexCount; ++i) {
		float way[3];
		std::memcpy(way, data + out.TrackOffset + size_t(i) * WAY_BYTES, sizeof(way));
		for (float const w : way) {
			if (!std::isfinite(w) || std::fabs(w) > 2.0f * TRACK_PITCH_MAX) {
				return false;
			}
		}
	}

	// Validate triangle indices.
	for (uint32_t i = 0; i < h.IndexCount; ++i) {
		uint32_t idx = 0;
		std::memcpy(&idx, data + out.IndicesOffset + size_t(i) * sizeof(uint32_t), sizeof(idx));
		if (idx >= h.VertexCount) {
			return false;
		}
	}

	return true;
}

/*
 * Mip chains of the atlases. Only texels a triangle uses count toward a smaller level, so the colour between the
 * islands never bleeds into them; a texel of a smaller level that no island touches takes the level below it.
 */

/*
 * Marks the texels under the mesh's triangles (and the ones bilinear filtering reads at their edges). A real model tests each texel about
 * twice; a file whose triangles all lie over the whole atlas would keep the loader busy for minutes. Past the limit the answer is
 * empty, which Build_Mip_Chain takes as every texel used.
 */
inline constexpr size_t USED_TESTS_MOST = 64u;		// Texels tested for each texel of the atlas and for each triangle.

inline std::vector<uint8_t> Used_Texels(Vertex const * verts, uint32_t const * indices, size_t index_count, int w, int h)
{
	std::vector<uint8_t> used(size_t(w) * size_t(h), 0u);
	int64_t left = int64_t(USED_TESTS_MOST * (used.size() + index_count / 3u));
	for (size_t t = 0; t + 2 < index_count; t += 3) {
		float x[3], y[3];
		for (int c = 0; c < 3; ++c) {
			Vertex const & v = verts[indices[t + size_t(c)]];
			x[c] = std::clamp(v.Uv[0], 0.0f, 1.0f) * float(w) - 0.5f;
			y[c] = std::clamp(v.Uv[1], 0.0f, 1.0f) * float(h) - 0.5f;
		}
		float const area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
		float const side = (area < 0.0f) ? -1.0f : 1.0f;
		int const x0 = std::max(0, int(std::floor(std::min({ x[0], x[1], x[2] }))));
		int const x1 = std::min(w - 1, int(std::ceil(std::max({ x[0], x[1], x[2] }))));
		int const y0 = std::max(0, int(std::floor(std::min({ y[0], y[1], y[2] }))));
		int const y1 = std::min(h - 1, int(std::ceil(std::max({ y[0], y[1], y[2] }))));
		left -= int64_t(std::max(x1 - x0 + 1, 0)) * std::max(y1 - y0 + 1, 0);
		if (left < 0) {
			return {};
		}
		for (int py = y0; py <= y1; ++py) {
			for (int px = x0; px <= x1; ++px) {
				bool in = true;
				for (int e = 0; e < 3 && in; ++e) {
					int const n = (e + 1) % 3;
					float const ex = x[n] - x[e];
					float const ey = y[n] - y[e];
					float const d = side * (ex * (float(py) - y[e]) - ey * (float(px) - x[e]));
					in = d >= -(std::fabs(ex) + std::fabs(ey));		// Within a texel of the edge.
				}
				if (in) {
					used[size_t(py) * size_t(w) + size_t(px)] = 1u;
				}
			}
		}
	}
	return used;
}

inline size_t Mip_Chain_Bytes(int w, int h)
{
	size_t total = 0;
	for (;;) {
		total += size_t(w) * size_t(h) * 4u;
		if (w == 1 && h == 1) {
			return total;
		}
		w = std::max(1, w / 2);
		h = std::max(1, h / 2);
	}
}

/*
 * Writes the whole RGBA8 chain, largest level first (Mip_Chain_Bytes). With linear_light the first three channels are
 * averaged as light (the albedo); without it all four are averaged as the shares they are (house, lamps, roughness, AO; or the detail map,
 * whose slopes cancel out in the smaller levels).
 */
inline void Build_Mip_Chain(uint8_t const * src, std::vector<uint8_t> const & used, int w, int h, bool linear_light, uint8_t * dst)
{
	float to_light[256];
	for (int i = 0; i < 256; ++i) {
		to_light[i] = linear_light ? std::pow(float(i) / 255.0f, 2.2f) : float(i) / 255.0f;
	}
	std::memcpy(dst, src, size_t(w) * size_t(h) * 4u);

	struct Level { int W, H; std::vector<float> Px; };	// r, g, b, a times the weight, and the weight.
	std::vector<Level> levels(1);
	levels[0] = { w, h, std::vector<float>(size_t(w) * size_t(h) * 5u) };
	for (size_t i = 0; i < size_t(w) * size_t(h); ++i) {
		float const k = (used.size() == size_t(w) * size_t(h) && used[i] == 0u) ? 0.0f : 1.0f;
		float * const p = &levels[0].Px[i * 5u];
		for (int c = 0; c < 4; ++c) {
			p[c] = k * (c < 3 ? to_light[src[i * 4u + size_t(c)]] : float(src[i * 4u + 3u]) / 255.0f);
		}
		p[4] = k;
	}
	while (levels.back().W > 1 || levels.back().H > 1) {
		Level const & a = levels.back();
		Level b = { std::max(1, a.W / 2), std::max(1, a.H / 2), {} };
		b.Px.assign(size_t(b.W) * size_t(b.H) * 5u, 0.0f);
		for (int y = 0; y < b.H; ++y) {
			for (int x = 0; x < b.W; ++x) {
				float * const p = &b.Px[(size_t(y) * size_t(b.W) + size_t(x)) * 5u];
				for (int k = 0; k < 4; ++k) {
					int const sx = std::min(x * 2 + (k & 1), a.W - 1);
					int const sy = std::min(y * 2 + (k >> 1), a.H - 1);
					float const * const q = &a.Px[(size_t(sy) * size_t(a.W) + size_t(sx)) * 5u];
					for (int c = 0; c < 5; ++c) {
						p[c] += 0.25f * q[c];
					}
				}
			}
		}
		levels.push_back(std::move(b));
	}
	for (size_t l = levels.size() - 1; l-- > 1;) {
		Level & a = levels[l];
		Level const & b = levels[l + 1];
		for (int y = 0; y < a.H; ++y) {
			for (int x = 0; x < a.W; ++x) {
				float * const p = &a.Px[(size_t(y) * size_t(a.W) + size_t(x)) * 5u];
				if (p[4] <= 0.0f) {
					float const * const q = &b.Px[(size_t(std::min(y / 2, b.H - 1)) * size_t(b.W) + size_t(std::min(x / 2, b.W - 1))) * 5u];
					std::copy(q, q + 5, p);
				}
			}
		}
	}
	uint8_t * out = dst + size_t(w) * size_t(h) * 4u;
	for (size_t l = 1; l < levels.size(); ++l) {
		for (size_t i = 0; i < size_t(levels[l].W) * size_t(levels[l].H); ++i, out += 4) {
			float const * const p = &levels[l].Px[i * 5u];
			if (p[4] <= 0.0f) {
				out[0] = out[1] = out[2] = out[3] = 0u;
				continue;
			}
			for (int c = 0; c < 4; ++c) {
				if (p[c] <= 0.0f) {
					out[c] = 0u;
					continue;
				}
				float v = p[c] / p[4];
				if (linear_light && c < 3 && v > 0.0f) {
					v = std::pow(v, 1.0f / 2.2f);
				}
				out[c] = uint8_t(std::clamp(int(v * 255.0f + 0.5f), 0, 255));
			}
		}
	}
}

/*
 * Toksvig normal-variance roughness filtering on mask mip levels >= 1 (Mask.b).
 * Keeps mip level 0 untouched for full 4x zoom sharpness, while raising lower-mip
 * roughness where sub-texel detail normals cancel out, preventing distant specular shimmer.
 */
inline void Filter_Mip_Roughness(uint8_t * mask_chain, uint8_t const * detail_level0,
	std::vector<uint8_t> const & used, int w, int h)
{
	if (mask_chain == nullptr || detail_level0 == nullptr || w <= 0 || h <= 0 || (w == 1 && h == 1)) {
		return;
	}
	float to_n[256];
	for (int i = 0; i < 256; ++i) {
		to_n[i] = (float(i) - 128.0f) / 127.0f;
	}
	struct Level { int W, H; std::vector<float> Px; };	// nx*wt, ny*wt, nz*wt, wt.
	size_t const n0 = size_t(w) * size_t(h);
	bool const has_used = (used.size() == n0);
	int const w1 = std::max(1, w / 2);
	int const h1 = std::max(1, h / 2);
	std::vector<Level> levels(1);
	levels[0] = { w1, h1, std::vector<float>(size_t(w1) * size_t(h1) * 4u, 0.0f) };
	for (int y = 0; y < h1; ++y) {
		for (int x = 0; x < w1; ++x) {
			float * const p = &levels[0].Px[(size_t(y) * size_t(w1) + size_t(x)) * 4u];
			for (int k = 0; k < 4; ++k) {
				int const sx = std::min(x * 2 + (k & 1), w - 1);
				int const sy = std::min(y * 2 + (k >> 1), h - 1);
				size_t const idx = size_t(sy) * size_t(w) + size_t(sx);
				if (has_used && used[idx] == 0u) {
					continue;
				}
				float const nx = to_n[detail_level0[idx * 4u + 0u]];
				float const ny = to_n[detail_level0[idx * 4u + 1u]];
				float const nz = std::sqrt(std::max(1.0f - nx * nx - ny * ny, 0.04f));
				p[0] += 0.25f * nx;
				p[1] += 0.25f * ny;
				p[2] += 0.25f * nz;
				p[3] += 0.25f;
			}
		}
	}
	while (levels.back().W > 1 || levels.back().H > 1) {
		Level const & a = levels.back();
		Level b = { std::max(1, a.W / 2), std::max(1, a.H / 2), {} };
		b.Px.assign(size_t(b.W) * size_t(b.H) * 4u, 0.0f);
		for (int y = 0; y < b.H; ++y) {
			for (int x = 0; x < b.W; ++x) {
				float * const p = &b.Px[(size_t(y) * size_t(b.W) + size_t(x)) * 4u];
				for (int k = 0; k < 4; ++k) {
					int const sx = std::min(x * 2 + (k & 1), a.W - 1);
					int const sy = std::min(y * 2 + (k >> 1), a.H - 1);
					float const * const q = &a.Px[(size_t(sy) * size_t(a.W) + size_t(sx)) * 4u];
					for (int c = 0; c < 4; ++c) {
						p[c] += 0.25f * q[c];
					}
				}
			}
		}
		levels.push_back(std::move(b));
	}
	for (size_t l = levels.size() - 1; l-- > 0;) {
		Level & a = levels[l];
		Level const & b = levels[l + 1];
		for (int y = 0; y < a.H; ++y) {
			for (int x = 0; x < a.W; ++x) {
				float * const p = &a.Px[(size_t(y) * size_t(a.W) + size_t(x)) * 4u];
				if (p[3] <= 0.0f) {
					float const * const q = &b.Px[(size_t(std::min(y / 2, b.H - 1)) * size_t(b.W) + size_t(std::min(x / 2, b.W - 1))) * 4u];
					std::copy(q, q + 4, p);
				}
			}
		}
	}
	uint8_t * out = mask_chain + n0 * 4u;
	for (size_t l = 0; l < levels.size(); ++l) {
		size_t const nl = size_t(levels[l].W) * size_t(levels[l].H);
		for (size_t i = 0; i < nl; ++i, out += 4) {
			float const * const p = &levels[l].Px[i * 4u];
			if (p[3] <= 0.0f) {
				continue;
			}
			float const ax = p[0] / p[3];
			float const ay = p[1] / p[3];
			float const az = p[2] / p[3];
			float const len = std::clamp(std::sqrt(ax * ax + ay * ay + az * az), 0.01f, 1.0f);
			float const var = std::clamp((1.0f - len) / std::max(len, 0.25f), 0.0f, 1.0f);
			float const r = float(out[2]) / 255.0f;
			float const r_aa = std::min(std::sqrt(std::clamp(r * r + 0.65f * var, 0.0f, 1.0f)), 0.95f);
			if (r_aa > r) {
				out[2] = uint8_t(std::clamp(int(r_aa * 255.0f + 0.5f), 0, 255));
			}
		}
	}
}

}	// namespace GpuMeshFormat
