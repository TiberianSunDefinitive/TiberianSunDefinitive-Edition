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

// Thread-safe TSM1/TSM2/TSM3 mesh file reader with bounded LRU refPrefix cache.
namespace TsmFile {

// Reads a .TSM file into an uncompressed TSM1/TSM2 buffer in `out`.
bool Read_Tsm_File(char const * path, std::vector<uint8_t> & out);

// Reads and validates only the geometry prefix (header + nodes + verts + indices) without reading textures or ref files.
bool Read_Tsm_Geometry_Prefix(char const * path, std::vector<uint8_t> & out, GpuMeshFormat::Layout & lay);

// Releases all cached uncompressed TSM3 refPrefix payloads.
void Clear_Tsm_Prefix_Cache(void);

}	// namespace TsmFile
