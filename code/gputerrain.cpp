// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

#include "gputerrain.h"
#include "bridge3d.h"
#include "lowbridge3d.h"
#include "narrowbridge3d.h"
#include "building.h"
#include "cliffcollapse.h"
#include "contactfield.h"
#include "creekset.h"
#include "creekway.h"
#include "frameprof.h"
#include "gpugrass.h"
#include "zoomdetail.h"
#include "bgpolicy.h"
#include "cputopo.h"
#include "mainthread.h"
#include "renderjobs.h"
#include "renderprep.h"

#if OPENTS_GPU_TERRAIN

#include "_convert.h"
#include "_mixfile.h"
#include "_rules.h"

#include "_tactica.h"
#include "_theater.h"
#include "abuffer.h"
#include "aa3d.h"
#include "accessoptions.h"
#include "autodetail.h"
#include "alphalighting.h"
#include "alphashp.h"
#include "atmosphere.h"
#include "bgfxhooks.h"
#include "cell.h"
#include "badlandsfloodruntime.h"
#include "compositedirty.h"
#include "dbgprint.h"
#include "transientbuf.h"
#include "devoptions.h"
#include "dsurface.h"
#include "fallmist.h"
#include "fog.h"
#include "gamedirs.h"
#include "gpucompare.h"
#include "groundvar.h"
#include "gpulight.h"
#include "gpumaterial.h"
#include "gpupost.h"
#include "gpurectclamp.h"
#include "sceneview.h"
#include "gpusprite.h"
#include "daylift.h"
#include "groundglow.h"
#include "groundgrowth.h"
#include "groundplants.h"
#include "hdterrain.h"
#include "hdjoins.h"
#include "inline.h"
#include "isotype.h"
#include "isotype.hh"
#include "icepictures.h"
#include "lakeice.h"
#include "latblend.h"
#include "screenblocks.h"
#include "latgensets.h"
#include "light.h"
#include "lightcalc.h"
#include "ramp.hh"
#include "readahead.h"
#include "rockrise.h"
#include "globals.h"
#include "smudtype.h"
#include "lightcon.h"
#include "liveplay.h"
#include "livespan.h"
#include "map.h"
#include "memstats.h"
#include "mixfile.h"
#include "mapgen.h"
#include "growthlight.h"
#include "motionmap.h"
#include "goptions.h"
#include "ion.h"
#include "observerzoom.h"
#include "narrowhigh.h"
#include "overtype.h"
#include "palette.h"
#include "picturerow.h"
#include "quarantine.h"
#include "rainlook.h"
#include "rainpool.h"
#include "rampcorners.h"
#include "renderinterp.h"
#include "scenario.h"
#include "scheme.h"
#include "seastate.h"
#include "waterbody.h"
#include "watershore.h"
#include "waterdepthfield.h"
#include "aofield.h"
#include "gpufield.h"
#include "tibfield.h"
#include "waterdisp.h"
#include "watersurf.h"
#include "zstdfile.h"
#include "session.h"
#include "shapeset.h"
#include "shroudart.h"
#include "shroudfx.h"
#include "shroudsync.h"
#include "streamsched.h"
#include "terrainlight.h"
#include "fpsview.h"
#include "gpufps.h"
#include "softterrain.h"
#include "spawner.h"
#include "surface.h"
#include "tactical.h"
#include "tc32/tc_registry.hpp"
#include "tc_engine_glue.h"
#include "terrain.h"
#include "theatertraits.h"
#include "tiberium.h"
#include "tiberium3d.h"
#include "viewdiag.h"
#include "tunnel3d.h"
#include "cliff3d.h"
#include "tunnelroofgpu.h"
#include "watermask.h"
#include "zbuffer.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <tuple>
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

#if __has_include(<dxbc/vs_gputerrain_mesh.sc.bin.h>)
#include <dxbc/vs_gputerrain_mesh.sc.bin.h>
#include <dxil/vs_gputerrain_mesh.sc.bin.h>
#include <spirv/vs_gputerrain_mesh.sc.bin.h>
#define OPENTS_GPU_TERRAIN_MESH_SHADER 1
#else
#define OPENTS_GPU_TERRAIN_MESH_SHADER 0
#endif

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

#if __has_include(<dxbc/fs_gputerrain_sheets.sc.bin.h>) && __has_include(<dxbc/fs_gputerrain_sheets_land.sc.bin.h>)
#include <dxbc/fs_gputerrain_sheets.sc.bin.h>
#include <dxil/fs_gputerrain_sheets.sc.bin.h>
#include <spirv/fs_gputerrain_sheets.sc.bin.h>
#include <dxbc/fs_gputerrain_sheets_land.sc.bin.h>
#include <dxil/fs_gputerrain_sheets_land.sc.bin.h>
#include <spirv/fs_gputerrain_sheets_land.sc.bin.h>
#define OPENTS_GPU_TERRAIN_SHEETS_SHADER 1
#else
#define OPENTS_GPU_TERRAIN_SHEETS_SHADER 0
#endif

#if __has_include(<dxbc/fs_gputerrain_sheets_snow.sc.bin.h>) && __has_include(<dxbc/fs_gputerrain_sheets_snow_land.sc.bin.h>)
#include <dxbc/fs_gputerrain_sheets_snow.sc.bin.h>
#include <dxil/fs_gputerrain_sheets_snow.sc.bin.h>
#include <spirv/fs_gputerrain_sheets_snow.sc.bin.h>
#include <dxbc/fs_gputerrain_sheets_snow_land.sc.bin.h>
#include <dxil/fs_gputerrain_sheets_snow_land.sc.bin.h>
#include <spirv/fs_gputerrain_sheets_snow_land.sc.bin.h>
#define OPENTS_GPU_TERRAIN_SHEETS_SNOW_SHADER 1
#else
#define OPENTS_GPU_TERRAIN_SHEETS_SNOW_SHADER 0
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
#define OPENTS_GPU_TERRAIN_MESH_SHADER 0
#define OPENTS_GPU_TERRAIN_LAND_SHADER 0
#define OPENTS_GPU_TERRAIN_SNOW_SHADER 0
#define OPENTS_GPU_TERRAIN_SNOW_LAND_SHADER 0
#define OPENTS_GPU_TERRAIN_SHEETS_SHADER 0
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
static int const TILE_ATLAS_SHEET_STOCK_ROWS = 512;
static int _TileAtlasRows = TILE_ATLAS_H;
static int _TileAtlasSheetStockRows = TILE_ATLAS_SHEET_STOCK_ROWS;
static int const LIGHT_ATLAS_W = 1024;
static int const LIGHT_ATLAS_H = 1024;

/*
 * Drawer colour table: RG8 holding each LightConvertClass's IntensityTranslator as 565 (low byte,
 * high byte). A slot is 256 x 64 texels; 16 slots side by side per band of rows. Starts at
 * LUT_FIRST_BANDS and doubles on demand up to LUT_MAX_BANDS (2048 slots).
 */
static int const LUT_SLOT_W = HdTerrain::LUT_SLOT_W;
static int const LUT_ROWS_PER_SLOT = HdTerrain::LUT_ROWS_PER_SLOT;
static int const LUT_SLOTS_PER_ROW = HdTerrain::LUT_SLOTS_PER_ROW;
static int const MAX_DRAWER_SLOTS = HdTerrain::LUT_MAX_SLOTS;
static int const LUT_FIRST_BANDS = HdTerrain::LUT_FIRST_BANDS;
static int const LUT_MAX_BANDS = HdTerrain::LUT_MAX_BANDS;
static int const PALETTE_LUT_W = LUT_SLOT_W * LUT_SLOTS_PER_ROW;

static float const TERRAIN_FLAG_USE_Z = 1.0f;
static float const TERRAIN_FLAG_EXTRA = 2.0f;
static float const TERRAIN_FLAG_RAMP = 4.0f;		// Ramp 0 .. 20. HD cliffs use 21 .. 25 (full) or 26 .. 28 (half), by relative height.
static float const TERRAIN_FLAG_OWNER_INSIDE = 128.0f;	// The tile's cell is on the playable map (its extra image is not edge faded).
static float const TERRAIN_FLAG_LIFT = 256.0f;		// Times the tile's lift in levels (0 .. 30), for the edge fade.
static float const TERRAIN_FLAG_MOUNTAIN = GpuField::MOUNTAIN;	// A mountain's block, diamond and raised picture, whose rock has heights (rockrise.h); packed on inst.Shade as well.
static float const TERRAIN_FLAG_LAMPS = GpuField::LAMPS;		// Steady light on the diamond and raised picture of a bridge or tunnel.
static float const TERRAIN_FLAG_ROCK_FACE = GpuField::ROCK_FACE;	// Flat-Z rocky cliff-face diamond (CLIFF23..40, WCLIFF03/04/19/20/23/28): mirrored below water as a cliff face; packed on inst.Shade (i_data2.y) to leave i_data2.z free for cliff-ghost bits.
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

struct SoftMeshVertex
{
	float X, Y, Depth;
	float U, V, AtlasX, AtlasY;
	float LutX, LutY, Shade, Kind;
	float Flags, HVirtual, CellX, CellY;
};

static constexpr uint32_t SOFT_MESH_BATCH_CELLS = 2048; // 2048 * 25 = 51200 <= 65535 uint16 indices.

struct TerrainRun
{
	bool UseZ = false;
	bool Water = false;
	bool ReadOnlyDepth = false;
	bool Pinned1x = false;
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
	int SoftX = 0;					// Full-res composited ramp ArtBox in _TileAtlas (SoftRows > 0 when valid).
	int SoftY = 0;
	int SoftRows = 0;
	int SoftBoxTop = 0;
	uint8_t SoftTried = 0;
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
	uint32_t TerrainCoarse = 0;			// Base terrain tiles drawn with coarse fallback (1x pinned while zoomed, or 8-bit LUT).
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
struct SheetPlace;

struct alignas(64) TerrainBand
{
	struct Later
	{
		uint32_t At;	// The instance of the band before which the cell belongs.
		int Row;
		int Ix;
	};

	std::vector<TerrainInstance> Instances;
	std::vector<TerrainRun> Runs;
	std::vector<SoftMeshVertex> MeshVerts;
	std::vector<TerrainInstance> GrassInsts;
	std::vector<Later> Deferred;
	PassStats Stats;			// Tiles, Extras and ZeroShade only.
	std::vector<SheetPlace *> SheetPlaces;	// The HD pictures the band draws.
	std::vector<SheetPlace *> SeenPlaces;

	// Only the band writes this table. Keep first-use order for the serial page marks.
	void Note_Place(SheetPlace * place)
	{
		auto slot = [this](SheetPlace * p) -> SheetPlace *& {
			size_t const mask = SeenPlaces.size() - 1;
			size_t i = ((reinterpret_cast<uintptr_t>(p) >> 4) * 2654435761u) & mask;
			while (SeenPlaces[i] && SeenPlaces[i] != p) {
				i = (i + 1) & mask;
			}
			return SeenPlaces[i];
		};
		if (SheetPlaces.size() * 2 >= SeenPlaces.size()) {
			SeenPlaces.assign(std::max<size_t>(256, SeenPlaces.size() * 2), nullptr);
			for (auto * p : SheetPlaces) {
				slot(p) = p;
			}
		}
		auto & found = slot(place);
		if (!found) {
			found = place;
			SheetPlaces.push_back(place);
		}
	}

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
	uint32_t MarkMeshVerts = 0;
	uint32_t MarkGrassInsts = 0;
	uint32_t MarkTiles = 0;
	uint32_t MarkExtras = 0;
	uint32_t MarkZeroShade = 0;
	uint32_t MarkTerrainCoarse = 0;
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
		Runs.clear();
		MeshVerts.clear();
		if (MeshVerts.capacity() < 4096) {
			MeshVerts.reserve(4096);
		}
		GrassInsts.clear();
		Deferred.clear();
		Stats = PassStats();
		SheetPlaces.clear();
		std::fill(SeenPlaces.begin(), SeenPlaces.end(), nullptr);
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
		MarkMeshVerts = uint32_t(MeshVerts.size());
		MarkGrassInsts = uint32_t(GrassInsts.size());
		MarkTiles = Stats.Tiles;
		MarkExtras = Stats.Extras;
		MarkZeroShade = Stats.ZeroShade;
		MarkTerrainCoarse = Stats.TerrainCoarse;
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
		while (!Runs.empty() && Runs.back().Start >= MarkInstances) {
			Runs.pop_back();
		}
		if (!Runs.empty()) {
			Runs.back().Count = MarkInstances - Runs.back().Start;
		}
		MeshVerts.resize(MarkMeshVerts);
		GrassInsts.resize(MarkGrassInsts);
		Stats.Tiles = MarkTiles;
		Stats.Extras = MarkExtras;
		Stats.ZeroShade = MarkZeroShade;
		Stats.TerrainCoarse = MarkTerrainCoarse;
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
static bgfx::ProgramHandle _TerrainSheetsProgram = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _TerrainSheetsLandProgram = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _TerrainMeshProgram = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _TerrainMeshSnowProgram = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _TerrainSheetsSnowProgram = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _TerrainSheetsSnowLandProgram = BGFX_INVALID_HANDLE;
static bool _VisibleWaterTiles = false;
static bgfx::ProgramHandle _LightProgram = BGFX_INVALID_HANDLE;

static bgfx::VertexLayout _QuadLayout;
static bgfx::VertexLayout _TerrainInstLayout;
static bgfx::VertexLayout _LightInstLayout;
static bgfx::VertexLayout _SoftMeshLayout;

static bgfx::VertexBufferHandle _QuadVb = BGFX_INVALID_HANDLE;
static bgfx::IndexBufferHandle _QuadIb = BGFX_INVALID_HANDLE;
static bgfx::DynamicVertexBufferHandle _TerrainInstBuffer = BGFX_INVALID_HANDLE;
static bgfx::DynamicVertexBufferHandle _LightInstBuffer = BGFX_INVALID_HANDLE;
static bgfx::DynamicVertexBufferHandle _SoftMeshVb = BGFX_INVALID_HANDLE;
static bgfx::IndexBufferHandle _SoftMeshIb = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _SoftTerrainParams = BGFX_INVALID_HANDLE;

// Soft terrain state (softterrain.h). Render-only; immutable during Terrain_Walk worker bands.
struct SoftRect
{
	int X0, Y0, X1, Y1;
};
static bool _SoftTerrainOn = false;
static bool _SunFineTexSoft = false;
static SoftTerrain::Field _SoftState;
static int _SoftMapW = 0;
static int _SoftMapH = 0;
static std::vector<uint32_t> _SoftGradTexels;	// Packed RG16 per fine texel (side * FINE)^2.
static int _SoftGradSide = 0;
static std::vector<SoftRect> _SoftGradRects;
static bool _SoftGradUploadAll = true;
static bool _SoftGradNeedsInit = true;
static int _SoftGradBandRow = 0;
static int _SoftGradBandEnd = 0;
static std::vector<SoftMeshVertex> _SoftMeshVerts;
static std::vector<TerrainInstance> _SoftGrassInstances;
static std::vector<SoftTerrain::SlumpEntry> _SoftSlumpScratch;
static std::vector<int> _SoftSlumpIndex;	// Per-cell index into _SoftSlumpScratch, or -1.
static std::vector<uint64_t> _SoftCellSig;	// Per-cell signature for rolling change detection.
static bool _SoftMapDirtyAll = true;
static std::vector<SoftRect> _SoftDirtyRects;
static std::vector<SoftRect> _SoftSigRects;
static int _SoftScanRow = 0;
static std::vector<Cell> _SoftPrevSlumps;
static std::vector<uint8_t> _SoftArtScratch;

static void Soft_Push_Rect(std::vector<SoftRect> & list, int x0, int y0, int x1, int y1)
{
	if (x0 >= x1 || y0 >= y1) {
		return;
	}
	constexpr int MERGE_PAD = 8;
	constexpr size_t MAX_RECTS = 32;
	int hit = -1;
	for (size_t i = 0; i < list.size(); ++i) {
		SoftRect & r = list[i];
		if (x0 <= r.X1 + MERGE_PAD && x1 >= r.X0 - MERGE_PAD && y0 <= r.Y1 + MERGE_PAD && y1 >= r.Y0 - MERGE_PAD) {
			r.X0 = std::min(r.X0, x0);
			r.Y0 = std::min(r.Y0, y0);
			r.X1 = std::max(r.X1, x1);
			r.Y1 = std::max(r.Y1, y1);
			hit = int(i);
			break;
		}
	}
	if (hit >= 0) {
		bool merged = true;
		while (merged) {
			merged = false;
			SoftRect & a = list[size_t(hit)];
			for (size_t j = 0; j < list.size(); ++j) {
				if (int(j) == hit) {
					continue;
				}
				SoftRect const & b = list[j];
				if (a.X0 <= b.X1 + MERGE_PAD && a.X1 >= b.X0 - MERGE_PAD && a.Y0 <= b.Y1 + MERGE_PAD && a.Y1 >= b.Y0 - MERGE_PAD) {
					a.X0 = std::min(a.X0, b.X0);
					a.Y0 = std::min(a.Y0, b.Y0);
					a.X1 = std::max(a.X1, b.X1);
					a.Y1 = std::max(a.Y1, b.Y1);
					int const last = int(list.size()) - 1;
					if (int(j) != last) {
						list[j] = list[size_t(last)];
						if (hit == last) {
							hit = int(j);
						}
					}
					list.pop_back();
					merged = true;
					break;
				}
			}
		}
		return;
	}
	if (list.size() >= MAX_RECTS) {
		size_t best_i = 0;
		int64_t best_gain = INT64_MAX;
		for (size_t i = 0; i < list.size(); ++i) {
			SoftRect const & r = list[i];
			int64_t const cur = int64_t(r.X1 - r.X0) * int64_t(r.Y1 - r.Y0);
			int64_t const nx0 = std::min(r.X0, x0);
			int64_t const ny0 = std::min(r.Y0, y0);
			int64_t const nx1 = std::max(r.X1, x1);
			int64_t const ny1 = std::max(r.Y1, y1);
			int64_t const gain = (nx1 - nx0) * (ny1 - ny0) - cur;
			if (gain < best_gain) {
				best_gain = gain;
				best_i = i;
			}
		}
		SoftRect & r = list[best_i];
		r.X0 = std::min(r.X0, x0);
		r.Y0 = std::min(r.Y0, y0);
		r.X1 = std::max(r.X1, x1);
		r.Y1 = std::max(r.Y1, y1);
		return;
	}
	list.push_back(SoftRect{ x0, y0, x1, y1 });
}

static uint32_t _SunHeightRev = 1u;
static uint32_t _GroundChangeRev = 1u;

static void Soft_Mark_Dirty_Box(int x0, int y0, int x1, int y1)
{
	++_GroundChangeRev;
	Soft_Push_Rect(_SoftDirtyRects, x0, y0, x1, y1);
}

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
static int const & FIELD_N = GpuField::Side;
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
// Per tile * 64 + sub-tile of a shore piece: does its diamond paint water (-1 not known yet)? Game thread.
static std::vector<int8_t> _WaterPaintTile;
// The screen blocks round those cells in view, where the reflection pass mirrors the rocks (fs_waterfx.sc kind 5).
static ScreenBlocks::Grid _RockBlocks;
static std::vector<ScreenBlocks::Run> _RockRuns;
static int _RockCellsInView = 0;
static bool _WaterRockAny = false;
static int _ActiveSmudgeCells = 0;
static bool _WaterFieldBuild = true;
static bool _WaterFieldUpload = false;
static bool _IceWaterDirty = false;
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
static bgfx::UniformHandle _WaterDispSampler = BGFX_INVALID_HANDLE;	// s_waterDisp, u_waterDisp: displaced water (waterdisp.h).
static bgfx::UniformHandle _WaterDispParams = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _StillParams = BGFX_INVALID_HANDLE;		// u_still[2].
static bgfx::UniformHandle _SheetReliefParams = BGFX_INVALID_HANDLE;	// u_sheetRelief, one a role.
static bgfx::UniformHandle _WaterFlowParams = BGFX_INVALID_HANDLE;	// u_waterFlow[3].
static std::vector<uint8_t> _WaterFlow;	// Current round waterfalls (128 = zero, ground axes): a vector of strength 0..1 per cell.
static bool _WaterFlowUpload = false;
// The surf of wide water (watersurf.h), built on the ground of sheets alone. Its field lies below the two others in their texture.
static std::vector<uint8_t> _SurfField;
static std::vector<uint8_t> _SurfKind;		// The water field's cells as it was last built (WaterShore::K_*),
static std::vector<int8_t> _SurfHeight;		// their heights,
static std::vector<uint8_t> _SurfWide;		// and how wide their water is.
static std::vector<uint8_t> _SurfBeach;		// Land cells a wave runs up: drawn with the water's program.
static bool _SurfStale = true;
static bool _SurfUpload = false;
static int _SurfDirtyRow0 = -1;		// Cell rows to rebuild (-1: full build).
static int _SurfDirtyRow1 = -1;
static int _SurfUploadRow0 = 0;		// Surf texel rows still to upload, or row0 > row1.
static int _SurfUploadRow1 = -1;
static bool _SurfOn = false;
static bgfx::UniformHandle _SurfParams = BGFX_INVALID_HANDLE;	// u_surf.
// Mist: how much mist there is now (0..1), smoothed over game frames, and the frame it was stepped.
static float _MistLevel = 0.0f;
static SeaState::Easer _Sea;			// The eased sea state and its extra wave clock (seastate.h).
static float _WindWaveOffset = 0.0f;	// Monotonically integrated extra wave phase driven by wind speed (never jumps backward).
static float _WindWaveClock = -1.0f;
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
static bgfx::UniformHandle _WfDispSampler = BGFX_INVALID_HANDLE;	// s_wfDisp, u_wfDisp.
static bgfx::UniformHandle _WfMirrorDepth = BGFX_INVALID_HANDLE;	// s_wfMirrorDepth.
static bgfx::UniformHandle _WfDispParams = BGFX_INVALID_HANDLE;
static bool _ReflectOn = false;
static bool _MountainRise = false;		// This frame: the theatre's mountains have heights for the light (rockrise.h),
static bool _StillOn = false;			// and still water in the tiles' own pictures mirrors.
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
	bool Steam;			// Over liquid Tiberium.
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
	float Spray;		// 1 spray, 0 the steam of liquid Tiberium.
};
static std::vector<MistPuffQuad> _MistPuffs;
static std::unordered_map<int, float> _MistOpen;	// Fall cells a dam has stood on: how much of their mist shows, 0 .. 1.
static double _MistOpenClock = 0.0;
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


/// Is the cell's tile a shore piece?
static bool Water_Shore_Tile(CellClass const & cc)
{
	return IsometricTileTypeClass::ShorePieces != ISOTILE_INVALID && cc.Is_Tile_Shore();
}


/// Is the cell's tile one of the Pacific Northwest MountainSet sea stacks (PMount22..24, 0-based places 21..23)?
static bool Water_Mountain_Stack_Tile(CellClass const & cc)
{
	if (IsometricTileTypeClass::MountainSet == ISOTILE_INVALID || IsometricTileTypeClass::MountainCount < 24) {
		return false;
	}
	int const place = int(cc.ITType) - int(IsometricTileTypeClass::MountainSet);
	if (place < 21 || place > 23 || int(cc.ITType) >= IsometricTileTypes.Count()) {
		return false;
	}
	IsometricTileTypeClass const * const tile = IsometricTileTypes[int(cc.ITType)];
	return tile != nullptr && _strnicmp(tile->Filename, "pmount", 6) == 0;
}


/// Is the cell's tile a piece of the open water, or one that stands in it as a wharf or sea stack does?
static bool Is_On_Water_Tile(CellClass const & cc)
{
	return Water_Tile_In(cc, IsometricTileTypeClass::WaterSet, WATER_COUNT)
		|| HalfCliff::Stands_In_Water(IsometricTileTypeClass::Further_Set(cc.ITType))
		|| Water_Mountain_Stack_Tile(cc);
}


/// Does open water run on below the cell's floor, one level down? True for the deck of a wharf.
static bool Is_Over_Water(CellClass const & cc)
{
	int const further = IsometricTileTypeClass::Further_Set(cc.ITType);
	return further >= 0 && HalfCliff::Is_Wharf_Deck(further, int(cc.ITType) - HalfCliff::FURTHER_SETS[further].FirstTile);
}


/// Is the cell part of an engineered harbor dock, quay wall, pier, floating pontoon, breakwater, or concrete seawall?
static bool Is_Sheltered_Dock_Tile(CellClass const & cc)
{
	int const further = IsometricTileTypeClass::Further_Set(cc.ITType);
	if (further < 0) {
		return false;
	}
	if (further == HalfCliff::FURTHER_WHARVES || further == HalfCliff::FURTHER_FLOATS
		|| further == HalfCliff::FURTHER_BREAKWATERS
		|| further == HalfCliff::FURTHER_SEA_WALLS || further == HalfCliff::FURTHER_SEA_PATHS) {
		return true;
	}
	return HalfCliff::Is_Quay_Wall(further, int(cc.ITType) - HalfCliff::FURTHER_SETS[further].FirstTile);
}


/// Is the cell a shore piece the ground of which runs down into the water, as a quay or seawall does not?
static bool Is_Sloping_Shore(CellClass const & cc)
{
	int const further = IsometricTileTypeClass::Further_Set(cc.ITType);
	if (further == HalfCliff::FURTHER_SEA_WALLS || further == HalfCliff::FURTHER_SEA_PATHS) {
		return false;
	}
	return Water_Shore_Tile(cc) && !(further >= 0 && HalfCliff::Is_Quay_Wall(further, int(cc.ITType) - HalfCliff::FURTHER_SETS[further].FirstTile));
}


/// A piece that paints water: a shore piece (beach, some clear), a rock among the open water tiles, or a waterfall
/// piece (rock). WaterCliffs use Water_Foot_Piece_Tile so dry elevated cliffs do not inherit cross-level shore water.
/// Never ice: an ice sheet's water takes no waves. fall: the cell is a waterfall cell (its land is no water).
static bool Water_Shore_Candidate(CellClass const & cc, LandType land, bool fall)
{
	bool const shore_tile = Water_Shore_Tile(cc) || Is_On_Water_Tile(cc);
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
		|| cc.Is_Tile_Narrow_Bridge()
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


// Is the cell's tile a piece that paints a rock, or something as fixed, standing in open water? Game thread only (fills the cache).
static bool Water_Rock_Tile(CellClass const & cc)
{
	if (Water_Mountain_Stack_Tile(cc)) {
		return true;
	}
	if (!Is_On_Water_Tile(cc) || int(cc.ITType) >= IsometricTileTypes.Count()) {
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
	if (!Water_Shore_Tile(cc) || int(cc.ITType) >= IsometricTileTypes.Count() || cc.SubTile >= 64) {
		return false;
	}
	if (_WaterPaintTile.size() != size_t(IsometricTileTypes.Count()) * 64u) {
		_WaterPaintTile.assign(size_t(IsometricTileTypes.Count()) * 64u, int8_t(-1));
	}
	int8_t & known = _WaterPaintTile[size_t(cc.ITType) * 64u + size_t(cc.SubTile)];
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
enum : uint8_t { WTILE_WATER = 1, WTILE_FALL = 2, WTILE_SHORE = 4, WTILE_FOOT = 8, WTILE_PAINT = 16, WTILE_PLUNGE = 32, WTILE_STEAM = 64, WTILE_KNOWN = 128 };

static float Water_Fall_Mist_Share(CellClass const & cc, bool snow, bool liquid = false);

/// Does a fall or a spring of a mountain come down into its pool on this cell (FallMist::Mountain_Plunge)?
static FallMist::PlungeType Water_Mountain_Plunge(CellClass const & cc, LandType land)
{
	int const place = int(cc.ITType) - int(IsometricTileTypeClass::MountainSet);
	if (IsometricTileTypeClass::MountainSet == ISOTILE_INVALID || place < 0 || place >= IsometricTileTypeClass::MountainCount) {
		return FallMist::PLUNGE_NONE;
	}
	std::vector<bool> const flows = RMG_Flowing_Mountains();
	IsometricTileTypeClass const * const tile = IsometricTileTypes[cc.ITType];
	IsoTileSet const * const set = (tile != nullptr) ? static_cast<IsoTileSet const *>(tile->Get_Image_Data()) : nullptr;
	if (size_t(place) >= flows.size() || !flows[size_t(place)] || set == nullptr) {
		return FallMist::PLUNGE_NONE;
	}
	bool has_pool = false;
	for (int sub = 0; sub < set->Tile_Count() && !has_pool; ++sub) {
		has_pool = set->Fetch_Record_Pointer(sub) != nullptr && tile->Land_Type(sub) == LAND_WATER;
	}
	int const width = std::max(set->Map_Width(), 1);
	return FallMist::Mountain_Plunge(has_pool, land == LAND_WATER, Water_Fall_Mist_Share(cc, false), Water_Fall_Mist_Share(cc, false, true),
		cc.SubTile % width, cc.SubTile / width, width);
}

static uint8_t Water_Tile_Bits_Of(CellClass const & cc)
{
	LandType const land = Water_Tile_Land(cc);
	bool const fall = land != LAND_WATER && Water_Is_Fall_Tile(cc);
	FallMist::PlungeType const plunge = Water_Mountain_Plunge(cc, land);
	return uint8_t(((land == LAND_WATER) ? WTILE_WATER : 0) | (fall ? WTILE_FALL : 0) | (Water_Shore_Candidate(cc, land, fall) ? WTILE_SHORE : 0)
		| (Water_Foot_Piece_Tile(cc) ? WTILE_FOOT : 0) | (Water_Paint_Tile(cc) ? WTILE_PAINT : 0)
		| ((plunge == FallMist::PLUNGE_WATER) ? WTILE_PLUNGE : 0) | ((plunge == FallMist::PLUNGE_STEAM) ? WTILE_STEAM : 0));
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


/*
 * The cells at the foot of a standing dam. Their own tiles are the bottom of the waterfall the dam holds back, so while it stands
 * they are drawn as the river beside them, and the water field takes them as river. A dam the player remembers under the fog
 * counts as standing.
 */
struct DamFootCell
{
	Cell At;
	Cell River;		// The river cell whose tile is drawn.
};
static std::vector<DamFootCell> _DamFoot;
static bool _DamFootReset = true;		// Another map: nothing of the last one is kept.

static DamFootCell const * Dam_Foot_At(Cell const & cell)
{
	for (DamFootCell const & foot : _DamFoot) {
		if (foot.At == cell) {
			return &foot;
		}
	}
	return nullptr;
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
			uint8_t const b = (Dam_Foot_At(c) != nullptr) ? uint8_t(WTILE_WATER) : Water_Tile_Bits(cc);
			v = 1u | ((b & WTILE_WATER) ? 2u : 0u) | (uint32_t(uint8_t(cc.Height)) << 2) | ((b & WTILE_FALL) ? 0x400u : 0u)
				| ((b & WTILE_SHORE) ? 0x800u : 0u) | ((b & WTILE_FOOT) ? 0x1000u : 0u) | ((b & WTILE_PAINT) ? 0x2000u : 0u)
				| ((b & WTILE_PLUNGE) ? 0x4000u : 0u) | ((b & WTILE_STEAM) ? 0x8000u : 0u);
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
	// The surf's share of a cell, spread over the shore beside it and softened from cell to cell.
	std::vector<float> wide(count, 0.0f);
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			float const share = (kind[i] == 2) ? WaterSurf::Wide_Share(bodies.Class[i], float(bodies.Shape[i]) / 255.0f, bodies.Chan[i] != 0) : 0.0f;
			if (share <= 0.0f) {
				continue;
			}
			int const r = WaterSurf::WIDE_SPREAD;
			for (int ny = std::max(y - r, 0); ny <= std::min(y + r, n - 1); ++ny) {
				for (int nx = std::max(x - r, 0); nx <= std::min(x + r, n - 1); ++nx) {
					float & to = wide[size_t(nx) + size_t(ny) * size_t(n)];
					to = std::max(to, share);
				}
			}
		}
	}
	std::vector<uint8_t> prev_surf_wide;
	bool const track_surf_diff = (_SurfDirtyRow0 >= 0 && _SurfWide.size() == count);
	if (track_surf_diff) {
		prev_surf_wide.swap(_SurfWide);
	}
	_SurfWide.assign(count, 0);
	for (int y = 1; y < n - 1; ++y) {
		for (int x = 1; x < n - 1; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			float sum = 0.0f;
			for (int k = 0; k < 9; ++k) {
				sum += wide[size_t(x + k % 3 - 1) + size_t(y + k / 3 - 1) * size_t(n)];
			}
			_SurfWide[i] = uint8_t(std::lround(sum * (255.0f / 9.0f)));
		}
	}
	if (track_surf_diff) {
		for (int y = 0; y < n; ++y) {
			size_t const off = size_t(y) * size_t(n);
			if (std::memcmp(&_SurfWide[off], &prev_surf_wide[off], size_t(n)) != 0) {
				_SurfDirtyRow0 = std::min(_SurfDirtyRow0, y);
				_SurfDirtyRow1 = std::max(_SurfDirtyRow1, y);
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


/*
 * Fine water depth (docs/gpu_water_stealth.md section 3.19, waterdepthfield.h): four texels a cell, the distance in cells
 * from the bank, for the bed under shallow water (fs_gputerrain.sc) and the waterline on vehicles (GpuTerrain_Water_Depth_At).
 * Built with the water field from the placed tiles: the whole field on a new map or theatre, the changed rows (and the
 * reach round them) when the rolling check finds a bridge destroyed or repaired. Uploaded below the cell heights in the
 * s_cellHeight atlas. Render-only: the map is read, never written.
 */
static int WD_FN = GpuField::SIDE_SMALL * WaterDepthField::SUB;		// Texels a side; follows FIELD_N (GpuTerrain_Drop_Fields).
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
	int const theater = (Scen != nullptr) ? int(Scen->Theater) : -1;
	if (_DepthTileMaskTheater != theater) {
		_DepthTileMask.clear();
		_DepthTileMaskTheater = theater;
	}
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


template <typename Fn>
static void Run_Water_Field_Rows(int rows, int min_rows, Fn && fn)
{
	int const parts = RenderJobs::Parts_For(rows, min_rows);
	if (parts <= 1) {
		if (rows > 0) {
			fn(0, rows);
		}
		return;
	}
	FrameProf::Scope prof_rj(FrameProf::S_Render_Jobs);
	RenderJobs::Run(parts, [&](int part) {
		fn(RenderJobs::Band_Begin(rows, parts, part), RenderJobs::Band_Begin(rows, parts, part + 1));
	});
}


// Builds the fine depth from the water field's cell kinds: every row (row0 < 0) or cell rows row0..row1.
static void Water_Depth_Build(std::vector<uint8_t> const & kind, std::vector<int8_t> const & height, int n, int row0, int row1)
{
	FrameProf::Scope prof_water(FrameProf::S_Water_Build);
	using WaterShore::K_WATER;
	using WaterShore::K_SHORE;
	namespace WDF = WaterDepthField;
	bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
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
					// An ice floe (a water-bound terrain object, ICE01-05) stands in the water as ice: a steep bank. Round a boat the water goes on.
					TerrainClass const * floe = cc.Cell_Terrain();
					if (floe != nullptr && floe->Class != nullptr && floe->Class->IsWaterBased && _strnicmp(floe->Class->Name(), "ICE", 3) == 0) {
						continue;
					}
					if (kind[i] == K_WATER) {
						ci.Water = _WaterRock[i] ? Water_Depth_Tile_Mask(cc, snow) : 0xFFFF;
						ci.Head = WDF::ROCK;
					} else if (kind[i] == K_SHORE) {
						ci.Water = Water_Depth_Tile_Mask(cc, snow);
						// A beach only on the shore pieces; quays, cliff/water pieces, bridge heads and caves are steep banks.
						ci.Head = Is_Sloping_Shore(cc) ? WDF::BEACH : WDF::STEEP;
					} else if (kind[i] == WaterShore::K_FALL) {
						ci.Water = Water_Depth_Tile_Mask(cc, snow);
						ci.Head = WDF::STEEP;
					}
				}
			}
			if (RenderPrep::Water_Field_Jobs()) {
				RenderJobs::Scope jobs_scope;
				WDF::Build_Parallel(cells.data(), n, x0, by0, x1, by1, _DepthFine.data(), size_t(WD_FN), _DepthWater.data(),
					[](int rows, int min_rows, auto && fn) { Run_Water_Field_Rows(rows, min_rows, fn); });
			} else {
				WDF::Build(cells.data(), n, x0, by0, x1, by1, _DepthFine.data(), size_t(WD_FN), _DepthWater.data());
			}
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
	int const shore_row0 = full ? 0 : std::max(row0 - WDF::REACH_CELLS, 0) * WDF::SUB;
	int const shore_row1 = full ? WD_FN - 1 : (std::min(row1 + WDF::REACH_CELLS, n - 1) + 1) * WDF::SUB - 1;
	WaterDisp::Set_Shore(_DepthFine.data(), _DepthWater.data(), kind.data(), WD_FN, shore_row0, shore_row1);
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
	std::vector<uint8_t> plunge(count, 0);		// WTILE_PLUNGE, WTILE_STEAM: a mountain's fall or spring comes down here.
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
			if (Dam_Foot_At(c) != nullptr) {
				kind[i] = K_WATER;
				height[i] = int8_t(cc.Height);
				continue;
			}
			if (Is_Over_Water(cc)) {
				kind[i] = K_WATER;
				height[i] = int8_t(cc.Height - 1);
				continue;
			}
			LandType const land = Water_Tile_Land(cc);
			kind[i] = (land == LAND_WATER) ? K_WATER : (Water_Is_Fall_Tile(cc) ? K_FALL : K_LAND);
			height[i] = int8_t(cc.Height);
			plunge[i] = Water_Tile_Bits(cc) & (WTILE_PLUNGE | WTILE_STEAM);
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
	// The rock a mountain's water comes down from: cells of the plunge's own block that are no pool.
	auto const mountain_above = [&](size_t i, size_t j) {
		return plunge[i] != 0 && kind[j] == K_LAND
			&& Map[Cell(int(j % size_t(n)), int(j / size_t(n)))].ITType == Map[Cell(int(i % size_t(n)), int(i / size_t(n)))].ITType;
	};
	std::vector<float> churn(count, kFar);
	std::vector<size_t> seeds;
	bool churned = false;
	for (int y = 2; y < n - 2; ++y) {
		for (int x = 2; x < n - 2; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (kind[i] != K_WATER && kind[i] != K_SHORE) {
				continue;
			}
			bool foot = plunge[i] == WTILE_PLUNGE;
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
		int above = 0;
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
						bool const rock = mountain_above(seeds[t], j);
						if (rock || (kind[j] == K_FALL && fall_top[j] > height[seeds[t]])) {
							fax += float(tx + dx) + 0.5f;
							fay += float(ty + dy) + 0.5f;
							++fm;
							above += rock ? 1 : 0;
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
					foot.HasLip = above == 0;		// No river feeds a mountain's fall.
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
			} else if (plunge[i] != 0) {
				float ux = 0.0f;
				float uy = 0.0f;
				for (int k = 0; k < 9 && plunge[i] == WTILE_PLUNGE; ++k) {
					int const nx = x + k % 3 - 1;
					int const ny = y + k / 3 - 1;
					if (nx >= 0 && ny >= 0 && nx < n && ny < n && mountain_above(i, size_t(nx) + size_t(ny) * size_t(n))) {
						ux -= float(nx - x);
						uy -= float(ny - y);
					}
				}
				float const ul = std::max(std::sqrt(ux * ux + uy * uy), 0.001f);
				fall_wet[i] = 1;
				fall_dir_x[i] = ux / ul;
				fall_dir_y[i] = uy / ul;
				fall_mist_h[i] = height[i];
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
			m.Steam = plunge[i] == WTILE_STEAM;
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
	bool const can_partial_surf = _DepthDirtyRow0 >= 0
		&& _SurfField.size() == size_t(n * WaterSurf::SUB) * size_t(n * WaterSurf::SUB) * 4u
		&& _SurfKind.size() == count && _SurfHeight.size() == count
		&& (!_SurfStale || _SurfDirtyRow0 >= 0);
	if (!can_partial_surf) {
		_SurfDirtyRow0 = -1;
		_SurfDirtyRow1 = -1;
	} else {
		int d0 = _SurfStale ? std::min(_SurfDirtyRow0, _DepthDirtyRow0) : _DepthDirtyRow0;
		int d1 = _SurfStale ? std::max(_SurfDirtyRow1, _DepthDirtyRow1) : _DepthDirtyRow1;
		for (int y = 0; y < n; ++y) {
			if (y >= d0 && y <= d1) {
				continue;
			}
			size_t const off = size_t(y) * size_t(n);
			if (std::memcmp(&kind[off], &_SurfKind[off], size_t(n)) != 0
				|| std::memcmp(&height[off], &_SurfHeight[off], size_t(n)) != 0) {
				d0 = std::min(d0, y);
				d1 = std::max(d1, y);
			}
		}
		_SurfDirtyRow0 = d0;
		_SurfDirtyRow1 = d1;
	}
	Water_Build_Flow(kind.data(), height.data());
	_SurfKind.swap(kind);
	_SurfHeight.swap(height);
	_SurfStale = true;
}


/// <summary>
/// Builds the surf's field from the cells the water field was built from, and notes the land cells a wave runs up: a bank's
/// own tiles and open ground no higher than the water. At anything else it breaks.
/// </summary>
static void Surf_Build_Field(void)
{
	FrameProf::Scope prof_water(FrameProf::S_Water_Build);
	int const n = FIELD_N;
	size_t const count = size_t(n) * size_t(n);
	int const dirty_y0 = _SurfDirtyRow0;
	int const dirty_y1 = _SurfDirtyRow1;
	_SurfDirtyRow0 = _SurfDirtyRow1 = -1;
	_SurfStale = false;
	if (_SurfKind.size() != count || _SurfWide.size() != count || _DepthWater.size() != size_t(WD_FN) * size_t(WD_FN)) {
		return;
	}
	FrameProf::Clock::time_point const prof_t0 = FrameProf::Now();
	int const out_n = n * WaterSurf::SUB;
	bool const partial = dirty_y0 >= 0 && dirty_y1 >= dirty_y0 && _SurfField.size() == size_t(out_n) * size_t(out_n) * 4u;
	std::vector<uint8_t> on_map(count, 0);
	std::vector<uint8_t> steep(count, 0);
	for (size_t i = 0; i < count; ++i) {
		on_map[i] = (_SurfKind[i] != WaterShore::K_NONE) ? 1 : 0;
	}
	// Build_Banded searches up to reach + 3 + 1 + 6 cells from dirty_y0..dirty_y1; compute steep over a +-18 row margin.
	int const steep_y0 = partial ? std::max(dirty_y0 - 18, 0) : 0;
	int const steep_y1 = partial ? std::min(dirty_y1 + 18, n - 1) : (n - 1);
	for (int y = steep_y0; y <= steep_y1; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			uint8_t const kind = _SurfKind[i];
			if (_SurfWide[i] == 0 || kind == WaterShore::K_NONE || (kind == WaterShore::K_WATER && _WaterRock[i] == 0)) {
				continue;
			}
			bool flat = false;
			if (kind == WaterShore::K_LAND || kind == WaterShore::K_SHORE) {
				CellClass const & cc = Map[Cell(x, y)];
				IsometricTileTypeClass const * const tile = (int(cc.ITType) >= 0 && int(cc.ITType) < IsometricTileTypes.Count()) ? IsometricTileTypes[cc.ITType] : nullptr;
				flat = Is_Sloping_Shore(cc) || (tile != nullptr && WaterShore::Bank_File(tile->Filename))
					|| (kind == WaterShore::K_LAND && !Water_Shore_Tile(cc) && Water_Tile_Land(cc) != LAND_ROCK);
				for (int ny = std::max(y - 2, 0); ny <= std::min(y + 2, n - 1) && flat; ++ny) {
					for (int nx = std::max(x - 2, 0); nx <= std::min(x + 2, n - 1) && flat; ++nx) {
						size_t const j = size_t(nx) + size_t(ny) * size_t(n);
						flat = _SurfKind[j] != WaterShore::K_WATER || _SurfHeight[j] >= _SurfHeight[i];
					}
				}
			}
			steep[i] = flat ? 0 : 255;
		}
	}
	int out_cy0 = 0;
	int out_cy1 = n - 1;
	bool const use_jobs = RenderPrep::Water_Field_Jobs();
	if (use_jobs) {
		RenderJobs::Scope jobs_scope;
		WaterSurf::Build_Banded(n, _DepthWater.data(), on_map.data(), _SurfWide.data(), steep.data(), WaterSurf::Look::EDGE, WaterSurf::Look::EDGE_STEEP, _SurfField,
			partial ? dirty_y0 : -1, partial ? dirty_y1 : -1,
			[](int rows, int min_rows, auto && fn) { Run_Water_Field_Rows(rows, min_rows, fn); },
			&out_cy0, &out_cy1);
	} else {
		WaterSurf::Build_Banded(n, _DepthWater.data(), on_map.data(), _SurfWide.data(), steep.data(), WaterSurf::Look::EDGE, WaterSurf::Look::EDGE_STEEP, _SurfField,
			partial ? dirty_y0 : -1, partial ? dirty_y1 : -1,
			[](int rows, int /*min_rows*/, auto && fn) {
				if (rows > 0) {
					fn(0, rows);
				}
			}, &out_cy0, &out_cy1);
	}
	// Mark water immediately bordering engineered docks, quays, piers, pontoons, breakwaters, and seawalls in the
	// unused alpha channel of _SurfField so water_surf.sh suppresses rhythmic breaker bursts and surging foam against
	// dock walls while natural beaches and ocean cliffs keep full surf.
	int const out_ty0 = out_cy0 * WaterSurf::SUB;
	int const out_ty1 = (out_cy1 + 1) * WaterSurf::SUB - 1;
	if (_SurfField.size() == size_t(out_n) * size_t(out_n) * 4u) {
		int const dock_y0 = std::max(0, out_cy0 - 3);
		int const dock_y1 = std::min(n - 1, out_cy1 + 3);
		for (int y = dock_y0; y <= dock_y1; ++y) {
			for (int x = 0; x < n; ++x) {
				if (_SurfKind[size_t(x) + size_t(y) * size_t(n)] == WaterShore::K_NONE) {
					continue;
				}
				Cell const c(x, y);
				if (!Map.Is_Valid(c) || !Is_Sheltered_Dock_Tile(Map[c])) {
					continue;
				}
				int const tx0 = std::max(0, (x - 3) * WaterSurf::SUB);
				int const tx1 = std::min(out_n - 1, (x + 4) * WaterSurf::SUB - 1);
				int const ty0 = std::max(out_ty0, (y - 3) * WaterSurf::SUB);
				int const ty1 = std::min(out_ty1, (y + 4) * WaterSurf::SUB - 1);
				float const cx = float(x) + 0.5f;
				float const cy = float(y) + 0.5f;
				for (int ty = ty0; ty <= ty1; ++ty) {
					float const dy = (float(ty) + 0.5f) / float(WaterSurf::SUB) - cy;
					for (int tx = tx0; tx <= tx1; ++tx) {
						float const dx = (float(tx) + 0.5f) / float(WaterSurf::SUB) - cx;
						float const d = std::sqrt(dx * dx + dy * dy);
						if (d >= 2.75f) {
							continue;
						}
						float w = 1.0f;
						if (d > 1.25f) {
							float const t = (2.75f - d) / 1.50f;
							w = t * t * (3.0f - 2.0f * t);
						}
						uint8_t & dst = _SurfField[(size_t(tx) + size_t(ty) * size_t(out_n)) * 4u + 3u];
						dst = std::max(dst, uint8_t(std::lround(w * 255.0f)));
					}
				}
			}
		}
	}
	if (!partial || _SurfBeach.size() != count) {
		_SurfBeach.assign(count, 0);
	} else {
		std::fill_n(&_SurfBeach[size_t(out_cy0) * size_t(n)], size_t(out_cy1 - out_cy0 + 1) * size_t(n), uint8_t(0));
	}
	int beach_cells = 0;
	for (int y = out_cy0; y <= out_cy1; ++y) {
		for (int x = 0; x < n; ++x) {
			size_t const i = size_t(x) + size_t(y) * size_t(n);
			if (_SurfWide[i] == 0 || steep[i] != 0 || (_SurfKind[i] != WaterShore::K_LAND && _SurfKind[i] != WaterShore::K_SHORE)) {
				continue;
			}
			for (int k = 0; k < 4 && _SurfBeach[i] == 0; ++k) {
				size_t const texel = size_t(x * 2 + k % 2) + size_t(y * 2 + k / 2) * size_t(n * WaterSurf::SUB);
				_SurfBeach[i] = (WaterSurf::Distance_Of(_SurfField[texel * 4u]) > -(WaterSurf::Look::SAND * 1.5f + 0.25f)) ? 1 : 0;
			}
			beach_cells += _SurfBeach[i];
		}
	}
	_SurfUploadRow0 = (_SurfUploadRow0 <= _SurfUploadRow1) ? std::min(_SurfUploadRow0, out_ty0) : out_ty0;
	_SurfUploadRow1 = std::max(_SurfUploadRow1, out_ty1);
	_SurfUpload = true;
	DebugString("[SURF] %s build (%d..%d): %d cells of land under the waves, %.2f ms (FrameProf clock; -1 unprofiled)\n",
		partial ? "region" : "full", out_cy0, out_cy1, beach_cells, FrameProf::Get().On ? FrameProf::Ms_Since(prof_t0) : -1.0);
}


/// Does a wave run up this cell (Surf_Build_Field)? Read only, so safe on worker bands.
static bool Surf_On_Land(Cell const & cell)
{
	size_t const i = size_t(std::clamp(int(cell.X), 0, FIELD_N - 1)) + size_t(std::clamp(int(cell.Y), 0, FIELD_N - 1)) * size_t(FIELD_N);
	return _SurfOn && i < _SurfBeach.size() && _SurfBeach[i] != 0;
}


/// <summary>
/// Adds the foot cells of a dam: the cells of its foundation whose waterfall tile is water on the river's side.
/// </summary>
static void Dam_Foot_Add(BuildingTypeClass const & type, Cell const & corner)
{
	if (!Map.Is_Valid(corner)) {
		return;
	}
	bool const snow = Scen != nullptr && Scen->Theater == THEATER_SNOW;
	int const width = type.Width();
	int const height = type.Height(false);
	int const level = int(Map[corner].Height);
	// The nearest open water of the pool in a row of cells.
	auto const river_in_row = [&](int y, Cell & river) {
		for (int x = width; x < width + 6; ++x) {
			Cell const at(corner.X + x, corner.Y + y);
			if (Map.Is_Valid(at) && int(Map[at].Height) == level && Map[at].ITType != ISOTILE_NONE && Water_Tile_Land(Map[at]) == LAND_WATER) {
				river = at;
				return true;
			}
		}
		return false;
	};
	for (int y = 0; y < height; ++y) {
		for (int x = 0; x < width; ++x) {
			Cell const at(corner.X + x, corner.Y + y);
			// A bank tile stays: the half of the cell toward the river must be water.
			if (!Map.Is_Valid(at) || Dam_Foot_At(at) != nullptr || int(Map[at].Height) != level || !Water_Is_Fall_Tile(Map[at])
				|| std::popcount(uint32_t(Water_Depth_Tile_Mask(Map[at], snow) & 0xCCCC)) < 6) {
				continue;
			}
			Cell river;
			bool found = river_in_row(y, river);
			for (int other = 0; other < height && !found; ++other) {
				found = river_in_row(other, river);
			}
			if (found) {
				_DamFoot.push_back({ at, river });
			}
		}
	}
	// The Pacific Northwest's falls paint the plunge as grey foam, not in the colours of water: the cells between the wall and a
	// foot cell of their row are its foot too.
	if (Scen != nullptr && Scen->Theater == THEATER_PACIFICNW) {
		for (int y = 0; y < height; ++y) {
			for (int x = width - 2; x >= 0; --x) {
				Cell const at(corner.X + x, corner.Y + y);
				DamFootCell const * const next = Dam_Foot_At(Cell(at.X + 1, at.Y));
				if (next == nullptr || !Map.Is_Valid(at) || Dam_Foot_At(at) != nullptr || int(Map[at].Height) != level || !Water_Is_Fall_Tile(Map[at])) {
					continue;
				}
				Cell const river = next->River;
				_DamFoot.push_back({ at, river });
			}
		}
	}
}


/// <summary>
/// Finds the foot cells of the dams that stand now, and of those the player remembers under the fog.
/// </summary>
static void Dam_Foot_Update(void)
{
	if (_DamFootReset) {
		_DamFoot.clear();
		_MistOpen.clear();
		_DamFootReset = false;
	}
	static std::vector<DamFootCell> before;
	before.swap(_DamFoot);
	_DamFoot.clear();
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building != nullptr && !building->IsInLimbo && building->Class != nullptr && building->Class->IniName == "CTDAM") {
			Dam_Foot_Add(*building->Class, building->Get_Cell());
		}
	}
	for (int index = 0; index < FoggedObjectClass::FoggyObjects.Count(); index++) {
		FoggedObjectClass * fogged = FoggedObjectClass::FoggyObjects[index];
		if (fogged == nullptr || fogged->RTTI != RTTI_BUILDING) {
			continue;
		}
		ObjectTypeClass const * type = fogged->Get_Head_Record_Object_Type();
		if (type != nullptr && type->IniName == "CTDAM") {
			Dam_Foot_Add(*static_cast<BuildingTypeClass const *>(type), fogged->Get_Cell());
		}
	}
	for (DamFootCell const & foot : before) {
		if (Dam_Foot_At(foot.At) == nullptr) {
			_MistOpen[foot.At.X + foot.At.Y * FIELD_N] = 0.0f;
		}
	}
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
	if (_IceWaterDirty) {
		_IceWaterDirty = false;
		_WaterFieldBuild = true;
		rolling = true;
	}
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
	if (_WaterField.empty() || _WaterFlow.size() != _WaterField.size()) {
		return;
	}
	// The field and the flow lie side by side in one texture, the surf's field below them (water_common.sh WATER_FIELD_UV,
	// WATER_FLOW_UV, SURF_FIELD_UV).
	static_assert(WaterSurf::SUB == 2);
	if (!bgfx::isValid(_WaterFieldTex)) {
		_WaterFieldTex = bgfx::createTexture2D(uint16_t(FIELD_N * 2), uint16_t(FIELD_N * 3), false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_WaterFieldUpload = _WaterFlowUpload = true;
		_SurfUpload = !_SurfField.empty();
		if (_SurfUpload) {
			_SurfUploadRow0 = 0;
			_SurfUploadRow1 = FIELD_N * WaterSurf::SUB - 1;
		}
	}
	if (_SurfUpload && bgfx::isValid(_WaterFieldTex)) {
		int const out_n = FIELD_N * WaterSurf::SUB;
		int const r0 = std::clamp(_SurfUploadRow0, 0, out_n - 1);
		int const r1 = std::clamp(_SurfUploadRow1, 0, out_n - 1);
		if (r0 <= r1) {
			int const rows = r1 - r0 + 1;
			size_t const row_bytes = size_t(out_n) * 4u;
			bgfx::updateTexture2D(_WaterFieldTex, 0, 0, 0, uint16_t(FIELD_N + r0), uint16_t(out_n), uint16_t(rows),
				bgfx::copy(_SurfField.data() + size_t(r0) * row_bytes, uint32_t(size_t(rows) * row_bytes)));
		}
		_SurfUpload = false;
		_SurfUploadRow0 = 0;
		_SurfUploadRow1 = -1;
	}
	if (_WaterFlowUpload && bgfx::isValid(_WaterFieldTex)) {
		bgfx::updateTexture2D(_WaterFieldTex, 0, 0, uint16_t(FIELD_N), 0, uint16_t(FIELD_N), uint16_t(FIELD_N),
			bgfx::copy(_WaterFlow.data(), uint32_t(_WaterFlow.size())));
		_WaterFlowUpload = false;
	}
	if (_WaterFieldUpload && bgfx::isValid(_WaterFieldTex)) {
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


/// The wind as the water takes it, 0..1: a light one already roughens it.
static float Water_Wind(GpuTerrainView const & view)
{
	return std::sqrt(std::clamp(view.Wind, 0.0f, 1.0f));
}


/// Steps the sea state toward what the weather asks for, on the water clock (still when paused).
static void Sea_Step(GpuTerrainView const & view)
{
	float const wind = Water_Wind(view);
	SeaState::Inputs in;
	in.Wind = wind;
	in.Rain = std::max(view.PaveRain, view.AtmoRain);
	in.Ion = view.Ion;
	in.Dust = std::max(view.Dust, view.AtmoDust);
	SeaState::Step(_Sea, SeaState::Target(in), view.WaterClock);
	if (_WindWaveClock >= 0.0f && view.WaterClock >= _WindWaveClock && view.WaterClock - _WindWaveClock < 60.0f) {
		_WindWaveOffset += (view.WaterClock - _WindWaveClock) * GpuWaterLook::WIND_SPEED * wind;
	} else if (view.WaterClock < _WindWaveClock) {
		_WindWaveOffset = 0.0f;
	}
	_WindWaveClock = view.WaterClock;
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
		_WaterOn ? (_Sea.Offset + _WindWaveOffset) : 0.0f, level, W::SEA_CHOP_SCALE, W::SEA_CHOP_HEIGHT,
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
	float const wind = _WaterOn ? Water_Wind(v) : 0.0f;
	float const chop = 1.0f + GpuWaterLook::WIND_CHOP * wind;
	float const look = Dev_Look(DEVLOOK_WATER);
	TheaterTraitsType const & traits = Theater_Traits(Scen != nullptr ? Scen->Theater : THEATER_TEMPERATE);
	RainLook::WaterRingProfile const wr = RainLook::Water_Rings(v.UrbanRain);
	float const p[64] = {
		_WaterClock, float(_WaterTacX), float(_WaterTacY), _WaterOn ? 1.0f : 0.0f,
		v.WindX, v.WindY, rain, std::clamp(v.Night, 0.0f, 1.0f),
		GpuWaterLook::WAVE_A_SCALE, GpuWaterLook::WAVE_A_STRETCH, GpuWaterLook::WAVE_A_SPEED, GpuWaterLook::WAVE_A_HEIGHT * chop,
		GpuWaterLook::WAVE_B_SCALE, GpuWaterLook::WAVE_B_ANGLE, GpuWaterLook::WAVE_B_SPEED, GpuWaterLook::WAVE_B_HEIGHT * chop,
		GpuWaterLook::RAIN_ROUGH, wr.Slope, wr.Density, GpuWaterLook::ART_RIPPLE_PX,
		wr.Cell, wr.Radius, wr.Rate, GpuWaterLook::WATER_MARK,
		GpuWaterLook::WAVE_SHADE * look, GpuWaterLook::SKY_REFLECT * look, GpuWaterLook::SKY_SHEEN * look, GpuWaterLook::SKY_SHEEN_SHARP,
		GpuWaterLook::SKY_GLINT * look, GpuWaterLook::GLINT_SHARP, GpuWaterLook::NOMINAL_LUM, snow ? 1.0f : 0.0f,
		std::min(GpuWaterLook::TINT * look, 1.0f), GpuWaterLook::DEPTH_SHALLOW, GpuWaterLook::DEPTH_DEEP, GpuWaterLook::FIELD_REACH,
		traits.WaterShallow[0], traits.WaterShallow[1], traits.WaterShallow[2], GpuWaterLook::SHORE_LO,
		traits.WaterDeep[0], traits.WaterDeep[1], traits.WaterDeep[2], GpuWaterLook::SHORE_HI,
		GpuWaterLook::CAUSTIC * look, GpuWaterLook::CAUSTIC_SCALE, GpuWaterLook::CAUSTIC_SPEED, GpuWaterLook::CAUSTIC_SHARP,
		GpuWaterLook::CAUSTIC_DEPTH, GpuWaterLook::FOAM * look * (1.0f + GpuWaterLook::WIND_FOAM * wind), GpuWaterLook::FOAM_NEAR,
		GpuWaterLook::FOAM_REACH * (1.0f + GpuWaterLook::WIND_FOAM_REACH * wind),
		GpuWaterLook::FOAM_WIDTH, GpuWaterLook::FOAM_RATE, GpuWaterLook::FOAM_SECOND, GpuWaterLook::FOAM_GAP,
		GpuWaterLook::FOAM_BREAK, GpuWaterLook::FALL_CHURN, GpuWaterLook::FLOW_DISTANCE, wet,
		GpuWaterLook::FALL_RAIN_BOOST, (_WaterOn && bgfx::isValid(_WaterFieldTex)) ? 1.0f : 0.0f, GpuWaterLook::FLOW_CYCLE,
		(_WaterOn && bgfx::isValid(_WaterFieldTex)) ? 1.0f : 0.0f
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
static bgfx::TextureHandle _SheetNoiseTex = BGFX_INVALID_HANDLE;	// s_sheetNoise: 4 x 4 squares of FIELD_N, with a copy of the ground field and of the blend's field in the last row.
static std::vector<uint8_t> _TibBits;
static std::vector<uint8_t> _TibMapped;		// What was mapped when this row was last drawn, before this picture's overlays.
static std::vector<uint8_t> _TibRevealDue;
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
static int _TibRows[2] = { INT_MAX, INT_MIN };			// Rows whose bits changed and are not in the field yet.
static int _TibNearRows[2] = { INT_MAX, INT_MIN };		// Rows whose Tiberium bit 0 changed and need nearness recomputation.
static int _TibUploadRows[2] = { INT_MAX, INT_MIN };	// Rows of the first square not uploaded yet.
static int _IceDirtyRows[2] = { INT_MAX, INT_MIN };		// Rows whose ice tiles changed and need immediate field refresh.
static IcePictures::History _IcePictures;
static LakeIce::Field _Lake;
static constexpr double ICE_FORM_SECONDS = 5.0;		// How long new ice takes to close over its cell (fs_gputerrain.sc draws it); it carries units from the first frame.
static std::unordered_map<uint32_t, double> _IceFreezeStart;	// Presentation-only progressive ice refreeze fade timestamps (Game_Seconds).
static std::vector<int> _IceFadeUploadRows;				// Disjoint rows whose ice-opacity B byte updated during refreeze fades.
static int _DeformDirtyRows[2] = { INT_MAX, INT_MIN };	// Rows whose ground height/ramp/cliff changed and need immediate LAT/Tiberium refresh.
static int _DeformOccRows[2] = { INT_MAX, INT_MIN };	// Rows whose ground height changed and need immediate sun-shadow occluder refresh.
static int _PoolDirtyRows[2] = { INT_MAX, INT_MIN };	// Rows whose rain-pool inputs changed during live editing and need immediate refresh.
static bool _BridgeEditDirty = false;					// Live map edit added or removed an elevated bridge; sun-shadow deck cache rescans on the next frame.
static int _TibScan = 0;
static int _TibFrame = -1;
static int _TibLastBuild = -1000;
static bool _TibSnow = false;			// The theatre the class bits were read for.
static bool _TibClearGrass = false;		// TheaterTraits::IsClearGrass for the class bits.
static unsigned _TibReads = 0;			// How often the whole map was read: once a map, a load or a theatre.
static std::vector<uint8_t> _GrowthDue;		// Rows the growth round Tiberium has to read again (Growth_Update).
static bool _GroundOn = false;
static float _GroundStorm = 0.0f;		// Wind and storm level 0..1, smoothed over game frames.
static float _GrassPhase = 0.0f;		// Grass band phase, radians, wrapped (advanced by speed, so a speed change never jumps it).
static float _GroundClock = -1.0f;
static GroundVar::PhaseClock _GrassClock;
static int _GroundFrame = -1;


static int Ground_Class_Keyed(IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index, bool clear_grass = false);

/// Apparent (height-aware) shroud and fog visibility for a cell, matching ShroudFX and Tiberium3D.
/// Bit 0: unshrouded (explored); bit 1: unfogged (currently visible).
static inline uint8_t Cell_Apparent_Mapped_Bits(Cell const & c, CellClass const & cc)
{
	if (!Debug_Map && !Session.ObiWan && cc.Height == 0 && cc.Ramp == RAMP_NONE && Map.In_Local_Radar(c, true)) {
		return uint8_t(cc.IsMapped) | (uint8_t(cc.IsFogMapped) << 1);
	}
	Coord const coord = cc.Cell_Coord();
	bool const mapped = !Map.Is_Shrouded_Apparent(coord);
	bool const fog_mapped = !Map.Is_Fogged_Apparent(coord);
	return uint8_t(mapped) | (uint8_t(fog_mapped) << 1);
}

/// Does this cell hold Tiberium, veins, or Firestorm green goop the player has mapped?
static uint8_t Tib_Cell_Bit(int x, int y, uint8_t & mapped)
{
	mapped = 0;
	Cell const c(x, y);
	if (!Map.Is_Valid(c)) {
		return 0;
	}
	CellClass const & cc = Map[c];
	uint8_t const vis = Cell_Apparent_Mapped_Bits(c, cc);
	bool const is_mapped = (vis & 1u) != 0u;
	bool const has_tib_overlay = is_mapped && cc.Overlay != OVERLAY_NONE && cc.Tiberium_Type_Here() != TIBERIUM_NONE;
	// Bits 0..1: apparent IsMapped / IsFogMapped; bit 2: actual mapped Tiberium overlay (distinct from empty GROUND_CRYSTAL/GROUND_SWAMP).
	mapped = vis | (uint8_t(has_tib_overlay) << 2);
	if (!is_mapped) {
		return 0;
	}
	if (has_tib_overlay) {
		return 1;
	}
	if (cc.Overlay != OVERLAY_NONE) {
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


static int Ground_Class(IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index, bool clear_grass = false);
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
static bool _LatBeaches = false;		// Sand and stones run on under the tiles of a shore (Lat_Beach_Ground).
static std::vector<uint16_t> _LatSeen;	// For that, of each cell when it was last scanned: its level (high byte) and its ground, SAND for a beach piece (low byte).
static LatBlend::CoverMap _LatCover;
static std::vector<uint16_t> _LatField;
static float _LatTune[24];				// Bench override of the blend constants (viewdiag LatTune).
static int _LatTuneCount = 0;
static bgfx::TextureHandle _LatFieldTex = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _LatFieldSampler = BGFX_INVALID_HANDLE;	// s_latField.
static bgfx::UniformHandle _LatParams = BGFX_INVALID_HANDLE;			// u_latBlend.
static int _LatBox[4] = { INT_MAX, INT_MAX, INT_MIN, INT_MIN };		// Cells written this frame: x0, y0, x1, y1.
static bool _LatUploadAll = true;
static bool _LatInSheets = false;		// The last upload went to s_sheetNoise, where the ground of sheets reads the field.
static bool _LatDraw = false;			// The shader blends the ground this frame (the cell light field is on too, so every tile shares one colour table).
static bool _SheetsOn = false;			// This frame's ground is drawn from the theatre's ground sheets (hdterrain.h).
static bgfx::TextureHandle _CellHeightTex = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _LatWideTex = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _LatNoiseTex = BGFX_INVALID_HANDLE;		// The bend's noise: a repeating field of shifts (LatBlend::Noise_Fill).
static bgfx::UniformHandle _LatNoiseSampler = BGFX_INVALID_HANDLE;	// s_latNoise.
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


static bool _SheetsReady = false;	// The array holds the theatre's sheets.
static unsigned _TibPainted = 0;

/// The families (a bit each, 1 << group) whose pieces are painted as wide soft fades: 8-bit snow rock and grey ground keep Westwood's snow-dusted flat transitions, while ground sheets blend them cleanly across cells.
static unsigned Lat_Painted(bool snow)
{
	return (snow && !(Options.HdArtwork && _SheetsReady)) ? ((1u << LatBlend::SAND) | (1u << LatBlend::GREEN)) : 0u;
}


static uint32_t const * Lat_Group_Counts(int group, bool snow);


static bool Is_Tunnel_Set(IsometricTileTypeClass const * tile)
{
	return tile != nullptr && IsometricTileTypeClass::Tunnel_At(tile->HeapID).Is_Tunnel();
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
	int const further = IsometricTileTypeClass::Further_Set(tile->HeapID);
	if (HalfCliff::Is_Walk_Path(further)) {
		int const piece = tile_id - HalfCliff::FURTHER_SETS[further].FirstTile;
		if (piece >= 15 && piece < 19) {
			return LatBlend::NONE;
		}
		if (!open) {
			return LatBlend::NONE;
		}
		switch (HalfCliff::Path_Ground(further)) {
		case HalfCliff::PathGround::CLEAR: return LatBlend::CLEAR;
		case HalfCliff::PathGround::ROUGH: return LatBlend::ROUGH;
		case HalfCliff::PathGround::GREEN: return LatBlend::GREEN;
		case HalfCliff::PathGround::SAND:  return LatBlend::SAND;
		default: return LatBlend::NONE;
		}
	}
	if (open && (in_set(IsometricTileTypeClass::ClearTile) || HalfCliff::Is_Farm_Ground(further)
		|| HalfCliff::Is_Logging_Ground(further) || HalfCliff::Is_Airport_Apron(further))) {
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
static int Ground_Cell_Kind(int x, int y, bool snow, bool clear_grass = false)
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
	int const gclass = Ground_Class(tile, subtile, snow, int(cc.ITType), clear_grass);
	if (gclass != GROUND_NONE || none || !Ground_Natural(tile, subtile, snow)) {
		return gclass;
	}
	size_t const i = size_t(x) + size_t(y) * size_t(FIELD_N);
	bool const shore = !snow && i < _WaterShore.size() && _WaterShore[i] != 0;
	return ((shore || Is_Crystal_Cliff(tile)) ? TONE_DRIFT : TONE_PLAIN) * GROUND_KIND_TONE;
}


static int Ground_Cell_Class(int x, int y, bool snow, bool clear_grass = false)
{
	return Ground_Cell_Kind(x, y, snow, clear_grass) % GROUND_KIND_TONE;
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


/// Is the cell's tile one of the pieces lying on a beach, of the first set or of the further one?
static bool Is_Beach_Piece(CellClass const & cc)
{
	IsometricTileType const first = IsometricTileTypeClass::BeachPieceSet;
	return (first != ISOTILE_INVALID && cc.ITType >= first && int(cc.ITType) < int(first) + IsometricTileTypeClass::BeachPieceCount)
		|| IsometricTileTypeClass::Further_Set(cc.ITType) == HalfCliff::FURTHER_BEACH;
}


/// The first tile of the set a cell's tile belongs to, a walled shore's that of the plain shore, or ISOTILE_INVALID.
static int Lat_Tile_Set(CellClass const & cc)
{
	int const type = int(IsometricTileTypeClass::Plain_Twin(cc.ITType));
	return (cc.ITType != ISOTILE_NONE && type >= 0 && type < IsometricTileTypes.Count()) ? IsometricTileTypes[type]->TileSetBaseID : int(ISOTILE_INVALID);
}


/// Sand or stones where a beach runs on under a tile of the shore or a piece lying on it, else NONE (from what the scan has seen).
static int Lat_Beach_Ground(CellClass const & cc, int x, int y)
{
	int const set = _LatBeaches ? Lat_Tile_Set(cc) : int(ISOTILE_INVALID);
	if (set == int(ISOTILE_INVALID)) {
		return LatBlend::NONE;
	}
	if (Is_Beach_Piece(cc)) {
		return LatBlend::SAND;
	}
	if (set != int(IsometricTileTypeClass::ShorePieces) && set != int(IsometricTileTypeClass::DryShoreSet) && set != int(IsometricTileTypeClass::WaterCliffs)) {
		return LatBlend::NONE;
	}
	LatBlend::BeachSearch search;
	for (int ring = 1; ring <= LatBlend::BEACH_REACH && !search.Is_Settled(ring); ++ring) {
		for (int dy = -ring; dy <= ring; ++dy) {
			int const step = (dy == -ring || dy == ring) ? 1 : 2 * ring;
			for (int dx = -ring; dx <= ring; dx += step) {
				if (x + dx < 0 || x + dx >= FIELD_N || y + dy < 0 || y + dy >= FIELD_N) {
					continue;
				}
				uint16_t const seen = _LatSeen[size_t(x + dx) + size_t(y + dy) * size_t(FIELD_N)];
				// The land above a cliff has no part in the beach at its foot.
				if (std::abs(int(seen >> 8) - int(cc.Height)) <= 1) {
					search.See(int(seen & 0xFF), dx, dy);
				}
			}
		}
	}
	return search.Ground();
}


/// Reads one row's ground groups into the coverage map and notes the row when a cell changed.
static void Lat_Scan_Row(int y)
{
	Lat_Slope_Row(y);
	for (int x = 0; x < FIELD_N; ++x) {
		bool piece = false;
		int base_group = LatBlend::CLEAR;
		int const lg = Lat_Cell_Group(x, y, _TibSnow, piece, &base_group);
		Cell const c(x, y);
		if (_LatBeaches) {
			int seen = 0;
			if (Map.Is_Valid(c)) {
				bool const beach_piece = lg == LatBlend::NONE && Is_Beach_Piece(Map[c]);
				seen = (int(Map[c].Height) << 8) | (beach_piece ? int(LatBlend::SAND) : lg);
			}
			_LatSeen[size_t(x) + size_t(y) * size_t(FIELD_N)] = uint16_t(seen);
		}
		// Water, and a cell past the map, cannot be read.
		int stand_in = LatBlend::NONE;
		unsigned looks = 0;
		if (lg == LatBlend::NONE && Map.Is_Valid(c) && Map.In_Radar(c) && Map[c].Land_Type() != LAND_WATER
			&& !HalfCliff::Stands_In_Water(IsometricTileTypeClass::Further_Set(Map[c].ITType))
			&& !Water_Mountain_Stack_Tile(Map[c])) {
			stand_in = Lat_Beach_Ground(Map[c], x, y);
			if (stand_in == LatBlend::NONE) {
				stand_in = Lat_Stand_In(Map[c], _TibSnow, looks);
			}
		}
		LatPiece const * const lp = (lg != LatBlend::NONE && piece) ? Lat_Piece(Map[Cell(x, y)], lg, _TibSnow, base_group) : nullptr;
		// A piece whose art cannot be read counts as all family ground.
		if (_LatCover.Set_Cell(x, y, lg, piece, lp != nullptr ? lp->Slot : 0, lp != nullptr ? lp->Cover : 255, stand_in, looks, base_group)) {
			_LatScanRows[0] = std::min(_LatScanRows[0], y);
			_LatScanRows[1] = std::max(_LatScanRows[1], y);
		}
	}
}


// Read the ice at the base of a wall, including a rim which is itself over open water.
// Ignore the plateau behind it. Only the water layer of the diamond can receive this ice.
static LakeIce::Sample Lake_Picture(Cell const & at, int shown)
{
	using namespace LakeIce;
	if (shown >= 0) {
		return Ice(shown - IcePictures::Base(shown));
	}
	if (!Map.Is_Valid(at)) {
		return { 0, 0, 0, LAND };
	}
	CellClass const & cc = Map[at];
	if (Water_Tile_In(cc, IsometricTileTypeClass::IceShoreSet, ICE_SHORE_COUNT)) {
		return { 0, 0, 255, BANK };
	}
	if (Water_Shore_Tile(cc)) {
		int const index = int(cc.ITType) - int(IsometricTileTypeClass::ShorePieces);
		return LakeIce::Bank(SHORE, index, cc.SubTile);
	}
	if (Water_Tile_In(cc, IsometricTileTypeClass::WaterSet, WATER_COUNT)) {
		return { 0, 0, 0, WATER };
	}
	if (Water_Is_Fall_Tile(cc)) {
		int index = 48;
		for (auto first : { IsometricTileTypeClass::WaterfallSouth, IsometricTileTypeClass::WaterfallEast,
				IsometricTileTypeClass::WaterfallNorth, IsometricTileTypeClass::WaterfallWest }) {
			if (Water_Tile_In(cc, first, 4)) {
				index += int(cc.ITType) - int(first);
				break;
			}
			index += 4;
		}
		return LakeIce::Bank(FALL, index, cc.SubTile);
	}
	int const id = int(cc.ITType);
	if (id >= 0 && id < IsometricTileTypes.Count() && IsometricTileTypes[id] != nullptr && WaterShore::Slope_File(IsometricTileTypes[id]->Filename)) {
		return { 0, 0, 0, LAND };
	}
	// Only the two wet abutments have a lake under the wall. The other
	// supports, including the narrow crossings, stand on a dry bank.
	auto wet_head = [&](IsometricTileType first) {
		return first != ISOTILE_INVALID && (id - int(first) == 1 || id - int(first) == 4);
	};
	if (Water_Tile_In(cc, IsometricTileTypeClass::WaterCliffs, WATER_CLIFFS_COUNT)
		|| wet_head(IsometricTileTypeClass::BridgeSet) || wet_head(IsometricTileTypeClass::TrainBridgeSet)) {
		int cover = 0;
		for (int y = -1; y <= 1; ++y) {
			for (int x = -1; x <= 1; ++x) {
				Cell const next(at.X + x, at.Y + y);
				if ((x == 0 && y == 0) || !Map.Is_Valid(next) || Map[next].Height != cc.Height) {
					continue;
				}
				int const tile = int(Map[next].ITType);
				int const base = IcePictures::Base(tile);
				if (base >= 0) {
					auto reach = [x, y](int piece) {
						int const frame = piece - IcePictures::Base(piece);
						if (frame == ICE_COUNT - 1) {
							return 0;
						}
						bool const full = frame < ICE_EDGE;
						return (x == 0 || y == 0) ? (full ? 255 : 186) : (full ? 168 : 88);
					};
					int weight = reach(tile);
					if (!_IcePictures.Changes.empty()) {
						auto const it = _IcePictures.Changes.find(size_t(next.Y) * FIELD_N + next.X);
						if (it != _IcePictures.Changes.end()) {
							auto const & c = it->second;
							weight = int(std::lerp(float(reach(c.From)), float(reach(c.To)), c.Share) + 0.5f);
						}
					}
					cover = std::max(cover, weight);
				}
			}
		}
		bool const inlet = Water_Tile_In(cc, IsometricTileTypeClass::WaterCliffs, WATER_CLIFFS_COUNT)
			&& id - int(IsometricTileTypeClass::WaterCliffs) >= 22;
		if (inlet) {
			int const piece = id - int(IsometricTileTypeClass::WaterCliffs) - 22;
			return LakeIce::Bank(INLET, 42 + piece, cc.SubTile, cover);
		}
		return { uint8_t(cover), 0, 0, FOOT };
	}
	return { 0, 0, 255, LAND };
}

static int _FarmDirtyRows[2] = { INT_MAX, INT_MIN };
static int _FarmActiveDirty[2] = { INT_MAX, INT_MIN };
static size_t _FarmSweepLeft = 0u;


/// Reads one row's bits (bit 0 Tiberium, above it the ground class); true when the row differs from what was last seen.
static bool Tib_Scan_Row(int y)
{
	uint32_t h = 2166136261u;
	uint32_t hv = 2166136261u;
	bool tib_bit_changed = false;
	double const now_sec = (!_TibFull && _TibSnow) ? RenderInterp::Game_Seconds() : 0.0;
	for (int x = 0; x < FIELD_N; ++x) {
		size_t const idx = size_t(x) + size_t(y) * size_t(FIELD_N);
		uint8_t const prev_b = _TibBits[idx];
		int const prev_gclass = int((prev_b >> 1) & 15u);
		int const kind = Ground_Cell_Kind(x, y, _TibSnow, _TibClearGrass);
		int const new_gclass = kind % GROUND_KIND_TONE;
		if (_TibSnow) {
			_IcePictures.Scan(idx, Cell(x, y), now_sec, _TibFull);
			_Lake.Set(idx, y, Lake_Picture(Cell(x, y), _IcePictures.Tiles[idx]));
		}
		if (!_TibFull && _TibSnow) {
			uint32_t const key = (uint32_t(y) << 16) | uint32_t(x);
			if (new_gclass == GROUND_ICE && prev_gclass != GROUND_ICE && prev_gclass != GROUND_ICE_CRACKED) {
				if (!LivePlay::Editing()) {
					_IceFreezeStart[key] = now_sec;
				}
			} else if (new_gclass != GROUND_ICE && !_IceFreezeStart.empty()) {
				_IceFreezeStart.erase(key);
			}
		}
		uint8_t const b = uint8_t(Tib_Cell_Bit(x, y, _TibMapped[idx]) | (new_gclass << 1) | ((kind / GROUND_KIND_TONE) << 5));
		if (((prev_b ^ b) & 1u) != 0u) {
			tib_bit_changed = true;
		}
		_TibBits[idx] = b;
		h = (h ^ (uint32_t(b) + 1u)) * 16777619u;
		hv = (hv ^ (uint32_t(b >> 1) + 1u)) * 16777619u;
	}
	bool const changed = (h != _TibRowSig[size_t(y)]);
	_TibRowSig[size_t(y)] = h;
	if (tib_bit_changed) {
		_TibNearRows[0] = std::min(_TibNearRows[0], y);
		_TibNearRows[1] = std::max(_TibNearRows[1], y);
		_FarmDirtyRows[0] = std::min(_FarmDirtyRows[0], y);
		_FarmDirtyRows[1] = std::max(_FarmDirtyRows[1], y);
	}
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
static_assert(GpuGroundLook::PEAK_STRIP_KIND > GpuWaterLook::SHORE_EXTRA_PIECE_CODE + 7.0f
	&& GpuGroundLook::PEAK_STRIP_KIND < GpuSurfaceLook::PAVE_CODE,
	"PEAK_STRIP_KIND (30) lies between SHORE_EXTRA_PIECE_CODE (22 .. 29) and PAVE_CODE (32)");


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


/// The field from the bits, for the rows that changed and those within reach of them: R the nearness of Tiberium (tibfield.h);
/// G, B and A hold each cell's own class shares. Nearness is recomputed only when Tiberium bits (bit 0) actually changed.
static void Tib_Build_Field(void)
{
	int const n = FIELD_N;
	if (_TibRows[1] < _TibRows[0]) {
		return;
	}
	int up0 = _TibRows[0];
	int up1 = _TibRows[1];
	double const freeze_now = _IceFreezeStart.empty() ? 0.0 : RenderInterp::Game_Seconds();
	for (size_t i = size_t(_TibRows[0]) * size_t(n); i < size_t(_TibRows[1] + 1) * size_t(n); ++i) {
		int const gclass = std::min(int((_TibBits[i] >> 1) & 15u), int(GROUND_CLASS_COUNT) - 1);
		int const tone = int(_TibBits[i] >> 5);
		uint8_t * px = &_TibField[i * 4u];
		px[1] = (tone == TONE_PLAIN) ? uint8_t(255) : uint8_t(std::clamp(GpuGroundLook::CLASSES[gclass].Plain, 0.0f, 1.0f) * 255.0f + 0.5f);
		// B: 1 on ice in the snow theatre (progressively blended on newly frozen tiles); elsewhere the cell's grass share.
		uint8_t ice_byte = (gclass == GROUND_ICE || gclass == GROUND_ICE_CRACKED) ? uint8_t(255)
			: uint8_t(std::clamp(GpuGroundLook::CLASSES[gclass].Grass, 0.0f, 1.0f) * 255.0f + 0.5f);
		if (gclass == GROUND_ICE && !_IceFreezeStart.empty()) {
			uint32_t const key = (uint32_t(i / size_t(n)) << 16) | uint32_t(i % size_t(n));
			auto const it = _IceFreezeStart.find(key);
			if (it != _IceFreezeStart.end() && freeze_now >= it->second) {
				float const t = float(std::clamp((freeze_now - it->second) / ICE_FORM_SECONDS, 0.0, 1.0));
				float const s = t * t * (3.0f - 2.0f * t);
				ice_byte = uint8_t(std::clamp(s * 255.0f, 0.0f, 255.0f) + 0.5f);
			}
		}
		px[2] = ice_byte;
		px[3] = (gclass == GROUND_ICE_CRACKED) ? uint8_t(255) : uint8_t(0);
	}
	if (_TibNearRows[1] >= _TibNearRows[0]) {
		int ny0, ny1;
		TibField::Reached_Rows(n, GpuGroundLook::TIB_REACH, _TibNearRows[0], _TibNearRows[1], ny0, ny1);
		TibField::Nearness(_TibBits.data(), _TibField.data(), n, GpuGroundLook::TIB_REACH, ny0, ny1);
		up0 = std::min(up0, ny0);
		up1 = std::max(up1, ny1);
		_TibNearRows[0] = INT_MAX;
		_TibNearRows[1] = INT_MIN;
	}
	_TibRows[0] = INT_MAX;
	_TibRows[1] = INT_MIN;
	_TibUploadRows[0] = std::min(_TibUploadRows[0], up0);
	_TibUploadRows[1] = std::max(_TibUploadRows[1], up1);
}


/// Updates only the ice-opacity B channel of actively refreezing cells without recomputing Tiberium nearness
/// or merging distant rows into one broad dirty interval.
static void Ice_Update_Fade_Opacity(void)
{
	if (_IceFreezeStart.empty() || _TibField.empty() || _TibBits.empty()) {
		return;
	}
	int const n = FIELD_N;
	double const now_sec = RenderInterp::Game_Seconds();
	for (auto it = _IceFreezeStart.begin(); it != _IceFreezeStart.end();) {
		int const iy = int(it->first >> 16);
		int const ix = int(it->first & 0xFFFFu);
		if (ix < 0 || ix >= n || iy < 0 || iy >= n) {
			it = _IceFreezeStart.erase(it);
			continue;
		}
		size_t const idx = size_t(iy) * size_t(n) + size_t(ix);
		int const gclass = std::min(int((_TibBits[idx] >> 1) & 15u), int(GROUND_CLASS_COUNT) - 1);
		if (gclass != GROUND_ICE) {
			it = _IceFreezeStart.erase(it);
			continue;
		}
		bool const done = (now_sec < it->second || now_sec - it->second >= ICE_FORM_SECONDS);
		uint8_t ice_byte = uint8_t(255);
		if (!done) {
			float const t = float(std::clamp((now_sec - it->second) / ICE_FORM_SECONDS, 0.0, 1.0));
			float const s = t * t * (3.0f - 2.0f * t);
			ice_byte = uint8_t(std::clamp(s * 255.0f, 0.0f, 255.0f) + 0.5f);
		}
		if (_TibField[idx * 4u + 2u] != ice_byte) {
			_TibField[idx * 4u + 2u] = ice_byte;
			_IceFadeUploadRows.push_back(iy);
		}
		if (done) {
			it = _IceFreezeStart.erase(it);
		} else {
			++it;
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
		_TibMapped.assign(count, 0);
		_TibRevealDue.assign(size_t(n), 0);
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
	unsigned const painted = Lat_Painted(snow);
	bool const clear_grass = (Scen != nullptr && Theater_Traits(Scen->Theater).IsClearGrass);
	if (snow != _TibSnow || painted != _TibPainted || clear_grass != _TibClearGrass) {
		_TibSnow = snow;
		_TibPainted = painted;
		_TibClearGrass = clear_grass;
		_TibFull = true;
	}
	_LatCover.Set_Painted(painted);
	_LatCover.Set_Beaches(_LatBeaches);
	_TibFrame = frame_number;
	if (_TibFull) {
		_IceFreezeStart.clear();
		_IcePictures.Reset(_TibSnow ? count : 0);
		_Lake.Reset(_TibSnow ? n : 0);
		// The tile art may be another theatre's or reloaded: every piece is measured again.
		_LatPieces.clear();
		_LatStandIns.clear();
		_LatFringeValid = false;
		_LatMasks.assign(size_t(LatBlend::MASK_W) * size_t(LatBlend::MASK_H), uint8_t(255));
		_LatMaskNext = 1;
		_LatMaskDirty = true;
		std::fill(std::begin(_LatCountsValid), std::end(_LatCountsValid), false);
		std::memset(_LatScoresValid, 0, sizeof(_LatScoresValid));
		if (_LatBeaches) {
			_LatSeen.assign(size_t(n) * size_t(n), uint16_t(0));
		}
		for (int y = 0; y < n; ++y) {
			Tib_Scan_Row(y);
			if (_LatScanFor) {
				Lat_Scan_Row(y);
			}
		}
		// A shore asks for the rows below it, which the first scan had not seen yet.
		for (int y = 0; _LatScanFor && _LatBeaches && y < n; ++y) {
			Lat_Scan_Row(y);
		}
		if (_LatScanFor) {
			Lat_Slope_Near_Row(n - 1);	// The last row's slope bits, now that every row is read.
			_LatScanRows[0] = 0;
			_LatScanRows[1] = n - 1;
		}
		_TibFull = false;
		++_TibReads;
		_TibDirty = true;
		_TibRows[0] = 0;
		_TibRows[1] = n - 1;
		_TibNearRows[0] = 0;
		_TibNearRows[1] = n - 1;
		_IceDirtyRows[0] = INT_MAX;
		_IceDirtyRows[1] = INT_MIN;
		_DeformDirtyRows[0] = INT_MAX;
		_DeformDirtyRows[1] = INT_MIN;
		_IceFadeUploadRows.clear();
		_TibLastBuild = -1000;
	} else {
		bool immediate = false;
		// Revealed crystals and their ground cover belong in the same picture.
		for (int y = 0; y < n; ++y) {
			if (!_TibRevealDue[y]) continue;
			if (size_t(y) < _GrowthDue.size()) _GrowthDue[y] |= 2u;
			if (Tib_Scan_Row(y)) {
				_TibDirty = immediate = true;
				_TibRows[0] = std::min(_TibRows[0], y);
				_TibRows[1] = std::max(_TibRows[1], y);
			}
		}
		if (_IceDirtyRows[1] >= _IceDirtyRows[0]) {
			int const iy0 = std::clamp(_IceDirtyRows[0], 0, n - 1);
			int const iy1 = std::clamp(_IceDirtyRows[1], 0, n - 1);
			for (int y = iy0; y <= iy1; ++y) {
				if (Tib_Scan_Row(y)) {
					_TibDirty = true;
					immediate = true;
					if (size_t(y) < _GrowthDue.size()) {
						_GrowthDue[y] |= 1u;
					}
					_TibRows[0] = std::min(_TibRows[0], y);
					_TibRows[1] = std::max(_TibRows[1], y);
				}
			}
			_IceDirtyRows[0] = INT_MAX;
			_IceDirtyRows[1] = INT_MIN;
		}
		if (_DeformDirtyRows[1] >= _DeformDirtyRows[0]) {
			int const dy0 = std::clamp(_DeformDirtyRows[0], 0, n - 1);
			int const dy1 = std::clamp(_DeformDirtyRows[1], 0, n - 1);
			for (int y = dy0; y <= dy1; ++y) {
				if (Tib_Scan_Row(y)) {
					_TibDirty = true;
					immediate = true;
					_TibRows[0] = std::min(_TibRows[0], y);
					_TibRows[1] = std::max(_TibRows[1], y);
				}
				if (size_t(y) < _GrowthDue.size()) {
					_GrowthDue[y] |= 1u;
				}
				if (_LatScanFor) {
					Lat_Scan_Row(y);
				}
			}
			if (_LatScanFor) {
				Lat_Slope_Near_Row(dy1);
			}
			_DeformDirtyRows[0] = INT_MAX;
			_DeformDirtyRows[1] = INT_MIN;
		}
		for (int k = 0; k < GpuGroundLook::TIB_ROWS_PER_FRAME; ++k) {
			int const y = _TibScan;
			_TibScan = (_TibScan + 1) % n;
			if (!_TibRevealDue[y] && Tib_Scan_Row(y)) {
				_TibDirty = true;
				if (size_t(y) < _GrowthDue.size()) {
					_GrowthDue[y] |= 1u;
				}
				_TibRows[0] = std::min(_TibRows[0], y);
				_TibRows[1] = std::max(_TibRows[1], y);
			}
		}
		// The ground groups change only when the map's tiles do: a slower sweep is enough.
		for (int k = 0; _LatScanFor && k < GpuGroundLook::BLEND_ROWS_PER_FRAME; ++k) {
			Lat_Scan_Row(_LatScan);
			_LatScan = (_LatScan + 1) % n;
			_LatScanPass += (_LatScan == 0) ? 1u : 0u;
		}
		if (immediate) {
			_TibLastBuild = frame_number - GpuGroundLook::TIB_MIN_FRAMES;
		}
	}
	std::fill(_TibRevealDue.begin(), _TibRevealDue.end(), uint8_t(0));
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
	Ice_Update_Fade_Opacity();
	if (!_IcePictures.Changes.empty()) {
		std::vector<size_t> feet;
		_IcePictures.Step(RenderInterp::Game_Seconds(), [&feet](size_t i, IcePictures::Change const & c) {
			for (int y = -1; y <= 1; ++y) {
				for (int x = -1; x <= 1; ++x) {
					int const col = int(i % FIELD_N) + x;
					int const row = int(i / FIELD_N) + y;
					if (col >= 0 && col < FIELD_N && row >= 0 && row < FIELD_N) {
						size_t const k = size_t(row) * FIELD_N + col;
						uint8_t const type = _Lake.Pixels[k].Picture;
						if (type == LakeIce::FOOT || (type >= LakeIce::INLET && type < LakeIce::INLET + 16)) {
							feet.push_back(k);
						}
					}
				}
			}
			int const from = c.From - IcePictures::Base(c.From);
			int const to = c.To - IcePictures::Base(c.To);
			_Lake.Set(i, int(i / size_t(FIELD_N)), LakeIce::Mix(LakeIce::Ice(from), LakeIce::Ice(to), c.Share));
			if (from < ICE_EDGE && to < ICE_EDGE && (from == ICE_CRACKED || to == ICE_CRACKED)) {
				// The reflections read the cracked share independently of the picture.
				uint8_t & a = _TibField[i * 4u + 3u];
				uint8_t const crack = uint8_t(255.0f * (to == ICE_CRACKED ? c.Share : 1.0f - c.Share) + 0.5f);
				if (a != crack) {
					a = crack;
					_IceFadeUploadRows.push_back(int(i / size_t(FIELD_N)));
				}
			}
		});
		// Read the neighbours once the frame's fade fractions are all current.
		for (size_t k : feet) {
			int const y = int(k / FIELD_N);
			_Lake.Set(k, y, Lake_Picture(Cell(int(k % FIELD_N), y), -1));
		}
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
			// A bog and a creek hold their water already.
			bool const is_wet = _SheetsOn && (CreekSet::Is_Running(int(cc.ITType), cc.SubTile) || (cc.ITType >= IsometricTileTypeClass::SwampPatchSet
				&& cc.ITType < IsometricTileTypeClass::SwampPatchSet + IsometricTileTypeClass::SwampPatchCount));
			if (cc.Ramp == 0 && !is_wet && cc.Land_Type() != LAND_WATER && (_TibBits[i] & 1u) == 0) {
				int const gclass = int((_TibBits[i] >> 1) & 15u);
				if (gclass == GROUND_CLEAR || gclass == GROUND_PLAIN || gclass == GROUND_ROUGH || gclass == GROUND_LAT_ROUGH) {
					kind = RainPool::KIND_GROUND;
				} else if (gclass == GROUND_NONE && (cc.Is_Tile_Dirt_Road() || cc.Is_Tile_Footpath())) {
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
	if (_PoolDirtyRows[1] >= _PoolDirtyRows[0]) {
		int const py0 = std::clamp(_PoolDirtyRows[0], 0, n - 1);
		int const py1 = std::clamp(_PoolDirtyRows[1], 0, n - 1);
		for (int y = py0; y <= py1; ++y) {
			Pool_Scan_Row(y);
		}
		_PoolDirtyRows[0] = INT_MAX;
		_PoolDirtyRows[1] = INT_MIN;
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
	if (!open || atlas_x >= LatBlend::ATLAS_LIMIT || atlas_y >= _TileAtlasRows) {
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
	if (_LatField.empty() || x < 0 || y < 0 || x >= FIELD_N || y >= FIELD_N || box_x >= LatBlend::ATLAS_LIMIT || box_y >= _TileAtlasRows) {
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


/// With ground of sheets the field holds a cell's level and ramp type (r: 1 + 32 * level + ramp, 0 for a cell without a tile), for the light of its slopes.
/// In the other channels store the flat diamond's ground map position and water type for the adjoining bank.
/// Type 0 leaves a neighbour alone, 1 is dry, 2 is open water and 3 has a water mask.
static void Lat_Set_Rise(int x, int y, int level, int ramp, int * box, int water = 0, int map_x = 0, int map_y = 0)
{
	if (_LatField.empty() || x < 0 || y < 0 || x >= FIELD_N || y >= FIELD_N) {
		return;
	}
	uint16_t * const px = &_LatField[(size_t(x) + size_t(y) * size_t(FIELD_N)) * 4u];
	uint16_t const now = (level < 0) ? uint16_t(0) : uint16_t(1 + 32 * std::min(level, 30) + std::clamp(ramp, 0, 20));
	if (px[0] != now || px[1] != map_x || px[2] != map_y || px[3] != water) {
		px[0] = now;
		px[1] = uint16_t(map_x);
		px[2] = uint16_t(map_y);
		px[3] = uint16_t(water);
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
	bool const in_sheets = _SheetsOn && bgfx::isValid(_SheetNoiseTex);
	if (!in_sheets && !bgfx::isValid(_LatFieldTex)) {
		_LatFieldTex = bgfx::createTexture2D(uint16_t(FIELD_N), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::RGBA16,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_LatUploadAll = true;
	}
	if (!in_sheets && !bgfx::isValid(_LatFieldTex)) {
		return;
	}
	if (in_sheets != _LatInSheets) {
		_LatInSheets = in_sheets;
		_LatUploadAll = true;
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
	if (in_sheets) {
		// Two texels a cell: the level with the ramp and the type, then the place of the ground map (Lat_Set_Rise).
		uint8_t * out = mem->data;
		for (int y = y0; y <= y1; ++y) {
			for (int x = x0; x <= x1; ++x, out += 8) {
				uint16_t const * const px = &_LatField[(size_t(x) + size_t(y) * size_t(FIELD_N)) * 4u];
				uint16_t const words[4] = { px[0], px[3], px[1], px[2] };
				std::memcpy(out, words, sizeof(words));
			}
		}
		bgfx::updateTexture2D(_SheetNoiseTex, 0, 0, uint16_t(2 * FIELD_N + 2 * x0), uint16_t(3 * FIELD_N + y0), uint16_t(2 * w), uint16_t(h), mem);
		return;
	}
	for (int y = 0; y < h; ++y) {
		std::memcpy(mem->data + size_t(y) * size_t(w) * 8u, &_LatField[(size_t(x0) + size_t(y0 + y) * size_t(FIELD_N)) * 4u], size_t(w) * 8u);
	}
	bgfx::updateTexture2D(_LatFieldTex, 0, 0, uint16_t(x0), uint16_t(y0), uint16_t(w), uint16_t(h), mem);
}


/// Uploads the share masks when a piece was added and the rows of the fine and wide fields that changed since the last upload.
static void Lat_Upload_Cover(void)
{
	if (_LatMaskDirty && bgfx::isValid(_CellHeightTex) && !_LatMasks.empty()) {
		bgfx::updateTexture2D(_CellHeightTex, 0, 0, uint16_t(HdTerrain::Lat_Mask_Atlas_X(FIELD_N)), uint16_t(HdTerrain::LAT_MASK_ATLAS_Y),
			uint16_t(LatBlend::MASK_W), uint16_t(LatBlend::MASK_H),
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


// Sends rows of a square of the ground field to its texture, and to its copy for the ground of sheets.
static void Tib_Send_Rows(int square, int y0, int rows, uint8_t const * pixels)
{
	uint32_t const bytes = uint32_t(rows) * uint32_t(FIELD_N) * 4u;
	bgfx::updateTexture2D(_TibFieldTex, 0, 0, uint16_t(square * FIELD_N), uint16_t(y0), uint16_t(FIELD_N), uint16_t(rows), bgfx::copy(pixels, bytes));
	if (bgfx::isValid(_SheetNoiseTex)) {
		bgfx::updateTexture2D(_SheetNoiseTex, 0, 0, uint16_t(square * FIELD_N), uint16_t(3 * FIELD_N + y0), uint16_t(FIELD_N), uint16_t(rows), bgfx::copy(pixels, bytes));
	}
}


static void Tib_Upload_Field(void)
{
	bool const var_rows = _VarUploadRows[1] >= _VarUploadRows[0];
	bool const ice_rows = !_IceFadeUploadRows.empty();
	if ((!_TibUpload && !var_rows && !ice_rows) || _TibField.empty()) {
		return;
	}
	if (!bgfx::isValid(_TibFieldTex)) {
		// Two squares side by side: the class shares, then the macro drift.
		_TibFieldTex = bgfx::createTexture2D(uint16_t(FIELD_N * 2), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_TibUpload = true;
		_TibUploadRows[0] = 0;
		_TibUploadRows[1] = FIELD_N - 1;
		_VarUploadRows[0] = 0;
		_VarUploadRows[1] = FIELD_N - 1;
		_IceFadeUploadRows.clear();
	}
	if (bgfx::isValid(_TibFieldTex)) {
		int uploaded_y0 = INT_MAX;
		int uploaded_y1 = INT_MIN;
		if (_TibUpload) {
			if (_TibUploadRows[1] >= _TibUploadRows[0]) {
				int const y0 = _TibUploadRows[0];
				int const rows = _TibUploadRows[1] - y0 + 1;
				Tib_Send_Rows(0, y0, rows, &_TibField[size_t(y0) * size_t(FIELD_N) * 4u]);
				uploaded_y0 = y0;
				uploaded_y1 = _TibUploadRows[1];
			}
			_TibUpload = false;
			_TibUploadRows[0] = INT_MAX;
			_TibUploadRows[1] = INT_MIN;
		}
		if (!_IceFadeUploadRows.empty()) {
			std::sort(_IceFadeUploadRows.begin(), _IceFadeUploadRows.end());
			_IceFadeUploadRows.erase(std::unique(_IceFadeUploadRows.begin(), _IceFadeUploadRows.end()), _IceFadeUploadRows.end());
			int span_y0 = -1;
			int span_y1 = -1;
			auto flush_span = [&](void) {
				if (span_y0 >= 0 && span_y1 >= span_y0) {
					int const rows = span_y1 - span_y0 + 1;
					Tib_Send_Rows(0, span_y0, rows, &_TibField[size_t(span_y0) * size_t(FIELD_N) * 4u]);
				}
				span_y0 = -1;
				span_y1 = -1;
			};
			for (int const y : _IceFadeUploadRows) {
				if (y < 0 || y >= FIELD_N || (y >= uploaded_y0 && y <= uploaded_y1)) {
					continue;
				}
				if (span_y0 < 0) {
					span_y0 = span_y1 = y;
				} else if (y == span_y1 + 1) {
					span_y1 = y;
				} else {
					flush_span();
					span_y0 = span_y1 = y;
				}
			}
			flush_span();
			_IceFadeUploadRows.clear();
		}
		if (_VarUploadRows[1] >= _VarUploadRows[0] && !_VarField.empty()) {
			int const y0 = _VarUploadRows[0];
			int const rows = _VarUploadRows[1] - y0 + 1;
			Tib_Send_Rows(1, y0, rows, &_VarField[size_t(y0) * size_t(FIELD_N) * 4u]);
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
 * Recomputed only around cells whose occluder value changed (aofield.h).
 * Stored 0..1 in an R8 texture, one texel a cell; the terrain shader applies AO_MAX x smoothstep(0,
 * AO_HI, ao) to ground that is not water. Nothing under shroud contributes (height 0 there and
 * the shroud covers it); fogged structures do not count, so nothing hidden is outlined.
 */
static AoField::Field _Ao;
static bgfx::TextureHandle _AoFieldTex = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _AoFieldSampler = BGFX_INVALID_HANDLE;	// s_aoField.
static bgfx::UniformHandle _MatGroundParams = BGFX_INVALID_HANDLE;	// u_matGround[2].
static bgfx::UniformHandle _RampParams = BGFX_INVALID_HANDLE;		// u_ramp[21].
static bool _AoReady = false;

static void Ao_Update_Field(void)
{
	namespace ML = GpuMaterialLook;
	int const N = FIELD_N;
	uint16_t const * occ = GpuLight_Occluders();
	if (occ == nullptr || !GpuLight_Get_Occluder_Texture(nullptr)) {	// Filled at least once.
		return;
	}
	bool const first = _Ao.N != N;
	int rect[4] = { 0, 0, 0, 0 };
	if (!GpuLight_Take_Occluders_Changed(GPU_LIGHT_OCC_AO, rect) && !first) {
		return;
	}
	int box[4];
	if (!AoField::Update(_Ao, occ, N, rect, ML::AO_STEPS, ML::AO_RISE, 1.0f / GPU_LIGHT_OCC_SCALE, box)) {
		return;
	}
	if (!bgfx::isValid(_AoFieldTex)) {
		_AoFieldTex = bgfx::createTexture2D(uint16_t(N), uint16_t(N), false, 1, bgfx::TextureFormat::R8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_AoReady = false;
	}
	if (bgfx::isValid(_AoFieldTex)) {
		int const w = (first || !_AoReady) ? N : (box[2] - box[0] + 1);
		int const h = (first || !_AoReady) ? N : (box[3] - box[1] + 1);
		int const ux = (first || !_AoReady) ? 0 : box[0];
		int const uy = (first || !_AoReady) ? 0 : box[1];
		bgfx::Memory const * mem = bgfx::alloc(uint32_t(w * h));
		for (int y = 0; y < h; ++y) {
			std::memcpy(mem->data + size_t(y) * w, _Ao.Out.data() + size_t(uy + y) * N + size_t(ux), size_t(w));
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
static bool _GroundRefDirty = true;
static int _ContactPend[4] = { 0, 0, 0, 0 };		// Cells x0, y0, x1, y1 (exclusive) waiting for the bake.
static bool _ContactReady = false;
static std::vector<uint8_t> _WallModels;
static int _WallModelDirty[4] = { INT_MAX, INT_MAX, INT_MIN, INT_MIN };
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
	bool const ao = _Ao.N == N;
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
				float const top = float(_Ao.Out[size_t(ya) * N + xa]) * (1.0f - fx) + float(_Ao.Out[size_t(ya) * N + xb]) * fx;
				float const bot = float(_Ao.Out[size_t(yb) * N + xa]) * (1.0f - fx) + float(_Ao.Out[size_t(yb) * N + xb]) * fx;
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
	uint16_t const * relief = GpuTerrain_Sun_Relief();
	bool const all = _Contact.Cells != N;		// First use, or after a release: every cell.
	if (all) {
		CF::Resize(_Contact, N);
	}
	if (!bgfx::isValid(_ContactTex)) {
		_ContactTex = bgfx::createTexture2D(uint16_t(N * CF::TEXELS), uint16_t(N * CF::TEXELS), false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_GroundRefDirty = true;
		_ContactReady = false;
	}
	// A new game or a load: the whole field again before it is shown.
	if (frame < _ContactFrame) {
		_ContactReady = false;
		std::fill(_WallModels.begin(), _WallModels.end(), uint8_t(0));
		_WallModelDirty[0] = INT_MAX;
		_WallModelDirty[1] = INT_MAX;
		_WallModelDirty[2] = INT_MIN;
		_WallModelDirty[3] = INT_MIN;
	}
	_ContactFrame = frame;
	int ch[4] = { 0, 0, N, N };
	bool changed = GpuLight_Take_Occluders_Changed(GPU_LIGHT_OCC_CONTACT, ch);
	if (_WallModelDirty[0] < _WallModelDirty[2] && _WallModelDirty[1] < _WallModelDirty[3]) {
		int const wx0 = std::clamp(_WallModelDirty[0], 0, N);
		int const wy0 = std::clamp(_WallModelDirty[1], 0, N);
		int const wx1 = std::clamp(_WallModelDirty[2], 0, N);
		int const wy1 = std::clamp(_WallModelDirty[3], 0, N);
		if (wx0 < wx1 && wy0 < wy1) {
			if (changed) {
				ch[0] = std::min(ch[0], wx0);
				ch[1] = std::min(ch[1], wy0);
				ch[2] = std::max(ch[2], wx1);
				ch[3] = std::max(ch[3], wy1);
			} else {
				ch[0] = wx0;
				ch[1] = wy0;
				ch[2] = wx1;
				ch[3] = wy1;
				changed = true;
			}
		}
		_WallModelDirty[0] = INT_MAX;
		_WallModelDirty[1] = INT_MAX;
		_WallModelDirty[2] = INT_MIN;
		_WallModelDirty[3] = INT_MIN;
	}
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
				if (ci < _WallModels.size() && _WallModels[ci]) {
					bool const has_wall_overlay = in && Map[c].Overlay != OVERLAY_NONE && OverlayTypes[Map[c].Overlay]->IsWall;
					if (!has_wall_overlay) {
						_WallModels[ci] = 0;
					}
				}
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
				// A mountain's rock is no structure: its pictures hold the shade at its foot.
				uint16_t const bare = std::max(gnd[ci], RockRise::Unmarked(relief[ci]));
				if (low[ci] > 0 && (ci >= _WallModels.size() || !_WallModels[ci])) {
					kind = CF::KIND_WALL;
					raise = low[ci];
				} else if (occ[ci] > bare + uint16_t(CF::CODE)) {
					kind = CF::KIND_BODY;
					raise = uint16_t(occ[ci] - bare);
				}
				_Contact.Kind[ci] = in ? kind : CF::KIND_GROUND;
				_Contact.Raise[ci] = in ? raise : 0;
			}
		}
		// What casts changes up to a cell round (the cliff test looks across the border).
		CF::Occluders(_Contact, std::max(0, ch[0] - 1), std::max(0, ch[1] - 1), std::min(N - 1, ch[2]), std::min(N - 1, ch[3]));
		// _GroundRefTex is only read in ContactDebug=1; mark dirty and upload lazily there.
		_GroundRefDirty = true;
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
	if (debug == 1) {
		namespace CF = ContactField;
		int const n = _Contact.Cells;
		int const side = CF::Side(_Contact);
		if (n > 0 && _Contact.Ground.size() == size_t(side) * size_t(side)) {
			if (!bgfx::isValid(_GroundRefTex)) {
				_GroundRefTex = bgfx::createTexture2D(uint16_t(side), uint16_t(side), false, 1, bgfx::TextureFormat::R16,
					BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
				_GroundRefDirty = true;
			}
			if (bgfx::isValid(_GroundRefTex) && _GroundRefDirty) {
				bgfx::Memory const * mem = bgfx::alloc(uint32_t(side) * uint32_t(side) * 2u);
				uint16_t * dst = reinterpret_cast<uint16_t *>(mem->data);
				for (size_t i = 0; i < _Contact.Ground.size(); ++i) {
					uint16_t const g = _Contact.Ground[i];
					dst[i] = (g == CF::VOID_CODE) ? 0 : g;
				}
				bgfx::updateTexture2D(_GroundRefTex, 0, 0, 0, 0, uint16_t(side), uint16_t(side), mem);
				_GroundRefDirty = false;
			}
		}
		if (bgfx::isValid(_GroundRefTex)) {
			return _GroundRefTex;
		}
	}
	return _ContactTex;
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
static int Ground_Class_Keyed(IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index, bool clear_grass)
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
		return Ground_Class_Keyed(IsometricTileTypes[as], 0, snow, as, clear_grass);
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
	if (in_set(IsometricTileTypeClass::ClearTile)) return (!snow && clear_grass) ? GROUND_GREEN : GROUND_CLEAR;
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
static int Ground_Class(IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index, bool clear_grass)
{
	int const keyed = Ground_Class_Keyed(tile, subtile, snow, tile_index, clear_grass);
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
static bool _TileKindsClearGrass = false;

/// The kept answers for a cell's tile index and subtile, or null: no row yet and may_create is false, or the
/// subtile is out of range.
static TileKind * Tile_Kind_Of(int tile_index, int subtile, bool snow, bool may_create, bool clear_grass = false)
{
	if (subtile < 0 || subtile >= TILE_KIND_SUBTILES) {
		return nullptr;
	}
	int const count = IsometricTileTypes.Count();
	size_t const row = size_t((tile_index >= 0 && tile_index < count) ? tile_index : count);
	if (_TileKindsSnow != snow || _TileKindsClearGrass != clear_grass || _TileKinds.size() != size_t(count) + 1u) {
		if (!may_create) {
			return nullptr;
		}
		MAIN_THREAD_ASSERT("GpuTerrain::Tile_Kind_Of insert");
		_TileKinds.clear();
		_TileKinds.resize(size_t(count) + 1u);
		_TileKindsSnow = snow;
		_TileKindsClearGrass = clear_grass;
	}
	if (_TileKinds[row] == nullptr) {
		if (!may_create) {
			return nullptr;
		}
		MAIN_THREAD_ASSERT("GpuTerrain::Tile_Kind_Of insert");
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
	bool const dirt = cc.Is_Tile_Dirt_Road() || cc.Is_Tile_Footpath()
		|| (dirt_slopes != ISOTILE_INVALID && cc.ITType >= dirt_slopes && cc.ITType < dirt_slopes + 8);
	int const sb = tile->TileSetBaseID;
	auto in_set = [sb](IsometricTileType t) { return t != ISOTILE_INVALID && sb == int(t); };
	bool const bridge_road = (in_set(IsometricTileTypeClass::BridgeSet) || in_set(IsometricTileTypeClass::TrainBridgeSet) || cc.Is_Tile_Narrow_Bridge())
		&& (tile->Land_Type(subtile) == LAND_ROAD);
	bool const tokyo_urban_pave = (Scen != nullptr && Scen->Theater == THEATER_TOKYO)
		&& !water && !dirt && !cc.Is_Tile_Cliff() && land != LAND_WATER && land != LAND_ICE
		&& !tile->IsAllowBuilding;
	paved = (tile->Land_Type(subtile) == LAND_ROAD && !dirt)
		|| Is_Paved_Set(tile)
		|| in_set(IsometricTileTypeClass::ClearToPaveLat)
		|| bridge_road
		|| tokyo_urban_pave;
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

static int Kind_Class(TileKind * kind, TerrainBand * band, IsometricTileTypeClass const * tile, int subtile, bool snow, int tile_index, bool clear_grass = false)
{
	if (kind != nullptr && (kind->Known & KIND_CLASS) != 0) {
		return kind->Class;
	}
	if (band != nullptr) {
		band->Bailed = true;
		return GROUND_NONE;
	}
	int const answer = Ground_Class(tile, subtile, snow, tile_index, clear_grass);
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

/// Share (0..1) of a waterfall cell's art that actually paints falling water or plunge foam rather than dry cliff rock; liquid: of liquid Tiberium.
static float Water_Fall_Mist_Share(CellClass const & cc, bool snow, bool liquid)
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
		float const fl = liquid ? FallMist::Liquid_Likeness(r, g, b) : SunShadow::Fall_Likeness(r, g, b, snow);
		score[p] = (extra || liquid) ? fl : std::max(WaterShore::Art_Water(r, g, b, snow), fl);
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
	int const further = IsometricTileTypeClass::Further_Set(IsometricTileType(tile_index));
	if (further == HalfCliff::FURTHER_BREAKABLE_SLOPES) {
		int const piece = tile_index - HalfCliff::FURTHER_SETS[further].FirstTile;
		return HalfCliff::Is_Breakable_NW_Rim(piece, subtile);
	}
	tile_index = int(IsometricTileTypeClass::Plain_Twin(IsometricTileType(tile_index)));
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
	TileKind * const kind = Tile_Kind_Of(tile_index, subtile, snow, true, _TibClearGrass);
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

static bgfx::FrameBufferHandle _FbReveal = BGFX_INVALID_HANDLE;
static bgfx::FrameBufferHandle _FbEffects = BGFX_INVALID_HANDLE;
static int _RtWidth = 0;
static int _RtHeight = 0;
static int _LogicalRtWidth = 0;
static int _LogicalRtHeight = 0;
static int _WorldSupersample = 1;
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
static int _PaletteLutBands[COLOUR_MODES] = { 0, 0 };
static int _BandSmoothLevels = 0;
static std::vector<uint32_t> _TrueColourScratch;

static GpuTerrainView _CurrentView = {};
static std::vector<TerrainInstance> _TerrainInstances;
static std::vector<TerrainInstance> _TerrainWaterInstances;
static std::vector<TerrainInstance> _TerrainWaterPinnedInstances;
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

static bgfx::ProgramHandle Create_Terrain_Mesh_Program(
	uint8_t const * fdxbc, uint32_t fdxbc_size, char const * dxbc_name,
	uint8_t const * fdxil, uint32_t fdxil_size, char const * dxil_name,
	uint8_t const * fspv, uint32_t fspv_size, char const * spv_name)
{
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE && OPENTS_GPU_TERRAIN_MESH_SHADER
	bgfx::ShaderHandle vsh = BGFX_INVALID_HANDLE;
	bgfx::ShaderHandle fsh = BGFX_INVALID_HANDLE;
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11:
			vsh = Create_Shader_From_Memory(vs_gputerrain_mesh_dxbc, sizeof(vs_gputerrain_mesh_dxbc), "vs_gputerrain_mesh_dxbc");
			fsh = Create_Shader_From_Memory(fdxbc, fdxbc_size, dxbc_name);
			break;
		case bgfx::RendererType::Direct3D12:
			vsh = Create_Shader_From_Memory(vs_gputerrain_mesh_dxil, sizeof(vs_gputerrain_mesh_dxil), "vs_gputerrain_mesh_dxil");
			fsh = Create_Shader_From_Memory(fdxil, fdxil_size, dxil_name);
			break;
		case bgfx::RendererType::Vulkan:
			vsh = Create_Shader_From_Memory(vs_gputerrain_mesh_spv, sizeof(vs_gputerrain_mesh_spv), "vs_gputerrain_mesh_spv");
			fsh = Create_Shader_From_Memory(fspv, fspv_size, spv_name);
			break;
		default:
			break;
	}
	if (!bgfx::isValid(vsh) || !bgfx::isValid(fsh)) {
		if (bgfx::isValid(vsh)) bgfx::destroy(vsh);
		if (bgfx::isValid(fsh)) bgfx::destroy(fsh);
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

// Normalized depth, colour and light reads share the entire native extent. Keep recent zoom buckets intact.
struct WorldTargetBucket
{
	int Width = 0;
	int Height = 0;
	bgfx::FrameBufferHandle Light = BGFX_INVALID_HANDLE;
	bgfx::FrameBufferHandle World = BGFX_INVALID_HANDLE;
	bgfx::FrameBufferHandle Geom = BGFX_INVALID_HANDLE;
	bgfx::FrameBufferHandle Material = BGFX_INVALID_HANDLE;
	bgfx::FrameBufferHandle Reveal = BGFX_INVALID_HANDLE;
	bgfx::FrameBufferHandle Effects = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle LightTex = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle ColorTex = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle DepthTex = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle GeomTex = BGFX_INVALID_HANDLE;
	bool Sampleable = false;

	void Exchange(void)
	{
		ZoomDetail_Forget_Target();
		std::swap(Width, _RtWidth);
		std::swap(Height, _RtHeight);
		std::swap(Light, _FbLight);
		std::swap(World, _FbWorld);
		std::swap(Geom, _FbWorldGeom);
		std::swap(Material, _FbMaterial);
		std::swap(Reveal, _FbReveal);
		std::swap(Effects, _FbEffects);
		std::swap(LightTex, _RtLight);
		std::swap(ColorTex, _RtWorldColor);
		std::swap(DepthTex, _RtWorldDepth);
		std::swap(GeomTex, _RtWorldGeom);
		std::swap(Sampleable, _RtWorldDepthSampleable);
		_WorldReady = false;
	}
};


static WorldTargetBucket _SpareWorlds[3]; // Most recently used first.


static void Destroy_Target_Bucket(WorldTargetBucket & bucket)
{
	if (bgfx::isValid(bucket.Effects)) {
		bgfx::destroy(bucket.Effects);
	}
	if (bgfx::isValid(bucket.Reveal)) {
		bgfx::TextureHandle const rev_depth = bgfx::getTexture(bucket.Reveal, 1);
		if (bgfx::isValid(rev_depth)) {
			g_bgfxHooks.Pre_Free_Texture(rev_depth.idx);
		}
		bgfx::destroy(bucket.Reveal);
	}
	if (bgfx::isValid(bucket.LightTex)) {
		g_bgfxHooks.Pre_Free_Texture(bucket.LightTex.idx);
	}
	if (bgfx::isValid(bucket.Light)) {
		bgfx::destroy(bucket.Light);
	} else if (bgfx::isValid(bucket.LightTex)) {
		bgfx::destroy(bucket.LightTex);
	}
	// Release non-owning framebuffers before the world colour and depth they share.
	if (bgfx::isValid(bucket.Material)) {
		bgfx::destroy(bucket.Material);
	}
	if (bgfx::isValid(bucket.Geom)) {
		bgfx::destroy(bucket.Geom);
	}
	if (bgfx::isValid(bucket.GeomTex)) {
		g_bgfxHooks.Pre_Free_Texture(bucket.GeomTex.idx);
		bgfx::destroy(bucket.GeomTex);
	}
	if (bgfx::isValid(bucket.ColorTex)) {
		g_bgfxHooks.Pre_Free_Texture(bucket.ColorTex.idx);
	}
	if (bgfx::isValid(bucket.DepthTex)) {
		g_bgfxHooks.Pre_Free_Texture(bucket.DepthTex.idx);
	}
	if (bgfx::isValid(bucket.World)) {
		bgfx::destroy(bucket.World);
	} else {
		// Allocation may have failed before the framebuffer took ownership.
		if (bgfx::isValid(bucket.ColorTex)) {
			bgfx::destroy(bucket.ColorTex);
		}
		if (bgfx::isValid(bucket.DepthTex)) {
			bgfx::destroy(bucket.DepthTex);
		}
	}
	bucket = {};
}

static void Destroy_Active_Targets(void)
{
	WorldTargetBucket active;
	active.Exchange();
	Destroy_Target_Bucket(active);
	_RtWorldDepthSampleable = false;
	_LogicalRtWidth = 0;
	_LogicalRtHeight = 0;
	_WorldSupersample = 1;
}

static void Destroy_Spare_Targets(void)
{
	for (auto & spare : _SpareWorlds) {
		Destroy_Target_Bucket(spare);
	}
}

static void Destroy_Render_Targets(void)
{
	Destroy_Active_Targets();
	Destroy_Spare_Targets();
}


static bool Create_Render_Targets(int width, int height)
{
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

static bool Ensure_Render_Targets(int width, int height)
{
	if (width <= 0 || height <= 0) {
		return false;
	}
	if (_RtWidth == width && _RtHeight == height && bgfx::isValid(_FbLight) && bgfx::isValid(_FbWorld)) {
		return true;
	}

	// With placed target heaps, making a fresh world set is cheap: keep no spare buckets
	// and pre-free the old active targets before creating the new size.
	if (g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed)) {
		Destroy_Render_Targets();
		if (Create_Render_Targets(width, height)) {
			return true;
		}
		Destroy_Active_Targets();
		return false;
	}

	// Limit retained attachments on small adapters and after a resolution change.
	bgfx::Stats const * stats = bgfx::getStats();
	int64_t const eff_max = (stats != nullptr) ? MemStats::Effective_Card_Budget_Signed(stats->gpuMemoryMax) : 0;
	int64_t const budget = (eff_max > 0) ? std::min<int64_t>(512ll << 20, eff_max / 10) : (384ll << 20);
	WorldTargetBucket requested;
	for (auto & spare : _SpareWorlds) {
		if (spare.Width == width && spare.Height == height && bgfx::isValid(spare.World) && bgfx::isValid(spare.Light)) {
			std::swap(requested, spare);
			break;
		}
	}

	// Compact the hit's hole, then evict from the tail before parking the old active.
	size_t count = 0;
	int64_t retained = 0;
	for (auto & spare : _SpareWorlds) {
		if (bgfx::isValid(spare.World)) {
			retained += int64_t(spare.Width) * spare.Height * 20;
			std::swap(_SpareWorlds[count++], spare);
		}
	}
	int64_t const bytes = int64_t(_RtWidth) * _RtHeight * 20;
	bool const keep = bytes <= budget && bgfx::isValid(_FbWorld) && bgfx::isValid(_FbLight);
	WorldTargetBucket previous;
	if (keep) {
		previous.Exchange();
		retained += bytes;
	} else {
		Destroy_Active_Targets();
	}
	while (count && (retained > budget || (keep && count == std::size(_SpareWorlds)))) {
		auto & oldest = _SpareWorlds[--count];
		retained -= int64_t(oldest.Width) * oldest.Height * 20;
		Destroy_Target_Bucket(oldest);
	}
	if (keep) {
		for (size_t i = 0; i <= count; ++i) {
			std::swap(previous, _SpareWorlds[i]);
		}
	}
	if (bgfx::isValid(requested.World)) {
		requested.Exchange();
		return true;
	}

	if (Create_Render_Targets(width, height)) {
		return true;
	}
	Destroy_Active_Targets();
	if (!keep && count == 0) {
		return false;
	}
	Destroy_Spare_Targets();
	if (Create_Render_Targets(width, height)) {
		return true;
	}
	Destroy_Active_Targets();
	return false;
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

static void Update_Ground_Tables_MemStats(void)
{
	int64_t bytes = 0;
	if (bgfx::isValid(_PaletteLutTex)) {
		bytes += HdTerrain::Lut_Texture_Bytes(_PaletteLutBands[0], false);
	}
	if (bgfx::isValid(_PaletteLutTcTex)) {
		bytes += HdTerrain::Lut_Texture_Bytes(_PaletteLutBands[1], true);
	}
	if (bgfx::isValid(_BandRemapTex)) {
		bytes += 256 * 256;
	}
	if (bgfx::isValid(_BandSmoothTex)) {
		bytes += 256 * 256 * 4;
	}
	MemStats::Card[MemStats::GROUND_TABLES].store(bytes, std::memory_order_relaxed);
}

static bgfx::TextureHandle Create_Palette_Lut_Texture(int mode, int bands)
{
	bgfx::TextureFormat::Enum const fmt = (mode == 1) ? bgfx::TextureFormat::BGRA8 : bgfx::TextureFormat::RG8;
	return bgfx::createTexture2D(
		uint16_t(PALETTE_LUT_W), uint16_t(HdTerrain::Lut_Rows_For_Bands(bands)), false, 1, fmt,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
}

static void Upload_Drawer_Slot(int mode, int slot, LightConvertClass const * drawer, uint16_t const * src565, int levels, uint32_t const *& out_tc_row32)
{
	out_tc_row32 = nullptr;
	uint16_t const lut_x = uint16_t((slot % LUT_SLOTS_PER_ROW) * LUT_SLOT_W);
	uint16_t const lut_y = uint16_t((slot / LUT_SLOTS_PER_ROW) * LUT_ROWS_PER_SLOT);
	if (mode == 0) {
		uint32_t const bytes = uint32_t(LUT_SLOT_W * levels) * sizeof(uint16_t);
		bgfx::updateTexture2D(_PaletteLutTex, 0, 0, lut_x, lut_y, uint16_t(LUT_SLOT_W), uint16_t(levels), bgfx::copy(src565, bytes));
		_Stats.LutUploads++;
		_Stats.LutBytes += bytes;
		return;
	}
	size_t const count = size_t(LUT_SLOT_W) * size_t(levels);
	size_t const upload_rows = (levels < LUT_ROWS_PER_SLOT) ? size_t(LUT_ROWS_PER_SLOT) : size_t(levels);
	_TrueColourScratch.assign(size_t(LUT_SLOT_W) * upload_rows, 0xFF808080u);
	if (!GpuTerrain_Build_True_Colour_Table(drawer, levels, _TrueColourScratch.data())) {
		for (size_t i = 0; i < count; ++i) {
			_TrueColourScratch[i] = GpuTerrain_Rgb565_To_Bgra8(src565[i]);
		}
		_Stats.TrueColourFallback++;
	} else {
		if (levels > 32) {
			out_tc_row32 = &_TrueColourScratch[size_t(32) * size_t(LUT_SLOT_W)];
		}
		LightConvertClass const * lc = dynamic_cast<LightConvertClass const *>(drawer);
		if (lc != nullptr && levels < LUT_ROWS_PER_SLOT && int(lc->TcLighting.scales.size()) == levels) {
			tc32::TcLightScale const & sc = lc->TcLighting.scales[size_t((levels - 1) / 2)];
			uint32_t const mr = std::min((sc.r * 128u + 0x8000u) >> 16, 255u);
			uint32_t const mg = std::min((sc.g * 128u + 0x8000u) >> 16, 255u);
			uint32_t const mb = std::min((sc.b * 128u + 0x8000u) >> 16, 255u);
			_TrueColourScratch[size_t(LUT_ROWS_PER_SLOT - 1) * size_t(LUT_SLOT_W)] = 0xFF000000u | (mr << 16) | (mg << 8) | mb;
		}
	}
	uint32_t const bytes = uint32_t(size_t(LUT_SLOT_W) * upload_rows * sizeof(uint32_t));
	bgfx::updateTexture2D(_PaletteLutTcTex, 0, 0, lut_x, lut_y, uint16_t(LUT_SLOT_W), uint16_t(upload_rows), bgfx::copy(_TrueColourScratch.data(), bytes));
	_Stats.LutUploads++;
	_Stats.LutBytes += bytes;
}

static bool Grow_Palette_Lut(int mode)
{
	if (_PaletteLutBands[mode] >= LUT_MAX_BANDS) {
		return false;
	}
	int const old_cap = HdTerrain::Lut_Slots_For_Bands(_PaletteLutBands[mode]);
	int const next_bands = HdTerrain::Lut_Next_Bands(_PaletteLutBands[mode]);
	bgfx::TextureHandle const next_tex = Create_Palette_Lut_Texture(mode, next_bands);
	if (!bgfx::isValid(next_tex)) {
		return false;
	}
	bgfx::TextureHandle & target = (mode == 1) ? _PaletteLutTcTex : _PaletteLutTex;
	if (bgfx::isValid(target)) {
		bgfx::destroy(target);
	}
	target = next_tex;
	_PaletteLutBands[mode] = next_bands;
	Update_Ground_Tables_MemStats();

	DrawerSlot * const slots = _DrawerSlots[mode];
	auto & slot_map = _DrawerSlotMap[mode];
	int high_used = 0;
	for (int i = 0; i < old_cap; ++i) {
		DrawerSlot & entry = slots[i];
		if (entry.Drawer == nullptr) {
			continue;
		}
		if (entry.Uploaded && entry.LastUsedPrepare == _PrepareSerial) {
			uint16_t const * src565 = static_cast<uint16_t const *>(entry.Drawer->Intensity_Translator());
			if (src565 != nullptr) {
				int const levels = std::clamp(entry.Drawer->Intensity_Levels(), 1, LUT_ROWS_PER_SLOT);
				uint32_t const * tc_row32 = nullptr;
				Upload_Drawer_Slot(mode, i, entry.Drawer, src565, levels, tc_row32);
				high_used = i + 1;
				continue;
			}
		}
		slot_map.erase(entry.Drawer);
		entry = DrawerSlot();
	}
	_DrawerSlotsUsed[mode] = high_used;
	_LastDrawer = nullptr;
	_LastDrawerSlot = -1;
	DebugString("[GPUTERRAIN] grew %s colour table to %d bands (%d slots, %.1f MB)\n",
		(mode == 1) ? "true32" : "parity565", next_bands, HdTerrain::Lut_Slots_For_Bands(next_bands),
		double(HdTerrain::Lut_Texture_Bytes(next_bands, mode == 1)) / (1024.0 * 1024.0));
	return true;
}

static void Shrink_Palette_Luts_To_First_Band(void)
{
	for (int mode = 0; mode < COLOUR_MODES; ++mode) {
		bgfx::TextureHandle & target = (mode == 1) ? _PaletteLutTcTex : _PaletteLutTex;
		if (bgfx::isValid(target) && _PaletteLutBands[mode] > LUT_FIRST_BANDS) {
			bgfx::TextureHandle const small_tex = Create_Palette_Lut_Texture(mode, LUT_FIRST_BANDS);
			if (bgfx::isValid(small_tex)) {
				bgfx::destroy(target);
				target = small_tex;
				_PaletteLutBands[mode] = LUT_FIRST_BANDS;
				Reset_Drawer_Slots_Of_Mode(mode);
			}
		}
	}
	Update_Ground_Tables_MemStats();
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
	bool changed = false;
	if (!bgfx::isValid(_PaletteLutTcTex)) {
		_PaletteLutTcTex = Create_Palette_Lut_Texture(1, LUT_FIRST_BANDS);
		_PaletteLutBands[1] = bgfx::isValid(_PaletteLutTcTex) ? LUT_FIRST_BANDS : 0;
		Reset_Drawer_Slots_Of_Mode(1);
		changed = true;
	}
	if (!bgfx::isValid(_BandSmoothTex)) {
		_BandSmoothTex = bgfx::createTexture2D(
			256, 256, false, 1, bgfx::TextureFormat::R32F,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_BandSmoothLevels = 0;
		changed = true;
	}
	if (changed) {
		Update_Ground_Tables_MemStats();
	}
	return bgfx::isValid(_PaletteLutTcTex) && bgfx::isValid(_BandSmoothTex);
}

static void Release_True_Colour_Resources(void)
{
	if (bgfx::isValid(_PaletteLutTcTex)) {
		bgfx::destroy(_PaletteLutTcTex);
		_PaletteLutTcTex = BGFX_INVALID_HANDLE;
	}
	_PaletteLutBands[1] = 0;
	if (bgfx::isValid(_BandSmoothTex)) {
		bgfx::destroy(_BandSmoothTex);
		_BandSmoothTex = BGFX_INVALID_HANDLE;
	}
	_BandSmoothLevels = 0;
	Reset_Drawer_Slots_Of_Mode(1);
	std::vector<uint32_t>().swap(_TrueColourScratch);
	Update_Ground_Tables_MemStats();
}

/// <summary>
/// Finds a free colour table slot: an unused one first, then a stale slot unused for 900+ prepares,
/// else doubles the colour table texture up to MAX_DRAWER_SLOTS, else LRU evicts a non-current-frame
/// slot. Returns -1 only if all MAX_DRAWER_SLOTS are in use by this frame.
/// </summary>
static int Allocate_Drawer_Slot(void)
{
	int const mode = _ColourMode;
	int const cap = HdTerrain::Lut_Slots_For_Bands(_PaletteLutBands[mode]);
	DrawerSlot const * const slots = _DrawerSlots[mode];
	int best = -1;
	uint32_t oldest = 0xFFFFFFFFu;
	for (int i = 0; i < cap; ++i) {
		if (slots[i].Drawer == nullptr) {
			_DrawerSlotsUsed[mode] = std::max(_DrawerSlotsUsed[mode], i + 1);
			return i;
		}
		if (slots[i].LastUsedPrepare != _PrepareSerial && slots[i].LastUsedPrepare < oldest) {
			oldest = slots[i].LastUsedPrepare;
			best = i;
		}
	}
	if (best >= 0 && _PrepareSerial - oldest > 900u) {
		return best;
	}
	if (_PaletteLutBands[mode] < LUT_MAX_BANDS && Grow_Palette_Lut(mode)) {
		int const new_cap = HdTerrain::Lut_Slots_For_Bands(_PaletteLutBands[mode]);
		for (int i = 0; i < new_cap; ++i) {
			if (slots[i].Drawer == nullptr) {
				_DrawerSlotsUsed[mode] = std::max(_DrawerSlotsUsed[mode], i + 1);
				return i;
			}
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
			Upload_Drawer_Slot(mode, slot, drawer, src565, levels, mask_tc_row32);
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
static bgfx::UniformHandle _CellLightSampler = BGFX_INVALID_HANDLE;	// s_cellLight.
static bgfx::UniformHandle _CellHeightSampler = BGFX_INVALID_HANDLE;	// s_cellHeight.
static bgfx::UniformHandle _CellLightParams = BGFX_INVALID_HANDLE;	// u_cellLight.
static bgfx::UniformHandle _SunOccSampler = BGFX_INVALID_HANDLE;	// s_sunOcc: the fine height map of the sun shadow.
static bgfx::UniformHandle _SunShadowParams = BGFX_INVALID_HANDLE;	// u_sunShadow[4] (sunshadow.h Pack_Uniforms).
static bgfx::UniformHandle _SunPageParams = BGFX_INVALID_HANDLE;	// u_sunPage: where the deck page lies in s_sunOcc.
static SunShadow::State _SunShadowState;
// The sun shadow's maps (sunshadow.h Ground): the fine field and the reach, square, as wide as the map; the texture carries both.
static bgfx::TextureHandle _SunFineTex = BGFX_INVALID_HANDLE;
static bool _SunOccReady = false;
static float _SunOccParams[16] = {};
static float _SunOccPage[4] = {};
static SunShadow::Ground _SunGround;
static std::vector<uint16_t> _SunRelief;		// GpuTerrain_Sun_Relief.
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
 * colour (the theatre's, paler sand in the desert) and the share rain takes away.
 */
static void Water_Depth_Params(bool on, float * out8)
{
	TheaterTraitsType const & traits = Theater_Traits(Scen != nullptr ? Scen->Theater : THEATER_TEMPERATE);
	float const * const bed = (!traits.IsSnow && IonStormClass::Render_Env() == Atmosphere::ENV_DESERT) ? GpuWaterLook::BED_DESERT : traits.WaterBed;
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
		_LatMaskDirty = true;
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
			if (it != nullptr && IsometricTileTypeClass::Tunnel_At(cell.ITType).Piece == TunnelSet::SIDE_OF_EAST) {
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

struct HdSourceItem
{
	char Filename[24] = {};
	uint16_t Slot = 0;
	uint8_t IsExtra = 0;
	uint8_t MipCount = 3;
	uint16_t W1x = 0;
	uint16_t H1x = 0;
	uint16_t PackIndex = 0;
	uint32_t DataOffset = 0;
	uint32_t MipBytes[3] = {};
	std::filesystem::path LoosePath;
};

static bgfx::TextureHandle _HdTileAtlas = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _HdTileDummy = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HdTileAtlasSampler = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _SheetColourTex = BGFX_INVALID_HANDLE;	// The sheets of the ground (Sheets_Load): BC7 or RGBA8,
static bgfx::TextureHandle _SheetHeightTex = BGFX_INVALID_HANDLE;	// and their heights: BC4 or R8.
static bgfx::UniformHandle _SheetColourSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _SheetHeightSampler = BGFX_INVALID_HANDLE;
static int64_t _SheetCardBytes = 0;
static bgfx::UniformHandle _HdParams = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HdBaseTintParams = BGFX_INVALID_HANDLE;
static HdTerrain::PagePacker _HdPacker;
static std::vector<std::vector<uint8_t>> _HdHdpBlobs;
static std::vector<HdSourceItem> _HdSourceItems;
static std::unordered_map<uint64_t, int> _HdFileSlotMap;	// (cand_idx << 17) | (slot << 1) | is_extra -> _HdSourceItems index
static std::vector<IsometricTileTypeClass const *> _HdCandidateTypes;
static std::vector<uint8_t> _HdCandidateIndexed;
static std::unordered_map<uintptr_t, int> _HdRecordMap[2];
static TheaterType _HdTheater = THEATER_NONE;		// The theatre whose HD folder was read.
static int _HdEnv = -1;							// The atmosphere environment whose Env\<slug> overlay was loaded (-1: base only).
static int _HdPlannedLayers = 0;
static int _HdLayerCount = 0;
static int _HdArrayLayers = 0;		// All layers of the tile array.
static uint32_t _HdArrayMadeAt = 0;	// The frame (_PrepareSerial) it was made in.
static uint32_t _HdUploadedTiles = 0;
static bool _HdOn = false;
static bool _HdAtlasHasHdTiles = false;
static int _TileAtlasTop = 0;		// The first row of the tile atlas for stock tiles; the rows above belong to the HD tiles.

// The tile array that went last, for STATS_LAG frames: the renderer's numbers of video memory still hold it (HdTerrain::Free_After_Release).
static constexpr uint32_t STATS_LAG = 8;
static int64_t _HdGivenBack = 0;	// Its bytes.
static int64_t _HdUsedThen = 0;		// The memory in use when it went.
static uint32_t _HdGivenBackAt = 0;

/// A file of the HD folder that is read in pieces: a loose one, or one inside a MIX file.
class HdPackFile
{
public:
	bool Open(std::string const & path)
	{
		Close();
		Loose.open(path, std::ios::binary | std::ios::ate);
		if (Loose) {
			Bytes = uint64_t(std::max<std::streamoff>(std::streamoff(Loose.tellg()), 0));
			HostPath = path;
			BaseOffset = 0;
		} else {
			std::error_code ec;
			bool handled = false;
			// Prefer loose files found via CDFileClass search paths (-DATADIR) using 64-bit ifstream
			// before falling back to CCFileClass (avoids 32-bit Size()/Seek() overflow on >2 GiB packs).
			CDFileClass loose_cd(path.c_str());
			char const * const loose_name = loose_cd.Is_Available() ? loose_cd.File_Name() : nullptr;
			if (loose_name != nullptr && std::filesystem::is_regular_file(loose_name, ec) && !ec) {
				handled = true;
				std::ifstream resolved(loose_name, std::ios::binary | std::ios::ate);
				if (resolved) {
					Bytes = uint64_t(std::max<std::streamoff>(std::streamoff(resolved.tellg()), 0));
					HostPath = loose_name;
					BaseOffset = 0u;
					Loose = std::move(resolved);
				}
			}

			// Resolve disk-backed MIX slices with checked 64-bit offset/length arithmetic BEFORE calling
			// biased CCFileClass::Open(), avoiding signed 32-bit Size()/Bias() clamping on >2 GiB MIX hosts
			// and INT_MAX offset rejection for entries starting past 2 GiB.
			if (!handled) {
				void * realptr = nullptr;
				MixFileClass * mix = nullptr;
				int off = 0;
				int sz = 0;
				std::string mutable_name = path;
				if (MixFileClass::Offset(mutable_name.data(), &realptr, &mix, &off, &sz)
					&& realptr == nullptr && mix != nullptr && mix->Filename != nullptr) {
					CDFileClass host(mix->Filename);
					if (host.Is_Available()) {
						char const * const host_name = host.File_Name();
						ec.clear();
						if (host_name != nullptr && std::filesystem::is_regular_file(host_name, ec) && !ec) {
							handled = true;
							uint64_t const entry_off = uint64_t(uint32_t(off));
							uint64_t const entry_sz = uint64_t(uint32_t(sz));
							std::ifstream resolved(host_name, std::ios::binary | std::ios::ate);
							if (resolved) {
								std::streamoff const raw_host_bytes = resolved.tellg();
								if (raw_host_bytes > 0) {
									uint64_t const host_bytes = uint64_t(raw_host_bytes);
									if (entry_sz > 0u && entry_off <= host_bytes && entry_sz <= host_bytes - entry_off) {
										HostPath = host_name;
										BaseOffset = entry_off;
										Bytes = entry_sz;
										Loose = std::move(resolved);
									}
								}
							}
						}
					}
				}
			}

			// Resident cached MIX entries or nested non-disk MIX hosts fall back to CCFileClass.
			if (!handled) {
				Mixed = std::make_unique<CCFileClass>(path.c_str());
				if (Mixed->Is_Available() && Mixed->Open()) {
					Bytes = uint64_t(std::max(Mixed->Size(), 0));
				}
			}
		}
		if (Bytes == 0) {
			Close();
		}
		return Bytes != 0;
	}

	bool Open_Maybe_Zstd(std::string const & path, size_t max_bytes = 512u * 1024u * 1024u)
	{
		if (!Open(path)) {
			return false;
		}
		uint8_t magic[4] = {};
		if (Bytes < sizeof(magic) || !Read(0, magic, sizeof(magic))) {
			return true;
		}
		if (!ZstdFile::Is_Zstd_Frame(magic, sizeof(magic))) {
			return true;
		}
		if (Bytes > uint64_t(max_bytes)) {
			Close();
			return false;
		}
		std::vector<uint8_t> packed(static_cast<size_t>(Bytes));
		if (!Read(0, packed.data(), packed.size())) {
			Close();
			return false;
		}
		std::vector<uint8_t> unpacked;
		if (!ZstdFile::Decompress_Frame(packed.data(), packed.size(), unpacked, max_bytes) || unpacked.empty()) {
			Close();
			return false;
		}
		Loose.close();
		Loose.clear();
		Mixed.reset();
		HostPath.clear();
		BaseOffset = 0;
		Memory.swap(unpacked);
		Bytes = uint64_t(Memory.size());
		return true;
	}

	size_t Memory_Bytes(void) const { return Memory.size(); }

	void Close(void)
	{
		Loose.close();
		Loose.clear();
		Mixed.reset();
		std::vector<uint8_t>().swap(Memory);
		HostPath.clear();
		BaseOffset = 0;
		Bytes = 0;
	}

	uint64_t Size(void) const { return Bytes; }
	std::filesystem::path const & Host_Path(void) const { return HostPath; }
	uint64_t Base_Offset(void) const { return BaseOffset; }

	bool Read(uint64_t at, void * to, size_t size)
	{
		if (size == 0) {
			return at <= Bytes;
		}
		if (size > Bytes || at > Bytes - size) {
			return false;
		}
		if (!Memory.empty()) {
			std::memcpy(to, Memory.data() + size_t(at), size);
			return true;
		}
		if (Mixed != nullptr) {
			uint64_t const bias = (Mixed->BiasLength >= 0 && Mixed->BiasStart > 0) ? uint64_t(Mixed->BiasStart) : 0u;
			if (size > size_t(INT_MAX) || at > uint64_t(INT_MAX) || uint64_t(size) > uint64_t(INT_MAX) - at
				|| (!Mixed->Is_Resident() && bias > uint64_t(INT_MAX) - (at + uint64_t(size)))) {
				return false;
			}
			return Mixed->Seek(int(at), SEEK_SET) == int(at) && Mixed->Read(to, int(size)) == int(size);
		}
		uint64_t const max_off = uint64_t(std::numeric_limits<std::streamoff>::max());
		if (BaseOffset > max_off || at > max_off - BaseOffset || uint64_t(size) > max_off - (BaseOffset + at)
			|| size > size_t(std::numeric_limits<std::streamsize>::max())) {
			return false;
		}
		Loose.clear();
		Loose.seekg(std::streamoff(BaseOffset + at), std::ios::beg);
		return bool(Loose.read(static_cast<char *>(to), std::streamsize(size)));
	}

private:
	std::ifstream Loose;
	std::unique_ptr<CCFileClass> Mixed;
	std::vector<uint8_t> Memory;
	std::filesystem::path HostPath;
	uint64_t BaseOffset = 0;
	uint64_t Bytes = 0;
};

/*
 * A theatre whose HD folder holds ground.hdg is drawn from its sheets (hdterrain.h): the ground takes its colour from the sheets of the
 * blend field's shares, and the pictures of terrain.hdp (version 2 or 3) lie over it. The HD tile array holds pages of pictures and behind them
 * the sheets. A picture is read when a cell in view first shows it, at once up to the density the view reads and soon after at the higher ones;
 * when it finds no room, the page unused for the longest time is emptied. A frame is drawn from the sheets or from the 8-bit tiles, never from both.
 */
struct SheetArt			// The pictures of one tile file.
{
	HdTerrain::PictureSet Pictures;
	std::unordered_map<uint32_t, int> Items;	// Sheet_Item_Key -> _HdSourceItems index.
	uint64_t Area = 0;							// What they take of the pages (1x pixels).
	bool Shines = false;						// One of them has a light map.
};

struct SheetPlace		// A cell's diamond pictures, or its raised image, in the tile atlas and the tile array.
{
	TileCacheEntry Entry;		// Width 0: the pack holds none for it, or (NoRoom) the pages have no room for it.
	int Layer = 0;
	int Role = HdTerrain::ROLE_NONE;	// The second ground of the diamond's ground map.
	int Pool = 0;				// The most still water the diamond's picture has at one place (hdterrain.h Most_Pool).
	uint32_t Area = 0;			// What it takes of its page.
	uint32_t Seen = 0;			// The frame (_PrepareSerial) that last drew it.
	uint32_t AheadRound = 0;	// The last round of Sheets_Look_Ahead that came to it.
	int Motion = MotionMap::KIND_NONE;	// What moves in it; its motion map then lies below it.
	bool Lit = false;			// Its light map (growthlight.h) lies below it, above the motion map.
	bool NoRoom = false;
	bool Raised = false;
	bool OnWater = false;		// SheetPick::OnWater.
	int Own = -1;				// The _HdSourceItems indices of its picture
	int Map = -1;				// and of a diamond's ground map,
	int BentMotion = -1;		// A matching half-size flow map supplied with a reshaped bank.
	int OwnMotion = -1;			// and what room is kept for: its map in _SheetMotion
	int OwnLight = -1;			// and the one in _SheetLight.
	int Rows = 0;				// The height of all that together (1x pixels).
	int Loaded = 0;				// The highest density the page holds it at so far.
	bool ReadFailed = false;
	int PoolSlot = -1;			// >= 0 when allocated from _BasePool (or _Pinned1xPool when Pinned1x is true).
	bool Pinned1x = false;		// True when resident in the dedicated pinned 1x base-terrain atlas.
	int WaterRamp = 0;			// The ramp type (3 or 4) of a raised picture of water that runs down it. A ground map lies below the picture then, made of the diamond's.
	Point2D WaterRampAt;		// Where that picture begins from the diamond's corner (1x pixels).
};

// Leaves the bytes a vector grows by as they are.
struct SheetRawBytes : std::allocator<uint8_t>
{
	template <class T> struct rebind { using other = std::conditional_t<std::is_same_v<T, uint8_t>, SheetRawBytes, std::allocator<T>>; };
	void construct(uint8_t *) noexcept {}
	void construct(uint8_t * at, uint8_t value) noexcept { *at = value; }
};

struct SheetUpload		// Texels read for a page, on their way to the card (Sheets_Upload).
{
	int Layer = 0;
	int Density = 0;			// 0: the 8-bit image, for the tile atlas.
	int X = 0;					// Its place in the tile atlas and its size (1x pixels).
	int Y = 0;
	int Width = 0;
	int Rows = 0;
	size_t At = 0;				// Where it begins in _SheetUploadBytes.
};

struct SheetPick		// The picture a cell shows of its tile.
{
	int Art = -1;
	int Picture = -1;
	int Slot = 0;
	bool OnWater = false;		// It lies on the open water below a deck (hdterrain.h MAP_ON_WATER).
};

static HdPackFile _SheetFile;
static std::vector<HdPackFile> _SheetMoreFiles;		// The files that replace single sheets of it (HdTerrain::SheetRef::File, counted from 1).
static std::vector<HdPackFile> _SheetPictureFiles;
static std::vector<uint8_t> _SheetPackPacked;		// Per open terrain pack: HDP_VERSION_PACKED.
static std::vector<std::filesystem::path> _SheetPicturePaths;
static bool _SheetPacked = false;			// Any open terrain pack has zlib streams (HDP_VERSION_PACKED).
static int _SheetPicturesBad = 0;
static std::vector<HdTerrain::SheetRef> _SheetRefs;
static std::vector<SheetArt> _SheetArts;
static std::vector<int> _SheetArtOf;
// The unregistered variants in NextTileTypeInSet share the head's HeapID.
using SheetVariant = std::pair<IsometricTileTypeClass const *, int>;
static std::vector<std::vector<SheetVariant>> _SheetVariants;

static int Sheet_Art_Of(IsometricTileTypeClass const * tile)
{
	int const id = tile ? int(tile->HeapID) : -1;
	if (_InvalidateTheater || id < 0 || id >= IsometricTileTypes.Count() || size_t(id) >= _SheetArtOf.size()) {
		return -1;
	}
	if (IsometricTileTypes[id] == tile) {
		return _SheetArtOf[id];
	}
	for (auto const & [variant, art] : _SheetVariants[id]) {
		if (variant == tile) {
			return art;
		}
	}
	return -1;
}

static HdTerrain::Joins _SheetJoins;
static std::unordered_map<uint64_t, SheetPlace> _SheetPlaces;
static HdTerrain::FixedSlotPool _BasePool;				// O(1) per-tile LRU fixed-slot pool for uniform 48x24 base diamonds (layers 0.._BasePoolLayers-1).
static int _BasePoolLayers = 0;
static uint64_t _SheetBaseAreaAll = 0;					// Total 1x area of uniform 48x24 (Rows==48) base diamonds on the map.
static uint64_t _SheetShelfAreaAll = 0;					// Total 1x area of legacy IsExtra==1 raised tiles, motion/glow diamonds, and plants.
static bgfx::TextureHandle _Pinned1xAtlas = BGFX_INVALID_HANDLE;		// Dedicated pinned 1x base-diamond RGBA8 array (never wiped by Sheets_Empty_Pages / Sheets_Keep_Room).
static bgfx::TextureHandle _Pinned1xTileAtlas = BGFX_INVALID_HANDLE;	// Dedicated RG8 companion for _Pinned1xAtlas.
static int _Pinned1xLayers = 0;
static int _Pinned1xRg8W = 0;
static int _Pinned1xRg8H = 0;
static int _Pinned1xSlotRows = 2 * TILE_H;
static int64_t _Pinned1xCardBytes = 0;
static HdTerrain::FixedSlotPool _Pinned1xPool;
static std::unordered_map<uint64_t, SheetPlace> _Pinned1xPlaces;
static std::vector<SheetUpload> _Pinned1xUploads;
static std::vector<uint8_t, SheetRawBytes> _Pinned1xUploadBytes;
static uint32_t _SheetPoolEvictions = 0;
static uint32_t _SheetPinnedHits = 0;
static uint64_t _SheetAheadEpoch = 0;
static uint32_t _SheetPageUse[HdTerrain::MAX_PAGES];	// The frame (_PrepareSerial) that last drew from a page.
static uint64_t _SheetPageFilled[HdTerrain::MAX_PAGES];	// What was put on a page since it was blank, and
static uint64_t _SheetPageDrawn[HdTerrain::MAX_PAGES];		// what of it the last frame drew (1x pixels).
static int _SheetPageHolds[HdTerrain::MAX_PAGES];		// The densities (SheetUpload::Density) something of a page was sent at, a bit each.
static std::vector<SheetUpload> _SheetUploads;
static std::vector<uint8_t, SheetRawBytes> _SheetUploadBytes;
static bool _SheetsNew = false;				// The pages have not been drawn from yet.
static uint32_t _SheetAheadAt = 0;			// Sheets_Look_Ahead: the cell it goes on with,
static uint32_t _SheetAheadRound = 1;		// how often it has begun anew,
static uint64_t _SheetAheadArea = 0;		// and what the pictures take that it has come to since then.
static uint32_t _SheetAheadBaseCount = 0;	// Base-diamond pool slots touched in the current look-ahead round.
static std::vector<uint64_t> _SheetCoarse;	// The keys of places whose higher densities are still to be read.
static HdTerrain::PageDensity _SheetDensity;
static int _SheetViewDensity = 1;			// The density this frame's view reads.
static int _SheetPages = 0;					// The pages there are at that density.
static bool _SheetPagesFull = false;		// The last frame found no room for a picture, or left none for the next one.
static uint64_t _SheetAreaSeen = 0;			// What the pictures in its view take, also those without room,
static int _SheetViewSeen = 0;				// and how large that view is (1x pixels).
static uint64_t _SheetAreaAll = 0;			// What all pictures of the map's tiles take.
static uint64_t _SheetAreaViewMax = 0;		// Peak widest-view area scanned at load (or _SheetAreaAll in editor/LivePlay).
static uint32_t _SheetPagesEmptied = 0;
static uint32_t _SheetAheadHits = 0;
static uint32_t _SheetMainUnpackRam = 0;
static uint32_t _SheetMainUnpackDisk = 0;
static uint32_t _SheetHalfDensityDrops = 0;
static uint32_t _SheetAheadRequests = 0;
static uint32_t _SheetAheadRequestsLogged = 0;
static uint64_t _SheetWorkerUnpackedLogged = 0;
static uint32_t _SheetWorkerLogSerial = 0;
static decltype(FrameProf::Now()) _SheetWorkerLogAt{};
static HdTerrain::LookAheadBudget _SheetAheadBudget;
static int _SheetAheadCamX = INT_MIN;
static int _SheetAheadCamY = INT_MIN;
static ReadAhead _SheetReadAhead;
static int _SheetMisfits = 0;
static std::vector<uint8_t> _SheetNoise;		// HdTerrain::Fill_Slow_Noise, one texel a cell.
static uint32_t _SheetNoiseSeed = 0;
static bool _SheetNoiseDirty = true;
static bgfx::UniformHandle _SheetNoiseSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _SheetParams = BGFX_INVALID_HANDLE;
static MotionMap::Pack _SheetMotion;		// What moves in the pictures,
static std::vector<int> _SheetMotionOf;		// and by _HdSourceItems index which map of it is a picture's (-1: it rests).
static MotionMap::Pack _SheetLight;			// The light of their growth (growthlight.h),
static std::vector<int> _SheetLightOf;		// likewise.
static bgfx::UniformHandle _GrowthLightParams = BGFX_INVALID_HANDLE;
static bool _MotionWater = false;			// This frame's water moves in the pictures,
static bool _MotionLife = false;			// and what lives does.
static bgfx::UniformHandle _MotionParams = BGFX_INVALID_HANDLE;
static int const SHEET_PARAMS = HdTerrain::ROLE_COUNT + 17;
static GroundGrowth _Growth;				// The growth round Tiberium, the second square of _SheetNoiseTex.
static unsigned _GrowthRead = 0;			// The read of the map (_TibReads) it was filled at.
static int _GrowthScan = 0;
static double _GrowthClock = 0.0;
static GroundPlants::Field _Plants;			// The low plants strewn over the ground, the lower part of _SheetNoiseTex.
static unsigned _PlantsRead = 0;			// The read of the map (_TibReads) they were strewn at,
static int _PlantsBox[4];					// the box of cells they may stand in (the first x and y, the ones after the last)
static std::vector<uint8_t> _PlantsLevel;	// and each cell's height then.
static int const PLANT_CELL_STEPS = 5;
static std::vector<uint8_t> _PlantsTiberium;	// How far Tiberium is from each cell now, in steps of 1 / PLANT_CELL_STEPS cells,
static uint32_t _PlantsTiberiumSig = 0;		// and the map's Tiberium it was measured for.
static uint32_t _PlantsLooked = 0;
static int const PLANT_ROWS_PER_FRAME = 24;		// Rows of the map looked through each frame for plants that go, come or change,
static int const PLANT_CELLS_PER_FRAME = 48;	// and the most cells that do in one.
static int _PlantsScan = 0;
static int _PlantsField[5];					// The field each picture has: its size, the root's place in it (1x pixels), and how many stand in a row.
static bool _PlantsOn = false;
static bgfx::UniformHandle _PlantsParams = BGFX_INVALID_HANDLE;
static float _PlantsNow[3 * 4] = {};		// This frame's u_plants.
static unsigned _FarmsRead = 0;				// The read of the map (_TibReads) its farms were found at,
static std::vector<uint32_t> _FarmCells;	// the cells of them,
static std::vector<uint8_t> _FarmStage;		// and for every cell of the map the stage Tiberium has brought a field there to. Empty without farms.
static size_t _FarmNext = 0;
static size_t const FARM_CELLS_PER_FRAME = 24;

/// Does this theatre have HD tiles in the folder that was read?
static bool Hd_Has_Tiles(void)
{
	return !_HdCandidateTypes.empty() || _SheetsReady;
}


/// The bytes of a file; empty when it is missing or larger than limit.
static std::vector<uint8_t> Hd_Read_File(std::filesystem::path const & path, uint64_t limit)
{
	std::vector<uint8_t> bytes;
	std::ifstream fs(path, std::ios::binary | std::ios::ate);
	std::streamoff const size = fs ? std::streamoff(fs.tellg()) : 0;
	if (size > 0 && uint64_t(size) <= limit) {
		bytes.resize(size_t(size));
		fs.seekg(0, std::ios::beg);
		if (!fs.read(reinterpret_cast<char *>(bytes.data()), size)) {
			bytes.clear();
		}
	}
	return bytes;
}


/// A loose picture of a tile that must have exactly the size named; empty when it does not or cannot be read.
static std::vector<uint8_t> Hd_Read_Loose(std::filesystem::path const & path, int width, int height)
{
	std::vector<uint8_t> const raw = Hd_Read_File(path, HdTerrain::LOOSE_BYTES_MAX);
	std::vector<uint8_t> rgba;
	int w = 0;
	int h = 0;
	int channels = 0;
	if (!raw.empty() && stbi_info_from_memory(raw.data(), int(raw.size()), &w, &h, &channels) != 0 && w == width && h == height) {
		stbi_uc * const pixels = stbi_load_from_memory(raw.data(), int(raw.size()), &w, &h, &channels, 4);
		if (pixels != nullptr && w == width && h == height) {
			rgba.assign(pixels, pixels + size_t(w) * size_t(h) * 4u);
		}
		stbi_image_free(pixels);
	}
	return rgba;
}


static void Hd_Destroy_Atlas(void)
{
	if (bgfx::isValid(_HdTileAtlas)) {
		bgfx::Stats const * const stats = bgfx::getStats();
		bool const counted = stats != nullptr && _PrepareSerial - _HdArrayMadeAt > STATS_LAG;		// One made just now is not in the numbers yet.
		_HdGivenBack = counted ? int64_t(_HdArrayLayers) * int64_t(HdTerrain::LAYER_BYTES) + _SheetCardBytes + _Pinned1xCardBytes : 0;
		_HdUsedThen = counted ? stats->gpuMemoryUsed : 0;
		_HdGivenBackAt = _PrepareSerial;
		bgfx::destroy(_HdTileAtlas);
		_HdTileAtlas = BGFX_INVALID_HANDLE;
	}
	for (bgfx::TextureHandle * const tex : { &_Pinned1xAtlas, &_Pinned1xTileAtlas, &_SheetColourTex, &_SheetHeightTex }) {
		if (bgfx::isValid(*tex)) {
			bgfx::destroy(*tex);
			*tex = BGFX_INVALID_HANDLE;
		}
	}
	_Pinned1xLayers = 0;
	_Pinned1xRg8W = 0;
	_Pinned1xRg8H = 0;
	_Pinned1xCardBytes = 0;
	_Pinned1xPool.Reset(0, 0, HdTerrain::PAGE_4X, TILE_W, 2 * TILE_H);
	_Pinned1xPlaces.clear();
	_Pinned1xUploads.clear();
	_Pinned1xUploadBytes.clear();
	_BasePool.Reset(0, 0, HdTerrain::PAGE_1X, TILE_W, 2 * TILE_H);
	_BasePoolLayers = 0;
	_SheetCardBytes = 0;
	_HdArrayLayers = 0;
	_HdLayerCount = 0;
	_HdUploadedTiles = 0;
	_HdAtlasHasHdTiles = false;
	MemStats::Card[MemStats::GROUND_PAGES].store(0, std::memory_order_relaxed);
	MemStats::Card[MemStats::GROUND_SHEETS].store(0, std::memory_order_relaxed);
}

/// Forgets the sheets and the pictures over them, and closes their files.
static void Sheets_Drop(void)
{
	_SheetsReady = false;
	_SheetsOn = false;
	_SheetReadAhead.Stop();
	MemStats::Ram[MemStats::READ_AHEAD].store(0, std::memory_order_relaxed);
	_SheetFile.Close();
	_SheetMoreFiles.clear();
	for (HdPackFile & file : _SheetPictureFiles) {
		file.Close();
	}
	_SheetPictureFiles.clear();
	_SheetPackPacked.clear();
	_SheetPicturePaths.clear();
	_SheetPacked = false;
	_SheetDensity = HdTerrain::PageDensity();
	_SheetPagesFull = false;
	_SheetAreaSeen = 0;
	_SheetViewSeen = 0;
	_SheetAreaViewMax = 0;
	_SheetPagesEmptied = 0;
	_SheetAheadHits = 0;
	_SheetMainUnpackRam = 0;
	_SheetMainUnpackDisk = 0;
	_SheetHalfDensityDrops = 0;
	_SheetAheadRequests = 0;
	_SheetAheadRequestsLogged = 0;
	_SheetWorkerUnpackedLogged = 0;
	_SheetWorkerLogSerial = 0;
	_SheetAheadBudget.Reset();
	_SheetAheadCamX = INT_MIN;
	_SheetAheadCamY = INT_MIN;
	_SheetAheadEpoch = 0;
	_SheetAheadBaseCount = 0;
	_SheetPoolEvictions = 0;
	_SheetPinnedHits = 0;
	_SheetBaseAreaAll = 0;
	_SheetShelfAreaAll = 0;
	_SheetRefs.clear();
	_SheetArts.clear();
	_SheetArtOf.clear();
	_SheetVariants.clear();
	_SheetJoins = {};
	_SheetPlaces.clear();
	_SheetUploads.clear();
	_SheetUploadBytes.clear();
	_SheetCoarse.clear();
	_SheetMotion.Clear();
	_SheetMotionOf.clear();
	_SheetLight.Clear();
	_SheetLightOf.clear();
	_FarmsRead = 0;
	_FarmCells.clear();
	_FarmStage.clear();
	_FarmDirtyRows[0] = _FarmActiveDirty[0] = INT_MAX;
	_FarmDirtyRows[1] = _FarmActiveDirty[1] = INT_MIN;
	_FarmSweepLeft = 0u;
	_HdSourceItems.clear();
	_HdPlannedLayers = 0;
	Hd_Destroy_Atlas();
}

static void Hd_Reset_Theater(void)
{
	Destroy_Spare_Targets();
	Sheets_Drop();
	_HdPlannedLayers = 0;
	_HdHdpBlobs = std::vector<std::vector<uint8_t>>();		// Hundreds of megabytes, so given back and not just emptied.
	_HdSourceItems.clear();
	_HdFileSlotMap.clear();
	_HdCandidateTypes.clear();
	_HdCandidateIndexed.clear();
	_HdRecordMap[0].clear();
	_HdRecordMap[1].clear();
	_HdPacker.Reset(0);
	_HdTheater = THEATER_NONE;
	_HdEnv = -1;
}

/// Calls fn(tile, file) for every tile type and each of its alternates with the name of its file in a theatre, in capitals.
template <typename Fn>
static void Hd_For_Each_Tile_File(char const * ext, Fn && fn)
{
	int const type_count = IsometricTileTypes.Count();
	for (int t = 0; t < type_count; ++t) {
		IsometricTileTypeClass const * const head = IsometricTileTypes[t];
		IsometricTileTypeClass const * tile = head;
		for (int v = 0; tile != nullptr && v < 32; ++v, tile = tile->NextTileTypeInSet) {
			if (v > 0 && tile == head) {
				break;
			}
			char upper[24];
			if (tile->Filename[0] != '\0') {
				HdTerrain::Upper_Ascii_Copy(upper, sizeof(upper), tile->Filename, sizeof(tile->Filename));
			} else {
				char const * const ini_name = tile->Name();
				if (ini_name == nullptr || ini_name[0] == '\0') {
					continue;
				}
				char built[32];
				std::snprintf(built, sizeof(built), "%s.%s", ini_name, ext);
				HdTerrain::Upper_Ascii_Copy(upper, sizeof(upper), built, sizeof(built));
			}
			fn(tile, upper);
		}
	}
}


/// Aliases HD tile filenames whose picture pack stores art once under another stem (walk paths WPATR/WPATG/WPATS/WPATF -> WPATH).
static char const * Hd_Art_Alias(char const * upper_file, char (&buf)[24])
{
	if (upper_file[0] == 'W' && upper_file[1] == 'P' && upper_file[2] == 'A' && upper_file[3] == 'T'
		&& (upper_file[4] == 'R' || upper_file[4] == 'G' || upper_file[4] == 'S' || upper_file[4] == 'F')
		&& upper_file[5] >= '0' && upper_file[5] <= '9') {
		std::snprintf(buf, sizeof(buf), "%s", upper_file);
		buf[4] = 'H';
		return buf;
	}
	return upper_file;
}


static uint32_t Sheet_Item_Key(int picture, int slot, int part)
{
	return uint32_t(picture) << 18 | uint32_t(slot) << 2 | uint32_t(part);
}


/// Discovers `<stem>.hdp` followed by any sorted `<stem>_*.hdp` shards in data dir, working dir, or MIX archives; for another ending ext, in small letters, likewise.
static std::vector<std::string> Hd_Pack_Paths(std::string const & dir, char const * stem, char const * ext = ".hdp")
{
	std::vector<std::string> paths;
	paths.push_back(dir + "\\" + stem + ext);
	std::string shard_ext = ext;
	for (char & c : shard_ext) {
		c = char(std::toupper(static_cast<unsigned char>(c)));
	}
	std::unordered_map<std::string, std::string> shard_map;
	auto add_shard = [&shard_map](std::string name) {
		std::string upper = name;
		for (char & c : upper) {
			c = char(std::toupper(static_cast<unsigned char>(c)));
		}
		shard_map.try_emplace(std::move(upper), std::move(name));
	};
	std::vector<std::filesystem::path> scan_dirs;
	std::string const data_dir = Data_Directory_Name();
	if (!data_dir.empty()) {
		scan_dirs.push_back(std::filesystem::path(data_dir) / dir);
	}
	scan_dirs.push_back(std::filesystem::path(dir));
	for (std::filesystem::path const & scan_dir : scan_dirs) {
		std::error_code ec;
		for (std::filesystem::directory_iterator it(scan_dir, ec), end; !ec && it != end; it.increment(ec)) {
			std::error_code file_ec;
			if (!it->is_regular_file(file_ec) || file_ec) {
				continue;
			}
			std::wstring const wname = it->path().filename().wstring();
			if (!HdTerrain::Is_Pack_Shard_Name<wchar_t>(wname, stem, shard_ext)) {
				continue;
			}
			std::string name;
			name.reserve(wname.size());
			for (wchar_t const wc : wname) {
				name.push_back(char(wc));
			}
			add_shard(std::move(name));
		}
	}
	// Also probe numbered terrain shards inside MIX archives when not present as loose files.
	if (_stricmp(stem, "terrain") == 0) {
		for (int pack = 1; pack < HdTerrain::HDP_PACKS_MAX; ++pack) {
			std::string const name = HdTerrain::Hdp_Pack_Name(pack);
			CCFileClass probe((dir + "\\" + name).c_str());
			if (probe.Is_Available()) {
				add_shard(name);
			}
		}
	}
	std::vector<std::string> shards;
	shards.reserve(shard_map.size());
	for (auto & [upper, name] : shard_map) {
		shards.push_back(std::move(name));
	}
	std::sort(shards.begin(), shards.end(), [](std::string const & a, std::string const & b) {
		size_t const n = std::min(a.size(), b.size());
		for (size_t i = 0; i < n; ++i) {
			int const ca = std::toupper(static_cast<unsigned char>(a[i]));
			int const cb = std::toupper(static_cast<unsigned char>(b[i]));
			if (ca != cb) {
				return ca < cb;
			}
		}
		return a.size() < b.size();
	});
	for (std::string const & name : shards) {
		paths.push_back(dir + "\\" + name);
	}
	return paths;
}


/*
 * Sorts the pack's pictures by the tile file they belong to and gives them numbers, a file's own picture 0. A picture that lacks something
 * its file's own has is not used, and the own picture stands in for it. A slot past the tile's cells holds what lies on the water below a
 * deck (hdterrain.h Below_Slot); of a tile that is no deck it is never drawn. When a later shard supplies the same (name, slot, part),
 * the later entry wins.
 */
static void Sheets_Sort_Pictures(std::vector<HdTerrain::HdpPackEntry> const & all_entries, std::unordered_map<std::string, int> & art_by_file)
{
	std::vector<HdTerrain::HdpPackEntry> const entries = HdTerrain::Merge_Hdp_Shards(all_entries);
	std::vector<std::map<int, std::vector<int>>> found;		// By art, then d * PICTURE_VARIANTS + variant: the pack's entries.
	int misnamed = 0;
	for (HdTerrain::HdpPackEntry const & pe : entries) {
		uint16_t const pack_idx = pe.PackIndex;
		HdTerrain::HdpEntryRef const & r = pe.Entry;
		std::string file;
		int d = 0;
		int variant = 0;
		if (!HdTerrain::Parse_Picture_Name(r.Filename, file, d, variant)) {
			++misnamed;
			continue;
		}
		auto const art = art_by_file.try_emplace(file, int(found.size()));
		if (art.second) {
			found.emplace_back();
		}
		HdSourceItem item;
		std::memcpy(item.Filename, r.Filename, sizeof(item.Filename));
		item.Slot = r.Slot;
		item.IsExtra = r.IsExtra;
		item.MipCount = r.MipCount;
		item.W1x = r.W1x;
		item.H1x = r.H1x;
		item.PackIndex = pack_idx;
		item.DataOffset = r.DataOffset;
		std::copy(std::begin(r.MipBytes), std::end(r.MipBytes), item.MipBytes);
		found[size_t(art.first->second)][d * HdTerrain::PICTURE_VARIANTS + variant].push_back(int(_HdSourceItems.size()));
		_HdSourceItems.push_back(std::move(item));
	}

	int lacking = 0;
	_SheetArts.resize(found.size());
	for (size_t a = 0; a < found.size(); ++a) {
		SheetArt & art = _SheetArts[a];
		bool const has_own = found[a].begin()->first == 0;
		int number = 0;
		for (auto const & [name, items] : found[a]) {
			if (number > 254) {
				break;
			}
			for (int i : items) {
				art.Items[Sheet_Item_Key(number, _HdSourceItems[size_t(i)].Slot, _HdSourceItems[size_t(i)].IsExtra)] = i;
			}
			bool whole = true;
			if (has_own && number != 0) {
				for (int i : found[a].begin()->second) {
					whole = whole && art.Items.count(Sheet_Item_Key(number, _HdSourceItems[size_t(i)].Slot, _HdSourceItems[size_t(i)].IsExtra)) != 0;
				}
			}
			art.Pictures.Add(name / HdTerrain::PICTURE_VARIANTS, name % HdTerrain::PICTURE_VARIANTS, whole ? number : 0);
			for (int i : items) {
				HdSourceItem const & item = _HdSourceItems[size_t(i)];
				if (!whole) {
					art.Items.erase(Sheet_Item_Key(number, item.Slot, item.IsExtra));
				} else if (item.IsExtra == 1 && item.Slot >= 256 && item.Slot < 320 && item.W1x == TILE_W && item.H1x == MotionMap::Rows(TILE_H)) {
					// This field uses the existing motion rows, with no page of its own.
					continue;
				} else if (item.IsExtra == 1) {
					art.Area += uint64_t(item.W1x + 2 * HdTerrain::PAD_1X) * uint64_t(item.H1x + 2 * HdTerrain::PAD_1X);
				} else if (item.IsExtra == 0 || art.Items.count(Sheet_Item_Key(number, item.Slot, 0)) == 0) {
					art.Area += uint64_t(TILE_W + 2 * HdTerrain::PAD_1X) * uint64_t(2 * TILE_H + 2 * HdTerrain::PAD_1X);
				}
			}
			if (whole) {
				++number;
			} else if (++lacking <= 8) {
				DebugString("[HDTERRAIN] %s lacks a cell its tile's own picture has; not used\n", _HdSourceItems[size_t(items.front())].Filename);
			}
		}
	}
	if (misnamed != 0 || lacking > 8) {
		DebugString("[HDTERRAIN] %d pictures with a name that is none, %d that lack a cell\n", misnamed, lacking);
	}
}


/// Returns the optional environment subdirectory slug for Original TS theaters, or nullptr for PNW/other theaters.
static char const * Hd_Env_Slug(TheaterType theater, int env)
{
	if (theater == THEATER_TEMPERATE) {
		switch (env) {
		case Atmosphere::ENV_DESERT: return "desert";
		case Atmosphere::ENV_MUTATED: return "mutated";
		case Atmosphere::ENV_TEMPERATE: return "temperate";
		default: return nullptr;
		}
	}
	if (theater == THEATER_SNOW) {
		switch (env) {
		case Atmosphere::ENV_TAIGA: return "taiga";
		case Atmosphere::ENV_TUNDRA: return "tundra";
		default: return nullptr;
		}
	}
	return nullptr;
}


// Tokyo's motion.hdp applies KIND_SEA_FOAM (0.45x..1.25x brightness & shift pulse every SURF_PERIOD) across
// concrete dock, quay, wharf, pontoon, breakwater, seawall, and water-bridge tiles (and raised water-wall faces),
// causing weird shoreline pulsing on docks. Skip those motion maps on THEATER_TOKYO while keeping creeks,
// waterfalls, paddies, and foliage intact.
static bool Is_Tokyo_Dock_Motion_Skip(char const * filename, int is_extra)
{
	if (filename == nullptr) {
		return false;
	}
	if (_strnicmp(filename, "HFRONT", 6) == 0 || _strnicmp(filename, "HWHARF", 6) == 0
		|| _strnicmp(filename, "HFLOAT", 6) == 0 || _strnicmp(filename, "HMOLE", 5) == 0
		|| _strnicmp(filename, "SEAWL", 5) == 0 || _strnicmp(filename, "SEAPT", 5) == 0
		|| _strnicmp(filename, "NHRD", 4) == 0 || _strnicmp(filename, "OVRPS", 5) == 0
		|| _strnicmp(filename, "TOVRPS", 6) == 0 || _strnicmp(filename, "SUSPBR", 6) == 0) {
		return true;
	}
	return is_extra != 0 && (_strnicmp(filename, "WCLIFF", 6) == 0 || _strnicmp(filename, "WCAVE", 5) == 0);
}


/// <summary>
/// Reads the maps that lie beside the theatre's pictures (`<stem>.hdp` and any `<stem>_*.hdp` shards, plus optional
/// `Env\<slug>\<stem>*.hdp` overrides) and tells each picture its own.
/// </summary>
static void Sheets_Load_Maps(std::string const & dir, std::string const & env_dir, char const * stem, MotionMap::Pack & pack, std::vector<int> & of, char const * what)
{
	pack.Clear();
	of.assign(_HdSourceItems.size(), -1);
	int packs = 0;
	std::vector<std::string> paths = Hd_Pack_Paths(dir, stem);
	if (!env_dir.empty()) {
		std::vector<std::string> env_paths = Hd_Pack_Paths(env_dir, stem);
		paths.insert(paths.end(), env_paths.begin(), env_paths.end());
	}
	for (std::string const & path : paths) {
		HdPackFile file;
		if (!file.Open(path)) {
			continue;
		}
		std::vector<uint8_t> bytes(size_t(std::min<uint64_t>(file.Size(), MotionMap::BYTES_MAX + 1u)));
		if (!file.Read(0, bytes.data(), bytes.size()) || !pack.Append(std::move(bytes))) {
			DebugString("[HDTERRAIN] %s is damaged, too large or not of version %u and is not used\n", path.c_str(), unsigned(HdTerrain::HDP_VERSION_PACKED));
			continue;
		}
		++packs;
	}
	if (pack.Count() == 0) {
		return;
	}
	int count = 0;
	for (SheetArt & art : _SheetArts) {
		for (auto const & [key, index] : art.Items) {
			HdSourceItem const & item = _HdSourceItems[size_t(index)];
			if (&pack == &_SheetLight && item.IsExtra == 0 && (_HdTheater == THEATER_SNOW || _HdTheater == THEATER_TEMPERATE)
				&& TerrainLight::Parking_Pool(item.Filename)) continue;
			if (&pack == &_SheetMotion && _HdTheater == THEATER_TOKYO
				&& Is_Tokyo_Dock_Motion_Skip(item.Filename, int(item.IsExtra))) continue;
			int const map = (item.IsExtra <= 1) ? pack.Find(item.Filename, item.Slot, item.IsExtra, item.W1x, item.H1x) : -1;
			if (map >= 0) {
				of[size_t(index)] = map;
				art.Shines = art.Shines || &pack == &_SheetLight;
				art.Area += uint64_t(item.W1x + 2 * HdTerrain::PAD_1X) * uint64_t(MotionMap::Rows(item.H1x));
				++count;
			}
		}
	}
	DebugString("[HDTERRAIN] %s\\%s*.hdp (%d packs): %d maps, %d pictures %s\n", dir.c_str(), stem, packs, pack.Count(), count, what);
}


/// Fills the CPU slow-noise buffer for the current map seed without requiring a GPU texture yet.
static void Sheets_Ensure_Noise_Data(void)
{
	if (_SheetNoise.empty() || _SheetNoiseSeed != _GvarSeed) {
		_SheetNoiseSeed = _GvarSeed;
		if (_TibSnow) {
			_Lake.First = 0;
			_Lake.Last = FIELD_N - 1;
		}
		HdTerrain::Fill_Slow_Noise(_SheetNoiseSeed, FIELD_N, _SheetNoise);
		_SheetNoiseDirty = true;
	}
}


struct SheetMapScan
{
	int WholeMapLayers = 0;
	int ViewLayers = 0;
	uint64_t PeakViewArea = 0;
	int UniqueBaseDiamonds = 0;
	int MaxBaseRows = 2 * TILE_H;
	uint64_t BaseArea = 0;
	uint64_t ShelfArea = 0;
	double ScanMs = 0.0;
	double NoiseMs = 0.0;
	bool HasFields = false;
	bool HasPaths = false;
	std::vector<uint8_t> UsedArts;
	std::vector<uint8_t> UsedItems;
	std::vector<uint8_t> NearItems;		// 2 = inside initial widest view (UnpackNow), 1 = mid ring (pre-unpack first).
};


/// Single pass over the map's playable cells (no disk I/O): finds which tile files and pictures this map can show,
/// computes the peak widest-view page area across all camera positions, and identifies initial-view items for read-ahead.
static SheetMapScan Sheets_Scan_Map_Views(bool keep_all_sheets, GpuTerrainView const & view)
{
	SheetMapScan out;
	auto const t_noise = FrameProf::Now();
	_GvarSeed = Gvar_Seed();
	Sheets_Ensure_Noise_Data();
	out.NoiseMs = FrameProf::Get().On ? FrameProf::Ms_Since(t_noise) : 0.0;

	auto const t0 = FrameProf::Now();
	int const type_count = std::max(IsometricTileTypes.Count(), 0);
	std::vector<uint8_t> seen(size_t(type_count), 0u);
	std::vector<uint32_t> active_cells;
	active_cells.reserve(65536u);
	int u_min = INT_MAX;
	int u_max = INT_MIN;
	int v_min = INT_MAX;
	int v_max = INT_MIN;

	for (int y = 0; y < FIELD_N; ++y) {
		for (int x = 0; x < FIELD_N; ++x) {
			Cell const cell(x, y);
			if (Map.In_Radar(cell) && Map.Is_Valid(cell)) {
				int const type = (Map[cell].ITType == ISOTILE_NONE) ? int(TILE_CLEAR) : int(Map[cell].ITType);
				if (type >= 0 && type < type_count) {
					seen[size_t(type)] = 1u;
				}
				int const u = x - y;
				int const v = x + y;
				u_min = std::min(u_min, u);
				u_max = std::max(u_max, u);
				v_min = std::min(v_min, v);
				v_max = std::max(v_max, v);
				active_cells.push_back(uint32_t(x) | (uint32_t(y) << 16));
			}
		}
	}

	for (int t = 0; t < type_count; ++t) {
		if (seen[size_t(t)] != 0u) {
			int const further = IsometricTileTypeClass::Further_Set(IsometricTileType(t));
			out.HasFields = out.HasFields || HalfCliff::Is_Farm_Ground(further);
			out.HasPaths = out.HasPaths || HalfCliff::Is_Walk_Path(further);
		}
	}

	out.UsedArts.assign(_SheetArts.size(), 0u);
	uint64_t area_all = 0u;
	for (int t = 0; t < type_count; ++t) {
		IsometricTileTypeClass const * const head = IsometricTileTypes[t];
		IsometricTileTypeClass const * tile = (seen[size_t(t)] != 0u) ? head : nullptr;
		for (int v = 0; tile != nullptr && v < 32 && (v == 0 || tile != head); ++v, tile = tile->NextTileTypeInSet) {
			int const art = Sheet_Art_Of(tile);
			if (art >= 0 && out.UsedArts[size_t(art)] == 0u) {
				out.UsedArts[size_t(art)] = 1u;
				area_all += _SheetArts[size_t(art)].Area;
			}
		}
	}
	_SheetJoins.For_Each([&](int from, int to) {
		if ((from < 0 || out.UsedArts[size_t(from)] != 0u) && out.UsedArts[size_t(to)] == 0u) {
			out.UsedArts[size_t(to)] = 1u;
			area_all += _SheetArts[size_t(to)].Area;
		}
	});
	_SheetAreaAll = area_all;
	out.WholeMapLayers = HdTerrain::Choose_Layer_Count(area_all, HdTerrain::MAX_PAGES);

	out.UsedItems.assign(_HdSourceItems.size(), 0u);
	out.NearItems.assign(_HdSourceItems.size(), 0u);
	if (active_cells.empty() || _SheetArts.empty()) {
		out.ViewLayers = out.WholeMapLayers;
		out.ScanMs = FrameProf::Get().On ? FrameProf::Ms_Since(t0) : 0.0;
		return out;
	}

	// Widest-zoom window in (u = x - y, v = x + y) cell coordinates, matching Sheets_Look_Ahead's margin and Cover_Rise.
	Rect screen = Tactical_Screen_Rect();
	int const screen_w = std::max({ screen.Width, view.TactW, _CurrentView.TactW, 1024 });
	int const screen_h = std::max({ screen.Height, view.TactH, _CurrentView.TactH, 768 });
	int const cover_rise = (TacticalMap != nullptr) ? TacticalMap->Cover_Rise() : 160;
	int const win_u = (screen_w + 128 + (ISO_TILE_PIXEL_W / 2 - 1)) / (ISO_TILE_PIXEL_W / 2) + 2;
	int const win_v = (screen_h + 128 + cover_rise + (ISO_TILE_PIXEL_H / 2 - 1)) / (ISO_TILE_PIXEL_H / 2) + 2;

	HdTerrain::ViewWindowScanner scanner;
	if (!keep_all_sheets) {
		scanner.Reset(u_min, u_max, v_min, v_max, win_u, win_v);
		scanner.Reserve(active_cells.size() * 2u, _HdSourceItems.size());
		if (Options.GrassBlades && !TheaterPlants.empty()) {
			scanner.Set_Fixed_Area(uint64_t(HdTerrain::PAGE_1X) * 160u);
		}
	}

	// Focus cell from the actual starting camera view (falling back to Views[0] / Home).
	Cell focus(-1, -1);
	if (TacticalMap != nullptr && view.TactW > 0 && view.TactH > 0) {
		Point2D const mid(view.TacPixelX + view.TactW / 2, view.TacPixelY + view.TactH / 2);
		Coord const lep = Coord(TacticalMap->Pixel_To_Lepton(mid), 0);
		Cell const c(MapBounds::Cell_Of(lep.X, CELL_LEPTON_W), MapBounds::Cell_Of(lep.Y, CELL_LEPTON_H));
		if (Map.Is_Valid(c)) {
			focus = c;
		}
	}
	if (!Map.Is_Valid(focus) && Scen != nullptr && Map.Is_Valid(Scen->Views[0])) {
		focus = Scen->Views[0];
	} else if (!Map.Is_Valid(focus) && Scen != nullptr && Scen->Is_Valid_Waypoint(Scen->Home)) {
		focus = Scen->Get_Waypoint_Cell(Scen->Home);
	}
	bool const has_focus = Map.Is_Valid(focus);
	int const focus_u = has_focus ? (int(focus.X) - int(focus.Y)) : 0;
	int const focus_v = has_focus ? (int(focus.X) + int(focus.Y)) : 0;
	int const near_half_u = win_u / 2 + 12;
	int const near_half_v = win_v / 2 + 12;
	int const mid_half_u = win_u + 24;
	int const mid_half_v = win_v + 24;

	// Precompute per-art flag for special slot offsets (>= 64, excluding 256..319 bent motion) so ordinary tiles skip extra lookups.
	std::vector<uint8_t> art_has_special(_SheetArts.size(), 0u);
	for (size_t a = 0; a < _SheetArts.size(); ++a) {
		if (out.UsedArts[a] == 0u) {
			continue;
		}
		for (auto const & [key, index] : _SheetArts[a].Items) {
			HdSourceItem const & item = _HdSourceItems[size_t(index)];
			if (item.Slot >= 64u && !(item.IsExtra == 1u && item.Slot >= 256u && item.Slot < 320u && item.W1x == TILE_W && item.H1x == MotionMap::Rows(TILE_H))) {
				art_has_special[a] = 1u;
				break;
			}
		}
	}

	// Precompute per-tile-type dimensions (without triggering disk loads) and distinct-art variant chains.
	struct TypeMeta
	{
		int Width = 1;
		int Height = 1;
		int TileCount = 1;
		bool MultiArt = false;
		bool IsFarm = false;
		uint8_t VarCount = 0;
		IsometricTileTypeClass const * Vars[32] = {};
	};
	std::vector<TypeMeta> meta;
	meta.resize(size_t(type_count));
	for (int t = 0; t < type_count; ++t) {
		if (seen[size_t(t)] == 0u) {
			continue;
		}
		IsometricTileTypeClass const * const head = IsometricTileTypes[t];
		if (head == nullptr) {
			continue;
		}
		TypeMeta & m = meta[size_t(t)];
		IsoTileSet const * const set = static_cast<IsoTileSet const *>(head->ObjectTypeClass::Get_Image_Data());
		if (set != nullptr && set->Tile_Count() > 0) {
			m.Width = std::max(set->Map_Width(), 1);
			m.Height = std::max(set->Map_Height(), 1);
			m.TileCount = std::max(set->Tile_Count(), 1);
		} else {
			m.Width = std::max(head->Width, 1);
			m.Height = std::max(head->Height, 1);
			m.TileCount = m.Width * m.Height;
		}
		m.IsFarm = HalfCliff::Is_Farm_Ground(IsometricTileTypeClass::Further_Set(IsometricTileType(t)));
		int const first_art = Sheet_Art_Of(head);
		IsometricTileTypeClass const * var = head;
		for (int v = 0; var != nullptr && v < 32 && (v == 0 || var != head); ++v, var = var->NextTileTypeInSet) {
			m.Vars[m.VarCount++] = var;
			if (Sheet_Art_Of(var) != first_art) {
				m.MultiArt = true;
			}
		}
	}

	bool const is_blue_zone = Theater_Traits(_HdTheater).IsBlueZone;
	bool const is_snow = Theater_Traits(_HdTheater).IsSnow;
	std::vector<uint8_t> seen_base(_HdSourceItems.size(), 0u);
	std::vector<uint8_t> seen_shelf(_HdSourceItems.size(), 0u);
	if (Options.GrassBlades && !TheaterPlants.empty()) {
		out.ShelfArea += uint64_t(HdTerrain::PAGE_1X) * 160u;
	}

	auto const mark_item = [&](int idx, uint8_t near_tier) {
		if (idx >= 0 && size_t(idx) < out.UsedItems.size()) {
			out.UsedItems[size_t(idx)] = 1u;
			if (near_tier > out.NearItems[size_t(idx)]) {
				out.NearItems[size_t(idx)] = near_tier;
			}
		}
	};

	auto const find_item = [](SheetArt const & art, int pic, int slot, int part) -> int {
		auto const it = art.Items.find(Sheet_Item_Key(pic, slot, part));
		return (it != art.Items.end()) ? it->second : -1;
	};

	auto const record_place = [&](int u, int v, uint8_t near_tier, int art_idx, int pic, int slot, bool is_water_ramp, bool to_window) {
		SheetArt const & art = _SheetArts[size_t(art_idx)];
		int const own0 = find_item(art, pic, slot, 0);
		int const map2 = find_item(art, pic, slot, 2);
		int const own1 = find_item(art, pic, slot, 1);
		int const bent = (slot < 64) ? find_item(art, pic, 256 + slot, 1) : -1;
		mark_item(own0, near_tier);
		mark_item(map2, near_tier);
		mark_item(own1, near_tier);
		mark_item(bent, near_tier);
		// Keep picture 0 fallback ready in Tier 1 packed RAM.
		if (pic != 0) {
			mark_item(find_item(art, 0, slot, 0), 0u);
			mark_item(find_item(art, 0, slot, 2), 0u);
			mark_item(find_item(art, 0, slot, 1), 0u);
		}
		if (own0 >= 0 || map2 >= 0) {
			int rows = 2 * TILE_H;
			if (own0 >= 0 && _SheetMotionOf[size_t(own0)] >= 0) {
				rows += MotionMap::Rows(TILE_H);
			}
			if (own0 >= 0 && _SheetLightOf[size_t(own0)] >= 0) {
				rows += MotionMap::Rows(TILE_H);
			}
			uint32_t const area = uint32_t(TILE_W + 2 * HdTerrain::PAD_1X) * uint32_t(rows + 2 * HdTerrain::PAD_1X);
			uint32_t const id = uint32_t(own0 >= 0 ? own0 : map2);
			if (id < seen_base.size() && seen_base[id] == 0u) {
				seen_base[id] = 1u;
				++out.UniqueBaseDiamonds;
				out.MaxBaseRows = std::max(out.MaxBaseRows, rows);
				if (rows == 2 * TILE_H) {
					out.BaseArea += area;
				} else {
					out.ShelfArea += area;
				}
			}
			if (to_window) {
				scanner.Add(u, v, id, area);
			}
		}
		if (own1 >= 0) {
			HdSourceItem const & item = _HdSourceItems[size_t(own1)];
			int const w = int(item.W1x);
			int const h = int(item.H1x);
			int rows = (is_water_ramp && map2 >= 0) ? (2 * h) : h;
			if (_SheetMotionOf[size_t(own1)] >= 0) {
				rows += MotionMap::Rows(h);
			}
			if (_SheetLightOf[size_t(own1)] >= 0) {
				rows += MotionMap::Rows(h);
			}
			uint32_t const area = uint32_t(w + 2 * HdTerrain::PAD_1X) * uint32_t(rows + 2 * HdTerrain::PAD_1X);
			if (size_t(own1) < seen_shelf.size() && seen_shelf[size_t(own1)] == 0u) {
				seen_shelf[size_t(own1)] = 1u;
				out.ShelfArea += area;
			}
			if (to_window) {
				scanner.Add(u, v, uint32_t(own1), area);
			}
		}
	};

	static int const SPECIAL_OFFSETS[] = {
		64, 128, 192,
		256, 264, 272, 280, 288, 296, 304, 312, 320, 328, 336, 344
	};

	auto const scan_variant = [&](Cell const & cell, CellClass const & cc, TypeMeta const & m, IsometricTileTypeClass const * tile,
		int u, int v, uint8_t near_tier, bool to_window) {
		int art_idx = Sheet_Art_Of(tile);
		int const slot = int(cc.SubTile) % m.TileCount;
		if (art_idx < 0 && cc.ITType != ISOTILE_NONE && int(cc.ITType) != int(TILE_CLEAR)) {
			return;
		}
		art_idx = _SheetJoins.Pick({ art_idx, slot }, [&cell](int side) {
			static constexpr int DX[] = { 1, 0, -1, 0 };
			static constexpr int DY[] = { 0, 1, 0, -1 };
			Cell const at(cell.X + DX[side], cell.Y + DY[side]);
			if (Map.Is_Valid(at)) {
				CellClass const & other = Map[at];
				int const otype = int(other.ITType);
				if (otype >= 0 && otype < IsometricTileTypes.Count()) {
					int const other_art = Sheet_Art_Of(IsometricTileTypes[otype]);
					if (other_art >= 0) {
						return HdTerrain::Joins::Cut{ other_art, int(other.SubTile) };
					}
				}
			}
			return HdTerrain::Joins::OPEN;
		});
		if (art_idx < 0) {
			return;
		}
		int const bx = int(cell.X) - slot % m.Width;
		int const by = int(cell.Y) - slot / m.Width;
		size_t const place = size_t(std::clamp(bx, 0, FIELD_N - 1)) + size_t(std::clamp(by, 0, FIELD_N - 1)) * size_t(FIELD_N);
		uint8_t const * const noise = &_SheetNoise[place * 4u];
		HdTerrain::PictureSet const & pictures = _SheetArts[size_t(art_idx)].Pictures;
		bool const use_prox = Quarantine::Should_Use_Proximity_Stage(is_blue_zone, m.IsFarm, pictures.Has_Stages());
		bool const use_step_pick = cc.Is_Tile_Rock_Step() || cc.Is_Tile_Cliff() || cc.Is_Half_Cliff_Rock() || cc.Is_Tile_Rock_Slope();
		bool const is_water_ramp = (cc.Ramp == 3 || cc.Ramp == 4);

		auto const add_for_row = [&](HdTerrain::PictureSet::Row const & row, bool row_to_window) {
			if (row.Count <= 0) {
				return;
			}
			int const pic = row.Pictures[use_step_pick ? PictureRow::Pick_Step(bx, by, m.Width, m.Height, row.Count)
				: PictureRow::Pick(bx, by, m.Width, m.Height, row.Count)];
			record_place(u, v, near_tier, art_idx, pic, slot, is_water_ramp, row_to_window);
			if (Is_Over_Water(cc)) {
				record_place(u, v, near_tier, art_idx, pic, HdTerrain::Below_Slot(slot, m.TileCount), false, row_to_window);
			}
			if (art_has_special[size_t(art_idx)] != 0u) {
				// Model bank and approach slots replace the cell's normal slot rather than drawing alongside it:
				// include all matching offsets in UsedItems/NearItems for read-ahead, not as extra simultaneous page area.
				SheetArt const & art = _SheetArts[size_t(art_idx)];
				for (int const off : SPECIAL_OFFSETS) {
					int const s2 = slot + off;
					if (art.Items.count(Sheet_Item_Key(pic, s2, 0)) != 0 || art.Items.count(Sheet_Item_Key(pic, s2, 1)) != 0) {
						record_place(u, v, near_tier, art_idx, pic, s2, false, false);
					}
				}
			}
		};

		if (use_prox) {
			for (int stage = 0; stage < HdTerrain::PICTURE_STAGES; ++stage) {
				// A staged cell displays one stage at a time (count stage 0 in window area; keep all 3 stages in UsedItems).
				add_for_row(pictures.Row_Of_Stage(stage), to_window && stage == 0);
			}
		} else {
			add_for_row(pictures.Row_At(float(noise[0]) / 255.0f, float(noise[1]) / 255.0f, HdTerrain::Place_Hash(bx, by)), to_window);
		}
	};

	for (uint32_t const packed_xy : active_cells) {
		int const x = int(packed_xy & 0xFFFFu);
		int const y = int(packed_xy >> 16);
		Cell const cell(x, y);
		CellClass const & cc = Map[cell];
		int const type = (cc.ITType == ISOTILE_NONE) ? int(TILE_CLEAR) : int(cc.ITType);
		if (type < 0 || type >= type_count) {
			continue;
		}
		TypeMeta const & m = meta[size_t(type)];
		if (m.VarCount == 0) {
			continue;
		}
		int const u = x - y;
		int const v = x + y;
		uint8_t near_tier = 0u;
		if (has_focus) {
			int const du = std::abs(u - focus_u);
			int const dv = std::abs(v - focus_v);
			if (du <= near_half_u && dv <= near_half_v) {
				near_tier = 2u;
			} else if (du <= mid_half_u && dv <= mid_half_v) {
				near_tier = 1u;
			}
		}
		if (!m.MultiArt || m.VarCount == 1) {
			scan_variant(cell, cc, m, m.Vars[0], u, v, near_tier, !keep_all_sheets);
		} else {
			int const primary_idx = GroundVar::Plain_Variant(_GvarSeed, x, y, int(m.VarCount));
			scan_variant(cell, cc, m, m.Vars[primary_idx], u, v, near_tier, !keep_all_sheets);
			for (int vi = 0; vi < int(m.VarCount); ++vi) {
				if (vi != primary_idx) {
					scan_variant(cell, cc, m, m.Vars[vi], u, v, near_tier, false);
				}
			}
		}
	}

	// Ensure dynamically swapped sets (snow ice cracking/refreezing + ice shores, bridge damage/repair, destroyable cliffs + rubble slopes,
	// breakable slopes' fallen partners, crater ramps, and editor/LivePlay) stay in UsedItems so motion/glow maps are kept; runtime-only
	// tiles get UsedItems=2 so their pictures stream last in read-ahead order.
	bool has_bridge = false;
	bool has_train_bridge = false;
	bool has_narrow_bridge = false;
	bool has_dcliff = false;
	std::vector<uint8_t> dynamic_types(size_t(type_count), 0u);
	auto const in_base = [](IsometricTileTypeClass const * tile, IsometricTileType set_base) {
		return set_base != ISOTILE_INVALID && tile->TileSetBaseID == int(set_base);
	};
	for (int t = 0; t < type_count; ++t) {
		if (seen[size_t(t)] == 0u || IsometricTileTypes[t] == nullptr) {
			continue;
		}
		IsometricTileTypeClass const * const head = IsometricTileTypes[t];
		has_bridge = has_bridge || in_base(head, IsometricTileTypeClass::BridgeSet);
		has_train_bridge = has_train_bridge || in_base(head, IsometricTileTypeClass::TrainBridgeSet);
		has_narrow_bridge = has_narrow_bridge || in_base(head, IsometricTileTypeClass::NarrowBridgeSet);
		has_dcliff = has_dcliff || in_base(head, IsometricTileTypeClass::DestroyableCliffs);
		if (IsometricTileTypeClass::Further_Set(IsometricTileType(t)) == HalfCliff::FURTHER_BREAKABLE_SLOPES) {
			IsometricTileType const partner = IsometricTileTypeClass::Breakable_Partner(IsometricTileType(t));
			if (partner != ISOTILE_INVALID && int(partner) >= 0 && int(partner) < type_count) {
				dynamic_types[size_t(partner)] = 1u;
			}
		}
	}
	auto const mark_all_of_art = [&](int art_idx, uint8_t mark) {
		if (art_idx < 0 || size_t(art_idx) >= _SheetArts.size()) {
			return;
		}
		for (auto const & [key, index] : _SheetArts[size_t(art_idx)].Items) {
			if (out.UsedItems[size_t(index)] == 0u) {
				out.UsedItems[size_t(index)] = mark;
			}
		}
	};
	if (keep_all_sheets) {
		for (size_t a = 0; a < _SheetArts.size(); ++a) {
			if (out.UsedArts[a] != 0u) {
				mark_all_of_art(int(a), 1u);
			}
		}
	} else {
		for (int t = 0; t < type_count; ++t) {
			IsometricTileTypeClass const * const head = IsometricTileTypes[t];
			if (head == nullptr) {
				continue;
			}
			bool const dynamic_set = dynamic_types[size_t(t)] != 0u
				|| in_base(head, IsometricTileTypeClass::RampStart)
				|| in_base(head, IsometricTileTypeClass::RampSmooth)
				|| (is_snow && (in_base(head, IsometricTileTypeClass::Ice1Set)
					|| in_base(head, IsometricTileTypeClass::Ice2Set) || in_base(head, IsometricTileTypeClass::Ice3Set)
					|| in_base(head, IsometricTileTypeClass::IceShoreSet)))
				|| (has_bridge && in_base(head, IsometricTileTypeClass::BridgeSet))
				|| (has_train_bridge && in_base(head, IsometricTileTypeClass::TrainBridgeSet))
				|| (has_narrow_bridge && in_base(head, IsometricTileTypeClass::NarrowBridgeSet))
				|| (has_dcliff && (in_base(head, IsometricTileTypeClass::DestroyableCliffs)
					|| in_base(head, IsometricTileTypeClass::SlopeSetPieces)));
			if (!dynamic_set) {
				continue;
			}
			IsometricTileTypeClass const * var = head;
			for (int v = 0; var != nullptr && v < 32 && (v == 0 || var != head); ++v, var = var->NextTileTypeInSet) {
				mark_all_of_art(Sheet_Art_Of(var), 2u);
			}
		}
	}

	out.PeakViewArea = keep_all_sheets ? area_all : scanner.Peak_Area();
	out.ViewLayers = keep_all_sheets ? out.WholeMapLayers : HdTerrain::Choose_View_Layer_Count(out.PeakViewArea, out.WholeMapLayers, HdTerrain::MAX_PAGES);
	out.ScanMs = FrameProf::Get().On ? FrameProf::Ms_Since(t0) : 0.0;
	return out;
}


// Decodes either a Zstandard (HDP_VERSION_ZSTD) or zlib (HDP_VERSION_PACKED) terrain tile stream.
static int Unpack_Hdp_Stream(char * to, int size, char const * from, int from_size)
{
	if (to == nullptr || from == nullptr || size < 0 || from_size <= 0) {
		return -1;
	}
	if (ZstdFile::Is_Zstd_Frame(reinterpret_cast<uint8_t const *>(from), size_t(from_size))) {
		return ZstdFile::Decompress_Exact(
			reinterpret_cast<uint8_t const *>(from), size_t(from_size),
			reinterpret_cast<uint8_t *>(to), size_t(size)) ? size : -1;
	}
	return stbi_zlib_decode_buffer(to, size, from, from_size);
}


/// Has the pictures of this map's tiles read ahead. Packed theatres keep compressed bytes in Tier 1 RAM and a bounded LRU of unpacked copies in Tier 2 RAM.
static void Sheets_Read_Ahead(SheetMapScan const & scan, bool keep_all_sheets)
{
	static constexpr uint64_t MB = 1024u * 1024u;
	MEMORYSTATUSEX memory = {};
	memory.dwLength = sizeof(memory);
	uint64_t const avail = (sizeof(size_t) >= 8 && GlobalMemoryStatusEx(&memory) != 0) ? memory.ullAvailPhys : 0u;
	uint64_t const packed_limit = std::clamp<uint64_t>(avail / 10u, 192u * MB, 512u * MB);
	uint64_t const unpacked_limit = std::clamp<uint64_t>(avail / 24u, 96u * MB, 256u * MB);
	std::vector<ReadAhead::FileSlice> slices(_SheetPicturePaths.size());
	for (size_t i = 0; i < _SheetPicturePaths.size(); ++i) {
		std::error_code error;
		if (i < _SheetPictureFiles.size() && !_SheetPictureFiles[i].Host_Path().empty()) {
			slices[i].Path = _SheetPictureFiles[i].Host_Path();
			slices[i].BaseOffset = _SheetPictureFiles[i].Base_Offset();
		} else if (std::filesystem::is_regular_file(_SheetPicturePaths[i], error) && !error) {
			slices[i].Path = _SheetPicturePaths[i];
			slices[i].BaseOffset = 0u;
		}
	}

	std::vector<ReadAhead::Part> parts[4];
	for (size_t i = 0; i < _HdSourceItems.size(); ++i) {
		if (i >= scan.UsedItems.size() || scan.UsedItems[i] == 0u) {
			continue;
		}
		HdSourceItem const & item = _HdSourceItems[i];
		if (item.PackIndex >= slices.size() || slices[item.PackIndex].Path.empty()) {
			continue;
		}
		bool const packed = _SheetPackPacked[item.PackIndex] != 0u;
		uint8_t const near_tier = (i < scan.NearItems.size()) ? scan.NearItems[i] : 0u;
		bool const dynamic_only = (scan.UsedItems[i] >= 2u);
		ReadAhead::Part part;
		part.File = item.PackIndex;
		part.At = item.DataOffset;
		part.Id = int(i);
		part.UnpackNow = packed && !dynamic_only && near_tier >= 2u && !keep_all_sheets;
		if (packed && (item.MipCount == 1u || item.MipCount == 2u)) {
			part.W4x = uint16_t(item.W1x * HdTerrain::SCALE);
			part.H4x = uint16_t(item.H1x * HdTerrain::SCALE);
		}
		for (int density = HdTerrain::SCALE; density > 0; density /= 2) {
			int const stream = HdTerrain::Picture_Stream(density);
			part.Size[stream] = item.MipBytes[stream];
			part.Raw[stream] = packed ? HdTerrain::Picture_Bytes(item.W1x, item.H1x, density) : 0u;
		}
		size_t const bucket = dynamic_only ? 3u : ((near_tier >= 2u) ? 0u : ((near_tier == 1u) ? 1u : 2u));
		parts[bucket].push_back(part);
	}
	for (std::vector<ReadAhead::Part> & p : parts) {
		std::sort(p.begin(), p.end(), [](ReadAhead::Part const & a, ReadAhead::Part const & b) {
			return (a.File != b.File) ? (a.File < b.File) : (a.At < b.At);
		});
	}
	parts[0].insert(parts[0].end(), parts[1].begin(), parts[1].end());
	parts[0].insert(parts[0].end(), parts[2].begin(), parts[2].end());
	parts[0].insert(parts[0].end(), parts[3].begin(), parts[3].end());
	_SheetWorkerUnpackedLogged = 0u;
	_SheetAheadRequests = 0u;
	_SheetAheadRequestsLogged = 0u;
	_SheetWorkerLogSerial = _PrepareSerial;
	_SheetWorkerLogAt = FrameProf::Now();
	if (!parts[0].empty()) {
		_SheetReadAhead.Set_Worker_Hooks({
			[]() { BgThread::Configure_Worker(L"ReadAhead", true); },
			[](void (*fn)(void *), void * ctx) {
				BgQuota::Permit const permit(BgQuota::Class::FastBg);
				fn(ctx);
			}
		});
		if (_SheetPacked) {
			int const workers = std::max(1, CpuTopo::Current().ReadAheadWorkers);
			_SheetReadAhead.Start_Tiered(std::move(slices), std::move(parts[0]), packed_limit, unpacked_limit,
				int(_HdSourceItems.size()), Unpack_Hdp_Stream, workers, true);
		} else {
			_SheetReadAhead.Start(std::move(slices), std::move(parts[0]), 512u * MB, 0, nullptr, 1);
		}
	}
}


static void Sheets_Load_Joins(std::string const & dir, std::unordered_map<std::string, int> const & names)
{
	HdPackFile file;
	if (!file.Open(dir + "\\joins.txt")) {
		return;
	}
	auto const fits = [](HdTerrain::Joins::Cut cut, int target) {
		auto const & to = _SheetArts[target].Items;
		if (cut == HdTerrain::Joins::OPEN) {
			auto const item = to.find(Sheet_Item_Key(0, 0, 0));
			return item != to.end() && _HdSourceItems[item->second].W1x == TILE_W && _HdSourceItems[item->second].H1x == TILE_H
				&& !to.contains(Sheet_Item_Key(0, 0, 1)) && !to.contains(Sheet_Item_Key(0, 0, 2));
		}
		auto const & from = _SheetArts[cut.first].Items;
		for (int part = 0; part < 3; ++part) {
			uint32_t const key = Sheet_Item_Key(0, cut.second, part);
			if (from.contains(key) != to.contains(key)) {
				return false;
			}
			if (from.contains(key)) {
				auto const & a = _HdSourceItems[from.at(key)];
				auto const & b = _HdSourceItems[to.at(key)];
				if (a.W1x != b.W1x || a.H1x != b.H1x) {
					return false;
				}
			}
		}
		return from.contains(Sheet_Item_Key(0, cut.second, 0));
	};
	if (file.Size() <= 1024 * 1024) {
		std::string text(size_t(file.Size()), '\0');
		if (file.Read(0, text.data(), text.size()) && _SheetJoins.Load(text, names, fits)) {
			DebugString("[HDTERRAIN] Loaded %s\\joins.txt\n", dir.c_str());
			return;
		}
	}
	DebugString("[HDTERRAIN] Invalid %s\\joins.txt, using ordinary tile pictures\n", dir.c_str());
}


/// Reads the indices of the files ground_<name>.hdg beside the open ground.hdg, whose sheets replace its own of the same role and number; the last by name wins.
static void Sheets_Load_More(std::string const & sheet_dir)
{
	_SheetMoreFiles.clear();
	std::vector<std::string> const paths = Hd_Pack_Paths(sheet_dir, "ground", ".hdg");
	constexpr size_t MORE_DECOMP_BUDGET_BYTES = 1024ull * 1024ull * 1024ull;
	size_t decomp_used = 0u;
	for (size_t i = 1; i < paths.size() && _SheetMoreFiles.size() < 255u; ++i) {
		size_t const budget_left = (decomp_used < MORE_DECOMP_BUDGET_BYTES) ? (MORE_DECOMP_BUDGET_BYTES - decomp_used) : 0u;
		if (budget_left == 0u) {
			DebugString("[HDTERRAIN] %s skipped: cumulative ground sheet decompression budget exhausted\n", paths[i].c_str());
			break;
		}
		HdPackFile file;
		uint8_t head[HdTerrain::HDG_INDEX_BYTES_MAX];
		std::vector<HdTerrain::SheetRef> more;
		if (!file.Open_Maybe_Zstd(paths[i], std::min<size_t>(512ull * 1024ull * 1024ull, budget_left))
			|| !file.Read(0, head, size_t(std::min<uint64_t>(sizeof(head), file.Size())))
			|| !HdTerrain::Parse_Hdg_Index(head, size_t(std::min<uint64_t>(sizeof(head), file.Size())), file.Size(), more, false)) {
			DebugString("[HDTERRAIN] %s is damaged or not of version %u or %u; not used\n", paths[i].c_str(), unsigned(HdTerrain::HDG_VERSION), unsigned(HdTerrain::HDG_VERSION_BC));
			continue;
		}
		if (more[0].Packed != _SheetRefs[0].Packed) {
			DebugString("[HDTERRAIN] %s is not of the version of the ground.hdg beside it; not used\n", paths[i].c_str());
			continue;
		}
		int const put = HdTerrain::Put_Sheets(_SheetRefs, more, uint8_t(_SheetMoreFiles.size() + 1u));
		if (put <= 0) {
			DebugString("[HDTERRAIN] %s: 0 of its %d ground sheets used; released\n", paths[i].c_str(), int(more.size()));
			continue;
		}
		decomp_used += file.Memory_Bytes();
		_SheetMoreFiles.push_back(std::move(file));
		DebugString("[HDTERRAIN] %s: %d of its %d ground sheets used\n", paths[i].c_str(), put, int(more.size()));
	}
}


/// Puts a sheet's levels into a layer of the two arrays. The pixels of version 1 are split into colour and height. False: the file cannot be read.
static bool Sheet_Load_Levels(HdPackFile & file, HdTerrain::SheetRef const & sheet, uint16_t layer)
{
	uint64_t at = sheet.DataOffset;
	if (sheet.Packed) {
		for (bool const height : { false, true }) {
			for (int m = 0; m < HdTerrain::SHEET_LEVELS; ++m) {
				uint16_t const side = uint16_t(HdTerrain::PAGE_4X >> m);
				bgfx::Memory const * const mem = bgfx::alloc(HdTerrain::Sheet_Blocks(m) * (height ? HdTerrain::BC4_BLOCK_BYTES : HdTerrain::BC7_BLOCK_BYTES));
				bool const read = file.Read(at, mem->data, mem->size);
				at += mem->size;
				bgfx::updateTexture2D(height ? _SheetHeightTex : _SheetColourTex, layer, uint8_t(m), 0, 0, side, side, mem);
				if (!read) {
					return false;
				}
			}
		}
		return true;
	}
	auto const send = [layer](int m, int side, bgfx::Memory const * rgba) {
		bgfx::Memory const * const height = bgfx::alloc(uint32_t(side * side));
		for (int i = 0; i < side * side; ++i) {
			height->data[i] = rgba->data[i * 4 + 3];
		}
		bgfx::updateTexture2D(_SheetHeightTex, layer, uint8_t(m), 0, 0, uint16_t(side), uint16_t(side), height);
		bgfx::updateTexture2D(_SheetColourTex, layer, uint8_t(m), 0, 0, uint16_t(side), uint16_t(side), rgba);
	};
	for (int m = 0; m < HdTerrain::MIP_COUNT; ++m) {
		int const side = HdTerrain::PAGE_4X >> m;
		bgfx::Memory const * const mem = bgfx::alloc(uint32_t(side * side * 4));
		bool const read = file.Read(at, mem->data, mem->size);
		at += mem->size;
		// The walkable-ground bias reaches LOD 2.30, but the pack ends at LOD 2.
		if (read && m == HdTerrain::MIP_COUNT - 1) {
			int const half_side = side / 2;
			bgfx::Memory const * const low = bgfx::alloc(uint32_t(half_side * half_side * 4));
			for (int y = 0; y < half_side; ++y) {
				for (int x = 0; x < half_side; ++x) {
					uint8_t const * const top = mem->data + (y * side + x) * 8;
					uint8_t const * const bottom = top + side * 4;
					for (int c = 0; c < 4; ++c) {
						low->data[(y * half_side + x) * 4 + c] = uint8_t((top[c] + top[c + 4] + bottom[c] + bottom[c + 4] + 2) / 4);
					}
				}
			}
			send(m + 1, half_side, low);
		}
		send(m, side, mem);
		if (!read) {
			return false;
		}
	}
	return true;
}


/// Reads the index of a theatre's sheets and of the pictures over them (including optional Env\<slug> overrides) and puts the sheets into video memory. False: they cannot be used, and the 8-bit tiles are drawn.
static bool Sheets_Load(std::string const & dir, char const * ext, std::string const & env_dir, std::string const & sheet_dir, GpuTerrainView const & view)
{
	uint8_t head[HdTerrain::HDG_INDEX_BYTES_MAX];
	size_t const head_size = size_t(std::min<uint64_t>(sizeof(head), _SheetFile.Size()));
	if (!_SheetFile.Read(0, head, head_size) || !HdTerrain::Parse_Hdg_Index(head, head_size, _SheetFile.Size(), _SheetRefs)) {
		DebugString("[HDTERRAIN] %s\\ground.hdg is damaged or not of version %u or %u; not used\n", dir.c_str(), unsigned(HdTerrain::HDG_VERSION), unsigned(HdTerrain::HDG_VERSION_BC));
		return false;
	}
	Sheets_Load_More(sheet_dir);
	bool const snow_sheets = Theater_Traits(_HdTheater).IsSnow;
	if (snow_sheets ? !bgfx::isValid(_TerrainSheetsSnowProgram) : !bgfx::isValid(_TerrainSheetsProgram)) {
		DebugString("[HDTERRAIN] %s: no shader for ground of sheets here; not used\n", ext);
		return false;
	}

	bool const packed_sheets = _SheetRefs[0].Packed;
	bgfx::TextureFormat::Enum const colour_format = packed_sheets ? bgfx::TextureFormat::BC7 : bgfx::TextureFormat::RGBA8;
	bgfx::TextureFormat::Enum const height_format = packed_sheets ? bgfx::TextureFormat::BC4 : bgfx::TextureFormat::R8;
	uint32_t const * const formats = bgfx::getCaps()->formats;
	if ((formats[colour_format] & formats[height_format] & BGFX_CAPS_FORMAT_TEXTURE_2D) == 0) {
		DebugString("[HDTERRAIN] %s: this card reads no %s; its ground sheets are not used\n", ext, packed_sheets ? "BC7 or BC4" : "RGBA8 or R8");
		return false;
	}

	std::vector<std::string> pack_paths = Hd_Pack_Paths(dir, "terrain");
	if (!env_dir.empty()) {
		for (std::string const & ep : Hd_Pack_Paths(env_dir, "terrain")) {
			HdPackFile probe;
			if (probe.Open(ep)) {
				pack_paths.push_back(ep);
			}
		}
	}
	std::vector<HdTerrain::HdpPackEntry> all_entries;
	auto const open_pack = [&all_entries](std::string const & path) -> bool {
		if (_SheetPictureFiles.size() >= 65535u) {
			return false;
		}
		HdPackFile file;
		uint8_t lead[HdTerrain::HDP_HEADER_BYTES];
		std::vector<uint8_t> index;
		std::vector<HdTerrain::HdpEntryRef> entries;
		uint16_t version = HdTerrain::HDP_VERSION_OVER;
		uint8_t codec = 0u;
		if (file.Open(path) && file.Read(0, lead, sizeof(lead))) {
			if (HdTerrain::Hdp_Index_Bytes(lead, sizeof(lead), HdTerrain::HDP_VERSION_ZSTD_1X) != 0) {
				version = HdTerrain::HDP_VERSION_ZSTD_1X;
				codec = 3u;
			} else if (HdTerrain::Hdp_Index_Bytes(lead, sizeof(lead), HdTerrain::HDP_VERSION_ZSTD) != 0) {
				version = HdTerrain::HDP_VERSION_ZSTD;
				codec = 2u;
			} else if (HdTerrain::Hdp_Index_Bytes(lead, sizeof(lead), HdTerrain::HDP_VERSION_PACKED) != 0) {
				version = HdTerrain::HDP_VERSION_PACKED;
				codec = 1u;
			}
			index.resize(size_t(std::min<uint64_t>(HdTerrain::Hdp_Index_Bytes(lead, sizeof(lead), version), file.Size())));
		}
		if (index.empty() || !file.Read(0, index.data(), index.size())
			|| !HdTerrain::Parse_Hdp_Index(index.data(), index.size(), file.Size(), version, entries)) {
			return false;
		}
		uint16_t const pack_idx = uint16_t(_SheetPictureFiles.size());
		all_entries.reserve(all_entries.size() + entries.size());
		for (HdTerrain::HdpEntryRef const & r : entries) {
			all_entries.push_back(HdTerrain::HdpPackEntry{ pack_idx, r });
		}
		_SheetPictureFiles.push_back(std::move(file));
		_SheetPackPacked.push_back(codec);
		_SheetPicturePaths.emplace_back(path);
		_SheetPacked = _SheetPacked || (codec != 0u);
		return true;
	};
	if (!open_pack(pack_paths[0])) {
		DebugString("[HDTERRAIN] %s\\terrain.hdp is missing, damaged or not of version %u, %u, %u or %u; its sheets are not used\n",
			dir.c_str(), unsigned(HdTerrain::HDP_VERSION_OVER), unsigned(HdTerrain::HDP_VERSION_PACKED), unsigned(HdTerrain::HDP_VERSION_ZSTD), unsigned(HdTerrain::HDP_VERSION_ZSTD_1X));
		return false;
	}
	for (size_t i = 1; i < pack_paths.size(); ++i) {
		if (!open_pack(pack_paths[i])) {
			DebugString("[HDTERRAIN] %s is damaged or not of version %u, %u, %u or %u; not used\n",
				pack_paths[i].c_str(), unsigned(HdTerrain::HDP_VERSION_OVER), unsigned(HdTerrain::HDP_VERSION_PACKED), unsigned(HdTerrain::HDP_VERSION_ZSTD), unsigned(HdTerrain::HDP_VERSION_ZSTD_1X));
		}
	}
	std::unordered_map<std::string, int> art_by_file;
	Sheets_Sort_Pictures(all_entries, art_by_file);
	Sheets_Load_Joins(dir, art_by_file);
	Sheets_Load_Maps(dir, env_dir, "motion", _SheetMotion, _SheetMotionOf, "move");
	Sheets_Load_Maps(dir, env_dir, "glow", _SheetLight, _SheetLightOf, "shine at night");
	_SheetArtOf.assign(IsometricTileTypes.Count(), -1);
	_SheetVariants.assign(_SheetArtOf.size(), {});
	int matched = 0;
	Hd_For_Each_Tile_File(ext, [&art_by_file, &matched](IsometricTileTypeClass const * tile, char const * file) {
		auto art = art_by_file.find(file);
		if (art == art_by_file.end()) {
			char alias_buf[24];
			char const * const aliased = Hd_Art_Alias(file, alias_buf);
			if (aliased != file) {
				art = art_by_file.find(aliased);
			}
		}
		int const id = int(tile->HeapID);
		if (art != art_by_file.end() && id >= 0 && size_t(id) < _SheetArtOf.size()) {
			if (tile == IsometricTileTypes[id]) {
				_SheetArtOf[id] = art->second;
			} else {
				_SheetVariants[id].emplace_back(tile, art->second);
			}
			++matched;
		} else if (id >= 0 && size_t(id) < _SheetArtOf.size() && tile != IsometricTileTypes[id] && _SheetArtOf[id] >= 0) {
			// A pack that keeps all looks of a piece under one name knows no lettered files: they show the piece's pictures.
			_SheetVariants[id].emplace_back(tile, _SheetArtOf[id]);
		}
	});

	bgfx::Stats const * const stats = bgfx::getStats();
	int64_t const eff_max = (stats != nullptr) ? MemStats::Effective_Card_Budget_Signed(stats->gpuMemoryMax) : 0;
	bool const known = stats != nullptr && eff_max > 0 && stats->gpuMemoryUsed >= 0;
	// The last map's array may have gone in this very frame.
	int64_t const given_back = (_PrepareSerial - _HdGivenBackAt <= STATS_LAG) ? _HdGivenBack : 0;
	int64_t const free_bytes = known ? HdTerrain::Free_After_Release(eff_max, stats->gpuMemoryUsed, _HdUsedThen, given_back) : -1;
	int const free_mb = known ? int(free_bytes >> 20) : -1;
	bool const keep_all_sheets = LivePlay::Active() || LivePlay::Pending();
	SheetMapScan const scan = Sheets_Scan_Map_Views(keep_all_sheets, view);
	int const wanted = scan.WholeMapLayers;
	int const target_wanted = keep_all_sheets ? wanted : scan.ViewLayers;
	_SheetAreaViewMax = keep_all_sheets ? _SheetAreaAll : std::min(scan.PeakViewArea, _SheetAreaAll);
	_SheetBaseAreaAll = scan.BaseArea;
	_SheetShelfAreaAll = scan.ShelfArea;
	uint32_t const missing = HdTerrain::Make_Sheet_Table(_SheetRefs).Missing;
	if (!scan.HasFields && !keep_all_sheets) {
		HdTerrain::Leave_Out_Fields(_SheetRefs);
	}
	if (!scan.HasPaths && !keep_all_sheets) {
		HdTerrain::Leave_Out_Paths(_SheetRefs);
	}
	int const sheets = int(_SheetRefs.size());
	int const pinned_slot_rows = std::clamp(scan.MaxBaseRows, 2 * TILE_H, 2 * TILE_H + 2 * MotionMap::Rows(TILE_H));
	int const pinned_slots_per_layer = (HdTerrain::PAGE_4X / (TILE_W + 2 * HdTerrain::PAD_1X))
		* (HdTerrain::PAGE_4X / (pinned_slot_rows + 2 * HdTerrain::PAD_1X));
	int pinned_layers = HdTerrain::Plan_Pinned_1x_Layers(scan.UniqueBaseDiamonds, pinned_slots_per_layer, free_bytes);
	int64_t pinned_bytes = int64_t(HdTerrain::Pinned_1x_Card_Bytes(pinned_layers));
	int64_t const free_for_pages = (free_bytes >= 0) ? std::max<int64_t>(0, free_bytes - pinned_bytes) : -1;
	int pages = HdTerrain::Plan_Tile_Layers(sheets, target_wanted, free_for_pages, HdTerrain::Sheet_Card_Bytes(packed_sheets));
	if (pages == 0 && pinned_layers > 0) {
		pinned_layers = 0;
		pinned_bytes = 0;
		pages = HdTerrain::Plan_Tile_Layers(sheets, target_wanted, free_bytes, HdTerrain::Sheet_Card_Bytes(packed_sheets));
	}
	int64_t const sheet_bytes = int64_t(sheets) * int64_t(HdTerrain::Sheet_Card_Bytes(packed_sheets));
	int64_t const page_bytes = int64_t(pages) * int64_t(HdTerrain::LAYER_BYTES);
	int const plan_mb = int((page_bytes + sheet_bytes + pinned_bytes) >> 20);
	if (pages == 0 || !bgfx::isTextureValid(0, false, uint16_t(pages), bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_NONE)) {
		DebugString("[HDTERRAIN] %s: too little video memory for %d ground sheets (%d MB free); 8-bit tiles\n", ext, sheets, free_mb);
		return false;
	}
	auto const make_array = [](int layers, bgfx::TextureFormat::Enum format) {
		return bgfx::createTexture2D(uint16_t(HdTerrain::PAGE_4X), uint16_t(HdTerrain::PAGE_4X), true, uint16_t(layers), format, BGFX_SAMPLER_NONE);
	};
	_HdTileAtlas = make_array(pages, bgfx::TextureFormat::RGBA8);
	_SheetColourTex = make_array(sheets, colour_format);
	_SheetHeightTex = make_array(sheets, height_format);
	if (!bgfx::isValid(_HdTileAtlas) || !bgfx::isValid(_SheetColourTex) || !bgfx::isValid(_SheetHeightTex)) {
		return false;
	}
	if (pinned_layers > 0 && pinned_layers < pages
		&& bgfx::isTextureValid(0, false, uint16_t(pinned_layers), bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_NONE)) {
		int const rg8_w = (pinned_layers == 1) ? HdTerrain::PAGE_4X : (HdTerrain::PAGE_4X * 2);
		int const rg8_h = (pinned_layers <= 2) ? HdTerrain::PAGE_4X : (HdTerrain::PAGE_4X * 2);
		_Pinned1xAtlas = bgfx::createTexture2D(uint16_t(HdTerrain::PAGE_4X), uint16_t(HdTerrain::PAGE_4X), false, uint16_t(pinned_layers), bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_NONE);
		_Pinned1xTileAtlas = bgfx::createTexture2D(uint16_t(rg8_w), uint16_t(rg8_h), false, 1, bgfx::TextureFormat::RG8,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		if (bgfx::isValid(_Pinned1xAtlas) && bgfx::isValid(_Pinned1xTileAtlas)) {
			_Pinned1xLayers = pinned_layers;
			_Pinned1xRg8W = rg8_w;
			_Pinned1xRg8H = rg8_h;
			_Pinned1xSlotRows = pinned_slot_rows;
			_Pinned1xCardBytes = pinned_bytes;
			_Pinned1xPool.Reset(0, pinned_layers, HdTerrain::PAGE_4X, TILE_W, pinned_slot_rows);
		} else {
			if (bgfx::isValid(_Pinned1xAtlas)) bgfx::destroy(_Pinned1xAtlas);
			if (bgfx::isValid(_Pinned1xTileAtlas)) bgfx::destroy(_Pinned1xTileAtlas);
			_Pinned1xAtlas = BGFX_INVALID_HANDLE;
			_Pinned1xTileAtlas = BGFX_INVALID_HANDLE;
			pinned_layers = 0;
			pinned_bytes = 0;
		}
	} else {
		pinned_layers = 0;
		pinned_bytes = 0;
	}
	_HdLayerCount = pages;
	_HdArrayLayers = pages;
	_SheetCardBytes = sheet_bytes;
	_HdArrayMadeAt = _PrepareSerial;
	_SheetsNew = true;
	MemStats::Card[MemStats::GROUND_PAGES].store(page_bytes + _Pinned1xCardBytes, std::memory_order_relaxed);
	MemStats::Card[MemStats::GROUND_SHEETS].store(sheet_bytes, std::memory_order_relaxed);
	// Start tile read-ahead before uploading ground sheets so workers unpack initial-view tiles while sheets upload.
	Sheets_Read_Ahead(scan, keep_all_sheets);
	for (int i = 0; i < sheets; ++i) {
		HdTerrain::SheetRef const & sheet = _SheetRefs[size_t(i)];
		if (!Sheet_Load_Levels((sheet.File == 0) ? _SheetFile : _SheetMoreFiles[size_t(sheet.File) - 1u], sheet, uint16_t(i))) {
			DebugString("[HDTERRAIN] %s\\ground.hdg cannot be read; 8-bit tiles\n", dir.c_str());
			return false;
		}
	}
	_SheetFile.Close();
	_SheetMoreFiles.clear();
	uint64_t const motion_before = _SheetMotion.Bytes();
	uint64_t const light_before = _SheetLight.Bytes();
	if (!keep_all_sheets && (_SheetMotion.Entry_Count() > 0 || _SheetLight.Entry_Count() > 0)) {
		std::vector<uint8_t> keep_motion(size_t(_SheetMotion.Entry_Count()), 0u);
		std::vector<uint8_t> keep_light(size_t(_SheetLight.Entry_Count()), 0u);
		for (size_t i = 0; i < scan.UsedItems.size(); ++i) {
			if (scan.UsedItems[i] == 0u) {
				continue;
			}
			if (i < _SheetMotionOf.size() && _SheetMotionOf[i] >= 0 && size_t(_SheetMotionOf[i]) < keep_motion.size()) {
				keep_motion[size_t(_SheetMotionOf[i])] = 1u;
			}
			if (i < _SheetLightOf.size() && _SheetLightOf[i] >= 0 && size_t(_SheetLightOf[i]) < keep_light.size()) {
				keep_light[size_t(_SheetLightOf[i])] = 1u;
			}
		}
		_SheetMotion.Keep_Only(keep_motion);
		_SheetLight.Keep_Only(keep_light);
	}

	double const peak_view_pages = double(scan.PeakViewArea) / double(uint64_t(HdTerrain::PAGE_1X) * uint64_t(HdTerrain::PAGE_1X));
	DebugString("[HDTERRAIN] %s%s%s: %d ground sheets (roles without one: %05X), %d terrain packs, %d pictures for %d of %d tile files, this map has %d of them (%d map items); %d pages for pictures (view scan %.1f ms, noise %.1f ms: peak %.1f raw pages -> %d, whole map %d); %d MB of video memory planned, %d of them for the sheets (%s), %d MB were free; motion/glow RAM %d->%d MB\n",
		ext, env_dir.empty() ? "" : " env=", env_dir.empty() ? "" : env_dir.c_str(),
		sheets, unsigned(missing) & 0x3FFFEu, int(_SheetPictureFiles.size()), int(_HdSourceItems.size()), matched, int(IsometricTileTypes.Count()),
		int(std::count(scan.UsedArts.begin(), scan.UsedArts.end(), uint8_t(1))),
		int(std::count(scan.UsedItems.begin(), scan.UsedItems.end(), uint8_t(1))),
		pages, scan.ScanMs, scan.NoiseMs, peak_view_pages, scan.ViewLayers, wanted, plan_mb, int(sheet_bytes >> 20),
		packed_sheets ? "BC7 and BC4" : "RGBA8 and R8", free_mb,
		int((motion_before + light_before) >> 20), int((_SheetMotion.Bytes() + _SheetLight.Bytes()) >> 20));
	return true;
}


/// How steep each role's sheets are to the lamps at this zoom, and the steepest tilt.
/// Smoothly ramps across camera zoom 1.2..2.0 (and 2.0..4.0) instead of stepping discontinuously on integer supersample.
static void Sheets_Fill_Relief(float cam_zoom, float * out)
{
	typedef HdTerrain::SheetLook L;
	bool const on = (Viewdiag_Effects_Off() & VIEWDIAG_OFF_SHEET_RELIEF) == 0;
	float near_by = 0.0f;
	if (on) {
		if (cam_zoom <= 2.0f) {
			float const t = std::clamp((cam_zoom - 1.2f) / 0.8f, 0.0f, 1.0f);
			float const s = t * t * (3.0f - 2.0f * t);
			near_by = L::RELIEF_FAR + (L::RELIEF_MIDDLE - L::RELIEF_FAR) * s;
		} else {
			float const t = std::clamp((cam_zoom - 2.0f) * 0.5f, 0.0f, 1.0f);
			near_by = L::RELIEF_MIDDLE + (1.0f - L::RELIEF_MIDDLE) * t;
		}
	}
	for (int role = 0; role < HdTerrain::ROLE_COUNT; ++role) {
		for (int i = 0; i < HdTerrain::ROLE_SHEETS; ++i) {
			float r = L::RELIEF[role][i];
			if (r <= 0.0f && i > 0 && _HdTheater != THEATER_PACIFICNW) {
				r = L::RELIEF[role][0];
			}
			*out++ = r * near_by * Dev_Look(DEVLOOK_RELIEF);
		}
		*out++ = L::RELIEF_MOST;
	}
}


/// The shader's table: for each role the layers of its sheets, plus 0.25 for one that shines, and 1 for ground that takes the plain ground's tint, 2 for plants that move in the wind, 4 for organic stochastic anti-tiling; then the numbers of SheetLook.
static void Sheets_Fill_Params(float * out)
{
	typedef HdTerrain::SheetLook L;
	static uint8_t const kind[HdTerrain::ROLE_COUNT] = { 0, 3, 1, 3, 3, 0, 0, 0, 2, 0, 1, 0, 1, 1, 1, 1, 1, 1 };
	static uint8_t const organic[HdTerrain::ROLE_COUNT] = { 0, 1, 1, 1, 1, 1, 1, 0, 1, 0, 1, 0, 1, 1, 1, 0, 0, 1 };
	TheaterTraitsType const & traits = Theater_Traits(_HdTheater);
	int const env = IonStormClass::Render_Env();
	bool const no_wind_sway = traits.IsSnow || (!traits.IsSnow && env == Atmosphere::ENV_DESERT);
	bool const stoch_on = (_HdTheater != THEATER_PACIFICNW);
	HdTerrain::SheetTable const table = HdTerrain::Make_Sheet_Table(_SheetRefs);
	for (int role = 0; role < HdTerrain::ROLE_COUNT; ++role) {
		for (int i = 0; i < HdTerrain::ROLE_SHEETS; ++i) {
			int const at = table.At[role][i];
			*out++ = float(_HdLayerCount + at) + (_SheetRefs[size_t(at)].Shines ? 0.25f : 0.0f);
		}
		uint8_t role_kind = no_wind_sway ? uint8_t(kind[role] & ~2u) : kind[role];
		if (stoch_on && organic[role] != 0u) {
			role_kind = uint8_t(role_kind | 4u);
		}
		*out++ = float(role_kind);
	}
	typedef GrowthLook G;
	typedef GroundGlowLook W;
	bool const has_crystal_sheet = (table.Missing & (1u << HdTerrain::ROLE_CRYSTAL)) == 0;
	float const share = ((Viewdiag_Effects_Off() & VIEWDIAG_OFF_GROWTH) != 0 || (traits.IsSnow && !has_crystal_sheet)) ? 0.0f : G::SHARE * Theater_Traits(_HdTheater).TibGrowthScale;
	float const kept = (Viewdiag_Effects_Off() & VIEWDIAG_OFF_GLOW) != 0 ? 0.0f : Ground_Glow_Kept(_WaterView.Night);
	double const now = RenderInterp::Game_Seconds();
	float day[4];
	TheaterDayLift.Row((Viewdiag_Effects_Off() & VIEWDIAG_OFF_DAY_LIFT) != 0 ? 0.0f : 1.0f - _WaterView.Night, day);
	float bed_r = L::BED_R;
	float bed_g = L::BED_G;
	float bed_b = L::BED_B;
	if (_HdTheater != THEATER_PACIFICNW) {
		float const * const bed = (!traits.IsSnow && IonStormClass::Render_Env() == Atmosphere::ENV_DESERT) ? GpuWaterLook::BED_DESERT : traits.WaterBed;
		bed_r = bed[0];
		bed_g = bed[1];
		bed_b = bed[2];
	}
	float const dark = std::clamp(_WaterView.Night, 0.0f, 1.0f);
	float const crystal_light = G::LIGHT_DAY + (G::LIGHT - G::LIGHT_DAY) * dark;
	float const look[17 * 4] = {
		L::RISE, L::BAND, L::WATER_HEIGHT, L::BED_SHARE,
		bed_r, bed_g, bed_b, L::BED_FROM,
		L::SUN_X, L::SUN_Y, L::SUN_UP, L::LEVEL_RISE,
		L::SUN_R, L::SUN_G, L::SUN_B, L::SLOPE_REACH,
		L::SKY_R, L::SKY_G, L::SKY_B, float(_SheetDensity.Now()),
		L::KIND_LO, L::KIND_HI, L::STAGE_LO, L::STAGE_HI,
		share, G::FROM, G::FULL, G::RAGGED,
		G::BLUE_R, G::BLUE_G, G::BLUE_B, G::BLUE_FROM,
		G::STRENGTH_MAX, 1.0f / G::WAVE, crystal_light, 1.0f / W::BREATH_WAVE,
		G::GAIN[0][0], G::GAIN[0][1], G::GAIN[0][2], (Viewdiag_Effects_Off() & VIEWDIAG_OFF_PICTURE_DEPTH) != 0 ? 1.0f : 0.0f,
		G::MORE[0][0], G::MORE[0][1], G::MORE[0][2], std::max(Camera_Zoom(), 1.0f),
		G::GAIN[1][0], G::GAIN[1][1], G::GAIN[1][2], AA3D::Terrain_Mip_Bias(AA3D::Clamp_Aniso(AA3DOptions.AnisoMode)),
		G::MORE[1][0], G::MORE[1][1], G::MORE[1][2], float(_SheetViewDensity),
		kept, W::FROM, W::FULL, W::BREATH,
		W::WEB_FROM, W::WEB_FULL, Ground_Glow_Phase(now, W::BREATH_SHORT), Ground_Glow_Phase(now, W::BREATH_LONG),
		day[0], day[1], day[2], day[3],
		G::WEB + (G::WEB_NIGHT - G::WEB) * dark, G::WEB_GLOW, G::BLUE_GREY, G::GREEN_DULL
	};
	std::copy(std::begin(look), std::end(look), out);
}


/// The slow noises of this map, for the choice of pictures and as the first square of a texture for the sheets. False when there is none.
static bool Sheets_Ensure_Noise(void)
{
	Sheets_Ensure_Noise_Data();
	bool const made = !bgfx::isValid(_SheetNoiseTex);
	if (made) {
		_SheetNoiseTex = bgfx::createTexture2D(uint16_t(FIELD_N * 4), uint16_t(FIELD_N * 4), false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_Growth = GroundGrowth();
		_Plants = GroundPlants::Field();
		_LatUploadAll = true;
		_TibUpload = true;
		_TibUploadRows[0] = 0;
		_TibUploadRows[1] = FIELD_N - 1;
		_VarUploadRows[0] = 0;
		_VarUploadRows[1] = FIELD_N - 1;
	}
	if ((made || _SheetNoiseDirty) && bgfx::isValid(_SheetNoiseTex)) {
		bgfx::updateTexture2D(_SheetNoiseTex, 0, 0, 0, 0, uint16_t(FIELD_N), uint16_t(FIELD_N), bgfx::copy(_SheetNoise.data(), uint32_t(_SheetNoise.size())));
		_SheetNoiseDirty = false;
	}
	if (_TibSnow && _Lake.First <= _Lake.Last && !_Lake.Pixels.empty() && bgfx::isValid(_SheetNoiseTex)) {
		int const rows = _Lake.Last - _Lake.First + 1;
		bgfx::updateTexture2D(_SheetNoiseTex, 0, 0, uint16_t(2 * FIELD_N), uint16_t(_Lake.First), uint16_t(FIELD_N), uint16_t(rows),
			bgfx::copy(_Lake.Pixels.data() + size_t(_Lake.First) * FIELD_N, uint32_t(rows * FIELD_N * sizeof(LakeIce::Sample))));
		_Lake.First = FIELD_N;
		_Lake.Last = -1;
	}
	return bgfx::isValid(_SheetNoiseTex);
}


/// Is Tiberium of this type drawn in a blue colour scheme?
static bool Tiberium_Is_Blue(TiberiumType type)
{
	int const scheme = Tiberiums[type]->Color;
	int const hue = (scheme >= 0 && scheme < ColorSchemes.Count()) ? ColorSchemes[scheme]->HSV.Get_Hue() : 0;
	return hue > 120 && hue < 200;
}


/// Reads how strong the growth is in a row's cells. A cell under fog keeps what was last seen there.
/// Returns true if any mapped cell in the row carries active Tiberium growth.
static bool Growth_Scan_Row(int y, bool first)
{
	bool const fog = !first && Scen != nullptr && Scen->Special.IsFogOfWar && !Session.ObiWan && !Debug_Map;
	bool has_tiberium = false;
	for (int x = 0; x < FIELD_N; ++x) {
		Cell const at(x, y);
		GroundGrowth::Kind kind = GroundGrowth::GREEN;
		float strength = 0.0f;
		if (Map.Is_Valid(at)) {
			CellClass const & cell = Map[at];
			uint8_t const vis = Cell_Apparent_Mapped_Bits(at, cell);
			if (fog && (vis & 1u) != 0u && (vis & 2u) == 0u) {
				continue;
			}
			TiberiumType const type = (vis & 1u) != 0u ? cell.Tiberium_Type_Here() : TIBERIUM_NONE;
			if (type != TIBERIUM_NONE && type < Tiberiums.Count()) {
				// A tree that spreads Tiberium stands for the fullest crop.
				bool const crop = cell.Overlay != OVERLAY_NONE && OverlayTypes[cell.Overlay]->IsTiberium;
				strength = GroundGrowth::Strength_Of(crop ? int(cell.OverlayData) : GrowthLook::STAGE_LAST);
				kind = Tiberium_Is_Blue(type) ? GroundGrowth::BLUE : GroundGrowth::GREEN;
				has_tiberium = true;
			}
		}
		_Growth.Set_Cell(x, y, kind, strength);
	}
	return has_tiberium;
}


/// Lets the growth follow the map and uploads the rows of it that changed.
static void Growth_Update(void)
{
	double const now = RenderInterp::Wall_Seconds();
	if (_Growth.Dimension() != FIELD_N || _GrowthRead != _TibReads) {
		_GrowthRead = _TibReads;
		_GrowthClock = now;
		_Growth.Reset(FIELD_N);
		for (int y = 0; y < FIELD_N; ++y) {
			Growth_Scan_Row(y, true);
		}
		_Growth.Settle();
		_GrowthDue.assign(size_t(FIELD_N), uint8_t(0));
		_GrowthScan = 0;
	} else {
		for (int k = 0; k < GrowthLook::ROWS_PER_FRAME; ++k) {
			_GrowthDue[_GrowthScan] |= 1u;
			_GrowthScan = (_GrowthScan + 1) % FIELD_N;
		}
		bool snap_revealed = false;
		for (int y = 0; y < FIELD_N; ++y) {
			if (_GrowthDue[y] != 0) {
				bool const revealed = (_GrowthDue[y] & 2u) != 0u;
				_GrowthDue[y] = 0;
				if (Growth_Scan_Row(y, false) && revealed) {
					snap_revealed = true;
				}
			}
		}
		_GrowthClock = std::min(_GrowthClock, now);
		if (snap_revealed) {
			// Revealed Tiberium ground cover appears in the same frame as its revealed crystals.
			_Growth.Settle();
			_GrowthClock = now;
		} else if (now - _GrowthClock >= double(GrowthLook::STEP_SECONDS)) {
			_Growth.Ease(float(now - _GrowthClock));
			_GrowthClock = now;
		}
	}
	int first = 0;
	int last = 0;
	if (_Growth.Take_Rows(first, last)) {
		uint16_t const rows = uint16_t(last - first + 1);
		bgfx::updateTexture2D(_SheetNoiseTex, 0, 0, uint16_t(FIELD_N), uint16_t(first), uint16_t(FIELD_N), rows,
			bgfx::copy(_Growth.Row(first), uint32_t(rows) * uint32_t(FIELD_N) * 4u));
	}
}


/// Reads what a theatre's own folder (and optional Env\<slug> overlay) holds. A tile taken from the theatre it builds on keeps its 8-bit picture.
static void Hd_Scan_Theater(TheaterType theater, GpuTerrainView const & view)
{
	int const env = (Hd_Env_Slug(theater, IonStormClass::Render_Env()) != nullptr) ? IonStormClass::Render_Env() : -1;
	if (_HdTheater == theater && _HdEnv == env) {
		return;
	}
	Hd_Reset_Theater();
	_HdTheater = theater;
	_HdEnv = env;
	if (theater == THEATER_NONE) {
		return;
	}

	char const * const ext = Theaters[theater].Suffix;
	std::string const dir = std::string("HD\\Terrain\\") + ext;
	std::string env_dir;
	if (char const * const slug = Hd_Env_Slug(theater, env)) {
		env_dir = dir + "\\Env\\" + slug;
	}

	bool const opened_env_sheets = !env_dir.empty() && _SheetFile.Open_Maybe_Zstd(env_dir + "\\ground.hdg");
	if (opened_env_sheets || _SheetFile.Open_Maybe_Zstd(dir + "\\ground.hdg")) {
		_SheetsReady = Sheets_Load(dir, ext, env_dir, opened_env_sheets ? env_dir : dir, view);
		if (!_SheetsReady) {
			Sheets_Drop();
		}
		return;
	}

	std::unordered_map<std::string, int> by_key;
	auto make_key = [](char const * fname, int slot, int is_extra) {
		char buf[64];
		std::snprintf(buf, sizeof(buf), "%s#%d#%d", fname, slot, is_extra);
		return std::string(buf);
	};

	for (std::string const & hdp_path : Hd_Pack_Paths(dir, "terrain")) {
		if (_HdHdpBlobs.size() >= 65535u) {
			break;
		}
		std::vector<uint8_t> blob = Hd_Read_File(hdp_path, HdTerrain::HDP_BYTES_MAX);
		if (blob.empty()) {
			HdPackFile pack;
			if (pack.Open(hdp_path)) {
				uint64_t const size = pack.Size();
				if (size > 0u && size <= HdTerrain::HDP_BYTES_MAX && size <= uint64_t(std::numeric_limits<size_t>::max())) {
					blob.resize(size_t(size));
					if (!pack.Read(0, blob.data(), size_t(size))) {
						blob.clear();
					}
				}
			}
		}
		if (blob.empty()) {
			continue;
		}
		std::vector<HdTerrain::HdpEntryRef> parsed;
		if (HdTerrain::Parse_Hdp_Index(blob.data(), blob.size(), parsed)) {
			uint16_t const pack_idx = uint16_t(_HdHdpBlobs.size());
			_HdHdpBlobs.push_back(std::move(blob));
			for (HdTerrain::HdpEntryRef const & r : parsed) {
				HdSourceItem item;
				std::memcpy(item.Filename, r.Filename, sizeof(item.Filename));
				item.Slot = r.Slot;
				item.IsExtra = r.IsExtra;
				item.W1x = r.W1x;
				item.H1x = r.H1x;
				item.PackIndex = pack_idx;
				item.DataOffset = r.DataOffset;
				std::memcpy(item.MipBytes, r.MipBytes, sizeof(item.MipBytes));
				std::string const k = make_key(item.Filename, item.Slot, item.IsExtra);
				auto const hit = by_key.find(k);
				if (hit != by_key.end()) {
					_HdSourceItems[size_t(hit->second)] = std::move(item);
				} else {
					by_key[k] = int(_HdSourceItems.size());
					_HdSourceItems.push_back(std::move(item));
				}
			}
		} else {
			DebugString("[HDTERRAIN] %s is damaged or not of version %u; not used\n", hdp_path.c_str(), unsigned(HdTerrain::HDP_VERSION));
		}
	}

	// Loose PNG overrides (<STEM>_s<NN>_d.png or <STEM>_s<NN>_e.png) in data dir and working dir (working dir wins).
	std::vector<std::filesystem::path> scan_dirs;
	std::string const data_dir = Data_Directory_Name();
	if (!data_dir.empty()) {
		scan_dirs.push_back(std::filesystem::path(data_dir) / dir);
	}
	scan_dirs.push_back(std::filesystem::path(dir));
	std::error_code ec;
	for (std::filesystem::path const & sdir : scan_dirs) {
		for (std::filesystem::directory_iterator de(sdir, ec), end; !ec && de != end; de.increment(ec)) {
			std::filesystem::path const name = de->path().filename();
			std::string stem;
			int slot = 0;
			bool extra = false;
			if (!HdTerrain::Parse_Loose_Name(std::basic_string_view<std::filesystem::path::value_type>(name.native()), stem, slot, extra)) {
				continue;
			}
			char tile_fname[24];
			std::snprintf(tile_fname, sizeof(tile_fname), "%s.%s", stem.c_str(), ext);
			std::string const k = make_key(tile_fname, slot, extra ? 1 : 0);
			auto const hit = by_key.find(k);
			if (hit != by_key.end()) {
				_HdSourceItems[size_t(hit->second)].LoosePath = de->path();
			} else {
				HdSourceItem item;
				HdTerrain::Upper_Ascii_Copy(item.Filename, sizeof(item.Filename), tile_fname, sizeof(tile_fname));
				item.Slot = uint16_t(slot);
				item.IsExtra = extra ? 1u : 0u;
				item.LoosePath = de->path();
				by_key[k] = int(_HdSourceItems.size());
				_HdSourceItems.push_back(std::move(item));
			}
		}
	}

	if (_HdSourceItems.empty()) {
		return;
	}

	std::unordered_map<std::string, std::vector<int>> items_by_file;
	uint64_t total_area_1x = 0;
	for (size_t i = 0; i < _HdSourceItems.size(); ++i) {
		HdSourceItem const & it = _HdSourceItems[i];
		items_by_file[it.Filename].push_back(int(i));
		uint64_t const w1 = (it.W1x > 0) ? it.W1x : TILE_W;
		uint64_t const rows1 = HdTerrain::Planned_Hd_Rows(it.IsExtra != 0, it.H1x);
		total_area_1x += (w1 + 2u * HdTerrain::PAD_1X) * (rows1 + 2u * HdTerrain::PAD_1X);
	}

	Hd_For_Each_Tile_File(ext, [&items_by_file](IsometricTileTypeClass const * tile, char const * file) {
		auto fit = items_by_file.find(file);
		if (fit == items_by_file.end()) {
			char alias_buf[24];
			char const * const aliased = Hd_Art_Alias(file, alias_buf);
			if (aliased != file) {
				fit = items_by_file.find(aliased);
			}
		}
		if (fit == items_by_file.end()) {
			return;
		}
		uint32_t const ci = uint32_t(_HdCandidateTypes.size());
		_HdCandidateTypes.push_back(tile);
		_HdCandidateIndexed.push_back(0);
		for (int idx : fit->second) {
			HdSourceItem const & it = _HdSourceItems[size_t(idx)];
			uint64_t const key = (uint64_t(ci) << 17) | (uint64_t(it.Slot) << 1) | uint64_t(it.IsExtra & 1u);
			_HdFileSlotMap[key] = idx;
		}
	});

	_HdPlannedLayers = HdTerrain::Choose_Layer_Count(total_area_1x);
	_HdPacker.Reset(_HdPlannedLayers);
	DebugString("[HDTERRAIN] %s: %d HD subtile records across %d tile types (%d pages planned)\n",
		ext, int(_HdSourceItems.size()), int(_HdCandidateTypes.size()), _HdPlannedLayers);
}

static void Hd_Index_Loaded_Candidates(void)
{
	for (size_t ci = 0; ci < _HdCandidateTypes.size(); ++ci) {
		if (_HdCandidateIndexed[ci] != 0) {
			continue;
		}
		IsometricTileTypeClass const * tile = _HdCandidateTypes[ci];
		IsoTileSet const * set = (tile != nullptr) ? static_cast<IsoTileSet const *>(tile->ObjectTypeClass::Get_Image_Data()) : nullptr;
		if (set == nullptr) {
			continue;
		}
		_HdCandidateIndexed[ci] = 1;
		int const slots = set->Tile_Count();
		for (int s = 0; s < slots; ++s) {
			IsoTileRecord const * rec = set->Fetch_Record_Pointer(s);
			if (rec == nullptr) {
				continue;
			}
			for (int ex = 0; ex <= 1; ++ex) {
				uint64_t const key = (uint64_t(uint32_t(ci)) << 17) | (uint64_t(uint16_t(s)) << 1) | uint64_t(ex);
				auto const hit = _HdFileSlotMap.find(key);
				if (hit != _HdFileSlotMap.end()) {
					_HdRecordMap[ex][reinterpret_cast<uintptr_t>(rec)] = hit->second;
				}
			}
		}
	}
}

static bool Hd_Ensure_Atlas_Texture(int needed_layers)
{
	if (bgfx::isValid(_HdTileAtlas)) {
		return true;
	}
	int const layers = std::clamp(std::max(needed_layers, 2), 2, HdTerrain::MAX_LAYERS);
	_HdTileAtlas = bgfx::createTexture2D(
		uint16_t(HdTerrain::PAGE_4X), uint16_t(HdTerrain::PAGE_4X), true, uint16_t(layers),
		bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!bgfx::isValid(_HdTileAtlas)) {
		return false;
	}
	_HdLayerCount = layers;
	_HdArrayLayers = layers;
	_HdArrayMadeAt = _PrepareSerial;
	MemStats::Card[MemStats::GROUND_PAGES].store(int64_t(layers) * int64_t(HdTerrain::LAYER_BYTES), std::memory_order_relaxed);
	return true;
}

static bool Hd_Try_Alloc_And_Upload(bool is_extra, IsoTileRecord const * record, int w_1x, int h_1x, int & out_x_1x, int & out_y_1x)
{
	if (!Hd_Has_Tiles()) {
		return false;
	}
	Hd_Index_Loaded_Candidates();
	auto const it = _HdRecordMap[is_extra ? 1 : 0].find(reinterpret_cast<uintptr_t>(record));
	if (it == _HdRecordMap[is_extra ? 1 : 0].end()) {
		return false;
	}
	HdSourceItem const & src = _HdSourceItems[size_t(it->second)];

	uint8_t const * mip_ptr[3] = { nullptr, nullptr, nullptr };
	std::vector<uint8_t> loose_m0;
	std::vector<uint8_t> loose_m1;
	std::vector<uint8_t> loose_m2;

	if (!src.LoosePath.empty()) {
		loose_m0 = Hd_Read_Loose(src.LoosePath, w_1x * 4, h_1x * 4);
		if (!loose_m0.empty()) {
			HdTerrain::Box_Downsample_2x(loose_m0.data(), w_1x * 4, h_1x * 4, loose_m1);
			HdTerrain::Box_Downsample_2x(loose_m1.data(), w_1x * 2, h_1x * 2, loose_m2);
			mip_ptr[0] = loose_m0.data();
			mip_ptr[1] = loose_m1.data();
			mip_ptr[2] = loose_m2.data();
		}
	}
	if (mip_ptr[0] == nullptr && src.PackIndex < _HdHdpBlobs.size() && !_HdHdpBlobs[src.PackIndex].empty() && src.W1x == uint16_t(w_1x) && src.H1x == uint16_t(h_1x)) {
		std::vector<uint8_t> const & blob = _HdHdpBlobs[src.PackIndex];
		uint64_t const total = uint64_t(src.MipBytes[0]) + uint64_t(src.MipBytes[1]) + uint64_t(src.MipBytes[2]);
		if (uint64_t(src.DataOffset) + total <= blob.size()) {
			mip_ptr[0] = blob.data() + src.DataOffset;
			mip_ptr[1] = mip_ptr[0] + src.MipBytes[0];
			mip_ptr[2] = mip_ptr[1] + src.MipBytes[1];
		}
	}
	if (mip_ptr[0] == nullptr) {
		return false;
	}

	int const planned_layers = (_HdLayerCount > 0) ? _HdLayerCount : ((_HdPlannedLayers > 0) ? _HdPlannedLayers : 2);
	if (!Hd_Ensure_Atlas_Texture(planned_layers)) {
		return false;
	}

	int layer = 0;
	if (!_HdPacker.Alloc(w_1x, h_1x, out_x_1x, out_y_1x, layer) || layer >= _HdLayerCount) {
		return false;
	}

	int const local_x_1x = out_x_1x % HdTerrain::PAGE_1X;
	int const local_y_1x = out_y_1x % HdTerrain::PAGE_1X;
	static std::vector<uint8_t> padded;
	int const scales[3] = { 4, 2, 1 };
	for (int m = 0; m < 3; ++m) {
		int const s = scales[m];
		int const pad = HdTerrain::PAD_1X * s;
		int const mw = w_1x * s;
		int const mh = h_1x * s;
		HdTerrain::Pad_Mip_Border(mip_ptr[m], mw, mh, pad, padded);
		int const ux = local_x_1x * s - pad;
		int const uy = local_y_1x * s - pad;
		bgfx::updateTexture2D(
			_HdTileAtlas, uint16_t(layer), uint8_t(m),
			uint16_t(ux), uint16_t(uy), uint16_t(mw + 2 * pad), uint16_t(mh + 2 * pad),
			bgfx::copy(padded.data(), uint32_t(padded.size())));
	}
	_HdUploadedTiles++;
	_HdAtlasHasHdTiles = true;
	if (_HdUploadedTiles == 1u) {
		DebugString("[HDTERRAIN] uploaded %s slot %u (%s) to layer %d at (%d, %d)\n",
			src.Filename, unsigned(src.Slot), is_extra ? "extra" : "diamond", layer, out_x_1x, out_y_1x);
	}
	return true;
}

static void Make_Tile_Atlas(int rows)
{
	if (bgfx::isValid(_TileAtlas)) {
		bgfx::destroy(_TileAtlas);
	}
	_TileAtlasRows = rows;
	_TileAtlas = bgfx::createTexture2D(uint16_t(TILE_ATLAS_W), uint16_t(rows), false, 1, bgfx::TextureFormat::RG8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
}

/// Empties the pages of pictures and lays them out for the density now set.
/// The dedicated pinned 1x base-terrain atlas (_Pinned1xAtlas / _Pinned1xPlaces / _Pinned1xPool) is NEVER wiped here.
static void Sheets_Empty_Pages(void)
{
	_SheetPages = HdTerrain::Page_Count(_HdLayerCount, _SheetDensity.Now());
	int const side = HdTerrain::Page_Side(_SheetDensity.Now());
	_BasePoolLayers = HdTerrain::Plan_Base_Pool_Layers(_SheetPages, _SheetBaseAreaAll, _SheetShelfAreaAll, side);
	_BasePool.Reset(0, _BasePoolLayers, side, TILE_W, 2 * TILE_H);
	_HdPacker.Reset(_SheetPages, side, _BasePoolLayers);
	_SheetPlaces.clear();
	_SheetUploads.clear();
	_SheetUploadBytes.clear();
	_SheetCoarse.clear();
	_SheetAheadAt = 0;
	_SheetAheadArea = 0;
	_SheetAheadBaseCount = 0;
	_SheetAheadBudget.Reset();
	_SheetAheadCamX = INT_MIN;
	_SheetAheadCamY = INT_MIN;
	_SheetAheadEpoch = 0;
	_SheetReadAhead.Clear_On_Card();
	std::fill(std::begin(_SheetPageUse), std::end(_SheetPageUse), 0u);
	std::fill(std::begin(_SheetPageFilled), std::end(_SheetPageFilled), 0u);
	std::fill(std::begin(_SheetPageDrawn), std::end(_SheetPageDrawn), 0u);
	std::fill(std::begin(_SheetPageHolds), std::end(_SheetPageHolds), 0);
}

static void Reset_Tile_Atlas(void)
{
	// On sheets maps start the stock band below row 4096 small (512 rows, growing to 2048 if full); keep 2048 for legacy HD or 4096 without HD.
	_TileAtlasTop = _SheetsReady ? HdTerrain::SHEET_ATLAS_ROWS : (Hd_Has_Tiles() ? HdTerrain::STOCK_Y_OFFSET : 0);
	int const stock_rows = _SheetsReady ? _TileAtlasSheetStockRows : (TILE_ATLAS_H / 2);
	int const rows = _TileAtlasTop ? _TileAtlasTop + stock_rows : TILE_ATLAS_H;
	if (rows != _TileAtlasRows && bgfx::isValid(_TileAtlas)) {
		Make_Tile_Atlas(rows);
	}
	_TilePacker.Init(TILE_ATLAS_W, _TileAtlasRows - _TileAtlasTop, 1);
	if (_SheetsReady) {
		Sheets_Empty_Pages();
	} else {
		_HdPacker.Reset((_HdLayerCount > 0) ? _HdLayerCount : ((_HdPlannedLayers > 0) ? _HdPlannedLayers : HdTerrain::MAX_LAYERS));
	}
	std::fill(_HdCandidateIndexed.begin(), _HdCandidateIndexed.end(), uint8_t(0));
	_HdRecordMap[0].clear();
	_HdRecordMap[1].clear();
	_HdUploadedTiles = 0;
	_HdAtlasHasHdTiles = false;
	_TileCache[0].clear();
	_TileCache[1].clear();
	_LatSlopeLights.clear();
	_TileAtlasFull = false;
	std::fill(_LatField.begin(), _LatField.end(), uint16_t(0));
	_LatUploadAll = true;
}

/// HD tiles for this frame: reads the theatre's folder when the option first wants it and gives everything back when it no longer does.
static void Hd_Frame_Begin(GpuTerrainView const & view)
{
	if (!Options.HdArtwork) {
		if (_HdTheater != THEATER_NONE) {
			Hd_Reset_Theater();
		}
	} else if (_GroundOn && Scen != nullptr) {
		Hd_Scan_Theater(Scen->Theater, view);
	}
	_HdOn = _GroundOn && Options.HdArtwork && Hd_Has_Tiles();
	if (Hd_Has_Tiles() != (_TileAtlasTop != 0)) {
		Reset_Tile_Atlas();		// The two kinds of tile share the atlas only while there are both.
	}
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

/// The palette indices and Z bytes of a tile's diamond or extra image, w x h RG8. flat_extra: see Ensure_Tile_In_Atlas.
static void Unpack_Tile_Image(bool is_extra, IsoTileRecord const * record, int w, int h, int set_height, bool flat_extra, std::vector<uint8_t> & out)
{
	uint8_t const * const base = reinterpret_cast<uint8_t const *>(record);
	out.resize(size_t(w) * size_t(h) * 2u);
	if (!is_extra) {
		uint8_t const * zsrc = record->IsHasZData ? (base + record->ZDataOffset) : nullptr;
		GpuTerrain_Unpack_Diamond_Index_Z(reinterpret_cast<uint8_t const *>(record + 1), zsrc, out.data());
		return;
	}
	uint8_t const * zsrc = nullptr;
	if (record->IsHasZData) {
		if (record->ExtraZOffset != 0) {
			zsrc = base + record->ExtraZOffset;
		} else {
			_Stats.ExtraZMissing++;
		}
	}
	GpuTerrain_Unpack_Extra_Index_Z(base + record->ExtraOffset, zsrc, w, h, out.data());
	if (flat_extra && zsrc != nullptr) {
		GpuTerrain_Flatten_Extra_Z(out.data(), w, h, record->ExtraY - record->Y, set_height);
	}
}

/// Single-pass reader for any subset of streams (0=4x, 1=2x, 2=1x) of picture `index`.
/// On HDP v4 mip0_only records, decodes 4x Zstd + PNG-Sub unfilter AT MOST ONCE and derives 2x/1x in place.
/// On HDP v5 mip0_and_2 records, 1x-only requests read and inflate ONLY the tiny raw 1x stream (8-15x faster).
static bool Sheet_Read_Picture_Chain(int index, int w, int h, uint8_t * const out_streams[3])
{
	FrameProf::Scope prof_read_pic(FrameProf::S_Sheet_Read_Pic);
	static std::vector<char> packed;
	if (index < 0 || out_streams == nullptr) {
		return false;
	}
	bool const want0 = (out_streams[0] != nullptr);
	bool const want1 = (out_streams[1] != nullptr);
	bool const want2 = (out_streams[2] != nullptr);
	if (!want0 && !want1 && !want2) {
		return true;
	}
	HdSourceItem const * const item = &_HdSourceItems[size_t(index)];
	uint32_t const raw_bytes[3] = {
		HdTerrain::Picture_Bytes(w, h, 4),
		HdTerrain::Picture_Bytes(w, h, 2),
		HdTerrain::Picture_Bytes(w, h, 1)
	};
	ReadAhead::CopyResult const hit = _SheetReadAhead.Copy_Streams(index, out_streams, raw_bytes, Unpack_Hdp_Stream);
	if (hit == ReadAhead::CopyResult::HitUnpacked) {
		++_SheetAheadHits;
		return true;
	}
	if (hit == ReadAhead::CopyResult::HitPacked) {
		++_SheetMainUnpackRam;
		return true;
	}
	if (item->PackIndex >= _SheetPictureFiles.size()) {
		return false;
	}
	HdPackFile & file = _SheetPictureFiles[item->PackIndex];
	bool const is_packed = _SheetPackPacked[item->PackIndex] != 0u;
	bool const mip0_only = is_packed && item->MipCount == 1u && item->MipBytes[0] > 0u && item->MipBytes[1] == 0u && item->MipBytes[2] == 0u;
	bool const mip0_and_2 = is_packed && item->MipCount == 2u && item->MipBytes[0] > 0u && item->MipBytes[1] == 0u && item->MipBytes[2] > 0u;
	bool good = false;

	if (mip0_and_2 && !want0 && !want1 && want2) {
		// HDP v5 fast 1x disk read: seek straight to comp_1x_raw and inflate directly.
		++_SheetMainUnpackDisk;
		if (w == int(item->W1x) && h == int(item->H1x)) {
			uint64_t const at = uint64_t(item->DataOffset) + uint64_t(item->MipBytes[0]);
			packed.resize(item->MipBytes[2]);
			good = file.Read(at, packed.data(), packed.size())
				&& Unpack_Hdp_Stream(reinterpret_cast<char *>(out_streams[2]), int(raw_bytes[2]), packed.data(), int(packed.size())) == int(raw_bytes[2]);
		}
	} else if (mip0_only || mip0_and_2) {
		++_SheetMainUnpackDisk;
		if (w == int(item->W1x) && h == int(item->H1x)) {
			uint32_t const read_bytes = item->MipBytes[0] + (mip0_and_2 ? item->MipBytes[2] : 0u);
			packed.resize(read_bytes);
			if (file.Read(uint64_t(item->DataOffset), packed.data(), packed.size())) {
				good = HdTerrain::Decode_Hdp_Mip_Chain(
					packed.data(), item->MipBytes, raw_bytes,
					uint16_t(w * HdTerrain::SCALE), uint16_t(h * HdTerrain::SCALE),
					out_streams, Unpack_Hdp_Stream);
			}
		}
	} else if (is_packed) {
		++_SheetMainUnpackDisk;
		good = true;
		uint64_t off = uint64_t(item->DataOffset);
		for (int s = 0; s < 3 && good; ++s) {
			if (out_streams[s] != nullptr) {
				packed.resize(item->MipBytes[s]);
				good = file.Read(off, packed.data(), packed.size())
					&& Unpack_Hdp_Stream(reinterpret_cast<char *>(out_streams[s]), int(raw_bytes[s]), packed.data(), int(packed.size())) == int(raw_bytes[s]);
			}
			off += uint64_t(item->MipBytes[s]);
		}
	} else {
		good = true;
		uint64_t off = uint64_t(item->DataOffset);
		for (int s = 0; s < 3 && good; ++s) {
			if (out_streams[s] != nullptr) {
				good = file.Read(off, out_streams[s], raw_bytes[s]);
			}
			off += uint64_t(item->MipBytes[s]);
		}
	}
	if (!good && ++_SheetPicturesBad <= 8) {
		DebugString("[HDTERRAIN] %s slot %u part %u: its picture chain cannot be read; not used\n", item->Filename, unsigned(item->Slot), unsigned(item->IsExtra));
	}
	return good;
}

/// Writes picture `index` of _HdSourceItems, w x h (1x), at a density to `out`. False when there is none, the pack cannot be read, or its stream is not a picture of that size.
static bool Sheet_Read_Picture(int index, int w, int h, int density, uint8_t * out)
{
	if (out == nullptr) {
		return false;
	}
	uint8_t * outs[3] = { nullptr, nullptr, nullptr };
	outs[HdTerrain::Picture_Stream(density)] = out;
	return Sheet_Read_Picture_Chain(index, w, h, outs);
}

static void Sheet_Empty_Page(int page)
{
	// Fixed-slot base-diamond pool layers use O(1) single-tile LRU eviction and are never page-wiped.
	if (page < _BasePoolLayers) {
		return;
	}
	for (auto it = _SheetPlaces.begin(); it != _SheetPlaces.end(); ) {
		if (it->second.Entry.Width != 0 && it->second.Layer == page && it->second.PoolSlot < 0) {
			bool const hot = (_PrepareSerial - it->second.Seen) <= 180u;
			_SheetReadAhead.Mark_Evicted(it->second.Own, hot);
			_SheetReadAhead.Mark_Evicted(it->second.Map, hot);
			_SheetReadAhead.Mark_Evicted(it->second.BentMotion, hot);
			it = _SheetPlaces.erase(it);
		} else {
			++it;
		}
	}
	_HdPacker.Reset_Layer(page);
	_SheetPageHolds[page] = 0;
	_SheetPageFilled[page] = 0;
	_SheetPageDrawn[page] = 0;
	++_SheetPagesEmptied;
}

/*
 * Once a frame before anything is drawn, on a map with legacy raised/shelf pictures exceeding the shelf pages:
 * keeps spare blank shelf pages for incoming legacy IsExtra==1 tiles. Fixed-slot base-diamond pool layers
 * (0.._BasePoolLayers-1) and the dedicated pinned 1x base-terrain atlas are completely exempt and never wiped.
 */
static void Sheets_Keep_Room(void)
{
	int const shelf_pages = _SheetPages - _BasePoolLayers;
	if (shelf_pages <= 0) {
		return;
	}
	uint64_t const area = (_BasePoolLayers > 0) ? _SheetShelfAreaAll : _SheetAreaAll;
	int const layers = (_BasePoolLayers > 0) ? shelf_pages : _HdLayerCount;
	if (HdTerrain::Page_Share(area, layers, _SheetDensity.Now()) <= HdTerrain::PageDensity::FIT) {
		return;
	}
	int blank = 0;
	int oldest = -1;
	int least = -1;
	uint32_t age = 1;
	for (int i = _BasePoolLayers; i < _SheetPages; ++i) {
		uint32_t const unused = _PrepareSerial - _SheetPageUse[i];
		if (_SheetPageFilled[i] == 0) {
			++blank;
		} else if (unused > age) {
			age = unused;
			oldest = i;
		} else if (_SheetPageDrawn[i] * 3u < _SheetPageFilled[i] && (least < 0 || _SheetPageDrawn[i] < _SheetPageDrawn[least])) {
			least = i;
		}
	}
	int const page = (oldest >= 0) ? oldest : least;
	if (page >= _BasePoolLayers && blank < std::max(shelf_pages / 5, 1)) {
		Sheet_Empty_Page(page);
	}
}

/// Room for w x h (1x) on a legacy shelf page (layers _BasePoolLayers.._SheetPages-1).
/// When all shelf pages are full, the shelf page unused for the longest time is emptied.
static bool Sheet_Alloc(int w, int h, int & x, int & y, int & layer)
{
	if (_HdPacker.Alloc(w, h, x, y, layer)) {
		return true;
	}
	int oldest = -1;
	uint32_t age = 0;
	for (int i = _BasePoolLayers; i < _SheetPages; ++i) {
		uint32_t const unused = _PrepareSerial - _SheetPageUse[i];
		if (unused > age) {
			age = unused;
			oldest = i;
		}
	}
	if (oldest < _BasePoolLayers) {
		return false;
	}
	Sheet_Empty_Page(oldest);
	return _HdPacker.Alloc(w, h, x, y, layer);
}

/*
 * Sends what was read for the pages to the card. Every update costs the renderer a buffer and a copy of its own, which takes far longer than the
 * few kilobytes of a picture, so pictures go together: all that come to a page as long as it holds nothing at their density, later those side by
 * side on a shelf.
 */
static void Sheets_Upload(void)
{
	FrameProf::Scope prof_send(FrameProf::S_Sheet_Send);
	std::sort(_SheetUploads.begin(), _SheetUploads.end(), [](SheetUpload const & a, SheetUpload const & b) {
		return std::tie(a.Layer, a.Density, a.Y, a.X) < std::tie(b.Layer, b.Density, b.Y, b.X);
	});
	int const page_density = _SheetDensity.Now();
	int const side = HdTerrain::Page_Side(page_density);
	int prev_layer = -1;
	int prev_density = -1;
	int prev_y1 = -1;
	size_t last = 0;
	for (size_t first = 0; first < _SheetUploads.size(); first = last) {
		SheetUpload const & lead = _SheetUploads[first];
		bool const is_blank = (_SheetPageHolds[lead.Layer] & (1 << lead.Density)) == 0;
		bool const same_page_as_prev = (lead.Layer == prev_layer && lead.Density == prev_density);
		// A strip continuing mid-shelf must not expand onto a later shelf whose lower X could overlap the earlier strip.
		bool const can_merge_shelves = is_blank && !(same_page_as_prev && lead.Y < prev_y1);
		int const scale = std::max(lead.Density, 1);
		size_t const texel = (lead.Density > 0) ? 4u : 2u;
		int x0 = lead.X;
		int x1 = lead.X + lead.Width;
		int y1 = lead.Y + lead.Rows;
		int cur_shelf_y = lead.Y;
		size_t filled_bytes = size_t(lead.Width * scale) * size_t(lead.Rows * scale) * texel;
		for (last = first + 1; last < _SheetUploads.size(); ++last) {
			SheetUpload const & next = _SheetUploads[last];
			if (next.Layer != lead.Layer || next.Density != lead.Density) {
				break;
			}
			bool const same_shelf_contig = (next.Y == cur_shelf_y && next.X == x1 + 2 * HdTerrain::PAD_1X);
			if (!is_blank) {
				if (!same_shelf_contig || next.Y != lead.Y) {
					break;
				}
			} else if (!same_shelf_contig) {
				if (next.Y != cur_shelf_y) {
					if (!can_merge_shelves || next.Y < y1 || next.Y > y1 + 2 * HdTerrain::PAD_1X) {
						break;
					}
				}
				int const cand_x0 = std::min(x0, next.X);
				int const cand_x1 = std::max(x1, next.X + next.Width);
				int const cand_y1 = std::max(y1, next.Y + next.Rows);
				size_t const cand_filled = filled_bytes + size_t(next.Width * scale) * size_t(next.Rows * scale) * texel;
				size_t const cand_bytes = size_t((cand_x1 - cand_x0) * scale) * size_t((cand_y1 - lead.Y) * scale) * texel;
				if (cand_bytes > size_t(2u * 1024u * 1024u)
					|| (cand_filled * 2u < cand_bytes && cand_bytes - cand_filled > size_t(128u * 1024u))) {
					break;
				}
			}
			if (next.Y != cur_shelf_y) {
				cur_shelf_y = next.Y;
			}
			x0 = std::min(x0, next.X);
			x1 = std::max(x1, next.X + next.Width);
			y1 = std::max(y1, next.Y + next.Rows);
			filled_bytes += size_t(next.Width * scale) * size_t(next.Rows * scale) * texel;
		}
		bool const last_on_page = (last == _SheetUploads.size()
			|| _SheetUploads[last].Layer != lead.Layer || _SheetUploads[last].Density != lead.Density);
		if (last_on_page) {
			_SheetPageHolds[lead.Layer] |= 1 << lead.Density;
		}
		prev_layer = lead.Layer;
		prev_density = lead.Density;
		prev_y1 = y1;

		int const w = (x1 - x0) * scale;
		int const h = (y1 - lead.Y) * scale;
		size_t const pitch = size_t(w) * texel;
		uint32_t const bytes = uint32_t(pitch * size_t(h));
		bgfx::Memory const * const mem = bgfx::alloc(bytes);
		if (last - first > 1) {
			std::memset(mem->data, 0, bytes);
		}
		for (size_t i = first; i < last; ++i) {
			SheetUpload const & up = _SheetUploads[i];
			size_t const row = size_t(up.Width * scale) * texel;
			uint8_t const * from = _SheetUploadBytes.data() + up.At;
			uint8_t * to = mem->data + size_t((up.Y - lead.Y) * scale) * pitch + size_t((up.X - x0) * scale) * texel;
			for (int y = 0; y < up.Rows * scale; ++y) {
				std::memcpy(to + size_t(y) * pitch, from + size_t(y) * row, row);
			}
		}
		if (lead.Density > 0) {
			int const level = HdTerrain::Picture_Stream(lead.Density) - HdTerrain::Picture_Stream(page_density);
			bgfx::updateTexture2D(_HdTileAtlas, uint16_t(lead.Layer), uint8_t(level), uint16_t(x0 % side * scale), uint16_t(lead.Y % side * scale), uint16_t(w), uint16_t(h), mem);
		} else {
			bgfx::updateTexture2D(_TileAtlas, 0, 0, uint16_t(x0), uint16_t(lead.Y), uint16_t(w), uint16_t(h), mem);
		}
		_Stats.AtlasUploads++;
		_Stats.AtlasBytes += bytes;
		FrameProf::Add(FrameProf::S_V_Sheet_Kb, bytes / 1024.0);
	}
	_SheetUploads.clear();
	_SheetUploadBytes.clear();
	if (_SheetUploadBytes.capacity() > size_t(64u * 1024u * 1024u)) {
		std::vector<uint8_t, SheetRawBytes>().swap(_SheetUploadBytes);
	}
	if (!_Pinned1xUploads.empty() && bgfx::isValid(_Pinned1xAtlas) && bgfx::isValid(_Pinned1xTileAtlas)) {
		std::sort(_Pinned1xUploads.begin(), _Pinned1xUploads.end(), [](SheetUpload const & a, SheetUpload const & b) {
			return std::tie(a.Layer, a.Density, a.Y, a.X) < std::tie(b.Layer, b.Density, b.Y, b.X);
		});
		size_t plast = 0;
		for (size_t pfirst = 0; pfirst < _Pinned1xUploads.size(); pfirst = plast) {
			SheetUpload const & lead = _Pinned1xUploads[pfirst];
			size_t const texel = (lead.Density > 0) ? 4u : 2u;
			int x1 = lead.X + lead.Width;
			int max_rows = lead.Rows;
			for (plast = pfirst + 1; plast < _Pinned1xUploads.size(); ++plast) {
				SheetUpload const & next = _Pinned1xUploads[plast];
				if (next.Layer != lead.Layer || next.Density != lead.Density || next.Y != lead.Y
					|| next.X != x1 + 2 * HdTerrain::PAD_1X || next.Rows != lead.Rows) {
					break;
				}
				x1 = next.X + next.Width;
				max_rows = std::max(max_rows, next.Rows);
			}
			int const w = x1 - lead.X;
			int const h = max_rows;
			size_t const pitch = size_t(w) * texel;
			uint32_t const bytes = uint32_t(pitch * size_t(h));
			bgfx::Memory const * const mem = bgfx::alloc(bytes);
			if (plast - pfirst > 1) {
				std::memset(mem->data, 0, bytes);
			}
			for (size_t i = pfirst; i < plast; ++i) {
				SheetUpload const & up = _Pinned1xUploads[i];
				size_t const row = size_t(up.Width) * texel;
				uint8_t const * from = _Pinned1xUploadBytes.data() + up.At;
				uint8_t * to = mem->data + size_t(up.X - lead.X) * texel;
				for (int y = 0; y < up.Rows; ++y) {
					std::memcpy(to + size_t(y) * pitch, from + size_t(y) * row, row);
				}
			}
			if (lead.Density > 0) {
				bgfx::updateTexture2D(_Pinned1xAtlas, uint16_t(lead.Layer), 0,
					uint16_t(lead.X % HdTerrain::PAGE_4X), uint16_t(lead.Y % HdTerrain::PAGE_4X),
					uint16_t(w), uint16_t(h), mem);
			} else {
				bgfx::updateTexture2D(_Pinned1xTileAtlas, 0, 0,
					uint16_t(lead.X), uint16_t(lead.Y),
					uint16_t(w), uint16_t(h), mem);
			}
			_Stats.AtlasUploads++;
			_Stats.AtlasBytes += bytes;
			FrameProf::Add(FrameProf::S_V_Sheet_Kb, bytes / 1024.0);
		}
		_Pinned1xUploads.clear();
		_Pinned1xUploadBytes.clear();
		if (_Pinned1xUploadBytes.capacity() > size_t(16u * 1024u * 1024u)) {
			std::vector<uint8_t, SheetRawBytes>().swap(_Pinned1xUploadBytes);
		}
	}
}

/// The second ground of a ground map of that many bytes, ROLE_NONE when it has none.
static int Second_Ground(uint8_t const * map, size_t bytes)
{
	int role = HdTerrain::ROLE_NONE;
	uint8_t most = 0;
	for (size_t i = 0; i < bytes; i += 4u) {
		if (map[i] > most) {
			most = map[i];
			role = map[i + 2u];
		}
	}
	return role;
}

/*
 * The ground map of a raised picture of water that runs down a slope: its diamond's, laid on the slope, so that the river's waves go on in the
 * picture. Each place takes what the diamond has as far across the channel. False when the pack does not give the diamond's.
 */
static bool Sheet_Read_Water_Ramp(SheetPlace const & place, int density, uint8_t * out)
{
	static std::vector<uint8_t> flat;
	int const flat_w = TILE_W * density;
	int const flat_h = TILE_H * density;
	flat.resize(HdTerrain::Picture_Bytes(TILE_W, TILE_H, density));
	if (!Sheet_Read_Picture(place.Map, TILE_W, TILE_H, density, flat.data())) {
		return false;
	}
	float const side = (place.WaterRamp == 4) ? 1.0f : -1.0f;		// Type 3 is type 4 seen in a mirror.
	int const w = place.Entry.Width * density;
	int const h = place.Entry.Height * density;
	for (int y = 0; y < h; ++y) {
		float const s = ((float(y) + 0.5f) / float(density) + float(place.WaterRampAt.Y)) / 12.0f;
		for (int x = 0; x < w; ++x) {
			float const d = side * ((float(x) + 0.5f) / float(density) + float(place.WaterRampAt.X) - 24.0f) / 24.0f;
			float const slope = (s + 1.0f - d) / 3.0f;
			float const across = std::clamp(slope + d, 0.02f, 1.31f);
			float const end0 = std::max(1.0f / 3.0f, 1.0f - 2.0f * across);
			float const end1 = std::min(1.0f, 3.0f - 2.0f * across);
			float const down = std::clamp(slope, std::min(end0, end1), std::max(end0, end1));
			float const fx = std::clamp(24.0f * (1.0f + side * (across - down)) * float(density) - 0.5f, 0.0f, float(flat_w - 1));
			float const fy = std::clamp(12.0f * (across + 2.0f * down - 1.0f) * float(density) - 0.5f, 0.0f, float(flat_h - 1));
			int const x0 = int(fx);
			int const y0 = int(fy);
			float const tx = fx - float(x0);
			float const ty = fy - float(y0);
			uint8_t const * const top = &flat[(size_t(y0) * size_t(flat_w) + size_t(x0)) * 4u];
			uint8_t const * const bottom = (y0 + 1 < flat_h) ? top + size_t(flat_w) * 4u : top;
			size_t const right = (x0 + 1 < flat_w) ? 4u : 0u;
			for (size_t c = 0; c < 2u; ++c) {
				float const upper = float(top[c]) + (float(top[right + c]) - float(top[c])) * tx;
				float const lower = float(bottom[c]) + (float(bottom[right + c]) - float(bottom[c])) * tx;
				out[c] = uint8_t(std::lround(upper + (lower - upper) * ty));
			}
			out[2] = HdTerrain::ROLE_WATER;
			out[3] = 255;
			out += 4;
		}
	}
	return true;
}

/// Reads all needed densities (in (place.Loaded, most]) for a place in a SINGLE decode pass.
/// Eliminates the 3x redundant 4x Zstd + PNG-Sub decode bug on HDP v4 mip0_only misses.
/// False when the pack fails, and nothing of the place is drawn from then on.
static bool Sheet_Load(SheetPlace & place, int most)
{
	if (place.Loaded >= most) {
		return true;
	}
	FrameProf::Scope prof_read(FrameProf::S_Sheet_Read);
	int const w = place.Entry.Width;
	int const h = place.Entry.Height;
	bool const is_ramp = place.WaterRamp != 0;
	bool const takes_map = !place.Raised || is_ramp;

	int densities[3] = {};
	int count = 0;
	for (int d = std::max(2 * place.Loaded, 1); d <= most; d *= 2) {
		densities[count++] = d;
	}
	if (count == 0) {
		return true;
	}

	size_t const base_at = _SheetUploadBytes.size();
	size_t slice_at[3] = {};
	size_t slice_bytes[3] = {};
	size_t own_pic_bytes[3] = {};
	size_t total_add = 0u;
	for (int k = 0; k < count; ++k) {
		int const d = densities[k];
		int const s = HdTerrain::Picture_Stream(d);
		slice_at[s] = base_at + total_add;
		slice_bytes[s] = HdTerrain::Picture_Bytes(w, place.Rows, d);
		own_pic_bytes[s] = HdTerrain::Picture_Bytes(w, h, d);
		total_add += slice_bytes[s];
	}
	_SheetUploadBytes.resize(base_at + total_add);

	uint8_t * own_ptrs[3] = { nullptr, nullptr, nullptr };
	uint8_t * map_ptrs[3] = { nullptr, nullptr, nullptr };
	uint8_t * bent_ptrs[3] = { nullptr, nullptr, nullptr };
	for (int k = 0; k < count; ++k) {
		int const d = densities[k];
		int const s = HdTerrain::Picture_Stream(d);
		uint8_t * const own = _SheetUploadBytes.data() + slice_at[s];
		size_t const pictures = takes_map ? 2u * own_pic_bytes[s] : own_pic_bytes[s];
		std::memset(own + pictures, 0, slice_bytes[s] - pictures);
		own_ptrs[s] = own;
		if (takes_map) {
			map_ptrs[s] = own + own_pic_bytes[s];
		}
		if (place.OwnMotion >= 0 && place.BentMotion >= 0) {
			size_t const light_bytes = (place.OwnLight >= 0) ? HdTerrain::Picture_Bytes(w, MotionMap::Rows(h), d) : 0u;
			bent_ptrs[s] = own + pictures + light_bytes;
		}
	}

	bool const has_own = Sheet_Read_Picture_Chain(place.Own, w, h, own_ptrs);
	if (!has_own) {
		for (int k = 0; k < count; ++k) {
			int const s = HdTerrain::Picture_Stream(densities[k]);
			std::memset(own_ptrs[s], 0, own_pic_bytes[s]);
		}
	}
	bool has_map = false;
	if (is_ramp) {
		has_map = true;
		for (int k = 0; k < count; ++k) {
			int const d = densities[k];
			int const s = HdTerrain::Picture_Stream(d);
			if (!Sheet_Read_Water_Ramp(place, d, map_ptrs[s])) {
				has_map = false;
				break;
			}
		}
	} else if (takes_map) {
		has_map = Sheet_Read_Picture_Chain(place.Map, w, h, map_ptrs);
	}
	if (!has_own && !has_map) {
		_SheetUploadBytes.resize(base_at);
		place.ReadFailed = true;
		if (place.Loaded == 0) {
			place.Entry.Width = 0;
			place.Area = 0;
		}
		return false;
	}
	bool const has_bent = (place.OwnMotion >= 0 && place.BentMotion >= 0 && has_own)
		&& Sheet_Read_Picture_Chain(place.BentMotion, w, MotionMap::Rows(h), bent_ptrs);

	bool const first_load = (place.Loaded == 0);
	for (int k = 0; k < count; ++k) {
		int const d = densities[k];
		int const s = HdTerrain::Picture_Stream(d);
		uint8_t * const own = own_ptrs[s];
		uint8_t * const ground = map_ptrs[s];
		size_t const bytes = own_pic_bytes[s];
		size_t const pictures = takes_map ? 2u * bytes : bytes;
		size_t const pitch = size_t(w * d) * 4u;
		if (!has_map && takes_map) {
			HdTerrain::Fill_Plain_Map(ground, bytes, place.OnWater ? HdTerrain::MAP_ON_WATER : HdTerrain::MAP_NONE);
		} else if (has_map && !is_ramp && first_load && k == 0) {
			place.Role = Second_Ground(ground, bytes);
			place.Pool = HdTerrain::Most_Pool(ground, bytes);
		}
		if (place.OwnLight >= 0 && has_own) {
			std::vector<uint8_t> glow;
			int gw = 0;
			int gh = 0;
			place.Lit = _SheetLight.Read(place.OwnLight, d, stbi_zlib_decode_buffer, glow, gw, gh);
			for (int gy = 0; place.Lit && gy < gh; ++gy) {
				std::memcpy(own + pictures + size_t(gy) * pitch, glow.data() + size_t(gy) * size_t(gw) * 4u, size_t(gw) * 4u);
			}
		}
		if (place.OwnMotion >= 0 && has_own) {
			uint8_t * const below = own + pictures + ((place.OwnLight >= 0) ? HdTerrain::Picture_Bytes(w, MotionMap::Rows(h), d) : 0u);
			if (has_bent && below[2] > MotionMap::KIND_NONE && below[2] < MotionMap::KIND_COUNT) {
				place.Motion = below[2];
			} else {
				place.Motion = _SheetMotion.Unpack(place.OwnMotion, d, stbi_zlib_decode_buffer, below, pitch);
			}
		}
		_SheetUploads.push_back({ place.Layer, d, place.Entry.X, place.Entry.Y, w, place.Rows, slice_at[s] });
	}
	place.Loaded = most;
	if (place.Loaded >= _SheetDensity.Now()) {
		_SheetReadAhead.Drop_Unpacked(place.Own);
		_SheetReadAhead.Drop_Unpacked(place.Map);
		_SheetReadAhead.Drop_Unpacked(place.BentMotion);
	}
	return true;
}

/// Mirrors an already-decoded 1x base diamond (RGBA8 + RG8) into the dedicated pinned 1x base-terrain atlas with zero extra decode.
static void Sheet_Mirror_To_Pinned1x(uint64_t key, SheetPlace const & src, uint8_t const * d1_rgba, uint32_t d1_bytes, uint8_t const * rg8_data, uint32_t rg8_bytes)
{
	if (src.Raised || src.WaterRamp != 0 || src.Entry.Width != TILE_W || src.Entry.Height != TILE_H
		|| !bgfx::isValid(_Pinned1xAtlas) || !bgfx::isValid(_Pinned1xTileAtlas)
		|| !_Pinned1xPool.Fits(TILE_W, src.Rows) || d1_rgba == nullptr || rg8_data == nullptr) {
		return;
	}
	auto const existing = _Pinned1xPlaces.find(key);
	if (existing != _Pinned1xPlaces.end()) {
		_Pinned1xPool.Touch(existing->second.PoolSlot, _PrepareSerial);
		return;
	}
	int slot = -1;
	uint64_t evicted = HdTerrain::FixedSlotPool::EMPTY_KEY;
	if (!_Pinned1xPool.Alloc_Or_Evict(key, _PrepareSerial, slot, evicted)) {
		return;
	}
	if (evicted != HdTerrain::FixedSlotPool::EMPTY_KEY) {
		_Pinned1xPlaces.erase(evicted);
	}
	HdTerrain::FixedSlotPool::SlotInfo const & info = _Pinned1xPool.Slot(slot);
	SheetPlace pinned = src;
	pinned.Layer = info.Layer;
	pinned.Entry.X = info.X;
	pinned.Entry.Y = info.Y;
	pinned.Loaded = 1;
	pinned.NoRoom = false;
	pinned.PoolSlot = slot;
	pinned.Pinned1x = true;
	pinned.Seen = _PrepareSerial;

	size_t const rgba_at = _Pinned1xUploadBytes.size();
	_Pinned1xUploadBytes.resize(rgba_at + d1_bytes);
	std::memcpy(_Pinned1xUploadBytes.data() + rgba_at, d1_rgba, d1_bytes);
	_Pinned1xUploads.push_back({ info.Layer, 1, info.X, info.Y, TILE_W, src.Rows, rgba_at });

	size_t const rg8_at = _Pinned1xUploadBytes.size();
	_Pinned1xUploadBytes.resize(rg8_at + rg8_bytes);
	std::memcpy(_Pinned1xUploadBytes.data() + rg8_at, rg8_data, rg8_bytes);
	_Pinned1xUploads.push_back({ info.Layer, 0, info.X, info.Y, TILE_W, TILE_H, rg8_at });

	_Pinned1xPlaces.emplace(key, pinned);
}

/// Ensures a base diamond is resident in the dedicated pinned 1x base-terrain atlas (decoding only 1x; fast on HDP v5).
static SheetPlace * Sheet_Ensure_Pinned1x(uint64_t key, SheetPick const & pick, IsoTileRecord const * record, int set_height, bool flat_extra)
{
	if (pick.Picture < 0 || !bgfx::isValid(_Pinned1xAtlas) || !bgfx::isValid(_Pinned1xTileAtlas)) {
		return nullptr;
	}
	auto const found = _Pinned1xPlaces.find(key);
	if (found != _Pinned1xPlaces.end()) {
		_Pinned1xPool.Touch(found->second.PoolSlot, _PrepareSerial);
		return &found->second;
	}
	SheetArt const & art = _SheetArts[size_t(pick.Art)];
	auto const item = [&art, &pick](int part) -> int {
		auto const it = art.Items.find(Sheet_Item_Key(pick.Picture, pick.Slot, part));
		return (it != art.Items.end()) ? it->second : -1;
	};
	int const own_idx = item(0);
	int const map_idx = item(2);
	if (own_idx < 0 && map_idx < 0) {
		return nullptr;
	}
	HdSourceItem const * const own_item = (own_idx >= 0) ? &_HdSourceItems[size_t(own_idx)] : nullptr;
	if (own_item != nullptr && (int(own_item->W1x) != TILE_W || int(own_item->H1x) != TILE_H)) {
		return nullptr;
	}
	SheetPlace place;
	place.Raised = false;
	place.OnWater = pick.OnWater;
	place.Own = own_idx;
	place.Map = map_idx;
	place.Rows = 2 * TILE_H;
	place.OwnMotion = (own_item != nullptr) ? _SheetMotionOf[size_t(own_idx)] : -1;
	if (place.OwnMotion >= 0 && pick.Slot < 64) {
		auto const flow = art.Items.find(Sheet_Item_Key(pick.Picture, 256 + pick.Slot, 1));
		if (flow != art.Items.end()) {
			auto const & map = _HdSourceItems[size_t(flow->second)];
			if (map.PackIndex == own_item->PackIndex && map.W1x == TILE_W && map.H1x == MotionMap::Rows(TILE_H)) {
				place.BentMotion = flow->second;
			}
		}
	}
	if (place.OwnMotion >= 0 && !_Pinned1xPool.Fits(TILE_W, place.Rows + MotionMap::Rows(TILE_H))) {
		place.OwnMotion = -1;
	}
	place.Rows += (place.OwnMotion >= 0) ? MotionMap::Rows(TILE_H) : 0;
	place.OwnLight = (own_item != nullptr) ? _SheetLightOf[size_t(own_idx)] : -1;
	if (place.OwnLight >= 0 && !_Pinned1xPool.Fits(TILE_W, place.Rows + MotionMap::Rows(TILE_H))) {
		place.OwnLight = -1;
	}
	place.Rows += (place.OwnLight >= 0) ? MotionMap::Rows(TILE_H) : 0;
	if (!_Pinned1xPool.Fits(TILE_W, place.Rows)) {
		return nullptr;
	}
	place.Entry.Width = TILE_W;
	place.Entry.Height = TILE_H;
	place.Area = uint32_t(TILE_W + 2 * HdTerrain::PAD_1X) * uint32_t(place.Rows + 2 * HdTerrain::PAD_1X);

	uint32_t const d1_bytes = HdTerrain::Picture_Bytes(TILE_W, place.Rows, 1);
	uint32_t const pic_bytes = HdTerrain::Picture_Bytes(TILE_W, TILE_H, 1);
	std::vector<uint8_t> buf(d1_bytes, uint8_t(0));
	uint8_t * const own_dst = buf.data();
	uint8_t * const map_dst = own_dst + pic_bytes;
	uint8_t * own_outs[3] = { nullptr, nullptr, own_dst };
	uint8_t * map_outs[3] = { nullptr, nullptr, map_dst };
	bool const has_own = Sheet_Read_Picture_Chain(place.Own, TILE_W, TILE_H, own_outs);
	if (!has_own) {
		std::memset(own_dst, 0, pic_bytes);
	}
	bool const has_map = Sheet_Read_Picture_Chain(place.Map, TILE_W, TILE_H, map_outs);
	if (!has_own && !has_map) {
		return nullptr;
	}
	if (!has_map) {
		HdTerrain::Fill_Plain_Map(map_dst, pic_bytes, place.OnWater ? HdTerrain::MAP_ON_WATER : HdTerrain::MAP_NONE);
	} else {
		place.Role = Second_Ground(map_dst, pic_bytes);
		place.Pool = HdTerrain::Most_Pool(map_dst, pic_bytes);
	}
	size_t const pictures = 2u * pic_bytes;
	size_t const pitch = size_t(TILE_W) * 4u;
	if (place.OwnLight >= 0 && has_own) {
		std::vector<uint8_t> glow;
		int gw = 0;
		int gh = 0;
		place.Lit = _SheetLight.Read(place.OwnLight, 1, stbi_zlib_decode_buffer, glow, gw, gh);
		for (int gy = 0; place.Lit && gy < gh; ++gy) {
			std::memcpy(own_dst + pictures + size_t(gy) * pitch, glow.data() + size_t(gy) * size_t(gw) * 4u, size_t(gw) * 4u);
		}
	}
	if (place.OwnMotion >= 0 && has_own) {
		uint8_t * const below = own_dst + pictures + ((place.OwnLight >= 0) ? HdTerrain::Picture_Bytes(TILE_W, MotionMap::Rows(TILE_H), 1) : 0u);
		uint8_t * bent_outs[3] = { nullptr, nullptr, below };
		if (place.BentMotion >= 0 && Sheet_Read_Picture_Chain(place.BentMotion, TILE_W, MotionMap::Rows(TILE_H), bent_outs)
			&& below[2] > MotionMap::KIND_NONE && below[2] < MotionMap::KIND_COUNT) {
			place.Motion = below[2];
		} else {
			place.Motion = _SheetMotion.Unpack(place.OwnMotion, 1, stbi_zlib_decode_buffer, below, pitch);
		}
	}
	Unpack_Tile_Image(false, record, TILE_W, TILE_H, set_height, flat_extra, _UploadScratch);
	if (flat_extra) {
		GpuTerrain_Flatten_Extra_Z(_UploadScratch.data(), TILE_W, TILE_H, 0, set_height);
	}
	Sheet_Mirror_To_Pinned1x(key, place, buf.data(), d1_bytes, _UploadScratch.data(), uint32_t(_UploadScratch.size()));
	auto const inserted = _Pinned1xPlaces.find(key);
	return (inserted != _Pinned1xPlaces.end()) ? &inserted->second : nullptr;
}

/*
 * Puts the pictures of a cell's diamond (its own picture, and below it in the same place the ground map) or its raised image on a page, below
 * them the light map and the motion map of the picture if it has them, and the 8-bit image's indices and Z bytes at the same place of the tile atlas.
 * Uniform 48x24 base diamonds use the O(1) fixed-slot LRU pool (_BasePool) and mirror their 1x mip to the pinned 1x atlas with zero extra decode;
 * legacy IsExtra==1 raised tiles and motion/glow diamonds use the backward-compatible shelf packer.
 */
static void Sheet_Fill_Place(uint64_t key, bool raised, SheetPick const & pick, IsoTileRecord const * record, int set_height, bool flat_extra, SheetPlace & place, int load_density = -1)
{
	SheetArt const & art = _SheetArts[size_t(pick.Art)];
	auto const item = [&art, &pick](int part) -> int {
		auto const it = art.Items.find(Sheet_Item_Key(pick.Picture, pick.Slot, part));
		return (it != art.Items.end()) ? it->second : -1;
	};
	int const w = raised ? int(record->ExtraWidth) : TILE_W;
	int const h = raised ? int(record->ExtraHeight) : TILE_H;
	place.Raised = raised;
	place.OnWater = pick.OnWater;
	place.Own = item(raised ? 1 : 0);
	HdSourceItem const * const own = (place.Own >= 0) ? &_HdSourceItems[size_t(place.Own)] : nullptr;
	if (own != nullptr && (int(own->W1x) != w || int(own->H1x) != h)) {
		if (++_SheetMisfits <= 8) {
			DebugString("[HDTERRAIN] %s slot %u: a raised picture of %u x %u over an 8-bit image of %d x %d; not used\n",
				own->Filename, unsigned(own->Slot), unsigned(own->W1x), unsigned(own->H1x), w, h);
		}
		return;
	}
	place.Map = raised ? -1 : item(2);
	if (place.Own < 0 && place.Map < 0) {
		return;
	}
	if (raised && (record->RampType == 3 || record->RampType == 4)) {
		std::array<uint8_t, TILE_W * TILE_H * 4> flat;
		int const map = item(2);
		if (Sheet_Read_Picture(map, TILE_W, TILE_H, 1, flat.data()) && Second_Ground(flat.data(), flat.size()) == HdTerrain::ROLE_WATER) {
			place.Map = map;
			place.Role = HdTerrain::ROLE_WATER;
			place.WaterRamp = record->RampType;
			place.WaterRampAt = Point2D(record->ExtraX - record->X, record->ExtraY - record->Y);
		}
	}

	int const side = HdTerrain::Page_Side(_SheetDensity.Now());
	place.Rows = (raised && place.WaterRamp == 0) ? h : 2 * h;
	place.OwnMotion = (own != nullptr) ? _SheetMotionOf[size_t(place.Own)] : -1;
	if (!raised && place.OwnMotion >= 0 && pick.Slot < 64) {
		// Slots 64, 128 and 192 hold the model banks. A flow map in 256 + slot
		// follows its own picture only, never a later replacement of the picture.
		auto const flow = art.Items.find(Sheet_Item_Key(pick.Picture, 256 + pick.Slot, 1));
		if (flow != art.Items.end()) {
			auto const & map = _HdSourceItems[size_t(flow->second)];
			if (map.PackIndex == own->PackIndex && map.W1x == w && map.H1x == MotionMap::Rows(h)) {
				place.BentMotion = flow->second;
			}
		}
	}
	if (place.OwnMotion >= 0 && place.Rows + MotionMap::Rows(h) + 2 * HdTerrain::PAD_1X > side) {
		place.OwnMotion = -1;
	}
	place.Rows += (place.OwnMotion >= 0) ? MotionMap::Rows(h) : 0;
	place.OwnLight = (own != nullptr) ? _SheetLightOf[size_t(place.Own)] : -1;
	if (place.OwnLight >= 0 && place.Rows + MotionMap::Rows(h) + 2 * HdTerrain::PAD_1X > side) {
		place.OwnLight = -1;
	}
	place.Rows += (place.OwnLight >= 0) ? MotionMap::Rows(h) : 0;
	place.Area = uint32_t(w + 2 * HdTerrain::PAD_1X) * uint32_t(place.Rows + 2 * HdTerrain::PAD_1X);

	bool const use_base_pool = !raised && place.WaterRamp == 0 && _BasePool.Fits(w, place.Rows);
	if (use_base_pool) {
		int slot = -1;
		uint64_t evicted = HdTerrain::FixedSlotPool::EMPTY_KEY;
		if (!_BasePool.Alloc_Or_Evict(key, _PrepareSerial, slot, evicted)) {
			place.NoRoom = true;
			return;
		}
		if (evicted != HdTerrain::FixedSlotPool::EMPTY_KEY) {
			auto const ev_it = _SheetPlaces.find(evicted);
			if (ev_it != _SheetPlaces.end()) {
				bool const hot = (_PrepareSerial - ev_it->second.Seen) <= 180u;
				_SheetReadAhead.Mark_Evicted(ev_it->second.Own, hot);
				_SheetReadAhead.Mark_Evicted(ev_it->second.Map, hot);
				_SheetReadAhead.Mark_Evicted(ev_it->second.BentMotion, hot);
				_SheetPlaces.erase(ev_it);
			}
			++_SheetPoolEvictions;
		}
		HdTerrain::FixedSlotPool::SlotInfo const & info = _BasePool.Slot(slot);
		place.Entry.X = info.X;
		place.Entry.Y = info.Y;
		place.Layer = info.Layer;
		place.PoolSlot = slot;
		place.NoRoom = false;
	} else {
		place.NoRoom = !Sheet_Alloc(w, place.Rows, place.Entry.X, place.Entry.Y, place.Layer);
		if (place.NoRoom) {
			return;
		}
		_SheetPageFilled[place.Layer] += place.Area;
	}
	place.Entry.Width = w;
	place.Entry.Height = h;
	int const target_density = (load_density > 0) ? load_density : _SheetViewDensity;
	size_t const d1_at = _SheetUploadBytes.size();
	if (!Sheet_Load(place, target_density) && place.Loaded == 0) {
		if (place.PoolSlot >= 0) {
			_BasePool.Free_Slot(place.PoolSlot);
			place.PoolSlot = -1;
		}
		return;
	}
	Unpack_Tile_Image(raised, record, w, h, set_height, flat_extra, _UploadScratch);
	if (!raised && flat_extra) {
		// The road can still have the z rows of a painted wall or a quay.
		GpuTerrain_Flatten_Extra_Z(_UploadScratch.data(), w, h, 0, set_height);
	}
	if (!raised && place.WaterRamp == 0 && d1_at + HdTerrain::Picture_Bytes(w, place.Rows, 1) <= _SheetUploadBytes.size()) {
		Sheet_Mirror_To_Pinned1x(key, place, _SheetUploadBytes.data() + d1_at, HdTerrain::Picture_Bytes(w, place.Rows, 1),
			_UploadScratch.data(), uint32_t(_UploadScratch.size()));
	}
	_SheetUploads.push_back({ place.Layer, 0, place.Entry.X, place.Entry.Y, w, h, _SheetUploadBytes.size() });
	_SheetUploadBytes.insert(_SheetUploadBytes.end(), _UploadScratch.begin(), _UploadScratch.end());
	_HdUploadedTiles++;
}

static constexpr size_t SHEET_BYTES_PER_FRAME = 4u * 1024u * 1024u;		// What a frame reads for later ones.

/// Can a picture be had without unpacking it here?
static bool Sheet_Picture_Ready(int index)
{
	return index < 0 || _SheetPackPacked[_HdSourceItems[size_t(index)].PackIndex] == 0u
		|| (_SheetReadAhead.Is_Tiered() ? _SheetReadAhead.Is_Unpacked(index) : (_SheetReadAhead.Find(index, 0) != nullptr));
}

/// Is a picture already in RAM (either unpacked or packed in Tier 1 so no disk read is needed)?
static bool Sheet_Picture_In_Ram(int index)
{
	return index < 0 || _SheetPackPacked[_HdSourceItems[size_t(index)].PackIndex] == 0u
		|| (_SheetReadAhead.Is_Tiered() ? (_SheetReadAhead.Is_Unpacked(index) || _SheetReadAhead.Is_Packed(index))
			: (_SheetReadAhead.Find(index, 0) != nullptr));
}

/// Reads places that were wanted at once at their higher densities too, some each frame, so that a step closer finds them.
static void Sheets_Refine(void)
{
	// A scroll or reveal puts the pictures seen now ahead of work left from an earlier view.
	int unpack = 2;				// Synchronous main-thread unpacks per frame (bounded to prevent hitches).
	int request_budget = 8;		// Cap worker queue requests per frame to avoid ReadAhead mutex contention.
	for (bool visible : { true, false }) {
		size_t const budget = visible ? (SHEET_BYTES_PER_FRAME + SHEET_BYTES_PER_FRAME / 2u) : SHEET_BYTES_PER_FRAME;
		for (size_t i = _SheetCoarse.size(); i > 0 && _SheetUploadBytes.size() < budget; ) {
			--i;
			auto const it = _SheetPlaces.find(_SheetCoarse[i]);
			if (it != _SheetPlaces.end() && it->second.Entry.Width != 0 && !it->second.ReadFailed) {
				SheetPlace & place = it->second;
				if ((place.Seen == _PrepareSerial) != visible) continue;
				bool const ready = Sheet_Picture_Ready(place.Own) && Sheet_Picture_Ready(place.Map) && Sheet_Picture_Ready(place.BentMotion);
				if (!ready) {
					if (unpack > 0 && (visible || Sheet_Picture_In_Ram(place.Own))) {
						// Unpack directly on the main thread without enqueuing a redundant worker Request().
						--unpack;
					} else {
						if (request_budget > 0) {
							// Push visible sheets to the front of UrgentQueue and off-screen sheets to the back.
							if (!Sheet_Picture_Ready(place.Own)) _SheetReadAhead.Request(place.Own, visible);
							if (!Sheet_Picture_Ready(place.Map)) _SheetReadAhead.Request(place.Map, visible);
							if (!Sheet_Picture_Ready(place.BentMotion)) _SheetReadAhead.Request(place.BentMotion, visible);
							--request_budget;
						}
						continue;		// Remaining entries check atomic readiness with zero mutex locks.
					}
				}
				Sheet_Load(place, _SheetDensity.Now());
			}
			_SheetCoarse[i] = _SheetCoarse.back();
			_SheetCoarse.pop_back();
		}
	}
}

/// Lets the fields of the map's farms follow the Tiberium near them: all of them when the map is new, a few cells each frame from then on.
static void Farms_Update(void)
{
	size_t const count = size_t(FIELD_N) * size_t(FIELD_N);
	if (_TibBits.size() != count) {
		return;
	}
	bool const is_blue_zone = Theater_Traits(_HdTheater).IsBlueZone;
	bool const is_new = _FarmsRead != _TibReads;
	if (is_new) {
		_FarmsRead = _TibReads;
		_FarmNext = 0;
		_FarmCells.clear();
		for (int y = 0; y < FIELD_N; ++y) {
			for (int x = 0; x < FIELD_N; ++x) {
				Cell const at(x, y);
				if (!Map.Is_Valid(at)) {
					continue;
				}
				CellClass const & mc = Map[at];
				bool want = HalfCliff::Is_Farm_Ground(IsometricTileTypeClass::Further_Set(mc.ITType));
				if (!want && is_blue_zone && mc.ITType != ISOTILE_INVALID && int(mc.ITType) < IsometricTileTypes.Count()) {
					IsometricTileTypeClass const * tile = IsometricTileTypes[mc.ITType];
					int const art = Sheet_Art_Of(tile);
					if (art >= 0 && _SheetArts[size_t(art)].Pictures.Has_Stages()) {
						want = true;
					}
				}
				if (want) {
					_FarmCells.push_back(uint32_t(x) + uint32_t(y) * uint32_t(FIELD_N));
				}
			}
		}
		_FarmStage.assign(_FarmCells.empty() ? size_t(0) : count, uint8_t(0));
		_FarmDirtyRows[0] = _FarmActiveDirty[0] = INT_MAX;
		_FarmDirtyRows[1] = _FarmActiveDirty[1] = INT_MIN;
		_FarmSweepLeft = 0u;
	}
	if (_FarmCells.empty()) {
		return;
	}
	int const reach = is_blue_zone ? Quarantine::PROX_REACH : HdTerrain::FIELD_REACH;
	size_t const step_budget = is_blue_zone ? size_t(512) : FARM_CELLS_PER_FRAME;
	if (!is_new) {
		if (_FarmDirtyRows[1] >= _FarmDirtyRows[0]) {
			_FarmActiveDirty[0] = std::min(_FarmActiveDirty[0], _FarmDirtyRows[0]);
			_FarmActiveDirty[1] = std::max(_FarmActiveDirty[1], _FarmDirtyRows[1]);
			_FarmDirtyRows[0] = INT_MAX;
			_FarmDirtyRows[1] = INT_MIN;
			_FarmSweepLeft = _FarmCells.size();
		}
		if (_FarmSweepLeft == 0u) {
			return;
		}
	}
	size_t const steps = is_new ? _FarmCells.size() : std::min(step_budget, _FarmSweepLeft);
	for (size_t k = steps; k > 0; --k) {
		uint32_t const cell = _FarmCells[_FarmNext];
		_FarmNext = (_FarmNext + 1 < _FarmCells.size()) ? _FarmNext + 1 : 0;
		int const x = int(cell % uint32_t(FIELD_N));
		int const y = int(cell / uint32_t(FIELD_N));
		if (!is_new && (y < _FarmActiveDirty[0] - reach || y > _FarmActiveDirty[1] + reach)) {
			continue;
		}
		int nearest = 2 * (reach + 1) * (reach + 1);		// The square of the distance.
		for (int ny = std::max(y - reach, 0); ny <= std::min(y + reach, FIELD_N - 1); ++ny) {
			for (int nx = std::max(x - reach, 0); nx <= std::min(x + reach, FIELD_N - 1); ++nx) {
				if ((_TibBits[size_t(nx) + size_t(ny) * size_t(FIELD_N)] & 1u) != 0) {
					nearest = std::min(nearest, (nx - x) * (nx - x) + (ny - y) * (ny - y));
				}
			}
		}
		float const dist = std::sqrt(float(nearest));
		uint32_t const h = HdTerrain::Place_Hash(x, y);
		_FarmStage[cell] = uint8_t(is_blue_zone ? Quarantine::Proximity_Stage(dist, h) : HdTerrain::Field_Stage(dist, h));
	}
	if (!is_new) {
		_FarmSweepLeft = (_FarmSweepLeft > steps) ? (_FarmSweepLeft - steps) : 0u;
		if (_FarmSweepLeft == 0u) {
			_FarmActiveDirty[0] = INT_MAX;
			_FarmActiveDirty[1] = INT_MIN;
		}
	}
}


/// The pictures a cell shows of its tile: chosen by the slow noises where its block begins and by the blocks beside it (picturerow.h), so all cells of a block choose the same.
/// Those of a farm's fields (and Blue-Zone staged terrain) follow the Tiberium near them instead of the noises.
static SheetPick Sheet_Pick_Of(IsometricTileTypeClass const * tile, IsoTileSet const * set, Cell const & cell, int subtile)
{
	SheetPick pick;
	int const art = Sheet_Art_Of(tile);
	if (set == nullptr || set->Tile_Count() <= 0) {
		return pick;
	}
	if (art < 0 && Map[cell].ITType != ISOTILE_NONE && int(Map[cell].ITType) != int(TILE_CLEAR)) {
		return pick;
	}
	int const width = std::max(set->Map_Width(), 1);
	pick.Art = art;
	pick.Slot = subtile % set->Tile_Count();
	pick.Art = _SheetJoins.Pick({pick.Art, pick.Slot}, [&cell](int side) {
		static constexpr int DX[] = {1, 0, -1, 0};
		static constexpr int DY[] = {0, 1, 0, -1};
		Cell const at(cell.X + DX[side], cell.Y + DY[side]);
		if (Map.Is_Valid(at)) {
			CellClass const & other = Map[at];
			int const type = int(other.ITType);
			if (type >= 0 && type < IsometricTileTypes.Count()) {
				int const other_art = Sheet_Art_Of(IsometricTileTypes[type]);
				if (other_art >= 0) {
					return HdTerrain::Joins::Cut{other_art, int(other.SubTile)};
				}
			}
		}
		return HdTerrain::Joins::OPEN;
	});
	if (pick.Art < 0) {
		return pick;
	}
	int const x = cell.X - pick.Slot % width;
	int const y = cell.Y - pick.Slot / width;
	size_t const place = size_t(std::clamp(x, 0, FIELD_N - 1)) + size_t(std::clamp(y, 0, FIELD_N - 1)) * size_t(FIELD_N);
	uint8_t const * const noise = &_SheetNoise[place * 4u];
	HdTerrain::PictureSet const & pictures = _SheetArts[size_t(pick.Art)].Pictures;
	bool const is_farm = HalfCliff::Is_Farm_Ground(IsometricTileTypeClass::Further_Set(tile->HeapID));
	bool const use_prox = Quarantine::Should_Use_Proximity_Stage(Theater_Traits(_HdTheater).IsBlueZone, is_farm, pictures.Has_Stages());
	HdTerrain::PictureSet::Row const row = use_prox ? pictures.Row_Of_Stage(_FarmStage.empty() ? 0 : int(_FarmStage[place]))
		: pictures.Row_At(float(noise[0]) / 255.0f, float(noise[1]) / 255.0f, HdTerrain::Place_Hash(x, y));
	if (row.Count > 0) {
		int const height = std::max(set->Map_Height(), 1);
		CellClass const & map_cell = Map[cell];
		bool const use_step_pick = map_cell.Is_Tile_Rock_Step() || map_cell.Is_Tile_Cliff() || map_cell.Is_Half_Cliff_Rock() || map_cell.Is_Tile_Rock_Slope();
		pick.Picture = row.Pictures[use_step_pick ? PictureRow::Pick_Step(x, y, width, height, row.Count) : PictureRow::Pick(x, y, width, height, row.Count)];
	}
	return pick;
}

/// Settles how dense the pages are for a view of view_size pixels (1x) that reads its pictures at `density`.
static void Sheets_Choose_Density(int density, int view_size)
{
	int const before = _SheetDensity.Now();
	// Many pictures stand in a view more than once: one four times as large needs about three times as many, and none more than the map's widest view holds.
	double const seen = (_SheetViewSeen > 0) ? double(_SheetAreaSeen) * std::pow(double(view_size) / double(_SheetViewSeen), 0.75) : 0.6 * double(view_size);
	uint64_t const ceiling = (view_size > _SheetViewSeen && _SheetAreaViewMax > 0u)
		? std::min(_SheetAreaAll, std::max(_SheetAreaViewMax, _SheetAreaSeen))
		: _SheetAreaAll;
	uint64_t const area = std::min(uint64_t(seen), ceiling);
	if (_SheetDensity.Step(_PrepareSerial, density, _SheetPagesFull, area, _HdLayerCount, view_size != _SheetViewSeen)) {
		static int _told = 0;
		if (_SheetDensity.Now() != HdTerrain::SCALE && _SheetDensity.Now() != before) {
			++_SheetHalfDensityDrops;
			if (_told < 8) {
				++_told;
				DebugString("[HDTERRAIN] at %dx the pictures of the view would fill %d%% of the pages; packed at %dx\n",
					HdTerrain::SCALE, int(100.0f * HdTerrain::Page_Share(area, _HdLayerCount, HdTerrain::SCALE)), _SheetDensity.Now());
			}
		}
		Sheets_Empty_Pages();
	} else {
		if (_SheetPagesFull) {
			std::erase_if(_SheetPlaces, [](auto const & it) { return it.second.NoRoom; });
		}
		Sheets_Keep_Room();
	}
	_SheetPagesFull = false;
	_SheetAreaSeen = 0;
	std::fill(std::begin(_SheetPageDrawn), std::end(_SheetPageDrawn), 0u);
	_SheetViewSeen = view_size;
	_SheetViewDensity = std::min(density, _SheetDensity.Now());
}

/// Sees whether the legacy shelf pages this frame drew from, if it did from all, have room for another raised picture.
static void Sheets_Count_Pages(void)
{
	int const shelf_pages = _SheetPages - _BasePoolLayers;
	if (shelf_pages <= 0) {
		return;
	}
	bool const all = std::count(_SheetPageUse + _BasePoolLayers, _SheetPageUse + _SheetPages, _PrepareSerial) == shelf_pages;
	_SheetPagesFull = _SheetPagesFull || (all && !_HdPacker.Has_Room(TILE_W, 160));
}

/// Notes that this frame draws a picture. Only on the game thread.
static void Sheet_Note_Seen(SheetPlace & place)
{
	MAIN_THREAD_ASSERT("GpuTerrain::Sheet_Note_Seen");
	if (place.Pinned1x) {
		if (place.PoolSlot >= 0) {
			_Pinned1xPool.Touch(place.PoolSlot, _PrepareSerial);
		}
		place.Seen = _PrepareSerial;
		return;
	}
	if (place.Seen != _PrepareSerial) {
		place.Seen = _PrepareSerial;
		_SheetAreaSeen += place.Area;
		if (place.NoRoom) {
			_SheetPagesFull = true;
		} else if (place.PoolSlot >= 0) {
			_BasePool.Touch(place.PoolSlot, _PrepareSerial);
			_SheetPageUse[place.Layer] = _PrepareSerial;
		} else {
			_SheetPageUse[place.Layer] = _PrepareSerial;
			_SheetPageDrawn[place.Layer] += place.Area;
		}
	}
}

// Optional pictures of the ground left when a model replaces the painted bridge or tunnel.
// The ordinary slots stay intact for a missing model, an incomplete support or a comparison view.
static constexpr int MODEL_BANK = 64;		// At the cell's elevation, with rock behind the model.
static constexpr int MODEL_FOOT = 128;		// Four levels below the deck.
static constexpr int MODEL_RIM = 192;		// The near edge of the bank.


static bool Has_Model_Picture(SheetPick const & pick, int offset, int part)
{
	return pick.Picture >= 0 && _SheetArts[size_t(pick.Art)].Items.count(Sheet_Item_Key(pick.Picture, pick.Slot + offset, part)) != 0;
}


// The ground beside a narrow crossing can still carry a three-cell road end from the old route.
// Choose the matching width and centre from the straight piece touching that end. A cropped
// edge can have only one or two of the original three cells left.
static int Approach_Picture(SheetPick const & pick, CellClass const & cell)
{
	constexpr int first = 256;
	constexpr int stride = 8;
	int const start = int(IsometricTileTypeClass::NarrowBridgeSet);
	if (start == int(ISOTILE_INVALID) || pick.Picture < 0) {
		return(0);
	}
	int const number = int(cell.ITType) - start + 1;
	bool const end = Paved_Road_End_Tile(int(cell.ITType));
	bool const straight = number == 7 || number == 10 || number == 19 || number == 22;
	// Some theatres have a raised quay over open water in the ordinary approach pictures.
	// A replacement at 344+s carries the whole road at the height of the landing.
	bool const extension = (number >= 7 && number <= 12) || (number >= 19 && number <= 24);
	int const land = extension && Has_Model_Picture(pick, first + 11 * stride, 0) ? first + 11 * stride : 0;
	int const pave = int(IsometricTileTypeClass::ClearToPaveLat);
	bool const fringe = pave != int(ISOTILE_INVALID) && int(cell.ITType) >= pave && int(cell.ITType) < pave + 16;
	int const paved = int(IsometricTileTypeClass::PavedRoads);
	bool const remnant = paved != int(ISOTILE_INVALID) && (int(cell.ITType) == paved || int(cell.ITType) == paved + 1);
	if ((!end && !straight && !fringe && !remnant) || !Has_Model_Picture(pick, first, 0)) {
		return(land);
	}

	Cell const here = cell.CellID;
	if (remnant) {
		// A narrow straight can also take the middle of a three-wide road at the map edge.
		bool const along_y = int(cell.ITType) != paved;
		int const shift = 1 - int(cell.SubTile);
		Cell const at(here.X + (along_y ? shift : 0), here.Y + (along_y ? 0 : shift));
		if (shift != 0 && Map.Is_Valid(at) && Map[at].Height == cell.Height) {
			int const road = int(Map[at].ITType) - start + 1;
			if (road == (along_y ? 10 : 7) || road == (along_y ? 22 : 19)) {
				return(first);
			}
		}
		return(0);
	}
	if (fringe) {
		// Fade only the side cropped by the road. Preserve the joins between adjacent pavement cells.
		for (int side = 0; side < 4; ++side) {
			int const step = (side & 1) ? 1 : -1;
			Cell const at(here.X + (side < 2 ? step : 0), here.Y + (side < 2 ? 0 : step));
			int const offset = first + stride * side;
			if (Map.Is_Valid(at) && Map[at].Height == cell.Height && Map[at].Is_Tile_Narrow_Bridge()
				&& Has_Model_Picture(pick, offset, 0)) {
				return(offset);
			}
		}
		return(0);
	}

	bool const along_y = end ? ((int(cell.ITType) - int(IsometricTileTypeClass::PavedRoadEnds)) & 1) != 0
		: number == 10 || number == 22;
	// Some conversions leave one old road-end diamond beneath the short track to the head.
	if (end && cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12
		&& Has_Model_Picture(pick, first + 10 * stride, 0)) {
		for (int d : { -2, 2 }) {
			Cell const at(here.X + (along_y ? 0 : d), here.Y + (along_y ? d : 0));
			if (Map.Is_Valid(at) && Map[at].Height == cell.Height) {
				int const rail = int(Map[at].ITType) - start + 1;
				if (rail == (along_y ? 28 : 25) || rail == (along_y ? 29 : 26)
					|| rail == (along_y ? 34 : 31) || rail == (along_y ? 35 : 32)) {
					return(first + 10 * stride);
				}
			}
		}
	}
	for (int sign : { -1, 1 }) {
		for (int lane = 0; lane < (end ? 3 : 1); lane++) {
			int const shift = end ? lane - int(cell.SubTile) : 0;
			Cell const at(here.X + (along_y ? shift : sign), here.Y + (along_y ? sign : shift));
			if (!Map.Is_Valid(at) || Map[at].Height != cell.Height) {
				continue;
			}
			CellClass const & next = Map[at];
			int choice = -1;
			if (end) {
				int const road = int(next.ITType) - start + 1;
				if (road == (along_y ? 22 : 19)) {
					choice = lane;
				} else if (road == (along_y ? 10 : 7)) {
					int const left = lane - int(next.SubTile);
					if (left == 0 || left == 1) {
						choice = 3 + left;
					}
				}
				if (choice >= 0 && sign > 0) {
					choice += 5;
				}
			} else if (!next.Is_Tile_Paved_Road_End() && (next.Is_Tile_Paved_Road() || next.Is_Tile_Dirt_Road())) {
				choice = sign > 0 ? 0 : 1;
			}
			int const offset = first + stride * choice;
			if (choice >= 0 && Has_Model_Picture(pick, offset, 0)) {
				return(offset);
			}
		}
	}
	return(land);
}


static uint64_t Sheet_Place_Key(bool raised, SheetPick const & pick, bool flat_extra)
{
	return uint64_t(uint32_t(pick.Art)) << 32 | uint64_t(pick.Picture) << 24
		| uint64_t(!raised && flat_extra ? 1 : 0) << 17 | uint64_t(pick.Slot) << 1 | uint64_t(raised ? 1 : 0);
}


/// Where the pictures of a cell's diamond, or its raised image, lie in the atlas; null when the pack has none for it. New ones are read and placed; a band leaves their cell to the game thread.
static SheetPlace const * Sheet_Tile(bool raised, SheetPick const & pick, IsoTileRecord const * record, int set_height, bool flat_extra, TerrainBand * band)
{
	if (pick.Picture < 0) {
		return nullptr;
	}
	uint64_t const key = Sheet_Place_Key(raised, pick, flat_extra);
	auto it = _SheetPlaces.find(key);
	bool const is_known = it != _SheetPlaces.end();
	if (!is_known || (!it->second.ReadFailed && it->second.Entry.Width != 0 && it->second.Loaded < _SheetViewDensity)) {
		if (band != nullptr) {
			band->Bailed = true;
			return nullptr;
		}
		if (is_known) {
			Sheet_Load(it->second, _SheetViewDensity);
		} else {
			// During rapid panning/jumping, serve an already-pinned 1x base diamond immediately to avoid a
			// main-thread 4x decode stall and queue async promotion into the 2x/4x fixed-slot pool.
			if (!raised && bgfx::isValid(_Pinned1xAtlas)) {
				auto const pin_it = _Pinned1xPlaces.find(key);
				if (pin_it != _Pinned1xPlaces.end()) {
					StreamSched::CameraSnapshot const & cam = StreamSched::Global().Camera();
					bool const fast_move = cam.JumpedThisFrame || cam.SpeedPxPerSec > 450.0f;
					SheetPlace & pinned = pin_it->second;
					if (fast_move && _SheetViewDensity > 1 && !Sheet_Picture_Ready(pinned.Own)) {
						_SheetReadAhead.Request(pinned.Own, true);
						_SheetReadAhead.Request(pinned.Map, true);
						_SheetReadAhead.Request(pinned.BentMotion, true);
						Sheet_Note_Seen(pinned);
						++_SheetPinnedHits;
						return &pinned;
					}
				}
			}
			SheetPlace place;
			Sheet_Fill_Place(key, raised, pick, record, set_height, flat_extra, place);
			if (!raised && place.NoRoom && bgfx::isValid(_Pinned1xAtlas)) {
				if (SheetPlace * const pinned = Sheet_Ensure_Pinned1x(key, pick, record, set_height, flat_extra)) {
					Sheet_Note_Seen(*pinned);
					++_SheetPinnedHits;
					return pinned;
				}
			}
			it = _SheetPlaces.emplace(key, place).first;
			if (!place.ReadFailed && place.Entry.Width != 0 && place.Loaded < _SheetDensity.Now()) {
				_SheetCoarse.push_back(key);
				_SheetReadAhead.Request(place.Own, true);
				_SheetReadAhead.Request(place.Map, true);
				_SheetReadAhead.Request(place.BentMotion, true);
			}
		}
	}
	SheetPlace & place = it->second;
	if (place.Area != 0) {
		if (band != nullptr) {
			band->Note_Place(&place);
		} else {
			Sheet_Note_Seen(place);
		}
	}
	if (place.NoRoom) {
		// Base diamonds NEVER fall back to 8-bit LUT when the 2x/4x pool is momentarily full:
		// serve them from the pinned 1x base-terrain atlas instead!
		if (!raised && band == nullptr && bgfx::isValid(_Pinned1xAtlas)) {
			if (SheetPlace * const pinned = Sheet_Ensure_Pinned1x(key, pick, record, set_height, flat_extra)) {
				Sheet_Note_Seen(*pinned);
				++_SheetPinnedHits;
				return pinned;
			}
		}
		if (pick.Picture != 0) {
			return Sheet_Tile(raised, SheetPick{ pick.Art, 0, pick.Slot, pick.OnWater }, record, set_height, flat_extra, band);
		}
	}
	return (place.Entry.Width != 0 && place.Loaded >= _SheetViewDensity) ? &place : nullptr;
}


/// The picture of what lies on the water below a cell of a deck: its shade, the mirrored piles and their foam, in the look the deck has there. Null when the pack has none.
static SheetPlace const * Sheet_Below_Deck(CellClass const & deck, Cell const & cell, IsoTileRecord const * water, int set_height)
{
	IsometricTileTypeClass const * const tile = IsometricTileTypes[int(deck.ITType)];
	IsoTileSet const * const set = static_cast<IsoTileSet const *>(tile->Get_Image_Data());
	SheetPick pick = Sheet_Pick_Of(tile, set, cell, deck.SubTile);
	if (pick.Picture < 0) {
		return nullptr;
	}
	pick.Slot = HdTerrain::Below_Slot(pick.Slot, set->Tile_Count());
	pick.OnWater = true;
	return Sheet_Tile(false, pick, water, set_height, false, nullptr);
}

/*
 * Low plants strewn over the ground of sheets (groundplants.h, ground_plants.sh). Their pictures lie together on one page, each in a field of
 * the same size with the root at the same place, body over shadow; below all of them, in the red, lies what glows of them.
 */

/// The HD picture a line of [GroundPlants] names, null when there is none.
static tc32::TcSprite const * Plants_Sprite(size_t line)
{
	char name[260];
	char const * const stem = TheaterPlants[line].Name.c_str();
	_makepath(name, nullptr, nullptr, stem, Theater_Art_Suffix(stem, Scen->Theater));
	ShapeSet const * const shape = static_cast<ShapeSet const *>(MFCD::Retrieve(name));
	return (shape != nullptr) ? Tc32_Sprite(shape) : nullptr;
}


static int Plants_Picture_Count(void)
{
	return int(std::min(TheaterPlants.size(), size_t(GroundPlants::PICTURES)));
}


/// Reads the list of the low plants, how large the field of a picture must be and what each picture covers. Its root is the middle of its canvas.
static void Plants_Read_Shapes(void)
{
	static constexpr int SEEN = 10;			// The alpha from which a texel counts.
	static constexpr int REACH_X = 24;		// A picture is cut off so far from its root.
	static constexpr int REACH_Y = 16;
	std::vector<std::vector<Point2D>> covered(static_cast<size_t>(Plants_Picture_Count()));
	int box[4] = { 0, 0, 1, 1 };
	for (size_t i = 0; i < covered.size(); ++i) {
		tc32::TcSprite const * const sprite = Plants_Sprite(i);
		if (sprite == nullptr) {
			DebugString("[PLANTS] %s has no HD picture and is left out\n", TheaterPlants[i].Name.c_str());
			continue;
		}
		for (int index = 0; index < std::min(int(sprite->file.frames.size()), 2); ++index) {
			tc32::TcFrameRT const * const frame = sprite->GetFrame(index);
			for (int at = 0; frame != nullptr && at < int(frame->texels.size()); ++at) {
				int const x = frame->x + at % frame->w - int(sprite->file.canvas_w) / 2;
				int const y = frame->y + at / frame->w - int(sprite->file.canvas_h) / 2;
				if (int(frame->texels[size_t(at)].a) >= SEEN && std::abs(x) < REACH_X && std::abs(y) < REACH_Y) {
					covered[i].push_back(Point2D(x, y));
					box[0] = std::min(box[0], x);
					box[1] = std::min(box[1], y);
					box[2] = std::max(box[2], x + 1);
					box[3] = std::max(box[3], y + 1);
				}
			}
		}
	}
	int const w = box[2] - box[0];
	int const h = box[3] - box[1];
	_PlantsField[0] = w;
	_PlantsField[1] = h;
	_PlantsField[2] = -box[0];
	_PlantsField[3] = -box[1];
	_PlantsField[4] = std::clamp((HdTerrain::Page_Side(4) - 2 * HdTerrain::PAD_1X) / w, 1, std::max(int(covered.size()), 1));
	_Plants.Set_List(TheaterPlants);
	std::vector<uint8_t> solid;
	for (size_t i = 0; i < covered.size(); ++i) {
		solid.assign(size_t(w) * size_t(h), uint8_t(0));
		for (Point2D const & at : covered[i]) {
			solid[size_t(at.Y - box[1]) * size_t(w) + size_t(at.X - box[0])] = 1;
		}
		_Plants.Set_Shape(int(i), solid.data(), w, h, -box[0], -box[1]);
	}
}


/// Draws the pictures of the low plants at a density into `texels`, which are zero, w wide (1x), what glows of them `rows` below.
static void Plants_Draw_Pictures(int density, int w, int rows, uint8_t * texels)
{
	int const count = Plants_Picture_Count();
	int const columns = _PlantsField[4];
	size_t const pitch = size_t(w * density) * 4u;
	int const field_w = _PlantsField[0] * density;
	int const field_h = _PlantsField[1] * density;
	for (int i = 0; i < count; ++i) {
		tc32::TcSprite const * const sprite = Plants_Sprite(size_t(i));
		if (sprite == nullptr) {
			continue;
		}
		uint8_t * const field = texels + size_t(i / columns * field_h) * pitch + size_t(i % columns * field_w) * 4u;
		uint8_t * const glow = field + size_t(rows * density) * pitch;
		for (int index = std::min(int(sprite->file.frames.size()), 2) - 1; index >= 0; --index) {
			// The shadow first, then the body over it.
			int scale = 1;
			tc32::TcFrameRT const * const frame = sprite->GetFrameScaled(index, density, &scale);
			if (frame == nullptr || frame->texels.empty()) {
				continue;
			}
			int const left = (frame->x - int(sprite->file.canvas_w) / 2 + _PlantsField[2]) * scale;
			int const top = (frame->y - int(sprite->file.canvas_h) / 2 + _PlantsField[3]) * scale;
			for (int row = 0; row < field_h; ++row) {
				for (int column = 0; column < field_w; ++column) {
					int const tx = column * scale / density - left;
					int const ty = row * scale / density - top;
					if (tx < 0 || ty < 0 || tx >= frame->w || ty >= frame->h) {
						continue;
					}
					tc32::TcTexel const & texel = frame->texels[size_t(ty) * size_t(frame->w) + size_t(tx)];
					float const alpha = float(texel.a) * (frame->shadow ? GroundPlants::Look::SHADOW : 1.0f) * (1.0f / 255.0f);
					float const lit = frame->shadow ? 0.0f : 1.0f;
					float const own[4] = { float(texel.r) * lit, float(texel.g) * lit, float(texel.b) * lit, 255.0f };
					uint8_t * const out = field + size_t(row) * pitch + size_t(column) * 4u;
					for (int c = 0; c < 4; ++c) {
						out[c] = uint8_t(own[c] * alpha + float(out[c]) * (1.0f - alpha) + 0.5f);
					}
					if (!frame->shadow) {
						glow[size_t(row) * pitch + size_t(column) * 4u] = uint8_t(float(texel.emissive) * alpha * GroundPlants::Look::SHINE + 0.5f);
					}
				}
			}
		}
	}
}


/// Puts the pictures of the low plants on a page.
static void Plants_Fill_Place(SheetPlace & place)
{
	int const columns = _PlantsField[4];
	int const w = _PlantsField[0] * columns;
	int const rows = _PlantsField[1] * ((Plants_Picture_Count() + columns - 1) / columns);
	place.Rows = 2 * rows;
	place.Area = uint32_t(w + 2 * HdTerrain::PAD_1X) * uint32_t(place.Rows + 2 * HdTerrain::PAD_1X);
	place.NoRoom = !Sheet_Alloc(w, place.Rows, place.Entry.X, place.Entry.Y, place.Layer);
	if (place.NoRoom) {
		return;
	}
	_SheetPageFilled[place.Layer] += place.Area;
	place.Entry.Width = w;
	place.Entry.Height = place.Rows;
	place.Loaded = _SheetDensity.Now();
	for (int density = place.Loaded; density > 0; density /= 2) {
		size_t const at = _SheetUploadBytes.size();
		_SheetUploadBytes.resize(at + HdTerrain::Picture_Bytes(w, place.Rows, density), uint8_t(0));
		Plants_Draw_Pictures(density, w, rows, _SheetUploadBytes.data() + at);
		_SheetUploads.push_back({ place.Layer, density, place.Entry.X, place.Entry.Y, w, place.Rows, at });
	}
}


/// What a cell of the map has for the low plants.
static GroundPlants::Spot Plants_Spot(int x, int y)
{
	GroundPlants::Spot spot;
	Cell const at(x, y);
	if (!Map.Is_Valid(at) || !Map.In_Radar(at)) {
		return spot;
	}
	CellClass const & cell = Map[at];
	auto const in_tiles = [&cell](IsometricTileType first, int count) { return first != ISOTILE_INVALID && cell.ITType >= first && int(cell.ITType) < int(first) + count; };
	LandType const land = cell.Land_Type();
	spot.Level = cell.Height;
	spot.IsTree = cell.Cell_Terrain() != nullptr;
	spot.IsOpen = cell.Ramp == RAMP_NONE && land != LAND_ROCK && land != LAND_WATER && land != LAND_ROAD && !Surf_On_Land(at);
	if (!spot.IsOpen) {
		return spot;
	}
	bool piece = false;
	if (in_tiles(IsometricTileTypeClass::SwampPatchSet, IsometricTileTypeClass::SwampPatchCount)) {
		spot.Ground = GroundPlants::SWAMP;
	} else if (in_tiles(IsometricTileTypeClass::DryRiverSet, WATER_COUNT)) {
		spot.Ground = GroundPlants::DRY;
	} else if (Is_Beach_Piece(cell)) {
		spot.Ground = GroundPlants::SAND;
	} else if (!cell.Is_Tile_Closed_To_Building() && !HalfCliff::Is_Farm_Ground(IsometricTileTypeClass::Further_Set(cell.ITType))
		&& !HalfCliff::Is_Logging_Ground(IsometricTileTypeClass::Further_Set(cell.ITType))
		&& !HalfCliff::Is_Walk_Path(IsometricTileTypeClass::Further_Set(cell.ITType))
		&& !HalfCliff::Is_Airport_Ground(IsometricTileTypeClass::Further_Set(cell.ITType))
		&& !HalfCliff::Is_Quarantine_Pad(IsometricTileTypeClass::Further_Set(cell.ITType))) {		// Creeks, farms, logged ground, walk paths, airports, and quarantine pads stay clear of generic low plants.
		switch (Lat_Cell_Group(x, y, _TibSnow, piece)) {
			case LatBlend::CLEAR: spot.Ground = GroundPlants::CLEAR; break;
			case LatBlend::SAND: spot.Ground = GroundPlants::SAND; break;
			case LatBlend::ROUGH: spot.Ground = GroundPlants::ROUGH; break;
			case LatBlend::GREEN: spot.Ground = GroundPlants::GREEN; break;
			case LatBlend::MOLD: spot.Ground = GroundPlants::MOLD; break;
			default: break;
		}
	}
	return spot;
}


/// The stage a cell's plants show now, or that they do not.
static int Plants_State(int x, int y)
{
	CellClass const & cell = Map[Cell(x, y)];
	size_t const i = size_t(x) + size_t(y) * size_t(FIELD_N);
	if (cell.Overlay != OVERLAY_NONE || cell.Smudge != SMUDGE_NONE || cell.Cell_Building() != nullptr || cell.Ramp != RAMP_NONE || cell.Land_Type() == LAND_ROAD || int(cell.Height) != int(_PlantsLevel[i])) {
		return GroundPlants::CLOSED;
	}
	return GroundPlants::Stage_At(float(_PlantsTiberium[i]) * (1.0f / float(PLANT_CELL_STEPS)), GroundVar::Hash(uint32_t(x), uint32_t(y), _GvarSeed + 71u));
}


/// Measures how far Tiberium is from each cell when the map's Tiberium has changed: whole neighbours count 5, slanting ones 7.
static void Plants_Measure_Tiberium(void)
{
	uint32_t sig = 2166136261u;
	for (uint32_t const row : _TibRowSig) {
		sig = (sig ^ row) * 16777619u;
	}
	if (sig == _PlantsTiberiumSig) {
		return;
	}
	_PlantsTiberiumSig = sig;
	int const x0 = _PlantsBox[0];
	int const y0 = _PlantsBox[1];
	int const x1 = _PlantsBox[2];
	int const y1 = _PlantsBox[3];
	auto const far_at = [](int x, int y) -> uint8_t & { return _PlantsTiberium[size_t(x) + size_t(y) * size_t(FIELD_N)]; };
	auto const take = [&](uint8_t & here, int x, int y, int step) {
		if (x >= x0 && x < x1 && y >= y0 && y < y1) {
			here = uint8_t(std::min(int(here), int(far_at(x, y)) + step));
		}
	};
	for (int y = y0; y < y1; ++y) {
		for (int x = x0; x < x1; ++x) {
			uint8_t & here = far_at(x, y);
			here = ((_TibBits[size_t(x) + size_t(y) * size_t(FIELD_N)] & 1u) != 0) ? uint8_t(0) : uint8_t(255);
			take(here, x - 1, y, PLANT_CELL_STEPS);
			take(here, x, y - 1, PLANT_CELL_STEPS);
			take(here, x - 1, y - 1, 7);
			take(here, x + 1, y - 1, 7);
		}
	}
	for (int y = y1 - 1; y >= y0; --y) {
		for (int x = x1 - 1; x >= x0; --x) {
			uint8_t & here = far_at(x, y);
			take(here, x + 1, y, PLANT_CELL_STEPS);
			take(here, x, y + 1, PLANT_CELL_STEPS);
			take(here, x + 1, y + 1, 7);
			take(here, x - 1, y + 1, 7);
		}
	}
}


/// Lets the low plants of a row follow the game. A cell under fog keeps what was last seen there.
static void Plants_Scan_Row(int y, bool first)
{
	bool const fog = !first && Scen != nullptr && Scen->Special.IsFogOfWar && !Session.ObiWan && !Debug_Map;
	for (int x = _PlantsBox[0]; x < _PlantsBox[2]; ++x) {
		if (_Plants.Has_Plants(x, y) && !(fog && !Map[Cell(x, y)].IsFogMapped)) {
			_Plants.Set_State(x, y, Plants_State(x, y));
		}
	}
}


/// Strews the low plants when the map is new, else lets them follow the game, and uploads the lists that changed.
static void Plants_Update(void)
{
	if (_Plants.Dimension() != FIELD_N || _PlantsRead != _TibReads) {
		_PlantsRead = _TibReads;
		Plants_Read_Shapes();
		_PlantsLevel.assign(size_t(FIELD_N) * size_t(FIELD_N), uint8_t(0));
		_PlantsTiberium.assign(size_t(FIELD_N) * size_t(FIELD_N), uint8_t(255));
		_PlantsBox[0] = _PlantsBox[1] = FIELD_N;
		_PlantsBox[2] = _PlantsBox[3] = 0;
		int cells = 0;
		_Plants.Strew(FIELD_N, _GvarSeed, [&cells](int x, int y) {
			GroundPlants::Spot const spot = Plants_Spot(x, y);
			if (spot.Ground != 0) {
				++cells;
				_PlantsLevel[size_t(x) + size_t(y) * size_t(FIELD_N)] = uint8_t(spot.Level);
				_PlantsBox[0] = std::min(_PlantsBox[0], x);
				_PlantsBox[1] = std::min(_PlantsBox[1], y);
				_PlantsBox[2] = std::max(_PlantsBox[2], x + 1);
				_PlantsBox[3] = std::max(_PlantsBox[3], y + 1);
			}
			return spot;
		});
		_PlantsTiberiumSig = 0;
		Plants_Measure_Tiberium();
		for (int y = _PlantsBox[1]; y < _PlantsBox[3]; ++y) {
			Plants_Scan_Row(y, true);
		}
		_PlantsScan = _PlantsBox[1];
		DebugString("[PLANTS] %d low plants on %d cells of open ground, %d pictures of %d x %d\n",
			_Plants.Count(), cells, Plants_Picture_Count(), _PlantsField[0], _PlantsField[1]);
	} else {
		if (_PrepareSerial - _PlantsLooked >= 60u) {
			_PlantsLooked = _PrepareSerial;
			Plants_Measure_Tiberium();
		}
		for (int k = std::min(PLANT_ROWS_PER_FRAME, _PlantsBox[3] - _PlantsBox[1]); k > 0; --k) {
			_PlantsScan = (_PlantsScan + 1 < _PlantsBox[3]) ? _PlantsScan + 1 : _PlantsBox[1];
			Plants_Scan_Row(_PlantsScan, false);
		}
	}
	for (GroundPlants::Field::Box const & box : _Plants.Update(size_t(PLANT_CELLS_PER_FRAME))) {
		size_t const row = size_t(box.W) * size_t(GroundPlants::ENTRIES) * sizeof(uint16_t);
		bgfx::Memory const * const mem = bgfx::alloc(uint32_t(row * size_t(box.H)));
		for (int y = 0; y < box.H; ++y) {
			std::memcpy(mem->data + size_t(y) * row, _Plants.List(box.X, box.Y + y), row);
		}
		bgfx::updateTexture2D(_SheetNoiseTex, 0, 0, uint16_t(box.X * 2), uint16_t(FIELD_N + box.Y), uint16_t(box.W * 2), uint16_t(box.H), mem);
	}
}


/// Makes this frame's u_plants: the plants brought up to date and their pictures placed at the density now set. All zeros when there are none.
static void Plants_Prepare(void)
{
	typedef GroundPlants::Look L;
	std::fill(std::begin(_PlantsNow), std::end(_PlantsNow), 0.0f);
	if (!_PlantsOn) {
		return;
	}
	Plants_Update();
	uint64_t const key = ~uint64_t(0);		// No tile has it (Sheet_Tile).
	auto it = _SheetPlaces.find(key);
	if (it == _SheetPlaces.end()) {
		SheetPlace place;
		Plants_Fill_Place(place);
		it = _SheetPlaces.emplace(key, place).first;
	}
	SheetPlace & place = it->second;
	Sheet_Note_Seen(place);
	if (place.Entry.Width == 0) {
		return;
	}
	float const now[] = {
		float(place.Entry.X), float(place.Entry.Y), float(_PlantsField[0]), float(_PlantsField[1]),
		float(_PlantsField[2]), float(_PlantsField[3]), float(_PlantsField[4]), 1.0f,
		float(place.Entry.Height / 2), L::SWAY, 1.0f / L::SWAY_HEIGHT, L::SMALLER
	};
	std::copy(std::begin(now), std::end(now), _PlantsNow);
}


/// Does the water of this creek cell run the other way than the motion map of its tile says?
static bool Motion_Runs_Against(Cell const & cell)
{
	return CreekWay::Against(cell);
}

/// Where the light of a diamond ends (GrowthLight::Edge), because another block or a picture without a light map lies there.
static int Light_Ends(SheetPick const & pick, CellClass const & here, IsoTileSet const * set)
{
	SheetArt const & art = _SheetArts[size_t(pick.Art)];
	int const width = std::max(set->Map_Width(), 1);
	int const column = pick.Slot % width;
	int const row = pick.Slot / width;
	return GrowthLight::Ends([&](int dx, int dy) {
		int const x = column + dx;
		int const y = row + dy;
		if (x < 0 || x >= width || y < 0 || y >= set->Map_Height()) {
			return false;
		}
		auto const it = art.Items.find(Sheet_Item_Key(pick.Picture, y * width + x, 0));
		Cell const beside(here.CellID.X + dx, here.CellID.Y + dy);
		return it != art.Items.end() && _SheetLightOf[size_t(it->second)] >= 0 && Map.In_Radar(beside)
			&& Map[beside].ITType == here.ITType && int(Map[beside].SubTile) == y * width + x;
	});
}

/// The motion in the picture of a cell (GpuField::Code_Cell), 0 where it rests.
static int Picture_Motion(SheetPlace const * place, Cell const & cell)
{
	if (place == nullptr || place->Motion == MotionMap::KIND_NONE || !(MotionMap::Is_Water(place->Motion) ? _MotionWater : _MotionLife)) {
		return 0;
	}
	if (_HdTheater == THEATER_TOKYO && place->Motion == MotionMap::KIND_SEA_FOAM
		&& (place->Raised || (Map.Is_Valid(cell) && Is_Sheltered_Dock_Tile(Map[cell])))) {
		return 0;
	}
	return MotionMap::Instance_Code(place->Motion, place->Motion == MotionMap::KIND_CREEK && Motion_Runs_Against(cell));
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
	MAIN_THREAD_ASSERT("GpuTerrain::Ensure_Tile_In_Atlas");

	int const w = is_extra ? record->ExtraWidth : TILE_W;
	int const h = is_extra ? record->ExtraHeight : TILE_H;
	if (w <= 0 || h <= 0) {
		return false;
	}

	Unpack_Tile_Image(is_extra, record, w, h, set_height, flat_extra, _UploadScratch);
	if (!is_extra) {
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
	if (Hd_Try_Alloc_And_Upload(is_extra, record, w, h, out_x, out_y)) {
		// Only the HD colour lookup converts the cached RG8 origin back to a page origin.
		out_y = HdTerrain::Tile_Atlas_Y(out_y);
	} else {
		if (!_TilePacker.Alloc(w, rows, out_x, out_y)) {
			_TileAtlasFull = true;
			_Stats.NoAtlas++;
			return false;
		}
		out_y += _TileAtlasTop;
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
		y += _TileAtlasTop;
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
	int const further = IsometricTileTypeClass::Further_Set(ittype->HeapID);
	if (HalfCliff::Is_Walk_Path(further)) {
		int const piece = int(ittype->HeapID) - HalfCliff::FURTHER_SETS[further].FirstTile;
		return piece >= 15 && piece < 19;
	}
	if (further == HalfCliff::FURTHER_SLOPE_FLANKS
		|| (further == HalfCliff::FURTHER_BREAKABLE_SLOPES
			&& HalfCliff::Is_Breakable_Fallen(further, int(ittype->HeapID) - HalfCliff::FURTHER_SETS[further].FirstTile))) {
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
		if (!_HdOn && _LatSlopeOn && subtile == 0 && cell.X >= 0 && cell.Y >= 0 && cell.X < FIELD_N && cell.Y < FIELD_N) {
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
		for (int m = 0; !_HdOn && m < _LatMixCount; ++m) {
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
	bool const fix = !_HdOn && _LatFixOn && ramp_set && LatGen::Ramp_Is_Corner(ramp);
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
	if (cc.Is_Tile_Cliff() || cc.Is_Half_Cliff_Rock()) {
		// Cliffs never stand in for CLEAR ground (avoids brown CLEAR edges bleeding along 8-bit cliffs).
		return LatBlend::NONE;
	}
	if (cc.ITType != ISOTILE_NONE && int(cc.ITType) >= 0 && int(cc.ITType) < IsometricTileTypes.Count()) {
		IsometricTileTypeClass const * const it = IsometricTileTypes[int(cc.ITType)];
		if (it != nullptr && ((IsometricTileTypeClass::MonorailSlopes != ISOTILE_INVALID && it->TileSetBaseID == int(IsometricTileTypeClass::MonorailSlopes))
			|| _strnicmp(it->Filename, "tslope", 6) == 0)) {
			return LatBlend::NONE;
		}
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
static void Lat_Fill_Plain(bool snow, bool clear_grass = false)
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
		if (_HdOn) {
			TileCacheEntry hd_entries[8];
			int hd_count = 0;
			for (int k = 0; k < count; ++k) {
				if (entries[k].Y < HdTerrain::STOCK_Y_OFFSET) {
					hd_entries[hd_count++] = entries[k];
				}
			}
			if (hd_count > 0) {
				for (int k = 0; k < hd_count; ++k) {
					entries[k] = hd_entries[k];
				}
				count = hd_count;
			}
		}
		for (int v = 0; v < 8; ++v) {
			_LatPlain[g * 16 + v * 2 + 0] = float(entries[v % count].X);
			_LatPlain[g * 16 + v * 2 + 1] = float(entries[v % count].Y);
		}
		int const cls = Ground_Class(first, 0, snow, int(first->HeapID), clear_grass);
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
static void Append_Terrain_Run(std::vector<TerrainRun> & runs, bool use_z, bool water, uint32_t start, uint32_t count, bool read_only, bool pinned_1x = false)
{
	if (!runs.empty() && runs.back().UseZ == use_z && runs.back().Water == water && runs.back().ReadOnlyDepth == read_only && runs.back().Pinned1x == pinned_1x) {
		runs.back().Count += count;
	} else {
		runs.push_back(TerrainRun{ use_z, water, read_only, pinned_1x, start, count });
	}
}

static void Emit_Terrain(TerrainInstance const & inst, bool use_z, bool water = false, TerrainBand * band = nullptr, bool read_only = false, bool pinned_1x = false)
{
	bool const separate = use_z && water && bgfx::isValid(_CurrentView.SnowTheatre ? _TerrainSnowLandProgram : _TerrainLandProgram);
	if (band != nullptr) {
		Append_Terrain_Run(band->Runs, use_z, separate, uint32_t(band->Instances.size()), 1, read_only, pinned_1x);
		band->Instances.push_back(inst);
	} else if (separate) {
		if (pinned_1x) {
			_TerrainWaterPinnedInstances.push_back(inst);
		} else {
			_TerrainWaterInstances.push_back(inst);
		}
	} else {
		Append_Terrain_Run(_TerrainRuns, use_z, false, uint32_t(_TerrainInstances.size()), 1, read_only, pinned_1x);
		_TerrainInstances.push_back(inst);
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

/// The flat tile a cell shows, in its variant; null when it has none, or its tile is a ramp or has raised art. out_tile and out_subtile: the tile it is of.
static IsoTileRecord const * Flat_Tile_Record(CellClass * cellptr, IsometricTileTypeClass const ** out_tile = nullptr, int * out_subtile = nullptr)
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
	if (out_tile != nullptr) {
		*out_tile = tileptr;
	}
	if (out_subtile != nullptr) {
		*out_subtile = subtile;
	}
	return record;
}


/// The record of the open water a cell of the sea shows, by the first of the theatre's water tiles: what is drawn below a deck. Null without one.
static IsoTileRecord const * Open_Water_Record(Cell const & cell, IsometricTileTypeClass const ** out_tile, int * out_subtile)
{
	int const type = int(IsometricTileTypeClass::WaterSet);
	if (type < 0 || type >= IsometricTileTypes.Count() || IsometricTileTypes[type] == nullptr) {
		return nullptr;
	}
	IsoTileSet const * const set = static_cast<IsoTileSet const *>(IsometricTileTypes[type]->Get_Image_Data());
	if (set == nullptr) {
		return nullptr;
	}
	int const width = std::max(set->Map_Width(), 1);
	int const height = std::max(set->Map_Height(), 1);
	int const subtile = (cell.X % width) + (cell.Y % height) * width;
	*out_tile = IsometricTileTypes[type];
	*out_subtile = subtile;
	return (subtile < set->Tile_Count()) ? set->Fetch_Record_Pointer(subtile) : nullptr;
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
	if (Cliff3D::Covers(own)) {
		return BACKFILL_NONE;		// The walls are models there, and closed.
	}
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
		double surface = GpuField::Cell_Code(sx, sy);
		if (_WaterOn && src->Land_Type() == LAND_WATER) {
			surface += 1.0f;
		} else if (_GroundOn) {
			int const gclass = Ground_Cell_Class(sx, sy, snow, _CurrentView.ClearGrass);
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
				0.0f, GpuField::Code_Shade(surface, float(GpuTerrain_Compute_Shade(_CellLightGpu ? Cell_Gpu_Lighting(*src) : src->TileBrightness))),
				TERRAIN_FLAG_LIFT * float(std::clamp(h, 0, 30)) + TERRAIN_FLAG_OWNER_INSIDE,
				GpuField::Code_Cell(surface)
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
	if (!_TerrainRuns.empty() && !_TerrainRuns.front().UseZ && !_TerrainRuns.front().Pinned1x) {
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
	if (!_TerrainWaterInstances.empty()) {
		uint32_t const start = uint32_t(_TerrainInstances.size());
		uint32_t const count = uint32_t(_TerrainWaterInstances.size());
		_TerrainInstances.insert(_TerrainInstances.end(), _TerrainWaterInstances.begin(), _TerrainWaterInstances.end());
		_TerrainWaterInstances.clear();
		TerrainRun run;
		run.UseZ = true;
		run.Water = true;
		run.Pinned1x = false;
		run.Start = start;
		run.Count = count;
		_TerrainRuns.push_back(run);
	}
	if (!_TerrainWaterPinnedInstances.empty()) {
		uint32_t const start = uint32_t(_TerrainInstances.size());
		uint32_t const count = uint32_t(_TerrainWaterPinnedInstances.size());
		_TerrainInstances.insert(_TerrainInstances.end(), _TerrainWaterPinnedInstances.begin(), _TerrainWaterPinnedInstances.end());
		_TerrainWaterPinnedInstances.clear();
		TerrainRun run;
		run.UseZ = true;
		run.Water = true;
		run.Pinned1x = true;
		run.Start = start;
		run.Count = count;
		_TerrainRuns.push_back(run);
	}
}

static void Clear_Frame_Lists(void)
{
	_BackfillInstances.clear();
	_TerrainInstances.clear();
	_TerrainWaterInstances.clear();
	_TerrainWaterPinnedInstances.clear();
	_TerrainRuns.clear();
	_SoftMeshVerts.clear();
	_SoftGrassInstances.clear();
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


bool GpuTerrain_Fall_Is_Dammed(int cell_x, int cell_y)
{
	for (DamFootCell const & foot : _DamFoot) {
		if (std::abs(foot.At.X - cell_x) <= 3 && std::abs(foot.At.Y - cell_y) <= 1) {
			return true;
		}
	}
	return false;
}


bool GpuTerrain_Cell_Is_Water(CellClass const & cell)
{
	return Water_Tile_Land(cell) == LAND_WATER;
}


bool GpuTerrain_Cell_Is_Sand(int cell_x, int cell_y)
{
	if (Scen == NULL || Scen->Theater == THEATER_SNOW) {
		return false;
	}
	int const gclass = Ground_Cell_Class(cell_x, cell_y, false);
	return gclass == GROUND_SAND || gclass == GROUND_LAT_SAND;
}


char const * GpuTerrain_Cell_Picture(int cell_x, int cell_y, int * slot, int * block_x, int * block_y)
{
	Cell const cell(cell_x, cell_y);
	if (!_SheetsOn || _InvalidateTheater || !Map.In_Radar(cell)) {
		return nullptr;
	}
	IsometricTileTypeClass * tile = nullptr;
	int subtile = 0;
	int icon = 0;
	Map[cell].Fetch_Icon(tile, subtile, &icon, true);
	if (tile == nullptr) {
		return nullptr;
	}
	IsometricTileTypeClass const * shown = tile;
	for (int i = icon % std::max(tile->NumTileTypesInSet, 1); i > 0 && shown->NextTileTypeInSet != nullptr; --i) {
		shown = shown->NextTileTypeInSet;
	}
	IsoTileSet const * const set = static_cast<IsoTileSet const *>(shown->Get_Image_Data());
	SheetPick const pick = Sheet_Pick_Of(shown, set, cell, subtile);
	if (pick.Picture < 0) {
		return nullptr;
	}
	std::unordered_map<uint32_t, int> const & items = _SheetArts[size_t(pick.Art)].Items;
	for (int part = 0; part < 3; ++part) {
		auto const item = items.find(Sheet_Item_Key(pick.Picture, pick.Slot, part));
		if (item != items.end()) {
			int const width = std::max(set->Map_Width(), 1);
			*slot = pick.Slot;
			*block_x = cell.X - pick.Slot % width;
			*block_y = cell.Y - pick.Slot / width;
			return _HdSourceItems[size_t(item->second)].Filename;
		}
	}
	return nullptr;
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

	_SoftMeshLayout.begin()
		.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord2, 4, bgfx::AttribType::Float)
		.end();

	static float const s_quad_vertices[8] = { 0.0f, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 1.0f };
	static uint16_t const s_quad_indices[6] = { 0, 1, 2, 0, 2, 3 };
	_QuadVb = bgfx::createVertexBuffer(bgfx::makeRef(s_quad_vertices, sizeof(s_quad_vertices)), _QuadLayout);
	_QuadIb = bgfx::createIndexBuffer(bgfx::makeRef(s_quad_indices, sizeof(s_quad_indices)));
	_TerrainInstBuffer = bgfx::createDynamicVertexBuffer(1, _TerrainInstLayout, BGFX_BUFFER_ALLOW_RESIZE);
	_LightInstBuffer = bgfx::createDynamicVertexBuffer(1, _LightInstLayout, BGFX_BUFFER_ALLOW_RESIZE);
	_SoftMeshVb = bgfx::createDynamicVertexBuffer(1, _SoftMeshLayout, BGFX_BUFFER_ALLOW_RESIZE);
	{
		bgfx::Memory const * ib_mem = bgfx::alloc(SOFT_MESH_BATCH_CELLS * SoftTerrain::INDICES_PER_CELL * sizeof(uint16_t));
		uint16_t * idx = reinterpret_cast<uint16_t *>(ib_mem->data);
		for (uint32_t c = 0; c < SOFT_MESH_BATCH_CELLS; ++c) {
			uint16_t const base_v = uint16_t(c * SoftTerrain::VERTS_PER_CELL);
			for (int j = 0; j < SoftTerrain::SUB; ++j) {
				for (int i = 0; i < SoftTerrain::SUB; ++i) {
					uint16_t const v00 = uint16_t(base_v + j * SoftTerrain::VERTS_PER_SIDE + i);
					uint16_t const v10 = uint16_t(v00 + 1);
					uint16_t const v01 = uint16_t(v00 + SoftTerrain::VERTS_PER_SIDE);
					uint16_t const v11 = uint16_t(v01 + 1);
					*idx++ = v00; *idx++ = v10; *idx++ = v11;
					*idx++ = v00; *idx++ = v11; *idx++ = v01;
				}
			}
		}
		_SoftMeshIb = bgfx::createIndexBuffer(ib_mem);
	}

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
#if OPENTS_GPU_TERRAIN_SHEETS_SHADER
	_TerrainSheetsProgram = Create_Terrain_Program_With_Fragment(
		fs_gputerrain_sheets_dxbc, sizeof(fs_gputerrain_sheets_dxbc), "fs_gputerrain_sheets_dxbc",
		fs_gputerrain_sheets_dxil, sizeof(fs_gputerrain_sheets_dxil), "fs_gputerrain_sheets_dxil",
		fs_gputerrain_sheets_spv, sizeof(fs_gputerrain_sheets_spv), "fs_gputerrain_sheets_spv");
	_TerrainSheetsLandProgram = Create_Terrain_Program_With_Fragment(
		fs_gputerrain_sheets_land_dxbc, sizeof(fs_gputerrain_sheets_land_dxbc), "fs_gputerrain_sheets_land_dxbc",
		fs_gputerrain_sheets_land_dxil, sizeof(fs_gputerrain_sheets_land_dxil), "fs_gputerrain_sheets_land_dxil",
		fs_gputerrain_sheets_land_spv, sizeof(fs_gputerrain_sheets_land_spv), "fs_gputerrain_sheets_land_spv");
#endif
#if OPENTS_GPU_TERRAIN_LAND_SHADER
	_TerrainMeshProgram = Create_Terrain_Mesh_Program(
		fs_gputerrain_land_dxbc, sizeof(fs_gputerrain_land_dxbc), "fs_gputerrain_land_dxbc",
		fs_gputerrain_land_dxil, sizeof(fs_gputerrain_land_dxil), "fs_gputerrain_land_dxil",
		fs_gputerrain_land_spv, sizeof(fs_gputerrain_land_spv), "fs_gputerrain_land_spv");
#elif defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
	_TerrainMeshProgram = Create_Terrain_Mesh_Program(
		fs_gputerrain_dxbc, sizeof(fs_gputerrain_dxbc), "fs_gputerrain_dxbc",
		fs_gputerrain_dxil, sizeof(fs_gputerrain_dxil), "fs_gputerrain_dxil",
		fs_gputerrain_spv, sizeof(fs_gputerrain_spv), "fs_gputerrain_spv");
#endif
#if OPENTS_GPU_TERRAIN_SNOW_LAND_SHADER
	_TerrainMeshSnowProgram = Create_Terrain_Mesh_Program(
		fs_gputerrain_snow_land_dxbc, sizeof(fs_gputerrain_snow_land_dxbc), "fs_gputerrain_snow_land_dxbc",
		fs_gputerrain_snow_land_dxil, sizeof(fs_gputerrain_snow_land_dxil), "fs_gputerrain_snow_land_dxil",
		fs_gputerrain_snow_land_spv, sizeof(fs_gputerrain_snow_land_spv), "fs_gputerrain_snow_land_spv");
#elif OPENTS_GPU_TERRAIN_SNOW_SHADER
	_TerrainMeshSnowProgram = Create_Terrain_Mesh_Program(
		fs_gputerrain_snow_dxbc, sizeof(fs_gputerrain_snow_dxbc), "fs_gputerrain_snow_dxbc",
		fs_gputerrain_snow_dxil, sizeof(fs_gputerrain_snow_dxil), "fs_gputerrain_snow_dxil",
		fs_gputerrain_snow_spv, sizeof(fs_gputerrain_snow_spv), "fs_gputerrain_snow_spv");
#endif
#if OPENTS_GPU_TERRAIN_SHEETS_SNOW_SHADER
	_TerrainSheetsSnowProgram = Create_Terrain_Program_With_Fragment(
		fs_gputerrain_sheets_snow_dxbc, sizeof(fs_gputerrain_sheets_snow_dxbc), "fs_gputerrain_sheets_snow_dxbc",
		fs_gputerrain_sheets_snow_dxil, sizeof(fs_gputerrain_sheets_snow_dxil), "fs_gputerrain_sheets_snow_dxil",
		fs_gputerrain_sheets_snow_spv, sizeof(fs_gputerrain_sheets_snow_spv), "fs_gputerrain_sheets_snow_spv");
	_TerrainSheetsSnowLandProgram = Create_Terrain_Program_With_Fragment(
		fs_gputerrain_sheets_snow_land_dxbc, sizeof(fs_gputerrain_sheets_snow_land_dxbc), "fs_gputerrain_sheets_snow_land_dxbc",
		fs_gputerrain_sheets_snow_land_dxil, sizeof(fs_gputerrain_sheets_snow_land_dxil), "fs_gputerrain_sheets_snow_land_dxil",
		fs_gputerrain_sheets_snow_land_spv, sizeof(fs_gputerrain_sheets_snow_land_spv), "fs_gputerrain_sheets_snow_land_spv");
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
	_WaterDispSampler = bgfx::createUniform("s_waterDisp", bgfx::UniformType::Sampler);
	_WaterDispParams = bgfx::createUniform("u_waterDisp", bgfx::UniformType::Vec4);
	_StillParams = bgfx::createUniform("u_still", bgfx::UniformType::Vec4, 2);
	_SheetReliefParams = bgfx::createUniform("u_sheetRelief", bgfx::UniformType::Vec4, HdTerrain::ROLE_COUNT);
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
	_SoftTerrainParams = bgfx::createUniform("u_softTerrain", bgfx::UniformType::Vec4);
	_LatFieldSampler = bgfx::createUniform("s_latField", bgfx::UniformType::Sampler);
	_LatParams = bgfx::createUniform("u_latBlend", bgfx::UniformType::Vec4, 6);
	_LatFringeParams = bgfx::createUniform("u_latFringe", bgfx::UniformType::Vec4, 10);
	_HdTileAtlasSampler = bgfx::createUniform("s_hdTileAtlas", bgfx::UniformType::Sampler);
	_HdParams = bgfx::createUniform("u_hdParams", bgfx::UniformType::Vec4);
	_HdBaseTintParams = bgfx::createUniform("u_hdBaseTint", bgfx::UniformType::Vec4);
	_SheetNoiseSampler = bgfx::createUniform("s_sheetNoise", bgfx::UniformType::Sampler);
	_SheetColourSampler = bgfx::createUniform("s_sheetColour", bgfx::UniformType::Sampler);
	_SheetHeightSampler = bgfx::createUniform("s_sheetHeight", bgfx::UniformType::Sampler);
	_SheetParams = bgfx::createUniform("u_sheets", bgfx::UniformType::Vec4, SHEET_PARAMS);
	_PlantsParams = bgfx::createUniform("u_plants", bgfx::UniformType::Vec4, 3);
	_MotionParams = bgfx::createUniform("u_motion", bgfx::UniformType::Vec4, MotionMap::PARAM_ROWS);
	_GrowthLightParams = bgfx::createUniform("u_growth", bgfx::UniformType::Vec4, GrowthLight::PARAM_ROWS);
	_SurfParams = bgfx::createUniform("u_surf", bgfx::UniformType::Vec4, WaterSurf::PARAM_ROWS);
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
		_WfDispSampler = bgfx::createUniform("s_wfDisp", bgfx::UniformType::Sampler);
		_WfMirrorDepth = bgfx::createUniform("s_wfMirrorDepth", bgfx::UniformType::Sampler);
		_WfDispParams = bgfx::createUniform("u_wfDisp", bgfx::UniformType::Vec4);
		char const * const params[9] = { "u_wfView", "u_wfProj", "u_wfTime", "u_wfPuddle", "u_wfPuddle2", "u_wfRing", "u_wfMist", "u_wfMist2", "u_wfOcc" };
		for (int i = 0; i < 9; ++i) {
			_WfParams[i] = bgfx::createUniform(params[i], bgfx::UniformType::Vec4);
		}
	}

	Make_Tile_Atlas(TILE_ATLAS_H);

	_LightAtlas = bgfx::createTexture2D(
		uint16_t(LIGHT_ATLAS_W), uint16_t(LIGHT_ATLAS_H), false, 1, bgfx::TextureFormat::R8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);

	_BandRemapTex = bgfx::createTexture2D(
		256, 256, false, 1, bgfx::TextureFormat::R8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);

	_PaletteLutTex = Create_Palette_Lut_Texture(0, LUT_FIRST_BANDS);
	_PaletteLutBands[0] = bgfx::isValid(_PaletteLutTex) ? LUT_FIRST_BANDS : 0;
	Update_Ground_Tables_MemStats();

	{
		static uint8_t const zero_dummy[2 * 2 * 2 * 4] = {};
		_HdTileDummy = bgfx::createTexture2D(
			2, 2, false, 2, bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
			bgfx::copy(zero_dummy, sizeof(zero_dummy)));
	}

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
		_ColourMode = _TrueColourSupported ? 1 : 0;		// The first picture of a match asks before it is prepared, and models are drawn in true colour only.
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
	release_program(_TerrainSheetsProgram);
	release_program(_TerrainSheetsLandProgram);
	release_program(_TerrainMeshProgram);
	release_program(_TerrainMeshSnowProgram);
	release_program(_TerrainSheetsSnowProgram);
	release_program(_TerrainSheetsSnowLandProgram);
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
	if (bgfx::isValid(_SoftMeshVb)) {
		bgfx::destroy(_SoftMeshVb);
		_SoftMeshVb = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_SoftMeshIb)) {
		bgfx::destroy(_SoftMeshIb);
		_SoftMeshIb = BGFX_INVALID_HANDLE;
	}

	release_texture(_TileAtlas);
	release_texture(_LightAtlas);
	release_texture(_BandRemapTex);
	release_texture(_PaletteLutTex);
	_PaletteLutBands[0] = 0;
	Release_True_Colour_Resources();
	Update_Ground_Tables_MemStats();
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
	release_uniform(_WaterDispSampler);
	release_uniform(_WaterDispParams);
	release_uniform(_StillParams);
	release_uniform(_SheetReliefParams);
	release_uniform(_WfDispSampler);
	release_uniform(_WfMirrorDepth);
	release_uniform(_WfDispParams);
	WaterDisp::Shutdown();
	release_uniform(_WaterFlowParams);
	release_uniform(_SeaParams);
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
	Hd_Reset_Theater();
	_HdGivenBack = 0;		// The numbers of the next device never held it.
	release_texture(_HdTileDummy);
	release_uniform(_HdTileAtlasSampler);
	release_uniform(_HdParams);
	release_uniform(_HdBaseTintParams);
	release_texture(_SheetNoiseTex);
	_Growth = GroundGrowth();
	release_uniform(_SheetNoiseSampler);
	release_uniform(_SheetColourSampler);
	release_uniform(_SheetHeightSampler);
	release_uniform(_SheetParams);
	release_uniform(_PlantsParams);
	release_uniform(_MotionParams);
	release_uniform(_GrowthLightParams);
	release_uniform(_SurfParams);
	release_texture(_LatNoiseTex);
	release_uniform(_LatNoiseSampler);
	release_texture(_LatWideTex);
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
	release_uniform(_SoftTerrainParams);
	release_texture(_SunFineTex);		// The CPU maps stay: they follow the light pass's ground heights, which outlive this.
	_SunFineTexSide = 0;
	_SunFineTexSoft = false;
	_SunOccReady = false;
	_SoftGradSide = 0;
	_SoftGradUploadAll = true;
	_SoftGradNeedsInit = true;
	_SoftGradBandRow = 0;
	_SoftGradBandEnd = 0;
	std::vector<uint32_t>().swap(_SoftGradTexels);
	std::vector<SoftRect>().swap(_SoftGradRects);
	std::vector<SoftMeshVertex>().swap(_SoftMeshVerts);
	std::vector<TerrainInstance>().swap(_SoftGrassInstances);
	std::vector<uint64_t>().swap(_SoftCellSig);
	std::vector<int>().swap(_SoftSlumpIndex);
	std::vector<Cell>().swap(_SoftPrevSlumps);
	std::vector<SoftTerrain::SlumpEntry>().swap(_SoftSlumpScratch);
	std::vector<uint8_t>().swap(_SoftArtScratch);
	_SoftMapDirtyAll = true;
	std::vector<SoftRect>().swap(_SoftDirtyRects);
	std::vector<SoftRect>().swap(_SoftSigRects);
	_SoftScanRow = 0;
	_SoftTerrainOn = false;
	release_texture(_CellLightTex);
	release_texture(_CellHeightTex);
	_CellLight.clear();
	_CellHeight.clear();
	_CellLightOn = false;
	release_uniform(_MatGroundParams);
	release_uniform(_RampParams);
	release_texture(_AoFieldTex);
	_Ao = AoField::Field();
	_AoReady = false;
	release_texture(_ContactTex);
	release_texture(_GroundRefTex);
	_GroundRefDirty = true;
	extern void GpuTerrain_Fps_Reset_Internal(void);
	GpuTerrain_Fps_Reset_Internal();
	_Contact = ContactField::Field();
	_ContactPend[0] = 0;
	_ContactPend[2] = 0;
	_ContactReady = false;
	_WallModels.clear();
	_WallModelDirty[0] = INT_MAX;
	_WallModelDirty[1] = INT_MAX;
	_WallModelDirty[2] = INT_MIN;
	_WallModelDirty[3] = INT_MIN;
	_TibBits.clear();
	_TibMapped.clear();
	_TibRevealDue.clear();
	_TibField.clear();
	_VarField.clear();
	_VarRowSig.clear();
	_TibRowSig.clear();
	_TibFull = true;
	_TibDirty = true;
	_TibUpload = false;
	_IceFreezeStart.clear();
	_IceFadeUploadRows.clear();
	for (int * const rows : { _TibRows, _TibNearRows, _TibUploadRows, _IceDirtyRows, _DeformDirtyRows, _DeformOccRows, _PoolDirtyRows }) {
		rows[0] = INT_MAX;
		rows[1] = INT_MIN;
	}
	_BridgeEditDirty = false;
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
	_TerrainWaterPinnedInstances.clear();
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
	GpuField_Shutdown();
	_Available = false;
}


void GpuTerrain_Drop_Fields(void)
{
	bgfx::TextureHandle * const textures[] = { &_WaterFieldTex, &_TibFieldTex, &_LatFieldTex, &_LatWideTex, &_AoFieldTex, &_ContactTex, &_GroundRefTex, &_CellLightTex, &_CellHeightTex,
		&_SheetNoiseTex };
	for (bgfx::TextureHandle * handle : textures) {
		if (bgfx::isValid(*handle)) {
			bgfx::destroy(*handle);
		}
		*handle = BGFX_INVALID_HANDLE;
	}

	_WallModelDirty[0] = INT_MAX;
	_WallModelDirty[1] = INT_MAX;
	_WallModelDirty[2] = INT_MIN;
	_WallModelDirty[3] = INT_MIN;
	std::vector<uint8_t> * const bytes[] = { &_WaterField, &_WaterShore, &_WaterRock, &_WaterFlow, &_MistPool, &_DepthFine, &_DepthWater, &_PoolValue, &_PoolKind, &_PoolRowDirty,
		&_WallModels, &_TibMapped, &_TibRevealDue, &_TibBits, &_TibField, &_VarField, &_LatIsSlope, &_LatSlopeNear, &_LatSlopeAnswers, &_CellHeight,
		&_SurfField, &_SurfKind, &_SurfWide, &_SurfBeach, &_SheetNoise, &_GrowthDue, &_PlantsLevel, &_PlantsTiberium, &_FarmStage };
	for (std::vector<uint8_t> * field : bytes) {
		std::vector<uint8_t>().swap(*field);
	}
	std::vector<uint16_t> * const words[] = { &_LatField, &_LatSlopeRowSum, &_LatFixSlots, &_CellLight, &_LatSeen, &_SunRelief };
	for (std::vector<uint16_t> * field : words) {
		std::vector<uint16_t>().swap(*field);
	}
	std::vector<int8_t>().swap(_PoolHeight);
	std::vector<int8_t>().swap(_SurfHeight);
	_SurfStale = true;
	_SurfUpload = _SurfOn = false;
	_SurfDirtyRow0 = _SurfDirtyRow1 = -1;
	_SurfUploadRow0 = 0;
	_SurfUploadRow1 = -1;
	_FarmDirtyRows[0] = _FarmActiveDirty[0] = INT_MAX;
	_FarmDirtyRows[1] = _FarmActiveDirty[1] = INT_MIN;
	_FarmSweepLeft = 0u;
	++_SunHeightRev;
	++_GroundChangeRev;
	_Growth = GroundGrowth();
	_Plants = GroundPlants::Field();
	_PlantsTiberiumSig = 0;
	_LatCover.Reset(0);
	_Ao = AoField::Field();
	_Contact = ContactField::Field();
	_MistOpen.clear();
	_IceFreezeStart.clear();
	_IceFadeUploadRows.clear();
	_WindWaveOffset = 0.0f;
	_WindWaveClock = -1.0f;

	WD_FN = FIELD_N * WaterDepthField::SUB;
	_WaterRockAny = false;
	_ActiveSmudgeCells = 0;
	_WaterFieldBuild = true;
	_WaterFieldScan = _TibScan = _LatScan = _PoolScan = 0;
	_DepthUploadRow0 = 0;
	_DepthUploadRow1 = -1;
	_DepthFineReady = false;
	_PoolStep = 0;
	_PoolStale = true;
	_TibFull = _TibDirty = true;
	_TibUpload = false;
	_VarSeedKnown = false;
	for (int * const rows : { _VarRows, _VarUploadRows, _TibRows, _TibNearRows, _TibUploadRows, _IceDirtyRows, _DeformDirtyRows, _DeformOccRows, _PoolDirtyRows, _LatScanRows, _LatCoverRows }) {
		rows[0] = INT_MAX;
		rows[1] = INT_MIN;
	}
	_IceWaterDirty = false;
	_BridgeEditDirty = false;
	_LatUploadAll = true;
	_LatBox[0] = _LatBox[1] = INT_MAX;
	_LatBox[2] = _LatBox[3] = INT_MIN;
	_AoReady = false;
	_ContactPend[0] = _ContactPend[2] = 0;
	_ContactReady = false;
	_GroundRefDirty = true;
	_CellLightOn = false;
	_SunGroundStale = true;
	_SoftState.Resize(0, 0);
	_SoftMapW = _SoftMapH = 0;
	std::vector<uint32_t>().swap(_SoftGradTexels);
	_SoftGradSide = 0;
	_SoftGradUploadAll = true;
	_SoftGradNeedsInit = true;
	_SoftGradBandRow = 0;
	_SoftGradBandEnd = 0;
	std::vector<SoftRect>().swap(_SoftGradRects);
	std::vector<SoftMeshVertex>().swap(_SoftMeshVerts);
	std::vector<TerrainInstance>().swap(_SoftGrassInstances);
	std::vector<uint64_t>().swap(_SoftCellSig);
	std::vector<int>().swap(_SoftSlumpIndex);
	std::vector<Cell>().swap(_SoftPrevSlumps);
	std::vector<SoftTerrain::SlumpEntry>().swap(_SoftSlumpScratch);
	std::vector<uint8_t>().swap(_SoftArtScratch);
	_SoftMapDirtyAll = true;
	std::vector<SoftRect>().swap(_SoftDirtyRects);
	std::vector<SoftRect>().swap(_SoftSigRects);
	_SoftScanRow = 0;
	_SoftTerrainOn = false;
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
	++_SunHeightRev;
	++_GroundChangeRev;
	_InvalidateTheater = true;
	_DamFootReset = true;
	_SoftMapDirtyAll = true;
	_SoftGradUploadAll = true;
	_SoftGradBandRow = 0;
	_SoftGradBandEnd = 0;
	_SoftPrevSlumps.clear();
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
	bool const have_spares = std::any_of(std::begin(_SpareWorlds), std::end(_SpareWorlds),
		[](WorldTargetBucket const & spare) { return bgfx::isValid(spare.World); });
	if (have_spares || bgfx::isValid(_FbWorld) || bgfx::isValid(_FbLight) || bgfx::isValid(_RtLight) || bgfx::isValid(_RtWorldColor)) {
		Destroy_Render_Targets();
	}
	if (bgfx::isValid(_PaletteLutTcTex) || bgfx::isValid(_BandSmoothTex)) {
		// Only the world view draws true colour: its 128 MB drawer table (GPU memory) goes with it.
		Release_True_Colour_Resources();
	}
	if (_TerrainInstances.capacity() != 0 || _TerrainWaterInstances.capacity() != 0 || _TerrainWaterPinnedInstances.capacity() != 0 || _LightInstances.capacity() != 0 || _TerrainRuns.capacity() != 0 || _UploadScratch.capacity() != 0) {
		std::vector<TerrainInstance>().swap(_TerrainInstances);
		std::vector<TerrainInstance>().swap(_TerrainWaterInstances);
		std::vector<TerrainInstance>().swap(_TerrainWaterPinnedInstances);
		std::vector<TerrainRun>().swap(_TerrainRuns);
		std::vector<LightInstance>().swap(_LightInstances);
		std::vector<uint8_t>().swap(_UploadScratch);
	}
}


/// <summary>
/// Is the GPU world view running? It is the only world renderer, so this is false only when the terrain or
/// sprite pass failed to start, which Video_Init reports as fatal.
/// </summary>
// Reuse the red channel of the terrain field for decorative growth. It falls off with distance to Tiberium.
int GpuTerrain_Cliff_Stage(int x, int y)
{
	if (x < 0 || y < 0 || x >= FIELD_N || y >= FIELD_N || _TibField.empty()) {
		return(0);
	}
	int const strength = _TibField[4 * (size_t(y) * FIELD_N + x)];
	return(strength >= 170 ? 2 : strength >= 85 ? 1 : 0);
}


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
		*width = (_LogicalRtWidth > 0) ? _LogicalRtWidth : _RtWidth;
	}
	if (height != nullptr) {
		*height = (_LogicalRtHeight > 0) ? _LogicalRtHeight : _RtHeight;
	}
	return(true);
}


bool GpuTerrain_World_Depth_Sampleable(void)
{
	return _RtWorldDepthSampleable && bgfx::isValid(_RtWorldDepth) && bgfx::isValid(_FbWorld);
}


// The reveal reads world depth while testing the nearest vehicle face against private depth.
bgfx::FrameBufferHandle GpuTerrain_Create_Reveal_Target(bgfx::TextureHandle colour, int w, int h)
{
	bool const d32 = (bgfx::getCaps()->formats[bgfx::TextureFormat::D32F] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) != 0;
	bgfx::TextureHandle const depth = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1,
		d32 ? bgfx::TextureFormat::D32F : bgfx::TextureFormat::D24S8, BGFX_TEXTURE_RT_WRITE_ONLY);
	if (!bgfx::isValid(depth)) {
		return BGFX_INVALID_HANDLE;
	}
	bgfx::TextureHandle const attachments[] = { colour, depth };
	bgfx::FrameBufferHandle const target = bgfx::createFrameBuffer(2, attachments, false);
	bgfx::destroy(depth);	// The framebuffer retains its own attachment references.
	return target;
}


uint16_t GpuTerrain_Reveal_Target(void)
{
	if (_WorldSupersample <= 1 || !GpuTerrain_World_Depth_Sampleable()) {
		return bgfx::kInvalidHandle;
	}
	if (!bgfx::isValid(_FbReveal)) {
		_FbReveal = GpuTerrain_Create_Reveal_Target(_RtWorldColor, _RtWidth, _RtHeight);
	}
	return _FbReveal.idx;
}


// Attach the existing colour without depth, so a fragment can read the
// opaque scene's depth. No extra texture, clear or copy.
bool GpuTerrain_Bind_Effects(uint16_t view)
{
	if (!bgfx::isValid(_FbEffects)) {
		_FbEffects = bgfx::createFrameBuffer(1, &_RtWorldColor, false);
		if (!bgfx::isValid(_FbEffects)) {
			return false;
		}
	}
	bgfx::setViewClear(view, BGFX_CLEAR_NONE);
	float proj[16];
	Build_Ortho_Projection(proj, _CurrentView.TactW, _CurrentView.TactH);
	bgfx::setViewFrameBuffer(view, _FbEffects);
	bgfx::setViewRect(view, 0, 0, uint16_t(_RtWidth), uint16_t(_RtHeight));
	bgfx::setViewTransform(view, nullptr, proj);
	bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
	return true;
}


uint16_t GpuTerrain_World_Depth_Index(void)
{
	return _RtWorldDepth.idx;
}


int GpuTerrain_Get_World_Supersample(void)
{
	if (!_WorldReady || !GpuTerrain_World_View_Active() || !bgfx::isValid(_RtWorldColor)) {
		return(1);
	}
	return(std::max(_WorldSupersample, 1));
}


bool GpuTerrain_Get_World_Depth(uint16_t * idx)
{
	if (!GpuTerrain_World_Depth_Sampleable() || !GpuTerrain_Get_World_Texture(nullptr, nullptr, nullptr)) {
		return(false);
	}
	if (idx != nullptr) {
		*idx = _RtWorldDepth.idx;
	}
	return(true);
}


bool GpuTerrain_Read_Light_Of_Things(int theater, MotionMap::Pack & pack)
{
	pack.Clear();
	if (theater < int(THEATER_FIRST) || theater >= int(THEATER_COUNT)) {
		return false;
	}
	std::string const shared_dir = "HD\\Terrain";
	std::string const dir = shared_dir + "\\" + Theaters[theater].Suffix;
	int packs = 0;
	for (std::string const & scan_dir : { shared_dir, dir }) {
		for (std::string const & path : Hd_Pack_Paths(scan_dir, "glow_things")) {
			HdPackFile file;
			if (!file.Open(path)) {
				continue;
			}
			std::vector<uint8_t> bytes(size_t(std::min<uint64_t>(file.Size(), MotionMap::BYTES_MAX + 1u)));
			if (!file.Read(0, bytes.data(), bytes.size()) || !pack.Append(std::move(bytes), std::max(MotionMap::THING_LIGHT_MAX_1X, HdTerrain::THING_MAX_1X))) {
				DebugString("[HDTERRAIN] %s is damaged, too large or not of version %u and is not used\n", path.c_str(), unsigned(HdTerrain::HDP_VERSION_PACKED));
				continue;
			}
			++packs;
		}
	}
	if (pack.Count() == 0) {
		return false;
	}
	DebugString("[HDTERRAIN] %s\\glow_things*.hdp (%d packs): %d maps of things that shine at night\n", dir.c_str(), packs, pack.Count());
	return true;
}


bool GpuTerrain_Has_Growth_Light(void)
{
	return _SheetsOn && _SheetLight.Count() > 0;
}


bool GpuTerrain_Tile_Shines(int type)
{
	if (!_SheetsOn || _InvalidateTheater || type < 0 || type >= IsometricTileTypes.Count()) {
		return false;
	}
	int const art = Sheet_Art_Of(IsometricTileTypes[type]);
	return art >= 0 && _SheetArts[size_t(art)].Shines;
}


int GpuTerrain_Inflate(char * to, int size, char const * from, int from_size)
{
	return stbi_zlib_decode_buffer(to, size, from, from_size);
}


float GpuTerrain_Growth_Light(void)
{
	if ((Viewdiag_Effects_Off() & VIEWDIAG_OFF_GROWTH_LIGHT) != 0) {
		return 0.0f;
	}
	return GrowthLight::Share(float(IonStormClass::Render_Night_Level()) / 1024.0f, IonStormClass::Render_Ion_Storm() * IonStormClass::Render_Storm_Darkness());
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
		p[8], p[9], (_WaterOn && bgfx::isValid(_WaterFieldTex)) ? 1.0f : 0.0f, GpuWaterLook::SEA_HEIGHT,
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
	// What stands on a wharf stands dry over the water below it.
	Cell const at(lepton_x / CELL_LEPTON_W, lepton_y / CELL_LEPTON_H);
	if (Map.Is_Valid(at) && Is_Over_Water(Map[at])) {
		return 0.0f;
	}
	return WaterDepthField::Sample(_DepthFine.data(), FIELD_N, cx, cy);
}


float GpuTerrain_Water_Share_At(int lepton_x, int lepton_y)
{
	Cell const at(lepton_x / CELL_LEPTON_W, lepton_y / CELL_LEPTON_H);
	if (!_WaterOn || _DepthWater.size() != size_t(WD_FN) * size_t(WD_FN) || !Map.Is_Valid(at)) {
		return -1.0f;
	}
	// What lies on a wharf or on planks lies dry over the water below it.
	if (Map[at].Is_Overlay_Low_Bridge() || Is_Over_Water(Map[at])) {
		return 0.0f;
	}
	float const x = float(lepton_x) * float(WaterDepthField::SUB) / float(CELL_LEPTON_W) - 0.5f;
	float const y = float(lepton_y) * float(WaterDepthField::SUB) / float(CELL_LEPTON_H) - 0.5f;
	int const left = int(std::floor(x));
	int const top = int(std::floor(y));
	auto const wet = [](int tx, int ty) {
		return float(_DepthWater[size_t(std::clamp(tx, 0, WD_FN - 1)) + size_t(std::clamp(ty, 0, WD_FN - 1)) * size_t(WD_FN)]);
	};
	float const upper = std::lerp(wet(left, top), wet(left + 1, top), x - float(left));
	float const lower = std::lerp(wet(left, top + 1), wet(left + 1, top + 1), x - float(left));
	return std::lerp(upper, lower, y - float(top));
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


/// How much of a fall cell's mist shows: none while a dam holds the fall back, all of it a moment after the dam is gone.
static float Water_Mist_Open(FallMist::Source const & src, float seconds)
{
	int const x = int(src.X);
	int const y = int(src.Y);
	int const key = x + y * FIELD_N;
	if (GpuTerrain_Fall_Is_Dammed(x, y)) {
		_MistOpen[key] = 0.0f;
		return 0.0f;
	}
	auto const found = _MistOpen.find(key);
	if (found == _MistOpen.end()) {
		return 1.0f;
	}
	found->second = std::min(found->second + seconds / 1.5f, 1.0f);
	return found->second;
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
	float const passed = float(std::clamp(seconds - _MistOpenClock, 0.0, 0.25));
	_MistOpenClock = seconds;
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
		float const open = Water_Mist_Open(src, passed);
		if (open <= 0.0f) {
			continue;
		}
		for (int k = 0; k < FallMist::PUFFS; ++k) {
			FallMist::Puff f = FallMist::Puff_At(src, k, seconds, wind_x, wind_y, gust);
			if (f.Alpha <= 0.004f) {
				continue;
			}
			// Thick over the pool, thin over the rock and the banks beside it.
			f.Alpha *= open * FallMist::Over_Pool(f.X, f.Y, pool);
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
			q.Spray = _MistSources[i].Steam ? 0.0f : 1.0f;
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
		float Cr = 1.0f;	// Colour red and green: kind 2 takes the puff's radii (px) there, and in blue 1 for spray, 0 for the steam of liquid Tiberium.
		float Cg = 1.0f;
		float Cb = 1.0f;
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
			quads.push_back({ m.X - ex, m.Y - ey, m.X + ex, m.Y + ey, 2.0f, -ux, -uy, ux, uy, m.Seed, m.Row, m.Lift, m.Alpha, m.Rx, m.Ry, m.Spray });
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
	float const chop = 1.0f + GpuWaterLook::WIND_CHOP * Water_Wind(v);
	// Without the G-buffer the terrain cannot be told from a sprite, so nothing is mirrored from the picture (tolerance below zero).
	uint16_t geom_idx = bgfx::kInvalidHandle;
	bool const geom = GpuTerrain_Get_World_Geom(&geom_idx);
	uint16_t mirror_idx = bgfx::kInvalidHandle;
	uint16_t mirror_depth_idx = bgfx::kInvalidHandle;
	bool const mirror = _ReflectOn && GpuSprite_Get_Mirror_Texture(&mirror_idx, &mirror_depth_idx);
	bool const mirror_bridges = mirror && mirror_depth_idx != bgfx::kInvalidHandle;
	RainLook::ReflectProfile const rl = RainLook::Reflect_Look(v.UrbanRain);
	RainLook::WaterRingProfile const wr = RainLook::Water_Rings(v.UrbanRain);
	float const refl[6][4] = {
		{ _ReflectOn ? rl.WaterShare * look : 0.0f, GpuWaterLook::REFLECT_REACH, GpuWaterLook::REFLECT_WOBBLE, geom ? GpuWaterLook::REFLECT_TOLERANCE : -1.0f },
		{ (_ReflectOn && wet >= GpuWaterLook::PUDDLE_MIN_WET) ? GpuWaterLook::REFLECT_PUDDLE * wet * look : 0.0f,
			_ReflectOn ? rl.PaveShare * _PaveWet * look : 0.0f, (_ReflectOn && ice_field) ? GpuWaterLook::REFLECT_ICE * look : 0.0f,
			rl.ShortReach },
		{ GpuSurfaceLook::PAVE_PUDDLE_SCALE, rl.PaveFilm, GpuWaterLook::REFLECT_ICE_CRACKED, GpuWaterLook::REFLECT_ICE_BLUR },
		{ mirror_bridges ? 2.0f : (mirror ? 1.0f : 0.0f), ice_field ? 1.0f : 0.0f, float(GpuLightLook::VOX_MARK) / 255.0f, GpuWaterLook::REFLECT_SEA_DULL * std::clamp(_Sea.Level, 0.0f, 1.0f) },
		{ GpuWaterLook::REFLECT_CHURN_FROM, GpuWaterLook::REFLECT_CHURN_TO, GpuWaterLook::REFLECT_CHURN_BREAK, GpuWaterLook::REFLECT_CHURN_SCALE },
		{ GpuWaterLook::REFLECT_TOP_SOFT, top_fade.ShownTopPx, rl.PaveRipple, rl.NeonPunch }
	};
	float const wave[4][4] = {
		{ GpuWaterLook::WAVE_A_SCALE, GpuWaterLook::WAVE_A_STRETCH, GpuWaterLook::WAVE_A_SPEED, GpuWaterLook::WAVE_A_HEIGHT * chop },
		{ GpuWaterLook::WAVE_B_SCALE, GpuWaterLook::WAVE_B_ANGLE, GpuWaterLook::WAVE_B_SPEED, GpuWaterLook::WAVE_B_HEIGHT * chop },
		{ rain, GpuWaterLook::RAIN_ROUGH, wr.Slope, wr.Density },
		{ wr.Cell, wr.Radius, wr.Rate, _Sea.Offset + _WindWaveOffset }
	};
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint32_t const linear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::TextureHandle const depth_tex = { depth_idx };
	bgfx::TextureHandle const color_tex = { color_idx };
	bgfx::TextureHandle const field_tex = { field_idx };
	uint16_t disp_idx = bgfx::kInvalidHandle;
	float disp_params[4];
	bool const disp = WaterDisp::Get(&disp_idx, disp_params);
	if (disp) {
		disp_params[2] *= (0.38f / 0.75f);
		disp_params[3] *= (0.42f / 0.85f);
	}
	bgfx::TextureHandle const disp_tex = { disp_idx };
	bgfx::TextureHandle const occ_tex = { occ ? occ_idx : field_idx };
	bgfx::TextureHandle const ground_tex = ice_field ? _TibFieldTex : field_tex;
	bgfx::TextureHandle const geom_tex = { geom ? geom_idx : color_idx };
	bgfx::TextureHandle const mirror_tex = { mirror ? mirror_idx : color_idx };
	bgfx::TextureHandle const mirror_depth_tex = { mirror_bridges ? mirror_depth_idx : depth_idx };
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
			vtx[i * 4 + 0] = { ox + q.X0, oy + q.Y0, q.U0, q.V0, q.Kind, q.K1, q.K2, q.K3, q.Cr, q.Cg, q.Cb, q.A };
			vtx[i * 4 + 1] = { ox + q.X1, oy + q.Y0, q.U1, q.V0, q.Kind, q.K1, q.K2, q.K3, q.Cr, q.Cg, q.Cb, q.A };
			vtx[i * 4 + 2] = { ox + q.X1, oy + q.Y1, q.U1, q.V1, q.Kind, q.K1, q.K2, q.K3, q.Cr, q.Cg, q.Cb, q.A };
			vtx[i * 4 + 3] = { ox + q.X0, oy + q.Y1, q.U0, q.V1, q.Kind, q.K1, q.K2, q.K3, q.Cr, q.Cg, q.Cb, q.A };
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
			if (!Scene_Scissor(pc.X0, pc.Y0, pc.X1, pc.Y1, sx, sy, sw, sh)) {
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
			bgfx::setTexture(8, _WfDispSampler, disp ? disp_tex : field_tex, disp ? BGFX_SAMPLER_NONE : linear);
			bgfx::setTexture(9, _WfMirrorDepth, mirror_depth_tex, point);
			bgfx::setUniform(_WfDispParams, disp_params);
			for (int k = 0; k < 6; ++k) {
				bgfx::setUniform(_WfRefl[k], refl[k]);
			}
			GpuField_Bind();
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
		: ((Viewdiag_Reflect_Debug() == 0 && !_HasBridgesInView && !mirror_bridges && !_HasWaterHolesInView && bgfx::isValid(_WaterFxBasicProgram))
			? _WaterFxBasicProgram : _WaterFxProgram);
	submit_batch(quads, wf_prog);
	submit_batch(rock_quads, _WaterFxRockProgram);
}


static bool Hd_Sculpted_Ramp(IsometricTileTypeClass const * ittype)
{
	if (!_HdOn || ittype == nullptr) {
		return false;
	}
	int const base = ittype->TileSetBaseID;
	auto in_set = [base](IsometricTileType t) { return t != ISOTILE_INVALID && base == int(t); };
	int const further = IsometricTileTypeClass::Further_Set(ittype->HeapID);
	return in_set(IsometricTileTypeClass::SlopeSetPieces) || in_set(IsometricTileTypeClass::SlopeSetPieces2)
		|| in_set(IsometricTileTypeClass::CliffRamps) || further == HalfCliff::FURTHER_SLOPE_FLANKS
		|| (further == HalfCliff::FURTHER_BREAKABLE_SLOPES
			&& HalfCliff::Is_Breakable_Fallen(further, int(ittype->HeapID) - HalfCliff::FURTHER_SETS[further].FirstTile));
}


// Keep the diamond and its raised picture together, two depth rows behind the feet on a sculpted lane.
static int Ramp_Depth_Setback(bool sculpted, CellClass const & cell)
{
	LandType const land = cell.Land_Type();
	return sculpted && cell.Ramp != RAMP_NONE && land != LAND_ROCK && land != LAND_WATER && land != LAND_WALL ? 2 : 0;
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
	*z = (base_depth + int(zdata[offset]) + Ramp_Depth_Setback(Hd_Sculpted_Ramp(ittype), *cellptr)) & 0xFFFF;
	return(true);
}


int GpuTerrain_Ground_Class_At(int cell_x, int cell_y)
{
	if (TacticalMap == nullptr) {
		return(GROUND_NONE);
	}
	return(Ground_Cell_Class(cell_x, cell_y, _CurrentView.SnowTheatre, _CurrentView.ClearGrass));
}


void GpuTerrain_Note_Ice_Change(int cell_x, int cell_y, bool water_changed)
{
	if (cell_x < 0 || cell_y < 0 || cell_x >= FIELD_N || cell_y >= FIELD_N) {
		return;
	}
	++_GroundChangeRev;
	int const y0 = std::max(0, cell_y - 1);
	int const y1 = std::min(FIELD_N - 1, cell_y + 1);
	_IceDirtyRows[0] = std::min(_IceDirtyRows[0], y0);
	_IceDirtyRows[1] = std::max(_IceDirtyRows[1], y1);
	if (water_changed) {
		_IceWaterDirty = true;
	}
}


static void Note_Ground_Rows(int lo, int hi)
{
	_DeformDirtyRows[0] = std::min(_DeformDirtyRows[0], lo);
	_DeformDirtyRows[1] = std::max(_DeformDirtyRows[1], hi);
	_DeformOccRows[0] = std::min(_DeformOccRows[0], lo);
	_DeformOccRows[1] = std::max(_DeformOccRows[1], hi);
	for (int y = lo; y <= hi && size_t(y) < _GrowthDue.size(); ++y) {
		_GrowthDue[size_t(y)] |= 1u;
	}
}


void GpuTerrain_Note_Ground_Change(int y0, int y1)
{
	if (ScenarioInit || y1 < y0) {
		return;
	}
	int const lo = std::max(0, y0 - 2);
	int const hi = std::min(FIELD_N - 1, y1 + 2);
	if (lo > hi) {
		return;
	}
	Note_Ground_Rows(lo, hi);
	++_GroundChangeRev;
	Soft_Push_Rect(_SoftSigRects, 0, lo, FIELD_N, hi + 1);
}


bool GpuTerrain_Pop_Occ_Dirty_Rows(int & y0, int & y1)
{
	if (_DeformOccRows[1] < _DeformOccRows[0]) {
		return false;
	}
	y0 = _DeformOccRows[0];
	y1 = _DeformOccRows[1];
	_DeformOccRows[0] = INT_MAX;
	_DeformOccRows[1] = INT_MIN;
	return true;
}


void GpuTerrain_Note_Terrain_Edit(int x0, int y0, int x1, int y1, bool water_changed, bool bridge_changed)
{
	if (x1 < x0 || y1 < y0) {
		return;
	}
	int const cx0 = std::clamp(x0, 0, FIELD_N - 1);
	int const cy0 = std::clamp(y0, 0, FIELD_N - 1);
	int const cx1 = std::clamp(x1, 0, FIELD_N - 1);
	int const cy1 = std::clamp(y1, 0, FIELD_N - 1);
	Soft_Mark_Dirty_Box(cx0 - 2, cy0 - 2, cx1 + 3, cy1 + 3);
	int const py0 = std::max(0, cy0 - 2);
	int const py1 = std::min(FIELD_N - 1, cy1 + 2);
	if (!ScenarioInit) {
		Note_Ground_Rows(py0, py1);
	}
	_PoolDirtyRows[0] = std::min(_PoolDirtyRows[0], py0);
	_PoolDirtyRows[1] = std::max(_PoolDirtyRows[1], py1);
	if (water_changed) {
		int const iy0 = std::max(0, cy0 - 1);
		int const iy1 = std::min(FIELD_N - 1, cy1 + 1);
		_IceDirtyRows[0] = std::min(_IceDirtyRows[0], iy0);
		_IceDirtyRows[1] = std::max(_IceDirtyRows[1], iy1);
		_IceWaterDirty = true;
	}
	if (bridge_changed) {
		_BridgeEditDirty = true;
	}
}


bool GpuTerrain_Pop_Bridge_Edit(void)
{
	if (!_BridgeEditDirty) {
		return false;
	}
	_BridgeEditDirty = false;
	return true;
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
static void Emit_Cliff_Ghosts(GpuTerrainView const & view, bool read_only_pass)
{
	static CliffFX::GhostPiece pieces[CliffMath::Look::MAX_GHOST_PIECES * 8];
	int const count = CliffFX::Ghost_Pieces(pieces, int(sizeof(pieces) / sizeof(pieces[0])));
	for (int i = 0; i < count; ++i) {
		CliffFX::GhostPiece const & gp = pieces[i];
		if (read_only_pass && gp.Soil) {
			continue;
		}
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
		// A slab tests against the new slope but must leave its depth for the units walking on it.
		bool const read_only = !gp.Soil && use_z;
		if (read_only != read_only_pass) {
			continue;
		}
		float const ramp_flags = TERRAIN_FLAG_RAMP * float(std::clamp(int(record->RampType), 0, 20));
		float const edge_flags = TERRAIN_FLAG_LIFT * float(std::clamp(gp.Height, 0, 30))
			+ (Map.In_Local_Radar(cell, true) ? TERRAIN_FLAG_OWNER_INSIDE : 0.0f);
		int const fx = std::clamp(int(cell.X), 0, FIELD_N - 1);
		int const fy = std::clamp(int(cell.Y), 0, FIELD_N - 1);
		double diamond_code = GpuField::Cell_Code(fx, fy);
		double extra_code = diamond_code;
		if (gp.Soil && _GroundOn) {
			int gclass = Ground_Class(tileptr, gp.SubTile, view.SnowTheatre, gp.ITType);
			if (gclass == GROUND_NONE) {
				gclass = Ground_Cell_Class(fx, fy, view.SnowTheatre);
			}
			if (gclass != GROUND_NONE) {
				int const clamped = std::clamp(gclass, 0, int(GROUND_CLASS_COUNT) - 1);
				diamond_code += GpuGroundLook::KIND_FIRST + double(clamped);
				if (GpuGroundLook::CLASSES[clamped].Plain > 0.0f) {
					extra_code += GpuGroundLook::KIND_FIRST;
				}
			} else {
				diamond_code += GpuGroundLook::KIND_FIRST;
				extra_code += GpuGroundLook::KIND_FIRST;
			}
		}
		int const motion_bits = gp.Soil ? (gp.CornerMask & 15) : 0;
		float const diamond_shade = GpuField::Code_Shade(diamond_code, shade);
		float const extra_shade = GpuField::Code_Shade(extra_code, shade);
		float const cell_word = GpuField::Code_Cell(diamond_code, motion_bits);
		float const extra_cell_word = GpuField::Code_Cell(extra_code, motion_bits);
		SheetPick const pick = _SheetsOn ? Sheet_Pick_Of(tileptr, set, cell, gp.SubTile) : SheetPick();
		SheetPlace const * const diamond_place = Sheet_Tile(false, pick, record, set->Pixel_Height(), false, nullptr);
		TileCacheEntry dentry = (diamond_place != nullptr) ? diamond_place->Entry : TileCacheEntry();
		bool const have_diamond = diamond_place != nullptr || Ensure_Tile_In_Atlas(false, record, dentry);
		bool const diamond_pinned = diamond_place != nullptr && diamond_place->Pinned1x;
		SheetPlace const * const extra_place = record->IsHasExtraData ? Sheet_Tile(true, pick, record, set->Pixel_Height(), Paved_Road_End_Tile(gp.ITType), nullptr) : nullptr;
		TileCacheEntry eentry = (extra_place != nullptr) ? extra_place->Entry : TileCacheEntry();
		bool const have_extra = extra_place != nullptr || (record->IsHasExtraData && Ensure_Tile_In_Atlas(true, record, eentry, nullptr, 0, set->Pixel_Height(), Paved_Road_End_Tile(gp.ITType)));
		float const soil_base_depth = std::max(0.0f, float(GpuTerrain_Compute_Base_Depth(drawpoint.Y, set->Pixel_Height(), gp.Height)) - 1.0f);
		for (int k = 0; k < CliffMath::Look::SLABS; ++k) {
			float const ghost = gp.Soil ? SoilMath::Soil_Ghost_Flag(k, gp.Q[k]) : CliffMath::Ghost_Flag(k, gp.Q[k]);
			float const slab_depth = gp.Soil
				? soil_base_depth
				: std::max(0.0f, float(GpuTerrain_Compute_Base_Depth(drawpoint.Y + gp.Dy[k], set->Pixel_Height(), gp.Height)) - CliffMath::Look::DEPTH_BIAS);
			if (have_diamond) {
				TerrainInstance inst = {
					float(drawpoint.X + gp.Dx[k]), float(drawpoint.Y + gp.Dy[k]), float(TILE_W), float(TILE_H),
					float(dentry.X), float(dentry.Y), lut_x, lut_y,
					slab_depth, diamond_shade, (use_z ? TERRAIN_FLAG_USE_Z : 0.0f) + ramp_flags + edge_flags + ghost, cell_word
				};
				Emit_Terrain(inst, use_z, false, nullptr, read_only, diamond_pinned);
			}
			if (have_extra) {
				int const ex = record->ExtraX - record->X + drawpoint.X + gp.Dx[k];
				int const ey = record->ExtraY - record->Y + drawpoint.Y + gp.Dy[k];
				TerrainInstance inst = {
					float(ex), float(ey), float(eentry.Width), float(eentry.Height),
					float(eentry.X), float(eentry.Y), lut_x, lut_y,
					slab_depth, extra_shade, (use_z ? TERRAIN_FLAG_USE_Z : 0.0f) + TERRAIN_FLAG_EXTRA + edge_flags + ((_SheetsOn || gp.Soil) ? ramp_flags : 0.0f) + ghost, extra_cell_word
				};
				Emit_Terrain(inst, use_z, false, nullptr, read_only);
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

uint16_t * GpuTerrain_Sun_Relief(void)
{
	return GpuField::Fitted(_SunRelief);
}


static SunShadow::Field Sun_Ground_Field(void)
{
	SunShadow::Field field;
	field.W = GPU_LIGHT_OCC_W;
	field.H = GPU_LIGHT_OCC_H;
	field.Cells = GpuTerrain_Sun_Relief();
	field.Marks = RockRise_Any() && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_MOUNTAIN_RISE) == 0;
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
	++_SunHeightRev;
	if (_SunGround.Rebuilds != rebuilds) {
		DebugString("[SUNSHADOW] maps built whole: side=%d cells (the map is %d wide), build %d, frame=%d\n", _SunGround.Side, _SunGround.MinSide, _SunGround.Rebuilds, int(Frame));
	}
}


void GpuTerrain_Sun_Ground_Changed(int x0, int y0, int x1, int y1)
{
	if (x0 >= x1 || y0 >= y1) {
		return;
	}
	Soft_Mark_Dirty_Box(x0 - 2, y0 - 2, x1 + 2, y1 + 2);
	if (!_SunShadowState.On && !_GeomRelief && !_SoftTerrainOn) {
		// Nothing reads the maps while the shadow and the cliff face normals are off: they catch up when next used.
		_SunGroundStale = true;
		return;
	}
	FrameProf::Scope prof_sun(FrameProf::S_Sun_Maps);
	Sun_Ground_Note(x0, y0, x1, y1);
}


void GpuTerrain_Sun_Deck(int x, int y, int top, bool thin)
{
	uint16_t const code = SunShadow::Fine_Code(static_cast<float>(std::max(top, 0)));
	_SunGround.Note_Deck(x, y, SunShadow::Pack_Deck_Code(code, thin));
	++_SunHeightRev;
}


void GpuTerrain_Sun_Decks_Reset(void)
{
	_SunGround.Reset_Decks();
	++_SunHeightRev;
}


bool GpuTerrain_Sun_Fine(SunShadow::Fine & fine)
{
	if (_SunGroundStale) {
		Sun_Ground_Note(0, 0, 0, 0);
	}
	fine = _SunGround.Fine_Map();
	fine.Own = GpuLight_Ground_Occluders();
	fine.OwnPitch = GPU_LIGHT_OCC_W;
	return fine.Side > 0;
}

bool GpuTerrain_Get_Sun_Occ(uint16_t & tex_idx, float (&sun_params)[16], float (&sun_page)[4])
{
	if (!_SunOccReady || !bgfx::isValid(_SunFineTex)) {
		return false;
	}
	tex_idx = _SunFineTex.idx;
	std::copy(_SunOccParams, _SunOccParams + 16, sun_params);
	std::copy(_SunOccPage, _SunOccPage + 4, sun_page);
	return true;
}

void GpuTerrain_Get_Ground_Tone(float (&tone)[4])
{
	bool const snow = (Scen != nullptr && Scen->Theater == THEATER_SNOW);
	int const env = IonStormClass::Render_Env();
	if (Scen != nullptr && Scen->Theater == THEATER_TEMPERATE) {
		if (env == Atmosphere::ENV_DESERT) {
			tone[0] = 0.62f;
			tone[1] = 0.48f;
			tone[2] = 0.29f;
			tone[3] = 1.0f;
			return;
		}
		if (env == Atmosphere::ENV_MUTATED) {
			tone[0] = 0.32f;
			tone[1] = 0.26f;
			tone[2] = 0.20f;
			tone[3] = 1.0f;
			return;
		}
	}
	float const * const clear = &_LatTone[LatBlend::CLEAR * 4];
	if (clear[0] + clear[1] + clear[2] > 0.03f) {
		tone[0] = clear[0];
		tone[1] = clear[1];
		tone[2] = clear[2];
		if (snow && env == Atmosphere::ENV_TAIGA) {
			// Taiga's clear snowfield is slightly softer/less cyan-blue than alpine Snow.
			tone[0] = std::min(1.0f, clear[0] * 0.94f);
			tone[1] = std::min(1.0f, clear[1] * 1.00f);
			tone[2] = std::min(1.0f, clear[2] * 0.90f);
		}
		tone[3] = snow ? 2.0f : 1.0f;
	} else if (snow) {
		tone[0] = (env == Atmosphere::ENV_TAIGA) ? 0.66f : 0.72f;
		tone[1] = (env == Atmosphere::ENV_TAIGA) ? 0.74f : 0.76f;
		tone[2] = (env == Atmosphere::ENV_TAIGA) ? 0.74f : 0.80f;
		tone[3] = 2.0f;
	} else {
		tone[0] = 0.48f;
		tone[1] = 0.39f;
		tone[2] = 0.24f;
		tone[3] = 1.0f;
	}
}


/*
 * s_sunOcc is one RG16 texture of three pages, side x FINE texels wide:
 *   - fine page (rows [0, n))
 *   - guard rows (rows [n, n + SUN_GUARD_ROWS))
 *   - deck page (rows [n + SUN_GUARD_ROWS, 2n + SUN_GUARD_ROWS))
 *   - soft-terrain gradient page (rows [2n + SUN_GUARD_ROWS, 3n + SUN_GUARD_ROWS)):
 *     RG16 holding smooth C1 (dH/dx, dH/dy) in levels/cell encoded via SoftTerrain::Encode_Grad.
 */
static int const SUN_GUARD_ROWS = 28 * SunShadow::FINE;

/*
 * Beyond this many cells the maps go up in bands of rows, a band a frame, and the first frames of the match have no ground
 * shadow yet: the 128 MB of a map past 512 cells, held twice until the card has them, were the peak of the game's memory.
 */
static constexpr int SUN_UPLOAD_CELLS = 512 * 512;
static int _SunBandRow = 0;		// The next row of cells of a whole upload in bands;
static int _SunBandEnd = 0;		// past its last one.

static int Sun_Tex_Rows(int side, bool with_soft)
{
	return (with_soft ? 3 : 2) * side * SunShadow::FINE + SUN_GUARD_ROWS;
}

static bool Soft_Building_Visible(BuildingClass const * b)
{
	if (b == nullptr || b->IsInLimbo || !b->IsActive || b->Class == nullptr || b->Class->IsInvisibleInGame) {
		return false;
	}
	if (MainWindow && !Debug_Map && const_cast<BuildingClass *>(b)->Visual_Character() == VISUAL_HIDDEN) {
		return false;
	}
	Coord const center = b->Center_Coord();
	if (Map.Is_Shrouded_Apparent(center) || Map.Is_Fogged_Apparent(center)) {
		return false;
	}
	return true;
}

static bool Soft_Is_Cell_Morphable(Cell const & c, CellClass const & cc)
{
	if (!Map.In_Radar(c) || !Map.Is_Valid(c)) {
		return false;
	}
	if (!_SoftEdge && !Map.In_Local_Radar(c, true)) {
		return false;
	}
	if (Soft_Building_Visible(cc.Cell_Building()) || cc.Overlay != OVERLAY_NONE
		|| cc.IsBridgeDeck || cc.IsUnderBridge || cc.WasUnderBridge || cc.Has_Tunnel()) {
		return false;
	}
	if (Dam_Foot_At(c) != nullptr || Water_Rock_Cell(c)) {
		return false;
	}
	LandType const land = cc.Land_Type();
	if (land == LAND_WATER || land == LAND_BEACH || land == LAND_ROCK || land == LAND_ICE
		|| land == LAND_ROAD || land == LAND_TUNNEL || land == LAND_RAILROAD || land == LAND_WALL) {
		return false;
	}
	if (cc.ITType != ISOTILE_NONE && int(cc.ITType) >= 0 && int(cc.ITType) < IsometricTileTypes.Count()) {
		IsometricTileTypeClass const * const it = IsometricTileTypes[int(cc.ITType)];
		if (it != nullptr) {
			if (Is_Paved_Set(it) || Is_Crystal_Cliff_Tile(it) || Is_Tunnel_Set(it) || Water_Is_Fall_Tile(cc)
				|| Is_Flat_Rock_Cliff(it, int(cc.ITType), int(cc.SubTile))
				|| _strnicmp(it->Filename, "wslope", 6) == 0 || _strnicmp(it->Filename, "mwslop", 6) == 0
				|| _strnicmp(it->Filename, "tslope", 6) == 0) {
				return false;
			}
			int const sb = it->TileSetBaseID;
			auto in_set = [sb](IsometricTileType t) { return t != ISOTILE_INVALID && sb == int(t); };
			int const further = IsometricTileTypeClass::Further_Set(it->HeapID);
			if (in_set(IsometricTileTypeClass::CliffSet)
				|| in_set(IsometricTileTypeClass::HalfCliffSet)
				|| in_set(IsometricTileTypeClass::HalfCliffRamps)
				|| in_set(IsometricTileTypeClass::WaterCliffs)
				|| in_set(IsometricTileTypeClass::WaterCaves)
				|| in_set(IsometricTileTypeClass::BridgeSet)
				|| in_set(IsometricTileTypeClass::TrainBridgeSet)
				|| in_set(IsometricTileTypeClass::NarrowBridgeSet)
				|| in_set(IsometricTileTypeClass::ShorePieces)
				|| in_set(IsometricTileTypeClass::WaterSet)
				|| in_set(IsometricTileTypeClass::SlopeSetPieces)
				|| in_set(IsometricTileTypeClass::SlopeSetPieces2)
				|| in_set(IsometricTileTypeClass::CliffRamps)
				|| in_set(IsometricTileTypeClass::DestroyableCliffs)
				|| further == HalfCliff::FURTHER_SLOPE_FLANKS
				|| further == HalfCliff::FURTHER_BREAKABLE_SLOPES
				|| in_set(IsometricTileTypeClass::Rocks)
				|| in_set(IsometricTileTypeClass::Ice1Set)
				|| in_set(IsometricTileTypeClass::Ice2Set)
				|| in_set(IsometricTileTypeClass::Ice3Set)
				|| in_set(IsometricTileTypeClass::IceShoreSet)
				|| in_set(IsometricTileTypeClass::MonorailSlopes)
				|| in_set(IsometricTileTypeClass::SwampTile)
				|| in_set(IsometricTileTypeClass::WaterToSwampLat)
				|| in_set(IsometricTileTypeClass::DirtRoadSlopes)
				|| in_set(IsometricTileTypeClass::DirtRoadJunction)
				|| in_set(IsometricTileTypeClass::DirtRoadCurve)
				|| in_set(IsometricTileTypeClass::DirtRoadStraight)) {
				return false;
			}
			// Preserve upright ExtraData art on flat cells, and pin tall ramp art that exceeds box_top packing.
			IsometricTileTypeClass * ittype = nullptr;
			int sub = 0;
			int icon = 0;
			cc.Fetch_Icon(ittype, sub, &icon, true);
			IsometricTileTypeClass const * const var = (ittype != nullptr) ? ittype->Next_Tile_From_Set(icon) : it;
			IsoTileSet const * const set = (var != nullptr) ? static_cast<IsoTileSet const *>(var->Get_Image_Data()) : nullptr;
			IsoTileRecord const * const rec = (set != nullptr && sub >= 0) ? set->Fetch_Record_Pointer(sub) : nullptr;
			if (rec != nullptr && rec->IsHasExtraData && rec->ExtraWidth > 0 && rec->ExtraHeight > 0) {
				if (cc.Ramp == 0) {
					return false;
				}
				int const box_top = -std::min(int(rec->ExtraY) - int(rec->Y), 0);
				if (box_top > 63 || (24 + box_top) > 128) {
					return false;
				}
			}
		}
	}
	return true;
}

static uint64_t Soft_Cell_Sig(CellClass const & cc, bool slump_active)
{
	uint64_t s = uint64_t(uint8_t(cc.Height));
	s |= uint64_t(uint8_t(cc.Ramp)) << 8;
	s |= uint64_t(uint16_t(cc.ITType)) << 16;
	s |= uint64_t(uint8_t(cc.SubTile)) << 32;
	s |= uint64_t(uint16_t(cc.Overlay)) << 40;
	uint64_t flags = (Soft_Building_Visible(cc.Cell_Building()) ? 1ull : 0ull)
		| (cc.IsBridgeDeck ? 2ull : 0ull)
		| (cc.IsUnderBridge ? 4ull : 0ull)
		| (cc.WasUnderBridge ? 8ull : 0ull)
		| (cc.Has_Tunnel() ? 16ull : 0ull)
		| (slump_active ? 32ull : 0ull)
		| (_SoftEdge ? 64ull : 0ull);
	s |= flags << 56;
	return s;
}

static void Soft_Mark_Grad_Box(int x0, int y0, int x1, int y1)
{
	Soft_Push_Rect(_SoftGradRects, x0, y0, x1, y1);
}

// Updates SoftTerrain::Field on the game thread using a one-time load build plus disjoint dirty rects
// and 8-row rolling signature scans in steady state.
static void Soft_Update_Visible(void)
{
	if (!_SoftTerrainOn) {
		return;
	}
	int const mw = std::min(FIELD_N, std::max(1, int(Map.MapRect.X) + int(Map.MapRect.Width)));
	int const mh = std::min(FIELD_N, std::max(1, int(Map.MapRect.Y) + int(Map.MapRect.Height)));
	size_t const total_cells = size_t(mw) * size_t(mh);
	if (_SoftMapW != mw || _SoftMapH != mh || _SoftState.W != mw || _SoftState.H != mh || _SoftCellSig.size() != total_cells) {
		_SoftState.Resize(mw, mh);
		_SoftCellSig.assign(total_cells, ~uint64_t(0));
		_SoftSlumpIndex.assign(total_cells, -1);
		_SoftPrevSlumps.clear();
		_SoftMapW = mw;
		_SoftMapH = mh;
		_SoftMapDirtyAll = true;
		_SoftGradUploadAll = true;
		_SoftGradNeedsInit = true;
		_SoftGradBandRow = 0;
		_SoftGradBandEnd = 0;
		_SoftScanRow = 0;
		_SoftDirtyRects.clear();
		_SoftSigRects.clear();
		_SoftGradRects.clear();
	}

	// Fetch active animated SoilFX slumps (read-only) and dirty both previous and current slump cells.
	_SoftSlumpScratch.resize(256);
	float now_s = 0.0f;
	int const slump_count = CliffFX::Active_Soil_Slumps(_SoftSlumpScratch.data(), int(_SoftSlumpScratch.size()), now_s);
	_SoftSlumpScratch.resize(size_t(std::max(0, slump_count)));
	for (Cell const & pc : _SoftPrevSlumps) {
		Soft_Mark_Dirty_Box(pc.X, pc.Y, pc.X + 1, pc.Y + 1);
	}
	_SoftPrevSlumps.clear();
	for (int i = 0; i < slump_count; ++i) {
		int const sx = _SoftSlumpScratch[size_t(i)].CellX;
		int const sy = _SoftSlumpScratch[size_t(i)].CellY;
		if (sx >= 0 && sy >= 0 && sx < mw && sy < mh) {
			_SoftSlumpIndex[size_t(sy) * size_t(mw) + size_t(sx)] = i;
			_SoftPrevSlumps.push_back(Cell(sx, sy));
			Soft_Mark_Dirty_Box(sx, sy, sx + 1, sy + 1);
		}
	}

	std::vector<SoftRect> changed_rects;
	auto update_cell = [&](int cx, int cy, bool force_eval) {
		size_t const idx = size_t(cy) * size_t(mw) + size_t(cx);
		int const si = _SoftSlumpIndex[idx];
		bool const slump_active = (si >= 0);
		Cell const c(cx, cy);
		if (!Map.In_Radar(c) || !Map.Is_Valid(c)) {
			if (_SoftCellSig[idx] != 0 || force_eval) {
				SoftTerrain::CellInput zero = {};
				SoftTerrain::CellInput & dst = _SoftState.Cell_At(cx, cy);
				if (dst.Morphable != zero.Morphable || dst.Ramp != zero.Ramp || dst.SlumpActive != zero.SlumpActive
					|| dst.Corner[0] != 0.0f || dst.Corner[1] != 0.0f || dst.Corner[2] != 0.0f || dst.Corner[3] != 0.0f) {
					dst = zero;
					Soft_Push_Rect(changed_rects, cx, cy, cx + 1, cy + 1);
				}
				_SoftCellSig[idx] = 0;
			}
			return;
		}
		CellClass const & cc = Map[c];
		uint64_t const sig = Soft_Cell_Sig(cc, slump_active);
		if (!force_eval && !slump_active && sig == _SoftCellSig[idx]) {
			return;
		}
		_SoftCellSig[idx] = sig;
		SoftTerrain::CellInput next = {};
		int const h = int(cc.Height);
		int const r = std::clamp(int(cc.Ramp), 0, RampCorners::COUNT - 1);
		next.Ramp = uint8_t(r);
		next.Morphable = Soft_Is_Cell_Morphable(c, cc) ? 1 : 0;
		if (slump_active && next.Morphable != 0) {
			SoftTerrain::SlumpEntry const & se = _SoftSlumpScratch[size_t(si)];
			if (!SoftTerrain::Slump_Expired(se, now_s, 0.0f)) {
				SoftTerrain::Evaluate_Slump(se, now_s, next.Corner);
				next.SlumpActive = 1;
			} else {
				for (int k = 0; k < 4; ++k) next.Corner[k] = float(h + RampCorners::Levels[r][k]);
			}
		} else {
			for (int k = 0; k < 4; ++k) next.Corner[k] = float(h + RampCorners::Levels[r][k]);
		}
		SoftTerrain::CellInput & dst = _SoftState.Cell_At(cx, cy);
		if (dst.Morphable != next.Morphable || dst.Ramp != next.Ramp || dst.SlumpActive != next.SlumpActive
			|| std::fabs(dst.Corner[0] - next.Corner[0]) > 1.0e-4f
			|| std::fabs(dst.Corner[1] - next.Corner[1]) > 1.0e-4f
			|| std::fabs(dst.Corner[2] - next.Corner[2]) > 1.0e-4f
			|| std::fabs(dst.Corner[3] - next.Corner[3]) > 1.0e-4f) {
			dst = next;
			Soft_Push_Rect(changed_rects, cx, cy, cx + 1, cy + 1);
		}
	};

	if (_SoftMapDirtyAll) {
		for (int cy = 0; cy < mh; ++cy) {
			for (int cx = 0; cx < mw; ++cx) {
				update_cell(cx, cy, true);
			}
		}
		_SoftMapDirtyAll = false;
		_SoftDirtyRects.clear();
		_SoftSigRects.clear();
		_SoftState.Update_Rect(0, 0, mw, mh);
		Soft_Mark_Grad_Box(0, 0, mw, mh);
	} else {
		for (SoftRect const & dr : _SoftDirtyRects) {
			int const dx0 = std::clamp(dr.X0, 0, mw);
			int const dy0 = std::clamp(dr.Y0, 0, mh);
			int const dx1 = std::clamp(dr.X1, dx0, mw);
			int const dy1 = std::clamp(dr.Y1, dy0, mh);
			for (int cy = dy0; cy < dy1; ++cy) {
				for (int cx = dx0; cx < dx1; ++cx) {
					update_cell(cx, cy, true);
				}
			}
		}
		_SoftDirtyRects.clear();
		for (SoftRect const & dr : _SoftSigRects) {
			int const dx0 = std::clamp(dr.X0, 0, mw);
			int const dy0 = std::clamp(dr.Y0, 0, mh);
			int const dx1 = std::clamp(dr.X1, dx0, mw);
			int const dy1 = std::clamp(dr.Y1, dy0, mh);
			for (int cy = dy0; cy < dy1; ++cy) {
				for (int cx = dx0; cx < dx1; ++cx) {
					update_cell(cx, cy, false);
				}
			}
		}
		_SoftSigRects.clear();
		int const rows_per_frame = std::min(8, mh);
		for (int r = 0; r < rows_per_frame; ++r) {
			int const cy = (_SoftScanRow + r) % mh;
			for (int cx = 0; cx < mw; ++cx) {
				update_cell(cx, cy, false);
			}
		}
		_SoftScanRow = (_SoftScanRow + rows_per_frame) % mh;
		for (SoftRect const & cr : changed_rects) {
			int const ux0 = std::max(0, cr.X0 - 4);
			int const uy0 = std::max(0, cr.Y0 - 4);
			int const ux1 = std::min(mw, cr.X1 + 4);
			int const uy1 = std::min(mh, cr.Y1 + 4);
			_SoftState.Update_Rect(ux0, uy0, ux1, uy1);
			Soft_Mark_Grad_Box(ux0, uy0, ux1, uy1);
		}
	}

	// Clear slump index entries we wrote so next frame is clean in O(slump_count).
	for (int i = 0; i < slump_count; ++i) {
		int const sx = _SoftSlumpScratch[size_t(i)].CellX;
		int const sy = _SoftSlumpScratch[size_t(i)].CellY;
		if (sx >= 0 && sy >= 0 && sx < mw && sy < mh) {
			_SoftSlumpIndex[size_t(sy) * size_t(mw) + size_t(sx)] = -1;
		}
	}
}

// Uploads smooth-gradient texels into Page 2 of _SunFineTex in bands for large maps; returns true when Page 2 is ready.
static bool Soft_Grad_Upload(void)
{
	if (!_SoftTerrainOn || !bgfx::isValid(_SunFineTex) || _SunFineTexSide <= 0 || !_SunFineTexSoft) {
		return false;
	}
	int const side = _SunFineTexSide;
	int const n = side * SunShadow::FINE;
	int const grad_row = 2 * n + SUN_GUARD_ROWS;
	if (_SoftGradSide != side || _SoftGradTexels.size() != size_t(n) * size_t(n)) {
		_SoftGradSide = side;
		_SoftGradTexels.assign(size_t(n) * size_t(n), 0x80008000u); // Neutral (0, 0) gradient.
		_SoftGradUploadAll = true;
		_SoftGradNeedsInit = true;
	}

	auto upload_rect = [&](int rx0, int ry0, int rx1, int ry1, bool force_write) {
		int const x0 = std::clamp(rx0, 0, std::min(side, _SoftState.W));
		int const y0 = std::clamp(ry0, 0, std::min(side, _SoftState.H));
		int const x1 = std::clamp(rx1, x0, std::min(side, _SoftState.W));
		int const y1 = std::clamp(ry1, y0, std::min(side, _SoftState.H));
		int dx0 = force_write ? std::clamp(rx0, 0, side) * SoftTerrain::SUB : n;
		int dy0 = force_write ? std::clamp(ry0, 0, side) * SoftTerrain::SUB : n;
		int dx1 = force_write ? std::clamp(rx1, 0, side) * SoftTerrain::SUB : 0;
		int dy1 = force_write ? std::clamp(ry1, 0, side) * SoftTerrain::SUB : 0;
		for (int cy = y0; cy < y1; ++cy) {
			for (int cx = x0; cx < x1; ++cx) {
				for (int sy = 0; sy < SoftTerrain::SUB; ++sy) {
					float const v = (float(sy) + 0.5f) / float(SoftTerrain::SUB);
					int const fy = cy * SoftTerrain::SUB + sy;
					for (int sx = 0; sx < SoftTerrain::SUB; ++sx) {
						float const u = (float(sx) + 0.5f) / float(SoftTerrain::SUB);
						int const fx = cx * SoftTerrain::SUB + sx;
						float h, hx, hy;
						_SoftState.Eval_Cell(cx, cy, u, v, h, hx, hy);
						uint32_t const packed = uint32_t(SoftTerrain::Encode_Grad(hx)) | (uint32_t(SoftTerrain::Encode_Grad(hy)) << 16);
						uint32_t & slot = _SoftGradTexels[size_t(fy) * size_t(n) + size_t(fx)];
						if (slot != packed) {
							slot = packed;
							if (!force_write) {
								dx0 = std::min(dx0, fx);
								dy0 = std::min(dy0, fy);
								dx1 = std::max(dx1, fx + 1);
								dy1 = std::max(dy1, fy + 1);
							}
						}
					}
				}
			}
		}
		if (dx0 < dx1 && dy0 < dy1) {
			int const uw = dx1 - dx0;
			int const uh = dy1 - dy0;
			bgfx::Memory const * mem = bgfx::alloc(uint32_t(uw) * uint32_t(uh) * 4u);
			uint32_t * dst = reinterpret_cast<uint32_t *>(mem->data);
			for (int y = 0; y < uh; ++y) {
				uint32_t const * src = _SoftGradTexels.data() + size_t(dy0 + y) * size_t(n) + size_t(dx0);
				std::copy(src, src + uw, dst + size_t(y) * size_t(uw));
			}
			bgfx::updateTexture2D(_SunFineTex, 0, 0, uint16_t(dx0), uint16_t(grad_row + dy0), uint16_t(uw), uint16_t(uh), mem);
		}
	};

	if (_SoftGradUploadAll) {
		_SoftGradUploadAll = false;
		if (size_t(side) * size_t(side) > size_t(SUN_UPLOAD_CELLS)) {
			_SoftGradBandRow = 0;
			_SoftGradBandEnd = side;
			_SoftGradRects.clear();
		} else {
			upload_rect(0, 0, side, side, _SoftGradNeedsInit);
			_SoftGradBandRow = 0;
			_SoftGradBandEnd = 0;
			_SoftGradNeedsInit = false;
			_SoftGradRects.clear();
			return true;
		}
	}
	if (_SoftGradBandRow < _SoftGradBandEnd) {
		int const band_rows = std::max(1, SUN_UPLOAD_CELLS / std::max(side, 1));
		int const y0 = _SoftGradBandRow;
		int const y1 = std::min(y0 + band_rows, _SoftGradBandEnd);
		upload_rect(0, y0, side, y1, _SoftGradNeedsInit);
		_SoftGradBandRow = y1;
		if (_SoftGradBandRow >= _SoftGradBandEnd) {
			_SoftGradNeedsInit = false;
			return true;
		}
		return false;
	}
	for (SoftRect const & r : _SoftGradRects) {
		upload_rect(r.X0, r.Y0, r.X1, r.Y1, false);
	}
	_SoftGradRects.clear();
	return !_SoftGradNeedsInit;
}

static bool Ensure_Soft_Slope_In_Atlas(IsoTileRecord const * record, TileCacheEntry & out_entry, int & out_box_top, TerrainBand * band)
{
	out_entry = TileCacheEntry{};
	out_box_top = 0;
	if (record == nullptr) {
		return false;
	}
	auto it = _TileCache[0].find(record);
	if (it == _TileCache[0].end()) {
		return false;
	}
	if (it->second.SoftTried != 0) {
		if (it->second.SoftRows <= 0) {
			return false;
		}
		out_entry = it->second;
		out_entry.X = it->second.SoftX;
		out_entry.Y = it->second.SoftY;
		out_entry.Width = TILE_W;
		out_entry.Height = it->second.SoftRows;
		out_box_top = it->second.SoftBoxTop;
		return true;
	}
	if (band != nullptr) {
		band->Bailed = true;
		return false;
	}
	uint8_t const * const base = reinterpret_cast<uint8_t const *>(record);
	uint8_t const * const diamond = reinterpret_cast<uint8_t const *>(record + 1);
	bool const has_extra = record->IsHasExtraData && record->ExtraOffset > 0 && record->ExtraWidth > 0 && record->ExtraHeight > 0;
	uint8_t const * const extra_px = has_extra ? (base + record->ExtraOffset) : nullptr;
	int const extra_w = has_extra ? int(record->ExtraWidth) : 0;
	int const extra_h = has_extra ? int(record->ExtraHeight) : 0;
	int const extra_ox = has_extra ? (int(record->ExtraX) - int(record->X)) : 0;
	int const extra_oy = has_extra ? (int(record->ExtraY) - int(record->Y)) : 0;

	int box_top = 0;
	int rows = 0;
	SoftTerrain::Build_Ramp_Art_Box(diamond, extra_px, extra_w, extra_h, extra_ox, extra_oy, box_top, rows, _SoftArtScratch);
	int ax = 0;
	int ay = 0;
	it->second.SoftTried = 1;
	if (box_top < 0 || box_top > 63 || rows <= 0 || rows > 128) {
		return false;
	}
	if (!_TilePacker.Alloc(TILE_W, rows, ax, ay)) {
		_TileAtlasFull = true;
		_Stats.NoAtlas++;
		return false;
	}
	ay += _TileAtlasTop;
	bgfx::updateTexture2D(_TileAtlas, 0, 0, uint16_t(ax), uint16_t(ay), uint16_t(TILE_W), uint16_t(rows),
		bgfx::copy(_SoftArtScratch.data(), uint32_t(_SoftArtScratch.size())));
	_Stats.AtlasUploads++;
	_Stats.AtlasBytes += uint32_t(_SoftArtScratch.size());
	it->second.SoftX = ax;
	it->second.SoftY = ay;
	it->second.SoftRows = rows;
	it->second.SoftBoxTop = box_top;
	out_entry = it->second;
	out_entry.X = ax;
	out_entry.Y = ay;
	out_entry.Width = TILE_W;
	out_entry.Height = rows;
	out_box_top = box_top;
	return true;
}

static void Emit_Soft_Mesh(
	Cell const & cell, Point2D const & pixel, TileCacheEntry const & entry,
	float lut_x, float lut_y, float shade, float kind, float flags, TerrainBand * band)
{
	float hgrid[SoftTerrain::VERTS_PER_CELL];
	_SoftState.Eval_Cell_Heights_5x5(cell.X, cell.Y, hgrid);
	std::vector<SoftMeshVertex> & out = (band != nullptr) ? band->MeshVerts : _SoftMeshVerts;
	size_t const old = out.size();
	out.resize(old + size_t(SoftTerrain::VERTS_PER_CELL));
	SoftMeshVertex * dst = out.data() + old;
	float const ax = float(entry.X);
	float const ay = float(entry.Y);
	float const cx = float(cell.X);
	float const cy = float(cell.Y);
	float const px = float(pixel.X);
	float const py = float(pixel.Y);
	float const lh = float(LEVEL_PIXEL_H_1);
	for (int sj = 0; sj < SoftTerrain::VERTS_PER_SIDE; ++sj) {
		float const v = float(sj) * 0.25f;
		for (int si = 0; si < SoftTerrain::VERTS_PER_SIDE; ++si) {
			float const u = float(si) * 0.25f;
			int const k = sj * SoftTerrain::VERTS_PER_SIDE + si;
			float const hv = hgrid[k];
			float const dy_base = (u + v) * 12.0f;
			SoftMeshVertex & mv = dst[k];
			mv.X = px + 24.0f + (u - v) * 24.0f;
			mv.Y = py + dy_base - hv * lh;
			mv.Depth = std::clamp(32767.0f - (py + dy_base), 0.0f, 65535.0f);
			mv.U = u;
			mv.V = v;
			mv.AtlasX = ax;
			mv.AtlasY = ay;
			mv.LutX = lut_x;
			mv.LutY = lut_y;
			mv.Shade = shade;
			mv.Kind = kind;
			mv.Flags = flags;
			mv.HVirtual = hv;
			mv.CellX = cx;
			mv.CellY = cy;
		}
	}
}


// Brings the maps up to the noted changes, a frame's share of them, and the texture up to the maps; false while there are none.
static bool Sun_Fine_Upload(bool need_soft)
{
	FrameProf::Scope prof_sun(FrameProf::S_Sun_Maps);
	if (_SunGroundStale) {
		Sun_Ground_Note(0, 0, 0, 0);
	}
	if (_SunGround.Behind()) {
		SunShadow::Field const field = Sun_Ground_Field();
		if (field.Cells != nullptr) {
			_SunGround.Work(field, SUN_GROUND_BUDGET);
			++_SunHeightRev;
		}
	}
	int const side = _SunGround.Side;
	if (side <= 0) {
		return false;
	}
	int const n = side * SunShadow::FINE;
	if (!bgfx::isValid(_SunFineTex) || _SunFineTexSide != side || _SunFineTexSoft != need_soft) {
		if (bgfx::isValid(_SunFineTex)) {
			bgfx::destroy(_SunFineTex);
			_SunFineTex = BGFX_INVALID_HANDLE;
		}
		_SunFineTex = bgfx::createTexture2D(uint16_t(n), uint16_t(Sun_Tex_Rows(side, need_soft)), false, 1, bgfx::TextureFormat::RG16, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_SunFineTexSide = side;
		_SunFineTexSoft = need_soft;
		_SunGround.Dirty.assign(1, SunShadow::Rect{ 0, 0, side, side });
		_SunBandRow = _SunBandEnd = 0;
		_SoftGradUploadAll = true;
		_SoftGradNeedsInit = true;
		_SoftGradBandRow = 0;
		_SoftGradBandEnd = 0;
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
	for (SunShadow::Rect & r : _SunGround.Dirty) {
		if ((r.X1 - r.X0) * (r.Y1 - r.Y0) > SUN_UPLOAD_CELLS) {
			r = SunShadow::Rect{ 0, 0, 0, 0 };
			_SunBandRow = 0;
			_SunBandEnd = side;
		}
	}
	if (_SunBandRow < _SunBandEnd) {
		int const next = std::min(_SunBandRow + SUN_UPLOAD_CELLS / side, side);
		_SunGround.Dirty.push_back(SunShadow::Rect{ 0, _SunBandRow, side, next });
		_SunBandRow = next;
	}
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
	return _SunBandRow >= _SunBandEnd;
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

uint32_t GpuTerrain_Sun_Height_Revision(void)
{
	return _SunHeightRev;
}

uint32_t GpuTerrain_Ground_Change_Revision(void)
{
	return _GroundChangeRev;
}

static void Apply_Pending_Theater_Reset(bool snow)
{
	if (_InvalidateTheater || !_WaterMasksRead || _WaterMasksSnow != snow) {
		// The snow water masks decide which tiles are water pieces and how their images lie in the atlas.
		Water_Masks_Read(snow);
		_TileKinds.clear();
		std::fill(std::begin(_LatCountsValid), std::end(_LatCountsValid), false);
		_InvalidateTheater = true;
	}
	if (_InvalidateTheater) {
		Hd_Reset_Theater();
		_TileAtlasSheetStockRows = TILE_ATLAS_SHEET_STOCK_ROWS;
		Reset_Tile_Atlas();
		Lat_Gen_Reset();
		Reset_Light_Atlas();
		Reset_Drawer_Slots();
		Shrink_Palette_Luts_To_First_Band();
		_BandRemapLevels = 0;
		_BandSmoothLevels = 0;
		_InvalidateTheater = false;
	}
}

void GpuTerrain_Start_Read_Ahead(void)
{
	MAIN_THREAD_ASSERT("GpuTerrain_Start_Read_Ahead");
	if (!_Available || !GpuTerrain_World_View_Active() || !Options.HdArtwork || Scen == nullptr || Scen->Theater == THEATER_NONE) {
		return;
	}
	GpuField_Follow_Map();
	bool const snow = Scen->Theater == THEATER_SNOW;
	Apply_Pending_Theater_Reset(snow);
	GpuTerrainView pre_view = {};
	pre_view.SnowTheatre = snow;
	if (TacticalMap != nullptr && TacticalRect.Width > 0 && TacticalRect.Height > 0
		&& (TacticalMap->TacPixelX != 0 || TacticalMap->TacPixelY != 0)) {
		pre_view.TacPixelX = TacticalMap->TacPixelX;
		pre_view.TacPixelY = TacticalMap->TacPixelY;
		pre_view.TactW = TacticalRect.Width;
		pre_view.TactH = TacticalRect.Height;
	}
	Hd_Scan_Theater(Scen->Theater, pre_view);
	if (Hd_Has_Tiles() != (_TileAtlasTop != 0)) {
		Reset_Tile_Atlas();
	}
}

void GpuTerrain_Prepare_Tactical(GpuTerrainView const & view)
{
	FrameProf::Scope prof_prep(FrameProf::S_Terrain_Prep);
	GpuField_Follow_Map();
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
	_LatOn = _GroundOn && (Options.BlendGround || _SheetsReady);		// Ground of sheets lies where the blend's field says.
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
	_MountainRise = RockRise_Any() && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_MOUNTAIN_RISE) == 0;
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
	if (world_view && !compare_frame) {
		Dam_Foot_Update();
	}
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
	Apply_Pending_Theater_Reset(view.SnowTheatre);
	Hd_Frame_Begin(view);
	bool const tile_atlas_was_full = _TileAtlasFull;
	if (_TileAtlasFull) {
		if (_SheetsReady && _TileAtlasSheetStockRows < TILE_ATLAS_H / 2) {
			_TileAtlasSheetStockRows = std::min(_TileAtlasSheetStockRows * 2, TILE_ATLAS_H / 2);
		}
		Reset_Tile_Atlas();
	}
	if (_LightAtlasFull) {
		Reset_Light_Atlas();
	}

	extern float Camera_Buffer_Zoom(void);
	_CurrentView = view;
	int world_ss = 1;
	int const max_tex = int(bgfx::getCaps()->limits.maxTextureSize);
	// A zoom that eases in still has the view it began with: at 4x that one's targets would take over 2 GB on a 4K screen. A settled zoom stays under twice the screen.
	int const most_w = std::min(max_tex, 2 * Tactical_Screen_Rect().Width + 2 * TILE_W);
	if (_HdOn && _ColourMode == 1 && !compare_frame && _CompareState == CompareState::Idle) {
		world_ss = AA3D::Resolve_World_Supersample(
			AA3D::Clamp_WorldSsaa(AA3DOptions.WorldSsaaMode),
			Camera_Buffer_Zoom(),
			view.TactW,
			view.TactH,
			max_tex,
			most_w);
		WorldDetail.Choose(world_ss, AA3D::Clamp_WorldSsaa(AA3DOptions.WorldSsaaMode) == AA3D::WorldSsaaMode::Auto);
		world_ss = WorldDetail.Density(world_ss);
	}
	FrameProf::Mark prof_targets;
	bool targets_ok = Ensure_Render_Targets(view.TactW * world_ss, view.TactH * world_ss);
	if (!targets_ok && world_ss > 1) {
		world_ss = 1;
		targets_ok = Ensure_Render_Targets(view.TactW, view.TactH);
	}
	prof_targets.Stop(FrameProf::S_Targets);
	// After the targets: where they are made anew these three are set back, and the present would not know this frame's world by its size.
	_WorldSupersample = world_ss;
	_LogicalRtWidth = view.TactW;
	_LogicalRtHeight = view.TactH;
	_GeomRelief = _GroundOn && bgfx::isValid(_FbWorldGeom);
	Clear_Frame_Lists();
	Cell_Light_Begin(view.FrameNumber);
	_LatDraw = _LatOn && _CellLightOn && bgfx::isValid(_CellLightTex) && bgfx::isValid(_CellHeightTex);
	bool const want_sheets = _HdOn && _SheetsReady;
	if (_LatOn && !want_sheets && !bgfx::isValid(_LatFieldTex)) {
		_LatFieldTex = bgfx::createTexture2D(uint16_t(FIELD_N), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::RGBA16,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_LatUploadAll = true;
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
	_LatDraw = _LatDraw && (want_sheets || bgfx::isValid(_LatFieldTex)) && bgfx::isValid(_LatWideTex) && bgfx::isValid(_LatNoiseTex);
	_SheetsOn = want_sheets && _LatDraw && Sheets_Ensure_Noise();
	if (want_sheets && !_SheetsOn && _LatOn) {
		if (!bgfx::isValid(_LatFieldTex)) {
			_LatFieldTex = bgfx::createTexture2D(uint16_t(FIELD_N), uint16_t(FIELD_N), false, 1, bgfx::TextureFormat::RGBA16,
				BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			_LatUploadAll = true;
		}
		_LatDraw = _LatDraw && bgfx::isValid(_LatFieldTex);
	}
	if (_SheetsOn && bgfx::isValid(_LatFieldTex)) {
		bgfx::destroy(_LatFieldTex);
		_LatFieldTex = BGFX_INVALID_HANDLE;
	}
	_HdOn = _HdOn && (_SheetsOn || !_SheetsReady);
	bool const moves = _SheetsOn && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_PICTURE_MOTION) == 0;
	_MotionWater = moves && _WaterOn;
	_MotionLife = moves && Options.GrassBlades;
	_SurfOn = _SheetsOn && _WaterOn && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_SURF) == 0;
	if (_SurfOn && _SurfStale) {
		FrameProf::Scope prof_field(FrameProf::S_Field_Update);
		Surf_Build_Field();
	}
	bool const beaches = _SheetsOn && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_BEACHES) == 0;
	if (beaches != _LatBeaches) {
		_LatBeaches = beaches;
		_TibFull = true;
	}
	_StillOn = _WaterOn && _SheetsOn && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_STILL_WATER) == 0;
	if (_SheetsOn) {
		Sheets_Choose_Density(HdTerrain::Sheet_Density(world_ss), view.TactW * view.TactH);
		FrameProf::Scope prof_field(FrameProf::S_Field_Update);
		Growth_Update();
		Farms_Update();
		_PlantsOn = Options.GrassBlades && !TheaterPlants.empty() && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_PLANTS) == 0;
		Plants_Prepare();
	}

	ShapeSet const * const shroud_shapes = view.FogOfWar ? Get_Fog_Shapes() : Get_Shroud_Shapes();
	ShapeSet const * const fog_shapes = Get_Fog_Shapes();

	Rect const area(view.TactX, view.TactY, view.TactW, view.TactH);
	Coord const lepton = Coord(TacticalMap->Pixel_To_Lepton(Point2D(view.TacPixelX, view.TacPixelY) + area.Top_Left() - TacticalRect.Top_Left()), 0);
	// The view may start left of or above cell 0 (a map smaller than the view), where Coord::As_Cell rounds towards 0.
	Cell const origin(MapBounds::Cell_Of(lepton.X, CELL_LEPTON_W), MapBounds::Cell_Of(lepton.Y, CELL_LEPTON_H));

	int const ycount = MapBounds::Walk_Rows(area.Height, TacticalMap->Cover_Rise());
	int const xcount = area.Width / ISO_TILE_PIXEL_W + 16;
	Cell const base(origin.X - 6, origin.Y - 6);

	if (_LatOn) {
		Lat_Fill_Plain(view.SnowTheatre, view.ClearGrass);
	}
	int const soft_override = Viewdiag_Soft_Terrain();
	bool const soft_want = (soft_override < 0) ? Options.SoftTerrain : (soft_override > 0);
	bgfx::ProgramHandle const soft_prog = view.SnowTheatre ? _TerrainMeshSnowProgram : _TerrainMeshProgram;
	_SoftTerrainOn = _GroundOn && !compare_frame && _ColourMode == 1 && soft_want
		&& bgfx::isValid(soft_prog) && bgfx::isValid(_SoftMeshVb) && bgfx::isValid(_SoftMeshIb);
	if (_SoftTerrainOn) {
		Soft_Update_Visible();
	} else if (!compare_frame && !_SoftGradTexels.empty()) {
		std::vector<uint32_t>().swap(_SoftGradTexels);
		_SoftGradSide = 0;
		_SoftGradUploadAll = true;
		_SoftGradNeedsInit = true;
		_SoftGradBandRow = 0;
		_SoftGradBandEnd = 0;
		std::vector<SoftRect>().swap(_SoftGradRects);
	}
	FrameProf::Mark prof_cells;
	TerrainWalk const walk = { &view, world_view, compare_frame, shroud_shapes, fog_shapes, base, xcount };
	Terrain_Walk(walk, ycount);
	prof_cells.Stop(FrameProf::S_Tp_Cells);
	Terrain_Prepare_Finish(view, world_view, compare_frame, targets_ok, tile_atlas_was_full);
	if (_SheetsOn) {
		Sheets_Count_Pages();
	}
}


namespace {
std::vector<GpuFpsTerrainVert> _FpsVerts;
std::vector<uint32_t> _FpsIndices;
GpuFpsTerrainData _FpsData;
bool _FpsPrepared = false;
}

void GpuTerrain_Fps_Reset_Internal(void)
{
	_FpsVerts.clear();
	_FpsIndices.clear();
	_FpsData = GpuFpsTerrainData();
	_FpsPrepared = false;
}


static void Fps_Cell_Corner_Levels(int cx, int cy, float out_h[4])
{
	Cell const c(cx, cy);
	if (!Map.In_Radar(c)) {
		out_h[0] = out_h[1] = out_h[2] = out_h[3] = 0.0f;
		return;
	}
	CellClass const & cc = Map[c];
	if (GpuTerrain_Cell_Is_Water(cc)) {
		float const h = float(cc.Height);
		out_h[0] = out_h[1] = out_h[2] = out_h[3] = h;
		return;
	}
	if (_SoftTerrainOn && GpuTerrain_Soft_Cell_Meshed(cx, cy)) {
		float lvl[25];
		GpuTerrain_Soft_Cell_Levels(cx, cy, lvl);
		out_h[0] = lvl[0];
		out_h[1] = lvl[4];
		out_h[2] = lvl[24];
		out_h[3] = lvl[20];
		return;
	}
	int const r = std::clamp(int(cc.Ramp), 0, RampCorners::COUNT - 1);
	float const h = float(cc.Height);
	for (int k = 0; k < 4; ++k) {
		out_h[k] = h + float(RampCorners::Levels[r][k]);
	}
}


static void Fps_Level_Pos(double cell_x, double cell_y, float height_levels, float (&out_pos)[3])
{
	FpsCoord::Lepton_To_World(
		cell_x * FpsCoord::CELL_LEPTONS,
		cell_y * FpsCoord::CELL_LEPTONS,
		static_cast<double>(height_levels) * FpsCoord::LEVEL_LEPTONS,
		out_pos);
}


static IsometricTileTypeClass const * Tile_Variation(IsometricTileTypeClass const * tile, int variation);

void GpuTerrain_Prepare_Fps(FpsViewState const & state, FpsFrustum const & frustum, GpuTerrainView const & view)
{
	_FpsVerts.clear();
	_FpsIndices.clear();
	_FpsData = GpuFpsTerrainData();
	_FpsPrepared = false;
	_SubmitPending = false;

	if (!_Available || TacticalMap == nullptr || Scen == nullptr) {
		return;
	}

	GpuField_Follow_Map();
	++_PrepareSerial;
	_LastDrawer = nullptr;
	_LastDrawerSlot = -1;
	_BorrowedSlots.clear();
	_ColourMode = Ensure_True_Colour_Resources() ? 1 : 0;

	_WaterOn = view.Water && (_ColourMode == 1);
	_WaterClock = view.WaterClock;
	_WaterTacX = view.TacPixelX;
	_WaterTacY = view.TacPixelY;
	_WaterView = view;
	_GroundOn = _WaterOn && (_ColourMode == 1);
	_LatOn = _GroundOn && (Options.BlendGround || _SheetsReady);
	Lat_Gen_Refresh(view.SnowTheatre);

	if (_InvalidateTheater || !_WaterMasksRead || _WaterMasksSnow != view.SnowTheatre) {
		Water_Masks_Read(view.SnowTheatre);
		_TileKinds.clear();
		std::fill(std::begin(_LatCountsValid), std::end(_LatCountsValid), false);
		_InvalidateTheater = true;
	}
	if (_InvalidateTheater) {
		Hd_Reset_Theater();
		_TileAtlasSheetStockRows = TILE_ATLAS_SHEET_STOCK_ROWS;
		Reset_Tile_Atlas();
		Lat_Gen_Reset();
		Reset_Light_Atlas();
		Reset_Drawer_Slots();
		Shrink_Palette_Luts_To_First_Band();
		_BandRemapLevels = 0;
		_BandSmoothLevels = 0;
		_InvalidateTheater = false;
	}
	Hd_Frame_Begin(view);
	if (_TileAtlasFull) {
		if (_SheetsReady && _TileAtlasSheetStockRows < TILE_ATLAS_H / 2) {
			_TileAtlasSheetStockRows = std::min(_TileAtlasSheetStockRows * 2, TILE_ATLAS_H / 2);
		}
		Reset_Tile_Atlas();
	}

	_CurrentView = view;
	if (_LatOn && _LatCover.Dimension() > 0 && !bgfx::isValid(_LatWideTex)) {
		_LatWideTex = bgfx::createTexture2D(uint16_t(_LatCover.Image_Width()), uint16_t(_LatCover.Image_Height()), false, 1,
			bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_LatCoverRows[0] = 0;
		_LatCoverRows[1] = _LatCover.Dimension() - 1;
	}
	if (_LatOn && bgfx::isValid(_LatWideTex)) {
		Lat_Fill_Plain(view.SnowTheatre, view.ClearGrass);
		Lat_Upload_Cover();
	}
	if (_WaterOn) {
		Water_Update_Field(view.FrameNumber);
		Water_Upload_Field();
	}

	bool const want_sheets = _HdOn && _SheetsReady;
	_SheetsOn = want_sheets && Sheets_Ensure_Noise() && bgfx::isValid(_SheetColourTex);
	if (_SheetsOn) {
		Sheets_Choose_Density(HdTerrain::Sheet_Density(std::max(_WorldSupersample, 2)), std::max(view.FrameW * view.FrameH, 640 * 480));
	}

	int const soft_override = Viewdiag_Soft_Terrain();
	bool const soft_want = (soft_override < 0) ? Options.SoftTerrain : (soft_override > 0);
	_SoftTerrainOn = _GroundOn && (_ColourMode == 1) && soft_want;
	if (_SoftTerrainOn) {
		Soft_Update_Visible();
	}
	bool const sun_fine_ok = _SunShadowState.On && (_ColourMode == 1) && GpuLight_Get_Occluder_Texture(nullptr) && Sun_Fine_Upload(_SoftTerrainOn);

	float clear_layer = 0.0f;
	float sand_layer = 0.0f;
	float rough_layer = 0.0f;
	float green_layer = 0.0f;
	float cliff_layer = 0.0f;
	float crystal_layer = 0.0f;
	float mold_layer = 0.0f;
	float pave_layer = 0.0f;
	float snow_layer = 0.0f;
	float swamp_layer = 0.0f;
	if (_SheetsOn && !_SheetRefs.empty()) {
		HdTerrain::SheetTable const table = HdTerrain::Make_Sheet_Table(_SheetRefs);
		clear_layer = float(table.At[HdTerrain::ROLE_CLEAR][0]);
		sand_layer = float(table.At[HdTerrain::ROLE_SAND][0]);
		rough_layer = float(table.At[HdTerrain::ROLE_ROUGH][0]);
		green_layer = float(table.At[HdTerrain::ROLE_GREEN][0]);
		cliff_layer = float(((table.Missing & (1u << HdTerrain::ROLE_SCREE)) == 0u) ? table.At[HdTerrain::ROLE_SCREE][0] : table.At[HdTerrain::ROLE_ROUGH][0]);
		crystal_layer = float(table.At[HdTerrain::ROLE_CRYSTAL][0]);
		mold_layer = float(table.At[HdTerrain::ROLE_MOLD][0]);
		pave_layer = float(table.At[HdTerrain::ROLE_PAVE][0]);
		snow_layer = float(((table.Missing & (1u << HdTerrain::ROLE_SNOW)) == 0u) ? table.At[HdTerrain::ROLE_SNOW][0] : table.At[HdTerrain::ROLE_CLEAR][0]);
		swamp_layer = float(table.At[HdTerrain::ROLE_SWAMP][0]);
	}

	int const map_min_x = std::max(0, Map.MapRect.X);
	int const map_min_y = std::max(0, Map.MapRect.Y);
	int const map_max_x = std::max(map_min_x, Map.MapRect.X + Map.MapRect.Width - 1);
	int const map_max_y = std::max(map_min_y, Map.MapRect.Y + Map.MapRect.Height - 1);
	int min_cx = map_min_x;
	int min_cy = map_min_y;
	int max_cx = map_max_x;
	int max_cy = map_max_y;
	frustum.Horizontal_Cell_Bounds(state.FarZ, map_min_x, map_min_y, map_max_x, map_max_y, min_cx, min_cy, max_cx, max_cy);

	_FpsVerts.reserve(65536);
	_FpsIndices.reserve(131072);

	auto const emit_quad = [&](GpuFpsTerrainVert const & v0, GpuFpsTerrainVert const & v1, GpuFpsTerrainVert const & v2, GpuFpsTerrainVert const & v3) {
		uint32_t const base = uint32_t(_FpsVerts.size());
		_FpsVerts.push_back(v0);
		_FpsVerts.push_back(v1);
		_FpsVerts.push_back(v2);
		_FpsVerts.push_back(v3);
		_FpsIndices.push_back(base + 0u);
		_FpsIndices.push_back(base + 1u);
		_FpsIndices.push_back(base + 2u);
		_FpsIndices.push_back(base + 0u);
		_FpsIndices.push_back(base + 2u);
		_FpsIndices.push_back(base + 3u);
	};

	auto const compute_normal = [](float const p0[3], float const p1[3], float const p3[3], float (&out_n)[3]) {
		// Tv = p3 - p0, Tu = p1 - p0; Tv x Tu points upward (+Z) in right-handed (East, North, Up).
		float const ux = p1[0] - p0[0], uy = p1[1] - p0[1], uz = p1[2] - p0[2];
		float const vx = p3[0] - p0[0], vy = p3[1] - p0[1], vz = p3[2] - p0[2];
		float nx = vy * uz - vz * uy;
		float ny = vz * ux - vx * uz;
		float nz = vx * uy - vy * ux;
		float const len = std::sqrt(nx * nx + ny * ny + nz * nz);
		if (len > 1.0e-5f) {
			nx /= len;
			ny /= len;
			nz /= len;
		} else {
			nx = 0.0f;
			ny = 0.0f;
			nz = 1.0f;
		}
		if (nz < 0.0f) {
			nx = -nx;
			ny = -ny;
			nz = -nz;
		}
		out_n[0] = nx;
		out_n[1] = ny;
		out_n[2] = nz;
	};

	auto const layer_for_class = [&](int gclass) -> float {
		switch (gclass) {
			case GROUND_GREEN:
			case GROUND_LAT_GREEN:
				return green_layer;
			case GROUND_SAND:
			case GROUND_LAT_SAND:
				return sand_layer;
			case GROUND_ROUGH:
			case GROUND_LAT_ROUGH:
			case GROUND_ROCK:
				return rough_layer;
			case GROUND_CRYSTAL:
				return crystal_layer;
			case GROUND_MOLD:
				return mold_layer;
			case GROUND_SWAMP:
				return swamp_layer;
			case GROUND_LAT_PAVE:
				return pave_layer;
			case GROUND_ICE:
			case GROUND_ICE_CRACKED:
				return snow_layer;
			default:
				return clear_layer;
		}
	};

	auto const is_open_sheet_class = [](int gclass) -> bool {
		return gclass == GROUND_CLEAR || gclass == GROUND_GREEN || gclass == GROUND_PLAIN
			|| gclass == GROUND_SAND || gclass == GROUND_ROUGH
			|| gclass == GROUND_LAT_GREEN || gclass == GROUND_LAT_SAND || gclass == GROUND_LAT_ROUGH
			|| gclass == GROUND_CRYSTAL || gclass == GROUND_MOLD || gclass == GROUND_SWAMP;
	};

	if (TileDrawers.Count() > 0 && TileDrawers[0] != nullptr) {
		int const base_slot = Get_Drawer_Slot(TileDrawers[0]);
		if (base_slot >= 0) {
			_CellLightSlot = base_slot;
		}
		_CellLightMidRow = std::max(0, (std::clamp(TileDrawers[0]->Intensity_Levels(), 1, LUT_ROWS_PER_SLOT) - 1) / 2);
	}
	int const fallback_slot = std::max(_CellLightSlot, 0);
	for (int cy = min_cy; cy <= max_cy; ++cy) {
		for (int cx = min_cx; cx <= max_cx; ++cx) {
			Cell const cell(cx, cy);
			if (!Map.In_Radar(cell)) {
				continue;
			}
			float h[4];
			Fps_Cell_Corner_Levels(cx, cy, h);
			float const h_min = std::min({ h[0], h[1], h[2], h[3] });
			float const h_max = std::max({ h[0], h[1], h[2], h[3] });
			float const z_min = h_min * float(FpsCoord::LEVEL_LEPTONS * FpsCoord::LEPTON_TO_MESH) - 18.0f;
			float const z_max = h_max * float(FpsCoord::LEVEL_LEPTONS * FpsCoord::LEPTON_TO_MESH) + 24.0f;
			if (!frustum.Cell_Visible(cx, cy, z_min, z_max)) {
				continue;
			}

			CellClass & cc = Map[cell];
			bool const revealed = view.ObiWan || cc.IsMapped;
			float const vis = !revealed ? 0.0f : ((view.FogOfWar && cc.IsFogged) ? 0.55f : 1.0f);
			float const bright = std::clamp(float(cc.Display_Tile_Brightness()) / 1000.0f, 0.12f, 2.0f);
			int tr = 1000, tg = 1000, tb = 1000;
			cc.Display_Tint(tr, tg, tb);
			float const col_r = std::clamp(bright * float(tr) / 1000.0f, 0.08f, 2.0f);
			float const col_g = std::clamp(bright * float(tg) / 1000.0f, 0.08f, 2.0f);
			float const col_b = std::clamp(bright * float(tb) / 1000.0f, 0.08f, 2.0f);

			bool const is_water = GpuTerrain_Cell_Is_Water(cc);
			int mode = is_water ? 3 : 0;
			float sheet_layer = clear_layer;
			float ax = -1.0f;
			float ay = -1.0f;
			float lut_slot = float(fallback_slot);

			if (!is_water) {
				IsometricTileTypeClass * type = nullptr;
				int subtile = 0;
				int icon = 0;
				cc.Fetch_Icon(type, subtile, &icon, true);
				int gclass = GROUND_CLEAR;
				if (type != nullptr) {
					TileKind * const kind = Tile_Kind_Of(int(cc.ITType), subtile, view.SnowTheatre, true, view.ClearGrass);
					gclass = Kind_Class(kind, nullptr, type, subtile, view.SnowTheatre, int(cc.ITType), view.ClearGrass);
					sheet_layer = layer_for_class(gclass);
					bool const want_picture = !_SheetsOn || !is_open_sheet_class(gclass);
					if (want_picture) {
						IsometricTileTypeClass const * const tile = Tile_Variation(type, icon);
						IsoTileSet const * const set = (tile != nullptr) ? static_cast<IsoTileSet const *>(tile->Get_Image_Data()) : nullptr;
						IsoTileRecord const * const record = (set != nullptr) ? set->Fetch_Record_Pointer(subtile) : nullptr;
						if (record != nullptr) {
							bool got_hd = false;
							if (_SheetsOn) {
								SheetPick const pick = Sheet_Pick_Of(tile, set, cell, subtile);
								SheetPlace const * const place = Sheet_Tile(false, pick, record, set->Pixel_Height(), false, nullptr);
								if (place != nullptr && place->Entry.Width != 0) {
									ax = float(place->Entry.X);
									ay = float(place->Entry.Y);
									mode = 1;
									got_hd = true;
								}
							}
							if (!got_hd) {
								TileCacheEntry entry;
								if (Ensure_Tile_In_Atlas(false, record, entry)) {
									int const slot = (cc.Drawer != nullptr) ? Get_Drawer_Slot(cc.Drawer) : fallback_slot;
									if (slot >= 0) {
										ax = float(entry.X);
										ay = float(entry.Y);
										lut_slot = float(slot);
										mode = 2;
									}
								}
							}
						}
					}
				}
			}

			float const packed_mode = float(mode) + 16.0f * sheet_layer;
			bool const use_soft_sub = !is_water && _SoftTerrainOn && GpuTerrain_Soft_Cell_Meshed(cx, cy);
			if (use_soft_sub) {
				// Emit a 2x2 sub-cell grid sampling SoftTerrain's 5x5 levels at (0, 2, 4) for smooth slopes.
				float lvl[25];
				GpuTerrain_Soft_Cell_Levels(cx, cy, lvl);
				float gp[3][3][3];
				for (int j = 0; j < 3; ++j) {
					for (int i = 0; i < 3; ++i) {
						Fps_Level_Pos(double(cx) + 0.5 * double(i), double(cy) + 0.5 * double(j), lvl[(j * 2) * 5 + (i * 2)], gp[j][i]);
					}
				}
				for (int j = 0; j < 2; ++j) {
					for (int i = 0; i < 2; ++i) {
						float nrm[3];
						compute_normal(gp[j][i], gp[j][i + 1], gp[j + 1][i], nrm);
						float const u0 = 0.5f * float(i), u1 = 0.5f * float(i + 1);
						float const v0 = 0.5f * float(j), v1 = 0.5f * float(j + 1);
						GpuFpsTerrainVert sv[4];
						float const * pts[4] = { gp[j][i], gp[j][i + 1], gp[j + 1][i + 1], gp[j + 1][i] };
						float const uvs[4][2] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
						for (int k = 0; k < 4; ++k) {
							std::copy(pts[k], pts[k] + 3, sv[k].Pos);
							std::copy(nrm, nrm + 3, sv[k].Normal);
							sv[k].Tex0[0] = uvs[k][0]; sv[k].Tex0[1] = uvs[k][1]; sv[k].Tex0[2] = ax; sv[k].Tex0[3] = ay;
							sv[k].Tex1[0] = float(cx) + uvs[k][0]; sv[k].Tex1[1] = float(cy) + uvs[k][1];
							sv[k].Tex1[2] = packed_mode; sv[k].Tex1[3] = lut_slot;
							sv[k].Color[0] = col_r; sv[k].Color[1] = col_g; sv[k].Color[2] = col_b; sv[k].Color[3] = vis;
						}
						emit_quad(sv[0], sv[1], sv[2], sv[3]);
					}
				}
			} else {
				float p[4][3];
				Fps_Level_Pos(double(cx), double(cy), h[0], p[0]);
				Fps_Level_Pos(double(cx + 1), double(cy), h[1], p[1]);
				Fps_Level_Pos(double(cx + 1), double(cy + 1), h[2], p[2]);
				Fps_Level_Pos(double(cx), double(cy + 1), h[3], p[3]);
				float nrm[3];
				compute_normal(p[0], p[1], p[3], nrm);
				static float const uvs[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 1.0f, 1.0f }, { 0.0f, 1.0f } };
				GpuFpsTerrainVert sv[4];
				for (int k = 0; k < 4; ++k) {
					std::copy(p[k], p[k] + 3, sv[k].Pos);
					std::copy(nrm, nrm + 3, sv[k].Normal);
					sv[k].Tex0[0] = uvs[k][0]; sv[k].Tex0[1] = uvs[k][1]; sv[k].Tex0[2] = ax; sv[k].Tex0[3] = ay;
					sv[k].Tex1[0] = float(cx) + uvs[k][0]; sv[k].Tex1[1] = float(cy) + uvs[k][1];
					sv[k].Tex1[2] = packed_mode; sv[k].Tex1[3] = lut_slot;
					sv[k].Color[0] = col_r; sv[k].Color[1] = col_g; sv[k].Color[2] = col_b; sv[k].Color[3] = vis;
				}
				emit_quad(sv[0], sv[1], sv[2], sv[3]);
			}

			// Watertight vertical cliff skirts wherever this cell stands higher than an adjacent cell edge.
			struct EdgeDef { int dx, dy, my0, my1, nb0, nb1; float nx, ny; float u0, v0, u1, v1; };
			static EdgeDef const edges[4] = {
				{  1,  0, 1, 2, 0, 3,  0.70710678f, -0.70710678f, 1.0f, 0.0f, 1.0f, 1.0f },
				{ -1,  0, 3, 0, 2, 1, -0.70710678f,  0.70710678f, 0.0f, 1.0f, 0.0f, 0.0f },
				{  0,  1, 2, 3, 1, 0, -0.70710678f, -0.70710678f, 1.0f, 1.0f, 0.0f, 1.0f },
				{  0, -1, 0, 1, 3, 2,  0.70710678f,  0.70710678f, 0.0f, 0.0f, 1.0f, 0.0f },
			};
			float const cliff_mode = 4.0f + 16.0f * cliff_layer;
			for (EdgeDef const & ed : edges) {
				Cell const nb(cx + ed.dx, cy + ed.dy);
				if (!Map.In_Radar(nb)) {
					continue;
				}
				float nh[4];
				Fps_Cell_Corner_Levels(nb.X, nb.Y, nh);
				float const t0 = h[ed.my0];
				float const t1 = h[ed.my1];
				float const b0 = std::min(t0, nh[ed.nb0]);
				float const b1 = std::min(t1, nh[ed.nb1]);
				if (t0 - b0 <= 0.05f && t1 - b1 <= 0.05f) {
					continue;
				}
				// Extend slightly below the lower neighbor edge so ramp-to-cliff corners seal cleanly.
				float const sb0 = b0 - 0.08f;
				float const sb1 = b1 - 0.08f;
				float const nlen = std::sqrt(ed.nx * ed.nx + ed.ny * ed.ny + 0.28f * 0.28f);
				float const wn[3] = { ed.nx / nlen, ed.ny / nlen, 0.28f / nlen };
				GpuFpsTerrainVert cv[4];
				Fps_Level_Pos(double(cx) + double(ed.u0), double(cy) + double(ed.v0), t0, cv[0].Pos);
				Fps_Level_Pos(double(cx) + double(ed.u1), double(cy) + double(ed.v1), t1, cv[1].Pos);
				Fps_Level_Pos(double(cx) + double(ed.u1), double(cy) + double(ed.v1), sb1, cv[2].Pos);
				Fps_Level_Pos(double(cx) + double(ed.u0), double(cy) + double(ed.v0), sb0, cv[3].Pos);
				float const wall_u0 = float((cx + cy) & 3) * 0.25f;
				float const wall_u1 = wall_u0 + 0.25f;
				float const wuv[4][3] = {
					{ wall_u0, cv[0].Pos[2] / 96.0f, 1.0f },
					{ wall_u1, cv[1].Pos[2] / 96.0f, 1.0f },
					{ wall_u1, cv[2].Pos[2] / 96.0f, 0.0f },
					{ wall_u0, cv[3].Pos[2] / 96.0f, 0.0f },
				};
				for (int k = 0; k < 4; ++k) {
					std::copy(wn, wn + 3, cv[k].Normal);
					cv[k].Tex0[0] = wuv[k][0]; cv[k].Tex0[1] = wuv[k][1]; cv[k].Tex0[2] = wuv[k][2]; cv[k].Tex0[3] = -1.0f;
					cv[k].Tex1[0] = float(cx) + ((k == 0 || k == 3) ? ed.u0 : ed.u1);
					cv[k].Tex1[1] = float(cy) + ((k == 0 || k == 3) ? ed.v0 : ed.v1);
					cv[k].Tex1[2] = cliff_mode; cv[k].Tex1[3] = float(fallback_slot);
					cv[k].Color[0] = col_r; cv[k].Color[1] = col_g; cv[k].Color[2] = col_b; cv[k].Color[3] = vis;
				}
				emit_quad(cv[0], cv[1], cv[2], cv[3]);
			}
		}
	}

	if (_SheetsOn) {
		Sheets_Upload();
	}

	bool const true_colour = (_ColourMode == 1) && bgfx::isValid(_PaletteLutTcTex);
	int const lut_mode = true_colour ? 1 : 0;
	int const lut_h = std::max(HdTerrain::Lut_Rows_For_Bands(_PaletteLutBands[lut_mode]), LUT_ROWS_PER_SLOT);
	TheaterTraitsType const & traits = Theater_Traits(Scen->Theater);

	_FpsData.Verts = _FpsVerts.empty() ? nullptr : _FpsVerts.data();
	_FpsData.VertCount = uint32_t(_FpsVerts.size());
	_FpsData.Indices = _FpsIndices.empty() ? nullptr : _FpsIndices.data();
	_FpsData.IndexCount = uint32_t(_FpsIndices.size());
	_FpsData.SheetColourTex = bgfx::isValid(_SheetColourTex) ? _SheetColourTex.idx : 0xFFFFu;
	_FpsData.HdTileAtlasTex = bgfx::isValid(_HdTileAtlas) ? _HdTileAtlas.idx : 0xFFFFu;
	_FpsData.TileAtlasTex = bgfx::isValid(_TileAtlas) ? _TileAtlas.idx : 0xFFFFu;
	_FpsData.PaletteLutTex = true_colour ? _PaletteLutTcTex.idx : (bgfx::isValid(_PaletteLutTex) ? _PaletteLutTex.idx : 0xFFFFu);
	_FpsData.WaterFieldTex = (_WaterOn && bgfx::isValid(_WaterFieldTex)) ? _WaterFieldTex.idx : 0xFFFFu;
	_FpsData.SunOccTex = (sun_fine_ok && bgfx::isValid(_SunFineTex)) ? _SunFineTex.idx : 0xFFFFu;
	_FpsData.LatWideTex = (_LatOn && bgfx::isValid(_LatWideTex)) ? _LatWideTex.idx : 0xFFFFu;

	_FpsData.SheetsOn = _SheetsOn && bgfx::isValid(_SheetColourTex);
	_FpsData.HdOn = _HdOn && bgfx::isValid(_HdTileAtlas);
	_FpsData.WaterOn = _WaterOn;
	_FpsData.WaterFieldOn = _WaterOn && bgfx::isValid(_WaterFieldTex);
	_FpsData.SunShadowOn = sun_fine_ok && bgfx::isValid(_SunFineTex) && _SunGround.Side == FIELD_N && _SunGround.Side > 0;
	_FpsData.LatWideOn = _LatOn && bgfx::isValid(_LatWideTex);

	_FpsData.HdLayerCount = _HdLayerCount;
	_FpsData.SheetDensity = float(std::max(_SheetDensity.Now(), 1));
	_FpsData.SheetViewDensity = float(std::max(_SheetViewDensity, 1));
	_FpsData.FieldInvSide = 1.0f / float(std::max(FIELD_N, 1));
	_FpsData.LutInvW = 1.0f / float(PALETTE_LUT_W);
	_FpsData.LutInvH = 1.0f / float(lut_h);
	_FpsData.AtlasInvW = 1.0f / float(TILE_ATLAS_W);
	_FpsData.AtlasInvH = 1.0f / float(std::max(_TileAtlasRows, 1));
	_FpsData.LutMidRow = float(_CellLightMidRow > 0 ? _CellLightMidRow : 31);
	_FpsData.SunTan = std::max(_SunShadowState.Tan, 0.25f);
	_FpsData.SunPageScale = _FpsData.SunShadowOn
		? (float(SunShadow::FINE) / float(std::max(Sun_Tex_Rows(_SunGround.Side, _SunFineTexSoft), 1)))
		: 0.0f;

	_FpsData.WindX = view.WindX;
	_FpsData.WindY = view.WindY;
	for (int c = 0; c < 3; ++c) {
		_FpsData.WaterShallowRgb[c] = traits.WaterShallow[c];
		_FpsData.WaterDeepRgb[c] = traits.WaterDeep[c];
	}
	_FpsData.ClearLayer = clear_layer;
	_FpsData.SandLayer = sand_layer;
	_FpsData.RoughLayer = rough_layer;
	_FpsData.GreenLayer = green_layer;
	_FpsData.CliffLayer = cliff_layer;
	_FpsData.CrystalLayer = crystal_layer;
	_FpsData.MoldLayer = mold_layer;

	_FpsData.TacPixelX = view.TacPixelX;
	_FpsData.TacPixelY = view.TacPixelY;
	_FpsData.TactW = view.TactW;
	_FpsData.TactH = view.TactH;
	_FpsData.TimeSec = float(RenderInterp::Game_Seconds());
	_FpsPrepared = true;
}


bool GpuTerrain_Get_Fps_Data(GpuFpsTerrainData & out)
{
	if (!_FpsPrepared) {
		return false;
	}
	out = _FpsData;
	return true;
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


/// Does anything of a rectangle of the view's pixels lie in the view?
static bool In_View(GpuTerrainView const & view, int x, int y, int w, int h)
{
	return x < view.TactW && y < view.TactH && x + w > 0 && y + h > 0;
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

/// Does a low bridge lie over this piece of bank? Its raised rocks would stand up through the deck, so only its ground is
/// drawn. Temperate and Snow keep the look they always had.
static bool Bank_Under_Low_Bridge(CellClass const & cell, IsometricTileTypeClass const & tile)
{
	return (Overlay_Is_Any_Low_Bridge(cell.Overlay) || Low_Bridge_End_Index(cell.Overlay) > 0) && Theater_Traits(Scen->Theater).Base != THEATER_NONE
		&& WaterShore::Bank_File(tile.Filename);
}


/// The ground of the hill over a cell of a tunnel mouth that is drawn as a model (tunnel3d.h Lid): the flat tile of a cell of the hill beside it,
/// at the hill's height and with its depth. The low tile of the cell is drawn as well and lies behind it.
static void Emit_Tunnel_Lid(Cell const & from, int height, Point2D const & pixel, bool snow, PassStats & stats)
{
	CellClass * const src = &Map[from];
	IsometricTileTypeClass const * tile = nullptr;
	int subtile = 0;
	IsoTileRecord const * const record = Flat_Tile_Record(src, &tile, &subtile);
	int const slot = (src->Drawer == nullptr) ? -1 : (_CellLightOn ? _CellLightSlot : Get_Drawer_Slot(src->Drawer));
	if (record == nullptr || slot < 0) {
		return;
	}
	IsoTileSet const * const set = static_cast<IsoTileSet const *>(tile->Get_Image_Data());
	SheetPlace const * const sheet = _SheetsOn
		? Sheet_Tile(false, Sheet_Pick_Of(tile, set, from, subtile), record, set->Pixel_Height(), false, nullptr) : nullptr;
	TileCacheEntry entry = (sheet != nullptr) ? sheet->Entry : TileCacheEntry();
	if (sheet == nullptr && !Ensure_Tile_In_Atlas(false, record, entry)) {
		return;
	}
	if (_CellLightOn) {
		Cell_Light_Note(*src);
	}
	int const sx = std::clamp(int(from.X), 0, FIELD_N - 1);
	int const sy = std::clamp(int(from.Y), 0, FIELD_N - 1);
	double surface = GpuField::Cell_Code(sx, sy);
	if (_GroundOn) {
		int const gclass = Ground_Cell_Class(sx, sy, snow, _CurrentView.ClearGrass);
		if (gclass != GROUND_NONE) {
			surface += GpuGroundLook::KIND_FIRST + float(gclass);
		}
	}
	int const top = pixel.Y - LEVEL_PIXEL_H_1 * height;
	TerrainInstance const inst = {
		float(pixel.X), float(top), float(TILE_W), float(TILE_H),
		float(entry.X), float(entry.Y),
		float((slot % LUT_SLOTS_PER_ROW) * LUT_SLOT_W), float((slot / LUT_SLOTS_PER_ROW) * LUT_ROWS_PER_SLOT),
		float(GpuTerrain_Compute_Base_Depth(top, set->Pixel_Height(), height)),
		GpuField::Code_Shade(surface, float(GpuTerrain_Compute_Shade(_CellLightGpu ? Cell_Gpu_Lighting(*src) : src->TileBrightness))),
		(record->IsHasZData ? TERRAIN_FLAG_USE_Z : 0.0f) + TERRAIN_FLAG_LIFT * float(std::clamp(height, 0, 30)) + TERRAIN_FLAG_OWNER_INSIDE,
		GpuField::Code_Cell(surface)
	};
	Emit_Terrain(inst, true, false, nullptr, false, sheet != nullptr && sheet->Pinned1x);
	stats.Tiles++;
}


static IsometricTileTypeClass const * Tile_Variation(IsometricTileTypeClass const * tile, int variation)
{
	if (variation > tile->NumTileTypesInSet - 1 && variation != 0) {
		variation %= tile->NumTileTypesInSet;
	}
	for (; variation != 0; --variation) {
		tile = tile->NextTileTypeInSet;
	}
	return tile;
}


/// Side-effect-free room check for legacy shelf look-ahead: does not empty any page. Sets `out_evict_page` when an idle shelf page must be freed to place.
static bool Sheets_Can_Place_Ahead(int & out_evict_page)
{
	return HdTerrain::Can_Place_Ahead(_SheetAheadArea, _HdLayerCount, _SheetDensity.Now(), _SheetPages,
		_PrepareSerial, _SheetPageUse, _SheetPageFilled, out_evict_page, 240u, _BasePoolLayers);
}


/// Is there room for a legacy shelf picture that no frame has asked for? Empties an idle shelf page only when a ready picture is about to be placed.
static bool Sheets_Have_Room_Ahead(void)
{
	int evict = -1;
	if (!Sheets_Can_Place_Ahead(evict)) {
		return false;
	}
	if (evict >= _BasePoolLayers) {
		Sheet_Empty_Page(evict);
	}
	return true;
}


/// Requests an unready look-ahead item within the current round's unpacked-LRU budget.
static void Sheet_Request_Ahead(int index)
{
	uint64_t const limit = _SheetReadAhead.Unpacked_Limit();
	uint64_t const raw = _SheetReadAhead.Record_Raw_Bytes(index);
	if (_SheetAheadBudget.Can_Request(raw, limit) && _SheetReadAhead.Request(index, false)) {
		_SheetAheadBudget.Try_Take(raw, limit);
		++_SheetAheadRequests;
	}
}


/// Gives a picture a place on the pages before a frame draws it. False: enough was read for now.
static bool Sheet_Place_Ahead(bool raised, SheetPick const & pick, IsoTileRecord const * record, int set_height, bool flat_extra, bool requests_only = false)
{
	if (pick.Picture < 0) {
		return true;
	}
	uint64_t const key = Sheet_Place_Key(raised, pick, flat_extra);
	auto it = _SheetPlaces.find(key);
	if (it == _SheetPlaces.end()) {
		auto const & items = _SheetArts[size_t(pick.Art)].Items;
		bool base_pool_candidate = false;
		if (!raised && _BasePool.Capacity() > 0) {
			auto const own_it = items.find(Sheet_Item_Key(pick.Picture, pick.Slot, 0));
			base_pool_candidate = (own_it == items.end())
				|| (_SheetMotionOf[size_t(own_it->second)] < 0 && _SheetLightOf[size_t(own_it->second)] < 0);
		}
		bool can_place = false;
		if (base_pool_candidate) {
			uint32_t const cap_ahead = uint32_t(std::max(1, (_BasePool.Capacity() * 4) / 5));
			can_place = (_BasePool.Free_Count() > 0) || (_SheetAheadBaseCount < cap_ahead);
		} else {
			int evict = -1;
			can_place = Sheets_Can_Place_Ahead(evict);
		}
		if (!can_place) {
			return true;
		}
		bool ready = true;
		auto const need_unpacked = [&](int part) {
			auto const item = items.find(Sheet_Item_Key(pick.Picture, pick.Slot, part));
			if (item != items.end() && !Sheet_Picture_Ready(item->second)) {
				Sheet_Request_Ahead(item->second);
				ready = false;
			}
		};
		if (!raised) {
			need_unpacked(0);
			need_unpacked(2);
			if (pick.Slot < 64) {
				auto const flow = items.find(Sheet_Item_Key(pick.Picture, 256 + pick.Slot, 1));
				if (flow != items.end() && !Sheet_Picture_Ready(flow->second)) {
					Sheet_Request_Ahead(flow->second);
					ready = false;
				}
			}
			// Pre-pin HDP v5 base diamonds at tiny 1x cost into _Pinned1xAtlas while workers unpack full 4x.
			if (!ready && !requests_only && bgfx::isValid(_Pinned1xAtlas) && _Pinned1xPlaces.find(key) == _Pinned1xPlaces.end()) {
				auto const own_it = items.find(Sheet_Item_Key(pick.Picture, pick.Slot, 0));
				bool const fast_1x = (own_it != items.end() && _HdSourceItems[size_t(own_it->second)].MipCount == 2u);
				if (fast_1x && _Pinned1xUploadBytes.size() < SHEET_BYTES_PER_FRAME / 4u) {
					Sheet_Ensure_Pinned1x(key, pick, record, set_height, flat_extra);
				}
			}
		} else {
			// Raised pictures read part 1 only; RampType 3 or 4 checks part 2 (already in packed RAM right after the diamond's drop).
			need_unpacked(1);
			if (record->RampType == 3 || record->RampType == 4) {
				auto const map_item = items.find(Sheet_Item_Key(pick.Picture, pick.Slot, 2));
				if (map_item != items.end() && !Sheet_Picture_In_Ram(map_item->second)) {
					Sheet_Request_Ahead(map_item->second);
					ready = false;
				}
			}
		}
		if (requests_only || !ready || (!base_pool_candidate && !Sheets_Have_Room_Ahead())) {
			return true;
		}
		SheetPlace place;
		Sheet_Fill_Place(key, raised, pick, record, set_height, flat_extra, place, _SheetDensity.Now());
		if (place.NoRoom) {
			return true;
		}
		it = _SheetPlaces.emplace(key, place).first;
	}
	SheetPlace & place = it->second;
	if (place.AheadRound != _SheetAheadRound && place.Entry.Width != 0) {
		place.AheadRound = _SheetAheadRound;
		if (place.PoolSlot < 0) {
			_SheetAheadArea += place.Area;
			// Kept like a page the last frame drew from.
			_SheetPageUse[place.Layer] = std::max(_SheetPageUse[place.Layer], _PrepareSerial - 1u);
		} else {
			++_SheetAheadBaseCount;
			_BasePool.Touch(place.PoolSlot, _PrepareSerial - 1u);
		}
	}
	return _SheetUploadBytes.size() < SHEET_BYTES_PER_FRAME;
}


/*
 * Goes over the cells the farthest zoom would show here, steered by camera velocity from StreamSched,
 * some each frame, and reads the pictures of those the view does not reach yet. Keeps running during active
 * panning and resets only on real CameraEpoch jumps/reversals instead of thrashing every 256 px.
 */
static bool Sheets_Look_Ahead(GpuTerrainView const & view, int cells, bool requests_only = false)
{
	StreamSched::Scheduler const & sched = StreamSched::Global();
	StreamSched::CameraSnapshot const & cam = sched.Camera();
	uint64_t const epoch = sched.Camera_Epoch();
	Rect part = Camera_Zoom_Part(CAMERA_ZOOM_MIN);
	part.X -= 64;
	part.Y -= 64;
	part.Width += 128;
	part.Height += 128 + TacticalMap->Cover_Rise();

	int const jump_thresh = std::max(part.Width, part.Height);
	bool const epoch_jumped = (_SheetAheadEpoch != 0u && epoch != _SheetAheadEpoch);
	bool const pos_jumped = (_SheetAheadEpoch == 0u && _SheetAheadCamX != INT_MIN
		&& (std::abs(view.TacPixelX - _SheetAheadCamX) + std::abs(view.TacPixelY - _SheetAheadCamY)) > jump_thresh);
	if (epoch_jumped || pos_jumped) {
		_SheetAheadAt = 0;
		_SheetAheadArea = 0;
		_SheetAheadBaseCount = 0;
		_SheetAheadBudget.Reset();
		++_SheetAheadRound;
	}
	_SheetAheadEpoch = epoch;
	_SheetAheadCamX = view.TacPixelX;
	_SheetAheadCamY = view.TacPixelY;

	// Lead the look-ahead envelope in the direction of camera velocity during panning.
	int lead_x = 0;
	int lead_y = 0;
	if (cam.SpeedPxPerSec >= 120.0f) {
		int const max_lx = (part.Width * 3) / 4;
		int const max_ly = (part.Height * 3) / 4;
		lead_x = std::clamp(int(std::lround(cam.VelX * StreamSched::DEFAULT_VELOCITY_LEAD_SEC)), -max_lx, max_lx);
		lead_y = std::clamp(int(std::lround(cam.VelY * StreamSched::DEFAULT_VELOCITY_LEAD_SEC)), -max_ly, max_ly);
	}
	int const columns = part.Width / ISO_TILE_PIXEL_W + 1;
	int const rows = part.Height / (ISO_TILE_PIXEL_H / 2) + 1;
	uint32_t const count = uint32_t(columns) * uint32_t(rows);

	auto const visit_point = [&](Point2D const & at) -> bool {
		Coord const lepton = Coord(TacticalMap->Pixel_To_Lepton(at), 0);
		Cell const cell(MapBounds::Cell_Of(lepton.X, CELL_LEPTON_W), MapBounds::Cell_Of(lepton.Y, CELL_LEPTON_H));
		if (!Map.In_Radar(cell) || !Band_Cell_Ready(cell)) {
			return true;
		}
		CellClass & cc = Map[cell];
		IsometricTileTypeClass * type = nullptr;
		int subtile = 0;
		int icon = 0;
		cc.Fetch_Icon(type, subtile, &icon, true);
		if (type == nullptr) {
			return true;
		}
		TileKind * const kind = Tile_Kind_Of(int(cc.ITType), subtile, view.SnowTheatre, true, view.ClearGrass);
		if (_GvarOn && Kind_Varies(kind, nullptr, type, subtile, view.SnowTheatre, int(cc.ITType))) {
			icon = GroundVar::Plain_Variant(_GvarSeed, cell.X, cell.Y, type->NumTileTypesInSet);
		}
		IsometricTileTypeClass const * const tile = Tile_Variation(type, icon);
		IsoTileSet const * const set = static_cast<IsoTileSet const *>(tile->Get_Image_Data());
		IsoTileRecord const * const record = (set != nullptr) ? set->Fetch_Record_Pointer(subtile) : nullptr;
		if (record == nullptr) {
			return true;
		}
		SheetPick const pick = Sheet_Pick_Of(tile, set, cell, subtile);
		bool go_on = Sheet_Place_Ahead(false, pick, record, set->Pixel_Height(), false, requests_only);
		if (record->IsHasExtraData && !(_SoftTerrainOn && record->RampType != 0) && !Bank_Under_Low_Bridge(cc, *tile)) {
			go_on = Sheet_Place_Ahead(true, pick, record, set->Pixel_Height(), Paved_Road_End_Tile(int(cc.ITType)), requests_only) && go_on;
		}
		return go_on;
	};

	// Pre-warm focus intents (minimap hover, bookmarks, Spacebar, Home) ahead of general ring cells.
	if (_SheetAheadAt == 0 && !sched.Focus_Intents().empty()) {
		size_t focus_done = 0;
		for (StreamSched::FocusIntent const & fi : sched.Focus_Intents()) {
			if (focus_done >= 4u) {
				break;
			}
			++focus_done;
			if (!visit_point(Point2D(fi.WorldX, fi.WorldY))) {
				break;
			}
		}
	}

	for (; cells > 0; --cells, ++_SheetAheadAt) {
		if (_SheetAheadAt >= count) {
			_SheetAheadAt = 0;
			_SheetAheadArea = 0;
			_SheetAheadBaseCount = 0;
			_SheetAheadBudget.Reset();
			++_SheetAheadRound;
			return false;
		}
		int col = 0;
		int row = 0;
		HdTerrain::LookAhead_Cell_Index(_SheetAheadAt, columns, rows, cam.VelX, cam.VelY, col, row);
		Point2D const at(view.TacPixelX + part.X + lead_x + col * ISO_TILE_PIXEL_W + ((row & 1) ? ISO_TILE_PIXEL_W / 2 : 0),
			view.TacPixelY + part.Y + lead_y + row * (ISO_TILE_PIXEL_H / 2));
		if (!visit_point(at)) {
			++_SheetAheadAt;
			break;
		}
	}
	return true;
}


/*
 * The pictures a zoom from here would show: some each frame, and with the first frame of a map all there is time for, as long as nothing moves yet.
 */
static void Sheets_Read_For_Zoom(GpuTerrainView const & view)
{
	static constexpr double FIRST_MS = 1200.0;
	static constexpr int CELLS_PER_FRAME = 600;
	static constexpr int PAN_REQUEST_CELLS = 96;
	static int last_size = 0;
	bool const is_zooming = view.TactW * view.TactH != last_size;
	last_size = view.TactW * view.TactH;
	if (!_SheetsNew) {
		Sheets_Refine();
		if (!is_zooming) {
			// Decoupled from _SheetUploadBytes.empty(): keep look-ahead active during panning so
			// workers decode tiles ahead of camera motion and uploads fill remaining frame budget.
			if (_SheetUploadBytes.size() < SHEET_BYTES_PER_FRAME) {
				Sheets_Look_Ahead(view, CELLS_PER_FRAME, false);
			} else {
				Sheets_Look_Ahead(view, PAN_REQUEST_CELLS, true);
			}
		}
		return;
	}
	_SheetsNew = false;
	auto const begin = std::chrono::steady_clock::now();
	auto const has_time = [&begin] {
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count() < FIRST_MS;
	};
	while (!_SheetCoarse.empty() && has_time()) {
		Sheets_Refine();
		Sheets_Upload();
	}
	_SheetAheadAt = 0;
	while (Sheets_Look_Ahead(view, CELLS_PER_FRAME) && has_time()) {
		if (_SheetUploadBytes.size() >= SHEET_BYTES_PER_FRAME) {
			Sheets_Upload();
		}
	}
	DebugString("[HDTERRAIN] %d pictures ready for a zoom from the first view (%d pinned 1x), %d still to be read, in %.0f ms\n",
		int(_SheetPlaces.size()), int(_Pinned1xPlaces.size()), int(_SheetCoarse.size()), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count());
}


/*
 * The ground of a cell whose wall is a model (cliff3d.h): the flat tile of a cell beside it at the cell's own place, height and light. The
 * diamond is whole, so the ground reaches the wall above and below. False when that tile has no picture; band->Bailed when only the game thread can tell.
 */
static bool Emit_Wall_Ground(CellClass & cell, Cell const & from, int height, Point2D const & pixel, GpuTerrainView const & view, PassStats & stats, TerrainBand * band)
{
	IsometricTileTypeClass const * tile = nullptr;
	int subtile = 0;
	IsoTileRecord const * const record = Flat_Tile_Record(&Map[from], &tile, &subtile);
	int const slot = (cell.Drawer == nullptr) ? -1 : (_CellLightOn ? _CellLightSlot : Get_Drawer_Slot(cell.Drawer));
	if (record == nullptr || slot < 0) {
		return false;
	}
	int const top = pixel.Y - LEVEL_PIXEL_H_1 * height;
	if (!In_View(view, pixel.X, top, TILE_W, TILE_H)) {
		return true;
	}
	IsoTileSet const * const set = static_cast<IsoTileSet const *>(tile->Get_Image_Data());
	SheetPlace const * const sheet = _SheetsOn
		? Sheet_Tile(false, Sheet_Pick_Of(tile, set, cell.CellID, subtile), record, set->Pixel_Height(), false, band) : nullptr;
	if (band != nullptr && band->Bailed) {
		return false;
	}
	TileCacheEntry entry = (sheet != nullptr) ? sheet->Entry : TileCacheEntry();
	if (sheet == nullptr && !Ensure_Tile_In_Atlas(false, record, entry, band)) {
		return false;
	}
	if (_CellLightOn) {
		Cell_Light_Note(cell, band);
	}
	double surface = GpuField::Cell_Code(std::clamp(int(cell.CellID.X), 0, FIELD_N - 1), std::clamp(int(cell.CellID.Y), 0, FIELD_N - 1));
	if (_GroundOn) {
		int const gclass = Ground_Cell_Class(std::clamp(int(from.X), 0, FIELD_N - 1), std::clamp(int(from.Y), 0, FIELD_N - 1), view.SnowTheatre, view.ClearGrass);
		if (gclass != GROUND_NONE) {
			surface += GpuGroundLook::KIND_FIRST + float(gclass);
		}
	}
	TerrainInstance const inst = {
		float(pixel.X), float(top), float(TILE_W), float(TILE_H),
		float(entry.X), float(entry.Y),
		float((slot % LUT_SLOTS_PER_ROW) * LUT_SLOT_W), float((slot / LUT_SLOTS_PER_ROW) * LUT_ROWS_PER_SLOT),
		float(GpuTerrain_Compute_Base_Depth(top, set->Pixel_Height(), height)),
		GpuField::Code_Shade(surface, float(GpuTerrain_Compute_Shade(_CellLightGpu ? Cell_Gpu_Lighting(cell) : cell.TileBrightness))),
		(record->IsHasZData ? TERRAIN_FLAG_USE_Z : 0.0f) + TERRAIN_FLAG_LIFT * float(std::clamp(height, 0, 30)) + TERRAIN_FLAG_OWNER_INSIDE,
		GpuField::Code_Cell(surface)
	};
	Emit_Terrain(inst, record->IsHasZData != 0, false, band);
	stats.Tiles++;
	return true;
}


static void Terrain_Walk_Rows(TerrainWalk const & walk, int iy_begin, int iy_end, int only_ix, TerrainBand * band)
{
	GpuTerrainView const & view = *walk.View;
	bool const world_view = walk.WorldView;
	float const flood_level = float(BadlandsFlood::Water_Level()) / 1024.0f;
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

		// Start inside the map: Coord_Whole truncates negative coordinates toward zero.
		Point2D row_pixel(0, 0);
		bool projected = false;
		for (int ix = ix_first; ix >= ix_last; --ix, row_pixel.X += ISO_TILE_PIXEL_W) {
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
				if (!projected) {
					row_pixel = TacticalMap->Coord_To_Pixel_Absolute(Coord_Whole(Coord(cell)));
					row_pixel.X -= view.TacPixelX + ISO_TILE_PIXEL_W / 2;
					row_pixel.Y -= view.TacPixelY;
					projected = true;
				}
				Point2D pixel = row_pixel;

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

				// The foot of a standing dam: the river's own water in place of the hidden waterfall's tile.
				// And the open water below the deck of a wharf, which is drawn after it.
				DamFootCell const * const dam_foot = (world_view && !compare_frame) ? Dam_Foot_At(cell) : nullptr;
				bool const over_water = world_view && !compare_frame && dam_foot == nullptr && Is_Over_Water(*cellptr);
				if (dam_foot != nullptr || over_water) {
					if (band != nullptr) {
						band->Defer_Cell(iy, ix);
						cell += Cell(1, -1);
						continue;
					}
					IsometricTileTypeClass const * river_tile = nullptr;
					int river_subtile = 0;
					Cell const river_cell = over_water ? cell : dam_foot->River;
					IsoTileRecord const * const river = over_water ? Open_Water_Record(cell, &river_tile, &river_subtile)
						: Flat_Tile_Record(&Map[river_cell], &river_tile, &river_subtile);
					int const river_height = int(cellptr->Height) - (over_water ? 1 : 0);
					int const river_slot = (cellptr->Drawer == nullptr) ? -1 : (_CellLightOn ? _CellLightSlot : Get_Drawer_Slot(cellptr->Drawer));
					IsoTileSet const * const river_set = (river != nullptr) ? static_cast<IsoTileSet const *>(river_tile->Get_Image_Data()) : nullptr;
					SheetPlace const * river_sheet = nullptr;
					if (_SheetsOn && river != nullptr) {
						river_sheet = over_water ? Sheet_Below_Deck(*cellptr, cell, river, river_set->Pixel_Height()) : nullptr;
						if (river_sheet == nullptr) {
							river_sheet = Sheet_Tile(false, Sheet_Pick_Of(river_tile, river_set, river_cell, river_subtile), river, river_set->Pixel_Height(), false, nullptr);
						}
					}
					TileCacheEntry rentry = (river_sheet != nullptr) ? river_sheet->Entry : TileCacheEntry();
					if (river != nullptr && river_slot >= 0 && (river_sheet != nullptr || Ensure_Tile_In_Atlas(false, river, rentry))) {
						int const top = pixel.Y - LEVEL_PIXEL_H_1 * river_height;
						if (_CellLightOn) {
							Cell_Light_Note(*cellptr);
						}
						if (_ReflectOn) {
							++reflect_cells;
							reflect_box[0] = std::min(reflect_box[0], pixel.X - 8);
							reflect_box[1] = std::min(reflect_box[1], top - 8);
							reflect_box[2] = std::max(reflect_box[2], pixel.X + ISO_TILE_PIXEL_W + 8);
							reflect_box[3] = std::max(reflect_box[3], top + ISO_TILE_PIXEL_H + 8);
							Mark_Blocks(_ReflectBlocks, nullptr, pixel.X - 8, top - 8, pixel.X + ISO_TILE_PIXEL_W + 8, top + ISO_TILE_PIXEL_H + 8);
						}
						water_tiles = water_tiles || _WaterOn;
						TerrainInstance inst = {
							float(pixel.X), float(top), float(TILE_W), float(TILE_H),
							float(rentry.X), float(rentry.Y),
							float((river_slot % LUT_SLOTS_PER_ROW) * LUT_SLOT_W), float((river_slot / LUT_SLOTS_PER_ROW) * LUT_ROWS_PER_SLOT),
							float(GpuTerrain_Compute_Base_Depth(top, river_set->Pixel_Height(), river_height)),
							GpuField::Code_Shade(_WaterOn ? 1.0 : 0.0, float(GpuTerrain_Compute_Shade(_CellLightGpu ? Cell_Gpu_Lighting(*cellptr) : cellptr->TileBrightness))),
							TERRAIN_FLAG_LIFT * float(std::clamp(river_height, 0, 30)) + TERRAIN_FLAG_OWNER_INSIDE,
							GpuField::Code_Cell(GpuField::Cell_Code(cell.X, cell.Y))
						};
						Emit_Terrain(inst, false, _WaterOn, nullptr, false, river_sheet != nullptr && river_sheet->Pinned1x);
						stats.Tiles++;
						if (!over_water) {
							if (_LatOn && _SheetsOn) {
								Lat_Set_Rise(cell.X, cell.Y, int(cellptr->Height), 0, lat_box);
							} else if (_LatOn) {
								Lat_Set_Cell(cell.X, cell.Y, 0, 0, 0, false, lat_box);
							}
							cell += Cell(1, -1);
							continue;
						}
					}
				}
				// The upper ground beside a modelled tunnel roof.
				int lid_height = 0;
				Cell lid_from;
				if (world_view && !compare_frame && Tunnel3D::Lid(*cellptr, lid_height, lid_from)) {
					if (band != nullptr) {
						band->Defer_Cell(iy, ix);
						cell += Cell(1, -1);
						continue;
					}
					Emit_Tunnel_Lid(lid_from, lid_height, pixel, view.SnowTheatre, stats);
				}
				// A wall that is a model: only the ground under it and on it.
				Cell wall_from;
				int wall_height = 0;
				if (world_view && !compare_frame && Cliff3D::Ground(*cellptr, wall_from, wall_height)) {
					bool const is_ready = band == nullptr || Band_Cell_Ready(wall_from);
					bool const is_laid = is_ready && Emit_Wall_Ground(*cellptr, wall_from, wall_height, pixel, view, stats, band);
					if (!is_ready || (band != nullptr && band->Bailed)) {
						band->Defer_Cell(iy, ix);
						cell += Cell(1, -1);
						continue;
					}
					if (is_laid) {
						has_bridges = has_bridges || cellptr->IsBridgeDeck || cellptr->IsUnderBridge;
						if (_LatOn && _SheetsOn) {
							Lat_Set_Rise(cell.X, cell.Y, wall_height, 0, lat_box, view.SnowTheatre ? 0 : 1);
						} else if (_LatOn) {
							Lat_Set_Cell(cell.X, cell.Y, 0, 0, 0, false, lat_box);
						}
						cell += Cell(1, -1);
						continue;
					}
				}
				IsometricTileTypeClass * ittype = nullptr;
				int subtile = 0;
				int icon = 0;
				cellptr->Fetch_Icon(ittype, subtile, &icon, true);
				TileKind * const kind = Tile_Kind_Of(int(cellptr->ITType), subtile, view.SnowTheatre, band == nullptr, view.ClearGrass);
				if (_GvarOn && own_tile && ittype != nullptr && Kind_Varies(kind, band, ittype, subtile, view.SnowTheatre, int(cellptr->ITType))) {
					icon = GroundVar::Plain_Variant(_GvarSeed, cell.X, cell.Y, ittype->NumTileTypesInSet);
				}

				if (ittype != nullptr && Tile_Image(ittype, band) != nullptr && cellptr->Drawer != nullptr) {
					Point2D drawpoint = pixel;
					drawpoint.Y -= LEVEL_PIXEL_H_1 * cellptr->Height;

					IsometricTileTypeClass const * const tileptr = Tile_Variation(ittype, icon);
					IsoTileSet const * set = static_cast<IsoTileSet const *>(Tile_Image(tileptr, band));
					IsoTileRecord const * record = (set != nullptr) ? set->Fetch_Record_Pointer(subtile) : nullptr;
					IsoTileRecord const * const raw_record = record;
					if (!_SheetsOn) {
						record = Lat_Gen_Record(cell, *cellptr, ittype, subtile, record, view.SnowTheatre, nullptr, band);
					}
					// A worker that cannot answer for the generated ground leaves the cell for the game thread now.
					if (band != nullptr && band->Bailed) {
						band->Defer_Cell(iy, ix);
						cell += Cell(1, -1);
						continue;
					}
					// A stock, ramp, or generated slope takes the ground of the blend's field; its light box measures the raw slope art.
					// In HD mode, sculpted multi-cell rocky/crag escarpments (SlopeSetPieces = RAMP01..10, SlopeSetPieces2, CliffRamps)
					// keep their own 3D diorama escarpment artwork rather than being overwritten by plain CLEAR ground.
					bool const hd_sculpted_ramp = Hd_Sculpted_Ramp(ittype);
					LatSlopeLight slope_light = { -1, -1, 0 };
					bool const slope_blend = _LatDraw && !_SheetsOn && !hd_sculpted_ramp && own_tile && raw_record != nullptr && raw_record->RampType != 0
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
					// Ground of sheets: the tile's pictures, which also say where its water is.
					SheetPick pick;
					if (_SheetsOn && record != nullptr) {
						pick = Sheet_Pick_Of(tileptr, set, cell, subtile);
					}
					bool const models = own_tile && world_view && !compare_frame && record != nullptr;
					int bank = 0;
					if (models && pick.Picture >= 0 && cellptr->Is_Tile_Narrow_Bridge()) {
						if (Has_Model_Picture(pick, MODEL_FOOT, 0)) {
							bank = MODEL_FOOT;
						} else if (Has_Model_Picture(pick, MODEL_BANK, 0)) {
							bank = MODEL_BANK;
						}
					}
					bool const narrow = models && NarrowBridge3D::Covers(*cellptr, bank != 0);
					bool const bridge_model = narrow || (models && Bridge3D::Covers(*cellptr));
					bool const tunnel = models && !bridge_model && Tunnel3D::Covers(*cellptr);
					bool const modelled = bridge_model || tunnel;
					int const approach = models && !modelled ? Approach_Picture(pick, *cellptr) : 0;
					// A wide pier also has three road diamonds four levels above
					// its floor. Once the model supplies the deck, put the floor
					// under the pier, including when the deck is broken.
					bool const pier_floor = view.SnowTheatre && bridge_model && !narrow && pick.Picture >= 0
						&& Has_Model_Picture(pick, MODEL_FOOT, 0);
					if (pier_floor) {
						bank = MODEL_FOOT;
					}
					SheetPick upright = pick;
					float setback = 0.0f;
					int foot_y = 0;
					if ((narrow && bank != 0) || tunnel) {
						if (Has_Model_Picture(pick, MODEL_BANK, 1)) {
							// The near return on snow would show through the soil on the roof.
							if (!tunnel || !Cliff3D::Replaces_Tunnel_Return(cellptr->CellID)) {
								upright.Slot += MODEL_BANK;
								setback = 16.0f;
							}
						} else if (Has_Model_Picture(pick, MODEL_FOOT, 1)) {
							// The foot of the quay lies one level past the old picture's lower edge.
							upright.Slot += MODEL_FOOT;
							foot_y = LEVEL_PIXEL_H_1;
							setback = 16.0f;
						} else if (Has_Model_Picture(pick, MODEL_RIM, 1)) {
							upright.Slot += MODEL_RIM;
							setback = -4.0f;
						}
					}
					if (tunnel && Has_Model_Picture(pick, MODEL_BANK, 0)) {
						pick.Slot += MODEL_BANK;
					} else if (narrow || pier_floor) {
						pick.Slot += bank;
					} else if (approach != 0) {
						// The whole approach is in the diamond. Omit the old raised image.
						pick.Slot += approach;
						pick.OnWater = false;
					}
					int const drop = (narrow || pier_floor) && bank == MODEL_FOOT ? std::min(4, int(cellptr->Height)) : 0;
					int const diamond_y = drawpoint.Y + drop * LEVEL_PIXEL_H_1;
					bool const diamond_seen = !_SheetsOn || In_View(view, drawpoint.X, diamond_y, TILE_W, TILE_H);
					SheetPlace const * over = nullptr;
					SheetPlace const * old_ice = nullptr;
					float ice_share = 1.0f;
					// A visible bank can read the next diamond just outside the view.
					bool const bank_seen = _SheetsOn && !view.SnowTheatre && own_tile && record != nullptr && record->RampType == 0
						&& In_View(view, drawpoint.X - 5, diamond_y - 5, TILE_W + 10, TILE_H + 10);
					if (_SheetsOn && record != nullptr && (diamond_seen || bank_seen)) {
						if (own_tile && _GroundOn && view.SnowTheatre && IcePictures::Base(int(cellptr->ITType)) >= 0) {
							size_t const i = size_t(cell.Y) * size_t(FIELD_N) + size_t(cell.X);
							int const shown = i < _IcePictures.Tiles.size() ? _IcePictures.Tiles[i] : -1;
							IsoTileRecord const * picture_record = record;
							auto const ice_record = [&](int id) -> IsoTileRecord const * {
								auto const * const image = static_cast<IsoTileSet const *>(Tile_Image(IsometricTileTypes[id], band));
								return image != nullptr ? image->Fetch_Record_Pointer(0) : nullptr;
							};
							if (shown >= 0 && shown != int(cellptr->ITType)) {
								SheetPick const edge = Sheet_Pick_Of(IsometricTileTypes[shown], set, cell, 0);
								if (auto const * const art = ice_record(shown); art != nullptr && edge.Picture >= 0) {
									picture_record = art;
									pick = edge;
									upright = edge;
								}
							}
							auto const change = _IcePictures.Changes.find(i);
							if (change != _IcePictures.Changes.end() && change->second.To == shown) {
								SheetPick const old = Sheet_Pick_Of(IsometricTileTypes[change->second.From], set, cell, 0);
								if (auto const * const art = ice_record(change->second.From)) {
									old_ice = Sheet_Tile(false, old, art, set->Pixel_Height(), false, band);
								}
								ice_share = change->second.Share;
							}
							over = Sheet_Tile(false, pick, picture_record, set->Pixel_Height(), false, band);
						} else {
							over = Sheet_Tile(false, pick, record, set->Pixel_Height(), tunnel || approach != 0, band);
						}
					}
					bool const sheet_water = over != nullptr && over->Role == HdTerrain::ROLE_WATER;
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
						bool const lamps = pick.Art >= 0 && _SheetArts[size_t(pick.Art)].Shines
							&& GrowthLight::Has_Lamps(IsometricTileTypeClass::Further_Set(cellptr->ITType), cellptr->Is_Tile_High_Bridge());
						float const mountain_flag = lamps ? TERRAIN_FLAG_LAMPS
							: (_MountainRise && RockRise_Is_Block(int(cellptr->ITType))) ? TERRAIN_FLAG_MOUNTAIN : 0.0f;
						float const base_depth = float(GpuTerrain_Compute_Base_Depth(drawpoint.Y, set->Pixel_Height(), cellptr->Height)
							+ Ramp_Depth_Setback(hd_sculpted_ramp, *cellptr));
						bool const use_z = record->IsHasZData != 0;

						/*
						 * Layered water (docs/gpu_water_stealth.md section 3): a cell whose land is
						 * water (ice and beach are not) gets kind 1 plus its cell above the low six
						 * bits (gpufield.h Cell_Code; the instance carries the two apart), so the shader
						 * can read the per-cell water field. An apron cell (past the map edge) reads the
						 * field of the playable cell it copies. 0: no treatment.
						 */
						double water_code = 0.0;
						// The tile's own land type: water the passability rules call rock or road is still drawn as water.
						if (_WaterOn && (cellptr->Land_Type() == LAND_WATER || tile_water)) {
							Cell fc = cell;
							if (!own_tile) {
								fc = cellptr->CellID;
							}
							int const fx = std::clamp(int(fc.X), 0, FIELD_N - 1);
							int const fy = std::clamp(int(fc.Y), 0, FIELD_N - 1);
							water_code = 1.0 + GpuField::Cell_Code(fx, fy);
						} else if (_WaterOn && (sheet_water || (tile_shore && _WaterShore.size() == size_t(FIELD_N) * size_t(FIELD_N)))) {
							Cell fc = cell;
							if (!own_tile) {
								fc = cellptr->CellID;
							}
							int const fx = std::clamp(int(fc.X), 0, FIELD_N - 1);
							int const fy = std::clamp(int(fc.Y), 0, FIELD_N - 1);
							if (sheet_water || _WaterShore[size_t(fx) + size_t(fy) * size_t(FIELD_N)] != 0) {
								water_code = GpuWaterLook::SHORE_CODE + GpuField::Cell_Code(fx, fy);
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
							int const gclass = Kind_Class(kind, band, ittype, subtile, view.SnowTheatre, int(cellptr->ITType), view.ClearGrass);
							if (gclass != GROUND_NONE) {
								drawn_class = std::clamp(gclass, 0, int(GROUND_CLASS_COUNT) - 1);
								Cell gc = cell;
								if (!own_tile) {
									gc = cellptr->CellID;
								}
								int const gx = std::clamp(int(gc.X), 0, FIELD_N - 1);
								int const gy = std::clamp(int(gc.Y), 0, FIELD_N - 1);
								water_code = GpuGroundLook::KIND_FIRST + float(gclass) + GpuField::Cell_Code(gx, gy);
							}
						}
						// Reflections: the box of the water, shore water, still water, wet pavement and ice cells in view.
						bool const surf_land = Surf_On_Land(own_tile ? cell : cellptr->CellID);
						if (_ReflectOn && own_tile) {
							int const look = int(water_code) & 63;
							bool const still = _StillOn && over != nullptr && over->Pool >= GpuWaterLook::STILL_LEAST;
							if (look == 1 || look == int(GpuWaterLook::SHORE_CODE) || still || surf_land || water_code == GpuSurfaceLook::PAVE_CODE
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
								+ GpuField::Cell_Code(std::clamp(int(cc.X), 0, FIELD_N - 1), std::clamp(int(cc.Y), 0, FIELD_N - 1));
						}

						// Natural ground of no class (cliffs, rock slopes): the tint, soil bleeding and variation of the ground beside it.
						// A snow theatre shore keeps the look of the natural ground it is (the shader draws its diamond as kind KIND_FIRST).
						bool const snow_shore = view.SnowTheatre && water_code != 0.0f && (int(water_code) & 63) == int(GpuWaterLook::SHORE_CODE);
						bool const natural = _GroundOn && (water_code == 0.0f || snow_shore) && Kind_Natural(kind, band, ittype, subtile, view.SnowTheatre);
						bool const toned = natural || GpuGroundLook::CLASSES[drawn_class].Plain > 0.0f;
						double tone_code = 0.0;
						if (toned) {
							Cell const tc = own_tile ? cell : cellptr->CellID;
							tone_code = GpuGroundLook::KIND_FIRST
								+ GpuField::Cell_Code(std::clamp(int(tc.X), 0, FIELD_N - 1), std::clamp(int(tc.Y), 0, FIELD_N - 1));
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
								+ GpuField::Cell_Code(std::clamp(int(pc.X), 0, FIELD_N - 1), std::clamp(int(pc.Y), 0, FIELD_N - 1));
						}
						if (water_code == 0.0f) {
							Cell gc = cell;
							if (!own_tile) {
								gc = cellptr->CellID;
							}
							int const gx = std::clamp(int(gc.X), 0, FIELD_N - 1);
							int const gy = std::clamp(int(gc.Y), 0, FIELD_N - 1);
							water_code = GpuField::Cell_Code(gx, gy);
						}
						// Cell light field (Cell_Light_Note): a wet paved diamond and the extra image carry their cell too.
						double cell_code = 0.0;
						if (_CellLightOn) {
							Cell const lc = own_tile ? cell : cellptr->CellID;
							cell_code = GpuField::Cell_Code(std::clamp(int(lc.X), 0, FIELD_N - 1), std::clamp(int(lc.Y), 0, FIELD_N - 1));
							if (water_code == GpuSurfaceLook::PAVE_CODE) {
								water_code += cell_code;
							}
							Cell_Light_Note(*cellptr, band);
						}
						float ramp_flags = TERRAIN_FLAG_RAMP * float(std::clamp(int(record->RampType), 0, 20));
						if (_SheetsOn && record->RampType == 0 && ittype->TileSetBaseID != int(ISOTILE_INVALID)) {
							// The cap, foot and upright image all need the same vertical limits for lighting.
							int const base = ittype->TileSetBaseID;
							// CLIFF23..40 and HCLIFF23..40 are plateau rims. They have no upright wall
							// below them. Following the view ray there would shade the ground behind the rim.
							int const piece = int(ittype->HeapID) - base + 1;
							bool const front = piece >= 1 && piece <= 22;
							if ((front && base == int(IsometricTileTypeClass::CliffSet))
								|| ((front || piece == 23 || piece == 28) && base == int(IsometricTileTypeClass::WaterCliffs))) {
								ramp_flags = TERRAIN_FLAG_RAMP * float(21 + std::clamp(int(record->Height), 0, 4));
							} else if (front && base == int(IsometricTileTypeClass::HalfCliffSet)) {
								ramp_flags = TERRAIN_FLAG_RAMP * float(26 + std::clamp(int(record->Height), 0, 2));
							}
						}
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
						uint8_t const temperate_shore = (!view.SnowTheatre && _WaterOn && !_SheetsOn && (wlook_pre == int(GpuWaterLook::SHORE_CODE) || (wlook_pre >= 37 && wlook_pre <= 44) || water_rock_cell))
							? uint8_t((wlook_pre >= 37 && wlook_pre <= 44) ? 2 : 1)
							: 0;

						if (_SheetsOn) {
							// Also for a cell beside the view: the light on the slopes in it asks for its height.
							// Type 4 marks engineered harbor docks/quays/seawalls (shore_bank.sh keeps their straight edges calm).
							bool const over_in_main_atlas = over != nullptr && !over->Pinned1x;
							int const bank_type = (view.SnowTheatre || !own_tile || record->RampType != 0 || !(diamond_seen || bank_seen)) ? 0
								: Is_Sheltered_Dock_Tile(*cellptr) ? 4
								: (sheet_water && over_in_main_atlas) ? 3 : ((over != nullptr && (over->OnWater || sheet_water)) || (over == nullptr && (tile_water || cellptr->Land_Type() == LAND_WATER))) ? 2 : 1;
							Lat_Set_Rise(cell.X, cell.Y, int(cellptr->Height), int(record->RampType), lat_box,
								bank_type, bank_type == 3 ? over->Entry.X : 0, bank_type == 3 ? over->Entry.Y + TILE_H : 0);
							lat_written = true;
						}
						if (_SheetsOn && diamond_seen) {
							if (over != nullptr && over->Pinned1x && _SheetViewDensity > 1) {
								stats.TerrainCoarse++;
							} else if (over == nullptr && pick.Picture >= 0) {
								stats.TerrainCoarse++;
							}
						}
						TileCacheEntry dentry = (over != nullptr) ? over->Entry : TileCacheEntry();
						bool drew_soft_mesh = false;
						if (diamond_seen && (over != nullptr || Ensure_Tile_In_Atlas(false, record, dentry, band, temperate_shore))) {
							if (slope_blend) {
								int const scls = (drawn_class != GROUND_NONE) ? drawn_class : int(GROUND_CLEAR);
								int const sgrp = (lat_group_walk != LatBlend::NONE) ? lat_group_walk : int(LatBlend::CLEAR);
								Lat_Set_Slope_Cell(cell.X, cell.Y, slope_light.X, slope_light.Y, slope_light.Top, scls, lat_box, sgrp);
								lat_written = true;
							} else if (_LatOn && !_SheetsOn && own_tile && _LatCover.Open(cell.X, cell.Y) && lat_group_walk != LatBlend::NONE) {
								int const lclass = (drawn_class != GROUND_NONE) ? drawn_class : Kind_Class(kind, band, ittype, subtile, view.SnowTheatre, int(cellptr->ITType), view.ClearGrass);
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
							double diamond_code = water_code;
							if (water_rock_cell) {
								diamond_code = water_code - float(wlook_pre) + GpuWaterLook::WATER_ROCK_CODE;
								if (_ReflectOn && own_tile) {
									++rock_cells;
									Mark_Blocks(_RockBlocks, (band != nullptr) ? &band->RockMarks : nullptr, drawpoint.X - 8, drawpoint.Y - 8,
										drawpoint.X + ISO_TILE_PIXEL_W + 8, drawpoint.Y + ISO_TILE_PIXEL_H + GpuWaterLook::REFLECT_ROCK_REACH);
								}
							}
							int const dkind = int(diamond_code) & 63;
							bool const water_diamond = Kind_Uses_Water_Shader(dkind) || surf_land;
							if (water_diamond) {
								water_tiles = true;
							}
							float const rock_face_flag = (rock_cliff && !water_diamond && !crystal_cliff) ? TERRAIN_FLAG_ROCK_FACE : 0.0f;
							// The integer flags are rounded by the shader. The low quarter carries water depth.
							float const flood = flood_level > 0.0f && BadlandsFlood::Is_Channel_Cell(cell) ? flood_level * 0.25f : 0.0f;
							bool const want_soft_mesh = (flood == 0.0f && _SoftTerrainOn && !_SheetsOn && over == nullptr && own_tile && !compare_frame && _ColourMode == 1
								&& !water_diamond && !tile_water && !tile_shore && !water_rock_cell && !paved && !crystal_cliff && !water_piece && !rock_cliff
								&& _SoftState.Cell_Wants_Mesh(cell.X, cell.Y));
							TileCacheEntry mesh_entry = dentry;
							int mesh_box_top = 0;
							bool use_soft_mesh = want_soft_mesh;
							if (want_soft_mesh && record->RampType != 0) {
								if (!Ensure_Soft_Slope_In_Atlas(record, mesh_entry, mesh_box_top, band)) {
									if (band != nullptr && band->Bailed) {
										band->Defer_Cell(iy, ix);
										cell += Cell(1, -1);
										continue;
									}
									use_soft_mesh = false;
								}
							}
							if (use_soft_mesh) {
								float const mesh_kind = float(int(diamond_code) & 63);
								float const box_top_flag = float(std::clamp(mesh_box_top, 0, 63)) * 16384.0f;
								Emit_Soft_Mesh(cell, pixel, mesh_entry, lut_x, lut_y, shade, mesh_kind, ramp_flags + edge_flags + box_top_flag, band);
								if (record->RampType == 0 && (dkind == int(GpuGroundLook::KIND_FIRST) + int(GROUND_GREEN) || dkind == int(GpuGroundLook::KIND_FIRST) + int(GROUND_LAT_GREEN))) {
									float dh_c = 0.0f, hx_c = 0.0f, hy_c = 0.0f;
									_SoftState.Sample_Delta_And_Residual_Grad(float(cell.X) + 0.5f, float(cell.Y) + 0.5f, dh_c, hx_c, hy_c);
									TerrainInstance ginst = {
										float(drawpoint.X), float(drawpoint.Y) - dh_c * float(LEVEL_PIXEL_H_1), float(TILE_W), float(TILE_H),
										float(dentry.X), float(dentry.Y), lut_x, lut_y,
										base_depth, GpuField::Code_Shade(diamond_code, shade), TERRAIN_FLAG_USE_Z + ramp_flags + edge_flags, GpuField::Code_Cell(diamond_code)
									};
									((band != nullptr) ? band->GrassInsts : _SoftGrassInstances).push_back(ginst);
								}
								drew_soft_mesh = true;
								stats.Tiles++;
								if (shade <= 0.0f) {
									stats.ZeroShade++;
								}
							} else {
								TerrainInstance inst = {
									float(drawpoint.X), float(diamond_y), float(TILE_W), float(TILE_H),
									float(dentry.X), float(dentry.Y), lut_x, lut_y,
									base_depth, GpuField::Code_Shade(diamond_code, shade + rock_face_flag + mountain_flag, (over != nullptr && over->Lit) ? 1 + Light_Ends(pick, *cellptr, set) : 0),
									(use_z ? TERRAIN_FLAG_USE_Z : 0.0f) + ramp_flags + edge_flags - TERRAIN_FLAG_LIFT * float(drop) + flood, GpuField::Code_Cell(diamond_code, Picture_Motion(over, rel_cell))
								};
								if (old_ice != nullptr && over != nullptr && !over->Lit && old_ice->Pinned1x == over->Pinned1x) {
									// Ice carries no lamps. Its light byte gives the blend, negative slot coordinates carry
									// the previous diamond in the low twelve bits and the palette slot above them.
									inst.LutX = -1.0f - float(old_ice->Entry.X + 4096 * (drawer_slot % LUT_SLOTS_PER_ROW));
									inst.LutY = -1.0f - float(old_ice->Entry.Y + 4096 * (drawer_slot / LUT_SLOTS_PER_ROW));
									inst.Shade += GpuField::LIGHT_SCALE * std::round(255.0f * ice_share);
								}
								Emit_Terrain(inst, use_z, water_diamond, band, false, over != nullptr && over->Pinned1x);
								stats.Tiles++;
								if (shade <= 0.0f) {
									stats.ZeroShade++;
								}
							}
						} else if (diamond_seen) {
							Note_Tile_Skip(TILE_SKIP_ATLAS, cell, band);
						}

						bool const skip_soft_extra = drew_soft_mesh && record->RampType != 0;
						bool const water_face = world_view && !compare_frame && Cliff3D::Water_Face(*cellptr);
						int const ex = record->ExtraX - record->X + drawpoint.X;
						int const ey = record->ExtraY - record->Y + drawpoint.Y + foot_y;
						if (bridge_model) {
							has_bridges = true;
						}
						if (record->IsHasExtraData && approach == 0 && (!modelled || setback != 0.0f) && !skip_soft_extra && !water_face && (!_SheetsOn || In_View(view, ex, ey, record->ExtraWidth, record->ExtraHeight))
							&& (compare_frame || !Bank_Under_Low_Bridge(*cellptr, *tileptr))) {
							SheetPlace const * const raised = Sheet_Tile(true, upright, record, set->Pixel_Height(), Paved_Road_End_Tile(int(cellptr->ITType)), band);
							TileCacheEntry eentry = (raised != nullptr) ? raised->Entry : TileCacheEntry();
							if (raised != nullptr || (!modelled && Ensure_Tile_In_Atlas(true, record, eentry, band, 0, set->Pixel_Height(), Paved_Road_End_Tile(int(cellptr->ITType))))) {
								bool const bridge_piece = (IsometricTileTypeClass::BridgeSet != ISOTILE_INVALID && cellptr->Is_Tile_Bridge())
									|| (IsometricTileTypeClass::TrainBridgeSet != ISOTILE_INVALID && cellptr->Is_Tile_Train_Bridge()) || cellptr->Is_Tile_Narrow_Bridge();
								if (bridge_piece) {
									has_bridges = true;
								}
								// The image over a diamond of plain or natural ground takes that ground's tint with it; a bridge head's keeps its own kind (no face shade).
								double extra_code = bridge_piece ? cell_code + GpuGroundLook::BRIDGE_PIECE_CODE
									: ((toned && !crystal_cliff) ? tone_code : cell_code + (crystal_cliff ? GpuGroundLook::CRYSTAL_CLIFF_CODE : 0.0f));
								Cell const xc = own_tile ? cell : cellptr->CellID;
								bool extra_has_water = false;
								if (!crystal_cliff && tile_shore && !_SheetsOn && Water_Extra_Cell(*cellptr, xc, tile_fall, true)) {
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
								if (_WaterOn && raised != nullptr && raised->WaterRamp != 0) {
									// Water that runs down a slope: its ground map lies below its picture, and it takes the waves and the mirror image of a shore.
									extra_code = GpuField::Cell_Code(std::clamp(int(xc.X), 0, FIELD_N - 1), std::clamp(int(xc.Y), 0, FIELD_N - 1)) + GpuWaterLook::SHORE_CODE;
								} else if (extra_has_water) {
									/*
									 * Standing in water: its water at the water's level takes the water layers. A water piece's image
									 * (fallshade, Water_Piece_Tile) keeps its surface kind and the open ends of its run in the same code.
									 */
									double const xcell = GpuField::Cell_Code(std::clamp(int(xc.X), 0, FIELD_N - 1), std::clamp(int(xc.Y), 0, FIELD_N - 1));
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
								} else if (!bridge_piece && !crystal_cliff && IsometricTileTypeClass::MountainSet != ISOTILE_INVALID) {
									int const mountain_place = int(cellptr->ITType) - int(IsometricTileTypeClass::MountainSet);
									if (mountain_place >= 48 && mountain_place < IsometricTileTypeClass::MountainCount) {
										extra_code = GpuField::Cell_Code(std::clamp(int(xc.X), 0, FIELD_N - 1), std::clamp(int(xc.Y), 0, FIELD_N - 1))
											+ GpuGroundLook::PEAK_STRIP_KIND;
									}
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
									base_depth + setback, GpuField::Code_Shade(extra_code, shade + mountain_flag, (raised != nullptr && raised->Lit) ? 1 : 0),
									(use_z ? TERRAIN_FLAG_USE_Z : 0.0f) + TERRAIN_FLAG_EXTRA + edge_flags + ((slope_blend || _SheetsOn) ? ramp_flags : 0.0f), GpuField::Code_Cell(extra_code, Picture_Motion(raised, xc))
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
					if (_SheetsOn) {
						Lat_Set_Rise(cell.X, cell.Y, -1, 0, lat_box);
					} else {
						Lat_Set_Cell(cell.X, cell.Y, 0, 0, 0, false, lat_box);
					}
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
	size_t next = 0;
	auto append = [&](size_t end) {
		while (at < end) {
			TerrainRun const & run = band.Runs[next];
			size_t const limit = size_t(run.Start) + run.Count;
			size_t const stop = std::min(end, limit);
			auto & dest = run.Water ? (run.Pinned1x ? _TerrainWaterPinnedInstances : _TerrainWaterInstances) : _TerrainInstances;
			if (!run.Water) {
				Append_Terrain_Run(_TerrainRuns, run.UseZ, false, uint32_t(dest.size()), uint32_t(stop - at), run.ReadOnlyDepth, run.Pinned1x);
			}
			dest.insert(dest.end(), band.Instances.begin() + at, band.Instances.begin() + stop);
			at = stop;
			if (at == limit) {
				++next;
			}
		}
	};
	for (TerrainBand::Later const & later : band.Deferred) {
		append(later.At);
		Terrain_Walk_Rows(walk, later.Row, later.Row + 1, later.Ix, nullptr);
	}
	append(band.Instances.size());
	if (!band.MeshVerts.empty()) {
		_SoftMeshVerts.insert(_SoftMeshVerts.end(), band.MeshVerts.begin(), band.MeshVerts.end());
	}
	if (!band.GrassInsts.empty()) {
		_SoftGrassInstances.insert(_SoftGrassInstances.end(), band.GrassInsts.begin(), band.GrassInsts.end());
	}

	_Stats.Tiles += band.Stats.Tiles;
	_Stats.Extras += band.Stats.Extras;
	_Stats.ZeroShade += band.Stats.ZeroShade;
	_Stats.TerrainCoarse += band.Stats.TerrainCoarse;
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
	int const parts = banded ? RenderJobs::Parts_For(ycount, 8, 3) : 1;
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
	{
		FrameProf::Scope prof_rj(FrameProf::S_Render_Jobs);
		RenderJobs::Run(parts, [&](int part) {
			Terrain_Walk_Rows(walk, RenderJobs::Band_Begin(ycount, parts, part), RenderJobs::Band_Begin(ycount, parts, part + 1), 0, &bands[size_t(part)]);
		});
	}
	// Noted before any band's left cells are walked: those may empty a page to make room.
	for (int part = 0; part < parts; ++part) {
		for (SheetPlace * const place : bands[size_t(part)].SheetPlaces) {
			Sheet_Note_Seen(*place);
		}
	}
	size_t extra_mesh = 0;
	for (int part = 0; part < parts; ++part) {
		extra_mesh += bands[size_t(part)].MeshVerts.size();
	}
	if (extra_mesh > 0) {
		_SoftMeshVerts.reserve(_SoftMeshVerts.size() + extra_mesh);
	}
	for (int part = 0; part < parts; ++part) {
		Terrain_Commit_Band(walk, bands[size_t(part)]);
	}
}


static void Terrain_Prepare_Finish(GpuTerrainView const & view, bool world_view, bool compare_frame, bool targets_ok, bool tile_atlas_was_full)
{
	if (world_view && !compare_frame && _ColourMode == 1) {
		Emit_Cliff_Ghosts(view, false);
	}
	Splice_Cliff_Backfill();
	Append_Water_Runs();
	if (world_view && !compare_frame && _ColourMode == 1) {
		Emit_Cliff_Ghosts(view, true);
	}
	if (_SheetsOn) {
		Sheets_Read_For_Zoom(view);
		Sheets_Upload();
		MemStats::Ram[MemStats::READ_AHEAD].store(int64_t(_SheetReadAhead.Bytes_Held()), std::memory_order_relaxed);
		if (_Stats.TerrainCoarse > 0u) {
			FrameProf::Add(FrameProf::S_V_Terrain_Coarse, double(_Stats.TerrainCoarse));
		}
	}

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

	if (_SheetsOn && _SheetPacked && _PreparedForView && (_PrepareSerial - _SheetWorkerLogSerial) >= 120u) {
		double const dt_s = FrameProf::Ms_Since(_SheetWorkerLogAt) * 0.001;
		uint64_t const now_unpacked = _SheetReadAhead.Bytes_Worker_Unpacked();
		uint64_t const delta_bytes = (now_unpacked >= _SheetWorkerUnpackedLogged) ? (now_unpacked - _SheetWorkerUnpackedLogged) : 0u;
		double const mbs = (dt_s > 0.001) ? (double(delta_bytes) / (1024.0 * 1024.0) / dt_s) : 0.0;
		uint32_t const delta_req = _SheetAheadRequests - _SheetAheadRequestsLogged;
		int in_view = 0;
		for (int i = 0; i < _SheetPages; ++i) {
			in_view += (_SheetPageUse[i] == _PrepareSerial) ? 1 : 0;
		}
		DebugString("[HDTERRAIN_WORKERS] frame=%d zoom=%.2f density=%d pages=%d/%d ahead_req=%u unpacked_mb=%.1f worker_mbs=%.2f\n",
			view.FrameNumber, Camera_Zoom(), _SheetDensity.Now(), in_view, _SheetPages, delta_req,
			double(_SheetReadAhead.Bytes_Unpacked()) / (1024.0 * 1024.0), mbs);
		_SheetWorkerUnpackedLogged = now_unpacked;
		_SheetAheadRequestsLogged = _SheetAheadRequests;
		_SheetWorkerLogSerial = _PrepareSerial;
		_SheetWorkerLogAt = FrameProf::Now();
	}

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
	if (_SheetsOn) {
		int in_view = 0;
		for (int i = 0; i < _SheetPages; ++i) {
			in_view += (_SheetPageUse[i] == _PrepareSerial) ? 1 : 0;
		}
		DebugString("[HDTERRAIN] frame=%d %d ground sheets and %d pages (+%d pinned1x) of pictures take %d MB; at %dx the view's pictures lie on %d of %d pages (%d pool, %d/%d slots, %u evict, %d pinned, %u pin_hits) and would fill %d%%, %u pictures placed, %d of them coarse, %u pages emptied, %d MB %s ahead (packed=%d MB unpacked=%d MB worker_total=%d MB ahead_req=%u hits=%u main_ram=%u main_disk=%u half=%u)\n",
			view.FrameNumber, int(_SheetRefs.size()), _HdLayerCount, _Pinned1xLayers, int((int64_t(_HdLayerCount) * int64_t(HdTerrain::LAYER_BYTES) + _SheetCardBytes + _Pinned1xCardBytes) >> 20),
			_SheetDensity.Now(), in_view, _SheetPages, _BasePoolLayers, _BasePool.Occupied_Count(), _BasePool.Capacity(), _SheetPoolEvictions, int(_Pinned1xPlaces.size()), _SheetPinnedHits,
			int(100.0f * HdTerrain::Page_Share(_SheetAreaSeen, _HdLayerCount, _SheetDensity.Now())),
			_HdUploadedTiles, int(_SheetCoarse.size()), _SheetPagesEmptied, int(_SheetReadAhead.Bytes_Held() >> 20), _SheetPacked ? "held" : "read",
			int(_SheetReadAhead.Bytes_Packed() >> 20), int(_SheetReadAhead.Bytes_Unpacked() >> 20),
			int(_SheetReadAhead.Bytes_Worker_Unpacked() >> 20), _SheetAheadRequests,
			_SheetAheadHits, _SheetMainUnpackRam, _SheetMainUnpackDisk, _SheetHalfDensityDrops);
	}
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
	int const ycount = MapBounds::Walk_Rows(area.Height, TacticalMap->Cover_Rise());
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
		GpuSprite_Bake(_CurrentView.TactW, _CurrentView.TactH, _WorldSupersample);
		// The grass blades take this frame's diamonds, cells and trails now, while the game state they show is current.
		static_assert(sizeof(TerrainInstance) == 12 * sizeof(float), "gpugrass.cpp reads terrain instances as 12 floats");
		FrameProf::Scope prof_grass(FrameProf::S_Grass);
		GpuGrass_Prepare(reinterpret_cast<float const *>(_TerrainInstances.data()), uint32_t(_TerrainInstances.size()),
			_GroundOn && !_SheetsOn && Options.GrassBlades && !_PreparedCompareFrame && !_CurrentView.SnowTheatre,
			reinterpret_cast<float const *>(_SoftGrassInstances.data()), uint32_t(_SoftGrassInstances.size()));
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


void GpuTerrain_Submit_Shadow(uint16_t view_waves, uint16_t view_light, uint16_t view_world, uint16_t view_objects, uint16_t view_readback)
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

	int const ss = std::max(_WorldSupersample, 1);
	uint16_t const rt_w = uint16_t(_CurrentView.TactW * ss);
	uint16_t const rt_h = uint16_t(_CurrentView.TactH * ss);

	// 0. Displaced water: stepped before anything that draws water reads it.
	WaterDisp::Frame waves;
	waves.On = _WaterOn && _ColourMode == 1 && !_PreparedCompareFrame && Options.WaterDisplacement;
	waves.Clock = double(_WaterClock);
	waves.TactW = _CurrentView.TactW;
	waves.TactH = _CurrentView.TactH;
	waves.WideW = TacticalScreenRect.Width;
	waves.WideH = TacticalScreenRect.Height;
	waves.CornerX = float(_WaterTacX - _GvarCornerX);
	waves.CornerY = float(_WaterTacY - _GvarCornerY);
	waves.View = view_waves;
	WaterDisp::Submit(waves);

	// 1. Light pass: cleared to 127 (1.0), then one draw for the cells' shroud and fog and one
	// for the alpha shapes.
	bgfx::setViewFrameBuffer(view_light, _FbLight);
	bgfx::setViewRect(view_light, 0, 0, rt_w, rt_h);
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
	bgfx::setViewRect(view_world, 0, 0, rt_w, rt_h);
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
		int const lut_mode = true_colour ? 1 : 0;
		int const lut_h = std::max(HdTerrain::Lut_Rows_For_Bands(_PaletteLutBands[lut_mode]), LUT_ROWS_PER_SLOT);
		float const lut_params[4] = {
			1.0f / float(PALETTE_LUT_W),
			1.0f / float(lut_h),
			1.0f / float(TILE_ATLAS_W),
			1.0f / float(_TileAtlasRows)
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
		// u_waterSky (fs_gputerrain.sc): the hour's sky and sun colours over noon's, the art's tint,
		// the sun/moon arc directions, the shown viewport transform, and water light diffusion parameters (waterglint.h).
		WaterGlint::Look const & glint = _WaterView.Glint;
		float const sky_params[32] = {
			_WaterView.SkyRel[0], _WaterView.SkyRel[1], _WaterView.SkyRel[2], glint.Cover,
			_WaterView.SunRel[0], _WaterView.SunRel[1], _WaterView.SunRel[2], GpuWaterLook::SHEEN_SUN_SHARE,
			GpuWaterLook::PATH_GLINT * Dev_Look(DEVLOOK_WATER), GpuWaterLook::PATH_SHARP, std::clamp(_WaterView.LowSun, 0.0f, 1.0f), glint.PathStrength,
			art_tint[0], art_tint[1], art_tint[2], glint.Sparkle.Gain,
			glint.Sparkle.Dir[0], glint.Sparkle.Dir[1], glint.Sparkle.Dir[2], glint.Sparkle.Spread,
			glint.Path.Dir[0], glint.Path.Dir[1], glint.Path.Dir[2], glint.Path.Spread,
			_WaterView.ShownX, _WaterView.ShownY, 2.0f / std::max(_WaterView.ShownW, 1.0f), 2.0f / std::max(_WaterView.ShownH, 1.0f),
			GpuWaterLook::DIFF_STRENGTH * Dev_Look(DEVLOOK_WATER), WaterGlint::DIFF_FOV_Y, glint.SunUp, glint.MoonStrength
		};
		bool const field_ok = _WaterOn && bgfx::isValid(_WaterFieldTex);
		uint16_t disp_idx = bgfx::kInvalidHandle;
		float disp_params[4];
		bool const disp_ok = WaterDisp::Get(&disp_idx, disp_params);
		if (disp_ok) {
			disp_params[2] *= (0.38f / 0.75f);
			disp_params[3] *= (0.42f / 0.85f);
		}
		bgfx::TextureHandle const disp_tex = { disp_idx };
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
		RainLook::PaveProfile const pl = RainLook::Pave_Look(_WaterView.UrbanRain);
		float const pave_params[12] = {
			_PaveWet, _PaveRain, _WaterClock, GpuSurfaceLook::PAVE_MARK,
			pl.Darken, pl.Saturate, pl.Sheen, pl.FilmMin,
			GpuSurfaceLook::PAVE_PUDDLE_SCALE, pl.RainSheen, pl.RippleSheen, GpuSurfaceLook::PAVE_CODE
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
		bool const lat_ok = _LatDraw && cell_light_ok && (_SheetsOn || bgfx::isValid(_LatFieldTex));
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
		// The sun shadow on the ground and the cliff face normals in the G-buffer read the same fine height map, built from the
		// light pass's ground heights, in a true colour frame. One call a frame: each call uploads a band of a large map.
		bool const fine_ok = (_SunShadowState.On || _GeomRelief || _SoftTerrainOn) && true_colour && GpuLight_Get_Occluder_Texture(nullptr) && Sun_Fine_Upload(_SoftTerrainOn);
		bool const sun_ok = _SunShadowState.On && fine_ok;
		bool const face_ok = _GeomRelief && fine_ok;
		bool const soft_ok = _SoftTerrainOn && fine_ok && Soft_Grad_Upload();
		int const side_s = std::max(_SunGround.Side, 1);
		int const tex_rows = Sun_Tex_Rows(side_s, _SunFineTexSoft);
		float const grad_v = (soft_ok && _SunFineTexSoft) ? (float(2 * side_s * SunShadow::FINE + SUN_GUARD_ROWS) / float(tex_rows)) : 0.0f;
		float const soft_slope_gain = _CurrentView.SnowTheatre ? 0.22f : 0.26f;
		bool const cliff_ground_ao = Options.Cliffs3D && (sun_ok || face_ok || soft_ok) && bgfx::isValid(_SunFineTex);
		float const soft_params[4] = {
			soft_ok ? 1.0f : 0.0f,
			soft_ok ? soft_slope_gain : 0.0f,
			cliff_ground_ao ? 1.0f : 0.0f,
			grad_v
		};
		mat_ground[7] = face_ok ? ML::FACE_TILT : 0.0f;
		float sun_params[16];
		SunShadow::State sun_state = _SunShadowState;
		sun_state.On = sun_ok;
		SunShadow::Pack_Uniforms(sun_state, _SunGround.Side, true, sun_params, _SunGround.Marks);
		float const snow_shade = (Scen != nullptr && Scen->Theater == THEATER_SNOW) ? 1.0f : 0.0f;
		float const sun_page[4] = { float(SunShadow::FINE) / float(tex_rows), float(side_s * SunShadow::FINE + SUN_GUARD_ROWS) / float(tex_rows), snow_shade, _SunShadowState.Shelter };
		_SunOccReady = sun_ok && bgfx::isValid(_SunFineTex);
		if (_SunOccReady) {
			std::copy(sun_params, sun_params + 16, _SunOccParams);
			std::copy(sun_page, sun_page + 4, _SunOccPage);
		}
		float ramp_params[21 * 4];
		for (int r = 0; r < 21; ++r) {
			for (int c = 0; c < 4; ++c) {
				// The sheets lie on the double ramps (17 to 20) as well, which count as flat for everything else.
				ramp_params[r * 4 + c] = _SheetsOn ? float(RampCorners::Levels[r][c]) : ML::RAMP_CORNERS[r][c];
			}
		}

		float sheet_params[SHEET_PARAMS * 4];
		float motion_params[MotionMap::PARAM_ROWS * 4];
		float growth_params[GrowthLight::PARAM_ROWS * 4];
		float surf_params[WaterSurf::PARAM_ROWS * 4];
		if (_SheetsOn) {
			Sheets_Fill_Params(sheet_params);
			MotionMap::Fill_Params(RenderInterp::Game_Seconds(), _GroundStorm, motion_params);
			GrowthLight::Fill_Params(GpuTerrain_Growth_Light(), (Options.DetailLevel != 0 && Dev_Look(DEVLOOK_WEATHER) > 0.0f) ? 1.0f : 0.0f, RenderInterp::Game_Seconds(), growth_params);
			WaterSurf::Fill_Params((_SurfOn && !_SurfField.empty()) ? 1.0f : 0.0f, surf_params);
		}
		float const still_look = _StillOn ? Dev_Look(DEVLOOK_WATER) : 0.0f;
		float const still_params[8] = {
			GpuWaterLook::STILL_SKY * still_look, GpuWaterLook::STILL_CLOUD * still_look, GpuWaterLook::STILL_CLOUD_SCALE, GpuWaterLook::STILL_CLOUD_SPEED,
			GpuWaterLook::STILL_RING_SHADE * still_look, GpuWaterLook::STILL_RING_SHEEN * still_look, _StillOn ? 1.0f : 0.0f, GpuWaterLook::STILL_RING_SOFT
		};
		float const cam_zoom = std::max(Camera_Zoom(), 1.0f);
		float relief_params[HdTerrain::ROLE_COUNT * 4];
		Sheets_Fill_Relief(cam_zoom, relief_params);

		auto bind_terrain_common = [&](bool pinned_1x) {
			bool const use_pinned = pinned_1x && _SheetsOn && bgfx::isValid(_Pinned1xAtlas) && bgfx::isValid(_Pinned1xTileAtlas);
			bgfx::setUniform(_TerrainParams, terrain_params);
			if (use_pinned) {
				float const pinned_lut[4] = { lut_params[0], lut_params[1], 1.0f / float(_Pinned1xRg8W), 1.0f / float(_Pinned1xRg8H) };
				bgfx::setUniform(_LutParams, pinned_lut);
			} else {
				bgfx::setUniform(_LutParams, lut_params);
			}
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
			if (_SheetsOn) {
				bgfx::setTexture(11, _SheetNoiseSampler, _SheetNoiseTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
				bgfx::setUniform(_StillParams, still_params, 2);
				bgfx::setUniform(_SheetReliefParams, relief_params, HdTerrain::ROLE_COUNT);
				if (use_pinned) {
					float pinned_sheet_params[SHEET_PARAMS * 4];
					std::copy(std::begin(sheet_params), std::end(sheet_params), pinned_sheet_params);
					pinned_sheet_params[(HdTerrain::ROLE_COUNT + 4) * 4 + 3] = 1.0f;	// SHEET_LOOK(4).w: page density = 1x (2048px page side)
					pinned_sheet_params[(HdTerrain::ROLE_COUNT + 12) * 4 + 3] = 1.0f;	// SHEET_LOOK(12).w: view density = 1x (lod 0)
					bgfx::setUniform(_SheetParams, pinned_sheet_params, SHEET_PARAMS);
					float plants_off[3 * 4];
					std::copy(std::begin(_PlantsNow), std::end(_PlantsNow), plants_off);
					plants_off[7] = 0.0f;
					bgfx::setUniform(_PlantsParams, plants_off, 3);
				} else {
					bgfx::setUniform(_SheetParams, sheet_params, SHEET_PARAMS);
					bgfx::setUniform(_PlantsParams, _PlantsNow, 3);
				}
				bgfx::setUniform(_MotionParams, motion_params, MotionMap::PARAM_ROWS);
				bgfx::setUniform(_GrowthLightParams, growth_params, GrowthLight::PARAM_ROWS);
				bgfx::setUniform(_SurfParams, surf_params, WaterSurf::PARAM_ROWS);
			} else {
				bgfx::setTexture(11, _GvarDetailSampler, bgfx::isValid(_GvarDetailTex) ? _GvarDetailTex : _TileAtlas,
					bgfx::isValid(_GvarDetailTex) ? BGFX_SAMPLER_NONE : point_clamp);
			}
			bgfx::setTexture(0, _TileAtlasSampler, use_pinned ? _Pinned1xTileAtlas : _TileAtlas, point_clamp);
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
			bgfx::setUniform(_WaterDispParams, disp_params);
			bgfx::setTexture(7, _WaterDispSampler, disp_ok ? disp_tex : _TileAtlas, disp_ok ? BGFX_SAMPLER_NONE : point_clamp);	// Unread when off.
			if (_SheetsOn) {
				// The sheets take slots 5 and 10 (below): the ground field and the blend's field are in s_sheetNoise.
			} else if (tib_ok) {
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
			GpuField_Bind();
			bgfx::setTexture(8, _CellLightSampler, cell_light_ok ? _CellLightTex : _TileAtlas, point_clamp);
			bgfx::setTexture(9, _CellHeightSampler, (cell_light_ok || depth_ok) ? _CellHeightTex : _TileAtlas, point_clamp);
			bgfx::setUniform(_WaterDepthParams, wdepth_params, 2);
			bgfx::setUniform(_LatParams, lat_params, 6);
			bgfx::setUniform(_LatFringeParams, _LatFringe, 10);
			bgfx::setUniform(_SunShadowParams, sun_params, 4);
			bgfx::setUniform(_SoftTerrainParams, soft_params);
			bgfx::setUniform(_SunPageParams, sun_page);
			if (sun_ok || face_ok || soft_ok) {
				bgfx::setTexture(12, _SunOccSampler, _SunFineTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			} else {
				bgfx::setTexture(12, _SunOccSampler, _TileAtlas, point_clamp);	// Bound but unread (sun shadow off).
			}
			if (!_SheetsOn) {
				bgfx::setTexture(10, _LatFieldSampler, lat_ok ? _LatFieldTex : _TileAtlas, point_clamp);
			}
			bool const hd_ok = _SheetsOn || (_HdOn && true_colour && _HdAtlasHasHdTiles && bgfx::isValid(_HdTileAtlas));
			float hd_mip = 0.0f;
			if (cam_zoom <= 2.0f) {
				float const mt = std::clamp((cam_zoom - 1.2f) / 0.8f, 0.0f, 1.0f);
				float const ms = mt * mt * (3.0f - 2.0f * mt);
				hd_mip = 1.65f + (0.50f - 1.65f) * ms;
			} else {
				float const mt = std::clamp((cam_zoom - 2.0f) * 0.5f, 0.0f, 1.0f);
				hd_mip = 0.50f * (1.0f - mt);
			}
			AA3D::AnisoMode const aniso_mode = AA3D::Clamp_Aniso(AA3DOptions.AnisoMode);
			// Keep u_hdParams.z strictly unbiased for the < 1.15 stochastic relief gate in ground_sheets.sh;
			// the anisotropy mip-bias delta is passed separately in SHEET_LOOK(11).w for LOD sampling only.
			float const hd_params[4] = {
				hd_ok ? 1.0f : 0.0f,
				hd_ok ? float(_HdLayerCount) : 0.0f,
				hd_mip,
				float(ss)
			};
			float const hd_base_tint[4] = {
				cell_light_ok ? (_CellLightBase[0] / float(NORMAL_LIGHT)) : 1.0f,
				cell_light_ok ? (_CellLightBase[1] / float(NORMAL_LIGHT)) : 1.0f,
				cell_light_ok ? (_CellLightBase[2] / float(NORMAL_LIGHT)) : 1.0f,
				1.0f / float(std::max(_CellLightMidRow, 1))
			};
			bgfx::setUniform(_HdParams, hd_params);
			bgfx::setUniform(_HdBaseTintParams, hd_base_tint);
			if (hd_ok) {
				uint32_t hd_flags = _SheetsOn ? BGFX_SAMPLER_NONE : (BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
				if (AA3D::Hardware_Aniso_Enabled(aniso_mode)) {
					hd_flags |= BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC;
				}
				bgfx::setTexture(13, _HdTileAtlasSampler, use_pinned ? _Pinned1xAtlas : _HdTileAtlas, hd_flags);
				if (_SheetsOn) {
					bgfx::setTexture(5, _SheetColourSampler, _SheetColourTex, hd_flags);
					bgfx::setTexture(10, _SheetHeightSampler, _SheetHeightTex, hd_flags);
				}
			} else {
				bgfx::setTexture(13, _HdTileAtlasSampler, _HdTileDummy, point_clamp);
			}
			bgfx::setTexture(14, _LatWideSampler, lat_ok ? _LatWideTex : _TileAtlas, lat_ok ? (BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP) : point_clamp);
			bgfx::setTexture(15, _LatNoiseSampler, lat_ok ? _LatNoiseTex : _TileAtlas, lat_ok ? BGFX_SAMPLER_NONE : point_clamp);
			bgfx::setUniform(_LatPlainParams, _LatPlain, 30);
			bgfx::setUniform(_LatToneParams, lat_tone, 8);
		};

		auto submit_soft_mesh = [&]() {
			bgfx::ProgramHandle const mesh_prog = _CurrentView.SnowTheatre ? _TerrainMeshSnowProgram : _TerrainMeshProgram;
			if (_SoftMeshVerts.empty() || !bgfx::isValid(mesh_prog) || !bgfx::isValid(_SoftMeshVb) || !bgfx::isValid(_SoftMeshIb)) {
				return;
			}
			uint32_t const total_verts = uint32_t(_SoftMeshVerts.size());
			uint32_t const total_cells = total_verts / uint32_t(SoftTerrain::VERTS_PER_CELL);
			if (total_cells == 0) {
				return;
			}
			bgfx::update(_SoftMeshVb, 0, bgfx::copy(_SoftMeshVerts.data(), uint32_t(total_verts * sizeof(SoftMeshVertex))));
			uint64_t mstate = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL;
			if (_WaterOn || _PaveWet > 0.0f || bgfx::isValid(_FbWorldGeom)) {
				mstate |= BGFX_STATE_WRITE_A;
			}
			for (uint32_t cell_off = 0; cell_off < total_cells; cell_off += SOFT_MESH_BATCH_CELLS) {
				uint32_t const batch_cells = std::min(SOFT_MESH_BATCH_CELLS, total_cells - cell_off);
				bgfx::setState(mstate);
				bind_terrain_common(false);
				bgfx::setVertexBuffer(0, _SoftMeshVb, cell_off * uint32_t(SoftTerrain::VERTS_PER_CELL), batch_cells * uint32_t(SoftTerrain::VERTS_PER_CELL));
				bgfx::setIndexBuffer(_SoftMeshIb, 0, batch_cells * uint32_t(SoftTerrain::INDICES_PER_CELL));
				bgfx::submit(view_world, mesh_prog);
			}
		};

		bool mesh_submitted = false;
		for (TerrainRun const & run : _TerrainRuns) {
			if (!mesh_submitted && (run.Water || run.ReadOnlyDepth)) {
				submit_soft_mesh();
				mesh_submitted = true;
			}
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
				state |= BGFX_STATE_DEPTH_TEST_LEQUAL;
				if (!run.ReadOnlyDepth) {
					state |= BGFX_STATE_WRITE_Z;
				}
			}
			bgfx::setState(state);
			bind_terrain_common(run.Pinned1x);
			bgfx::setVertexBuffer(0, _QuadVb);
			bgfx::setIndexBuffer(_QuadIb);
			bgfx::setInstanceDataBuffer(_TerrainInstBuffer, run.Start, run.Count);
			bgfx::ProgramHandle terrain_prog = _TerrainProgram;
			if (_SheetsOn) {
				bool const land_only = !run.Water && (run.UseZ || !_VisibleWaterTiles);
				if (_CurrentView.SnowTheatre && bgfx::isValid(_TerrainSheetsSnowProgram)) {
					terrain_prog = (land_only && bgfx::isValid(_TerrainSheetsSnowLandProgram)) ? _TerrainSheetsSnowLandProgram : _TerrainSheetsSnowProgram;
				} else {
					terrain_prog = (land_only && bgfx::isValid(_TerrainSheetsLandProgram)) ? _TerrainSheetsLandProgram : _TerrainSheetsProgram;
				}
			} else if (_CurrentView.SnowTheatre) {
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
		if (!mesh_submitted) {
			submit_soft_mesh();
		}

		// 2b. Grass blades (gpugrass.h): first in the object view, so every sprite is drawn over them by depth. Ground of sheets has its own.
		if (true_colour && !_SheetsOn && ground_params[6] > 0.5f && ground_params[7] > 0.5f) {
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
	GpuSprite_Submit(view_objects, view_readback, _FbWorld.idx, _RtWorldColor.idx, _RtLight.idx, _BandRemapTex.idx, _CurrentView.TactW, _CurrentView.TactH, proj, ss);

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

// The ground sheets are drawn on the plain tiles: with them no cell has the smoothed mesh, and nothing may stand on it.
bool GpuTerrain_Soft_Mesh_Active(void)
{
	return _SoftTerrainOn && !_SheetsOn && _SoftState.W > 0 && _SoftState.H > 0;
}

bool GpuTerrain_Soft_Cell_Meshed(int cell_x, int cell_y)
{
	return GpuTerrain_Soft_Mesh_Active() && _SoftState.Cell_Wants_Mesh(cell_x, cell_y);
}

float GpuTerrain_Soft_Delta_Levels(int lepton_x, int lepton_y)
{
	if (!GpuTerrain_Soft_Mesh_Active()) {
		return 0.0f;
	}
	float const fx = float(lepton_x) / float(CELL_LEPTON_W);
	float const fy = float(lepton_y) / float(CELL_LEPTON_H);
	float dh, dhx, dhy;
	_SoftState.Sample_Delta_And_Residual_Grad(fx, fy, dh, dhx, dhy);
	return dh;
}

float GpuTerrain_Soft_Levels(int lepton_x, int lepton_y)
{
	float levels, dhx, dhy;
	_SoftState.Eval_Cell(lepton_x >> 8, lepton_y >> 8, float(lepton_x & 0xFF) / float(CELL_LEPTON_W), float(lepton_y & 0xFF) / float(CELL_LEPTON_H), levels, dhx, dhy);
	return levels;
}

void GpuTerrain_Soft_Cell_Levels(int cell_x, int cell_y, float levels[SoftTerrain::VERTS_PER_CELL])
{
	_SoftState.Eval_Cell_Heights_5x5(cell_x, cell_y, levels);
}

bool GpuTerrain_Soft_Residual_Grad(int lepton_x, int lepton_y, float & out_dhx, float & out_dhy)
{
	out_dhx = 0.0f;
	out_dhy = 0.0f;
	if (!GpuTerrain_Soft_Mesh_Active()) {
		return false;
	}
	float const fx = float(lepton_x) / float(CELL_LEPTON_W);
	float const fy = float(lepton_y) / float(CELL_LEPTON_H);
	float dh;
	_SoftState.Sample_Delta_And_Residual_Grad(fx, fy, dh, out_dhx, out_dhy);
	return true;
}


void GpuTerrain_Note_Shroud(ShroudSync::Tracker const & tracker, Rect const & view_rect, bool legacy_walk)
{
	int const n = FIELD_N;
	if (_TibFull || _TibMapped.size() != size_t(n) * n) return;
	auto const note_cell = [&](int x, int y) {
		if (x < 0 || y < 0 || x >= n || y >= n || _TibRevealDue[size_t(y)]) return;
		Cell const c(x, y);
		if (!Map.Is_Valid(c)) return;
		uint8_t const mapped = Cell_Apparent_Mapped_Bits(c, Map[c]);
		if (mapped != (_TibMapped[size_t(y) * n + x] & 3u)) _TibRevealDue[size_t(y)] = 1;
	};
	auto const in_local = [](int x, int y, bool height_aware) {
		return Map.In_Local_Radar(Cell(x, y), height_aware);
	};
	ShroudSync::Plan plan = ShroudSync::Plan::Full;
	if (!legacy_walk && TacticalMap != nullptr) {
		ShroudSync::View const view = {
			TacticalMap->TacPixelX, TacticalMap->TacPixelY, view_rect.X, view_rect.Y, view_rect.Width, view_rect.Height,
			Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height, Map.PlayRect.Width, TacticalRect.Y
		};
		plan = tracker.Plan_For(view);
	}
	if (plan == ShroudSync::Plan::Skip) {
		return;
	}
	if (plan == ShroudSync::Plan::Cells || plan == ShroudSync::Plan::Moved) {
		for (uint32_t key : tracker.Dirty_Cells()) {
			Tiberium3D::For_Each_Shroud_Dependent(
				ShroudSync::Tracker::Unpack_X(key),
				ShroudSync::Tracker::Unpack_Y(key),
				n, in_local, note_cell);
		}
		if (plan == ShroudSync::Plan::Cells) {
			return;
		}
	}
	// On Plan::Moved / Plan::Full (scroll, TerrainWatch crater/bridge edits, Spy Satellite/Reveal Map,
	// or legacy shroud-walk), scan cells in the current tactical view (padded SE for elevation) and
	// mark ONLY rows whose apparent mapped/fog flags actually changed.
	if (TacticalMap == nullptr || view_rect.Width <= 0 || view_rect.Height <= 0) {
		return;
	}
	Point2D const origin(TacticalMap->TacPixelX, TacticalMap->TacPixelY);
	Point2D const corners[4] = {
		origin,
		origin + Point2D(view_rect.Width, 0),
		origin + Point2D(0, view_rect.Height),
		origin + Point2D(view_rect.Width, view_rect.Height)
	};
	int x0 = n, y0 = n, x1 = -1, y1 = -1;
	for (Point2D const & pt : corners) {
		Cell const cell = TacticalMap->Pixel_To_Coord_Absolute(pt).As_Cell();
		x0 = std::min(x0, int(cell.X));
		y0 = std::min(y0, int(cell.Y));
		x1 = std::max(x1, int(cell.X));
		y1 = std::max(y1, int(cell.Y));
	}
	x0 = std::clamp(x0 - 6, 0, n - 1);
	y0 = std::clamp(y0 - 6, 0, n - 1);
	x1 = std::clamp(x1 + ShroudProxy::MAX_STEPS, 0, n - 1);
	y1 = std::clamp(y1 + ShroudProxy::MAX_STEPS, 0, n - 1);
	for (int y = y0; y <= y1; ++y) {
		if (_TibRevealDue[size_t(y)]) continue;
		for (int x = x0; x <= x1; ++x) {
			Cell const c(x, y);
			if (!Map.Is_Valid(c)) continue;
			uint8_t const mapped = Cell_Apparent_Mapped_Bits(c, Map[c]);
			if (mapped != (_TibMapped[size_t(y) * n + x] & 3u)) {
				_TibRevealDue[size_t(y)] = 1;
				break;
			}
		}
	}
}


// The overlay pass precedes Tib_Update_Field. Only an empty, already explored cell can sprout.
// Bit 2 of _TibMapped records actual Tiberium overlays so empty GROUND_CRYSTAL/GROUND_SWAMP tiles still sprout cleanly.
bool GpuTerrain_Was_Open(int x, int y)
{
	int const n = FIELD_N;
	if (!_GroundOn) return true;
	if (_TibFull || x < 0 || y < 0 || x >= n || y >= n || _TibMapped.size() != size_t(n) * n) return false;
	size_t const i = size_t(y) * n + x;
	return (_TibMapped[i] & 1u) != 0u && (_TibMapped[i] & 4u) == 0u;
}


void TerrainLight::Set_Wall_Model(int x, int y, bool modeled)
{
	int const n = FIELD_N;
	if (x < 0 || y < 0 || x >= n || y >= n) return;
	if (_WallModels.size() != size_t(n) * n) _WallModels.assign(size_t(n) * n, 0);
	uint8_t & shown = _WallModels[size_t(y) * n + x];
	if (shown == uint8_t(modeled)) return;
	shown = uint8_t(modeled);
	_WallModelDirty[0] = std::min(_WallModelDirty[0], x);
	_WallModelDirty[1] = std::min(_WallModelDirty[1], y);
	_WallModelDirty[2] = std::max(_WallModelDirty[2], x + 1);
	_WallModelDirty[3] = std::max(_WallModelDirty[3], y + 1);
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

void GpuTerrain_Start_Read_Ahead(void)
{
}

uint32_t GpuTerrain_Sun_Height_Revision(void)
{
	return 0u;
}

uint32_t GpuTerrain_Ground_Change_Revision(void)
{
	return 0u;
}

void GpuTerrain_Prepare_Fps(FpsViewState const &, FpsFrustum const &, GpuTerrainView const &)
{
}

bool GpuTerrain_Get_Fps_Data(GpuFpsTerrainData &)
{
	return false;
}

void GpuTerrain_Drop_Fields(void)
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

void GpuTerrain_Sun_Deck(int, int, int, bool)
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

uint16_t * GpuTerrain_Sun_Relief(void)
{
	return nullptr;
}

void GpuTerrain_Sun_Ground_Changed(int, int, int, int)
{
}

bool GpuTerrain_Sun_Fine(SunShadow::Fine &)
{
	return false;
}

bool GpuTerrain_Get_Sun_Occ(uint16_t &, float (&)[16], float (&)[4])
{
	return false;
}

void GpuTerrain_Get_Ground_Tone(float (&tone)[4])
{
	tone[0] = 0.48f;
	tone[1] = 0.39f;
	tone[2] = 0.24f;
	tone[3] = 1.0f;
}

bool GpuTerrain_Want_Compare(int)
{
	return false;
}

void GpuTerrain_Capture_Cpu_Compare(int, Surface &)
{
}

void GpuTerrain_Submit_Shadow(uint16_t, uint16_t, uint16_t, uint16_t, uint16_t)
{
}

void GpuTerrain_End_Recording(void)
{
}

void GpuTerrain_On_Frame_End(uint32_t)
{
}

int GpuTerrain_Cliff_Stage(int, int)
{
	return(0);
}


bool GpuTerrain_World_View_Active(void)
{
	return false;
}

bool GpuTerrain_Get_World_Texture(uint16_t *, int *, int *)
{
	return false;
}


bool GpuTerrain_Bind_Effects(uint16_t)
{
	return false;
}


uint16_t GpuTerrain_World_Depth_Index(void)
{
	return UINT16_MAX;
}

int GpuTerrain_Get_World_Supersample(void)
{
	return 1;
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

void GpuTerrain_Note_Ice_Change(int, int, bool)
{
}

void GpuTerrain_Note_Ground_Change(int, int)
{
}

bool GpuTerrain_Pop_Occ_Dirty_Rows(int &, int &)
{
	return false;
}

void GpuTerrain_Note_Terrain_Edit(int, int, int, int, bool, bool)
{
}

bool GpuTerrain_Pop_Bridge_Edit(void)
{
	return false;
}

char const * GpuTerrain_Cell_Picture(int, int, int *, int *, int *)
{
	return nullptr;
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

bool GpuTerrain_Soft_Mesh_Active(void)
{
	return false;
}

bool GpuTerrain_Soft_Cell_Meshed(int, int)
{
	return false;
}

float GpuTerrain_Soft_Delta_Levels(int, int)
{
	return 0.0f;
}

float GpuTerrain_Soft_Levels(int, int)
{
	return 0.0f;
}

void GpuTerrain_Soft_Cell_Levels(int, int, float levels[25])
{
	for (int k = 0; k < 25; ++k) {
		levels[k] = 0.0f;
	}
}

bool GpuTerrain_Soft_Residual_Grad(int, int, float & out_dhx, float & out_dhy)
{
	out_dhx = 0.0f;
	out_dhy = 0.0f;
	return false;
}

#endif // OPENTS_GPU_TERRAIN
