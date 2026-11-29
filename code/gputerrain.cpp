// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

#include "gputerrain.h"
#include "cliffcollapse.h"
#include "frameprof.h"

#if OPENTS_GPU_TERRAIN

#include "_convert.h"
#include "_mixfile.h"
#include "_rules.h"

#include "_tactica.h"
#include "abuffer.h"
#include "accessoptions.h"
#include "alphalighting.h"
#include "alphashp.h"
#include "cell.h"
#include "compositedirty.h"
#include "dbgprint.h"
#include "transientbuf.h"
#include "devoptions.h"
#include "dsurface.h"
#include "gpucompare.h"
#include "groundvar.h"
#include "gpulight.h"
#include "gpumaterial.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "inline.h"
#include "isotype.h"
#include "isotype.hh"
#include "latblend.h"
#include "globals.h"
#include "smudtype.h"
#include "lightcon.h"
#include "map.h"
#include "mixfile.h"
#include "goptions.h"
#include "overtype.h"
#include "palette.h"
#include "renderinterp.h"
#include "scenario.h"
#include "seastate.h"
#include "waterbody.h"
#include "session.h"
#include "shapeset.h"
#include "shroudfx.h"
#include "spawner.h"
#include "surface.h"
#include "tactical.h"
#include "viewdiag.h"
#include "zbuffer.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <array>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <vector>

extern PaletteClass IsoTilePalette;

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
#include <dxbc/vs_gputerrain.sc.bin.h>
#include <dxbc/fs_gputerrain.sc.bin.h>
#include <dxil/vs_gputerrain.sc.bin.h>
#include <dxil/fs_gputerrain.sc.bin.h>
#include <spirv/vs_gputerrain.sc.bin.h>
#include <spirv/fs_gputerrain.sc.bin.h>

#if __has_include(<dxbc/vs_gpulight.sc.bin.h>)
#include <dxbc/vs_gpulight.sc.bin.h>
#include <dxbc/fs_gpulight.sc.bin.h>
#include <dxil/vs_gpulight.sc.bin.h>
#include <dxil/fs_gpulight.sc.bin.h>
#include <spirv/vs_gpulight.sc.bin.h>
#include <spirv/fs_gpulight.sc.bin.h>
#define OPENTS_GPU_LIGHT_SHADERS 1
#else
#define OPENTS_GPU_LIGHT_SHADERS 0
#endif

// Water effects over the shown world (puddles, mist, waterfall plumes): vs_glow + fs_waterfx.
#if __has_include(<dxbc/fs_waterfx.sc.bin.h>)
#include <dxbc/vs_glow.sc.bin.h>
#include <dxbc/fs_waterfx.sc.bin.h>
#include <dxil/vs_glow.sc.bin.h>
#include <dxil/fs_waterfx.sc.bin.h>
#include <spirv/vs_glow.sc.bin.h>
#include <spirv/fs_waterfx.sc.bin.h>
#define OPENTS_GPU_WATERFX_SHADERS 1
#else
#define OPENTS_GPU_WATERFX_SHADERS 0
#endif
#endif

extern AlphaLightingRemapInitClass AlphaLightingRemapInit;

namespace {

static int const TILE_W = 48;
static int const TILE_H = 24;

/*
 * One RG8 atlas holds every tile image and its Z bytes (R = palette index, G = Z byte), so a
 * tile is uploaded once per theater. 4096 x 4096 holds about 13,000 diamonds plus extra images;
 * it is only reset when a single view cannot fit (logged as atlas_full).
 */
static int const TILE_ATLAS_W = 4096;
static int const TILE_ATLAS_H = 4096;
static int const LIGHT_ATLAS_W = 1024;
static int const LIGHT_ATLAS_H = 1024;

/*
 * Drawer colour table: RG8 holding each LightConvertClass's IntensityTranslator as 565 (low byte,
 * high byte). A slot is 256 x 64 texels; 16 slots side by side per band of rows. A drawer keeps
 * its slot for as long as it exists and is only re-uploaded when its translator changes.
 */
static int const LUT_SLOT_W = 256;
static int const LUT_ROWS_PER_SLOT = 64;
static int const LUT_SLOTS_PER_ROW = 16;
static int const MAX_DRAWER_SLOTS = 2048;
static int const PALETTE_LUT_W = LUT_SLOT_W * LUT_SLOTS_PER_ROW;
static int const PALETTE_LUT_H = (MAX_DRAWER_SLOTS / LUT_SLOTS_PER_ROW) * LUT_ROWS_PER_SLOT;

static float const TERRAIN_FLAG_USE_Z = 1.0f;
static float const TERRAIN_FLAG_EXTRA = 2.0f;
static float const TERRAIN_FLAG_RAMP = 4.0f;		// Times the tile's ramp type (0 .. 20), diamonds only.
static float const TERRAIN_FLAG_OWNER_INSIDE = 128.0f;	// The tile's cell is on the playable map (its extra image is not edge faded).
static float const TERRAIN_FLAG_LIFT = 256.0f;		// Times the tile's lift in levels (0 .. 30), for the edge fade.

/*
 * The CPU floors after every alpha shape multiply (BrightnessTable). The light pass subtracts
 * this bias in the same blend so that the consumers' round() gives the CPU's floor; see
 * fs_gpulight.sc. Only exact on an R32F light target.
 */
static float const ALPHA_FLOOR_BIAS = (0.5f - 0.5f / 127.0f) / 127.0f;

struct TerrainInstance
{
	float X, Y, W, H;
	float AtlasX, AtlasY, LutX, LutY;
	float BaseDepth, Shade, Flags, Pad;
};

struct TerrainRun
{
	bool UseZ = false;
	uint32_t Start = 0;
	uint32_t Count = 0;
};

struct LightInstance
{
	float X, Y, W, H;
	float S_AtlasX, S_AtlasY, S_OffX, S_OffY;
	float S_W, S_H, F_AtlasX, F_AtlasY;
	float F_OffX, F_OffY, F_W, F_H;
};

struct TileCacheEntry
{
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
};

struct LightCacheEntry
{
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
};

struct DrawerSlot
{
	LightConvertClass const * Drawer = nullptr;
	uint64_t Hash = 0;
	uint32_t VerifiedGeneration = 0;
	uint32_t LastUsedPrepare = 0;
	int RedTint = 0;
	int GreenTint = 0;
	int BlueTint = 0;
	bool Uploaded = false;
};

enum TileSkipReason
{
	TILE_SKIP_NONE,
	TILE_SKIP_ART,		// No tile art or no drawer on the cell.
	TILE_SKIP_RECORD,	// The tile set has no record for the cell's subtile.
	TILE_SKIP_SLOT,		// No colour table slot, not even a borrowed one.
	TILE_SKIP_ATLAS		// The tile atlas is full for this frame.
};

struct PassStats
{
	uint32_t Tiles = 0;
	uint32_t Extras = 0;
	uint32_t TerrainDraws = 0;
	uint32_t LightCells = 0;
	uint32_t AlphaShapes = 0;
	uint32_t LutUploads = 0;
	uint32_t LutBytes = 0;
	uint32_t AtlasUploads = 0;
	uint32_t AtlasBytes = 0;
	uint32_t NoSlot = 0;
	uint32_t NoAtlas = 0;
	uint32_t BandMismatch = 0;
	uint32_t ExtraZMissing = 0;
	uint32_t TrueColourFallback = 0;	// True-colour slots filled from the 565 table (inputs did not reproduce it).
	uint32_t SlotBorrowed = 0;			// Cells drawn through the nearest tint's slot because their own drawer found none.
	uint32_t SkipArt = 0;
	uint32_t SkipRecord = 0;
	uint32_t SkipSlot = 0;
	uint32_t SkipAtlas = 0;
	uint32_t ZeroShade = 0;				// Tiles drawn with a tile brightness of zero (black by lighting, not by loss).
	uint32_t Backfills = 0;				// Cliff-top holes filled from a plateau neighbour (Note_Cliff_Backfill).
	int FirstBackfillX = -1;
	int FirstBackfillY = -1;
	int FirstSkipReason = TILE_SKIP_NONE;
	int FirstSkipX = 0;
	int FirstSkipY = 0;
};

enum class CompareState
{
	Idle,
	PendingCapture,
	Reading
};

static bool _Available = false;
static bool _InvalidateTheater = false;
static bool _TileAtlasFull = false;
static bool _LightAtlasFull = false;
static bool _SubmitPending = false;

/*
 * GPU world view, the only world renderer. _PreparedForView is
 * set by a Prepare drawn with the view on (and the sprite recorder running), _WorldReady once
 * that frame was submitted, so the presenter only ever shows a finished world frame.
 */
static bool _PreparedForView = false;
static bool _WorldReady = false;
static bool _WorldStatsPending = true;

static bgfx::ProgramHandle _TerrainProgram = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _LightProgram = BGFX_INVALID_HANDLE;

static bgfx::VertexLayout _QuadLayout;
static bgfx::VertexLayout _TerrainInstLayout;
static bgfx::VertexLayout _LightInstLayout;

static bgfx::VertexBufferHandle _QuadVb = BGFX_INVALID_HANDLE;
static bgfx::IndexBufferHandle _QuadIb = BGFX_INVALID_HANDLE;
static bgfx::DynamicVertexBufferHandle _TerrainInstBuffer = BGFX_INVALID_HANDLE;
static bgfx::DynamicVertexBufferHandle _LightInstBuffer = BGFX_INVALID_HANDLE;

static bgfx::UniformHandle _TileAtlasSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _LightRtSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _BandRemapSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _PaletteLutSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _LightAtlasSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _TerrainParams = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _LutParams = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _EdgeBoxParams = BGFX_INVALID_HANDLE;	// u_edgeBox and u_edgeFade (fs_gputerrain.sc).
static bgfx::UniformHandle _EdgeFadeParams = BGFX_INVALID_HANDLE;
// Water treatment (gputerrain.h GpuWaterLook, docs/gpu_water_stealth.md section 3), taken from
// the view when the frame is prepared.
static bgfx::UniformHandle _WaterParams = BGFX_INVALID_HANDLE;	// u_water[16].
static bool _WaterOn = false;
static float _WaterClock = 0.0f;
static int _WaterTacX = 0;
static int _WaterTacY = 0;
static GpuTerrainView _WaterView;		// The view's water inputs (wind, night, rain, ...), taken at prepare.
// Wet pavement (gputerrain.h GpuSurfaceLook PAVE_*, docs/gpu_weather_surfaces.md section 2),
// taken from the view when the frame is prepared. _PaveWet 0: no tile is tagged or touched.
static bgfx::UniformHandle _PaveParams = BGFX_INVALID_HANDLE;	// u_pave[3].
static float _PaveWet = 0.0f;
static float _PaveRain = 0.0f;
static bgfx::UniformHandle _LightParams = BGFX_INVALID_HANDLE;

/*
 * Water field (docs/gpu_water_stealth.md section 3.1): one RGBA8 texel per map cell (512 x 512,
 * indexed as the map's own cell array), sampled with bilinear filtering by the terrain, light and
 * water effect passes.
 *   r  shore distance of a water cell, cells / FIELD_REACH (0 on everything that is not water);
 *      water at another height counts as shore (a cliff edge).
 *   g  waterfall churn: 1 on the water at a waterfall's foot, down to 0 FALL_CHURN_CELLS away.
 *   b  mist proximity: 1 on water, down to 0 MIST_REACH cells inland.
 *   a  crater puddles: 255 under a crater smudge, 100 under a scorch mark, 0 elsewhere,
 *      refreshed for the cells walked each frame (smudges come and go in play).
 * r, g and b depend only on the cells' land types, heights and tiles. They are rebuilt when a
 * rolling check of 32 rows per frame finds a change (a bridge destroyed or repaired), on a theatre
 * change and when the frame counter goes back (a new game or a load). Render-only: the map is read,
 * never written.
 */
static int const FIELD_N = MAP_CELL_W;
static bgfx::TextureHandle _WaterFieldTex = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _WaterFieldSampler = BGFX_INVALID_HANDLE;
static std::vector<uint8_t> _WaterField;
static std::vector<uint32_t> _WaterRowSig;
// 1 on a shore, cliff/water or waterfall cell touching water: its diamond carries the shore-water code (blue art moves like water).
static std::vector<uint8_t> _WaterShore;
static bool _WaterFieldBuild = true;
static bool _WaterFieldUpload = false;
static int _WaterFieldScan = 0;
static int _WaterFieldFrame = -1;
// A waterfall's foot: the middle of the water cells below it, in cells, and their height.
struct WaterFallFoot
{
	float X;
	float Y;
	int Height;
	float DirX = 0.0f;		// Downstream, unit, cell axes (zero when the fall's cells were not found).
	float DirY = 0.0f;
	int TopHeight = 0;		// Height of the fall's top (the water above it).
	float LipX = 0.0f;		// Where the water above goes over, in cells (valid when HasLip).
	float LipY = 0.0f;
	bool HasLip = false;
};
static std::vector<WaterFallFoot> _WaterFallFeet;
// Current round waterfalls (RG8, 128 = zero, ground axes): a vector of strength 0..1 per cell.
static bgfx::TextureHandle _WaterFlowTex = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _WaterFlowSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _WaterFlowParams = BGFX_INVALID_HANDLE;	// u_waterFlow[3].
static std::vector<uint8_t> _WaterFlow;
static bool _WaterFlowUpload = false;
// Mist: how much mist there is now (0..1), smoothed over game frames, and the frame it was stepped.
static float _MistLevel = 0.0f;
static SeaState::Easer _Sea;			// The eased sea state and its extra wave clock (seastate.h).
static bgfx::UniformHandle _SeaParams = BGFX_INVALID_HANDLE;	// u_sea[9].
static int _MistFrame = -1;
// Water effects over the shown world (fs_waterfx.sc): program, inputs and what this frame holds.
static bgfx::ProgramHandle _WaterFxProgram = BGFX_INVALID_HANDLE;
static bgfx::VertexLayout _WaterFxLayout;
static bgfx::UniformHandle _WfSamplers[5] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
static bgfx::UniformHandle _WfParams[9] = {
	BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE,
	BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE
};
static int _PuddleCellsInView = 0;			// Crater or scorch cells walked this frame.
static int _PuddleBox[4] = { 0, 0, 0, 0 };	// Their box in tactical-view pixels (x0, y0, x1, y1).
static std::vector<float> _PlumePoints;		// Waterfall feet in view: tactical-view pixel x, y pairs.
struct WaterFxVertex
{
	float X, Y;
	float U, V;
	float K0, K1, K2, K3;
	float R, G, B, A;
};


static bool Water_Is_Fall_Tile(CellClass const & c)
{
	IsometricTileType const sets[4] = {
		IsometricTileTypeClass::WaterfallEast, IsometricTileTypeClass::WaterfallWest,
		IsometricTileTypeClass::WaterfallNorth, IsometricTileTypeClass::WaterfallSouth
	};
	int const counts[4] = { WATERFALL_EAST_COUNT, WATERFALL_WEST_COUNT, WATERFALL_NORTH_COUNT, WATERFALL_SOUTH_COUNT };
	for (int i = 0; i < 4; ++i) {
		if (sets[i] != ISOTILE_INVALID && int(c.ITType) >= int(sets[i]) && int(c.ITType) < int(sets[i]) + counts[i]) {
			return true;
		}
	}
	return false;
}


static uint32_t Water_Row_Signature(int y)
{
	uint32_t h = 2166136261u;
	for (int x = 0; x < FIELD_N; ++x) {
		Cell const c(x, y);
		uint32_t v = 0;
		if (Map.Is_Valid(c)) {
			CellClass const & cc = Map[c];
			v = 1u | ((cc.Land_Type() == LAND_WATER) ? 2u : 0u) | (uint32_t(uint8_t(cc.Height)) << 2) | (Water_Is_Fall_Tile(cc) ? 0x400u : 0u) | ((cc.Land_Type() == LAND_BEACH) ? 0x800u : 0u);
		}
		h = (h ^ v) * 16777619u;
	}
	return h;
}


/*
 * Two-pass 8-neighbour chamfer distance (1 and 1.414 per step). pass(i, j) says whether the
 * distance may flow from cell j into cell i; dist holds 0 at the seeds and a large value elsewhere.
 */
template <typename PassFn>
static void Water_Chamfer(std::vector<float> & dist, PassFn pass)
{
	int const n = FIELD_N;
	float const diag = 1.41421356f;
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			float d = dist[i];
			if (d <= 0.0f) {
				continue;
			}
			if (x > 0 && pass(i, i - 1)) d = std::min(d, dist[i - 1] + 1.0f);
			if (y > 0) {
				size_t const u = i - size_t(n);
				if (pass(i, u)) d = std::min(d, dist[u] + 1.0f);
				if (x > 0 && pass(i, u - 1)) d = std::min(d, dist[u - 1] + diag);
				if (x < n - 1 && pass(i, u + 1)) d = std::min(d, dist[u + 1] + diag);
			}
			dist[i] = d;
		}
	}
	for (int y = n - 1; y >= 0; --y) {
		for (int x = n - 1; x >= 0; --x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			float d = dist[i];
			if (d <= 0.0f) {
				continue;
			}
			if (x < n - 1 && pass(i, i + 1)) d = std::min(d, dist[i + 1] + 1.0f);
			if (y < n - 1) {
				size_t const b = i + size_t(n);
				if (pass(i, b)) d = std::min(d, dist[b] + 1.0f);
				if (x < n - 1 && pass(i, b + 1)) d = std::min(d, dist[b + 1] + diag);
				if (x > 0 && pass(i, b - 1)) d = std::min(d, dist[b - 1] + diag);
			}
			dist[i] = d;
		}
	}
}


/*
 * The current round each waterfall, inferred from where its falling cells stand against the water
 * below (the foot's downstream direction). Downstream of the foot, in water at the foot's height:
 * full strength, calming over FLOW_DOWN_CELLS and widening with distance; upstream, in the water
 * at the fall's top height: a pull toward the lip. The strongest current wins per cell. Cell axes
 * (dx, dy) map to ground axes (dx - dy, dx + dy).
 */
static void Water_Build_Flow(uint8_t const * kind, int8_t const * height)
{
	int const n = FIELD_N;
	size_t const count = size_t(n) * size_t(n);
	std::vector<float> fx(count, 0.0f);
	std::vector<float> fy(count, 0.0f);
	int const reach = int(GpuWaterLook::FLOW_DOWN_CELLS + GpuWaterLook::FLOW_WIDTH + GpuWaterLook::FLOW_SPREAD * GpuWaterLook::FLOW_DOWN_CELLS) + 2;
	for (WaterFallFoot const & foot : _WaterFallFeet) {
		if (foot.DirX * foot.DirX + foot.DirY * foot.DirY < 0.25f) {
			continue;
		}
		float const gx = foot.DirX - foot.DirY;
		float const gy = foot.DirX + foot.DirY;
		float const gl = std::sqrt(gx * gx + gy * gy);
		int const x0 = std::max(int(foot.X) - reach, 0);
		int const x1 = std::min(int(foot.X) + reach, n - 1);
		int const y0 = std::max(int(foot.Y) - reach, 0);
		int const y1 = std::min(int(foot.Y) + reach, n - 1);
		for (int y = y0; y <= y1; ++y) {
			for (int x = x0; x <= x1; ++x) {
				size_t const i = size_t(x) + size_t(y) * size_t(n);
				if (kind[i] != 2 && kind[i] != 4) {
					continue;
				}
				float const px = float(x) + 0.5f - foot.X;
				float const py = float(y) + 0.5f - foot.Y;
				float const along = px * foot.DirX + py * foot.DirY;
				float const across = px * foot.DirY - py * foot.DirX;
				float s = 0.0f;
				if (along >= 0.0f && int(height[i]) == foot.Height) {
					float const fall = 1.0f - std::min(along / GpuWaterLook::FLOW_DOWN_CELLS, 1.0f);
					float const w = GpuWaterLook::FLOW_WIDTH + GpuWaterLook::FLOW_SPREAD * along;
					s = fall * std::sqrt(fall) * std::exp(-(across * across) / (w * w));
				} else if (along < 0.0f && along > -(GpuWaterLook::FLOW_UP_CELLS + 2.0f) && int(height[i]) >= foot.TopHeight) {
					float const up = 1.0f - std::min((-along - 2.0f) / GpuWaterLook::FLOW_UP_CELLS, 1.0f);
					float const w = GpuWaterLook::FLOW_WIDTH * 1.2f;
					s = (along > -2.0f ? 1.0f : up) * GpuWaterLook::FLOW_UP_SHARE * std::exp(-(across * across) / (w * w));
				}
				if (s * s > fx[i] * fx[i] + fy[i] * fy[i]) {
					fx[i] = s * gx / gl;
					fy[i] = s * gy / gl;
				}
			}
		}
	}
	// The water bodies: class by width and size, and the current in river-like channels (waterbody.h).
	std::vector<uint8_t> wet(count, 0);
	for (size_t i = 0; i < count; ++i) {
		wet[i] = (kind[i] == 2) ? 1 : 0;
	}
	std::vector<WaterBody::Fall> falls;
	for (WaterFallFoot const & foot : _WaterFallFeet) {
		WaterBody::Fall f;
		f.X = foot.X;
		f.Y = foot.Y;
		f.DirX = foot.DirX;
		f.DirY = foot.DirY;
		f.LipX = foot.LipX;
		f.LipY = foot.LipY;
		f.HasLip = foot.HasLip;
		f.Height = foot.Height;
		f.TopHeight = foot.TopHeight;
		falls.push_back(f);
	}
	WaterBody::Analysis bodies;
	WaterBody::Analyse(n, wet.data(), height, falls, bodies);
	// Cell axes (dx, dy) to ground axes (dx - dy, dx + dy); the strongest current wins per cell, a fall's or a river's.
	float const root_half = 0.70710678f;
	for (size_t i = 0; i < count; ++i) {
		float const gx = (bodies.FlowX[i] - bodies.FlowY[i]) * root_half;
		float const gy = (bodies.FlowX[i] + bodies.FlowY[i]) * root_half;
		if (gx * gx + gy * gy > fx[i] * fx[i] + fy[i] * fy[i]) {
			fx[i] = gx;
			fy[i] = gy;
		}
	}
	// Class and shape: water cells carry their own; a cell next to water borrows the largest of its neighbours', so the
	// shore line, foam and the shore tiles' blue pixels read the water's class (bilinear sampling then never dips toward 0).
	std::vector<float> cls(count, 0.0f);
	std::vector<uint8_t> shp(count, 0);
	for (size_t i = 0; i < count; ++i) {
		cls[i] = bodies.Class[i];
		shp[i] = bodies.Shape[i];
	}
	for (int y = 1; y < n - 1; ++y) {
		for (int x = 1; x < n - 1; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (kind[i] == 2) {
				continue;
			}
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					size_t const j = size_t(x + dx) + size_t(y + dy) * size_t(n);
					if (kind[j] == 2 && bodies.Class[j] > cls[i]) {
						cls[i] = bodies.Class[j];
						shp[i] = bodies.Shape[j];
					}
				}
			}
		}
	}
	_WaterFlow.assign(count * 4u, 128);
	for (size_t i = 0; i < count; ++i) {
		_WaterFlow[i * 4u] = uint8_t(std::clamp(int(std::lround(128.0f + fx[i] * 127.0f)), 1, 255));
		_WaterFlow[i * 4u + 1u] = uint8_t(std::clamp(int(std::lround(128.0f + fy[i] * 127.0f)), 1, 255));
		_WaterFlow[i * 4u + 2u] = uint8_t(std::clamp(int(std::lround(cls[i] * 255.0f)), 0, 255));
		_WaterFlow[i * 4u + 3u] = shp[i];
	}
	_WaterFlowUpload = true;
	size_t channels = 0;
	for (WaterBody::Channel const & c : bodies.Channels) {
		channels += (c.Mode != WaterBody::FLOW_NONE) ? 1u : 0u;
	}
	DebugString("[WATERBODY] %d bodies, %d channels (%d with a current), %d falls\n", int(bodies.Bodies.size()), int(bodies.Channels.size()),
		int(channels), int(falls.size()));

}


/// <summary>
/// Rebuilds the r, g, b channels of the water field and the list of waterfall feet from the map
/// (read-only). The a channel (puddles) is kept.
/// </summary>
static void Water_Build_Field(void)
{
	int const n = FIELD_N;
	size_t const count = size_t(n) * size_t(n);
	enum : uint8_t { K_NONE = 0, K_LAND = 1, K_WATER = 2, K_FALL = 3, K_SHORE = 4 };
	std::vector<uint8_t> kind(count, K_NONE);
	std::vector<int8_t> height(count, 0);
	std::vector<uint8_t> beach(count, 0);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			Cell const c(x, y);
			if (!Map.Is_Valid(c)) {
				continue;
			}
			CellClass const & cc = Map[c];
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			kind[i] = (cc.Land_Type() == LAND_WATER) ? K_WATER : (Water_Is_Fall_Tile(cc) ? K_FALL : K_LAND);
			height[i] = int8_t(cc.Height);
			// Shore pieces are beach; the cliff/water and waterfall pieces paint their water on rock cells.
			IsometricTileType const wcliff = IsometricTileTypeClass::WaterCliffs;
			bool const wcliff_tile = wcliff != ISOTILE_INVALID && int(cc.ITType) >= int(wcliff) && int(cc.ITType) < int(wcliff) + WATER_CLIFFS_COUNT;
			beach[i] = (cc.Land_Type() == LAND_BEACH || (cc.Land_Type() == LAND_ROCK && (wcliff_tile || kind[i] == K_FALL))) ? 1 : 0;
		}
	}
	// A shore cell touching water gets the water layers, weighted per pixel by how blue its art is.
	// K_SHORE otherwise acts as land in every distance; a waterfall cell keeps K_FALL. Not in the snow
	// theatre, whose snow is as blue as its water.
	_WaterShore.assign(count, 0);
	bool const snow = (Scen != nullptr && Scen->Theater == THEATER_SNOW);
	for (int y = 1; y < n - 1 && !snow; ++y) {
		for (int x = 1; x < n - 1; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if ((kind[i] != K_LAND && kind[i] != K_FALL) || beach[i] == 0) {
				continue;
			}
			bool wet = false;
			for (int dy = -1; dy <= 1 && !wet; ++dy) {
				for (int dx = -1; dx <= 1 && !wet; ++dx) {
					wet = kind[size_t(x + dx) + size_t(y + dy) * size_t(n)] == K_WATER;
				}
			}
			if (wet) {
				_WaterShore[i] = 1;
			}
		}
	}
	for (size_t i = 0; i < count; ++i) {
		if (_WaterShore[i] != 0 && kind[i] == K_LAND) {
			kind[i] = K_SHORE;
		}
	}
	float const kFar = 1.0e9f;

	// r: shore distance, flowing only between water cells of the same height; anything else
	// (land, a waterfall, water at another height) is shore. Cells off the map are neither.
	std::vector<float> shore(count, 0.0f);
	for (size_t i = 0; i < count; ++i) {
		shore[i] = (kind[i] == K_WATER || kind[i] == K_NONE) ? kFar : 0.0f;
	}
	Water_Chamfer(shore, [&](size_t i, size_t j) {
		return kind[i] == K_WATER && (kind[j] != K_WATER || height[j] == height[i]);
	});
	// Water next to water at another height: that neighbour is shore for it.
	for (int y = 1; y < n - 1; ++y) {
		for (int x = 1; x < n - 1; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (kind[i] != K_WATER) {
				continue;
			}
			size_t const nb[4] = { i - 1, i + 1, i - size_t(n), i + size_t(n) };
			for (size_t j : nb) {
				if (kind[j] == K_WATER && height[j] != height[i]) {
					shore[i] = std::min(shore[i], 1.0f);
				}
			}
		}
	}

	// g: waterfall feet. A water cell is at a foot when a waterfall cell within two cells stands
	// higher than it (the water above a fall is level with the fall's top, so it is not a foot).
	std::vector<float> churn(count, kFar);
	std::vector<size_t> seeds;
	for (int y = 2; y < n - 2; ++y) {
		for (int x = 2; x < n - 2; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (kind[i] != K_WATER) {
				continue;
			}
			bool foot = false;
			for (int dy = -2; dy <= 2 && !foot; ++dy) {
				for (int dx = -2; dx <= 2 && !foot; ++dx) {
					size_t const j = size_t(x + dx) + size_t(y + dy) * size_t(n);
					foot = kind[j] == K_FALL && height[j] > height[i];
				}
			}
			if (foot) {
				churn[i] = 0.0f;
				seeds.push_back(i);
			}
		}
	}
	if (!seeds.empty()) {
		Water_Chamfer(churn, [&](size_t i, size_t j) {
			return kind[i] == K_WATER && kind[j] == K_WATER && height[j] == height[i];
		});
	}
	// One foot per fall: the seeds within three cells of each other are averaged.
	_WaterFallFeet.clear();
	std::vector<bool> used(seeds.size(), false);
	for (size_t s = 0; s < seeds.size(); ++s) {
		if (used[s]) {
			continue;
		}
		int const sx = int(seeds[s] % size_t(n));
		int const sy = int(seeds[s] / size_t(n));
		float ax = 0.0f;
		float ay = 0.0f;
		float fax = 0.0f;
		float fay = 0.0f;
		int fm = 0;
		int top = int(height[seeds[s]]);
		int m = 0;
		for (size_t t = s; t < seeds.size(); ++t) {
			int const tx = int(seeds[t] % size_t(n));
			int const ty = int(seeds[t] / size_t(n));
			if (!used[t] && std::abs(tx - sx) <= 3 && std::abs(ty - sy) <= 3 && height[seeds[t]] == height[seeds[s]]) {
				used[t] = true;
				ax += float(tx) + 0.5f;
				ay += float(ty) + 0.5f;
				++m;
				for (int dy = -2; dy <= 2; ++dy) {
					for (int dx = -2; dx <= 2; ++dx) {
						size_t const j = size_t(tx + dx) + size_t(ty + dy) * size_t(n);
						if (kind[j] == K_FALL && height[j] > height[seeds[t]]) {
							fax += float(tx + dx) + 0.5f;
							fay += float(ty + dy) + 0.5f;
							++fm;
							top = std::max(top, int(height[j]));
						}
					}
				}
			}
		}
		if (m > 0) {
			WaterFallFoot foot = { ax / float(m), ay / float(m), int(height[seeds[s]]) };
			if (fm > 0) {
				float const dx = foot.X - fax / float(fm);
				float const dy = foot.Y - fay / float(fm);
				float const len = std::sqrt(dx * dx + dy * dy);
				if (len > 0.25f) {
					foot.DirX = dx / len;
					foot.DirY = dy / len;
					// The fall's tiles run about two cells; the water above begins at their upstream edge.
					foot.LipX = fax / float(fm) - foot.DirX * 1.5f;
					foot.LipY = fay / float(fm) - foot.DirY * 1.5f;
					foot.HasLip = true;
				}
			}
			foot.TopHeight = top;
			_WaterFallFeet.push_back(foot);
		}
	}

	// b: mist proximity, from any water across any cell on the map.
	std::vector<float> mist(count, kFar);
	for (size_t i = 0; i < count; ++i) {
		if (kind[i] == K_WATER) {
			mist[i] = 0.0f;
		}
	}
	Water_Chamfer(mist, [&](size_t i, size_t j) {
		return kind[i] != K_NONE && kind[j] != K_NONE;
	});

	for (size_t i = 0; i < count; ++i) {
		uint8_t * px = &_WaterField[i * 4u];
		float const r = (kind[i] == K_WATER) ? std::clamp(shore[i] / GpuWaterLook::FIELD_REACH, 0.0f, 1.0f)
			: ((_WaterShore[i] != 0) ? GpuWaterLook::SHORE_BAND / GpuWaterLook::FIELD_REACH : 0.0f);
		float const g = (kind[i] == K_WATER) ? std::clamp(1.0f - churn[i] / GpuWaterLook::FALL_CHURN_CELLS, 0.0f, 1.0f) : 0.0f;
		float const b = (kind[i] == K_NONE) ? 0.0f : std::clamp(1.0f - mist[i] / GpuWaterLook::MIST_REACH, 0.0f, 1.0f);
		px[0] = uint8_t(r * 255.0f + 0.5f);
		px[1] = uint8_t(g * 255.0f + 0.5f);
		px[2] = uint8_t(b * 255.0f + 0.5f);
	}
	Water_Build_Flow(kind.data(), height.data());
}


/// <summary>
/// Keeps the water field current: a full rebuild when needed, otherwise 32 rows checked per frame.
/// </summary>
static void Water_Update_Field(int frame_number)
{
	int const n = FIELD_N;
	size_t const count = size_t(n) * size_t(n);
	if (_WaterField.size() != count * 4u) {
		_WaterField.assign(count * 4u, 0);
		_WaterRowSig.assign(size_t(n), 0u);
		_WaterFieldBuild = true;
	}
	if (frame_number < _WaterFieldFrame) {
		_WaterFieldBuild = true;
	}
	_WaterFieldFrame = frame_number;
	if (!_WaterFieldBuild) {
		for (int k = 0; k < 32; ++k) {
			int const y = _WaterFieldScan;
			_WaterFieldScan = (_WaterFieldScan + 1) % n;
			if (Water_Row_Signature(y) != _WaterRowSig[size_t(y)]) {
				_WaterFieldBuild = true;
				break;
			}
		}
	}
	if (_WaterFieldBuild) {
		for (int y = 0; y < n; ++y) {
			_WaterRowSig[size_t(y)] = Water_Row_Signature(y);
		}
		Water_Build_Field();
		_WaterFieldBuild = false;
		_WaterFieldUpload = true;
	}
}


/// <summary>
/// The crater / scorch value of one cell for the field's a channel (render-only read).
/// </summary>
static bool Water_Note_Smudge(Cell const & cell, CellClass const & cc)
{
	if (cell.X < 0 || cell.Y < 0 || cell.X >= FIELD_N || cell.Y >= FIELD_N || _WaterField.empty()) {
		return false;
	}
	uint8_t a = 0;
	if (cc.Smudge != SMUDGE_NONE && int(cc.Smudge) >= 0 && int(cc.Smudge) < SmudgeTypes.Count()) {
		SmudgeTypeClass const * st = SmudgeTypes[cc.Smudge];
		if (st != nullptr) {
			a = st->IsCrater ? 255 : (st->IsScorch ? 100 : 0);
		}
	}
	if (a != 0) {
		++_PuddleCellsInView;
	}
	uint8_t & dst = _WaterField[(size_t(cell.X) + size_t(cell.Y) * size_t(FIELD_N)) * 4u + 3u];
	if (dst != a) {
		dst = a;
		_WaterFieldUpload = true;
	}
	return a != 0;
}


static void Water_Upload_Field(void)
{
	if (_WaterFlowUpload && !_WaterFlow.empty()) {
		if (!bgfx::isValid(_WaterFlowTex)) {
			_WaterFlowTex = bgfx::createTexture2D(uint16_t(FIELD_N), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::RGBA8,
				BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		}
		if (bgfx::isValid(_WaterFlowTex)) {
			bgfx::updateTexture2D(_WaterFlowTex, 0, 0, 0, 0, uint16_t(FIELD_N), uint16_t(FIELD_N),
				bgfx::copy(_WaterFlow.data(), uint32_t(_WaterFlow.size())));
			_WaterFlowUpload = false;
		}
	}
	if (!_WaterFieldUpload || _WaterField.empty()) {
		return;
	}
	if (!bgfx::isValid(_WaterFieldTex)) {
		_WaterFieldTex = bgfx::createTexture2D(uint16_t(FIELD_N), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	}
	if (bgfx::isValid(_WaterFieldTex)) {
		bgfx::updateTexture2D(_WaterFieldTex, 0, 0, 0, 0, uint16_t(FIELD_N), uint16_t(FIELD_N),
			bgfx::copy(_WaterField.data(), uint32_t(_WaterField.size())));
		_WaterFieldUpload = false;
	}
}


/// <summary>
/// Steps the mist level toward this frame's target over game frames (still when paused). The
/// target: a slow "spell" curve of the game clock, likelier at night, at low light and after
/// rain; nothing in a dust storm, an ion storm or a blizzard. Render-only; no random numbers.
/// </summary>
static void Water_Step_Mist(GpuTerrainView const & view)
{
	float const t = view.WaterClock;
	// Spell curve: smooth value noise over the game clock, one knot per MIST_PERIOD / 2 frames.
	float const u = t / (GpuWaterLook::MIST_PERIOD * 0.5f);
	float const k0 = std::floor(u);
	auto knot = [](float k) {
		uint32_t h = uint32_t(int32_t(k)) * 2654435761u;
		h ^= h >> 15;
		h *= 2246822519u;
		h ^= h >> 13;
		return float(h & 0xFFFFu) / 65535.0f;
	};
	float const f = u - k0;
	float const s = f * f * (3.0f - 2.0f * f);
	float const spell = knot(k0) + (knot(k0 + 1.0f) - knot(k0)) * s;
	float const likely = std::clamp(spell - 0.55f + GpuWaterLook::MIST_NIGHT * view.Night + GpuWaterLook::MIST_RAIN * std::min(view.PaveWet, 1.0f), 0.0f, 1.0f);
	float target = std::clamp(likely * 1.6f, 0.0f, 1.0f);
	if (view.Storm || view.Dust > GpuWaterLook::MIST_DUST_OFF) {
		target = 0.0f;
	}
	target *= 1.0f - std::clamp((view.Wind - 0.5f * GpuWaterLook::WIND_MIST_OFF) / (0.5f * GpuWaterLook::WIND_MIST_OFF), 0.0f, 1.0f);
	int const frame = view.FrameNumber;
	if (_MistFrame < 0 || frame < _MistFrame || frame - _MistFrame > 900) {
		_MistLevel = 0.0f;	// New game, load or a jump: start clear and fade in (never pop on).
	} else if (frame > _MistFrame) {
		float const k = 1.0f - std::exp(-float(frame - _MistFrame) / GpuWaterLook::MIST_FADE_FRAMES);
		_MistLevel += (target - _MistLevel) * k;
	}
	_MistFrame = frame;
}


/// Steps the sea state toward what the weather asks for, on the water clock (still when paused).
static void Sea_Step(GpuTerrainView const & view)
{
	SeaState::Inputs in;
	in.Wind = view.Wind;
	in.Rain = std::max(view.PaveRain, view.AtmoRain);
	in.Ion = view.Ion;
	in.Dust = std::max(view.Dust, view.AtmoDust);
	SeaState::Step(_Sea, SeaState::Target(in), view.WaterClock);
}


// [Debug] WaterAnalysisView=yes tints the water by its class and draws the current's arrows (a hidden tuning view).
static bool Water_Analysis_View(void)
{
	static int setting = -1;
	if (setting < 0) {
		setting = ConfigINI.Get_Bool("Debug", "WaterAnalysisView", false) ? 1 : 0;
	}
	return setting == 1;
}


/// u_sea[10] (layout in fs_gputerrain.sc). Sea state 0 gives zeros everywhere except the extra wave time.
static void Sea_Fill_Params(float * out40)
{
	using W = GpuWaterLook;
	GpuTerrainView const & v = _WaterView;
	float const level = _WaterOn ? std::clamp(_Sea.Level * Dev_Look(DEVLOOK_WATER), 0.0f, 1.0f) : 0.0f;
	bool const on = level > 0.0f;
	float const p[40] = {
		_WaterOn ? _Sea.Offset : 0.0f, level, W::SEA_CHOP_SCALE, W::SEA_CHOP_HEIGHT,
		W::SEA_CHOP_STRETCH, W::SEA_CHOP_SPEED, W::SEA_PATCH, W::SEA_CLASS_LO,
		W::SEA_CLASS_HI, W::SEA_RIVER_SHARE, W::SEA_CAP_START, W::SEA_CAP_FULL,
		W::SEA_CAP_OPACITY, W::SEA_DARKEN, W::SEA_DESATURATE, W::SEA_CAUSTIC_LOSS,
		W::SEA_DEEPEN, W::SEA_GLINT_DULL, W::SEA_SHEEN_DULL, W::SEA_SPRAY,
		W::SEA_SHORE_FOAM, W::SEA_SHORE_REACH, W::SEA_SHORE_WIDTH, W::SEA_CAP_SLOPE,
		on ? std::clamp(v.Flash, 0.0f, 1.0f) : 0.0f, on ? std::clamp(v.Ion, 0.0f, 1.0f) : 0.0f, W::SEA_ION_TINT, W::SEA_FLASH_GAIN,
		v.StormTint[0], v.StormTint[1], v.StormTint[2], W::SEA_CAP_ACROSS,
		W::SEA_CAP_ALONG, W::SEA_CAP_SPEED, W::SEA_HEIGHT, 0.0f,
		W::SIZE_SWELL, W::SIZE_HEIGHT, (_WaterOn && Water_Analysis_View()) ? 1.0f : 0.0f, 0.0f
	};
	std::memcpy(out40, p, sizeof(p));
}


static void Water_Fill_Params(float * out)
{
	GpuTerrainView const & v = _WaterView;
	bool const snow = v.SnowTheatre;
	float const rain = _WaterOn ? std::clamp(v.PaveRain, 0.0f, 1.0f) : 0.0f;
	float const wet = _WaterOn ? std::clamp(v.PaveWet, 0.0f, 1.0f) : 0.0f;
	float const wind = _WaterOn ? std::clamp(v.Wind, 0.0f, 1.0f) : 0.0f;
	float const chop = 1.0f + GpuWaterLook::WIND_CHOP * wind;
	float const look = Dev_Look(DEVLOOK_WATER);
	float const p[64] = {
		_WaterClock, float(_WaterTacX), float(_WaterTacY), _WaterOn ? 1.0f : 0.0f,
		v.WindX, v.WindY, rain, std::clamp(v.Night, 0.0f, 1.0f),
		GpuWaterLook::WAVE_A_SCALE, GpuWaterLook::WAVE_A_STRETCH, GpuWaterLook::WAVE_A_SPEED, GpuWaterLook::WAVE_A_HEIGHT * chop,
		GpuWaterLook::WAVE_B_SCALE, GpuWaterLook::WAVE_B_ANGLE, GpuWaterLook::WAVE_B_SPEED, GpuWaterLook::WAVE_B_HEIGHT * chop,
		GpuWaterLook::RAIN_ROUGH, GpuWaterLook::RING, GpuWaterLook::RING_DENSITY, GpuWaterLook::ART_RIPPLE_PX,
		GpuWaterLook::RING_CELL, GpuWaterLook::RING_RADIUS, GpuWaterLook::RING_RATE, GpuWaterLook::WATER_MARK,
		GpuWaterLook::WAVE_SHADE * look, GpuWaterLook::SKY_REFLECT * look, GpuWaterLook::SKY_SHEEN * look, GpuWaterLook::SKY_SHEEN_SHARP,
		GpuWaterLook::SKY_GLINT * look, GpuWaterLook::GLINT_SHARP, GpuWaterLook::NOMINAL_LUM, snow ? 1.0f : 0.0f,
		std::min(GpuWaterLook::TINT * look, 1.0f), GpuWaterLook::DEPTH_SHALLOW, GpuWaterLook::DEPTH_DEEP, GpuWaterLook::FIELD_REACH,
		snow ? GpuWaterLook::SNOW_SHALLOW_R : GpuWaterLook::TEMP_SHALLOW_R,
		snow ? GpuWaterLook::SNOW_SHALLOW_G : GpuWaterLook::TEMP_SHALLOW_G,
		snow ? GpuWaterLook::SNOW_SHALLOW_B : GpuWaterLook::TEMP_SHALLOW_B, GpuWaterLook::SHORE_LO,
		snow ? GpuWaterLook::SNOW_DEEP_R : GpuWaterLook::TEMP_DEEP_R,
		snow ? GpuWaterLook::SNOW_DEEP_G : GpuWaterLook::TEMP_DEEP_G,
		snow ? GpuWaterLook::SNOW_DEEP_B : GpuWaterLook::TEMP_DEEP_B, GpuWaterLook::SHORE_HI,
		GpuWaterLook::CAUSTIC * look, GpuWaterLook::CAUSTIC_SCALE, GpuWaterLook::CAUSTIC_SPEED, GpuWaterLook::CAUSTIC_SHARP,
		GpuWaterLook::CAUSTIC_DEPTH, GpuWaterLook::FOAM * look * (1.0f + GpuWaterLook::WIND_FOAM * wind), GpuWaterLook::FOAM_NEAR,
		GpuWaterLook::FOAM_REACH * (1.0f + GpuWaterLook::WIND_FOAM_REACH * wind),
		GpuWaterLook::FOAM_WIDTH, GpuWaterLook::FOAM_RATE, GpuWaterLook::FOAM_SECOND, GpuWaterLook::FOAM_GAP,
		GpuWaterLook::FOAM_BREAK, GpuWaterLook::FALL_CHURN, GpuWaterLook::FLOW_DISTANCE, wet,
		GpuWaterLook::FALL_RAIN_BOOST, (_WaterOn && bgfx::isValid(_WaterFieldTex)) ? 1.0f : 0.0f, GpuWaterLook::FLOW_CYCLE,
		(_WaterOn && bgfx::isValid(_WaterFlowTex)) ? 1.0f : 0.0f
	};
	std::memcpy(out, p, sizeof(p));
}


static bool Water_Field_Index(uint16_t * idx)
{
	if (!_WaterOn || !bgfx::isValid(_WaterFieldTex)) {
		return false;
	}
	if (idx != nullptr) {
		*idx = _WaterFieldTex.idx;
	}
	return true;
}


/*
 * Ground shading (gputerrain.h GpuGroundLook, docs/gpu_ground_shading.md): relief, grass ripples,
 * the Firestorm Tiberium ground, large-scale tint and soil bleeding. On only on the frames the
 * water treatment is on (the GPU world view, never a compare frame) that are also true colour.
 * The ground field is one RGBA8 texel per map cell (512 x 512, bilinear). R: 1 on a cell holding
 * Tiberium or veins that the player has mapped, falling to 0 TIB_REACH cells away. G: the cell
 * class's Plain share, B: 1 on an ice class cell (elsewhere the class's grass share), A: 1 on cracked ice. The shader fades the
 * plain-ground and ice effects out by G and B toward cells of another class, so no effect stops
 * at a diamond's edge. It is kept current by a rolling check of rows and rebuilt (at most every
 * TIB_MIN_FRAMES frames) when one changed. Render-only: the map is read, never written.
 */
static bgfx::UniformHandle _GroundParams = BGFX_INVALID_HANDLE;		// u_ground[14].
static bgfx::UniformHandle _GroundClassA = BGFX_INVALID_HANDLE;		// u_gclassA[16].
static bgfx::UniformHandle _GroundClassB = BGFX_INVALID_HANDLE;		// u_gclassB[16].
static bgfx::UniformHandle _IceParams = BGFX_INVALID_HANDLE;		// u_ice[3].
static bgfx::UniformHandle _GrassParams = BGFX_INVALID_HANDLE;		// u_grass[4].
// Ground variation (fs_gputerrain.sc u_gvar and the class tables, the detail texture on unit 11).
static bgfx::UniformHandle _GvarParams = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _GvarClassA = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _GvarClassB = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _GvarClassC = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _GvarDetailSampler = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _GvarDetailTex = BGFX_INVALID_HANDLE;
static bool _GvarOn = false;			// This frame applies the ground variation (option on, ground shading on).
static uint32_t _GvarSeed = 0;			// The map's seed (GroundVar::Map_Seed), taken each frame.
static bgfx::UniformHandle _TibFieldSampler = BGFX_INVALID_HANDLE;	// s_tibField.
static bgfx::TextureHandle _TibFieldTex = BGFX_INVALID_HANDLE;
static std::vector<uint8_t> _TibBits;
static std::vector<uint8_t> _TibField;
static std::vector<uint32_t> _TibRowSig;
static bool _TibFull = true;
static bool _TibDirty = true;
static bool _TibUpload = false;
static int _TibScan = 0;
static int _TibFrame = -1;
static int _TibLastBuild = -1000;
static bool _TibSnow = false;			// The theatre the class bits were read for.
static bool _GroundOn = false;
static float _GroundStorm = 0.0f;		// Wind and storm level 0..1, smoothed over game frames.
static float _GrassPhase = 0.0f;		// Grass band phase, radians, wrapped (advanced by speed, so a speed change never jumps it).
static float _GroundClock = -1.0f;
static GroundVar::PhaseClock _GrassClock;
static int _GroundFrame = -1;


/// Does this cell hold Tiberium or veins the player has mapped (the overlay is drawn there)?
static uint8_t Tib_Cell_Bit(int x, int y)
{
	Cell const c(x, y);
	if (!Map.Is_Valid(c)) {
		return 0;
	}
	CellClass const & cc = Map[c];
	if (!cc.IsMapped || cc.Overlay == OVERLAY_NONE) {
		return 0;
	}
	if (cc.Tiberium_Type_Here() != TIBERIUM_NONE) {
		return 1;
	}
	OverlayTypeClass const * ot = OverlayTypes[cc.Overlay];
	return (ot != nullptr && ot->IsVeins) ? 1 : 0;
}


static int Ground_Class(IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index);


/*
 * Blended ground (docs/gpu_ground_shading.md, Blended ground; latblend.h): every cell draws the tile the map gives
 * it; the shader reads each family's smoothed coverage at a map position bent by noise fixed to the map and
 * cross-fades the grounds where the border runs. _LatCover holds each cell's group, read from the map by the same
 * rolling scan as the Tiberium bits, with the group a cell that is not open stands in for, and builds the fields
 * uploaded as _LatWideTex (one image: the fine field, two texels a cell, above two squares of one texel a cell).
 * _LatMasks holds the family's share of every pixel of each transition piece seen (LatBlend::Piece_Shares), uploaded
 * as _LatMaskTex (R8, point sampled). _LatField holds, per open cell the walk drew this frame, the atlas position of
 * its diamond with its class, group and mask slot (LatBlend::Pack), RGBA16, 512 x 512, point sampled. Render-only.
 */
struct LatFamily
{
	LatBlend::Group Group;
	IsometricTileType const * Plain;		// The family's plain tile.
	IsometricTileType const * Pieces;		// The first of its 16 transition pieces.
};

static int _LatDebug = 0;				// Diagnostic ground view (viewdiag LatDebug), 0 off.
static bool _LatOn = false;				// This frame blends ground.
static bool _LatScanFor = false;		// The option state the cell groups were read for.
static LatBlend::CoverMap _LatCover;
static std::vector<uint16_t> _LatField;
static float _LatTune[24];				// Bench override of the blend constants (viewdiag LatTune).
static int _LatTuneCount = 0;
static bgfx::TextureHandle _LatFieldTex = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _LatFieldSampler = BGFX_INVALID_HANDLE;	// s_latField.
static bgfx::UniformHandle _LatParams = BGFX_INVALID_HANDLE;			// u_latBlend.
static int _LatBox[4] = { INT_MAX, INT_MAX, INT_MIN, INT_MIN };		// Cells written this frame: x0, y0, x1, y1.
static bool _LatUploadAll = true;
static bool _LatDraw = false;			// The shader blends the ground this frame (the cell light field is on too, so every tile shares one colour table).
static bgfx::TextureHandle _LatMaskTex = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _LatWideTex = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _LatNoiseTex = BGFX_INVALID_HANDLE;		// The bend's noise: a repeating field of shifts (LatBlend::Noise_Fill).
static bgfx::UniformHandle _LatNoiseSampler = BGFX_INVALID_HANDLE;	// s_latNoise.
static bgfx::UniformHandle _LatMaskSampler = BGFX_INVALID_HANDLE;	// s_latMask.
static bgfx::UniformHandle _LatWideSampler = BGFX_INVALID_HANDLE;	// s_latWide.
static bgfx::UniformHandle _LatPlainParams = BGFX_INVALID_HANDLE;	// u_latPlain.
static bgfx::UniformHandle _LatToneParams = BGFX_INVALID_HANDLE;		// u_latTone.
struct LatPiece
{
	int Slot;		// Its share mask's slot.
	int Cover;		// The family's mean share of it, 0 to 255.
};
static std::unordered_map<int, LatPiece> _LatPieces;	// By tile type and subtile.
static std::vector<uint8_t> _LatMasks;	// The share masks, LatBlend::MASK_W x MASK_H.
static int _LatMaskNext = 1;			// The next free slot (slot 0 is all family ground).
static bool _LatMaskDirty = false;
static int _LatScan = 0;				// Next row of the rolling read of the ground groups.
static int _LatScanRows[2] = { INT_MAX, INT_MIN };		// Rows whose cells changed in the scan and are not in the fields yet.
static int _LatCoverRows[2] = { INT_MAX, INT_MIN };		// Rows of the wide field not uploaded yet.
static uint32_t _LatCounts[LatBlend::GROUP_COUNT][256];	// Palette index counts of each group's plain tiles.
static bool _LatCountsValid[LatBlend::GROUP_COUNT];
static float _LatScores[LatBlend::GROUP_COUNT][256];		// LatBlend::Piece_Scores of each family.
static bool _LatScoresValid[LatBlend::GROUP_COUNT];
static float _LatPlain[4 * 16];			// u_latPlain: per group two texels of four plain tile atlas positions, then the groups' ground classes.
static float _LatDrift[LatBlend::GROUP_COUNT];	// Each group's drift toward the tone of the ground round it.
static float _LatTone[4 * 8];			// u_latTone: per group the mean colour of its plain tiles and its band.
static float _LatFringe[4 * 10];		// u_latFringe: per family the painted tone of its pieces by share (LatBlend::Fringe).
static bool _LatFringeValid = false;
static bgfx::UniformHandle _LatFringeParams = BGFX_INVALID_HANDLE;	// u_latFringe.
static std::unordered_map<int, uint8_t> _LatStandIns;	// The families a tile image looks like when its cell is not open (a bit each; none: it stands in for clear ground), by tile type and subtile.

static LatPiece const * Lat_Piece(CellClass const & cc, int group, bool snow);
static int Lat_Stand_In(CellClass const & cc, bool snow, unsigned & looks);


/// The families blended in this theatre.
static int Lat_Families(LatFamily * out, int max, bool snow)
{
	int n = 0;
	auto add = [&](LatBlend::Group g, IsometricTileType const & plain, IsometricTileType const & pieces) {
		if (n < max && plain != ISOTILE_INVALID && pieces != ISOTILE_INVALID) {
			out[n++] = LatFamily{ g, &plain, &pieces };
		}
	};
	add(LatBlend::ROUGH, IsometricTileTypeClass::RoughTile, IsometricTileTypeClass::ClearToRoughLat);
	// The snow theatre keeps the sand and green slots for rock and grey ground.
	add(LatBlend::SAND, IsometricTileTypeClass::SandTile, IsometricTileTypeClass::ClearToSandLat);
	add(LatBlend::GREEN, IsometricTileTypeClass::GreenTile, IsometricTileTypeClass::ClearToGreenLat);
	if (!snow) {
		add(LatBlend::CRYSTAL, IsometricTileTypeClass::CrystalTile, IsometricTileTypeClass::ClearToCrystalLat);
		add(LatBlend::MOLD, IsometricTileTypeClass::BlueMoldTile, IsometricTileTypeClass::ClearToBlueMoldLat);
	}
	return n;
}


/// The families (a bit each, 1 << group) whose pieces are painted as wide soft fades: their cells keep their art (LatBlend::CoverMap::Set_Painted).
static unsigned Lat_Painted(bool snow)
{
	return snow ? (1u << LatBlend::SAND) | (1u << LatBlend::GREEN) : 0u;
}


/// The group a tile belongs to (LatBlend::NONE when it has none or its family is not blended here); piece is set for a transition piece.
static int Lat_Tile_Group(IsometricTileTypeClass const * tile, int subtile, bool snow, bool * piece = nullptr)
{
	if (piece != nullptr) {
		*piece = false;
	}
	if (tile == nullptr) {
		return LatBlend::NONE;
	}
	LandType const land = tile->Land_Type(subtile);
	bool const open = (land == LAND_CLEAR || land == LAND_ROUGH);
	int const sb = tile->TileSetBaseID;
	auto in_set = [sb](IsometricTileType t) { return t != ISOTILE_INVALID && sb == int(t); };
	if (open && in_set(IsometricTileTypeClass::ClearTile)) {
		return LatBlend::CLEAR;
	}
	LatFamily fam[LatBlend::GROUP_COUNT];
	int const n = Lat_Families(fam, LatBlend::GROUP_COUNT, snow);
	for (int i = 0; i < n; ++i) {
		if (in_set(*fam[i].Plain) || in_set(*fam[i].Pieces)) {
			if (piece != nullptr) {
				*piece = in_set(*fam[i].Pieces);
			}
			return open ? int(fam[i].Group) : int(LatBlend::NONE);
		}
	}
	return LatBlend::NONE;
}


static int Lat_Cell_Group(int x, int y, bool snow, bool & piece)
{
	piece = false;
	Cell const c(x, y);
	if (!Map.Is_Valid(c)) {
		return LatBlend::NONE;
	}
	// Past the playable map the walk draws a copy of a playable tile, not the tile of the cell.
	if (!Map.In_Local_Radar(c, true)) {
		return LatBlend::NONE;
	}
	CellClass const & cc = Map[c];
	if (cc.Land_Type() == LAND_WATER) {
		return LatBlend::NONE;
	}
	bool const none = (cc.ITType == ISOTILE_NONE);
	int const type = none ? int(TILE_CLEAR) : int(cc.ITType);
	if (type < 0 || type >= IsometricTileTypes.Count()) {
		return LatBlend::NONE;
	}
	return Lat_Tile_Group(IsometricTileTypes[type], none ? 0 : int(cc.SubTile), snow, &piece);
}


/// The ground class the terrain pass gives this cell's diamond (GROUND_NONE where it draws water).
static int Ground_Cell_Class(int x, int y, bool snow)
{
	Cell const c(x, y);
	if (!Map.Is_Valid(c)) {
		return GROUND_NONE;
	}
	CellClass const & cc = Map[c];
	if (cc.Land_Type() == LAND_WATER) {
		return GROUND_NONE;
	}
	bool const none = (cc.ITType == ISOTILE_NONE);
	int const type = none ? int(TILE_CLEAR) : int(cc.ITType);
	if (type < 0 || type >= IsometricTileTypes.Count()) {
		return GROUND_NONE;
	}
	return Ground_Class(IsometricTileTypes[type], none ? 0 : int(cc.SubTile), snow, int(cc.ITType));
}


/// Reads one row's ground groups into the coverage map and notes the row when a cell changed.
static void Lat_Scan_Row(int y)
{
	for (int x = 0; x < FIELD_N; ++x) {
		bool piece = false;
		int const lg = Lat_Cell_Group(x, y, _TibSnow, piece);
		// Water, and a cell past the playable map (the walk draws another cell's tile there), cannot be read.
		int stand_in = LatBlend::NONE;
		unsigned looks = 0;
		Cell const c(x, y);
		if (lg == LatBlend::NONE && Map.Is_Valid(c) && Map.In_Local_Radar(c, true) && Map[c].Land_Type() != LAND_WATER) {
			stand_in = Lat_Stand_In(Map[c], _TibSnow, looks);
		}
		LatPiece const * const lp = (lg != LatBlend::NONE && piece) ? Lat_Piece(Map[Cell(x, y)], lg, _TibSnow) : nullptr;
		// A piece whose art cannot be read counts as all family ground.
		if (_LatCover.Set_Cell(x, y, lg, piece, lp != nullptr ? lp->Slot : 0, lp != nullptr ? lp->Cover : 255, stand_in, looks)) {
			_LatScanRows[0] = std::min(_LatScanRows[0], y);
			_LatScanRows[1] = std::max(_LatScanRows[1], y);
		}
	}
}


/// Reads one row's bits (bit 0 Tiberium, above it the ground class); true when the row differs from what was last seen.
static bool Tib_Scan_Row(int y)
{
	uint32_t h = 2166136261u;
	for (int x = 0; x < FIELD_N; ++x) {
		uint8_t const b = uint8_t(Tib_Cell_Bit(x, y) | (Ground_Cell_Class(x, y, _TibSnow) << 1));
		_TibBits[size_t(x) + size_t(y) * size_t(FIELD_N)] = b;
		h = (h ^ (uint32_t(b) + 1u)) * 16777619u;
	}
	bool const changed = (h != _TibRowSig[size_t(y)]);
	_TibRowSig[size_t(y)] = h;
	return changed;
}


/// The field from the bits: each Tiberium cell stamps 1 - d / TIB_REACH out to TIB_REACH cells (max of overlaps)
/// into R; G, B and A hold each cell's own class shares.
static void Tib_Build_Field(void)
{
	int const n = FIELD_N;
	std::fill(_TibField.begin(), _TibField.end(), uint8_t(0));
	for (size_t i = 0; i < _TibBits.size(); ++i) {
		int const gclass = std::min(int(_TibBits[i] >> 1), int(GROUND_CLASS_COUNT) - 1);
		uint8_t * px = &_TibField[i * 4u];
		px[1] = uint8_t(std::clamp(GpuGroundLook::CLASSES[gclass].Plain, 0.0f, 1.0f) * 255.0f + 0.5f);
		// B: 1 on ice in the snow theatre; elsewhere the cell's grass share (the two never share a theatre).
		px[2] = (gclass == GROUND_ICE || gclass == GROUND_ICE_CRACKED) ? uint8_t(255)
			: uint8_t(std::clamp(GpuGroundLook::CLASSES[gclass].Grass, 0.0f, 1.0f) * 255.0f + 0.5f);
		px[3] = (gclass == GROUND_ICE_CRACKED) ? uint8_t(255) : uint8_t(0);
	}
	float const reach = GpuGroundLook::TIB_REACH;
	int const r = int(std::ceil(reach));
	int const w = 2 * r + 1;
	std::vector<uint8_t> kernel(size_t(w) * size_t(w), 0);
	for (int dy = -r; dy <= r; ++dy) {
		for (int dx = -r; dx <= r; ++dx) {
			float const d = std::sqrt(float(dx * dx + dy * dy));
			kernel[size_t(dx + r) + size_t(dy + r) * size_t(w)] = (d < reach) ? uint8_t((1.0f - d / reach) * 255.0f + 0.5f) : uint8_t(0);
		}
	}
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			if ((_TibBits[size_t(x) + size_t(y) * size_t(n)] & 1u) == 0) {
				continue;
			}
			for (int dy = -r; dy <= r; ++dy) {
				int const ny = y + dy;
				if (ny < 0 || ny >= n) {
					continue;
				}
				for (int dx = -r; dx <= r; ++dx) {
					int const nx = x + dx;
					if (nx < 0 || nx >= n) {
						continue;
					}
					uint8_t const k = kernel[size_t(dx + r) + size_t(dy + r) * size_t(w)];
					uint8_t & dst = _TibField[(size_t(nx) + size_t(ny) * size_t(n)) * 4u];
					if (k > dst) {
						dst = k;
					}
				}
			}
		}
	}
}


/// Keeps the Tiberium field current: a full read on a new map, otherwise TIB_ROWS_PER_FRAME rows a frame.
static void Tib_Update_Field(int frame_number)
{
	int const n = FIELD_N;
	size_t const count = size_t(n) * size_t(n);
	if (_TibBits.size() != count) {
		_TibBits.assign(count, 0);
		_TibField.assign(count * 4u, 0);
		_TibRowSig.assign(size_t(n), 0u);
		_TibFull = true;
	}
	if (_LatCover.Dimension() != n) {
		_LatCover.Reset(n);
		_LatField.assign(count * 4u, 0);
		_LatUploadAll = true;
		_LatCoverRows[0] = 0;
		_LatCoverRows[1] = n - 1;
	}
	if (_LatOn != _LatScanFor) {
		_LatScanFor = _LatOn;
		_TibFull = true;
	}
	if (frame_number < _TibFrame) {
		_TibFull = true;	// A new game or a load.
	}
	if (_TibFull) {
		std::fill(_LatField.begin(), _LatField.end(), uint16_t(0));
		_LatUploadAll = true;
	}
	bool const snow = (Scen != nullptr && Scen->Theater == THEATER_SNOW);
	if (snow != _TibSnow) {
		_TibSnow = snow;
		_TibFull = true;
	}
	_LatCover.Set_Painted(Lat_Painted(snow));
	_TibFrame = frame_number;
	if (_TibFull) {
		// The tile art may be another theatre's or reloaded: every piece is measured again.
		_LatPieces.clear();
		_LatStandIns.clear();
		_LatFringeValid = false;
		_LatMasks.assign(size_t(LatBlend::MASK_W) * size_t(LatBlend::MASK_H), uint8_t(255));
		_LatMaskNext = 1;
		_LatMaskDirty = true;
		std::fill(std::begin(_LatCountsValid), std::end(_LatCountsValid), false);
		std::fill(std::begin(_LatScoresValid), std::end(_LatScoresValid), false);
		for (int y = 0; y < n; ++y) {
			Tib_Scan_Row(y);
			if (_LatScanFor) {
				Lat_Scan_Row(y);
			}
		}
		if (_LatScanFor) {
			_LatScanRows[0] = 0;
			_LatScanRows[1] = n - 1;
		}
		_TibFull = false;
		_TibDirty = true;
		_TibLastBuild = -1000;
	} else {
		for (int k = 0; k < GpuGroundLook::TIB_ROWS_PER_FRAME; ++k) {
			int const y = _TibScan;
			_TibScan = (_TibScan + 1) % n;
			if (Tib_Scan_Row(y)) {
				_TibDirty = true;
			}
		}
		// The ground groups change only when the map's tiles do: a slower sweep is enough.
		for (int k = 0; _LatScanFor && k < GpuGroundLook::BLEND_ROWS_PER_FRAME; ++k) {
			Lat_Scan_Row(_LatScan);
			_LatScan = (_LatScan + 1) % n;
		}
	}
	if (_LatScanRows[1] >= _LatScanRows[0]) {
		int first = 0;
		int last = 0;
		_LatCover.Finish_Rows(_LatScanRows[0], _LatScanRows[1], first, last);
		_LatCoverRows[0] = std::min(_LatCoverRows[0], first);
		_LatCoverRows[1] = std::max(_LatCoverRows[1], last);
		_LatScanRows[0] = INT_MAX;
		_LatScanRows[1] = INT_MIN;
	}
	if (_TibDirty && frame_number - _TibLastBuild >= GpuGroundLook::TIB_MIN_FRAMES) {
		Tib_Build_Field();
		_TibDirty = false;
		_TibUpload = true;
		_TibLastBuild = frame_number;
	}
}


/// Records the open ground diamond a cell drew this frame (atlas position, ground class), or the group it stands in for (open false).
static void Lat_Set_Cell(int x, int y, int atlas_x, int atlas_y, int ground_class, bool open)
{
	if (_LatField.empty() || x < 0 || y < 0 || x >= FIELD_N || y >= FIELD_N) {
		return;
	}
	uint16_t * px = &_LatField[(size_t(x) + size_t(y) * size_t(FIELD_N)) * 4u];
	if (!open || atlas_x >= LatBlend::ATLAS_LIMIT || atlas_y >= LatBlend::ATLAS_LIMIT) {
		LatBlend::Pack_Closed(_LatCover.Stand_In(x, y), px);
	} else {
		LatBlend::Pack(atlas_x, atlas_y, ground_class, _LatCover.Group(x, y), _LatCover.Piece(x, y), _LatCover.Slot(x, y), px);
	}
	_LatBox[0] = std::min(_LatBox[0], x);
	_LatBox[1] = std::min(_LatBox[1], y);
	_LatBox[2] = std::max(_LatBox[2], x);
	_LatBox[3] = std::max(_LatBox[3], y);
}


/// Uploads the cells written this frame (all of them after a reset).
static void Lat_Upload_Field(void)
{
	if (_LatField.empty()) {
		return;
	}
	if (!bgfx::isValid(_LatFieldTex)) {
		_LatFieldTex = bgfx::createTexture2D(uint16_t(FIELD_N), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::RGBA16,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_LatUploadAll = true;
	}
	if (!bgfx::isValid(_LatFieldTex)) {
		return;
	}
	int x0 = _LatBox[0];
	int y0 = _LatBox[1];
	int x1 = _LatBox[2];
	int y1 = _LatBox[3];
	if (_LatUploadAll) {
		x0 = 0;
		y0 = 0;
		x1 = FIELD_N - 1;
		y1 = FIELD_N - 1;
		_LatUploadAll = false;
	}
	_LatBox[0] = _LatBox[1] = INT_MAX;
	_LatBox[2] = _LatBox[3] = INT_MIN;
	if (x1 < x0 || y1 < y0) {
		return;
	}
	int const w = x1 - x0 + 1;
	int const h = y1 - y0 + 1;
	bgfx::Memory const * mem = bgfx::alloc(uint32_t(w * h) * 8u);
	for (int y = 0; y < h; ++y) {
		std::memcpy(mem->data + size_t(y) * size_t(w) * 8u, &_LatField[(size_t(x0) + size_t(y0 + y) * size_t(FIELD_N)) * 4u], size_t(w) * 8u);
	}
	bgfx::updateTexture2D(_LatFieldTex, 0, 0, uint16_t(x0), uint16_t(y0), uint16_t(w), uint16_t(h), mem);
}


/// Uploads the share masks when a piece was added and the rows of the fine and wide fields that changed since the last upload.
static void Lat_Upload_Cover(void)
{
	if (_LatMaskDirty && bgfx::isValid(_LatMaskTex) && !_LatMasks.empty()) {
		bgfx::updateTexture2D(_LatMaskTex, 0, 0, 0, 0, uint16_t(LatBlend::MASK_W), uint16_t(LatBlend::MASK_H),
			bgfx::copy(_LatMasks.data(), uint32_t(_LatMasks.size())));
		_LatMaskDirty = false;
	}
	int const n = _LatCover.Dimension();
	if (n <= 0 || _LatCoverRows[1] < _LatCoverRows[0] || !bgfx::isValid(_LatWideTex)) {
		return;
	}
	int const y0 = std::clamp(_LatCoverRows[0], 0, n - 1);
	int const y1 = std::clamp(_LatCoverRows[1], 0, n - 1);
	_LatCoverRows[0] = INT_MAX;
	_LatCoverRows[1] = INT_MIN;
	int const fine0 = y0 * LatBlend::FINE;
	int const fine_rows = (y1 - y0 + 1) * LatBlend::FINE;
	bgfx::updateTexture2D(_LatWideTex, 0, 0, 0, uint16_t(fine0), uint16_t(n * 2), uint16_t(fine_rows),
		bgfx::copy(_LatCover.Image_Row(fine0), uint32_t(fine_rows * n * 8)));
	int const wide0 = n * LatBlend::FINE + y0;
	bgfx::updateTexture2D(_LatWideTex, 0, 0, 0, uint16_t(wide0), uint16_t(n * 2), uint16_t(y1 - y0 + 1),
		bgfx::copy(_LatCover.Image_Row(wide0), uint32_t((y1 - y0 + 1) * n * 8)));
}


static void Tib_Upload_Field(void)
{
	if (!_TibUpload || _TibField.empty()) {
		return;
	}
	if (!bgfx::isValid(_TibFieldTex)) {
		_TibFieldTex = bgfx::createTexture2D(uint16_t(FIELD_N), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	}
	if (bgfx::isValid(_TibFieldTex)) {
		bgfx::updateTexture2D(_TibFieldTex, 0, 0, 0, 0, uint16_t(FIELD_N), uint16_t(FIELD_N),
			bgfx::copy(_TibField.data(), uint32_t(_TibField.size())));
		_TibUpload = false;
	}
}


/*
 * Ambient darkening in tight places (docs/gpu_material_maps.md section 5a). Per map cell, from the
 * light pass's occluder heights (gpulight.h: ground height, 0 under shroud, plus each visible,
 * uncloaked, unfogged structure's top on its foundation): the concavity along four axes
 * (h[c + d r] + h[c - d r] - 2 h[c]) / (2 r len), its most over r = 1 .. AO_STEPS, over AO_RISE
 * counting full; the cell's value is the mean of the four axes, then a 3 x 3 blur. A planar ramp
 * gives 0 (only concave places darken: between buildings, at the feet of cliffs and walls).
 * Recomputed only around cells whose occluder value changed (a copy is kept to compare rows).
 * Stored 0..1 in an R8 512 x 512 texture; the terrain shader applies AO_MAX x smoothstep(0,
 * AO_HI, ao) to ground that is not water. Nothing under shroud contributes (height 0 there and
 * the shroud covers it); fogged structures do not count, so nothing hidden is outlined.
 */
static std::vector<uint16_t> _AoOccCopy;
static std::vector<float> _AoRaw;
static std::vector<uint8_t> _AoField;
static bgfx::TextureHandle _AoFieldTex = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _AoFieldSampler = BGFX_INVALID_HANDLE;	// s_aoField.
static bgfx::UniformHandle _MatGroundParams = BGFX_INVALID_HANDLE;	// u_matGround[2].
static bgfx::UniformHandle _RampParams = BGFX_INVALID_HANDLE;		// u_ramp[21].
static bool _AoReady = false;

static void Ao_Update_Field(void)
{
	namespace ML = GpuMaterialLook;
	int const N = FIELD_N;
	static_assert(GPU_LIGHT_OCC_W == FIELD_N && GPU_LIGHT_OCC_H == FIELD_N, "AO field and occluder map share the cell grid");
	uint16_t const * occ = GpuLight_Occluders();
	if (occ == nullptr || !GpuLight_Get_Occluder_Texture(nullptr)) {	// Filled at least once.
		return;
	}
	bool const first = _AoOccCopy.empty();
	if (first) {
		_AoOccCopy.assign(size_t(N) * size_t(N), 0);
		_AoRaw.assign(size_t(N) * size_t(N), 0.0f);
		_AoField.assign(size_t(N) * size_t(N), 0);
	}
	// Changed cells (row compare, then the span inside each changed row).
	int x0 = N, y0 = N, x1 = -1, y1 = -1;
	for (int y = 0; y < N; ++y) {
		uint16_t const * a = occ + size_t(y) * N;
		uint16_t * b = _AoOccCopy.data() + size_t(y) * N;
		if (!first && std::memcmp(a, b, size_t(N) * sizeof(uint16_t)) == 0) {
			continue;
		}
		int lo = 0, hi = N - 1;
		if (!first) {
			while (lo < N && a[lo] == b[lo]) ++lo;
			while (hi > lo && a[hi] == b[hi]) --hi;
		}
		std::memcpy(b, a, size_t(N) * sizeof(uint16_t));
		x0 = std::min(x0, lo);
		x1 = std::max(x1, hi);
		y0 = std::min(y0, y);
		y1 = std::max(y1, y);
	}
	if (x1 < x0 || y1 < y0) {
		return;
	}
	int const R = ML::AO_STEPS;
	// Raw values around the change, then the blur one cell further.
	int const rx0 = std::max(0, x0 - R), ry0 = std::max(0, y0 - R);
	int const rx1 = std::min(N - 1, x1 + R), ry1 = std::min(N - 1, y1 + R);
	float const to_leptons = 1.0f / GPU_LIGHT_OCC_SCALE;
	auto h_at = [&](int x, int y) {
		x = std::clamp(x, 0, N - 1);
		y = std::clamp(y, 0, N - 1);
		return float(_AoOccCopy[size_t(y) * N + size_t(x)]) * to_leptons;
	};
	static int const axes[4][2] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
	for (int y = ry0; y <= ry1; ++y) {
		for (int x = rx0; x <= rx1; ++x) {
			float const hc = h_at(x, y);
			float sum = 0.0f;
			for (int a = 0; a < 4; ++a) {
				float const len = (axes[a][0] != 0 && axes[a][1] != 0) ? 362.04f : 256.0f;
				float best = 0.0f;
				for (int r = 1; r <= R; ++r) {
					float const c = (h_at(x + axes[a][0] * r, y + axes[a][1] * r) + h_at(x - axes[a][0] * r, y - axes[a][1] * r) - 2.0f * hc)
						/ (2.0f * float(r) * len);
					best = std::max(best, c);
				}
				sum += std::min(best / ML::AO_RISE, 1.0f);
			}
			_AoRaw[size_t(y) * N + size_t(x)] = 0.25f * sum;
		}
	}
	int const bx0 = std::max(0, rx0 - 1), by0 = std::max(0, ry0 - 1);
	int const bx1 = std::min(N - 1, rx1 + 1), by1 = std::min(N - 1, ry1 + 1);
	for (int y = by0; y <= by1; ++y) {
		for (int x = bx0; x <= bx1; ++x) {
			float s = 0.0f;
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					int const xx = std::clamp(x + dx, 0, N - 1);
					int const yy = std::clamp(y + dy, 0, N - 1);
					s += _AoRaw[size_t(yy) * N + size_t(xx)];
				}
			}
			_AoField[size_t(y) * N + size_t(x)] = uint8_t(std::clamp(s * (255.0f / 9.0f) + 0.5f, 0.0f, 255.0f));
		}
	}
	if (!bgfx::isValid(_AoFieldTex)) {
		_AoFieldTex = bgfx::createTexture2D(uint16_t(N), uint16_t(N), false, 1, bgfx::TextureFormat::R8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_AoReady = false;
	}
	if (bgfx::isValid(_AoFieldTex)) {
		int const w = (first || !_AoReady) ? N : (bx1 - bx0 + 1);
		int const h = (first || !_AoReady) ? N : (by1 - by0 + 1);
		int const ux = (first || !_AoReady) ? 0 : bx0;
		int const uy = (first || !_AoReady) ? 0 : by0;
		bgfx::Memory const * mem = bgfx::alloc(uint32_t(w * h));
		for (int y = 0; y < h; ++y) {
			std::memcpy(mem->data + size_t(y) * w, _AoField.data() + size_t(uy + y) * N + size_t(ux), size_t(w));
		}
		bgfx::updateTexture2D(_AoFieldTex, 0, 0, uint16_t(ux), uint16_t(uy), uint16_t(w), uint16_t(h), mem);
		_AoReady = true;
	}
}


/// Storm level and grass phase, stepped over game frames (both hold still while the game is paused).
static void Ground_Step(GpuTerrainView const & view)
{
	float const clock = view.WaterClock;
	float const previous = _GroundClock;
	// A new game, a load or a jump of the clock: the phase starts again from the clock itself, so it never depends on which frame was drawn first.
	bool const restart = _GroundFrame < 0 || view.FrameNumber < _GroundFrame || clock < previous || clock - previous >= 120.0f;
	// With both ground options off the release's integrated phase is kept, so the classic picture matches it pixel for pixel.
	bool const classic = !Options.BlendGround && !Options.GroundVariation;
	float const dc = (previous >= 0.0f && clock >= previous && clock - previous < 120.0f) ? (clock - previous) : 0.0f;
	bool const new_game = _GroundFrame < 0 || view.FrameNumber < _GroundFrame;
	_GroundClock = clock;
	float target = view.Storm ? 1.0f : 0.0f;
	target = std::max(target, std::clamp(view.PaveRain, 0.0f, 1.0f) * 0.6f);
	target = std::max(target, std::clamp(view.Dust, 0.0f, 1.0f) * 0.8f);
	target = std::max(target, std::clamp(view.Wind, 0.0f, 1.0f) * 0.75f);
	target = std::max(target, _Sea.Level * GpuWaterLook::SEA_GROUND_SHARE);
	if (classic ? new_game : restart) {
		_GroundStorm = target;
	} else {
		_GroundStorm += (target - _GroundStorm) * (1.0f - std::exp(-(classic ? dc : clock - previous) / 90.0f));
	}
	_GroundFrame = view.FrameNumber;
	float const speed = GpuGroundLook::GRASS_SPEED * (1.0f + GpuGroundLook::GRASS_STORM_SPEED * _GroundStorm);
	if (restart) {
		_GrassClock.Restart(speed);
	} else {
		_GrassClock.Set_Speed(speed, previous);
	}
	if (classic) {
		_GrassPhase = std::fmod((new_game ? 0.0f : _GrassPhase) + dc * speed, 6.28318531f);
	} else {
		_GrassPhase = float(_GrassClock.Wrapped(clock, 6.283185307179586));
	}
}


/// The ground class of a tile whose set the theatre INI keys name (or the DES sets); GROUND_NONE for any other set.
static int Ground_Class_Keyed(IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index)
{
	if (tile == nullptr) {
		return GROUND_NONE;
	}
	int const sb = tile->TileSetBaseID;
	auto in_set = [sb](IsometricTileType t) { return t != ISOTILE_INVALID && sb == int(t); };
	LandType const land = tile->Land_Type(subtile);
	if (land == LAND_ICE && snow) {
		// Only the three ice sheet sets: the ice shore and ramp pieces show snow. In a sheet set only
		// piece ICE_CRACKED is cracked; the pieces after it are its edges (isotype.h).
		if (!in_set(IsometricTileTypeClass::Ice1Set) && !in_set(IsometricTileTypeClass::Ice2Set) && !in_set(IsometricTileTypeClass::Ice3Set)) {
			return GROUND_NONE;
		}
		return (tile_index - sb == ICE_CRACKED) ? GROUND_ICE_CRACKED : GROUND_ICE;
	}
	bool const open = (land == LAND_CLEAR || land == LAND_ROUGH);
	bool const rock = (land == LAND_ROCK);
	if (!open && !rock) {
		return GROUND_NONE;		// Water, beach, road, ice, tunnel, rail: not ground for any of this.
	}
	if (snow) {
		// The snow theatre keeps these slots for rock and grey ground; it has no grass.
		if (in_set(IsometricTileTypeClass::SandTile) || in_set(IsometricTileTypeClass::ClearToSandLat)
			|| in_set(IsometricTileTypeClass::GreenTile) || in_set(IsometricTileTypeClass::ClearToGreenLat)
			|| in_set(IsometricTileTypeClass::Rocks)) {
			return GROUND_ROCK;
		}
	}
	if (rock) {
		return GROUND_NONE;		// Cliffs and rock faces (art with shading painted in) are left alone.
	}
	if (in_set(IsometricTileTypeClass::ClearTile)) return GROUND_CLEAR;
	if (in_set(IsometricTileTypeClass::RoughTile)) return GROUND_ROUGH;
	if (in_set(IsometricTileTypeClass::RoughGround)) return GROUND_ROUGH;
	if (in_set(IsometricTileTypeClass::ClearToRoughLat)) return GROUND_LAT_ROUGH;
	if (!snow) {
		if (in_set(IsometricTileTypeClass::GreenTile)) return GROUND_GREEN;
		if (in_set(IsometricTileTypeClass::ClearToGreenLat)) return GROUND_LAT_GREEN;
		if (in_set(IsometricTileTypeClass::SandTile)) return GROUND_SAND;
		if (in_set(IsometricTileTypeClass::ClearToSandLat)) return GROUND_LAT_SAND;
		if (in_set(IsometricTileTypeClass::CrystalTile) || in_set(IsometricTileTypeClass::ClearToCrystalLat)) return GROUND_CRYSTAL;
		if (in_set(IsometricTileTypeClass::SwampTile) || in_set(IsometricTileTypeClass::WaterToSwampLat)) return GROUND_SWAMP;
		if (in_set(IsometricTileTypeClass::BlueMoldTile) || in_set(IsometricTileTypeClass::ClearToBlueMoldLat)) return GROUND_MOLD;
		if (in_set(IsometricTileTypeClass::ClearToPaveLat)) return GROUND_LAT_PAVE;
		// The temperate "Ground 01 / 02" sets (file names DES01 and DES02) have no key in the theatre INI.
		if (_strnicmp(tile->Filename, "DES", 3) == 0) {
			return (land == LAND_ROUGH) ? GROUND_ROUGH : GROUND_PLAIN;
		}
	}
	return GROUND_NONE;
}


/// The ground class of a tile (gputerrain.h GpuGroundClassId) from its tile set and land type.
static int Ground_Class(IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index)
{
	int const keyed = Ground_Class_Keyed(tile, subtile, snow, tile_index);
	if (keyed != GROUND_NONE || tile == nullptr) {
		return keyed;
	}
	// Any other set of open ground that no key names (the "Clear" snow patches, ramp edge fixups, blank and obsolete height
	// pieces, and the like) is ground like the rest: it takes the class of its land type, so the ground effects (tint,
	// relief, variation, scatter) cover it and it does not stand out against the tiles beside it. Logged once a set.
	LandType const land = tile->Land_Type(subtile);
	if ((land != LAND_CLEAR && land != LAND_ROUGH) || (snow && land == LAND_ICE)) {
		return GROUND_NONE;
	}
	int const by_land = (land == LAND_ROUGH) ? GROUND_ROUGH : (snow ? GROUND_CLEAR : GROUND_PLAIN);
	static std::unordered_set<int> noted;
	if (noted.insert(tile->TileSetBaseID).second) {
		DebugString("[GROUND] open set without a class: set base %d file %s land %d -> class %d\n", int(tile->TileSetBaseID), tile->Filename, int(land), by_land);
	}
	return by_land;
}


/// The grass blade uniform block (layout in fs_gputerrain.sc u_grass). Reduced flashes keep the sheen but stop the pixel sway.
static void Grass_Fill_Params(float * out16)
{
	using GL = GpuGroundLook;
	bool const calm = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	float const p[16] = {
		GL::BLADE_SWAY_PX, GL::BLADE_SWAY_VARY, GL::BLADE_STORM_SWAY, calm ? 1.0f : 0.0f,
		GL::BLADE_SHEEN, GL::BLADE_SHEEN_LO, GL::BLADE_SHEEN_HI, GL::BLADE_SHEEN_NIGHT,
		GL::BLADE_DEPTH, GL::BLADE_DEPTH_MAX, GL::BLADE_CREST, 0.0f,
		GL::BLADE_WET_DARKEN, GL::BLADE_WET_SATURATE, GL::BLADE_WET_SHEEN, GL::BLADE_WET_SWAY
	};
	std::memcpy(out16, p, sizeof(p));
}


/*
 * True for a flat plain tile that comes in several variants and may be drawn as another variant: the clear, grass,
 * rough, sand and plain classes, sub-tile 0, no slope, no extra image. Slopes, cliffs, shores, roads, water and
 * LAT pieces never qualify, because their shape matters.
 */
static bool Gvar_Varies(IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index)
{
	if (subtile != 0 || tile->NumTileTypesInSet <= 1 || tile->Get_Image_Data() == nullptr || tile->Is_Randomized(0)) {
		return false;
	}
	int const cls = Ground_Class_Keyed(tile, 0, snow, tile_index);
	if (cls != GROUND_CLEAR && cls != GROUND_GREEN && cls != GROUND_ROUGH && cls != GROUND_SAND && cls != GROUND_PLAIN) {
		return false;
	}
	IsoTileSet const * set = static_cast<IsoTileSet const *>(tile->Get_Image_Data());
	IsoTileRecord const * record = set->Fetch_Record_Pointer(0);
	return record != nullptr && record->RampType == 0 && record->IsHasExtraData == 0;
}


/// The ground uniform block (layout in fs_gputerrain.sc u_ground) and the class tables.
static void Ground_Fill_Params(float * out56, float * class_a64, float * class_b64, bool tib_on, bool damp_on)
{
	GpuTerrainView const & v = _WaterView;
	float wx = v.WindX;
	float wy = v.WindY;
	float const wl = std::sqrt(wx * wx + wy * wy);
	if (wl < 0.01f) {
		wx = 1.0f;
		wy = 0.0f;
	} else {
		wx /= wl;
		wy /= wl;
	}
	bool const on = _GroundOn;
	float const p[56] = {
		_WaterClock, wx, wy, _GroundStorm,
		std::clamp(v.Night, 0.0f, 1.0f), 0.0f, (on && !v.SnowTheatre) ? 1.0f : 0.0f, on ? 1.0f : 0.0f,
		GpuGroundLook::RELIEF_GAIN * Dev_Look(DEVLOOK_RELIEF), GpuGroundLook::RELIEF_MAX * Dev_Look(DEVLOOK_RELIEF), v.Sun ? -v.SunX : GpuGroundLook::RELIEF_LIGHT_X, v.Sun ? -v.SunY : GpuGroundLook::RELIEF_LIGHT_Y,
		GpuGroundLook::RELIEF_Y_SQUASH, _GrassPhase, GpuGroundLook::GRASS_SPEED / GpuGroundLook::GRASS_WAVE * 0.8f, 0.0f,
		GpuGroundLook::GRASS_WAVE, GpuGroundLook::GRASS_SPEED, GpuGroundLook::GRASS_AMP, GpuGroundLook::GRASS_GUST_SCALE,
		GpuGroundLook::SHIMMER_SCALE, GpuGroundLook::SHIMMER_SPEED, GpuGroundLook::SHIMMER_AMP, GpuGroundLook::GRASS_STORM_AMP,
		GpuGroundLook::GREEN_LO, GpuGroundLook::GREEN_HI, GpuGroundLook::GRASS_WARP, GpuGroundLook::GRASS_STORM_SPEED,
		GpuGroundLook::LIVE_SHEEN, GpuGroundLook::LIVE_SHEEN_SCALE, GpuGroundLook::LIVE_GLOW * Dev_Look(DEVLOOK_TIBERIUM), GpuGroundLook::LIVE_PULSE_SPEED,
		GpuGroundLook::LIVE_PULSE_SCALE, GpuGroundLook::LIVE_GLOW_DAY, GpuGroundLook::LIVE_VIS_LO, GpuGroundLook::LIVE_VIS_HI,
		GpuGroundLook::TINT_SCALE, GpuGroundLook::TINT_BRIGHT * Dev_Look(DEVLOOK_GROUND_VARIATION), GpuGroundLook::TINT_WARM * Dev_Look(DEVLOOK_GROUND_VARIATION), GpuGroundLook::TINT_DRIFT,
		GpuGroundLook::DAMP_DARKEN, GpuGroundLook::DAMP_NEAR, GpuGroundLook::DAMP_FAR, GpuGroundLook::DAMP_SATURATE,
		GpuGroundLook::TIB_DESATURATE, GpuGroundLook::TIB_DARKEN, tib_on ? 1.0f : 0.0f, damp_on ? 1.0f : 0.0f,
		GpuGroundLook::TIB_SICK_R, GpuGroundLook::TIB_SICK_G, GpuGroundLook::TIB_SICK_B, GpuWaterLook::MIST_REACH,
		GpuGroundLook::LIVE_DARKEN, GpuGroundLook::LIVE_SATURATE, GpuGroundLook::LIVE_SHEEN_SPEED, std::clamp(Dev_Look(DEVLOOK_TIBERIUM), 0.0f, 1.0f)
	};
	std::memcpy(out56, p, sizeof(p));
	std::memset(class_a64, 0, 64 * sizeof(float));
	std::memset(class_b64, 0, 64 * sizeof(float));
	for (int i = 0; i < GROUND_CLASS_COUNT && i < 16; ++i) {
		GpuGroundClass const & c = GpuGroundLook::CLASSES[i];
		float * a = class_a64 + i * 4;
		float * b = class_b64 + i * 4;
		a[0] = c.Relief;
		a[1] = c.Grass;
		a[2] = c.GrassMasked;
		a[3] = c.Plain;
		b[0] = c.Living;
		b[1] = c.GlowR;
		b[2] = c.GlowG;
		b[3] = c.GlowB;
	}
}

static uint32_t Gvar_Seed(void)
{
	return GroundVar::Map_Seed(Scen != nullptr ? Scen->ScenarioName : "", int(Map.MapRect.Width), int(Map.MapRect.Height));
}


/// The ground variation uniforms (layout in fs_gputerrain.sc u_gvar) and its class tables.
static void Gvar_Fill_Params(float * out24, float * a64, float * b64, float * c64, bool on)
{
	using GL = GpuGroundLook;
	float const look = on ? Dev_Look(DEVLOOK_GROUND_VARIATION) : 0.0f;
	float const snow = _WaterView.SnowTheatre ? GL::VAR_SNOW_SCALE : 1.0f;
	uint32_t const seed = Gvar_Seed();
	float const ox = float(seed & 0xFFFFu) * (1.0f / 65535.0f) * GL::VAR_SEED_RANGE;
	float const oy = float((seed >> 16) & 0xFFFFu) * (1.0f / 65535.0f) * GL::VAR_SEED_RANGE;
	float const p[24] = {
		look > 0.0f ? 1.0f : 0.0f, GL::VAR_MACRO_NEAR, GL::VAR_MACRO_FAR, GL::VAR_MACRO_FAR_SHARE,
		ox, oy, 1.0f / GL::VAR_DETAIL_CELLS, bgfx::isValid(_GvarDetailTex) ? 1.0f : 0.0f,
		GL::VAR_SCATTER_CELLS, GL::VAR_SCATTER_FADE_LO, GL::VAR_SCATTER_FADE_HI, GL::VAR_SCATTER_AO,
		GL::VAR_SCATTER_SOFT, _WaterView.SnowTheatre ? 1.0f : 0.0f, look, 0.0f,
		GL::VAR_WEAR * look, GL::VAR_WEAR_SAT, GL::VAR_FOOT_DARKEN * look, GL::VAR_FOOT_SAT,
		GL::VAR_FOOT_REACH, 0.0f, 0.0f, 0.0f
	};
	std::memcpy(out24, p, sizeof(p));
	std::memset(a64, 0, 64 * sizeof(float));
	std::memset(b64, 0, 64 * sizeof(float));
	std::memset(c64, 0, 64 * sizeof(float));
	for (int i = 0; i < GROUND_CLASS_COUNT && i < 16; ++i) {
		GL::VarClass const & c = GL::VAR[i];
		float * a = a64 + i * 4;
		float * b = b64 + i * 4;
		float * d = c64 + i * 4;
		a[0] = c.Bright * look * snow;
		a[1] = c.Sat * look * snow;
		a[2] = c.Hue * look * snow;
		a[3] = c.Detail * look * snow;
		for (int k = 0; k < 4; ++k) {
			b[k] = c.DetailW[k];
		}
		d[0] = c.Scatter * look;
		d[1] = float(c.ScatterKind);
	}
}

static bgfx::TextureHandle _TileAtlas = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _LightAtlas = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _BandRemapTex = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _PaletteLutTex = BGFX_INVALID_HANDLE;

static bgfx::TextureHandle _RtLight = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _RtWorldColor = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _RtWorldDepth = BGFX_INVALID_HANDLE;
static bool _RtWorldDepthSampleable = false;
/*
 * Partial G-buffer (docs/gpu_material_maps.md section 3, gpumaterial.h layout): one RGBA8 target
 * beside the world colour, cleared to 0 (no data). Only the terrain pass is drawn into the
 * three-attachment framebuffer; every other pass keeps _FbWorld (colour + depth), so no other
 * program ever writes it. Sprites with baked maps write it afterwards in their own material pass
 * (gpusprite.cpp, _FbMaterial: the G-buffer as the only colour target, depth test EQUAL).
 */
static bgfx::TextureHandle _RtWorldGeom = BGFX_INVALID_HANDLE;
static bgfx::FrameBufferHandle _FbWorldGeom = BGFX_INVALID_HANDLE;
static bgfx::FrameBufferHandle _FbMaterial = BGFX_INVALID_HANDLE;		// {G-buffer, world depth}.
static bgfx::FrameBufferHandle _FbLight = BGFX_INVALID_HANDLE;
static bgfx::FrameBufferHandle _FbWorld = BGFX_INVALID_HANDLE;

static int _RtWidth = 0;
static int _RtHeight = 0;
static bgfx::TextureFormat::Enum _LightFormat = bgfx::TextureFormat::R32F;

static GpuShelfPacker _TilePacker;
static GpuShelfPacker _LightPacker;

static std::unordered_map<IsoTileRecord const *, TileCacheEntry> _TileCache[2];
static std::unordered_map<uint64_t, LightCacheEntry> _LightCache;

/*
 * Colour precision, chosen per prepared frame (GpuTerrain_True_Colour_Frame). Mode 0 is parity:
 * the drawer's own 565 IntensityTranslator and the CPU's integer bands, which is what the compare
 * measures, so every compare frame is drawn in it. Mode 1 is true colour: the drawer's palette x
 * tint x level at 8 bits per channel (GpuTerrain_Build_True_Colour_Table) and the band taken as
 * a float and interpolated between adjacent level rows. The slot tables, maps and textures are
 * held per mode, so the kept-across-frames slot cache can only ever serve a table of its own mode.
 */
static int const COLOUR_MODES = 2;
static DrawerSlot _DrawerSlots[COLOUR_MODES][MAX_DRAWER_SLOTS];
static std::unordered_map<LightConvertClass const *, int> _DrawerSlotMap[COLOUR_MODES];
static int _DrawerSlotsUsed[COLOUR_MODES] = { 0, 0 };
static uint32_t _DrawerGeneration = 1;
static uint32_t _PrepareSerial = 0;
static LightConvertClass const * _LastDrawer = nullptr;
static int _LastDrawerSlot = -1;
static std::unordered_map<LightConvertClass const *, int> _BorrowedSlots;	// This prepare's drawers without a slot of their own.
static uint32_t _StatsLoggedSerial = 0;
static int _BandRemapLevels = 0;
static int _ColourMode = 0;
static bool _PreparedCompareFrame = false;	// The prepared frame is a CPU compare frame (the CPU draws no clip).
static bool _TrueColourSupported = false;
static bgfx::TextureHandle _PaletteLutTcTex = BGFX_INVALID_HANDLE;	// BGRA8, same slot layout as _PaletteLutTex.
static bgfx::TextureHandle _BandSmoothTex = BGFX_INVALID_HANDLE;	// R32F, band as a float per (shade, alpha).
static int _BandSmoothLevels = 0;
static std::vector<uint32_t> _TrueColourScratch;

static GpuTerrainView _CurrentView = {};
static std::vector<TerrainInstance> _TerrainInstances;
static std::vector<TerrainRun> _TerrainRuns;
static std::vector<LightInstance> _LightInstances;
static uint32_t _LightCellCount = 0;
static std::vector<uint8_t> _UploadScratch;
static PassStats _Stats;

static CompareState _CompareState = CompareState::Idle;
static int _CompareFrame = 0;
static int _CompareTactW = 0;
static int _CompareTactH = 0;
static uint32_t _ReadbackReadyFrame = 0;

static bgfx::TextureHandle _CompareWorldStaging = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _CompareLightStaging = BGFX_INVALID_HANDLE;
static int _StagingW = 0;
static int _StagingH = 0;

static std::vector<uint16_t> _CpuTerrainRef;
static std::vector<uint8_t> _CpuLightRef;
static std::vector<uint8_t> _SmudgeMask;
static std::vector<uint8_t> _GpuWorldReadback;
static std::vector<uint8_t> _GpuLightReadback;

static inline float Half_To_Float(uint16_t h)
{
	uint32_t const s = (h >> 15) & 0x0001u;
	uint32_t e = (h >> 10) & 0x001Fu;
	uint32_t f = h & 0x03FFu;
	if (e == 0) {
		if (f == 0) {
			uint32_t const val = (s << 31);
			float result = 0.0f;
			std::memcpy(&result, &val, sizeof(float));
			return result;
		}
		while ((f & 0x0400u) == 0) {
			f <<= 1;
			e--;
		}
		e++;
		f &= ~0x0400u;
	} else if (e == 31) {
		uint32_t const val = (s << 31) | 0x7F800000u | (f << 13);
		float result = 0.0f;
		std::memcpy(&result, &val, sizeof(float));
		return result;
	}
	e = e + (127u - 15u);
	f = f << 13;
	uint32_t const val = (s << 31) | (e << 23) | f;
	float result = 0.0f;
	std::memcpy(&result, &val, sizeof(float));
	return result;
}

static bgfx::ShaderHandle Create_Shader_From_Memory(uint8_t const * data, uint32_t size, char const * name)
{
	bgfx::ShaderHandle shader = bgfx::createShader(bgfx::makeRef(data, size));
	if (bgfx::isValid(shader)) {
		bgfx::setName(shader, name);
	}
	return shader;
}

static bgfx::ProgramHandle Create_Terrain_Program(void)
{
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
	bgfx::ShaderHandle vsh = BGFX_INVALID_HANDLE;
	bgfx::ShaderHandle fsh = BGFX_INVALID_HANDLE;

	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11:
			vsh = Create_Shader_From_Memory(vs_gputerrain_dxbc, sizeof(vs_gputerrain_dxbc), "vs_gputerrain_dxbc");
			fsh = Create_Shader_From_Memory(fs_gputerrain_dxbc, sizeof(fs_gputerrain_dxbc), "fs_gputerrain_dxbc");
			break;

		case bgfx::RendererType::Direct3D12:
			vsh = Create_Shader_From_Memory(vs_gputerrain_dxil, sizeof(vs_gputerrain_dxil), "vs_gputerrain_dxil");
			fsh = Create_Shader_From_Memory(fs_gputerrain_dxil, sizeof(fs_gputerrain_dxil), "fs_gputerrain_dxil");
			break;

		case bgfx::RendererType::Vulkan:
			vsh = Create_Shader_From_Memory(vs_gputerrain_spv, sizeof(vs_gputerrain_spv), "vs_gputerrain_spv");
			fsh = Create_Shader_From_Memory(fs_gputerrain_spv, sizeof(fs_gputerrain_spv), "fs_gputerrain_spv");
			break;

		default:
			break;
	}

	if (!bgfx::isValid(vsh) || !bgfx::isValid(fsh)) {
		if (bgfx::isValid(vsh)) {
			bgfx::destroy(vsh);
		}
		if (bgfx::isValid(fsh)) {
			bgfx::destroy(fsh);
		}
		return BGFX_INVALID_HANDLE;
	}

	return bgfx::createProgram(vsh, fsh, true);
#else
	return BGFX_INVALID_HANDLE;
#endif
}

static bgfx::ProgramHandle Create_Light_Program(void)
{
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE && OPENTS_GPU_LIGHT_SHADERS
	bgfx::ShaderHandle vsh = BGFX_INVALID_HANDLE;
	bgfx::ShaderHandle fsh = BGFX_INVALID_HANDLE;

	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11:
			vsh = Create_Shader_From_Memory(vs_gpulight_dxbc, sizeof(vs_gpulight_dxbc), "vs_gpulight_dxbc");
			fsh = Create_Shader_From_Memory(fs_gpulight_dxbc, sizeof(fs_gpulight_dxbc), "fs_gpulight_dxbc");
			break;

		case bgfx::RendererType::Direct3D12:
			vsh = Create_Shader_From_Memory(vs_gpulight_dxil, sizeof(vs_gpulight_dxil), "vs_gpulight_dxil");
			fsh = Create_Shader_From_Memory(fs_gpulight_dxil, sizeof(fs_gpulight_dxil), "fs_gpulight_dxil");
			break;

		case bgfx::RendererType::Vulkan:
			vsh = Create_Shader_From_Memory(vs_gpulight_spv, sizeof(vs_gpulight_spv), "vs_gpulight_spv");
			fsh = Create_Shader_From_Memory(fs_gpulight_spv, sizeof(fs_gpulight_spv), "fs_gpulight_spv");
			break;

		default:
			break;
	}

	if (!bgfx::isValid(vsh) || !bgfx::isValid(fsh)) {
		if (bgfx::isValid(vsh)) {
			bgfx::destroy(vsh);
		}
		if (bgfx::isValid(fsh)) {
			bgfx::destroy(fsh);
		}
		return BGFX_INVALID_HANDLE;
	}

	return bgfx::createProgram(vsh, fsh, true);
#else
	return BGFX_INVALID_HANDLE;
#endif
}

static bgfx::ProgramHandle Create_WaterFx_Program(void)
{
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE && OPENTS_GPU_WATERFX_SHADERS
	bgfx::ShaderHandle vsh = BGFX_INVALID_HANDLE;
	bgfx::ShaderHandle fsh = BGFX_INVALID_HANDLE;

	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11:
			vsh = Create_Shader_From_Memory(vs_glow_dxbc, sizeof(vs_glow_dxbc), "vs_glow_dxbc");
			fsh = Create_Shader_From_Memory(fs_waterfx_dxbc, sizeof(fs_waterfx_dxbc), "fs_waterfx_dxbc");
			break;

		case bgfx::RendererType::Direct3D12:
			vsh = Create_Shader_From_Memory(vs_glow_dxil, sizeof(vs_glow_dxil), "vs_glow_dxil");
			fsh = Create_Shader_From_Memory(fs_waterfx_dxil, sizeof(fs_waterfx_dxil), "fs_waterfx_dxil");
			break;

		case bgfx::RendererType::Vulkan:
			vsh = Create_Shader_From_Memory(vs_glow_spv, sizeof(vs_glow_spv), "vs_glow_spv");
			fsh = Create_Shader_From_Memory(fs_waterfx_spv, sizeof(fs_waterfx_spv), "fs_waterfx_spv");
			break;

		default:
			break;
	}

	if (!bgfx::isValid(vsh) || !bgfx::isValid(fsh)) {
		if (bgfx::isValid(vsh)) {
			bgfx::destroy(vsh);
		}
		if (bgfx::isValid(fsh)) {
			bgfx::destroy(fsh);
		}
		return BGFX_INVALID_HANDLE;
	}

	return bgfx::createProgram(vsh, fsh, true);
#else
	return BGFX_INVALID_HANDLE;
#endif
}

static ShapeSet const * Get_Shroud_Shapes(void)
{
	static ShapeSet const * s_shroud = nullptr;
	if (s_shroud == nullptr) {
		s_shroud = static_cast<ShapeSet const *>(MFCD::Retrieve("SHROUD.SHP"));
	}
	return s_shroud;
}

static ShapeSet const * Get_Fog_Shapes(void)
{
	static ShapeSet const * s_fog = nullptr;
	if (s_fog == nullptr) {
		s_fog = static_cast<ShapeSet const *>(MFCD::Retrieve("FOG.SHP"));
	}
	return s_fog;
}

static void Destroy_Render_Targets(void)
{
	if (bgfx::isValid(_FbLight)) {
		bgfx::destroy(_FbLight);
		_FbLight = BGFX_INVALID_HANDLE;
	}
	// The G-buffer framebuffer shares the world colour and depth (it does not own them): first.
	if (bgfx::isValid(_FbMaterial)) {
		bgfx::destroy(_FbMaterial);
		_FbMaterial = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_FbWorldGeom)) {
		bgfx::destroy(_FbWorldGeom);
		_FbWorldGeom = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_RtWorldGeom)) {
		bgfx::destroy(_RtWorldGeom);
		_RtWorldGeom = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_FbWorld)) {
		bgfx::destroy(_FbWorld);
		_FbWorld = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_RtLight)) {
		bgfx::destroy(_RtLight);
		_RtLight = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_RtWorldColor)) {
		bgfx::destroy(_RtWorldColor);
		_RtWorldColor = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_RtWorldDepth)) {
		bgfx::destroy(_RtWorldDepth);
		_RtWorldDepth = BGFX_INVALID_HANDLE;
	}
	_RtWidth = 0;
	_RtHeight = 0;
	_WorldReady = false;
}

static bool Ensure_Render_Targets(int width, int height)
{
	if (width <= 0 || height <= 0) {
		return false;
	}
	if (_RtWidth == width && _RtHeight == height && bgfx::isValid(_FbLight) && bgfx::isValid(_FbWorld)) {
		return true;
	}

	Destroy_Render_Targets();

	bgfx::Caps const * caps = bgfx::getCaps();
	// R32F first: the alpha shape pass relies on it to reproduce the CPU's floor (fs_gpulight.sc).
	uint32_t const rt_caps = BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER | BGFX_CAPS_FORMAT_TEXTURE_2D;
	bool const r32f_supported = (caps->formats[bgfx::TextureFormat::R32F] & rt_caps) == rt_caps;
	_LightFormat = r32f_supported ? bgfx::TextureFormat::R32F : bgfx::TextureFormat::R16F;

	_RtLight = bgfx::createTexture2D(
		uint16_t(width), uint16_t(height), false, 1, _LightFormat,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);

	if (bgfx::isValid(_RtLight)) {
		_FbLight = bgfx::createFrameBuffer(1, &_RtLight, true);
	}

	_RtWorldColor = bgfx::createTexture2D(
		uint16_t(width), uint16_t(height), false, 1, bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);

	bool const d32f_supported = (caps->formats[bgfx::TextureFormat::D32F] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) != 0;
	bgfx::TextureFormat::Enum const depth_format = d32f_supported ? bgfx::TextureFormat::D32F : bgfx::TextureFormat::D24S8;

	/*
	 * Sampleable (BGFX_TEXTURE_RT) when the format can be read in a shader: the GPU weather layer
	 * tests each particle pixel against it (GpuTerrain_Get_World_Depth). On Direct3D 12 bgfx
	 * creates D32F as R32_TYPELESS with an R32_FLOAT shader view (D24S8: R24G8_TYPELESS with
	 * R24_UNORM_X8); the only change for the framebuffer is that the resource no longer denies
	 * shader access and moves to DEPTH_READ when the world framebuffer is left. Otherwise
	 * write-only as before.
	 */
	_RtWorldDepthSampleable = (caps->formats[depth_format] & BGFX_CAPS_FORMAT_TEXTURE_2D) != 0;
	_RtWorldDepth = bgfx::createTexture2D(
		uint16_t(width), uint16_t(height), false, 1, depth_format,
		_RtWorldDepthSampleable ? (BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP) : BGFX_TEXTURE_RT_WRITE_ONLY);

	if (bgfx::isValid(_RtWorldColor) && bgfx::isValid(_RtWorldDepth)) {
		bgfx::TextureHandle world_attachments[2] = { _RtWorldColor, _RtWorldDepth };
		_FbWorld = bgfx::createFrameBuffer(2, world_attachments, true);
	}

	// G-buffer: optional. If it cannot be made, the terrain pass draws into _FbWorld as before
	// (its second output then goes nowhere) and the light pass sees no material data.
	if (bgfx::isValid(_FbWorld) && (caps->limits.maxFBAttachments >= 2)) {	// Colour attachments.
		_RtWorldGeom = bgfx::createTexture2D(
			uint16_t(width), uint16_t(height), false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		if (bgfx::isValid(_RtWorldGeom)) {
			bgfx::TextureHandle geom_attachments[3] = { _RtWorldColor, _RtWorldGeom, _RtWorldDepth };
			_FbWorldGeom = bgfx::createFrameBuffer(3, geom_attachments, false);
			// The sprites' material pass (gpusprite.cpp): the G-buffer as its only colour target,
			// tested against the finished world depth.
			bgfx::TextureHandle mat_attachments[2] = { _RtWorldGeom, _RtWorldDepth };
			_FbMaterial = bgfx::createFrameBuffer(2, mat_attachments, false);
		}
	}

	_RtWidth = width;
	_RtHeight = height;
	return bgfx::isValid(_FbLight) && bgfx::isValid(_FbWorld);
}

static void Destroy_Staging_Textures(void)
{
	if (bgfx::isValid(_CompareWorldStaging)) {
		bgfx::destroy(_CompareWorldStaging);
		_CompareWorldStaging = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_CompareLightStaging)) {
		bgfx::destroy(_CompareLightStaging);
		_CompareLightStaging = BGFX_INVALID_HANDLE;
	}
	_StagingW = 0;
	_StagingH = 0;
}

static bool Ensure_Staging_Textures(int width, int height)
{
	if (width <= 0 || height <= 0) {
		return false;
	}
	if (_StagingW == width && _StagingH == height && bgfx::isValid(_CompareWorldStaging) && bgfx::isValid(_CompareLightStaging)) {
		return true;
	}

	Destroy_Staging_Textures();

	uint64_t const staging_flags = BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK;
	_CompareWorldStaging = bgfx::createTexture2D(
		uint16_t(width), uint16_t(height), false, 1, bgfx::TextureFormat::BGRA8, staging_flags);

	_CompareLightStaging = bgfx::createTexture2D(
		uint16_t(width), uint16_t(height), false, 1, _LightFormat, staging_flags);

	_StagingW = width;
	_StagingH = height;
	return bgfx::isValid(_CompareWorldStaging) && bgfx::isValid(_CompareLightStaging);
}

static void Build_Ortho_Projection(float * result, int width, int height)
{
	float const depthnear = 0.0f;
	float const depthfar = 1000.0f;
	bool const homogeneous = bgfx::getCaps()->homogeneousDepth;

	std::memset(result, 0, sizeof(float) * 16);
	result[0] = 2.0f / float(width);
	result[5] = -2.0f / float(height);
	result[10] = homogeneous ? (2.0f / (depthfar - depthnear)) : (1.0f / (depthfar - depthnear));
	result[12] = -1.0f;
	result[13] = 1.0f;
	result[14] = homogeneous ? (-(depthfar + depthnear) / (depthfar - depthnear)) : (-depthnear / (depthfar - depthnear));
	result[15] = 1.0f;
}


/// <summary>
/// Builds the 256 x 256 band remap (row = shade, column = alpha) from the CPU's own
/// AlphaLightingRemapClass for one level count. The sprite pass reads the same texture.
/// Built once per level count; a drawer with another count is counted (band_mismatch), not
/// rebuilt for, since rebuilding per drawer changes the table under earlier draws of the frame.
/// </summary>
static void Ensure_Band_Remap(int levels)
{
	if (!bgfx::isValid(_BandRemapTex) || levels <= 0 || levels == _BandRemapLevels) {
		return;
	}
	AlphaLightingRemapClass * remap = AlphaLightingRemapInit.Init(levels);
	if (remap == nullptr) {
		return;
	}

	_UploadScratch.resize(256 * 256);
	for (int shade = 0; shade < 256; ++shade) {
		for (int alpha = 0; alpha < 256; ++alpha) {
			_UploadScratch[size_t(shade) * 256u + size_t(alpha)] = static_cast<uint8_t>(remap->Buffer[shade][alpha] >> 8);
		}
	}

	bgfx::updateTexture2D(_BandRemapTex, 0, 0, 0, 0, 256, 256, bgfx::copy(_UploadScratch.data(), 256u * 256u));
	_Stats.LutUploads++;
	_Stats.LutBytes += 256u * 256u;
	AlphaLightingRemapInit.Deinit(remap);
	_BandRemapLevels = levels;
}

static uint64_t Hash_Translator(uint16_t const * src, int count, int levels)
{
	uint64_t hash = 1469598103934665603ULL ^ uint64_t(uint32_t(levels));
	uint32_t const * words = reinterpret_cast<uint32_t const *>(src);
	int const word_count = count / 2;
	for (int i = 0; i < word_count; ++i) {
		hash ^= words[i];
		hash *= 1099511628211ULL;
	}
	return hash;
}

static void Reset_Drawer_Slots_Of_Mode(int mode)
{
	for (int i = 0; i < MAX_DRAWER_SLOTS; ++i) {
		_DrawerSlots[mode][i] = DrawerSlot();
	}
	_DrawerSlotMap[mode].clear();
	_DrawerSlotsUsed[mode] = 0;
	_LastDrawer = nullptr;
	_LastDrawerSlot = -1;
}

static void Reset_Drawer_Slots(void)
{
	for (int mode = 0; mode < COLOUR_MODES; ++mode) {
		Reset_Drawer_Slots_Of_Mode(mode);
	}
}

/// <summary>
/// Builds the R32F band table of the true-colour mode for one level count: the CPU's
/// AlphaLightingRemap value before it is rounded (GpuTerrain_Build_Smooth_Band), so the shader
/// can interpolate between adjacent level rows. Built once per level count, like the R8 table.
/// </summary>
static void Ensure_Band_Smooth(int levels)
{
	if (!bgfx::isValid(_BandSmoothTex) || levels <= 0 || levels == _BandSmoothLevels) {
		return;
	}
	bgfx::Memory const * mem = bgfx::alloc(256u * 256u * sizeof(float));
	int const mismatches = GpuTerrain_Build_Smooth_Band(levels, reinterpret_cast<float *>(mem->data));
	if (mismatches != 0) {
		DebugString("[GPUTERRAIN] smooth band table for %d levels: %d entries kept at the CPU band (formula did not reproduce it)\n", levels, mismatches);
	}
	bgfx::updateTexture2D(_BandSmoothTex, 0, 0, 0, 0, 256, 256, mem);
	_Stats.LutUploads++;
	_Stats.LutBytes += 256u * 256u * sizeof(float);
	_BandSmoothLevels = levels;
}

/// <summary>
/// Creates the true-colour drawer table and band texture the first time a true-colour frame is
/// prepared. Returns false when the GPU cannot hold them (the frame is then drawn in parity).
/// </summary>
static bool Ensure_True_Colour_Resources(void)
{
	if (!_TrueColourSupported) {
		return false;
	}
	if (!bgfx::isValid(_PaletteLutTcTex)) {
		_PaletteLutTcTex = bgfx::createTexture2D(
			uint16_t(PALETTE_LUT_W), uint16_t(PALETTE_LUT_H), false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		Reset_Drawer_Slots_Of_Mode(1);
	}
	if (!bgfx::isValid(_BandSmoothTex)) {
		_BandSmoothTex = bgfx::createTexture2D(
			256, 256, false, 1, bgfx::TextureFormat::R32F,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_BandSmoothLevels = 0;
	}
	return bgfx::isValid(_PaletteLutTcTex) && bgfx::isValid(_BandSmoothTex);
}

static void Release_True_Colour_Resources(void)
{
	if (bgfx::isValid(_PaletteLutTcTex)) {
		bgfx::destroy(_PaletteLutTcTex);
		_PaletteLutTcTex = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_BandSmoothTex)) {
		bgfx::destroy(_BandSmoothTex);
		_BandSmoothTex = BGFX_INVALID_HANDLE;
	}
	_BandSmoothLevels = 0;
	Reset_Drawer_Slots_Of_Mode(1);
	std::vector<uint32_t>().swap(_TrueColourScratch);
}

/// <summary>
/// Finds a free colour table slot: an unused one first, then the least recently used slot
/// that no instance of the frame being prepared refers to. Returns -1 if every slot is in use
/// by this frame (more than MAX_DRAWER_SLOTS drawers in view).
/// </summary>
static int Allocate_Drawer_Slot(void)
{
	if (_DrawerSlotsUsed[_ColourMode] < MAX_DRAWER_SLOTS) {
		return _DrawerSlotsUsed[_ColourMode]++;
	}
	DrawerSlot const * const slots = _DrawerSlots[_ColourMode];
	int best = -1;
	uint32_t oldest = 0xFFFFFFFFu;
	for (int i = 0; i < MAX_DRAWER_SLOTS; ++i) {
		if (slots[i].LastUsedPrepare != _PrepareSerial && slots[i].LastUsedPrepare < oldest) {
			oldest = slots[i].LastUsedPrepare;
			best = i;
		}
	}
	return best;
}

/// <summary>
/// Returns a slot this frame already uses whose tint is nearest to the drawer's, for a drawer
/// that has no slot of its own, so its cells draw slightly mistinted rather than not at all.
/// Returns -1 only when this frame has no usable slot yet.
/// </summary>
static int Borrow_Drawer_Slot(LightConvertClass const * drawer)
{
	auto const it = _BorrowedSlots.find(drawer);
	if (it != _BorrowedSlots.end()) {
		return it->second;
	}

	DrawerSlot const * const slots = _DrawerSlots[_ColourMode];
	int const used = _DrawerSlotsUsed[_ColourMode];
	int best = -1;
	int64_t best_distance = 0;
	for (int i = 0; i < used; ++i) {
		DrawerSlot const & entry = slots[i];
		if (!entry.Uploaded || entry.LastUsedPrepare != _PrepareSerial) {
			continue;
		}
		int64_t const dr = entry.RedTint - drawer->NormalRedTint;
		int64_t const dg = entry.GreenTint - drawer->NormalGreenTint;
		int64_t const db = entry.BlueTint - drawer->NormalBlueTint;
		int64_t const distance = dr * dr + dg * dg + db * db;
		if (best < 0 || distance < best_distance) {
			best = i;
			best_distance = distance;
		}
	}
	if (best >= 0) {
		_BorrowedSlots[drawer] = best;
	}
	return best;
}

/// <summary>
/// Returns the colour table slot holding this drawer's IntensityTranslator, uploading it only
/// when the drawer is new to the table or its translator changed. GpuTerrain_Invalidate_Drawers
/// (called by every Apply_Tint) only bumps a generation, so after it each drawer still in view is
/// hashed once and re-uploaded only if its colours really changed. A steady frame uploads nothing.
/// </summary>
static int Get_Drawer_Slot(LightConvertClass const * drawer)
{
	if (drawer == nullptr) {
		return -1;
	}
	if (drawer == _LastDrawer) {
		return _LastDrawerSlot;
	}

	/*
	 * Each colour mode has its own slots, map and texture: a slot verified in one mode says
	 * nothing about the other mode's table for the same drawer.
	 */
	int const mode = _ColourMode;
	DrawerSlot * const slots = _DrawerSlots[mode];
	std::unordered_map<LightConvertClass const *, int> & slot_map = _DrawerSlotMap[mode];

	int slot = -1;
	auto const it = slot_map.find(drawer);
	if (it != slot_map.end()) {
		slot = it->second;
	} else {
		auto const borrowed_before = _BorrowedSlots.find(drawer);
		if (borrowed_before != _BorrowedSlots.end()) {
			_Stats.NoSlot++;
			_Stats.SlotBorrowed++;
			return borrowed_before->second;
		}
		slot = Allocate_Drawer_Slot();
		if (slot < 0) {
			_Stats.NoSlot++;
			int const borrowed = Borrow_Drawer_Slot(drawer);
			if (borrowed >= 0) {
				_Stats.SlotBorrowed++;
			}
			return borrowed;
		}
		if (slots[slot].Drawer != nullptr) {
			slot_map.erase(slots[slot].Drawer);
		}
		slots[slot] = DrawerSlot();
		slots[slot].Drawer = drawer;
		slot_map[drawer] = slot;
	}

	DrawerSlot & entry = slots[slot];
	entry.LastUsedPrepare = _PrepareSerial;

	if (!entry.Uploaded || entry.VerifiedGeneration != _DrawerGeneration) {
		int const levels = std::clamp(drawer->Intensity_Levels(), 1, LUT_ROWS_PER_SLOT);
		uint16_t const * src565 = static_cast<uint16_t const *>(drawer->Intensity_Translator());
		if (src565 == nullptr) {
			_Stats.NoSlot++;
			int const borrowed = Borrow_Drawer_Slot(drawer);
			if (borrowed >= 0) {
				_Stats.SlotBorrowed++;
			}
			return borrowed;
		}
		uint64_t hash = Hash_Translator(src565, LUT_SLOT_W * levels, levels);
		if (mode == 1) {
			// The true-colour table also depends on what the 565 table was truncated from.
			hash ^= GpuTerrain_True_Colour_Inputs_Hash(drawer) * 0x9E3779B97F4A7C15ULL;
		}
		if (!entry.Uploaded || hash != entry.Hash) {
			uint16_t const lut_x = uint16_t((slot % LUT_SLOTS_PER_ROW) * LUT_SLOT_W);
			uint16_t const lut_y = uint16_t((slot / LUT_SLOTS_PER_ROW) * LUT_ROWS_PER_SLOT);
			if (mode == 0) {
				uint32_t const bytes = uint32_t(LUT_SLOT_W * levels) * sizeof(uint16_t);
				bgfx::updateTexture2D(_PaletteLutTex, 0, 0, lut_x, lut_y, uint16_t(LUT_SLOT_W), uint16_t(levels), bgfx::copy(src565, bytes));
				_Stats.LutUploads++;
				_Stats.LutBytes += bytes;
			} else {
				size_t const count = size_t(LUT_SLOT_W) * size_t(levels);
				_TrueColourScratch.resize(count);
				if (!GpuTerrain_Build_True_Colour_Table(drawer, levels, _TrueColourScratch.data())) {
					for (size_t i = 0; i < count; ++i) {
						_TrueColourScratch[i] = GpuTerrain_Rgb565_To_Bgra8(src565[i]);
					}
					_Stats.TrueColourFallback++;
				}
				uint32_t const bytes = uint32_t(count * sizeof(uint32_t));
				bgfx::updateTexture2D(_PaletteLutTcTex, 0, 0, lut_x, lut_y, uint16_t(LUT_SLOT_W), uint16_t(levels), bgfx::copy(_TrueColourScratch.data(), bytes));
				_Stats.LutUploads++;
				_Stats.LutBytes += bytes;
			}
		}
		entry.Hash = hash;
		entry.Uploaded = true;
		entry.VerifiedGeneration = _DrawerGeneration;
		entry.RedTint = drawer->NormalRedTint;
		entry.GreenTint = drawer->NormalGreenTint;
		entry.BlueTint = drawer->NormalBlueTint;

		if (mode == 1) {
			if (_BandSmoothLevels == 0) {
				Ensure_Band_Smooth(levels);
			} else if (levels != _BandSmoothLevels) {
				_Stats.BandMismatch++;
			}
		} else if (_BandRemapLevels == 0) {
			Ensure_Band_Remap(levels);
		} else if (levels != _BandRemapLevels) {
			_Stats.BandMismatch++;
		}
	}

	_LastDrawer = drawer;
	_LastDrawerSlot = slot;
	return slot;
}

static void Note_Tile_Skip(TileSkipReason reason, Cell const & cell)
{
	switch (reason) {
		case TILE_SKIP_ART:
			_Stats.SkipArt++;
			break;
		case TILE_SKIP_RECORD:
			_Stats.SkipRecord++;
			break;
		case TILE_SKIP_SLOT:
			_Stats.SkipSlot++;
			break;
		case TILE_SKIP_ATLAS:
			_Stats.SkipAtlas++;
			break;
		default:
			return;
	}
	if (_Stats.FirstSkipReason == TILE_SKIP_NONE) {
		_Stats.FirstSkipReason = reason;
		_Stats.FirstSkipX = cell.X;
		_Stats.FirstSkipY = cell.Y;
	}
}

/*
 * Cell light field (docs/gpu_ground_shading.md section 9). On true-colour frames every tile is
 * drawn through one colour table, the base drawer's (TileDrawers[0]: tint 1000 in each channel,
 * or the drawers' common ion storm tint), and the CPU's per-cell light is handed to the shader,
 * which blends it between cell centres:
 *   s_cellLight  RGBA16F, one texel per map cell: rgb = the tint the cell's drawer applies over
 *                the base drawer's (1 where they match), a = the cell's shade row.
 *   s_cellHeight R8: the cell's height in levels, 255 where nothing was written yet.
 * The tile walk writes the texel of every cell whose tile it draws, from the cell as it is that
 * frame, so relights show the same frame; only the rectangle of changed texels is uploaded.
 * Parity (compare) frames keep one table per drawer. Render-only: cells are read, never written.
 */
static bgfx::TextureHandle _CellLightTex = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _CellHeightTex = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _CellLightSampler = BGFX_INVALID_HANDLE;	// s_cellLight.
static bgfx::UniformHandle _CellHeightSampler = BGFX_INVALID_HANDLE;	// s_cellHeight.
static bgfx::UniformHandle _CellLightParams = BGFX_INVALID_HANDLE;	// u_cellLight.
static bgfx::UniformHandle _SunOccSampler = BGFX_INVALID_HANDLE;	// s_sunOcc: the light pass's occluder map (B: ground heights).
static bgfx::UniformHandle _SunShadowParams = BGFX_INVALID_HANDLE;	// u_sunShadow[3] (sunshadow.h Pack_Uniforms).
static SunShadow::State _SunShadowState;
static std::vector<uint16_t> _CellLight;		// Four half floats per cell.
static std::vector<uint8_t> _CellHeight;
static bool _CellLightOn = false;				// This frame draws its tiles through the base slot and the field.
static bool _CellLightAll = true;				// The next upload sends the whole field.
static int _CellLightFrame = -1;
static Rect _CellLightMapRect;
static int _CellLightSlot = -1;
static int _CellLightMidRow = 0;				// The base table's row with a level scale of one.
static float _CellLightBase[3] = { 1000.0f, 1000.0f, 1000.0f };
static LightConvertClass const * _CellLightLastDrawer = nullptr;
static uint16_t _CellLightLastTint[3] = { 0, 0, 0 };
static int _CellLightBox[4] = { 0, 0, -1, -1 };	// Changed texels this frame: x0, y0, x1, y1.
static uint32_t _CellLightChanged = 0;			// Since the last log line.
static uint32_t _CellLightUploadKb = 0;

static uint16_t Half_From_Float(float value)
{
	if (!(value > 0.0f)) {
		return 0;
	}
	if (value >= 65504.0f) {
		return 0x7BFF;
	}
	uint32_t bits;
	std::memcpy(&bits, &value, sizeof(bits));
	int const exponent = int((bits >> 23) & 0xFF) - 127 + 15;
	uint32_t mantissa = bits & 0x7FFFFF;
	if (exponent <= 0) {
		if (exponent < -10) {
			return 0;
		}
		mantissa |= 0x800000;
		int const shift = 14 - exponent;
		uint32_t half = mantissa >> shift;
		if ((mantissa >> (shift - 1)) & 1u) {
			++half;
		}
		return uint16_t(half);
	}
	uint32_t half = (uint32_t(exponent) << 10) | (mantissa >> 13);
	if (mantissa & 0x1000u) {
		++half;		// Round to nearest; a carry into the exponent is still the right value.
	}
	return uint16_t(half);
}

static void Cell_Light_Mark(int x, int y)
{
	if (_CellLightBox[2] < _CellLightBox[0]) {
		_CellLightBox[0] = _CellLightBox[2] = x;
		_CellLightBox[1] = _CellLightBox[3] = y;
		return;
	}
	_CellLightBox[0] = std::min(_CellLightBox[0], x);
	_CellLightBox[1] = std::min(_CellLightBox[1], y);
	_CellLightBox[2] = std::max(_CellLightBox[2], x);
	_CellLightBox[3] = std::max(_CellLightBox[3], y);
}

/// Decides whether this frame draws through the field and takes the base drawer's slot. Call
/// after the colour mode is chosen and the drawer slots of the frame may be reset.
static void Cell_Light_Begin(int frame_number)
{
	_CellLightOn = false;
	_CellLightLastDrawer = nullptr;
	_CellLightBox[0] = _CellLightBox[1] = 0;
	_CellLightBox[2] = _CellLightBox[3] = -1;
	if (_ColourMode != 1 || TileDrawers.Count() == 0 || TileDrawers[0] == nullptr) {
		return;
	}
	size_t const count = size_t(FIELD_N) * size_t(FIELD_N);
	bool const map_changed = !(Map.MapRect == _CellLightMapRect);
	if (_CellLight.size() != count * 4u || frame_number < _CellLightFrame || frame_number > _CellLightFrame + 150 || map_changed) {
		// A new game or a load: nothing written for another map may be read. Only texels off the walk keep old values, so a spurious reset costs one full upload.
		_CellLight.assign(count * 4u, 0);
		_CellHeight.assign(count, uint8_t(255));
		_CellLightAll = true;
	}
	_CellLightFrame = frame_number;
	_CellLightMapRect = Map.MapRect;
	if (!bgfx::isValid(_CellLightTex)) {
		_CellLightTex = bgfx::createTexture2D(uint16_t(FIELD_N), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::RGBA16F,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_CellLightAll = true;
	}
	if (!bgfx::isValid(_CellHeightTex)) {
		_CellHeightTex = bgfx::createTexture2D(uint16_t(FIELD_N), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::R8,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_CellLightAll = true;
	}
	if (!bgfx::isValid(_CellLightTex) || !bgfx::isValid(_CellHeightTex)) {
		return;
	}
	LightConvertClass const * base = TileDrawers[0];
	int const slot = Get_Drawer_Slot(base);
	if (slot < 0) {
		return;
	}
	_CellLightSlot = slot;
	_CellLightMidRow = std::max(0, (std::clamp(base->Intensity_Levels(), 1, LUT_ROWS_PER_SLOT) - 1) / 2);
	_CellLightBase[0] = float(base->UseIonLighting ? base->IonRedTint : base->NormalRedTint);
	_CellLightBase[1] = float(base->UseIonLighting ? base->IonGreenTint : base->NormalGreenTint);
	_CellLightBase[2] = float(base->UseIonLighting ? base->IonBlueTint : base->NormalBlueTint);
	_CellLightOn = true;
}

/// Writes the cell's light into its own texel (the field cell the shader reads for its tile).
static void Cell_Light_Note(CellClass const & cell)
{
	int const x = cell.CellID.X;
	int const y = cell.CellID.Y;
	if (x < 0 || y < 0 || x >= FIELD_N || y >= FIELD_N || cell.Drawer == nullptr) {
		return;
	}
	LightConvertClass const * drawer = cell.Drawer;
	if (drawer != _CellLightLastDrawer) {
		_CellLightLastDrawer = drawer;
		int const tint[3] = {
			drawer->UseIonLighting ? drawer->IonRedTint : drawer->NormalRedTint,
			drawer->UseIonLighting ? drawer->IonGreenTint : drawer->NormalGreenTint,
			drawer->UseIonLighting ? drawer->IonBlueTint : drawer->NormalBlueTint
		};
		for (int c = 0; c < 3; ++c) {
			// A base channel of zero blacks that channel in the table whatever the cell's tint.
			float const ratio = (_CellLightBase[c] > 0.0f) ? float(std::clamp(tint[c], 0, 2000)) / _CellLightBase[c] : 1.0f;
			_CellLightLastTint[c] = Half_From_Float(ratio);
		}
	}
	size_t const i = size_t(x) + size_t(y) * size_t(FIELD_N);
	uint16_t const texel[4] = {
		_CellLightLastTint[0], _CellLightLastTint[1], _CellLightLastTint[2],
		Half_From_Float(float(GpuTerrain_Compute_Shade(cell.TileBrightness)))
	};
	uint8_t const height = uint8_t(std::clamp(int(cell.Height), 0, 254));
	uint16_t * dst = &_CellLight[i * 4u];
	if (std::memcmp(dst, texel, sizeof(texel)) != 0 || _CellHeight[i] != height) {
		std::memcpy(dst, texel, sizeof(texel));
		_CellHeight[i] = height;
		Cell_Light_Mark(x, y);
		++_CellLightChanged;
	}
}

static void Cell_Light_Upload(void)
{
	FrameProf::Scope prof(FrameProf::S_Cell_Light_Up);
	if (!_CellLightOn) {
		return;
	}
	if (_CellLightAll) {
		_CellLightBox[0] = _CellLightBox[1] = 0;
		_CellLightBox[2] = _CellLightBox[3] = FIELD_N - 1;
		_CellLightAll = false;
	}
	if (_CellLightBox[2] < _CellLightBox[0]) {
		return;
	}
	int const x0 = _CellLightBox[0];
	int const y0 = _CellLightBox[1];
	int const w = _CellLightBox[2] - x0 + 1;
	int const h = _CellLightBox[3] - y0 + 1;
	bgfx::Memory const * light = bgfx::alloc(uint32_t(w * h) * 8u);
	bgfx::Memory const * height = bgfx::alloc(uint32_t(w * h));
	for (int y = 0; y < h; ++y) {
		size_t const src = size_t(x0) + size_t(y0 + y) * size_t(FIELD_N);
		std::memcpy(light->data + size_t(y) * size_t(w) * 8u, &_CellLight[src * 4u], size_t(w) * 8u);
		std::memcpy(height->data + size_t(y) * size_t(w), &_CellHeight[src], size_t(w));
	}
	bgfx::updateTexture2D(_CellLightTex, 0, 0, uint16_t(x0), uint16_t(y0), uint16_t(w), uint16_t(h), light);
	bgfx::updateTexture2D(_CellHeightTex, 0, 0, uint16_t(x0), uint16_t(y0), uint16_t(w), uint16_t(h), height);
	_CellLightUploadKb += uint32_t(w * h * 9) / 1024u;
}

static void Reset_Tile_Atlas(void)
{
	_TilePacker.Reset();
	_TileCache[0].clear();
	_TileCache[1].clear();
	_TileAtlasFull = false;
	std::fill(_LatField.begin(), _LatField.end(), uint16_t(0));
	_LatUploadAll = true;
}

static void Reset_Light_Atlas(void)
{
	_LightPacker.Reset();
	_LightCache.clear();
	_LightAtlasFull = false;
}

/// <summary>
/// Places a tile's diamond (is_extra false) or extra image in the tile atlas, uploading it the
/// first time it is seen. Z bytes go in the same texels (G channel). The extra image is depth
/// tested exactly when the diamond is: Draw_Tile clears use_z for a record without Z data and
/// the extra image inherits it.
/// </summary>
static bool Ensure_Tile_In_Atlas(bool is_extra, IsoTileRecord const * record, TileCacheEntry & out_entry)
{
	if (record == nullptr) {
		return false;
	}

	std::unordered_map<IsoTileRecord const *, TileCacheEntry> & cache = _TileCache[is_extra ? 1 : 0];
	auto const it = cache.find(record);
	if (it != cache.end()) {
		out_entry = it->second;
		return true;
	}

	int const w = is_extra ? record->ExtraWidth : TILE_W;
	int const h = is_extra ? record->ExtraHeight : TILE_H;
	if (w <= 0 || h <= 0) {
		return false;
	}

	int out_x = 0;
	int out_y = 0;
	if (!_TilePacker.Alloc(w, h, out_x, out_y)) {
		_TileAtlasFull = true;
		_Stats.NoAtlas++;
		return false;
	}

	uint8_t const * const base = reinterpret_cast<uint8_t const *>(record);
	_UploadScratch.resize(size_t(w) * size_t(h) * 2u);
	if (!is_extra) {
		uint8_t const * zsrc = record->IsHasZData ? (base + record->ZDataOffset) : nullptr;
		GpuTerrain_Unpack_Diamond_Index_Z(reinterpret_cast<uint8_t const *>(record + 1), zsrc, _UploadScratch.data());
	} else {
		uint8_t const * zsrc = nullptr;
		if (record->IsHasZData) {
			if (record->ExtraZOffset != 0) {
				zsrc = base + record->ExtraZOffset;
			} else {
				_Stats.ExtraZMissing++;
			}
		}
		GpuTerrain_Unpack_Extra_Index_Z(base + record->ExtraOffset, zsrc, w, h, _UploadScratch.data());
	}
	uint32_t const bytes = uint32_t(_UploadScratch.size());
	bgfx::updateTexture2D(
		_TileAtlas, 0, 0, uint16_t(out_x), uint16_t(out_y), uint16_t(w), uint16_t(h),
		bgfx::copy(_UploadScratch.data(), bytes));
	_Stats.AtlasUploads++;
	_Stats.AtlasBytes += bytes;

	out_entry.X = out_x;
	out_entry.Y = out_y;
	out_entry.Width = w;
	out_entry.Height = h;
	cache[record] = out_entry;
	return true;
}

/// The plain tile type of a group in this theatre, or null.
static IsometricTileTypeClass * Lat_Plain_Type(int group, bool snow)
{
	IsometricTileType plain = ISOTILE_INVALID;
	if (group == LatBlend::CLEAR) {
		plain = IsometricTileTypeClass::ClearTile;
	} else {
		LatFamily fam[LatBlend::GROUP_COUNT];
		int const n = Lat_Families(fam, LatBlend::GROUP_COUNT, snow);
		for (int i = 0; i < n; ++i) {
			if (int(fam[i].Group) == group) {
				plain = *fam[i].Plain;
			}
		}
	}
	if (plain == ISOTILE_INVALID || int(plain) < 0 || int(plain) >= IsometricTileTypes.Count()) {
		return nullptr;
	}
	return IsometricTileTypes[int(plain)];
}


static IsoTileRecord const * Lat_First_Record(IsometricTileTypeClass const * tile)
{
	if (tile == nullptr || tile->Get_Image_Data() == nullptr) {
		return nullptr;
	}
	return static_cast<IsoTileSet const *>(tile->Get_Image_Data())->Fetch_Record_Pointer(0);
}


static void Lat_Record_Indices(IsoTileRecord const * record, uint8_t * out_48x24)
{
	uint8_t rg[LatBlend::TILE_W * LatBlend::TILE_H * 2];
	GpuTerrain_Unpack_Diamond_Index_Z(reinterpret_cast<uint8_t const *>(record + 1), nullptr, rg);
	for (int i = 0; i < LatBlend::TILE_W * LatBlend::TILE_H; ++i) {
		out_48x24[i] = rg[i * 2];
	}
}


/// The palette index counts of a group's plain tiles (every flat tile of the set and its variants), or null.
static uint32_t const * Lat_Group_Counts(int group, bool snow)
{
	if (group <= LatBlend::NONE || group >= LatBlend::GROUP_COUNT) {
		return nullptr;
	}
	if (!_LatCountsValid[group]) {
		std::fill(std::begin(_LatCounts[group]), std::end(_LatCounts[group]), 0u);
		IsometricTileTypeClass const * const first = Lat_Plain_Type(group, snow);
		if (first != nullptr) {
			int const base = first->TileSetBaseID;
			for (int i = base; i < IsometricTileTypes.Count() && i < base + 64; ++i) {
				IsometricTileTypeClass const * tile = IsometricTileTypes[i];
				if (tile == nullptr || tile->TileSetBaseID != base) {
					break;
				}
				for (int v = 0; tile != nullptr && v < 16; ++v, tile = tile->NextTileTypeInSet) {
					IsoTileRecord const * const record = Lat_First_Record(tile);
					if (record != nullptr && record->RampType == 0) {
						uint8_t idx[LatBlend::TILE_W * LatBlend::TILE_H];
						Lat_Record_Indices(record, idx);
						LatBlend::Histogram_Add(idx, _LatCounts[group]);
					}
				}
			}
		}
		_LatCountsValid[group] = true;
	}
	return _LatCounts[group];
}


/// The record of the tile image a cell draws (the variant the cell picks), or null; key names that image.
static IsoTileRecord const * Lat_Cell_Record(CellClass const & cc, int & key)
{
	key = -1;
	IsometricTileTypeClass * ittype = nullptr;
	int subtile = 0;
	int icon = 0;
	cc.Fetch_Icon(ittype, subtile, &icon, true);
	if (ittype == nullptr || ittype->Get_Image_Data() == nullptr) {
		return nullptr;
	}
	IsometricTileTypeClass const * tileptr = ittype;
	int variation = icon;
	while (variation != 0) {
		int const num = tileptr->NumTileTypesInSet;
		if (variation > num - 1) {
			variation %= num;
		}
		if (variation == 0) {
			break;
		}
		IsometricTileTypeClass const * next = tileptr;
		do {
			next = next->NextTileTypeInSet;
		} while (--variation != 0);
		if (next == tileptr) {
			break;
		}
		tileptr = next;
	}
	IsoTileSet const * const set = static_cast<IsoTileSet const *>(tileptr->Get_Image_Data());
	key = int(tileptr->HeapID) * 256 + (subtile & 255);
	return (set != nullptr) ? set->Fetch_Record_Pointer(subtile) : nullptr;
}


static void Lat_Palette_Rgb(uint8_t * out_768)
{
	for (int i = 0; i < 256; ++i) {
		out_768[i * 3 + 0] = (unsigned char)IsoTilePalette[i].Get_Red();
		out_768[i * 3 + 1] = (unsigned char)IsoTilePalette[i].Get_Green();
		out_768[i * 3 + 2] = (unsigned char)IsoTilePalette[i].Get_Blue();
	}
}


/// How much each palette index speaks for a family's ground (LatBlend::Piece_Scores), or null when its art cannot be read.
static float const * Lat_Scores(int group, bool snow)
{
	if (group <= LatBlend::CLEAR || group >= LatBlend::GROUP_COUNT) {
		return nullptr;
	}
	if (!_LatScoresValid[group]) {
		uint32_t const * const family = Lat_Group_Counts(group, snow);
		uint32_t const * const clear = Lat_Group_Counts(LatBlend::CLEAR, snow);
		if (family == nullptr || clear == nullptr) {
			return nullptr;
		}
		uint8_t rgb[768];
		Lat_Palette_Rgb(rgb);
		LatBlend::Piece_Scores(family, clear, rgb, _LatScores[group]);
		_LatScoresValid[group] = true;
	}
	return _LatScores[group];
}


/// The group the tile a cell draws stands in for when the cell is not open ground: clear ground, or NONE when its art cannot be read or is largely a family's ground; looks then names those families (a bit each, 1 << group). Painted families are not looked for.
static int Lat_Stand_In(CellClass const & cc, bool snow, unsigned & looks)
{
	looks = 0;
	int key = -1;
	IsoTileRecord const * const record = Lat_Cell_Record(cc, key);
	if (record == nullptr) {
		return LatBlend::NONE;
	}
	auto const it = _LatStandIns.find(key);
	if (it != _LatStandIns.end()) {
		looks = it->second;
		return looks != 0u ? LatBlend::NONE : LatBlend::CLEAR;
	}
	uint8_t idx[LatBlend::TILE_W * LatBlend::TILE_H];
	Lat_Record_Indices(record, idx);
	unsigned const painted = Lat_Painted(snow);
	LatFamily fam[LatBlend::GROUP_COUNT];
	int const n = Lat_Families(fam, LatBlend::GROUP_COUNT, snow);
	for (int i = 0; i < n; ++i) {
		if ((painted >> fam[i].Group & 1u) != 0) {
			continue;
		}
		float const * const scores = Lat_Scores(fam[i].Group, snow);
		if (scores != nullptr && LatBlend::Tile_Share(idx, scores) >= LatBlend::STAND_IN_SHARE) {
			looks |= 1u << fam[i].Group;
		}
	}
	_LatStandIns[key] = uint8_t(looks);
	return looks != 0u ? LatBlend::NONE : LatBlend::CLEAR;
}


/// Fills u_latFringe from every transition piece of each family in this theatre.
static void Lat_Fill_Fringe(bool snow)
{
	if (_LatFringeValid) {
		return;
	}
	_LatFringeValid = true;
	std::fill(std::begin(_LatFringe), std::end(_LatFringe), 1.0f);
	uint8_t rgb[768];
	Lat_Palette_Rgb(rgb);
	uint32_t const * const clear = Lat_Group_Counts(LatBlend::CLEAR, snow);
	LatFamily fam[LatBlend::GROUP_COUNT];
	int const n = Lat_Families(fam, LatBlend::GROUP_COUNT, snow);
	for (int f = 0; f < n && clear != nullptr; ++f) {
		int const group = fam[f].Group;
		// A painted family brings no fringe tone of its own to a redrawn border.
		if ((Lat_Painted(snow) >> group & 1u) != 0) {
			continue;
		}
		float const * const scores = Lat_Scores(group, snow);
		uint32_t const * const counts = Lat_Group_Counts(group, snow);
		int const base = int(*fam[f].Pieces);
		if (scores == nullptr || counts == nullptr || base < 0 || base >= IsometricTileTypes.Count()) {
			continue;
		}
		float family_mean[3];
		float clear_mean[3];
		LatBlend::Histogram_Mean(counts, rgb, family_mean);
		LatBlend::Histogram_Mean(clear, rgb, clear_mean);
		LatBlend::Fringe fringe;
		for (int i = base; i < IsometricTileTypes.Count() && i < base + 64; ++i) {
			IsometricTileTypeClass const * tile = IsometricTileTypes[i];
			if (tile == nullptr || tile->TileSetBaseID != base) {
				break;
			}
			for (int v = 0; tile != nullptr && v < 16; ++v, tile = tile->NextTileTypeInSet) {
				IsoTileRecord const * const record = Lat_First_Record(tile);
				if (record != nullptr && record->RampType == 0) {
					uint8_t idx[LatBlend::TILE_W * LatBlend::TILE_H];
					uint8_t shares[LatBlend::TILE_W * LatBlend::TILE_H];
					Lat_Record_Indices(record, idx);
					LatBlend::Piece_Shares(idx, scores, shares);
					fringe.Add(idx, shares, rgb, family_mean, clear_mean);
				}
			}
		}
		fringe.Finish(&_LatFringe[(group - LatBlend::SAND) * LatBlend::FRINGE_BINS]);
	}
}


/// The share mask slot and mean share of the transition piece a cell draws, or null when its art cannot be read or no slot is left.
static LatPiece const * Lat_Piece(CellClass const & cc, int group, bool snow)
{
	int key = -1;
	IsoTileRecord const * const record = Lat_Cell_Record(cc, key);
	if (record == nullptr || record->RampType != 0 || group <= LatBlend::CLEAR || group >= LatBlend::GROUP_COUNT) {
		return nullptr;
	}
	auto const it = _LatPieces.find(key);
	if (it != _LatPieces.end()) {
		return &it->second;
	}
	if (_LatMaskNext >= LatBlend::MASK_SLOTS || _LatMasks.empty()) {
		return nullptr;
	}
	float const * const scores = Lat_Scores(group, snow);
	if (scores == nullptr) {
		return nullptr;
	}
	uint8_t idx[LatBlend::TILE_W * LatBlend::TILE_H];
	uint8_t shares[LatBlend::TILE_W * LatBlend::TILE_H];
	Lat_Record_Indices(record, idx);
	LatPiece piece;
	piece.Slot = _LatMaskNext++;
	piece.Cover = LatBlend::Piece_Shares(idx, scores, shares);
	for (int y = 0; y < LatBlend::TILE_H; ++y) {
		std::memcpy(&_LatMasks[LatBlend::Mask_Index(piece.Slot, 0, y)], shares + y * LatBlend::TILE_W, size_t(LatBlend::TILE_W));
	}
	uint8_t subs[LatBlend::FINE_SUBS];
	LatBlend::Piece_Subs(shares, subs);
	_LatCover.Set_Slot_Subs(piece.Slot, subs);
	_LatMaskDirty = true;
	return &(_LatPieces[key] = piece);
}


/// Fills u_latPlain: four plain tile atlas positions and the ground class of each group (class -1: the group has no plain tile here).
static void Lat_Fill_Plain(bool snow)
{
	std::fill(std::begin(_LatPlain), std::end(_LatPlain), -1.0f);
	for (int g = LatBlend::CLEAR; g < LatBlend::GROUP_COUNT; ++g) {
		IsometricTileTypeClass const * const first = Lat_Plain_Type(g, snow);
		TileCacheEntry entries[4];
		int count = 0;
		IsometricTileTypeClass const * tile = first;
		for (int v = 0; tile != nullptr && v < 16 && count < 4; ++v, tile = tile->NextTileTypeInSet) {
			IsoTileRecord const * const record = Lat_First_Record(tile);
			if (record != nullptr && record->RampType == 0 && Ensure_Tile_In_Atlas(false, record, entries[count])) {
				++count;
			}
		}
		if (count == 0) {
			continue;
		}
		for (int v = 0; v < 4; ++v) {
			_LatPlain[g * 8 + v * 2 + 0] = float(entries[v % count].X);
			_LatPlain[g * 8 + v * 2 + 1] = float(entries[v % count].Y);
		}
		int const cls = Ground_Class(first, 0, snow, int(first->HeapID));
		_LatPlain[14 * 4 + g] = (cls != GROUND_NONE) ? float(cls) : -1.0f;
	}
	typedef GpuGroundLook GL;
	uint8_t rgb[768];
	Lat_Palette_Rgb(rgb);
	std::fill(std::begin(_LatTone), std::end(_LatTone), 0.0f);
	for (int g = LatBlend::CLEAR; g < LatBlend::GROUP_COUNT; ++g) {
		uint32_t const * const counts = Lat_Group_Counts(g, snow);
		float mean[3] = { 128.0f, 128.0f, 128.0f };
		if (counts != nullptr) {
			LatBlend::Histogram_Mean(counts, rgb, mean);
		}
		_LatDrift[g] = 0.0f;
		if (g == LatBlend::CLEAR) {
			_LatDrift[g] = GL::BLEND_DRIFT_CLEAR;
		} else if (g == LatBlend::ROUGH) {
			_LatDrift[g] = GL::BLEND_DRIFT_ROUGH;
		} else if (g == LatBlend::SAND && !snow) {
			_LatDrift[g] = GL::BLEND_DRIFT_SAND;
		}
		_LatTone[g * 4 + 0] = std::max(mean[0], 1.0f) / 255.0f;
		_LatTone[g * 4 + 1] = std::max(mean[1], 1.0f) / 255.0f;
		_LatTone[g * 4 + 2] = std::max(mean[2], 1.0f) / 255.0f;
		_LatTone[g * 4 + 3] = 0.0f;
	}
}


static bool Ensure_Light_Shape_In_Atlas(ShapeSet const * shape, int frame, LightCacheEntry & out_entry)
{
	if (shape == nullptr || frame < 0 || frame >= shape->Get_Count()) {
		return false;
	}

	uint64_t const key = (uint64_t(uint32_t(reinterpret_cast<uintptr_t>(shape))) << 32) | uint64_t(uint32_t(frame));
	auto const it = _LightCache.find(key);
	if (it != _LightCache.end()) {
		out_entry = it->second;
		return true;
	}

	Rect const r = shape->Get_Rect(frame);
	if (r.Width <= 0 || r.Height <= 0) {
		return false;
	}

	int out_x = 0;
	int out_y = 0;
	if (!_LightPacker.Alloc(r.Width, r.Height, out_x, out_y)) {
		_LightAtlasFull = true;
		_Stats.NoAtlas++;
		return false;
	}

	uint8_t const * data = static_cast<uint8_t const *>(shape->Get_Data(frame));
	if (data != nullptr) {
		uint32_t const bytes = uint32_t(size_t(r.Width) * size_t(r.Height));
		bgfx::updateTexture2D(
			_LightAtlas, 0, 0, uint16_t(out_x), uint16_t(out_y), uint16_t(r.Width), uint16_t(r.Height),
			bgfx::copy(data, bytes));
		_Stats.AtlasUploads++;
		_Stats.AtlasBytes += bytes;
	}

	out_entry.X = out_x;
	out_entry.Y = out_y;
	out_entry.Width = r.Width;
	out_entry.Height = r.Height;
	_LightCache[key] = out_entry;
	return true;
}

/// <summary>
/// Appends one terrain instance. Instances keep the CPU's draw order; consecutive instances
/// with the same depth mode share one draw call (a run). The depth mode cannot be carried per
/// instance: a tile without Z data neither tests nor writes depth on the CPU, which no fragment
/// depth output can reproduce under one depth state.
/// </summary>
static void Emit_Terrain(TerrainInstance const & inst, bool use_z)
{
	uint32_t const index = uint32_t(_TerrainInstances.size());
	_TerrainInstances.push_back(inst);
	if (!_TerrainRuns.empty() && _TerrainRuns.back().UseZ == use_z) {
		_TerrainRuns.back().Count++;
	} else {
		TerrainRun run;
		run.UseZ = use_z;
		run.Start = index;
		run.Count = 1;
		_TerrainRuns.push_back(run);
	}
}

/*
 * Cliff hole backfill (docs/gpu_ground_shading.md section 10). Some maps hold a
 * cell on a cliff top whose height is set below the plateau round it, so its tile is drawn lower,
 * behind the cliff face, and nothing covers its diamond on the plateau. The original renderer
 * never cleared its tile cache, so the hole kept the terrain last drawn there; here the plateau
 * tile of an upper neighbour is drawn at that spot first, with no depth, so it shows only where
 * no other tile, cliff face or object draws.
 */
static std::vector<TerrainInstance> _BackfillInstances;
static constexpr int BACKFILL_MIN_STEP = 2;		// Levels both upper neighbours must stand above the cell.

static IsoTileRecord const * Flat_Tile_Record(CellClass * cellptr)
{
	if (cellptr->Drawer == nullptr) {
		cellptr->Init_Drawer(nullptr);
	}
	IsometricTileTypeClass * ittype = nullptr;
	int subtile = 0;
	int icon = 0;
	cellptr->Fetch_Icon(ittype, subtile, &icon, true);
	if (ittype == nullptr || ittype->Get_Image_Data() == nullptr || cellptr->Drawer == nullptr) {
		return nullptr;
	}
	IsometricTileTypeClass const * tileptr = ittype;
	int variation = icon;
	while (variation != 0) {
		int const num = tileptr->NumTileTypesInSet;
		if (variation > num - 1) {
			variation %= num;
		}
		if (variation == 0) {
			break;
		}
		IsometricTileTypeClass const * next = tileptr;
		do {
			next = next->NextTileTypeInSet;
		} while (--variation != 0);
		if (next == tileptr) {
			break;
		}
		tileptr = next;
	}
	IsoTileSet const * set = static_cast<IsoTileSet const *>(tileptr->Get_Image_Data());
	IsoTileRecord const * record = (set != nullptr) ? set->Fetch_Record_Pointer(subtile) : nullptr;
	if (record == nullptr || record->RampType != 0 || record->IsHasExtraData) {
		return nullptr;
	}
	return record;
}

static void Note_Cliff_Backfill(Cell const & cell, Point2D const & pixel, bool snow)
{
	CellClass const & own = Map[cell];
	Cell const up[2] = { Cell(cell.X - 1, cell.Y), Cell(cell.X, cell.Y - 1) };
	for (Cell const & c : up) {
		if (!Map.In_Radar(c) || !Map.In_Local_Radar(c, false) || Map[c].Height < own.Height + BACKFILL_MIN_STEP) {
			return;
		}
	}
	int const pick = (Map[up[1]].Height > Map[up[0]].Height) ? 1 : 0;
	for (int k = 0; k < 2; ++k) {
		CellClass * src = &Map[up[(pick + k) & 1]];
		IsoTileRecord const * record = Flat_Tile_Record(src);
		if (record == nullptr) {
			continue;
		}
		int const slot = _CellLightOn ? _CellLightSlot : Get_Drawer_Slot(src->Drawer);
		TileCacheEntry entry;
		if (slot < 0 || !Ensure_Tile_In_Atlas(false, record, entry)) {
			return;
		}
		if (_CellLightOn) {
			Cell_Light_Note(*src);
		}
		int const sx = std::clamp(int(src->CellID.X), 0, FIELD_N - 1);
		int const sy = std::clamp(int(src->CellID.Y), 0, FIELD_N - 1);
		// The neighbour's own surface treatment, so the fill matches the ground beside it.
		float surface = 64.0f * float(sx + sy * FIELD_N);
		if (_WaterOn && src->Land_Type() == LAND_WATER) {
			surface += 1.0f;
		} else if (_GroundOn) {
			int const gclass = Ground_Cell_Class(sx, sy, snow);
			if (gclass != GROUND_NONE) {
				surface += GpuGroundLook::KIND_FIRST + float(gclass);
			}
		}
		float const y = float(pixel.Y - LEVEL_PIXEL_H_1 * src->Height);
		TerrainInstance inst = {
			float(pixel.X), y, float(TILE_W), float(TILE_H),
			float(entry.X), float(entry.Y),
			float((slot % LUT_SLOTS_PER_ROW) * LUT_SLOT_W), float((slot / LUT_SLOTS_PER_ROW) * LUT_ROWS_PER_SLOT),
			0.0f, float(GpuTerrain_Compute_Shade(src->TileBrightness)),
			TERRAIN_FLAG_LIFT * float(std::clamp(int(src->Height), 0, 30)) + TERRAIN_FLAG_OWNER_INSIDE,
			surface
		};
		if (_BackfillInstances.empty() && _Stats.FirstBackfillX < 0) {
			_Stats.FirstBackfillX = cell.X;
			_Stats.FirstBackfillY = cell.Y;
		}
		_BackfillInstances.push_back(inst);
		return;
	}
}

// Puts the backfill in front of every tile as one run with no depth test.
static void Splice_Cliff_Backfill(void)
{
	uint32_t const n = uint32_t(_BackfillInstances.size());
	if (n == 0) {
		return;
	}
	_TerrainInstances.insert(_TerrainInstances.begin(), _BackfillInstances.begin(), _BackfillInstances.end());
	for (TerrainRun & run : _TerrainRuns) {
		run.Start += n;
	}
	if (!_TerrainRuns.empty() && !_TerrainRuns.front().UseZ) {
		_TerrainRuns.front().Start = 0;
		_TerrainRuns.front().Count += n;
	} else {
		TerrainRun run;
		run.UseZ = false;
		run.Start = 0;
		run.Count = n;
		_TerrainRuns.insert(_TerrainRuns.begin(), run);
	}
	_Stats.Backfills += n;
	_BackfillInstances.clear();
}

static void Clear_Frame_Lists(void)
{
	_BackfillInstances.clear();
	_TerrainInstances.clear();
	_TerrainRuns.clear();
	_LightInstances.clear();
	_LightCellCount = 0;
}

inline uint64_t Fnv_Bytes(void const * data, size_t size, uint64_t hash)
{
	uint8_t const * p = static_cast<uint8_t const *>(data);
	for (size_t i = 0; i < size; ++i) {
		hash ^= p[i];
		hash *= 1099511628211ULL;
	}
	return hash;
}

/// <summary>
/// Recovers one channel of a palette entry from every row of a plain ConvertClass's table
/// (DSurface::Build_Remap_Table: row t is min(255, (c * I_t) >> 16) truncated to 5 or 6 bits).
/// Rows of different intensity truncate different bits, so together they pin the 8-bit value
/// down; where several values remain (near black, or above the brightest row's clamp), the
/// one the engine's 6-bit palettes can hold (a multiple of 4) is preferred, then the middle one.
/// Returns -1 when no value reproduces the table.
/// </summary>
int Recover_Plain_Channel(uint16_t const * table, int levels, int const * intensity, int index, int shift, int bits, int mid)
{
	int const mask = (1 << bits) - 1;
	int const drop = 8 - bits;
	int candidates[256];
	int found = 0;
	for (int c = 0; c < 256; ++c) {
		int const want_mid = (table[size_t(mid) * 256u + size_t(index)] >> shift) & mask;
		if ((std::min((c * intensity[mid]) >> 16, 255) >> drop) != want_mid) {
			continue;
		}
		bool ok = true;
		for (int t = 0; t < levels && ok; ++t) {
			int const want = (table[size_t(t) * 256u + size_t(index)] >> shift) & mask;
			ok = (std::min((c * intensity[t]) >> 16, 255) >> drop) == want;
		}
		if (ok) {
			candidates[found++] = c;
		}
	}
	if (found == 0) {
		return -1;
	}
	int aligned[256];
	int aligned_count = 0;
	for (int i = 0; i < found; ++i) {
		if ((candidates[i] & 3) == 0) {
			aligned[aligned_count++] = candidates[i];
		}
	}
	if (aligned_count > 0) {
		return aligned[aligned_count / 2];
	}
	return candidates[found / 2];
}

} // namespace


bool GpuTerrain_Cell_Is_Sand(int cell_x, int cell_y)
{
	if (Scen == NULL || Scen->Theater == THEATER_SNOW) {
		return false;
	}
	int const gclass = Ground_Cell_Class(cell_x, cell_y, false);
	return gclass == GROUND_SAND || gclass == GROUND_LAT_SAND;
}


/// <summary>
/// Builds a drawer's colour table at 8 bits per channel: the same palette entry x tint x level
/// arithmetic the CPU runs before it packs to 565, without the packing, and rounded instead of
/// floored. For a LightConvertClass the inputs are its art palette, tint mask and the per-level
/// 16.16 scales Apply_Tint computed (TcLighting.scales, the same steps). For a plain ConvertClass
/// (no palette kept) the palette is recovered from the table's rows. In both cases the result is
/// checked: floored and packed to 565 it must give back the drawer's own IntensityTranslator,
/// entry for entry, or the function returns false and the caller keeps the 565 values. So the
/// true-colour table can only differ from the CPU's by the precision 565 throws away.
/// </summary>
bool GpuTerrain_Build_True_Colour_Table(ConvertClass const * drawer, int rows, uint32_t * out_bgra8)
{
	if (drawer == nullptr || out_bgra8 == nullptr || rows <= 0 || drawer->Bytes_Per_Pixel() != 2) {
		return false;
	}
	uint16_t const * src = static_cast<uint16_t const *>(drawer->Intensity_Translator());
	int const levels = drawer->Intensity_Levels();
	if (src == nullptr || levels < 1) {
		return false;
	}
	int const count = std::min(levels, rows);

	auto pack565 = [](uint32_t r, uint32_t g, uint32_t b) {
		return uint16_t(((r & 0xF8u) << 8) | ((g & 0xFCu) << 3) | ((b & 0xF8u) >> 3));
	};
	auto bgra = [](uint32_t r, uint32_t g, uint32_t b) {
		return 0xFF000000u | (r << 16) | (g << 8) | b;
	};

	LightConvertClass const * light = dynamic_cast<LightConvertClass const *>(drawer);
	if (light != nullptr) {
		if (int(light->TcLighting.scales.size()) != levels) {
			return false;
		}
		PaletteClass const & palette = light->Get_Art_Palette();
		bool const * mask = light->Get_Tint_Mask();
		for (int level = 0; level < count; ++level) {
			tc32::TcLightScale const & scale = light->TcLighting.scales[size_t(level)];
			uint16_t const * row = src + size_t(level) * 256u;
			uint32_t * dst = out_bgra8 + size_t(level) * 256u;
			if (row[0] != 0) {
				return false;		// Adjust_Color never scales index 0.
			}
			dst[0] = 0xFF000000u;
			for (int i = 1; i < 256; ++i) {
				bool const tinted = (mask == nullptr) || mask[i];
				uint32_t const sr = tinted ? scale.r : scale.i;
				uint32_t const sg = tinted ? scale.g : scale.i;
				uint32_t const sb = tinted ? scale.b : scale.i;
				uint32_t const vr = uint32_t((unsigned char)palette[i].Get_Red()) * sr;
				uint32_t const vg = uint32_t((unsigned char)palette[i].Get_Green()) * sg;
				uint32_t const vb = uint32_t((unsigned char)palette[i].Get_Blue()) * sb;
				if (pack565(std::min(vr >> 16, 255u), std::min(vg >> 16, 255u), std::min(vb >> 16, 255u)) != row[i]) {
					return false;
				}
				dst[i] = bgra(std::min((vr + 0x8000u) >> 16, 255u), std::min((vg + 0x8000u) >> 16, 255u), std::min((vb + 0x8000u) >> 16, 255u));
			}
		}
		return true;
	}

	/*
	 * Plain ConvertClass: rows are the palette at intensities t * 2 / (levels - 1). A single row
	 * (1-level drawers) only holds the 565 bits, so nothing better than them can be recovered.
	 */
	if (levels < 2 || levels > 256) {
		return false;
	}
	int intensity[256];
	for (int t = 0; t < levels; ++t) {
		intensity[t] = (t * 131072) / (levels - 1);
	}
	int const mid = (levels - 1) / 2;
	for (int i = 0; i < 256; ++i) {
		int const r = Recover_Plain_Channel(src, levels, intensity, i, 11, 5, mid);
		int const g = Recover_Plain_Channel(src, levels, intensity, i, 5, 6, mid);
		int const b = Recover_Plain_Channel(src, levels, intensity, i, 0, 5, mid);
		if (r < 0 || g < 0 || b < 0) {
			return false;
		}
		for (int t = 0; t < count; ++t) {
			uint32_t const scale = uint32_t(intensity[t]);
			out_bgra8[size_t(t) * 256u + size_t(i)] = bgra(
				std::min((uint32_t(r) * scale + 0x8000u) >> 16, 255u),
				std::min((uint32_t(g) * scale + 0x8000u) >> 16, 255u),
				std::min((uint32_t(b) * scale + 0x8000u) >> 16, 255u));
		}
	}
	return true;
}


/// <summary>
/// Hash of what a true-colour table is built from beyond the 565 table itself: a
/// LightConvertClass's art palette, tint mask and level scales. 0 for plain drawers (their
/// table is a function of the 565 table alone).
/// </summary>
uint64_t GpuTerrain_True_Colour_Inputs_Hash(ConvertClass const * drawer)
{
	LightConvertClass const * light = dynamic_cast<LightConvertClass const *>(drawer);
	if (light == nullptr) {
		return 0;
	}
	uint64_t hash = 1469598103934665603ULL;
	PaletteClass const & palette = light->Get_Art_Palette();
	uint8_t rgb[256 * 3];
	for (int i = 0; i < 256; ++i) {
		rgb[i * 3 + 0] = (unsigned char)palette[i].Get_Red();
		rgb[i * 3 + 1] = (unsigned char)palette[i].Get_Green();
		rgb[i * 3 + 2] = (unsigned char)palette[i].Get_Blue();
	}
	hash = Fnv_Bytes(rgb, sizeof(rgb), hash);
	bool const * mask = light->Get_Tint_Mask();
	uint8_t bits[256];
	for (int i = 0; i < 256; ++i) {
		bits[i] = (mask == nullptr || mask[i]) ? 1 : 0;
	}
	hash = Fnv_Bytes(bits, sizeof(bits), hash);
	std::vector<tc32::TcLightScale> const & scales = light->TcLighting.scales;
	if (!scales.empty()) {
		hash = Fnv_Bytes(scales.data(), scales.size() * sizeof(tc32::TcLightScale), hash);
	}
	return hash;
}


/// <summary>
/// The CPU's AlphaLightingRemap band for every (shade, alpha) before it is rounded to an integer
/// (same formula as AlphaLightingRemapClass's constructor, default tint), clamped to the level
/// range. Each entry is checked: rounded as the CPU rounds it, it must be the CPU table's band;
/// where it is not, the CPU's integer band is stored instead. Returns the number of such entries.
/// </summary>
int GpuTerrain_Build_Smooth_Band(int levels, float * out_65536)
{
	if (out_65536 == nullptr) {
		return 0;
	}
	AlphaLightingRemapClass * remap = AlphaLightingRemapInit.Init(levels);
	if (remap == nullptr) {
		for (int i = 0; i < 65536; ++i) {
			out_65536[i] = 0.0f;
		}
		return 0;
	}
	int mismatches = 0;
	int const count = levels;
	float const tr = 1000.0f / 1000.0f;
	float const tg = 1000.0f / 1000.0f;
	float const tb = 1000.0f / 1000.0f;
	float const tint_luma = std::clamp(0.299f * tr + 0.587f * tg + 0.114f * tb, 0.2f, 2.0f);
	for (int shade = 0; shade < 256; ++shade) {
		float const norm_shade = static_cast<float>(shade) / 127.0f;
		for (int alpha = 0; alpha < 256; ++alpha) {
			int const cpu_band = int(remap->Buffer[shade][alpha] >> 8);
			float value = float(cpu_band);
			if (count > 1) {
				float const norm_alpha = static_cast<float>(alpha) / 127.0f;
				float const combined_light = norm_shade * norm_alpha * tint_luma;
				float mapped;
				if (combined_light <= 1.55f) {
					mapped = 0.5f * combined_light;
				} else {
					float const excess = combined_light - 1.55f;
					mapped = 0.775f + 0.225f * (1.0f - std::exp(-excess / 0.45f));
				}
				float const exact = mapped * static_cast<float>(count - 1);
				int const band = std::clamp(static_cast<int>(exact + 0.5f), 0, count - 1);
				if (band == cpu_band) {
					value = std::clamp(exact, 0.0f, float(count - 1));
				} else {
					++mismatches;
				}
			}
			out_65536[size_t(shade) * 256u + size_t(alpha)] = value;
		}
	}
	AlphaLightingRemapInit.Deinit(remap);
	return mismatches;
}


bool GpuTerrain_True_Colour_Frame(void)
{
	return(_ColourMode == 1);
}

bool GpuTerrain_Init(void)
{
	if (_Available) {
		return true;
	}

	_QuadLayout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.end();

	_TerrainInstLayout.begin()
		.add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float)
		.end();

	_LightInstLayout.begin()
		.add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord4, 4, bgfx::AttribType::Float)
		.end();

	static float const s_quad_vertices[8] = { 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
	static uint16_t const s_quad_indices[6] = { 0, 1, 2, 0, 2, 3 };
	_QuadVb = bgfx::createVertexBuffer(bgfx::makeRef(s_quad_vertices, sizeof(s_quad_vertices)), _QuadLayout);
	_QuadIb = bgfx::createIndexBuffer(bgfx::makeRef(s_quad_indices, sizeof(s_quad_indices)));
	_TerrainInstBuffer = bgfx::createDynamicVertexBuffer(1, _TerrainInstLayout, BGFX_BUFFER_ALLOW_RESIZE);
	_LightInstBuffer = bgfx::createDynamicVertexBuffer(1, _LightInstLayout, BGFX_BUFFER_ALLOW_RESIZE);

	_TerrainProgram = Create_Terrain_Program();
	_LightProgram = Create_Light_Program();

	_TileAtlasSampler = bgfx::createUniform("s_tileAtlas", bgfx::UniformType::Sampler);
	_LightRtSampler = bgfx::createUniform("s_lightRt", bgfx::UniformType::Sampler);
	_BandRemapSampler = bgfx::createUniform("s_bandRemap", bgfx::UniformType::Sampler);
	_PaletteLutSampler = bgfx::createUniform("s_paletteLut", bgfx::UniformType::Sampler);
	_LightAtlasSampler = bgfx::createUniform("s_lightAtlas", bgfx::UniformType::Sampler);
	_TerrainParams = bgfx::createUniform("u_terrainParams", bgfx::UniformType::Vec4);
	_LutParams = bgfx::createUniform("u_lutParams", bgfx::UniformType::Vec4);
	_EdgeBoxParams = bgfx::createUniform("u_edgeBox", bgfx::UniformType::Vec4);
	_EdgeFadeParams = bgfx::createUniform("u_edgeFade", bgfx::UniformType::Vec4);
	_WaterParams = bgfx::createUniform("u_water", bgfx::UniformType::Vec4, 16);
	_WaterFieldSampler = bgfx::createUniform("s_waterField", bgfx::UniformType::Sampler);
	_WaterFlowSampler = bgfx::createUniform("s_waterFlow", bgfx::UniformType::Sampler);
	_WaterFlowParams = bgfx::createUniform("u_waterFlow", bgfx::UniformType::Vec4, 3);
	_SeaParams = bgfx::createUniform("u_sea", bgfx::UniformType::Vec4, 10);
	_PaveParams = bgfx::createUniform("u_pave", bgfx::UniformType::Vec4, 3);
	_LightParams = bgfx::createUniform("u_lightParams", bgfx::UniformType::Vec4);
	_GroundParams = bgfx::createUniform("u_ground", bgfx::UniformType::Vec4, 14);
	_GroundClassA = bgfx::createUniform("u_gclassA", bgfx::UniformType::Vec4, 16);
	_GroundClassB = bgfx::createUniform("u_gclassB", bgfx::UniformType::Vec4, 16);
	_IceParams = bgfx::createUniform("u_ice", bgfx::UniformType::Vec4, 3);
	_GrassParams = bgfx::createUniform("u_grass", bgfx::UniformType::Vec4, 4);
	_GvarParams = bgfx::createUniform("u_gvar", bgfx::UniformType::Vec4, 6);
	_GvarClassA = bgfx::createUniform("u_gvarA", bgfx::UniformType::Vec4, 16);
	_GvarClassB = bgfx::createUniform("u_gvarB", bgfx::UniformType::Vec4, 16);
	_GvarClassC = bgfx::createUniform("u_gvarC", bgfx::UniformType::Vec4, 16);
	_GvarDetailSampler = bgfx::createUniform("s_gvarDetail", bgfx::UniformType::Sampler);
	_TibFieldSampler = bgfx::createUniform("s_tibField", bgfx::UniformType::Sampler);
	_AoFieldSampler = bgfx::createUniform("s_aoField", bgfx::UniformType::Sampler);
	_CellLightSampler = bgfx::createUniform("s_cellLight", bgfx::UniformType::Sampler);
	_CellHeightSampler = bgfx::createUniform("s_cellHeight", bgfx::UniformType::Sampler);
	_CellLightParams = bgfx::createUniform("u_cellLight", bgfx::UniformType::Vec4);
	_SunOccSampler = bgfx::createUniform("s_sunOcc", bgfx::UniformType::Sampler);
	_SunShadowParams = bgfx::createUniform("u_sunShadow", bgfx::UniformType::Vec4, 3);
	_LatFieldSampler = bgfx::createUniform("s_latField", bgfx::UniformType::Sampler);
	_LatParams = bgfx::createUniform("u_latBlend", bgfx::UniformType::Vec4, 6);
	_LatFringeParams = bgfx::createUniform("u_latFringe", bgfx::UniformType::Vec4, 10);
	_LatMaskSampler = bgfx::createUniform("s_latMask", bgfx::UniformType::Sampler);
	_LatNoiseSampler = bgfx::createUniform("s_latNoise", bgfx::UniformType::Sampler);
	_LatWideSampler = bgfx::createUniform("s_latWide", bgfx::UniformType::Sampler);
	_LatPlainParams = bgfx::createUniform("u_latPlain", bgfx::UniformType::Vec4, 16);
	_LatToneParams = bgfx::createUniform("u_latTone", bgfx::UniformType::Vec4, 8);
	_MatGroundParams = bgfx::createUniform("u_matGround", bgfx::UniformType::Vec4, 2);
	_RampParams = bgfx::createUniform("u_ramp", bgfx::UniformType::Vec4, 21);

	// Water effects over the shown world (optional: without the program there are none).
	_WaterFxProgram = Create_WaterFx_Program();
	if (bgfx::isValid(_WaterFxProgram)) {
		_WaterFxLayout.begin()
			.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
			.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
			.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
			.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float)
			.end();
		char const * const samplers[5] = { "s_wfDepth", "s_wfColor", "s_wfLight", "s_wfField", "s_wfOcc" };
		for (int i = 0; i < 5; ++i) {
			_WfSamplers[i] = bgfx::createUniform(samplers[i], bgfx::UniformType::Sampler);
		}
		char const * const params[9] = { "u_wfView", "u_wfProj", "u_wfTime", "u_wfPuddle", "u_wfPuddle2", "u_wfRing", "u_wfMist", "u_wfMist2", "u_wfOcc" };
		for (int i = 0; i < 9; ++i) {
			_WfParams[i] = bgfx::createUniform(params[i], bgfx::UniformType::Vec4);
		}
	}

	_TileAtlas = bgfx::createTexture2D(
		uint16_t(TILE_ATLAS_W), uint16_t(TILE_ATLAS_H), false, 1, bgfx::TextureFormat::RG8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);

	_LightAtlas = bgfx::createTexture2D(
		uint16_t(LIGHT_ATLAS_W), uint16_t(LIGHT_ATLAS_H), false, 1, bgfx::TextureFormat::R8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);

	_BandRemapTex = bgfx::createTexture2D(
		256, 256, false, 1, bgfx::TextureFormat::R8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);

	_PaletteLutTex = bgfx::createTexture2D(
		uint16_t(PALETTE_LUT_W), uint16_t(PALETTE_LUT_H), false, 1, bgfx::TextureFormat::RG8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);

	_TilePacker.Init(TILE_ATLAS_W, TILE_ATLAS_H, 1);
	_LightPacker.Init(LIGHT_ATLAS_W, LIGHT_ATLAS_H, 1);
	Reset_Tile_Atlas();
	Reset_Light_Atlas();
	Reset_Drawer_Slots();
	_BandRemapLevels = 0;
	_SubmitPending = false;

	bool const instancing = (bgfx::getCaps()->supported & BGFX_CAPS_INSTANCING) != 0;

	// True colour needs a BGRA8 drawer table and an R32F band table; without them every frame is parity.
	{
		uint32_t const * formats = bgfx::getCaps()->formats;
		_TrueColourSupported = (formats[bgfx::TextureFormat::R32F] & BGFX_CAPS_FORMAT_TEXTURE_2D) != 0
			&& (formats[bgfx::TextureFormat::BGRA8] & BGFX_CAPS_FORMAT_TEXTURE_2D) != 0;
	}

	_Available = instancing
		&& bgfx::isValid(_TerrainProgram)
		&& bgfx::isValid(_QuadVb)
		&& bgfx::isValid(_QuadIb)
		&& bgfx::isValid(_TerrainInstBuffer)
		&& bgfx::isValid(_LightInstBuffer)
		&& bgfx::isValid(_TileAtlas)
		&& bgfx::isValid(_LightAtlas)
		&& bgfx::isValid(_BandRemapTex)
		&& bgfx::isValid(_PaletteLutTex);

	if (!_Available) {
		DebugString("GPU terrain pass unavailable\n");
		GpuTerrain_Shutdown();
		return false;
	}

	DebugString("GPU terrain pass ready (%s)\n", bgfx::getRendererName(bgfx::getRendererType()));
	GpuSprite_Init();
	return true;
}

void GpuTerrain_Shutdown(void)
{
	auto release_program = [](bgfx::ProgramHandle & handle) {
		if (bgfx::isValid(handle)) {
			bgfx::destroy(handle);
		}
		handle = BGFX_INVALID_HANDLE;
	};
	auto release_texture = [](bgfx::TextureHandle & handle) {
		if (bgfx::isValid(handle)) {
			bgfx::destroy(handle);
		}
		handle = BGFX_INVALID_HANDLE;
	};
	auto release_uniform = [](bgfx::UniformHandle & handle) {
		if (bgfx::isValid(handle)) {
			bgfx::destroy(handle);
		}
		handle = BGFX_INVALID_HANDLE;
	};

	GpuSprite_Shutdown();

	release_program(_TerrainProgram);
	release_program(_LightProgram);

	if (bgfx::isValid(_QuadVb)) {
		bgfx::destroy(_QuadVb);
		_QuadVb = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_QuadIb)) {
		bgfx::destroy(_QuadIb);
		_QuadIb = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_TerrainInstBuffer)) {
		bgfx::destroy(_TerrainInstBuffer);
		_TerrainInstBuffer = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_LightInstBuffer)) {
		bgfx::destroy(_LightInstBuffer);
		_LightInstBuffer = BGFX_INVALID_HANDLE;
	}

	release_texture(_TileAtlas);
	release_texture(_LightAtlas);
	release_texture(_BandRemapTex);
	release_texture(_PaletteLutTex);
	Release_True_Colour_Resources();
	_ColourMode = 0;

	Destroy_Render_Targets();
	Destroy_Staging_Textures();

	release_uniform(_TileAtlasSampler);
	release_uniform(_LightRtSampler);
	release_uniform(_BandRemapSampler);
	release_uniform(_PaletteLutSampler);
	release_uniform(_LightAtlasSampler);
	release_uniform(_TerrainParams);
	release_uniform(_LutParams);
	release_uniform(_EdgeBoxParams);
	release_uniform(_EdgeFadeParams);
	release_uniform(_WaterParams);
	release_uniform(_WaterFieldSampler);
	release_texture(_WaterFieldTex);
	release_uniform(_WaterFlowSampler);
	release_uniform(_WaterFlowParams);
	release_uniform(_SeaParams);
	release_texture(_WaterFlowTex);
	release_program(_WaterFxProgram);
	for (bgfx::UniformHandle & u : _WfSamplers) {
		release_uniform(u);
	}
	for (bgfx::UniformHandle & u : _WfParams) {
		release_uniform(u);
	}
	_WaterField.clear();
	_WaterFlow.clear();
	_WaterFieldBuild = true;
	release_uniform(_PaveParams);
	release_uniform(_LightParams);
	release_uniform(_GroundParams);
	release_uniform(_GroundClassA);
	release_uniform(_GroundClassB);
	release_uniform(_IceParams);
	release_uniform(_GrassParams);
	release_uniform(_GvarParams);
	release_uniform(_GvarClassA);
	release_uniform(_GvarClassB);
	release_uniform(_GvarClassC);
	release_uniform(_GvarDetailSampler);
	release_texture(_GvarDetailTex);
	_GvarOn = false;
	release_uniform(_TibFieldSampler);
	release_texture(_TibFieldTex);
	release_texture(_LatFieldTex);
	release_texture(_LatMaskTex);
	release_texture(_LatNoiseTex);
	release_uniform(_LatNoiseSampler);
	release_texture(_LatWideTex);
	release_uniform(_LatMaskSampler);
	release_uniform(_LatWideSampler);
	release_uniform(_LatPlainParams);
	release_uniform(_LatToneParams);
	release_uniform(_LatFringeParams);
	_LatPieces.clear();
	_LatMasks.clear();
	_LatMaskNext = 1;
	_LatField.clear();
	_LatCover.Reset(0);
	_LatOn = false;
	_LatScanFor = false;
	_LatUploadAll = true;
	release_uniform(_AoFieldSampler);
	release_uniform(_CellLightSampler);
	release_uniform(_CellHeightSampler);
	release_uniform(_LatFieldSampler);
	release_uniform(_LatParams);
	release_uniform(_CellLightParams);
	release_uniform(_SunOccSampler);
	release_uniform(_SunShadowParams);
	release_texture(_CellLightTex);
	release_texture(_CellHeightTex);
	_CellLight.clear();
	_CellHeight.clear();
	_CellLightOn = false;
	release_uniform(_MatGroundParams);
	release_uniform(_RampParams);
	release_texture(_AoFieldTex);
	_AoOccCopy.clear();
	_AoRaw.clear();
	_AoField.clear();
	_AoReady = false;
	_TibBits.clear();
	_TibField.clear();
	_TibRowSig.clear();
	_TibFull = true;
	_TibDirty = true;
	_TibUpload = false;
	_GroundOn = false;

	_TileCache[0].clear();
	_TileCache[1].clear();
	_LightCache.clear();
	Reset_Drawer_Slots();
	_BandRemapLevels = 0;

	_TerrainInstances.clear();
	_TerrainRuns.clear();
	_LightInstances.clear();
	_LightCellCount = 0;
	_SubmitPending = false;
	_PreparedForView = false;
	_WorldReady = false;

	_CpuTerrainRef.clear();
	_CpuLightRef.clear();
	_SmudgeMask.clear();
	_GpuWorldReadback.clear();
	_GpuLightReadback.clear();

	_CompareState = CompareState::Idle;
	_Available = false;
}

void GpuTerrain_Set_Debug_View(int mode)
{
	_LatDebug = std::clamp(mode, 0, 9);
}

void GpuTerrain_Set_Blend_Tuning(float const * values, int count)
{
	_LatTuneCount = std::clamp(count, 0, 23);
	for (int i = 0; i < _LatTuneCount; ++i) {
		_LatTune[i] = values[i];
	}
}

bool GpuTerrain_Is_Available(void)
{
	return _Available;
}

/// <summary>
/// Called by every LightConvertClass::Apply_Tint and when drawers are freed. It only marks the
/// colour table for re-verification: each drawer is hashed once on its next use and uploaded
/// again only if its translator really changed.
/// </summary>
void GpuTerrain_Invalidate_Drawers(void)
{
	++_DrawerGeneration;
	GpuSprite_Invalidate();
}

void GpuTerrain_Invalidate_Theater(void)
{
	_InvalidateTheater = true;
	_WorldStatsPending = true;	// Each scenario gets its own stats line.
	_WaterFieldBuild = true;	// A new theatre is a new map: the water field is rebuilt.
	_TibFull = true;			// ... and so is the Tiberium field.
	GpuSprite_Invalidate();
}

/// <summary>
/// The GPU terrain and light targets are a shadow copy of what the CPU draws: nothing presents
/// them, only the compare readback looks at them. So the pass runs only while a compare is
/// asked for ([Debug] CompareInterval above zero). Run unasked it re-drew every cell in view
/// into two off-screen targets on every present, which at 4K cost 130 to 300 ms a frame.
/// The GPU world view (Stage 5) is the one other reason to run it: then every frame is drawn
/// and presented, and that cost is the price of the view.
/// </summary>
static bool Shadow_Pass_Wanted(void)
{
	return(_Available && (GpuCompare_Get_Interval() > 0 || GpuTerrain_World_View_Active()));
}


/// <summary>
/// Hands back what only the view or a compare needs once neither does: the light and world
/// targets (two 4-byte and one depth surface at tactical size, about 100 MB at 4K) and the
/// CPU-side instance lists. Cheap when there is nothing to release.
/// </summary>
static void Release_Unused_Resources(void)
{
	if (bgfx::isValid(_FbWorld) || bgfx::isValid(_FbLight) || bgfx::isValid(_RtLight) || bgfx::isValid(_RtWorldColor)) {
		Destroy_Render_Targets();
	}
	if (bgfx::isValid(_PaletteLutTcTex) || bgfx::isValid(_BandSmoothTex)) {
		// Only the world view draws true colour: its 128 MB drawer table (GPU memory) goes with it.
		Release_True_Colour_Resources();
	}
	if (_TerrainInstances.capacity() != 0 || _LightInstances.capacity() != 0 || _TerrainRuns.capacity() != 0 || _UploadScratch.capacity() != 0) {
		std::vector<TerrainInstance>().swap(_TerrainInstances);
		std::vector<TerrainRun>().swap(_TerrainRuns);
		std::vector<LightInstance>().swap(_LightInstances);
		std::vector<uint8_t>().swap(_UploadScratch);
	}
}


/// <summary>
/// Is the GPU world view running? It is the only world renderer, so this is false only when the terrain or
/// sprite pass failed to start, which Video_Init reports as fatal.
/// </summary>
bool GpuTerrain_World_View_Active(void)
{
	return(_Available && GpuSprite_Is_Available());
}


bool GpuTerrain_Get_World_Texture(uint16_t * tex_idx, int * width, int * height)
{
	if (!_WorldReady || !GpuTerrain_World_View_Active() || !bgfx::isValid(_RtWorldColor) || !bgfx::isValid(_FbWorld)) {
		return(false);
	}
	if (tex_idx != nullptr) {
		*tex_idx = _RtWorldColor.idx;
	}
	if (width != nullptr) {
		*width = _RtWidth;
	}
	if (height != nullptr) {
		*height = _RtHeight;
	}
	return(true);
}


bool GpuTerrain_Get_World_Depth(uint16_t * idx)
{
	if (!_RtWorldDepthSampleable || !bgfx::isValid(_RtWorldDepth) || !GpuTerrain_Get_World_Texture(nullptr, nullptr, nullptr)) {
		return(false);
	}
	if (idx != nullptr) {
		*idx = _RtWorldDepth.idx;
	}
	return(true);
}


bool GpuTerrain_Get_World_Geom(uint16_t * idx)
{
	if (!bgfx::isValid(_FbWorldGeom) || !bgfx::isValid(_RtWorldGeom) || !GpuTerrain_Get_World_Texture(nullptr, nullptr, nullptr)) {
		return(false);
	}
	if (idx != nullptr) {
		*idx = _RtWorldGeom.idx;
	}
	return(true);
}


// The sprites' material pass framebuffer, valid whenever the G-buffer exists (the prepared
// frame's state is checked by the caller, which submits only with the world pass).
bool GpuTerrain_Get_Material_Fb(uint16_t * idx)
{
	if (!bgfx::isValid(_FbMaterial)) {
		return(false);
	}
	if (idx != nullptr) {
		*idx = _FbMaterial.idx;
	}
	return(true);
}


void GpuTerrain_Water_Params(float * out64)
{
	Water_Fill_Params(out64);
}


void GpuTerrain_Sea_Params(float * out16)
{
	float p[40];
	Sea_Fill_Params(p);
	float const q[16] = {
		p[0], p[1], p[2], p[3],
		p[4], p[5], p[6], p[7],
		p[8], p[9], (_WaterOn && bgfx::isValid(_WaterFlowTex)) ? 1.0f : 0.0f, GpuWaterLook::SEA_HEIGHT,
		p[36], p[37], 0.0f, 0.0f
	};
	std::memcpy(out16, q, sizeof(q));
}


bool GpuTerrain_Get_Water_Body(uint16_t * idx)
{
	if (!_WaterOn || !bgfx::isValid(_WaterFlowTex)) {
		return false;
	}
	if (idx != nullptr) {
		*idx = _WaterFlowTex.idx;
	}
	return true;
}


bool GpuTerrain_Get_Water_Field(uint16_t * idx)
{
	return Water_Field_Index(idx);
}


/// <summary>
/// Water effects over the shown world (docs/gpu_water_stealth.md sections 3.6 to 3.8): stage 0
/// (before the light pass) the crater puddles, stage 1 (after it) the mist and the waterfall
/// plumes. Everything read was captured when the frame was prepared; nothing reads game data.
/// Drawn only into the given pieces (the world view minus dialogs), so the interface is never
/// touched; the soft shroud and the interface layer are drawn after it.
/// </summary>
void GpuTerrain_Submit_Water_Fx(int stage, uint16_t view_id, int origin_x, int origin_y, GpuPostRect const * pieces, int piece_count)
{
	if (!_WaterOn || !bgfx::isValid(_WaterFxProgram) || pieces == nullptr || piece_count <= 0 || !bgfx::isValid(_RtLight)) {
		return;
	}
	uint16_t depth_idx = bgfx::kInvalidHandle;
	uint16_t color_idx = bgfx::kInvalidHandle;
	uint16_t field_idx = bgfx::kInvalidHandle;
	if (!GpuTerrain_Get_World_Depth(&depth_idx) || !GpuTerrain_Get_World_Texture(&color_idx, nullptr, nullptr) || !Water_Field_Index(&field_idx)) {
		return;
	}
	GpuTerrainView const & v = _WaterView;
	float const tw = float(_CurrentView.TactW);
	float const th = float(_CurrentView.TactH);
	float const wet = std::clamp(v.PaveWet, 0.0f, 1.0f);
	float const rain = std::clamp(v.PaveRain, 0.0f, 1.0f);

	// What this stage draws: quads in tactical-view pixels, kind, and local coordinates.
	struct FxQuad
	{
		float X0, Y0, X1, Y1;
		float Kind;
		float U0, V0, U1, V1;
	};
	FxQuad quads[64];
	int count = 0;
	uint16_t occ_idx = bgfx::kInvalidHandle;
	bool const occ = GpuLight_Get_Occluder_Texture(&occ_idx);
	if (stage == 0) {
		// Puddles: wet enough, a crater or scorch mark in view, and the occluder map to keep them
		// on the ground (snow maps and dust give no wetness, so nothing then). The mist (stage 1)
		// reads the same map to stay under bridge decks.
		if (occ && wet >= GpuWaterLook::PUDDLE_MIN_WET && _PuddleCellsInView > 0) {
			float const x0 = std::clamp(float(_PuddleBox[0]), 0.0f, tw);
			float const y0 = std::clamp(float(_PuddleBox[1]), 0.0f, th);
			float const x1 = std::clamp(float(_PuddleBox[2]), 0.0f, tw);
			float const y1 = std::clamp(float(_PuddleBox[3]), 0.0f, th);
			if (x1 > x0 && y1 > y0) {
				quads[count++] = { x0, y0, x1, y1, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
			}
		}
	} else {
		if (_MistLevel > 0.004f) {
			quads[count++] = { 0.0f, 0.0f, tw, th, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		}
		float const r = GpuWaterLook::FALL_MIST_RADIUS * 1.4f;
		float const up = GpuWaterLook::FALL_MIST_RISE + GpuWaterLook::FALL_MIST_RADIUS;
		for (size_t i = 0; i + 1 < _PlumePoints.size() && count < 64; i += 2) {
			float const x = _PlumePoints[i];
			float const y = _PlumePoints[i + 1];
			quads[count++] = { x - r, y - up, x + r, y + r * 0.5f, 2.0f, -r, -up, r, r * 0.5f };
		}
	}
	if (count == 0) {
		return;
	}

	bgfx::TransientVertexBuffer tvb;
	bgfx::TransientIndexBuffer tib;
	if (TransientBuf::Avail_Vertices(uint32_t(count) * 4u, _WaterFxLayout) < uint32_t(count) * 4u
		|| TransientBuf::Avail_Indices(uint32_t(count) * 6u) < uint32_t(count) * 6u) {
		return;
	}
	bgfx::allocTransientVertexBuffer(&tvb, uint32_t(count) * 4u, _WaterFxLayout);
	bgfx::allocTransientIndexBuffer(&tib, uint32_t(count) * 6u);
	WaterFxVertex * vtx = reinterpret_cast<WaterFxVertex *>(tvb.data);
	uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
	float const ox = float(origin_x);
	float const oy = float(origin_y);
	for (int i = 0; i < count; ++i) {
		FxQuad const & q = quads[i];
		vtx[i * 4 + 0] = { ox + q.X0, oy + q.Y0, q.U0, q.V0, q.Kind, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f };
		vtx[i * 4 + 1] = { ox + q.X1, oy + q.Y0, q.U1, q.V0, q.Kind, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f };
		vtx[i * 4 + 2] = { ox + q.X1, oy + q.Y1, q.U1, q.V1, q.Kind, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f };
		vtx[i * 4 + 3] = { ox + q.X0, oy + q.Y1, q.U0, q.V1, q.Kind, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f };
		uint16_t const base = uint16_t(i * 4);
		idx[i * 6 + 0] = uint16_t(base + 0);
		idx[i * 6 + 1] = uint16_t(base + 1);
		idx[i * 6 + 2] = uint16_t(base + 2);
		idx[i * 6 + 3] = uint16_t(base + 0);
		idx[i * 6 + 4] = uint16_t(base + 2);
		idx[i * 6 + 5] = uint16_t(base + 3);
	}

	float const pud_wet = (stage == 0) ? wet : 0.0f;
	float const fall = GpuWaterLook::FALL_MIST * (1.0f + GpuWaterLook::FALL_RAIN_BOOST * wet);
	float const p[9][4] = {
		{ ox, oy, tw, th },
		{ float(_WaterTacX), float(_WaterTacY), v.DepthBias, (v.ZPixPerLepton > 0.0f) ? v.ZPixPerLepton : 1.0f },
		{ _WaterClock, v.WindX, v.WindY, rain },
		{ pud_wet, GpuWaterLook::PUDDLE_SIZE + GpuWaterLook::PUDDLE_SHRINK * (1.0f - pud_wet), GpuWaterLook::PUDDLE_EDGE, GpuWaterLook::PUDDLE_DARKEN },
		{ GpuWaterLook::PUDDLE_SHEEN, GpuWaterLook::SCORCH_DARKEN, GpuWaterLook::RING, 0.0f },
		{ GpuWaterLook::RING_CELL, GpuWaterLook::RING_RADIUS, GpuWaterLook::RING_RATE, GpuWaterLook::RING_DENSITY },
		{ _MistLevel * GpuWaterLook::MIST, GpuWaterLook::MIST_CAP, GpuWaterLook::MIST_SCALE, GpuWaterLook::MIST_SPEED },
		{ std::clamp(v.Night, 0.0f, 1.0f), fall, GpuWaterLook::FALL_MIST_RADIUS, GpuWaterLook::FALL_MIST_RISE },
		{ 1.0f / (256.0f * float(GPU_LIGHT_OCC_W)), 0.0f, 65535.0f / GPU_LIGHT_OCC_SCALE, occ ? 1.0f : 0.0f }
	};
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint32_t const linear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::TextureHandle const depth_tex = { depth_idx };
	bgfx::TextureHandle const color_tex = { color_idx };
	bgfx::TextureHandle const field_tex = { field_idx };
	bgfx::TextureHandle const occ_tex = { occ ? occ_idx : field_idx };
	// dst' = src.rgb + dst x src.a: darkening and added light in one premultiplied blend.
	uint64_t const state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_SRC_ALPHA);
	for (int pi = 0; pi < piece_count; ++pi) {
		GpuPostRect const & pc = pieces[pi];
		if (pc.X0 >= pc.X1 || pc.Y0 >= pc.Y1) {
			continue;
		}
		bgfx::setScissor(uint16_t(pc.X0), uint16_t(pc.Y0), uint16_t(pc.X1 - pc.X0), uint16_t(pc.Y1 - pc.Y0));
		bgfx::setTexture(0, _WfSamplers[0], depth_tex, point);
		bgfx::setTexture(1, _WfSamplers[1], color_tex, point);
		bgfx::setTexture(2, _WfSamplers[2], _RtLight, point);
		bgfx::setTexture(3, _WfSamplers[3], field_tex, linear);
		bgfx::setTexture(4, _WfSamplers[4], occ_tex, linear);
		for (int k = 0; k < 9; ++k) {
			bgfx::setUniform(_WfParams[k], p[k]);
		}
		bgfx::setVertexBuffer(0, &tvb);
		bgfx::setIndexBuffer(&tib);
		bgfx::setState(state);
		bgfx::submit(view_id, _WaterFxProgram);
	}
}


/// <summary>
/// The terrain pass's depth at one tactical-view pixel of a cell's tile diamond: the same tile
/// choice (Fetch_Icon and the variation walk), draw point and base depth as
/// GpuTerrain_Prepare_Tactical, plus the tile's Z byte under the pixel (fs_gputerrain.sc). Used by
/// the weather layer to calibrate its particle depths against the world depth target, as it
/// calibrates against the CPU depth buffer in normal play. Read-only.
/// </summary>
bool GpuTerrain_Ground_Depth(int cell_x, int cell_y, int vx, int vy, int * z)
{
	if (TacticalMap == nullptr || z == nullptr) {
		return(false);
	}
	Cell const cell(cell_x, cell_y);
	if (!Map.In_Radar(cell) || !Map.In_Local_Radar(cell, true)) {
		return(false);
	}
	CellClass * cellptr = &Map[cell];
	IsometricTileTypeClass * ittype = nullptr;
	int subtile = 0;
	int icon = 0;
	cellptr->Fetch_Icon(ittype, subtile, &icon, true);
	if (ittype == nullptr || ittype->Get_Image_Data() == nullptr) {
		return(false);
	}
	IsometricTileTypeClass const * tileptr = ittype;
	int cell_variation = icon;
	while (cell_variation != 0) {
		int const num = tileptr->NumTileTypesInSet;
		if (cell_variation > num - 1) {
			cell_variation %= num;
		}
		if (cell_variation == 0) {
			break;
		}
		IsometricTileTypeClass const * next = tileptr;
		do {
			next = next->NextTileTypeInSet;
		} while (--cell_variation != 0);
		if (next == tileptr) {
			break;
		}
		tileptr = next;
	}
	IsoTileSet const * set = static_cast<IsoTileSet const *>(tileptr->Get_Image_Data());
	IsoTileRecord const * record = (set != nullptr) ? set->Fetch_Record_Pointer(subtile) : nullptr;
	if (record == nullptr || !record->IsHasZData) {
		return(false);
	}

	Coord const coord = Coord_Whole(Coord(cell));
	Point2D drawpoint = TacticalMap->Coord_To_Pixel_Absolute(coord) - Point2D(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
	drawpoint.X += ISO_TILE_PIXEL_W / -2;
	drawpoint.Y -= LEVEL_PIXEL_H_1 * cellptr->Height;

	int const lx = vx - drawpoint.X;
	int const ly = vy - drawpoint.Y;
	if (ly < 0 || ly > 22) {
		return(false);
	}
	// The packed diamond (GpuTerrain_Unpack_Diamond_Z8): row y spans 24 - half .. 24 + half.
	int offset = 0;
	for (int y = 0; y < ly; ++y) {
		offset += 4 * ((y <= 11) ? (y + 1) : (23 - y));
	}
	int const half = 2 * ((ly <= 11) ? (ly + 1) : (23 - ly));
	if (lx < 24 - half || lx >= 24 + half) {
		return(false);
	}
	offset += lx - (24 - half);
	uint8_t const * zdata = reinterpret_cast<uint8_t const *>(record) + record->ZDataOffset;
	int const base_depth = GpuTerrain_Compute_Base_Depth(drawpoint.Y, set->Pixel_Height(), cellptr->Height);
	*z = (base_depth + int(zdata[offset])) & 0xFFFF;
	return(true);
}


int GpuTerrain_Ground_Class_At(int cell_x, int cell_y)
{
	if (TacticalMap == nullptr) {
		return(GROUND_NONE);
	}
	return(Ground_Cell_Class(cell_x, cell_y, _CurrentView.SnowTheatre));
}


/// <summary>
/// Draws the old face of a collapsing cliff (cliffcollapse.h): each cell of it again at its old place, once per slab,
/// shifted by the slab's offset, with the slab number and timeline code in the flags for fs_gputerrain.sc. They come
/// after every tile, with the depth test, so the new ground shows beneath and units keep their place in front and behind.
/// </summary>
static void Emit_Cliff_Ghosts(GpuTerrainView const & view)
{
	static CliffFX::GhostPiece pieces[CliffMath::Look::MAX_GHOST_PIECES * 4];
	int const count = CliffFX::Ghost_Pieces(pieces, int(sizeof(pieces) / sizeof(pieces[0])));
	for (int i = 0; i < count; ++i) {
		CliffFX::GhostPiece const & gp = pieces[i];
		Cell const cell(gp.CellX, gp.CellY);
		if (!Map.In_Radar(cell) || !Map.In_Local_Radar(cell, true) || gp.ITType < 0 || gp.ITType >= IsometricTileTypes.Count()) {
			continue;
		}
		CellClass * cellptr = &Map[cell];
		if (cellptr->Drawer == nullptr) {
			cellptr->Init_Drawer(nullptr);
		}
		IsometricTileTypeClass const * tileptr = IsometricTileTypes[gp.ITType];
		if (tileptr == nullptr || tileptr->Get_Image_Data() == nullptr || cellptr->Drawer == nullptr) {
			continue;
		}
		int variation = gp.Icon;
		while (variation != 0) {
			int const num = tileptr->NumTileTypesInSet;
			if (variation > num - 1) {
				variation %= num;
			}
			if (variation == 0) {
				break;
			}
			IsometricTileTypeClass const * next = tileptr;
			do {
				next = next->NextTileTypeInSet;
			} while (--variation != 0);
			if (next == tileptr) {
				break;
			}
			tileptr = next;
		}
		IsoTileSet const * set = static_cast<IsoTileSet const *>(tileptr->Get_Image_Data());
		IsoTileRecord const * record = (set != nullptr) ? set->Fetch_Record_Pointer(gp.SubTile) : nullptr;
		int const drawer_slot = (record != nullptr) ? (_CellLightOn ? _CellLightSlot : Get_Drawer_Slot(cellptr->Drawer)) : -1;
		if (record == nullptr || drawer_slot < 0) {
			continue;
		}
		Point2D drawpoint = TacticalMap->Coord_To_Pixel_Absolute(Coord_Whole(Coord(cell))) - Point2D(view.TacPixelX, view.TacPixelY);
		drawpoint.X += ISO_TILE_PIXEL_W / -2;
		drawpoint.Y -= LEVEL_PIXEL_H_1 * gp.Height;
		float const lut_x = float((drawer_slot % LUT_SLOTS_PER_ROW) * LUT_SLOT_W);
		float const lut_y = float((drawer_slot / LUT_SLOTS_PER_ROW) * LUT_ROWS_PER_SLOT);
		float const shade = float(GpuTerrain_Compute_Shade(cellptr->TileBrightness));
		float const base_depth = std::max(0.0f, float(GpuTerrain_Compute_Base_Depth(drawpoint.Y, set->Pixel_Height(), gp.Height)) - CliffMath::Look::DEPTH_BIAS);
		bool const use_z = record->IsHasZData != 0;
		float const ramp_flags = TERRAIN_FLAG_RAMP * float(std::clamp(int(record->RampType), 0, 20));
		float const edge_flags = TERRAIN_FLAG_LIFT * float(std::clamp(gp.Height, 0, 30))
			+ ((Map.In_Local_Radar(cell, true) || Map.In_Local_Radar(cell, false)) ? TERRAIN_FLAG_OWNER_INSIDE : 0.0f);
		int const fx = std::clamp(int(cell.X), 0, FIELD_N - 1);
		int const fy = std::clamp(int(cell.Y), 0, FIELD_N - 1);
		float const cell_code = 64.0f * float(fx + fy * FIELD_N);
		TileCacheEntry dentry;
		bool const have_diamond = Ensure_Tile_In_Atlas(false, record, dentry);
		TileCacheEntry eentry;
		bool const have_extra = record->IsHasExtraData && Ensure_Tile_In_Atlas(true, record, eentry);
		for (int k = 0; k < CliffMath::Look::SLABS; ++k) {
			float const ghost = CliffMath::Ghost_Flag(k, gp.Q[k]);
			if (have_diamond) {
				TerrainInstance inst = {
					float(drawpoint.X + gp.Dx[k]), float(drawpoint.Y + gp.Dy[k]), float(TILE_W), float(TILE_H),
					float(dentry.X), float(dentry.Y), lut_x, lut_y,
					base_depth, shade, (use_z ? TERRAIN_FLAG_USE_Z : 0.0f) + ramp_flags + edge_flags + ghost, cell_code
				};
				Emit_Terrain(inst, use_z);
			}
			if (have_extra) {
				int const ex = record->ExtraX - record->X + drawpoint.X + gp.Dx[k];
				int const ey = record->ExtraY - record->Y + drawpoint.Y + gp.Dy[k];
				TerrainInstance inst = {
					float(ex), float(ey), float(eentry.Width), float(eentry.Height),
					float(eentry.X), float(eentry.Y), lut_x, lut_y,
					base_depth, shade, (use_z ? TERRAIN_FLAG_USE_Z : 0.0f) + TERRAIN_FLAG_EXTRA + edge_flags + ghost, cell_code
				};
				Emit_Terrain(inst, use_z);
			}
		}
	}
}


void GpuTerrain_Set_Sun_Shadow(SunShadow::State const & state)
{
	_SunShadowState = state;
}


void GpuTerrain_Prepare_Tactical(GpuTerrainView const & view)
{
	FrameProf::Scope prof_prep(FrameProf::S_Terrain_Prep);
	/*
	 * With the world view on, every frame is drawn. Otherwise only the frames a compare will
	 * read are drawn, so a compare run plays at normal speed with one heavy frame per interval
	 * instead of paying for the pass on every present.
	 */
	bool const world_view = GpuTerrain_World_View_Active();
	int const interval = GpuCompare_Get_Interval();
	bool const compare_frame = interval > 0 && (view.FrameNumber % interval) == 0;
	_PreparedCompareFrame = compare_frame;
	if (!_Available || (!world_view && !compare_frame)) {
		_CurrentView.TactW = 0;
		_CurrentView.TactH = 0;
		_SubmitPending = false;
		_PreparedForView = false;
		_WorldReady = false;
		Clear_Frame_Lists();
		if (_Available && !world_view && interval <= 0) {
			Release_Unused_Resources();
		}
		return;
	}

	if (view.TactW <= 0 || view.TactH <= 0 || TacticalMap == nullptr) {
		_SubmitPending = false;
		_PreparedForView = false;
		return;
	}

	_Stats = PassStats();
	++_PrepareSerial;
	_LastDrawer = nullptr;
	_LastDrawerSlot = -1;
	_BorrowedSlots.clear();

	/*
	 * Colour precision of this frame. A compare frame measures parity with the CPU, so it is
	 * always drawn from the 565 tables with integer bands, view on or off. Every other frame
	 * (only the view draws those) is true colour when the GPU can hold the tables.
	 */
	_ColourMode = (world_view && !compare_frame && Ensure_True_Colour_Resources()) ? 1 : 0;

	// Water treatment: only on frames the view draws (never a compare frame), taken now.
	_WaterOn = view.Water && world_view && !compare_frame;
	_WaterClock = view.WaterClock;
	_WaterTacX = view.TacPixelX;
	_WaterTacY = view.TacPixelY;
	// Wet pavement: likewise only on frames the view draws, in true colour (as the weathering of
	// the sprite pass; a parity frame is left exactly as it was), and only while something is wet.
	_PaveWet = (world_view && !compare_frame && _ColourMode == 1 && view.PaveWet >= GpuSurfaceLook::MIN_STATE) ? std::min(view.PaveWet, 1.0f) : 0.0f;
	_PaveRain = (_PaveWet > 0.0f) ? std::clamp(view.PaveRain, 0.0f, 1.0f) : 0.0f;
	// Layered water, puddles, waterfalls and mist: the view's inputs and the per-cell field.
	_WaterView = view;
	if (_WaterOn) {
		Sea_Step(view);
	}
	// Ground shading: on with the water treatment, in true colour only (a parity frame is left as it was).
	_GroundOn = _WaterOn && _ColourMode == 1;
	_LatOn = _GroundOn && Options.BlendGround;
	_GvarOn = _GroundOn && Options.GroundVariation;
	_GvarSeed = Gvar_Seed();
	if (_GvarOn && !bgfx::isValid(_GvarDetailTex)) {
		std::vector<uint8_t> detail;
		GroundVar::Make_Detail(detail);
		_GvarDetailTex = bgfx::createTexture2D(uint16_t(GroundVar::DETAIL_SIZE), uint16_t(GroundVar::DETAIL_SIZE), false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_NONE, bgfx::copy(detail.data(), uint32_t(detail.size())));
	}
	if (_GroundOn) {
		Ground_Step(view);
		FrameProf::Scope prof_field(FrameProf::S_Field_Update);
		Tib_Update_Field(view.FrameNumber);
		Ao_Update_Field();		// Ambient darkening in tight places (docs/gpu_material_maps.md 5a).
	}
	_PuddleCellsInView = 0;
	_PuddleBox[0] = _PuddleBox[1] = INT_MAX;
	_PuddleBox[2] = _PuddleBox[3] = INT_MIN;
	_PlumePoints.clear();
	if (_WaterOn) {
		{
			FrameProf::Scope prof_field(FrameProf::S_Field_Update);
			Water_Update_Field(view.FrameNumber);
		}
		Water_Step_Mist(view);
		// Waterfall feet in view (with a margin for the plume): tactical-view pixels.
		if (TacticalMap != nullptr) {
			for (WaterFallFoot const & f : _WaterFallFeet) {
				Coord const c(int(f.X * 256.0f), int(f.Y * 256.0f), 0);
				Point2D const p = TacticalMap->Coord_To_Pixel_Absolute(c) - Point2D(view.TacPixelX, view.TacPixelY);
				float const x = float(p.X);
				float const y = float(p.Y - LEVEL_PIXEL_H_1 * f.Height);
				if (x > -200.0f && y > -200.0f && x < float(view.TactW) + 200.0f && y < float(view.TactH) + 200.0f) {
					_PlumePoints.push_back(x);
					_PlumePoints.push_back(y);
				}
			}
		}
	}

	/*
	 * Atlases are only reset between frames: on a theater change, or when the previous frame
	 * ran out of room (then this frame uploads what it needs again, once).
	 */
	if (_InvalidateTheater) {
		Reset_Tile_Atlas();
		Reset_Light_Atlas();
		Reset_Drawer_Slots();
		_BandRemapLevels = 0;
		_BandSmoothLevels = 0;
		_InvalidateTheater = false;
	}
	bool const tile_atlas_was_full = _TileAtlasFull;
	if (_TileAtlasFull) {
		Reset_Tile_Atlas();
	}
	if (_LightAtlasFull) {
		Reset_Light_Atlas();
	}

	_CurrentView = view;
	bool const targets_ok = Ensure_Render_Targets(view.TactW, view.TactH);
	Clear_Frame_Lists();
	Cell_Light_Begin(view.FrameNumber);
	_LatDraw = _LatOn && _CellLightOn && bgfx::isValid(_CellLightTex) && bgfx::isValid(_CellHeightTex);
	if (_LatOn && !bgfx::isValid(_LatFieldTex)) {
		_LatFieldTex = bgfx::createTexture2D(uint16_t(FIELD_N), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::RGBA16,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_LatUploadAll = true;
	}
	if (_LatOn && !bgfx::isValid(_LatMaskTex)) {
		_LatMaskTex = bgfx::createTexture2D(uint16_t(LatBlend::MASK_W), uint16_t(LatBlend::MASK_H), false, 1, bgfx::TextureFormat::R8,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_LatMaskDirty = true;
	}
	if (_LatOn && _LatCover.Dimension() > 0 && !bgfx::isValid(_LatWideTex)) {
		_LatWideTex = bgfx::createTexture2D(uint16_t(_LatCover.Image_Width()), uint16_t(_LatCover.Image_Height()), false, 1,
			bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_LatCoverRows[0] = 0;
		_LatCoverRows[1] = _LatCover.Dimension() - 1;
	}
	if (_LatOn && !bgfx::isValid(_LatNoiseTex)) {
		int const n = LatBlend::NOISE_N;
		bgfx::Memory const * mem = bgfx::alloc(uint32_t(n * n * 2));
		LatBlend::Noise_Fill(mem->data);
		_LatNoiseTex = bgfx::createTexture2D(uint16_t(n), uint16_t(n), false, 1, bgfx::TextureFormat::RG8, BGFX_SAMPLER_NONE, mem);
	}
	_LatDraw = _LatDraw && bgfx::isValid(_LatFieldTex) && bgfx::isValid(_LatMaskTex) && bgfx::isValid(_LatWideTex) && bgfx::isValid(_LatNoiseTex);

	ShapeSet const * const shroud_shapes = view.FogOfWar ? Get_Fog_Shapes() : Get_Shroud_Shapes();
	ShapeSet const * const fog_shapes = Get_Fog_Shapes();

	Rect const area(view.TactX, view.TactY, view.TactW, view.TactH);
	Coord const lepton = Coord(TacticalMap->Pixel_To_Lepton(Point2D(view.TacPixelX, view.TacPixelY) + area.Top_Left() - TacticalRect.Top_Left()), 0);
	Cell const origin = lepton.As_Cell();

	int const ycount = area.Height / (ISO_TILE_PIXEL_H / 2) + 28;
	int const xcount = area.Width / ISO_TILE_PIXEL_W + 16;
	Cell const base(origin.X - 6, origin.Y - 6);

	for (int iy = 0; iy < ycount; ++iy) {
		Cell const step(iy / 2, (iy + 1) / 2);
		Cell cell = base + step;

		for (int ix = xcount; ix > 0; --ix) {
			if (Map.In_Radar(cell)) {
				CellClass * cellptr = &Map[cell];
				Coord const coord = Coord_Whole(Coord(cell));
				Point2D const abs_pixel = TacticalMap->Coord_To_Pixel_Absolute(coord);
				Point2D pixel = abs_pixel - Point2D(view.TacPixelX, view.TacPixelY);
				pixel.X += ISO_TILE_PIXEL_W / -2;

				/*
				 * Shroud and fog, as CellClass::Draw_Shroud_And_Fog (Tactical::Draw_Shroud walks
				 * In_Radar cells). With ShroudFX replacing the edges the CPU draws neither shape.
				 */
				if (!view.ReplaceEdges) {
					int const shadow_frame = TacticalMap->Cell_Shadow(cellptr->CellID, false);
					int const fog_frame = TacticalMap->Cell_Shadow(cellptr->CellID, true);

					LightInstance li = {};
					bool have_shroud = false;
					bool have_fog = false;
					Rect srect;
					Rect frect;
					LightCacheEntry sentry;
					LightCacheEntry fentry;

					if (shadow_frame == -2 || shadow_frame >= 0) {
						int const frame = (shadow_frame == -2) ? 15 : shadow_frame;
						if (shroud_shapes != nullptr && frame < shroud_shapes->Get_Count() && Ensure_Light_Shape_In_Atlas(shroud_shapes, frame, sentry)) {
							Rect const sr = shroud_shapes->Get_Rect(frame);
							srect = Rect(pixel.X + sr.X, pixel.Y + sr.Y, sr.Width, sr.Height);
							have_shroud = true;
						}
					}
					if (view.FogOfWar && !view.ObiWan && fog_frame != -1) {
						int const frame = (fog_frame == -2) ? 15 : fog_frame;
						if (fog_shapes != nullptr && frame >= 0 && frame < fog_shapes->Get_Count() && Ensure_Light_Shape_In_Atlas(fog_shapes, frame, fentry)) {
							Rect const fr = fog_shapes->Get_Rect(frame);
							frect = Rect(pixel.X + fr.X, pixel.Y + fr.Y, fr.Width, fr.Height);
							have_fog = true;
						}
					}

					if (have_shroud || have_fog) {
						int x0 = have_shroud ? srect.X : frect.X;
						int y0 = have_shroud ? srect.Y : frect.Y;
						int x1 = have_shroud ? (srect.X + srect.Width) : (frect.X + frect.Width);
						int y1 = have_shroud ? (srect.Y + srect.Height) : (frect.Y + frect.Height);
						if (have_shroud && have_fog) {
							x0 = std::min(x0, frect.X);
							y0 = std::min(y0, frect.Y);
							x1 = std::max(x1, frect.X + frect.Width);
							y1 = std::max(y1, frect.Y + frect.Height);
						}
						li.X = float(x0);
						li.Y = float(y0);
						li.W = float(x1 - x0);
						li.H = float(y1 - y0);
						if (have_shroud) {
							li.S_AtlasX = float(sentry.X);
							li.S_AtlasY = float(sentry.Y);
							li.S_OffX = float(srect.X - x0);
							li.S_OffY = float(srect.Y - y0);
							li.S_W = float(srect.Width);
							li.S_H = float(srect.Height);
						}
						if (have_fog) {
							li.F_AtlasX = float(fentry.X);
							li.F_AtlasY = float(fentry.Y);
							li.F_OffX = float(frect.X - x0);
							li.F_OffY = float(frect.Y - y0);
							li.F_W = float(frect.Width);
							li.F_H = float(frect.Height);
						}
						_LightInstances.push_back(li);
						_LightCellCount++;
					}
				}

				/*
				 * The tile, as CellClass::Draw_It (Tactical::Draw_Tiles walks In_Local_Radar cells,
				 * a smaller set than the shroud walk; outside it the CPU leaves the black fill).
				 */
				// Raised ground on the top rows of the playable map is drawn whole, lifted past the edge line.
				bool const raised_top = !Map.In_Local_Radar(cell, true) && world_view && view.ReplaceEdges && ShroudFX_Raised_Top_Cell(cell);
				if (!raised_top && !Map.In_Local_Radar(cell, true)) {
					// Nothing of a cell outside the playable map is drawn: the edge is a straight cut (fs_gputerrain.sc).
					cell += Cell(1, -1);
					continue;
				}
				bool const own_tile = true;
				if (_LatOn && own_tile) {
					Lat_Set_Cell(cell.X, cell.Y, 0, 0, 0, false);
				}

				// Crater puddles: this cell's smudge, for the water field's a channel.
				if (_WaterOn && own_tile && Water_Note_Smudge(cell, *cellptr)) {
					// The puddle pass covers only the box round the crater and scorch cells in view.
					int const top = pixel.Y - LEVEL_PIXEL_H_1 * cellptr->Height;
					_PuddleBox[0] = std::min(_PuddleBox[0], pixel.X - 16);
					_PuddleBox[1] = std::min(_PuddleBox[1], top - 16);
					_PuddleBox[2] = std::max(_PuddleBox[2], pixel.X + ISO_TILE_PIXEL_W + 16);
					_PuddleBox[3] = std::max(_PuddleBox[3], top + ISO_TILE_PIXEL_H + 16);
				}

				if (cellptr->Drawer == nullptr) {
					cellptr->Init_Drawer(nullptr);
				}
				IsometricTileTypeClass * ittype = nullptr;
				int subtile = 0;
				int icon = 0;
				cellptr->Fetch_Icon(ittype, subtile, &icon, true);
				if (_GvarOn && own_tile && ittype != nullptr && Gvar_Varies(ittype, subtile, view.SnowTheatre, int(cellptr->ITType))) {
					icon = GroundVar::Plain_Variant(_GvarSeed, cell.X, cell.Y, ittype->NumTileTypesInSet);
				}

				if (ittype != nullptr && ittype->Get_Image_Data() != nullptr && cellptr->Drawer != nullptr) {
					Point2D drawpoint = pixel;
					drawpoint.Y -= LEVEL_PIXEL_H_1 * cellptr->Height;

					IsometricTileTypeClass const * tileptr = ittype;
					int cell_variation = icon;
					while (true) {
						if (cell_variation == 0) {
							break;
						}
						int const num = tileptr->NumTileTypesInSet;
						if (cell_variation > num - 1) {
							cell_variation %= num;
						}
						if (cell_variation == 0) {
							break;
						}
						IsometricTileTypeClass const * next = tileptr;
						do {
							next = next->NextTileTypeInSet;
						} while (--cell_variation != 0);
						if (next == tileptr) {
							break;
						}
						cell_variation = 0;
						tileptr = next;
					}

					IsoTileSet const * set = static_cast<IsoTileSet const *>(tileptr->Get_Image_Data());
					IsoTileRecord const * record = (set != nullptr) ? set->Fetch_Record_Pointer(subtile) : nullptr;
					int const drawer_slot = (record != nullptr) ? (_CellLightOn ? _CellLightSlot : Get_Drawer_Slot(cellptr->Drawer)) : -1;
					if (record != nullptr && drawer_slot >= 0) {
						float const lut_x = float((drawer_slot % LUT_SLOTS_PER_ROW) * LUT_SLOT_W);
						float const lut_y = float((drawer_slot / LUT_SLOTS_PER_ROW) * LUT_ROWS_PER_SLOT);
						float const shade = float(GpuTerrain_Compute_Shade(cellptr->TileBrightness));
						float const base_depth = float(GpuTerrain_Compute_Base_Depth(drawpoint.Y, set->Pixel_Height(), cellptr->Height));
						bool const use_z = record->IsHasZData != 0;

						/*
						 * Layered water (docs/gpu_water_stealth.md section 3): a cell whose land is
						 * water (ice and beach are not) gets kind 1 plus its cell (x + 512 y) above
						 * the low six bits, exact in a float (below 2^24), so the shader can read
						 * the per-cell water field. An apron cell (past the map edge) reads the
						 * field of the playable cell it copies. 0: no treatment.
						 */
						float water_code = 0.0f;
						if (_WaterOn && cellptr->Land_Type() == LAND_WATER) {
							Cell fc = cell;
							if (!own_tile) {
								fc = cellptr->CellID;
							}
							int const fx = std::clamp(int(fc.X), 0, FIELD_N - 1);
							int const fy = std::clamp(int(fc.Y), 0, FIELD_N - 1);
							water_code = 1.0f + 64.0f * float(fx + fy * FIELD_N);
						} else if (_WaterOn && (cellptr->Land_Type() == LAND_BEACH || cellptr->Land_Type() == LAND_ROCK) && _WaterShore.size() == size_t(FIELD_N) * size_t(FIELD_N)) {
							Cell fc = cell;
							if (!own_tile) {
								fc = cellptr->CellID;
							}
							int const fx = std::clamp(int(fc.X), 0, FIELD_N - 1);
							int const fy = std::clamp(int(fc.Y), 0, FIELD_N - 1);
							if (_WaterShore[size_t(fx) + size_t(fy) * size_t(FIELD_N)] != 0) {
								water_code = GpuWaterLook::SHORE_CODE + 64.0f * float(fx + fy * FIELD_N);
							}
						}

						/*
						 * Wet pavement (docs/gpu_weather_surfaces.md section 2): while surfaces are
						 * wet, a paved diamond carries PAVE_CODE in the same slot (its low six bits;
						 * water is kind 1). Paved: the tile's own land type is road (not the cell's, which an
						 * overlay such as a bridge can replace) and it is not a dirt road piece, or
						 * it belongs to the pavement sets whatever its land type says.
						 */
						if (_PaveWet > 0.0f && water_code == 0.0f) {
							IsometricTileType const dirt_slopes = IsometricTileTypeClass::DirtRoadSlopes;
							bool const dirt = cellptr->Is_Tile_Dirt_Road()
								|| (dirt_slopes != ISOTILE_INVALID && cellptr->ITType >= dirt_slopes && cellptr->ITType < dirt_slopes + 8);
							bool paved = ittype->Land_Type(subtile) == LAND_ROAD && !dirt;
							if (!paved && IsometricTileTypeClass::PaveTile != ISOTILE_INVALID && cellptr->Is_Tile_Pavement()) {
								paved = true;
							}
							if (!paved && IsometricTileTypeClass::MiscPaveTile != ISOTILE_INVALID && cellptr->Is_Tile_Misc_Pavement()) {
								paved = true;
							}
							if (paved) {
								water_code = GpuSurfaceLook::PAVE_CODE;
							}
						}

						/*
						 * Ground shading (docs/gpu_ground_shading.md): a ground tile that is neither
						 * water nor wet pavement carries its class (kind 2 + class) and its cell, as
						 * water does, so the shader can read the per-cell maps. Classes come from the
						 * tile set (theatre INI) and the tile's land type: Ground_Class.
						 */
						if (_GroundOn && water_code == 0.0f) {
							int const gclass = Ground_Class(ittype, subtile, view.SnowTheatre, int(cellptr->ITType));
							if (gclass != GROUND_NONE) {
								Cell gc = cell;
								if (!own_tile) {
									gc = cellptr->CellID;
								}
								int const gx = std::clamp(int(gc.X), 0, FIELD_N - 1);
								int const gy = std::clamp(int(gc.Y), 0, FIELD_N - 1);
								water_code = GpuGroundLook::KIND_FIRST + float(gclass) + 64.0f * float(gx + gy * FIELD_N);
							}
						}

						/*
						 * G-buffer and ambient darkening (docs/gpu_material_maps.md 3, 5a): every
						 * diamond carries its cell (kind 0 = no surface treatment, as before) and
						 * its ramp type (flags above the two flag bits), for the ground normal and
						 * the per-cell darkening. The colour the shader draws is unaffected by both.
						 */
						if (water_code == 0.0f) {
							Cell gc = cell;
							if (!own_tile) {
								gc = cellptr->CellID;
							}
							int const gx = std::clamp(int(gc.X), 0, FIELD_N - 1);
							int const gy = std::clamp(int(gc.Y), 0, FIELD_N - 1);
							water_code = 64.0f * float(gx + gy * FIELD_N);
						}
						// Cell light field (Cell_Light_Note): a wet paved diamond and the extra image carry their cell too.
						float cell_code = 0.0f;
						if (_CellLightOn) {
							Cell const lc = own_tile ? cell : cellptr->CellID;
							cell_code = 64.0f * float(std::clamp(int(lc.X), 0, FIELD_N - 1) + std::clamp(int(lc.Y), 0, FIELD_N - 1) * FIELD_N);
							if (water_code == GpuSurfaceLook::PAVE_CODE) {
								water_code += cell_code;
							}
							Cell_Light_Note(*cellptr);
						}
						float const ramp_flags = TERRAIN_FLAG_RAMP * float(std::clamp(int(record->RampType), 0, 20));
						// For the map edge fade: the tile's lift, and whether its cell is on the playable map (flat or height-aware).
						float const edge_flags = TERRAIN_FLAG_LIFT * float(std::clamp(int(cellptr->Height), 0, 30))
							+ ((own_tile && (Map.In_Local_Radar(cell, true) || Map.In_Local_Radar(cell, false))) ? TERRAIN_FLAG_OWNER_INSIDE : 0.0f);

						TileCacheEntry dentry;
						if (Ensure_Tile_In_Atlas(false, record, dentry)) {
							if (_LatOn && own_tile && _LatCover.Open(cell.X, cell.Y) && Lat_Tile_Group(ittype, subtile, view.SnowTheatre) != LatBlend::NONE) {
								int const lclass = Ground_Class(ittype, subtile, view.SnowTheatre, int(cellptr->ITType));
								if (lclass != GROUND_NONE) {
									Lat_Set_Cell(cell.X, cell.Y, dentry.X, dentry.Y, lclass, true);
								}
							}
							TerrainInstance inst = {
								float(drawpoint.X), float(drawpoint.Y), float(TILE_W), float(TILE_H),
								float(dentry.X), float(dentry.Y), lut_x, lut_y,
								base_depth, shade, (use_z ? TERRAIN_FLAG_USE_Z : 0.0f) + ramp_flags + edge_flags, water_code
							};
							Emit_Terrain(inst, use_z);
							_Stats.Tiles++;
							if (shade <= 0.0f) {
								_Stats.ZeroShade++;
							}
						} else {
							Note_Tile_Skip(TILE_SKIP_ATLAS, cell);
						}

						if (record->IsHasExtraData) {
							int const ex = record->ExtraX - record->X + drawpoint.X;
							int const ey = record->ExtraY - record->Y + drawpoint.Y;
							TileCacheEntry eentry;
							if (Ensure_Tile_In_Atlas(true, record, eentry)) {
								TerrainInstance inst = {
									float(ex), float(ey), float(eentry.Width), float(eentry.Height),
									float(eentry.X), float(eentry.Y), lut_x, lut_y,
									base_depth, shade, (use_z ? TERRAIN_FLAG_USE_Z : 0.0f) + TERRAIN_FLAG_EXTRA + edge_flags, cell_code
								};
								Emit_Terrain(inst, use_z);
								_Stats.Extras++;
							}
						}
					} else {
						Note_Tile_Skip((record == nullptr) ? TILE_SKIP_RECORD : TILE_SKIP_SLOT, cell);
					}
				} else {
					Note_Tile_Skip(TILE_SKIP_ART, cell);
				}
				if (world_view && !compare_frame && own_tile && Map.In_Local_Radar(cell, true)) {
					Note_Cliff_Backfill(cell, pixel, view.SnowTheatre);
				}
			}
			cell += Cell(1, -1);
		}
	}
	if (world_view && !compare_frame && _ColourMode == 1) {
		Emit_Cliff_Ghosts(view);
	}
	Splice_Cliff_Backfill();

	// The water field, after this frame's crater values: uploaded only when something changed.
	{
		FrameProf::Scope prof_upload(FrameProf::S_Field_Upload);
		if (_WaterOn) {
			Water_Upload_Field();
		}
		if (_GroundOn) {
			Tib_Upload_Field();
		}
		if (_LatOn) {
			Lat_Fill_Plain(view.SnowTheatre);
			Lat_Fill_Fringe(view.SnowTheatre);
			Lat_Upload_Field();
			Lat_Upload_Cover();
		}
	}
	Cell_Light_Upload();

	/*
	 * Alpha shapes, as AlphaShapeClass::Draw_All: DrawRect (refreshed by Update_Draw_Rect in
	 * the CPU's shroud pass earlier this frame) less the view origin, frame 0's rect inside it,
	 * every pixel of that rect multiplied in.
	 */
	for (int i = 0; i < AlphaShapes.Count(); ++i) {
		AlphaShapeClass const * ashp = AlphaShapes[i];
		if (ashp == nullptr || ashp->IsToDelete) {
			continue;
		}
		ShapeSet const * shape = ashp->ImageData;
		if (shape == nullptr && ashp->Owner != nullptr && ashp->Owner->Class_Of() != nullptr) {
			shape = static_cast<ShapeSet const *>(ashp->Owner->Class_Of()->AlphaImageData);
		}
		if (shape == nullptr || shape->Get_Count() <= 0) {
			continue;
		}
		Rect r1 = ashp->DrawRect;
		r1 -= Point2D(view.TacPixelX, view.TacPixelY);
		if (!Intersect(r1, Rect(0, 0, view.TactW, view.TactH)).Is_Valid()) {
			continue;
		}
		LightCacheEntry lentry;
		if (Ensure_Light_Shape_In_Atlas(shape, 0, lentry)) {
			Rect const sr = shape->Get_Rect(0);
			LightInstance li = {};
			li.X = float(r1.X + sr.X);
			li.Y = float(r1.Y + sr.Y);
			li.W = float(sr.Width);
			li.H = float(sr.Height);
			li.S_AtlasX = float(lentry.X);
			li.S_AtlasY = float(lentry.Y);
			_LightInstances.push_back(li);
			_Stats.AlphaShapes++;
		}
	}

	_Stats.LightCells = _LightCellCount;
	_Stats.TerrainDraws = uint32_t(_TerrainRuns.size());
	_SubmitPending = true;

	/*
	 * The view may only show this frame if the sprite recorder ran for it too (GpuSprite_Active
	 * is set at the start of GScreenClass::Render, before the passes that record).
	 */
	_PreparedForView = world_view && GpuSprite_Active && targets_ok;

	/*
	 * The stats line is for compare frames. With the view on every frame is prepared, so it is
	 * logged once when the view starts, not on every frame.
	 */
	/*
	 * Tiles that could not be drawn leave black cells, so a frame with any is logged, at most
	 * every 120 frames; a clean view logs every 1800 frames.
	 */
	bool const tile_loss = _Stats.SkipSlot != 0 || _Stats.SkipArt != 0 || _Stats.SkipRecord != 0 || _Stats.SkipAtlas != 0;
	bool const periodic = _PreparedForView && (_PrepareSerial - _StatsLoggedSerial) >= (tile_loss ? 120u : 1800u);
	bool const log_stats = compare_frame || (_PreparedForView && _WorldStatsPending) || periodic;
	if (!log_stats) {
		return;
	}
	if (_PreparedForView) {
		_WorldStatsPending = false;
		_StatsLoggedSerial = _PrepareSerial;
	}

	int const light_draws = (_LightCellCount > 0 ? 1 : 0) + (_Stats.AlphaShapes > 0 ? 1 : 0);
	uint32_t const inst_bytes = uint32_t(_TerrainInstances.size() * sizeof(TerrainInstance) + _LightInstances.size() * sizeof(LightInstance));
	DebugString(
		"[GPUTERRAIN_STATS] frame=%d tiles=%u extras=%u terrain_draws=%u light_cells=%u alpha_shapes=%u light_draws=%d inst_kb=%u lut_uploads=%u lut_kb=%u atlas_uploads=%u atlas_kb=%u drawers=%d no_slot=%u no_atlas=%u atlas_reset=%d band_levels=%d band_mismatch=%u extra_z_missing=%u light_fmt=%s colour=%s tc_fallback=%u backfills=%u first_backfill=%d,%d\n",
		view.FrameNumber,
		_Stats.Tiles,
		_Stats.Extras,
		_Stats.TerrainDraws,
		_Stats.LightCells,
		_Stats.AlphaShapes,
		light_draws,
		inst_bytes / 1024u,
		_Stats.LutUploads,
		_Stats.LutBytes / 1024u,
		_Stats.AtlasUploads,
		_Stats.AtlasBytes / 1024u,
		_DrawerSlotsUsed[_ColourMode],
		_Stats.NoSlot,
		_Stats.NoAtlas,
		tile_atlas_was_full ? 1 : 0,
		(_ColourMode == 1) ? _BandSmoothLevels : _BandRemapLevels,
		_Stats.BandMismatch,
		_Stats.ExtraZMissing,
		(_LightFormat == bgfx::TextureFormat::R32F) ? "R32F" : "R16F",
		(_ColourMode == 1) ? "true32" : "parity565",
		_Stats.TrueColourFallback,
		_Stats.Backfills,
		_Stats.FirstBackfillX,
		_Stats.FirstBackfillY);
	if (tile_loss || _Stats.ZeroShade != 0 || _Stats.SlotBorrowed != 0) {
		static char const * const _reasons[] = { "none", "art", "record", "slot", "atlas" };
		DebugString(
			"[GPUTERRAIN_LOSS] frame=%d slot_borrowed=%u skip_slot=%u skip_art=%u skip_record=%u skip_atlas=%u zero_shade=%u first_skip=%s@%d,%d\n",
			view.FrameNumber,
			_Stats.SlotBorrowed,
			_Stats.SkipSlot,
			_Stats.SkipArt,
			_Stats.SkipRecord,
			_Stats.SkipAtlas,
			_Stats.ZeroShade,
			_reasons[_Stats.FirstSkipReason],
			_Stats.FirstSkipX,
			_Stats.FirstSkipY);
	}
	if (_CellLightOn) {
		DebugString("[GPUTERRAIN_CELLLIGHT] frame=%d base_slot=%d mid_row=%d base_tint=%d,%d,%d texels_changed=%u upload_kb=%u (since the last line)\n",
			view.FrameNumber, _CellLightSlot, _CellLightMidRow,
			int(_CellLightBase[0]), int(_CellLightBase[1]), int(_CellLightBase[2]),
			_CellLightChanged, _CellLightUploadKb);
		_CellLightChanged = 0;
		_CellLightUploadKb = 0;
	}
}

bool GpuTerrain_Want_Compare(int frame)
{
	if (!_Available || _CompareState != CompareState::Idle) {
		return false;
	}
	int const interval = GpuCompare_Get_Interval();
	if (interval <= 0) {
		return false;
	}
	return (frame % interval) == 0;
}

/// <summary>
/// Keeps the CPU's tile layer and alpha buffer of a compare frame for GpuTerrain_On_Frame_End.
/// The view comes from the tactical map itself rather than from the last prepared view: the
/// usual caller (Tactical::Render, after Render_Tiles) runs in the background pass, before that
/// frame's GpuTerrain_Prepare_Tactical, when the prepared view is still the previous frame's
/// (or none at all), which used to make this capture return without ever taking a copy.
/// </summary>
void GpuTerrain_Capture_Cpu_Compare(int frame, Surface & cpu_terrain_surface)
{
	if (!_Available || _CompareState != CompareState::Idle || TacticalMap == nullptr || !TacticalRect.Is_Valid()) {
		return;
	}
	int const tact_x = TacticalRect.X;
	int const tact_y = TacticalRect.Y;
	int const w = TacticalRect.Width;
	int const h = TacticalRect.Height;
	int const pixel_x = TacticalMap->TacPixelX;
	int const pixel_y = TacticalMap->TacPixelY;

	_CompareFrame = frame;
	_CompareTactW = w;
	_CompareTactH = h;

	_CpuTerrainRef.resize(size_t(w) * size_t(h));
	_CpuLightRef.resize(size_t(w) * size_t(h));
	_SmudgeMask.assign(size_t(w) * size_t(h), 0);

	if (cpu_terrain_surface.Bytes_Per_Pixel() == 2) {
		void * ptr = nullptr;
		{
			CompositeDirtyKnownLockScope known_lock;
			ptr = cpu_terrain_surface.Lock(Point2D(tact_x, tact_y));
		}
		if (ptr != nullptr) {
			int const stride_bytes = cpu_terrain_surface.Stride();
			uint8_t const * src_bytes = static_cast<uint8_t const *>(ptr);
			for (int y = 0; y < h; ++y) {
				std::memcpy(
					_CpuTerrainRef.data() + size_t(y) * size_t(w),
					src_bytes + size_t(y) * size_t(stride_bytes),
					size_t(w) * sizeof(uint16_t));
			}
			cpu_terrain_surface.Unlock();
		}
	}

	if (AlphaBuffer != nullptr) {
		for (int y = 0; y < h; ++y) {
			uintptr_t offset = AlphaBuffer->Get_Buffer_Offset(Point2D(0, y));
			for (int x = 0; x < w; ++x) {
				unsigned short const val = *reinterpret_cast<unsigned short const *>(offset);
				offset += sizeof(unsigned short);
				offset = AlphaBuffer->Wrap_Overflow(offset);
				_CpuLightRef[size_t(y) * size_t(w) + size_t(x)] = static_cast<uint8_t>(std::clamp(int(val), 0, 255));
			}
		}
	}

	Rect const area(tact_x, tact_y, w, h);
	Coord const lepton = Coord(TacticalMap->Pixel_To_Lepton(Point2D(pixel_x, pixel_y) + area.Top_Left() - TacticalRect.Top_Left()), 0);
	Cell const origin = lepton.As_Cell();
	int const ycount = area.Height / (ISO_TILE_PIXEL_H / 2) + 28;
	int const xcount = area.Width / ISO_TILE_PIXEL_W + 16;
	Cell const base(origin.X - 6, origin.Y - 6);

	for (int iy = 0; iy < ycount; ++iy) {
		Cell const step(iy / 2, (iy + 1) / 2);
		Cell cell = base + step;
		for (int ix = xcount; ix > 0; --ix) {
			if (Map.In_Radar(cell)) {
				CellClass const * cellptr = &Map[cell];
				if (cellptr->Smudge != SMUDGE_NONE) {
					Coord const coord = Coord_Whole(Coord(cell));
					Point2D const abs_pixel = TacticalMap->Coord_To_Pixel_Absolute(coord);
					Point2D pixel = abs_pixel - Point2D(pixel_x, pixel_y);
					pixel.X += ISO_TILE_PIXEL_W / -2;

					int const px = pixel.X;
					int const py = pixel.Y - LEVEL_PIXEL_H_1 * cellptr->Height;
					int const left = std::clamp(px - 4, 0, w);
					int const right = std::clamp(px + 52, 0, w);
					int const top = std::clamp(py - 4, 0, h);
					int const bottom = std::clamp(py + 28, 0, h);

					for (int sy = top; sy < bottom; ++sy) {
						std::memset(_SmudgeMask.data() + size_t(sy) * size_t(w) + size_t(left), 1, size_t(right - left));
					}
				}
			}
			cell += Cell(1, -1);
		}
	}

	_CompareState = CompareState::PendingCapture;
}

void GpuTerrain_End_Recording(void)
{
	/*
	 * Record lifetime (gpusprite.h): the sprites of a prepared frame are emitted now, while every
	 * drawer, remap and shape they point at is still alive, in the colour mode the submit will use.
	 */
	if (Shadow_Pass_Wanted() && _SubmitPending && _CurrentView.TactW > 0 && _CurrentView.TactH > 0) {
		GpuSprite_Set_True_Colour(_ColourMode == 1);
		GpuSprite_Bake(_CurrentView.TactW, _CurrentView.TactH);
	}
	GpuSprite_End_Recording();
}

void GpuTerrain_Submit_Shadow(uint16_t view_light, uint16_t view_world, uint16_t view_objects, uint16_t view_readback)
{
	// One submit per prepared frame. Presents without a new Prepare (menus, held frames) used to
	// resubmit the last compare frame's geometry on every present.
	if (!Shadow_Pass_Wanted() || !_SubmitPending || _CurrentView.TactW <= 0 || _CurrentView.TactH <= 0) {
		return;
	}
	_SubmitPending = false;

	if (!bgfx::isValid(_FbLight) || !bgfx::isValid(_FbWorld)) {
		return;
	}

	float proj[16];
	Build_Ortho_Projection(proj, _CurrentView.TactW, _CurrentView.TactH);

	uint64_t const point_clamp = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

	// 1. Light pass: cleared to 127 (1.0), then one draw for the cells' shroud and fog and one
	// for the alpha shapes.
	bgfx::setViewFrameBuffer(view_light, _FbLight);
	bgfx::setViewRect(view_light, 0, 0, uint16_t(_CurrentView.TactW), uint16_t(_CurrentView.TactH));
	bgfx::setViewClear(view_light, BGFX_CLEAR_COLOR, 0xFF0000FF, 1.0f, 0);
	bgfx::setViewTransform(view_light, nullptr, proj);
	bgfx::setViewMode(view_light, bgfx::ViewMode::Sequential);
	bgfx::touch(view_light);

	uint32_t const light_count = uint32_t(_LightInstances.size());
	if (bgfx::isValid(_LightProgram) && light_count > 0) {
		bgfx::update(_LightInstBuffer, 0, bgfx::copy(_LightInstances.data(), uint32_t(light_count * sizeof(LightInstance))));

		float const bias = (_LightFormat == bgfx::TextureFormat::R32F) ? ALPHA_FLOOR_BIAS : 0.0f;
		uint32_t const alpha_count = light_count - _LightCellCount;

		for (int mode = 0; mode < 2; ++mode) {
			uint32_t const start = (mode == 0) ? 0u : _LightCellCount;
			uint32_t const count = (mode == 0) ? _LightCellCount : alpha_count;
			if (count == 0) {
				continue;
			}
			float const light_params[4] = {
				float(mode),
				1.0f / float(LIGHT_ATLAS_W),
				1.0f / float(LIGHT_ATLAS_H),
				bias
			};
			uint64_t state = BGFX_STATE_WRITE_R;
			if (mode == 1) {
				state |= BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_SRC_ALPHA);
			}
			bgfx::setState(state);
			bgfx::setUniform(_LightParams, light_params);
			bgfx::setVertexBuffer(0, _QuadVb);
			bgfx::setIndexBuffer(_QuadIb);
			bgfx::setInstanceDataBuffer(_LightInstBuffer, start, count);
			bgfx::setTexture(0, _LightAtlasSampler, _LightAtlas, point_clamp);
			bgfx::submit(view_light, _LightProgram);
		}
	}

	// 2. World pass: one draw per run of instances with the same depth mode, in CPU order.
	// With the G-buffer the terrain also writes its normal and material (second attachment,
	// cleared to 0 = no data with the colour); the colour and depth it writes are unchanged.
	bgfx::setViewFrameBuffer(view_world, bgfx::isValid(_FbWorldGeom) ? _FbWorldGeom : _FbWorld);
	bgfx::setViewRect(view_world, 0, 0, uint16_t(_CurrentView.TactW), uint16_t(_CurrentView.TactH));
	// Alpha starts at 0 and the terrain leaves it there: only sprites lit per object mark it
	// (gpusprite.h GpuSprite_Set_Object_Light), for the light pass (gpulight.h). RGB is unchanged.
	bgfx::setViewClear(view_world, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x00000000, 1.0f, 0);
	bgfx::setViewTransform(view_world, nullptr, proj);
	bgfx::setViewMode(view_world, bgfx::ViewMode::Sequential);
	bgfx::touch(view_world);

	uint32_t const terrain_count = uint32_t(_TerrainInstances.size());
	if (bgfx::isValid(_TerrainProgram) && terrain_count > 0) {
		bgfx::update(_TerrainInstBuffer, 0, bgfx::copy(_TerrainInstances.data(), uint32_t(terrain_count * sizeof(TerrainInstance))));

		bgfx::Caps const * caps = bgfx::getCaps();
		// w = colour mode: 0 parity (565 table, integer band), 1 true colour (BGRA8 table, float band).
		bool const true_colour = (_ColourMode == 1) && bgfx::isValid(_PaletteLutTcTex) && bgfx::isValid(_BandSmoothTex);
		float const terrain_params[4] = {
			1.0f / float(_CurrentView.TactW),
			1.0f / float(_CurrentView.TactH),
			caps->originBottomLeft ? 1.0f : 0.0f,
			true_colour ? 1.0f : 0.0f
		};
		float const lut_params[4] = {
			1.0f / float(PALETTE_LUT_W),
			1.0f / float(PALETTE_LUT_H),
			1.0f / float(TILE_ATLAS_W),
			1.0f / float(TILE_ATLAS_H)
		};

		// Straight map edge (shroudfx.cpp): all zero (off) unless the world view is drawing and this is not a compare frame.
		float edge_params[8] = {};
		if (!_PreparedCompareFrame) {
			ShroudFX_Map_Clip_Params(edge_params);
		}
		edge_params[5] = float(Viewdiag_Edge_Debug());

		// Layered water (gputerrain.h GpuWaterLook; layout in fs_gputerrain.sc): [0].w = 0 leaves
		// every tile as before.
		float water_params[64];
		Water_Fill_Params(water_params);
		float sea_params[40];
		Sea_Fill_Params(sea_params);
		bool const field_ok = _WaterOn && bgfx::isValid(_WaterFieldTex);
		bool const flow_ok = field_ok && bgfx::isValid(_WaterFlowTex);
		// Real time wrapped at whole cycles, so GameSpeed never changes the current and the wrap does not pop.
		double const flow_period = double(GpuWaterLook::FLOW_CYCLE) * 256.0;
		float const flow_params[12] = {
			GpuWaterLook::FLOW_TURBULENCE, GpuWaterLook::FLOW_FOAM, GpuWaterLook::FLOW_STREAK_SCALE,
			float(std::fmod(RenderInterp::Wall_Seconds() * 15.0, flow_period)),
			GpuWaterLook::NEAR_AMP, GpuWaterLook::NEAR_AMP_CELLS, GpuWaterLook::FALL_CHOP, GpuWaterLook::FALL_RIPPLE_SLOPE,
			GpuWaterLook::FALL_RIPPLE_WAVE, GpuWaterLook::FALL_CHURN_CELLS, GpuWaterLook::SHORE_ART_LO, GpuWaterLook::SHORE_ART_HI
		};

		/*
		 * Wet pavement (gputerrain.h GpuSurfaceLook PAVE_*): [0].x = 0 leaves every tile as before.
		 *   [0] wetness, falling rain, clock (game frames), world alpha mark
		 *   [1] darken, saturate, sky sheen, sheen kept between puddles
		 *   [2] puddle wave number, rain sheen, unused, paved code
		 * The view offset (TacPixel) is u_water[0].yz, which is always set.
		 */
		float const pave_params[12] = {
			_PaveWet, _PaveRain, _WaterClock, GpuSurfaceLook::PAVE_MARK,
			GpuSurfaceLook::PAVE_DARKEN, GpuSurfaceLook::PAVE_SATURATE, GpuSurfaceLook::PAVE_SHEEN, GpuSurfaceLook::PAVE_FILM_MIN,
			GpuSurfaceLook::PAVE_PUDDLE_SCALE, GpuSurfaceLook::PAVE_RAIN_SHEEN, 0.0f, GpuSurfaceLook::PAVE_CODE
		};

		// Ground shading (gputerrain.h GpuGroundLook; layout in fs_gputerrain.sc u_ground).
		bool const tib_ok = _GroundOn && bgfx::isValid(_TibFieldTex);
		float ground_params[56];
		float ground_class_a[64];
		float ground_class_b[64];
		Ground_Fill_Params(ground_params, ground_class_a, ground_class_b, tib_ok, field_ok && _GroundOn);
		using GL = GpuGroundLook;
		float grass_params[16];
		Grass_Fill_Params(grass_params);
		float gvar_params[24];
		float gvar_a[64];
		float gvar_b[64];
		float gvar_c[64];
		Gvar_Fill_Params(gvar_params, gvar_a, gvar_b, gvar_c, _GvarOn && bgfx::isValid(_GvarDetailTex));
		float const ice_params[12] = {
			GL::ICE_SHEEN, GL::ICE_SHEEN_SCALE, GL::ICE_SHEEN_SPEED, GL::ICE_SHEEN_STORM,
			GL::ICE_TINT, GL::ICE_TINT_SCALE, GL::ICE_RIPPLE, GL::ICE_RIPPLE_SCALE,
			GL::ICE_GLINT, GL::ICE_CRAQUELURE, GL::ICE_CRACK_TINT, GL::ICE_CRACK_RIPPLE
		};

		/*
		 * Material (gpumaterial.h GpuMaterialLook; docs/gpu_material_maps.md 3 and 5a):
		 *   [0] G-buffer normal on, relief tilt per unit of relative luminance slope, level height
		 *       per cell width, ambient darkening on
		 *   [1] darkening most, darkening full at, unused, unused
		 * u_ramp[21]: corner heights (levels) of each ramp type, map corners (0,0) (1,0) (1,1) (0,1).
		 */
		namespace ML = GpuMaterialLook;
		bool const ao_ok = _GroundOn && _AoReady && bgfx::isValid(_AoFieldTex);
		float const mat_ground[8] = {
			bgfx::isValid(_FbWorldGeom) ? 1.0f : 0.0f, ML::GROUND_RELIEF * Dev_Look(DEVLOOK_RELIEF), ML::LEVEL_PER_CELL, ao_ok ? 1.0f : 0.0f,
			ML::AO_MAX, ML::AO_HI, 0.0f, 0.0f
		};
		/*
		 * Cell light field (Cell_Light_Begin): x on, y the base table's row with a level scale of
		 * one, z 1 / field size. Off: each tile is drawn through its own drawer's table, as before.
		 */
		bool const cell_light_ok = _CellLightOn && true_colour && bgfx::isValid(_CellLightTex) && bgfx::isValid(_CellHeightTex);
		float const cell_light_params[4] = {
			cell_light_ok ? 1.0f : 0.0f, float(_CellLightMidRow), 1.0f / float(FIELD_N), float(_LatDebug)
		};
		// Blended ground (fs_gputerrain.sc u_latBlend). Needs the cell light field (one colour table for every tile).
		bool const lat_ok = _LatDraw && cell_light_ok && bgfx::isValid(_LatFieldTex);
		float lat_params[24] = {
			lat_ok ? 1.0f : 0.0f, GL::BLEND_BAND, GL::BLEND_WAVES, GL::BLEND_OCTAVE_STEP,
			GL::BLEND_SHIFT_BROAD, GL::BLEND_SHIFT_MID, GL::BLEND_NOISE, GL::BLEND_NOISE_WAVE,
			GL::BLEND_SOLID, GL::BLEND_NOISE_EDGE, GL::BLEND_TINT_MID, 1.0f,
			GL::BLEND_FRINGE, GL::BLEND_FRINGE_SWING, GL::BLEND_FRINGE_WAVE, GL::BLEND_ROUGH_TINT,
			LatBlend::DETAIL[LatBlend::SAND], LatBlend::DETAIL[LatBlend::ROUGH], LatBlend::DETAIL[LatBlend::GREEN], LatBlend::DETAIL[LatBlend::CRYSTAL],
			LatBlend::DETAIL[LatBlend::MOLD], LatBlend::DETAIL_NEAR, LatBlend::DETAIL_FAR, 0.0f
		};
		for (int i = 0; i < _LatTuneCount; ++i) {
			lat_params[1 + i] = _LatTune[i];
		}
		// Painted families (the snow theatre): the cells of groups 2 and 4 keep their art, and no family keeps a share of its painted outline.
		if (Lat_Painted(_TibSnow) != 0u) {
			std::fill(lat_params + 16, lat_params + 21, 0.0f);
			lat_params[23] = 1.0f;
		}
		// u_latTone [7]: the drift of clear, sand and rough ground (times the bench's drift factor).
		float lat_tone[4 * 8];
		std::copy(std::begin(_LatTone), std::end(_LatTone), lat_tone);
		lat_tone[7 * 4 + 0] = _LatDrift[LatBlend::CLEAR] * lat_params[11];
		lat_tone[7 * 4 + 1] = _LatDrift[LatBlend::SAND] * lat_params[11];
		lat_tone[7 * 4 + 2] = _LatDrift[LatBlend::ROUGH] * lat_params[11];
		lat_tone[7 * 4 + 3] = 0.0f;
		for (int g = LatBlend::CLEAR; g < LatBlend::GROUP_COUNT; ++g) {
			lat_tone[g * 4 + 3] = lat_params[1];
		}
		// Sun shadow on the ground: needs the light pass's occluder map (ground heights in its B channel) and a true colour frame.
		uint16_t sun_occ_idx = bgfx::kInvalidHandle;
		bool const sun_ok = _SunShadowState.On && true_colour && GpuLight_Get_Occluder_Texture(&sun_occ_idx);
		float sun_params[12];
		SunShadow::State sun_state = _SunShadowState;
		sun_state.On = sun_ok;
		SunShadow::Pack_Uniforms(sun_state, sun_params);
		float ramp_params[21 * 4];
		for (int r = 0; r < 21; ++r) {
			for (int c = 0; c < 4; ++c) {
				ramp_params[r * 4 + c] = ML::RAMP_CORNERS[r][c];
			}
		}

		for (TerrainRun const & run : _TerrainRuns) {
			uint64_t state = BGFX_STATE_WRITE_RGB;
			if (_WaterOn || _PaveWet > 0.0f) {
				state |= BGFX_STATE_WRITE_A;	// Water and wet pavement mark the world alpha for the light pass (0 elsewhere, as cleared).
			}
			if (bgfx::isValid(_FbWorldGeom)) {
				// The write mask is shared by both attachments; the G-buffer's alpha holds the material.
				// The colour target's alpha then receives the shader's out_a, which is 0 (the clear
				// value) on every pixel unless the water or wet pavement marks it, as before.
				state |= BGFX_STATE_WRITE_A;
			}
			if (run.UseZ) {
				state |= BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL;
			}
			bgfx::setState(state);
			bgfx::setUniform(_TerrainParams, terrain_params);
			bgfx::setUniform(_LutParams, lut_params);
			bgfx::setUniform(_EdgeBoxParams, edge_params);
			bgfx::setUniform(_EdgeFadeParams, edge_params + 4);
			bgfx::setUniform(_WaterParams, water_params, 16);
			bgfx::setUniform(_PaveParams, pave_params, 3);
			bgfx::setUniform(_GroundParams, ground_params, 14);
			bgfx::setUniform(_GroundClassA, ground_class_a, 16);
			bgfx::setUniform(_GroundClassB, ground_class_b, 16);
			bgfx::setUniform(_IceParams, ice_params, 3);
			bgfx::setUniform(_GrassParams, grass_params, 4);
			bgfx::setUniform(_GvarParams, gvar_params, 6);
			bgfx::setUniform(_GvarClassA, gvar_a, 16);
			bgfx::setUniform(_GvarClassB, gvar_b, 16);
			bgfx::setUniform(_GvarClassC, gvar_c, 16);
			bgfx::setTexture(11, _GvarDetailSampler, bgfx::isValid(_GvarDetailTex) ? _GvarDetailTex : _TileAtlas,
				bgfx::isValid(_GvarDetailTex) ? BGFX_SAMPLER_NONE : point_clamp);
			bgfx::setVertexBuffer(0, _QuadVb);
			bgfx::setIndexBuffer(_QuadIb);
			bgfx::setInstanceDataBuffer(_TerrainInstBuffer, run.Start, run.Count);
			bgfx::setTexture(0, _TileAtlasSampler, _TileAtlas, point_clamp);
			bgfx::setTexture(1, _LightRtSampler, _RtLight, point_clamp);
			bgfx::setTexture(2, _BandRemapSampler, true_colour ? _BandSmoothTex : _BandRemapTex, point_clamp);
			bgfx::setTexture(3, _PaletteLutSampler, true_colour ? _PaletteLutTcTex : _PaletteLutTex, point_clamp);
			if (field_ok) {
				bgfx::setTexture(4, _WaterFieldSampler, _WaterFieldTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			} else {
				bgfx::setTexture(4, _WaterFieldSampler, _TileAtlas, point_clamp);	// Bound but unread (field off).
			}
			bgfx::setUniform(_WaterFlowParams, flow_params, 3);
			bgfx::setUniform(_SeaParams, sea_params, 10);
			bgfx::setTexture(7, _WaterFlowSampler, flow_ok ? _WaterFlowTex : _TileAtlas,
				flow_ok ? (BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP) : point_clamp);
			if (tib_ok) {
				bgfx::setTexture(5, _TibFieldSampler, _TibFieldTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			} else {
				bgfx::setTexture(5, _TibFieldSampler, _TileAtlas, point_clamp);	// Bound but unread (field off).
			}
			bgfx::setUniform(_MatGroundParams, mat_ground, 2);
			bgfx::setUniform(_RampParams, ramp_params, 21);
			if (ao_ok) {
				bgfx::setTexture(6, _AoFieldSampler, _AoFieldTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			} else {
				bgfx::setTexture(6, _AoFieldSampler, _TileAtlas, point_clamp);	// Bound but unread (darkening off).
			}
			bgfx::setUniform(_CellLightParams, cell_light_params);
			bgfx::setTexture(8, _CellLightSampler, cell_light_ok ? _CellLightTex : _TileAtlas, point_clamp);
			bgfx::setTexture(9, _CellHeightSampler, cell_light_ok ? _CellHeightTex : _TileAtlas, point_clamp);
			bgfx::setUniform(_LatParams, lat_params, 6);
			bgfx::setUniform(_LatFringeParams, _LatFringe, 10);
			bgfx::setUniform(_SunShadowParams, sun_params, 3);
			if (sun_ok) {
				bgfx::TextureHandle const sun_tex = { sun_occ_idx };
				bgfx::setTexture(12, _SunOccSampler, sun_tex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			} else {
				bgfx::setTexture(12, _SunOccSampler, _TileAtlas, point_clamp);	// Bound but unread (sun shadow off).
			}
			bgfx::setTexture(10, _LatFieldSampler, lat_ok ? _LatFieldTex : _TileAtlas, point_clamp);
			bgfx::setTexture(13, _LatMaskSampler, lat_ok ? _LatMaskTex : _TileAtlas, point_clamp);
			bgfx::setTexture(14, _LatWideSampler, lat_ok ? _LatWideTex : _TileAtlas, lat_ok ? (BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP) : point_clamp);
			bgfx::setTexture(15, _LatNoiseSampler, lat_ok ? _LatNoiseTex : _TileAtlas, lat_ok ? BGFX_SAMPLER_NONE : point_clamp);
			bgfx::setUniform(_LatPlainParams, _LatPlain, 16);
			bgfx::setUniform(_LatToneParams, lat_tone, 8);
			bgfx::submit(view_world, _TerrainProgram);
		}
	}

	// 3. Sprites recorded from the CPU's Draw_Shape calls, over the terrain, in their own view,
	// in the same colour mode as the terrain of this frame.
	GpuSprite_Set_True_Colour(_ColourMode == 1);
	GpuSprite_Submit(view_objects, view_readback, _FbWorld.idx, _RtWorldColor.idx, _RtLight.idx, _BandRemapTex.idx, _CurrentView.TactW, _CurrentView.TactH, proj);

	// With the world view on, this frame is what the presenter shows (bgfxbackend.cpp).
	_WorldReady = _PreparedForView && GpuTerrain_World_View_Active();
	_PreparedForView = false;

	// 4. Staging and readback. The terrain copy is taken at the start of the object view, before
	// any sprite is drawn, so the terrain compare still sees terrain only.
	if (_CompareState == CompareState::PendingCapture) {
		bgfx::Caps const * caps = bgfx::getCaps();
		bool const same_view = (_CompareTactW == _CurrentView.TactW && _CompareTactH == _CurrentView.TactH);
		if (same_view &&
			(caps->supported & BGFX_CAPS_TEXTURE_BLIT) != 0 &&
			(caps->supported & BGFX_CAPS_TEXTURE_READ_BACK) != 0 &&
			Ensure_Staging_Textures(_CurrentView.TactW, _CurrentView.TactH)) {
			bgfx::blit(view_objects, _CompareWorldStaging, 0, 0, _RtWorldColor, 0, 0, uint16_t(_CurrentView.TactW), uint16_t(_CurrentView.TactH));
			bgfx::blit(view_objects, _CompareLightStaging, 0, 0, _RtLight, 0, 0, uint16_t(_CurrentView.TactW), uint16_t(_CurrentView.TactH));

			_GpuWorldReadback.resize(size_t(_CurrentView.TactW) * size_t(_CurrentView.TactH) * 4u);
			size_t const light_bpp = (_LightFormat == bgfx::TextureFormat::R16F) ? 2u : 4u;
			_GpuLightReadback.resize(size_t(_CurrentView.TactW) * size_t(_CurrentView.TactH) * light_bpp);

			_ReadbackReadyFrame = bgfx::readTexture(_CompareWorldStaging, _GpuWorldReadback.data());
			bgfx::readTexture(_CompareLightStaging, _GpuLightReadback.data());
			_CompareState = CompareState::Reading;
		} else {
			_CompareState = CompareState::Idle;
		}
	}
}

void GpuTerrain_On_Frame_End(uint32_t completed_frame)
{
	GpuSprite_On_Frame_End(completed_frame);

	if (!_Available || _CompareState != CompareState::Reading) {
		return;
	}
	if (int32_t(completed_frame - _ReadbackReadyFrame) < 0) {
		return;
	}

	_CompareState = CompareState::Idle;
	int const w = _CompareTactW;
	int const h = _CompareTactH;
	if (w <= 0 || h <= 0) {
		return;
	}

	bool const flip_y = bgfx::getCaps()->originBottomLeft;
	bool const is_r16f = (_LightFormat == bgfx::TextureFormat::R16F);

	uint64_t terrain_total = 0;
	uint64_t terrain_exact = 0;
	uint64_t terrain_1lsb = 0;
	int max_565_err = 0;

	for (int y = 0; y < h; ++y) {
		int const gy = flip_y ? (h - 1 - y) : y;
		uint8_t const * gpu_row = _GpuWorldReadback.data() + size_t(gy) * size_t(w) * 4u;
		uint16_t const * cpu_row = _CpuTerrainRef.data() + size_t(y) * size_t(w);
		uint8_t const * smudge_row = _SmudgeMask.data() + size_t(y) * size_t(w);

		for (int x = 0; x < w; ++x) {
			if (smudge_row[x] != 0) {
				continue;
			}
			uint32_t const bgra8 = *reinterpret_cast<uint32_t const *>(gpu_row + size_t(x) * 4u);
			uint16_t const gpu565 = GpuTerrain_Bgra8_To_Rgb565(bgra8);
			uint16_t const cpu565 = cpu_row[x];

			int const r_gpu = (gpu565 >> 11) & 0x1F;
			int const g_gpu = (gpu565 >> 5) & 0x3F;
			int const b_gpu = gpu565 & 0x1F;

			int const r_cpu = (cpu565 >> 11) & 0x1F;
			int const g_cpu = (cpu565 >> 5) & 0x3F;
			int const b_cpu = cpu565 & 0x1F;

			int const dr = std::abs(r_gpu - r_cpu);
			int const dg = std::abs(g_gpu - g_cpu);
			int const db = std::abs(b_gpu - b_cpu);
			int const max_ch = std::max(dr, std::max(dg, db));

			if (gpu565 == cpu565) {
				++terrain_exact;
			}
			if (dr <= 1 && dg <= 1 && db <= 1) {
				++terrain_1lsb;
			}
			max_565_err = std::max(max_565_err, max_ch);
			++terrain_total;
		}
	}

	uint64_t light_total = 0;
	uint64_t light_exact = 0;
	uint64_t light_diff1 = 0;
	int max_light_diff = 0;

	for (int y = 0; y < h; ++y) {
		int const gy = flip_y ? (h - 1 - y) : y;
		size_t const light_stride = size_t(w) * (is_r16f ? 2u : 4u);
		uint8_t const * gpu_light_row = _GpuLightReadback.data() + size_t(gy) * light_stride;
		uint8_t const * cpu_light_row = _CpuLightRef.data() + size_t(y) * size_t(w);

		for (int x = 0; x < w; ++x) {
			float flt_val = 0.0f;
			if (is_r16f) {
				uint16_t const h16 = *reinterpret_cast<uint16_t const *>(gpu_light_row + size_t(x) * 2u);
				flt_val = Half_To_Float(h16);
			} else {
				flt_val = *reinterpret_cast<float const *>(gpu_light_row + size_t(x) * 4u);
			}
			int const gpu_light = GpuTerrain_Quantize_Light(flt_val);
			int const cpu_light = int(cpu_light_row[x]);

			int const diff = std::abs(gpu_light - cpu_light);
			if (diff == 0) {
				++light_exact;
			}
			if (diff <= 1) {
				++light_diff1;
			}
			max_light_diff = std::max(max_light_diff, diff);
			++light_total;
		}
	}

	double const terrain_exact_pct = (terrain_total > 0) ? (100.0 * double(terrain_exact) / double(terrain_total)) : 0.0;
	double const terrain_1lsb_pct = (terrain_total > 0) ? (100.0 * double(terrain_1lsb) / double(terrain_total)) : 0.0;
	double const light_exact_pct = (light_total > 0) ? (100.0 * double(light_exact) / double(light_total)) : 0.0;
	double const light_diff1_pct = (light_total > 0) ? (100.0 * double(light_diff1) / double(light_total)) : 0.0;

	DebugString(
		"[GPUTERRAIN_COMPARE] frame=%d terrain: exact=%.2f%% 1lsb=%.2f%% max_err=%d (px=%llu) | light: exact=%.2f%% diff1=%.2f%% max_err=%d (px=%llu)\n",
		_CompareFrame,
		terrain_exact_pct,
		terrain_1lsb_pct,
		max_565_err,
		static_cast<unsigned long long>(terrain_total),
		light_exact_pct,
		light_diff1_pct,
		max_light_diff,
		static_cast<unsigned long long>(light_total));
}

#else // !OPENTS_GPU_TERRAIN

bool GpuTerrain_Init(void)
{
	return false;
}

void GpuTerrain_Shutdown(void)
{
}

void GpuTerrain_Set_Debug_View(int)
{
}

void GpuTerrain_Set_Blend_Tuning(float const *, int)
{
}

bool GpuTerrain_Is_Available(void)
{
	return false;
}

void GpuTerrain_Invalidate_Drawers(void)
{
}

void GpuTerrain_Invalidate_Theater(void)
{
}

void GpuTerrain_Prepare_Tactical(GpuTerrainView const &)
{
}

void GpuTerrain_Set_Sun_Shadow(SunShadow::State const &)
{
}

bool GpuTerrain_Want_Compare(int)
{
	return false;
}

void GpuTerrain_Capture_Cpu_Compare(int, Surface &)
{
}

void GpuTerrain_Submit_Shadow(uint16_t, uint16_t, uint16_t, uint16_t)
{
}

void GpuTerrain_End_Recording(void)
{
}

void GpuTerrain_On_Frame_End(uint32_t)
{
}

bool GpuTerrain_World_View_Active(void)
{
	return false;
}

bool GpuTerrain_Get_World_Texture(uint16_t *, int *, int *)
{
	return false;
}

bool GpuTerrain_Get_World_Depth(uint16_t *)
{
	return false;
}

bool GpuTerrain_Get_World_Geom(uint16_t *)
{
	return false;
}

bool GpuTerrain_Get_Material_Fb(uint16_t *)
{
	return false;
}

void GpuTerrain_Water_Params(float * out64)
{
	for (int i = 0; i < 64; ++i) {
		out64[i] = 0.0f;
	}
}

void GpuTerrain_Sea_Params(float * out16)
{
	for (int i = 0; i < 16; ++i) {
		out16[i] = 0.0f;
	}
}

bool GpuTerrain_Get_Water_Body(uint16_t *)
{
	return false;
}


bool GpuTerrain_Get_Water_Field(uint16_t *)
{
	return false;
}

void GpuTerrain_Submit_Water_Fx(int, uint16_t, int, int, GpuPostRect const *, int)
{
}

bool GpuTerrain_Ground_Depth(int, int, int, int, int *)
{
	return false;
}

int GpuTerrain_Ground_Class_At(int, int)
{
	return 0;
}

bool GpuTerrain_True_Colour_Frame(void)
{
	return false;
}

bool GpuTerrain_Build_True_Colour_Table(ConvertClass const *, int, uint32_t *)
{
	return false;
}

uint64_t GpuTerrain_True_Colour_Inputs_Hash(ConvertClass const *)
{
	return 0;
}

int GpuTerrain_Build_Smooth_Band(int, float *)
{
	return 0;
}

#endif // OPENTS_GPU_TERRAIN
