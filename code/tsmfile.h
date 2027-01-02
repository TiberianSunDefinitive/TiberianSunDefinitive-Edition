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

#include <cstdint>
#include <vector>

// Thread-safe TSM1/TSM2/TSM3/TSM4 mesh file reader with bounded LRU refPrefix cache.
namespace TsmFile {

struct Tsm4PrefixData
{
	GpuMeshFormat::Layout FullLayout;
	GpuMeshFormat::Tsm4Desc Desc;
	GpuMeshFormat::Tsm4TierLayout TierLayout;
	bool HasMeta = false;
	GpuMeshFormat::Tsm4Meta Meta;
	std::vector<uint8_t> GeomPrefix;	// Uncompressed TSM2 Header + Nodes + Verts + Indices.
	std::vector<uint8_t> TailPayload;	// Uncompressed <=256px mip tails of present maps + Track/Skin sidecar.
};

// Reads any .TSM file (TSM1/TSM2/TSM3/TSM4) into an uncompressed TSM1/TSM2 buffer in `out`.
bool Read_Tsm_File(char const * path, std::vector<uint8_t> & out);

// Single-open reader: for TSM4 loads only the contiguous fast-load prefix (CompMeta + CompGeom + <=256px CompTail,
// zero RefName parent-open cascade) into `out_tsm4` with `out_is_tsm4 = true`. For TSM1/TSM2/TSM3 loads the full
// uncompressed buffer into `out_legacy` with `out_is_tsm4 = false`.
bool Read_Tsm_Fast_Or_Full(char const * path, Tsm4PrefixData & out_tsm4, std::vector<uint8_t> & out_legacy, bool & out_is_tsm4);

// Reads and validates only the geometry prefix (header + nodes + verts + indices) without reading textures or ref files.
bool Read_Tsm_Geometry_Prefix(char const * path, std::vector<uint8_t> & out, GpuMeshFormat::Layout & lay);

// Seeks directly to a TSM4 high-mip tier (0=512px, 1=1024px, 2=2048px) and decompresses it (resolving per-tier refPrefix).
bool Read_Tsm4_Tier(char const * path, uint32_t tier_index, std::vector<uint8_t> & out_tier_bytes,
	GpuMeshFormat::Tsm4TierLayout * out_tier_lay = nullptr);

// Seeks directly to a TSM4 file's optional EOF pre-cut wreck chunk. Returns false if absent or invalid.
bool Read_Tsm4_Wreck(char const * path, GpuMeshFormat::Tsm4WreckBlob & out_wreck);

// Releases all cached uncompressed TSM3/TSM4 refPrefix payloads and updates MemStats::MODEL_CACHE.
void Clear_Tsm_Prefix_Cache(void);

// Current bytes resident in the TsmFile refPrefix LRU cache (mirrored to MemStats::Ram[MemStats::MODEL_CACHE]).
size_t Prefix_Cache_Bytes(void);

}	// namespace TsmFile
