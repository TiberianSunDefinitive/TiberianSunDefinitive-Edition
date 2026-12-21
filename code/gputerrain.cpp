// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

#include "gputerrain.h"
#include "cliffcollapse.h"
#include "contactfield.h"
#include "frameprof.h"
#include "gpugrass.h"
#include "zoomdetail.h"
#include "renderjobs.h"
#include "renderprep.h"

#if OPENTS_GPU_TERRAIN

#include "_convert.h"
#include "_mixfile.h"
#include "_rules.h"

#include "_tactica.h"
#include "abuffer.h"
#include "accessoptions.h"
#include "alphalighting.h"
#include "alphashp.h"
#include "atmosphere.h"
#include "cell.h"
#include "compositedirty.h"
#include "dbgprint.h"
#include "transientbuf.h"
#include "devoptions.h"
#include "dsurface.h"
#include "fallmist.h"
#include "gpucompare.h"
#include "groundvar.h"
#include "gpulight.h"
#include "gpumaterial.h"
#include "gpupost.h"
#include "gpurectclamp.h"
#include "gpusprite.h"
#include "inline.h"
#include "isotype.h"
#include "isotype.hh"
#include "latblend.h"
#include "screenblocks.h"
#include "latgensets.h"
#include "light.h"
#include "lightcalc.h"
#include "ramp.hh"
#include "globals.h"
#include "smudtype.h"
#include "lightcon.h"
#include "livespan.h"
#include "map.h"
#include "mixfile.h"
#include "goptions.h"
#include "ion.h"
#include "observerzoom.h"
#include "narrowhigh.h"
#include "overtype.h"
#include "palette.h"
#include "rainpool.h"
#include "renderinterp.h"
#include "scenario.h"
#include "seastate.h"
#include "waterbody.h"
#include "watershore.h"
#include "waterdepthfield.h"
#include "session.h"
#include "shapeset.h"
#include "shroudart.h"
#include "shroudfx.h"
#include "spawner.h"
#include "surface.h"
#include "tactical.h"
#include "terrain.h"
#include "viewdiag.h"
#include "tunnelroofgpu.h"
#include "watermask.h"
#include "zbuffer.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <array>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#pragma warning(push, 0)
#include "../thirdparty/bgfx.cmake/bimg/3rdparty/stb/stb_image.h"
#pragma warning(pop)

extern PaletteClass IsoTilePalette;

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
#include <dxbc/vs_gputerrain.sc.bin.h>
#include <dxbc/fs_gputerrain.sc.bin.h>
#include <dxil/vs_gputerrain.sc.bin.h>
#include <dxil/fs_gputerrain.sc.bin.h>
#include <spirv/vs_gputerrain.sc.bin.h>
#include <spirv/fs_gputerrain.sc.bin.h>

#if __has_include(<dxbc/fs_gputerrain_land.sc.bin.h>)
#include <dxbc/fs_gputerrain_land.sc.bin.h>
#include <dxil/fs_gputerrain_land.sc.bin.h>
#include <spirv/fs_gputerrain_land.sc.bin.h>
#define OPENTS_GPU_TERRAIN_LAND_SHADER 1
#else
#define OPENTS_GPU_TERRAIN_LAND_SHADER 0
#endif

#if __has_include(<dxbc/fs_gputerrain_snow.sc.bin.h>)
#include <dxbc/fs_gputerrain_snow.sc.bin.h>
#include <dxil/fs_gputerrain_snow.sc.bin.h>
#include <spirv/fs_gputerrain_snow.sc.bin.h>
#define OPENTS_GPU_TERRAIN_SNOW_SHADER 1
#else
#define OPENTS_GPU_TERRAIN_SNOW_SHADER 0
#endif

#if __has_include(<dxbc/fs_gputerrain_snow_land.sc.bin.h>)
#include <dxbc/fs_gputerrain_snow_land.sc.bin.h>
#include <dxil/fs_gputerrain_snow_land.sc.bin.h>
#include <spirv/fs_gputerrain_snow_land.sc.bin.h>
#define OPENTS_GPU_TERRAIN_SNOW_LAND_SHADER 1
#else
#define OPENTS_GPU_TERRAIN_SNOW_LAND_SHADER 0
#endif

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

// Water effects over the shown world (puddles, mist, waterfall mist): vs_glow + fs_waterfx.
#if __has_include(<dxbc/fs_waterfx.sc.bin.h>)
#include <dxbc/vs_glow.sc.bin.h>
#include <dxbc/fs_waterfx.sc.bin.h>
#include <dxil/vs_glow.sc.bin.h>
#include <dxil/fs_waterfx.sc.bin.h>
#include <spirv/vs_glow.sc.bin.h>
#include <spirv/fs_waterfx.sc.bin.h>
#define OPENTS_GPU_WATERFX_SHADERS 1
#if __has_include(<dxbc/fs_waterfx_mist.sc.bin.h>)
#include <dxbc/fs_waterfx_mist.sc.bin.h>
#include <dxil/fs_waterfx_mist.sc.bin.h>
#include <spirv/fs_waterfx_mist.sc.bin.h>
#define OPENTS_GPU_WATERFX_MIST_SHADER 1
#else
#define OPENTS_GPU_WATERFX_MIST_SHADER 0
#endif
#if __has_include(<dxbc/fs_waterfx_basic.sc.bin.h>)
#include <dxbc/fs_waterfx_basic.sc.bin.h>
#include <dxil/fs_waterfx_basic.sc.bin.h>
#include <spirv/fs_waterfx_basic.sc.bin.h>
#define OPENTS_GPU_WATERFX_BASIC_SHADER 1
#else
#define OPENTS_GPU_WATERFX_BASIC_SHADER 0
#endif
#if __has_include(<dxbc/fs_waterfx_rock.sc.bin.h>)
#include <dxbc/fs_waterfx_rock.sc.bin.h>
#include <dxil/fs_waterfx_rock.sc.bin.h>
#include <spirv/fs_waterfx_rock.sc.bin.h>
#define OPENTS_GPU_WATERFX_ROCK_SHADER 1
#else
#define OPENTS_GPU_WATERFX_ROCK_SHADER 0
#endif
#else
#define OPENTS_GPU_WATERFX_SHADERS 0
#define OPENTS_GPU_WATERFX_MIST_SHADER 0
#define OPENTS_GPU_WATERFX_BASIC_SHADER 0
#define OPENTS_GPU_WATERFX_ROCK_SHADER 0
#endif
#else
#define OPENTS_GPU_TERRAIN_LAND_SHADER 0
#define OPENTS_GPU_TERRAIN_SNOW_SHADER 0
#define OPENTS_GPU_TERRAIN_SNOW_LAND_SHADER 0
#define OPENTS_GPU_LIGHT_SHADERS 0
#define OPENTS_GPU_WATERFX_SHADERS 0
#define OPENTS_GPU_WATERFX_MIST_SHADER 0
#define OPENTS_GPU_WATERFX_BASIC_SHADER 0
#define OPENTS_GPU_WATERFX_ROCK_SHADER 0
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
static float const TERRAIN_FLAG_ROCK_FACE = 1024.0f;	// Flat-Z rocky cliff-face diamond (CLIFF23..40, WCLIFF03/04/19/20/23/28): mirrored below water as a cliff face; packed on inst.Shade (i_data2.y) to leave i_data2.z free for cliff-ghost bits.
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
	bool Water = false;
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
	uint8_t ShorePre = 0;			// 0 none, 1 temperate shore precompute, 2 waterfall shore precompute.
	uint64_t HolePalMask[4] = {};	// Palette indices appearing at shore_hole height in extra art.
	uint64_t ExtraPalMask[4] = {};	// Palette indices within water/hole height in extra art.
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
	uint64_t WaterMask[4] = {};		// Palette indices whose unlit row passes Art_Water > 0.5.
	bool WaterMaskValid = false;
	bool WaterMaskSnow = false;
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

/*
 * A row band of the visible cell walk on a worker thread (Terrain_Walk_Rows). The band keeps what the
 * walk would have put into the frame's lists; the game thread joins the bands in row order
 * (Terrain_Commit_Band). A cell that needs anything shared changed (a drawer, an atlas place, a tile
 * answer not yet kept, a skip note, a cliff backfill) is left for the game thread, which walks it
 * in its place in that order.
 */
struct alignas(64) TerrainBand
{
	struct Later
	{
		uint32_t At;	// The instance of the band before which the cell belongs.
		int Row;
		int Ix;
	};

	std::vector<TerrainInstance> Instances;
	std::vector<uint8_t> UseZ;
	std::vector<Later> Deferred;
	PassStats Stats;			// Tiles, Extras and ZeroShade only.
	int PuddleCells = 0;
	bool WaterUpload = false;
	bool WaterTiles = false;
	int PuddleBox[4] = { INT_MAX, INT_MAX, INT_MIN, INT_MIN };
	int LatBox[4] = { INT_MAX, INT_MAX, INT_MIN, INT_MIN };
	// Reflections and rain pools (screenblocks.h): the band's count and box of reflecting cells, and the rectangles it
	// would mark in the frame's block grids, marked by the game thread in band order (Terrain_Commit_Band).
	struct BlockMark
	{
		int X0, Y0, X1, Y1;
	};
	int ReflectCells = 0;
	int ReflectBox[4] = { INT_MAX, INT_MAX, INT_MIN, INT_MIN };
	std::vector<BlockMark> ReflectMarks;
	std::vector<BlockMark> PuddleMarks;
	int RockCells = 0;
	std::vector<BlockMark> RockMarks;
	bool HasBridges = false;
	bool HasWaterHoles = false;
	int SmudgeDelta = 0;
	int CellLightBox[4] = { 0, 0, -1, -1 };
	uint32_t CellLightChanged = 0;
	LightConvertClass const * LastDrawer = nullptr;
	uint16_t LastTint[3] = { 0, 0, 0 };
	bool Bailed = false;		// The cell being walked is left for the game thread.
	// The band as it stood when the cell being walked began.
	uint32_t MarkInstances = 0;
	uint32_t MarkTiles = 0;
	uint32_t MarkExtras = 0;
	uint32_t MarkZeroShade = 0;
	int MarkPuddleCells = 0;
	int MarkReflectCells = 0;
	uint32_t MarkReflectMarks = 0;
	uint32_t MarkPuddleMarks = 0;
	int MarkRockCells = 0;
	uint32_t MarkRockMarks = 0;
	bool MarkWaterTiles = false;
	bool MarkHasBridges = false;
	bool MarkHasWaterHoles = false;

	void Reset(void)
	{
		Instances.clear();
		UseZ.clear();
		Deferred.clear();
		Stats = PassStats();
		PuddleCells = 0;
		WaterUpload = false;
		WaterTiles = false;
		HasBridges = false;
		HasWaterHoles = false;
		SmudgeDelta = 0;
		PuddleBox[0] = PuddleBox[1] = LatBox[0] = LatBox[1] = INT_MAX;
		PuddleBox[2] = PuddleBox[3] = LatBox[2] = LatBox[3] = INT_MIN;
		ReflectCells = 0;
		ReflectBox[0] = ReflectBox[1] = INT_MAX;
		ReflectBox[2] = ReflectBox[3] = INT_MIN;
		ReflectMarks.clear();
		PuddleMarks.clear();
		RockCells = 0;
		RockMarks.clear();
		CellLightBox[0] = CellLightBox[1] = 0;
		CellLightBox[2] = CellLightBox[3] = -1;
		CellLightChanged = 0;
		LastDrawer = nullptr;
		Bailed = false;
	}

	void Begin_Cell(void)
	{
		Bailed = false;
		MarkInstances = uint32_t(Instances.size());
		MarkTiles = Stats.Tiles;
		MarkExtras = Stats.Extras;
		MarkZeroShade = Stats.ZeroShade;
		MarkPuddleCells = PuddleCells;
		MarkReflectCells = ReflectCells;
		MarkReflectMarks = uint32_t(ReflectMarks.size());
		MarkPuddleMarks = uint32_t(PuddleMarks.size());
		MarkRockCells = RockCells;
		MarkRockMarks = uint32_t(RockMarks.size());
		MarkWaterTiles = WaterTiles;
		MarkHasBridges = HasBridges;
		MarkHasWaterHoles = HasWaterHoles;
	}

	// Takes back what the cell put into the band and leaves the cell for the game thread. Field texels the
	// cell wrote stay (the game thread writes the same values again), and so do their boxes and counts.
	void Defer_Cell(int row, int ix)
	{
		Instances.resize(MarkInstances);
		UseZ.resize(MarkInstances);
		Stats.Tiles = MarkTiles;
		Stats.Extras = MarkExtras;
		Stats.ZeroShade = MarkZeroShade;
		PuddleCells = MarkPuddleCells;
		ReflectCells = MarkReflectCells;
		ReflectMarks.resize(MarkReflectMarks);
		PuddleMarks.resize(MarkPuddleMarks);
		RockCells = MarkRockCells;
		RockMarks.resize(MarkRockMarks);
		WaterTiles = MarkWaterTiles;
		HasBridges = MarkHasBridges;
		HasWaterHoles = MarkHasWaterHoles;
		Deferred.push_back(Later{ MarkInstances, row, ix });
		Bailed = false;
	}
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
static bgfx::ProgramHandle _TerrainLandProgram = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _TerrainSnowProgram = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _TerrainSnowLandProgram = BGFX_INVALID_HANDLE;
static bool _VisibleWaterTiles = false;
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
static bgfx::UniformHandle _WaterSkyParams = BGFX_INVALID_HANDLE;	// u_waterSky[8].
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
static float _SnowCover = 0.0f;
// The G-buffer takes the relief of pavement (dry paved diamonds carry PAVE_DRY_CODE) and the facing of cliff faces.
static bool _GeomRelief = false;
static bgfx::UniformHandle _LightParams = BGFX_INVALID_HANDLE;

/*
 * Water field (docs/gpu_water_stealth.md section 3.1): one RGBA8 texel per map cell (512 x 512,
 * indexed as the map's own cell array), sampled with bilinear filtering by the terrain, light and
 * water effect passes.
 *   r  shore distance of a water cell, cells / FIELD_REACH (0 on everything that is not water);
 *      water at another height counts as shore (a cliff edge).
 *   g  waterfall churn: 1 on the water at a waterfall's foot, down to 0 FALL_CHURN_CELLS away.
 *   b  mist proximity: 1 on water, down to 0 MIST_REACH cells inland.
 *   a  puddles: 255 under a crater smudge, 100 under a scorch mark, and in heavy rain the cell's
 *      rain pool value (rainpool.h: low flat ground and dirt roads, times how full the pools are),
 *      0 elsewhere, refreshed for the cells walked each frame (smudges come and go in play).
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
// 1 on a cell of a water tile that paints a rock standing in the water (its diamond carries GpuWaterLook::WATER_ROCK_CODE).
static std::vector<uint8_t> _WaterRock;
// Per tile type: does it belong to the water set and paint a rock (-1 not known yet)? Filled on the game thread.
static std::vector<int8_t> _WaterRockTile;
// Per shore piece sub-tile (tile - ShorePieces) * 64 + sub-tile: does its diamond paint water (-1 not known yet)? Game thread.
static std::vector<int8_t> _WaterPaintTile;
// The screen blocks round those cells in view, where the reflection pass mirrors the rocks (fs_waterfx.sc kind 5).
static ScreenBlocks::Grid _RockBlocks;
static std::vector<ScreenBlocks::Run> _RockRuns;
static int _RockCellsInView = 0;
static bool _WaterRockAny = false;
static int _ActiveSmudgeCells = 0;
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
static bgfx::ProgramHandle _WaterFxMistProgram = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _WaterFxBasicProgram = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _WaterFxRockProgram = BGFX_INVALID_HANDLE;
static bool _HasBridgesInView = false;
static bool _HasWaterHolesInView = false;
static bgfx::VertexLayout _WaterFxLayout;
static bgfx::UniformHandle _WfSamplers[8] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE,
	BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
// Reflections (fs_waterfx.sc kind 3): u_wfRefl .. u_wfRefl6 and u_wfWave[4]; on this frame; the box of the reflecting cells in view.
static bgfx::UniformHandle _WfRefl[6] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
static bgfx::UniformHandle _WfWave = BGFX_INVALID_HANDLE;
static bool _ReflectOn = false;
static int _ReflectCellsInView = 0;
static int _ReflectBox[4] = { 0, 0, 0, 0 };
// The screen blocks the pass must cover: the reflecting cells, and the rain pools and craters (screenblocks.h).
static ScreenBlocks::Grid _ReflectBlocks;
static ScreenBlocks::Grid _PuddleBlocks;

/// Marks a rectangle in a frame block grid, or on a worker keeps it in the band's list for the game thread (marks == the band's).
static void Mark_Blocks(ScreenBlocks::Grid & grid, std::vector<TerrainBand::BlockMark> * marks, int x0, int y0, int x1, int y1)
{
	if (marks != nullptr) {
		if (!marks->empty()) {
			TerrainBand::BlockMark & back = marks->back();
			if (back.Y0 == y0 && back.Y1 == y1 && x0 <= back.X1 && x1 >= back.X0) {
				back.X0 = std::min(back.X0, x0);
				back.X1 = std::max(back.X1, x1);
				return;
			}
		}
		marks->push_back(TerrainBand::BlockMark{ x0, y0, x1, y1 });
	} else {
		grid.Mark(x0, y0, x1, y1);
	}
}
static std::vector<ScreenBlocks::Run> _ReflectRuns;
static bgfx::UniformHandle _WfParams[9] = {
	BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE,
	BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE
};
static int _PuddleCellsInView = 0;			// Crater, scorch or rain pool cells walked this frame.
static int _PuddleBox[4] = { 0, 0, 0, 0 };	// Their box in tactical-view pixels (x0, y0, x1, y1).
// Waterfall mist (fallmist.h): the source cells (a fall's lower rows) with their pool height, sorted by their diagonal
// (x + y, the screen row), and the puffs drawn this frame.
struct MistSource
{
	FallMist::Source S;
	int Height;			// Of the pool, levels.
	int Diagonal;		// x + y of the cell: its screen row is Diagonal x half a tile.
};
static std::vector<MistSource> _MistSources;
static std::vector<int> _MistDiagonals;		// The sources' Diagonal, ascending (for the view's range).
static int _MistHeightMax = 0;
static std::vector<uint8_t> _MistPool;		// Per cell: how much of it is pool, 0 .. 255 (FallMist::Over_Pool).
struct MistPuffQuad
{
	float X, Y;			// Centre, tactical-view px.
	float Rx, Ry;		// Radii, px.
	float Alpha;
	float Seed;
	float Row;			// Ground row of its ground point (the world depth's convention).
	float Lift;			// Height of the pool over that row, px.
};
static std::vector<MistPuffQuad> _MistPuffs;
static bool _MistOn = false;
// Rain pools (rainpool.h): each cell's value when the pools are full, and how full they are now in steps (0: none).
static std::vector<uint8_t> _PoolValue;
static int _PoolStep = 0;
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


/*
 * The land type the cell's own tile paints. The cell's land type is not it where the passability rules replace it: water at
 * the foot of a cliff four levels high is rock (CliffBackImpassability=2), water under a low bridge is road.
 * IsometricTileTypeClass::Land_Type loads the tile's image when it is not resident (Load_Tile_Data, a shared write), so a
 * worker band (band != nullptr) must never reach it with an absent image: there the image is looked up with the non-loading
 * accessor first (as Tile_Image does) and a tile without one gives the cell's own land type. The walk never meets such a cell
 * (Band_Cell_Ready leaves it for the game thread); this keeps the call safe for any other caller on a band.
 */
static LandType Water_Tile_Land(CellClass const & cc, TerrainBand const * band = nullptr)
{
	if (cc.ITType != ISOTILE_NONE && int(cc.ITType) >= 0 && int(cc.ITType) < IsometricTileTypes.Count()) {
		IsometricTileTypeClass const * const tile = IsometricTileTypes[cc.ITType];
		if (tile != nullptr && (band == nullptr || tile->ObjectTypeClass::Get_Image_Data() != nullptr)) {
			return tile->Land_Type(cc.SubTile);
		}
	}
	return cc.Land_Type();
}


static bool Water_Tile_In(CellClass const & cc, IsometricTileType first, int count)
{
	return first != ISOTILE_INVALID && int(cc.ITType) >= int(first) && int(cc.ITType) < int(first) + count;
}


/// A piece that paints water: a shore piece (beach, some clear), a rock among the open water tiles, or a waterfall
/// piece (rock). WaterCliffs use Water_Foot_Piece_Tile so dry elevated cliffs do not inherit cross-level shore water.
/// Never ice: an ice sheet's water takes no waves. fall: the cell is a waterfall cell (its land is no water).
static bool Water_Shore_Candidate(CellClass const & cc, LandType land, bool fall)
{
	bool const shore_tile = Water_Tile_In(cc, IsometricTileTypeClass::ShorePieces, SHORE_PIECES_COUNT)
		|| Water_Tile_In(cc, IsometricTileTypeClass::WaterSet, WATER_COUNT);
	return land != LAND_ICE && (land == LAND_BEACH || shore_tile || (land == LAND_ROCK && fall));
}


// The first tiles of the water slope sets of the loaded theatre (no theatre INI key names them), and the tile count and water set they
// were found with.
static int _WaterSlopeSets[4] = { -1, -1, -1, -1 };
static int _WaterSlopeFound = -1;

/*
 * Pieces whose lowest cells paint water at the water's level but are rock to the game: the bridge and train bridge heads
 * (the water under the abutments), the water caves, the water cliffs, and the water slopes. Game thread only (it may fill the slope cache).
 */
static bool Water_Foot_Piece_Tile(CellClass const & cc)
{
	if (Water_Tile_In(cc, IsometricTileTypeClass::BridgeSet, BRIDGE_COUNT) || Water_Tile_In(cc, IsometricTileTypeClass::TrainBridgeSet, TRAIN_BRIDGE_COUNT)
		|| Water_Tile_In(cc, IsometricTileTypeClass::NarrowBridgeSet, NarrowHigh::SET_COUNT)
		|| Water_Tile_In(cc, IsometricTileTypeClass::WaterCaves, WATER_CAVES_COUNT)
		|| Water_Tile_In(cc, IsometricTileTypeClass::WaterCliffs, WATER_CLIFFS_COUNT)) {
		return true;
	}
	int const count = IsometricTileTypes.Count();
	if (cc.ITType == ISOTILE_NONE || int(cc.ITType) < 0 || int(cc.ITType) >= count) {
		return false;
	}
	int const key = count * 4096 + int(IsometricTileTypeClass::WaterSet);
	if (_WaterSlopeFound != key) {
		_WaterSlopeFound = key;
		int found = 0;
		for (int i = 0; i < count && found < 4; ++i) {
			IsometricTileTypeClass const * t = IsometricTileTypes[i];
			if (t != nullptr && t->TileSetBaseID == i && WaterShore::Slope_File(t->Filename)) {
				_WaterSlopeSets[found++] = i;
			}
		}
		for (int k = found; k < 4; ++k) {
			_WaterSlopeSets[k] = -1;
		}
	}
	if (_WaterSlopeSets[0] < 0) {
		return false;
	}
	int const base = IsometricTileTypes[cc.ITType]->TileSetBaseID;
	for (int k = 0; k < 4; ++k) {
		if (_WaterSlopeSets[k] >= 0 && base == _WaterSlopeSets[k]) {
			return true;
		}
	}
	return false;
}


// Is the cell's tile one of the water set's pieces that paint a rock standing in the water? Game thread only (fills the cache).
static bool Water_Rock_Tile(CellClass const & cc)
{
	if (!Water_Tile_In(cc, IsometricTileTypeClass::WaterSet, WATER_COUNT) || int(cc.ITType) >= IsometricTileTypes.Count()) {
		return false;
	}
	// Emptied on a theatre change (GpuTerrain_Invalidate_Theater); the size check covers a tile list that grew since.
	if (_WaterRockTile.size() != size_t(IsometricTileTypes.Count())) {
		_WaterRockTile.assign(size_t(IsometricTileTypes.Count()), int8_t(-1));
	}
	int8_t & known = _WaterRockTile[size_t(cc.ITType)];
	if (known < 0) {
		known = 0;
		IsometricTileTypeClass const * tile = IsometricTileTypes[cc.ITType];
		IsoTileSet const * set = static_cast<IsoTileSet const *>(tile->Get_Image_Data());
		for (int k = 0; set != nullptr && k < set->Tile_Count() && known == 0; ++k) {
			if (set->Fetch_Record_Pointer(k) != nullptr && tile->Land_Type(k) == LAND_ROCK) {
				known = 1;
			}
		}
	}
	return known > 0;
}


// Is the cell a shore piece whose diamond paints water (WaterShore::Paints_Water, from the unlit art)? Game thread only (fills the cache).
static bool Water_Paint_Tile(CellClass const & cc)
{
	IsometricTileType const first = IsometricTileTypeClass::ShorePieces;
	if (!Water_Tile_In(cc, first, SHORE_PIECES_COUNT) || int(cc.ITType) >= IsometricTileTypes.Count() || cc.SubTile >= 64) {
		return false;
	}
	if (_WaterPaintTile.size() != size_t(SHORE_PIECES_COUNT) * 64u) {
		_WaterPaintTile.assign(size_t(SHORE_PIECES_COUNT) * 64u, int8_t(-1));
	}
	int8_t & known = _WaterPaintTile[size_t(int(cc.ITType) - int(first)) * 64u + size_t(cc.SubTile)];
	if (known < 0) {
		known = 0;
		IsometricTileTypeClass const * tile = IsometricTileTypes[cc.ITType];
		IsoTileSet const * set = (tile != nullptr) ? static_cast<IsoTileSet const *>(tile->Get_Image_Data()) : nullptr;
		IsoTileRecord const * record = (set != nullptr && cc.SubTile < set->Tile_Count()) ? set->Fetch_Record_Pointer(cc.SubTile) : nullptr;
		if (record != nullptr) {
			uint8_t rg[48 * 24 * 2];
			GpuTerrain_Unpack_Diamond_Index_Z(reinterpret_cast<uint8_t const *>(record + 1), nullptr, rg);
			uint8_t idx[48 * 24];
			for (int i = 0; i < 48 * 24; ++i) {
				idx[i] = rg[i * 2];
			}
			uint8_t rgb[768];
			for (int i = 0; i < 256; ++i) {
				rgb[i * 3 + 0] = (unsigned char)IsoTilePalette[i].Get_Red();
				rgb[i * 3 + 1] = (unsigned char)IsoTilePalette[i].Get_Green();
				rgb[i * 3 + 2] = (unsigned char)IsoTilePalette[i].Get_Blue();
			}
			bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
			known = WaterShore::Paints_Water(idx, sizeof(idx), rgb, snow) ? 1 : 0;
		}
	}
	return known > 0;
}


// Is the field cell fc one of a water tile that paints a rock (_WaterRock)? Read only: safe on worker bands.
static bool Water_Rock_Cell(Cell const & fc)
{
	if (!_WaterOn || !_WaterRockAny || _WaterRock.size() != size_t(FIELD_N) * size_t(FIELD_N)) {
		return false;
	}
	return _WaterRock[size_t(std::clamp(int(fc.X), 0, FIELD_N - 1)) + size_t(std::clamp(int(fc.Y), 0, FIELD_N - 1)) * size_t(FIELD_N)] != 0;
}


// Does the extra image of this cell (field cell fc) stand in water, so its painted water takes the water layers? Read only: safe on worker bands.
static bool Water_Extra_Cell(CellClass const & cc, Cell const & fc, bool cached_fall = false, bool fall_known = false)
{
	if (!_WaterOn || _WaterShore.size() != size_t(FIELD_N) * size_t(FIELD_N)) {
		return false;
	}
	int const fx = std::clamp(int(fc.X), 0, FIELD_N - 1);
	int const fy = std::clamp(int(fc.Y), 0, FIELD_N - 1);
	if (_WaterShore[size_t(fx) + size_t(fy) * size_t(FIELD_N)] == 0) {
		return false;
	}
	return !(fall_known ? cached_fall : Water_Is_Fall_Tile(cc));
}


/*
 * What Water_Build_Field takes from a cell's own tile (Water_Tile_Land is water, a fall, a shore candidate, a bridge head, cave or
 * slope piece, a shore piece that paints water), per tile type and sub-tile (type x 256 + sub-tile), with WTILE_KNOWN once filled.
 * Each depends on the tile alone, so the row signatures read them here instead of the tile's image for every cell of 32 rows a
 * frame. Filled on the game thread (Water_Tile_Bits); emptied with the other water piece caches on a theatre change.
 */
static std::vector<uint8_t> _WaterTileBits;
enum : uint8_t { WTILE_WATER = 1, WTILE_FALL = 2, WTILE_SHORE = 4, WTILE_FOOT = 8, WTILE_PAINT = 16, WTILE_KNOWN = 128 };

static uint8_t Water_Tile_Bits_Of(CellClass const & cc)
{
	LandType const land = Water_Tile_Land(cc);
	bool const fall = land != LAND_WATER && Water_Is_Fall_Tile(cc);
	return uint8_t(((land == LAND_WATER) ? WTILE_WATER : 0) | (fall ? WTILE_FALL : 0) | (Water_Shore_Candidate(cc, land, fall) ? WTILE_SHORE : 0)
		| (Water_Foot_Piece_Tile(cc) ? WTILE_FOOT : 0) | (Water_Paint_Tile(cc) ? WTILE_PAINT : 0));
}

// The cache's slot for the cell's tile, or SIZE_MAX for a cell with no tile type (read directly). The cache must have been sized.
static size_t Water_Tile_Slot(CellClass const & cc)
{
	if (cc.ITType == ISOTILE_NONE || int(cc.ITType) < 0 || size_t(cc.ITType) * 256u >= _WaterTileBits.size()) {
		return SIZE_MAX;
	}
	return size_t(cc.ITType) * 256u + size_t(cc.SubTile);
}

// Water_Tile_Bits_Of, from the cache (filled here). Game thread only.
static uint8_t Water_Tile_Bits(CellClass const & cc)
{
	size_t const count = size_t(IsometricTileTypes.Count());
	if (_WaterTileBits.size() != count * 256u) {
		_WaterTileBits.assign(count * 256u, uint8_t(0));
	}
	size_t const slot = Water_Tile_Slot(cc);
	if (slot == SIZE_MAX || IsometricTileTypes[cc.ITType] == nullptr) {
		return Water_Tile_Bits_Of(cc);
	}
	uint8_t & known = _WaterTileBits[slot];
	if (known == 0) {
		known = uint8_t(Water_Tile_Bits_Of(cc) | WTILE_KNOWN);
	}
	return known;
}

/*
 * Does the cell's own tile paint water (Water_Tile_Land)? From the cache when it holds the tile: the row signatures fill it for every
 * cell of the map before the field is first built, on the game thread before the walk. Read only, so safe on worker bands.
 */
static bool Water_Tile_Is_Water(CellClass const & cc, TerrainBand const * band)
{
	size_t const slot = Water_Tile_Slot(cc);
	if (slot != SIZE_MAX && (_WaterTileBits[slot] & WTILE_KNOWN) != 0) {
		return (_WaterTileBits[slot] & WTILE_WATER) != 0;
	}
	return Water_Tile_Land(cc, band) == LAND_WATER;
}


static uint32_t Water_Row_Signature(int y)
{
	uint32_t h = 2166136261u;
	for (int x = 0; x < FIELD_N; ++x) {
		Cell const c(x, y);
		uint32_t v = 0;
		if (Map.Is_Valid(c)) {
			CellClass const & cc = Map[c];
			// What Water_Build_Field takes from a cell: water, its height, a fall, and a shore candidate (_WaterShore), so a tile
			// swap that keeps the land and the height but changes the piece still rebuilds the field.
			uint8_t const b = Water_Tile_Bits(cc);
			v = 1u | ((b & WTILE_WATER) ? 2u : 0u) | (uint32_t(uint8_t(cc.Height)) << 2) | ((b & WTILE_FALL) ? 0x400u : 0u)
				| ((b & WTILE_SHORE) ? 0x800u : 0u) | ((b & WTILE_FOOT) ? 0x1000u : 0u) | ((b & WTILE_PAINT) ? 0x2000u : 0u);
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
	std::vector<uint8_t> on_map(count, 0);
	for (size_t i = 0; i < count; ++i) {
		wet[i] = (kind[i] == 2) ? 1 : 0;
		on_map[i] = (kind[i] != 0) ? 1 : 0;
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
	WaterBody::Analyse(n, wet.data(), height, falls, bodies, on_map.data());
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
	// Class and shape: water cells carry their own; non-water cells within two cells borrow the largest nearby so
	// bilinear sampling along the shore, coves and shore pieces never dips wsea toward 0 across a 1-cell border.
	std::vector<float> cls(count, 0.0f);
	std::vector<uint8_t> shp(count, 0);
	GpuTerrain_Dilate_Water_Class(kind, bodies.Class.data(), bodies.Shape.data(), cls.data(), shp.data(), n, 2);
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


static float Water_Fall_Mist_Share(CellClass const & cc, bool snow);

/*
 * Fine water depth (docs/gpu_water_stealth.md section 3.19, waterdepthfield.h): four texels a cell, the distance in cells
 * from the bank, for the bed under shallow water (fs_gputerrain.sc) and the waterline on vehicles (GpuTerrain_Water_Depth_At).
 * Built with the water field from the placed tiles: the whole field on a new map or theatre, the changed rows (and the
 * reach round them) when the rolling check finds a bridge destroyed or repaired. Uploaded below the cell heights in the
 * s_cellHeight atlas (rows 512..2559). Render-only: the map is read, never written.
 */
static int const WD_FN = FIELD_N * WaterDepthField::SUB;
static std::vector<uint8_t> _DepthFine;
static std::vector<uint8_t> _DepthWater;	// 1 on the field's water texels (the vehicles' waterline), 0 on banks.
static int _DepthUploadRow0 = 0;		// Texel rows still to upload, or row0 > row1.
static int _DepthUploadRow1 = -1;
static bool _DepthFineReady = false;
static int _DepthDirtyRow0 = -1;		// Cell rows the rolling check found changed (-1: a full build).
static int _DepthDirtyRow1 = -1;
static bgfx::UniformHandle _WaterDepthParams = BGFX_INVALID_HANDLE;	// u_wdepth[2].
// Per (tile type, sub-tile): the 16 sub-samples that are water, bit sy * 4 + sx. Tile art does not change in a game.
static std::unordered_map<uint32_t, uint16_t> _DepthTileMask;
static int _DepthTileMaskTheater = -1;

static uint16_t Water_Depth_Tile_Mask(CellClass const & cc, bool snow)
{
	using WaterDepthField::SUB;
	uint32_t const key = (uint32_t(int(cc.ITType)) << 8) | uint32_t(cc.SubTile & 0xFF);
	auto const it = _DepthTileMask.find(key);
	if (it != _DepthTileMask.end()) {
		return it->second;
	}
	uint16_t mask = 0xFFFF;
	IsometricTileTypeClass const * tile = (int(cc.ITType) >= 0 && int(cc.ITType) < IsometricTileTypes.Count()) ? IsometricTileTypes[cc.ITType] : nullptr;
	IsoTileSet const * set = (tile != nullptr) ? static_cast<IsoTileSet const *>(tile->Get_Image_Data()) : nullptr;
	IsoTileRecord const * record = (set != nullptr && cc.SubTile < set->Tile_Count()) ? set->Fetch_Record_Pointer(cc.SubTile) : nullptr;
	if (record != nullptr) {
		uint8_t rg[48 * 24 * 2];
		GpuTerrain_Unpack_Diamond_Index_Z(reinterpret_cast<uint8_t const *>(record + 1), nullptr, rg);
		mask = 0;
		for (int sy = 0; sy < SUB; ++sy) {
			for (int sx = 0; sx < SUB; ++sx) {
				// The sub-sample's centre on the diamond (u along the cell's x, v along its y), a 5 x 3 pixel box round it.
				float const u = (float(sx) + 0.5f) / float(SUB);
				float const v = (float(sy) + 0.5f) / float(SUB);
				int const px = int(24.0f + 24.0f * (u - v));
				int const py = int(12.0f * (u + v));
				float wsum = 0.0f;
				float wn = 0.0f;
				for (int dy = -1; dy <= 1; ++dy) {
					for (int dx = -2; dx <= 2; ++dx) {
						int const x = std::clamp(px + dx, 0, 47);
						int const y = std::clamp(py + dy, 0, 23);
						uint8_t const pidx = rg[(y * 48 + x) * 2];
						if (pidx == 0) {
							continue;
						}
						wsum += WaterShore::Art_Water(float(IsoTilePalette[pidx].Get_Red()) / 255.0f, float(IsoTilePalette[pidx].Get_Green()) / 255.0f,
							float(IsoTilePalette[pidx].Get_Blue()) / 255.0f, snow);
						wn += 1.0f;
					}
				}
				if (wn > 0.0f && wsum > 0.5f * wn) {
					mask |= uint16_t(1u << (sy * SUB + sx));
				}
			}
		}
	}
	_DepthTileMask[key] = mask;
	return mask;
}


// Builds the fine depth from the water field's cell kinds: every row (row0 < 0) or cell rows row0..row1.
static void Water_Depth_Build(std::vector<uint8_t> const & kind, std::vector<int8_t> const & height, int n, int row0, int row1)
{
	using WaterShore::K_WATER;
	using WaterShore::K_SHORE;
	namespace WDF = WaterDepthField;
	bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
	int const theater = (Scen != nullptr) ? int(Scen->Theater) : -1;
	if (_DepthTileMaskTheater != theater) {
		_DepthTileMask.clear();
		_DepthTileMaskTheater = theater;
	}
	bool const full = row0 < 0 || _DepthFine.size() != size_t(WD_FN) * size_t(WD_FN);
	FrameProf::Clock::time_point const prof_t0 = FrameProf::Now();	// The build's time in a profiled run only (no clock otherwise).
	if (full) {
		_DepthFine.assign(size_t(WD_FN) * size_t(WD_FN), WDF::DEEP);
		_DepthWater.assign(size_t(WD_FN) * size_t(WD_FN), 0);
		row0 = 0;
		row1 = n - 1;
	}
	// Only the box round the water and shore cells is built; everything else stays deep (no bed).
	int x0 = n, y0 = n, x1 = -1, y1 = -1;
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			uint8_t const k = kind[size_t(x) + size_t(y) * size_t(n)];
			if (k == K_WATER || k == K_SHORE) {
				x0 = std::min(x0, x);
				y0 = std::min(y0, y);
				x1 = std::max(x1, x);
				y1 = std::max(y1, y);
			}
		}
	}
	int built_rows = 0;
	if (x1 >= 0) {
		x0 = std::max(x0 - 1, 0);
		y0 = std::max(y0 - 1, 0);
		x1 = std::min(x1 + 1, n - 1);
		y1 = std::min(y1 + 1, n - 1);
		int const by0 = std::max(y0, full ? row0 : row0 - WDF::REACH_CELLS);
		int const by1 = std::min(y1, full ? row1 : row1 + WDF::REACH_CELLS);
		int const wy0 = std::max(by0 - WDF::REACH_CELLS, 0);
		int const wy1 = std::min(by1 + WDF::REACH_CELLS, n - 1);
		int const wx0 = std::max(x0 - WDF::REACH_CELLS, 0);
		int const wx1 = std::min(x1 + WDF::REACH_CELLS, n - 1);
		if (by1 >= by0) {
			std::vector<WDF::CellIn> cells(size_t(n) * size_t(n));
			for (int y = wy0; y <= wy1; ++y) {
				for (int x = wx0; x <= wx1; ++x) {
					size_t const i = size_t(x) + size_t(y) * size_t(n);
					Cell const c(x, y);
					WDF::CellIn & ci = cells[i];
					ci.Height = height[i];
					if (!Map.Is_Valid(c)) {
						continue;
					}
					CellClass const & cc = Map[c];
					// An ice floe (a water-bound terrain object, ICE01-05) stands in the water as ice: a steep bank.
					TerrainClass const * floe = cc.Cell_Terrain();
					if (floe != nullptr && floe->Class != nullptr && floe->Class->IsWaterBased) {
						continue;
					}
					if (kind[i] == K_WATER) {
						ci.Water = _WaterRock[i] ? Water_Depth_Tile_Mask(cc, snow) : 0xFFFF;
						ci.Head = WDF::ROCK;
					} else if (kind[i] == K_SHORE) {
						ci.Water = Water_Depth_Tile_Mask(cc, snow);
						// A beach only on the shore pieces; cliff/water pieces, bridge heads and caves are steep banks.
						ci.Head = Water_Tile_In(cc, IsometricTileTypeClass::ShorePieces, SHORE_PIECES_COUNT) ? WDF::BEACH : WDF::STEEP;
					} else if (kind[i] == WaterShore::K_FALL) {
						ci.Water = Water_Depth_Tile_Mask(cc, snow);
						ci.Head = WDF::STEEP;
					}
				}
			}
			WDF::Build(cells.data(), n, x0, by0, x1, by1, _DepthFine.data(), size_t(WD_FN), _DepthWater.data());
			built_rows = by1 - by0 + 1;
			int const r0 = full ? 0 : by0 * WDF::SUB;
			int const r1 = full ? WD_FN - 1 : (by1 + 1) * WDF::SUB - 1;
			_DepthUploadRow0 = (_DepthUploadRow0 <= _DepthUploadRow1) ? std::min(_DepthUploadRow0, r0) : r0;
			_DepthUploadRow1 = std::max(_DepthUploadRow1, r1);
		}
	}
	if (full) {
		_DepthUploadRow0 = 0;
		_DepthUploadRow1 = WD_FN - 1;
	}
	double const prof_ms = FrameProf::Get().On ? FrameProf::Ms_Since(prof_t0) : -1.0;
	DebugString("[WATERDEPTH] %s build: %d cell rows of a %d x %d cell box (%d tile masks), %.2f ms (FrameProf clock; -1 unprofiled)\n",
		full ? "full" : "region", built_rows, std::max(x1 - x0 + 1, 0), std::max(y1 - y0 + 1, 0), int(_DepthTileMask.size()), prof_ms);
}


/// <summary>
/// Rebuilds the r, g, b channels of the water field and the list of waterfall feet from the map
/// (read-only). The a channel (puddles) is kept.
/// </summary>
static void Water_Build_Field(void)
{
	int const n = FIELD_N;
	size_t const count = size_t(n) * size_t(n);
	using WaterShore::K_NONE;
	using WaterShore::K_LAND;
	using WaterShore::K_WATER;
	using WaterShore::K_FALL;
	using WaterShore::K_SHORE;
	std::vector<uint8_t> kind(count, K_NONE);
	std::vector<int8_t> height(count, 0);
	std::vector<uint8_t> beach(count, WaterShore::CAND_NONE);
	std::vector<uint8_t> painted(count, 0);
	_WaterRock.assign(count, 0);
	bool any_rock = false;
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			Cell const c(x, y);
			if (!Map.Is_Valid(c)) {
				continue;
			}
			CellClass const & cc = Map[c];
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			LandType const land = Water_Tile_Land(cc);
			kind[i] = (land == LAND_WATER) ? K_WATER : (Water_Is_Fall_Tile(cc) ? K_FALL : K_LAND);
			height[i] = int8_t(cc.Height);
			beach[i] = Water_Shore_Candidate(cc, land, kind[i] == K_FALL) ? WaterShore::CAND_SHORE : WaterShore::CAND_NONE;
			// A bridge head, cave or water slope cell: only at the level of the water beside it (needs water of its own height).
			if (beach[i] == WaterShore::CAND_NONE && land == LAND_ROCK && Water_Foot_Piece_Tile(cc)) {
				beach[i] = WaterShore::CAND_PIECE;
			}
			painted[i] = (land != LAND_ICE && kind[i] == K_LAND && Water_Paint_Tile(cc)) ? 1 : 0;
			if (Water_Rock_Tile(cc)) {
				_WaterRock[i] = 1;
				any_rock = true;
			}
		}
	}
	_WaterRockAny = any_rock;
	// A shore cell touching water gets the water layers, weighted per pixel by how much of its art is water (in the snow
	// theatre, whose snow is as blue as its water, by the unlit colour: fs_gputerrain.sc Snow_Water_Art). K_SHORE otherwise
	// acts as land in every distance; a waterfall cell keeps K_FALL. Beside no water, a shore piece whose diamond paints water
	// counts beside another such piece of its height (a stream or shallows painted on shore pieces alone), and a bridge head,
	// cave or slope cell beside one of its own height (WaterShore::Cell_Wet).
	_WaterShore.assign(count, 0);
	int dry_cells = 0;		// Wet beside no water (painted shore pieces and the pieces beside them).
	for (int y = 1; y < n - 1; ++y) {
		for (int x = 1; x < n - 1; ++x) {
			if (WaterShore::Cell_Wet(kind.data(), beach.data(), height.data(), painted.data(), n, x, y)) {
				_WaterShore[size_t(x) + size_t(y) * size_t(n)] = 1;
				bool water = false;
				for (int k = 0; k < 9 && !water; ++k) {
					water = kind[size_t(x + k % 3 - 1) + size_t(y + k / 3 - 1) * size_t(n)] == K_WATER;
				}
				dry_cells += water ? 0 : 1;
			}
		}
	}
	int shore_cells = 0;
	int painted_cells = 0;
	for (size_t i = 0; i < count; ++i) {
		shore_cells += (_WaterShore[i] != 0) ? 1 : 0;
		painted_cells += (painted[i] != 0) ? 1 : 0;
		if (_WaterShore[i] != 0 && kind[i] == K_LAND) {
			kind[i] = K_SHORE;
		}
	}
	DebugString("[WATERSHORE] %d shore cells (%d beside no water), %d shore pieces paint water\n", shore_cells, dry_cells, painted_cells);
	Water_Depth_Build(kind, height, n, _DepthDirtyRow0, _DepthDirtyRow1);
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

	/*
	 * g: waterfall feet. A water cell is at a foot when a waterfall cell within two cells belongs to a fall whose top stands
	 * higher than it (the water above a fall is level with the fall's top, so it is not a foot). A fall's top is the highest
	 * waterfall cell within two cells of each of its cells: a fall piece's lower rows stand at the height of the water below
	 * (sup_bh_r, seismic, arivruns: two rows at the top's height, two at the foot's), so its own height says nothing.
	 */
	std::vector<int8_t> fall_top(height);
	for (int y = 2; y < n - 2; ++y) {
		for (int x = 2; x < n - 2; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (kind[i] != K_FALL) {
				continue;
			}
			for (int dy = -2; dy <= 2; ++dy) {
				for (int dx = -2; dx <= 2; ++dx) {
					size_t const j = size_t(x + dx) + size_t(y + dy) * size_t(n);
					if (kind[j] == K_FALL) {
						fall_top[i] = std::max(fall_top[i], height[j]);
					}
				}
			}
		}
	}
	/*
	 * The churn also covers the shore pieces of the pool (their painted water churns as the water tiles beside it do), so it
	 * does not stop at their cell borders; the feet are taken from the water tiles alone.
	 */
	std::vector<float> churn(count, kFar);
	std::vector<size_t> seeds;
	bool churned = false;
	for (int y = 2; y < n - 2; ++y) {
		for (int x = 2; x < n - 2; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (kind[i] != K_WATER && kind[i] != K_SHORE) {
				continue;
			}
			bool foot = false;
			for (int dy = -2; dy <= 2 && !foot; ++dy) {
				for (int dx = -2; dx <= 2 && !foot; ++dx) {
					size_t const j = size_t(x + dx) + size_t(y + dy) * size_t(n);
					foot = kind[j] == K_FALL && fall_top[j] > height[i];
				}
			}
			if (foot) {
				churn[i] = 0.0f;
				churned = true;
				if (kind[i] == K_WATER) {
					seeds.push_back(i);
				}
			}
		}
	}
	if (churned) {
		Water_Chamfer(churn, [&](size_t i, size_t j) {
			return (kind[i] == K_WATER || kind[i] == K_SHORE) && (kind[j] == K_WATER || kind[j] == K_SHORE) && height[j] == height[i];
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
						if (kind[j] == K_FALL && fall_top[j] > height[seeds[t]]) {
							fax += float(tx + dx) + 0.5f;
							fay += float(ty + dy) + 0.5f;
							++fm;
							top = std::max(top, int(fall_top[j]));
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
	/*
	 * Mist sources: the lower rows of every fall (under a higher top), whose art paints the plunge foam tile by tile, also
	 * where the pool is painted by shore pieces and no water tile makes a foot. Downstream is away from the fall's higher
	 * cells within two cells.
	 */
	_MistSources.clear();
	_MistDiagonals.clear();
	_MistHeightMax = 0;
	// Each cell's pool share for the puffs over it (FallMist::Over_Pool): water and wet falling water cells are pool,
	// wet shore cells at the same height (or painted shore streams) are mostly pool, dry cliffs and flank rock none.
	bool const snow_theater = Scen != nullptr && Scen->Theater == THEATER_SNOW;
	std::vector<uint8_t> fall_wet(count, 0);
	std::vector<float> fall_dir_x(count, 0.0f);
	std::vector<float> fall_dir_y(count, 0.0f);
	std::vector<int> fall_mist_h(count, 0);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			float dx = 0.0f;
			float dy = 0.0f;
			int mh = 0;
			if (GpuTerrain_Fall_Mist_Cell(kind.data(), height.data(), fall_top.data(), n, x, y, K_WATER, K_FALL, dx, dy, mh)
				&& Water_Fall_Mist_Share(Map[Cell(x, y)], snow_theater) >= 0.20f) {
				fall_wet[i] = 1;
				fall_dir_x[i] = dx;
				fall_dir_y[i] = dy;
				fall_mist_h[i] = mh;
			}
		}
	}
	_MistPool.assign(count, 0);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (kind[i] == K_WATER || fall_wet[i] != 0) {
				_MistPool[i] = 255;
			} else if (kind[i] == K_SHORE) {
				bool wet_pool = (painted[i] != 0);
				for (int dy = -1; dy <= 1 && !wet_pool; ++dy) {
					for (int dx = -1; dx <= 1 && !wet_pool; ++dx) {
						int const nx = x + dx;
						int const ny = y + dy;
						if (nx < 0 || ny < 0 || nx >= n || ny >= n) {
							continue;
						}
						size_t const j = size_t(nx) + size_t(ny) * size_t(n);
						if (height[j] == height[i] && (kind[j] == K_WATER || fall_wet[j] != 0)) {
							wet_pool = true;
						}
					}
				}
				if (wet_pool) {
					_MistPool[i] = 192;
				}
			}
		}
	}
	for (int y = 2; y < n - 2; ++y) {
		for (int x = 2; x < n - 2; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (fall_wet[i] == 0) {
				continue;
			}
			MistSource m;
			m.S.X = float(x) + 0.5f;
			m.S.Y = float(y) + 0.5f;
			m.S.DirX = fall_dir_x[i];
			m.S.DirY = fall_dir_y[i];
			m.S.Seed = FallMist::Cell_Seed(x, y);
			m.Height = fall_mist_h[i];
			m.Diagonal = x + y;
			_MistSources.push_back(m);
		}
	}
	// Back to front, so the view takes a range of them and the puffs overlap in the order they stand.
	std::stable_sort(_MistSources.begin(), _MistSources.end(), [](MistSource const & a, MistSource const & b) { return a.Diagonal < b.Diagonal; });
	for (MistSource const & m : _MistSources) {
		_MistDiagonals.push_back(m.Diagonal);
		_MistHeightMax = std::max(_MistHeightMax, m.Height);
	}
	DebugString("[FALLMIST] %d mist sources\n", int(_MistSources.size()));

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
		// g: on water and shore pieces the churn; full on a fall's lower rows, whose art paints the plunge itself.
		float g = 0.0f;
		if (kind[i] == K_WATER || kind[i] == K_SHORE) {
			g = std::clamp(1.0f - churn[i] / GpuWaterLook::FALL_CHURN_CELLS, 0.0f, 1.0f);
		} else if (fall_wet[i] != 0) {
			g = 1.0f;
		}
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
		_ActiveSmudgeCells = 0;
		_WaterRowSig.assign(size_t(n), 0u);
		_WaterFieldBuild = true;
	}
	if (frame_number < _WaterFieldFrame) {
		_WaterFieldBuild = true;
	}
	_WaterFieldFrame = frame_number;
	bool rolling = false;
	if (!_WaterFieldBuild) {
		for (int k = 0; k < 32; ++k) {
			int const y = _WaterFieldScan;
			_WaterFieldScan = (_WaterFieldScan + 1) % n;
			if (Water_Row_Signature(y) != _WaterRowSig[size_t(y)]) {
				_WaterFieldBuild = true;
				rolling = true;
				break;
			}
		}
	}
	if (_WaterFieldBuild) {
		_DepthDirtyRow0 = _DepthDirtyRow1 = -1;
		for (int y = 0; y < n; ++y) {
			uint32_t const sig = Water_Row_Signature(y);
			if (rolling && sig != _WaterRowSig[size_t(y)]) {
				_DepthDirtyRow0 = (_DepthDirtyRow0 < 0) ? y : _DepthDirtyRow0;
				_DepthDirtyRow1 = y;
			}
			_WaterRowSig[size_t(y)] = sig;
		}
		Water_Build_Field();
		_WaterFieldBuild = false;
		_WaterFieldUpload = true;
	}
}


/// <summary>
/// The puddle value of one cell for the field's a channel: its crater or scorch mark, or its rain pool
/// (render-only read). True when the puddle pass has something to draw there.
/// </summary>
static bool Water_Note_Smudge(Cell const & cell, CellClass const & cc, int & puddle_cells = _PuddleCellsInView, bool & upload = _WaterFieldUpload, int & smudge_delta = _ActiveSmudgeCells)
{
	if (cc.Smudge == SMUDGE_NONE && _PoolStep == 0 && _ActiveSmudgeCells == 0) {
		return false;
	}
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
	size_t const i = size_t(cell.X) + size_t(cell.Y) * size_t(FIELD_N);
	if (_PoolStep > 0 && i < _PoolValue.size()) {
		a = std::max(a, RainPool::Field_Value(_PoolValue[i], _PoolStep));
	}
	// Below this the puddle pass draws nothing (fs_waterfx.sc: field alpha under 0.12).
	bool const drawn = a >= 31;
	if (drawn) {
		++puddle_cells;
	}
	uint8_t & dst = _WaterField[i * 4u + 3u];
	if (dst != a) {
		if (dst == 0) {
			++smudge_delta;
		} else if (a == 0) {
			--smudge_delta;
		}
		dst = a;
		upload = true;
	}
	return drawn;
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
	float likely = std::clamp(spell - 0.55f + GpuWaterLook::MIST_NIGHT * view.Night + GpuWaterLook::MIST_RAIN * std::min(view.PaveWet, 1.0f), 0.0f, 1.0f);
	// Post-rain sunbreak evaporation mist over water.
	if (view.PaveWet > 0.35f && view.PaveRain < 0.15f && !view.Storm && view.Night < 0.3f) {
		likely = std::clamp(likely + 0.35f * view.PaveWet * (1.0f - view.Night), 0.0f, 1.0f);
	}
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
static bgfx::UniformHandle _GrassParams = BGFX_INVALID_HANDLE;		// u_grass[7].
static bgfx::UniformHandle _GroundFilmParams = BGFX_INVALID_HANDLE;	// u_groundFilm[2].
static float _FilmDew = 0.0f;		// Dew and dust of the atmosphere options on open ground this frame, 0..1 (0 = off).
static float _FilmDust = 0.0f;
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
static std::vector<uint8_t> _VarField;		// The field's second square: each cell's macro drift (fs_gputerrain.sc s_tibField).
static std::vector<uint32_t> _VarRowSig;	// Each row's ground classes as last seen: the drift is written again only for rows whose classes changed.
static int _VarRows[2] = { INT_MAX, INT_MIN };	// Rows whose classes changed and are not in the field yet.
static int _VarUploadRows[2] = { INT_MAX, INT_MIN };	// Rows of the second square not uploaded yet.
static bool _VarSeedKnown = false;
static uint32_t _VarSeed = 0;				// The map seed the second square was written for.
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


static int Ground_Class_Keyed(IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index);

/// Does this cell hold Tiberium, veins, or Firestorm green goop the player has mapped?
static uint8_t Tib_Cell_Bit(int x, int y)
{
	Cell const c(x, y);
	if (!Map.Is_Valid(c)) {
		return 0;
	}
	CellClass const & cc = Map[c];
	if (!cc.IsMapped) {
		return 0;
	}
	if (cc.Overlay != OVERLAY_NONE) {
		if (cc.Tiberium_Type_Here() != TIBERIUM_NONE) {
			return 1;
		}
		OverlayTypeClass const * ot = OverlayTypes[cc.Overlay];
		if (ot != nullptr && ot->IsVeins) {
			return 1;
		}
	}
	if (!_TibSnow && cc.ITType != ISOTILE_NONE && !Water_Tile_Is_Water(cc, nullptr)) {
		int const type = int(cc.ITType);
		if (type >= 0 && type < IsometricTileTypes.Count()) {
			int const gclass = Ground_Class_Keyed(IsometricTileTypes[type], int(cc.SubTile), false, type);
			if (gclass == GROUND_CRYSTAL || gclass == GROUND_SWAMP) {
				return 1;
			}
		}
	}
	return 0;
}


static int Ground_Class(IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index);
static bool Is_Crystal_Cliff(IsometricTileTypeClass const * tile);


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
static float _LatScores[LatBlend::GROUP_COUNT][LatBlend::GROUP_COUNT][256];		// LatBlend::Piece_Scores of each family against a base group.
static bool _LatScoresValid[LatBlend::GROUP_COUNT][LatBlend::GROUP_COUNT];
static float _LatPlain[4 * 30];			// u_latPlain: per group four vec4s of up to eight plain tile atlas positions, then the groups' ground classes (vec4s 28..29).
static float _LatDrift[LatBlend::GROUP_COUNT];	// Each group's drift toward the tone of the ground round it.
static float _LatTone[4 * 8];			// u_latTone: per group the mean colour of its plain tiles and its band.
static float _LatFringe[4 * 10];		// u_latFringe: per family the painted tone of its pieces by share (LatBlend::Fringe).
static bool _LatFringeValid = false;
static bgfx::UniformHandle _LatFringeParams = BGFX_INVALID_HANDLE;	// u_latFringe.
// A stock slope record's light box in the tile atlas (LatGen_Slope_Light, in the red channel; X -1: none), read by the
// blend for the ground it draws on the slope. Cleared with the atlas.
struct LatSlopeLight
{
	int X;
	int Y;
	int Top;
};
static std::unordered_map<IsoTileRecord const *, LatSlopeLight> _LatSlopeLights;
static std::vector<uint8_t> _LatSlopeNear;		// Per cell, LatBlend::SLOPE_NEAR_* bits: its neighbours that are stock slopes. Written by the ground group scan (game thread).
static std::vector<uint8_t> _LatIsSlope;		// Per cell, 1 for a stock slope of open land (Lat_Slope_Cell), as the scan last read it.
static std::vector<uint16_t> _LatSlopeRowSum;	// Number of stock-slope cells in each row of _LatIsSlope.
static int Lat_Cached_Tile_Group(int tile_index, IsometricTileTypeClass const * tile, int subtile, bool snow, bool * piece, int * base_group = nullptr);
static uint32_t _LatScanPass = 0;				// Rolling scans of the whole map so far: a slope's own ground is asked again on one pass in LAT_SLOPE_PASSES.
static constexpr uint32_t LAT_SLOPE_PASSES = 8;
static bool Lat_Stock_Slope(IsometricTileTypeClass const * ittype, bool & ramp_set);
static std::unordered_map<int, uint8_t> _LatStandIns;	// The families a tile image looks like when its cell is not open (a bit each; none: it stands in for clear ground), by tile type and subtile.

static int _LatGenLow = INT_MAX;		// The lowest generated tile number (latgensets.h; INT_MAX: there is none), read once a prepare.
static LatPiece const * Lat_Piece(CellClass const & cc, int group, bool snow, int base_group = LatBlend::CLEAR);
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


/// The families (a bit each, 1 << group) whose pieces are painted as wide soft fades: snow rock and grey ground keep Westwood's snow-dusted flat transitions while slopes still blend from s_latWide.
static unsigned Lat_Painted(bool snow)
{
	return snow ? ((1u << LatBlend::SAND) | (1u << LatBlend::GREEN)) : 0u;
}


static uint32_t const * Lat_Group_Counts(int group, bool snow);


static bool Is_Tunnel_Set(IsometricTileTypeClass const * tile)
{
	if (tile == nullptr) {
		return false;
	}
	int const sb = tile->TileSetBaseID;
	auto in_set = [sb](IsometricTileType t) { return t != ISOTILE_INVALID && sb == int(t); };
	return in_set(IsometricTileTypeClass::Tunnels)
		|| in_set(IsometricTileTypeClass::TrackTunnels)
		|| in_set(IsometricTileTypeClass::DirtTunnels)
		|| in_set(IsometricTileTypeClass::DirtTrackTunnels)
		|| _strnicmp(tile->Filename, "dtunn", 5) == 0
		|| _strnicmp(tile->Filename, "tunnel", 6) == 0
		|| _strnicmp(tile->Filename, "tunnet", 6) == 0
		|| _strnicmp(tile->Filename, "tunnex", 6) == 0;
}


static bool Is_Tunnel_Skirt(IsometricTileTypeClass const * tile, int subtile, bool snow)
{
	if (!Is_Tunnel_Set(tile)) {
		return false;
	}
	LandType const land = tile->Land_Type(subtile);
	if (land != LAND_ROCK && land != LAND_TUNNEL && land != LAND_CLEAR && land != LAND_ROUGH) {
		return false;
	}
	void const * const img = tile->Get_Image_Data();
	if (img == nullptr) {
		return false;
	}
	IsoTileSet const * const set = static_cast<IsoTileSet const *>(img);
	if (subtile < 0 || subtile >= set->Tile_Count()) {
		return false;
	}
	IsoTileRecord const * const record = set->Fetch_Record_Pointer(subtile);
	if (record == nullptr || record->RampType != 0 || record->Height != 0 || record->IsHasExtraData != 0) {
		return false;
	}
	return GpuTerrain_Is_Pure_Snow_Tunnel_Skirt(
		reinterpret_cast<uint8_t const *>(record + 1),
		Lat_Group_Counts(LatBlend::CLEAR, snow));
}


/// The group a tile belongs to (LatBlend::NONE when it has none or its family is not blended here); piece is set for a transition piece.
static int Lat_Tile_Group(IsometricTileTypeClass const * tile, int subtile, bool snow, bool * piece = nullptr, int * base_group = nullptr)
{
	if (piece != nullptr) {
		*piece = false;
	}
	if (base_group != nullptr) {
		*base_group = LatBlend::CLEAR;
	}
	if (tile == nullptr) {
		return LatBlend::NONE;
	}
	LandType const land = tile->Land_Type(subtile);
	bool const open = (land == LAND_CLEAR || land == LAND_ROUGH);
	int const tile_id = int(tile->HeapID);
	int const generated = (tile_id >= _LatGenLow) ? LatGen_Family_Of_Tile(tile_id) : -1;
	if (generated >= 0) {
		LatGenFamily const & fam = LatGen_Family(generated);
		int const plain_g = (fam.PlainTile >= 0 && fam.PlainTile < IsometricTileTypes.Count())
			? Lat_Tile_Group(IsometricTileTypes[fam.PlainTile], 0, snow)
			: int(LatBlend::NONE);
		int const base_g = (fam.BaseTile >= 0 && fam.BaseTile < IsometricTileTypes.Count())
			? Lat_Tile_Group(IsometricTileTypes[fam.BaseTile], 0, snow)
			: int(LatBlend::CLEAR);
		if (fam.Slopes) {
			return (land == LAND_CLEAR || land == LAND_ROUGH || land == LAND_ROCK) ? plain_g : int(LatBlend::NONE);
		}
		bool const is_piece = tile_id > fam.First && tile_id < fam.First + LatGen::CASES;
		if (piece != nullptr) {
			*piece = is_piece;
		}
		if (base_group != nullptr && is_piece && base_g > LatBlend::CLEAR && base_g != plain_g) {
			*base_group = base_g;
		}
		return open ? plain_g : int(LatBlend::NONE);
	}
	int const sb = tile->TileSetBaseID;
	auto in_set = [sb](IsometricTileType t) { return t != ISOTILE_INVALID && sb == int(t); };
	if (open && in_set(IsometricTileTypeClass::ClearTile)) {
		return LatBlend::CLEAR;
	}
	if (snow && land == LAND_ICE && (in_set(IsometricTileTypeClass::Ice1Set) || in_set(IsometricTileTypeClass::Ice2Set) || in_set(IsometricTileTypeClass::Ice3Set))) {
		return LatBlend::CLEAR;
	}
	if (!snow && land != LAND_WATER && land != LAND_ROCK && (in_set(IsometricTileTypeClass::SwampTile) || in_set(IsometricTileTypeClass::WaterToSwampLat))) {
		return LatBlend::CLEAR;
	}
	if (Is_Tunnel_Skirt(tile, subtile, snow)) {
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


static int Lat_Cell_Group(int x, int y, bool snow, bool & piece, int * base_group = nullptr)
{
	piece = false;
	if (base_group != nullptr) {
		*base_group = LatBlend::CLEAR;
	}
	Cell const c(x, y);
	if (!Map.Is_Valid(c)) {
		return LatBlend::NONE;
	}
	if (!Map.In_Radar(c)) {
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
	return Lat_Cached_Tile_Group(int(cc.ITType), IsometricTileTypes[type], none ? 0 : int(cc.SubTile), snow, &piece, base_group);
}


/*
 * Is a tile of no ground class natural ground all the same: rock (cliffs, rock slopes) or beach, or in the snow
 * theatre the snow on ice land and the dirt road and trail pieces? A snow trail piece is mostly the snow round its
 * ruts; drawn untouched beside snow that takes the plain ground's tint and drift, its snow showed as a lighter or
 * darker diamond, a saw-tooth along every trail (owner picture 15 of 2026-12-05). As natural ground it takes the
 * same tint, soil bleeding and drift as the snow beside it.
 */
static bool Ground_Natural(IsometricTileTypeClass const * tile, int subtile, bool snow)
{
	if (tile == nullptr) {
		return false;
	}
	LandType const land = tile->Land_Type(subtile);
	if (snow) {
		int const sb = tile->TileSetBaseID;
		auto in_set = [sb](IsometricTileType t) { return t != ISOTILE_INVALID && sb == int(t); };
		if (in_set(IsometricTileTypeClass::DirtRoadJunction) || in_set(IsometricTileTypeClass::DirtRoadCurve)
			|| in_set(IsometricTileTypeClass::DirtRoadStraight) || in_set(IsometricTileTypeClass::DirtRoadSlopes)) {
			return true;
		}
	}
	return land == LAND_ROCK || land == LAND_BEACH || land == LAND_TUNNEL || Is_Tunnel_Set(tile) || (snow && land == LAND_ICE);
}


enum GroundTone
{
	TONE_NONE = 0,		// A class of its own, water, a road: the class tables and the field decide.
	TONE_DRIFT,			// Natural ground the terrain pass draws as a shore or a crystal cliff: the macro drift only.
	TONE_PLAIN			// Natural ground of no class, drawn as kind KIND_FIRST: tint, soil bleeding and drift as plain ground.
};

static constexpr int GROUND_KIND_TONE = 16;		// Ground_Cell_Kind: the GroundTone is above the class, times this.

/// The ground class the terrain pass gives this cell's diamond (GROUND_NONE where it draws water) and, for a cell of
/// no class, what the ground field holds for it as the tile walk draws its tile (a GroundTone times GROUND_KIND_TONE).
static int Ground_Cell_Kind(int x, int y, bool snow)
{
	Cell const c(x, y);
	if (!Map.Is_Valid(c)) {
		return GROUND_NONE;
	}
	CellClass const & cc = Map[c];
	if (cc.Land_Type() == LAND_WATER || Water_Tile_Is_Water(cc, nullptr)) {
		return GROUND_NONE;
	}
	bool const none = (cc.ITType == ISOTILE_NONE);
	int const type = none ? int(TILE_CLEAR) : int(cc.ITType);
	if (type < 0 || type >= IsometricTileTypes.Count()) {
		return GROUND_NONE;
	}
	IsometricTileTypeClass const * const tile = IsometricTileTypes[type];
	int const subtile = none ? 0 : int(cc.SubTile);
	int const gclass = Ground_Class(tile, subtile, snow, int(cc.ITType));
	if (gclass != GROUND_NONE || none || !Ground_Natural(tile, subtile, snow)) {
		return gclass;
	}
	size_t const i = size_t(x) + size_t(y) * size_t(FIELD_N);
	bool const shore = !snow && i < _WaterShore.size() && _WaterShore[i] != 0;
	return ((shore || Is_Crystal_Cliff(tile)) ? TONE_DRIFT : TONE_PLAIN) * GROUND_KIND_TONE;
}


static int Ground_Cell_Class(int x, int y, bool snow)
{
	return Ground_Cell_Kind(x, y, snow) % GROUND_KIND_TONE;
}


/// Is the cell a stock slope or placed slope set of open/rock land, which the blend draws on (read from the map)?
static bool Lat_Slope_Cell(int x, int y)
{
	Cell const c(x, y);
	if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
		return false;
	}
	CellClass const & cc = Map[c];
	if (cc.Ramp == RAMP_NONE || cc.ITType == ISOTILE_NONE || int(cc.ITType) < 0 || int(cc.ITType) >= IsometricTileTypes.Count()) {
		return false;
	}
	IsometricTileTypeClass const * const tile = IsometricTileTypes[int(cc.ITType)];
	bool ramp_set = false;
	LandType const land = tile->Land_Type(int(cc.SubTile));
	return Lat_Stock_Slope(tile, ramp_set) && (land == LAND_CLEAR || land == LAND_ROUGH || land == LAND_ROCK);
}


/// Gives the cells of row ny their slope bits from the slope flags of the rows round it.
static void Lat_Slope_Near_Row(int ny)
{
	if (ny < 0 || ny >= FIELD_N || _LatSlopeNear.size() != size_t(FIELD_N) * size_t(FIELD_N)) {
		return;
	}
	if (_LatSlopeRowSum.size() == size_t(FIELD_N)) {
		int near_sum = _LatSlopeRowSum[size_t(ny)];
		if (ny > 0) near_sum += _LatSlopeRowSum[size_t(ny - 1)];
		if (ny + 1 < FIELD_N) near_sum += _LatSlopeRowSum[size_t(ny + 1)];
		if (near_sum == 0) {
			std::memset(&_LatSlopeNear[size_t(ny) * size_t(FIELD_N)], 0, size_t(FIELD_N));
			return;
		}
	}
	for (int x = 0; x < FIELD_N; ++x) {
		int around = 0;
		for (int k = 0; k < 8; ++k) {
			int const ax = x + LatBlend::SLOPE_NEAR_DX[k];
			int const ay = ny + LatBlend::SLOPE_NEAR_DY[k];
			if (ax >= 0 && ay >= 0 && ax < FIELD_N && ay < FIELD_N && _LatIsSlope[size_t(ax) + size_t(ay) * size_t(FIELD_N)] != 0) {
				around |= 1 << k;
			}
		}
		_LatSlopeNear[size_t(x) + size_t(ny) * size_t(FIELD_N)] = uint8_t(around);
	}
}


/// Reads which cells of row y are stock slopes, and gives the row before it (whose neighbours are all read now) its slope bits.
static void Lat_Slope_Row(int y)
{
	size_t const cells = size_t(FIELD_N) * size_t(FIELD_N);
	if (_LatSlopeNear.size() != cells || _LatIsSlope.size() != cells || _LatSlopeRowSum.size() != size_t(FIELD_N)) {
		_LatSlopeNear.assign(cells, uint8_t(0));
		_LatIsSlope.assign(cells, uint8_t(0));
		_LatSlopeRowSum.assign(size_t(FIELD_N), uint16_t(0));
	}
	uint16_t row_sum = 0;
	size_t const row_off = size_t(y) * size_t(FIELD_N);
	for (int x = 0; x < FIELD_N; ++x) {
		uint8_t const s = Lat_Slope_Cell(x, y) ? 1 : 0;
		_LatIsSlope[row_off + size_t(x)] = s;
		row_sum += s;
	}
	_LatSlopeRowSum[size_t(y)] = row_sum;
	Lat_Slope_Near_Row(y > 0 ? y - 1 : FIELD_N - 1);
}


/// Reads one row's ground groups into the coverage map and notes the row when a cell changed.
static void Lat_Scan_Row(int y)
{
	Lat_Slope_Row(y);
	for (int x = 0; x < FIELD_N; ++x) {
		bool piece = false;
		int base_group = LatBlend::CLEAR;
		int const lg = Lat_Cell_Group(x, y, _TibSnow, piece, &base_group);
		// Water, and a cell past the map, cannot be read.
		int stand_in = LatBlend::NONE;
		unsigned looks = 0;
		Cell const c(x, y);
		if (lg == LatBlend::NONE && Map.Is_Valid(c) && Map.In_Radar(c) && Map[c].Land_Type() != LAND_WATER) {
			stand_in = Lat_Stand_In(Map[c], _TibSnow, looks);
		}
		LatPiece const * const lp = (lg != LatBlend::NONE && piece) ? Lat_Piece(Map[Cell(x, y)], lg, _TibSnow, base_group) : nullptr;
		// A piece whose art cannot be read counts as all family ground.
		if (_LatCover.Set_Cell(x, y, lg, piece, lp != nullptr ? lp->Slot : 0, lp != nullptr ? lp->Cover : 255, stand_in, looks, base_group)) {
			_LatScanRows[0] = std::min(_LatScanRows[0], y);
			_LatScanRows[1] = std::max(_LatScanRows[1], y);
		}
	}
}


/// Reads one row's bits (bit 0 Tiberium, above it the ground class); true when the row differs from what was last seen.
static bool Tib_Scan_Row(int y)
{
	uint32_t h = 2166136261u;
	uint32_t hv = 2166136261u;
	for (int x = 0; x < FIELD_N; ++x) {
		int const kind = Ground_Cell_Kind(x, y, _TibSnow);
		uint8_t const b = uint8_t(Tib_Cell_Bit(x, y) | ((kind % GROUND_KIND_TONE) << 1) | ((kind / GROUND_KIND_TONE) << 5));
		_TibBits[size_t(x) + size_t(y) * size_t(FIELD_N)] = b;
		h = (h ^ (uint32_t(b) + 1u)) * 16777619u;
		hv = (hv ^ (uint32_t(b >> 1) + 1u)) * 16777619u;
	}
	bool const changed = (h != _TibRowSig[size_t(y)]);
	_TibRowSig[size_t(y)] = h;
	if (hv != _VarRowSig[size_t(y)]) {
		_VarRowSig[size_t(y)] = hv;
		_VarRows[0] = std::min(_VarRows[0], y);
		_VarRows[1] = std::max(_VarRows[1], y);
	}
	return changed;
}


static constexpr bool Var_Field_Holds_Every_Class(void)
{
	for (GpuGroundLook::VarClass const & v : GpuGroundLook::VAR) {
		float const most = GpuGroundLook::VAR_FIELD_RANGE / GroundVar::MACRO_PEAK;
		if (v.Bright > most || v.Sat > most || v.Hue > most) {
			return false;
		}
	}
	return true;
}
static_assert(Var_Field_Holds_Every_Class(), "VAR_FIELD_RANGE must hold every class's macro swing at the drift's peak");
static_assert(SunShadow::FALL_PIECE_BASE == int(GpuGroundLook::WATER_PIECE_CODE) && SunShadow::FALL_SHORE_BASE == int(GpuGroundLook::SHORE_FALL_CODE),
	"the water piece kind codes are written by sunshadow.h Fall_Piece_Code and Fall_Shore_Code");
static_assert(GpuWaterLook::SHORE_EXTRA_CODE > 17.0f && GpuWaterLook::SHORE_EXTRA_PIECE_CODE + 7.0f < GpuSurfaceLook::PAVE_CODE
	&& SunShadow::FALL_ENDS_OPEN_LEFT + SunShadow::FALL_ENDS_OPEN_RIGHT == 6,
	"the kinds of extra images standing in water (18 .. 29) lie between the ground classes and wet pavement, clear of the water pieces'");


/// Writes the macro drift of the rows whose ground classes changed (every row on a new map) into the field's second
/// square: the map's drift at each cell (GroundVar::Macro_Drift) times the swing of the cell's class, 128 none. The
/// shader reads it there and evaluates no noise for it.
static void Var_Update_Field(void)
{
	if (!_VarSeedKnown || _VarSeed != _GvarSeed) {
		_VarSeedKnown = true;
		_VarSeed = _GvarSeed;
		_VarRows[0] = 0;
		_VarRows[1] = FIELD_N - 1;
	}
	if (_VarRows[1] < _VarRows[0]) {
		return;
	}
	float const unit = 127.0f / GpuGroundLook::VAR_FIELD_RANGE;
	for (int y = _VarRows[0]; y <= _VarRows[1]; ++y) {
		for (int x = 0; x < FIELD_N; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(FIELD_N);
			int const gclass = std::min(int((_TibBits[i] >> 1) & 15u), int(GROUND_CLASS_COUNT) - 1);
			// Natural ground of no class drifts as the clear ground beside it does.
			GpuGroundLook::VarClass const & var = GpuGroundLook::VAR[(_TibBits[i] >> 5) != TONE_NONE ? int(GROUND_CLEAR) : gclass];
			uint8_t * const vx = &_VarField[i * 4u];
			vx[0] = vx[1] = vx[2] = uint8_t(128);
			vx[3] = uint8_t(255);
			if (var.Bright <= 0.0f && var.Sat <= 0.0f && var.Hue <= 0.0f) {
				continue;
			}
			float d[3];
			GroundVar::Macro_Drift(_GvarSeed, float(x) + 0.5f, float(y) + 0.5f, GpuGroundLook::VAR_MACRO_NEAR, GpuGroundLook::VAR_MACRO_FAR, GpuGroundLook::VAR_MACRO_FAR_SHARE, d);
			vx[0] = uint8_t(128 + std::lround(std::clamp(d[0] * var.Bright * unit, -127.0f, 127.0f)));
			vx[1] = uint8_t(128 + std::lround(std::clamp(d[1] * var.Sat * unit, -127.0f, 127.0f)));
			vx[2] = uint8_t(128 + std::lround(std::clamp(d[2] * var.Hue * unit, -127.0f, 127.0f)));
		}
	}
	_VarUploadRows[0] = std::min(_VarUploadRows[0], _VarRows[0]);
	_VarUploadRows[1] = std::max(_VarUploadRows[1], _VarRows[1]);
	_VarRows[0] = INT_MAX;
	_VarRows[1] = INT_MIN;
}


/// The field from the bits: each Tiberium cell stamps 1 - d / TIB_REACH out to TIB_REACH cells (max of overlaps)
/// into R; G, B and A hold each cell's own class shares.
static void Tib_Build_Field(void)
{
	int const n = FIELD_N;
	std::fill(_TibField.begin(), _TibField.end(), uint8_t(0));
	for (size_t i = 0; i < _TibBits.size(); ++i) {
		int const gclass = std::min(int((_TibBits[i] >> 1) & 15u), int(GROUND_CLASS_COUNT) - 1);
		int const tone = int(_TibBits[i] >> 5);
		uint8_t * px = &_TibField[i * 4u];
		px[1] = (tone == TONE_PLAIN) ? uint8_t(255) : uint8_t(std::clamp(GpuGroundLook::CLASSES[gclass].Plain, 0.0f, 1.0f) * 255.0f + 0.5f);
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
		_VarField.assign(count * 4u, 0);
		_VarRowSig.assign(size_t(n), 0u);
		_VarSeedKnown = false;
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
		std::memset(_LatScoresValid, 0, sizeof(_LatScoresValid));
		for (int y = 0; y < n; ++y) {
			Tib_Scan_Row(y);
			if (_LatScanFor) {
				Lat_Scan_Row(y);
			}
		}
		if (_LatScanFor) {
			Lat_Slope_Near_Row(n - 1);	// The last row's slope bits, now that every row is read.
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
			_LatScanPass += (_LatScan == 0) ? 1u : 0u;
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
	Var_Update_Field();
	if (_TibDirty && frame_number - _TibLastBuild >= GpuGroundLook::TIB_MIN_FRAMES) {
		Tib_Build_Field();
		_TibDirty = false;
		_TibUpload = true;
		_TibLastBuild = frame_number;
	}
}


/*
 * Rain pools (rainpool.h, docs/gpu_weather_surfaces.md section 10): per map cell what it is for pooling
 * (flat bare ground, a flat dirt road piece, or nothing) and its height, read from the map and the ground
 * class bits; from them each cell's value when the pools are full. Read only while pools are wanted: a
 * sweep of POOL_ROWS_FIRST rows a frame when they start (after a new game, a load or dry weather), then
 * POOL_ROWS_PER_FRAME rows a frame to follow the map (paving, Tiberium growth, a changed height). A row
 * whose cells changed has the values of the rows within reach of it made again. Render-only.
 */
static int const POOL_ROWS_FIRST = 24;
static int const POOL_ROWS_PER_FRAME = 8;
static std::vector<uint8_t> _PoolKind;
static std::vector<int8_t> _PoolHeight;
static std::vector<uint32_t> _PoolRowSig;
static std::vector<uint8_t> _PoolRowDirty;
static RainPool::Easer _PoolEaser;
static int _PoolScan = 0;
static int _PoolSweepLeft = 0;			// Rows left of the first sweep (0: the field is current).
static bool _PoolStale = true;
static int _PoolFrame = -1;


static void Pool_Scan_Row(int y)
{
	int const n = FIELD_N;
	uint32_t h = 2166136261u;
	for (int x = 0; x < n; ++x) {
		size_t const i = size_t(x) + size_t(y) * size_t(n);
		uint8_t kind = RainPool::KIND_NONE;
		int8_t height = RainPool::NO_HEIGHT;
		Cell const c(x, y);
		if (Map.Is_Valid(c)) {
			CellClass const & cc = Map[c];
			height = int8_t(std::clamp(int(cc.Height), -100, 100));
			if (cc.Ramp == 0 && cc.Land_Type() != LAND_WATER && (_TibBits[i] & 1u) == 0) {
				int const gclass = int((_TibBits[i] >> 1) & 15u);
				if (gclass == GROUND_CLEAR || gclass == GROUND_PLAIN || gclass == GROUND_ROUGH || gclass == GROUND_LAT_ROUGH) {
					kind = RainPool::KIND_GROUND;
				} else if (gclass == GROUND_NONE && cc.Is_Tile_Dirt_Road()) {
					kind = RainPool::KIND_DIRT_ROAD;
				}
			}
		}
		_PoolKind[i] = kind;
		_PoolHeight[i] = height;
		h = (h ^ (uint32_t(kind) + (uint32_t(uint8_t(height)) << 8) + 1u)) * 16777619u;
	}
	if (h != _PoolRowSig[size_t(y)]) {
		_PoolRowSig[size_t(y)] = h;
		for (int r = std::max(y - RainPool::ROWS, 0); r <= std::min(y + RainPool::ROWS, n - 1); ++r) {
			_PoolRowDirty[size_t(r)] = 1;
		}
	}
}


/// Steps how full the rain pools are and keeps their field current while there are any.
static void Pool_Update(GpuTerrainView const & view)
{
	int const n = FIELD_N;
	size_t const count = size_t(n) * size_t(n);
	float const wet = std::clamp(view.PaveWet, 0.0f, 1.0f);
	float const rain = std::clamp(view.PaveRain, 0.0f, 1.0f);
	RainPool::Step(_PoolEaser, wet, rain, view.FrameNumber);
	bool const wanted = _GroundOn && !view.SnowTheatre && _TibBits.size() == count && (_PoolEaser.Level > 0.0f || RainPool::Target(wet, rain) > 0.0f);
	if (view.FrameNumber < _PoolFrame) {
		_PoolStale = true;	// A new game or a load.
	}
	_PoolFrame = view.FrameNumber;
	if (!wanted) {
		_PoolStep = 0;
		_PoolStale = true;
		return;
	}
	if (_PoolKind.size() != count) {
		_PoolKind.assign(count, RainPool::KIND_NONE);
		_PoolHeight.assign(count, RainPool::NO_HEIGHT);
		_PoolValue.assign(count, 0);
		_PoolRowSig.assign(size_t(n), 0u);
		_PoolRowDirty.assign(size_t(n), 0);
		_PoolStale = true;
	}
	if (_PoolStale) {
		_PoolStale = false;
		_PoolSweepLeft = n;
		_PoolScan = 0;
	}
	int const rows = (_PoolSweepLeft > 0) ? POOL_ROWS_FIRST : POOL_ROWS_PER_FRAME;
	for (int k = 0; k < rows; ++k) {
		Pool_Scan_Row(_PoolScan);
		_PoolScan = (_PoolScan + 1) % n;
	}
	bool const swept = _PoolSweepLeft > 0 && _PoolSweepLeft <= rows;
	_PoolSweepLeft = std::max(_PoolSweepLeft - rows, 0);
	for (int y = 0; y < n; ++y) {
		if (_PoolRowDirty[size_t(y)] == 0) {
			continue;
		}
		_PoolRowDirty[size_t(y)] = 0;
		for (int x = 0; x < n; ++x) {
			_PoolValue[size_t(x) + size_t(y) * size_t(n)] = RainPool::Potential(_PoolKind.data(), _PoolHeight.data(), n, x, y);
		}
	}
	if (swept) {
		int ground = 0;
		int road = 0;
		int pooled = 0;
		for (size_t i = 0; i < count; ++i) {
			ground += (_PoolKind[i] == RainPool::KIND_GROUND) ? 1 : 0;
			road += (_PoolKind[i] == RainPool::KIND_DIRT_ROAD) ? 1 : 0;
			pooled += (_PoolValue[i] >= 128) ? 1 : 0;
		}
		DebugString("[RAINPOOL] flat bare ground %d cells, dirt road %d, of them %d hold a pool in a downpour\n", ground, road, pooled);
	}
	_PoolStep = RainPool::Level_Step(_PoolEaser.Level);
}


/// Records the open ground diamond a cell drew this frame (atlas position, ground class), or the group it stands in for (open false).
static void Lat_Set_Cell(int x, int y, int atlas_x, int atlas_y, int ground_class, bool open, int * box = _LatBox, bool pure = false)
{
	if (_LatField.empty() || x < 0 || y < 0 || x >= FIELD_N || y >= FIELD_N) {
		return;
	}
	size_t const at = size_t(x) + size_t(y) * size_t(FIELD_N);
	uint16_t * px = &_LatField[at * 4u];
	uint16_t const o0 = px[0], o1 = px[1], o2 = px[2], o3 = px[3];
	if (!open || atlas_x >= LatBlend::ATLAS_LIMIT || atlas_y >= LatBlend::ATLAS_LIMIT) {
		LatBlend::Pack_Closed(_LatCover.Stand_In(x, y), px);
	} else {
		LatBlend::Pack(atlas_x, atlas_y, ground_class, _LatCover.Group(x, y), _LatCover.Piece(x, y), _LatCover.Slot(x, y), px,
			at < _LatSlopeNear.size() ? _LatSlopeNear[at] : 0, pure, _LatCover.Base_Group(x, y));
	}
	if (px[0] != o0 || px[1] != o1 || px[2] != o2 || px[3] != o3) {
		box[0] = std::min(box[0], x);
		box[1] = std::min(box[1], y);
		box[2] = std::max(box[2], x);
		box[3] = std::max(box[3], y);
	}
}


/// A stock or generated slope the blend draws on: its group and light box at (box_x, box_y), `top` rows above the diamond.
static void Lat_Set_Slope_Cell(int x, int y, int box_x, int box_y, int top, int ground_class, int * box, int group = LatBlend::CLEAR)
{
	if (_LatField.empty() || x < 0 || y < 0 || x >= FIELD_N || y >= FIELD_N || box_x >= LatBlend::ATLAS_LIMIT || box_y >= LatBlend::ATLAS_LIMIT) {
		return;
	}
	uint16_t * px = &_LatField[(size_t(x) + size_t(y) * size_t(FIELD_N)) * 4u];
	uint16_t const o0 = px[0], o1 = px[1], o2 = px[2], o3 = px[3];
	LatBlend::Pack_Slope(box_x, box_y, top, ground_class, px, group);
	if (px[0] != o0 || px[1] != o1 || px[2] != o2 || px[3] != o3) {
		box[0] = std::min(box[0], x);
		box[1] = std::min(box[1], y);
		box[2] = std::max(box[2], x);
		box[3] = std::max(box[3], y);
	}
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
	bool const var_rows = _VarUploadRows[1] >= _VarUploadRows[0];
	if ((!_TibUpload && !var_rows) || _TibField.empty()) {
		return;
	}
	if (!bgfx::isValid(_TibFieldTex)) {
		// Two squares side by side: the class shares, then the macro drift.
		_TibFieldTex = bgfx::createTexture2D(uint16_t(FIELD_N * 2), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_TibUpload = true;
		_VarUploadRows[0] = 0;
		_VarUploadRows[1] = FIELD_N - 1;
	}
	if (bgfx::isValid(_TibFieldTex)) {
		if (_TibUpload) {
			bgfx::updateTexture2D(_TibFieldTex, 0, 0, 0, 0, uint16_t(FIELD_N), uint16_t(FIELD_N),
				bgfx::copy(_TibField.data(), uint32_t(_TibField.size())));
			_TibUpload = false;
		}
		if (_VarUploadRows[1] >= _VarUploadRows[0] && !_VarField.empty()) {
			int const y0 = _VarUploadRows[0];
			int const rows = _VarUploadRows[1] - y0 + 1;
			bgfx::updateTexture2D(_TibFieldTex, 0, 0, uint16_t(FIELD_N), uint16_t(y0), uint16_t(FIELD_N), uint16_t(rows),
				bgfx::copy(&_VarField[size_t(y0) * size_t(FIELD_N) * 4u], uint32_t(rows) * uint32_t(FIELD_N) * 4u));
			_VarUploadRows[0] = INT_MAX;
			_VarUploadRows[1] = INT_MIN;
		}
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


/*
 * Contact darkening (contactfield.h; docs/gpu_material_maps.md, "Contact darkening"), in place of the darkening above
 * once its field is ready. The ground reference holds CellClass::Get_Height at four points a cell side (the
 * playable and soft-edge cells, as the occluder map's ground; void elsewhere); what casts comes from it (the top edges
 * of cliffs) and from the occluder map (walls from A, structure bodies from R above B, so a structure counts exactly
 * while the light pass sees it). Kept current from the occluder map's changed cells: the inputs at once, the bake of
 * the field the whole map on the first fill and CONTACT_BAND_CELLS cells of rows a frame after it. Main thread only.
 * Uploaded as RGBA8 4 texels a cell side (R contact, G the darkening field above at that point for the scatter fade,
 * B the texel's kind for ContactDebug) and the reference as R16 (height code, 0 where void).
 */
static ContactField::Field _Contact;
static bgfx::TextureHandle _ContactTex = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _GroundRefTex = BGFX_INVALID_HANDLE;
static int _ContactPend[4] = { 0, 0, 0, 0 };		// Cells x0, y0, x1, y1 (exclusive) waiting for the bake.
static bool _ContactReady = false;
static int _ContactFrame = -1;

static void Contact_Bake_Rows(int cx0, int cy0, int cx1, int cy1)
{
	namespace CF = ContactField;
	int const N = _Contact.Cells;
	CF::Contact(_Contact, std::max(0, cx0 - 1), std::max(0, cy0 - 1), std::min(N - 1, cx1 + 1), std::min(N - 1, cy1 + 1));
	int const tx0 = cx0 * CF::TEXELS;
	int const ty0 = cy0 * CF::TEXELS;
	int const tw = (cx1 - cx0 + 1) * CF::TEXELS;
	int const th = (cy1 - cy0 + 1) * CF::TEXELS;
	bgfx::Memory const * mem = bgfx::alloc(uint32_t(tw) * uint32_t(th) * 4u);
	bool const ao = !_AoField.empty();
	for (int y = 0; y < th; ++y) {
		uint8_t * row = mem->data + size_t(y) * size_t(tw) * 4u;
		int const ty = ty0 + y;
		float const ay = (float(ty) + 0.5f) / float(CF::TEXELS) - 0.5f;
		int const ay0 = int(std::floor(ay));
		float const fy = ay - float(ay0);
		int const ya = std::clamp(ay0, 0, N - 1);
		int const yb = std::clamp(ay0 + 1, 0, N - 1);
		for (int x = 0; x < tw; ++x) {
			int const tx = tx0 + x;
			uint8_t * px = row + size_t(x) * 4u;
			px[0] = CF::Blurred(_Contact, tx, ty);
			px[1] = 0;
			if (ao) {
				// The darkening field above at this point, as the shader's bilinear read of it gives it.
				float const ax = (float(tx) + 0.5f) / float(CF::TEXELS) - 0.5f;
				int const ax0 = int(std::floor(ax));
				float const fx = ax - float(ax0);
				int const xa = std::clamp(ax0, 0, N - 1);
				int const xb = std::clamp(ax0 + 1, 0, N - 1);
				float const top = float(_AoField[size_t(ya) * N + xa]) * (1.0f - fx) + float(_AoField[size_t(ya) * N + xb]) * fx;
				float const bot = float(_AoField[size_t(yb) * N + xa]) * (1.0f - fx) + float(_AoField[size_t(yb) * N + xb]) * fx;
				px[1] = uint8_t(std::clamp(top * (1.0f - fy) + bot * fy + 0.5f, 0.0f, 255.0f));
			}
			px[2] = uint8_t(CF::Texel_Kind(_Contact, tx, ty) * 85);
			px[3] = 255;
		}
	}
	bgfx::updateTexture2D(_ContactTex, 0, 0, uint16_t(tx0), uint16_t(ty0), uint16_t(tw), uint16_t(th), mem);
}

static void Contact_Update_Field(int frame)
{
	namespace CF = ContactField;
	namespace ML = GpuMaterialLook;
	int const N = FIELD_N;
	uint16_t const * occ = GpuLight_Occluders();
	uint16_t const * gnd = GpuLight_Ground_Occluders();
	uint16_t const * low = GpuLight_Low_Occluders();
	if (occ == nullptr || gnd == nullptr || low == nullptr || !GpuLight_Get_Occluder_Texture(nullptr)) {
		return;
	}
	bool const all = _Contact.Cells != N;		// First use, or after a release: every cell.
	if (all) {
		CF::Resize(_Contact, N);
	}
	if (!bgfx::isValid(_ContactTex)) {
		_ContactTex = bgfx::createTexture2D(uint16_t(N * CF::TEXELS), uint16_t(N * CF::TEXELS), false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_GroundRefTex = bgfx::createTexture2D(uint16_t(N * CF::TEXELS), uint16_t(N * CF::TEXELS), false, 1, bgfx::TextureFormat::R16,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_ContactReady = false;
	}
	// A new game or a load: the whole field again before it is shown.
	if (frame < _ContactFrame) {
		_ContactReady = false;
	}
	_ContactFrame = frame;
	int ch[4] = { 0, 0, N, N };
	bool const changed = GpuLight_Take_Occluders_Changed(ch);
	if (all) {
		ch[0] = 0;
		ch[1] = 0;
		ch[2] = N;
		ch[3] = N;
	}
	if (changed || all) {
		int const sx = CF::Side(_Contact);
		for (int y = ch[1]; y < ch[3]; ++y) {
			for (int x = ch[0]; x < ch[2]; ++x) {
				size_t const ci = size_t(y) * N + size_t(x);
				Cell const c(x, y);
				bool const in = Map.Is_Valid(c) && Map.In_Radar(c);
				for (int ty = 0; ty < CF::TEXELS; ++ty) {
					for (int tx = 0; tx < CF::TEXELS; ++tx) {
						uint16_t code = CF::VOID_CODE;
						if (in) {
							Point2D const at(int(CF::TEXEL_LEPTONS) * tx + int(CF::TEXEL_LEPTONS) / 2, int(CF::TEXEL_LEPTONS) * ty + int(CF::TEXEL_LEPTONS) / 2);
							int const h = std::clamp(int(Map[c].Get_Height(at)), 0, 4000);
							code = uint16_t(float(h) * CF::CODE);
						}
						_Contact.Ground[size_t(y * CF::TEXELS + ty) * size_t(sx) + size_t(x * CF::TEXELS + tx)] = code;
					}
				}
				uint8_t kind = CF::KIND_GROUND;
				uint16_t raise = 0;
				if (low[ci] > 0) {
					kind = CF::KIND_WALL;
					raise = low[ci];
				} else if (occ[ci] > gnd[ci] + uint16_t(CF::CODE)) {
					kind = CF::KIND_BODY;
					raise = uint16_t(occ[ci] - gnd[ci]);
				}
				_Contact.Kind[ci] = in ? kind : CF::KIND_GROUND;
				_Contact.Raise[ci] = in ? raise : 0;
			}
		}
		// What casts changes up to a cell round (the cliff test looks across the border).
		CF::Occluders(_Contact, std::max(0, ch[0] - 1), std::max(0, ch[1] - 1), std::min(N - 1, ch[2]), std::min(N - 1, ch[3]));
		int const rx0 = ch[0] * CF::TEXELS;
		int const ry0 = ch[1] * CF::TEXELS;
		int const rw = (ch[2] - ch[0]) * CF::TEXELS;
		int const rh = (ch[3] - ch[1]) * CF::TEXELS;
		bgfx::Memory const * mem = bgfx::alloc(uint32_t(rw) * uint32_t(rh) * 2u);
		uint16_t * dst = reinterpret_cast<uint16_t *>(mem->data);
		for (int y = 0; y < rh; ++y) {
			for (int x = 0; x < rw; ++x) {
				uint16_t const g = _Contact.Ground[size_t(ry0 + y) * size_t(sx) + size_t(rx0 + x)];
				dst[size_t(y) * size_t(rw) + size_t(x)] = (g == CF::VOID_CODE) ? 0 : g;
			}
		}
		bgfx::updateTexture2D(_GroundRefTex, 0, 0, uint16_t(rx0), uint16_t(ry0), uint16_t(rw), uint16_t(rh), mem);
		// The field changes as far as the search reaches, the blur and the darkening field's own spread (the G copy).
		int const m = std::max((CF::REACH + CF::TEXELS - 1) / CF::TEXELS + 1, ML::AO_STEPS + 2);
		int const p0 = std::max(0, ch[0] - m);
		int const p1 = std::max(0, ch[1] - m);
		int const p2 = std::min(N, ch[2] + m);
		int const p3 = std::min(N, ch[3] + m);
		if (_ContactPend[0] >= _ContactPend[2] || _ContactPend[1] >= _ContactPend[3]) {
			_ContactPend[0] = p0;
			_ContactPend[1] = p1;
			_ContactPend[2] = p2;
			_ContactPend[3] = p3;
		} else {
			_ContactPend[0] = std::min(_ContactPend[0], p0);
			_ContactPend[1] = std::min(_ContactPend[1], p1);
			_ContactPend[2] = std::max(_ContactPend[2], p2);
			_ContactPend[3] = std::max(_ContactPend[3], p3);
		}
	}
	if (_ContactPend[0] >= _ContactPend[2] || _ContactPend[1] >= _ContactPend[3]) {
		return;
	}
	int const width = _ContactPend[2] - _ContactPend[0];
	int rows = _ContactPend[3] - _ContactPend[1];
	if (_ContactReady) {
		rows = std::clamp(ML::CONTACT_BAND_CELLS / std::max(width, 1), 1, rows);
	}
	Contact_Bake_Rows(_ContactPend[0], _ContactPend[1], _ContactPend[2] - 1, _ContactPend[1] + rows - 1);
	if (!_ContactReady) {
		DebugString("[CONTACT] whole field baked: cells %d,%d..%d,%d, frame %d\n", _ContactPend[0], _ContactPend[1], _ContactPend[2], _ContactPend[1] + rows, frame);
	}
	_ContactPend[1] += rows;
	_ContactReady = true;
}


/// ContactDebug's texture for the terrain pass's stage 6 (1 the ground reference, else the field).
static bgfx::TextureHandle Contact_Stage_Texture(int debug)
{
	return (debug == 1) ? _GroundRefTex : _ContactTex;
}

/// Storm level and grass phase, stepped over game frames (both hold still while the game is paused).
static void Ground_Step(GpuTerrainView const & view)
{
	float const clock = view.WaterClock;
	float const previous = _GroundClock;
	// A new game, a load or a jump of the clock: the phase starts again from the clock itself, so it never depends on which frame was drawn first.
	bool const restart = _GroundFrame < 0 || view.FrameNumber < _GroundFrame || GroundVar::Clock_Restarts(previous, clock);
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
		_GroundStorm += (target - _GroundStorm) * (1.0f - std::exp(-(classic ? dc : std::max(clock - previous, 0.0f)) / 90.0f));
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
	int const generated = (int(tile->HeapID) >= _LatGenLow) ? LatGen_Family_Of_Tile(int(tile->HeapID)) : -1;
	if (generated >= 0) {
		// A generated tile takes the class of the ground it is made of: its plain tile, or a stock piece of that ground.
		LatGenFamily const & family = LatGen_Family(generated);
		int const as = (int(tile->HeapID) == family.First || family.Slopes || family.PlainPieces < 0) ? family.PlainTile : family.PlainPieces + 1;
		if (as < 0 || as >= IsometricTileTypes.Count() || LatGen_Family_Of_Tile(as) >= 0) {
			return GROUND_NONE;
		}
		return Ground_Class_Keyed(IsometricTileTypes[as], 0, snow, as);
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
	if (!snow) {
		bool const is_crys = in_set(IsometricTileTypeClass::CrystalTile) || in_set(IsometricTileTypeClass::ClearToCrystalLat);
		bool const is_swamp = in_set(IsometricTileTypeClass::SwampTile) || in_set(IsometricTileTypeClass::WaterToSwampLat);
		if (is_crys || is_swamp) {
			return GpuTerrain_Classify_Green_Goo_Ground(is_crys, is_swamp, land, snow);
		}
	}
	if (Is_Tunnel_Skirt(tile, subtile, snow)) {
		return GROUND_CLEAR;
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
		if (in_set(IsometricTileTypeClass::BlueMoldTile) || in_set(IsometricTileTypeClass::ClearToBlueMoldLat)) return GROUND_MOLD;
		if (in_set(IsometricTileTypeClass::ClearToPaveLat)) return GROUND_LAT_PAVE;
		// The temperate "Ground 01 / 02" sets (file names DES01 and DES02) have no key in the theatre INI.
		if (_strnicmp(tile->Filename, "DES", 3) == 0) {
			return (land == LAND_ROUGH) ? GROUND_ROUGH : GROUND_PLAIN;
		}
	}
	return GROUND_NONE;
}


// The answer per tile type, kept until the tile types are loaded again: it is asked for every cell in view each frame.
static LiveSpan::Flags _CrystalCliffTiles;
static bool _CrystalCliffsPrepared = false;
static bool _CrystalCliffsAny = false;

// Pre-cached non-water green goop weights by resident ITType + subtile (invalidated alongside tile reloads).
static bool _GreenGooPrepared = false;
static bool _GreenGooAny = false;
static bool _GreenGooSnow = false;
static std::vector<int> _GreenGooSubOffset;
static std::vector<int> _GreenGooSubCount;
static std::vector<uint8_t> _GreenGooSubWeights;

static bool Is_Crystal_Cliff_Tile(IsometricTileTypeClass const * tile)
{
	if (tile == nullptr) {
		return false;
	}
	if (IsometricTileTypeClass::CrystalCliff != ISOTILE_INVALID && tile->TileSetBaseID == int(IsometricTileTypeClass::CrystalCliff)) {
		return true;
	}
	return _strnicmp(tile->Filename, "ccliff", 6) == 0 || _strnicmp(tile->Filename, "mcclif", 6) == 0;
}

/// Is the tile a Firestorm crystal cliff piece (the theatre's CrystalCliff set, or the map makers' MCClif pieces)?
static bool Is_Crystal_Cliff(IsometricTileTypeClass const * tile)
{
	if (tile == nullptr) {
		return false;
	}
	return _CrystalCliffTiles.Get(int(tile->HeapID), [tile] { return Is_Crystal_Cliff_Tile(tile); });
}


/// Is tile set `tile` one of the paved tile sets (tile index or subtile independent of dirt/ground markings)?
static bool Is_Paved_Set(IsometricTileTypeClass const * tile)
{
	if (tile == nullptr) {
		return false;
	}
	int const sb = tile->TileSetBaseID;
	auto in_set = [sb](IsometricTileType t) { return t != ISOTILE_INVALID && sb == int(t); };
	return in_set(IsometricTileTypeClass::PaveTile)
		|| in_set(IsometricTileTypeClass::MiscPaveTile)
		|| in_set(IsometricTileTypeClass::PavedRoads)
		|| in_set(IsometricTileTypeClass::PavedRoadEnds)
		|| in_set(IsometricTileTypeClass::PavedRoadSlopes)
		|| in_set(IsometricTileTypeClass::Medians);
}


/// The ground class of a tile (gputerrain.h GpuGroundClassId) from its tile set and land type.
static int Ground_Class(IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index)
{
	int const keyed = Ground_Class_Keyed(tile, subtile, snow, tile_index);
	if (keyed != GROUND_NONE || tile == nullptr) {
		return keyed;
	}
	// Paved tile sets keep LAND_ROUGH / LAND_CLEAR subtiles on shoulders/ends without bare dirt micro-grain.
	if (Is_Paved_Set(tile)) {
		return GROUND_NONE;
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
static void Grass_Fill_Params(float * out28)
{
	using GL = GpuGroundLook;
	bool const calm = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	float const p[28] = {
		GL::BLADE_SWAY_PX, GL::BLADE_SWAY_VARY, GL::BLADE_STORM_SWAY, calm ? 1.0f : 0.0f,
		GL::BLADE_SHEEN, GL::BLADE_SHEEN_LO, GL::BLADE_SHEEN_HI, GL::BLADE_SHEEN_NIGHT,
		GL::BLADE_DEPTH, GL::BLADE_DEPTH_MAX, GL::BLADE_CREST, 0.0f,
		GL::BLADE_WET_DARKEN, GL::BLADE_WET_SATURATE, GL::BLADE_WET_SHEEN, GL::BLADE_WET_SWAY,
		Options.GrassBlades ? GL::CLUMP_SIZE : 0.0f, GL::CLUMP_OUTWARD, GL::CLUMP_OWN, GL::CLUMP_WIND,
		GL::CLUMP_LIGHT, GL::CLUMP_GAP, GL::CLUMP_PHASE, GL::CLUMP_STORM,
		GL::CLUMP_DRY_SHARE, GL::CLUMP_DRY, GL::CLUMP_WILT, GL::CLUMP_BACKLIT
	};
	std::memcpy(out28, p, sizeof(p));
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
	if (Is_Tunnel_Set(tile)) {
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


/*
 * What the cell walk asks about a tile type and subtile, each answer kept once given until the tile types are
 * loaded again: the walk asks for every cell in view each frame, and the answers depend on the tile alone. A
 * band on a worker only reads them; a question not answered yet leaves its cell for the game thread.
 */
struct TileKind
{
	uint16_t Known = 0;		// A KIND_ bit for each answer held.
	bool Varies = false;	// Gvar_Varies.
	bool Crystal = false;	// Is_Crystal_Cliff.
	bool Natural = false;	// Ground_Natural.
	int8_t Class = 0;		// Ground_Class.
	int8_t LatGroup = 0;	// Lat_Tile_Group.
	int8_t LatBaseGroup = LatBlend::CLEAR;	// Optional background group for non-clear transition pieces (e.g. SandGreen).
	bool WaterPiece = false;	// Water_Piece_Tile.
	bool LatPiece = false;		// Lat_Tile_Group piece flag.
	bool SlopeBlend = false;	// Lat_Stock_Slope && open land.
	bool WaterTile = false;		// Water_Tile_Land == LAND_WATER.
	bool PavedTile = false;		// Road (non-dirt) or pavement tile.
	bool FallTile = false;		// Water_Is_Fall_Tile.
	bool WaterShoreCand = false;	// Water_Shore_Candidate or rock Water_Foot_Piece_Tile.
	bool RockCliff = false;		// Flat-Z rocky cliff diamond (CLIFF23..40, WCLIFF03/04/19/20/23/28).
};

enum : uint16_t { KIND_VARIES = 1, KIND_CLASS = 2, KIND_CRYSTAL = 4, KIND_NATURAL = 8, KIND_LAT = 16, KIND_WATER_PIECE = 32, KIND_SLOPE_BLEND = 64, KIND_SURFACE = 128, KIND_ROCK_CLIFF = 256 };

static constexpr int TILE_KIND_SUBTILES = 256;
static std::vector<std::unique_ptr<TileKind[]>> _TileKinds;		// By the cell's tile index (the last row: a cell with no tile).
static bool _TileKindsSnow = false;

/// The kept answers for a cell's tile index and subtile, or null: no row yet and may_create is false, or the
/// subtile is out of range.
static TileKind * Tile_Kind_Of(int tile_index, int subtile, bool snow, bool may_create)
{
	if (subtile < 0 || subtile >= TILE_KIND_SUBTILES) {
		return nullptr;
	}
	int const count = IsometricTileTypes.Count();
	size_t const row = size_t((tile_index >= 0 && tile_index < count) ? tile_index : count);
	if (_TileKindsSnow != snow || _TileKinds.size() != size_t(count) + 1u) {
		if (!may_create) {
			return nullptr;
		}
		_TileKinds.clear();
		_TileKinds.resize(size_t(count) + 1u);
		_TileKindsSnow = snow;
	}
	if (_TileKinds[row] == nullptr) {
		if (!may_create) {
			return nullptr;
		}
		_TileKinds[row] = std::make_unique<TileKind[]>(size_t(TILE_KIND_SUBTILES));
	}
	return &_TileKinds[row][size_t(subtile)];
}

static bool Kind_Varies(TileKind * kind, TerrainBand * band, IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index)
{
	if (kind != nullptr && (kind->Known & KIND_VARIES) != 0) {
		return kind->Varies;
	}
	if (band != nullptr) {
		band->Bailed = true;
		return false;
	}
	bool const answer = Gvar_Varies(tile, subtile, snow, tile_index);
	if (kind != nullptr) {
		kind->Varies = answer;
		kind->Known |= KIND_VARIES;
	}
	return answer;
}

static bool Kind_Surface(TileKind * kind, TerrainBand * band, IsometricTileTypeClass const * tile, CellClass const & cc, int subtile, bool & water, bool & paved, bool & fall, bool & shore_cand)
{
	if (kind != nullptr && (kind->Known & KIND_SURFACE) != 0) {
		water = kind->WaterTile;
		paved = kind->PavedTile;
		fall = kind->FallTile;
		shore_cand = kind->WaterShoreCand;
		return true;
	}
	if (band != nullptr) {
		band->Bailed = true;
		return false;
	}
	LandType const land = Water_Tile_Land(cc);
	water = (land == LAND_WATER);
	IsometricTileType const dirt_slopes = IsometricTileTypeClass::DirtRoadSlopes;
	bool const dirt = cc.Is_Tile_Dirt_Road()
		|| (dirt_slopes != ISOTILE_INVALID && cc.ITType >= dirt_slopes && cc.ITType < dirt_slopes + 8);
	int const sb = tile->TileSetBaseID;
	auto in_set = [sb](IsometricTileType t) { return t != ISOTILE_INVALID && sb == int(t); };
	bool const bridge_road = (in_set(IsometricTileTypeClass::BridgeSet) || in_set(IsometricTileTypeClass::TrainBridgeSet) || in_set(IsometricTileTypeClass::NarrowBridgeSet))
		&& (tile->Land_Type(subtile) == LAND_ROAD);
	paved = (tile->Land_Type(subtile) == LAND_ROAD && !dirt)
		|| Is_Paved_Set(tile)
		|| in_set(IsometricTileTypeClass::ClearToPaveLat)
		|| bridge_road;
	fall = Water_Is_Fall_Tile(cc);
	shore_cand = Water_Shore_Candidate(cc, land, (land != LAND_WATER) && fall)
		|| (land == LAND_ROCK && Water_Foot_Piece_Tile(cc));
	if (kind != nullptr) {
		kind->WaterTile = water;
		kind->PavedTile = paved;
		kind->FallTile = fall;
		kind->WaterShoreCand = shore_cand;
		kind->Known |= KIND_SURFACE;
	}
	return true;
}

static int Kind_Class(TileKind * kind, TerrainBand * band, IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index)
{
	if (kind != nullptr && (kind->Known & KIND_CLASS) != 0) {
		return kind->Class;
	}
	if (band != nullptr) {
		band->Bailed = true;
		return GROUND_NONE;
	}
	int const answer = Ground_Class(tile, subtile, snow, tile_index);
	if (kind != nullptr && answer >= -128 && answer <= 127) {
		kind->Class = int8_t(answer);
		kind->Known |= KIND_CLASS;
	}
	return answer;
}

static bool Kind_Crystal(TileKind * kind, TerrainBand * band, IsometricTileTypeClass const * tile)
{
	if (kind != nullptr && (kind->Known & KIND_CRYSTAL) != 0) {
		return kind->Crystal;
	}
	if (band != nullptr) {
		band->Bailed = true;
		return false;
	}
	bool const answer = Is_Crystal_Cliff(tile);
	if (kind != nullptr) {
		kind->Crystal = answer;
		kind->Known |= KIND_CRYSTAL;
	}
	return answer;
}

static bool Kind_Natural(TileKind * kind, TerrainBand * band, IsometricTileTypeClass const * tile, int subtile, bool snow)
{
	if (kind != nullptr && (kind->Known & KIND_NATURAL) != 0) {
		return kind->Natural;
	}
	if (band != nullptr) {
		band->Bailed = true;
		return false;
	}
	bool const answer = Ground_Natural(tile, subtile, snow);
	if (kind != nullptr) {
		kind->Natural = answer;
		kind->Known |= KIND_NATURAL;
	}
	return answer;
}

static bool Tile_In_Set(int tile_index, IsometricTileType first, int count)
{
	return first != ISOTILE_INVALID && tile_index >= int(first) && tile_index < int(first) + count;
}

static bool Water_Fall_Set(int tile_index)
{
	return Tile_In_Set(tile_index, IsometricTileTypeClass::WaterfallEast, WATERFALL_EAST_COUNT)
		|| Tile_In_Set(tile_index, IsometricTileTypeClass::WaterfallWest, WATERFALL_WEST_COUNT)
		|| Tile_In_Set(tile_index, IsometricTileTypeClass::WaterfallNorth, WATERFALL_NORTH_COUNT)
		|| Tile_In_Set(tile_index, IsometricTileTypeClass::WaterfallSouth, WATERFALL_SOUTH_COUNT);
}

// The cliff/water pieces, the water caves and the water slopes (no [General] key names them; their files are WSLOPE).
static bool Water_Painted_Set(IsometricTileTypeClass const * tile, int tile_index)
{
	return Tile_In_Set(tile_index, IsometricTileTypeClass::WaterCliffs, WATER_CLIFFS_COUNT)
		|| Tile_In_Set(tile_index, IsometricTileTypeClass::WaterCaves, WATER_CAVES_COUNT) || _strnicmp(tile->Filename, "wslope", 6) == 0;
}

/*
 * The snow theatre's hand-made water masks (watermask.h), read on the game thread when the theatre changes and only read after,
 * so a band on a worker may look at them. _WaterMaskState: per tile index what the masks say about the tile.
 */
enum : uint8_t { WMASK_NO_PIECE = 0, WMASK_NO_FILE = 1, WMASK_WET = 2, WMASK_DRY = 3 };

struct WaterMaskTile
{
	int TileIndex = -1;
	int Width = 0;
	int Height = 0;
	std::vector<uint8_t> Classes;	// WaterMask classes, Width x Height; empty: no mask file.
};

static std::vector<uint8_t> _WaterMaskState;
static std::vector<WaterMaskTile> _WaterMaskTiles;		// Every snow tile that is or may be a water piece.
static bool _WaterMasksRead = false;
static bool _WaterMasksSnow = false;

/*
 * Is the tile a piece with water painted on its cliff or ramp: the theatre's waterfall sets and Water_Painted_Set? Its upright
 * image carries WATER_PIECE_CODE above its kind, and the terrain shader takes the face shade off the art's water there
 * (sunshadow.h FALL_*). The snow theatre's ice is as bright as foam, so there a piece's mask decides (a mask with no water
 * makes it no water piece); without masks only its falls are water pieces, told apart by colour.
 */
static bool Water_Piece_Tile(IsometricTileTypeClass const * tile, int tile_index, bool snow)
{
	if (tile == nullptr) {
		return false;
	}
	if (snow) {
		uint8_t const state = (tile_index >= 0 && size_t(tile_index) < _WaterMaskState.size()) ? _WaterMaskState[size_t(tile_index)] : WMASK_NO_PIECE;
		if (state == WMASK_WET || state == WMASK_DRY) {
			return state == WMASK_WET;
		}
		return Water_Fall_Set(tile_index);
	}
	return Water_Fall_Set(tile_index) || Water_Painted_Set(tile, tile_index);
}

/// Reads the snow theatre's water masks, `snowwater_<tile file>.png` (watermask.h), or forgets them in another theatre.
static void Water_Masks_Read(bool snow)
{
	_WaterMaskState.clear();
	_WaterMaskTiles.clear();
	_WaterMasksRead = true;
	_WaterMasksSnow = snow;
	if (!snow) {
		return;
	}
	int const count = IsometricTileTypes.Count();
	_WaterMaskState.assign(size_t(count), WMASK_NO_PIECE);
	int read = 0;
	int wet = 0;
	for (int t = 0; t < count; ++t) {
		IsometricTileTypeClass const * tile = IsometricTileTypes[t];
		if (tile == nullptr || !(Water_Fall_Set(t) || Water_Painted_Set(tile, t))) {
			continue;
		}
		WaterMaskTile entry;
		entry.TileIndex = t;
		uint8_t state = WMASK_NO_FILE;
		char stem[sizeof(tile->Filename)];
		std::snprintf(stem, sizeof(stem), "%s", tile->Filename);
		if (char * dot = std::strchr(stem, '.')) {
			*dot = '\0';
		}
		char name[64];
		std::snprintf(name, sizeof(name), "%s%s.png", WaterMask::FILE_PREFIX, stem);
		CCFileClass file(name);
		int const size = file.Is_Available() ? file.Size() : 0;
		if (stem[0] != '\0' && size > 0) {
			std::vector<uint8_t> bytes(static_cast<size_t>(size));
			int width = 0;
			int height = 0;
			int channels = 0;
			stbi_uc * const pixels = (file.Read(bytes.data(), size) == size)
				? stbi_load_from_memory(bytes.data(), size, &width, &height, &channels, 4) : nullptr;
			if (pixels == nullptr) {
				DebugString("[WATERMASK] %s cannot be read\n", name);
			} else {
				entry.Width = width;
				entry.Height = height;
				entry.Classes.resize(size_t(width) * size_t(height));
				bool any_water = false;
				for (size_t i = 0; i < entry.Classes.size(); ++i) {
					uint8_t const cls = WaterMask::Class_Of(pixels[i * 4], pixels[i * 4 + 1], pixels[i * 4 + 2], pixels[i * 4 + 3]);
					entry.Classes[i] = cls;
					any_water = any_water || WaterMask::Is_Water(cls);
				}
				stbi_image_free(pixels);
				state = any_water ? WMASK_WET : WMASK_DRY;
				++read;
				wet += any_water ? 1 : 0;
			}
		}
		_WaterMaskState[size_t(t)] = state;
		_WaterMaskTiles.push_back(std::move(entry));
	}
	DebugString("[WATERMASK] snow: %d pieces that may paint water, %d masks read, %d of them with water\n", int(_WaterMaskTiles.size()), read, wet);
}

/*
 * The mask classes of a snow water piece's diamond or upright image (record, is_extra; index: its unpacked atlas texels, index
 * and depth), w x h, into out; false when the record belongs to no tile that is or may be a water piece. A tile with no mask
 * file (or another file of its set) gives NO_MASK throughout. Game thread only.
 */
static bool Water_Mask_Of_Record(IsoTileRecord const * record, bool is_extra, uint8_t const * index, int w, int h, std::vector<uint8_t> & out)
{
	for (WaterMaskTile const & entry : _WaterMaskTiles) {
		for (IsometricTileTypeClass const * tile = IsometricTileTypes[entry.TileIndex]; tile != nullptr; tile = tile->NextTileTypeInSet) {
			IsoTileSet const * set = static_cast<IsoTileSet const *>(tile->ObjectTypeClass::Get_Image_Data());
			if (set == nullptr) {
				continue;
			}
			int const n = set->Tile_Count();
			int found = -1;
			for (int i = 0; i < n && found < 0; ++i) {
				found = (set->Record(i) == record) ? i : -1;
			}
			if (found < 0) {
				continue;
			}
			out.assign(size_t(w) * size_t(h), WaterMask::NO_MASK);
			if (tile != IsometricTileTypes[entry.TileIndex] || entry.Classes.empty()) {
				return true;
			}
			WaterMask::Piece pieces[64];
			int const m = std::min(n, 64);
			for (int i = 0; i < m; ++i) {
				IsoTileRecord const * r = set->Record(i);
				pieces[i] = { r != nullptr, r ? r->X : 0, r ? r->Y : 0, r ? int(r->Height) : 0, r != nullptr && r->IsHasExtraData != 0,
					r ? r->ExtraX : 0, r ? r->ExtraY : 0, r ? r->ExtraWidth : 0, r ? r->ExtraHeight : 0 };
			}
			int x0 = 0;
			int y0 = 0;
			WaterMask::Origin(pieces, m, x0, y0);
			int const lift = 12 * int(record->Height);
			int const left = (is_extra ? record->ExtraX : record->X) - x0;
			int const top = (is_extra ? record->ExtraY : record->Y) - lift - y0;
			WaterMask::Cut(entry.Classes.data(), entry.Width, entry.Height, left, top, w, h, !is_extra, index, 2, out.data());
			return true;
		}
	}
	return false;
}

/// Share (0..1) of a waterfall cell's art that actually paints falling water or plunge foam rather than dry cliff rock.
static float Water_Fall_Mist_Share(CellClass const & cc, bool snow)
{
	int const count = IsometricTileTypes.Count();
	if (cc.ITType == ISOTILE_NONE || int(cc.ITType) < 0 || int(cc.ITType) >= count) {
		return 1.0f;
	}
	IsometricTileTypeClass const * tile = IsometricTileTypes[cc.ITType];
	IsoTileSet const * set = (tile != nullptr) ? static_cast<IsoTileSet const *>(tile->Get_Image_Data()) : nullptr;
	IsoTileRecord const * record = (set != nullptr && cc.SubTile < set->Tile_Count()) ? set->Fetch_Record_Pointer(cc.SubTile) : nullptr;
	if (record == nullptr) {
		return 1.0f;
	}
	bool const extra = record->IsHasExtraData != 0;
	int const w = extra ? record->ExtraWidth : TILE_W;
	int const h = extra ? record->ExtraHeight : TILE_H;
	if (w <= 0 || h <= 0) {
		return 0.0f;
	}
	uint8_t const * base = reinterpret_cast<uint8_t const *>(record);
	std::vector<uint8_t> rg(size_t(w) * size_t(h) * 2u, 0);
	if (extra) {
		GpuTerrain_Unpack_Extra_Index_Z(base + record->ExtraOffset, nullptr, w, h, rg.data());
	} else {
		GpuTerrain_Unpack_Diamond_Index_Z(reinterpret_cast<uint8_t const *>(record + 1), nullptr, rg.data());
	}
	if (snow && !_WaterMaskTiles.empty()) {
		static std::vector<uint8_t> classes;
		if (Water_Mask_Of_Record(record, extra, rg.data(), w, h, classes)) {
			int wet = 0;
			int n = 0;
			bool has_mask = false;
			for (size_t k = 0; k < classes.size(); ++k) {
				uint8_t const c = classes[k];
				if (c == WaterMask::NO_MASK) {
					continue;
				}
				has_mask = true;
				if (c != WaterMask::NONE) {
					++n;
					wet += WaterMask::Is_Water(c) ? 1 : 0;
				}
			}
			if (has_mask) {
				return (n > 0) ? float(wet) / float(n) : 0.0f;
			}
		}
	}
	float score[256];
	score[0] = 0.0f;
	for (int p = 1; p < 256; ++p) {
		float const r = float(IsoTilePalette[p].Get_Red()) / 255.0f;
		float const g = float(IsoTilePalette[p].Get_Green()) / 255.0f;
		float const b = float(IsoTilePalette[p].Get_Blue()) / 255.0f;
		float const fl = SunShadow::Fall_Likeness(r, g, b, snow);
		score[p] = extra ? fl : std::max(WaterShore::Art_Water(r, g, b, snow), fl);
	}
	double sum = 0.0;
	int n = 0;
	for (int k = 0; k < w * h; ++k) {
		uint8_t const pidx = rg[k * 2];
		if (pidx > 0) {
			sum += double(score[pidx]);
			++n;
		}
	}
	return (n > 0) ? float(sum / double(n)) : 0.0f;
}

static bool Kind_Water_Piece(TileKind * kind, TerrainBand * band, IsometricTileTypeClass const * tile, int tile_index, bool snow)
{
	if (kind != nullptr && (kind->Known & KIND_WATER_PIECE) != 0) {
		return kind->WaterPiece;
	}
	if (band != nullptr) {
		band->Bailed = true;
		return false;
	}
	bool const answer = Water_Piece_Tile(tile, tile_index, snow);
	if (kind != nullptr) {
		kind->WaterPiece = answer;
		kind->Known |= KIND_WATER_PIECE;
	}
	return answer;
}

static bool Is_Flat_Rock_Cliff(IsometricTileTypeClass const * tile, int tile_index, int subtile)
{
	if (tile == nullptr || tile->Land_Type(subtile) != LAND_ROCK) {
		return false;
	}
	if (IsometricTileTypeClass::CliffSet != ISOTILE_INVALID
		&& tile_index >= int(IsometricTileTypeClass::CliffSet) + 22
		&& tile_index < int(IsometricTileTypeClass::CliffSet) + CLIFF_COUNT) {
		return true;
	}
	if (IsometricTileTypeClass::WaterCliffs == ISOTILE_INVALID) {
		return false;
	}
	int const wc = tile_index - int(IsometricTileTypeClass::WaterCliffs);
	return wc == 2 || wc == 3 || wc == 18 || wc == 19 || wc == 22 || wc == 27;
}

static bool Kind_Rock_Cliff(TileKind * kind, TerrainBand * band, IsometricTileTypeClass const * tile, int tile_index, int subtile)
{
	if (kind != nullptr && (kind->Known & KIND_ROCK_CLIFF) != 0) {
		return kind->RockCliff;
	}
	if (band != nullptr) {
		band->Bailed = true;
		return false;
	}
	bool const answer = Is_Flat_Rock_Cliff(tile, tile_index, subtile);
	if (kind != nullptr) {
		kind->RockCliff = answer;
		kind->Known |= KIND_ROCK_CLIFF;
	}
	return answer;
}

/*
 * The run of water pieces a water piece's cell `c` belongs to along its wall (sunshadow.h Fall_Ends): the wall's axis (the
 * one along which the neighbours' heights step least) and whether the run ends at the cell's screen-left or screen-right side.
 * The shader fades the lighter cast in from an open end, so the shadow on a fall has no straight-edged end. It reads the map
 * and the static tile-set data only, so a band on a worker may call it; it runs for water pieces' cells only.
 */
static int Water_Piece_Ends(Cell const & c, bool snow)
{
	if (!Map.Is_Valid(c)) {
		return SunShadow::FALL_ENDS_OPEN_LEFT | SunShadow::FALL_ENDS_OPEN_RIGHT;
	}
	int const h = int(Map[c].Height);
	int const count = IsometricTileTypes.Count();
	Cell const nb[4] = { Cell(c.X - 1, c.Y), Cell(c.X + 1, c.Y), Cell(c.X, c.Y - 1), Cell(c.X, c.Y + 1) };
	int step[4] = { 0, 0, 0, 0 };
	bool piece[4] = { false, false, false, false };
	for (int k = 0; k < 4; ++k) {
		if (!Map.Is_Valid(nb[k])) {
			continue;
		}
		CellClass const & nc = Map[nb[k]];
		step[k] = std::abs(int(nc.Height) - h);
		int const t = int(nc.ITType);
		piece[k] = t >= 0 && t < count && Water_Piece_Tile(IsometricTileTypes[t], t, snow);
	}
	return SunShadow::Fall_Ends(step[0] + step[1], step[2] + step[3], piece[0], piece[1], piece[2], piece[3]);
}

static int Kind_Lat(TileKind * kind, TerrainBand * band, IsometricTileTypeClass const * tile, int subtile, bool snow, bool * out_piece = nullptr, int * out_base_group = nullptr)
{
	if (kind != nullptr && (kind->Known & KIND_LAT) != 0) {
		if (out_piece != nullptr) {
			*out_piece = kind->LatPiece;
		}
		if (out_base_group != nullptr) {
			*out_base_group = kind->LatBaseGroup;
		}
		return kind->LatGroup;
	}
	if (band != nullptr) {
		band->Bailed = true;
		if (out_base_group != nullptr) {
			*out_base_group = LatBlend::CLEAR;
		}
		return LatBlend::NONE;
	}
	bool piece = false;
	int base_group = LatBlend::CLEAR;
	int const answer = Lat_Tile_Group(tile, subtile, snow, &piece, &base_group);
	if (out_piece != nullptr) {
		*out_piece = piece;
	}
	if (out_base_group != nullptr) {
		*out_base_group = base_group;
	}
	if (kind != nullptr && answer >= -128 && answer <= 127) {
		kind->LatGroup = int8_t(answer);
		kind->LatBaseGroup = int8_t(base_group);
		kind->LatPiece = piece;
		kind->Known |= KIND_LAT;
	}
	return answer;
}

static int Lat_Cached_Tile_Group(int tile_index, IsometricTileTypeClass const * tile, int subtile, bool snow, bool * piece, int * base_group)
{
	TileKind * const kind = Tile_Kind_Of(tile_index, subtile, snow, true);
	return Kind_Lat(kind, nullptr, tile, subtile, snow, piece, base_group);
}

/// The tile type's image for the cell walk. A band must not load one: a missing image leaves the cell for the game thread.
static void const * Tile_Image(IsometricTileTypeClass const * tile, TerrainBand * band)
{
	return (band != nullptr) ? tile->ObjectTypeClass::Get_Image_Data() : tile->Get_Image_Data();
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
	// Kind KIND_FIRST (class 0) is drawn only for natural ground of no class: plain for the tint and the soil bleeding, nothing else.
	class_a64[3] = 1.0f;
}

// The map's corner (cell 0, 0 at level 0) in absolute pixels, taken when the frame is recorded: an extra image finds its map position from its pixel with it.
static int _GvarCornerX = 0;
static int _GvarCornerY = 0;

static uint32_t Gvar_Seed(void)
{
	return GroundVar::Map_Seed(Scen != nullptr ? Scen->ScenarioName : "", int(Map.MapRect.Width), int(Map.MapRect.Height));
}


/// The ground variation uniforms (layout in fs_gputerrain.sc u_gvar) and its class tables.
static void Gvar_Fill_Params(float * out24, float * a64, float * b64, float * c64, bool on, bool field)
{
	using GL = GpuGroundLook;
	float const look = on ? Dev_Look(DEVLOOK_GROUND_VARIATION) : 0.0f;
	float const snow = _WaterView.SnowTheatre ? GL::VAR_SNOW_SCALE : 1.0f;
	uint32_t const seed = Gvar_Seed();
	float const ox = float(seed & 0xFFFFu) * (1.0f / 65535.0f) * GL::VAR_SEED_RANGE;
	float const oy = float((seed >> 16) & 0xFFFFu) * (1.0f / 65535.0f) * GL::VAR_SEED_RANGE;
	float const foot_darken = _WaterView.SnowTheatre ? 0.0f : GL::VAR_FOOT_DARKEN * look;
	float const p[24] = {
		look > 0.0f ? 1.0f : 0.0f, GL::VAR_MACRO_NEAR, GL::VAR_MACRO_FAR, GL::VAR_MACRO_FAR_SHARE,
		ox, oy, 1.0f / GL::VAR_DETAIL_CELLS, bgfx::isValid(_GvarDetailTex) ? 1.0f : 0.0f,
		GL::VAR_SCATTER_CELLS, GL::VAR_SCATTER_FADE_LO, GL::VAR_SCATTER_FADE_HI, GL::VAR_SCATTER_AO,
		GL::VAR_SCATTER_SOFT, _WaterView.SnowTheatre ? 1.0f : 0.0f, look, field ? GL::VAR_FIELD_RANGE * look * snow : 0.0f,
		GL::VAR_WEAR * look, GL::VAR_WEAR_SAT, foot_darken, GL::VAR_FOOT_SAT,
		GL::VAR_FOOT_REACH, float(_GvarCornerX), float(_GvarCornerY), float(LEVEL_PIXEL_H_1)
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
static bool _SoftEdge = false;				// The prepared frame draws the map outside the playable area too (mapbounds.h Soft_Edge).
static bool _TrueColourSupported = false;
static bgfx::TextureHandle _PaletteLutTcTex = BGFX_INVALID_HANDLE;	// BGRA8, same slot layout as _PaletteLutTex.
static bgfx::TextureHandle _BandSmoothTex = BGFX_INVALID_HANDLE;	// R32F, band as a float per (shade, alpha).
static int _BandSmoothLevels = 0;
static std::vector<uint32_t> _TrueColourScratch;

static GpuTerrainView _CurrentView = {};
static std::vector<TerrainInstance> _TerrainInstances;
static std::vector<TerrainInstance> _TerrainWaterInstances;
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

static bgfx::ProgramHandle Create_Terrain_Program_With_Fragment(
	uint8_t const * fdxbc, uint32_t fdxbc_size, char const * dxbc_name,
	uint8_t const * fdxil, uint32_t fdxil_size, char const * dxil_name,
	uint8_t const * fspv, uint32_t fspv_size, char const * spv_name)
{
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
	bgfx::ShaderHandle vsh = BGFX_INVALID_HANDLE;
	bgfx::ShaderHandle fsh = BGFX_INVALID_HANDLE;

	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11:
			vsh = Create_Shader_From_Memory(vs_gputerrain_dxbc, sizeof(vs_gputerrain_dxbc), "vs_gputerrain_dxbc");
			fsh = Create_Shader_From_Memory(fdxbc, fdxbc_size, dxbc_name);
			break;

		case bgfx::RendererType::Direct3D12:
			vsh = Create_Shader_From_Memory(vs_gputerrain_dxil, sizeof(vs_gputerrain_dxil), "vs_gputerrain_dxil");
			fsh = Create_Shader_From_Memory(fdxil, fdxil_size, dxil_name);
			break;

		case bgfx::RendererType::Vulkan:
			vsh = Create_Shader_From_Memory(vs_gputerrain_spv, sizeof(vs_gputerrain_spv), "vs_gputerrain_spv");
			fsh = Create_Shader_From_Memory(fspv, fspv_size, spv_name);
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
	(void)fdxbc; (void)fdxbc_size; (void)dxbc_name;
	(void)fdxil; (void)fdxil_size; (void)dxil_name;
	(void)fspv; (void)fspv_size; (void)spv_name;
	return BGFX_INVALID_HANDLE;
#endif
}

static bgfx::ProgramHandle Create_Terrain_Program(void)
{
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
	return Create_Terrain_Program_With_Fragment(
		fs_gputerrain_dxbc, sizeof(fs_gputerrain_dxbc), "fs_gputerrain_dxbc",
		fs_gputerrain_dxil, sizeof(fs_gputerrain_dxil), "fs_gputerrain_dxil",
		fs_gputerrain_spv, sizeof(fs_gputerrain_spv), "fs_gputerrain_spv");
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

enum WaterFxVariant
{
	WATERFX_FULL = 0,
	WATERFX_MIST = 1,
	WATERFX_BASIC = 2,
	WATERFX_ROCK = 3
};

static bgfx::ProgramHandle Create_WaterFx_Program(WaterFxVariant variant = WATERFX_FULL)
{
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE && OPENTS_GPU_WATERFX_SHADERS
	struct ShaderBlob
	{
		uint8_t const * Data;
		uint32_t Size;
		char const * Name;
	};
	int ri = -1;
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11: ri = 0; break;
		case bgfx::RendererType::Direct3D12: ri = 1; break;
		case bgfx::RendererType::Vulkan: ri = 2; break;
		default: return BGFX_INVALID_HANDLE;
	}
	static ShaderBlob const vsh_blobs[3] = {
		{ vs_glow_dxbc, uint32_t(sizeof(vs_glow_dxbc)), "vs_glow_dxbc" },
		{ vs_glow_dxil, uint32_t(sizeof(vs_glow_dxil)), "vs_glow_dxil" },
		{ vs_glow_spv, uint32_t(sizeof(vs_glow_spv)), "vs_glow_spv" }
	};
	ShaderBlob fblob = { nullptr, 0, nullptr };
	switch (variant) {
		case WATERFX_FULL: {
			static ShaderBlob const b[3] = {
				{ fs_waterfx_dxbc, uint32_t(sizeof(fs_waterfx_dxbc)), "fs_waterfx_dxbc" },
				{ fs_waterfx_dxil, uint32_t(sizeof(fs_waterfx_dxil)), "fs_waterfx_dxil" },
				{ fs_waterfx_spv, uint32_t(sizeof(fs_waterfx_spv)), "fs_waterfx_spv" }
			};
			fblob = b[ri];
			break;
		}
		case WATERFX_MIST:
#if OPENTS_GPU_WATERFX_MIST_SHADER
		{
			static ShaderBlob const b[3] = {
				{ fs_waterfx_mist_dxbc, uint32_t(sizeof(fs_waterfx_mist_dxbc)), "fs_waterfx_mist_dxbc" },
				{ fs_waterfx_mist_dxil, uint32_t(sizeof(fs_waterfx_mist_dxil)), "fs_waterfx_mist_dxil" },
				{ fs_waterfx_mist_spv, uint32_t(sizeof(fs_waterfx_mist_spv)), "fs_waterfx_mist_spv" }
			};
			fblob = b[ri];
		}
#endif
			break;
		case WATERFX_BASIC:
#if OPENTS_GPU_WATERFX_BASIC_SHADER
		{
			static ShaderBlob const b[3] = {
				{ fs_waterfx_basic_dxbc, uint32_t(sizeof(fs_waterfx_basic_dxbc)), "fs_waterfx_basic_dxbc" },
				{ fs_waterfx_basic_dxil, uint32_t(sizeof(fs_waterfx_basic_dxil)), "fs_waterfx_basic_dxil" },
				{ fs_waterfx_basic_spv, uint32_t(sizeof(fs_waterfx_basic_spv)), "fs_waterfx_basic_spv" }
			};
			fblob = b[ri];
		}
#endif
			break;
		case WATERFX_ROCK:
#if OPENTS_GPU_WATERFX_ROCK_SHADER
		{
			static ShaderBlob const b[3] = {
				{ fs_waterfx_rock_dxbc, uint32_t(sizeof(fs_waterfx_rock_dxbc)), "fs_waterfx_rock_dxbc" },
				{ fs_waterfx_rock_dxil, uint32_t(sizeof(fs_waterfx_rock_dxil)), "fs_waterfx_rock_dxil" },
				{ fs_waterfx_rock_spv, uint32_t(sizeof(fs_waterfx_rock_spv)), "fs_waterfx_rock_spv" }
			};
			fblob = b[ri];
		}
#endif
			break;
	}
	if (fblob.Data == nullptr) {
		return BGFX_INVALID_HANDLE;
	}
	ShaderBlob const & vblob = vsh_blobs[ri];
	bgfx::ShaderHandle vsh = Create_Shader_From_Memory(vblob.Data, vblob.Size, vblob.Name);
	bgfx::ShaderHandle fsh = Create_Shader_From_Memory(fblob.Data, fblob.Size, fblob.Name);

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
	return ShroudArt::Shroud();
}

static ShapeSet const * Get_Fog_Shapes(void)
{
	return ShroudArt::Fog();
}

static void Destroy_Render_Targets(void)
{
	if (bgfx::isValid(_FbLight)) {
		bgfx::destroy(_FbLight);
		_FbLight = BGFX_INVALID_HANDLE;
	}
	// The G-buffer framebuffer shares the world colour and depth (it does not own them): first, with the full-detail mask's.
	ZoomDetail_Forget_Target();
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

static void Build_Drawer_Water_Mask(DrawerSlot & entry, uint32_t const * tc_row32, uint16_t const * row32_565, bool snow)
{
	std::memset(entry.WaterMask, 0, sizeof(entry.WaterMask));
	for (int i = 1; i < LUT_SLOT_W; ++i) {
		uint32_t const bgra = (tc_row32 != nullptr) ? tc_row32[i] : GpuTerrain_Rgb565_To_Bgra8(row32_565[i]);
		float const r = float((bgra >> 16) & 0xFFu) / 255.0f;
		float const g = float((bgra >> 8) & 0xFFu) / 255.0f;
		float const b = float(bgra & 0xFFu) / 255.0f;
		if (WaterShore::Art_Water(r, g, b, snow) > 0.5f) {
			entry.WaterMask[i >> 6] |= (uint64_t(1) << (i & 63));
		}
	}
	entry.WaterMaskValid = true;
	entry.WaterMaskSnow = snow;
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
	int const mode = _ColourMode;
	DrawerSlot * const slots = _DrawerSlots[mode];
	if (drawer == _LastDrawer && _LastDrawerSlot >= 0 && slots[_LastDrawerSlot].WaterMaskValid && slots[_LastDrawerSlot].WaterMaskSnow == _WaterMasksSnow) {
		return _LastDrawerSlot;
	}

	/*
	 * Each colour mode has its own slots, map and texture: a slot verified in one mode says
	 * nothing about the other mode's table for the same drawer.
	 */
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

	if (!entry.Uploaded || entry.VerifiedGeneration != _DrawerGeneration || !entry.WaterMaskValid || entry.WaterMaskSnow != _WaterMasksSnow) {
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
		uint32_t const * mask_tc_row32 = nullptr;
		bool const lut_dirty = (!entry.Uploaded || hash != entry.Hash);
		if (lut_dirty) {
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
				} else if (levels > 32) {
					mask_tc_row32 = &_TrueColourScratch[size_t(32) * size_t(LUT_SLOT_W)];
				}
				uint32_t const bytes = uint32_t(count * sizeof(uint32_t));
				bgfx::updateTexture2D(_PaletteLutTcTex, 0, 0, lut_x, lut_y, uint16_t(LUT_SLOT_W), uint16_t(levels), bgfx::copy(_TrueColourScratch.data(), bytes));
				_Stats.LutUploads++;
				_Stats.LutBytes += bytes;
			}
		}
		if (lut_dirty || !entry.WaterMaskValid || entry.WaterMaskSnow != _WaterMasksSnow) {
			if (levels <= 32) {
				std::memset(entry.WaterMask, 0, sizeof(entry.WaterMask));
				entry.WaterMaskValid = true;
				entry.WaterMaskSnow = _WaterMasksSnow;
			} else {
				uint16_t const * const row32_565 = src565 + size_t(32) * size_t(LUT_SLOT_W);
				if (mode == 1 && mask_tc_row32 == nullptr) {
					size_t const count = size_t(LUT_SLOT_W) * size_t(levels);
					_TrueColourScratch.resize(count);
					if (GpuTerrain_Build_True_Colour_Table(drawer, levels, _TrueColourScratch.data())) {
						mask_tc_row32 = &_TrueColourScratch[size_t(32) * size_t(LUT_SLOT_W)];
					}
				}
				Build_Drawer_Water_Mask(entry, mask_tc_row32, row32_565, _WaterMasksSnow);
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

static void Note_Tile_Skip(TileSkipReason reason, Cell const & cell, TerrainBand * band = nullptr)
{
	if (band != nullptr) {
		band->Bailed = true;
		return;
	}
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
static bgfx::UniformHandle _SunOccSampler = BGFX_INVALID_HANDLE;	// s_sunOcc: the fine height map of the sun shadow.
static bgfx::UniformHandle _SunShadowParams = BGFX_INVALID_HANDLE;	// u_sunShadow[4] (sunshadow.h Pack_Uniforms).
static bgfx::UniformHandle _SunPageParams = BGFX_INVALID_HANDLE;	// u_sunPage: where the deck page lies in s_sunOcc.
static SunShadow::State _SunShadowState;
// The sun shadow's maps (sunshadow.h Ground): the fine field and the reach, square, as wide as the map; the texture carries both.
static bgfx::TextureHandle _SunFineTex = BGFX_INVALID_HANDLE;
static SunShadow::Ground _SunGround;
static bool _SunGroundStale = true;					// The ground heights changed while nothing read the maps.
static int _SunFineTexSide = 0;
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
// Per-frame immutable GPU cell-light baseline (set once in Cell_Light_Begin before band workers run).
static bool _CellLightGpu = false;
static bool _CellLightHasNeg = false;
static bool _CellLightBaseIon = false;
static int _CellLightScenAmb = NORMAL_LIGHT;
static int _CellLightScenTint[3] = { NORMAL_LIGHT, NORMAL_LIGHT, NORMAL_LIGHT };
static int _CellLightLevelLight = 0;
static int _CellLightGroundLight = 0;
static int _CellLightConstIntensity = 0x10000;
static uint16_t _CellLightConstTint[3] = { 0, 0, 0 };
static uint16_t _CellLightUnitTint[3] = { 0, 0, 0 };


/*
 * u_wdepth (fs_gputerrain.sc): x on, y the bed's reach in cells, z strength, w the depth range in cells; then the bed's
 * colour (wet sand, paler in the desert, dark gravel on snow) and the share rain takes away.
 */
static void Water_Depth_Params(bool on, float * out8)
{
	float bed[3] = { GpuWaterLook::BED_SAND[0], GpuWaterLook::BED_SAND[1], GpuWaterLook::BED_SAND[2] };
	if (Scen != nullptr && Scen->Theater == THEATER_SNOW) {
		std::memcpy(bed, GpuWaterLook::BED_GRAVEL, sizeof(bed));
	} else if (IonStormClass::Render_Env() == Atmosphere::ENV_DESERT) {
		std::memcpy(bed, GpuWaterLook::BED_DESERT, sizeof(bed));
	}
	float const p[8] = {
		on ? 1.0f : 0.0f, GpuWaterLook::BED_REACH, std::clamp(Options.WaterDepthStrength, 0.0f, 1.0f), WaterDepthField::RANGE,
		bed[0], bed[1], bed[2], std::clamp(_PaveRain, 0.0f, 1.0f) * GpuWaterLook::BED_RAIN
	};
	std::memcpy(out8, p, sizeof(p));
}


// The cell height and fine depth atlas (s_cellHeight): made by whichever of the two needs it first.
static bool Cell_Height_Atlas_Ensure(void)
{
	if (!bgfx::isValid(_CellHeightTex)) {
		_CellHeightTex = bgfx::createTexture2D(uint16_t(WD_FN), uint16_t(FIELD_N + WD_FN), false, 1, bgfx::TextureFormat::R8,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_DepthFineReady = false;
		if (_DepthFine.size() == size_t(WD_FN) * size_t(WD_FN)) {
			_DepthUploadRow0 = 0;
			_DepthUploadRow1 = WD_FN - 1;
		}
		_CellLightAll = true;
	}
	return bgfx::isValid(_CellHeightTex);
}


// Uploads the rows of the fine depth that changed; true when the atlas holds a current field.
static bool Water_Depth_Upload(void)
{
	if (_DepthFine.size() != size_t(WD_FN) * size_t(WD_FN) || !Cell_Height_Atlas_Ensure()) {
		return false;
	}
	if (_DepthUploadRow0 <= _DepthUploadRow1) {
		int const r0 = std::clamp(_DepthUploadRow0, 0, WD_FN - 1);
		int const r1 = std::clamp(_DepthUploadRow1, r0, WD_FN - 1);
		bgfx::updateTexture2D(_CellHeightTex, 0, 0, 0, uint16_t(FIELD_N + r0), uint16_t(WD_FN), uint16_t(r1 - r0 + 1),
			bgfx::copy(_DepthFine.data() + size_t(r0) * size_t(WD_FN), uint32_t(size_t(r1 - r0 + 1) * size_t(WD_FN))));
		_DepthUploadRow0 = 0;
		_DepthUploadRow1 = -1;
		_DepthFineReady = true;
	}
	return _DepthFineReady;
}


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

static void Cell_Light_Mark(int x, int y, int * box = _CellLightBox)
{
	if (box[2] < box[0]) {
		box[0] = box[2] = x;
		box[1] = box[3] = y;
		return;
	}
	box[0] = std::min(box[0], x);
	box[1] = std::min(box[1], y);
	box[2] = std::max(box[2], x);
	box[3] = std::max(box[3], y);
}

/// Computes a cell's base GPU terrain lighting (scenario ambient, negative lights, and non-3D positive
/// LightSourceClass lights; omits only GALITE/GATECH lights handled in 3D by the GPU light pass). Pure read-only; safe from band workers.
static int Cell_Gpu_Lighting(CellClass const & cell, uint16_t * out_tint = nullptr)
{
	if (cell.CellID == Cell(0, 0) || cell.CellID == Cell(-1, -1)) {
		if (out_tint != nullptr) {
			out_tint[0] = _CellLightUnitTint[0];
			out_tint[1] = _CellLightUnitTint[1];
			out_tint[2] = _CellLightUnitTint[2];
		}
		return NORMAL_LIGHT;
	}
	if (!_CellLightHasNeg) {
		int const raw = _CellLightScenAmb + int(cell.Height) * _CellLightLevelLight - _CellLightGroundLight;
		long long const scaled = (static_cast<long long>(raw) * static_cast<long long>(_CellLightConstIntensity)) >> 16;
		int const tb = static_cast<int>(std::clamp<long long>(scaled, 0LL, 2000LL));
		if (out_tint != nullptr) {
			out_tint[0] = _CellLightConstTint[0];
			out_tint[1] = _CellLightConstTint[1];
			out_tint[2] = _CellLightConstTint[2];
		}
		return tb;
	}
	int red_tint = _CellLightScenTint[0];
	int green_tint = _CellLightScenTint[1];
	int blue_tint = _CellLightScenTint[2];
	int ambient = 0;
	LightSourceClass::Gather_Cell_Light(cell.Cell_Coord(), ambient, red_tint, green_tint, blue_tint, false);
	int tile_brightness = _CellLightScenAmb + ambient + int(cell.Height) * _CellLightLevelLight - _CellLightGroundLight;
	int intensity = 0x10000;
	Adjust_Tile_RGB(intensity, tile_brightness, red_tint, green_tint, blue_tint);
	tile_brightness = std::clamp(tile_brightness, 0, 2000);
	if (out_tint != nullptr) {
		if (_CellLightBaseIon) {
			out_tint[0] = _CellLightConstTint[0];
			out_tint[1] = _CellLightConstTint[1];
			out_tint[2] = _CellLightConstTint[2];
		} else {
			Clamp_Tile_RGB(red_tint, green_tint, blue_tint);
			int const tint[3] = { red_tint, green_tint, blue_tint };
			for (int c = 0; c < 3; ++c) {
				float const ratio = (_CellLightBase[c] > 0.0f) ? float(std::clamp(tint[c], 0, 2000)) / _CellLightBase[c] : 1.0f;
				out_tint[c] = Half_From_Float(ratio);
			}
		}
	}
	return tile_brightness;
}


/// Decides whether this frame draws through the field and takes the base drawer's slot. Call
/// after the colour mode is chosen and the drawer slots of the frame may be reset.
static void Cell_Light_Begin(int frame_number)
{
	_CellLightOn = false;
	_CellLightGpu = false;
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
	if (!Cell_Height_Atlas_Ensure() || !bgfx::isValid(_CellLightTex)) {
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
	if (_CurrentView.GpuLights && Scen != nullptr) {
		_CellLightGpu = true;
		_CellLightHasNeg = LightSourceClass::Has_Cell_Base_Lights();
		bool const ion_active = IonStormClass::Is_Ion_Storm_Active();
		_CellLightBaseIon = base->UseIonLighting;
		_CellLightScenAmb = NORMAL_LIGHT * Scen->CurrentAmbientLight / 100;
		_CellLightScenTint[0] = NORMAL_LIGHT * Scen->RedTint / 100;
		_CellLightScenTint[1] = NORMAL_LIGHT * Scen->GreenTint / 100;
		_CellLightScenTint[2] = NORMAL_LIGHT * Scen->BlueTint / 100;
		int const eff_level = (Scen->LevelLight * std::clamp(Scen->CurrentAmbientLight, 20, 100)) / 100;
		_CellLightLevelLight = ion_active ? Scen->IonLevelLight : eff_level;
		_CellLightGroundLight = ion_active ? Scen->IonGroundLight : Scen->GroundLight;
		int r = _CellLightScenTint[0];
		int g = _CellLightScenTint[1];
		int b = _CellLightScenTint[2];
		int dummy_tb = _CellLightScenAmb;
		Adjust_Tile_RGB(_CellLightConstIntensity, dummy_tb, r, g, b);
		Clamp_Tile_RGB(r, g, b);
		int const ct[3] = {
			_CellLightBaseIon ? base->IonRedTint : r,
			_CellLightBaseIon ? base->IonGreenTint : g,
			_CellLightBaseIon ? base->IonBlueTint : b
		};
		for (int c = 0; c < 3; ++c) {
			_CellLightConstTint[c] = Half_From_Float((_CellLightBase[c] > 0.0f) ? float(std::clamp(ct[c], 0, 2000)) / _CellLightBase[c] : 1.0f);
			_CellLightUnitTint[c] = Half_From_Float((_CellLightBase[c] > 0.0f) ? float(NORMAL_LIGHT) / _CellLightBase[c] : 1.0f);
		}
	}
}

/// Writes the cell's light into its own texel (the field cell the shader reads for its tile).
static void Cell_Light_Note(CellClass const & cell, TerrainBand * band = nullptr)
{
	int const x = cell.CellID.X;
	int const y = cell.CellID.Y;
	if (x < 0 || y < 0 || x >= FIELD_N || y >= FIELD_N || cell.Drawer == nullptr) {
		return;
	}
	uint16_t texel[4];
	if (_CellLightGpu) {
		int const tb = Cell_Gpu_Lighting(cell, texel);
		texel[3] = Half_From_Float(float(GpuTerrain_Compute_Shade(tb)));
	} else {
		LightConvertClass const * & last_drawer = (band != nullptr) ? band->LastDrawer : _CellLightLastDrawer;
		uint16_t * const last_tint = (band != nullptr) ? band->LastTint : _CellLightLastTint;
		LightConvertClass const * drawer = cell.Drawer;
		if (drawer != last_drawer) {
			last_drawer = drawer;
			int const tint[3] = {
				drawer->UseIonLighting ? drawer->IonRedTint : drawer->NormalRedTint,
				drawer->UseIonLighting ? drawer->IonGreenTint : drawer->NormalGreenTint,
				drawer->UseIonLighting ? drawer->IonBlueTint : drawer->NormalBlueTint
			};
			for (int c = 0; c < 3; ++c) {
				// A base channel of zero blacks that channel in the table whatever the cell's tint.
				float const ratio = (_CellLightBase[c] > 0.0f) ? float(std::clamp(tint[c], 0, 2000)) / _CellLightBase[c] : 1.0f;
				last_tint[c] = Half_From_Float(ratio);
			}
		}
		texel[0] = last_tint[0];
		texel[1] = last_tint[1];
		texel[2] = last_tint[2];
		texel[3] = Half_From_Float(float(GpuTerrain_Compute_Shade(cell.TileBrightness)));
	}
	size_t const i = size_t(x) + size_t(y) * size_t(FIELD_N);
	int record_height = 0;
	bool is_tunnex01_st0 = false;
	if (cell.SubTile == 0 && cell.ITType != ISOTILE_NONE && cell.ITType != ISOTILE_INVALID) {
		int const ti = int(cell.ITType);
		if (ti >= 0 && ti < IsometricTileTypes.Count()) {
			IsometricTileTypeClass const * const it = IsometricTileTypes[ti];
			if (it != nullptr && ti == it->TileSetBaseID && _strnicmp(it->Filename, "tunnex", 6) == 0) {
				void const * const img = (band != nullptr) ? it->ObjectTypeClass::Get_Image_Data() : it->Get_Image_Data();
				if (img == nullptr && band != nullptr) {
					band->Bailed = true;
					return;
				}
				if (img != nullptr) {
					IsoTileSet const * const set = static_cast<IsoTileSet const *>(img);
					IsoTileRecord const * const rec = (set->Tile_Count() > 0) ? set->Fetch_Record_Pointer(0) : nullptr;
					if (rec != nullptr) {
						record_height = int(rec->Height);
						is_tunnex01_st0 = true;
					}
				}
			}
		}
	}
	uint8_t const height = GpuTerrain_Cell_Light_Height(int(cell.Height), record_height, is_tunnex01_st0);
	uint16_t * dst = &_CellLight[i * 4u];
	if (std::memcmp(dst, texel, sizeof(texel)) != 0 || _CellHeight[i] != height) {
		std::memcpy(dst, texel, sizeof(texel));
		_CellHeight[i] = height;
		if (band != nullptr) {
			Cell_Light_Mark(x, y, band->CellLightBox);
			++band->CellLightChanged;
		} else {
			Cell_Light_Mark(x, y);
			++_CellLightChanged;
		}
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
	_LatSlopeLights.clear();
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

/// Precomputes temperate Shore_Bank_Near (R) and Shore_Cover (G) into `out_below` (48 x 24 x 2 bytes) using IsoTilePalette.
/// On SHORE_FALL_CODE diamonds (fall_shore), white lip/plunge foam counts as wet rather than dry bank and keeps no blurred tint cover.
static void Precompute_Shore_Diamond(uint8_t const * idx_z, uint8_t * out_below, bool fall_shore)
{
	float shore_w[256];
	float fall_w[256];
	shore_w[0] = 0.0f;
	fall_w[0] = 0.0f;
	for (int i = 1; i < 256; ++i) {
		float const r = float(IsoTilePalette[i].Get_Red()) / 255.0f;
		float const g = float(IsoTilePalette[i].Get_Green()) / 255.0f;
		float const b = float(IsoTilePalette[i].Get_Blue()) / 255.0f;
		shore_w[i] = WaterShore::Art_Water(r, g, b, false);
		fall_w[i] = fall_shore ? SunShadow::Fall_Likeness(r, g, b, false) : 0.0f;
	}
	auto half_span = [](int y) -> int {
		if (y < 12) return 2 * (y + 1);
		if (y < 23) return 2 * (23 - y);
		return 0;
	};
	auto tap = [&](int tx, int ty, float & w, float & valid) {
		if (ty >= 0 && ty < TILE_H) {
			int const hs = half_span(ty);
			if (tx >= 24 - hs && tx < 24 + hs) {
				uint8_t const pidx = idx_z[(ty * TILE_W + tx) * 2];
				if (pidx > 0) {
					w = shore_w[pidx];
					valid = 1.0f;
					return;
				}
			}
		}
		w = 0.0f;
		valid = 0.0f;
	};
	auto land_tap = [&](int tx, int ty) -> float {
		if (ty >= 0 && ty < TILE_H) {
			int const hs = half_span(ty);
			if (tx >= 24 - hs && tx < 24 + hs) {
				uint8_t const pidx = idx_z[(ty * TILE_W + tx) * 2];
				if (pidx > 0) {
					float const wet = fall_shore ? std::max(shore_w[pidx], fall_w[pidx]) : shore_w[pidx];
					return 1.0f - wet;
				}
			}
		}
		return 0.0f;
	};
	for (int y = 0; y < TILE_H; ++y) {
		for (int x = 0; x < TILE_W; ++x) {
			size_t const off = size_t(y * TILE_W + x) * 2u;
			uint8_t const pidx = idx_z[off];
			if (pidx == 0) {
				out_below[off] = 0;
				out_below[off + 1u] = 0;
				continue;
			}
			float const own = shore_w[pidx];
			float const l1 = land_tap(x + 3, y) + land_tap(x - 3, y) + land_tap(x, y + 2) + land_tap(x, y - 2);
			float const l2 = land_tap(x + 5, y + 3) + land_tap(x - 5, y + 3) + land_tap(x + 5, y - 3) + land_tap(x - 5, y - 3);
			float const l3 = land_tap(x + 10, y) + land_tap(x - 10, y) + land_tap(x, y + 5) + land_tap(x, y - 5);
			float const bank = std::clamp((0.45f * l1 + 0.33f * l2 + 0.22f * l3) * 0.5f, 0.0f, 1.0f);

			static int const dx4[4] = { 2, -2, 0, 0 };
			static int const dy4[4] = { 0, 0, 1, -1 };
			static int const dx8[8] = { 1, -1, 4, -4, 2, -2, 2, -2 };
			static int const dy8[8] = { 0, 0, 0, 0, 1, 1, -1, -1 };
			float sx = 0.0f;
			float sy = 0.0f;
			for (int k = 0; k < 4; ++k) {
				float tw = 0.0f, tv = 0.0f;
				tap(x + dx4[k], y + dy4[k], tw, tv);
				sx += tw;
				sy += tv;
			}
			float cover = own;
			if (sy >= 0.5f && std::fabsf(sx - own * sy) >= 0.05f * sy) {
				for (int k = 0; k < 8; ++k) {
					float tw = 0.0f, tv = 0.0f;
					tap(x + dx8[k], y + dy8[k], tw, tv);
					sx += tw;
					sy += tv;
				}
				cover = (2.0f * own + sx) / (2.0f + sy);
			}
			if (fall_shore) {
				cover *= 1.0f - fall_w[pidx];
			}
			out_below[off] = uint8_t(std::clamp(int(std::lround(bank * 255.0f)), 0, 255));
			out_below[off + 1u] = uint8_t(std::clamp(int(std::lround(cover * 255.0f)), 0, 255));
		}
	}
}

/// Is tile index `tile` one of the four paved road ends (IsometricTileTypeClass::PavedRoadEnds)? Their extra images
/// are the rounded end of the road, lying on the ground beside the diamond (Ensure_Tile_In_Atlas flat_extra).
static bool Paved_Road_End_Tile(int tile)
{
	int const first = int(IsometricTileTypeClass::PavedRoadEnds);
	return first != int(ISOTILE_INVALID) && tile >= first && tile < first + PAVED_ROAD_ENDS_COUNT;
}

/// <summary>
/// Places a tile's diamond (is_extra false) or extra image in the tile atlas, uploading it the
/// first time it is seen. Z bytes go in the same texels (G channel). The extra image is depth
/// tested exactly when the diamond is: Draw_Tile clears use_z for a record without Z data and
/// the extra image inherits it. flat_extra (a paved road end's, Paved_Road_End_Tile) lays the extra
/// image's depth on the ground (GpuTerrain_Flatten_Extra_Z); the record's tile decides it, so the
/// cached entry is the same whichever call places it.
/// </summary>
static bool Ensure_Tile_In_Atlas(bool is_extra, IsoTileRecord const * record, TileCacheEntry & out_entry, TerrainBand * band = nullptr, uint8_t shore_pre = 0, int set_height = TILE_H, bool flat_extra = false)
{
	if (record == nullptr) {
		return false;
	}

	std::unordered_map<IsoTileRecord const *, TileCacheEntry> & cache = _TileCache[is_extra ? 1 : 0];
	auto const it = cache.find(record);
	if (it != cache.end()) {
		if (shore_pre == 0 || it->second.ShorePre >= shore_pre || is_extra || !_WaterMaskTiles.empty()) {
			out_entry = it->second;
			return true;
		}
		if (band != nullptr) {
			band->Bailed = true;
			return false;
		}
	}
	if (band != nullptr) {
		// A band only looks tiles up; a new one is placed by the game thread.
		band->Bailed = true;
		return false;
	}

	int const w = is_extra ? record->ExtraWidth : TILE_W;
	int const h = is_extra ? record->ExtraHeight : TILE_H;
	if (w <= 0 || h <= 0) {
		return false;
	}

	uint8_t const * const base = reinterpret_cast<uint8_t const *>(record);
	_UploadScratch.resize(size_t(w) * size_t(h) * 2u);
	if (!is_extra) {
		uint8_t const * zsrc = record->IsHasZData ? (base + record->ZDataOffset) : nullptr;
		GpuTerrain_Unpack_Diamond_Index_Z(reinterpret_cast<uint8_t const *>(record + 1), zsrc, _UploadScratch.data());
		// Heal stray index-0 holes inside opaque stock diamonds (e.g. Cliff36.SNO#1, Rough10.SNO#4, Rough09.SNO#13).
		if (w == TILE_W && h == TILE_H) {
			uint8_t * const rg = _UploadScratch.data();
			int zero_count = 0;
			for (int ry = 0; ry < TILE_H; ++ry) {
				int const hs = LatBlend::Half_Span(ry);
				for (int rx = TILE_W / 2 - hs; rx < TILE_W / 2 + hs; ++rx) {
					if (rg[(size_t(ry) * size_t(TILE_W) + size_t(rx)) * 2u] == 0) {
						++zero_count;
					}
				}
			}
			if (zero_count > 0 && zero_count <= 32) {
				static int const dx8[8] = { -1, 1, 0, 0, -1, 1, -1, 1 };
				static int const dy8[8] = { 0, 0, -1, 1, -1, -1, 1, 1 };
				uint8_t orig[TILE_W * TILE_H * 2];
				std::copy(rg, rg + sizeof(orig), orig);
				for (int ry = 0; ry < TILE_H; ++ry) {
					int const hs = LatBlend::Half_Span(ry);
					for (int rx = TILE_W / 2 - hs; rx < TILE_W / 2 + hs; ++rx) {
						size_t const off = (size_t(ry) * size_t(TILE_W) + size_t(rx)) * 2u;
						if (orig[off] != 0) {
							continue;
						}
						for (int d = 0; d < 8; ++d) {
							int const nx = rx + dx8[d];
							int const ny = ry + dy8[d];
							if (!LatBlend::In_Diamond(nx, ny)) {
								continue;
							}
							size_t const noff = (size_t(ny) * size_t(TILE_W) + size_t(nx)) * 2u;
							if (orig[noff] != 0) {
								rg[off] = orig[noff];
								if (rg[off + 1u] == 0) {
									rg[off + 1u] = orig[noff + 1u];
								}
								break;
							}
						}
					}
				}
			}
		}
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
		if (flat_extra && zsrc != nullptr) {
			GpuTerrain_Flatten_Extra_Z(_UploadScratch.data(), w, h, record->ExtraY - record->Y, set_height);
		}
	}

	// A snow water piece's image takes its mask classes in the rows below it (watermask.h; the terrain shader reads them there),
	// and a temperate shore diamond takes precomputed (Shore_Bank_Near, Shore_Cover) in those rows.
	int rows = h;
	uint8_t packed_shore = 0;
	// Record which palette indices appear at shore_hole height (diff 2..24 above ground) and water/hole height once per extra record.
	uint64_t hole_pal_mask[4] = {};
	uint64_t extra_pal_mask[4] = {};
	if (is_extra) {
		int const row_bias = set_height - 1 - (record->ExtraY - record->Y);
		uint8_t const * const src_rg = _UploadScratch.data();
		for (int ry = 0; ry < h; ++ry) {
			int const row_diff = row_bias - ry;
			uint8_t const * const row = src_rg + size_t(ry * w) * 2u;
			for (int rx = 0; rx < w; ++rx) {
				uint8_t const pidx = row[rx * 2u];
				if (pidx == 0) {
					continue;
				}
				int const diff = row_diff - int(row[rx * 2u + 1u]);
				if (record->IsHasZData == 0 || diff <= 24) {
					extra_pal_mask[pidx >> 6] |= (uint64_t(1) << (pidx & 63));
				}
				if (diff >= 2 && diff <= 24) {
					hole_pal_mask[pidx >> 6] |= (uint64_t(1) << (pidx & 63));
				}
			}
		}
	}

	if (!_WaterMaskTiles.empty()) {
		static std::vector<uint8_t> classes;
		if (Water_Mask_Of_Record(record, is_extra, _UploadScratch.data(), w, h, classes)) {
			rows = 2 * h;
			_UploadScratch.resize(size_t(w) * size_t(rows) * 2u);
			uint8_t * const below = _UploadScratch.data() + size_t(w) * size_t(h) * 2u;
			for (size_t i = 0; i < classes.size(); ++i) {
				below[i * 2u] = classes[i];
				below[i * 2u + 1u] = 0;
			}
		}
	} else if (shore_pre != 0 && !is_extra && w == TILE_W && h == TILE_H) {
		rows = 2 * h;
		_UploadScratch.resize(size_t(w) * size_t(rows) * 2u);
		Precompute_Shore_Diamond(_UploadScratch.data(), _UploadScratch.data() + size_t(w) * size_t(h) * 2u, shore_pre >= 2);
		packed_shore = shore_pre;
	}

	int out_x = 0;
	int out_y = 0;
	if (!_TilePacker.Alloc(w, rows, out_x, out_y)) {
		_TileAtlasFull = true;
		_Stats.NoAtlas++;
		return false;
	}
	uint32_t const bytes = uint32_t(_UploadScratch.size());
	bgfx::updateTexture2D(
		_TileAtlas, 0, 0, uint16_t(out_x), uint16_t(out_y), uint16_t(w), uint16_t(rows),
		bgfx::copy(_UploadScratch.data(), bytes));
	_Stats.AtlasUploads++;
	_Stats.AtlasBytes += bytes;

	out_entry.X = out_x;
	out_entry.Y = out_y;
	out_entry.Width = w;
	out_entry.Height = h;
	out_entry.ShorePre = packed_shore;
	for (int i = 0; i < 4; ++i) {
		out_entry.HolePalMask[i] = hole_pal_mask[i];
		out_entry.ExtraPalMask[i] = extra_pal_mask[i];
	}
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


static constexpr int LAT_KEY_GENERATED = 1 << 24;		// Lat_Cell_Record keys of generated variants lie above every tile's.
static constexpr int LAT_KEY_JOINED = 2 << 24;		// Lat_Cell_Record keys of slope-joined transition pieces (distinguished from unjoined tiles).

// The generated ground as this frame's walk uses it, read once a prepare (Lat_Gen_Refresh).
struct LatMixSet
{
	int StockTile;		// The first tile of a stock transition set whose pieces are varied.
	int Percent;
	int Family;
};
static LatMixSet _LatMixSets[4];
static int _LatMixCount = 0;
static bool _LatFixOn = false;
/*
 * Stock slopes stand in for the ground round them in the field (Lat_Stand_In, Slope_Ground) and the flat pieces beside
 * them join that ground (Lat_Join_Record); the ground on the slope itself is drawn by the shader. Temperate only: the
 * snow theatre's slopes border painted families (rock, grey ground), which keep their art.
 */
static bool _LatSlopeOn = false;

// What a ramp or a flat piece beside a slope draws: per cell 0 (not asked yet), 1 (its own art) or 2 + an index into
// _LatFixList. A corner ramp with an edge fix-up is asked again every LAT_FIX_PERIOD prepares, so a change of the
// ground beside it shows within about a second; a piece's join with a slope's ground every LAT_SLOPE_PERIOD prepares.
struct LatFixEntry
{
	IsoTileRecord const * Source;
	IsoTileRecord const * Made;
	int Key;
};
static constexpr uint32_t LAT_FIX_PERIOD = 64;
static constexpr uint32_t LAT_SLOPE_PERIOD = 256;
static std::vector<uint16_t> _LatFixSlots;
static std::vector<LatFixEntry> _LatFixList;
static std::unordered_map<uint64_t, uint16_t> _LatFixIndex;	// _LatFixList by its two records, hashed.

// Slope_Ground's answer per cell (0: not asked; else 1 + group * 16 + neighbour case), kept for the blend's reading
// of the same cell; the rolling scan of the ground groups asks again (Lat_Stand_In).
static std::vector<uint8_t> _LatSlopeAnswers;


/// The light box of a slope record, placed in the tile atlas the first time it is asked for. A band only looks it up: a miss sets Bailed.
static bool Lat_Slope_Light(IsoTileRecord const * record, LatSlopeLight & out, TerrainBand * band, IsometricTileTypeClass const * ittype = nullptr)
{
	out = LatSlopeLight{ -1, -1, 0 };
	auto const known = _LatSlopeLights.find(record);
	if (known != _LatSlopeLights.end()) {
		out = known->second;
		return out.X >= 0;
	}
	if (band != nullptr) {
		band->Bailed = true;
		return false;
	}
	int ref_tile = -1;
	if (ittype != nullptr && int(ittype->HeapID) >= _LatGenLow) {
		int const generated = LatGen_Family_Of_Tile(int(ittype->HeapID));
		if (generated >= 0 && LatGen_Family(generated).Slopes) {
			ref_tile = LatGen_Family(generated).PlainTile;
		}
	}
	std::vector<uint8_t> light;
	int top = 0;
	int rows = 0;
	LatSlopeLight entry = { -1, -1, 0 };
	if (LatGen_Slope_Light(record, light, top, rows, ref_tile) && rows > 0) {
		int x = 0;
		int y = 0;
		if (!_TilePacker.Alloc(TILE_W, rows, x, y)) {
			_TileAtlasFull = true;
			_Stats.NoAtlas++;
			return false;
		}
		_UploadScratch.assign(size_t(TILE_W) * size_t(rows) * 2u, uint8_t(0));
		for (size_t i = 0; i < light.size() && i * 2u < _UploadScratch.size(); ++i) {
			_UploadScratch[i * 2u] = light[i];
		}
		bgfx::updateTexture2D(_TileAtlas, 0, 0, uint16_t(x), uint16_t(y), uint16_t(TILE_W), uint16_t(rows),
			bgfx::copy(_UploadScratch.data(), uint32_t(_UploadScratch.size())));
		_Stats.AtlasUploads++;
		_Stats.AtlasBytes += uint32_t(_UploadScratch.size());
		entry = LatSlopeLight{ x, y, top };
	}
	_LatSlopeLights[record] = entry;
	out = entry;
	return entry.X >= 0;
}

/// Is the cell a stock, multi-cell, water-shore, or generated slope the blend draws on?
static bool Kind_Slope_Blend(TileKind * kind, TerrainBand * band, IsometricTileTypeClass const * ittype, int subtile)
{
	if (kind != nullptr && (kind->Known & KIND_SLOPE_BLEND) != 0) {
		return kind->SlopeBlend;
	}
	if (band != nullptr) {
		band->Bailed = true;
		return false;
	}
	bool ramp_set = false;
	LandType const land = (ittype != nullptr) ? ittype->Land_Type(subtile) : LAND_NONE;
	bool const answer = Lat_Stock_Slope(ittype, ramp_set)
		&& (land == LAND_CLEAR || land == LAND_ROUGH || land == LAND_ROCK);
	if (kind != nullptr) {
		kind->SlopeBlend = answer;
		kind->Known |= KIND_SLOPE_BLEND;
	}
	return answer;
}

static void Lat_Gen_Reset(void)
{
	LatGen_Picture_Reset();
	_LatSlopeLights.clear();
	std::fill(_LatFixSlots.begin(), _LatFixSlots.end(), uint16_t(0));
	std::fill(_LatSlopeAnswers.begin(), _LatSlopeAnswers.end(), uint8_t(0));
	std::fill(_LatSlopeRowSum.begin(), _LatSlopeRowSum.end(), uint16_t(0));
	_LatFixList.clear();
	_LatFixIndex.clear();
}

/// The index in _LatFixList of the pair (record, made), added when new; SIZE_MAX when the list is full. Game thread only.
static size_t Lat_Fix_Entry(IsoTileRecord const * record, IsoTileRecord const * made, int key = -1)
{
	uint64_t const pair_key = uint64_t(reinterpret_cast<uintptr_t>(record)) * 0x9E3779B97F4A7C15ull ^ uint64_t(reinterpret_cast<uintptr_t>(made));
	auto const known = _LatFixIndex.find(pair_key);
	size_t index = _LatFixList.size();
	if (known != _LatFixIndex.end()) {
		if (_LatFixList[known->second].Source == record && _LatFixList[known->second].Made == made) {
			if (key >= 0 && _LatFixList[known->second].Key < 0) {
				_LatFixList[known->second].Key = key;
			}
			return known->second;
		}
		// Two pairs share the key (the later one holds it): look the pair up the slow way.
		for (index = 0; index < _LatFixList.size() && (_LatFixList[index].Source != record || _LatFixList[index].Made != made); ++index) {
		}
		if (index < _LatFixList.size()) {
			if (key >= 0 && _LatFixList[index].Key < 0) {
				_LatFixList[index].Key = key;
			}
			return index;
		}
	}
	// Every pair added is keyed, and keys are only replaced, never dropped, so a key not found is a pair not listed.
	if (index >= 65000u) {
		return SIZE_MAX;
	}
	_LatFixList.push_back(LatFixEntry{ record, made, key });
	_LatFixIndex[pair_key] = uint16_t(index);
	return index;
}

static void Lat_Gen_Refresh(bool snow)
{
	(void)snow;
	_LatMixCount = 0;
	_LatGenLow = INT_MAX;
	_LatFixOn = _LatOn && LatGen_Has_Fixups();
	_LatSlopeOn = _LatOn;
	int const families = LatGen_Family_Count();
	for (int f = 0; f < families; ++f) {
		LatGenFamily const & family = LatGen_Family(f);
		if (family.First >= 0) {
			_LatGenLow = std::min(_LatGenLow, family.First);
		}
		if (_LatOn && family.StockTile >= 0 && family.MixPercent > 0 && family.Ready && _LatMixCount < int(std::size(_LatMixSets))) {
			_LatMixSets[_LatMixCount++] = LatMixSet{ family.StockTile, family.MixPercent, f };
		}
	}
	// The per-cell tables are made here, on the game thread, before the walk's workers may read them (Lat_Gen_Record).
	if (_LatFixOn || _LatSlopeOn) {
		size_t const cells = size_t(FIELD_N) * size_t(FIELD_N);
		if (_LatFixSlots.size() != cells) {
			_LatFixSlots.assign(cells, uint16_t(0));
		}
		if (_LatSlopeAnswers.size() != cells) {
			_LatSlopeAnswers.assign(cells, uint8_t(0));
		}
	}
}

/// Is the tile one of the theatre's slope sets (stock slopes, fix-ups, ramp pieces, water-shore slopes, or generated slopes)?
static bool Lat_Stock_Slope(IsometricTileTypeClass const * ittype, bool & ramp_set)
{
	ramp_set = false;
	if (ittype == nullptr) {
		return false;
	}
	int const base = ittype->TileSetBaseID;
	auto in_set = [base](IsometricTileType t) { return t != ISOTILE_INVALID && base == int(t); };
	ramp_set = in_set(IsometricTileTypeClass::RampStart);
	if (ramp_set || in_set(IsometricTileTypeClass::RampSmooth) || in_set(IsometricTileTypeClass::MMRampBase)
		|| in_set(IsometricTileTypeClass::SlopeSetPieces) || in_set(IsometricTileTypeClass::SlopeSetPieces2)
		|| in_set(IsometricTileTypeClass::CliffRamps)) {
		return true;
	}
	if (_strnicmp(ittype->Filename, "wslope", 6) == 0 || _strnicmp(ittype->Filename, "mwslop", 6) == 0) {
		return true;
	}
	if (_LatGenLow != INT_MAX && int(ittype->HeapID) >= _LatGenLow) {
		int const generated = LatGen_Family_Of_Tile(int(ittype->HeapID));
		return generated >= 0 && LatGen_Family(generated).Slopes;
	}
	return false;
}

/*
 * The ground a cell gives a slope beside it: the group of a flat open cell, or of a placed slope set; NONE
 * otherwise. A transition piece counts as its family's ground only when its one other side (if any) is `toward`,
 * the side that faces the slope (bit 1 north ... 8 west): the stock pieces always end in clear ground toward a
 * slope, so a piece that is its family's ground on its other three sides speaks for that ground, and a tuft does not.
 */
static int Slope_Neighbour_Group(CellClass const & n, bool snow, bool & is_ramp, int toward, int * partial = nullptr)
{
	is_ramp = (n.Ramp != RAMP_NONE);
	if (partial != nullptr) {
		*partial = LatBlend::NONE;
	}
	// A piece of a ground that is that ground on at least one side other than toward the slope (the edge of a patch,
	// not a tuft): it does not speak for the slope's ground, but the slope's edge beside it joins that ground.
	auto edge_of = [&](int g, int bits) {
		int const others = bits & ~toward & 15;
		int const count = (others & 1) + (others >> 1 & 1) + (others >> 2 & 1) + (others >> 3 & 1);
		if (partial != nullptr && count <= 2 && (g == LatBlend::ROUGH || g == LatBlend::SAND || g == LatBlend::GREEN)) {
			*partial = g;
		}
	};
	bool const none = (n.ITType == ISOTILE_NONE);
	int type = none ? int(TILE_CLEAR) : int(n.ITType);
	if (type < 0 || type >= IsometricTileTypes.Count()) {
		return LatBlend::NONE;
	}
	if (type >= _LatGenLow) {
		int const generated = LatGen_Family_Of_Tile(type);
		if (generated >= 0) {
			LatGenFamily const & family = LatGen_Family(generated);
			// A placed slope set is its ground; a cell of a generated flat set counts as its new ground.
			if (is_ramp != family.Slopes) {
				return LatBlend::NONE;
			}
			if (!family.Slopes && ((type - family.First) & ~toward) != 0) {
				int const plain = family.PlainTile;
				if (plain >= 0 && plain < IsometricTileTypes.Count()) {
					edge_of(Lat_Tile_Group(IsometricTileTypes[plain], 0, snow), type - family.First);
				}
				return LatBlend::NONE;
			}
			type = family.PlainTile;
			if (type < 0 || type >= IsometricTileTypes.Count()) {
				return LatBlend::NONE;
			}
			int const g = Lat_Tile_Group(IsometricTileTypes[type], 0, snow);
			return (g == LatBlend::ROUGH || g == LatBlend::SAND || g == LatBlend::GREEN) ? g : int(LatBlend::NONE);
		}
	}
	if (is_ramp) {
		return LatBlend::NONE;
	}
	bool piece = false;
	IsometricTileTypeClass const * const tile = IsometricTileTypes[type];
	int const g = Lat_Tile_Group(tile, none ? 0 : int(n.SubTile), snow, &piece);
	if (piece && ((type - tile->TileSetBaseID) & ~toward) != 0) {
		edge_of(g, type - tile->TileSetBaseID);
		return LatBlend::NONE;
	}
	return (g == LatBlend::ROUGH || g == LatBlend::SAND || g == LatBlend::GREEN) ? g : int(LatBlend::NONE);
}

/// Does a slope cell have a flat neighbour of the ground `group` (the plain ground or the edge of a patch of it), or is it itself a placed slope of it?
static bool Slope_Touches(Cell const & cell, int group, bool snow)
{
	static FacingType const facing[LatGen::EDGE_COUNT] = { FACING_N, FACING_E, FACING_S, FACING_W };
	CellClass const & cc = Map[cell];
	bool is_ramp = false;
	if (Slope_Neighbour_Group(cc, snow, is_ramp, 0) == group) {
		return true;
	}
	for (int e = 0; e < LatGen::EDGE_COUNT; ++e) {
		Cell const nc = Adjacent_Cell(cell, facing[e]);
		// The edge of a patch of the ground counts too (Slope_Neighbour_Group's partial), so grass slopes side by side meet grass to grass.
		int partial = LatBlend::NONE;
		if (Map.Is_Valid(nc)) {
			int const g = Slope_Neighbour_Group(Map[nc], snow, is_ramp, 1 << ((e + 2) % LatGen::EDGE_COUNT), &partial);
			if (!is_ramp && (g == group || partial == group)) {
				return true;
			}
		}
	}
	return false;
}

/*
 * The ground a stock slope takes in the picture (Ground on slopes, docs/lat_generation.md): the sand, grass or
 * rough ground most of its four neighbours hold (a neighbouring slope speaks for the flat ground beside it), and
 * the neighbour case of that ground: a bit for each edge (1 north ... 8 west) whose neighbour is not that ground.
 * A neighbouring slope counts as that ground when it touches it; a cell past the map counts as that ground.
 * NONE: the slope keeps its art. Integers and the map only, so every machine draws the same.
 */
static int Slope_Ground(Cell const & cell, bool snow, int & piece_case)
{
	static FacingType const facing[LatGen::EDGE_COUNT] = { FACING_N, FACING_E, FACING_S, FACING_W };
	piece_case = 0;
	int groups[LatGen::EDGE_COUNT];
	int partials[LatGen::EDGE_COUNT];
	bool ramps[LatGen::EDGE_COUNT];
	bool valid[LatGen::EDGE_COUNT];
	int count[LatBlend::GROUP_COUNT] = {};
	int second[LatBlend::GROUP_COUNT] = {};
	// Flat neighbours that hold none of the three grounds (clear ground, a piece that is not its ground toward the
	// slope, a road): rivals, so one grass neighbour among clear ground does not lay grass on the slope (owner picture 04).
	int rivals = 0;
	int second_rivals = 0;
	for (int e = 0; e < LatGen::EDGE_COUNT; ++e) {
		Cell const nc = Adjacent_Cell(cell, facing[e]);
		valid[e] = Map.Is_Valid(nc);
		groups[e] = LatBlend::NONE;
		partials[e] = LatBlend::NONE;
		ramps[e] = false;
		if (!valid[e]) {
			continue;
		}
		groups[e] = Slope_Neighbour_Group(Map[nc], snow, ramps[e], 1 << ((e + 2) % LatGen::EDGE_COUNT), &partials[e]);
		if (groups[e] != LatBlend::NONE) {
			++count[groups[e]];
		} else if (ramps[e]) {
			// A slope beside a slope: the ground beside that one, counted below the flat neighbours'.
			for (int k = 0; k < LatGen::EDGE_COUNT; ++k) {
				Cell const kc = Adjacent_Cell(nc, facing[k]);
				bool kr = false;
				int const kg = Map.Is_Valid(kc) ? Slope_Neighbour_Group(Map[kc], snow, kr, 1 << ((k + 2) % LatGen::EDGE_COUNT)) : int(LatBlend::NONE);
				if (kg != LatBlend::NONE && !kr) {
					++second[kg];
				} else if (Map.Is_Valid(kc) && !kr) {
					++second_rivals;
				}
			}
		} else if (partials[e] == LatBlend::NONE) {
			++rivals;
		}
	}
	int ground = LatBlend::NONE;
	static int const order[3] = { LatBlend::SAND, LatBlend::GREEN, LatBlend::ROUGH };
	for (int g : order) {
		if (count[g] > 0 && (ground == LatBlend::NONE || count[g] > count[ground])) {
			ground = g;
		}
	}
	// One ground neighbour among three rivals does not lay it; one beside two rivals does, in a soft tongue from that edge.
	if (ground != LatBlend::NONE && count[ground] * 2 < rivals) {
		return LatBlend::NONE;
	}
	if (ground == LatBlend::NONE) {
		for (int g : order) {
			if (second[g] > 0 && (ground == LatBlend::NONE || second[g] > second[ground])) {
				ground = g;
			}
		}
		if (ground != LatBlend::NONE && (rivals > 0 || second[ground] < second_rivals)) {
			return LatBlend::NONE;
		}
	}
	if (ground == LatBlend::NONE) {
		return LatBlend::NONE;
	}
	for (int e = 0; e < LatGen::EDGE_COUNT; ++e) {
		// The edge of a patch of this ground beside the slope counts as this ground there, so the slope's ground meets it.
		bool same = !valid[e] || groups[e] == ground || partials[e] == ground;
		if (!same && ramps[e] && groups[e] == LatBlend::NONE) {
			same = Slope_Touches(Adjacent_Cell(cell, facing[e]), ground, snow);
		}
		if (!same) {
			piece_case |= 1 << e;
		}
	}
	return ground;
}

/// Slope_Ground through the per-cell answer: refresh asks again; otherwise a kept answer is used.
static int Slope_Ground_Kept(Cell const & cell, bool snow, int & piece_case, bool refresh)
{
	piece_case = 0;
	if (cell.X < 0 || cell.Y < 0 || cell.X >= FIELD_N || cell.Y >= FIELD_N) {
		return Slope_Ground(cell, snow, piece_case);
	}
	if (_LatSlopeAnswers.empty()) {
		_LatSlopeAnswers.assign(size_t(FIELD_N) * size_t(FIELD_N), uint8_t(0));
	}
	uint8_t & answer = _LatSlopeAnswers[size_t(cell.X) + size_t(cell.Y) * size_t(FIELD_N)];
	if (answer != 0 && !refresh) {
		int const g = (answer - 1) / LatGen::CASES;
		piece_case = (answer - 1) % LatGen::CASES;
		return g == 0 ? int(LatBlend::NONE) : g - 1;
	}
	int const g = Slope_Ground(cell, snow, piece_case);
	int const code = 1 + (g == LatBlend::NONE ? 0 : g + 1) * LatGen::CASES + piece_case;
	answer = uint8_t(code);
	return g;
}

/// The ground whose transition pieces a tile belongs to (ROUGH, SAND or GREEN, ending in clear at its rim), or NONE.
static int Lat_Join_Group(IsometricTileTypeClass const * tile, bool snow)
{
	int const tile_id = int(tile->HeapID);
	if (tile_id >= _LatGenLow) {
		int const generated = LatGen_Family_Of_Tile(tile_id);
		if (generated >= 0) {
			LatGenFamily const & fam = LatGen_Family(generated);
			if (!fam.Slopes && tile_id > fam.First && tile_id < fam.First + LatGen::CASES
				&& fam.BaseTile == int(IsometricTileTypeClass::ClearTile)
				&& fam.PlainTile >= 0 && fam.PlainTile < IsometricTileTypes.Count()) {
				int const g = Lat_Tile_Group(IsometricTileTypes[fam.PlainTile], 0, snow);
				if (g == LatBlend::ROUGH || g == LatBlend::SAND || g == LatBlend::GREEN) {
					return g;
				}
			}
			return LatBlend::NONE;
		}
	}
	int const sb = tile->TileSetBaseID;
	LatFamily fam[LatBlend::GROUP_COUNT];
	int const n = Lat_Families(fam, LatBlend::GROUP_COUNT, snow);
	for (int i = 0; i < n; ++i) {
		int const g = int(fam[i].Group);
		if ((g == LatBlend::ROUGH || g == LatBlend::SAND || g == LatBlend::GREEN) && *fam[i].Pieces != ISOTILE_INVALID && sb == int(*fam[i].Pieces)) {
			return g;
		}
	}
	return LatBlend::NONE;
}

/*
 * A flat transition piece of `group` whose clear rim (the sides in bits) faces a stock slope that takes that ground
 * (Slope_Ground) on all edges but two at most, and on the edge toward the piece, draws with the ground let in from those sides (LatGen_Join_Record), so the flat
 * ground joins the slope's. Answers are kept in the cell's slot like a slope's and asked again as rarely; with a
 * band it only reads, as Lat_Gen_Record does.
 */
static IsoTileRecord const * Lat_Join_Record(Cell const & cell, IsoTileRecord const * record, IsometricTileTypeClass const * ittype, int group, int bits, bool snow, TerrainBand * band, int * key)
{
	if (_LatFixSlots.empty()) {
		if (band != nullptr) {
			band->Bailed = true;
			return record;
		}
		_LatFixSlots.assign(size_t(FIELD_N) * size_t(FIELD_N), uint16_t(0));
	}
	size_t const at = size_t(cell.X) + size_t(cell.Y) * size_t(FIELD_N);
	uint16_t const slot = _LatFixSlots[at];
	bool const refresh = slot == 0 || ((uint32_t(at) + _PrepareSerial) % LAT_SLOPE_PERIOD) == 0;
	if (!refresh) {
		if (slot == 1) {
			return record;
		}
		LatFixEntry const & entry = _LatFixList[size_t(slot) - 2u];
		if (entry.Source == record) {
			if (key != nullptr && entry.Key >= 0) {
				*key = entry.Key;
			}
			return entry.Made;
		}
	}
	if (band != nullptr) {
		band->Bailed = true;
		return record;
	}
	static FacingType const facing[LatGen::EDGE_COUNT] = { FACING_N, FACING_E, FACING_S, FACING_W };
	int edges = 0;
	for (int e = 0; e < LatGen::EDGE_COUNT; ++e) {
		if ((bits >> e & 1) == 0) {
			continue;
		}
		Cell const nc = Adjacent_Cell(cell, facing[e]);
		if (!Map.Is_Valid(nc)) {
			continue;
		}
		CellClass const & n = Map[nc];
		if (n.Ramp == RAMP_NONE || n.ITType == ISOTILE_NONE || int(n.ITType) < 0 || int(n.ITType) >= IsometricTileTypes.Count()) {
			continue;
		}
		IsometricTileTypeClass const * const ntile = IsometricTileTypes[int(n.ITType)];
		bool ramp_set = false;
		LandType const nland = ntile->Land_Type(int(n.SubTile));
		if (!Lat_Stock_Slope(ntile, ramp_set) || (nland != LAND_CLEAR && nland != LAND_ROUGH && nland != LAND_ROCK)) {
			continue;
		}
		int const nid = int(ntile->HeapID);
		int const ngen = (nid >= _LatGenLow) ? LatGen_Family_Of_Tile(nid) : -1;
		if (ngen >= 0 && LatGen_Family(ngen).Slopes) {
			int const plain = LatGen_Family(ngen).PlainTile;
			int const pg = (plain >= 0 && plain < IsometricTileTypes.Count()) ? Lat_Tile_Group(IsometricTileTypes[plain], 0, snow) : int(LatBlend::NONE);
			if (pg == group) {
				edges |= 1 << e;
			}
			continue;
		}
		int piece_case = 0;
		int const g = Slope_Ground_Kept(nc, snow, piece_case, refresh);
		int const others = (piece_case & 1) + (piece_case >> 1 & 1) + (piece_case >> 2 & 1) + (piece_case >> 3 & 1);
		// Only where the slope's own edge toward this piece has the ground, so the two meet ground to ground.
		if (g == group && others <= 2 && (piece_case >> ((e + 2) % LatGen::EDGE_COUNT) & 1) == 0) {
			edges |= 1 << e;
		}
	}
	int const variant = LatGen::Slope_Variant(cell.X, cell.Y);
	IsometricTileTypeClass const * const plain = (edges != 0) ? Lat_Plain_Type(group, snow) : nullptr;
	IsoTileRecord const * const made = (plain != nullptr) ? LatGen_Join_Record(record, int(plain->HeapID), edges, variant) : nullptr;
	if (made == nullptr) {
		_LatFixSlots[at] = 1;
		return record;
	}
	int const join_key = (ittype != nullptr) ? (LAT_KEY_JOINED + (int(ittype->HeapID) << 6) + ((edges & 15) << 2) + variant) : -1;
	size_t const index = Lat_Fix_Entry(record, made, join_key);
	if (key != nullptr && join_key >= 0) {
		*key = join_key;
	}
	if (index == SIZE_MAX) {
		return made;
	}
	_LatFixSlots[at] = uint16_t(index + 2u);
	return made;
}

/*
 * Generated ground in the picture (latgensets.h, docs/lat_generation.md), while the ground is blended: a fixed
 * share of the cells of a stock transition set draw the generated piece of their case, a flat piece facing a slope
 * that takes its ground joins it (Lat_Join_Record), and a corner ramp that meets flat open ground along a level edge
 * draws with that ground let in along the edge. The map keeps its tiles. key, when given, receives the name of a
 * generated variant. With a band (a worker of the terrain walk) it only reads: a variant not made yet, a cell not asked
 * yet or due to be asked again sets band->Bailed, and the game thread answers for the cell in its place in the walk.
 */
static IsoTileRecord const * Lat_Gen_Record(Cell const & cell, CellClass const & cc, IsometricTileTypeClass const * ittype, int subtile, IsoTileRecord const * record, bool snow, int * key = nullptr, TerrainBand * band = nullptr)
{
	if (record == nullptr || ittype == nullptr) {
		return record;
	}
	int const ramp = record->RampType;
	if (ramp == 0) {
		int const base = ittype->TileSetBaseID;
		// A piece whose clear rim faces a slope (most pieces have none there: one neighbour read a set side).
		if (_LatSlopeOn && subtile == 0 && cell.X >= 0 && cell.Y >= 0 && cell.X < FIELD_N && cell.Y < FIELD_N) {
			int const bits = int(ittype->HeapID) - base;
			bool beside = false;
			if (bits > 0 && bits < LatGen::CASES) {
				static FacingType const facing[LatGen::EDGE_COUNT] = { FACING_N, FACING_E, FACING_S, FACING_W };
				for (int e = 0; e < LatGen::EDGE_COUNT && !beside; ++e) {
					Cell const nc = Adjacent_Cell(cell, facing[e]);
					beside = (bits >> e & 1) != 0 && Map.Is_Valid(nc) && Map[nc].Ramp != RAMP_NONE;
				}
			}
			int const group = beside ? Lat_Join_Group(ittype, snow) : int(LatBlend::NONE);
			if (group != LatBlend::NONE) {
				IsoTileRecord const * const joined = Lat_Join_Record(cell, record, ittype, group, bits, snow, band, key);
				if (joined != record || (band != nullptr && band->Bailed)) {
					return joined;
				}
			}
		}
		for (int m = 0; m < _LatMixCount; ++m) {
			LatMixSet const & mix = _LatMixSets[m];
			if (base != mix.StockTile) {
				continue;
			}
			int const piece = int(ittype->HeapID) - base;
			if (subtile != 0 || piece <= 0 || piece >= LatGen::CASES || !LatGen::Mix_Pick(cell.X, cell.Y, mix.Percent)) {
				return record;
			}
			bool missed = false;
			IsoTileRecord const * const made = LatGen_Mix_Record(mix.Family, piece, record, (band != nullptr) ? &missed : nullptr);
			if (missed) {
				band->Bailed = true;
				return record;
			}
			if (made == nullptr) {
				return record;
			}
			if (key != nullptr) {
				*key = LAT_KEY_GENERATED + mix.Family * LatGen::CASES + piece;
			}
			return made;
		}
		return record;
	}
	// The ground on a stock slope is drawn by the blend in the shader (the slope's light box, Lat_Slope_Light), from the
	// same field as the flat ground beside it, so no picture is laid here; only a corner ramp's edge fix-up is made.
	bool ramp_set = false;
	Lat_Stock_Slope(ittype, ramp_set);
	bool const fix = _LatFixOn && ramp_set && LatGen::Ramp_Is_Corner(ramp);
	if (!fix || cell.X < 0 || cell.Y < 0 || cell.X >= FIELD_N || cell.Y >= FIELD_N) {
		return record;
	}
	if (_LatFixSlots.empty()) {
		if (band != nullptr) {
			band->Bailed = true;
			return record;
		}
		_LatFixSlots.assign(size_t(FIELD_N) * size_t(FIELD_N), uint16_t(0));
	}
	size_t const at = size_t(cell.X) + size_t(cell.Y) * size_t(FIELD_N);
	uint16_t const slot = _LatFixSlots[at];
	if (slot != 0 && ((uint32_t(at) + _PrepareSerial) % LAT_FIX_PERIOD) != 0) {
		if (slot == 1) {
			return record;
		}
		LatFixEntry const & entry = _LatFixList[size_t(slot) - 2u];
		if (entry.Source == record) {
			return entry.Made;
		}
	}
	// Asking again reads the neighbours' tiles and may make a record and change the tables: the game thread's work.
	if (band != nullptr) {
		band->Bailed = true;
		return record;
	}
	// The corner ramp's edge fix-up.
	IsoTileRecord const * const source = record;
	static FacingType const facing[LatGen::EDGE_COUNT] = { FACING_N, FACING_E, FACING_S, FACING_W };
	int edges = 0;
	IsoTileRecord const * ground[LatGen::EDGE_COUNT] = { nullptr, nullptr, nullptr, nullptr };
	for (int e = 0; fix && e < LatGen::EDGE_COUNT; ++e) {
		int lift = 0;
		if (!LatGen::Ramp_Edge_Level(ramp, e, lift)) {
			continue;
		}
		Cell const nc = Adjacent_Cell(cell, facing[e]);
		if (!Map.Is_Valid(nc)) {
			continue;
		}
		CellClass const & n = Map[nc];
		if (n.Ramp != RAMP_NONE || int(n.Height) != int(cc.Height) + lift) {
			continue;
		}
		bool const none = (n.ITType == ISOTILE_NONE);
		int const type = none ? int(TILE_CLEAR) : int(n.ITType);
		if (type < 0 || type >= IsometricTileTypes.Count()) {
			continue;
		}
		// The ground let in is the plain tile of the neighbour's ground; a transition piece ends in clear ground at its rim, as the stock fix-ups assume.
		IsometricTileTypeClass const * plain = nullptr;
		int const generated = LatGen_Family_Of_Tile(type);
		if (generated >= 0) {
			LatGenFamily const & family = LatGen_Family(generated);
			int const as = (type == family.First) ? family.PlainTile : family.BaseTile;
			plain = (as >= 0 && as < IsometricTileTypes.Count()) ? IsometricTileTypes[as] : nullptr;
		} else {
			bool piece = false;
			int const group = Lat_Tile_Group(IsometricTileTypes[type], none ? 0 : int(n.SubTile), snow, &piece);
			if (group != LatBlend::NONE) {
				plain = Lat_Plain_Type(piece ? int(LatBlend::CLEAR) : group, snow);
			}
		}
		IsoTileRecord const * const gr = Lat_First_Record(plain);
		if (gr == nullptr || gr->RampType != 0) {
			continue;
		}
		edges |= 1 << e;
		ground[e] = gr;
	}
	IsoTileRecord const * const fixed = (edges != 0) ? LatGen_Fixup_Record(source, edges, ground) : nullptr;
	IsoTileRecord const * const made = (fixed != nullptr) ? fixed : source;
	if (made == record) {
		_LatFixSlots[at] = 1;
		return record;
	}
	size_t const index = Lat_Fix_Entry(record, made);
	if (index == SIZE_MAX) {
		return made;
	}
	_LatFixSlots[at] = uint16_t(index + 2u);
	return made;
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
	IsoTileRecord const * const record = (set != nullptr) ? set->Fetch_Record_Pointer(subtile) : nullptr;
	// A ramp's art is read as the tile has it, without its edge fix-up.
	return (record != nullptr && record->RampType == 0) ? Lat_Gen_Record(cc.CellID, cc, ittype, subtile, record, _TibSnow, &key) : record;
}


static void Lat_Palette_Rgb(uint8_t * out_768)
{
	for (int i = 0; i < 256; ++i) {
		out_768[i * 3 + 0] = (unsigned char)IsoTilePalette[i].Get_Red();
		out_768[i * 3 + 1] = (unsigned char)IsoTilePalette[i].Get_Green();
		out_768[i * 3 + 2] = (unsigned char)IsoTilePalette[i].Get_Blue();
	}
}


/// How much each palette index speaks for a family's ground against base_group (LatBlend::Piece_Scores), or null when its art cannot be read.
static float const * Lat_Scores(int group, bool snow, int base_group = LatBlend::CLEAR)
{
	if (group <= LatBlend::CLEAR || group >= LatBlend::GROUP_COUNT
		|| base_group < LatBlend::CLEAR || base_group >= LatBlend::GROUP_COUNT) {
		return nullptr;
	}
	if (!_LatScoresValid[group][base_group]) {
		uint32_t const * const family = Lat_Group_Counts(group, snow);
		uint32_t const * const base_counts = Lat_Group_Counts(base_group, snow);
		if (family == nullptr || base_counts == nullptr) {
			return nullptr;
		}
		uint8_t rgb[768];
		Lat_Palette_Rgb(rgb);
		LatBlend::Piece_Scores(family, base_counts, rgb, _LatScores[group][base_group]);
		_LatScoresValid[group][base_group] = true;
	}
	return _LatScores[group][base_group];
}


/// The group the tile a cell draws stands in for when the cell is not open ground: clear ground, or NONE when it cannot be read (a stock slope) or its art is largely a family's ground; looks then names those families (a bit each, 1 << group).
static int Lat_Stand_In(CellClass const & cc, bool snow, unsigned & looks)
{
	looks = 0;
	int const generated = (cc.ITType != ISOTILE_NONE && int(cc.ITType) >= _LatGenLow) ? LatGen_Family_Of_Tile(int(cc.ITType)) : -1;
	if (generated >= 0) {
		// A generated piece is drawn as painted and holds two grounds: both carry on under it.
		LatGenFamily const & family = LatGen_Family(generated);
		int const tiles[2] = { family.PlainTile, family.BaseTile };
		for (int tile : tiles) {
			if (tile >= 0 && tile < IsometricTileTypes.Count()) {
				int const g = Lat_Tile_Group(IsometricTileTypes[tile], 0, snow);
				if (g > LatBlend::CLEAR) {
					looks |= 1u << g;
				}
			}
		}
		return looks != 0u ? LatBlend::NONE : LatBlend::CLEAR;
	}
	if (_LatOn && cc.Ramp != RAMP_NONE && cc.ITType != ISOTILE_NONE && int(cc.ITType) < IsometricTileTypes.Count()) {
		// Stock slopes never stamp whole cells in CoverMap; they remain unreadable so the broad bell carries ground smoothly over them.
		bool ramp_set = false;
		if (Lat_Stock_Slope(IsometricTileTypes[int(cc.ITType)], ramp_set)) {
			return LatBlend::NONE;
		}
	}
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
	LatFamily fam[LatBlend::GROUP_COUNT];
	int const n = Lat_Families(fam, LatBlend::GROUP_COUNT, snow);
	for (int i = 0; i < n; ++i) {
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
static LatPiece const * Lat_Piece(CellClass const & cc, int group, bool snow, int base_group)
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
	float const * const scores = Lat_Scores(group, snow, base_group);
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


/// Fills u_latPlain: up to eight plain tile atlas positions (across variations and subtiles) and the ground class of each group (-1: none).
static void Lat_Fill_Plain(bool snow)
{
	std::fill(std::begin(_LatPlain), std::end(_LatPlain), -1.0f);
	for (int g = LatBlend::CLEAR; g < LatBlend::GROUP_COUNT; ++g) {
		IsometricTileTypeClass const * const first = Lat_Plain_Type(g, snow);
		TileCacheEntry entries[8];
		int count = 0;
		IsometricTileTypeClass const * tile = first;
		for (int v = 0; tile != nullptr && v < 16 && count < 8; ++v, tile = tile->NextTileTypeInSet) {
			if (v > 0 && tile == first) {
				break;
			}
			IsoTileSet const * const set = static_cast<IsoTileSet const *>(tile->Get_Image_Data());
			int const sub_count = (set != nullptr) ? std::max(1, set->Tile_Count()) : 0;
			for (int s = 0; s < sub_count && count < 8; ++s) {
				IsoTileRecord const * const record = set->Fetch_Record_Pointer(s);
				if (record != nullptr && record->RampType == 0 && Ensure_Tile_In_Atlas(false, record, entries[count])) {
					++count;
				}
			}
		}
		if (count == 0) {
			continue;
		}
		for (int v = 0; v < 8; ++v) {
			_LatPlain[g * 16 + v * 2 + 0] = float(entries[v % count].X);
			_LatPlain[g * 16 + v * 2 + 1] = float(entries[v % count].Y);
		}
		int const cls = Ground_Class(first, 0, snow, int(first->HeapID));
		_LatPlain[28 * 4 + g] = (cls != GROUND_NONE) ? float(cls) : -1.0f;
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
static void Emit_Terrain(TerrainInstance const & inst, bool use_z, bool water = false, TerrainBand * band = nullptr)
{
	if (band != nullptr) {
		band->Instances.push_back(inst);
		band->UseZ.push_back(uint8_t((use_z ? 1 : 0) | (water ? 2 : 0)));
		return;
	}
	if (use_z && water && bgfx::isValid(_CurrentView.SnowTheatre ? _TerrainSnowLandProgram : _TerrainLandProgram)) {
		_TerrainWaterInstances.push_back(inst);
		return;
	}
	uint32_t const index = uint32_t(_TerrainInstances.size());
	_TerrainInstances.push_back(inst);
	if (!_TerrainRuns.empty() && _TerrainRuns.back().UseZ == use_z && !_TerrainRuns.back().Water) {
		_TerrainRuns.back().Count++;
	} else {
		TerrainRun run;
		run.UseZ = use_z;
		run.Water = false;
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
 * no other tile, cliff face or object draws. The other way round, a lone cell set above every
 * neighbour (a single cliff piece on flat ground, as GDI10B holds at 200,73: owner picture 11 of
 * 2026-12-05) is drawn lifted, and its spot on the ground below is a hole: there the flat tile of a
 * side neighbour is drawn at that neighbour's height, the same way. 20 cells of the stock maps.
 */
static std::vector<TerrainInstance> _BackfillInstances;
static constexpr int BACKFILL_MIN_STEP = 2;		// Levels both upper neighbours must stand above the cell (or every side neighbour below it).

enum BackfillKind { BACKFILL_NONE = 0, BACKFILL_SUNK, BACKFILL_RAISED, BACKFILL_TUNNEL_RIM };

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

static bool Cell_Has_Extra_ReadOnly(CellClass const & cc)
{
	if (cc.Elevation > 2) {
		return true;
	}
	if (cc.ITType == ISOTILE_NONE || int(cc.ITType) < 0 || int(cc.ITType) >= IsometricTileTypes.Count()) {
		return false;
	}
	IsometricTileTypeClass const * const it = IsometricTileTypes[int(cc.ITType)];
	if (it == nullptr || it->ImageData == nullptr) {
		return false;
	}
	IsoTileSet const * const set = static_cast<IsoTileSet const *>(it->ImageData);
	IsoTileRecord const * const rec = set->Fetch_Record_Pointer(cc.SubTile);
	return rec != nullptr && rec->IsHasExtraData != 0;
}

static bool Cell_Is_Tunnel_ReadOnly(CellClass const & cc)
{
	if (cc.Has_Tunnel() || cc.Land_Type() == LAND_TUNNEL) {
		return true;
	}
	if (cc.ITType != ISOTILE_NONE && int(cc.ITType) >= 0 && int(cc.ITType) < IsometricTileTypes.Count()) {
		IsometricTileTypeClass const * const it = IsometricTileTypes[int(cc.ITType)];
		if (Is_Tunnel_Set(it)) {
			return true;
		}
	}
	return false;
}

/*
 * Does Note_Cliff_Backfill act on the cell: SUNK, both upper neighbours stand far enough above it, OR this cell is
 * flat/unramped/non-extra/non-tunnel with an uncovered drop from either flat upper neighbour (healing 1-level bare
 * map drops like Stormy Valley (99, 142) and single-sided cliff gaps like (96, 119) / (64, 64..67)); RAISED, every
 * side neighbour on the map stands far enough below it (the two in front must be on the map); NONE otherwise.
 * A neighbour counts as on the map only when it is in the radar rectangle and allocated (Map.Is_Valid): Map[]
 * of a cell that is not allocated writes the shared scratch cell, and this runs on worker bands through
 * Band_Cell_Ready, so no Map[] here may reach one.
 */
static int Cliff_Backfill_Kind(Cell const & cell)
{
	CellClass const & own = Map[cell];
	Cell const up[2] = { Cell(cell.X - 1, cell.Y), Cell(cell.X, cell.Y - 1) };
	bool up_ok[2] = { false, false };
	int up_diff[2] = { 0, 0 };
	for (int i = 0; i < 2; ++i) {
		if (Map.In_Radar(up[i]) && Map.Is_Valid(up[i]) && (_SoftEdge || Map.In_Local_Radar(up[i], false))) {
			up_ok[i] = true;
			up_diff[i] = int(Map[up[i]].Height) - int(own.Height);
		}
	}
	if (up_ok[0] && up_ok[1] && up_diff[0] >= BACKFILL_MIN_STEP && up_diff[1] >= BACKFILL_MIN_STEP) {
		return Cell_Is_Tunnel_ReadOnly(own) ? BACKFILL_TUNNEL_RIM : BACKFILL_SUNK;
	}
	if (Cell_Is_Tunnel_ReadOnly(own)) {
		// Front-facing tunnel tiles meet the upper plateau along one elevated upper edge (or sit at
		// plateau height on elevated crown subtiles like TUNNEX01 ST=0); emit a single plateau-height
		// rim diamond behind the tunnel crown to seal any 1-2px transparent seam without poking into
		// the tunnel opening.
		for (int i = 0; i < 2; ++i) {
			if (up_ok[i] && Map[up[i]].Ramp == RAMP_NONE && !Cell_Is_Tunnel_ReadOnly(Map[up[i]])
				&& (up_diff[i] >= BACKFILL_MIN_STEP || (own.Height > 0 && up_diff[i] == 0))) {
				return BACKFILL_TUNNEL_RIM;
			}
		}
		return BACKFILL_NONE;
	}
	if (own.Ramp == RAMP_NONE && !Cell_Has_Extra_ReadOnly(own) && !Cell_Is_Tunnel_ReadOnly(own)) {
		for (int i = 0; i < 2; ++i) {
			if (!up_ok[i] || up_diff[i] < 1) {
				continue;
			}
			CellClass const & n = Map[up[i]];
			if (n.Ramp != RAMP_NONE || Cell_Is_Tunnel_ReadOnly(n)) {
				continue;
			}
			if (up_diff[i] >= BACKFILL_MIN_STEP || !Cell_Has_Extra_ReadOnly(n)) {
				return BACKFILL_SUNK;
			}
		}
	}
	// The two in front first: most cells end the test at the first read.
	Cell const side[4] = { Cell(cell.X + 1, cell.Y), Cell(cell.X, cell.Y + 1), Cell(cell.X - 1, cell.Y), Cell(cell.X, cell.Y - 1) };
	for (int k = 0; k < 4; ++k) {
		if (!Map.In_Radar(side[k]) || !Map.Is_Valid(side[k])) {
			if (k < 2) {
				return BACKFILL_NONE;
			}
			continue;
		}
		if (Map[side[k]].Height > own.Height - BACKFILL_MIN_STEP) {
			return BACKFILL_NONE;
		}
	}
	return BACKFILL_RAISED;
}

static bool Cliff_Backfill_Wanted(Cell const & cell)
{
	return Cliff_Backfill_Kind(cell) != BACKFILL_NONE;
}

static void Note_Cliff_Backfill(Cell const & cell, Point2D const & pixel, bool snow)
{
	int const kind = Cliff_Backfill_Kind(cell);
	if (kind == BACKFILL_NONE) {
		return;
	}
	CellClass const & own = Map[cell];
	// The cells whose flat tile may fill the hole, in the order tried: the higher upper neighbour first, or the side neighbours, those in front first.
	Cell from[7];
	int count = 0;
	int target_h = -1;
	if (kind == BACKFILL_SUNK || kind == BACKFILL_TUNNEL_RIM) {
		Cell const up[2] = { Cell(cell.X - 1, cell.Y), Cell(cell.X, cell.Y - 1) };
		bool ok[2] = { false, false };
		int h[2] = { -1, -1 };
		for (int i = 0; i < 2; ++i) {
			if (Map.In_Radar(up[i]) && Map.Is_Valid(up[i]) && (_SoftEdge || Map.In_Local_Radar(up[i], false))) {
				int const nh = int(Map[up[i]].Height);
				bool const height_ok = (kind == BACKFILL_TUNNEL_RIM)
					? (nh > int(own.Height) || (own.Height > 0 && nh == int(own.Height) && !Cell_Is_Tunnel_ReadOnly(Map[up[i]])))
					: (nh > int(own.Height));
				if (height_ok) {
					ok[i] = true;
					h[i] = nh;
				}
			}
		}
		int const pick = (ok[1] && (!ok[0] || h[1] > h[0])) ? 1 : 0;
		if (ok[pick]) {
			from[count++] = up[pick];
			target_h = h[pick];
		}
		if (ok[pick ^ 1]) {
			from[count++] = up[pick ^ 1];
		}
		Cell const diag(cell.X - 1, cell.Y - 1);
		if (target_h >= int(own.Height) && target_h > 0 && Map.In_Radar(diag) && Map.Is_Valid(diag)
			&& (_SoftEdge || Map.In_Local_Radar(diag, false)) && int(Map[diag].Height) == target_h) {
			from[count++] = diag;
		}
		if (kind == BACKFILL_TUNNEL_RIM && target_h >= int(own.Height) && target_h > 0) {
			Cell const extra_rim[4] = {
				Cell(cell.X - 2, cell.Y), Cell(cell.X, cell.Y - 2),
				Cell(cell.X - 1, cell.Y + 1), Cell(cell.X + 1, cell.Y - 1)
			};
			for (int i = 0; i < 4 && count < 7; ++i) {
				if (Map.In_Radar(extra_rim[i]) && Map.Is_Valid(extra_rim[i]) && (_SoftEdge || Map.In_Local_Radar(extra_rim[i], false))
					&& int(Map[extra_rim[i]].Height) == target_h && !Cell_Is_Tunnel_ReadOnly(Map[extra_rim[i]])) {
					from[count++] = extra_rim[i];
				}
			}
		}
	} else {
		Cell const side[4] = { Cell(cell.X + 1, cell.Y), Cell(cell.X, cell.Y + 1), Cell(cell.X - 1, cell.Y), Cell(cell.X, cell.Y - 1) };
		for (Cell const & c : side) {
			if (Map.In_Radar(c) && Map.Is_Valid(c) && (_SoftEdge || Map.In_Local_Radar(c, false))) {
				from[count++] = c;
			}
		}
	}
	for (int k = 0; k < count; ++k) {
		CellClass * src = &Map[from[k]];
		if (kind == BACKFILL_RAISED && src->Ramp != RAMP_NONE) {
			continue;
		}
		IsoTileRecord const * record = Flat_Tile_Record(src);
		if (record == nullptr) {
			continue;
		}
		int const slot = _CellLightOn ? _CellLightSlot : Get_Drawer_Slot(src->Drawer);
		TileCacheEntry entry;
		if (slot < 0 || !Ensure_Tile_In_Atlas(false, record, entry)) {
			continue;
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
		int const top_h = ((kind == BACKFILL_SUNK || kind == BACKFILL_TUNNEL_RIM) && target_h >= int(own.Height) && target_h >= 0) ? target_h : int(src->Height);
		int const end_h = (kind == BACKFILL_SUNK) ? (int(own.Height) + 1) : top_h;
		for (int h = top_h; h >= end_h; h -= 2) {
			float const y = float(pixel.Y - LEVEL_PIXEL_H_1 * h);
			TerrainInstance inst = {
				float(pixel.X), y, float(TILE_W), float(TILE_H),
				float(entry.X), float(entry.Y),
				float((slot % LUT_SLOTS_PER_ROW) * LUT_SLOT_W), float((slot / LUT_SLOTS_PER_ROW) * LUT_ROWS_PER_SLOT),
				0.0f, float(GpuTerrain_Compute_Shade(_CellLightGpu ? Cell_Gpu_Lighting(*src) : src->TileBrightness)),
				TERRAIN_FLAG_LIFT * float(std::clamp(h, 0, 30)) + TERRAIN_FLAG_OWNER_INSIDE,
				surface
			};
			if (_BackfillInstances.empty() && _Stats.FirstBackfillX < 0) {
				_Stats.FirstBackfillX = cell.X;
				_Stats.FirstBackfillY = cell.Y;
			}
			_BackfillInstances.push_back(inst);
		}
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

static void Append_Water_Runs(void)
{
	if (_TerrainWaterInstances.empty()) {
		return;
	}
	uint32_t const start = uint32_t(_TerrainInstances.size());
	uint32_t const count = uint32_t(_TerrainWaterInstances.size());
	_TerrainInstances.insert(_TerrainInstances.end(), _TerrainWaterInstances.begin(), _TerrainWaterInstances.end());
	_TerrainWaterInstances.clear();
	TerrainRun run;
	run.UseZ = true;
	run.Water = true;
	run.Start = start;
	run.Count = count;
	_TerrainRuns.push_back(run);
}

static void Clear_Frame_Lists(void)
{
	_BackfillInstances.clear();
	_TerrainInstances.clear();
	_TerrainWaterInstances.clear();
	_TerrainRuns.clear();
	_LightInstances.clear();
	_LightCellCount = 0;
	_VisibleWaterTiles = false;
	_HasBridgesInView = false;
	_HasWaterHolesInView = false;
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

/// The shade the GPU ground gives a cell (0 .. 254, 127 daylight), from the cell light set up for the last frame.
/// Render-only: the light pass's alpha-image lights read it at their lamp (tactical.cpp).
int GpuTerrain_Cell_Shade(CellClass const & cell)
{
	return GpuTerrain_Compute_Shade(_CellLightGpu ? Cell_Gpu_Lighting(cell) : cell.TileBrightness);
}


bool GpuTerrain_Cell_Is_Crystal_Cliff(CellClass const & cell)
{
	// By the cell's own tile index (the tile CellClass::Fetch_Icon names), so the tile type is only read the first time.
	int const type = (cell.ITType == ISOTILE_NONE) ? int(TILE_CLEAR) : int(cell.ITType);
	return _CrystalCliffTiles.Get(type, [type] {
		return type >= 0 && type < IsometricTileTypes.Count() && Is_Crystal_Cliff_Tile(IsometricTileTypes[type]);
	});
}


void GpuTerrain_Crystal_Cliffs_Prepare(void)
{
	if (_CrystalCliffsPrepared) {
		return;
	}
	bool any = false;
	for (int type = 0; type < IsometricTileTypes.Count(); ++type) {
		if (_CrystalCliffTiles.Get(type, [type] { return Is_Crystal_Cliff_Tile(IsometricTileTypes[type]); })) {
			any = true;
		}
	}
	_CrystalCliffsAny = any;
	_CrystalCliffsPrepared = true;
}


bool GpuTerrain_Has_Crystal_Cliffs(void)
{
	if (!_CrystalCliffsPrepared) {
		GpuTerrain_Crystal_Cliffs_Prepare();
	}
	return _CrystalCliffsAny;
}


int GpuTerrain_Cell_Green_Goo_Weight(CellClass const & cell)
{
	if (!_GreenGooPrepared || !_GreenGooAny || cell.ITType == ISOTILE_NONE) {
		return 0;
	}
	int const type = int(cell.ITType);
	if (type < 0 || size_t(type) >= _GreenGooSubOffset.size()) {
		return 0;
	}
	int const offset = _GreenGooSubOffset[size_t(type)];
	if (offset < 0) {
		return 0;
	}
	int const sub = int(cell.SubTile);
	int const count = _GreenGooSubCount[size_t(type)];
	if (sub < 0 || sub >= count) {
		return 0;
	}
	size_t const idx = size_t(offset) + size_t(sub);
	return (idx < _GreenGooSubWeights.size()) ? int(_GreenGooSubWeights[idx]) : 0;
}


void GpuTerrain_Green_Goo_Prepare(void)
{
	bool const snow = (Scen != nullptr && Scen->Theater == THEATER_SNOW);
	if (_GreenGooPrepared && _GreenGooSnow == snow) {
		return;
	}
	_GreenGooSubOffset.clear();
	_GreenGooSubCount.clear();
	_GreenGooSubWeights.clear();
	_GreenGooSnow = snow;
	_GreenGooAny = false;
	int const count = IsometricTileTypes.Count();
	_GreenGooSubOffset.assign(size_t(count), -1);
	_GreenGooSubCount.assign(size_t(count), 0);
	if (!snow) {
		for (int type = 0; type < count; ++type) {
			IsometricTileTypeClass const * tile = IsometricTileTypes[type];
			if (tile == nullptr || tile->ObjectTypeClass::Get_Image_Data() == nullptr) {
				continue;
			}
			int const sb = tile->TileSetBaseID;
			bool const is_crys_solid = IsometricTileTypeClass::CrystalTile != ISOTILE_INVALID && sb == int(IsometricTileTypeClass::CrystalTile);
			bool const is_crys_lat = IsometricTileTypeClass::ClearToCrystalLat != ISOTILE_INVALID && sb == int(IsometricTileTypeClass::ClearToCrystalLat);
			bool const is_swamp_solid = IsometricTileTypeClass::SwampTile != ISOTILE_INVALID && sb == int(IsometricTileTypeClass::SwampTile);
			bool const is_swamp_lat = IsometricTileTypeClass::WaterToSwampLat != ISOTILE_INVALID && sb == int(IsometricTileTypeClass::WaterToSwampLat);
			bool const is_crys = is_crys_solid || is_crys_lat;
			bool const is_swamp = is_swamp_solid || is_swamp_lat;
			if (!is_crys && !is_swamp) {
				continue;
			}
			bool const is_lat = is_crys_lat || is_swamp_lat;
			int const sub_count = std::max(1, int(tile->Width) * int(tile->Height));
			int const base_offset = static_cast<int>(_GreenGooSubWeights.size());
			bool tile_has_goo = false;
			for (int s = 0; s < sub_count; ++s) {
				LandType const land = tile->Land_Type(s);
				GpuGroundClassId const cls = GpuTerrain_Classify_Green_Goo_Ground(is_crys, is_swamp, land, false);
				int const wt = GpuTerrain_Green_Goo_Weight_For_Class(cls, is_lat);
				_GreenGooSubWeights.push_back(static_cast<uint8_t>(wt));
				if (wt > 0) {
					tile_has_goo = true;
				}
			}
			if (tile_has_goo) {
				_GreenGooSubOffset[size_t(type)] = base_offset;
				_GreenGooSubCount[size_t(type)] = sub_count;
				_GreenGooAny = true;
			} else {
				_GreenGooSubWeights.resize(size_t(base_offset));
			}
		}
	}
	_GreenGooPrepared = true;
}


bool GpuTerrain_Has_Green_Goo(void)
{
	bool const snow = (Scen != nullptr && Scen->Theater == THEATER_SNOW);
	if (!_GreenGooPrepared || _GreenGooSnow != snow) {
		GpuTerrain_Green_Goo_Prepare();
	}
	return _GreenGooAny;
}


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
#if OPENTS_GPU_TERRAIN_LAND_SHADER
	_TerrainLandProgram = Create_Terrain_Program_With_Fragment(
		fs_gputerrain_land_dxbc, sizeof(fs_gputerrain_land_dxbc), "fs_gputerrain_land_dxbc",
		fs_gputerrain_land_dxil, sizeof(fs_gputerrain_land_dxil), "fs_gputerrain_land_dxil",
		fs_gputerrain_land_spv, sizeof(fs_gputerrain_land_spv), "fs_gputerrain_land_spv");
#endif
#if OPENTS_GPU_TERRAIN_SNOW_SHADER
	_TerrainSnowProgram = Create_Terrain_Program_With_Fragment(
		fs_gputerrain_snow_dxbc, sizeof(fs_gputerrain_snow_dxbc), "fs_gputerrain_snow_dxbc",
		fs_gputerrain_snow_dxil, sizeof(fs_gputerrain_snow_dxil), "fs_gputerrain_snow_dxil",
		fs_gputerrain_snow_spv, sizeof(fs_gputerrain_snow_spv), "fs_gputerrain_snow_spv");
#endif
#if OPENTS_GPU_TERRAIN_SNOW_LAND_SHADER
	_TerrainSnowLandProgram = Create_Terrain_Program_With_Fragment(
		fs_gputerrain_snow_land_dxbc, sizeof(fs_gputerrain_snow_land_dxbc), "fs_gputerrain_snow_land_dxbc",
		fs_gputerrain_snow_land_dxil, sizeof(fs_gputerrain_snow_land_dxil), "fs_gputerrain_snow_land_dxil",
		fs_gputerrain_snow_land_spv, sizeof(fs_gputerrain_snow_land_spv), "fs_gputerrain_snow_land_spv");
#endif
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
	_WaterDepthParams = bgfx::createUniform("u_wdepth", bgfx::UniformType::Vec4, 2);
	_WaterSkyParams = bgfx::createUniform("u_waterSky", bgfx::UniformType::Vec4, 8);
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
	_GrassParams = bgfx::createUniform("u_grass", bgfx::UniformType::Vec4, 7);
	_GroundFilmParams = bgfx::createUniform("u_groundFilm", bgfx::UniformType::Vec4, 2);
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
	_SunShadowParams = bgfx::createUniform("u_sunShadow", bgfx::UniformType::Vec4, 4);
	_SunPageParams = bgfx::createUniform("u_sunPage", bgfx::UniformType::Vec4);
	_LatFieldSampler = bgfx::createUniform("s_latField", bgfx::UniformType::Sampler);
	_LatParams = bgfx::createUniform("u_latBlend", bgfx::UniformType::Vec4, 6);
	_LatFringeParams = bgfx::createUniform("u_latFringe", bgfx::UniformType::Vec4, 10);
	_LatMaskSampler = bgfx::createUniform("s_latMask", bgfx::UniformType::Sampler);
	_LatNoiseSampler = bgfx::createUniform("s_latNoise", bgfx::UniformType::Sampler);
	_LatWideSampler = bgfx::createUniform("s_latWide", bgfx::UniformType::Sampler);
	_LatPlainParams = bgfx::createUniform("u_latPlain", bgfx::UniformType::Vec4, 30);
	_LatToneParams = bgfx::createUniform("u_latTone", bgfx::UniformType::Vec4, 8);
	_MatGroundParams = bgfx::createUniform("u_matGround", bgfx::UniformType::Vec4, 2);
	_RampParams = bgfx::createUniform("u_ramp", bgfx::UniformType::Vec4, 21);

	// Water effects over the shown world (optional: without the program there are none).
	_WaterFxProgram = Create_WaterFx_Program(WATERFX_FULL);
	_WaterFxMistProgram = Create_WaterFx_Program(WATERFX_MIST);
	_WaterFxBasicProgram = Create_WaterFx_Program(WATERFX_BASIC);
	_WaterFxRockProgram = Create_WaterFx_Program(WATERFX_ROCK);
	if (bgfx::isValid(_WaterFxProgram)) {
		_WaterFxLayout.begin()
			.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
			.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
			.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
			.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float)
			.end();
		char const * const samplers[8] = { "s_wfDepth", "s_wfColor", "s_wfLight", "s_wfField", "s_wfOcc", "s_wfMirror", "s_wfGround", "s_wfGeom" };
		for (int i = 0; i < 8; ++i) {
			_WfSamplers[i] = bgfx::createUniform(samplers[i], bgfx::UniformType::Sampler);
		}
		char const * const refl[6] = { "u_wfRefl", "u_wfRefl2", "u_wfRefl3", "u_wfRefl4", "u_wfRefl5", "u_wfRefl6" };
		for (int i = 0; i < 6; ++i) {
			_WfRefl[i] = bgfx::createUniform(refl[i], bgfx::UniformType::Vec4);
		}
		_WfWave = bgfx::createUniform("u_wfWave", bgfx::UniformType::Vec4, 4);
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
	GpuGrass_Init();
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
	release_program(_TerrainLandProgram);
	release_program(_TerrainSnowProgram);
	release_program(_TerrainSnowLandProgram);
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
	release_uniform(_WaterDepthParams);
	release_uniform(_WaterSkyParams);
	release_uniform(_WaterFieldSampler);
	release_texture(_WaterFieldTex);
	release_uniform(_WaterFlowSampler);
	release_uniform(_WaterFlowParams);
	release_uniform(_SeaParams);
	release_texture(_WaterFlowTex);
	release_program(_WaterFxProgram);
	release_program(_WaterFxMistProgram);
	release_program(_WaterFxBasicProgram);
	release_program(_WaterFxRockProgram);
	for (bgfx::UniformHandle & u : _WfSamplers) {
		release_uniform(u);
	}
	for (bgfx::UniformHandle & u : _WfRefl) {
		release_uniform(u);
	}
	release_uniform(_WfWave);
	for (bgfx::UniformHandle & u : _WfParams) {
		release_uniform(u);
	}
	_WaterField.clear();
	_WaterRock.clear();
	_WaterRockAny = false;
	_ActiveSmudgeCells = 0;
	_WaterFlow.clear();
	_WaterFieldBuild = true;
	release_uniform(_PaveParams);
	release_uniform(_LightParams);
	release_uniform(_GroundParams);
	release_uniform(_GroundClassA);
	release_uniform(_GroundClassB);
	release_uniform(_IceParams);
	release_uniform(_GrassParams);
	release_uniform(_GroundFilmParams);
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
	release_uniform(_SunPageParams);
	release_texture(_SunFineTex);		// The CPU maps stay: they follow the light pass's ground heights, which outlive this.
	_SunFineTexSide = 0;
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
	release_texture(_ContactTex);
	release_texture(_GroundRefTex);
	_Contact = ContactField::Field();
	_ContactPend[0] = 0;
	_ContactPend[2] = 0;
	_ContactReady = false;
	_TibBits.clear();
	_TibField.clear();
	_VarField.clear();
	_VarRowSig.clear();
	_TibRowSig.clear();
	_TibFull = true;
	_TibDirty = true;
	_TibUpload = false;
	_GroundOn = false;
	_FilmDew = _FilmDust = 0.0f;
	_GeomRelief = false;

	_TileCache[0].clear();
	_TileCache[1].clear();
	_LightCache.clear();
	Reset_Drawer_Slots();
	_BandRemapLevels = 0;

	_TerrainInstances.clear();
	_TerrainWaterInstances.clear();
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
	GpuGrass_Shutdown();
	_Available = false;
}

void GpuTerrain_Set_Debug_View(int mode)
{
	_LatDebug = std::clamp(mode, 0, 10);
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
	_CrystalCliffTiles.Clear();
	_CrystalCliffsPrepared = false;
	_CrystalCliffsAny = false;
	_GreenGooPrepared = false;
	_GreenGooAny = false;
	_GreenGooSnow = false;
	_GreenGooSubOffset.clear();
	_GreenGooSubCount.clear();
	_GreenGooSubWeights.clear();
	_TileKinds.clear();
	std::fill(_LatSlopeRowSum.begin(), _LatSlopeRowSum.end(), uint16_t(0));
	_WorldStatsPending = true;	// Each scenario gets its own stats line.
	_WaterFieldBuild = true;	// A new theatre is a new map: the water field is rebuilt.
	_TibFull = true;			// ... and so is the Tiberium field.
	_WaterRockTile.clear();		// The water piece caches describe the old theatre's tiles.
	_WaterPaintTile.clear();
	_WaterTileBits.clear();
	_WaterSlopeFound = -1;
	GpuSprite_Invalidate();
}

void GpuTerrain_On_Tile_Loaded(int tile_index)
{
	// Demand-loading a previously unloaded tile (ImageData was NULL) cannot stale existing
	// _TileCache entries or alter map cells, water, or Tiberium. Only clear caches that could
	// have skipped an unloaded tile or recorded an empty row before its image became resident.
	// Clear the subtile row in place instead of freeing the backing array so callers holding a
	// TileKind * across re-entrant Get_Image_Data()/Land_Type() demand-loads never dangle.
	_GreenGooPrepared = false;
	if (tile_index >= 0 && size_t(tile_index) < _TileKinds.size() && _TileKinds[size_t(tile_index)] != nullptr) {
		std::fill_n(_TileKinds[size_t(tile_index)].get(), size_t(TILE_KIND_SUBTILES), TileKind{});
	}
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
	if (_TerrainInstances.capacity() != 0 || _TerrainWaterInstances.capacity() != 0 || _LightInstances.capacity() != 0 || _TerrainRuns.capacity() != 0 || _UploadScratch.capacity() != 0) {
		std::vector<TerrainInstance>().swap(_TerrainInstances);
		std::vector<TerrainInstance>().swap(_TerrainWaterInstances);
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


uint16_t GpuTerrain_World_Depth_Index(void)
{
	return _RtWorldDepth.idx;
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


float GpuTerrain_Water_Depth_At(int lepton_x, int lepton_y)
{
	size_t const count = size_t(WD_FN) * size_t(WD_FN);
	if (!_WaterOn || !Options.WaterDepth || _DepthFine.size() != count || _DepthWater.size() != count) {
		return -1.0f;
	}
	float const cx = float(lepton_x) / float(CELL_LEPTON_W);
	float const cy = float(lepton_y) / float(CELL_LEPTON_H);
	int const tx = std::clamp(int(std::floor(cx * float(WaterDepthField::SUB))), 0, WD_FN - 1);
	int const ty = std::clamp(int(std::floor(cy * float(WaterDepthField::SUB))), 0, WD_FN - 1);
	if (_DepthWater[size_t(tx) + size_t(ty) * size_t(WD_FN)] == 0) {
		return 0.0f;
	}
	return WaterDepthField::Sample(_DepthFine.data(), FIELD_N, cx, cy);
}


/*
 * [Debug] WaterDepthAB=<frames> (a hidden cost probe, 0 off): turns the water depth on and off every that many game frames,
 * so a profiled run times both halves under the same GPU load (FRAMEPROF.TXT rows split by frame). Render-only.
 */
static void Water_Depth_Bench_Flip(void)
{
	static int every = -1;
	if (every < 0) {
		every = std::clamp(ConfigINI.Get_Int("Debug", "WaterDepthAB", 0), 0, 100000);
	}
	if (every > 0) {
		Options.WaterDepth = ((Frame / every) & 1) == 0;
	}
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


bool GpuTerrain_Mirrors_Near(int x0, int y0, int x1, int y1)
{
	if (!_ReflectOn) {
		return false;
	}
	// The blocks of this frame's reflecting cells (water, shore water, wet pavement, ice), and of the pools and craters
	// while puddles reflect: a unit far from all of them gets no copy, so the copies' pass runs only when one can show.
	// The blocks are those of the last prepared frame (the objects are drawn first): shift into that frame's view and
	// fall back conservatively when TacticalRect resized (zoom transitions) or the query lies outside the prepared view.
	int const new_w = (TacticalMap != nullptr) ? TacticalRect.Width : _CurrentView.TactW;
	int const new_h = (TacticalMap != nullptr) ? TacticalRect.Height : _CurrentView.TactH;
	int const dx = (TacticalMap != nullptr) ? (TacticalMap->TacPixelX - _CurrentView.TacPixelX) : 0;
	int const dy = (TacticalMap != nullptr) ? (TacticalMap->TacPixelY - _CurrentView.TacPixelY) : 0;
	bool const check_puddles = _WaterView.PaveWet >= GpuWaterLook::PUDDLE_MIN_WET && _PuddleCellsInView > 0;
	return GpuTerrain_Mirror_Near_In_Blocks(
		_ReflectBlocks,
		check_puddles,
		_PuddleBlocks,
		_CurrentView.TactW,
		_CurrentView.TactH,
		new_w,
		new_h,
		dx,
		dy,
		x0,
		y0,
		x1,
		y1);
}


/*
 * The waterfall mist's puffs in view this frame (fallmist.h), on the game clock. The sources are sorted by their diagonal
 * (x + y), whose screen row is the diagonal times half a tile: only the range of diagonals that can reach the view is
 * walked, so the work follows the falls in view, not the falls on the map. Each puff: its centre, radii and quad in
 * tactical-view pixels, and the ground row and pool height the shader's soft depth test needs.
 */
static void Water_Mist_Puffs(GpuTerrainView const & view)
{
	if (_MistSources.empty()) {
		return;
	}
	float const half_w = float(ISO_TILE_PIXEL_W / 2);
	float const half_h = float(ISO_TILE_PIXEL_H / 2);
	float const wisp_reach = Atmosphere::Wisp_Reach(FallMist::IRREGULARITY);
	float const margin = FallMist::Reach() * (half_w + half_h) + FallMist::SIZE * 1.2f * (1.0f + FallMist::GROW) * wisp_reach + 8.0f;
	// The wind is a ground direction in screen axes; the puffs take it in cell axes.
	float wind_x = 0.0f;
	float wind_y = 0.0f;
	FallMist::Wind_To_Cells(view.WindX, view.WindY, wind_x, wind_y);
	float const gust = std::clamp(view.Wind, 0.0f, 1.0f);
	double const seconds = RenderInterp::Game_Seconds();
	int const pool_n = FIELD_N;
	auto pool = [&](int cx, int cy) {
		if (cx < 0 || cy < 0 || cx >= pool_n || cy >= pool_n || _MistPool.size() != size_t(pool_n) * size_t(pool_n)) {
			return 0.0f;
		}
		return float(_MistPool[size_t(cx) + size_t(cy) * size_t(pool_n)]) * (1.0f / 255.0f);
	};
	// A source's row in the view is its diagonal x half_h - TacPixelY (a cell centre adds half_h), lifted by its pool.
	float const lift_max = float(LEVEL_PIXEL_H_1 * _MistHeightMax);
	int const d_lo = int(std::floor((float(view.TacPixelY) - margin) / half_h)) - 2;
	int const d_hi = int(std::ceil((float(view.TacPixelY + view.TactH) + margin + lift_max) / half_h)) + 2;
	size_t const first = size_t(std::lower_bound(_MistDiagonals.begin(), _MistDiagonals.end(), d_lo) - _MistDiagonals.begin());
	for (size_t i = first; i < _MistSources.size() && _MistSources[i].Diagonal <= d_hi; ++i) {
		FallMist::Source const & src = _MistSources[i].S;
		Coord const c(int(src.X * float(CELL_LEPTON)), int(src.Y * float(CELL_LEPTON)), 0);
		Point2D const p = TacticalMap->Coord_To_Pixel_Absolute(c) - Point2D(view.TacPixelX, view.TacPixelY);
		float const lift = float(LEVEL_PIXEL_H_1 * _MistSources[i].Height);
		float const x0 = float(p.X);
		float const row0 = float(p.Y);
		if (x0 < -margin || x0 > float(view.TactW) + margin || row0 - lift < -margin || row0 - lift > float(view.TactH) + margin) {
			continue;
		}
		for (int k = 0; k < FallMist::PUFFS; ++k) {
			FallMist::Puff f = FallMist::Puff_At(src, k, seconds, wind_x, wind_y, gust);
			if (f.Alpha <= 0.004f) {
				continue;
			}
			// Thick over the pool, thin over the rock and the banks beside it.
			f.Alpha *= FallMist::Over_Pool(f.X, f.Y, pool);
			float const dx = f.X - src.X;
			float const dy = f.Y - src.Y;
			MistPuffQuad q;
			q.X = x0 + (dx - dy) * half_w;
			q.Row = row0 + (dx + dy) * half_h;
			q.Lift = lift;
			q.Y = q.Row - lift - f.Rise;
			q.Rx = f.Radius;
			q.Ry = f.Radius * FallMist::FLAT;
			q.Alpha = f.Alpha;
			q.Seed = f.Seed;
			_MistPuffs.push_back(q);
		}
	}
}


/// <summary>
/// Water effects over the shown world (docs/gpu_water_stealth.md sections 3.6 to 3.8): stage 0
/// (before the light pass) the crater puddles, stage 1 (after it) the mist and the mist at the
/// foot of waterfalls. Everything read was captured when the frame was prepared; nothing reads game data.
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
		float K1 = 0.0f;
		float K2 = 0.0f;
		float K3 = 0.0f;
		float A = 1.0f;
		float Cr = 1.0f;	// Colour red and green: kind 2 takes the puff's radii (px) there.
		float Cg = 1.0f;
	};
	// Kept between frames (the reflection runs can be many); 16-bit indices, so at most 16384 quads.
	static std::vector<FxQuad> quads;
	static std::vector<FxQuad> rock_quads;
	quads.clear();
	rock_quads.clear();
	uint16_t occ_idx = bgfx::kInvalidHandle;
	bool const occ = GpuLight_Get_Occluder_Texture(&occ_idx);
	bool reflect_puddles = false;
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
				quads.push_back({ x0, y0, x1, y1, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f });
				reflect_puddles = _ReflectOn;
			}
		}
		// Reflections, over the puddles: only the screen blocks that hold a reflecting surface (water, shore water, wet
		// pavement, ice) or a pool, one quad per run of them along a row, so the pass costs what is in view to mirror.
		if (occ && _ReflectOn && (_ReflectCellsInView > 0 || reflect_puddles)) {
			if (reflect_puddles) {
				_ReflectBlocks.Merge(_PuddleBlocks);
			}
			_ReflectBlocks.Runs(_ReflectRuns, 4096);
			for (ScreenBlocks::Run const & run : _ReflectRuns) {
				float const x0 = std::clamp(float(run.X0), 0.0f, tw);
				float const y0 = std::clamp(float(run.Y0), 0.0f, th);
				float const x1 = std::clamp(float(run.X1), 0.0f, tw);
				float const y1 = std::clamp(float(run.Y1), 0.0f, th);
				if (x1 > x0 && y1 > y0) {
					// Kind 7: the same pass as the bench view of what each pixel took ([Benchmark] ReflectDebug=3).
					quads.push_back({ x0, y0, x1, y1, (Viewdiag_Reflect_Debug() == 3) ? 7.0f : 3.0f, 0.0f, 0.0f, 0.0f, 0.0f });
				}
			}
		}
		// Rocks painted in water tiles: mirrored about where they meet the water, over the blocks round them only.
		if (occ && _ReflectOn && _RockCellsInView > 0) {
			_RockBlocks.Runs(_RockRuns, 4096);
			bool const split_rock = Viewdiag_Reflect_Debug() == 0 && bgfx::isValid(_WaterFxRockProgram);
			std::vector<FxQuad> & dst = split_rock ? rock_quads : quads;
			for (ScreenBlocks::Run const & run : _RockRuns) {
				float const x0 = std::clamp(float(run.X0), 0.0f, tw);
				float const y0 = std::clamp(float(run.Y0), 0.0f, th);
				float const x1 = std::clamp(float(run.X1), 0.0f, tw);
				float const y1 = std::clamp(float(run.Y1), 0.0f, th);
				if (x1 > x0 && y1 > y0) {
					dst.push_back({ x0, y0, x1, y1, 5.0f, 0.0f, 0.0f, 0.0f, 0.0f });
				}
			}
		}
		if (Viewdiag_Reflect_Debug() == 1 || Viewdiag_Reflect_Debug() == 2) {
			quads.push_back({ 0.0f, 0.0f, tw, th, (Viewdiag_Reflect_Debug() == 2) ? 6.0f : 4.0f, 0.0f, 0.0f, 0.0f, 0.0f });
		}
	} else {
		if (_MistLevel > 0.004f) {
			quads.push_back({ 0.0f, 0.0f, tw, th, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f });
		}
		// Waterfall mist: one quad per puff, as large as its ragged outline reaches (fs_waterfx.sc kind 2).
		float const reach = Atmosphere::Wisp_Reach(FallMist::IRREGULARITY);
		for (MistPuffQuad const & m : _MistPuffs) {
			float const ex = m.Rx * reach + 1.5f;
			float const ey = m.Ry * reach + 1.5f;
			float const ux = ex / m.Rx;
			float const uy = ey / m.Ry;
			quads.push_back({ m.X - ex, m.Y - ey, m.X + ex, m.Y + ey, 2.0f, -ux, -uy, ux, uy, m.Seed, m.Row, m.Lift, m.Alpha, m.Rx, m.Ry });
		}
	}
	if (quads.empty() && rock_quads.empty()) {
		return;
	}

	float const ox = float(origin_x);
	float const oy = float(origin_y);
	float const pud_wet = (stage == 0) ? wet : 0.0f;
	float const fall = 1.0f + GpuWaterLook::FALL_RAIN_BOOST * wet;
	float shown_x = 0.0f, shown_y = 0.0f, shown_w = 0.0f, shown_h = 0.0f;
	Camera_Zoom_Shown(shown_x, shown_y, shown_w, shown_h);
	GpuReflectTopFade const top_fade = GpuWater_Reflect_Top_Fade(shown_y, TacticalRect.Y, Camera_Zoom(), GpuWaterLook::REFLECT_FADE_TOP);
	float const p[9][4] = {
		{ ox, oy, tw, th },
		{ float(_WaterTacX), float(_WaterTacY), v.DepthBias, (v.ZPixPerLepton > 0.0f) ? v.ZPixPerLepton : 1.0f },
		{ _WaterClock, v.WindX, v.WindY, rain },
		{ pud_wet, GpuWaterLook::PUDDLE_SIZE + GpuWaterLook::PUDDLE_SHRINK * (1.0f - pud_wet), GpuWaterLook::PUDDLE_EDGE, GpuWaterLook::PUDDLE_DARKEN },
		{ GpuWaterLook::PUDDLE_SHEEN, GpuWaterLook::SCORCH_DARKEN, GpuWaterLook::RING, GpuWaterLook::REFLECT_FADE },
		{ GpuWaterLook::RING_CELL, GpuWaterLook::RING_RADIUS, GpuWaterLook::RING_RATE, GpuWaterLook::RING_DENSITY },
		{ _MistLevel * GpuWaterLook::MIST, GpuWaterLook::MIST_CAP, GpuWaterLook::MIST_SCALE, GpuWaterLook::MIST_SPEED },
		{ std::clamp(v.Night, 0.0f, 1.0f), fall, FallMist::IRREGULARITY, FallMist::BILLOW },
		{ 1.0f / (256.0f * float(GPU_LIGHT_OCC_W)), top_fade.FadePx, 65535.0f / GPU_LIGHT_OCC_SCALE, occ ? 1.0f : 0.0f }
	};
	// Reflections: the calm surface and the rain's rings as the terrain pass draws them, and what each surface mirrors.
	float const look = Dev_Look(DEVLOOK_WATER);
	bool const snow = v.SnowTheatre;
	bool const ice_field = snow && _GroundOn && bgfx::isValid(_TibFieldTex);
	float const chop = 1.0f + GpuWaterLook::WIND_CHOP * std::clamp(v.Wind, 0.0f, 1.0f);
	// Without the G-buffer the terrain cannot be told from a sprite, so nothing is mirrored from the picture (tolerance below zero).
	uint16_t geom_idx = bgfx::kInvalidHandle;
	bool const geom = GpuTerrain_Get_World_Geom(&geom_idx);
	uint16_t mirror_idx = bgfx::kInvalidHandle;
	bool const mirror = _ReflectOn && GpuSprite_Get_Mirror_Texture(&mirror_idx);
	float const refl[6][4] = {
		{ _ReflectOn ? GpuWaterLook::REFLECT_WATER * look : 0.0f, GpuWaterLook::REFLECT_REACH, GpuWaterLook::REFLECT_WOBBLE, geom ? GpuWaterLook::REFLECT_TOLERANCE : -1.0f },
		{ (_ReflectOn && wet >= GpuWaterLook::PUDDLE_MIN_WET) ? GpuWaterLook::REFLECT_PUDDLE * wet * look : 0.0f,
			_ReflectOn ? GpuWaterLook::REFLECT_PAVE * _PaveWet * look : 0.0f, (_ReflectOn && ice_field) ? GpuWaterLook::REFLECT_ICE * look : 0.0f,
			GpuWaterLook::REFLECT_SHORT },
		{ GpuSurfaceLook::PAVE_PUDDLE_SCALE, GpuWaterLook::REFLECT_PAVE_FILM, GpuWaterLook::REFLECT_ICE_CRACKED, GpuWaterLook::REFLECT_ICE_BLUR },
		{ mirror ? 1.0f : 0.0f, ice_field ? 1.0f : 0.0f, float(GpuLightLook::VOX_MARK) / 255.0f, GpuWaterLook::REFLECT_SEA_DULL * std::clamp(_Sea.Level, 0.0f, 1.0f) },
		{ GpuWaterLook::REFLECT_CHURN_FROM, GpuWaterLook::REFLECT_CHURN_TO, GpuWaterLook::REFLECT_CHURN_BREAK, GpuWaterLook::REFLECT_CHURN_SCALE },
		{ GpuWaterLook::REFLECT_TOP_SOFT, top_fade.ShownTopPx, 0.0f, 0.0f }
	};
	float const wave[4][4] = {
		{ GpuWaterLook::WAVE_A_SCALE, GpuWaterLook::WAVE_A_STRETCH, GpuWaterLook::WAVE_A_SPEED, GpuWaterLook::WAVE_A_HEIGHT * chop },
		{ GpuWaterLook::WAVE_B_SCALE, GpuWaterLook::WAVE_B_ANGLE, GpuWaterLook::WAVE_B_SPEED, GpuWaterLook::WAVE_B_HEIGHT * chop },
		{ rain, GpuWaterLook::RAIN_ROUGH, GpuWaterLook::RING, GpuWaterLook::RING_DENSITY },
		{ GpuWaterLook::RING_CELL, GpuWaterLook::RING_RADIUS, GpuWaterLook::RING_RATE, _Sea.Offset }
	};
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint32_t const linear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::TextureHandle const depth_tex = { depth_idx };
	bgfx::TextureHandle const color_tex = { color_idx };
	bgfx::TextureHandle const field_tex = { field_idx };
	bgfx::TextureHandle const occ_tex = { occ ? occ_idx : field_idx };
	bgfx::TextureHandle const ground_tex = ice_field ? _TibFieldTex : field_tex;
	bgfx::TextureHandle const geom_tex = { geom ? geom_idx : color_idx };
	bgfx::TextureHandle const mirror_tex = { mirror ? mirror_idx : color_idx };
	// dst' = src.rgb + dst x src.a: darkening and added light in one premultiplied blend.
	uint64_t const state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_SRC_ALPHA);
	static size_t lost_most = 0;

	auto submit_batch = [&](std::vector<FxQuad> const & batch, bgfx::ProgramHandle wf_prog) {
		if (batch.empty() || !bgfx::isValid(wf_prog)) {
			return;
		}
		// What does not fit the 16-bit indices is dropped (the mist puffs come last). That needs thousands of waterfall cells in
		// view; should it ever happen, the log says so whenever a frame drops more than any frame before it.
		if (batch.size() > size_t(16384) && batch.size() - size_t(16384) > lost_most) {
			lost_most = batch.size() - size_t(16384);
			DebugString("[WATERFX] stage %d: %d of %d quads over the 16384 limit dropped\n", stage, int(lost_most), int(batch.size()));
		}
		int const count = int(std::min(batch.size(), size_t(16384)));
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
		for (int i = 0; i < count; ++i) {
			FxQuad const & q = batch[i];
			vtx[i * 4 + 0] = { ox + q.X0, oy + q.Y0, q.U0, q.V0, q.Kind, q.K1, q.K2, q.K3, q.Cr, q.Cg, 1.0f, q.A };
			vtx[i * 4 + 1] = { ox + q.X1, oy + q.Y0, q.U1, q.V0, q.Kind, q.K1, q.K2, q.K3, q.Cr, q.Cg, 1.0f, q.A };
			vtx[i * 4 + 2] = { ox + q.X1, oy + q.Y1, q.U1, q.V1, q.Kind, q.K1, q.K2, q.K3, q.Cr, q.Cg, 1.0f, q.A };
			vtx[i * 4 + 3] = { ox + q.X0, oy + q.Y1, q.U0, q.V1, q.Kind, q.K1, q.K2, q.K3, q.Cr, q.Cg, 1.0f, q.A };
			uint16_t const base = uint16_t(i * 4);
			idx[i * 6 + 0] = uint16_t(base + 0);
			idx[i * 6 + 1] = uint16_t(base + 1);
			idx[i * 6 + 2] = uint16_t(base + 2);
			idx[i * 6 + 3] = uint16_t(base + 0);
			idx[i * 6 + 4] = uint16_t(base + 2);
			idx[i * 6 + 5] = uint16_t(base + 3);
		}
		for (int pi = 0; pi < piece_count; ++pi) {
			GpuPostRect const & pc = pieces[pi];
			int sx = 0, sy = 0, sw = 0, sh = 0;
			if (!Clamp_NonNegative_Scissor(pc.X0, pc.Y0, pc.X1, pc.Y1, sx, sy, sw, sh)) {
				continue;
			}
			bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
			bgfx::setTexture(0, _WfSamplers[0], depth_tex, point);
			bgfx::setTexture(1, _WfSamplers[1], color_tex, point);
			bgfx::setTexture(2, _WfSamplers[2], _RtLight, point);
			bgfx::setTexture(3, _WfSamplers[3], field_tex, linear);
			bgfx::setTexture(4, _WfSamplers[4], occ_tex, linear);
			bgfx::setTexture(5, _WfSamplers[5], mirror_tex, point);
			bgfx::setTexture(6, _WfSamplers[6], ground_tex, linear);
			bgfx::setTexture(7, _WfSamplers[7], geom_tex, point);
			for (int k = 0; k < 6; ++k) {
				bgfx::setUniform(_WfRefl[k], refl[k]);
			}
			bgfx::setUniform(_WfWave, wave, 4);
			for (int k = 0; k < 9; ++k) {
				bgfx::setUniform(_WfParams[k], p[k]);
			}
			bgfx::setVertexBuffer(0, &tvb);
			bgfx::setIndexBuffer(&tib);
			bgfx::setState(state);
			bgfx::submit(view_id, wf_prog);
		}
	};

	bgfx::ProgramHandle const wf_prog = (stage == 1)
		? (bgfx::isValid(_WaterFxMistProgram) ? _WaterFxMistProgram : _WaterFxProgram)
		: ((Viewdiag_Reflect_Debug() == 0 && !_HasBridgesInView && !_HasWaterHolesInView && bgfx::isValid(_WaterFxBasicProgram))
			? _WaterFxBasicProgram : _WaterFxProgram);
	submit_batch(quads, wf_prog);
	submit_batch(rock_quads, _WaterFxRockProgram);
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


bool GpuTerrain_Roof_Fields_On(void)
{
	return _CellLightOn && _ColourMode == 1 && bgfx::isValid(_CellLightTex) && bgfx::isValid(_CellHeightTex)
		&& TileDrawers.Count() > 0 && TileDrawers[0] != nullptr;
}


LightConvertClass * GpuTerrain_Roof_Base_Drawer(void)
{
	return GpuTerrain_Roof_Fields_On() ? TileDrawers[0] : nullptr;
}


/// <summary>
/// Draws the old face of a collapsing cliff and the old or heaving surface of ground that sank or rose (cliffcollapse.h):
/// each cell of it again at its old place, once per slab, shifted by the slab's offset, with the slab number and timeline
/// code in the flags for fs_gputerrain.sc. They come after every tile, with the depth test, so the new ground shows beneath
/// and units keep their place in front and behind.
/// </summary>
static void Emit_Cliff_Ghosts(GpuTerrainView const & view)
{
	static CliffFX::GhostPiece pieces[CliffMath::Look::MAX_GHOST_PIECES * 8];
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
		float const shade = float(GpuTerrain_Compute_Shade(_CellLightGpu ? Cell_Gpu_Lighting(*cellptr) : cellptr->TileBrightness));
		bool const use_z = record->IsHasZData != 0;
		float const ramp_flags = TERRAIN_FLAG_RAMP * float(std::clamp(int(record->RampType), 0, 20));
		float const edge_flags = TERRAIN_FLAG_LIFT * float(std::clamp(gp.Height, 0, 30))
			+ (Map.In_Local_Radar(cell, true) ? TERRAIN_FLAG_OWNER_INSIDE : 0.0f);
		int const fx = std::clamp(int(cell.X), 0, FIELD_N - 1);
		int const fy = std::clamp(int(cell.Y), 0, FIELD_N - 1);
		float const cell_code = 64.0f * float(fx + fy * FIELD_N);
		TileCacheEntry dentry;
		bool const have_diamond = Ensure_Tile_In_Atlas(false, record, dentry);
		TileCacheEntry eentry;
		bool const have_extra = record->IsHasExtraData && Ensure_Tile_In_Atlas(true, record, eentry, nullptr, 0, set->Pixel_Height(), Paved_Road_End_Tile(gp.ITType));
		for (int k = 0; k < CliffMath::Look::SLABS; ++k) {
			float const ghost = CliffMath::Ghost_Flag(k, gp.Q[k]);
			float const slab_depth = std::max(0.0f, float(GpuTerrain_Compute_Base_Depth(drawpoint.Y + gp.Dy[k], set->Pixel_Height(), gp.Height)) - CliffMath::Look::DEPTH_BIAS);
			if (have_diamond) {
				TerrainInstance inst = {
					float(drawpoint.X + gp.Dx[k]), float(drawpoint.Y + gp.Dy[k]), float(TILE_W), float(TILE_H),
					float(dentry.X), float(dentry.Y), lut_x, lut_y,
					slab_depth, shade, (use_z ? TERRAIN_FLAG_USE_Z : 0.0f) + ramp_flags + edge_flags + ghost, cell_code
				};
				Emit_Terrain(inst, use_z);
			}
			if (have_extra) {
				int const ex = record->ExtraX - record->X + drawpoint.X + gp.Dx[k];
				int const ey = record->ExtraY - record->Y + drawpoint.Y + gp.Dy[k];
				TerrainInstance inst = {
					float(ex), float(ey), float(eentry.Width), float(eentry.Height),
					float(eentry.X), float(eentry.Y), lut_x, lut_y,
					slab_depth, shade, (use_z ? TERRAIN_FLAG_USE_Z : 0.0f) + TERRAIN_FLAG_EXTRA + edge_flags + ghost, cell_code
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


bool GpuTerrain_Sun_Shadow_Casts(void)
{
	return _SunShadowState.On && _ColourMode == 1 && GpuSprite_Skip_Cpu;
}


// The most changed cells the sun shadow's maps take in one frame (sunshadow.h Ground::Work): a reveal of the whole map is spread over the frames after it instead of costing one frame more than this.
static int const SUN_GROUND_BUDGET = 1024;

static SunShadow::Field Sun_Ground_Field(void)
{
	SunShadow::Field field;
	field.W = GPU_LIGHT_OCC_W;
	field.H = GPU_LIGHT_OCC_H;
	field.Cells = GpuLight_Ground_Occluders();
	return field;
}


// The light pass's ground heights may have changed in cells [x0, x1) x [y0, y1): the sun shadow's maps note it.
static void Sun_Ground_Note(int x0, int y0, int x1, int y1)
{
	SunShadow::Field const field = Sun_Ground_Field();
	if (field.Cells == nullptr) {
		return;
	}
	if (_SunGroundStale) {
		_SunGroundStale = false;
		x0 = 0;
		y0 = 0;
		x1 = GPU_LIGHT_OCC_W;
		y1 = GPU_LIGHT_OCC_H;
	}
	// MapRect is the square of cells that holds the map (MapClass::Set_Map_Dimensions): maps that wide never have to grow during a game.
	int const rebuilds = _SunGround.Rebuilds;
	_SunGround.Note(field, x0, y0, x1, y1, std::max(int(Map.MapRect.X) + int(Map.MapRect.Width), int(Map.MapRect.Y) + int(Map.MapRect.Height)));
	if (_SunGround.Rebuilds != rebuilds) {
		DebugString("[SUNSHADOW] maps built whole: side=%d cells (the map is %d wide), build %d, frame=%d\n", _SunGround.Side, _SunGround.MinSide, _SunGround.Rebuilds, int(Frame));
	}
}


void GpuTerrain_Sun_Ground_Changed(int x0, int y0, int x1, int y1)
{
	if (x0 >= x1 || y0 >= y1) {
		return;
	}
	if (!_SunShadowState.On && !_GeomRelief) {
		// Nothing reads the maps while the shadow and the cliff face normals are off: they catch up when next used.
		_SunGroundStale = true;
		return;
	}
	FrameProf::Scope prof_sun(FrameProf::S_Sun_Maps);
	Sun_Ground_Note(x0, y0, x1, y1);
}


void GpuTerrain_Sun_Deck(int x, int y, int top)
{
	_SunGround.Note_Deck(x, y, SunShadow::Fine_Code(static_cast<float>(std::max(top, 0))));
}


void GpuTerrain_Sun_Decks_Reset(void)
{
	_SunGround.Reset_Decks();
}


bool GpuTerrain_Sun_Fine(SunShadow::Fine & fine)
{
	if (_SunGroundStale) {
		Sun_Ground_Note(0, 0, 0, 0);
	}
	fine = _SunGround.Fine_Map();
	return fine.Side > 0;
}


/*
 * s_sunOcc is one RG16 texture of two pages, side x FINE texels wide: the fine page (rows [0, n)), the guard rows, and the
 * deck page (rows [n + SUN_GUARD_ROWS, 2n + SUN_GUARD_ROWS)). The march reads only the fine page, two bytes a channel as before
 * the decks existed; the guard covers its longest reach past the map's far edge (MARCH_STEPS: 24.6 cells, and the halvings).
 */
static int const SUN_GUARD_ROWS = 28 * SunShadow::FINE;

static int Sun_Tex_Rows(int side)
{
	return 2 * side * SunShadow::FINE + SUN_GUARD_ROWS;
}


// Brings the maps up to the noted changes, a frame's share of them, and the texture up to the maps; false while there are none.
static bool Sun_Fine_Upload(void)
{
	FrameProf::Scope prof_sun(FrameProf::S_Sun_Maps);
	if (_SunGroundStale) {
		Sun_Ground_Note(0, 0, 0, 0);
	}
	if (_SunGround.Behind()) {
		SunShadow::Field const field = Sun_Ground_Field();
		if (field.Cells != nullptr) {
			_SunGround.Work(field, SUN_GROUND_BUDGET);
		}
	}
	int const side = _SunGround.Side;
	if (side <= 0) {
		return false;
	}
	int const n = side * SunShadow::FINE;
	if (!bgfx::isValid(_SunFineTex) || _SunFineTexSide != side) {
		if (bgfx::isValid(_SunFineTex)) {
			bgfx::destroy(_SunFineTex);
			_SunFineTex = BGFX_INVALID_HANDLE;
		}
		_SunFineTex = bgfx::createTexture2D(uint16_t(n), uint16_t(Sun_Tex_Rows(side)), false, 1, bgfx::TextureFormat::RG16, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_SunFineTexSide = side;
		_SunGround.Dirty.assign(1, SunShadow::Rect{ 0, 0, side, side });
	}
	if (!bgfx::isValid(_SunFineTex)) {
		return false;
	}
	/*
	 * One upload for each cluster of changed cells. The fine page: the fine field, and beside it the larger of the cell's
	 * reach and deck reach (so open ground beside neither a cliff nor a span returns after the one fetch). The guard rows
	 * under it repeat its last row, so a march past the map's far edge reads what the texture's clamp gave it before. The
	 * deck page: whether an intact deck covers the cell, and its deck reach.
	 */
	int const deck_row = n + SUN_GUARD_ROWS;
	for (SunShadow::Rect const & r : _SunGround.Dirty) {
		int const x0 = std::clamp(r.X0, 0, side) * SunShadow::FINE;
		int const y0 = std::clamp(r.Y0, 0, side) * SunShadow::FINE;
		int const w = std::clamp(r.X1, 0, side) * SunShadow::FINE - x0;
		int const h = std::clamp(r.Y1, 0, side) * SunShadow::FINE - y0;
		if (w <= 0 || h <= 0) {
			continue;
		}
		bgfx::Memory const * mem = bgfx::alloc(uint32_t(w) * uint32_t(h) * 4u);
		bgfx::Memory const * deck_mem = bgfx::alloc(uint32_t(w) * uint32_t(h) * 4u);
		uint16_t * dst = reinterpret_cast<uint16_t *>(mem->data);
		uint16_t * deck_dst = reinterpret_cast<uint16_t *>(deck_mem->data);
		for (int y = 0; y < h; ++y) {
			uint16_t const * src = _SunGround.Texels.data() + size_t(y0 + y) * size_t(n) + size_t(x0);
			size_t const cell_row = size_t((y0 + y) / SunShadow::FINE) * size_t(side);
			uint16_t const * reach = _SunGround.Reach.data() + cell_row;
			uint16_t const * decks = _SunGround.Decks.data() + cell_row;
			uint16_t const * deck_reach = _SunGround.DeckReach.data() + cell_row;
			uint16_t * row = dst + size_t(y) * size_t(w) * 2;
			uint16_t * deck_out = deck_dst + size_t(y) * size_t(w) * 2;
			for (int x = 0; x < w; ++x) {
				size_t const cx = size_t((x0 + x) / SunShadow::FINE);
				row[size_t(x) * 2] = src[x];
				row[size_t(x) * 2 + 1] = std::max(reach[cx], deck_reach[cx]);
				deck_out[size_t(x) * 2] = (decks[cx] != 0) ? uint16_t(65535) : uint16_t(0);
				deck_out[size_t(x) * 2 + 1] = deck_reach[cx];
			}
		}
		if (y0 + h >= n) {
			bgfx::Memory const * guard = bgfx::alloc(uint32_t(w) * uint32_t(SUN_GUARD_ROWS) * 4u);
			uint16_t * guard_dst = reinterpret_cast<uint16_t *>(guard->data);
			for (int y = 0; y < SUN_GUARD_ROWS; ++y) {
				std::copy(dst + size_t(h - 1) * size_t(w) * 2, dst + size_t(h) * size_t(w) * 2, guard_dst + size_t(y) * size_t(w) * 2);
			}
			bgfx::updateTexture2D(_SunFineTex, 0, 0, uint16_t(x0), uint16_t(n), uint16_t(w), uint16_t(SUN_GUARD_ROWS), guard);
		}
		bgfx::updateTexture2D(_SunFineTex, 0, 0, uint16_t(x0), uint16_t(y0), uint16_t(w), uint16_t(h), mem);
		bgfx::updateTexture2D(_SunFineTex, 0, 0, uint16_t(x0), uint16_t(deck_row + y0), uint16_t(w), uint16_t(h), deck_mem);
	}
	_SunGround.Dirty.clear();
	return true;
}


// The frame's inputs to the visible cell walk.
struct TerrainWalk
{
	GpuTerrainView const * View;
	bool WorldView;
	bool CompareFrame;
	ShapeSet const * ShroudShapes;
	ShapeSet const * FogShapes;
	Cell Base;
	int XCount;
};

static void Terrain_Walk(TerrainWalk const & walk, int ycount);
static void Terrain_Prepare_Finish(GpuTerrainView const & view, bool world_view, bool compare_frame, bool targets_ok, bool tile_atlas_was_full);


float GpuTerrain_Pave_Wet(void)
{
	return _PaveWet;
}

void GpuTerrain_Prepare_Tactical(GpuTerrainView const & view)
{
	FrameProf::Scope prof_prep(FrameProf::S_Terrain_Prep);
	Water_Depth_Bench_Flip();
	/*
	 * With the world view on, every frame is drawn. Otherwise only the frames a compare will
	 * read are drawn, so a compare run plays at normal speed with one heavy frame per interval
	 * instead of paying for the pass on every present.
	 */
	bool const world_view = GpuTerrain_World_View_Active();
	int const interval = GpuCompare_Get_Interval();
	bool const compare_frame = interval > 0 && (view.FrameNumber % interval) == 0;
	_PreparedCompareFrame = compare_frame;
	_SoftEdge = world_view && !compare_frame && view.ReplaceEdges;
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
	_SnowCover = (world_view && !compare_frame && _ColourMode == 1 && view.SnowTheatre && view.SnowCover >= GpuSurfaceLook::MIN_STATE) ? std::min(view.SnowCover, 1.0f) : 0.0f;
	// Layered water, puddles, waterfalls and mist: the view's inputs and the per-cell field.
	_WaterView = view;
	if (_WaterOn) {
		Sea_Step(view);
	}
	// Ground shading: on with the water treatment, in true colour only (a parity frame is left as it was).
	_GroundOn = _WaterOn && _ColourMode == 1;
	_FilmDew = (_GroundOn && view.FilmDew >= GpuSurfaceLook::MIN_STATE) ? std::min(view.FilmDew, 1.0f) : 0.0f;
	_FilmDust = (_GroundOn && view.FilmDust >= GpuSurfaceLook::MIN_STATE) ? std::min(view.FilmDust, 1.0f) : 0.0f;
	_GeomRelief = _GroundOn && bgfx::isValid(_FbWorldGeom);
	_LatOn = _GroundOn && Options.BlendGround;
	Lat_Gen_Refresh(view.SnowTheatre);
	_GvarOn = _GroundOn && Options.GroundVariation;
	_GvarSeed = Gvar_Seed();
	Point2D const corner = TacticalMap->Coord_To_Pixel_Absolute(Coord_Whole(Coord(Cell(0, 0))));
	_GvarCornerX = corner.X;
	_GvarCornerY = corner.Y;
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
		Contact_Update_Field(view.FrameNumber);
	}
	Pool_Update(view);
	_PuddleCellsInView = 0;
	_PuddleBox[0] = _PuddleBox[1] = INT_MAX;
	_PuddleBox[2] = _PuddleBox[3] = INT_MIN;
	_ReflectOn = _WaterOn && Options.Reflections;
	_ReflectCellsInView = 0;
	_RockCellsInView = 0;
	_HasBridgesInView = false;
	_HasWaterHolesInView = false;
	_ReflectBox[0] = _ReflectBox[1] = INT_MAX;
	_ReflectBox[2] = _ReflectBox[3] = INT_MIN;
	if (_ReflectOn) {
		_ReflectBlocks.Reset(view.TactW, view.TactH);
		_PuddleBlocks.Reset(view.TactW, view.TactH);
		_RockBlocks.Reset(view.TactW, view.TactH);
	}
	_MistPuffs.clear();
	_MistOn = _WaterOn && IonStormClass::Render_Atmosphere_On();
	if (_WaterOn) {
		{
			FrameProf::Scope prof_field(FrameProf::S_Field_Update);
			Water_Update_Field(view.FrameNumber);
		}
		Water_Step_Mist(view);
		if (_MistOn && TacticalMap != nullptr) {
			Water_Mist_Puffs(view);
		}
	}

	/*
	 * Atlases are only reset between frames: on a theater change, or when the previous frame
	 * ran out of room (then this frame uploads what it needs again, once).
	 */
	if (_InvalidateTheater || !_WaterMasksRead || _WaterMasksSnow != view.SnowTheatre) {
		// The snow water masks decide which tiles are water pieces and how their images lie in the atlas.
		Water_Masks_Read(view.SnowTheatre);
		_TileKinds.clear();
		std::fill(std::begin(_LatCountsValid), std::end(_LatCountsValid), false);
		_InvalidateTheater = true;
	}
	if (_InvalidateTheater) {
		Reset_Tile_Atlas();
		Lat_Gen_Reset();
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
	// The view may start left of or above cell 0 (a map smaller than the view), where Coord::As_Cell rounds towards 0.
	Cell const origin(MapBounds::Cell_Of(lepton.X, CELL_LEPTON_W), MapBounds::Cell_Of(lepton.Y, CELL_LEPTON_H));

	int const ycount = area.Height / (ISO_TILE_PIXEL_H / 2) + 28;
	int const xcount = area.Width / ISO_TILE_PIXEL_W + 16;
	Cell const base(origin.X - 6, origin.Y - 6);

	if (_LatOn) {
		Lat_Fill_Plain(view.SnowTheatre);
	}
	FrameProf::Mark prof_cells;
	TerrainWalk const walk = { &view, world_view, compare_frame, shroud_shapes, fog_shapes, base, xcount };
	Terrain_Walk(walk, ycount);
	prof_cells.Stop(FrameProf::S_Tp_Cells);
	Terrain_Prepare_Finish(view, world_view, compare_frame, targets_ok, tile_atlas_was_full);
}


/// Can a band walk this cell? Not one whose walk would start by changing something shared: a cell off the cell
/// array (the map's scratch cell), without a drawer, with a tile image to load, or that a cliff backfill acts on.
static bool Band_Cell_Ready(Cell const & cell)
{
	if (!Map.Is_Valid(cell)) {
		return false;
	}
	CellClass const & cc = Map[cell];
	if (cc.Drawer == nullptr) {
		return false;
	}
	int const type = (cc.ITType == ISOTILE_NONE) ? int(TILE_CLEAR) : int(cc.ITType);
	if (type < 0 || type >= IsometricTileTypes.Count() || IsometricTileTypes[type] == nullptr
		|| IsometricTileTypes[type]->ObjectTypeClass::Get_Image_Data() == nullptr) {
		return false;
	}
	Cell const up[2] = { Cell(cell.X - 1, cell.Y), Cell(cell.X, cell.Y - 1) };
	for (Cell const & c : up) {
		if (Map.In_Radar(c) && !Map.Is_Valid(c)) {
			return false;
		}
	}
	return !Cliff_Backfill_Wanted(cell);
}


/*
 * Rows iy_begin up to iy_end of the visible cell walk, or with only_ix above zero the one cell at that
 * column count of row iy_begin. With no band it acts on the frame's lists at once, on the game thread. With
 * a band it runs on a worker and may write only the band and the walked cell's own field texels (which
 * hold the same value whoever writes them): anything else it would change sets band->Bailed, and the cell
 * is walked again by the game thread in its place (Terrain_Commit_Band).
 */
static bool Kind_Uses_Water_Shader(int kind)
{
	return kind == 1
		|| kind == int(GpuWaterLook::SHORE_CODE)
		|| kind == int(GpuSurfaceLook::PAVE_CODE)
		|| kind == int(GpuWaterLook::WATER_ROCK_CODE)
		|| (kind >= 18 && kind <= 29)
		|| (kind >= 37 && kind <= 63);
}

static void Terrain_Walk_Rows(TerrainWalk const & walk, int iy_begin, int iy_end, int only_ix, TerrainBand * band)
{
	GpuTerrainView const & view = *walk.View;
	bool const world_view = walk.WorldView;
	bool const compare_frame = walk.CompareFrame;
	ShapeSet const * const shroud_shapes = walk.ShroudShapes;
	ShapeSet const * const fog_shapes = walk.FogShapes;
	Cell const base = walk.Base;
	int const xcount = walk.XCount;
	PassStats & stats = (band != nullptr) ? band->Stats : _Stats;
	int * const puddle_box = (band != nullptr) ? band->PuddleBox : _PuddleBox;
	int * const lat_box = (band != nullptr) ? band->LatBox : _LatBox;
	int & puddle_cells = (band != nullptr) ? band->PuddleCells : _PuddleCellsInView;
	int & reflect_cells = (band != nullptr) ? band->ReflectCells : _ReflectCellsInView;
	int & rock_cells = (band != nullptr) ? band->RockCells : _RockCellsInView;
	int * const reflect_box = (band != nullptr) ? band->ReflectBox : _ReflectBox;
	bool & water_upload = (band != nullptr) ? band->WaterUpload : _WaterFieldUpload;
	bool & water_tiles = (band != nullptr) ? band->WaterTiles : _VisibleWaterTiles;
	int & smudge_delta = (band != nullptr) ? band->SmudgeDelta : _ActiveSmudgeCells;
	bool & has_bridges = (band != nullptr) ? band->HasBridges : _HasBridgesInView;
	bool & has_water_holes = (band != nullptr) ? band->HasWaterHoles : _HasWaterHolesInView;
	int const ix_first = (only_ix > 0) ? only_ix : xcount;
	int const ix_last = (only_ix > 0) ? only_ix : 1;

	for (int iy = iy_begin; iy < iy_end; ++iy) {
		Cell const step(iy / 2, (iy + 1) / 2);
		Cell cell = base + step + Cell(xcount - ix_first, ix_first - xcount);

		for (int ix = ix_first; ix >= ix_last; --ix) {
			if (Map.In_Radar(cell)) {
				if (band != nullptr) {
					band->Begin_Cell();
					if (!Band_Cell_Ready(cell)) {
						band->Defer_Cell(iy, ix);
						cell += Cell(1, -1);
						continue;
					}
				}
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
				// With the soft edge the whole map is drawn: the cells outside the playable area lie under its shroud.
				if (!_SoftEdge && !Map.In_Local_Radar(cell, true)) {
					cell += Cell(1, -1);
					continue;
				}
				bool const own_tile = true;
				bool lat_written = false;

				// Crater puddles: this cell's smudge, for the water field's a channel.
				if (_WaterOn && own_tile && Water_Note_Smudge(cell, *cellptr, puddle_cells, water_upload, smudge_delta)) {
					// The puddle pass covers only the box round the crater and scorch cells in view.
					int const top = pixel.Y - LEVEL_PIXEL_H_1 * cellptr->Height;
					puddle_box[0] = std::min(puddle_box[0], pixel.X - 16);
					puddle_box[1] = std::min(puddle_box[1], top - 16);
					puddle_box[2] = std::max(puddle_box[2], pixel.X + ISO_TILE_PIXEL_W + 16);
					puddle_box[3] = std::max(puddle_box[3], top + ISO_TILE_PIXEL_H + 16);
					if (_ReflectOn) {
						Mark_Blocks(_PuddleBlocks, (band != nullptr) ? &band->PuddleMarks : nullptr, pixel.X - 16, top - 16, pixel.X + ISO_TILE_PIXEL_W + 16, top + ISO_TILE_PIXEL_H + 16);
					}
				}

				if (cellptr->Drawer == nullptr) {
					cellptr->Init_Drawer(nullptr);
				}
				IsometricTileTypeClass * ittype = nullptr;
				int subtile = 0;
				int icon = 0;
				cellptr->Fetch_Icon(ittype, subtile, &icon, true);
				TileKind * const kind = Tile_Kind_Of(int(cellptr->ITType), subtile, view.SnowTheatre, band == nullptr);
				if (_GvarOn && own_tile && ittype != nullptr && Kind_Varies(kind, band, ittype, subtile, view.SnowTheatre, int(cellptr->ITType))) {
					icon = GroundVar::Plain_Variant(_GvarSeed, cell.X, cell.Y, ittype->NumTileTypesInSet);
				}

				if (ittype != nullptr && Tile_Image(ittype, band) != nullptr && cellptr->Drawer != nullptr) {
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

					IsoTileSet const * set = static_cast<IsoTileSet const *>(Tile_Image(tileptr, band));
					IsoTileRecord const * record = (set != nullptr) ? set->Fetch_Record_Pointer(subtile) : nullptr;
					IsoTileRecord const * const raw_record = record;
					record = Lat_Gen_Record(cell, *cellptr, ittype, subtile, record, view.SnowTheatre, nullptr, band);
					// A worker that cannot answer for the generated ground leaves the cell for the game thread now.
					if (band != nullptr && band->Bailed) {
						band->Defer_Cell(iy, ix);
						cell += Cell(1, -1);
						continue;
					}
					// A stock, ramp, or generated slope takes the ground of the blend's field; its light box measures the raw slope art.
					LatSlopeLight slope_light = { -1, -1, 0 };
					bool const slope_blend = _LatDraw && own_tile && raw_record != nullptr && raw_record->RampType != 0
						&& Kind_Slope_Blend(kind, band, ittype, subtile) && Lat_Slope_Light(raw_record, slope_light, band, ittype);
					int const lat_group_walk = (_LatOn && own_tile) ? Kind_Lat(kind, band, ittype, subtile, view.SnowTheatre) : int(LatBlend::NONE);
					if (band != nullptr && band->Bailed) {
						band->Defer_Cell(iy, ix);
						cell += Cell(1, -1);
						continue;
					}
					int const drawer_slot = (record != nullptr) ? (_CellLightOn ? _CellLightSlot : Get_Drawer_Slot(cellptr->Drawer)) : -1;
					bool tile_water = false;
					bool tile_paved = false;
					bool tile_fall = false;
					bool tile_shore = false;
					bool const surface_known = (record != nullptr && drawer_slot >= 0)
						? Kind_Surface(kind, band, ittype, *cellptr, subtile, tile_water, tile_paved, tile_fall, tile_shore)
						: false;
					bool const rock_cliff = (_ReflectOn && surface_known && cellptr->Height > 0)
						? Kind_Rock_Cliff(kind, band, ittype, int(cellptr->ITType), subtile)
						: false;
					if (band != nullptr && band->Bailed) {
						band->Defer_Cell(iy, ix);
						cell += Cell(1, -1);
						continue;
					}
					if (record != nullptr && drawer_slot >= 0 && surface_known) {
						if (cellptr->IsBridgeDeck || cellptr->IsUnderBridge) {
							has_bridges = true;
						}
						float const lut_x = float((drawer_slot % LUT_SLOTS_PER_ROW) * LUT_SLOT_W);
						float const lut_y = float((drawer_slot / LUT_SLOTS_PER_ROW) * LUT_ROWS_PER_SLOT);
						float const shade = float(GpuTerrain_Compute_Shade(_CellLightGpu ? Cell_Gpu_Lighting(*cellptr) : cellptr->TileBrightness));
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
						// The tile's own land type: water the passability rules call rock or road is still drawn as water.
						if (_WaterOn && (cellptr->Land_Type() == LAND_WATER || tile_water)) {
							Cell fc = cell;
							if (!own_tile) {
								fc = cellptr->CellID;
							}
							int const fx = std::clamp(int(fc.X), 0, FIELD_N - 1);
							int const fy = std::clamp(int(fc.Y), 0, FIELD_N - 1);
							water_code = 1.0f + 64.0f * float(fx + fy * FIELD_N);
						} else if (_WaterOn && tile_shore && _WaterShore.size() == size_t(FIELD_N) * size_t(FIELD_N)) {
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
						bool const paved = (_PaveWet > 0.0f || _GeomRelief) && water_code == 0.0f && tile_paved;
						if (paved && _PaveWet > 0.0f) {
							water_code = GpuSurfaceLook::PAVE_CODE;
						}

						/*
						 * Ground shading (docs/gpu_ground_shading.md): a ground tile that is neither
						 * water nor wet pavement carries its class (kind 2 + class) and its cell, as
						 * water does, so the shader can read the per-cell maps. Classes come from the
						 * tile set (theatre INI) and the tile's land type: Ground_Class.
						 */
						int drawn_class = GROUND_NONE;
						if (_GroundOn && water_code == 0.0f) {
							int const gclass = Kind_Class(kind, band, ittype, subtile, view.SnowTheatre, int(cellptr->ITType));
							if (gclass != GROUND_NONE) {
								drawn_class = std::clamp(gclass, 0, int(GROUND_CLASS_COUNT) - 1);
								Cell gc = cell;
								if (!own_tile) {
									gc = cellptr->CellID;
								}
								int const gx = std::clamp(int(gc.X), 0, FIELD_N - 1);
								int const gy = std::clamp(int(gc.Y), 0, FIELD_N - 1);
								water_code = GpuGroundLook::KIND_FIRST + float(gclass) + 64.0f * float(gx + gy * FIELD_N);
							}
						}
						// Reflections: the box of the water, shore water, wet pavement and ice cells in view.
						if (_ReflectOn && own_tile) {
							int const look = int(water_code) & 63;
							if (look == 1 || look == int(GpuWaterLook::SHORE_CODE) || water_code == GpuSurfaceLook::PAVE_CODE
								|| drawn_class == GROUND_ICE || drawn_class == GROUND_ICE_CRACKED) {
								++reflect_cells;
								reflect_box[0] = std::min(reflect_box[0], drawpoint.X - 8);
								reflect_box[1] = std::min(reflect_box[1], drawpoint.Y - 8);
								reflect_box[2] = std::max(reflect_box[2], drawpoint.X + ISO_TILE_PIXEL_W + 8);
								reflect_box[3] = std::max(reflect_box[3], drawpoint.Y + ISO_TILE_PIXEL_H + 8);
								Mark_Blocks(_ReflectBlocks, (band != nullptr) ? &band->ReflectMarks : nullptr, drawpoint.X - 8, drawpoint.Y - 8, drawpoint.X + ISO_TILE_PIXEL_W + 8, drawpoint.Y + ISO_TILE_PIXEL_H + 8);
							}
						}
						bool const crystal_cliff = _GroundOn && Kind_Crystal(kind, band, ittype);
						if (crystal_cliff && water_code == 0.0f) {
							Cell const cc = own_tile ? cell : cellptr->CellID;
							water_code = GpuGroundLook::CRYSTAL_CLIFF_CODE
								+ 64.0f * float(std::clamp(int(cc.X), 0, FIELD_N - 1) + std::clamp(int(cc.Y), 0, FIELD_N - 1) * FIELD_N);
						}

						// Natural ground of no class (cliffs, rock slopes): the tint, soil bleeding and variation of the ground beside it.
						// A snow theatre shore keeps the look of the natural ground it is (the shader draws its diamond as kind KIND_FIRST).
						bool const snow_shore = view.SnowTheatre && water_code != 0.0f && (int(water_code) & 63) == int(GpuWaterLook::SHORE_CODE);
						bool const natural = _GroundOn && (water_code == 0.0f || snow_shore) && Kind_Natural(kind, band, ittype, subtile, view.SnowTheatre);
						bool const toned = natural || GpuGroundLook::CLASSES[drawn_class].Plain > 0.0f;
						float tone_code = 0.0f;
						if (toned) {
							Cell const tc = own_tile ? cell : cellptr->CellID;
							tone_code = GpuGroundLook::KIND_FIRST
								+ 64.0f * float(std::clamp(int(tc.X), 0, FIELD_N - 1) + std::clamp(int(tc.Y), 0, FIELD_N - 1) * FIELD_N);
							if (natural && !snow_shore) {
								water_code = tone_code;
							}
						}

						/*
						 * G-buffer and ambient darkening (docs/gpu_material_maps.md 3, 5a): every
						 * diamond carries its cell (kind 0 = no surface treatment, as before) and
						 * its ramp type (flags above the two flag bits), for the ground normal and
						 * the per-cell darkening. The colour the shader draws is unaffected by both.
						 * A dry paved diamond of no ground class carries PAVE_DRY_CODE instead of kind 0: drawn
						 * the same, its art's relief goes to the G-buffer for the lights (gpu_material_maps.md 3.2).
						 */
						if (paved && _GeomRelief && water_code == 0.0f) {
							Cell const pc = own_tile ? cell : cellptr->CellID;
							water_code = GpuSurfaceLook::PAVE_DRY_CODE
								+ 64.0f * float(std::clamp(int(pc.X), 0, FIELD_N - 1) + std::clamp(int(pc.Y), 0, FIELD_N - 1) * FIELD_N);
						}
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
							Cell_Light_Note(*cellptr, band);
						}
						float const ramp_flags = TERRAIN_FLAG_RAMP * float(std::clamp(int(record->RampType), 0, 20));
						// For the map edge fade: the tile's lift, and whether its cell is on the playable map (flat or height-aware).
						float const edge_flags = TERRAIN_FLAG_LIFT * float(std::clamp(int(cellptr->Height), 0, 30))
							+ TERRAIN_FLAG_OWNER_INSIDE;
						// A piece with water painted on it: its diamond and its upright image carry WATER_PIECE_CODE above kind 0 or
						// KIND_FIRST, a shore diamond SHORE_FALL_CODE in place of SHORE_CODE; a diamond of another kind keeps its code.
						// Both carry where the piece's run along its wall ends (Water_Piece_Ends; sunshadow.h Fall_Piece_Code).
						bool const water_piece = !crystal_cliff && Kind_Water_Piece(kind, band, ittype, int(cellptr->ITType), view.SnowTheatre);
						int const fall_ends = water_piece ? Water_Piece_Ends(cellptr->CellID, view.SnowTheatre) : 0;
						if (water_piece) {
							int const look = int(water_code) & 63;
							if (look == int(GpuWaterLook::SHORE_CODE)) {
								water_code += float(SunShadow::Fall_Shore_Code(fall_ends)) - GpuWaterLook::SHORE_CODE;
							} else if (look == 0 || look == int(GpuGroundLook::KIND_FIRST)) {
								water_code += float(SunShadow::Fall_Piece_Code(look, fall_ends) - look);
							}
						}

						Cell const rel_cell = own_tile ? cell : cellptr->CellID;
						int const wlook_pre = int(water_code) & 63;
						bool const water_rock_cell = (wlook_pre == 1 || wlook_pre == int(GpuWaterLook::SHORE_CODE)) && Water_Rock_Cell(rel_cell);
						uint8_t const temperate_shore = (!view.SnowTheatre && _WaterOn && (wlook_pre == int(GpuWaterLook::SHORE_CODE) || (wlook_pre >= 37 && wlook_pre <= 44) || water_rock_cell))
							? uint8_t((wlook_pre >= 37 && wlook_pre <= 44) ? 2 : 1)
							: 0;

						TileCacheEntry dentry;
						if (Ensure_Tile_In_Atlas(false, record, dentry, band, temperate_shore)) {
							if (slope_blend) {
								int const scls = (drawn_class != GROUND_NONE) ? drawn_class : int(GROUND_CLEAR);
								int const sgrp = (lat_group_walk != LatBlend::NONE) ? lat_group_walk : int(LatBlend::CLEAR);
								Lat_Set_Slope_Cell(cell.X, cell.Y, slope_light.X, slope_light.Y, slope_light.Top, scls, lat_box, sgrp);
								lat_written = true;
							} else if (_LatOn && own_tile && _LatCover.Open(cell.X, cell.Y) && lat_group_walk != LatBlend::NONE) {
								int const lclass = (drawn_class != GROUND_NONE) ? drawn_class : Kind_Class(kind, band, ittype, subtile, view.SnowTheatre, int(cellptr->ITType));
								if (lclass != GROUND_NONE) {
									int const lgroup = _LatCover.Group(cell.X, cell.Y);
									size_t const lat_at = size_t(cell.X) + size_t(cell.Y) * size_t(FIELD_N);
									bool const pure = _LatCover.Pure(cell.X, cell.Y)
										&& (lat_at >= _LatSlopeNear.size() || _LatSlopeNear[lat_at] == 0)
										&& (_LatCover.Is_Painted(lgroup) || (_LatPlain[28 * 4 + lgroup] >= 0.0f && lclass == int(_LatPlain[28 * 4 + lgroup] + 0.5f)));
									Lat_Set_Cell(cell.X, cell.Y, dentry.X, dentry.Y, lclass, true, lat_box, pure);
									lat_written = true;
								}
							}
							// A water tile that paints a rock: drawn as a shore (only its water moves), and its rock is mirrored from where it meets the water.
							float diamond_code = water_code;
							if (water_rock_cell) {
								diamond_code = water_code - float(wlook_pre) + GpuWaterLook::WATER_ROCK_CODE;
								if (_ReflectOn && own_tile) {
									++rock_cells;
									Mark_Blocks(_RockBlocks, (band != nullptr) ? &band->RockMarks : nullptr, drawpoint.X - 8, drawpoint.Y - 8,
										drawpoint.X + ISO_TILE_PIXEL_W + 8, drawpoint.Y + ISO_TILE_PIXEL_H + GpuWaterLook::REFLECT_ROCK_REACH);
								}
							}
							int const dkind = int(diamond_code) & 63;
							bool const water_diamond = Kind_Uses_Water_Shader(dkind);
							if (water_diamond) {
								water_tiles = true;
							}
							float const rock_face_flag = (rock_cliff && !water_diamond && !crystal_cliff) ? TERRAIN_FLAG_ROCK_FACE : 0.0f;
							TerrainInstance inst = {
								float(drawpoint.X), float(drawpoint.Y), float(TILE_W), float(TILE_H),
								float(dentry.X), float(dentry.Y), lut_x, lut_y,
								base_depth, shade + rock_face_flag, (use_z ? TERRAIN_FLAG_USE_Z : 0.0f) + ramp_flags + edge_flags, diamond_code
							};
							Emit_Terrain(inst, use_z, water_diamond, band);
							stats.Tiles++;
							if (shade <= 0.0f) {
								stats.ZeroShade++;
							}
						} else {
							Note_Tile_Skip(TILE_SKIP_ATLAS, cell, band);
						}

						if (record->IsHasExtraData) {
							int const ex = record->ExtraX - record->X + drawpoint.X;
							int const ey = record->ExtraY - record->Y + drawpoint.Y;
							TileCacheEntry eentry;
							if (Ensure_Tile_In_Atlas(true, record, eentry, band, 0, set->Pixel_Height(), Paved_Road_End_Tile(int(cellptr->ITType)))) {
								bool const bridge_piece = (IsometricTileTypeClass::BridgeSet != ISOTILE_INVALID && cellptr->Is_Tile_Bridge())
									|| (IsometricTileTypeClass::TrainBridgeSet != ISOTILE_INVALID && cellptr->Is_Tile_Train_Bridge()) || cellptr->Is_Tile_Narrow_Bridge();
								if (bridge_piece) {
									has_bridges = true;
								}
								// The image over a diamond of plain or natural ground takes that ground's tint with it; a bridge head's keeps its own kind (no face shade).
								float extra_code = bridge_piece ? cell_code + GpuGroundLook::BRIDGE_PIECE_CODE
									: ((toned && !crystal_cliff) ? tone_code : cell_code + (crystal_cliff ? GpuGroundLook::CRYSTAL_CLIFF_CODE : 0.0f));
								Cell const xc = own_tile ? cell : cellptr->CellID;
								bool extra_has_water = false;
								if (!crystal_cliff && tile_shore && Water_Extra_Cell(*cellptr, xc, tile_fall, true)) {
									DrawerSlot const & dslot = _DrawerSlots[_ColourMode][drawer_slot];
									if (!dslot.WaterMaskValid || dslot.WaterMaskSnow != view.SnowTheatre) {
										extra_has_water = true;
									} else {
										for (int m = 0; m < 4; ++m) {
											if ((eentry.ExtraPalMask[m] & dslot.WaterMask[m]) != 0) {
												extra_has_water = true;
												break;
											}
										}
									}
								}
								if (extra_has_water) {
									/*
									 * Standing in water: its water at the water's level takes the water layers. A water piece's image
									 * (fallshade, Water_Piece_Tile) keeps its surface kind and the open ends of its run in the same code.
									 */
									float const xcell = 64.0f * float(std::clamp(int(xc.X), 0, FIELD_N - 1) + std::clamp(int(xc.Y), 0, FIELD_N - 1) * FIELD_N);
									if (water_piece && !bridge_piece) {
										extra_code = xcell + GpuWaterLook::SHORE_EXTRA_PIECE_CODE + (toned ? 1.0f : 0.0f)
											+ float(fall_ends & (SunShadow::FALL_ENDS_OPEN_LEFT | SunShadow::FALL_ENDS_OPEN_RIGHT));
									} else {
										extra_code = xcell
											+ (bridge_piece ? GpuWaterLook::SHORE_EXTRA_BRIDGE_CODE : (toned ? GpuWaterLook::SHORE_EXTRA_TONED_CODE : GpuWaterLook::SHORE_EXTRA_CODE));
									}
								} else if (water_piece && !bridge_piece) {
									// A water piece's image: WATER_PIECE_CODE above its kind (0 or KIND_FIRST), with its run's ends.
									extra_code += float(SunShadow::Fall_Piece_Code(0, fall_ends));
								}
								int const ekind = int(extra_code) & 63;
								bool const water_extra = Kind_Uses_Water_Shader(ekind);
								if (water_extra) {
									water_tiles = true;
									if (_ReflectOn && own_tile) {
										++reflect_cells;
										reflect_box[0] = std::min(reflect_box[0], ex - 8);
										reflect_box[1] = std::min(reflect_box[1], ey - 8);
										reflect_box[2] = std::max(reflect_box[2], ex + eentry.Width + 8);
										reflect_box[3] = std::max(reflect_box[3], ey + eentry.Height + 8);
										Mark_Blocks(_ReflectBlocks, (band != nullptr) ? &band->ReflectMarks : nullptr,
											ex - 8, ey - 8, ex + eentry.Width + 8, ey + eentry.Height + 8);
									}
								}
								bool const shore_extra_kind = (ekind >= 18 && ekind <= 20) || (ekind >= 22 && ekind <= 29);
								if (shore_extra_kind && !bridge_piece && !has_water_holes) {
									DrawerSlot const & dslot = _DrawerSlots[_ColourMode][drawer_slot];
									for (int m = 0; m < 4; ++m) {
										if ((eentry.HolePalMask[m] & dslot.WaterMask[m]) != 0) {
											has_water_holes = true;
											break;
										}
									}
								}
								TerrainInstance inst = {
									float(ex), float(ey), float(eentry.Width), float(eentry.Height),
									float(eentry.X), float(eentry.Y), lut_x, lut_y,
									// The raised art of a slope the blend draws on carries the ramp type too, for the ground's place on it.
									base_depth, shade, (use_z ? TERRAIN_FLAG_USE_Z : 0.0f) + TERRAIN_FLAG_EXTRA + edge_flags + (slope_blend ? ramp_flags : 0.0f),
									extra_code
								};
								Emit_Terrain(inst, use_z, water_extra, band);
								stats.Extras++;
							}
						}
					} else {
						Note_Tile_Skip((record == nullptr) ? TILE_SKIP_RECORD : TILE_SKIP_SLOT, cell, band);
					}
				} else {
					Note_Tile_Skip(TILE_SKIP_ART, cell, band);
				}
				if (_LatOn && own_tile && !lat_written && (band == nullptr || !band->Bailed)) {
					Lat_Set_Cell(cell.X, cell.Y, 0, 0, 0, false, lat_box);
				}
				// A band has left every cell this would act on to the game thread.
				if (band == nullptr && world_view && !compare_frame && own_tile && (_SoftEdge || Map.In_Local_Radar(cell, true))) {
					Note_Cliff_Backfill(cell, pixel, view.SnowTheatre);
				}
				if (band != nullptr && band->Bailed) {
					band->Defer_Cell(iy, ix);
				}
			}
			cell += Cell(1, -1);
		}
	}
}


/// Joins one band into the frame's lists: its instances in order, each cell it left walked in its place.
static void Terrain_Commit_Band(TerrainWalk const & walk, TerrainBand & band)
{
	size_t at = 0;
	auto append = [&](size_t end) {
		for (; at < end; ++at) {
			Emit_Terrain(band.Instances[at], (band.UseZ[at] & 1) != 0, (band.UseZ[at] & 2) != 0);
		}
	};
	for (TerrainBand::Later const & later : band.Deferred) {
		append(later.At);
		Terrain_Walk_Rows(walk, later.Row, later.Row + 1, later.Ix, nullptr);
	}
	append(band.Instances.size());

	_Stats.Tiles += band.Stats.Tiles;
	_Stats.Extras += band.Stats.Extras;
	_Stats.ZeroShade += band.Stats.ZeroShade;
	_PuddleCellsInView += band.PuddleCells;
	_ReflectCellsInView += band.ReflectCells;
	_ActiveSmudgeCells += band.SmudgeDelta;
	_WaterFieldUpload = _WaterFieldUpload || band.WaterUpload;
	_VisibleWaterTiles = _VisibleWaterTiles || band.WaterTiles;
	_HasBridgesInView = _HasBridgesInView || band.HasBridges;
	_HasWaterHolesInView = _HasWaterHolesInView || band.HasWaterHoles;
	for (int i = 0; i < 2; ++i) {
		_PuddleBox[i] = std::min(_PuddleBox[i], band.PuddleBox[i]);
		_PuddleBox[i + 2] = std::max(_PuddleBox[i + 2], band.PuddleBox[i + 2]);
		_LatBox[i] = std::min(_LatBox[i], band.LatBox[i]);
		_LatBox[i + 2] = std::max(_LatBox[i + 2], band.LatBox[i + 2]);
		_ReflectBox[i] = std::min(_ReflectBox[i], band.ReflectBox[i]);
		_ReflectBox[i + 2] = std::max(_ReflectBox[i + 2], band.ReflectBox[i + 2]);
	}
	for (TerrainBand::BlockMark const & m : band.ReflectMarks) {
		_ReflectBlocks.Mark(m.X0, m.Y0, m.X1, m.Y1);
	}
	for (TerrainBand::BlockMark const & m : band.PuddleMarks) {
		_PuddleBlocks.Mark(m.X0, m.Y0, m.X1, m.Y1);
	}
	_RockCellsInView += band.RockCells;
	for (TerrainBand::BlockMark const & m : band.RockMarks) {
		_RockBlocks.Mark(m.X0, m.Y0, m.X1, m.Y1);
	}
	if (band.CellLightBox[2] >= band.CellLightBox[0]) {
		Cell_Light_Mark(band.CellLightBox[0], band.CellLightBox[1]);
		Cell_Light_Mark(band.CellLightBox[2], band.CellLightBox[3]);
	}
	_CellLightChanged += band.CellLightChanged;
}


/// The visible cell walk: in row bands on the worker threads when the frame allows it, otherwise as one walk here.
static void Terrain_Walk(TerrainWalk const & walk, int ycount)
{
	static std::vector<TerrainBand> bands;
	// The CPU shroud shapes and a drawer slot per cell go through shared tables, so those frames are walked here.
	bool const banded = RenderPrep::Terrain_Jobs() && walk.View->ReplaceEdges && _CellLightOn;
	int const parts = banded ? RenderJobs::Parts_For(ycount, 16) : 1;
	if (parts <= 1) {
		Terrain_Walk_Rows(walk, 0, ycount, 0, nullptr);
		return;
	}
	if (bands.size() < size_t(parts)) {
		bands.resize(size_t(parts));
		// CellClass::Clear_Icon builds its pattern table on its first call, which must not be a worker's.
		Map[walk.Base].Clear_Icon(TILE_CLEAR, 1);
	}
	for (int part = 0; part < parts; ++part) {
		bands[size_t(part)].Reset();
	}
	RenderJobs::Run(parts, [&](int part) {
		Terrain_Walk_Rows(walk, RenderJobs::Band_Begin(ycount, parts, part), RenderJobs::Band_Begin(ycount, parts, part + 1), 0, &bands[size_t(part)]);
	});
	for (int part = 0; part < parts; ++part) {
		Terrain_Commit_Band(walk, bands[size_t(part)]);
	}
}


static void Terrain_Prepare_Finish(GpuTerrainView const & view, bool world_view, bool compare_frame, bool targets_ok, bool tile_atlas_was_full)
{
	if (world_view && !compare_frame && _ColourMode == 1) {
		Emit_Cliff_Ghosts(view);
	}
	Splice_Cliff_Backfill();
	Append_Water_Runs();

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
			Lat_Fill_Fringe(view.SnowTheatre);
			Lat_Upload_Field();
			Lat_Upload_Cover();
		}
	}
	Cell_Light_Upload();

	/*
	 * Alpha shapes, as AlphaShapeClass::Draw_All: DrawRect (refreshed by Update_Draw_Rect in
	 * the CPU's shroud pass earlier this frame) less the view origin, frame 0's rect inside it,
	 * every pixel of that rect multiplied in. A brightening image the light pass draws as light
	 * (Gpu_Alpha_Image_Is_Light, tactical.cpp) is left out.
	 */
	for (int i = 0; i < AlphaShapes.Count(); ++i) {
		AlphaShapeClass const * ashp = AlphaShapes[i];
		if (ashp == nullptr || ashp->IsToDelete || Gpu_Alpha_Image_Is_Light(ashp)) {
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
	Cell const origin(MapBounds::Cell_Of(lepton.X, CELL_LEPTON_W), MapBounds::Cell_Of(lepton.Y, CELL_LEPTON_H));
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
		// The grass blades take this frame's diamonds, cells and trails now, while the game state they show is current.
		static_assert(sizeof(TerrainInstance) == 12 * sizeof(float), "gpugrass.cpp reads terrain instances as 12 floats");
		GpuGrass_Prepare(reinterpret_cast<float const *>(_TerrainInstances.data()), uint32_t(_TerrainInstances.size()),
			_GroundOn && Options.GrassBlades && !_PreparedCompareFrame && !_CurrentView.SnowTheatre);
	}
	GpuSprite_End_Recording();
}

/*
 * Tunnel roofs (gpusprite.h GpuSprite_Set_Roof_Fields, fs_gpusprite.sc u_spriteRoof): the fields and look values the
 * terrain pass of this frame reads, so a roof's ground band takes the same light and ground terms as the plateau.
 */
static void Roof_Fields_Hand_Over(void)
{
	bool const on = GpuTerrain_Roof_Fields_On();
	if (!on) {
		GpuSprite_Set_Roof_Fields(false, bgfx::kInvalidHandle, bgfx::kInvalidHandle, bgfx::kInvalidHandle, bgfx::kInvalidHandle, nullptr, nullptr);
		return;
	}
	bool const tib_ok = _GroundOn && bgfx::isValid(_TibFieldTex);
	bool const ao_ok = _GroundOn && _AoReady && bgfx::isValid(_AoFieldTex);
	float ground[56];
	float class_a[64];
	float class_b[64];
	Ground_Fill_Params(ground, class_a, class_b, tib_ok, false);
	float gvar[24];
	float gvar_a[64];
	float gvar_b[64];
	float gvar_c[64];
	Gvar_Fill_Params(gvar, gvar_a, gvar_b, gvar_c, _GvarOn && bgfx::isValid(_GvarDetailTex), tib_ok);
	float const tint_mid = (_LatTuneCount > 9) ? _LatTune[9] : GpuGroundLook::BLEND_TINT_MID;
	bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
	// Dew and dust on open ground (u_groundFilm), as the terrain pass gives the plateau.
	float art_tint[3] = { 1.0f, 1.0f, 1.0f };
	if (Scen != nullptr) {
		int tint[3] = { Scen->RedTint, Scen->GreenTint, Scen->BlueTint };
		if (IonStormClass::Is_Ion_Storm_Active() && Scen->IonRedTint > 0 && Scen->IonGreenTint > 0 && Scen->IonBlueTint > 0) {
			tint[0] = Scen->IonRedTint;
			tint[1] = Scen->IonGreenTint;
			tint[2] = Scen->IonBlueTint;
		}
		float const luma = std::max(0.299f * float(std::max(tint[0], 1)) + 0.587f * float(std::max(tint[1], 1)) + 0.114f * float(std::max(tint[2], 1)), 1.0f);
		for (int c = 0; c < 3; ++c) {
			art_tint[c] = std::clamp(float(std::max(tint[c], 1)) / luma, 0.5f, 1.5f);
		}
	}
	float const dust_luma = 0.299f * GpuSurfaceLook::DUST_R + 0.587f * GpuSurfaceLook::DUST_G + 0.114f * GpuSurfaceLook::DUST_B;
	float const film_lift = GpuGroundLook::FILM_DUST_LIFT / dust_luma;
	float const params[GPU_ROOF_PARAMS * 4] = {
		1.0f, 1.0f / float(FIELD_N), float(_CellLightMidRow), float(TunnelRoofGpu_Debug()),
		float(_WaterTacX - _GvarCornerX), float(_WaterTacY - _GvarCornerY), float(LEVEL_PIXEL_H_1), snow ? 1.0f : 0.0f,
		ground[36], ground[37], ground[38], ground[39],
		ground[0], _LatDraw ? 1.0f : 0.0f, tint_mid, ground[46],
		ground[44], ground[45], ground[7], gvar[0],
		ground[48], ground[49], ground[50], gvar[15],
		gvar[16], gvar[17], gvar[18], gvar[19],
		gvar[20], gvar[13], 1.0f, 0.0f,
		gvar[4], gvar[5], ao_ok ? 1.0f : 0.0f, GpuMaterialLook::AO_MAX,
		GpuMaterialLook::AO_HI, 0.0f, float(_LatDebug), float(Viewdiag_Edge_Debug()),
		float(_WaterTacX), float(_WaterTacY), 0.0f, 0.0f,
		0.0f, 0.0f, 0.0f, 0.0f,
		snow ? 0.0f : _FilmDew, GpuGroundLook::FILM_DEW_DARKEN, GpuGroundLook::FILM_DEW_SATURATE, snow ? 0.0f : _FilmDust,
		snow ? (0.80f * art_tint[0]) : (GpuSurfaceLook::DUST_R * film_lift),
		snow ? (0.84f * art_tint[1]) : (GpuSurfaceLook::DUST_G * film_lift),
		snow ? (0.92f * art_tint[2]) : (GpuSurfaceLook::DUST_B * film_lift),
		snow ? 0.48f : GpuGroundLook::FILM_DUST_SHARE
	};
	float classes[GPU_ROOF_CLASSES * 4] = {};
	for (int i = 0; i < GPU_ROOF_CLASSES; ++i) {
		classes[i * 4 + 0] = class_a[i * 4 + 3];
	}
	GpuSprite_Set_Roof_Fields(true, _CellLightTex.idx, _CellHeightTex.idx, ao_ok ? _AoFieldTex.idx : bgfx::kInvalidHandle,
		tib_ok ? _TibFieldTex.idx : bgfx::kInvalidHandle, params, classes);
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
		/*
		 * The tint the colour table gives the art (the scenario's tint percent, the ion storm's while one is on, as the sun
		 * reads it in tactical.cpp), luma 1: the foam's white takes it, so it is lit as the art round it is.
		 */
		float art_tint[3] = { 1.0f, 1.0f, 1.0f };
		if (Scen != nullptr) {
			int tint[3] = { Scen->RedTint, Scen->GreenTint, Scen->BlueTint };
			if (IonStormClass::Is_Ion_Storm_Active() && Scen->IonRedTint > 0 && Scen->IonGreenTint > 0 && Scen->IonBlueTint > 0) {
				tint[0] = Scen->IonRedTint;
				tint[1] = Scen->IonGreenTint;
				tint[2] = Scen->IonBlueTint;
			}
			float const luma = std::max(0.299f * float(std::max(tint[0], 1)) + 0.587f * float(std::max(tint[1], 1)) + 0.114f * float(std::max(tint[2], 1)), 1.0f);
			for (int c = 0; c < 3; ++c) {
				art_tint[c] = std::clamp(float(std::max(tint[c], 1)) / luma, 0.5f, 1.5f);
			}
		}
		// u_waterSky (fs_gputerrain.sc): the hour's sky and sun colours over noon's, the low light's path, the art's tint,
		// and where the glint's light stands (waterglint.h).
		WaterGlint::Look const & glint = _WaterView.Glint;
		float band_x = 0.0f;
		float band_y = 0.0f;
		WaterGlint::Band_Direction(glint.Path.Dir, _WaterView.ShownW, _WaterView.ShownH, band_x, band_y);
		float const path_level = std::pow(WaterGlint::Dot(WaterGlint::NOON, WaterGlint::LEVEL), GpuWaterLook::PATH_SHARP);
		float const sky_params[32] = {
			_WaterView.SkyRel[0], _WaterView.SkyRel[1], _WaterView.SkyRel[2], glint.Cover,
			_WaterView.SunRel[0], _WaterView.SunRel[1], _WaterView.SunRel[2], GpuWaterLook::SHEEN_SUN_SHARE,
			GpuWaterLook::PATH_GLINT * Dev_Look(DEVLOOK_WATER), GpuWaterLook::PATH_SHARP, std::clamp(_WaterView.LowSun, 0.0f, 1.0f), glint.PathStrength,
			art_tint[0], art_tint[1], art_tint[2], glint.Sparkle.Gain,
			glint.Sparkle.Dir[0], glint.Sparkle.Dir[1], glint.Sparkle.Dir[2], glint.Sparkle.Spread,
			glint.Path.Dir[0], glint.Path.Dir[1], glint.Path.Dir[2], glint.Path.Spread,
			_WaterView.ShownX, _WaterView.ShownY, 2.0f / std::max(_WaterView.ShownW, 1.0f), 2.0f / std::max(_WaterView.ShownH, 1.0f),
			band_x, band_y, glint.Band, path_level
		};
		bool const field_ok = _WaterOn && bgfx::isValid(_WaterFieldTex);
		bool const flow_ok = field_ok && bgfx::isValid(_WaterFlowTex);
		// Game time (GameClock) wrapped at whole cycles, so the current runs with GameSpeed and the wrap does not pop.
		double const flow_period = double(GpuWaterLook::FLOW_CYCLE) * 256.0;
		float const flow_params[12] = {
			GpuWaterLook::FLOW_TURBULENCE, GpuWaterLook::FLOW_FOAM, GpuWaterLook::FLOW_FLECK_SCALE,
			float(std::fmod(RenderInterp::Game_Seconds() * 15.0, flow_period)),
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
		float grass_params[28];
		Grass_Fill_Params(grass_params);
		float const dust_luma = 0.299f * GpuSurfaceLook::DUST_R + 0.587f * GpuSurfaceLook::DUST_G + 0.114f * GpuSurfaceLook::DUST_B;
		float const film_lift = GL::FILM_DUST_LIFT / dust_luma;
		bool const snow_film = _WaterView.SnowTheatre;
		float const film_params[8] = {
			snow_film ? 0.0f : _FilmDew, GL::FILM_DEW_DARKEN, GL::FILM_DEW_SATURATE, snow_film ? _SnowCover : _FilmDust,
			snow_film ? (0.80f * art_tint[0]) : (GpuSurfaceLook::DUST_R * film_lift),
			snow_film ? (0.84f * art_tint[1]) : (GpuSurfaceLook::DUST_G * film_lift),
			snow_film ? (0.92f * art_tint[2]) : (GpuSurfaceLook::DUST_B * film_lift),
			snow_film ? 0.48f : GL::FILM_DUST_SHARE
		};
		float gvar_params[24];
		float gvar_a[64];
		float gvar_b[64];
		float gvar_c[64];
		Gvar_Fill_Params(gvar_params, gvar_a, gvar_b, gvar_c, _GvarOn && bgfx::isValid(_GvarDetailTex), tib_ok);
		float const ice_params[12] = {
			GL::ICE_SHEEN, GL::ICE_SHEEN_SCALE, GL::ICE_SHEEN_SPEED, GL::ICE_SHEEN_STORM,
			GL::ICE_TINT, GL::ICE_TINT_SCALE, GL::ICE_RIPPLE, GL::ICE_RIPPLE_SCALE,
			GL::ICE_GLINT, GL::ICE_CRAQUELURE, GL::ICE_CRACK_TINT, GL::ICE_CRACK_RIPPLE
		};

		/*
		 * Material (gpumaterial.h GpuMaterialLook; docs/gpu_material_maps.md 3 and 5a):
		 *   [0] G-buffer normal on, relief tilt per unit of relative luminance slope, level height
		 *       per cell width, ambient darkening on
		 *   [1] darkening most, darkening full at, pavement relief strength (0 off), cliff face tilt (0 off: set below,
		 *       once the fine height map is known to be there)
		 * u_ramp[21]: corner heights (levels) of each ramp type, map corners (0,0) (1,0) (1,1) (0,1).
		 */
		namespace ML = GpuMaterialLook;
		// Contact darkening in place of it (Contact_Update_Field): [0].w 2, or 3 to 6 for ContactDebug 1 to 4.
		int const contact_debug = Viewdiag_Contact_Debug();
		bool const contact_ok = _GroundOn && _ContactReady && bgfx::isValid(_ContactTex);
		bool const ao_ok = contact_ok || (_GroundOn && _AoReady && bgfx::isValid(_AoFieldTex));
		bool const depth_ok = _WaterOn && field_ok && true_colour && Options.WaterDepth && Water_Depth_Upload();
		float wdepth_params[8];
		Water_Depth_Params(depth_ok, wdepth_params);
		float mat_ground[8] = {
			bgfx::isValid(_FbWorldGeom) ? 1.0f : 0.0f, ML::GROUND_RELIEF * Dev_Look(DEVLOOK_RELIEF), ML::LEVEL_PER_CELL, ao_ok ? 1.0f : 0.0f,
			ML::AO_MAX, ML::AO_HI, _GeomRelief ? ML::PAVE_RELIEF : 0.0f, 0.0f
		};
		if (contact_ok) {
			mat_ground[3] = 2.0f + float(contact_debug);
			mat_ground[4] = GpuMaterialLook::CONTACT_DARKEST;
			mat_ground[5] = ML::CONTACT_HI;
		}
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
		// Painted families (the snow theatre): only painted groups zero their outline detail share; non-painted families keep DETAIL.
		unsigned const painted = Lat_Painted(_TibSnow);
		if (painted != 0u) {
			for (int f = 0; f < 5; ++f) {
				if ((painted >> (f + LatBlend::SAND) & 1u) != 0u) {
					lat_params[16 + f] = 0.0f;
				}
			}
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
		// Sun shadow on the ground: needs the fine height map (built from the light pass's ground heights) and a true colour frame.
		bool const sun_ok = _SunShadowState.On && true_colour && GpuLight_Get_Occluder_Texture(nullptr) && Sun_Fine_Upload();
		// Cliff face normals in the G-buffer read the same fine map, also while the sun shadow is off.
		bool const face_ok = _GeomRelief && (sun_ok || (true_colour && GpuLight_Get_Occluder_Texture(nullptr) && Sun_Fine_Upload()));
		mat_ground[7] = face_ok ? ML::FACE_TILT : 0.0f;
		float sun_params[16];
		SunShadow::State sun_state = _SunShadowState;
		sun_state.On = sun_ok;
		SunShadow::Pack_Uniforms(sun_state, _SunGround.Side, true, sun_params);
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
			bgfx::setUniform(_WaterSkyParams, sky_params, 8);
			bgfx::setUniform(_PaveParams, pave_params, 3);
			bgfx::setUniform(_GroundParams, ground_params, 14);
			bgfx::setUniform(_GroundClassA, ground_class_a, 16);
			bgfx::setUniform(_GroundClassB, ground_class_b, 16);
			bgfx::setUniform(_IceParams, ice_params, 3);
			bgfx::setUniform(_GrassParams, grass_params, 7);
			bgfx::setUniform(_GroundFilmParams, film_params, 2);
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
				bgfx::setTexture(6, _AoFieldSampler, contact_ok ? Contact_Stage_Texture(contact_debug) : _AoFieldTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			} else {
				bgfx::setTexture(6, _AoFieldSampler, _TileAtlas, point_clamp);	// Bound but unread (darkening off).
			}
			bgfx::setUniform(_CellLightParams, cell_light_params);
			bgfx::setTexture(8, _CellLightSampler, cell_light_ok ? _CellLightTex : _TileAtlas, point_clamp);
			bgfx::setTexture(9, _CellHeightSampler, (cell_light_ok || depth_ok) ? _CellHeightTex : _TileAtlas, point_clamp);
			bgfx::setUniform(_WaterDepthParams, wdepth_params, 2);
			bgfx::setUniform(_LatParams, lat_params, 6);
			bgfx::setUniform(_LatFringeParams, _LatFringe, 10);
			bgfx::setUniform(_SunShadowParams, sun_params, 4);
			{
				// u_sunPage: x the fine page's rows per cell over the texture's rows, y where the deck page begins (0 .. 1), z 1 in the snow theatre (a shadow keeps the sky's blue).
				int const rows = Sun_Tex_Rows(std::max(_SunGround.Side, 1));
				float const snow_shade = (Scen != nullptr && Scen->Theater == THEATER_SNOW) ? 1.0f : 0.0f;
				float const page[4] = { float(SunShadow::FINE) / float(rows), float(std::max(_SunGround.Side, 1) * SunShadow::FINE + SUN_GUARD_ROWS) / float(rows), snow_shade, 0.0f };
				bgfx::setUniform(_SunPageParams, page);
			}
			if (sun_ok || face_ok) {
				bgfx::setTexture(12, _SunOccSampler, _SunFineTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			} else {
				bgfx::setTexture(12, _SunOccSampler, _TileAtlas, point_clamp);	// Bound but unread (sun shadow off).
			}
			bgfx::setTexture(10, _LatFieldSampler, lat_ok ? _LatFieldTex : _TileAtlas, point_clamp);
			bgfx::setTexture(13, _LatMaskSampler, lat_ok ? _LatMaskTex : _TileAtlas, point_clamp);
			bgfx::setTexture(14, _LatWideSampler, lat_ok ? _LatWideTex : _TileAtlas, lat_ok ? (BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP) : point_clamp);
			bgfx::setTexture(15, _LatNoiseSampler, lat_ok ? _LatNoiseTex : _TileAtlas, lat_ok ? BGFX_SAMPLER_NONE : point_clamp);
			bgfx::setUniform(_LatPlainParams, _LatPlain, 30);
			bgfx::setUniform(_LatToneParams, lat_tone, 8);
			bgfx::ProgramHandle terrain_prog = _TerrainProgram;
			if (_CurrentView.SnowTheatre) {
				if (!run.Water && (run.UseZ || !_VisibleWaterTiles) && bgfx::isValid(_TerrainSnowLandProgram)) {
					terrain_prog = _TerrainSnowLandProgram;
				} else if (bgfx::isValid(_TerrainSnowProgram)) {
					terrain_prog = _TerrainSnowProgram;
				}
			} else if (!run.Water && (run.UseZ || !_VisibleWaterTiles) && bgfx::isValid(_TerrainLandProgram)) {
				terrain_prog = _TerrainLandProgram;
			}
			bgfx::submit(view_world, terrain_prog);
		}

		// 2b. Grass blades (gpugrass.h): first in the object view, so every sprite is drawn over them by depth.
		if (true_colour && ground_params[6] > 0.5f && ground_params[7] > 0.5f) {
			GpuGrassFrame gf;
			gf.View = view_objects;
			gf.Proj = proj;
			gf.TactW = _CurrentView.TactW;
			gf.TactH = _CurrentView.TactH;
			gf.TacX = water_params[1];
			gf.TacY = water_params[2];
			gf.Ground = ground_params;
			gf.Grass = grass_params;
			gf.ColourRow = (_CellLightMidRow > 0) ? float(_CellLightMidRow) : 32.0f;
			gf.TileAtlas = _TileAtlas.idx;
			gf.PaletteLut = _PaletteLutTcTex.idx;
			gf.GroundField = tib_ok ? _TibFieldTex.idx : UINT16_MAX;
			gf.AtlasInvW = lut_params[2];
			gf.AtlasInvH = lut_params[3];
			gf.LutInvW = lut_params[0];
			gf.LutInvH = lut_params[1];
			GpuGrass_Submit(gf);
		}
	}

	// 3. Sprites recorded from the CPU's Draw_Shape calls, over the terrain, in their own view,
	// in the same colour mode as the terrain of this frame.
	GpuSprite_Set_True_Colour(_ColourMode == 1);
	Roof_Fields_Hand_Over();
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

void GpuTerrain_On_Tile_Loaded(int)
{
}

void GpuTerrain_Prepare_Tactical(GpuTerrainView const &)
{
}

float GpuTerrain_Pave_Wet(void)
{
	return 0.0f;
}

void GpuTerrain_Set_Sun_Shadow(SunShadow::State const &)
{
}

bool GpuTerrain_Sun_Shadow_Casts(void)
{
	return false;
}

void GpuTerrain_Sun_Deck(int, int, int)
{
}

void GpuTerrain_Sun_Decks_Reset(void)
{
}

void GpuTerrain_Crystal_Cliffs_Prepare(void)
{
}

bool GpuTerrain_Has_Crystal_Cliffs(void)
{
	return false;
}

int GpuTerrain_Cell_Green_Goo_Weight(CellClass const &)
{
	return 0;
}

void GpuTerrain_Green_Goo_Prepare(void)
{
}

bool GpuTerrain_Has_Green_Goo(void)
{
	return false;
}

void GpuTerrain_Sun_Ground_Changed(int, int, int, int)
{
}

bool GpuTerrain_Sun_Fine(SunShadow::Fine &)
{
	return false;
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

uint16_t GpuTerrain_World_Depth_Index(void)
{
	return UINT16_MAX;
}

bool GpuTerrain_Get_World_Depth(uint16_t *)
{
	return false;
}

bool GpuTerrain_Mirrors_Near(int, int, int, int)
{
	return(false);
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

bool GpuTerrain_Roof_Fields_On(void)
{
	return false;
}

LightConvertClass * GpuTerrain_Roof_Base_Drawer(void)
{
	return nullptr;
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
