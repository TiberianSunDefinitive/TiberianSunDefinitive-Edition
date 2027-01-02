/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "memstats.h"
#include "meshbacks.h"
#include "meshformat.h"
#include "meshpictures.h"
#include "tsmfile.h"
#include "zstdfile.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int g_fails = 0;

void Check(bool ok, char const * what)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", what);
		++g_fails;
	}
}

void Write_File(fs::path const & p, std::vector<uint8_t> const & bytes)
{
	std::ofstream f(p, std::ios::binary | std::ios::trunc);
	f.write(reinterpret_cast<char const *>(bytes.data()), std::streamsize(bytes.size()));
	Check(bool(f), "write temp TSM4 test file");
}

std::vector<uint8_t> Make_Synthetic_Tsm2(uint16_t w, uint16_t h, uint32_t flags, uint8_t seed, bool with_overlap = false)
{
	using namespace GpuMeshFormat;
	Header hdr{};
	hdr.Magic = MAGIC;
	hdr.Version = VERSION_2;
	hdr.NodeCount = 1u;
	hdr.VertexCount = with_overlap ? 6u : 3u;
	hdr.IndexCount = with_overlap ? 6u : 3u;
	hdr.TexW = w;
	hdr.TexH = h;
	hdr.Flags = flags;
	if ((flags & FLAG_TRACK) != 0u) {
		float const pitch = 2.5f;
		std::memcpy(&hdr.Reserved, &pitch, sizeof(pitch));
	}

	Layout lay;
	Check(Compute_Uncompressed_Layout(hdr, lay), "synthetic TSM2 layout valid");
	std::vector<uint8_t> buf(lay.TotalBytes, 0u);
	std::memcpy(buf.data(), &hdr, sizeof(hdr));

	NodeDesc nd{};
	std::strcpy(nd.Name, "ROOT");
	nd.Parent = -1;
	std::memcpy(buf.data() + lay.NodesOffset, &nd, sizeof(nd));

	std::vector<Vertex> verts(hdr.VertexCount);
	verts[0] = { { 0.0f, 0.0f, 5.0f }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f }, 0u };
	verts[1] = { { 10.0f, 0.0f, 5.0f }, { 0.0f, 0.0f, 1.0f }, { 0.5f, 0.0f }, 0u };
	verts[2] = { { 0.0f, 10.0f, 5.0f }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.5f }, 0u };
	if (with_overlap) {
		verts[3] = { { 1.0f, 1.0f, 5.0f }, { 0.0f, 0.0f, 1.0f }, { 0.1f, 0.1f }, 0u };
		verts[4] = { { 11.0f, 1.0f, 5.0f }, { 0.0f, 0.0f, 1.0f }, { 0.6f, 0.1f }, 0u };
		verts[5] = { { 1.0f, 11.0f, 5.0f }, { 0.0f, 0.0f, 1.0f }, { 0.1f, 0.6f }, 0u };
	}
	std::memcpy(buf.data() + lay.VertsOffset, verts.data(), verts.size() * sizeof(Vertex));

	std::vector<uint32_t> idx(hdr.IndexCount);
	for (uint32_t i = 0; i < hdr.IndexCount; ++i) idx[i] = i;
	std::memcpy(buf.data() + lay.IndicesOffset, idx.data(), idx.size() * sizeof(uint32_t));

	size_t const geom_end = Geometry_Prefix_Bytes(lay);
	for (size_t i = geom_end; i < buf.size(); ++i) {
		buf[i] = uint8_t(((i * 73u) ^ (size_t(seed) * 29u) ^ (i >> 7)) & 0xFFu);
	}
	if (lay.TrackOffset != 0u) {
		for (uint32_t i = 0; i < hdr.VertexCount; ++i) {
			float const wv[3] = { float(i) * 0.25f, 0.5f, 0.1f };
			std::memcpy(buf.data() + lay.TrackOffset + size_t(i) * WAY_BYTES, wv, sizeof(wv));
		}
	}
	if (lay.SkinOffset != 0u) {
		for (uint32_t i = 0; i < hdr.VertexCount; ++i) {
			SkinWeights sw{};
			sw.Bones[0] = 0u;
			sw.Weights[0] = 255u;
			std::memcpy(buf.data() + lay.SkinOffset + size_t(i) * SKIN_BYTES, &sw, sizeof(sw));
		}
	}
	return buf;
}

std::vector<uint8_t> Make_Synthetic_Tsm1(uint16_t w, uint16_t h)
{
	using namespace GpuMeshFormat;
	Header hdr{};
	hdr.Magic = MAGIC;
	hdr.Version = VERSION_1;
	hdr.NodeCount = 1u;
	hdr.VertexCount = 3u;
	hdr.IndexCount = 3u;
	hdr.TexW = w;
	hdr.TexH = h;
	hdr.Flags = 0u;
	Layout lay;
	Check(Compute_Uncompressed_Layout(hdr, lay), "synthetic TSM1 layout valid");
	std::vector<uint8_t> buf(lay.TotalBytes, 0x2Au);
	std::memcpy(buf.data(), &hdr, sizeof(hdr));
	NodeDesc nd{};
	std::strcpy(nd.Name, "ROOT");
	nd.Parent = -1;
	std::memcpy(buf.data() + lay.NodesOffset, &nd, sizeof(nd));
	Vertex verts[3] = {
		{ { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 0.0f }, 0u },
		{ { 4.0f, 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f }, { 1.0f, 0.0f }, 0u },
		{ { 0.0f, 4.0f, 1.0f }, { 0.0f, 0.0f, 1.0f }, { 0.0f, 1.0f }, 0u },
	};
	std::memcpy(buf.data() + lay.VertsOffset, verts, sizeof(verts));
	uint32_t const idx[3] = { 0u, 1u, 2u };
	std::memcpy(buf.data() + lay.IndicesOffset, idx, sizeof(idx));
	return buf;
}

std::vector<uint8_t> Encode_Tsm3_From_Tsm2(std::vector<uint8_t> const & tsm2)
{
	using namespace GpuMeshFormat;
	Layout lay;
	Check(Validate_And_Parse(tsm2.data(), tsm2.size(), lay), "encode TSM3 input valid");
	Header hdr = lay.Hdr;
	hdr.Version = VERSION_3;
	size_t const geom_end = Geometry_Prefix_Bytes(lay);
	size_t const geom_bytes = geom_end - HEADER_BYTES;
	size_t const pay_bytes = lay.TotalBytes - geom_end;
	std::vector<uint8_t> cg, cp;
	Check(ZstdFile::Compress(tsm2.data() + HEADER_BYTES, geom_bytes, cg, 3), "TSM3 compress geom");
	if (pay_bytes > 0u) {
		Check(ZstdFile::Compress(tsm2.data() + geom_end, pay_bytes, cp, 3), "TSM3 compress payload");
	}
	Tsm3Desc desc{};
	desc.UncompGeomBytes = uint32_t(geom_bytes);
	desc.CompGeomBytes = uint32_t(cg.size());
	desc.UncompPayloadBytes = uint32_t(pay_bytes);
	desc.CompPayloadBytes = uint32_t(cp.size());
	std::vector<uint8_t> out(HEADER_BYTES + TSM3_DESC_BYTES + cg.size() + cp.size());
	std::memcpy(out.data(), &hdr, sizeof(hdr));
	std::memcpy(out.data() + HEADER_BYTES, &desc, sizeof(desc));
	std::memcpy(out.data() + HEADER_BYTES + TSM3_DESC_BYTES, cg.data(), cg.size());
	if (!cp.empty()) {
		std::memcpy(out.data() + HEADER_BYTES + TSM3_DESC_BYTES + cg.size(), cp.data(), cp.size());
	}
	return out;
}

struct Tsm4EncodeOpts
{
	GpuMeshFormat::Tsm4Meta const * Meta = nullptr;
	GpuMeshFormat::Tsm4WreckBlob const * Wreck = nullptr;
	char const * TierRefName[GpuMeshFormat::TSM4_TIER_COUNT] = {};
	std::vector<uint8_t> const * TierRefBytes[GpuMeshFormat::TSM4_TIER_COUNT] = {};
	uint64_t OverrideTierHash[GpuMeshFormat::TSM4_TIER_COUNT] = {};
	bool UseOverrideTierHash[GpuMeshFormat::TSM4_TIER_COUNT] = {};
};

std::vector<uint8_t> Encode_Tsm4(std::vector<uint8_t> const & tsm2, Tsm4EncodeOpts const & opts)
{
	using namespace GpuMeshFormat;
	Layout lay;
	Check(Validate_And_Parse(tsm2.data(), tsm2.size(), lay), "encode TSM4 input valid");
	Tsm4TierLayout tl;
	std::vector<uint8_t> tail;
	std::vector<uint8_t> tiers[TSM4_TIER_COUNT];
	uint64_t th[4][2], fh[4][2];
	Check(Split_Tsm2_To_Tsm4_Payloads(tsm2.data(), tsm2.size(), lay, tl, tail, tiers, th, fh), "split TSM2 -> TSM4");

	std::vector<uint8_t> comp_meta, comp_geom, comp_tail, comp_tiers[TSM4_TIER_COUNT], comp_wreck;
	uint32_t uncomp_meta = 0u, uncomp_wreck = 0u;
	if (opts.Meta != nullptr) {
		std::vector<uint8_t> raw_meta;
		Serialize_Tsm4_Meta(*opts.Meta, raw_meta);
		uncomp_meta = uint32_t(raw_meta.size());
		Check(ZstdFile::Compress(raw_meta.data(), raw_meta.size(), comp_meta, 3), "compress CompMeta");
	}
	size_t const geom_bytes = Geometry_Prefix_Bytes(lay) - HEADER_BYTES;
	Check(ZstdFile::Compress(tsm2.data() + HEADER_BYTES, geom_bytes, comp_geom, 3), "compress CompGeom");
	if (!tail.empty()) {
		Check(ZstdFile::Compress(tail.data(), tail.size(), comp_tail, 3), "compress CompTail");
	}
	Tsm4Desc desc{};
	desc.Flags4 = (opts.Meta != nullptr ? TSM4_FLAG_HAS_META : 0u)
		| (opts.Wreck != nullptr ? TSM4_FLAG_HAS_WRECK : 0u);
	desc.UncompMetaBytes = uncomp_meta;
	desc.CompMetaBytes = uint32_t(comp_meta.size());
	desc.UncompGeomBytes = uint32_t(geom_bytes);
	desc.CompGeomBytes = uint32_t(comp_geom.size());
	desc.UncompTailBytes = uint32_t(tail.size());
	desc.CompTailBytes = uint32_t(comp_tail.size());
	std::memcpy(desc.MapTailHash, th, sizeof(desc.MapTailHash));
	std::memcpy(desc.MapFullHash, fh, sizeof(desc.MapFullHash));

	uint64_t cursor = uint64_t(HEADER_BYTES) + uint64_t(TSM4_DESC_BYTES)
		+ uint64_t(comp_meta.size()) + uint64_t(comp_geom.size()) + uint64_t(comp_tail.size());
	for (uint32_t t = 0u; t < TSM4_TIER_COUNT; ++t) {
		if (tiers[t].empty()) continue;
		if (opts.TierRefName[t] != nullptr && opts.TierRefBytes[t] != nullptr) {
			Check(ZstdFile::Compress_With_Prefix(tiers[t].data(), tiers[t].size(),
				opts.TierRefBytes[t]->data(), opts.TierRefBytes[t]->size(), comp_tiers[t], 3), "compress tier with refPrefix");
			std::strncpy(desc.Tiers[t].RefName, opts.TierRefName[t], sizeof(desc.Tiers[t].RefName) - 1u);
			desc.Tiers[t].RefTierHash = opts.UseOverrideTierHash[t]
				? opts.OverrideTierHash[t]
				: ZstdFile::Hash_Fnv1a64(opts.TierRefBytes[t]->data(), opts.TierRefBytes[t]->size());
		} else {
			Check(ZstdFile::Compress(tiers[t].data(), tiers[t].size(), comp_tiers[t], 3), "compress standalone tier");
		}
		desc.Tiers[t].FileOffset = cursor;
		desc.Tiers[t].CompBytes = uint32_t(comp_tiers[t].size());
		desc.Tiers[t].UncompBytes = uint32_t(tiers[t].size());
		cursor += uint64_t(comp_tiers[t].size());
	}
	if (opts.Wreck != nullptr) {
		std::vector<uint8_t> raw_wreck;
		Serialize_Tsm4_Wreck(*opts.Wreck, raw_wreck);
		uncomp_wreck = uint32_t(raw_wreck.size());
		Check(ZstdFile::Compress(raw_wreck.data(), raw_wreck.size(), comp_wreck, 3), "compress CompWreck");
		desc.WreckFileOffset = cursor;
		desc.CompWreckBytes = uint32_t(comp_wreck.size());
		desc.UncompWreckBytes = uncomp_wreck;
		cursor += uint64_t(comp_wreck.size());
	}

	Header hdr = lay.Hdr;
	hdr.Version = VERSION_4;
	std::vector<uint8_t> out;
	out.reserve(size_t(cursor));
	auto append = [&out](void const * p, size_t n) {
		if (n == 0u) return;
		auto const * b = static_cast<uint8_t const *>(p);
		out.insert(out.end(), b, b + n);
	};
	append(&hdr, sizeof(hdr));
	append(&desc, sizeof(desc));
	append(comp_meta.data(), comp_meta.size());
	append(comp_geom.data(), comp_geom.size());
	append(comp_tail.data(), comp_tail.size());
	for (uint32_t t = 0u; t < TSM4_TIER_COUNT; ++t) append(comp_tiers[t].data(), comp_tiers[t].size());
	append(comp_wreck.data(), comp_wreck.size());
	return out;
}

void Test_Split_And_Reassemble(void)
{
	using namespace GpuMeshFormat;
	auto check_roundtrip = [](uint16_t w, uint16_t h, uint32_t flags, uint8_t seed, char const * label) {
		std::vector<uint8_t> const orig = Make_Synthetic_Tsm2(w, h, flags, seed);
		Layout lay;
		Check(Validate_And_Parse(orig.data(), orig.size(), lay), label);
		Tsm4TierLayout tl;
		std::vector<uint8_t> tail;
		std::vector<uint8_t> tiers[TSM4_TIER_COUNT];
		uint64_t th[4][2], fh[4][2];
		Check(Split_Tsm2_To_Tsm4_Payloads(orig.data(), orig.size(), lay, tl, tail, tiers, th, fh), label);

		std::vector<uint8_t> rebuilt;
		Check(Reassemble_Tsm4_To_Tsm2(lay, tl, orig.data(), Geometry_Prefix_Bytes(lay), tail.data(), tail.size(), tiers, rebuilt), label);
		Check(rebuilt == orig, label);
		return tl;
	};

	uint32_t const bc7_full = FLAG_PREMIPPED | FLAG_DETAIL | FLAG_NIGHT | (uint32_t(TEXFMT_BC7) << TEXFMT_SHIFT);
	Tsm4TierLayout const tl_2048 = check_roundtrip(2048, 2048, bc7_full, 1, "2048x2048 BC7 4-map split/reassemble");
	Check(tl_2048.TailMaps[0].FirstMip == 3u && tl_2048.TailMaps[0].TopW == 256u
		&& tl_2048.TierMaps[0][0].FirstMip == 2u && tl_2048.TierMaps[0][0].TopW == 512u
		&& tl_2048.TierMaps[1][0].FirstMip == 1u && tl_2048.TierMaps[1][0].TopW == 1024u
		&& tl_2048.TierMaps[2][0].FirstMip == 0u && tl_2048.TierMaps[2][0].TopW == 2048u,
		"2048 BC7 tier boundaries match 256/512/1024/2048 exactly");

	Tsm4TierLayout const tl_half = check_roundtrip(2048, 2048, bc7_full | FLAG_HALF_AUX, 2, "2048x2048 BC7 FLAG_HALF_AUX split/reassemble");
	Check(tl_half.TierMaps[2][0].Bytes > 0u && tl_half.TierMaps[2][1].Bytes == 0u && tl_half.TierMaps[1][1].TopW == 1024u,
		"FLAG_HALF_AUX places Albedo in tier 2 (2048) and Aux in tiers 0..1 (512..1024)");

	uint32_t const bc3_track = FLAG_PREMIPPED | FLAG_TRACK | (uint32_t(TEXFMT_BC3) << TEXFMT_SHIFT);
	Tsm4TierLayout const tl_track = check_roundtrip(1024, 1024, bc3_track, 3, "1024x1024 BC3 FLAG_TRACK split/reassemble");
	Check(tl_track.TrackBytes == 3u * WAY_BYTES && tl_track.TierTotalBytes[2] == 0u, "FLAG_TRACK preserved inside tail");

	uint32_t const bc1_skin = FLAG_PREMIPPED | FLAG_SKIN | (uint32_t(TEXFMT_BC1) << TEXFMT_SHIFT);
	Tsm4TierLayout const tl_skin = check_roundtrip(512, 512, bc1_skin, 4, "512x512 BC1 FLAG_SKIN split/reassemble");
	Check(tl_skin.SkinBytes == 3u * SKIN_BYTES && tl_skin.TierTotalBytes[1] == 0u && tl_skin.TierTotalBytes[2] == 0u,
		"FLAG_SKIN preserved inside tail");

	Tsm4TierLayout const tl_256 = check_roundtrip(256, 256, FLAG_PREMIPPED | (uint32_t(TEXFMT_BC7) << TEXFMT_SHIFT), 5, "256x256 BC7 tail-only split/reassemble");
	Check(tl_256.TailMaps[0].FirstMip == 0u && tl_256.TierTotalBytes[0] == 0u && tl_256.TierTotalBytes[1] == 0u && tl_256.TierTotalBytes[2] == 0u,
		"<=256px texture lives 100% in tail with zero streaming tiers");

	Tsm4TierLayout const tl_notex = check_roundtrip(0, 0, FLAG_NO_TEX, 6, "FLAG_NO_TEX split/reassemble");
	Check(tl_notex.TailTotalBytes == 0u && tl_notex.TierTotalBytes[0] == 0u, "FLAG_NO_TEX has empty tail and tiers");
}

void Test_CompMeta_And_GpuMeshMeta(void)
{
	using namespace GpuMeshFormat;
	std::vector<uint8_t> const tsm2 = Make_Synthetic_Tsm2(512, 512, FLAG_PREMIPPED | (uint32_t(TEXFMT_BC7) << TEXFMT_SHIFT), 11, true);
	Layout lay;
	Check(Validate_And_Parse(tsm2.data(), tsm2.size(), lay), "meta test TSM2 valid");

	std::vector<Vertex> verts(lay.Hdr.VertexCount);
	std::memcpy(verts.data(), tsm2.data() + lay.VertsOffset, verts.size() * sizeof(Vertex));
	std::vector<uint32_t> indices(lay.Hdr.IndexCount);
	std::memcpy(indices.data(), tsm2.data() + lay.IndicesOffset, indices.size() * sizeof(uint32_t));
	float rest[1][3] = { { 0.0f, 0.0f, 0.0f } };
	int parents[1] = { -1 };
	float pivots[1][3] = { { 0.0f, 0.0f, 0.0f } };
	char const * names[1] = { "ROOT" };

	bool const cull = GpuMeshMeta::Should_Cull_Building_Mesh(1u, names, rest, nullptr, verts.data(), verts.size(), indices.data(), indices.size());
	std::vector<uint8_t> tiers;
	bool const has_cop = GpuMeshMeta::Compute_Coplanar_Tiers(verts.data(), verts.size(), indices.data(), indices.size(), cull, nullptr, tiers);
	Check(has_cop && tiers.size() == 2u && tiers[0] != tiers[1], "Compute_Coplanar_Tiers assigns distinct tiers to overlapping coplanar triangles");

	Tsm4Meta meta;
	meta.MetaFlags = META_FLAG_HAS_CULL_BACKFACES | (cull ? META_FLAG_CULL_BACKFACES : 0u)
		| META_FLAG_HAS_COPLANAR | META_FLAG_HAS_SHADOW_PARTS | META_FLAG_HAS_FRONT_PARTS
		| META_FLAG_HAS_BOUNDS | META_FLAG_HAS_SURFACE_GRID | META_FLAG_HAS_TEXEL_DENSITY;
	meta.BakedNodeCount = 1u;
	meta.BoundsLo[0] = 0.0f; meta.BoundsHi[0] = 11.0f;
	meta.ShadowTop = 5.0f;
	meta.Reach = 22.0f;
	meta.SkipLevels8x = 1u;
	meta.SkipLevels4x = 2u;
	meta.CoplanarTriTier = tiers;
	GpuMeshMeta::Compute_Shadow_Parts(1u, parents, pivots, verts.data(), verts.size(), indices.data(), indices.size(),
		true, false, [](int) { return false; }, true, meta.ShadowParts);
	GpuMeshMeta::Compute_Shadow_Parts(1u, parents, pivots, verts.data(), verts.size(), indices.data(), indices.size(),
		true, false, [](int) { return false; }, false, meta.FrontParts);
	GpuMeshMeta::Compute_Surface_Grid(1u, rest, false, verts.data(), verts.size(), indices.data(), indices.size(),
		[](uint32_t) { return true; }, meta.SurfaceValid, meta.SurfaceLo, meta.SurfaceHi, meta.SurfaceZ);
	Check(meta.SurfaceValid && !meta.ShadowParts.empty() && !meta.FrontParts.empty(), "GpuMeshMeta builds shadow, front, and surface grid");

	std::vector<uint8_t> blob;
	Serialize_Tsm4_Meta(meta, blob);
	Tsm4Meta parsed;
	Check(Parse_Tsm4_Meta(blob.data(), blob.size(), 2u, 1u, parsed), "Parse_Tsm4_Meta round-trip succeeds");
	Check(parsed.MetaFlags == meta.MetaFlags
		&& parsed.BakedNodeCount == meta.BakedNodeCount
		&& parsed.ShadowTop == meta.ShadowTop
		&& parsed.Reach == meta.Reach
		&& parsed.SkipLevels8x == 1u && parsed.SkipLevels4x == 2u
		&& parsed.SurfaceValid
		&& parsed.CoplanarTriTier == meta.CoplanarTriTier
		&& parsed.ShadowParts.size() == meta.ShadowParts.size()
		&& parsed.FrontParts.size() == meta.FrontParts.size(),
		"Parse_Tsm4_Meta preserves all cooked fields identically");

	// Rejection checks.
	Check(!Parse_Tsm4_Meta(blob.data(), blob.size() - 1u, 2u, 1u, parsed), "Parse_Tsm4_Meta rejects truncated blob");
	Check(!Parse_Tsm4_Meta(blob.data(), blob.size(), 3u, 1u, parsed), "Parse_Tsm4_Meta rejects mismatched triangle count");
	std::vector<uint8_t> bad_magic = blob;
	bad_magic[0] ^= 0xFFu;
	Check(!Parse_Tsm4_Meta(bad_magic.data(), bad_magic.size(), 2u, 1u, parsed), "Parse_Tsm4_Meta rejects bad magic");
	std::vector<uint8_t> bad_tier = blob;
	bad_tier.back() = 9u;
	Check(!Parse_Tsm4_Meta(bad_tier.data(), bad_tier.size(), 2u, 1u, parsed), "Parse_Tsm4_Meta rejects tier >= 5");
}

void Test_Standalone_Prefix_Tier_Streaming_And_Safety(void)
{
	using namespace GpuMeshFormat;
	fs::path const dir = fs::temp_directory_path() / "opents_tsm4_unit_test";
	std::error_code ec;
	fs::remove_all(dir, ec);
	fs::create_directories(dir, ec);
	TsmFile::Clear_Tsm_Prefix_Cache();

	uint32_t const flags = FLAG_PREMIPPED | FLAG_DETAIL | FLAG_NIGHT | FLAG_HALF_AUX | (uint32_t(TEXFMT_BC7) << TEXFMT_SHIFT);
	std::vector<uint8_t> const t0_tsm2 = Make_Synthetic_Tsm2(1024, 1024, flags, 1);
	std::vector<uint8_t> t1_tsm2 = t0_tsm2;
	t1_tsm2[t1_tsm2.size() - 11u] ^= 0x55u;
	std::vector<uint8_t> t2_tsm2 = t1_tsm2;
	t2_tsm2[t2_tsm2.size() - 23u] ^= 0x33u;
	std::vector<uint8_t> t3_tsm2 = t2_tsm2;
	t3_tsm2[t3_tsm2.size() - 37u] ^= 0xAAu;

	auto split_tiers = [](std::vector<uint8_t> const & buf, std::vector<uint8_t> (&tiers)[TSM4_TIER_COUNT]) {
		Layout lay;
		Tsm4TierLayout tl;
		std::vector<uint8_t> tail;
		uint64_t th[4][2], fh[4][2];
		Check(Validate_And_Parse(buf.data(), buf.size(), lay), "split_tiers parse");
		Check(Split_Tsm2_To_Tsm4_Payloads(buf.data(), buf.size(), lay, tl, tail, tiers, th, fh), "split_tiers split");
	};
	std::vector<uint8_t> tiers0[TSM4_TIER_COUNT], tiers1[TSM4_TIER_COUNT], tiers2[TSM4_TIER_COUNT];
	split_tiers(t0_tsm2, tiers0);
	split_tiers(t1_tsm2, tiers1);
	split_tiers(t2_tsm2, tiers2);

	Tsm4Meta meta;
	meta.MetaFlags = META_FLAG_HAS_CULL_BACKFACES | META_FLAG_CULL_BACKFACES | META_FLAG_HAS_TEXEL_DENSITY;
	meta.BakedNodeCount = 1u;
	meta.SkipLevels8x = 0u;
	meta.SkipLevels4x = 1u;

	Tsm4WreckBlob wreck;
	Tsm4WreckPiece wp{};
	wp.Node = 0;
	wp.Share = 1.0f;
	wreck.Pieces.push_back(wp);
	wreck.Verts.resize(3u);
	wreck.Verts[1].Pos[0] = 5.0f;
	wreck.Verts[2].Pos[1] = 5.0f;
	wreck.Indices = { 0u, 1u, 2u };

	// Build 4-level chain: T0 (depth 0, +wreck), T1 -> T0 (depth 1), T2 -> T1 (depth 2), T3 -> T2 (depth 3 = invalid).
	Tsm4EncodeOpts o0;
	o0.Meta = &meta;
	o0.Wreck = &wreck;
	Tsm4EncodeOpts o1;
	o1.Meta = &meta;
	o1.TierRefName[0] = "T0.TSM"; o1.TierRefBytes[0] = &tiers0[0];
	o1.TierRefName[1] = "T0.TSM"; o1.TierRefBytes[1] = &tiers0[1];
	Tsm4EncodeOpts o2;
	o2.Meta = &meta;
	o2.TierRefName[0] = "T1.TSM"; o2.TierRefBytes[0] = &tiers1[0];
	o2.TierRefName[1] = "T1.TSM"; o2.TierRefBytes[1] = &tiers1[1];
	Tsm4EncodeOpts o3;
	o3.Meta = &meta;
	o3.TierRefName[0] = "T2.TSM"; o3.TierRefBytes[0] = &tiers2[0];
	o3.TierRefName[1] = "T2.TSM"; o3.TierRefBytes[1] = &tiers2[1];

	fs::path const p0 = dir / "T0.TSM";
	fs::path const p1 = dir / "T1.TSM";
	fs::path const p2 = dir / "T2.TSM";
	fs::path const p3 = dir / "T3.TSM";
	Write_File(p0, Encode_Tsm4(t0_tsm2, o0));
	Write_File(p1, Encode_Tsm4(t1_tsm2, o1));
	Write_File(p2, Encode_Tsm4(t2_tsm2, o2));
	Write_File(p3, Encode_Tsm4(t3_tsm2, o3));

	// 1. Full Read_Tsm_File roundtrip (depth 0, 1, 2) + depth 3 rejection.
	std::vector<uint8_t> got;
	Check(TsmFile::Read_Tsm_File(p0.string().c_str(), got) && got == t0_tsm2, "TSM4 standalone Read_Tsm_File bit-exact");
	Check(TsmFile::Read_Tsm_File(p1.string().c_str(), got) && got == t1_tsm2, "TSM4 1-hop Read_Tsm_File bit-exact");
	TsmFile::Clear_Tsm_Prefix_Cache();
	Check(TsmFile::Read_Tsm_File(p2.string().c_str(), got) && got == t2_tsm2, "TSM4 2-hop Read_Tsm_File bit-exact (cold cache)");
	Check(TsmFile::Prefix_Cache_Bytes() > 0u
		&& size_t(MemStats::Ram[MemStats::MODEL_CACHE].load(std::memory_order_relaxed)) == TsmFile::Prefix_Cache_Bytes(),
		"TSM4 tier refPrefix cache mirrors to MemStats::MODEL_CACHE");
	Check(!TsmFile::Read_Tsm_File(p3.string().c_str(), got), "TSM4 rejects depth > 2 tier ref chain (warm cache)");
	TsmFile::Clear_Tsm_Prefix_Cache();
	Check(!TsmFile::Read_Tsm_File(p3.string().c_str(), got), "TSM4 rejects depth > 2 tier ref chain (cold cache)");

	// 2. Seekable Read_Tsm4_Tier + optional EOF Read_Tsm4_Wreck.
	std::vector<uint8_t> tier_got;
	Tsm4TierLayout tl_got;
	Check(TsmFile::Read_Tsm4_Tier(p2.string().c_str(), 0u, tier_got, &tl_got) && tier_got == tiers2[0],
		"Read_Tsm4_Tier(0=512px) 2-hop bit-exact");
	Check(TsmFile::Read_Tsm4_Tier(p2.string().c_str(), 1u, tier_got, &tl_got) && tier_got == tiers2[1],
		"Read_Tsm4_Tier(1=1024px) 2-hop bit-exact");
	Check(TsmFile::Read_Tsm4_Tier(p2.string().c_str(), 2u, tier_got, &tl_got) && tier_got.empty(),
		"Read_Tsm4_Tier(2=2048px) returns empty cleanly on 1024px texture");

	Tsm4WreckBlob wreck_got;
	Check(TsmFile::Read_Tsm4_Wreck(p0.string().c_str(), wreck_got)
		&& wreck_got.Pieces.size() == 1u && wreck_got.Verts.size() == 3u && wreck_got.Indices == wreck.Indices,
		"Read_Tsm4_Wreck decodes EOF pre-cut wreck chunk bit-exact");
	Check(!TsmFile::Read_Tsm4_Wreck(p1.string().c_str(), wreck_got),
		"Read_Tsm4_Wreck returns false when TSM4 has no CompWreck");

	// 3. Pre-decompress MapTailHash & MapFullHash deduplication check.
	TsmFile::Tsm4PrefixData pfx0, pfx1;
	std::vector<uint8_t> legacy;
	bool is4_0 = false, is4_1 = false;
	Check(TsmFile::Read_Tsm_Fast_Or_Full(p0.string().c_str(), pfx0, legacy, is4_0) && is4_0 && pfx0.HasMeta,
		"Read_Tsm_Fast_Or_Full opens T0 as TSM4 with CompMeta");
	Check(TsmFile::Read_Tsm_Fast_Or_Full(p1.string().c_str(), pfx1, legacy, is4_1) && is4_1 && pfx1.HasMeta,
		"Read_Tsm_Fast_Or_Full opens T1 as TSM4 with CompMeta");
	// T1 only flipped a byte in Night tail; Albedo/Mask/Detail MapFullHash and MapTailHash match identically!
	Check(pfx0.Desc.MapFullHash[0][0] == pfx1.Desc.MapFullHash[0][0]
		&& pfx0.Desc.MapFullHash[0][1] == pfx1.Desc.MapFullHash[0][1],
		"identical Albedo maps share MapFullHash for pre-decompress dedup");
	Check(pfx0.Desc.MapFullHash[3][0] != pfx1.Desc.MapFullHash[3][0]
		|| pfx0.Desc.MapFullHash[3][1] != pfx1.Desc.MapFullHash[3][1],
		"1-byte flip in Night map changes MapFullHash");
	GpuMeshPictures::Store pic_store;
	GpuMeshPictures::Key const k0{ { pfx0.Desc.MapFullHash[0][0], pfx0.Desc.MapFullHash[0][1] }, 1024, 1024, int(TEXFMT_BC7) };
	GpuMeshPictures::Key const k1{ { pfx1.Desc.MapFullHash[0][0], pfx1.Desc.MapFullHash[0][1] }, 1024, 1024, int(TEXFMT_BC7) };
	pic_store.Add(k0, 42, 65536u);
	Check(pic_store.Take(k1) == 42, "TSM4 header MapFullHash deduplicates directly in GpuMeshPictures::Store");

	// 4. Standalone <=256px prefix load with ZERO parent-open cascade: DELETE T0.TSM, open T1.TSM!
	TsmFile::Clear_Tsm_Prefix_Cache();
	fs::remove(p0, ec);
	TsmFile::Tsm4PrefixData orphan_pfx;
	bool orphan_is4 = false;
	Check(TsmFile::Read_Tsm_Fast_Or_Full(p1.string().c_str(), orphan_pfx, legacy, orphan_is4) && orphan_is4 && orphan_pfx.HasMeta,
		"TSM4 Read_Tsm_Fast_Or_Full succeeds even when parent RefName file is deleted (zero parent cascade!)");
	Check(!TsmFile::Read_Tsm4_Tier(p1.string().c_str(), 0u, tier_got),
		"Read_Tsm4_Tier fails cleanly when parent RefName file is missing");

	// 5. Reject bad RefTierHash, cycles, path traversal, and truncated TSM4.
	Write_File(p0, Encode_Tsm4(t0_tsm2, o0));	// Restore T0.TSM
	Tsm4EncodeOpts bad_hash = o1;
	bad_hash.UseOverrideTierHash[0] = true;
	bad_hash.OverrideTierHash[0] = ZstdFile::Hash_Fnv1a64(tiers0[0].data(), tiers0[0].size()) ^ 1ull;
	fs::path const p_bh = dir / "BADHASH4.TSM";
	Write_File(p_bh, Encode_Tsm4(t1_tsm2, bad_hash));
	Check(!TsmFile::Read_Tsm4_Tier(p_bh.string().c_str(), 0u, tier_got), "TSM4 rejects mismatched RefTierHash");

	Tsm4EncodeOpts cyc_a, cyc_b;
	cyc_a.TierRefName[0] = "CYC4_B.TSM"; cyc_a.TierRefBytes[0] = &tiers0[0];
	cyc_b.TierRefName[0] = "CYC4_A.TSM"; cyc_b.TierRefBytes[0] = &tiers0[0];
	fs::path const p_ca = dir / "CYC4_A.TSM";
	fs::path const p_cb = dir / "CYC4_B.TSM";
	Write_File(p_ca, Encode_Tsm4(t0_tsm2, cyc_a));
	Write_File(p_cb, Encode_Tsm4(t0_tsm2, cyc_b));
	TsmFile::Clear_Tsm_Prefix_Cache();
	Check(!TsmFile::Read_Tsm4_Tier(p_ca.string().c_str(), 0u, tier_got), "TSM4 rejects cyclic tier ref");

	std::vector<uint8_t> raw_t1 = Encode_Tsm4(t1_tsm2, o1);
	for (char const * bad_ref : { "../T0.TSM", "sub/T0.TSM", "C:T0.TSM", "a..b.tsm", "." }) {
		std::vector<uint8_t> mut = raw_t1;
		Tsm4Desc d;
		std::memcpy(&d, mut.data() + HEADER_BYTES, sizeof(d));
		std::memset(d.Tiers[0].RefName, 0, sizeof(d.Tiers[0].RefName));
		std::strncpy(d.Tiers[0].RefName, bad_ref, sizeof(d.Tiers[0].RefName) - 1u);
		std::memcpy(mut.data() + HEADER_BYTES, &d, sizeof(d));
		Layout vlay;
		Tsm4Desc vd;
		Tsm4TierLayout vtl;
		Check(!Parse_Tsm4_Header(mut.data(), mut.size(), mut.size(), vlay, vd, vtl), "TSM4 rejects path-traversal RefName");
	}
	Check(!Parse_Tsm4_Header(raw_t1.data(), raw_t1.size() - 1u, raw_t1.size() - 1u, pfx0.FullLayout, pfx0.Desc, pfx0.TierLayout),
		"TSM4 rejects truncated file");

	// 6. Seamless TSM1 / TSM2 / TSM3 / TSM4 coexistence.
	std::vector<uint8_t> const v1 = Make_Synthetic_Tsm1(8, 8);
	std::vector<uint8_t> const v2 = Make_Synthetic_Tsm2(512, 512, FLAG_PREMIPPED | (uint32_t(TEXFMT_BC7) << TEXFMT_SHIFT), 7);
	std::vector<uint8_t> const v3 = Encode_Tsm3_From_Tsm2(v2);
	std::vector<uint8_t> const v4 = Encode_Tsm4(v2, Tsm4EncodeOpts{ &meta });
	fs::path const pv1 = dir / "COEX_V1.TSM";
	fs::path const pv2 = dir / "COEX_V2.TSM";
	fs::path const pv3 = dir / "COEX_V3.TSM";
	fs::path const pv4 = dir / "COEX_V4.TSM";
	Write_File(pv1, v1);
	Write_File(pv2, v2);
	Write_File(pv3, v3);
	Write_File(pv4, v4);

	bool is4 = false;
	TsmFile::Tsm4PrefixData cpfx;
	std::vector<uint8_t> cleg;
	Check(TsmFile::Read_Tsm_Fast_Or_Full(pv1.string().c_str(), cpfx, cleg, is4) && !is4 && cleg == v1, "TSM1 seamless coexistence");
	Check(TsmFile::Read_Tsm_Fast_Or_Full(pv2.string().c_str(), cpfx, cleg, is4) && !is4 && cleg == v2, "TSM2 seamless coexistence");
	Check(TsmFile::Read_Tsm_Fast_Or_Full(pv3.string().c_str(), cpfx, cleg, is4) && !is4 && cleg == v2, "TSM3 seamless coexistence");
	Check(TsmFile::Read_Tsm_Fast_Or_Full(pv4.string().c_str(), cpfx, cleg, is4) && is4 && cpfx.HasMeta, "TSM4 seamless coexistence");
	Check(TsmFile::Read_Tsm_File(pv4.string().c_str(), cleg) && cleg == v2, "TSM4 Read_Tsm_File matches TSM2/TSM3 byte-exact");

	Layout glay;
	std::vector<uint8_t> g1, g2, g3, g4;
	Check(TsmFile::Read_Tsm_Geometry_Prefix(pv1.string().c_str(), g1, glay) && g1.size() == Geometry_Prefix_Bytes(glay), "TSM1 geom prefix");
	Check(TsmFile::Read_Tsm_Geometry_Prefix(pv2.string().c_str(), g2, glay) && g2.size() == Geometry_Prefix_Bytes(glay), "TSM2 geom prefix");
	Check(TsmFile::Read_Tsm_Geometry_Prefix(pv3.string().c_str(), g3, glay) && g3 == g2, "TSM3 geom prefix matches TSM2");
	Check(TsmFile::Read_Tsm_Geometry_Prefix(pv4.string().c_str(), g4, glay) && g4 == g2, "TSM4 geom prefix matches TSM2");

	TsmFile::Clear_Tsm_Prefix_Cache();
	fs::remove_all(dir, ec);
}

}	// namespace

int main(void)
{
	Test_Split_And_Reassemble();
	Test_CompMeta_And_GpuMeshMeta();
	Test_Standalone_Prefix_Tier_Streaming_And_Safety();
	if (g_fails != 0) {
		std::fprintf(stderr, "%d tsm4 test(s) failed\n", g_fails);
		return 1;
	}
	std::printf("tsm4 tests passed\n");
	return 0;
}
