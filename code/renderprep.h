/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The hidden [Debug] switches of the picture preparation and the start of its worker threads
// (renderjobs.h). Every switch defaults to on; "no" restores the code path it replaced, for
// diagnosis and for the on/off picture compare. None of them is saved or reaches the simulation.

#pragma once


namespace RenderPrep {

// Reads the switches from SUN.INI and starts the workers ([Debug] RenderJobs=no: none).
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

// [Debug] CacheCores: the calling thread prefers the cores with the largest third level cache, where a
// processor has cores with clearly different ones. Without effect on every other processor.
void Prefer_Cache_Cores(void);

}	// namespace RenderPrep
