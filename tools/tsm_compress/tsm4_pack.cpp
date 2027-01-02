/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Lossless TSM2/TSM3 -> TSM4 split-container cooker (zero Blender / BC7 re-encode).
//
// Features:
//   - Bakes offline CompMeta (GpuMeshBacks culling, coplanar SAT tiers, 26-dir shadow/front
//     parts, bounds, 24x24 repair-arm SurfaceGrid, 8x/4x TexelDensity) using the exact same
//     code paths as gpumesh.cpp so runtime skips ~80-90 ms of CPU prep.
//   - Splits textures losslessly into a standalone <=256px CompMipTail (zero RefName parent-open
//     cascade on first sight!) plus seekable 512 / 1024 / 2048 high-mip streaming chunks with
//     optional per-tier refPrefix Zstd delta compression (acyclic DAG, max depth <= 2).
//   - Writes 128-bit MapTailHash / MapFullHash in the header for pre-decompress texture dedup.
//   - Optional --bake-wreck appends pre-cut building wreck geometry at EOF (CompWreck).
//   - Mandatory full round-trip verification (Read_Tsm_File, Read_Tsm_Geometry_Prefix,
//     Read_Tsm_Fast_Or_Full + Read_Tsm4_Tier + Reassemble_Tsm4_To_Tsm2) on every output file.
//
// Usage:
//   tsm4_pack --pack-file <in.tsm> <out.tsm> [--kind auto|building|bridge|vehicle|infantry|tiberium|tree|animal]
//             [--bake-wreck] [--level N]
//   tsm4_pack --pack-dir <in_dir> [--out-dir <out_dir>] [--kind auto|...] [--ref-prefix]
//             [--bake-wreck] [--level N] [--threads N]
//   tsm4_pack --verify <file_or_dir> [--threads N]

#include "aa3d.h"
#include "meshbacks.h"
#include "meshformat.h"
#include "meshpose.h"
#include "meshvehicle.h"
#include "meshwreck.h"
#include "tsmfile.h"
#include "zstdfile.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

enum class AssetKind
{
	Auto,
	Building,
	Bridge,
	Vehicle,
	Infantry,
	Tiberium,
	Tree,
	Animal
};

struct CookerGpuVertex
{
	float Pos[3] = {};
	float Normal[3] = {};
	float UvNode[3] = {};
	float Way[4] = {};
};
static_assert(sizeof(CookerGpuVertex) == sizeof(GpuMeshFormat::Tsm4WreckVert), "CookerGpuVertex layout mismatch");

std::string To_Upper(std::string s)
{
	for (char & c : s) {
		c = char(std::toupper(static_cast<unsigned char>(c)));
	}
	return s;
}

AssetKind Parse_Kind(std::string const & s)
{
	std::string const u = To_Upper(s);
	if (u == "BUILDING" || u == "BUILDINGS") return AssetKind::Building;
	if (u == "BRIDGE" || u == "BRIDGES") return AssetKind::Bridge;
	if (u == "VEHICLE" || u == "VEHICLES") return AssetKind::Vehicle;
	if (u == "INFANTRY") return AssetKind::Infantry;
	if (u == "TIBERIUM") return AssetKind::Tiberium;
	if (u == "TREE" || u == "TERRAIN" || u == "FOLIAGE") return AssetKind::Tree;
	if (u == "ANIMAL" || u == "ANIMALS") return AssetKind::Animal;
	return AssetKind::Auto;
}

AssetKind Detect_Kind(fs::path const & p, AssetKind hint, uint32_t node_count, int const * parents, std::string const * names)
{
	if (hint != AssetKind::Auto) {
		return hint;
	}
	std::string const parent_dir = To_Upper(p.parent_path().filename().string());
	if (parent_dir == "BUILDINGS") return AssetKind::Building;
	if (parent_dir == "BRIDGES") return AssetKind::Bridge;
	if (parent_dir == "TERRAIN") return AssetKind::Tree;
	if (parent_dir == "ANIMALS") return AssetKind::Animal;
	if (parent_dir == "INFANTRY") return AssetKind::Infantry;
	if (parent_dir == "TIBERIUM") return AssetKind::Tiberium;
	if (parent_dir == "VEHICLES") return AssetKind::Vehicle;
	auto const name_of = [names](int n) { return names[n].c_str(); };
	GpuMeshPose::RigKind const rig = GpuMeshPose::Find_Rig(int(node_count), parents, name_of);
	if (rig == GpuMeshPose::RIG_INFANTRY) return AssetKind::Infantry;
	if (rig == GpuMeshPose::RIG_TIBERIUM) return AssetKind::Tiberium;
	if (rig != GpuMeshPose::RIG_NONE) return AssetKind::Vehicle;
	return AssetKind::Building;
}

bool Write_Atomic(fs::path const & p, std::vector<uint8_t> const & data)
{
	std::error_code ec;
	if (p.has_parent_path()) {
		fs::create_directories(p.parent_path(), ec);
	}
	fs::path tmp = p;
	tmp += ".tsm4.tmp";
	{
		std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
		if (!out) return false;
		out.write(reinterpret_cast<char const *>(data.data()), std::streamsize(data.size()));
		if (!out.good()) return false;
	}
	ec.clear();
	fs::remove(p, ec);
	ec.clear();
	fs::rename(tmp, p, ec);
	if (ec) {
		fs::remove(tmp, ec);
		return false;
	}
	return true;
}

void Apply_Coplanar_Tiers_Cooker(std::vector<CookerGpuVertex> & verts, std::vector<uint32_t> & indices, std::vector<uint8_t> const & tier)
{
	size_t const tri_count = indices.size() / 3u;
	if (tier.size() != tri_count || tri_count == 0u) {
		return;
	}
	std::vector<int8_t> vert_tier(verts.size(), -1);
	std::unordered_map<uint64_t, uint32_t> split_cache;
	for (size_t t = 0; t < tri_count; ++t) {
		uint8_t const tt = tier[t];
		float const bias = float(tt) * GpuMeshMeta::COPLANAR_BIAS_STEP;
		for (size_t c = 0; c < 3u; ++c) {
			uint32_t const vi = indices[t * 3u + c];
			if (vert_tier[vi] == -1) {
				vert_tier[vi] = int8_t(tt);
				verts[vi].Way[3] = std::floor(verts[vi].Way[3]) + bias;
			} else if (vert_tier[vi] != int8_t(tt)) {
				uint64_t const sk = (uint64_t(vi) << 8) | uint64_t(tt);
				auto const it = split_cache.find(sk);
				if (it != split_cache.end()) {
					indices[t * 3u + c] = it->second;
				} else {
					CookerGpuVertex dup = verts[vi];
					dup.Way[3] = std::floor(dup.Way[3]) + bias;
					uint32_t const nv = uint32_t(verts.size());
					verts.push_back(dup);
					split_cache.emplace(sk, nv);
					indices[t * 3u + c] = nv;
				}
			}
		}
	}
}

bool Bake_Meta_And_Optional_Wreck(std::vector<uint8_t> const & tsm2, GpuMeshFormat::Layout const & lay,
	fs::path const & src_path, AssetKind kind_hint, bool bake_wreck,
	GpuMeshFormat::Tsm4Meta & out_meta, bool & out_has_wreck, GpuMeshFormat::Tsm4WreckBlob & out_wreck)
{
	out_meta = GpuMeshFormat::Tsm4Meta();
	out_has_wreck = false;
	out_wreck = GpuMeshFormat::Tsm4WreckBlob();

	uint32_t const node_count = lay.Hdr.NodeCount;
	int parents[GpuMeshFormat::MAX_NODES] = {};
	float pivots[GpuMeshFormat::MAX_NODES][3] = {};
	float rest_pos[GpuMeshFormat::MAX_NODES][3] = {};
	std::string names[GpuMeshFormat::MAX_NODES];
	char const * name_ptrs[GpuMeshFormat::MAX_NODES] = {};
	for (uint32_t i = 0; i < node_count; ++i) {
		GpuMeshFormat::NodeDesc nd;
		std::memcpy(&nd, tsm2.data() + lay.NodesOffset + size_t(i) * GpuMeshFormat::NODE_BYTES, sizeof(nd));
		parents[i] = nd.Parent;
		pivots[i][0] = nd.Pivot[0];
		pivots[i][1] = nd.Pivot[1];
		pivots[i][2] = nd.Pivot[2];
		names[i].assign(nd.Name, std::find(nd.Name, nd.Name + sizeof(nd.Name), '\0'));
		name_ptrs[i] = names[i].c_str();
	}
	for (uint32_t n = 0; n < node_count; ++n) {
		for (int c = 0; c < 3; ++c) {
			rest_pos[n][c] = pivots[n][c] + ((parents[n] >= 0) ? rest_pos[parents[n]][c] : 0.0f);
		}
	}

	AssetKind const kind = Detect_Kind(src_path, kind_hint, node_count, parents, names);
	bool const is_building = (kind == AssetKind::Building || kind == AssetKind::Bridge);
	bool const is_bridge = (kind == AssetKind::Bridge);
	bool const is_tree = (kind == AssetKind::Tree);
	bool const is_animal = (kind == AssetKind::Animal);
	bool const is_skinned = (lay.SkinOffset != 0u);
	auto const name_of = [&names](int n) { return names[n].c_str(); };

	GpuMeshPose::RigKind rig = GpuMeshPose::RIG_BUILDING;
	if (!is_building && !is_tree && !is_animal) {
		rig = GpuMeshPose::Find_Rig(int(node_count), parents, name_of);
	}

	std::vector<GpuMeshFormat::Vertex> verts(lay.Hdr.VertexCount);
	std::memcpy(verts.data(), tsm2.data() + lay.VertsOffset, verts.size() * sizeof(GpuMeshFormat::Vertex));
	std::vector<uint32_t> indices(lay.Hdr.IndexCount);
	std::memcpy(indices.data(), tsm2.data() + lay.IndicesOffset, indices.size() * sizeof(uint32_t));
	std::vector<uint8_t> lights(verts.size(), 0u);
	for (size_t i = 0; i < verts.size(); ++i) {
		lights[i] = uint8_t(verts[i].NodeIdx / GpuMeshFormat::NODE_LIGHT);
		verts[i].NodeIdx %= GpuMeshFormat::NODE_LIGHT;
		if (is_skinned) {
			GpuMeshFormat::SkinWeights sw;
			std::memcpy(&sw, tsm2.data() + lay.SkinOffset + i * GpuMeshFormat::SKIN_BYTES, sizeof(sw));
			int best = 0;
			for (int k = 1; k < 4; ++k) {
				if (sw.Weights[k] > sw.Weights[best]) best = k;
			}
			verts[i].NodeIdx = uint32_t(sw.Bones[best]);
		}
	}

	out_meta.BakedNodeCount = node_count;
	float blo[3] = { 1.0e9f, 1.0e9f, 1.0e9f };
	float bhi[3] = { -1.0e9f, -1.0e9f, -1.0e9f };
	for (GpuMeshFormat::Vertex const & v : verts) {
		for (int c = 0; c < 3; ++c) {
			float const wp = (is_skinned ? 0.0f : rest_pos[v.NodeIdx][c]) + v.Pos[c];
			blo[c] = std::min(blo[c], wp);
			bhi[c] = std::max(bhi[c], wp);
		}
	}
	if (blo[0] <= bhi[0]) {
		std::copy(blo, blo + 3, out_meta.BoundsLo);
		std::copy(bhi, bhi + 3, out_meta.BoundsHi);
		out_meta.MetaFlags |= GpuMeshFormat::META_FLAG_HAS_BOUNDS;
	}

	// Texel density (both 8x and 4x presets).
	if ((lay.Hdr.Flags & GpuMeshFormat::FLAG_NO_TEX) == 0u && lay.Hdr.TexW > 0u && lay.Hdr.TexH > 0u) {
		float const bias8 = AA3D::Combine_Mesh_Mip_Bias(0.0f, AA3D::AnisoMode::X16);
		float const bias4 = AA3D::Combine_Mesh_Mip_Bias(-0.5f, AA3D::AnisoMode::X16);
		GpuMeshFormat::TexelDensity const d8 = GpuMeshFormat::Measure_Texel_Density(
			verts.data(), verts.size(), indices.data(), indices.size(),
			is_skinned ? nullptr : rest_pos, node_count,
			int(lay.Hdr.TexW), int(lay.Hdr.TexH), 8.0f, bias8, 16.0f, true, false);
		GpuMeshFormat::TexelDensity const d4 = GpuMeshFormat::Measure_Texel_Density(
			verts.data(), verts.size(), indices.data(), indices.size(),
			is_skinned ? nullptr : rest_pos, node_count,
			int(lay.Hdr.TexW), int(lay.Hdr.TexH), 4.0f, bias4, 16.0f, true, false);
		out_meta.MinRho1x = d8.MinTexels * 8.0f;
		out_meta.MedianRho1x = d8.MedianTexels * 8.0f;
		out_meta.P95DetailRho1x = d8.P95DetailTexels * 8.0f;
		out_meta.P95Rho1x = d8.P95Texels * 8.0f;
		out_meta.SkipLevels8x = uint8_t(std::clamp(d8.SkipLevels, 0, 15));
		out_meta.SkipLevels4x = uint8_t(std::clamp(d4.SkipLevels, 0, 15));
		out_meta.MetaFlags |= GpuMeshFormat::META_FLAG_HAS_TEXEL_DENSITY;
	}

	// Shadow parts, FrontParts, ShadowTop, Reach (skipped for animals whose .TSC defines bounds/parts).
	if (!is_animal) {
		auto const is_flash = [rig](int n) { return GpuMeshPose::Is_Flash_Node(rig, n); };
		bool const is_walker = GpuMeshPose::Is_Walker(rig);
		GpuMeshMeta::Compute_Shadow_Parts(node_count, parents, pivots, verts.data(), verts.size(),
			indices.data(), indices.size(), rig == GpuMeshPose::RIG_BUILDING, is_walker, is_flash, true, out_meta.ShadowParts);
		if (rig == GpuMeshPose::RIG_BUILDING) {
			GpuMeshMeta::Compute_Shadow_Parts(node_count, parents, pivots, verts.data(), verts.size(),
				indices.data(), indices.size(), true, false, is_flash, false, out_meta.FrontParts);
		}
		if (rig == GpuMeshPose::RIG_TITAN) {
			float height = 0.0f;
			for (int n = int(GpuMeshPose::TN_TURRET); n >= 0 && n < int(node_count); n = parents[n]) {
				height += pivots[n][2];
			}
			out_meta.ShadowTop = std::max(height, 0.0f) * (30.0f / 17.6f);
		} else {
			float base_z[GpuMeshFormat::MAX_NODES] = {};
			if (!is_skinned) {
				for (uint32_t n = 0; n < node_count; ++n) {
					base_z[n] = pivots[n][2] + ((parents[n] >= 0) ? base_z[parents[n]] : 0.0f);
				}
			}
			std::vector<std::pair<float, float>> faces;
			faces.reserve(indices.size() / 3u);
			float total = 0.0f;
			for (size_t t = 0; t + 2 < indices.size(); t += 3) {
				GpuMeshFormat::Vertex const & a = verts[indices[t]];
				GpuMeshFormat::Vertex const & b = verts[indices[t + 1]];
				GpuMeshFormat::Vertex const & c = verts[indices[t + 2]];
				if (is_flash(int(a.NodeIdx))) continue;
				float const u[3] = { b.Pos[0] - a.Pos[0], b.Pos[1] - a.Pos[1], b.Pos[2] - a.Pos[2] };
				float const v[3] = { c.Pos[0] - a.Pos[0], c.Pos[1] - a.Pos[1], c.Pos[2] - a.Pos[2] };
				float const x = u[1] * v[2] - u[2] * v[1];
				float const y = u[2] * v[0] - u[0] * v[2];
				float const z = u[0] * v[1] - u[1] * v[0];
				faces.emplace_back(base_z[a.NodeIdx] + (a.Pos[2] + b.Pos[2] + c.Pos[2]) / 3.0f, 0.5f * std::sqrt(x * x + y * y + z * z));
				total += faces.back().second;
			}
			std::sort(faces.begin(), faces.end());
			float sum = 0.0f;
			for (auto const & face : faces) {
				out_meta.ShadowTop = std::max(face.first, 0.0f);
				sum += face.second;
				if (sum >= GpuMeshMeta::SHADOW_TOP_AREA * total) break;
			}
		}
		auto const len3 = [](float const v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); };
		float reach = 0.0f;
		if (is_skinned) {
			for (GpuMeshFormat::Vertex const & v : verts) reach = std::max(reach, len3(v.Pos));
		} else {
			float chain[GpuMeshFormat::MAX_NODES] = {};
			for (uint32_t n = 0; n < node_count; ++n) {
				chain[n] = len3(pivots[n]) + ((parents[n] >= 0) ? chain[parents[n]] : 0.0f);
			}
			for (GpuMeshFormat::Vertex const & v : verts) {
				reach = std::max(reach, chain[v.NodeIdx] + len3(v.Pos));
			}
		}
		out_meta.Reach = reach + GpuMeshMeta::REACH_SPARE;
		out_meta.MetaFlags |= GpuMeshFormat::META_FLAG_HAS_SHADOW_PARTS;
		if (rig == GpuMeshPose::RIG_BUILDING) {
			out_meta.MetaFlags |= GpuMeshFormat::META_FLAG_HAS_FRONT_PARTS;
		}
	}

	// Repair-arm surface grid (vehicles / walkers / infantry).
	if (!is_building && !is_tree && !is_animal && rig != GpuMeshPose::RIG_BUILDING && rig != GpuMeshPose::RIG_TIBERIUM) {
		auto const is_solid_node = [&](uint32_t n) -> bool {
			if (n >= node_count) return false;
			char const * const nm = names[n].c_str();
			if (GpuMeshPose::Name_Starts(nm, "flash")) return false;
			if (rig == GpuMeshPose::RIG_VEHICLE) {
				GpuMeshPose::NodeRole const r = GpuMeshPose::Node_Role(nm);
				if (r == GpuMeshPose::ROLE_BARREL || r == GpuMeshPose::ROLE_FLASH) return false;
			} else if (rig == GpuMeshPose::RIG_TITAN && int(n) == GpuMeshPose::TN_BARREL) {
				return false;
			} else if (rig == GpuMeshPose::RIG_JUGGERNAUT
				&& (int(n) == GpuMeshPose::JN_BARREL_L || int(n) == GpuMeshPose::JN_BARREL_M || int(n) == GpuMeshPose::JN_BARREL_R)) {
				return false;
			} else if (rig == GpuMeshPose::RIG_WOLVERINE
				&& (int(n) == GpuMeshPose::WN_BARRELS_L || int(n) == GpuMeshPose::WN_BARRELS_R
					|| int(n) == GpuMeshPose::WN_FLASH_L || int(n) == GpuMeshPose::WN_FLASH_R)) {
				return false;
			} else if (rig == GpuMeshPose::RIG_MAMMOTH
				&& (int(n) == GpuMeshPose::MN_RAIL_L || int(n) == GpuMeshPose::MN_RAIL_R)) {
				return false;
			}
			return true;
		};
		GpuMeshMeta::Compute_Surface_Grid(node_count, rest_pos, is_skinned,
			verts.data(), verts.size(), indices.data(), indices.size(),
			is_solid_node, out_meta.SurfaceValid, out_meta.SurfaceLo, out_meta.SurfaceHi, out_meta.SurfaceZ);
		out_meta.MetaFlags |= GpuMeshFormat::META_FLAG_HAS_SURFACE_GRID;
	}

	// Building backface culling + coplanar SAT tiers.
	if (is_building) {
		bool const cull = GpuMeshMeta::Should_Cull_Building_Mesh(node_count, name_ptrs, rest_pos, nullptr,
			verts.data(), verts.size(), indices.data(), indices.size());
		out_meta.MetaFlags |= GpuMeshFormat::META_FLAG_HAS_CULL_BACKFACES;
		if (cull) {
			out_meta.MetaFlags |= GpuMeshFormat::META_FLAG_CULL_BACKFACES;
		}
		GpuMeshMeta::Compute_Coplanar_Tiers(verts.data(), verts.size(), indices.data(), indices.size(),
			cull, nullptr, out_meta.CoplanarTriTier);
		out_meta.MetaFlags |= GpuMeshFormat::META_FLAG_HAS_COPLANAR;

		// Optional pre-cut EOF wreck chunk for non-bridge, non-rubble standing buildings without .TSB sidecars.
		std::string const upper_stem = To_Upper(src_path.stem().string());
		fs::path tsb_path = src_path;
		tsb_path.replace_extension(".TSB");
		std::error_code ec;
		bool const has_tsb = fs::exists(tsb_path, ec);
		bool const eligible_wreck = bake_wreck && !is_bridge && !has_tsb
			&& !upper_stem.ends_with("_R")
			&& upper_stem.find("WALL_D") == std::string::npos
			&& upper_stem.find("GASAND_D") == std::string::npos
			&& node_count <= uint32_t(GpuMeshWreck::PIECES_MAX);
		if (eligible_wreck) {
			std::vector<CookerGpuVertex> wverts(verts.size());
			for (size_t i = 0; i < verts.size(); ++i) {
				std::copy(verts[i].Pos, verts[i].Pos + 3, wverts[i].Pos);
				std::copy(verts[i].Normal, verts[i].Normal + 3, wverts[i].Normal);
				wverts[i].UvNode[0] = verts[i].Uv[0];
				wverts[i].UvNode[1] = verts[i].Uv[1];
				wverts[i].UvNode[2] = float(verts[i].NodeIdx);
				wverts[i].Way[3] = float(lights[i]);
			}
			std::vector<uint32_t> windices = indices;
			if (!out_meta.CoplanarTriTier.empty()) {
				Apply_Coplanar_Tiers_Cooker(wverts, windices, out_meta.CoplanarTriTier);
			}
			GpuMeshWreck::Pieces pieces;
			GpuMeshWreck::Cut(wverts, windices, rest_pos, pieces);
			if (pieces.Count > 0 && pieces.Count <= int(GpuMeshFormat::TSM4_SHADOW_PARTS_MAX)) {
				out_wreck.Pieces.resize(size_t(pieces.Count));
				for (int i = 0; i < pieces.Count; ++i) {
					out_wreck.Pieces[size_t(i)].Node = pieces.List[i].Node;
					out_wreck.Pieces[size_t(i)].Share = pieces.List[i].Share;
					std::copy(pieces.List[i].Centre, pieces.List[i].Centre + 3, out_wreck.Pieces[size_t(i)].Centre);
					std::memcpy(out_wreck.Pieces[size_t(i)].Points, pieces.List[i].Points, sizeof(pieces.List[i].Points));
				}
				out_wreck.Verts.resize(wverts.size());
				std::memcpy(out_wreck.Verts.data(), wverts.data(), wverts.size() * sizeof(CookerGpuVertex));
				out_wreck.Indices = std::move(windices);
				out_has_wreck = true;
			}
		}
	}
	return true;
}

struct TierRefInput
{
	std::string RefName;
	uint8_t const * Data = nullptr;
	size_t Size = 0u;
	uint64_t Hash = 0ull;
};

// Builds a complete TSM4 binary buffer from a validated uncompressed TSM2 buffer, cooked meta,
// optional per-tier refPrefix parents, and optional pre-cut wreck blob.
bool Build_Tsm4_Buffer(std::vector<uint8_t> const & tsm2, GpuMeshFormat::Layout const & lay,
	GpuMeshFormat::Tsm4Meta const & meta, bool has_meta,
	bool has_wreck, GpuMeshFormat::Tsm4WreckBlob const & wreck_blob,
	std::vector<TierRefInput> const (&tier_refs)[GpuMeshFormat::TSM4_TIER_COUNT],
	int level, std::vector<uint8_t> & out, int & out_tier_ref_count)
{
	out.clear();
	out_tier_ref_count = 0;
	GpuMeshFormat::Tsm4TierLayout tier_lay;
	std::vector<uint8_t> tail;
	std::vector<uint8_t> tiers[GpuMeshFormat::TSM4_TIER_COUNT];
	uint64_t tail_hashes[4][2] = {};
	uint64_t full_hashes[4][2] = {};
	if (!GpuMeshFormat::Split_Tsm2_To_Tsm4_Payloads(tsm2.data(), tsm2.size(), lay, tier_lay, tail, tiers, tail_hashes, full_hashes)) {
		return false;
	}

	std::vector<uint8_t> comp_meta;
	uint32_t uncomp_meta_bytes = 0u;
	if (has_meta) {
		std::vector<uint8_t> raw_meta;
		GpuMeshFormat::Serialize_Tsm4_Meta(meta, raw_meta);
		uncomp_meta_bytes = uint32_t(raw_meta.size());
		if (!ZstdFile::Compress(raw_meta.data(), raw_meta.size(), comp_meta, level)) {
			return false;
		}
	}

	size_t const geom_bytes = GpuMeshFormat::Geometry_Prefix_Bytes(lay) - GpuMeshFormat::HEADER_BYTES;
	std::vector<uint8_t> comp_geom;
	if (!ZstdFile::Compress(tsm2.data() + GpuMeshFormat::HEADER_BYTES, geom_bytes, comp_geom, level)) {
		return false;
	}

	std::vector<uint8_t> comp_tail;
	if (!tail.empty()) {
		// Always compress CompMipTail standalone (ZERO RefName parent-open cascade on first sight!).
		if (!ZstdFile::Compress(tail.data(), tail.size(), comp_tail, level)) {
			return false;
		}
	}

	std::vector<uint8_t> comp_tiers[GpuMeshFormat::TSM4_TIER_COUNT];
	std::string chosen_refs[GpuMeshFormat::TSM4_TIER_COUNT];
	uint64_t chosen_ref_hashes[GpuMeshFormat::TSM4_TIER_COUNT] = {};
	for (uint32_t t = 0u; t < GpuMeshFormat::TSM4_TIER_COUNT; ++t) {
		if (tiers[t].empty()) continue;
		if (!ZstdFile::Compress(tiers[t].data(), tiers[t].size(), comp_tiers[t], level)) {
			return false;
		}
		size_t const standalone_sz = comp_tiers[t].size();
		uint64_t const own_hash = ZstdFile::Hash_Fnv1a64(tiers[t].data(), tiers[t].size());
		std::vector<uint8_t> try_comp;
		for (TierRefInput const & cand : tier_refs[t]) {
			if (cand.RefName.empty() || cand.RefName.size() >= 32u || cand.Data == nullptr || cand.Size == 0u) continue;
			if (!ZstdFile::Compress_With_Prefix(tiers[t].data(), tiers[t].size(), cand.Data, cand.Size, try_comp, level)) continue;
			bool const exact = (cand.Hash == own_hash && cand.Size == tiers[t].size());
			size_t const min_gain = exact ? 4096u : 16384u;
			if (try_comp.size() < comp_tiers[t].size()
				&& try_comp.size() + min_gain <= standalone_sz
				&& (exact || try_comp.size() * 10u <= standalone_sz * 9u)) {
				comp_tiers[t].swap(try_comp);
				chosen_refs[t] = cand.RefName;
				chosen_ref_hashes[t] = cand.Hash;
			}
		}
		if (!chosen_refs[t].empty()) {
			++out_tier_ref_count;
		}
	}

	std::vector<uint8_t> comp_wreck;
	uint32_t uncomp_wreck_bytes = 0u;
	if (has_wreck) {
		std::vector<uint8_t> raw_wreck;
		GpuMeshFormat::Serialize_Tsm4_Wreck(wreck_blob, raw_wreck);
		uncomp_wreck_bytes = uint32_t(raw_wreck.size());
		if (!ZstdFile::Compress(raw_wreck.data(), raw_wreck.size(), comp_wreck, level)) {
			return false;
		}
	}

	GpuMeshFormat::Header hdr = lay.Hdr;
	hdr.Version = GpuMeshFormat::VERSION_4;

	GpuMeshFormat::Tsm4Desc desc{};
	desc.Flags4 = (has_meta ? GpuMeshFormat::TSM4_FLAG_HAS_META : 0u)
		| (has_wreck ? GpuMeshFormat::TSM4_FLAG_HAS_WRECK : 0u);
	desc.UncompMetaBytes = uncomp_meta_bytes;
	desc.CompMetaBytes = uint32_t(comp_meta.size());
	desc.UncompGeomBytes = uint32_t(geom_bytes);
	desc.CompGeomBytes = uint32_t(comp_geom.size());
	desc.UncompTailBytes = uint32_t(tail.size());
	desc.CompTailBytes = uint32_t(comp_tail.size());
	std::memcpy(desc.MapTailHash, tail_hashes, sizeof(desc.MapTailHash));
	std::memcpy(desc.MapFullHash, full_hashes, sizeof(desc.MapFullHash));

	uint64_t cursor = uint64_t(GpuMeshFormat::HEADER_BYTES) + uint64_t(GpuMeshFormat::TSM4_DESC_BYTES)
		+ uint64_t(comp_meta.size()) + uint64_t(comp_geom.size()) + uint64_t(comp_tail.size());
	for (uint32_t t = 0u; t < GpuMeshFormat::TSM4_TIER_COUNT; ++t) {
		if (!tiers[t].empty()) {
			desc.Tiers[t].FileOffset = cursor;
			desc.Tiers[t].CompBytes = uint32_t(comp_tiers[t].size());
			desc.Tiers[t].UncompBytes = uint32_t(tiers[t].size());
			if (!chosen_refs[t].empty()) {
				std::memcpy(desc.Tiers[t].RefName, chosen_refs[t].data(), chosen_refs[t].size());
				desc.Tiers[t].RefTierHash = chosen_ref_hashes[t];
			}
			cursor += uint64_t(comp_tiers[t].size());
		}
	}
	if (has_wreck) {
		desc.WreckFileOffset = cursor;
		desc.CompWreckBytes = uint32_t(comp_wreck.size());
		desc.UncompWreckBytes = uncomp_wreck_bytes;
		cursor += uint64_t(comp_wreck.size());
	}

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
	for (uint32_t t = 0u; t < GpuMeshFormat::TSM4_TIER_COUNT; ++t) {
		append(comp_tiers[t].data(), comp_tiers[t].size());
	}
	append(comp_wreck.data(), comp_wreck.size());

	// Sanity-check header parser before writing to disk.
	GpuMeshFormat::Layout vlay;
	GpuMeshFormat::Tsm4Desc vdesc;
	GpuMeshFormat::Tsm4TierLayout vtl;
	return GpuMeshFormat::Parse_Tsm4_Header(out.data(), out.size(), out.size(), vlay, vdesc, vtl);
}

// Mandatory bit-exact round-trip check on a written TSM4 file.
bool Verify_Tsm4_Roundtrip(fs::path const & path, std::vector<uint8_t> const * expected_tsm2, bool expect_wreck)
{
	std::string const path_s = path.string();
	std::vector<uint8_t> full;
	if (!TsmFile::Read_Tsm_File(path_s.c_str(), full)) {
		std::fprintf(stderr, "VERIFY FAIL Read_Tsm_File: %s\n", path_s.c_str());
		return false;
	}
	GpuMeshFormat::Layout lay;
	if (!GpuMeshFormat::Validate_And_Parse(full.data(), full.size(), lay)) {
		std::fprintf(stderr, "VERIFY FAIL Validate_And_Parse: %s\n", path_s.c_str());
		return false;
	}
	if (expected_tsm2 != nullptr && (full.size() != expected_tsm2->size() || std::memcmp(full.data(), expected_tsm2->data(), full.size()) != 0)) {
		std::fprintf(stderr, "VERIFY FAIL full byte mismatch: %s (got=%zu want=%zu)\n", path_s.c_str(), full.size(), expected_tsm2->size());
		return false;
	}
	std::vector<uint8_t> geom;
	GpuMeshFormat::Layout glay;
	size_t const geom_end = GpuMeshFormat::Geometry_Prefix_Bytes(lay);
	if (!TsmFile::Read_Tsm_Geometry_Prefix(path_s.c_str(), geom, glay)
		|| geom.size() != geom_end
		|| std::memcmp(geom.data(), full.data(), geom_end) != 0) {
		std::fprintf(stderr, "VERIFY FAIL geom prefix mismatch: %s\n", path_s.c_str());
		return false;
	}
	TsmFile::Tsm4PrefixData pfx;
	std::vector<uint8_t> legacy;
	bool is_tsm4 = false;
	if (!TsmFile::Read_Tsm_Fast_Or_Full(path_s.c_str(), pfx, legacy, is_tsm4) || !is_tsm4) {
		std::fprintf(stderr, "VERIFY FAIL Read_Tsm_Fast_Or_Full: %s\n", path_s.c_str());
		return false;
	}
	std::vector<uint8_t> tiers[GpuMeshFormat::TSM4_TIER_COUNT];
	for (uint32_t t = 0u; t < GpuMeshFormat::TSM4_TIER_COUNT; ++t) {
		if (pfx.TierLayout.TierTotalBytes[t] > 0u) {
			if (!TsmFile::Read_Tsm4_Tier(path_s.c_str(), t, tiers[t])) {
				std::fprintf(stderr, "VERIFY FAIL Read_Tsm4_Tier(%u): %s\n", t, path_s.c_str());
				return false;
			}
		}
	}
	std::vector<uint8_t> reassembled;
	if (!GpuMeshFormat::Reassemble_Tsm4_To_Tsm2(pfx.FullLayout, pfx.TierLayout,
		pfx.GeomPrefix.data(), pfx.GeomPrefix.size(),
		pfx.TailPayload.data(), pfx.TailPayload.size(), tiers, reassembled)
		|| reassembled.size() != full.size()
		|| std::memcmp(reassembled.data(), full.data(), full.size()) != 0) {
		std::fprintf(stderr, "VERIFY FAIL split+reassemble mismatch: %s\n", path_s.c_str());
		return false;
	}
	if (expect_wreck) {
		GpuMeshFormat::Tsm4WreckBlob wb;
		if (!TsmFile::Read_Tsm4_Wreck(path_s.c_str(), wb) || wb.Pieces.empty() || wb.Indices.empty()) {
			std::fprintf(stderr, "VERIFY FAIL Read_Tsm4_Wreck: %s\n", path_s.c_str());
			return false;
		}
	}
	return true;
}

// Ordered candidate reference stems in the same directory for per-tier refPrefix compression.
std::vector<std::string> Candidate_Refs(std::string const & stem)
{
	std::vector<std::string> cands;
	auto add = [&](std::string const & s) {
		if (!s.empty() && s != stem && std::find(cands.begin(), cands.end(), s) == cands.end()) {
			cands.push_back(s);
		}
	};
	auto ends_with = [](std::string const & s, char const * suf) {
		size_t const sl = std::strlen(suf);
		return s.size() > sl && s.compare(s.size() - sl, sl, suf) == 0;
	};
	for (char const * pfx : { "CASILO", "CAOSLO" }) {
		size_t const pl = std::strlen(pfx);
		if (stem.size() > pl && stem.compare(0, pl, pfx) == 0) {
			char const dir = stem[pl];
			if (dir == 'N' || dir == 'S' || dir == 'W') {
				add(std::string(pfx) + "E" + stem.substr(pl + 1));
			}
		}
	}
	for (char const * suf : { "_W75", "_W50", "_W25" }) {
		if (ends_with(stem, suf)) {
			std::string const base = stem.substr(0, stem.size() - std::strlen(suf));
			add(base + "_W100");
			for (char const * tag : { "_NOD", "_GDI", "_CNW", "_CN" }) {
				size_t const pos = base.find(tag);
				if (pos != std::string::npos && pos > 0) {
					add(base.substr(0, pos) + "_W100");
				}
			}
			add(base);
			add(base + "_I");
		}
	}
	for (char const * suf : { "_W100", "_H75", "_H50", "_H25", "_D", "_R", "_RUB", "_W" }) {
		if (ends_with(stem, suf)) {
			std::string const base = stem.substr(0, stem.size() - std::strlen(suf));
			add(base);
			add(base + "_I");
		}
	}
	for (char const * suf : { "_GT75", "_GT50", "_GT25" }) {
		if (ends_with(stem, suf)) add(stem.substr(0, stem.size() - std::strlen(suf)) + "_GT100");
	}
	for (char const * suf : { "_GT75_N", "_GT50_N", "_GT25_N" }) {
		if (ends_with(stem, suf)) {
			add(stem.substr(0, stem.size() - std::strlen(suf)) + "_GT100_N");
			add(stem.substr(0, stem.size() - std::strlen(suf)) + "_GT100");
		}
	}
	for (char const * suf : { "_GA75", "_GA50", "_GA25" }) {
		if (ends_with(stem, suf)) add(stem.substr(0, stem.size() - std::strlen(suf)) + "_GA100");
	}
	for (char const * suf : { "_GA75_N", "_GA50_N", "_GA25_N" }) {
		if (ends_with(stem, suf)) {
			add(stem.substr(0, stem.size() - std::strlen(suf)) + "_GA100_N");
			add(stem.substr(0, stem.size() - std::strlen(suf)) + "_GA100");
		}
	}
	if (ends_with(stem, "_N")) {
		add(stem.substr(0, stem.size() - 2));
	}
	for (char const * tag : { "_NOD", "_GDI", "_CNW", "_CN" }) {
		size_t const pos = stem.find(tag);
		if (pos != std::string::npos && pos > 0) {
			std::string stripped = stem.substr(0, pos) + stem.substr(pos + std::strlen(tag));
			add(stripped);
			add(stem.substr(0, pos));
		}
	}
	return cands;
}

int Cmd_Pack_File(fs::path const & in_path, fs::path const & out_path, AssetKind kind_hint, bool bake_wreck, int level)
{
	std::vector<uint8_t> tsm2;
	if (!TsmFile::Read_Tsm_File(in_path.string().c_str(), tsm2)) {
		std::fprintf(stderr, "FAIL read %s\n", in_path.string().c_str());
		return 2;
	}
	GpuMeshFormat::Layout lay;
	if (!GpuMeshFormat::Validate_And_Parse(tsm2.data(), tsm2.size(), lay) || lay.Hdr.Version != GpuMeshFormat::VERSION_2) {
		std::fprintf(stderr, "FAIL not a valid TSM2/3/4 mesh: %s\n", in_path.string().c_str());
		return 2;
	}
	GpuMeshFormat::Tsm4Meta meta;
	bool has_wreck = false;
	GpuMeshFormat::Tsm4WreckBlob wreck_blob;
	Bake_Meta_And_Optional_Wreck(tsm2, lay, in_path, kind_hint, bake_wreck, meta, has_wreck, wreck_blob);

	std::vector<TierRefInput> no_refs[GpuMeshFormat::TSM4_TIER_COUNT];
	std::vector<uint8_t> tsm4_buf;
	int ref_cnt = 0;
	if (!Build_Tsm4_Buffer(tsm2, lay, meta, true, has_wreck, wreck_blob, no_refs, level, tsm4_buf, ref_cnt)
		|| !Write_Atomic(out_path, tsm4_buf)) {
		std::fprintf(stderr, "FAIL build/write TSM4: %s\n", out_path.string().c_str());
		return 2;
	}
	TsmFile::Clear_Tsm_Prefix_Cache();
	if (!Verify_Tsm4_Roundtrip(out_path, &tsm2, has_wreck)) {
		return 2;
	}
	std::error_code ec;
	uint64_t const src_disk = fs::file_size(in_path, ec);
	std::printf("tsm4_pack %s -> %s | disk %.1f KiB -> %.1f KiB (uncomp %.1f KiB)%s\n",
		in_path.filename().string().c_str(), out_path.filename().string().c_str(),
		double(src_disk) / 1024.0, double(tsm4_buf.size()) / 1024.0, double(tsm2.size()) / 1024.0,
		has_wreck ? " [+wreck]" : "");
	return 0;
}

struct DirEntryInfo
{
	fs::path SrcPath;
	fs::path DstPath;
	std::string FileName;
	std::string UpperStem;
	size_t OrigDiskBytes = 0u;
	size_t UncompBytes = 0u;
	uint64_t UncompHash = 0ull;
	uint64_t TierHashes[GpuMeshFormat::TSM4_TIER_COUNT] = {};
	size_t TierSizes[GpuMeshFormat::TSM4_TIER_COUNT] = {};
	bool Valid = false;
	bool HasWreck = false;
};

int Cmd_Pack_Dir(fs::path const & in_dir, fs::path const & out_dir, AssetKind kind_hint,
	bool use_ref_prefix, bool bake_wreck, int level, int threads)
{
	std::vector<DirEntryInfo> infos;
	for (auto const & ent : fs::directory_iterator(in_dir)) {
		if (!ent.is_regular_file()) continue;
		if (To_Upper(ent.path().extension().string()) != ".TSM") continue;
		DirEntryInfo fi;
		fi.SrcPath = ent.path();
		fi.FileName = ent.path().filename().string();
		fi.DstPath = out_dir / fi.FileName;
		fi.UpperStem = To_Upper(ent.path().stem().string());
		fi.OrigDiskBytes = size_t(ent.file_size());
		infos.push_back(std::move(fi));
	}
	std::sort(infos.begin(), infos.end(), [](DirEntryInfo const & a, DirEntryInfo const & b) {
		return a.UpperStem < b.UpperStem;
	});
	if (infos.empty()) {
		std::printf("tsm4_pack %s: 0 .TSM files\n", in_dir.string().c_str());
		return 0;
	}
	std::error_code mk_ec;
	fs::create_directories(out_dir, mk_ec);

	// Pass 1: decode headers & per-tier hashes (parallel).
	std::atomic<size_t> scan_i{ 0 };
	auto scan_worker = [&]() {
		std::vector<uint8_t> tsm2;
		std::vector<uint8_t> tail;
		std::vector<uint8_t> tiers[GpuMeshFormat::TSM4_TIER_COUNT];
		uint64_t th[4][2], fh[4][2];
		for (;;) {
			size_t const i = scan_i.fetch_add(1);
			if (i >= infos.size()) break;
			if (!TsmFile::Read_Tsm_File(infos[i].SrcPath.string().c_str(), tsm2)) continue;
			GpuMeshFormat::Layout lay;
			if (!GpuMeshFormat::Validate_And_Parse(tsm2.data(), tsm2.size(), lay)
				|| lay.Hdr.Version != GpuMeshFormat::VERSION_2) {
				continue;
			}
			GpuMeshFormat::Tsm4TierLayout tl;
			if (!GpuMeshFormat::Split_Tsm2_To_Tsm4_Payloads(tsm2.data(), tsm2.size(), lay, tl, tail, tiers, th, fh)) {
				continue;
			}
			infos[i].Valid = true;
			infos[i].UncompBytes = tsm2.size();
			infos[i].UncompHash = ZstdFile::Hash_Fnv1a64(tsm2.data(), tsm2.size());
			for (uint32_t t = 0u; t < GpuMeshFormat::TSM4_TIER_COUNT; ++t) {
				infos[i].TierSizes[t] = tiers[t].size();
				if (!tiers[t].empty()) {
					infos[i].TierHashes[t] = ZstdFile::Hash_Fnv1a64(tiers[t].data(), tiers[t].size());
				}
			}
		}
	};
	{
		std::vector<std::thread> pool;
		for (int t = 0; t < threads; ++t) pool.emplace_back(scan_worker);
		for (auto & th : pool) th.join();
	}

	// Build stem & exact tier-hash maps for DAG depth planning (max depth <= 2, cycle-free).
	std::unordered_map<std::string, size_t> by_stem;
	std::unordered_map<uint64_t, size_t> by_tier_hash[GpuMeshFormat::TSM4_TIER_COUNT];
	for (size_t i = 0; i < infos.size(); ++i) {
		by_stem[infos[i].UpperStem] = i;
		if (!infos[i].Valid) continue;
		for (uint32_t t = 0u; t < GpuMeshFormat::TSM4_TIER_COUNT; ++t) {
			if (infos[i].TierSizes[t] > 0u) {
				by_tier_hash[t].emplace(infos[i].TierHashes[t], i);
			}
		}
	}

	std::vector<std::vector<size_t>> cand_indices(infos.size());
	std::vector<int> depth(infos.size(), 0);
	std::vector<std::vector<size_t>> allowed_cands(infos.size());
	if (use_ref_prefix) {
		for (size_t i = 0; i < infos.size(); ++i) {
			if (!infos[i].Valid) continue;
			auto add_idx = [&](size_t idx) {
				if (idx == i || !infos[idx].Valid || infos[idx].FileName.size() >= 32u) return;
				if (std::find(cand_indices[i].begin(), cand_indices[i].end(), idx) == cand_indices[i].end()) {
					cand_indices[i].push_back(idx);
				}
			};
			for (uint32_t t = 0u; t < GpuMeshFormat::TSM4_TIER_COUNT; ++t) {
				if (infos[i].TierSizes[t] == 0u) continue;
				auto hit = by_tier_hash[t].find(infos[i].TierHashes[t]);
				if (hit != by_tier_hash[t].end() && hit->second < i) add_idx(hit->second);
			}
			for (std::string const & rs : Candidate_Refs(infos[i].UpperStem)) {
				auto sit = by_stem.find(rs);
				if (sit != by_stem.end()) add_idx(sit->second);
			}
		}
		for (size_t i = 0; i < infos.size(); ++i) {
			depth[i] = cand_indices[i].empty() ? 0 : -1;
		}
		for (size_t i = 0; i < infos.size(); ++i) {
			if (depth[i] != -1) continue;
			for (size_t c : cand_indices[i]) {
				if (depth[c] == 0) allowed_cands[i].push_back(c);
			}
			if (!allowed_cands[i].empty()) depth[i] = 1;
		}
		for (size_t i = 0; i < infos.size(); ++i) {
			if (depth[i] != -1) continue;
			for (size_t c : cand_indices[i]) {
				if (depth[c] == 1) allowed_cands[i].push_back(c);
			}
			depth[i] = allowed_cands[i].empty() ? 0 : 2;
		}
	}

	// Pass 2: pack depth 2 -> depth 1 -> depth 0 in parallel.
	std::atomic<size_t> ok_cnt{ 0 }, skip_cnt{ 0 }, fail_cnt{ 0 }, tier_ref_cnt{ 0 }, wreck_cnt{ 0 };
	std::atomic<uint64_t> bytes_in{ 0 }, bytes_out{ 0 };
	std::mutex log_mtx;
	for (int pass_depth = 2; pass_depth >= 0; --pass_depth) {
		std::vector<size_t> batch;
		for (size_t i = 0; i < infos.size(); ++i) {
			if (infos[i].Valid && depth[i] == pass_depth) batch.push_back(i);
		}
		if (batch.empty()) continue;
		std::atomic<size_t> b_idx{ 0 };
		auto pack_worker = [&]() {
			std::vector<uint8_t> tsm2, out_buf;
			for (;;) {
				size_t const bi = b_idx.fetch_add(1);
				if (bi >= batch.size()) break;
				size_t const i = batch[bi];
				if (!TsmFile::Read_Tsm_File(infos[i].SrcPath.string().c_str(), tsm2)) {
					fail_cnt.fetch_add(1);
					continue;
				}
				GpuMeshFormat::Layout lay;
				if (!GpuMeshFormat::Validate_And_Parse(tsm2.data(), tsm2.size(), lay)) {
					fail_cnt.fetch_add(1);
					continue;
				}
				GpuMeshFormat::Tsm4Meta meta;
				bool has_wreck = false;
				GpuMeshFormat::Tsm4WreckBlob wreck_blob;
				Bake_Meta_And_Optional_Wreck(tsm2, lay, infos[i].SrcPath, kind_hint, bake_wreck, meta, has_wreck, wreck_blob);

				// Load candidate parent tier payloads when --ref-prefix is active.
				struct LoadedCand
				{
					std::string Name;
					std::vector<uint8_t> Tiers[GpuMeshFormat::TSM4_TIER_COUNT];
					uint64_t Hashes[GpuMeshFormat::TSM4_TIER_COUNT] = {};
				};
				std::vector<LoadedCand> loaded_cands;
				std::vector<TierRefInput> tier_refs[GpuMeshFormat::TSM4_TIER_COUNT];
				if (use_ref_prefix && !allowed_cands[i].empty()) {
					loaded_cands.reserve(allowed_cands[i].size());
					for (size_t ci : allowed_cands[i]) {
						std::vector<uint8_t> r_tsm2, r_tail;
						GpuMeshFormat::Layout rlay;
						GpuMeshFormat::Tsm4TierLayout rtl;
						uint64_t rth[4][2], rfh[4][2];
						if (!TsmFile::Read_Tsm_File(infos[ci].SrcPath.string().c_str(), r_tsm2)) continue;
						if (!GpuMeshFormat::Validate_And_Parse(r_tsm2.data(), r_tsm2.size(), rlay)) continue;
						LoadedCand lc;
						lc.Name = infos[ci].FileName;
						if (!GpuMeshFormat::Split_Tsm2_To_Tsm4_Payloads(r_tsm2.data(), r_tsm2.size(), rlay, rtl, r_tail, lc.Tiers, rth, rfh)) continue;
						for (uint32_t t = 0u; t < GpuMeshFormat::TSM4_TIER_COUNT; ++t) {
							if (!lc.Tiers[t].empty()) {
								lc.Hashes[t] = ZstdFile::Hash_Fnv1a64(lc.Tiers[t].data(), lc.Tiers[t].size());
							}
						}
						loaded_cands.push_back(std::move(lc));
					}
					for (LoadedCand const & lc : loaded_cands) {
						for (uint32_t t = 0u; t < GpuMeshFormat::TSM4_TIER_COUNT; ++t) {
							if (!lc.Tiers[t].empty()) {
								tier_refs[t].push_back({ lc.Name, lc.Tiers[t].data(), lc.Tiers[t].size(), lc.Hashes[t] });
							}
						}
					}
				}

				int used_refs = 0;
				if (!Build_Tsm4_Buffer(tsm2, lay, meta, true, has_wreck, wreck_blob, tier_refs, level, out_buf, used_refs)
					|| !Write_Atomic(infos[i].DstPath, out_buf)) {
					std::lock_guard<std::mutex> lk(log_mtx);
					std::fprintf(stderr, "FAIL build/write %s\n", infos[i].DstPath.string().c_str());
					fail_cnt.fetch_add(1);
					continue;
				}
				infos[i].HasWreck = has_wreck;
				if (has_wreck) wreck_cnt.fetch_add(1);
				tier_ref_cnt.fetch_add(size_t(used_refs));
				bytes_in.fetch_add(infos[i].OrigDiskBytes);
				bytes_out.fetch_add(out_buf.size());
				ok_cnt.fetch_add(1);
			}
		};
		std::vector<std::thread> pool;
		for (int t = 0; t < threads; ++t) pool.emplace_back(pack_worker);
		for (auto & th : pool) th.join();
	}

	// Pass 3: full round-trip verification of EVERY written TSM4 file (parallel).
	TsmFile::Clear_Tsm_Prefix_Cache();
	std::atomic<size_t> v_idx{ 0 }, v_fail{ 0 };
	auto verify_worker = [&]() {
		std::vector<uint8_t> full;
		for (;;) {
			size_t const i = v_idx.fetch_add(1);
			if (i >= infos.size()) break;
			if (!infos[i].Valid) continue;
			if (!Verify_Tsm4_Roundtrip(infos[i].DstPath, nullptr, infos[i].HasWreck)) {
				v_fail.fetch_add(1);
				continue;
			}
			if (!TsmFile::Read_Tsm_File(infos[i].DstPath.string().c_str(), full)
				|| full.size() != infos[i].UncompBytes
				|| ZstdFile::Hash_Fnv1a64(full.data(), full.size()) != infos[i].UncompHash) {
				std::lock_guard<std::mutex> lk(log_mtx);
				std::fprintf(stderr, "VERIFY FAIL hash mismatch: %s\n", infos[i].DstPath.string().c_str());
				v_fail.fetch_add(1);
			}
		}
	};
	{
		std::vector<std::thread> pool;
		for (int t = 0; t < threads; ++t) pool.emplace_back(verify_worker);
		for (auto & th : pool) th.join();
	}
	TsmFile::Clear_Tsm_Prefix_Cache();

	for (auto const & fi : infos) {
		if (!fi.Valid) skip_cnt.fetch_add(1);
	}
	std::printf("tsm4_pack %s -> %s: ok=%zu (tier_refs=%zu, wrecks=%zu) skip=%zu fail=%zu vfail=%zu | %.2f MiB -> %.2f MiB (%.1f%%)\n",
		in_dir.string().c_str(), out_dir.string().c_str(),
		ok_cnt.load(), tier_ref_cnt.load(), wreck_cnt.load(), skip_cnt.load(), fail_cnt.load(), v_fail.load(),
		double(bytes_in.load()) / (1024.0 * 1024.0), double(bytes_out.load()) / (1024.0 * 1024.0),
		bytes_in.load() ? (100.0 * double(bytes_out.load()) / double(bytes_in.load())) : 100.0);
	return (fail_cnt.load() == 0 && v_fail.load() == 0) ? 0 : 2;
}

int Cmd_Verify(fs::path const & target, int threads)
{
	std::vector<fs::path> files;
	if (fs::is_directory(target)) {
		for (auto const & ent : fs::directory_iterator(target)) {
			if (ent.is_regular_file() && To_Upper(ent.path().extension().string()) == ".TSM") {
				files.push_back(ent.path());
			}
		}
		std::sort(files.begin(), files.end());
	} else {
		files.push_back(target);
	}
	std::atomic<size_t> idx{ 0 }, ok{ 0 }, fail{ 0 };
	auto worker = [&]() {
		for (;;) {
			size_t const i = idx.fetch_add(1);
			if (i >= files.size()) break;
			std::string const ps = files[i].string();
			TsmFile::Tsm4PrefixData pfx;
			std::vector<uint8_t> legacy;
			bool is_tsm4 = false;
			if (!TsmFile::Read_Tsm_Fast_Or_Full(ps.c_str(), pfx, legacy, is_tsm4)) {
				std::fprintf(stderr, "VERIFY FAIL open: %s\n", ps.c_str());
				fail.fetch_add(1);
				continue;
			}
			if (is_tsm4) {
				bool const has_wreck = (pfx.Desc.Flags4 & GpuMeshFormat::TSM4_FLAG_HAS_WRECK) != 0u;
				if (!Verify_Tsm4_Roundtrip(files[i], nullptr, has_wreck)) {
					fail.fetch_add(1);
					continue;
				}
			} else {
				GpuMeshFormat::Layout lay;
				if (!GpuMeshFormat::Validate_And_Parse(legacy.data(), legacy.size(), lay)) {
					std::fprintf(stderr, "VERIFY FAIL legacy: %s\n", ps.c_str());
					fail.fetch_add(1);
					continue;
				}
			}
			ok.fetch_add(1);
		}
	};
	std::vector<std::thread> pool;
	for (int t = 0; t < threads; ++t) pool.emplace_back(worker);
	for (auto & th : pool) th.join();
	TsmFile::Clear_Tsm_Prefix_Cache();
	std::printf("tsm4_pack --verify %s: ok=%zu fail=%zu\n", target.string().c_str(), ok.load(), fail.load());
	return fail.load() == 0 ? 0 : 2;
}

}	// namespace

int main(int argc, char ** argv)
{
	if (argc < 3) {
		std::fprintf(stderr,
			"Usage:\n"
			"  tsm4_pack --pack-file <in.tsm> <out.tsm> [--kind auto|building|bridge|vehicle|infantry|tiberium|tree|animal] [--bake-wreck] [--level N]\n"
			"  tsm4_pack --pack-dir <in_dir> [--out-dir <out_dir>] [--kind auto|...] [--ref-prefix] [--bake-wreck] [--level N] [--threads N]\n"
			"  tsm4_pack --verify <file_or_dir> [--threads N]\n");
		return 1;
	}
	std::string const mode = argv[1];
	if (mode == "--pack-file") {
		if (argc < 4) {
			std::fprintf(stderr, "--pack-file requires <in.tsm> <out.tsm>\n");
			return 1;
		}
		fs::path in_p(argv[2]);
		fs::path out_p(argv[3]);
		AssetKind kind = AssetKind::Auto;
		bool bake_wreck = false;
		int level = 6;
		for (int i = 4; i < argc; ++i) {
			std::string a = argv[i];
			if (a == "--kind" && i + 1 < argc) kind = Parse_Kind(argv[++i]);
			else if (a == "--bake-wreck") bake_wreck = true;
			else if (a == "--level" && i + 1 < argc) level = std::stoi(argv[++i]);
		}
		return Cmd_Pack_File(in_p, out_p, kind, bake_wreck, level);
	}
	if (mode == "--pack-dir") {
		fs::path in_dir(argv[2]);
		fs::path out_dir = in_dir;
		AssetKind kind = AssetKind::Auto;
		bool ref_prefix = false;
		bool bake_wreck = false;
		int level = 6;
		int threads = std::max(1, int(std::thread::hardware_concurrency()));
		for (int i = 3; i < argc; ++i) {
			std::string a = argv[i];
			if (a == "--out-dir" && i + 1 < argc) out_dir = fs::path(argv[++i]);
			else if (a == "--kind" && i + 1 < argc) kind = Parse_Kind(argv[++i]);
			else if (a == "--ref-prefix") ref_prefix = true;
			else if (a == "--bake-wreck") bake_wreck = true;
			else if (a == "--level" && i + 1 < argc) level = std::stoi(argv[++i]);
			else if (a == "--threads" && i + 1 < argc) threads = std::max(1, std::stoi(argv[++i]));
		}
		return Cmd_Pack_Dir(in_dir, out_dir, kind, ref_prefix, bake_wreck, level, threads);
	}
	if (mode == "--verify") {
		fs::path target(argv[2]);
		int threads = std::max(1, int(std::thread::hardware_concurrency()));
		for (int i = 3; i < argc; ++i) {
			std::string a = argv[i];
			if (a == "--threads" && i + 1 < argc) threads = std::max(1, std::stoi(argv[++i]));
		}
		return Cmd_Verify(target, threads);
	}
	std::fprintf(stderr, "Unknown mode: %s\n", mode.c_str());
	return 1;
}
