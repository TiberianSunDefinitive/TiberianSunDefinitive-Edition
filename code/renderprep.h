/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The hidden [Debug] switches of the picture preparation and the start of its worker threads
// (renderjobs.h, cputopo.h, bgpolicy.h). Every switch defaults to on; "no" restores the code
// path it replaced, for diagnosis and for the on/off picture compare. None of them is saved
// or reaches the simulation.

#pragma once


namespace RenderPrep {

// Reads the switches from SUN.INI, configures topology and background quotas, and starts the workers.
void Configure(void);
void Shutdown(void);

// [Debug] RenderWalkShare: the visible cell walks leave out work that has no effect in the GPU world view.
bool Walks_Shared(void);

// [Debug] TerrainJobs: the terrain preparation gathers its cells in row bands on the workers.
bool Terrain_Jobs(void);

// [Debug] LightJobs: the workers find the cells of the Tiberium light and haze gather that can act.
bool Light_Jobs(void);

// [Debug] ScanJobs: the workers find the cells the background walks (tiles, overlays, tile shadows) draw.
bool Scan_Jobs(void);

// [Debug] WaterFieldJobs: full-map water surface/depth/shore rebuild passes run banded on RenderJobs.
bool Water_Field_Jobs(void);

// [Debug] FlipBeforePost: calls bgfx flip() before renderSemPost() to trim queue latency.
bool Flip_Before_Post(void);

// [Debug] D3D12BatchKicks: consolidates D3D12 command list kicks to 3 per frame (after world, after UI sprites, frame end).
bool D3D12_Batch_Kicks(void);

// [Debug] D3D12TiledStreaming: enables D3D12 reserved/tiled textures, 64 KB tile pool, and hardware ResourceMinLODClamp.
bool D3D12_Tiled_Streaming(void);

// [Debug] D3D12AsyncCopy: uploads tiled texture mips on a dedicated D3D12 COPY command queue.
bool D3D12_Async_Copy(void);

// [Debug] CacheCores / HybridCores: prefers the primary core cluster (largest L3 / highest EfficiencyClass)
// when a distinct background cluster exists and PrimaryPhysicalCores >= 4. No-op on uniform processors.
void Prefer_Primary_Cores(void);

// Backwards-compatible alias for Prefer_Primary_Cores().
void Prefer_Cache_Cores(void);

}	// namespace RenderPrep
