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
inline constexpr uint32_t VERSION_3 = 3u;
inline constexpr uint32_t VERSION_4 = 4u;
inline constexpr uint32_t VERSION = VERSION_1;
inline constexpr uint32_t MAX_NODES = 32u;
inline constexpr uint32_t MAX_VERTS = 65536u;
inline constexpr uint32_t MAX_INDICES = 196608u;
inline constexpr uint32_t MAX_TEX_DIM = 2048u;
inline constexpr uint32_t TSM4_TIER_COUNT = 3u;		// 0: 512px, 1: 1024px, 2: 2048px.
inline constexpr uint32_t TSM4_TAIL_MAX_DIM = 256u;	// Always-resident standalone mip tail <= 256px.
inline constexpr uint32_t TSM4_META_MAGIC = 0x344D5354u;	// "TSM4" little-endian.
inline constexpr uint32_t TSM4_META_VERSION = 1u;
inline constexpr uint32_t TSM4_WRECK_MAGIC = 0x574D5354u;	// "TSMW" little-endian.
inline constexpr uint32_t TSM4_WRECK_VERSION = 1u;
inline constexpr uint32_t TSM4_FLAG_HAS_META = 1u << 0;
inline constexpr uint32_t TSM4_FLAG_HAS_WRECK = 1u << 1;
inline constexpr uint32_t TSM4_FLAGS_KNOWN = TSM4_FLAG_HAS_META | TSM4_FLAG_HAS_WRECK;
inline constexpr uint32_t TSM4_SHADOW_PARTS_MAX = 24u;
inline constexpr uint32_t TSM4_SUPPORT_POINTS = 26u;
inline constexpr uint32_t TSM4_SURFACE_DIM = 24u;

/*
 * A vertex's node stands in the low byte of its last word. The byte above it is the number, from 1 on, of the light of a building that
 * the vertex belongs to: whatever is painted lit there shines as that light does (GpuMeshBuilding::BuildingLamp::LIGHT). 0: none.
 */
inline constexpr uint32_t NODE_LIGHT = 256u;
inline constexpr uint32_t LIGHTS_MAX = 32u;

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
inline constexpr uint32_t FLAG_SKIN = 1u << 8;
inline constexpr uint32_t FLAG_NO_TEX = 1u << 9;
inline constexpr uint32_t FLAG_HALF_AUX = 1u << 10;
inline constexpr uint32_t FLAGS_KNOWN = FLAG_DETAIL | FLAG_TRACK | FLAG_SKIN;
inline constexpr uint32_t FLAGS_V1_KNOWN = FLAG_DETAIL | FLAG_TRACK | FLAG_SKIN;
inline constexpr uint32_t FLAGS_V2_KNOWN = FLAG_DETAIL | FLAG_TRACK | FLAG_PREMIPPED | FLAG_NIGHT | TEXFMT_MASK | FLAG_SKIN | FLAG_NO_TEX | FLAG_HALF_AUX;
inline constexpr uint32_t FLAGS_V3_KNOWN = FLAGS_V2_KNOWN;
inline constexpr uint32_t FLAGS_V4_KNOWN = FLAGS_V2_KNOWN;

inline constexpr size_t HEADER_BYTES = 32u;
inline constexpr size_t TSM3_DESC_BYTES = 64u;
inline constexpr size_t TSM4_TIER_DESC_BYTES = 56u;
inline constexpr size_t TSM4_DESC_BYTES = 344u;
inline constexpr size_t NODE_BYTES = 32u;		// char name[16], int32 parent, float pivot[3].
inline constexpr size_t VERTEX_BYTES = 36u;		// float pos[3], normal[3], uv[2], uint32 node.
inline constexpr size_t WAY_BYTES = 12u;		// float way[3], only with FLAG_TRACK.
inline constexpr size_t SKIN_BYTES = 8u;		// uint8 bones[4], uint8 weights[4], only with FLAG_SKIN.
inline constexpr uint32_t MAX_SKIN_NODES = 24u;	// Shader u_meshNodes[72] holds up to 24 3x4 matrices.
inline constexpr float TRACK_PITCH_MAX = 64.0f;	// A link is shorter than any machine.

// The largest file the limits above allow: four pre-mipped 2048x2048 RGBA8 chains and the largest mesh, with belts.
inline constexpr size_t FILE_BYTES_MAX = HEADER_BYTES + MAX_NODES * NODE_BYTES + size_t(MAX_VERTS) * (VERTEX_BYTES + WAY_BYTES)
	+ size_t(MAX_INDICES) * 4u + 4u * size_t(22369620u);

inline constexpr size_t D3D12_RESOURCE_STEP = 65536u;

// Committed D3D12 buffers and non-MSAA textures allocate in 64 KB placement steps.
inline constexpr size_t Align_64K(size_t bytes)
{
	return (bytes == 0u) ? 0u : ((bytes + D3D12_RESOURCE_STEP - 1u) & ~(D3D12_RESOURCE_STEP - 1u));
}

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

/*
 * Drops up to max_skip finest mip levels from a full mip chain (largest level first down to 1x1).
 * For block-compressed formats (BC1/BC3/BC7), the new top level must stay a multiple of 4 (>= 4x4)
 * while preserving the remaining 2x2 and 1x1 block tails.
 */
inline int Drop_Mip_Levels(int w, int h, TexFormat fmt, int max_skip,
	size_t & out_offset, int & out_w, int & out_h, size_t & out_bytes)
{
	out_offset = 0u;
	out_w = w;
	out_h = h;
	out_bytes = Mip_Chain_Bytes_Fmt(w, h, fmt);
	if (w <= 0 || h <= 0 || max_skip <= 0) {
		return 0;
	}
	int skipped = 0;
	while (skipped < max_skip) {
		if (out_w == 1 && out_h == 1) {
			break;
		}
		int const nw = std::max(1, out_w / 2);
		int const nh = std::max(1, out_h / 2);
		if (fmt != TEXFMT_RGBA8 && (nw < 4 || nh < 4 || (nw % 4) != 0 || (nh % 4) != 0)) {
			break;
		}
		size_t const lvl = Level_Bytes(out_w, out_h, fmt);
		if (lvl >= out_bytes) {
			break;
		}
		out_offset += lvl;
		out_bytes -= lvl;
		out_w = nw;
		out_h = nh;
		++skipped;
	}
	return skipped;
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
	uint32_t NodeIdx;			// And NODE_LIGHT times its light.
};

struct SkinWeights
{
	uint8_t Bones[4];
	uint8_t Weights[4];
};

struct Tsm3Desc
{
	uint32_t UncompGeomBytes = 0;
	uint32_t CompGeomBytes = 0;
	uint32_t UncompPayloadBytes = 0;
	uint32_t CompPayloadBytes = 0;
	uint64_t RefPayloadHash = 0;
	uint32_t Flags3 = 0;
	uint32_t Reserved3 = 0;
	char RefName[32] = {};
};

struct Tsm4TierDesc
{
	uint64_t FileOffset = 0;		// Byte offset from start of file (0 when tier has 0 bytes).
	uint32_t CompBytes = 0;			// Compressed chunk size on disk.
	uint32_t UncompBytes = 0;		// Expected uncompressed tier bytes (matches Compute_Tsm4_Tier_Layout).
	uint64_t RefTierHash = 0;		// FNV-1a-64 of parent's uncompressed tier payload (0 if standalone).
	char RefName[32] = {};			// Parent filename in same directory for this tier (empty if standalone).
};

struct Tsm4Desc
{
	uint32_t Flags4 = 0;
	uint32_t Reserved4 = 0;
	// Contiguous fast-load prefix immediately following Header + Tsm4Desc: [CompMeta][CompGeom][CompTail].
	uint32_t UncompMetaBytes = 0;
	uint32_t CompMetaBytes = 0;
	uint32_t UncompGeomBytes = 0;
	uint32_t CompGeomBytes = 0;
	uint32_t UncompTailBytes = 0;	// <=256px mip tails of all present maps + Track/Skin sidecar.
	uint32_t CompTailBytes = 0;		// Always standalone Zstd (zero RefName cascade on first sight).
	// 128-bit content hashes (Hash_Texture_128) for pre-decompress texture deduplication: 0=Albedo, 1=Mask, 2=Detail, 3=Night.
	uint64_t MapTailHash[4][2] = {};
	uint64_t MapFullHash[4][2] = {};
	// Seekable high-mip streaming chunks: [0]=512px, [1]=1024px, [2]=2048px.
	Tsm4TierDesc Tiers[TSM4_TIER_COUNT];
	// Optional EOF pre-cut wreck chunk (0 if absent).
	uint64_t WreckFileOffset = 0;
	uint32_t CompWreckBytes = 0;
	uint32_t UncompWreckBytes = 0;
};

struct Tsm4MapSlice
{
	size_t OffsetInFullMap = 0;		// Byte offset within this map's full mip chain.
	size_t OffsetInChunk = 0;		// Byte offset within the uncompressed tail or tier chunk.
	size_t Bytes = 0;				// Byte length of the levels belonging to this bucket.
	uint16_t TopW = 0;				// Dimensions of FirstMip.
	uint16_t TopH = 0;
	uint8_t FirstMip = 0;			// 0-based mip index within this map (0 = largest).
	uint8_t MipCount = 0;			// Number of mip levels in this bucket.
};

struct Tsm4TierLayout
{
	bool HasMap[4] = {};			// 0=Albedo, 1=Mask, 2=Detail, 3=Night.
	uint16_t MapFullW[4] = {};
	uint16_t MapFullH[4] = {};
	uint8_t MapMipCount[4] = {};
	Tsm4MapSlice TailMaps[4] = {};
	size_t TrackOffsetInTail = 0;	// Offset in uncompressed TailPayload (0 if absent).
	size_t TrackBytes = 0;
	size_t SkinOffsetInTail = 0;	// Offset in uncompressed TailPayload (0 if absent).
	size_t SkinBytes = 0;
	size_t TailTotalBytes = 0;
	Tsm4MapSlice TierMaps[TSM4_TIER_COUNT][4] = {};
	size_t TierTotalBytes[TSM4_TIER_COUNT] = {};
};

inline constexpr uint32_t META_FLAG_HAS_CULL_BACKFACES = 1u << 0;
inline constexpr uint32_t META_FLAG_CULL_BACKFACES = 1u << 1;
inline constexpr uint32_t META_FLAG_HAS_COPLANAR = 1u << 2;
inline constexpr uint32_t META_FLAG_HAS_SHADOW_PARTS = 1u << 3;
inline constexpr uint32_t META_FLAG_HAS_FRONT_PARTS = 1u << 4;
inline constexpr uint32_t META_FLAG_HAS_BOUNDS = 1u << 5;
inline constexpr uint32_t META_FLAG_HAS_SURFACE_GRID = 1u << 6;
inline constexpr uint32_t META_FLAG_HAS_TEXEL_DENSITY = 1u << 7;

struct Tsm4ShadowPart
{
	int32_t Node = 0;
	float Support[TSM4_SUPPORT_POINTS][3] = {};
};

struct Tsm4Meta
{
	uint32_t MetaFlags = 0;
	uint32_t BakedNodeCount = 0;
	float BoundsLo[3] = {};
	float BoundsHi[3] = {};
	float ShadowTop = 0.0f;
	float Reach = 0.0f;
	float MinRho1x = 0.0f;
	float MedianRho1x = 0.0f;
	float P95DetailRho1x = 0.0f;
	float P95Rho1x = 0.0f;
	uint8_t SkipLevels8x = 0;
	uint8_t SkipLevels4x = 0;
	bool SurfaceValid = false;
	float SurfaceLo[2] = {};
	float SurfaceHi[2] = {};
	float SurfaceZ[TSM4_SURFACE_DIM * TSM4_SURFACE_DIM] = {};
	std::vector<Tsm4ShadowPart> ShadowParts;
	std::vector<Tsm4ShadowPart> FrontParts;
	std::vector<uint8_t> CoplanarTriTier;	// Empty when all zero or not baked; else size == tri_count.
};

struct Tsm4WreckPiece
{
	int32_t Node = 0;
	float Share = 0.0f;
	float Centre[3] = {};
	float Points[TSM4_SUPPORT_POINTS][3] = {};
};

struct Tsm4WreckVert
{
	float Pos[3] = {};
	float Normal[3] = {};
	float UvNode[3] = {};
	float Way[4] = {};
};

struct Tsm4WreckBlob
{
	std::vector<Tsm4WreckPiece> Pieces;
	std::vector<Tsm4WreckVert> Verts;
	std::vector<uint32_t> Indices;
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
	size_t SkinOffset = 0;		// 0 when the model is not GPU-skinned (FLAG_SKIN).
	float TrackPitch = 0.0f;	// Mesh units; 0 without belts.
	bool PreMipped = false;		// True for TSM2 pre-mipped chains.
	TexFormat TexFmt = TEXFMT_RGBA8;
	size_t MapBytes = 0;		// Byte length of the stored albedo texture map.
	uint16_t AuxW = 0;			// Width of Mask/Detail/Night maps (TexW / 2 with FLAG_HALF_AUX).
	uint16_t AuxH = 0;			// Height of Mask/Detail/Night maps (TexH / 2 with FLAG_HALF_AUX).
	size_t AuxMapBytes = 0;		// Byte length of each auxiliary texture map (Mask/Detail/Night).
	size_t TotalBytes = 0;
};

static_assert(sizeof(Header) == HEADER_BYTES, "TSM1 header must be 32 bytes");
static_assert(sizeof(Tsm3Desc) == TSM3_DESC_BYTES, "TSM3 desc must be 64 bytes");
static_assert(sizeof(Tsm4TierDesc) == TSM4_TIER_DESC_BYTES, "TSM4 tier desc must be 56 bytes");
static_assert(sizeof(Tsm4Desc) == TSM4_DESC_BYTES, "TSM4 desc must be 344 bytes");
static_assert(sizeof(NodeDesc) == NODE_BYTES, "TSM1 node must be 32 bytes");
static_assert(sizeof(Vertex) == VERTEX_BYTES, "TSM1 vertex must be 36 bytes");
static_assert(sizeof(SkinWeights) == SKIN_BYTES, "TSM1 skin weights must be 8 bytes");

inline bool Is_Finite_F32(float v)
{
	return std::isfinite(v) && std::fabs(v) <= 1024.0f;
}

// Fast pure-header 128-bit texture content hash shared by TSM4 headers and GpuMeshPictures deduplication.
inline void Hash_Texture_128(uint8_t const * data, size_t size, uint64_t (&out)[2])
{
	if (data == nullptr || size == 0u) {
		out[0] = 0ull;
		out[1] = 0ull;
		return;
	}
	auto const mix64 = [](uint64_t x) -> uint64_t {
		x ^= x >> 33;
		x *= 0xFF51AFD7ED558CCDull;
		x ^= x >> 33;
		x *= 0xC4CEB9FE1A85EC53ull;
		x ^= x >> 33;
		return x;
	};
	uint64_t h0 = 0x9E3779B97F4A7C15ull ^ uint64_t(size);
	uint64_t h1 = 0xBF58476D1CE4E5B9ull ^ (uint64_t(size) * 0x94D049BB133111EBull);
	size_t i = 0u;
	while (i + 8u <= size) {
		uint64_t w = 0ull;
		std::memcpy(&w, data + i, sizeof(w));
		h0 ^= w * 0x9E3779B185EBCA87ull;
		h0 = ((h0 << 27) | (h0 >> 37)) * 0x94D049BB133111EBull + 0x52DCE729ull;
		h1 ^= (w + 0x9E3779B97F4A7C15ull) * 0xC2B2AE3D27D4EB4Full;
		h1 = ((h1 << 31) | (h1 >> 33)) * 0x2545F4914F6CDD1Dull + 0x38495AB5ull;
		i += 8u;
	}
	if (i < size) {
		uint64_t tail = 0ull;
		std::memcpy(&tail, data + i, size - i);
		h0 ^= tail * 0x9E3779B185EBCA87ull;
		h1 ^= (tail ^ 0xA5A5A5A5A5A5A5A5ull) * 0xC2B2AE3D27D4EB4Full;
	}
	h0 ^= uint64_t(size);
	h1 ^= uint64_t(size) * 0x9E3779B97F4A7C15ull;
	h0 += h1;
	h1 += h0;
	out[0] = mix64(h0);
	out[1] = mix64(h1);
	if (out[0] == 0ull && out[1] == 0ull) {
		out[0] = 1ull;
	}
}

inline bool Validate_Safe_Ref_Name(char const (&ref_name)[32])
{
	size_t len = 0u;
	while (len < sizeof(ref_name) && ref_name[len] != '\0') {
		char const c = ref_name[len];
		if (static_cast<unsigned char>(c) < 0x20u || c == '/' || c == '\\' || c == ':') {
			return false;
		}
		++len;
	}
	if (len == 0u || len >= sizeof(ref_name) || (len == 1u && ref_name[0] == '.')) {
		return false;
	}
	for (size_t i = 0u; i + 1u < len; ++i) {
		if (ref_name[i] == '.' && ref_name[i + 1u] == '.') {
			return false;
		}
	}
	return true;
}

inline int Tsm4_Mip_Tier_For_Dim(int w, int h)
{
	int const d = std::max(w, h);
	if (d <= int(TSM4_TAIL_MAX_DIM)) return -1;	// Tail (<=256px)
	if (d <= 512) return 0;						// Tier 0: 512px
	if (d <= 1024) return 1;					// Tier 1: 1024px
	return 2;									// Tier 2: 2048px
}

inline bool Compute_Tsm4_Tier_Layout(Layout const & lay, Tsm4TierLayout & out)
{
	out = Tsm4TierLayout();
	if (lay.Hdr.Version != VERSION_2) {
		return false;
	}
	bool const no_tex = (lay.Hdr.Flags & FLAG_NO_TEX) != 0u;
	if (!no_tex) {
		out.HasMap[0] = true;
		out.HasMap[1] = true;
		out.HasMap[2] = (lay.DetailOffset != 0u);
		out.HasMap[3] = (lay.NightOffset != 0u);
		for (int k = 0; k < 4; ++k) {
			if (!out.HasMap[k]) continue;
			int w = (k == 0) ? int(lay.Hdr.TexW) : int(lay.AuxW);
			int h = (k == 0) ? int(lay.Hdr.TexH) : int(lay.AuxH);
			out.MapFullW[k] = uint16_t(w);
			out.MapFullH[k] = uint16_t(h);
			size_t map_off = 0u;
			uint8_t mip = 0u;
			for (;;) {
				size_t const lb = Level_Bytes(w, h, lay.TexFmt);
				int const tier = Tsm4_Mip_Tier_For_Dim(w, h);
				Tsm4MapSlice & slice = (tier < 0) ? out.TailMaps[k] : out.TierMaps[size_t(tier)][k];
				if (slice.MipCount == 0u) {
					slice.OffsetInFullMap = map_off;
					slice.TopW = uint16_t(w);
					slice.TopH = uint16_t(h);
					slice.FirstMip = mip;
				}
				slice.Bytes += lb;
				slice.MipCount++;
				map_off += lb;
				++mip;
				if (w == 1 && h == 1) {
					break;
				}
				w = std::max(1, w / 2);
				h = std::max(1, h / 2);
			}
			out.MapMipCount[k] = mip;
		}
	}

	size_t tail_cursor = 0u;
	for (int k = 0; k < 4; ++k) {
		if (out.TailMaps[k].Bytes > 0u) {
			out.TailMaps[k].OffsetInChunk = tail_cursor;
			tail_cursor += out.TailMaps[k].Bytes;
		}
	}
	if (lay.TrackOffset != 0u) {
		out.TrackOffsetInTail = tail_cursor;
		out.TrackBytes = size_t(lay.Hdr.VertexCount) * WAY_BYTES;
		tail_cursor += out.TrackBytes;
	}
	if (lay.SkinOffset != 0u) {
		out.SkinOffsetInTail = tail_cursor;
		out.SkinBytes = size_t(lay.Hdr.VertexCount) * SKIN_BYTES;
		tail_cursor += out.SkinBytes;
	}
	out.TailTotalBytes = tail_cursor;

	for (uint32_t t = 0; t < TSM4_TIER_COUNT; ++t) {
		size_t tier_cursor = 0u;
		for (int k = 0; k < 4; ++k) {
			if (out.TierMaps[t][k].Bytes > 0u) {
				out.TierMaps[t][k].OffsetInChunk = tier_cursor;
				tier_cursor += out.TierMaps[t][k].Bytes;
			}
		}
		out.TierTotalBytes[t] = tier_cursor;
	}
	return true;
}

inline Header Build_Uncompressed_Tsm_Header(Header h)
{
	h.Version = VERSION_2;
	return h;
}

inline size_t Geometry_Prefix_Bytes(Layout const & lay)
{
	return HEADER_BYTES
		+ size_t(lay.Hdr.NodeCount) * NODE_BYTES
		+ size_t(lay.Hdr.VertexCount) * VERTEX_BYTES
		+ size_t(lay.Hdr.IndexCount) * sizeof(uint32_t);
}

inline bool Compute_Uncompressed_Layout(Header const & h, Layout & out)
{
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
	bool pre_mipped = false;
	bool no_tex = false;
	TexFormat tex_fmt = TEXFMT_RGBA8;
	size_t tex_bytes = 0u;
	uint16_t aux_w = 0u;
	uint16_t aux_h = 0u;
	size_t aux_bytes = 0u;
	if (h.Version == VERSION_1) {
		if ((h.Flags & ~FLAGS_V1_KNOWN) != 0u) {
			return false;
		}
		if (h.TexW == 0u || h.TexH == 0u || h.TexW > MAX_TEX_DIM || h.TexH > MAX_TEX_DIM) {
			return false;
		}
		tex_bytes = size_t(h.TexW) * size_t(h.TexH) * 4u;
		aux_w = h.TexW;
		aux_h = h.TexH;
		aux_bytes = tex_bytes;
	} else {
		if ((h.Flags & ~FLAGS_V2_KNOWN) != 0u) {
			return false;
		}
		uint32_t const raw_fmt = (h.Flags & TEXFMT_MASK) >> TEXFMT_SHIFT;
		if (raw_fmt > uint32_t(TEXFMT_BC1)) {
			return false;
		}
		tex_fmt = static_cast<TexFormat>(raw_fmt);
		no_tex = (h.Flags & FLAG_NO_TEX) != 0u;
		if (no_tex) {
			if (h.TexW != 0u || h.TexH != 0u || (h.Flags & (FLAG_DETAIL | FLAG_NIGHT | FLAG_HALF_AUX)) != 0u) {
				return false;
			}
		} else {
			if ((h.Flags & FLAG_PREMIPPED) == 0u) {
				return false;
			}
			if (h.TexW == 0u || h.TexH == 0u || h.TexW > MAX_TEX_DIM || h.TexH > MAX_TEX_DIM) {
				return false;
			}
			if (tex_fmt != TEXFMT_RGBA8 && ((h.TexW % 4u) != 0u || (h.TexH % 4u) != 0u)) {
				return false;
			}
			pre_mipped = true;
			tex_bytes = Mip_Chain_Bytes_Fmt(int(h.TexW), int(h.TexH), tex_fmt);
			if ((h.Flags & FLAG_HALF_AUX) != 0u) {
				size_t dummy_off = 0u;
				int aw = 0;
				int ah = 0;
				size_t ab = 0u;
				if (Drop_Mip_Levels(int(h.TexW), int(h.TexH), tex_fmt, 1, dummy_off, aw, ah, ab) != 1) {
					return false;
				}
				aux_w = uint16_t(aw);
				aux_h = uint16_t(ah);
				aux_bytes = ab;
			} else {
				aux_w = h.TexW;
				aux_h = h.TexH;
				aux_bytes = tex_bytes;
			}
		}
	}

	size_t const nodes_bytes = size_t(h.NodeCount) * NODE_BYTES;
	size_t const verts_bytes = size_t(h.VertexCount) * VERTEX_BYTES;
	size_t const idx_bytes = size_t(h.IndexCount) * sizeof(uint32_t);

	Layout tmp;
	tmp.Hdr = h;
	tmp.PreMipped = pre_mipped;
	tmp.TexFmt = tex_fmt;
	tmp.MapBytes = tex_bytes;
	tmp.AuxW = aux_w;
	tmp.AuxH = aux_h;
	tmp.AuxMapBytes = aux_bytes;
	tmp.NodesOffset = HEADER_BYTES;
	tmp.VertsOffset = tmp.NodesOffset + nodes_bytes;
	tmp.IndicesOffset = tmp.VertsOffset + verts_bytes;
	size_t const geom_end = tmp.IndicesOffset + idx_bytes;

	size_t after_maps = geom_end;
	if (!no_tex) {
		bool const has_detail = (h.Flags & FLAG_DETAIL) != 0u;
		bool const has_night = (h.Version == VERSION_2) && ((h.Flags & FLAG_NIGHT) != 0u);
		tmp.AlbedoOffset = geom_end;
		tmp.MaskOffset = tmp.AlbedoOffset + tex_bytes;
		tmp.DetailOffset = has_detail ? (tmp.MaskOffset + aux_bytes) : 0u;
		tmp.NightOffset = has_night ? (tmp.MaskOffset + aux_bytes * (has_detail ? 2u : 1u)) : 0u;
		after_maps = tmp.MaskOffset + aux_bytes * (1u + (has_detail ? 1u : 0u) + (has_night ? 1u : 0u));
	}
	tmp.TotalBytes = after_maps;
	if ((h.Flags & FLAG_TRACK) != 0u) {
		if ((h.Flags & FLAG_SKIN) != 0u) {
			return false;
		}
		std::memcpy(&tmp.TrackPitch, &h.Reserved, sizeof(tmp.TrackPitch));
		if (!std::isfinite(tmp.TrackPitch) || tmp.TrackPitch < 0.01f || tmp.TrackPitch > TRACK_PITCH_MAX) {
			return false;
		}
		tmp.TrackOffset = tmp.TotalBytes;
		tmp.TotalBytes += size_t(h.VertexCount) * WAY_BYTES;
	}
	if ((h.Flags & FLAG_SKIN) != 0u) {
		if (h.NodeCount > MAX_SKIN_NODES) {
			return false;
		}
		tmp.SkinOffset = tmp.TotalBytes;
		tmp.TotalBytes += size_t(h.VertexCount) * SKIN_BYTES;
	}

	if (tmp.TotalBytes > FILE_BYTES_MAX) {
		return false;
	}
	out = tmp;
	return true;
}

inline bool Parse_Header_Layout(uint8_t const * header_data, size_t header_size, size_t full_file_size, Layout & out)
{
	if (header_data == nullptr || header_size < HEADER_BYTES || full_file_size < HEADER_BYTES || full_file_size > FILE_BYTES_MAX) {
		return false;
	}
	Header h;
	std::memcpy(&h, header_data, sizeof(h));
	Layout tmp;
	if (!Compute_Uncompressed_Layout(h, tmp) || tmp.TotalBytes != full_file_size) {
		return false;
	}
	out = tmp;
	return true;
}

inline bool Parse_Tsm3_Header(uint8_t const * data, size_t data_size, size_t full_file_size, Layout & out_uncomp_lay, Tsm3Desc & out_desc)
{
	if (data == nullptr || data_size < HEADER_BYTES + TSM3_DESC_BYTES
		|| full_file_size < HEADER_BYTES + TSM3_DESC_BYTES || full_file_size > FILE_BYTES_MAX) {
		return false;
	}
	Header h;
	std::memcpy(&h, data, sizeof(h));
	if (h.Magic != MAGIC || h.Version != VERSION_3 || (h.Flags & ~FLAGS_V3_KNOWN) != 0u) {
		return false;
	}
	Layout tmp_lay;
	if (!Compute_Uncompressed_Layout(Build_Uncompressed_Tsm_Header(h), tmp_lay)) {
		return false;
	}
	Tsm3Desc desc;
	std::memcpy(&desc, data + HEADER_BYTES, sizeof(desc));
	size_t const expected_geom = Geometry_Prefix_Bytes(tmp_lay) - HEADER_BYTES;
	size_t const expected_payload = tmp_lay.TotalBytes - HEADER_BYTES - expected_geom;
	if (size_t(desc.UncompGeomBytes) != expected_geom
		|| size_t(desc.UncompPayloadBytes) != expected_payload
		|| desc.Flags3 != 0u || desc.Reserved3 != 0u || desc.CompGeomBytes == 0u) {
		return false;
	}
	size_t const body_avail = full_file_size - (HEADER_BYTES + TSM3_DESC_BYTES);
	if (size_t(desc.CompGeomBytes) > body_avail
		|| size_t(desc.CompPayloadBytes) != body_avail - size_t(desc.CompGeomBytes)) {
		return false;
	}
	if (desc.UncompPayloadBytes == 0u) {
		if (desc.CompPayloadBytes != 0u || desc.RefName[0] != '\0' || desc.RefPayloadHash != 0ull) {
			return false;
		}
	} else {
		if (desc.CompPayloadBytes == 0u) {
			return false;
		}
		if (desc.RefName[0] != '\0') {
			if (!Validate_Safe_Ref_Name(desc.RefName) || desc.RefPayloadHash == 0ull) {
				return false;
			}
		} else if (desc.RefPayloadHash != 0ull) {
			return false;
		}
	}
	out_uncomp_lay = tmp_lay;
	out_desc = desc;
	return true;
}

inline bool Parse_Tsm4_Header(uint8_t const * data, size_t data_size, size_t full_file_size,
	Layout & out_uncomp_lay, Tsm4Desc & out_desc, Tsm4TierLayout & out_tier_lay)
{
	if (data == nullptr || data_size < HEADER_BYTES + TSM4_DESC_BYTES
		|| full_file_size < HEADER_BYTES + TSM4_DESC_BYTES || full_file_size > FILE_BYTES_MAX) {
		return false;
	}
	Header h;
	std::memcpy(&h, data, sizeof(h));
	if (h.Magic != MAGIC || h.Version != VERSION_4 || (h.Flags & ~FLAGS_V4_KNOWN) != 0u) {
		return false;
	}
	Layout tmp_lay;
	if (!Compute_Uncompressed_Layout(Build_Uncompressed_Tsm_Header(h), tmp_lay)) {
		return false;
	}
	Tsm4TierLayout tmp_tiers;
	if (!Compute_Tsm4_Tier_Layout(tmp_lay, tmp_tiers)) {
		return false;
	}
	Tsm4Desc desc;
	std::memcpy(&desc, data + HEADER_BYTES, sizeof(desc));
	if ((desc.Flags4 & ~TSM4_FLAGS_KNOWN) != 0u || desc.Reserved4 != 0u) {
		return false;
	}
	bool const has_meta = (desc.Flags4 & TSM4_FLAG_HAS_META) != 0u;
	bool const has_wreck = (desc.Flags4 & TSM4_FLAG_HAS_WRECK) != 0u;
	if (has_meta) {
		if (desc.CompMetaBytes == 0u || desc.UncompMetaBytes == 0u || desc.UncompMetaBytes > (16u << 20)) {
			return false;
		}
	} else if (desc.CompMetaBytes != 0u || desc.UncompMetaBytes != 0u) {
		return false;
	}
	size_t const expected_geom = Geometry_Prefix_Bytes(tmp_lay) - HEADER_BYTES;
	if (size_t(desc.UncompGeomBytes) != expected_geom || desc.CompGeomBytes == 0u) {
		return false;
	}
	if (size_t(desc.UncompTailBytes) != tmp_tiers.TailTotalBytes) {
		return false;
	}
	if ((desc.UncompTailBytes == 0u) != (desc.CompTailBytes == 0u)) {
		return false;
	}
	uint64_t cursor = uint64_t(HEADER_BYTES) + uint64_t(TSM4_DESC_BYTES)
		+ uint64_t(desc.CompMetaBytes) + uint64_t(desc.CompGeomBytes) + uint64_t(desc.CompTailBytes);
	if (cursor > uint64_t(full_file_size)) {
		return false;
	}
	for (uint32_t t = 0u; t < TSM4_TIER_COUNT; ++t) {
		Tsm4TierDesc const & td = desc.Tiers[t];
		if (size_t(td.UncompBytes) != tmp_tiers.TierTotalBytes[t]) {
			return false;
		}
		if (td.UncompBytes == 0u) {
			if (td.CompBytes != 0u || td.FileOffset != 0u || td.RefName[0] != '\0' || td.RefTierHash != 0ull) {
				return false;
			}
		} else {
			if (td.CompBytes == 0u || td.FileOffset < cursor || td.FileOffset > uint64_t(full_file_size)
				|| uint64_t(td.CompBytes) > uint64_t(full_file_size) - td.FileOffset) {
				return false;
			}
			if (td.RefName[0] != '\0') {
				if (!Validate_Safe_Ref_Name(td.RefName) || td.RefTierHash == 0ull) {
					return false;
				}
			} else if (td.RefTierHash != 0ull) {
				return false;
			}
			cursor = td.FileOffset + uint64_t(td.CompBytes);
		}
	}
	if (has_wreck) {
		if (desc.CompWreckBytes == 0u || desc.UncompWreckBytes == 0u || desc.UncompWreckBytes > FILE_BYTES_MAX
			|| desc.WreckFileOffset < cursor || desc.WreckFileOffset > uint64_t(full_file_size)
			|| uint64_t(desc.CompWreckBytes) > uint64_t(full_file_size) - desc.WreckFileOffset) {
			return false;
		}
		cursor = desc.WreckFileOffset + uint64_t(desc.CompWreckBytes);
	} else if (desc.WreckFileOffset != 0u || desc.CompWreckBytes != 0u || desc.UncompWreckBytes != 0u) {
		return false;
	}
	if (cursor != uint64_t(full_file_size)) {
		return false;
	}
	out_uncomp_lay = tmp_lay;
	out_desc = desc;
	out_tier_lay = tmp_tiers;
	return true;
}

inline void Serialize_Tsm4_Meta(Tsm4Meta const & meta, std::vector<uint8_t> & out)
{
	out.clear();
	auto append = [&out](void const * p, size_t n) {
		auto const * b = static_cast<uint8_t const *>(p);
		out.insert(out.end(), b, b + n);
	};
	struct WireHead
	{
		uint32_t Magic = TSM4_META_MAGIC;
		uint32_t Version = TSM4_META_VERSION;
		uint32_t MetaFlags = 0;
		uint32_t BakedNodeCount = 0;
		float BoundsLo[3] = {};
		float BoundsHi[3] = {};
		float ShadowTop = 0.0f;
		float Reach = 0.0f;
		float MinRho1x = 0.0f;
		float MedianRho1x = 0.0f;
		float P95DetailRho1x = 0.0f;
		float P95Rho1x = 0.0f;
		uint8_t SkipLevels8x = 0;
		uint8_t SkipLevels4x = 0;
		uint8_t SurfaceValid = 0;
		uint8_t Reserved = 0;
		uint32_t ShadowPartCount = 0;
		uint32_t FrontPartCount = 0;
		uint32_t CoplanarTriCount = 0;
	};
	WireHead wh;
	wh.MetaFlags = meta.MetaFlags;
	wh.BakedNodeCount = meta.BakedNodeCount;
	std::memcpy(wh.BoundsLo, meta.BoundsLo, sizeof(wh.BoundsLo));
	std::memcpy(wh.BoundsHi, meta.BoundsHi, sizeof(wh.BoundsHi));
	wh.ShadowTop = meta.ShadowTop;
	wh.Reach = meta.Reach;
	wh.MinRho1x = meta.MinRho1x;
	wh.MedianRho1x = meta.MedianRho1x;
	wh.P95DetailRho1x = meta.P95DetailRho1x;
	wh.P95Rho1x = meta.P95Rho1x;
	wh.SkipLevels8x = meta.SkipLevels8x;
	wh.SkipLevels4x = meta.SkipLevels4x;
	wh.SurfaceValid = meta.SurfaceValid ? 1u : 0u;
	wh.ShadowPartCount = uint32_t(std::min<size_t>(meta.ShadowParts.size(), TSM4_SHADOW_PARTS_MAX));
	wh.FrontPartCount = uint32_t(std::min<size_t>(meta.FrontParts.size(), TSM4_SHADOW_PARTS_MAX));
	wh.CoplanarTriCount = uint32_t(meta.CoplanarTriTier.size());
	append(&wh, sizeof(wh));
	if ((meta.MetaFlags & META_FLAG_HAS_SURFACE_GRID) != 0u && meta.SurfaceValid) {
		append(meta.SurfaceLo, sizeof(meta.SurfaceLo));
		append(meta.SurfaceHi, sizeof(meta.SurfaceHi));
		append(meta.SurfaceZ, sizeof(meta.SurfaceZ));
	}
	if (wh.ShadowPartCount > 0u) {
		append(meta.ShadowParts.data(), size_t(wh.ShadowPartCount) * sizeof(Tsm4ShadowPart));
	}
	if (wh.FrontPartCount > 0u) {
		append(meta.FrontParts.data(), size_t(wh.FrontPartCount) * sizeof(Tsm4ShadowPart));
	}
	if (wh.CoplanarTriCount > 0u) {
		append(meta.CoplanarTriTier.data(), size_t(wh.CoplanarTriCount));
	}
}

inline bool Parse_Tsm4_Meta(uint8_t const * data, size_t size, uint32_t expected_tri_count, uint32_t expected_node_count, Tsm4Meta & out)
{
	out = Tsm4Meta();
	struct WireHead
	{
		uint32_t Magic;
		uint32_t Version;
		uint32_t MetaFlags;
		uint32_t BakedNodeCount;
		float BoundsLo[3];
		float BoundsHi[3];
		float ShadowTop;
		float Reach;
		float MinRho1x;
		float MedianRho1x;
		float P95DetailRho1x;
		float P95Rho1x;
		uint8_t SkipLevels8x;
		uint8_t SkipLevels4x;
		uint8_t SurfaceValid;
		uint8_t Reserved;
		uint32_t ShadowPartCount;
		uint32_t FrontPartCount;
		uint32_t CoplanarTriCount;
	};
	if (data == nullptr || size < sizeof(WireHead)) {
		return false;
	}
	WireHead wh;
	std::memcpy(&wh, data, sizeof(wh));
	if (wh.Magic != TSM4_META_MAGIC || wh.Version != TSM4_META_VERSION || wh.Reserved != 0u
		|| wh.ShadowPartCount > TSM4_SHADOW_PARTS_MAX || wh.FrontPartCount > TSM4_SHADOW_PARTS_MAX
		|| (wh.CoplanarTriCount != 0u && wh.CoplanarTriCount != expected_tri_count)
		|| wh.BakedNodeCount == 0u || wh.BakedNodeCount > MAX_NODES
		|| !std::isfinite(wh.ShadowTop) || !std::isfinite(wh.Reach) || !std::isfinite(wh.MinRho1x)) {
		return false;
	}
	size_t off = sizeof(WireHead);
	bool const read_surf = ((wh.MetaFlags & META_FLAG_HAS_SURFACE_GRID) != 0u) && (wh.SurfaceValid != 0u);
	size_t const surf_bytes = read_surf ? (sizeof(out.SurfaceLo) + sizeof(out.SurfaceHi) + sizeof(out.SurfaceZ)) : 0u;
	size_t const sp_bytes = size_t(wh.ShadowPartCount) * sizeof(Tsm4ShadowPart);
	size_t const fp_bytes = size_t(wh.FrontPartCount) * sizeof(Tsm4ShadowPart);
	size_t const cop_bytes = size_t(wh.CoplanarTriCount);
	if (size != off + surf_bytes + sp_bytes + fp_bytes + cop_bytes) {
		return false;
	}
	out.MetaFlags = wh.MetaFlags;
	out.BakedNodeCount = wh.BakedNodeCount;
	std::memcpy(out.BoundsLo, wh.BoundsLo, sizeof(out.BoundsLo));
	std::memcpy(out.BoundsHi, wh.BoundsHi, sizeof(out.BoundsHi));
	out.ShadowTop = wh.ShadowTop;
	out.Reach = wh.Reach;
	out.MinRho1x = wh.MinRho1x;
	out.MedianRho1x = wh.MedianRho1x;
	out.P95DetailRho1x = wh.P95DetailRho1x;
	out.P95Rho1x = wh.P95Rho1x;
	out.SkipLevels8x = wh.SkipLevels8x;
	out.SkipLevels4x = wh.SkipLevels4x;
	out.SurfaceValid = read_surf;
	if (read_surf) {
		std::memcpy(out.SurfaceLo, data + off, sizeof(out.SurfaceLo));
		off += sizeof(out.SurfaceLo);
		std::memcpy(out.SurfaceHi, data + off, sizeof(out.SurfaceHi));
		off += sizeof(out.SurfaceHi);
		std::memcpy(out.SurfaceZ, data + off, sizeof(out.SurfaceZ));
		off += sizeof(out.SurfaceZ);
	}
	if (wh.ShadowPartCount > 0u) {
		out.ShadowParts.resize(wh.ShadowPartCount);
		std::memcpy(out.ShadowParts.data(), data + off, sp_bytes);
		off += sp_bytes;
		for (Tsm4ShadowPart const & sp : out.ShadowParts) {
			if (sp.Node < 0 || uint32_t(sp.Node) >= std::max(expected_node_count, wh.BakedNodeCount)) {
				return false;
			}
		}
	}
	if (wh.FrontPartCount > 0u) {
		out.FrontParts.resize(wh.FrontPartCount);
		std::memcpy(out.FrontParts.data(), data + off, fp_bytes);
		off += fp_bytes;
		for (Tsm4ShadowPart const & fp : out.FrontParts) {
			if (fp.Node < 0 || uint32_t(fp.Node) >= std::max(expected_node_count, wh.BakedNodeCount)) {
				return false;
			}
		}
	}
	if (wh.CoplanarTriCount > 0u) {
		out.CoplanarTriTier.assign(data + off, data + off + cop_bytes);
		for (uint8_t const t : out.CoplanarTriTier) {
			if (t >= 5u) {
				return false;
			}
		}
	}
	return true;
}

inline void Serialize_Tsm4_Wreck(Tsm4WreckBlob const & blob, std::vector<uint8_t> & out)
{
	out.clear();
	struct WireWreckHead
	{
		uint32_t Magic = TSM4_WRECK_MAGIC;
		uint32_t Version = TSM4_WRECK_VERSION;
		uint32_t PieceCount = 0;
		uint32_t VertCount = 0;
		uint32_t IndexCount = 0;
		uint32_t Reserved = 0;
	};
	WireWreckHead wh;
	wh.PieceCount = uint32_t(blob.Pieces.size());
	wh.VertCount = uint32_t(blob.Verts.size());
	wh.IndexCount = uint32_t(blob.Indices.size());
	auto append = [&out](void const * p, size_t n) {
		auto const * b = static_cast<uint8_t const *>(p);
		out.insert(out.end(), b, b + n);
	};
	append(&wh, sizeof(wh));
	if (!blob.Pieces.empty()) append(blob.Pieces.data(), blob.Pieces.size() * sizeof(Tsm4WreckPiece));
	if (!blob.Verts.empty()) append(blob.Verts.data(), blob.Verts.size() * sizeof(Tsm4WreckVert));
	if (!blob.Indices.empty()) append(blob.Indices.data(), blob.Indices.size() * sizeof(uint32_t));
}

inline bool Parse_Tsm4_Wreck(uint8_t const * data, size_t size, Tsm4WreckBlob & out)
{
	out = Tsm4WreckBlob();
	struct WireWreckHead
	{
		uint32_t Magic;
		uint32_t Version;
		uint32_t PieceCount;
		uint32_t VertCount;
		uint32_t IndexCount;
		uint32_t Reserved;
	};
	if (data == nullptr || size < sizeof(WireWreckHead)) {
		return false;
	}
	WireWreckHead wh;
	std::memcpy(&wh, data, sizeof(wh));
	if (wh.Magic != TSM4_WRECK_MAGIC || wh.Version != TSM4_WRECK_VERSION || wh.Reserved != 0u
		|| wh.PieceCount == 0u || wh.PieceCount > TSM4_SHADOW_PARTS_MAX
		|| wh.VertCount == 0u || wh.VertCount > MAX_VERTS * 4u
		|| wh.IndexCount < 3u || wh.IndexCount > MAX_INDICES * 4u || (wh.IndexCount % 3u) != 0u) {
		return false;
	}
	size_t const pb = size_t(wh.PieceCount) * sizeof(Tsm4WreckPiece);
	size_t const vb = size_t(wh.VertCount) * sizeof(Tsm4WreckVert);
	size_t const ib = size_t(wh.IndexCount) * sizeof(uint32_t);
	if (size != sizeof(WireWreckHead) + pb + vb + ib) {
		return false;
	}
	size_t off = sizeof(WireWreckHead);
	out.Pieces.resize(wh.PieceCount);
	std::memcpy(out.Pieces.data(), data + off, pb);
	off += pb;
	out.Verts.resize(wh.VertCount);
	std::memcpy(out.Verts.data(), data + off, vb);
	off += vb;
	out.Indices.resize(wh.IndexCount);
	std::memcpy(out.Indices.data(), data + off, ib);
	for (uint32_t const idx : out.Indices) {
		if (idx >= wh.VertCount) {
			out = Tsm4WreckBlob();
			return false;
		}
	}
	return true;
}

// Losslessly splits a validated uncompressed TSM2 buffer into TSM4 tail + 512/1024/2048 tier chunks + 128-bit hashes.
inline bool Split_Tsm2_To_Tsm4_Payloads(uint8_t const * tsm2, size_t tsm2_size, Layout const & lay,
	Tsm4TierLayout & out_tier_lay, std::vector<uint8_t> & out_tail,
	std::vector<uint8_t> (&out_tiers)[TSM4_TIER_COUNT],
	uint64_t (&out_tail_hashes)[4][2], uint64_t (&out_full_hashes)[4][2])
{
	if (tsm2 == nullptr || tsm2_size != lay.TotalBytes || lay.Hdr.Version != VERSION_2) {
		return false;
	}
	if (!Compute_Tsm4_Tier_Layout(lay, out_tier_lay)) {
		return false;
	}
	out_tail.assign(out_tier_lay.TailTotalBytes, 0u);
	for (uint32_t t = 0u; t < TSM4_TIER_COUNT; ++t) {
		out_tiers[t].assign(out_tier_lay.TierTotalBytes[t], 0u);
	}
	std::memset(out_tail_hashes, 0, sizeof(out_tail_hashes));
	std::memset(out_full_hashes, 0, sizeof(out_full_hashes));

	size_t const map_offs[4] = { lay.AlbedoOffset, lay.MaskOffset, lay.DetailOffset, lay.NightOffset };
	size_t const map_sizes[4] = { lay.MapBytes, lay.AuxMapBytes, lay.AuxMapBytes, lay.AuxMapBytes };
	for (int k = 0; k < 4; ++k) {
		if (!out_tier_lay.HasMap[k]) continue;
		uint8_t const * const map_base = tsm2 + map_offs[k];
		Hash_Texture_128(map_base, map_sizes[k], out_full_hashes[k]);
		Tsm4MapSlice const & ts = out_tier_lay.TailMaps[k];
		if (ts.Bytes > 0u) {
			std::memcpy(out_tail.data() + ts.OffsetInChunk, map_base + ts.OffsetInFullMap, ts.Bytes);
			Hash_Texture_128(map_base + ts.OffsetInFullMap, ts.Bytes, out_tail_hashes[k]);
		}
		for (uint32_t t = 0u; t < TSM4_TIER_COUNT; ++t) {
			Tsm4MapSlice const & s = out_tier_lay.TierMaps[t][k];
			if (s.Bytes > 0u) {
				std::memcpy(out_tiers[t].data() + s.OffsetInChunk, map_base + s.OffsetInFullMap, s.Bytes);
			}
		}
	}
	if (out_tier_lay.TrackBytes > 0u) {
		std::memcpy(out_tail.data() + out_tier_lay.TrackOffsetInTail, tsm2 + lay.TrackOffset, out_tier_lay.TrackBytes);
	}
	if (out_tier_lay.SkinBytes > 0u) {
		std::memcpy(out_tail.data() + out_tier_lay.SkinOffsetInTail, tsm2 + lay.SkinOffset, out_tier_lay.SkinBytes);
	}
	return true;
}

// Reassembles TSM4 geometry prefix + tail + all present tier chunks back into a bit-exact uncompressed TSM2 buffer.
inline bool Reassemble_Tsm4_To_Tsm2(Layout const & lay, Tsm4TierLayout const & tier_lay,
	uint8_t const * geom_prefix, size_t geom_prefix_size,
	uint8_t const * tail, size_t tail_size,
	std::vector<uint8_t> const (&tiers)[TSM4_TIER_COUNT], std::vector<uint8_t> & out_tsm2)
{
	size_t const geom_end = Geometry_Prefix_Bytes(lay);
	if (geom_prefix == nullptr || geom_prefix_size != geom_end || tail_size != tier_lay.TailTotalBytes) {
		return false;
	}
	for (uint32_t t = 0u; t < TSM4_TIER_COUNT; ++t) {
		if (tiers[t].size() != tier_lay.TierTotalBytes[t]) {
			return false;
		}
	}
	out_tsm2.assign(lay.TotalBytes, 0u);
	std::memcpy(out_tsm2.data(), geom_prefix, geom_end);
	size_t const map_offs[4] = { lay.AlbedoOffset, lay.MaskOffset, lay.DetailOffset, lay.NightOffset };
	for (int k = 0; k < 4; ++k) {
		if (!tier_lay.HasMap[k]) continue;
		uint8_t * const map_dst = out_tsm2.data() + map_offs[k];
		Tsm4MapSlice const & ts = tier_lay.TailMaps[k];
		if (ts.Bytes > 0u) {
			std::memcpy(map_dst + ts.OffsetInFullMap, tail + ts.OffsetInChunk, ts.Bytes);
		}
		for (uint32_t t = 0u; t < TSM4_TIER_COUNT; ++t) {
			Tsm4MapSlice const & s = tier_lay.TierMaps[t][k];
			if (s.Bytes > 0u) {
				std::memcpy(map_dst + s.OffsetInFullMap, tiers[t].data() + s.OffsetInChunk, s.Bytes);
			}
		}
	}
	if (tier_lay.TrackBytes > 0u) {
		std::memcpy(out_tsm2.data() + lay.TrackOffset, tail + tier_lay.TrackOffsetInTail, tier_lay.TrackBytes);
	}
	if (tier_lay.SkinBytes > 0u) {
		std::memcpy(out_tsm2.data() + lay.SkinOffset, tail + tier_lay.SkinOffsetInTail, tier_lay.SkinBytes);
	}
	return true;
}

// Validates the geometry prefix (header + nodes + vertices + indices) without reading textures.
inline bool Validate_Geometry_Prefix(uint8_t const * data, size_t prefix_size, Layout const & lay)
{
	Header const & h = lay.Hdr;
	if (data == nullptr || h.NodeCount == 0u || h.NodeCount > MAX_NODES
		|| h.VertexCount == 0u || h.VertexCount > MAX_VERTS
		|| h.IndexCount < 3u || h.IndexCount > MAX_INDICES) {
		return false;
	}
	size_t const geom_end = Geometry_Prefix_Bytes(lay);
	if (lay.NodesOffset != HEADER_BYTES
		|| lay.VertsOffset != lay.NodesOffset + size_t(h.NodeCount) * NODE_BYTES
		|| lay.IndicesOffset != lay.VertsOffset + size_t(h.VertexCount) * VERTEX_BYTES
		|| prefix_size < geom_end) {
		return false;
	}
	for (uint32_t i = 0; i < h.NodeCount; ++i) {
		NodeDesc nd;
		std::memcpy(&nd, data + lay.NodesOffset + size_t(i) * NODE_BYTES, sizeof(nd));
		if (nd.Parent < -1 || nd.Parent >= int32_t(i)) {
			return false;
		}
		if (!Is_Finite_F32(nd.Pivot[0]) || !Is_Finite_F32(nd.Pivot[1]) || !Is_Finite_F32(nd.Pivot[2])) {
			return false;
		}
	}
	for (uint32_t i = 0; i < h.VertexCount; ++i) {
		Vertex v;
		std::memcpy(&v, data + lay.VertsOffset + size_t(i) * VERTEX_BYTES, sizeof(v));
		if (v.NodeIdx % NODE_LIGHT >= h.NodeCount || v.NodeIdx / NODE_LIGHT > LIGHTS_MAX) {
			return false;
		}
		if (!Is_Finite_F32(v.Pos[0]) || !Is_Finite_F32(v.Pos[1]) || !Is_Finite_F32(v.Pos[2])
			|| !Is_Finite_F32(v.Normal[0]) || !Is_Finite_F32(v.Normal[1]) || !Is_Finite_F32(v.Normal[2])
			|| !std::isfinite(v.Uv[0]) || !std::isfinite(v.Uv[1])) {
			return false;
		}
	}
	for (uint32_t i = 0; i < h.IndexCount; ++i) {
		uint32_t idx = 0;
		std::memcpy(&idx, data + lay.IndicesOffset + size_t(i) * sizeof(uint32_t), sizeof(idx));
		if (idx >= h.VertexCount) {
			return false;
		}
	}
	return true;
}

inline bool Validate_And_Parse(uint8_t const * data, size_t size, Layout & out)
{
	if (!Parse_Header_Layout(data, size, size, out)) {
		return false;
	}
	if (!Validate_Geometry_Prefix(data, size, out)) {
		return false;
	}
	Header const & h = out.Hdr;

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

	// Validate per-vertex skin bone indices and non-zero weight sums.
	for (uint32_t i = 0; out.SkinOffset != 0u && i < h.VertexCount; ++i) {
		SkinWeights sw;
		std::memcpy(&sw, data + out.SkinOffset + size_t(i) * SKIN_BYTES, sizeof(sw));
		uint32_t wsum = 0u;
		for (int k = 0; k < 4; ++k) {
			if (uint32_t(sw.Bones[k]) >= h.NodeCount) {
				return false;
			}
			wsum += uint32_t(sw.Weights[k]);
		}
		if (wsum == 0u) {
			return false;
		}
	}

	return true;
}

struct TexelDensity
{
	float MinTexels = 0.0f;			// Minimum texels per finest pixel over non-degenerate triangles.
	float MedianTexels = 0.0f;		// Area-weighted median texels per finest pixel.
	float P95DetailTexels = 0.0f;	// 5th percentile of texels/px (95th percentile of detail needed by area).
	float P95Texels = 0.0f;			// 95th percentile of texels/px by area.
	int SkipLevels = 0;				// Finest mip levels that no triangle can ever read (0 = keep mip 0).
};

/*
 * Measures how many texels fall on the finest pixel the game can draw (taking zoom, tile supersampling,
 * hardware anisotropy, and sampler mip-LOD bias into account). If even a few non-degenerate triangles read
 * mip level 0 (effective LOD < 1.0), SkipLevels stays 0 so the picture cannot soften anywhere.
 */
inline TexelDensity Measure_Texel_Density(Vertex const * verts, size_t vert_count, uint32_t const * indices, size_t index_count,
	float const (*rest_pos)[3], uint32_t node_count, int tex_w, int tex_h,
	float max_pixel_scale, float min_mip_bias, float max_aniso = 16.0f, bool rotation_invariant = true, bool want_percentiles = true)
{
	TexelDensity out;
	if (verts == nullptr || indices == nullptr || vert_count == 0u || index_count < 3u || tex_w <= 0 || tex_h <= 0 || !(max_pixel_scale > 0.0f)) {
		return out;
	}
	constexpr float INV_SQRT2 = 0.7071067811865475f;
	constexpr float SIN_60 = 0.8660254037844386f;
	constexpr float MIN_SIG_AREA = 0.02f;	// ~1.3 tile pixels at 8x; skips sub-pixel export slivers.
	float const inv_aniso = 1.0f / std::max(max_aniso, 1.0f);
	float const inv_scale = 1.0f / max_pixel_scale;

	auto const world_pos = [&](Vertex const & v, float p[3]) {
		uint32_t const n = v.NodeIdx % NODE_LIGHT;
		if (rest_pos != nullptr && n < node_count) {
			p[0] = v.Pos[0] + rest_pos[n][0];
			p[1] = v.Pos[1] + rest_pos[n][1];
			p[2] = v.Pos[2] + rest_pos[n][2];
		} else {
			p[0] = v.Pos[0];
			p[1] = v.Pos[1];
			p[2] = v.Pos[2];
		}
	};
	auto const rho_from_gram = [inv_aniso](float aa, float bb, float ab) {
		float const tr = aa + bb;
		float const diff = aa - bb;
		float const disc = std::sqrt(std::max(0.0f, diff * diff + 4.0f * ab * ab));
		float const pmax = std::sqrt(0.5f * (tr + disc));
		float const pmin = std::sqrt(std::max(0.0f, 0.5f * (tr - disc)));
		return std::max(pmin, pmax * inv_aniso);
	};

	std::vector<std::pair<float, float>> samples;	// (texels_per_px, area)
	if (want_percentiles) {
		samples.reserve(index_count / 3u);
	}
	float min_sig = 1.0e30f;
	float min_any = 1.0e30f;
	bool has_sig = false;
	bool has_any = false;

	for (size_t t = 0; t + 2u < index_count; t += 3u) {
		uint32_t const i0 = indices[t];
		uint32_t const i1 = indices[t + 1u];
		uint32_t const i2 = indices[t + 2u];
		if (i0 >= vert_count || i1 >= vert_count || i2 >= vert_count) {
			continue;
		}
		Vertex const & v0 = verts[i0];
		Vertex const & v1 = verts[i1];
		Vertex const & v2 = verts[i2];
		float const du1 = (v1.Uv[0] - v0.Uv[0]) * float(tex_w);
		float const dv1 = (v1.Uv[1] - v0.Uv[1]) * float(tex_h);
		float const du2 = (v2.Uv[0] - v0.Uv[0]) * float(tex_w);
		float const dv2 = (v2.Uv[1] - v0.Uv[1]) * float(tex_h);
		if (std::fabs(du1 * dv2 - dv1 * du2) <= 1.0e-6f) {
			continue;
		}
		float p0[3], p1[3], p2[3];
		world_pos(v0, p0);
		world_pos(v1, p1);
		world_pos(v2, p2);

		float area = 0.0f;
		float rho_1x = 0.0f;
		if (rotation_invariant) {
			// 3D face-on texel density is a strict lower bound under any 3D rotation or orthographic view angle.
			float const e1[3] = { p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2] };
			float const e2[3] = { p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2] };
			float const cx = e1[1] * e2[2] - e1[2] * e2[1];
			float const cy = e1[2] * e2[0] - e1[0] * e2[2];
			float const cz = e1[0] * e2[1] - e1[1] * e2[0];
			area = 0.5f * std::sqrt(cx * cx + cy * cy + cz * cz);
			float const l1 = std::sqrt(e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2]);
			if (area <= 1.0e-6f || l1 <= 1.0e-6f) {
				continue;
			}
			float const u1[3] = { e1[0] / l1, e1[1] / l1, e1[2] / l1 };
			float const proj = e2[0] * u1[0] + e2[1] * u1[1] + e2[2] * u1[2];
			float const q[3] = { e2[0] - proj * u1[0], e2[1] - proj * u1[1], e2[2] - proj * u1[2] };
			float const l2 = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
			if (l2 <= 1.0e-6f) {
				continue;
			}
			float const a0 = du1 / l1, a1 = dv1 / l1;
			float const b0 = (du2 - proj * a0) / l2, b1 = (dv2 - proj * a1) / l2;
			rho_1x = rho_from_gram(a0 * a0 + a1 * a1, b0 * b0 + b1 * b1, a0 * b0 + a1 * b1);
		} else {
			auto const iso = [](float const p[3], float & x, float & y) {
				float const rx = INV_SQRT2 * (p[0] + p[1]);
				float const ry = INV_SQRT2 * (-p[0] + p[1]);
				x = rx;
				y = -(0.5f * ry + SIN_60 * p[2]);
			};
			float x0, y0, x1, y1, x2, y2;
			iso(p0, x0, y0);
			iso(p1, x1, y1);
			iso(p2, x2, y2);
			float const dx1 = x1 - x0, dy1 = y1 - y0;
			float const dx2 = x2 - x0, dy2 = y2 - y0;
			float const det = dx1 * dy2 - dy1 * dx2;
			area = 0.5f * std::fabs(det);
			if (area <= 1.0e-6f) {
				continue;
			}
			float const invd = 1.0f / det;
			float const a0 = (dy2 * du1 - dy1 * du2) * invd;
			float const a1 = (dy2 * dv1 - dy1 * dv2) * invd;
			float const b0 = (-dx2 * du1 + dx1 * du2) * invd;
			float const b1 = (-dx2 * dv1 + dx1 * dv2) * invd;
			rho_1x = rho_from_gram(a0 * a0 + a1 * a1, b0 * b0 + b1 * b1, a0 * b0 + a1 * b1);
		}

		float const tpx = rho_1x * inv_scale;
		if (!(tpx > 0.0f) || !std::isfinite(tpx)) {
			continue;
		}
		has_any = true;
		min_any = std::min(min_any, tpx);
		if (area >= MIN_SIG_AREA) {
			has_sig = true;
			min_sig = std::min(min_sig, tpx);
		}
		if (want_percentiles) {
			samples.emplace_back(tpx, area);
		}
	}

	if (!has_any) {
		return out;
	}
	out.MinTexels = has_sig ? min_sig : min_any;
	float const min_lod = std::log2(out.MinTexels) + min_mip_bias;
	out.SkipLevels = (min_lod >= 1.0f) ? int(std::floor(min_lod)) : 0;

	if (want_percentiles && !samples.empty()) {
		std::sort(samples.begin(), samples.end(), [](auto const & a, auto const & b) { return a.first < b.first; });
		double total_area = 0.0;
		for (auto const & s : samples) {
			total_area += double(s.second);
		}
		auto const pct = [&](double q) {
			double acc = 0.0;
			double const target = q * total_area;
			for (auto const & s : samples) {
				acc += double(s.second);
				if (acc >= target) {
					return s.first;
				}
			}
			return samples.back().first;
		};
		out.P95DetailTexels = pct(0.05);
		out.MedianTexels = pct(0.50);
		out.P95Texels = pct(0.95);
	}
	return out;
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
	if (w <= 0 || h <= 0) {
		return {};
	}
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
	if (w <= 0 || h <= 0) {
		return 0u;
	}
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
