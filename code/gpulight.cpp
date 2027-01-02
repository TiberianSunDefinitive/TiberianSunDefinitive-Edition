/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// GPU world view light pass: binning and submission (gpulight.h, docs/gpu_lighting.md).
// Render-only: nothing here reads or writes simulation state, and nothing is read back.

#include "gpulight.h"
#include "bgfxhooks.h"
#include "gpurectclamp.h"
#include "sceneview.h"
#include "lightgrow.h"
#include "frameprof.h"
#include "transientbuf.h"
#include "waterdisp.h"
#include "devoptions.h"
#include "gpumaterial.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "rainlook.h"
#include "sunshadow.h"
#include "isoviewup.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
#include "dxbc/vs_glow.sc.bin.h"
#include "dxil/vs_glow.sc.bin.h"
#include "spirv/vs_glow.sc.bin.h"
#include "dxbc/fs_worldlight.sc.bin.h"
#include "dxil/fs_worldlight.sc.bin.h"
#include "spirv/fs_worldlight.sc.bin.h"
#if __has_include(<dxbc/fs_worldlight_noface.sc.bin.h>)
#include "dxbc/fs_worldlight_noface.sc.bin.h"
#include "dxil/fs_worldlight_noface.sc.bin.h"
#include "spirv/fs_worldlight_noface.sc.bin.h"
#define OPENTS_GPU_WORLDLIGHT_NOFACE_SHADER 1
#else
#define OPENTS_GPU_WORLDLIGHT_NOFACE_SHADER 0
#endif
#if __has_include(<dxbc/fs_worldlight_soft.sc.bin.h>)
#include "dxbc/fs_worldlight_soft.sc.bin.h"
#include "dxil/fs_worldlight_soft.sc.bin.h"
#include "spirv/fs_worldlight_soft.sc.bin.h"
#define OPENTS_GPU_WORLDLIGHT_SOFT_SHADER 1
#else
#define OPENTS_GPU_WORLDLIGHT_SOFT_SHADER 0
#endif
#include "dxbc/fs_hdrbloom.sc.bin.h"
#include "dxil/fs_hdrbloom.sc.bin.h"
#include "spirv/fs_hdrbloom.sc.bin.h"
#include "dxbc/fs_hdrresolve.sc.bin.h"
#include "dxil/fs_hdrresolve.sc.bin.h"
#include "spirv/fs_hdrresolve.sc.bin.h"
#endif

#include <bx/math.h>

namespace {

struct LightVertex {
	float X, Y;
	float U0, V0;
	float T0, T1, T2, T3;
	float R, G, B, A;
};

struct TileRun {
	int TX;
	int TY;
	int First;		// First index entry of this tile (entries, not texels).
	int Count;
	uint8_t Tier = 2;	// 0: soft-only no bld, 1: noface, 2: full.
};

int const DATA_W = 1024;					// RGBA32F texels per row.
int const DATA_ROWS_FIRST = 256;			// The data texture's first height; it doubles when a frame stages more rows.
// ... up to this or the device's largest texture. Only the rows a frame uses are staged and uploaded. The shader
// finds a texel from its index plus a half in a float, which is exact below 2^23 texels: 8192 rows.
int const DATA_ROWS_LIMIT = 8192;
int const DATA_ENTRIES_LIMIT = 1 << 23;		// Tile entries are found the same way.
int const TEXELS_PER_LIGHT = 4;
float const ISO_X = 24.0f / 256.0f;			// Screen x per lepton of (X - Y).
float const ISO_Y = 12.0f / 256.0f;			// Ground row per lepton of (X + Y).
float const RX_PER_LEPTON = 33.94f / 256.0f;	// A ground circle's horizontal half axis per lepton of radius.

bgfx::VertexLayout _Layout;
bgfx::ProgramHandle _Program = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _NoFaceProgram = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _SoftProgram = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _DataSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _DepthSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ColorSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ViewParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ProjParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _DataParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ModeParams = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _DataTex = BGFX_INVALID_HANDLE;
int _DataRows = 0;							// Rows _DataTex holds.
int _DataRowsMax = DATA_ROWS_FIRST;			// Rows it may grow to (set from the device at init).
bool _Ready = false;

GpuLightView _View;
std::vector<GpuWorldLight> _Lights[GPU_LIGHT_LISTS];
std::vector<TileRun> _Tiles[GPU_LIGHT_LISTS];
std::vector<float> _Staging;
std::vector<int> _TileCounts;
std::vector<int> _TileFill;
std::vector<int> _TileFirst;
int _StagedRows = 0;
int _IndexBase = 0;							// First texel of the index entries.
bool _DataDirty = false;
bool _Staged = false;

// Shadows: the occluder height map (gpulight.h GPU_LIGHT_OCC_*).
bgfx::UniformHandle _OccSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _OccParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ShadParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _Shad2Params = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _WaterParams = BGFX_INVALID_HANDLE;		// u_wlWater: water glints (gputerrain.h GpuWaterLook).
bgfx::UniformHandle _PaveParams = BGFX_INVALID_HANDLE;		// u_wlPave: reflections on wet pavement (gputerrain.h GpuSurfaceLook).
bgfx::UniformHandle _SeaParams = BGFX_INVALID_HANDLE;		// u_wlSea[4]: the sea state of the wave surface (seastate.h) and the size of the water.
bgfx::UniformHandle _DispSampler = BGFX_INVALID_HANDLE;	// s_wlDisp: displaced water (waterdisp.h).
bgfx::UniformHandle _DispParams = BGFX_INVALID_HANDLE;	// u_wlDisp
bgfx::UniformHandle _WaveParams = BGFX_INVALID_HANDLE;		// u_wlWave[5]: the water's wave surface (gputerrain.h GpuWaterLook).
bgfx::UniformHandle _PuddleParams = BGFX_INVALID_HANDLE;	// u_wlPuddle: reflections in crater puddles.
bgfx::UniformHandle _FieldSampler = BGFX_INVALID_HANDLE;	// s_wlField: the per-cell water field and flow (gputerrain.cpp).
bgfx::TextureHandle _OccTex = BGFX_INVALID_HANDLE;
std::vector<uint16_t> _OccCpu;
std::vector<uint16_t> _OccTowerCpu;			// The tower beams' copy (G channel of the texture).
std::vector<uint16_t> _OccGroundCpu;		// Ground only, shroud-aware (B channel; the sun shadows of the terrain).
std::vector<uint16_t> _OccLowCpu;			// Low walls (A channel; the tower beams place their pixels by it).
int _DebugMode = 0;							// GpuLight_Set_Debug.
std::vector<uint16_t> _OccUpload;			// Both channels of the changed rectangle, interleaved for the upload.
int _OccDirty[4] = { 0, 0, 0, 0 };			// Cells x0, y0, x1, y1 (exclusive); empty when x0 >= x1.
int _OccChanged[GPU_LIGHT_OCC_READERS][4] = {};	// The same, kept for each reader of GpuLight_Take_Occluders_Changed.
bool _OccReady = false;

// Simulated HDR and bloom (gpulight.h GpuLight_Submit_Hdr).
bgfx::ProgramHandle _BloomProg = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ResolveProg = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _BloomSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _BloomAuxSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _BloomMode = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _BloomSize = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _GodRayProj = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _GodRaySun = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _GodRayColor = BGFX_INVALID_HANDLE;
// Volumetric god rays — Method A (occluder-anchored air light).
GpuGodRaysParams _GodRays;
bgfx::TextureHandle _GodRayMapTex = BGFX_INVALID_HANDLE;
bool _GodRayMapRg16 = true;
bool _GodRayMapValid = false;
bool _GodRayMapDirty = true;
int _RayDirty[4] = {};
float _RaySunX = 0.0f;
float _RaySunY = 0.0f;
float _RayTan = 0.0f;
uint16_t _RayMaxOcc = 0;
float _GodRayMapStretch = -1.0f;
std::vector<float> _GodRayS;
std::vector<float> _GodRayE;
std::vector<uint16_t> _GodRayUpload;
bgfx::FrameBufferHandle _GodRayFb = BGFX_INVALID_HANDLE;
int _GodRayW = 0;
int _GodRayH = 0;
bool _GodRayFailed = false;
bool _GodRayDrawn = false;
bgfx::UniformHandle _BaseSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _EnergySampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _BloomTexSampler = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ResolveView = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ResolveRect = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ResolveTone = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ResolveMode = BGFX_INVALID_HANDLE;	// u_hrMode: the Light blending option for the flash resolve.
int const BLOOM_LEVELS = 4;
bgfx::FrameBufferHandle _EnergyFb = BGFX_INVALID_HANDLE;
bgfx::FrameBufferHandle _BloomFb[BLOOM_LEVELS] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
int _BloomW[BLOOM_LEVELS] = { 0, 0, 0, 0 };
int _BloomH[BLOOM_LEVELS] = { 0, 0, 0, 0 };
bgfx::TextureHandle _BaseCopy = BGFX_INVALID_HANDLE;
int _HdrW = 0;		// Map pixels; the energy target and the scene copy hold _HdrN pixels to each.
int _HdrH = 0;
int _HdrN = 1;
bool _HdrFailed = false;
bool _HdrDrawn = false;						// This present's energy and bloom were submitted.
int _HdrRect[4] = { 0, 0, 0, 0 };			// World pixels the resolve covers (x1, y1 exclusive).
int _HdrIdle = 0;

// Unit shadows (gpulight.h GpuLightCaster): records after the light data, then their tile entries.
bgfx::UniformHandle _CastParams = BGFX_INVALID_HANDLE;		// u_wlCast
bgfx::UniformHandle _Cast2Params = BGFX_INVALID_HANDLE;		// u_wlCast2
bgfx::UniformHandle _AtlasSampler = BGFX_INVALID_HANDLE;	// s_wlAtlas
std::vector<GpuLightCaster> _Casters;
std::vector<int> _CastFirst;				// Per tile of the WORLD list: first entry, count.
std::vector<int> _CastCount;
int _CastTW = 0;
int _CastBase = 0;							// First texel of the caster records.
int _CastIndexBase = 0;						// First texel of their tile entries.
bool _CastOn = false;
int const CAST_TEXELS = 4;
float const PX_PER_LEPTON_X = 24.0f / 256.0f * 1.41421356f;	// Screen x per lepton along the screen's x axis on the ground.

// Side and height on buildings (gpulight.h GpuLight_Add_Building): records after the light index
// entries, then their tile entries; per tile of the grid, first entry and count.
int const BLD_TEXELS = 7;
struct BuildingRec {
	float T[BLD_TEXELS][4];		// The texels fs_worldlight.sc reads (building block, tower body path).
	int X0, Y0, X1, Y1;			// Screen box, view pixels (x1, y1 exclusive).
	void const * Owner;
	float const * Roof;			// Its roof heights per view column (texel 6), staged once per array after the records.
	int RoofN;
};
bgfx::UniformHandle _BldParams = BGFX_INVALID_HANDLE;		// u_wlBld
bgfx::UniformHandle _Bld2Params = BGFX_INVALID_HANDLE;		// u_wlBld2
bgfx::UniformHandle _GeomSampler = BGFX_INVALID_HANDLE;		// s_wlGeom: the G-buffer (gpumaterial.h).
bgfx::UniformHandle _MatParams = BGFX_INVALID_HANDLE;		// u_wlMat[6]
bgfx::UniformHandle _VoxParams = BGFX_INVALID_HANDLE;		// u_wlVox[3]: vehicles lit per pixel.
bgfx::UniformHandle _PoolParams = BGFX_INVALID_HANDLE;		// u_wlPool: tower pools multiply the ground colour.
bgfx::UniformHandle _TowerParams = BGFX_INVALID_HANDLE;	// u_wlTower: a tower's beam on what stands in it.
bgfx::UniformHandle _LookParams = BGFX_INVALID_HANDLE;		// u_wlLook: flat structure parts, lamp panel pools.
bgfx::UniformHandle _LampParams = BGFX_INVALID_HANDLE;		// u_wlLamp[4]: lamp light on its own building, night headroom.
std::vector<BuildingRec> _Buildings;
std::vector<int> _BldFirst;
std::vector<int> _BldCount;
int _BldBase = 0;
int _BldIndexBase = 0;
bool _BldOn = false;

/*
 * Building bodies by depth key (gpulight.h GpuLight_Set_Building_Body): the shared z-shape the bodies are drawn
 * with, as an R8 texture of its bytes (s_wlZShape), uploaded when its bytes or size change.
 */
bgfx::UniformHandle _ZShapeSampler = BGFX_INVALID_HANDLE;	// s_wlZShape
bgfx::UniformHandle _ZShapeParams = BGFX_INVALID_HANDLE;	// u_wlZShape: width, height, on, unused.
bgfx::UniformHandle _Tower2Params = BGFX_INVALID_HANDLE;	// u_wlTower2: bounce share, its share at the top, its distance, tower map on.
bgfx::UniformHandle _LowParams = BGFX_INVALID_HANDLE;		// u_wlLow: low walls known, their tallest, the key's reach behind and in front of the cell.
bgfx::TextureHandle _ZShapeTex = BGFX_INVALID_HANDLE;
unsigned char const * _ZShapeData = nullptr;
int _ZShapeW = 0;
int _ZShapeH = 0;
unsigned char const * _ZShapeMade = nullptr;	// The bytes _ZShapeTex holds (pointer and size).
int _ZShapeMadeW = 0;
int _ZShapeMadeH = 0;
// Body keys handed in since the last GpuLight_End_Frame, which gives them to this frame's records.
struct PendingBody {
	void const * Owner;
	int Key, ZOX, ZOY;
	unsigned char const * ZShape;
	int ZShapeW, ZShapeH;
};
std::vector<PendingBody> _PendingBodies;
int const PENDING_BODIES_MAX = GpuLightLook::BLD_MAX * 2;
GpuLightRoofStats _RoofStats;
GpuLightLossStats _Loss;


#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
bgfx::ShaderHandle Load_Embedded_Shader(
	uint8_t const * dxbc, uint32_t dxbc_size,
	uint8_t const * dxil, uint32_t dxil_size,
	uint8_t const * spv, uint32_t spv_size)
{
	uint8_t const * data = nullptr;
	uint32_t size = 0;
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11:
			data = dxbc;
			size = dxbc_size;
			break;
		case bgfx::RendererType::Direct3D12:
			data = dxil;
			size = dxil_size;
			break;
		case bgfx::RendererType::Vulkan:
			data = spv;
			size = spv_size;
			break;
		default:
			return BGFX_INVALID_HANDLE;
	}
	if (data == nullptr || size == 0) {
		return BGFX_INVALID_HANDLE;
	}
	return bgfx::createShader(bgfx::makeRef(data, size));
}
#endif


/// <summary>
/// The view pixels a light can reach (x1, y1 exclusive), from its world extent: the ground
/// circle's iso ellipse, widened up and down by the heights the light can still reach.
/// </summary>
void Light_Rect(GpuWorldLight const & l, int & x0, int & y0, int & x1, int & y1)
{
	if (l.Kind == GPU_LIGHT_FLARE) {
		float const ext = (l.Flags & GPU_LIGHT_STREAK) ? l.Reach * 3.0f : l.Reach;
		x0 = int(std::floor(l.X - ext)) - 1;
		x1 = int(std::ceil(l.X + ext)) + 2;
		y0 = int(std::floor(l.Y - l.Reach)) - 1;
		y1 = int(std::ceil(l.Y + l.Reach)) + 2;
		return;
	}
	if (l.Kind == GPU_LIGHT_POOL && l.BeamW0 > 0.0f) {
		// Unified projected tapered ground beam: bound its four ground trapezoid corners plus vertical extent.
		float const len = std::max(l.Reach, 1.0f);
		float const px = -l.DirY;
		float const py = l.DirX;
		float const w0 = l.BeamW0 + l.BeamHalf;
		float const w1 = l.BeamW0 + l.BeamHalf + l.BeamSpread * len;
		float const v = std::max(len * 0.5f, std::fabs(l.LampZ - l.Z) + 280.0f);
		float const vy = v * _View.ZPixPerLepton;
		float const back = std::min(0.0f, l.Start - 48.0f);
		float const cx[4] = {
			l.LampX + l.DirX * back - px * w0, l.LampX + l.DirX * back + px * w0,
			l.LampX + l.DirX * len - px * w1, l.LampX + l.DirX * len + px * w1
		};
		float const cy[4] = {
			l.LampY + l.DirY * back - py * w0, l.LampY + l.DirY * back + py * w0,
			l.LampY + l.DirY * len - py * w1, l.LampY + l.DirY * len + py * w1
		};
		float fx0 = 1.0e9f, fy0 = 1.0e9f, fx1 = -1.0e9f, fy1 = -1.0e9f;
		for (int k = 0; k < 4; ++k) {
			float const csx = (cx[k] - cy[k]) * ISO_X - float(_View.TacPixelX);
			float const csy = (cx[k] + cy[k]) * ISO_Y - float(_View.TacPixelY) - l.Z * _View.ZPixPerLepton;
			fx0 = std::min(fx0, csx - 4.0f);
			fx1 = std::max(fx1, csx + 4.0f);
			fy0 = std::min(fy0, csy - vy - 4.0f);
			fy1 = std::max(fy1, csy + vy + 4.0f);
		}
		x0 = int(std::floor(fx0));
		x1 = int(std::ceil(fx1)) + 1;
		y0 = int(std::floor(fy0));
		y1 = int(std::ceil(fy1)) + 1;
		return;
	}
	float const sx = (l.X - l.Y) * ISO_X - float(_View.TacPixelX);
	float const sy = (l.X + l.Y) * ISO_Y - float(_View.TacPixelY) - l.Z * _View.ZPixPerLepton;
	bool const lights_sides = _View.ReliefThings > 1.0f && l.Kind == GPU_LIGHT_POINT && (l.Flags & GPU_LIGHT_PANEL) && (l.DirX != 0.0f || l.DirY != 0.0f);
	float const rx = (lights_sides ? GpuMaterialLook::Lamp_Side_Reach(l.Reach) : l.Reach) * RX_PER_LEPTON + 2.0f;
	float const ry = rx * 0.5f + 2.0f;
	float v = l.Reach;
	if (l.Kind == GPU_LIGHT_POINT) {
		v = l.Reach / std::max(l.KZ, 0.25f);
	} else if (l.Kind == GPU_LIGHT_POOL) {
		v = std::max(l.Reach, l.LampZ - l.Z + 260.0f);
	} else if (l.Kind == GPU_LIGHT_DISC) {
		v = std::max(l.Reach, 600.0f);		// The faces and roofs of structures standing in the pool (fs_worldlight.sc DISC).
	}
	float const vy = v * _View.ZPixPerLepton;
	float fx0 = sx - rx;
	float fx1 = sx + rx;
	float fy0 = sy - ry - vy;
	float fy1 = sy + ry + vy;
	if (l.ScreenR > 0.0f) {
		fx0 = std::min(fx0, l.ScreenX - l.ScreenR - 1.0f);
		fx1 = std::max(fx1, l.ScreenX + l.ScreenR + 1.0f);
		fy0 = std::min(fy0, l.ScreenY - l.ScreenR * 0.5f - 1.0f);
		fy1 = std::max(fy1, l.ScreenY + l.ScreenR * 0.5f + 1.0f);
	}
	if (l.Kind == GPU_LIGHT_DISC && l.LampZ > l.Z + 32.0f) {
		/*
		 * A tower pool lights its lamp's cone (fs_worldlight.sc DISC): its cross-sections from
		 * three times the disc's width (or ground level 0) up to near the lamp, whose bounds are
		 * those of the two end sections.
		 */
		float const apex = std::max(l.ConeZ, l.LampZ);
		float const ends[2] = { std::max(0.0f, l.Z - 2.0f * (l.LampZ - l.Z)), l.LampZ - 16.0f };
		for (float const h : ends) {
			float const k = (apex - h) / (apex - l.Z);
			float const cx = l.LampX + (l.X - l.LampX) * k;
			float const cy = l.LampY + (l.Y - l.LampY) * k;
			float const csx = (cx - cy) * ISO_X - float(_View.TacPixelX);
			float const csy = (cx + cy) * ISO_Y - float(_View.TacPixelY) - h * _View.ZPixPerLepton;
			float const crx = l.Reach * k * RX_PER_LEPTON + 2.0f;
			float const cry = crx * 0.5f + 2.0f;
			fx0 = std::min(fx0, csx - crx);
			fx1 = std::max(fx1, csx + crx);
			fy0 = std::min(fy0, csy - cry);
			fy1 = std::max(fy1, csy + cry);
		}
	}
	x0 = int(std::floor(fx0));
	x1 = int(std::ceil(fx1)) + 1;
	y0 = int(std::floor(fy0));
	y1 = int(std::ceil(fy1)) + 1;
}


void Write_Light(float * dst, GpuWorldLight const & l)
{
	float const kind = float(l.Kind) + 8.0f * float(l.Flags);
	float t[TEXELS_PER_LIGHT][4] = {
		{ l.X, l.Y, l.Z, kind },
		{ l.R, l.G, l.B, std::max(l.Reach, 1.0f) },
		{ l.KZ, l.ShadowZ, l.Clear, (l.Kind == GPU_LIGHT_POINT) ? l.OwnRadius : 0.0f },
		{ l.ScreenX, l.ScreenY, l.ScreenR, (l.Kind == GPU_LIGHT_POINT) ? l.ShadowOff : 0.0f }
	};
	if (l.Kind == GPU_LIGHT_POOL) {
		float const w0_i = std::floor(std::clamp((l.BeamW0 > 0.0f) ? l.BeamW0 : 36.0f, 8.0f, 250.0f) + 0.5f);
		float const half_i = std::floor(std::clamp(l.BeamHalf, 0.0f, 127.0f) + 0.5f);
		t[0][0] = w0_i + half_i * (1.0f / 256.0f);
		t[0][1] = (l.BeamSpread > 0.0f) ? l.BeamSpread : 0.25f;
		t[2][0] = l.LampX;
		t[2][1] = l.LampY;
		t[2][2] = l.LampZ;
		t[2][3] = l.Cut;
		t[3][0] = l.DirX;
		t[3][1] = l.DirY;
		t[3][2] = l.Slope;
		t[3][3] = l.Start;		// Pools never had a clear radius (unit lamps); the slot carries the beam's start.
	} else if (l.Kind == GPU_LIGHT_POINT && (l.Flags & GPU_LIGHT_DIFFUSE)) {
		t[3][0] = l.DiffuseRim;
		t[3][1] = l.DiffuseEdge;
		t[3][2] = l.DiffuseCone;
		t[3][3] = l.DiffuseShade;
	} else if (l.Kind == GPU_LIGHT_POINT && (l.Flags & GPU_LIGHT_PANEL)) {
		t[3][0] = l.DirX;
		t[3][1] = l.DirY;
		t[3][2] = l.ScreenR;
	} else if (l.Kind == GPU_LIGHT_DISC) {
		// Light tower pool (2026-11-15, shadows): the lamp on the tower is the shadow source.
		t[2][1] = l.LampZ;
		t[3][0] = l.LampX;
		t[3][1] = l.LampY;
		t[3][2] = (l.ConeZ > l.LampZ) ? l.ConeZ : l.LampZ;
	}
	std::memcpy(dst, t, sizeof(t));
}


void Set_View_Ortho(bgfx::ViewId view_id, int width, int height, SceneGrid const & grid = SceneGrid())
{
	float view[16];
	float proj[16];
	Grid_View_Matrix(grid, view);
	bx::mtxOrtho(proj, 0.0f, float(width), float(height), 0.0f, 0.0f, 1.0f, 0.0f, bgfx::getCaps()->homogeneousDepth);
	bgfx::setViewTransform(view_id, view, proj);
}


/// <summary>
/// The occluder map's texture, made at the first submit, and the rectangle tactical.cpp changed
/// since the last upload (one update a present at most, nothing when nothing changed).
/// </summary>
bool Ensure_Occluders(void)
{
	if (!bgfx::isValid(_OccTex)) {
		if (_OccCpu.empty()) {
			_OccCpu.assign(size_t(GPU_LIGHT_OCC_W) * size_t(GPU_LIGHT_OCC_H), 0);
		}
		if (_OccTowerCpu.empty()) {
			_OccTowerCpu.assign(size_t(GPU_LIGHT_OCC_W) * size_t(GPU_LIGHT_OCC_H), 0);
		}
		if (_OccGroundCpu.empty()) {
			_OccGroundCpu.assign(size_t(GPU_LIGHT_OCC_W) * size_t(GPU_LIGHT_OCC_H), 0);
		}
		_OccTex = bgfx::createTexture2D(uint16_t(GPU_LIGHT_OCC_W), uint16_t(GPU_LIGHT_OCC_H), false, 1, bgfx::TextureFormat::RGBA16,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		if (!bgfx::isValid(_OccTex)) {
			return false;
		}
		_OccDirty[0] = 0;
		_OccDirty[1] = 0;
		_OccDirty[2] = GPU_LIGHT_OCC_W;
		_OccDirty[3] = GPU_LIGHT_OCC_H;
	}
	if (_OccDirty[0] < _OccDirty[2] && _OccDirty[1] < _OccDirty[3]) {
		int const x0 = _OccDirty[0];
		int const y0 = _OccDirty[1];
		int const w = _OccDirty[2] - x0;
		int const h = _OccDirty[3] - y0;
		if (_OccTowerCpu.size() != _OccCpu.size()) {
			_OccTowerCpu = _OccCpu;
		}
		if (_OccGroundCpu.size() != _OccCpu.size()) {
			_OccGroundCpu.assign(_OccCpu.size(), 0);
		}
		if (_OccLowCpu.size() != _OccCpu.size()) {
			_OccLowCpu.assign(_OccCpu.size(), 0);
		}
		_OccUpload.resize(size_t(w) * size_t(h) * 4u);
		for (int y = 0; y < h; ++y) {
			size_t const src = size_t(y0 + y) * size_t(GPU_LIGHT_OCC_W) + size_t(x0);
			uint16_t * dst = _OccUpload.data() + size_t(y) * size_t(w) * 4u;
			for (int x = 0; x < w; ++x) {
				dst[x * 4 + 0] = _OccCpu[src + size_t(x)];
				dst[x * 4 + 1] = _OccTowerCpu[src + size_t(x)];
				dst[x * 4 + 2] = _OccGroundCpu[src + size_t(x)];
				dst[x * 4 + 3] = _OccLowCpu[src + size_t(x)];
			}
		}
		bgfx::updateTexture2D(_OccTex, 0, 0, uint16_t(x0), uint16_t(y0), uint16_t(w), uint16_t(h),
			bgfx::copy(_OccUpload.data(), uint32_t(_OccUpload.size() * sizeof(uint16_t))));
		_OccDirty[0] = _OccDirty[1] = _OccDirty[2] = _OccDirty[3] = 0;
	}
	return true;
}


/// <summary>
/// The building z-shape's texture (gpulight.h GpuLight_Set_Building_Body), made or remade when the bytes handed in
/// differ from the ones it holds. False while there is none.
/// </summary>
bool Ensure_ZShape(void)
{
	if (_ZShapeData == nullptr || _ZShapeW <= 0 || _ZShapeH <= 0 || _ZShapeW > 4096 || _ZShapeH > 4096) {
		return bgfx::isValid(_ZShapeTex);
	}
	if (bgfx::isValid(_ZShapeTex) && _ZShapeMade == _ZShapeData && _ZShapeMadeW == _ZShapeW && _ZShapeMadeH == _ZShapeH) {
		return true;
	}
	if (bgfx::isValid(_ZShapeTex)) {
		bgfx::destroy(_ZShapeTex);
	}
	_ZShapeTex = bgfx::createTexture2D(uint16_t(_ZShapeW), uint16_t(_ZShapeH), false, 1, bgfx::TextureFormat::R8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(_ZShapeData, uint32_t(_ZShapeW) * uint32_t(_ZShapeH)));
	_ZShapeMade = _ZShapeData;
	_ZShapeMadeW = _ZShapeW;
	_ZShapeMadeH = _ZShapeH;
	return bgfx::isValid(_ZShapeTex);
}


void Destroy_Hdr_Targets(void)
{
	if (bgfx::isValid(_EnergyFb)) {
		bgfx::TextureHandle const tex = bgfx::getTexture(_EnergyFb);
		if (bgfx::isValid(tex)) { g_bgfxHooks.Pre_Free_Texture(tex.idx); }
		bgfx::destroy(_EnergyFb);
		_EnergyFb = BGFX_INVALID_HANDLE;
	}
	for (int i = 0; i < BLOOM_LEVELS; ++i) {
		if (bgfx::isValid(_BloomFb[i])) {
			bgfx::TextureHandle const tex = bgfx::getTexture(_BloomFb[i]);
			if (bgfx::isValid(tex)) { g_bgfxHooks.Pre_Free_Texture(tex.idx); }
			bgfx::destroy(_BloomFb[i]);
			_BloomFb[i] = BGFX_INVALID_HANDLE;
		}
		_BloomW[i] = _BloomH[i] = 0;
	}
	if (bgfx::isValid(_BaseCopy)) {
		g_bgfxHooks.Pre_Free_Texture(_BaseCopy.idx);
		bgfx::destroy(_BaseCopy);
		_BaseCopy = BGFX_INVALID_HANDLE;
	}
	_HdrW = _HdrH = 0;
	_HdrN = 1;
	_HdrIdle = 0;
}


/// <summary>
/// The energy target (world size, RGBA16F: ten mantissa bits, so a flash's falloff shows no
/// steps), the four bloom levels (half, quarter, eighth, sixteenth; R11G11B10F where it can be a
/// render target, else RGBA16F: blurred, so fewer bits do) and the scene copy for the resolve.
/// The chain shares one padded extent so normalized resolve coordinates agree at every level. w and h are map
/// pixels; the energy and the copy have n pixels to each (sceneview.h), the levels, blurred, are sized by the map.
/// </summary>
bool Ensure_Hdr_Targets(int w, int h, int n)
{
	if (_HdrFailed || w <= 0 || h <= 0) {
		return false;
	}
	n = std::max(n, 1);
	int const limit = (int(bgfx::getCaps()->limits.maxTextureSize) / n) & ~((1 << BLOOM_LEVELS) - 1);
	if (w > limit || h > limit) return false;
	int const pad = std::max(128 / n, 1 << BLOOM_LEVELS) & ~((1 << BLOOM_LEVELS) - 1);
	w = std::min(limit, (w + pad - 1) / pad * pad);
	h = std::min(limit, (h + pad - 1) / pad * pad);
	if (n != _HdrN) {
		Destroy_Hdr_Targets();
	}
	bool const shrink = 3 * w <= 2 * _HdrW || 3 * h <= 2 * _HdrH;
	if (!shrink && _HdrW >= w && _HdrH >= h && bgfx::isValid(_EnergyFb) && bgfx::isValid(_BaseCopy)) {
		return true;
	}
	if (!shrink) {
		w = std::max(_HdrW, w);
		h = std::max(_HdrH, h);
	}
	Destroy_Hdr_Targets();
	if (!bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RGBA16F, BGFX_TEXTURE_RT)) {
		_HdrFailed = true;
		return false;
	}
	bgfx::TextureFormat::Enum fmt = bgfx::TextureFormat::RG11B10F;
	if (!bgfx::isTextureValid(0, false, 1, fmt, BGFX_TEXTURE_RT)) {
		fmt = bgfx::TextureFormat::RGBA16F;
	}
	uint64_t const rt = BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	_EnergyFb = bgfx::createFrameBuffer(uint16_t(w * n), uint16_t(h * n), bgfx::TextureFormat::RGBA16F, rt);
	int lw = w;
	int lh = h;
	bool ok = bgfx::isValid(_EnergyFb);
	for (int i = 0; i < BLOOM_LEVELS && ok; ++i) {
		lw = std::max(1, (lw + 1) / 2);
		lh = std::max(1, (lh + 1) / 2);
		_BloomFb[i] = bgfx::createFrameBuffer(uint16_t(lw), uint16_t(lh), fmt, rt);
		_BloomW[i] = lw;
		_BloomH[i] = lh;
		ok = bgfx::isValid(_BloomFb[i]);
	}
	if (ok) {
		_BaseCopy = bgfx::createTexture2D(uint16_t(w * n), uint16_t(h * n), false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		ok = bgfx::isValid(_BaseCopy);
	}
	if (!ok) {
		Destroy_Hdr_Targets();
		_HdrFailed = true;
		return false;
	}
	_HdrW = w;
	_HdrH = h;
	_HdrN = n;
	return true;
}


/// <summary>
/// One quad covering a whole target of the given size, in the light vertex layout.
/// </summary>
bool Submit_Full_Quad(bgfx::ViewId view, bgfx::ProgramHandle prog, uint64_t state, int w, int h)
{
	if (TransientBuf::Avail_Vertices(4, _Layout) < 4 || TransientBuf::Avail_Indices(6) < 6) {
		return false;
	}
	bgfx::TransientVertexBuffer tvb;
	bgfx::TransientIndexBuffer tib;
	bgfx::allocTransientVertexBuffer(&tvb, 4, _Layout);
	bgfx::allocTransientIndexBuffer(&tib, 6);
	LightVertex * v = reinterpret_cast<LightVertex *>(tvb.data);
	float const x1 = float(w);
	float const y1 = float(h);
	v[0] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	v[1] = { x1, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	v[2] = { x1, y1, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	v[3] = { 0.0f, y1, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
	idx[0] = 0; idx[1] = 1; idx[2] = 2; idx[3] = 0; idx[4] = 2; idx[5] = 3;
	bgfx::setVertexBuffer(0, &tvb);
	bgfx::setIndexBuffer(&tib);
	bgfx::setState(state);
	bgfx::submit(view, prog);
	return true;
}

}	// namespace


bool GpuLight_Init(void)
{
	if (_Ready) {
		return true;
	}
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
	_Layout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float)
		.end();

	bgfx::Caps const * caps = bgfx::getCaps();
	if (caps == nullptr || (caps->formats[bgfx::TextureFormat::RGBA32F] & BGFX_CAPS_FORMAT_TEXTURE_2D) == 0) {
		return false;
	}
	_DataRowsMax = std::clamp(int(caps->limits.maxTextureSize), DATA_ROWS_FIRST, DATA_ROWS_LIMIT);

	bgfx::ShaderHandle vs = Load_Embedded_Shader(
		vs_glow_dxbc, sizeof(vs_glow_dxbc),
		vs_glow_dxil, sizeof(vs_glow_dxil),
		vs_glow_spv, sizeof(vs_glow_spv));
	bgfx::ShaderHandle fs = Load_Embedded_Shader(
		fs_worldlight_dxbc, sizeof(fs_worldlight_dxbc),
		fs_worldlight_dxil, sizeof(fs_worldlight_dxil),
		fs_worldlight_spv, sizeof(fs_worldlight_spv));
	if (!bgfx::isValid(vs) || !bgfx::isValid(fs)) {
		if (bgfx::isValid(vs)) bgfx::destroy(vs);
		if (bgfx::isValid(fs)) bgfx::destroy(fs);
		return false;
	}
	_Program = bgfx::createProgram(vs, fs, true);
	if (!bgfx::isValid(_Program)) {
		return false;
	}
#if OPENTS_GPU_WORLDLIGHT_NOFACE_SHADER
	{
		bgfx::ShaderHandle nvs = Load_Embedded_Shader(
			vs_glow_dxbc, sizeof(vs_glow_dxbc),
			vs_glow_dxil, sizeof(vs_glow_dxil),
			vs_glow_spv, sizeof(vs_glow_spv));
		bgfx::ShaderHandle nfs = Load_Embedded_Shader(
			fs_worldlight_noface_dxbc, sizeof(fs_worldlight_noface_dxbc),
			fs_worldlight_noface_dxil, sizeof(fs_worldlight_noface_dxil),
			fs_worldlight_noface_spv, sizeof(fs_worldlight_noface_spv));
		if (bgfx::isValid(nvs) && bgfx::isValid(nfs)) {
			_NoFaceProgram = bgfx::createProgram(nvs, nfs, true);
		} else {
			if (bgfx::isValid(nvs)) bgfx::destroy(nvs);
			if (bgfx::isValid(nfs)) bgfx::destroy(nfs);
		}
	}
#endif
#if OPENTS_GPU_WORLDLIGHT_SOFT_SHADER
	{
		bgfx::ShaderHandle svs = Load_Embedded_Shader(
			vs_glow_dxbc, sizeof(vs_glow_dxbc),
			vs_glow_dxil, sizeof(vs_glow_dxil),
			vs_glow_spv, sizeof(vs_glow_spv));
		bgfx::ShaderHandle sfs = Load_Embedded_Shader(
			fs_worldlight_soft_dxbc, sizeof(fs_worldlight_soft_dxbc),
			fs_worldlight_soft_dxil, sizeof(fs_worldlight_soft_dxil),
			fs_worldlight_soft_spv, sizeof(fs_worldlight_soft_spv));
		if (bgfx::isValid(svs) && bgfx::isValid(sfs)) {
			_SoftProgram = bgfx::createProgram(svs, sfs, true);
		} else {
			if (bgfx::isValid(svs)) bgfx::destroy(svs);
			if (bgfx::isValid(sfs)) bgfx::destroy(sfs);
		}
	}
#endif
	_DataSampler = bgfx::createUniform("s_wlData", bgfx::UniformType::Sampler);
	_DepthSampler = bgfx::createUniform("s_wlDepth", bgfx::UniformType::Sampler);
	_ColorSampler = bgfx::createUniform("s_wlColor", bgfx::UniformType::Sampler);
	_ViewParams = bgfx::createUniform("u_wlView", bgfx::UniformType::Vec4);
	_ProjParams = bgfx::createUniform("u_wlProj", bgfx::UniformType::Vec4);
	_DataParams = bgfx::createUniform("u_wlData", bgfx::UniformType::Vec4);
	_ModeParams = bgfx::createUniform("u_wlMode", bgfx::UniformType::Vec4);
	_OccSampler = bgfx::createUniform("s_wlOcc", bgfx::UniformType::Sampler);
	_OccParams = bgfx::createUniform("u_wlOcc", bgfx::UniformType::Vec4);
	_ShadParams = bgfx::createUniform("u_wlShad", bgfx::UniformType::Vec4);
	_Shad2Params = bgfx::createUniform("u_wlShad2", bgfx::UniformType::Vec4);
	_WaterParams = bgfx::createUniform("u_wlWater", bgfx::UniformType::Vec4);
	_PaveParams = bgfx::createUniform("u_wlPave", bgfx::UniformType::Vec4);
	_WaveParams = bgfx::createUniform("u_wlWave", bgfx::UniformType::Vec4, 5);
	_SeaParams = bgfx::createUniform("u_wlSea", bgfx::UniformType::Vec4, 4);
	_DispSampler = bgfx::createUniform("s_wlDisp", bgfx::UniformType::Sampler);
	_DispParams = bgfx::createUniform("u_wlDisp", bgfx::UniformType::Vec4);
	_PuddleParams = bgfx::createUniform("u_wlPuddle", bgfx::UniformType::Vec4);
	_FieldSampler = bgfx::createUniform("s_wlField", bgfx::UniformType::Sampler);
	_CastParams = bgfx::createUniform("u_wlCast", bgfx::UniformType::Vec4);
	_Cast2Params = bgfx::createUniform("u_wlCast2", bgfx::UniformType::Vec4);
	_AtlasSampler = bgfx::createUniform("s_wlAtlas", bgfx::UniformType::Sampler);
	_BldParams = bgfx::createUniform("u_wlBld", bgfx::UniformType::Vec4);
	_Bld2Params = bgfx::createUniform("u_wlBld2", bgfx::UniformType::Vec4);
	_GeomSampler = bgfx::createUniform("s_wlGeom", bgfx::UniformType::Sampler);
	_MatParams = bgfx::createUniform("u_wlMat", bgfx::UniformType::Vec4, 6);
	_VoxParams = bgfx::createUniform("u_wlVox", bgfx::UniformType::Vec4, 3);
	_PoolParams = bgfx::createUniform("u_wlPool", bgfx::UniformType::Vec4);
	_TowerParams = bgfx::createUniform("u_wlTower", bgfx::UniformType::Vec4);
	_LookParams = bgfx::createUniform("u_wlLook", bgfx::UniformType::Vec4);
	_LampParams = bgfx::createUniform("u_wlLamp", bgfx::UniformType::Vec4, 4);
	_ZShapeSampler = bgfx::createUniform("s_wlZShape", bgfx::UniformType::Sampler);
	_ZShapeParams = bgfx::createUniform("u_wlZShape", bgfx::UniformType::Vec4);
	_Tower2Params = bgfx::createUniform("u_wlTower2", bgfx::UniformType::Vec4);
	_LowParams = bgfx::createUniform("u_wlLow", bgfx::UniformType::Vec4);

	// Simulated HDR and bloom: optional; without them the FLASH list blends as before.
	{
		bgfx::ShaderHandle bvs = Load_Embedded_Shader(
			vs_glow_dxbc, sizeof(vs_glow_dxbc),
			vs_glow_dxil, sizeof(vs_glow_dxil),
			vs_glow_spv, sizeof(vs_glow_spv));
		bgfx::ShaderHandle bfs = Load_Embedded_Shader(
			fs_hdrbloom_dxbc, sizeof(fs_hdrbloom_dxbc),
			fs_hdrbloom_dxil, sizeof(fs_hdrbloom_dxil),
			fs_hdrbloom_spv, sizeof(fs_hdrbloom_spv));
		if (bgfx::isValid(bvs) && bgfx::isValid(bfs)) {
			_BloomProg = bgfx::createProgram(bvs, bfs, true);
		} else {
			if (bgfx::isValid(bvs)) bgfx::destroy(bvs);
			if (bgfx::isValid(bfs)) bgfx::destroy(bfs);
		}
		bgfx::ShaderHandle rvs = Load_Embedded_Shader(
			vs_glow_dxbc, sizeof(vs_glow_dxbc),
			vs_glow_dxil, sizeof(vs_glow_dxil),
			vs_glow_spv, sizeof(vs_glow_spv));
		bgfx::ShaderHandle rfs = Load_Embedded_Shader(
			fs_hdrresolve_dxbc, sizeof(fs_hdrresolve_dxbc),
			fs_hdrresolve_dxil, sizeof(fs_hdrresolve_dxil),
			fs_hdrresolve_spv, sizeof(fs_hdrresolve_spv));
		if (bgfx::isValid(rvs) && bgfx::isValid(rfs)) {
			_ResolveProg = bgfx::createProgram(rvs, rfs, true);
		} else {
			if (bgfx::isValid(rvs)) bgfx::destroy(rvs);
			if (bgfx::isValid(rfs)) bgfx::destroy(rfs);
		}
		_BloomSampler = bgfx::createUniform("s_hbSrc", bgfx::UniformType::Sampler);
		_BloomAuxSampler = bgfx::createUniform("s_hbAux", bgfx::UniformType::Sampler);
		_BloomMode = bgfx::createUniform("u_hbMode", bgfx::UniformType::Vec4);
		_BloomSize = bgfx::createUniform("u_hbSize", bgfx::UniformType::Vec4);
		_GodRayProj = bgfx::createUniform("u_grProj", bgfx::UniformType::Vec4);
		_GodRaySun = bgfx::createUniform("u_grSun", bgfx::UniformType::Vec4);
		_GodRayColor = bgfx::createUniform("u_grColor", bgfx::UniformType::Vec4);
		_BaseSampler = bgfx::createUniform("s_hrBase", bgfx::UniformType::Sampler);
		_EnergySampler = bgfx::createUniform("s_hrEnergy", bgfx::UniformType::Sampler);
		_BloomTexSampler = bgfx::createUniform("s_hrBloom", bgfx::UniformType::Sampler);
		_ResolveView = bgfx::createUniform("u_hrView", bgfx::UniformType::Vec4);
		_ResolveRect = bgfx::createUniform("u_hrRect", bgfx::UniformType::Vec4);
		_ResolveTone = bgfx::createUniform("u_hrTone", bgfx::UniformType::Vec4);
		_ResolveMode = bgfx::createUniform("u_hrMode", bgfx::UniformType::Vec4);
	}
	// The data texture (4 MB of GPU memory at first, doubled when a frame needs more rows) is made at the
	// first submit with lights in view, the occluder map with it, the HDR targets at the first present
	// with a flash in view.
	_Ready = true;
	return true;
#else
	return false;
#endif
}


void GpuLight_Shutdown(void)
{
	if (bgfx::isValid(_Program)) { bgfx::destroy(_Program); _Program = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_NoFaceProgram)) { bgfx::destroy(_NoFaceProgram); _NoFaceProgram = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_SoftProgram)) { bgfx::destroy(_SoftProgram); _SoftProgram = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_DataSampler)) { bgfx::destroy(_DataSampler); _DataSampler = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_DepthSampler)) { bgfx::destroy(_DepthSampler); _DepthSampler = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_ColorSampler)) { bgfx::destroy(_ColorSampler); _ColorSampler = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_ViewParams)) { bgfx::destroy(_ViewParams); _ViewParams = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_ProjParams)) { bgfx::destroy(_ProjParams); _ProjParams = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_DataParams)) { bgfx::destroy(_DataParams); _DataParams = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_ModeParams)) { bgfx::destroy(_ModeParams); _ModeParams = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_DataTex)) { bgfx::destroy(_DataTex); _DataTex = BGFX_INVALID_HANDLE; }
	_DataRows = 0;
	bgfx::UniformHandle * uniforms[] = { &_OccSampler, &_OccParams, &_ShadParams, &_Shad2Params, &_BloomSampler, &_BloomAuxSampler, &_BloomMode, &_BloomSize,
		&_GodRayProj, &_GodRaySun, &_GodRayColor,
		&_BaseSampler, &_EnergySampler, &_BloomTexSampler, &_ResolveView, &_ResolveRect, &_ResolveTone, &_ResolveMode, &_WaterParams, &_PaveParams,
		&_WaveParams, &_SeaParams, &_DispSampler, &_DispParams, &_PuddleParams, &_FieldSampler, &_CastParams, &_Cast2Params, &_AtlasSampler, &_BldParams, &_Bld2Params,
		&_GeomSampler, &_MatParams, &_VoxParams, &_PoolParams, &_TowerParams, &_LampParams, &_LookParams,
		&_ZShapeSampler, &_ZShapeParams, &_Tower2Params, &_LowParams };
	for (bgfx::UniformHandle * u : uniforms) {
		if (bgfx::isValid(*u)) { bgfx::destroy(*u); *u = BGFX_INVALID_HANDLE; }
	}
	if (bgfx::isValid(_OccTex)) { bgfx::destroy(_OccTex); _OccTex = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_GodRayMapTex)) { bgfx::destroy(_GodRayMapTex); _GodRayMapTex = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_GodRayFb)) { bgfx::destroy(_GodRayFb); _GodRayFb = BGFX_INVALID_HANDLE; }
	_GodRayW = _GodRayH = 0;
	_GodRayMapValid = false;
	_GodRayMapDirty = true;
	_GodRayMapStretch = -1.0f;
	_GodRayFailed = false;
	_GodRayDrawn = false;
	if (bgfx::isValid(_ZShapeTex)) { bgfx::destroy(_ZShapeTex); _ZShapeTex = BGFX_INVALID_HANDLE; }
	_ZShapeMade = nullptr;
	if (bgfx::isValid(_BloomProg)) { bgfx::destroy(_BloomProg); _BloomProg = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_ResolveProg)) { bgfx::destroy(_ResolveProg); _ResolveProg = BGFX_INVALID_HANDLE; }
	Destroy_Hdr_Targets();
	_HdrFailed = false;
	_Ready = false;
	GpuLight_Clear();
	std::vector<float>().swap(_Staging);
	// The occluder map's CPU copy is kept (tactical.cpp maintains it); the texture is remade
	// and uploaded whole at the next submit.
}


uint16_t * GpuLight_Occluders(void)
{
	if (_OccCpu.empty()) {
		_OccCpu.assign(size_t(GPU_LIGHT_OCC_W) * size_t(GPU_LIGHT_OCC_H), 0);
	}
	return _OccCpu.data();
}


uint16_t * GpuLight_Tower_Occluders(void)
{
	if (_OccTowerCpu.empty()) {
		_OccTowerCpu.assign(size_t(GPU_LIGHT_OCC_W) * size_t(GPU_LIGHT_OCC_H), 0);
	}
	return _OccTowerCpu.data();
}


uint16_t * GpuLight_Ground_Occluders(void)
{
	if (_OccGroundCpu.empty()) {
		_OccGroundCpu.assign(size_t(GPU_LIGHT_OCC_W) * size_t(GPU_LIGHT_OCC_H), 0);
	}
	return _OccGroundCpu.data();
}


uint16_t * GpuLight_Low_Occluders(void)
{
	if (_OccLowCpu.empty()) {
		_OccLowCpu.assign(size_t(GPU_LIGHT_OCC_W) * size_t(GPU_LIGHT_OCC_H), 0);
	}
	return _OccLowCpu.data();
}


void GpuLight_Set_Debug(int mode)
{
	_DebugMode = mode;
}


void GpuLight_Occluders_Changed(int x0, int y0, int x1, int y1)
{
	x0 = std::clamp(x0, 0, GPU_LIGHT_OCC_W);
	y0 = std::clamp(y0, 0, GPU_LIGHT_OCC_H);
	x1 = std::clamp(x1, 0, GPU_LIGHT_OCC_W);
	y1 = std::clamp(y1, 0, GPU_LIGHT_OCC_H);
	if (x0 >= x1 || y0 >= y1) {
		return;
	}
	if (!_GodRayMapDirty) {
		_RayDirty[0] = x0;
		_RayDirty[1] = y0;
		_RayDirty[2] = x1;
		_RayDirty[3] = y1;
	} else {
		_RayDirty[0] = std::min(_RayDirty[0], x0);
		_RayDirty[1] = std::min(_RayDirty[1], y0);
		_RayDirty[2] = std::max(_RayDirty[2], x1);
		_RayDirty[3] = std::max(_RayDirty[3], y1);
	}
	_GodRayMapDirty = true;
	for (auto & changed : _OccChanged) {
		bool const none = changed[0] >= changed[2] || changed[1] >= changed[3];
		changed[0] = none ? x0 : std::min(changed[0], x0);
		changed[1] = none ? y0 : std::min(changed[1], y0);
		changed[2] = none ? x1 : std::max(changed[2], x1);
		changed[3] = none ? y1 : std::max(changed[3], y1);
	}
	if (_OccDirty[0] >= _OccDirty[2] || _OccDirty[1] >= _OccDirty[3]) {
		_OccDirty[0] = x0;
		_OccDirty[1] = y0;
		_OccDirty[2] = x1;
		_OccDirty[3] = y1;
		return;
	}
	_OccDirty[0] = std::min(_OccDirty[0], x0);
	_OccDirty[1] = std::min(_OccDirty[1], y0);
	_OccDirty[2] = std::max(_OccDirty[2], x1);
	_OccDirty[3] = std::max(_OccDirty[3], y1);
}


bool GpuLight_Take_Occluders_Changed(GpuLightOccReader reader, int rect[4])
{
	int (& changed)[4] = _OccChanged[reader];
	if (changed[0] >= changed[2] || changed[1] >= changed[3]) {
		return false;
	}
	for (int i = 0; i < 4; ++i) {
		rect[i] = changed[i];
	}
	changed[0] = changed[2] = 0;
	return true;
}


void GpuLight_Drop_Occluders(void)
{
	if (bgfx::isValid(_OccTex)) { bgfx::destroy(_OccTex); _OccTex = BGFX_INVALID_HANDLE; }
	if (bgfx::isValid(_GodRayMapTex)) { bgfx::destroy(_GodRayMapTex); _GodRayMapTex = BGFX_INVALID_HANDLE; }
	std::vector<uint16_t>().swap(_OccCpu);
	std::vector<uint16_t>().swap(_OccTowerCpu);
	std::vector<uint16_t>().swap(_OccGroundCpu);
	std::vector<uint16_t>().swap(_OccLowCpu);
	std::vector<uint16_t>().swap(_OccUpload);
	std::vector<float>().swap(_GodRayS);
	std::vector<float>().swap(_GodRayE);
	std::memset(_OccChanged, 0, sizeof(_OccChanged));
	std::memset(_OccDirty, 0, sizeof(_OccDirty));
	_OccReady = false;
	_GodRayMapValid = false;
	_GodRayMapDirty = true;
}


void GpuLight_Occluders_Set_Ready(bool ready)
{
	_OccReady = ready;
}


bool GpuLight_Get_Occluder_Texture(uint16_t * idx)
{
	if (!_Ready || !_OccReady || !Ensure_Occluders()) {
		return false;
	}
	if (idx != nullptr) {
		*idx = _OccTex.idx;
	}
	return true;
}


bool GpuLight_Is_Available(void)
{
	return _Ready;
}


void GpuLight_Begin_Frame(GpuLightView const & view)
{
	FrameProf::Scope prof(FrameProf::S_Light_Begin);
	_View = view;
	for (int li = 0; li < GPU_LIGHT_LISTS; ++li) {
		_Lights[li].clear();
		_Tiles[li].clear();
	}
	_Staged = false;
	_Casters.clear();
	_CastOn = false;
	_Buildings.clear();
	_BldOn = false;
	_ZShapeData = nullptr;		// Set again by GpuLight_End_Frame from the body keys; the texture is kept.
}


void GpuLight_Add_Building(float corner_x, float corner_y, int cells_w, int cells_h, float base_z, float art_h,
	void const * owner, float const body_box[4], float body_h, float const * roof, int roof_n, float roof_b0, float render_top)
{
	if (_Ready && int(_Buildings.size()) >= GpuLightLook::BLD_MAX) {
		_Loss.BuildingsRefused++;
	}
	if (!_Ready || int(_Buildings.size()) >= GpuLightLook::BLD_MAX || cells_w <= 0 || cells_h <= 0 || _View.ZPixPerLepton <= 0.0f) {
		return;
	}
	float const r2 = 0.70710678f;
	float const x0 = corner_x;
	float const y0 = corner_y;
	float const x1 = corner_x + 256.0f * float(cells_w);
	float const y1 = corner_y + 256.0f * float(cells_h);
	// Across the screen (lat) and into it (dep), leptons: the footprint's ranges and centre.
	float const lat_min = (x0 - y1) * r2;
	float const lat_max = (x1 - y0) * r2;
	float const dep_min = (x0 + y0) * r2;
	float const dep_max = (x1 + y1) * r2;
	float const lat_c = (lat_min + lat_max) * 0.5f;
	float const dep_c = (dep_min + dep_max) * 0.5f;
	float const half_lat = std::max((lat_max - lat_min) * 0.5f, 1.0f);
	float const zpx = _View.ZPixPerLepton;
	float const height = std::max(art_h, 50.0f);
	float const front_row = (x1 + y1) * ISO_Y - float(_View.TacPixelY) - base_z * zpx;
	float const top_row = (x0 + y0) * ISO_Y - float(_View.TacPixelY) - (base_z + height) * zpx;
	float const span = std::max(front_row - top_row, 4.0f);
	float const m = GpuLightLook::BLD_MARGIN;
	float const sx0 = (lat_min - m) / r2 * ISO_X - float(_View.TacPixelX);
	float const sx1 = (lat_max + m) / r2 * ISO_X - float(_View.TacPixelX);
	float const sy0 = std::min(top_row - span * 0.5f, render_top - GpuLightLook::BLD_EDGE_PX);		// Art and upper building anims (e.g. GARADR_A) may stand higher than Height=.
	float const sy1 = front_row + GpuLightLook::BLD_EDGE_PX * 2.0f;
	if (sx1 < 0.0f || sy1 < 0.0f || sx0 > float(_View.Width) || sy0 > float(_View.Height)) {
		return;
	}
	BuildingRec b;
	/*
	 * Texel 4: the body's depth key and z-shape origin (0 until GpuLight_Set_Building_Body), the body box's height.
	 * Texel 6: the roof profile's first texel (set when staged; -1 none), the first column's view ray X - Y, the count.
	 */
	float const t[BLD_TEXELS][4] = {
		{ lat_c, half_lat, front_row, span },
		{ lat_min - m, lat_max + m, dep_min - 64.0f, dep_max + 96.0f },
		{ base_z, sx0, sx1, sy0 },
		{ dep_c, height, sy1, 128.0f * float(cells_w) },
		{ (owner != nullptr) ? 0.0f : -1.0f, 0.0f, 0.0f, std::max(body_h, 1.0f) },
		{ body_box[0], body_box[1], body_box[2], body_box[3] },
		{ -1.0f, roof_b0, 0.0f, 0.0f }
	};
	std::memcpy(b.T, t, sizeof(t));
	b.X0 = int(std::floor(sx0));
	b.Y0 = int(std::floor(sy0));
	b.X1 = int(std::ceil(sx1)) + 1;
	b.Y1 = int(std::ceil(sy1)) + 1;
	b.Owner = owner;
	b.Roof = (roof != nullptr && roof_n > 0) ? roof : nullptr;
	b.RoofN = (b.Roof != nullptr) ? roof_n : 0;
	_Buildings.push_back(b);
}


void GpuLight_Set_Building_Body(void const * owner, int key, int zox, int zoy, unsigned char const * zshape, int zshape_w, int zshape_h)
{
	if (owner == nullptr || zshape == nullptr || zshape_w <= 0 || zshape_h <= 0 || key <= 0) {
		return;
	}
	if (int(_PendingBodies.size()) >= PENDING_BODIES_MAX) {
		_PendingBodies.clear();		// No End_Frame took them for a long while: all stale.
	}
	_PendingBodies.push_back(PendingBody{ owner, key, zox, zoy, zshape, zshape_w, zshape_h });
}


void GpuLight_Get_Roof_Stats(GpuLightRoofStats & out)
{
	out = _RoofStats;
}


void GpuLight_Take_Loss_Stats(GpuLightLossStats & out)
{
	out = _Loss;
	out.DataRowsHeld = _DataRows;
	out.DataRowsMax = _DataRowsMax;
	_Loss = GpuLightLossStats();
}


int GpuLight_Add(int list, GpuWorldLight const & light)
{
	if (list < 0 || list >= GPU_LIGHT_LISTS) {
		return -1;
	}
	if (light.R <= 0.0f && light.G <= 0.0f && light.B <= 0.0f) {
		return -1;
	}
	if (int(_Lights[0].size() + _Lights[1].size()) >= GPU_LIGHT_MAX) {
		_Loss.Refused[list]++;
		return -1;
	}
	// The WORLD list is gathered first; the last places are kept for the FLASH list.
	if (list == GPU_LIGHT_WORLD && int(_Lights[GPU_LIGHT_WORLD].size()) >= GPU_LIGHT_MAX - GPU_LIGHT_FLASH_RESERVE) {
		_Loss.Refused[list]++;
		return -1;
	}
	_Lights[list].push_back(light);
	// A flash lights what stands round it up its height (a cliff face beside a blast), not a ball's worth of it.
	if (list == GPU_LIGHT_FLASH && light.Kind == GPU_LIGHT_POINT) {
		GpuWorldLight & flash = _Lights[list].back();
		flash.KZ = std::min(light.KZ, GpuLightLook::FLASH_VERTICAL);
		if ((flash.Flags & GPU_LIGHT_SHADOW) && flash.ShadowZ <= flash.Z) {
			flash.ShadowZ = flash.Z + GpuLightLook::SHADOW_FLASH_LIFT;
		}
	}
	// Muzzle flashes, explosions and the other transient glows follow the Developer page's combat scale.
	float const combat = list == GPU_LIGHT_FLASH ? Dev_Look(DEVLOOK_COMBAT) : 1.0f;
	if (combat != 1.0f) {
		GpuWorldLight & added = _Lights[list].back();
		added.R = std::min(added.R * combat, std::max(added.R, 1.0f));
		added.G = std::min(added.G * combat, std::max(added.G, 1.0f));
		added.B = std::min(added.B * combat, std::max(added.B, 1.0f));
	}
	return int(_Lights[list].size()) - 1;
}


void GpuLight_Add_Caster(GpuLightCaster const & caster)
{
	if (_Ready && caster.Light >= 0 && int(_Casters.size()) >= GpuLightLook::CAST_MAX) {
		_Loss.CastersDropped++;
	}
	if (!_Ready || caster.Light < 0 || caster.Strength <= 0.0f || caster.MaxLen <= 0.0f
		|| int(_Casters.size()) >= GpuLightLook::CAST_MAX) {
		return;
	}
	_Casters.push_back(caster);
}


/// <summary>
/// Bins this frame's unit shadows into the WORLD list's tiles (by the screen box their shadow can
/// reach), sorted by light so the shader walks them alongside its light loop, and appends their
/// records and tile entries to the staged light data (uploaded at the next submit). A caster
/// outside every lit tile is dropped: its light reaches none of its shadow.
/// </summary>
void GpuLight_Finish_Casters(void)
{
	_CastOn = false;
	if (_Casters.empty()) {
		return;
	}
	std::vector<TileRun> const & runs = _Tiles[GPU_LIGHT_WORLD];
	int const world_lights = int(_Lights[GPU_LIGHT_WORLD].size());
	if (!_Ready || !_Staged || runs.empty() || _View.Width <= 0 || _View.Height <= 0 || _View.ZPixPerLepton <= 0.0f) {
		_Casters.clear();
		return;
	}
	std::stable_sort(_Casters.begin(), _Casters.end(), [](GpuLightCaster const & a, GpuLightCaster const & b) { return a.Light < b.Light; });

	int const tw = (_View.Width + GPU_LIGHT_TILE - 1) / GPU_LIGHT_TILE;
	int const th = (_View.Height + GPU_LIGHT_TILE - 1) / GPU_LIGHT_TILE;
	int const tiles = tw * th;
	static std::vector<uint8_t> lit;
	lit.assign(size_t(tiles), 0);
	for (TileRun const & r : runs) {
		lit[size_t(r.TY * tw + r.TX)] = 1;
	}

	struct Box { int X0, Y0, X1, Y1; };
	static std::vector<Box> boxes;
	boxes.resize(_Casters.size());
	_CastCount.assign(size_t(tiles), 0);
	float const zpx = _View.ZPixPerLepton;
	auto project = [&](float x, float y, float z, float & sx, float & sy) {
		sx = (x - y) * ISO_X - float(_View.TacPixelX);
		sy = (x + y) * ISO_Y - float(_View.TacPixelY) - z * zpx;
	};
	for (size_t i = 0; i < _Casters.size(); ++i) {
		GpuLightCaster const & c = _Casters[i];
		Box & b = boxes[i];
		b.X0 = b.Y0 = 0;
		b.X1 = b.Y1 = -1;
		if (c.Light >= world_lights) {
			continue;
		}
		float dx = c.GX - c.SX;
		float dy = c.GY - c.SY;
		float const dist = std::max(std::sqrt(dx * dx + dy * dy), 1.0f);
		dx /= dist;
		dy /= dist;
		float w0 = c.AX;
		if (c.Shape == GPU_CAST_OUTLINE) {
			float gsx, gsy;
			project(c.GX, c.GY, c.GZ, gsx, gsy);
			w0 = std::max(std::fabs(c.OX - gsx), std::fabs(c.OX + c.W - gsx)) / PX_PER_LEPTON_X;
		}
		float const w1 = std::min(w0 * (1.0f + c.MaxLen / dist), w0 * 4.0f);
		float const px[4] = { c.GX - dy * w0, c.GX + dy * w0, c.GX + dx * c.MaxLen - dy * w1, c.GX + dx * c.MaxLen + dy * w1 };
		float const py[4] = { c.GY + dx * w0, c.GY - dx * w0, c.GY + dy * c.MaxLen + dx * w1, c.GY + dy * c.MaxLen - dx * w1 };
		float fx0 = 1.0e9f, fy0 = 1.0e9f, fx1 = -1.0e9f, fy1 = -1.0e9f;
		for (int k = 0; k < 4; ++k) {
			float sx, sy;
			project(px[k], py[k], c.GZ, sx, sy);
			fx0 = std::min(fx0, sx);
			fx1 = std::max(fx1, sx);
			fy0 = std::min(fy0, sy);
			fy1 = std::max(fy1, sy);
		}
		// Raised receivers (facades, slopes) sit higher on the screen than the ground under them.
		fy0 -= 64.0f;
		fy1 += 16.0f;
		fx0 -= 4.0f;
		fx1 += 4.0f;
		b.X0 = std::clamp(int(std::floor(fx0)), 0, _View.Width) / GPU_LIGHT_TILE;
		b.Y0 = std::clamp(int(std::floor(fy0)), 0, _View.Height) / GPU_LIGHT_TILE;
		b.X1 = (std::clamp(int(std::ceil(fx1)), 0, _View.Width) + GPU_LIGHT_TILE - 1) / GPU_LIGHT_TILE;
		b.Y1 = (std::clamp(int(std::ceil(fy1)), 0, _View.Height) + GPU_LIGHT_TILE - 1) / GPU_LIGHT_TILE;
		for (int ty = b.Y0; ty < b.Y1; ++ty) {
			for (int tx = b.X0; tx < b.X1; ++tx) {
				size_t const t = size_t(ty * tw + tx);
				if (lit[t]) {
					_CastCount[t] = std::min(_CastCount[t] + 1, GpuLightLook::CAST_MAX_PER_TILE);
				}
			}
		}
	}

	_CastFirst.assign(size_t(tiles), 0);
	int total = 0;
	for (int t = 0; t < tiles; ++t) {
		_CastFirst[size_t(t)] = total;
		total += _CastCount[size_t(t)];
	}
	if (total == 0) {
		_Casters.clear();
		return;
	}
	bool bumped_caster_tier = false;
	for (TileRun & r : _Tiles[GPU_LIGHT_WORLD]) {
		if (r.Tier == 0 && _CastCount[size_t(r.TY * tw + r.TX)] > 0) {
			r.Tier = 1;
			bumped_caster_tier = true;
		}
	}
	if (bumped_caster_tier) {
		std::stable_sort(_Tiles[GPU_LIGHT_WORLD].begin(), _Tiles[GPU_LIGHT_WORLD].end(),
			[](TileRun const & a, TileRun const & b) { return a.Tier < b.Tier; });
	}
	int const ncast = int(_Casters.size());
	int const cast_base = _StagedRows * DATA_W;
	int const cast_end = cast_base + ncast * CAST_TEXELS;
	int const index_base = ((cast_end + DATA_W - 1) / DATA_W) * DATA_W;
	int const rows = (index_base + (total + 1) / 2 + DATA_W - 1) / DATA_W;
	if (rows > _DataRowsMax) {
		_Loss.CastersDropped += ncast;
		_Casters.clear();		// No room this frame (only with the data texture at the device's largest size).
		return;
	}
	size_t const cast_staged_floats = size_t(rows) * size_t(DATA_W) * 4u;
	if (_Staging.size() < cast_staged_floats) {
		_Staging.resize(cast_staged_floats);
	}
	for (int i = 0; i < ncast; ++i) {
		GpuLightCaster const & c = _Casters[size_t(i)];
		float const t[CAST_TEXELS][4] = {
			{ c.GX, c.GY, c.GZ, float(c.Light) },
			{ c.SX, c.SY, c.SZ, std::clamp(c.Strength, 0.0f, 1.0f) },
			{ c.AX, c.AY, c.W, c.H },
			{ c.OX, c.OY, c.MaxLen, float(c.Shape) }
		};
		std::memcpy(_Staging.data() + size_t(cast_base + i * CAST_TEXELS) * 4u, t, sizeof(t));
	}
	if (index_base > cast_end) {
		std::memset(_Staging.data() + size_t(cast_end) * 4u, 0, size_t(index_base - cast_end) * 4u * sizeof(float));
	}
	static std::vector<int> fill;
	fill.assign(size_t(tiles), 0);
	float * idx = _Staging.data() + size_t(index_base) * 4u;
	for (int i = 0; i < ncast; ++i) {
		Box const & b = boxes[size_t(i)];
		for (int ty = b.Y0; ty < b.Y1; ++ty) {
			for (int tx = b.X0; tx < b.X1; ++tx) {
				size_t const t = size_t(ty * tw + tx);
				if (lit[t] && fill[t] < _CastCount[t]) {
					size_t const slot = size_t(_CastFirst[t] + fill[t]);
					idx[slot * 2u + 0u] = float(_Casters[size_t(i)].Light);
					idx[slot * 2u + 1u] = float(i);
					fill[t]++;
				}
			}
		}
	}
	size_t const cidx_end_floats = size_t(index_base) * 4u + size_t(total) * 2u;
	if (cast_staged_floats > cidx_end_floats) {
		std::memset(_Staging.data() + cidx_end_floats, 0, (cast_staged_floats - cidx_end_floats) * sizeof(float));
	}
	_StagedRows = rows;
	_DataDirty = true;
	_CastTW = tw;
	_CastBase = cast_base;
	_CastIndexBase = index_base;
	_CastOn = true;
	_Casters.clear();
}


int GpuLight_Count(int list)
{
	return (list >= 0 && list < GPU_LIGHT_LISTS) ? int(_Lights[list].size()) : 0;
}


void GpuLight_Clear(void)
{
	for (int li = 0; li < GPU_LIGHT_LISTS; ++li) {
		_Lights[li].clear();
		_Tiles[li].clear();
	}
	_Staged = false;
	_DataDirty = false;
	_Casters.clear();
	_CastOn = false;
	_Buildings.clear();
	_BldOn = false;
	_PendingBodies.clear();
	_GodRays.Active = false;
	_GodRayDrawn = false;
}


/// <summary>
/// Gives this frame's records the body keys handed in since the last End (the last one per owner wins), forgets the
/// keys, and counts records, keys and the pools that reach owned records for the [GPULIGHT_ROOF] line.
/// </summary>
static void Match_Pending_Bodies(void)
{
	GpuLightRoofStats & s = _RoofStats;
	s = GpuLightRoofStats();
	s.Records = int(_Buildings.size());
	s.Bodies = int(_PendingBodies.size());
	if (!_PendingBodies.empty()) {
		if (_Buildings.empty()) {
			s.Unmatched = int(_PendingBodies.size());
		} else {
			struct OwnerSlot {
				uintptr_t Owner;
				int Index;
			};
			static std::vector<OwnerSlot> owner_at;
			owner_at.clear();
			for (size_t i = 0; i < _Buildings.size(); ++i) {
				if (_Buildings[i].Owner != nullptr) {
					owner_at.push_back({ reinterpret_cast<uintptr_t>(_Buildings[i].Owner), int(i) });
				}
			}
			std::sort(owner_at.begin(), owner_at.end(), [](OwnerSlot const & a, OwnerSlot const & b) {
				return (a.Owner != b.Owner) ? (a.Owner < b.Owner) : (a.Index < b.Index);
			});
			size_t unique_count = 0;
			for (size_t i = 0; i < owner_at.size(); ++i) {
				if (unique_count > 0 && owner_at[unique_count - 1].Owner == owner_at[i].Owner) {
					owner_at[unique_count - 1].Index = owner_at[i].Index;
				} else {
					owner_at[unique_count++] = owner_at[i];
				}
			}
			owner_at.resize(unique_count);
			for (PendingBody const & p : _PendingBodies) {
				uintptr_t const key = reinterpret_cast<uintptr_t>(p.Owner);
				auto const it = std::lower_bound(owner_at.begin(), owner_at.end(), key, [](OwnerSlot const & slot, uintptr_t k) {
					return slot.Owner < k;
				});
				if (it == owner_at.end() || it->Owner != key) {
					s.Unmatched++;
					continue;
				}
				BuildingRec & b = _Buildings[size_t(it->Index)];
				b.T[4][0] = float(p.Key);
				b.T[4][1] = float(p.ZOX);
				b.T[4][2] = float(p.ZOY);
				_ZShapeData = p.ZShape;
				_ZShapeW = p.ZShapeW;
				_ZShapeH = p.ZShapeH;
			}
		}
		_PendingBodies.clear();
	}
	static std::vector<GpuWorldLight const *> pools;
	pools.clear();
	for (GpuWorldLight const & l : _Lights[GPU_LIGHT_WORLD]) {
		if (l.Kind == GPU_LIGHT_DISC) {
			pools.push_back(&l);
		}
	}
	s.Pools = int(pools.size());
	for (BuildingRec const & b : _Buildings) {
		if (b.Owner == nullptr) {
			continue;
		}
		s.Owners++;
		if (b.T[4][0] > 0.5f) {
			s.Keyed++;
		} else {
			s.BoxOnly++;
		}
		for (GpuWorldLight const * l : pools) {
			float const dx = std::max({ b.T[5][0] - l->X, 0.0f, l->X - b.T[5][2] });
			float const dy = std::max({ b.T[5][1] - l->Y, 0.0f, l->Y - b.T[5][3] });
			if (dx * dx + dy * dy < l->Reach * l->Reach) {
				s.PoolRecords++;
				break;
			}
		}
	}
}


/// <summary>
/// Bins both lists into 64 x 64 pixel tiles (counting sort, insertion order kept, at most
/// GPU_LIGHT_MAX_PER_TILE a tile) and lays out the data texture: the lights (four texels each),
/// then the index entries, four to a texel. Only the rows used are staged and uploaded, at the next
/// submit, which grows the texture to hold them.
/// </summary>
void GpuLight_End_Frame(void)
{
	Match_Pending_Bodies();
	_Staged = false;
	_DataDirty = false;
	_CastOn = false;		// The unit shadows are added to this staging at the bake (GpuLight_Finish_Casters).
	_BldOn = false;
	_Tiles[0].clear();
	_Tiles[1].clear();
	int const total = int(_Lights[0].size() + _Lights[1].size());
	if (!_Ready || total == 0 || _View.Width <= 0 || _View.Height <= 0 || _View.ZPixPerLepton <= 0.0f) {
		return;
	}

	int const tw = (_View.Width + GPU_LIGHT_TILE - 1) / GPU_LIGHT_TILE;
	int const th = (_View.Height + GPU_LIGHT_TILE - 1) / GPU_LIGHT_TILE;
	int const tiles = tw * th;
	int const light_texels = total * TEXELS_PER_LIGHT;
	_IndexBase = ((light_texels + DATA_W - 1) / DATA_W) * DATA_W;
	int const max_entries = std::min(std::max(_DataRowsMax * DATA_W - _IndexBase, 0), DATA_ENTRIES_LIMIT / 4) * 4;

	struct Bounds { int X0, Y0, X1, Y1; };
	static std::vector<Bounds> bounds;
	static std::vector<int> entries;
	static std::vector<uint8_t> tile_face;
	static std::vector<uint8_t> tile_nonsoft;
	entries.clear();

	int global = 0;
	for (int li = 0; li < GPU_LIGHT_LISTS; ++li) {
		std::vector<GpuWorldLight> const & lights = _Lights[li];
		bounds.resize(lights.size());
		_TileCounts.assign(size_t(tiles), 0);
		tile_face.assign(size_t(tiles), 0);
		tile_nonsoft.assign(size_t(tiles), 0);
		for (size_t i = 0; i < lights.size(); ++i) {
			int x0, y0, x1, y1;
			Light_Rect(lights[i], x0, y0, x1, y1);
			Bounds & b = bounds[i];
			b.X0 = std::clamp(x0, 0, _View.Width) / GPU_LIGHT_TILE;
			b.Y0 = std::clamp(y0, 0, _View.Height) / GPU_LIGHT_TILE;
			b.X1 = (std::clamp(x1, 0, _View.Width) + GPU_LIGHT_TILE - 1) / GPU_LIGHT_TILE;
			b.Y1 = (std::clamp(y1, 0, _View.Height) + GPU_LIGHT_TILE - 1) / GPU_LIGHT_TILE;
			for (int ty = b.Y0; ty < b.Y1; ++ty) {
				for (int tx = b.X0; tx < b.X1; ++tx) {
					_TileCounts[size_t(ty * tw + tx)]++;
				}
			}
		}

		_TileFirst.assign(size_t(tiles), 0);
		_TileFill.assign(size_t(tiles), 0);
		int const list_start = int(entries.size());
		int running = list_start;
		int tiles_over = 0;
		int entries_lost = 0;
		for (int t = 0; t < tiles; ++t) {
			int & c = _TileCounts[size_t(t)];
			_Loss.TileDemand[li] = std::max(_Loss.TileDemand[li], c);
			if (c > GPU_LIGHT_MAX_PER_TILE) {
				tiles_over++;
				entries_lost += c - GPU_LIGHT_MAX_PER_TILE;
				c = GPU_LIGHT_MAX_PER_TILE;
			}
			_TileFirst[size_t(t)] = running;
			running += c;
		}
		_Loss.TilesOver[li] = std::max(_Loss.TilesOver[li], tiles_over);
		_Loss.EntriesLost[li] = std::max(_Loss.EntriesLost[li], entries_lost);
		_Loss.Lights[li] = std::max(_Loss.Lights[li], int(lights.size()));
		if (running > max_entries) {
			// Over the texture: the tiles that do not fit are left unlit this frame.
			int unlit = 0;
			for (int t = 0; t < tiles; ++t) {
				if (_TileFirst[size_t(t)] + _TileCounts[size_t(t)] > max_entries) {
					unlit += _TileCounts[size_t(t)] > 0 ? 1 : 0;
					_TileCounts[size_t(t)] = 0;
				}
			}
			_Loss.TilesUnlit = std::max(_Loss.TilesUnlit, unlit);
			running = std::min(running, max_entries);
		}
		entries.resize(size_t(running), 0);
		for (size_t i = 0; i < lights.size(); ++i) {
			Bounds const & b = bounds[i];
			bool const need_face = (li == GPU_LIGHT_FLASH) || ((lights[i].Flags & (GPU_LIGHT_SOFT | GPU_LIGHT_SHADOW)) != GPU_LIGHT_SOFT);
			bool const soft_only = (li == GPU_LIGHT_WORLD)
				&& (lights[i].Kind == GPU_LIGHT_POINT)
				&& ((lights[i].Flags & GPU_LIGHT_SOFT) != 0)
				&& ((lights[i].Flags & (GPU_LIGHT_SHADOW | GPU_LIGHT_LAMP | GPU_LIGHT_LAMP_KEY | GPU_LIGHT_PANEL | GPU_LIGHT_OWN_FALLOFF)) == 0)
				&& (lights[i].OwnRadius <= 0.5f);
			for (int ty = b.Y0; ty < b.Y1; ++ty) {
				for (int tx = b.X0; tx < b.X1; ++tx) {
					size_t const t = size_t(ty * tw + tx);
					if (_TileFill[t] < _TileCounts[t]) {
						entries[size_t(_TileFirst[t] + _TileFill[t])] = global + int(i);
						_TileFill[t]++;
						if (need_face) {
							tile_face[t] = 1;
						}
						if (!soft_only) {
							tile_nonsoft[t] = 1;
						}
					}
				}
			}
		}
		for (int t = 0; t < tiles; ++t) {
			if (_TileFill[size_t(t)] > 0) {
				uint8_t const tier = (tile_face[size_t(t)] != 0) ? 2u : (tile_nonsoft[size_t(t)] != 0 ? 1u : 0u);
				_Tiles[li].push_back(TileRun{ t % tw, t / tw, _TileFirst[size_t(t)], _TileFill[size_t(t)], tier });
			}
		}
		if (li != GPU_LIGHT_WORLD) {
			std::stable_sort(_Tiles[li].begin(), _Tiles[li].end(),
				[](TileRun const & a, TileRun const & b) { return a.Tier < b.Tier; });
		}
		global += int(lights.size());
	}

	if (_Tiles[0].empty() && _Tiles[1].empty()) {
		return;
	}

	int const index_texels = (int(entries.size()) + 3) / 4;
	_StagedRows = std::min(_DataRowsMax, (_IndexBase + index_texels + DATA_W - 1) / DATA_W);
	size_t const staged_floats = size_t(_StagedRows) * size_t(DATA_W) * 4u;
	if (_Staging.size() < staged_floats) {
		_Staging.resize(staged_floats);
	}
	int g = 0;
	for (int li = 0; li < GPU_LIGHT_LISTS; ++li) {
		for (GpuWorldLight const & l : _Lights[li]) {
			if (size_t(g + 1) * size_t(TEXELS_PER_LIGHT) * 4u <= staged_floats) {
				Write_Light(_Staging.data() + size_t(g) * size_t(TEXELS_PER_LIGHT) * 4u, l);
			}
			++g;
		}
	}
	size_t const light_floats = std::min(size_t(light_texels) * 4u, staged_floats);
	size_t const idx_offset = std::min(size_t(_IndexBase) * 4u, staged_floats);
	if (idx_offset > light_floats) {
		std::memset(_Staging.data() + light_floats, 0, (idx_offset - light_floats) * sizeof(float));
	}
	size_t const entry_count = std::min(entries.size(), staged_floats - idx_offset);
	float * idx = _Staging.data() + idx_offset;
	for (size_t e = 0; e < entry_count; ++e) {
		idx[e] = float(entries[e]);
	}
	size_t const used_floats = idx_offset + entry_count;
	if (staged_floats > used_floats) {
		std::memset(_Staging.data() + used_floats, 0, (staged_floats - used_floats) * sizeof(float));
	}
	_Staged = true;
	_DataDirty = true;
	_Loss.Frames++;
	_Loss.DataRows = std::max(_Loss.DataRows, _StagedRows);

	/*
	 * Side and height on buildings: each building's record, and per lit tile (either list) the
	 * buildings whose screen box reaches it (at most BLD_MAX_PER_TILE). Nothing without both.
	 */
	_BldOn = false;
	if (!_Buildings.empty()) {
		static std::vector<uint8_t> lit;
		lit.assign(size_t(tiles), 0);
		for (int li = 0; li < GPU_LIGHT_LISTS; ++li) {
			for (TileRun const & r : _Tiles[li]) {
				lit[size_t(r.TY * tw + r.TX)] = 1;
			}
		}
		_BldCount.assign(size_t(tiles), 0);
		auto tile_range = [&](BuildingRec const & b, int & tx0, int & ty0, int & tx1, int & ty1) {
			tx0 = std::clamp(b.X0, 0, _View.Width) / GPU_LIGHT_TILE;
			ty0 = std::clamp(b.Y0, 0, _View.Height) / GPU_LIGHT_TILE;
			tx1 = (std::clamp(b.X1, 0, _View.Width) + GPU_LIGHT_TILE - 1) / GPU_LIGHT_TILE;
			ty1 = (std::clamp(b.Y1, 0, _View.Height) + GPU_LIGHT_TILE - 1) / GPU_LIGHT_TILE;
		};
		for (BuildingRec const & b : _Buildings) {
			int tx0, ty0, tx1, ty1;
			tile_range(b, tx0, ty0, tx1, ty1);
			for (int ty = ty0; ty < ty1; ++ty) {
				for (int tx = tx0; tx < tx1; ++tx) {
					size_t const t = size_t(ty * tw + tx);
					if (lit[t]) {
						_BldCount[t]++;
					}
				}
			}
		}
		_BldFirst.assign(size_t(tiles), 0);
		int btotal = 0;
		int bld_lost = 0;
		for (int t = 0; t < tiles; ++t) {
			int & c = _BldCount[size_t(t)];
			_Loss.BuildingTileDemand = std::max(_Loss.BuildingTileDemand, c);
			if (c > GpuLightLook::BLD_MAX_PER_TILE) {
				bld_lost += c - GpuLightLook::BLD_MAX_PER_TILE;
				c = GpuLightLook::BLD_MAX_PER_TILE;
			}
			_BldFirst[size_t(t)] = btotal;
			btotal += c;
		}
		_Loss.BuildingEntriesLost = std::max(_Loss.BuildingEntriesLost, bld_lost);
		_Loss.Buildings = std::max(_Loss.Buildings, int(_Buildings.size()));
		int const nb = int(_Buildings.size());
		int const bld_base = _StagedRows * DATA_W;
		int const bld_end = bld_base + nb * BLD_TEXELS;
		// Roof profiles after the records, four heights a texel, each array once (buildings of one type share it).
		struct RoofEntry {
			float const * Roof;
			int At;
			int Count;
		};
		static std::vector<RoofEntry> roofs;
		static std::vector<int> roof_slots;
		roofs.clear();
		bool roof_table_active = false;
		auto hash_roof_ptr = [](float const * p, size_t mask) -> size_t {
			uint64_t h = uint64_t(reinterpret_cast<uintptr_t>(p));
			h ^= h >> 33;
			h *= 0xFF51AFD7ED558CCDull;
			h ^= h >> 33;
			return size_t(h) & mask;
		};
		auto rebuild_roof_table = [&](size_t cap) {
			roof_slots.assign(cap, -1);
			size_t const mask = cap - 1;
			for (size_t ri = 0; ri < roofs.size(); ++ri) {
				size_t slot = hash_roof_ptr(roofs[ri].Roof, mask);
				while (roof_slots[slot] >= 0) {
					slot = (slot + 1) & mask;
				}
				roof_slots[slot] = int(ri);
			}
			roof_table_active = true;
		};
		float const * last_roof = nullptr;
		int last_roof_n = -1;
		int last_at = -1;
		int roof_texels = 0;
		for (BuildingRec & b : _Buildings) {
			if (b.Roof == nullptr) continue;
			int at = -1;
			if (b.Roof == last_roof && b.RoofN == last_roof_n) {
				at = last_at;
			} else if (!roof_table_active) {
				for (RoofEntry const & r : roofs) {
					if (r.Roof == b.Roof && r.Count == b.RoofN) {
						at = r.At;
						break;
					}
				}
			} else {
				size_t const mask = roof_slots.size() - 1;
				size_t slot = hash_roof_ptr(b.Roof, mask);
				while (roof_slots[slot] >= 0) {
					RoofEntry const & r = roofs[size_t(roof_slots[slot])];
					if (r.Roof == b.Roof && r.Count == b.RoofN) {
						at = r.At;
						break;
					}
					slot = (slot + 1) & mask;
				}
			}
			if (at < 0) {
				at = bld_end + roof_texels;
				int const new_idx = int(roofs.size());
				roofs.push_back({ b.Roof, at, b.RoofN });
				roof_texels += (b.RoofN + 3) / 4;
				_RoofStats.Columns += b.RoofN;
				if (!roof_table_active && roofs.size() > 8) {
					size_t const cap = std::max<size_t>(roof_slots.size(), 256);
					rebuild_roof_table(cap);
				} else if (roof_table_active) {
					if (roofs.size() * 2 >= roof_slots.size()) {
						rebuild_roof_table(roof_slots.size() * 2);
					} else {
						size_t const mask = roof_slots.size() - 1;
						size_t slot = hash_roof_ptr(b.Roof, mask);
						while (roof_slots[slot] >= 0) {
							slot = (slot + 1) & mask;
						}
						roof_slots[slot] = new_idx;
					}
				}
			}
			last_roof = b.Roof;
			last_roof_n = b.RoofN;
			last_at = at;
			b.T[6][0] = float(at);
			b.T[6][2] = float(b.RoofN);
		}
		int const roof_end = bld_end + roof_texels;
		int const bld_index = ((roof_end + DATA_W - 1) / DATA_W) * DATA_W;
		int const rows = (bld_index + (btotal + 3) / 4 + DATA_W - 1) / DATA_W;
		if (btotal > 0 && rows <= _DataRowsMax) {
			size_t const bld_staged_floats = size_t(rows) * size_t(DATA_W) * 4u;
			if (_Staging.size() < bld_staged_floats) {
				_Staging.resize(bld_staged_floats);
			}
			for (int i = 0; i < nb; ++i) {
				std::memcpy(_Staging.data() + size_t(bld_base + i * BLD_TEXELS) * 4u, _Buildings[size_t(i)].T, sizeof(_Buildings[size_t(i)].T));
			}
			for (RoofEntry const & r : roofs) {
				float * dst = _Staging.data() + size_t(r.At) * 4u;
				std::memcpy(dst, r.Roof, sizeof(float) * size_t(r.Count));
				size_t const padded = size_t((r.Count + 3) / 4) * 4u;
				for (size_t k = size_t(r.Count); k < padded; ++k) {
					dst[k] = 0.0f;
				}
			}
			if (bld_index > roof_end) {
				std::memset(_Staging.data() + size_t(roof_end) * 4u, 0, size_t(bld_index - roof_end) * 4u * sizeof(float));
			}
			static std::vector<int> fill;
			fill.assign(size_t(tiles), 0);
			float * bidx = _Staging.data() + size_t(bld_index) * 4u;
			for (int i = 0; i < nb; ++i) {
				int tx0, ty0, tx1, ty1;
				tile_range(_Buildings[size_t(i)], tx0, ty0, tx1, ty1);
				for (int ty = ty0; ty < ty1; ++ty) {
					for (int tx = tx0; tx < tx1; ++tx) {
						size_t const t = size_t(ty * tw + tx);
						if (lit[t] && fill[t] < _BldCount[t]) {
							bidx[_BldFirst[t] + fill[t]] = float(i);
							fill[t]++;
						}
					}
				}
			}
			size_t const bidx_end_floats = size_t(bld_index) * 4u + size_t(btotal);
			if (bld_staged_floats > bidx_end_floats) {
				std::memset(_Staging.data() + bidx_end_floats, 0, (bld_staged_floats - bidx_end_floats) * sizeof(float));
			}
			_StagedRows = rows;
			_Loss.DataRows = std::max(_Loss.DataRows, _StagedRows);
			_BldBase = bld_base;
			_BldIndexBase = bld_index;
			_BldOn = true;
			_RoofStats.Profiles = int(roofs.size());
			_RoofStats.Staged = true;
		}
	}
	_Buildings.clear();
	static std::vector<TileRun> tier_buf[3];
	for (int k = 0; k < 3; ++k) {
		tier_buf[k].clear();
	}
	for (TileRun r : _Tiles[GPU_LIGHT_WORLD]) {
		if (r.Tier == 0 && _BldOn && _BldCount[size_t(r.TY * tw + r.TX)] > 0) {
			r.Tier = 1;
		}
		tier_buf[r.Tier < 3u ? r.Tier : 2u].push_back(r);
	}
	_Tiles[GPU_LIGHT_WORLD].clear();
	for (int k = 0; k < 3; ++k) {
		_Tiles[GPU_LIGHT_WORLD].insert(_Tiles[GPU_LIGHT_WORLD].end(), tier_buf[k].begin(), tier_buf[k].end());
	}
}


namespace {

/// <summary>
/// The tiles of one list as quads into a view: screen output (blended by `state`) or the
/// simulated HDR's energy output. The data texture and the occluder map are uploaded first if
/// they changed. Pieces and origin are in the view's target pixels.
/// </summary>
void Submit_Tiles(int list, std::vector<TileRun> const & tiles, uint16_t view_id, int origin_x, int origin_y, uint16_t depth_tex_idx, uint16_t color_tex_idx,
	GpuPostRect const * pieces, int piece_count, bool energy, uint64_t state, uint32_t blend_rgba)
{
	if (!_Ready || !_Staged || list < 0 || list >= GPU_LIGHT_LISTS || pieces == nullptr || piece_count <= 0) {
		return;
	}
	int const n = int(tiles.size());
	if (n <= 0) {
		return;
	}
	bgfx::TextureHandle const depth = { depth_tex_idx };
	bgfx::TextureHandle const color = { color_tex_idx };
	if (!bgfx::isValid(depth) || !bgfx::isValid(color)) {
		return;
	}
	if (!bgfx::isValid(_DataTex) || _DataRows < _StagedRows) {
		// Grown to what the frame staged, by doubling; never to more than the device allows (End_Frame stages no more).
		int const rows = LightGrow::Data_Rows(_DataRows, _StagedRows, DATA_ROWS_FIRST, _DataRowsMax);
		if (bgfx::isValid(_DataTex)) {
			bgfx::destroy(_DataTex);
		}
		_DataRows = 0;
		_DataTex = bgfx::createTexture2D(uint16_t(DATA_W), uint16_t(rows), false, 1, bgfx::TextureFormat::RGBA32F,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		if (!bgfx::isValid(_DataTex)) {
			return;
		}
		_DataRows = rows;
		_DataDirty = true;
	}
	if (_DataDirty && _StagedRows > 0) {
		uint32_t const staged_bytes = uint32_t(size_t(_StagedRows) * size_t(DATA_W) * 4u * sizeof(float));
		bgfx::updateTexture2D(_DataTex, 0, 0, 0, 0, uint16_t(DATA_W), uint16_t(_StagedRows),
			bgfx::copy(_Staging.data(), staged_bytes));
		_DataDirty = false;
	}
	bool const occ = Ensure_Occluders();

	// Unit shadows: WORLD list, screen output, with the sprite atlas their outlines are read from.
	uint16_t atlas_idx = bgfx::kInvalidHandle;
	int atlas_size = 0;
	bool const casters = _CastOn && list == GPU_LIGHT_WORLD && !energy
		&& GpuSprite_Get_Atlas(&atlas_idx, &atlas_size) && atlas_size > 0;
	int const grid_w = (_View.Width + GPU_LIGHT_TILE - 1) / GPU_LIGHT_TILE;

	float const view_params[4] = { float(origin_x), float(origin_y), float(_View.Width), float(_View.Height) };
	float const proj_params[4] = { float(_View.TacPixelX), float(_View.TacPixelY), _View.DepthBias, _View.ZPixPerLepton };
	float const data_params[4] = { 1.0f / float(DATA_W), 1.0f / float(std::max(_DataRows, 1)), float(DATA_W), float(_IndexBase) };
	float const mode_params[4] = { float(list), energy ? 1.0f : 0.0f, GpuLightLook::HDR_A_MAX, (list == GPU_LIGHT_WORLD) ? float(_DebugMode) : 0.0f };
	float const occ_params[4] = {
		1.0f / (256.0f * float(GPU_LIGHT_OCC_W)),
		1.0f / (256.0f * float(GPU_LIGHT_OCC_H)),
		65535.0f / GPU_LIGHT_OCC_SCALE,
		(occ && _OccReady) ? 1.0f : 0.0f
	};
	float const shad_params[4] = { GpuLightLook::SHADOW_START, GpuLightLook::SHADOW_STEP, GpuLightLook::SHADOW_BIAS, GpuLightLook::SHADOW_SOFT };
	// Shadow depths follow the Developer page's scale, at most a full shadow.
	float const shadow_k = Dev_Look(DEVLOOK_SHADOWS);
	float const shad2_params[4] = { GpuLightLook::SHADOW_SOFT_GROW, GpuLightLook::SHADOW_MIN_WEIGHT, std::min(GpuLightLook::SHADOW_DEPTH * shadow_k, 1.0f), float(GpuLightLook::SHADOW_MAX_STEPS) };
	// Water glints: x unused, y strength per light weight, z unused, w on (needs the
	// occluder map to tell the water surface from things over it).
	// The wave surface is the terrain pass's own (gputerrain.cpp GpuTerrain_Water_Params, same
	// frame), so each light is reflected on the same moving waves the water is drawn with.
	float tw[64];
	GpuTerrain_Water_Params(tw);
	uint16_t field_idx = bgfx::kInvalidHandle;
	bool const field = GpuTerrain_Get_Water_Field(&field_idx);
	float sea_params[16];
	GpuTerrain_Sea_Params(sea_params);
	uint16_t disp_idx = bgfx::kInvalidHandle;
	float disp_params[4];
	bool const disp = WaterDisp::Get(&disp_idx, disp_params);
	bgfx::TextureHandle const disp_tex = { disp_idx };
	RainLook::PaveProfile const pl = RainLook::Pave_Look(_View.UrbanRain);
	RainLook::WaterRingProfile const wr = RainLook::Water_Rings(_View.UrbanRain);
	float const water_params[4] = {
		0.0f,
		GpuWaterLook::LIGHT_GLINT * wr.LightGlintScale * Dev_Look(DEVLOOK_WATER),
		0.0f,
		(_View.Water && occ && _OccReady && tw[3] > 0.5f) ? 1.0f : 0.0f
	};
	float const wave_params[20] = {
		tw[0], tw[4], tw[5], tw[6],
		tw[8], tw[9], tw[10], tw[11],
		tw[12], tw[13], tw[14], tw[15],
		tw[16], tw[17], tw[18], GpuWaterLook::LIGHT_SHARP * wr.LightSharpScale,
		tw[20], tw[21], tw[22], GpuWaterLook::LIGHT_LIFT
	};
	// Crater puddles: reflection per light weight times how wet the ground is (0: none, and none
	// without the occluder map or the field, as they need both to stay on the ground).
	// w: viewer-facing wet-asphalt glare multiplier for POINT lights (streetlamps & neon spill lights).
	float const pud_wet = (_View.Water && occ && _OccReady && field && _View.PaveWet >= GpuWaterLook::PUDDLE_MIN_WET) ? std::min(_View.PaveWet, 1.0f) : 0.0f;
	float const puddle_params[4] = {
		GpuWaterLook::PUDDLE_LIGHT * pud_wet,
		GpuWaterLook::PUDDLE_SIZE + GpuWaterLook::PUDDLE_SHRINK * (1.0f - pud_wet),
		GpuWaterLook::PUDDLE_EDGE,
		pl.PointGlare
	};
	bgfx::TextureHandle const field_tex = { field_idx };
	// Wet pavement: x reflection per light weight (times the wetness; 0 off, and off without the
	// occluder map, as water), y its even share, z puddle patch wave number, w patch gain.
	float const pave_wet = (occ && _OccReady && _View.PaveWet >= GpuSurfaceLook::MIN_STATE) ? std::min(_View.PaveWet, 1.0f) : 0.0f;
	float const pave_params[4] = {
		pl.Light * pave_wet,
		pl.LightBase,
		GpuSurfaceLook::PAVE_PUDDLE_SCALE,
		pl.LightPatch * (1.0f + pl.LightRain * std::clamp(_View.PaveRain, 0.0f, 1.0f))
	};
	// Unit shadows: x first record texel, y first tile entry texel, z on, w 1 / atlas size;
	// x outline blur near the unit (px), y its growth per lepton, z infantry ellipse edge, w depth.
	float const cast_params[4] = {
		float(_CastBase),
		float(_CastIndexBase),
		casters ? 1.0f : 0.0f,
		(atlas_size > 0) ? 1.0f / float(atlas_size) : 0.0f
	};
	float const cast2_params[4] = { GpuLightLook::CAST_SOFT_PX, GpuLightLook::CAST_SOFT_GROW, GpuLightLook::CAST_INF_SOFT, std::min(GpuLightLook::CAST_DEPTH * shadow_k, 1.0f) };
	bgfx::TextureHandle const atlas = { atlas_idx };
	// Side and height on buildings: x first record texel, y first entry texel, z edge fade (px,
	// 0 = off), w elevation where it is full; u_wlBld2: side, side distance, height, elevation start.
	float const bld_params[4] = { float(_BldBase), float(_BldIndexBase), _BldOn ? GpuLightLook::BLD_EDGE_PX : 0.0f, GpuLightLook::BLD_ELEV_HI };
	float const bld2_params[4] = { GpuLightLook::BLD_SIDE, GpuLightLook::BLD_SIDE_FAR, GpuLightLook::BLD_HEIGHT, GpuLightLook::BLD_ELEV_LO };
	/*
	 * Material (gpumaterial.h GpuMaterialLook; layout in fs_worldlight.sc u_wlMat): the G-buffer
	 * when the world pass made one. Off: every light's weight is as before.
	 */
	namespace ML = GpuMaterialLook;
	uint16_t geom_idx = bgfx::kInvalidHandle;
	bool const geom = GpuTerrain_Get_World_Geom(&geom_idx);
	bgfx::TextureHandle const geom_tex = { geom_idx };
	float const surface_wet = std::clamp(_View.PaveWet, 0.0f, 1.0f);
	// Highlight gain: the rain sheen at full wetness, SPEC_DRY of it on a dry surface.
	float const spec_gain = ML::SPEC_WET * surface_wet + ML::SPEC_DRY * (1.0f - surface_wet);
	float const n_gain = ML::N_GAIN * Dev_Look(DEVLOOK_RELIEF);
	float const mat_params[24] = {
		geom ? 1.0f : 0.0f, ML::WRAP, ML::N_FLOOR, ML::N_PEAK,
		ML::GROUND_STRENGTH * Dev_Look(DEVLOOK_RELIEF), ML::GROUND_FLOOR, ML::GROUND_PEAK, ML::SPEC_POW,
		// Spec (noisy maps): its strength times spec_gain, a modest share when dry. Smudges: AO and normal strength.
		ML::SPEC_MAX, 0.0f, ML::SMUDGE[1], ML::SMUDGE[0] * n_gain,
		ML::STRUCTURE[0] * n_gain * _View.ReliefHouses, ML::STRUCTURE[1], ML::STRUCTURE[2] * spec_gain, ML::EM_FLARE_DAMP * GpuSprite_Emissive_Dark(),
		ML::INFANTRY[0] * n_gain, ML::INFANTRY[1], ML::INFANTRY[2] * spec_gain, ML::LAMP_SIDE_MOST,
		ML::OBJECT[0] * n_gain * _View.ReliefThings, ML::OBJECT[1], ML::OBJECT[2] * spec_gain, (_View.ReliefThings > 1.0f) ? ML::LAMP_SIDE_REACH : 0.0f
	};
	/*
	 * Vehicles lit per pixel (gpulight.h GpuLightLook VOX_*; layout in fs_worldlight.sc u_wlVox):
	 * read from the G-buffer, so on with it. Without it the sprite pass never hands them over.
	 */
	float vox_up_y = 0.866f, vox_up_z = 0.5f;
	IsoView::View_Up(vox_up_y, vox_up_z);
	float const vox_params[12] = {
		geom ? 1.0f : 0.0f, GpuLightLook::VOX_GAIN, GpuLightLook::VOX_OBJ_GAIN, float(GPU_VOXEL_DEPTH_NEAR),
		GpuLightLook::DIR_WRAP, GpuLightLook::DIR_FLOOR, GpuLightLook::DIR_PEAK, 0.0f,
		vox_up_y, vox_up_z, float(GpuLightLook::VOX_MARK), 0.0f
	};
	float const pool_params[4] = {
		GpuLightLook::POOL_MULT_SHARE, GpuLightLook::POOL_MULT_GAIN, GpuLightLook::POOL_MULT_DARK_REF, GpuLightLook::POOL_MULT_DARK_MAX
	};
	float const tower_params[4] = {
		GpuLightLook::TOWER_FACE_GAIN, GpuLightLook::TOWER_FLAT_SHARE, GpuLightLook::TOWER_NEAR_MAX, GpuLightLook::TOWER_BOX_GAP
	};
	float const look_params[4] = {
		GpuLightLook::BLD_FLAT_LO, GpuLightLook::BLD_FLAT_HI, GpuLightLook::PANEL_BACK, GpuLightLook::ROOF_EDGE_ROWS
	};
	// Building bodies by depth key and the tower beams' body path (fs_worldlight.sc u_wlZShape, u_wlTower2).
	bool const zshape = _BldOn && Ensure_ZShape();
	_RoofStats.ZShape = zshape;
	float const zshape_params[4] = { zshape ? float(_ZShapeMadeW) : 0.0f, zshape ? float(_ZShapeMadeH) : 0.0f, zshape ? 1.0f : 0.0f, 0.0f };
	float const tower2_params[4] = {
		GpuLightLook::TOWER_SPILL, GpuLightLook::TOWER_SPILL_TOP, GpuLightLook::TOWER_SPILL_OUT, (occ && _OccReady) ? 1.0f : 0.0f
	};
	float const low_params[4] = {
		(occ && _OccReady) ? 1.0f : 0.0f, GpuLightLook::LOW_WALL_MAX, GpuLightLook::LOW_WALL_KEY_BACK, GpuLightLook::LOW_WALL_KEY_FRONT
	};
	float const lamp_params[16] = {
		GpuLightLook::LAMP_STANDOFF, GpuLightLook::LAMP_FLOOR, GpuLightLook::LAMP_PEAK, GpuLightLook::LAMP_EMISSIVE,
		GpuLightLook::LAMP_AO, ML::WRAP, RX_PER_LEPTON, GpuLightLook::LAMP_FILL,
		std::max(_View.NightHeadroom, 1.0f), std::max(_View.NightHeadroomObject, 1.0f), GpuLightLook::LAMP_LIFT_MAX, GpuLightLook::LAMP_NORMAL_STEP,
		_View.NightTint[0], _View.NightTint[1], _View.NightTint[2], 0.0f
	};
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint32_t const linear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	SceneGrid const energy_grid = { _HdrN, 0, 0, _HdrW, _HdrH };
	SceneGrid const & grid = energy ? energy_grid : Scene_Grid();
	bool const can_soft = (list == GPU_LIGHT_WORLD && !energy && _DebugMode == 0 && bgfx::isValid(_SoftProgram));
	bool const can_noface = bgfx::isValid(_NoFaceProgram);
	auto submit_range = [&](GpuPostRect const & p, bgfx::TransientVertexBuffer const & tvb, bgfx::TransientIndexBuffer const & tib, uint32_t idx_start, uint32_t idx_count, bgfx::ProgramHandle prog) {
		int sx = 0, sy = 0, sw = 0, sh = 0;
		if (!Grid_Scissor(grid, p.X0, p.Y0, p.X1, p.Y1, sx, sy, sw, sh)) {
			return;
		}
		bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
		bgfx::setTexture(0, _DataSampler, _DataTex, point);
		bgfx::setTexture(1, _DepthSampler, depth, point);
		bgfx::setTexture(2, _ColorSampler, color, point);
		if (occ) {
			bgfx::setTexture(3, _OccSampler, _OccTex, linear);
		}
		bgfx::setUniform(_ViewParams, view_params);
		bgfx::setUniform(_ProjParams, proj_params);
		bgfx::setUniform(_DataParams, data_params);
		bgfx::setUniform(_ModeParams, mode_params);
		bgfx::setUniform(_OccParams, occ_params);
		GpuField_Bind();
		bgfx::setUniform(_ShadParams, shad_params);
		bgfx::setUniform(_Shad2Params, shad2_params);
		bgfx::setUniform(_WaterParams, water_params);
		bgfx::setUniform(_PaveParams, pave_params);
		bgfx::setUniform(_WaveParams, wave_params, 5);
		bgfx::setUniform(_SeaParams, sea_params, 4);
		bgfx::setTexture(8, _DispSampler, disp ? disp_tex : _DataTex, disp ? BGFX_SAMPLER_NONE : point);	// Unread when off.
		bgfx::setUniform(_DispParams, disp_params);

		bgfx::setUniform(_PuddleParams, puddle_params);
		bgfx::setTexture(5, _FieldSampler, field ? field_tex : _DataTex, field ? linear : point);
		bgfx::setUniform(_CastParams, cast_params);
		bgfx::setUniform(_Cast2Params, cast2_params);
		bgfx::setUniform(_BldParams, bld_params);
		bgfx::setUniform(_Bld2Params, bld2_params);
		bgfx::setUniform(_MatParams, mat_params, 6);
		bgfx::setUniform(_VoxParams, vox_params, 3);
		bgfx::setUniform(_PoolParams, pool_params);
		bgfx::setUniform(_TowerParams, tower_params);
		bgfx::setUniform(_LookParams, look_params);
		bgfx::setUniform(_LampParams, lamp_params, 4);
		bgfx::setTexture(6, _GeomSampler, geom ? geom_tex : _DataTex, point);	// Unread when off.
		bgfx::setTexture(7, _ZShapeSampler, zshape ? _ZShapeTex : _DataTex, point);	// Unread when off.
		bgfx::setUniform(_ZShapeParams, zshape_params);
		bgfx::setUniform(_Tower2Params, tower2_params);
		bgfx::setUniform(_LowParams, low_params);
		if (casters) {
			bgfx::setTexture(4, _AtlasSampler, atlas, point);
		}
		bgfx::setVertexBuffer(0, &tvb);
		bgfx::setIndexBuffer(&tib, idx_start, idx_count);
		bgfx::setState(state, blend_rgba);
		bgfx::submit(view_id, prog);
	};
	int const batch_count = GpuLight_Tile_Batch_Count(n);
	for (int bi = 0; bi < batch_count; ++bi) {
		int batch_start = 0;
		int batch_n = 0;
		GpuLight_Tile_Batch_Bounds(n, bi, GPU_LIGHT_TILE_BATCH_MAX, batch_start, batch_n);
		if (batch_n <= 0) {
			continue;
		}
		if (TransientBuf::Avail_Vertices(uint32_t(batch_n) * 4u, _Layout) < uint32_t(batch_n) * 4u
			|| TransientBuf::Avail_Indices(uint32_t(batch_n) * 6u) < uint32_t(batch_n) * 6u) {
			break;
		}
		bgfx::TransientVertexBuffer tvb;
		bgfx::TransientIndexBuffer tib;
		bgfx::allocTransientVertexBuffer(&tvb, uint32_t(batch_n) * 4u, _Layout);
		bgfx::allocTransientIndexBuffer(&tib, uint32_t(batch_n) * 6u);
		LightVertex * v = reinterpret_cast<LightVertex *>(tvb.data);
		uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
		for (int i = 0; i < batch_n; ++i) {
			TileRun const & t = tiles[size_t(batch_start + i)];
			float const x0 = float(origin_x + t.TX * GPU_LIGHT_TILE);
			float const y0 = float(origin_y + t.TY * GPU_LIGHT_TILE);
			float const x1 = float(origin_x + std::min((t.TX + 1) * GPU_LIGHT_TILE, _View.Width));
			float const y1 = float(origin_y + std::min((t.TY + 1) * GPU_LIGHT_TILE, _View.Height));
			float const first = float(t.First);
			float const count = float(t.Count);
			// Unit shadows of this tile (WORLD list): their first tile entry and how many.
			float cfirst = 0.0f;
			float ccount = 0.0f;
			if (casters) {
				size_t const ti = size_t(t.TY * _CastTW + t.TX);
				if (ti < _CastCount.size()) {
					cfirst = float(_CastFirst[ti]);
					ccount = float(_CastCount[ti]);
				}
			}
			// Buildings this tile may hold (side and height shading): first entry and count.
			float bfirst = 0.0f;
			float bcount = 0.0f;
			if (_BldOn) {
				size_t const ti = size_t(t.TY * grid_w + t.TX);
				if (ti < _BldCount.size()) {
					bfirst = float(_BldFirst[ti]);
					bcount = float(_BldCount[ti]);
				}
			}
			float const face = (t.Tier >= 2) ? 1.0f : 0.0f;
			v[i * 4 + 0] = { x0, y0, 0.0f, 0.0f, first, count, cfirst, ccount, bfirst, bcount, face, 0.0f };
			v[i * 4 + 1] = { x1, y0, 0.0f, 0.0f, first, count, cfirst, ccount, bfirst, bcount, face, 0.0f };
			v[i * 4 + 2] = { x1, y1, 0.0f, 0.0f, first, count, cfirst, ccount, bfirst, bcount, face, 0.0f };
			v[i * 4 + 3] = { x0, y1, 0.0f, 0.0f, first, count, cfirst, ccount, bfirst, bcount, face, 0.0f };
			uint16_t const base = uint16_t(i * 4);
			idx[i * 6 + 0] = uint16_t(base + 0);
			idx[i * 6 + 1] = uint16_t(base + 1);
			idx[i * 6 + 2] = uint16_t(base + 2);
			idx[i * 6 + 3] = uint16_t(base + 0);
			idx[i * 6 + 4] = uint16_t(base + 2);
			idx[i * 6 + 5] = uint16_t(base + 3);
		}
		int soft_end = 0;
		if (can_soft) {
			while (soft_end < batch_n && tiles[size_t(batch_start + soft_end)].Tier == 0) {
				++soft_end;
			}
		}
		int noface_end = soft_end;
		if (can_noface) {
			while (noface_end < batch_n && tiles[size_t(batch_start + noface_end)].Tier <= 1) {
				++noface_end;
			}
		}
		for (int pi = 0; pi < piece_count; ++pi) {
			GpuPostRect const & p = pieces[pi];
			if (p.X0 >= p.X1 || p.Y0 >= p.Y1) {
				continue;
			}
			if (soft_end > 0) {
				submit_range(p, tvb, tib, 0u, uint32_t(soft_end) * 6u, _SoftProgram);
			}
			if (noface_end > soft_end) {
				submit_range(p, tvb, tib, uint32_t(soft_end) * 6u, uint32_t(noface_end - soft_end) * 6u, _NoFaceProgram);
			}
			if (noface_end < batch_n) {
				submit_range(p, tvb, tib, uint32_t(noface_end) * 6u, uint32_t(batch_n - noface_end) * 6u, _Program);
			}
		}
	}
}

}	// namespace


void GpuLight_Submit(int list, uint16_t view_id, int origin_x, int origin_y, uint16_t depth_tex_idx, uint16_t color_tex_idx, GpuPostRect const * pieces, int piece_count, float brightness)
{
	FrameProf::Scope prof(FrameProf::S_Light_Sub);
	/*
	 * Screen blend, as the glows: dst + src (1 - dst). Under a shell backdrop that dims the world
	 * by b: dst + src (b - dst) (blend factor b), the screen blend of the undimmed picture, dimmed.
	 */
	uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_COLOR);
	uint32_t rgba = 0;
	if (brightness < 0.999f) {
		uint32_t const level = uint32_t(std::clamp(brightness, 0.0f, 1.0f) * 255.0f + 0.5f);
		rgba = (level << 24) | (level << 16) | (level << 8) | 0xFFu;
		state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_FACTOR, BGFX_STATE_BLEND_INV_SRC_COLOR);
	}
	Submit_Tiles(list, _Tiles[list], view_id, origin_x, origin_y, depth_tex_idx, color_tex_idx, pieces, piece_count, false, state, rgba);
}


bool GpuLight_Hdr_Wanted(void)
{
	return _Ready && _Staged && !_HdrFailed && bgfx::isValid(_BloomProg) && bgfx::isValid(_ResolveProg)
		&& !_Tiles[GPU_LIGHT_FLASH].empty();
}


/// <summary>
/// The FLASH list's energy into the float target (cleared), then the bloom chain from its
/// over-range part. pieces / origin: the world pieces in frame pixels and the world target's
/// top left there (the energy target is in world pixels). Returns whether the resolve can run.
/// </summary>
bool GpuLight_Submit_Hdr(uint16_t energy_view, uint16_t const * bloom_views, int world_w, int world_h, uint16_t depth_tex_idx, uint16_t color_tex_idx, GpuPostRect const * pieces, int piece_count, int origin_x, int origin_y)
{
	_HdrDrawn = false;
	if (!GpuLight_Hdr_Wanted() || bloom_views == nullptr || pieces == nullptr || piece_count <= 0 || world_w != _View.Width || world_h != _View.Height) {
		if (g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed) && bgfx::isValid(_EnergyFb) && ++_HdrIdle > 4) {
			Destroy_Hdr_Targets();
		}
		return false;
	}
	if (!Ensure_Hdr_Targets(world_w, world_h, Scene_Grid().Density)) {
		return false;
	}
	_HdrIdle = 0;

	// The resolve's rectangle: the flash tiles' box plus the bloom's reach.
	int tx0 = 1 << 30, ty0 = 1 << 30, tx1 = -1, ty1 = -1;
	for (TileRun const & t : _Tiles[GPU_LIGHT_FLASH]) {
		tx0 = std::min(tx0, t.TX);
		ty0 = std::min(ty0, t.TY);
		tx1 = std::max(tx1, t.TX + 1);
		ty1 = std::max(ty1, t.TY + 1);
	}
	_HdrRect[0] = std::clamp(tx0 * GPU_LIGHT_TILE - GpuLightLook::BLOOM_MARGIN, 0, world_w);
	_HdrRect[1] = std::clamp(ty0 * GPU_LIGHT_TILE - GpuLightLook::BLOOM_MARGIN, 0, world_h);
	_HdrRect[2] = std::clamp(tx1 * GPU_LIGHT_TILE + GpuLightLook::BLOOM_MARGIN, 0, world_w);
	_HdrRect[3] = std::clamp(ty1 * GPU_LIGHT_TILE + GpuLightLook::BLOOM_MARGIN, 0, world_h);
	if (_HdrRect[0] >= _HdrRect[2] || _HdrRect[1] >= _HdrRect[3]) {
		return false;
	}

	// Energy: world pixels.
	GpuPostRect local[64];
	int const local_count = std::min(piece_count, 64);
	for (int i = 0; i < local_count; ++i) {
		local[i] = { pieces[i].X0 - origin_x, pieces[i].Y0 - origin_y, pieces[i].X1 - origin_x, pieces[i].Y1 - origin_y };
		local[i].X0 = std::clamp(local[i].X0, 0, world_w);
		local[i].X1 = std::clamp(local[i].X1, 0, world_w);
		local[i].Y0 = std::clamp(local[i].Y0, 0, world_h);
		local[i].Y1 = std::clamp(local[i].Y1, 0, world_h);
	}
	bgfx::setViewFrameBuffer(energy_view, _EnergyFb);
	bgfx::setViewRect(energy_view, 0, 0, uint16_t(_HdrW * _HdrN), uint16_t(_HdrH * _HdrN));
	bgfx::setViewClear(energy_view, BGFX_CLEAR_COLOR, 0x00000000);
	Set_View_Ortho(energy_view, _HdrW * _HdrN, _HdrH * _HdrN, SceneGrid{ _HdrN, 0, 0, _HdrW, _HdrH });
	bgfx::setViewMode(energy_view, bgfx::ViewMode::Sequential);
	bgfx::touch(energy_view);
	Submit_Tiles(GPU_LIGHT_FLASH, _Tiles[GPU_LIGHT_FLASH], energy_view, 0, 0, depth_tex_idx, color_tex_idx, local, local_count, true, BGFX_STATE_WRITE_RGB, 0);

	/*
	 * Bloom: down from the energy (over-range part only) to half, quarter, eighth and sixteenth
	 * size, then back up, each level added onto the one below. Keep the full texture stride for
	 * UVs but shade only the active view and a filter border. Clear unused texels on the way down.
	 */
	uint32_t const lin = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	auto bloom_pass = [&](int vi, bgfx::FrameBufferHandle dst, int dw, int dh, bgfx::TextureHandle src, int sw, int sh, float mode, bool add) {
		bgfx::ViewId const view = bloom_views[vi];
		int const scale = _HdrW / dw;
		int const active_w = std::min(dw, (world_w + scale - 1) / scale + 4);
		int const active_h = std::min(dh, (world_h + scale - 1) / scale + 4);
		bool const padded = active_w < dw || active_h < dh;
		bgfx::setViewFrameBuffer(view, dst);
		bgfx::setViewRect(view, 0, 0, uint16_t(dw), uint16_t(dh));
		bgfx::setViewClear(view, !add && padded ? BGFX_CLEAR_COLOR : BGFX_CLEAR_NONE, 0x00000000);
		Set_View_Ortho(view, dw, dh);
		bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
		// z: map pixels a source texel is finer than, so that the first level still halves the map's (the radius on the map stays).
		float const mode_params[4] = { mode, GpuLightLook::HDR_HOT, (vi == 0 && _HdrN > 1) ? float(_HdrN) : 0.0f, 0.0f };
		float const size_params[4] = { 1.0f / float(sw), 1.0f / float(sh), 1.0f / float(dw), 1.0f / float(dh) };
		bgfx::setTexture(0, _BloomSampler, src, lin);
		bgfx::setTexture(1, _BloomAuxSampler, src, lin);
		bgfx::setUniform(_BloomMode, mode_params);
		bgfx::setUniform(_BloomSize, size_params);
		uint64_t const state = add
			? (BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_ADD)
			: BGFX_STATE_WRITE_RGB;
		Submit_Full_Quad(view, _BloomProg, state, active_w, active_h);
	};
	bloom_pass(0, _BloomFb[0], _BloomW[0], _BloomH[0], bgfx::getTexture(_EnergyFb), _HdrW * _HdrN, _HdrH * _HdrN, 0.0f, false);
	for (int i = 1; i < BLOOM_LEVELS; ++i) {
		bloom_pass(i, _BloomFb[i], _BloomW[i], _BloomH[i], bgfx::getTexture(_BloomFb[i - 1]), _BloomW[i - 1], _BloomH[i - 1], 1.0f, false);
	}
	for (int i = BLOOM_LEVELS - 2, vi = BLOOM_LEVELS; i >= 0; --i, ++vi) {
		bloom_pass(vi, _BloomFb[i], _BloomW[i], _BloomH[i], bgfx::getTexture(_BloomFb[i + 1]), _BloomW[i + 1], _BloomH[i + 1], 2.0f, true);
	}
	_HdrDrawn = true;
	return true;
}


/// <summary>
/// The resolve, in the interface view where the FLASH list was drawn: a copy of the scene over
/// the resolve's rectangle (the blit runs before this view's draws, so it holds the picture after
/// the weather and the haze), then S + max(b - S, 0)(1 - exp(-E')) there, no blending; pixels
/// no flash or bloom reaches are discarded and keep their colour bit for bit.
/// </summary>
bool GpuLight_Submit_Hdr_Resolve(uint16_t view_id, uint16_t scene_tex_idx, int scene_w, int scene_h, int origin_x, int origin_y, GpuPostRect const * pieces, int piece_count, float brightness)
{
	if (!_HdrDrawn || pieces == nullptr || piece_count <= 0 || !bgfx::isValid(_BaseCopy)) {
		return false;
	}
	bgfx::TextureHandle const scene = { scene_tex_idx };
	if (!bgfx::isValid(scene) || TransientBuf::Avail_Vertices(4, _Layout) < 4 || TransientBuf::Avail_Indices(6) < 6) {
		return false;
	}
	_HdrDrawn = false;
	ClampedBlitRect blit_rect{};
	SceneGrid const & grid = Scene_Grid();
	int const n = _HdrN;
	if (n != grid.Density || !Compute_Shake_Blit_Rect(_HdrRect[0] * n, _HdrRect[1] * n, _HdrRect[2] * n, _HdrRect[3] * n, _HdrW * n, _HdrH * n,
		(origin_x - grid.X) * n, (origin_y - grid.Y) * n, n > 1 ? grid.Width * n : scene_w, n > 1 ? grid.Height * n : scene_h, blit_rect)) {
		return false;
	}
	int const crx0 = blit_rect.DstX0 / n;		// Whole map pixels: every bound above is.
	int const cry0 = blit_rect.DstY0 / n;
	int const crx1 = (blit_rect.DstX0 + blit_rect.Width) / n;
	int const cry1 = (blit_rect.DstY0 + blit_rect.Height) / n;
	bgfx::blit(view_id, _BaseCopy, uint16_t(blit_rect.DstX0), uint16_t(blit_rect.DstY0), scene, uint16_t(blit_rect.SrcX0), uint16_t(blit_rect.SrcY0),
		uint16_t(blit_rect.Width), uint16_t(blit_rect.Height));

	bgfx::TransientVertexBuffer tvb;
	bgfx::TransientIndexBuffer tib;
	bgfx::allocTransientVertexBuffer(&tvb, 4, _Layout);
	bgfx::allocTransientIndexBuffer(&tib, 6);
	LightVertex * v = reinterpret_cast<LightVertex *>(tvb.data);
	float const x0 = float(origin_x + crx0);
	float const y0 = float(origin_y + cry0);
	float const x1 = float(origin_x + crx1);
	float const y1 = float(origin_y + cry1);
	v[0] = { x0, y0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	v[1] = { x1, y0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	v[2] = { x1, y1, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	v[3] = { x0, y1, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
	idx[0] = 0; idx[1] = 1; idx[2] = 2; idx[3] = 0; idx[4] = 2; idx[5] = 3;

	float const view_params[4] = { float(origin_x), float(origin_y), float(_HdrW), float(_HdrH) };
	// The shader removes the shake origin, so only interior world edges need a feather.
	float const rect[4] = {
		(_HdrRect[0] > 0) ? float(_HdrRect[0]) : -48.0f,
		(_HdrRect[1] > 0) ? float(_HdrRect[1]) : -48.0f,
		(_HdrRect[2] < _View.Width) ? float(_HdrRect[2]) : float(_HdrW) + 48.0f,
		(_HdrRect[3] < _View.Height) ? float(_HdrRect[3]) : float(_HdrH) + 48.0f
	};
	float const tone_params[4] = {
		GpuLightLook::HDR_HOT,
		GpuLightLook::HDR_SPILL,
		GpuLightLook::BLOOM_GAIN * Dev_Look(DEVLOOK_BLOOM) / float(BLOOM_LEVELS),		// The chain sums four levels.
		std::clamp(brightness, 0.0f, 1.0f)
	};
	// x: 1 spotlight overlay; y: light gain; z: hot core share.
	float const mode_params[4] = { 1.0f, 2.4f, 0.22f, 0.0f };
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint32_t const lin = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	for (int pi = 0; pi < piece_count; ++pi) {
		GpuPostRect const & p = pieces[pi];
		int sx0 = 0, sy0 = 0, sx1 = 0, sy1 = 0;
		if (!Clamp_Scissor_Rect(p.X0, p.Y0, p.X1, p.Y1, origin_x + crx0, origin_y + cry0, std::min(origin_x + crx1, scene_w), std::min(origin_y + cry1, scene_h), sx0, sy0, sx1, sy1)) {
			continue;
		}
		int sx = 0, sy = 0, sw = 0, sh = 0;
		if (!Scene_Scissor(sx0, sy0, sx1, sy1, sx, sy, sw, sh)) {
			continue;
		}
		bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
		bgfx::setTexture(0, _BaseSampler, _BaseCopy, point);
		bgfx::setTexture(1, _EnergySampler, bgfx::getTexture(_EnergyFb), point);
		bgfx::setTexture(2, _BloomTexSampler, bgfx::getTexture(_BloomFb[0]), lin);
		bgfx::setUniform(_ResolveView, view_params);
		bgfx::setUniform(_ResolveRect, rect);
		bgfx::setUniform(_ResolveTone, tone_params);
		bgfx::setUniform(_ResolveMode, mode_params);
		bgfx::setVertexBuffer(0, &tvb);
		bgfx::setIndexBuffer(&tib);
		bgfx::setState(BGFX_STATE_WRITE_RGB);
		bgfx::submit(view_id, _ResolveProg);
	}
	return true;
}


namespace {

bool Ensure_God_Ray_Fb(int world_w, int world_h)
{
	if (_GodRayFailed || world_w <= 0 || world_h <= 0) {
		return false;
	}
	int const hw = std::max(1, (world_w + 1) / 2);
	int const hh = std::max(1, (world_h + 1) / 2);
	int const limit = int(bgfx::getCaps()->limits.maxTextureSize);
	if (hw > limit || hh > limit) return false;
	int const padded_w = std::min(limit, (hw + 63) & ~63);
	int const padded_h = std::min(limit, (hh + 63) & ~63);
	bool const shrink = 3 * padded_w <= 2 * _GodRayW || 3 * padded_h <= 2 * _GodRayH;
	if (!shrink && _GodRayW >= hw && _GodRayH >= hh && bgfx::isValid(_GodRayFb)) {
		return true;
	}
	if (bgfx::isValid(_GodRayFb)) {
		bgfx::TextureHandle const tex = bgfx::getTexture(_GodRayFb);
		if (bgfx::isValid(tex)) { g_bgfxHooks.Pre_Free_Texture(tex.idx); }
		bgfx::destroy(_GodRayFb);
		_GodRayFb = BGFX_INVALID_HANDLE;
	}
	int const cap_w = shrink ? padded_w : std::max(_GodRayW, padded_w);
	int const cap_h = shrink ? padded_h : std::max(_GodRayH, padded_h);
	_GodRayW = _GodRayH = 0;
	bgfx::TextureFormat::Enum fmt = bgfx::TextureFormat::RG16F;
	if (!bgfx::isTextureValid(0, false, 1, fmt, BGFX_TEXTURE_RT)) {
		fmt = bgfx::TextureFormat::RGBA16F;
	}
	if (!bgfx::isTextureValid(0, false, 1, fmt, BGFX_TEXTURE_RT)) {
		_GodRayFailed = true;
		return false;
	}
	uint64_t const rt = BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	_GodRayFb = bgfx::createFrameBuffer(uint16_t(cap_w), uint16_t(cap_h), fmt, rt);
	if (!bgfx::isValid(_GodRayFb)) {
		_GodRayFailed = true;
		return false;
	}
	_GodRayW = cap_w;
	_GodRayH = cap_h;
	return true;
}

bool Ensure_God_Ray_Map(void)
{
	if (_OccCpu.size() < size_t(GPU_LIGHT_OCC_W) * size_t(GPU_LIGHT_OCC_H) || !_OccReady) {
		return false;
	}
	int const W = GPU_LIGHT_OCC_W;
	int const H = GPU_LIGHT_OCC_H;
	if (!bgfx::isValid(_GodRayMapTex)) {
		_GodRayMapRg16 = bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RG16, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		bgfx::TextureFormat::Enum const fmt = _GodRayMapRg16 ? bgfx::TextureFormat::RG16 : bgfx::TextureFormat::RGBA16;
		_GodRayMapTex = bgfx::createTexture2D(uint16_t(W), uint16_t(H), false, 1, fmt,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		if (!bgfx::isValid(_GodRayMapTex)) {
			return false;
		}
		_GodRayMapValid = false;
		_GodRayMapDirty = true;
	}
	bool const stretch_changed = !_GodRayMapValid
		|| std::abs(_GodRays.SunX - _RaySunX) > 0.005f || std::abs(_GodRays.SunY - _RaySunY) > 0.005f
		|| std::abs(_GodRays.Tan - _RayTan) > 0.01f * std::max(_RayTan, 0.1f)
		|| std::abs(_GodRays.Stretch - _GodRayMapStretch) > 0.01f * std::max(_GodRayMapStretch, 0.1f);
	if (!stretch_changed && !_GodRayMapDirty) {
		return true;
	}

	// Rays and their lateral envelope can only change within this halo of an edited occluder.
	int const pad = SunShadow::REACH_CELLS + 4;
	int const bx0 = stretch_changed ? 0 : std::max(0, _RayDirty[0] - pad);
	int const by0 = stretch_changed ? 0 : std::max(0, _RayDirty[1] - pad);
	int const bx1 = stretch_changed ? W : std::min(W, _RayDirty[2] + pad);
	int const by1 = stretch_changed ? H : std::min(H, _RayDirty[3] + pad);
	_GodRayS.resize(size_t(W) * size_t(H));
	_GodRayE.resize(size_t(W) * size_t(H));

	if (bx0 < bx1 && by0 < by1) {
		float const inv_occ = 1.0f / GPU_LIGHT_OCC_SCALE;
		auto sample_occ = [&](float fx, float fy) -> float {
			float const px = std::clamp(fx - 0.5f, 0.0f, float(W - 1));
			float const py = std::clamp(fy - 0.5f, 0.0f, float(H - 1));
			int const x0 = int(px);
			int const y0 = int(py);
			int const x1 = std::min(x0 + 1, W - 1);
			int const y1 = std::min(y0 + 1, H - 1);
			float const tx = px - float(x0);
			float const ty = py - float(y0);
			float const a = float(_OccCpu[size_t(y0) * size_t(W) + size_t(x0)]) * inv_occ;
			float const b = float(_OccCpu[size_t(y0) * size_t(W) + size_t(x1)]) * inv_occ;
			float const c = float(_OccCpu[size_t(y1) * size_t(W) + size_t(x0)]) * inv_occ;
			float const d = float(_OccCpu[size_t(y1) * size_t(W) + size_t(x1)]) * inv_occ;
			return (a + (b - a) * tx) * (1.0f - ty) + (c + (d - c) * tx) * ty;
		};
		auto sample_s = [&](float fx, float fy) -> float {
			float const px = std::clamp(fx - 0.5f, 0.0f, float(W - 1));
			float const py = std::clamp(fy - 0.5f, 0.0f, float(H - 1));
			int const x0 = int(px);
			int const y0 = int(py);
			int const x1 = std::min(x0 + 1, W - 1);
			int const y1 = std::min(y0 + 1, H - 1);
			float const tx = px - float(x0);
			float const ty = py - float(y0);
			float const a = _GodRayS[size_t(y0) * size_t(W) + size_t(x0)];
			float const b = _GodRayS[size_t(y0) * size_t(W) + size_t(x1)];
			float const c = _GodRayS[size_t(y1) * size_t(W) + size_t(x0)];
			float const d = _GodRayS[size_t(y1) * size_t(W) + size_t(x1)];
			return (a + (b - a) * tx) * (1.0f - ty) + (c + (d - c) * tx) * ty;
		};

		// Pass 1: shadow-top map S(c) = max_k [occ(c + k * d) - k * L * tanE], k = 0.5, 1..27.
		// A partial update must keep the same projection as the rest of the cached map.
		float const sx = stretch_changed ? _GodRays.SunX : _RaySunX;
		float const sy = stretch_changed ? _GodRays.SunY : _RaySunY;
		float const fall = SunShadow::CELL_LEPTONS / std::max(stretch_changed ? _GodRays.Tan : _RayTan, 0.1f);
		if (stretch_changed) {
			_RayMaxOcc = 0;
		}
		for (int y = by0; y < by1; ++y) {
			auto const row = _OccCpu.begin() + size_t(y) * W;
			_RayMaxOcc = std::max(_RayMaxOcc, *std::max_element(row + bx0, row + bx1));
		}
		float const max_occ = float(_RayMaxOcc) * inv_occ;
		for (int y = by0; y < by1; ++y) {
			float const cy = float(y) + 0.5f;
			for (int x = bx0; x < bx1; ++x) {
				float const cx = float(x) + 0.5f;
				float best = 0.0f;
				float const v0 = sample_occ(cx + sx * 0.5f, cy + sy * 0.5f) - 0.5f * fall;
				if (v0 > best) {
					best = v0;
				}
				for (int k = 1; k <= SunShadow::REACH_CELLS; ++k) {
					float const fk = float(k);
					if (max_occ - fk * fall <= best) {
						break;
					}
					float const v = sample_occ(cx + sx * fk, cy + sy * fk) - fk * fall;
					if (v > best) {
						best = v;
					}
				}
				_GodRayS[size_t(y) * size_t(W) + size_t(x)] = best;
			}
		}

		// Pass 2: separable transverse edge-contrast map E(c) across +-2.0 cells perpendicular to sun,
		// tapering ~0.9 level (94 lp) per cell so ONLY lit air with dark air beside it contributes.
		float const perp_x = sy;
		float const perp_y = -sx;
		float const taper_per_cell = SunShadow::LEVEL_LEPTONS * 0.90f;
		for (int y = by0; y < by1; ++y) {
			float const cy = float(y) + 0.5f;
			for (int x = bx0; x < bx1; ++x) {
				float const cx = float(x) + 0.5f;
				float best = _GodRayS[size_t(y) * size_t(W) + size_t(x)];
				for (int s = -8; s <= 8; ++s) {
					if (s == 0) {
						continue;
					}
					float const o = float(s) * 0.25f;
					float const v = sample_s(cx + perp_x * o, cy + perp_y * o) - std::abs(o) * taper_per_cell;
					if (v > best) {
						best = v;
					}
				}
				_GodRayE[size_t(y) * size_t(W) + size_t(x)] = best;
			}
		}
	}

	auto encode_u16 = [](float leptons) -> uint16_t {
		return uint16_t(std::clamp(int(leptons * GPU_LIGHT_OCC_SCALE + 0.5f), 0, 65535));
	};
	int const channels = _GodRayMapRg16 ? 2 : 4;
	int const ux0 = _GodRayMapValid ? bx0 : 0;
	int const uy0 = _GodRayMapValid ? by0 : 0;
	int const uw = _GodRayMapValid ? (bx1 - bx0) : W;
	int const uh = _GodRayMapValid ? (by1 - by0) : H;
	if (uw > 0 && uh > 0) {
		_GodRayUpload.resize(size_t(uw) * size_t(uh) * size_t(channels));
		for (int y = 0; y < uh; ++y) {
			size_t const src_row = size_t(uy0 + y) * size_t(W) + size_t(ux0);
			uint16_t * dst_row = _GodRayUpload.data() + size_t(y) * size_t(uw) * size_t(channels);
			for (int x = 0; x < uw; ++x) {
				uint16_t const s16 = encode_u16(_GodRayS[src_row + size_t(x)]);
				uint16_t const e16 = encode_u16(_GodRayE[src_row + size_t(x)]);
				dst_row[size_t(x) * size_t(channels) + 0] = s16;
				dst_row[size_t(x) * size_t(channels) + 1] = e16;
				if (channels == 4) {
					dst_row[size_t(x) * 4 + 2] = 0;
					dst_row[size_t(x) * 4 + 3] = 0;
				}
			}
		}
		bgfx::updateTexture2D(_GodRayMapTex, 0, 0, uint16_t(ux0), uint16_t(uy0), uint16_t(uw), uint16_t(uh),
			bgfx::copy(_GodRayUpload.data(), uint32_t(_GodRayUpload.size() * sizeof(uint16_t))));
	}
	_GodRayMapValid = true;
	_GodRayMapDirty = false;
	if (stretch_changed) {
		_GodRayMapStretch = _GodRays.Stretch;
		_RaySunX = _GodRays.SunX;
		_RaySunY = _GodRays.SunY;
		_RayTan = _GodRays.Tan;
	}
	return true;
}

}	// namespace


void GpuLight_Set_God_Rays(GpuGodRaysParams const & params)
{
	_GodRays = params;
}


float GpuLight_Get_Depth_Bias(void)
{
	return _View.DepthBias;
}


bool GpuLight_God_Rays_Wanted(void)
{
	return _Ready && _GodRays.Active && _GodRays.Strength > 0.001f && _OccReady && !_GodRayFailed
		&& bgfx::isValid(_BloomProg) && bgfx::isValid(_GodRayProj);
}


bool GpuLight_Submit_God_Rays_March(uint16_t view_id, int world_w, int world_h, uint16_t depth_tex_idx)
{
	_GodRayDrawn = false;
	if (!GpuLight_God_Rays_Wanted() || world_w <= 0 || world_h <= 0 || world_w != _View.Width || world_h != _View.Height) {
		return false;
	}
	bgfx::TextureHandle const depth = { depth_tex_idx };
	if (!bgfx::isValid(depth) || !Ensure_God_Ray_Map() || !Ensure_God_Ray_Fb(world_w, world_h)) {
		return false;
	}
	bgfx::ViewId const view = bgfx::ViewId(view_id);
	int const active_w = (world_w + 1) / 2;
	int const active_h = (world_h + 1) / 2;
	bool const padded = active_w < _GodRayW || active_h < _GodRayH;
	bgfx::setViewFrameBuffer(view, _GodRayFb);
	bgfx::setViewRect(view, 0, 0, uint16_t(_GodRayW), uint16_t(_GodRayH));
	bgfx::setViewClear(view, padded ? BGFX_CLEAR_COLOR : BGFX_CLEAR_NONE, 0x00000000);
	Set_View_Ortho(view, _GodRayW, _GodRayH);
	bgfx::setViewMode(view, bgfx::ViewMode::Sequential);

	float const ray_xy = 0.5f * _View.ZPixPerLepton * (256.0f / 12.0f);
	// Exact 3D sun ray projected onto screen pixels (for crisp world-locked parallel streaks in mode 3).
	float const rx = -_GodRays.SunX;
	float const ry = -_GodRays.SunY;
	float const rz = -1.0f / std::max(_GodRays.Tan, 0.1f);
	float const sx_raw = (rx - ry) * (24.0f / 256.0f);
	float const sy_raw = (rx + ry) * (12.0f / 256.0f) - rz * _View.ZPixPerLepton;
	float const slen = std::sqrt(sx_raw * sx_raw + sy_raw * sy_raw);
	float const ray_ux = (slen > 1.0e-5f) ? (sx_raw / slen) : SunShadow::PAINTED_DIR_X;
	float const ray_uy = (slen > 1.0e-5f) ? (sy_raw / slen) : SunShadow::PAINTED_DIR_Y;
	float const mode_params[4] = { 3.0f, _GodRays.Clock, ray_xy, 65535.0f / GPU_LIGHT_OCC_SCALE };
	float const size_params[4] = { float(world_w), float(world_h), 1.0f / float(world_w), 1.0f / float(world_h) };
	float const proj_params[4] = { float(_View.TacPixelX), float(_View.TacPixelY), _View.DepthBias, _View.ZPixPerLepton };
	float const sun_params[4] = { _GodRays.SunX, _GodRays.SunY, 1.0f / float(256 * GPU_LIGHT_OCC_W), 1.0f / float(256 * GPU_LIGHT_OCC_H) };
	float const color_params[4] = { ray_ux, ray_uy, _GodRays.GapMask, _GodRays.GapShift };
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint32_t const lin = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

	bgfx::setTexture(0, _BloomSampler, depth, point);
	bgfx::setTexture(1, _BloomAuxSampler, _GodRayMapTex, lin);
	bgfx::setUniform(_BloomMode, mode_params);
	bgfx::setUniform(_BloomSize, size_params);
	bgfx::setUniform(_GodRayProj, proj_params);
	bgfx::setUniform(_GodRaySun, sun_params);
	bgfx::setUniform(_GodRayColor, color_params);
	if (!Submit_Full_Quad(view, _BloomProg, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A, active_w, active_h)) {
		return false;
	}
	_GodRayDrawn = true;
	return true;
}


void GpuLight_Submit_God_Rays_Composite(uint16_t view_id, int origin_x, int origin_y, uint16_t depth_tex_idx, GpuPostRect const * pieces, int piece_count, float brightness)
{
	if (!_GodRayDrawn || pieces == nullptr || piece_count <= 0 || !bgfx::isValid(_GodRayFb) || _GodRayW <= 0 || _GodRayH <= 0) {
		return;
	}
	bgfx::TextureHandle const depth = { depth_tex_idx };
	if (!bgfx::isValid(depth) || TransientBuf::Avail_Vertices(4, _Layout) < 4 || TransientBuf::Avail_Indices(6) < 6) {
		return;
	}
	bgfx::TransientVertexBuffer tvb;
	bgfx::TransientIndexBuffer tib;
	bgfx::allocTransientVertexBuffer(&tvb, 4, _Layout);
	bgfx::allocTransientIndexBuffer(&tib, 6);
	LightVertex * v = reinterpret_cast<LightVertex *>(tvb.data);
	float const x0 = float(origin_x);
	float const y0 = float(origin_y);
	float const x1 = float(origin_x + _View.Width);
	float const y1 = float(origin_y + _View.Height);
	v[0] = { x0, y0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	v[1] = { x1, y0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	v[2] = { x1, y1, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	v[3] = { x0, y1, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
	uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
	idx[0] = 0; idx[1] = 1; idx[2] = 2; idx[3] = 0; idx[4] = 2; idx[5] = 3;

	float const mode_params[4] = { 4.0f, 0.0f, 1.0f / float(_GodRayW), 1.0f / float(_GodRayH) };
	float const size_params[4] = { float(origin_x), float(origin_y), float(_View.Width), float(_View.Height) };
	float const proj_params[4] = { float(_View.TacPixelX), float(_View.TacPixelY), _View.DepthBias, _View.ZPixPerLepton };
	float const sun_params[4] = { _GodRays.SunX, _GodRays.SunY, 1.0f / float(256 * GPU_LIGHT_OCC_W), 1.0f / float(256 * GPU_LIGHT_OCC_H) };
	float const color_params[4] = { _GodRays.BeamRgb[0], _GodRays.BeamRgb[1], _GodRays.BeamRgb[2], _GodRays.Strength };
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_COLOR);
	uint32_t rgba = 0;
	if (brightness < 0.999f) {
		uint32_t const level = uint32_t(std::clamp(brightness, 0.0f, 1.0f) * 255.0f + 0.5f);
		rgba = (level << 24) | (level << 16) | (level << 8) | 0xFFu;
		state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_FACTOR, BGFX_STATE_BLEND_INV_SRC_COLOR);
	}

	for (int pi = 0; pi < piece_count; ++pi) {
		GpuPostRect const & p = pieces[pi];
		int sx = 0, sy = 0, sw = 0, sh = 0;
		if (!Scene_Scissor(p.X0, p.Y0, p.X1, p.Y1, sx, sy, sw, sh)) {
			continue;
		}
		bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
		bgfx::setTexture(0, _BloomSampler, bgfx::getTexture(_GodRayFb), point);
		bgfx::setTexture(1, _BloomAuxSampler, depth, point);
		bgfx::setUniform(_BloomMode, mode_params);
		bgfx::setUniform(_BloomSize, size_params);
		bgfx::setUniform(_GodRayProj, proj_params);
		bgfx::setUniform(_GodRaySun, sun_params);
		bgfx::setUniform(_GodRayColor, color_params);
		bgfx::setVertexBuffer(0, &tvb);
		bgfx::setIndexBuffer(&tib);
		bgfx::setState(state, rgba);
		bgfx::submit(bgfx::ViewId(view_id), _BloomProg);
	}
}
