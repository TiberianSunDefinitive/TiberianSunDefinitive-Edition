/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>

class Tactical;
struct FpsViewState;


// Vertex format for the 3D FPS terrain, cliff-skirt, and water mesh (vs_fps_terrain.sc).
struct GpuFpsTerrainVert
{
	float Pos[3] = {};		// Unified right-handed Z-up world space (East, North, Up) in mesh units.
	float Normal[3] = {};	// Unit world normal.
	float Tex0[4] = {};		// xy = cell-local (u, v) or cliff wall UV, zw = tile atlas base (ax, ay), (-1,-1) if none.
	float Tex1[4] = {};		// xy = continuous map cell (cx+u, cy+v), z = mode + 16*sheet_layer, w = lut_slot.
	float Color[4] = {};	// rgb = cell light tint * brightness, a = visibility (1 clear, 0.55 fogged, 0.08 shrouded).
};
static_assert(sizeof(GpuFpsTerrainVert) == 72);


// Snapshot of terrain geometry, bgfx texture indices, and uniform metadata prepared for an FPS frame.
struct GpuFpsTerrainData
{
	GpuFpsTerrainVert const * Verts = nullptr;
	uint32_t VertCount = 0;
	uint32_t const * Indices = nullptr;
	uint32_t IndexCount = 0;

	uint16_t SheetColourTex = 0xFFFFu;
	uint16_t HdTileAtlasTex = 0xFFFFu;
	uint16_t TileAtlasTex = 0xFFFFu;
	uint16_t PaletteLutTex = 0xFFFFu;
	uint16_t WaterFieldTex = 0xFFFFu;
	uint16_t SunOccTex = 0xFFFFu;
	uint16_t LatWideTex = 0xFFFFu;

	bool SheetsOn = false;
	bool HdOn = false;
	bool WaterOn = false;
	bool WaterFieldOn = false;
	bool SunShadowOn = false;
	bool LatWideOn = false;

	int HdLayerCount = 0;
	float SheetDensity = 1.0f;
	float SheetViewDensity = 1.0f;
	float FieldInvSide = 1.0f / 512.0f;
	float LutInvW = 1.0f / 4096.0f;
	float LutInvH = 1.0f / 64.0f;
	float AtlasInvW = 1.0f / 4096.0f;
	float AtlasInvH = 1.0f / 4096.0f;
	float LutMidRow = 31.0f;
	float SunTan = 1.0f;
	float SunPageScale = 0.0f;

	float WindX = 0.70710678f;
	float WindY = 0.70710678f;
	float WaterShallowRgb[3] = { 0.14f, 0.34f, 0.42f };
	float WaterDeepRgb[3] = { 0.05f, 0.15f, 0.24f };

	float ClearLayer = 0.0f;
	float SandLayer = 0.0f;
	float RoughLayer = 0.0f;
	float GreenLayer = 0.0f;
	float CliffLayer = 0.0f;
	float CrystalLayer = 0.0f;
	float MoldLayer = 0.0f;

	int TacPixelX = 0;
	int TacPixelY = 0;
	int TactW = 0;
	int TactH = 0;
	float TimeSec = 0.0f;
};


// World-space combat FX / fallback object billboard rendered in the FPS scene pass.
struct GpuFpsBillboard
{
	float Pos[3] = {};
	float Radius = 8.0f;
	float Color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
	int Kind = 0;			// 0 glow/muzzle/tracer, 1 fireball, 2 smoke, 4 fallback card
	float Seed = 0.0f;
	bool Additive = true;
};


// World-space energy beam ribbon (lasers, obelisks, railguns, electric bolts) rendered in the FPS scene pass.
struct GpuFpsBeam
{
	float Start[3] = {};
	float End[3] = {};
	float HalfWidth = 2.0f;
	float Color[4] = { 1.0f, 0.2f, 0.2f, 1.0f };
};


// Presentation-only FPS perspective GPU renderer (zero simulation or lockstep effect).
void GpuFps_Begin_Frame(void);
void GpuFps_Add_Billboard(GpuFpsBillboard const & bb);
void GpuFps_Add_Beam(GpuFpsBeam const & beam);

// Gathers frustum-visible terrain, 3D meshes, instanced Tiberium/veins, and FX billboards/beams for the frame.
void GpuFps_Gather_Scene(Tactical & tactical, FpsViewState const & state, int frame_w, int frame_h);

// Submits sky dome, 3D terrain/water/cliffs, 3D meshes, Tiberium/veins, and FX into view_scene,
// then copies the finished FPS scene into scene_fb on view_copy with alpha=0 for AA/CAS.
bool GpuFps_Submit(
	uint16_t view_scene,
	uint16_t view_copy,
	uint16_t scene_fb,
	int frame_w,
	int frame_h,
	uint16_t copy_prog_idx,
	uint16_t copy_sampler_idx);

void GpuFps_Shutdown(void);
