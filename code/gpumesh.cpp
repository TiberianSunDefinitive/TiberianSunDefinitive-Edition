/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "gpumesh.h"
#include "aa3d.h"
#include "treemesh.h"
#include "observerzoom.h"

#include "bgfxbackend.h"
#include "bgfxhooks.h"
#include "dbgprint.h"
#include "digpose.h"
#include "frameprof.h"
#include "gamedirs.h"
#include "gpulight.h"
#include "gpumuzzle.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "renderjobs.h"
#include "gputerrain.h"
#include "memstats.h"
#include "meshbacks.h"
#include "meshbuilding.h"
#include "meshbuildup.h"
#include "meshcache.h"
#include "meshformat.h"
#include "meshpictures.h"
#include "meshshadow.h"
#include "meshwreck.h"
#include "projshadowmath.h"
#include "signsheet.h"
#include "soldieract.h"
#include "targetheap.h"
#include "tc32/tc_read_policy.hpp"
#include "tibmodels.h"
#include "tsmfile.h"
#include "waterline.h"
#include "zoomview.h"

#pragma push_macro("malloc")
#pragma push_macro("realloc")
#pragma push_macro("free")
#undef malloc
#undef realloc
#undef free
#include <bgfx/bgfx.h>
#include <bx/hash.h>
#include <bx/math.h>
#pragma pop_macro("free")
#pragma pop_macro("realloc")
#pragma pop_macro("malloc")

#include <algorithm>
#include <array>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <emmintrin.h>
#include <exception>
#include <future>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#pragma warning(push, 0)
#include "../thirdparty/bgfx.cmake/bimg/3rdparty/stb/stb_image.h"
#pragma warning(pop)

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE && __has_include(<dxil/vs_gpumesh.sc.bin.h>) && __has_include(<dxil/fs_gpumesh.sc.bin.h>) && __has_include(<dxil/fs_gpumesh_zoom.sc.bin.h>) \
	&& __has_include(<dxil/fs_gpumesh_tile.sc.bin.h>)
#include <dxbc/vs_gpumesh.sc.bin.h>
#include <dxil/vs_gpumesh.sc.bin.h>
#include <spirv/vs_gpumesh.sc.bin.h>
#include <dxbc/fs_gpumesh.sc.bin.h>
#include <dxil/fs_gpumesh.sc.bin.h>
#include <spirv/fs_gpumesh.sc.bin.h>
#include <dxbc/fs_gpumesh_zoom.sc.bin.h>
#include <dxil/fs_gpumesh_zoom.sc.bin.h>
#include <spirv/fs_gpumesh_zoom.sc.bin.h>
#include <dxbc/fs_gpumesh_tile.sc.bin.h>
#include <dxil/fs_gpumesh_tile.sc.bin.h>
#include <spirv/fs_gpumesh_tile.sc.bin.h>
#define OPENTS_GPU_MESH_SHADERS 1
#if __has_include(<dxil/vs_gpumesh_shadow.sc.bin.h>) && __has_include(<dxil/fs_gpumesh_shadow.sc.bin.h>)
#include <dxbc/vs_gpumesh_shadow.sc.bin.h>
#include <dxil/vs_gpumesh_shadow.sc.bin.h>
#include <spirv/vs_gpumesh_shadow.sc.bin.h>
#include <dxbc/fs_gpumesh_shadow.sc.bin.h>
#include <dxil/fs_gpumesh_shadow.sc.bin.h>
#include <spirv/fs_gpumesh_shadow.sc.bin.h>
#define OPENTS_GPU_MESH_SHADOW_SHADERS 1
#else
#define OPENTS_GPU_MESH_SHADOW_SHADERS 0
#endif
#else
#define OPENTS_GPU_MESH_SHADERS 0
#define OPENTS_GPU_MESH_SHADOW_SHADERS 0
#endif

extern float GpuSprite_Mesh_Outline(void);

namespace {

int const MAX_INSTANCES = 2048;
int const NODE_UNIFORM_VECS = 72;	// 24 nodes x 3 vec4 rows, or as many parts of a shadow, which share the array.
int const SHADOW_PARTS_MAX = NODE_UNIFORM_VECS / 3;
int const PARAM_UNIFORM_VECS = 29;
int const RAMP_UNIFORM_VECS = 16;
int const LAMPS_MAX = 96;			// The Nod heliport has 77. gpumesh_common.sh u_meshLamps.
int const LIGHT_UNIFORM_VECS = int(GpuMeshFormat::LIGHTS_MAX) / 4;
size_t const VRAM_BUDGET_BYTES = size_t(2048) << 20;
unsigned const EVICT_IDLE_FRAMES = 600u;
// Until it has not been drawn for so long, a plant's model goes after every idle one of the others: it is small, and a forest without it is pictures again.
unsigned const PLANT_IDLE_FRAMES = 18000u;
unsigned const AHEAD_IDLE_FRAMES = 300u;	// A model asked for ahead of its use throws out none that was asked for within so many.
unsigned const AHEAD_RETRY = 600u;	// Where it found no room it is read again after so many, or as soon as it is drawn.
size_t const AHEAD_WAITING = 16u;	// More files than that do not wait for something that is not in sight.
size_t const SPARE_WAITING = 2u;	// And nothing far from the view is asked for while so many do.
size_t const SPARE_BYTES = size_t(256) << 20;	// Stays free of models nothing near the view needs.
size_t const PRELOAD_SPARE_QUEUE_MAX = 32u;	// Max speculative models queued at scenario start before the 256 MB cap applies.
unsigned const WRECK_IDLE_FRAMES = 900u;	// Give idle building wrecks back when nothing has fallen or been hit for a while.
unsigned const PRESSURE_DRAWN_IDLE_FRAMES = 300u;
unsigned const PRESSURE_UNSEEN_IDLE_FRAMES = 60u;
int const MAX_IDLE_EVICT_PER_FRAME = 16;
int const PLANT_INSTANCES = 1024;	// On top of MAX_INSTANCES, for the woods of a map.

// u_meshParams[1].z (gpumesh_common.sh).
float const MESH_PASS_COLOUR = 0.0f;
float const MESH_PASS_DEPTH = 1.0f;
float const MESH_PASS_MATERIAL = 2.0f;
float const MESH_PASS_TILE = 3.0f;
float const MESH_PASS_ZOOM = 4.0f;
float const MESH_PASS_COVER = 5.0f;
float const MESH_PASS_SHADOW = 6.0f;
float const MESH_PASS_HEAL = 7.0f;
float const MESH_PASS_ALPHA_BACK = 8.0f;
float const MESH_PASS_BLACK = 9.0f;
float const MESH_PASS_CARD = 10.0f;
float const MESH_PASS_OUTLINE = 12.0f;
float const MESH_PASS_TERRAIN_DEPTH = 13.0f;
float const MESH_PASS_SENSOR_OUTLINE = 14.0f;

float const HEIGHT_PER_PX = 1.0f / 0.86602540f;		// Mesh units of height that raise a point by one pixel.
float const SHADOW_TOP_SHARE = 30.0f / 17.6f;	// The Titan's: of the turret joint's height; what is higher (whip antennas) casts no longer shadow.
float const SHADOW_TOP_AREA = 0.99f;	// The other rigs': as high as this share of the model's surface reaches.
float const FLAME_LENGTH = 14.0f;		// The Wolverine's muzzle flames, 1x px (GpuMuzzleFlash).
float const FLAME_RADIUS = 2.2f;

float const SHADOW_EDGE = 1.2f;		// Width of the shadow's edge, px.

float const REACH_SPARE = 6.0f;		// Added to a mesh's own reach: what the pose moves besides turning the joints, px.

float const NEAR_BIAS = 2.0f;		// GPU_VOXEL_DEPTH_NEAR (gpu_voxels.md section 10).
float const ZOOM_MIP_BIAS = -0.5f;	// The samples' mean filters the picture once more.
AA3D::AnisoMode _AnisoMode = AA3D::DEFAULT_ANISO_MODE;

uint32_t Mesh_Sampler_Flags(void)
{
	return BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP
		| (AA3D::Hardware_Aniso_Enabled(_AnisoMode) ? (BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC) : 0u);
}
int const ZOOM_SAMPLES = 4;
int const ZOOM_SAMPLES_CROWD = 2;	// With more than ZOOM_CROWD meshes in view.
int const ZOOM_CROWD = 48;
float const ZOOM_OFFSETS[ZOOM_SAMPLES][2] = { { -0.125f, -0.375f }, { 0.375f, -0.125f }, { -0.375f, 0.125f }, { 0.125f, 0.375f } };
float const ZOOM_OFFSETS_CROWD[ZOOM_SAMPLES_CROWD][2] = { { -0.25f, -0.25f }, { 0.25f, 0.25f } };
float const ZOOM_OFFSET_ALONE[2] = { 0.0f, 0.0f };	// The only sample, while the zoom moves.

float const SHADOW_FLOOR = 4.0f;		// Up to this height (mesh units) a building's part is a floor to the shadows that are laid on the ground.

/*
 * What the texture of the models' own pictures (GpuMesh_Submit_Tiles) can be, the best kind first: how many of its pixels one of the world has
 * a side, how many samples each of them, the bytes one takes with these, and the longest side. The last kind is for the pictures of cloaked
 * and digging machines alone.
 */
struct TileKind
{
	int Fine;
	int Samples;
	int Bytes;
	int Side;
};
TileKind const TILE_KINDS[4] = { { 2, 2, 26, 6144 }, { 2, 1, 10, 8192 }, { 1, 4, 46, 4096 }, { 1, 1, 8, 3072 } };
int const TILE_LARGEST = 1;			// What does not fit the first goes here: as many pixels, one sample each, more room.
int const TILE_COARSE = 2;			// The first with only as many pixels as the world.
int const TILE_PLAIN = 3;
int const TILE_SIDES[6] = { 1024, 2048, 3072, 4096, 6144, 8192 };
int const TILE_BETTER = 60;			// For so many presents a better kind has to fit before it is taken.
int const TILE_IDLE = 900;			// After so many without a picture the texture is given back.
float const RIM_REACH = 1.5f;		// How many mesh units before its neighbour a section's rim is whole, at one pixel of the world for one of the map.
int const TILE_MARGIN = 3;			// Pixels round what the measured points reach.
int const SIGHT_MARGIN = 2;			// Round all corners of a model: for a flag that waves and a belt that runs.

int const SUPPORT_POINTS = 26;		// Per part: its farthest vertices in as many directions, for the shadow's outline.
int const OUTLINE_POINTS = DigPose::Cut_Most(SUPPORT_POINTS);	// And of a part that the ground cuts.

// Rigid building backface culling and coplanar z-fighting tie-breaker constants.
// Each tier shifts the depth key nearer by 0.0045 key units (max 0.018 < 0.02), exceeding 1 LSB on
// D24S8/D32F in VIEW_WORLD and exceeding the 2/16777215 pass-2 offset in VIEW_ZOOM.
int const COPLANAR_TIERS = 5;
float const COPLANAR_BIAS_STEP = 0.0045f;
float const COPLANAR_DIST_MAX = 0.018f;
float const COPLANAR_NORMAL_DOT = 0.995f;
float const COPLANAR_OVERLAP_EPS = 1.0e-3f;
float const CULL_MAX_INVERTED_SHARE = 0.005f;
int64_t const COPLANAR_PAIR_BUDGET = 4000000;

struct GpuVertex
{
	float Pos[3];
	float Normal[3];
	float UvNode[3];	// u, v, float(node_idx).
	float Way[4];		// To this belt link's next place; 1 on the left belt, 0 on the right one. A building: only the last, its light's number and Assign_Coplanar_Bias.
};

// A piece of the model whose shadow has one outline: a node, or a share of a big one such as a hull with a gun on it.
struct ShadowPart
{
	int Node = 0;
	float Support[SUPPORT_POINTS][3] = {};
};

/*
 * What the measured points of a piece came to where its node stood so, and under that sun. Most of what is in view stands as it stood in the
 * last picture, and a street of the same house comes to the same: so it is worked out once for each way to stand.
 */
struct PartCast
{
	float Key[21];					// The node's three rows, and all else the outline comes from.
	float Outline[3][4];
	float Box[4];
};

struct PartReach
{
	float Rows[12];
	float Lo[3];					// Along the ground both ways as the shadow map has it, and up.
	float Hi[3];
	float Shift[2];					// GpuMeshShadow::Basis::ShadowShiftX and Y, of Quad; not a number before it was asked for.
	float Quad[4];
};

template<class T>
struct Kept
{
	static constexpr int PLACES = 4;
	T At[PLACES];
	int Count = 0;
	int Next = 0;

	T & Take(void)
	{
		T & at = At[Next];
		Next = (Next + 1) % PLACES;
		Count = std::min(Count + 1, PLACES);
		return at;
	}
};

struct PartKept
{
	Kept<PartCast> Cast;
	Kept<PartReach> Reach;
};

enum WreckState : uint8_t
{
	WRECK_NONE = 0,
	WRECK_QUEUED,
	WRECK_READY,
	WRECK_FAILED
};

struct LoadedMesh
{
	float WeaponTip[3] = {};
	int WeaponNode = -1;
	bool HasWeaponTip = false;
	bool IsSkinned = false;
	bool IsTree = false;
	bool Valid = false;
	unsigned RetryPicture = 0u;
	bool IsAhead = false;			// Not there yet, and nothing in the picture has asked for it (GpuMeshAsking).
	bool IsSpare = false;			// Queued only as low-priority SPARE speculation.
	bool IsSpeculative = false;		// Loaded on suspicion (AHEAD/SPARE); counts toward the unseen speculative cap until drawn.
	bool Drawn = false;				// Drawn on screen at least once.
	bool Settled = false;			// Its loading has ended, one way or the other.
	bool CanWreck = false;			// Standing building eligible for on-demand Cut_Wreck.
	bool WantWreck = false;			// Wreck requested while standing mesh was still loading.
	bool WantWreckUrgent = false;
	WreckState WreckStatus = WRECK_NONE;
	std::string DiskPath;			// Resolved .TSM path for lazy geometry-prefix wreck cutting.
	unsigned LastWreckPicture = 0u;
	std::chrono::steady_clock::time_point Asked = std::chrono::steady_clock::now();		// When the picture first wanted it.
	GpuMeshPose::RigKind Rig = GpuMeshPose::RIG_NONE;
	float SoleToe = 0.0f;			// TitanPoseInput::SoleToe and SoleHeel.
	float SoleHeel = 0.0f;
	uint32_t NodeCount = 0;
	uint32_t IndexCount = 0;
	int Parents[GpuMeshFormat::MAX_NODES];
	float Pivots[GpuMeshFormat::MAX_NODES][3];
	float RestPos[GpuMeshFormat::MAX_NODES][3] = {};
	std::string Names[GpuMeshFormat::MAX_NODES];
	uint32_t FacesFrom[GpuMeshFormat::MAX_NODES] = {};	// Where each node's faces begin and end among the indices.
	uint32_t FacesTo[GpuMeshFormat::MAX_NODES] = {};
	InfantryAnim3D::ClipSet InfantryClips;	// Optional baked .TSA clips for RIG_INFANTRY.
	GpuMeshBuildUp::Track BuildUp;		// Optional .TSB of a building body: the parts it goes up in.
	GpuMeshPose::VehicleParts Parts;	// Only a RIG_VEHICLE model's.
	GpuMeshPose::DeployRow const * Deploy = nullptr;	// Only of a machine that deploys, and where the nodes it asks for are.
	int DeployNode[GpuMeshPose::RIG_NODES_MAX] = {};
	std::vector<ShadowPart> Shadow;
	mutable std::vector<PartKept> ShadowKept;	// One for each of Shadow; none before it was drawn. Only one thread at a time has it: Settle_Casts.
	std::shared_ptr<GpuMeshWreck::Pieces const> Wreck;	// Only a building's: what it breaks into, with vertices of its own,
	std::vector<ShadowPart> WreckShadow;	// and the outline of each piece.
	std::vector<GpuMeshPose::NodeSpan> Spans;	// How far each node reaches,
	std::vector<GpuMeshPose::NodeSpan> WreckSpans;	// and each piece.
	uint32_t WreckIndexCount = 0;
	CreatureClip::Set Creature;		// Only an animal's: how its skin moves,
	std::vector<float> CreatureUv;	// each vertex's place on its maps,
	std::vector<std::vector<uint32_t>> CreatureParts;	// and the points of each piece of its shadow.
	std::vector<ShadowPart> FrontParts;		// Building front-cover extent including low skirts/pads (z < 1.5).
	float ShadowTop = 0.0f;			// Mesh units.
	float Reach = 0.0f;				// No pose brings a vertex farther than this from the draw point, tactical px.
	bool HasDetail = false;
	bool HasNight = false;
	bool CullBackfaces = false;		// Rigid building mesh with consistent outward CCW winding and no waving cloth/open overlays.
	size_t GeomBytes = 0u;			// 64 KB-aligned standing VB + IB bytes.
	size_t WreckBytes = 0u;			// 64 KB-aligned wreck VB + IB bytes.
	size_t SpeculativeBytes = 0u;	// Unique card bytes currently charged to _SpeculativeVramBytes.
	size_t VramBytes = 0u;			// Without its pictures, which others may share (_Pictures).
	unsigned LastUsedPicture = 0u;
	float BoundsLo[3] = {};
	float BoundsHi[3] = {};
	GpuMeshPose::RepairArm::SurfaceGrid Surface;
	float TexSize[2] = {};
	bgfx::VertexBufferHandle Vb = BGFX_INVALID_HANDLE;
	bgfx::IndexBufferHandle Ib = BGFX_INVALID_HANDLE;
	bgfx::VertexBufferHandle WreckVb = BGFX_INVALID_HANDLE;		// Only with Wreck.
	bgfx::IndexBufferHandle WreckIb = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle Albedo = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle Mask = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle Detail = BGFX_INVALID_HANDLE;	// Only with HasDetail.
	bgfx::TextureHandle Night = BGFX_INVALID_HANDLE;	// Only with HasNight.
};

struct DrawEntry
{
	LoadedMesh const * Mesh = nullptr;
	LoadedMesh const * Worn = nullptr;		// The model whose textures it wears, as a rule its own.
	GpuMeshInstance Inst;
	float Reveal[4] = {};
	bool RevealBuried = false;
	float Nodes[NODE_UNIFORM_VECS][4];
	float Shadow[NODE_UNIFORM_VECS][4];		// fs_gpumesh.sc Shadow_Distance.
	int ShadowParts = 0;
	bool Mapped = false;					// It is in this picture's shadow map.
	mutable int BaseSize[2] = { -1, 0 };	// The view BaseParams were worked out for: 0 not yet, -1 not one of _FrameDraws, for which nothing is kept.
	mutable float BaseParams[PARAM_UNIFORM_VECS][4];	// What u_meshParams has alike in all passes of one present.
	int Body = -1;							// An animal's, in _FrameBodies.
	uint32_t FacesFrom = 0u;				// The indices from the first to the last part that is shown; the same twice when there is none.
	uint32_t FacesTo = 0u;
	size_t FirstLamp = 0u;					// In _FrameLamps.
	int LampCount = 0;
	float Lights[LIGHT_UNIFORM_VECS][4] = {};	// u_meshLights.
	float ShadowBox[4] = {};				// Left, top, right, bottom from the point it is laid at.
	bool IsMeasured = false;				// By Settle_Casts: how far its pieces reach from the draw point (PartReach),
	bool HasReach = false;
	float ReachLo[3];
	float ReachHi[3];
	bool HasQuad = false;					// and a building's with the shadow on level ground, the map falling by QuadShift.
	float QuadShift[2];
	float Quad[4];
	size_t FirstCorner = 0u;				// Of the ground's faces it is laid on, three each, in _FrameFaces; none for one on a plane.
	uint32_t CornerCount = 0u;
	float Belts[2] = {};					// u_meshParams[12], [13] and [14].
	float Horde[4] = {};
	float Water[4] = {};
	float Reach = 0.0f;						// The mesh's, and more where a wreck's parts lie scattered.
	float ShadowTop = 0.0f;					// The mesh's, and more under a deployed gun that is raised.
	int Order = 0;							// Sprite records made before it.
	/*
	 * Its own picture: the part of the world it shows, tactical pixels with the ends left out, and its place in the texture in the same
	 * units, below 0 without one. A machine shown as a picture (GpuMeshInstance::Card) that finds no room becomes a body again, drawn
	 * faint as a wreck that goes; Bottom is its lowest row, and one that digs is so much Nearer than its rows say. Of any other model it
	 * holds the smoothed colours and the outline, and without them the world passes work the colours out themselves.
	 */
	int Tile[4] = {};
	int TileX = -1;
	int TileY = -1;
	float Bottom = 0.0f;
	float Nearer = 0.0f;
	float Gain[3] = {};						// The lamps on it, as a sprite takes them (GpuSprite_Set_Object_Light).
	float Wx[4] = {};						// u_meshParams[24]: wet (after heat dry), rain, snow (after heat melt/no_snow), dust.
	float WxMeta[4] = {};					// u_meshParams[25]: ambient, clock (frames), ion_arc_level, ion_seed.
	float WxTint[4] = {};					// u_meshParams[26]: tint rgb, ion_edge_level.
	float IonSheen[4] = {};					// u_meshParams[27]: ion sheen rgb, ion_seconds.
};

struct LoadRequest
{
	GpuMeshPose::RigKind Expected = GpuMeshPose::RIG_NONE;
	bool IsTree = false;
	bool IsAnimal = false;
	bool IsWreckOnly = false;
	bool CompactAux2048 = false;	// On cards with <= 12 GB budget, drop mip 0 of mask/detail/night on 2048 pictures.
	bool WreckCullBackfaces = false;
	bool WreckHasBuildUp = false;
	std::string Key;
	std::string RelPath;
	std::string NightPath;
	std::string DiskPath;
	bool IsBuilding = false;
	bool IsBridge = false;			// With IsBuilding: from HD\Bridges\.
	GpuMeshCache::PendingMeta Meta;
};

// A model's file read and made ready on the loader's thread, which touches nothing else.
struct PreparedMesh
{
	bool IsWreckOnly = false;
	std::string Key;
	std::string Path;				// Empty: there is no such file.
	std::string Fault;
	char const * BuildUpNote = "";
	LoadedMesh Mesh;
	std::vector<GpuVertex> Verts;
	std::vector<uint32_t> Indices;
	std::vector<GpuVertex> WreckVerts;
	std::vector<uint32_t> WreckIndices;
	std::vector<uint8_t> Maps[3];	// Albedo, mask and detail with all their smaller levels.
	std::vector<uint8_t> NightMap;	// Optional night emission mip chain (embedded TSM2 or PNG fallback).
	GpuMeshPictures::Key Keys[4];	// Of the three maps and the night map.
	size_t GeomBytes = 0u;			// 64 KB-aligned standing VB + IB.
	size_t WreckBytes = 0u;			// 64 KB-aligned wreck VB + IB.
	size_t PictureBytes = 0u;		// Of VramBytes: all four (64 KB-aligned),
	size_t HeldBytes = 0u;			// and those the graphics card held already,
	size_t NewPictureBytes = 0u;	// and those newly uploaded for this model.
	GpuMeshFormat::TexFormat TexFmt = GpuMeshFormat::TEXFMT_RGBA8;
	GpuMeshFormat::TexFormat NightTexFmt = GpuMeshFormat::TEXFMT_RGBA8;
	bool PreMipped = false;
	int UploadStep = 0;
	size_t VramBytes = 0u;
	int TexW = 0;
	int TexH = 0;
	int NightW = 0;
	int NightH = 0;
	double Ms = 0.0;
};

bgfx::ProgramHandle _WorldProg = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ZoomProg = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _TileProg = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ShadowProg = BGFX_INVALID_HANDLE;
bgfx::VertexLayout _Layout;
bgfx::UniformHandle _UNodes = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _UParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _UShadow = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _URamp = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ULamps = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _ULights = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SAlbedo = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SMask = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SDetail = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SNight = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SShadow = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SWorldDepth = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SScene = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SGeom = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SDrawn = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _STile = BGFX_INVALID_HANDLE;
int const SIGN_ROWS = 6;			// Of each sign in u_meshSign, after the first one of all (gpumesh_sign.sh).
int const SIGN_STAGE = 10;			// Their first texture.
bgfx::UniformHandle _USign = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SSign[GpuMeshInstance::SIGNS_MAX] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
bgfx::TextureHandle _BlackTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _DummyDepthTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _ShadowDepthTex = BGFX_INVALID_HANDLE;
bgfx::FrameBufferHandle _ShadowFb = BGFX_INVALID_HANDLE;
uint16_t _ShadowView = 0;
bool _ShadowActive = false;
/*
 * Where each draw of this picture lays its shadow on the ground: left, top, right, bottom. A building lays the shadow map over the reach of
 * its own shadow, but the map holds them all, so the first of those that reach a spot does it for the others, and for the machines there.
 */
std::vector<std::vector<std::array<float, 4>>> _ShadowBoxes;
GpuMeshShadow::Basis _ShadowBasis;
float _ZeroShadowUniforms[4][4] = {};
float _ShadowSpan = 0.0f;				// GpuMeshShadow::Finalize.
double _MapCorner[2] = {};				// GpuMesh_Set_Map_Corner, in the shadow map's units.
uint16_t _TerrainDepthView = 0;
bgfx::TextureHandle _TerrainDepthTex = BGFX_INVALID_HANDLE;
bgfx::FrameBufferHandle _TerrainDepthFb = BGFX_INVALID_HANDLE;
int _TerrainDepthW = 0;
int _TerrainDepthH = 0;
bool _TerrainDepthReady = false;
bool _MaterialDrawn = false;		// This frame's G-buffer holds the meshes' marks.
uint16_t _TileView = 0;
float _TileZoom = 1.0f;
int _TileLevel = 0;					// Which models have pictures: 0 only those that are nothing else, 1 all, 2 fine ones.
bgfx::FrameBufferHandle _TileFb = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _TileTex[3] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
uint8_t _TileTexCount = 0;
int _TileSide = 0;					// 0 without a texture.
int _TileKind = TILE_PLAIN;
bool _TileDepths = false;			// It also holds how near the models are, which their outlines need.
unsigned _TileRefused = 0u;			// The kinds this card does not make, a bit each.
int _TileBetter = 0;
int _TileIdle = 0;
int _TileSpare = 0;					// Presents since half of the texture was not enough.
bool _TileOutlines = false;			// The object view of this present draws the bodies' outlines from their pictures.
float _TileScale = 1.0f;			// Texels a tactical pixel has in it in this present,
float _TileStep = 1.0f;				// and one of the world's.
float _TileTap = 0.0f;				// The object view reads each of its pixels as the mean of four places this far from its middle.
bool _InitFailed = false;
bool _Ready = false;

// Finds a model by its letters without making a string of them.
struct NameHash
{
	using is_transparent = void;
	size_t operator()(std::string_view name) const { return std::hash<std::string_view>()(name); }
};

std::unordered_map<std::string, LoadedMesh, NameHash, std::equal_to<>> _Meshes;
std::vector<DrawEntry> _FrameDraws;
std::vector<uint32_t> _WaitingCasts;	// Those of _FrameDraws whose shadow is not worked out yet (Settle_Casts),
float _WaitingFall[2] = {};				// and how it falls (Shadow_Fall).
std::vector<std::array<float, 8>> _FrameLamps;	// u_meshLamps' two vectors of each.

// The animals of this picture. Their vertices lie anew in every one, so they are kept until the next one begins and handed over once.
struct FrameBody
{
	uint32_t First = 0u;			// Of its vertices in _BodyVerts.
	std::vector<ShadowPart> Shadow;
};

std::vector<FrameBody> _FrameBodies;
std::vector<GpuVertex> _BodyVerts;
bgfx::DynamicVertexBufferHandle _BodyVb = BGFX_INVALID_HANDLE;
uint32_t _BodyRoom = 0u;			// Vertices _BodyVb holds.
size_t _BodyVbBytes = 0u;
size_t _StaticTexBytes = 0u;
bool _BodiesSent = false;
std::vector<ShadowGround::Corner> _FrameFaces;

using LoadClock = std::chrono::steady_clock;

struct LoadWorker
{
	std::string Key;
	bool IsWreckOnly = false;
	std::future<std::unique_ptr<PreparedMesh>> Result;
};

std::array<LoadWorker, 4> _Workers;
std::deque<LoadRequest> _LoadQueue;
std::deque<std::unique_ptr<PreparedMesh>> _ReadyQueue;
GpuMeshPictures::Store _Pictures;
size_t _TotalVramBytes = 0u;		// Of the models and wrecks that are ready and of all pictures, each once (64 KB steps).
size_t _SpeculativeVramBytes = 0u;	// Never-drawn speculative models currently resident.
GpuMeshCache::PressureState _Pressure;
unsigned _FilesLoaded = 0u;
uint64_t _NextEnqueueSeq = 1u;
unsigned _Picture = 0u;
bool _EvictionPending = false;
GpuMeshAsking::KindType _Asking = GpuMeshAsking::NOW;
bool _AheadLeftOut = false;

bgfx::TextureFormat::Enum Tex_Format_To_Bgfx(GpuMeshFormat::TexFormat fmt)
{
	switch (fmt) {
		case GpuMeshFormat::TEXFMT_BC7: return bgfx::TextureFormat::BC7;
		case GpuMeshFormat::TEXFMT_BC3: return bgfx::TextureFormat::BC3;
		case GpuMeshFormat::TEXFMT_BC1: return bgfx::TextureFormat::BC1;
		default: return bgfx::TextureFormat::RGBA8;
	}
}

char const * Tex_Format_Name(GpuMeshFormat::TexFormat fmt)
{
	switch (fmt) {
		case GpuMeshFormat::TEXFMT_BC7: return "BC7";
		case GpuMeshFormat::TEXFMT_BC3: return "BC3";
		case GpuMeshFormat::TEXFMT_BC1: return "BC1";
		default: return "RGBA8";
	}
}

// A model's name as _Meshes has it: its letters, digits and lines, in capitals and at most 63 of them.
struct MeshKey
{
	char Text[72];
	size_t Size = 0u;

	explicit MeshKey(char const * name, std::string_view before = {})
	{
		for (char const c : before) {
			Text[Size++] = c;
		}
		size_t const most = Size + 63u;
		for (char const * p = name; p != nullptr && *p != '\0' && Size < most; ++p) {
			unsigned char const c = static_cast<unsigned char>(*p);
			if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') {
				Text[Size++] = char(c);
			} else if (c >= 'a' && c <= 'z') {
				Text[Size++] = char(c - 'a' + 'A');
			} else if (c >= 128u && std::isalnum(c)) {
				Text[Size++] = static_cast<char>(std::toupper(c));
			} else {
				break;
			}
		}
	}

	std::string_view View(void) const { return { Text, Size }; }
};

std::string Upper_Name(char const * name)
{
	return std::string(MeshKey(name).View());
}

#if OPENTS_GPU_MESH_SHADERS
template<size_t A, size_t B, size_t C>
bgfx::ShaderHandle Load_Shader(uint8_t const (&dxbc)[A], uint8_t const (&dxil)[B], uint8_t const (&spv)[C])
{
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11: return bgfx::createShader(bgfx::makeRef(dxbc, uint32_t(A)));
		case bgfx::RendererType::Direct3D12: return bgfx::createShader(bgfx::makeRef(dxil, uint32_t(B)));
		case bgfx::RendererType::Vulkan: return bgfx::createShader(bgfx::makeRef(spv, uint32_t(C)));
		default: break;
	}
	return BGFX_INVALID_HANDLE;
}

bgfx::ProgramHandle Link_Program(bgfx::ShaderHandle vs, bgfx::ShaderHandle fs)
{
	if (bgfx::isValid(vs) && bgfx::isValid(fs)) {
		return bgfx::createProgram(vs, fs, true);
	}
	if (bgfx::isValid(vs)) bgfx::destroy(vs);
	if (bgfx::isValid(fs)) bgfx::destroy(fs);
	return BGFX_INVALID_HANDLE;
}
#endif

bool Ensure_Init(void)
{
	if (_Ready) {
		return true;
	}
	if (_InitFailed) {
		return false;
	}
#if OPENTS_GPU_MESH_SHADERS
	// The world backend is initialized before the first sprite frame sets GpuSprite_Skip_Cpu.
	if (!GpuTerrain_World_View_Active()) {
		return false;
	}
	_WorldProg = Link_Program(
		Load_Shader(vs_gpumesh_dxbc, vs_gpumesh_dxil, vs_gpumesh_spv),
		Load_Shader(fs_gpumesh_dxbc, fs_gpumesh_dxil, fs_gpumesh_spv));
	_ZoomProg = Link_Program(
		Load_Shader(vs_gpumesh_dxbc, vs_gpumesh_dxil, vs_gpumesh_spv),
		Load_Shader(fs_gpumesh_zoom_dxbc, fs_gpumesh_zoom_dxil, fs_gpumesh_zoom_spv));
	_TileProg = Link_Program(
		Load_Shader(vs_gpumesh_dxbc, vs_gpumesh_dxil, vs_gpumesh_spv),
		Load_Shader(fs_gpumesh_tile_dxbc, fs_gpumesh_tile_dxil, fs_gpumesh_tile_spv));
	if (!bgfx::isValid(_WorldProg) || !bgfx::isValid(_ZoomProg) || !bgfx::isValid(_TileProg)) {
		for (bgfx::ProgramHandle * const program : { &_WorldProg, &_ZoomProg, &_TileProg }) {
			if (bgfx::isValid(*program)) bgfx::destroy(*program);
			*program = BGFX_INVALID_HANDLE;
		}
		_InitFailed = true;
		DebugString("[GPUMESH] shader creation failed\n");
		return false;
	}
	_Layout.begin()
		.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 3, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
		.end();
	_UNodes = bgfx::createUniform("u_meshNodes", bgfx::UniformType::Vec4, NODE_UNIFORM_VECS);
	_UParams = bgfx::createUniform("u_meshParams", bgfx::UniformType::Vec4, PARAM_UNIFORM_VECS);
	_UShadow = bgfx::createUniform("u_meshShadow", bgfx::UniformType::Vec4, 4);
	_URamp = bgfx::createUniform("u_meshRamp", bgfx::UniformType::Vec4, RAMP_UNIFORM_VECS);
	_ULamps = bgfx::createUniform("u_meshLamps", bgfx::UniformType::Vec4, 2 * LAMPS_MAX);
	_ULights = bgfx::createUniform("u_meshLights", bgfx::UniformType::Vec4, LIGHT_UNIFORM_VECS);
	_SAlbedo = bgfx::createUniform("s_meshAlbedo", bgfx::UniformType::Sampler);
	_SMask = bgfx::createUniform("s_meshMask", bgfx::UniformType::Sampler);
	_SDetail = bgfx::createUniform("s_meshDetail", bgfx::UniformType::Sampler);
	_SNight = bgfx::createUniform("s_meshNight", bgfx::UniformType::Sampler);
	_SShadow = bgfx::createUniform("s_meshShadow", bgfx::UniformType::Sampler);
	_SWorldDepth = bgfx::createUniform("s_meshWorldDepth", bgfx::UniformType::Sampler);
	_SScene = bgfx::createUniform("s_meshScene", bgfx::UniformType::Sampler);
	_SGeom = bgfx::createUniform("s_meshGeom", bgfx::UniformType::Sampler);
	_SDrawn = bgfx::createUniform("s_meshDrawn", bgfx::UniformType::Sampler);
	_STile = bgfx::createUniform("s_meshTile", bgfx::UniformType::Sampler);
	_USign = bgfx::createUniform("u_meshSign", bgfx::UniformType::Vec4, 1 + SIGN_ROWS * GpuMeshInstance::SIGNS_MAX);
	static char const * const sign_names[GpuMeshInstance::SIGNS_MAX] = { "s_meshSign0", "s_meshSign1", "s_meshSign2", "s_meshSign3" };
	for (int i = 0; i < GpuMeshInstance::SIGNS_MAX; ++i) {
		_SSign[i] = bgfx::createUniform(sign_names[i], bgfx::UniformType::Sampler);
	}
	static uint8_t const kBlack[4] = { 0, 0, 0, 255 };
	static uint8_t const kWhite[4] = { 255, 255, 255, 255 };
	_BlackTex = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(kBlack, sizeof(kBlack)));
	_DummyDepthTex = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(kWhite, sizeof(kWhite)));
	_StaticTexBytes = (bgfx::isValid(_BlackTex) ? GpuMeshFormat::Align_64K(sizeof(kBlack)) : 0u)
		+ (bgfx::isValid(_DummyDepthTex) ? GpuMeshFormat::Align_64K(sizeof(kWhite)) : 0u);
	if (_StaticTexBytes != 0u) {
		MemStats::Card[MemStats::MODELS].fetch_add(int64_t(_StaticTexBytes), std::memory_order_relaxed);
	}
#if OPENTS_GPU_MESH_SHADOW_SHADERS
	_ShadowProg = Link_Program(
		Load_Shader(vs_gpumesh_shadow_dxbc, vs_gpumesh_shadow_dxil, vs_gpumesh_shadow_spv),
		Load_Shader(fs_gpumesh_shadow_dxbc, fs_gpumesh_shadow_dxil, fs_gpumesh_shadow_spv));
	if (bgfx::isValid(_ShadowProg)) {
		bgfx::Caps const * const caps = bgfx::getCaps();
		bgfx::TextureFormat::Enum depth_fmt = bgfx::TextureFormat::Count;
		for (bgfx::TextureFormat::Enum const candidate : { bgfx::TextureFormat::D32F, bgfx::TextureFormat::D24S8 }) {
			if ((caps->formats[candidate] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) != 0
				&& (caps->formats[candidate] & BGFX_CAPS_FORMAT_TEXTURE_2D) != 0) {
				depth_fmt = candidate;
				break;
			}
		}
		if (depth_fmt != bgfx::TextureFormat::Count) {
			_ShadowDepthTex = bgfx::createTexture2D(
				uint16_t(GpuMeshShadow::MAP_SIZE), uint16_t(GpuMeshShadow::MAP_SIZE), false, 1, depth_fmt,
				BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			if (bgfx::isValid(_ShadowDepthTex)) {
				_ShadowFb = bgfx::createFrameBuffer(1, &_ShadowDepthTex, false);
				if (!bgfx::isValid(_ShadowFb)) {
					bgfx::destroy(_ShadowDepthTex);
					_ShadowDepthTex = BGFX_INVALID_HANDLE;
				}
			}
		}
	}
#endif
	_Ready = true;
	DebugString("[GPUMESH] ready (shadow=%s)\n", bgfx::isValid(_ShadowFb) ? "on" : "off");
	return true;
#else
	_InitFailed = true;
	return false;
#endif
}

bool Read_File_Bytes(char const * path, std::vector<uint8_t> & out)
{
	std::FILE * fp = std::fopen(path, "rb");
	if (fp == nullptr) {
		return false;
	}
	if (std::fseek(fp, 0, SEEK_END) != 0) {
		std::fclose(fp);
		return false;
	}
	long const sz = std::ftell(fp);
	if (sz <= 0 || size_t(sz) > GpuMeshFormat::FILE_BYTES_MAX || std::fseek(fp, 0, SEEK_SET) != 0) {
		std::fclose(fp);
		return false;
	}
	out.resize(size_t(sz));
	bool const ok = (std::fread(out.data(), 1, out.size(), fp) == out.size());
	std::fclose(fp);
	return ok;
}

// Reads only the geometry prefix (header + nodes + vertices + indices) for lazy wreck cutting, skipping megabytes of textures.
bool Read_Geometry_Prefix(char const * path, std::vector<uint8_t> & out, GpuMeshFormat::Layout & lay)
{
	return TsmFile::Read_Tsm_Geometry_Prefix(path, out, lay);
}

// The farthest of these vertices in 26 directions: enough to outline the shadow of the part.
template<class T>
void Find_Support(ShadowPart & part, std::vector<T> const & verts, std::vector<uint32_t> const & which)
{
	float best[SUPPORT_POINTS];
	std::fill(best, best + SUPPORT_POINTS, -1.0e30f);
	for (uint32_t const i : which) {
		T const & v = verts[i];
		int k = 0;
		for (int dir = 0; dir < 27; ++dir) {
			float const dx = float(dir % 3 - 1);
			float const dy = float((dir / 3) % 3 - 1);
			float const dz = float(dir / 9 - 1);
			if (dir == 13) {
				continue;	// No direction.
			}
			float const d = dx * v.Pos[0] + dy * v.Pos[1] + dz * v.Pos[2];
			if (d > best[k]) {
				best[k] = d;
				std::copy(v.Pos, v.Pos + 3, part.Support[k]);
			}
			++k;
		}
	}
}

/*
 * The pieces the shadow is outlined by. A walker's limbs are one each. On a machine the hull is nearly everything, and one outline
 * round it would fill the gap under a gun or between two nacelles: the largest piece is cut in two at its middle until all
 * places are taken.
 */
void Find_Shadow_Parts_Impl(LoadedMesh const & mesh, std::vector<GpuMeshFormat::Vertex> const & verts,
	std::vector<uint32_t> const & indices, bool skip_low_bldg, std::vector<ShadowPart> & out_parts)
{
	struct Piece
	{
		int Node = 0;
		std::vector<uint32_t> Corners;		// Three a face.
		float Size = 0.0f;
	};
	auto const middle = [&](std::vector<uint32_t> const & corners, size_t face, int axis) {
		return (verts[corners[face]].Pos[axis] + verts[corners[face + 1]].Pos[axis] + verts[corners[face + 2]].Pos[axis]) / 3.0f;
	};
	auto const measure = [&](Piece & piece) {
		float lo[3] = { 1.0e9f, 1.0e9f, 1.0e9f };
		float hi[3] = { -1.0e9f, -1.0e9f, -1.0e9f };
		for (uint32_t const i : piece.Corners) {
			for (int k = 0; k < 3; ++k) {
				lo[k] = std::min(lo[k], verts[i].Pos[k]);
				hi[k] = std::max(hi[k], verts[i].Pos[k]);
			}
		}
		float const d[3] = { hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2] };
		piece.Size = d[0] * d[1] + d[1] * d[2] + d[2] * d[0];
	};

	float base_z[GpuMeshFormat::MAX_NODES] = {};
	for (uint32_t n = 0; n < mesh.NodeCount; ++n) {
		base_z[n] = mesh.Pivots[n][2] + ((mesh.Parents[n] >= 0) ? base_z[mesh.Parents[n]] : 0.0f);
	}
	std::vector<Piece> pieces(mesh.NodeCount);
	for (size_t t = 0; t + 2 < indices.size(); t += 3) {
		GpuMeshFormat::Vertex const & va = verts[indices[t]];
		GpuMeshFormat::Vertex const & vb = verts[indices[t + 1]];
		GpuMeshFormat::Vertex const & vc = verts[indices[t + 2]];
		if (skip_low_bldg && mesh.Rig == GpuMeshPose::RIG_BUILDING
			&& base_z[va.NodeIdx] + va.Pos[2] < 1.5f
			&& base_z[vb.NodeIdx] + vb.Pos[2] < 1.5f
			&& base_z[vc.NodeIdx] + vc.Pos[2] < 1.5f) {
			continue;
		}
		Piece & piece = pieces[va.NodeIdx];
		piece.Corners.insert(piece.Corners.end(), indices.begin() + std::ptrdiff_t(t), indices.begin() + std::ptrdiff_t(t) + 3);
	}
	for (uint32_t n = 0; n < mesh.NodeCount; ++n) {
		pieces[n].Node = int(n);
	}
	pieces.erase(std::remove_if(pieces.begin(), pieces.end(), [&mesh](Piece const & piece) {
		return piece.Corners.empty() || GpuMeshPose::Is_Flash_Node(mesh.Rig, piece.Node);
	}), pieces.end());

	if (!GpuMeshPose::Is_Walker(mesh.Rig)) {
		for (Piece & piece : pieces) {
			measure(piece);
		}
		while (int(pieces.size()) < SHADOW_PARTS_MAX) {
			auto const big = std::max_element(pieces.begin(), pieces.end(), [](Piece const & a, Piece const & b) { return a.Size < b.Size; });
			if (big == pieces.end() || big->Size <= 0.0f) {
				break;
			}
			float lo[3] = { 1.0e9f, 1.0e9f, 1.0e9f };
			float hi[3] = { -1.0e9f, -1.0e9f, -1.0e9f };
			for (size_t t = 0; t < big->Corners.size(); t += 3) {
				for (int k = 0; k < 3; ++k) {
					lo[k] = std::min(lo[k], middle(big->Corners, t, k));
					hi[k] = std::max(hi[k], middle(big->Corners, t, k));
				}
			}
			int axis = (hi[1] - lo[1] > hi[0] - lo[0]) ? 1 : 0;
			axis = (hi[2] - lo[2] > hi[axis] - lo[axis]) ? 2 : axis;
			float const cut = 0.5f * (lo[axis] + hi[axis]);
			Piece halves[2];
			for (size_t t = 0; t < big->Corners.size(); t += 3) {
				std::vector<uint32_t> & corners = halves[(middle(big->Corners, t, axis) > cut) ? 1 : 0].Corners;
				corners.insert(corners.end(), big->Corners.begin() + std::ptrdiff_t(t), big->Corners.begin() + std::ptrdiff_t(t) + 3);
			}
			if (halves[0].Corners.empty() || halves[1].Corners.empty()) {
				big->Size = 0.0f;		// One face, or all in one place: it stays whole.
				continue;
			}
			halves[0].Node = halves[1].Node = big->Node;
			measure(halves[0]);
			measure(halves[1]);
			*big = std::move(halves[0]);
			pieces.push_back(std::move(halves[1]));
		}
	}

	out_parts.clear();
	for (Piece const & piece : pieces) {
		ShadowPart part;
		part.Node = piece.Node;
		Find_Support(part, verts, piece.Corners);
		out_parts.push_back(part);
	}
}

void Find_Shadow_Parts(LoadedMesh & mesh, std::vector<GpuMeshFormat::Vertex> const & verts, std::vector<uint32_t> const & indices)
{
	Find_Shadow_Parts_Impl(mesh, verts, indices, true, mesh.Shadow);
	if (mesh.Rig == GpuMeshPose::RIG_BUILDING) {
		Find_Shadow_Parts_Impl(mesh, verts, indices, false, mesh.FrontParts);
	}
}

// The model's own measures, so that a bigger one keeps its shadow's proportion and is never cut: from its joints and vertices.
void Find_Size(LoadedMesh & mesh, std::vector<GpuMeshFormat::Vertex> const & verts, std::vector<uint32_t> const & indices)
{
	if (mesh.Rig == GpuMeshPose::RIG_TITAN) {
		float height = 0.0f;
		for (int n = int(GpuMeshPose::TN_TURRET); n >= 0 && n < int(mesh.NodeCount); n = mesh.Parents[n]) {
			height += mesh.Pivots[n][2];
		}
		mesh.ShadowTop = std::max(height, 0.0f) * SHADOW_TOP_SHARE;
	} else {
		// A whip antenna stands high and has hardly any surface.
		float base[GpuMeshFormat::MAX_NODES] = {};
		if (!mesh.IsSkinned) {
			for (uint32_t n = 0; n < mesh.NodeCount; ++n) {
				base[n] = mesh.Pivots[n][2] + ((mesh.Parents[n] >= 0) ? base[mesh.Parents[n]] : 0.0f);
			}
		}
		std::vector<std::pair<float, float>> faces;		// Height and area.
		float total = 0.0f;
		for (size_t t = 0; t + 2 < indices.size(); t += 3) {
			GpuMeshFormat::Vertex const & a = verts[indices[t]];
			GpuMeshFormat::Vertex const & b = verts[indices[t + 1]];
			GpuMeshFormat::Vertex const & c = verts[indices[t + 2]];
			if (GpuMeshPose::Is_Flash_Node(mesh.Rig, int(a.NodeIdx))) {
				continue;
			}
			float const u[3] = { b.Pos[0] - a.Pos[0], b.Pos[1] - a.Pos[1], b.Pos[2] - a.Pos[2] };
			float const v[3] = { c.Pos[0] - a.Pos[0], c.Pos[1] - a.Pos[1], c.Pos[2] - a.Pos[2] };
			float const x = u[1] * v[2] - u[2] * v[1];
			float const y = u[2] * v[0] - u[0] * v[2];
			float const z = u[0] * v[1] - u[1] * v[0];
			faces.emplace_back(base[a.NodeIdx] + (a.Pos[2] + b.Pos[2] + c.Pos[2]) / 3.0f, 0.5f * std::sqrt(x * x + y * y + z * z));
			total += faces.back().second;
		}
		std::sort(faces.begin(), faces.end());
		float sum = 0.0f;
		for (std::pair<float, float> const & face : faces) {
			mesh.ShadowTop = std::max(face.first, 0.0f);
			sum += face.second;
			if (sum >= SHADOW_TOP_AREA * total) {
				break;
			}
		}
	}

	auto length = [](float const v[3]) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); };
	mesh.Reach = 0.0f;
	if (mesh.IsSkinned) {
		for (GpuMeshFormat::Vertex const & v : verts) {
			mesh.Reach = std::max(mesh.Reach, length(v.Pos));
		}
	} else {
		float chain[GpuMeshFormat::MAX_NODES] = {};		// Joint to joint, as if the limbs were stretched out.
		for (uint32_t n = 0; n < mesh.NodeCount; ++n) {
			chain[n] = length(mesh.Pivots[n]) + ((mesh.Parents[n] >= 0) ? chain[mesh.Parents[n]] : 0.0f);
		}
		for (GpuMeshFormat::Vertex const & v : verts) {
			mesh.Reach = std::max(mesh.Reach, chain[v.NodeIdx] + length(v.Pos));
		}
	}
	mesh.Reach += REACH_SPARE;
}

bool Name_Equals_Ascii_CI(std::string const & a, char const * b)
{
	size_t i = 0;
	for (; i < a.size() && b[i] != '\0'; ++i) {
		if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i]))) {
			return false;
		}
	}
	return i == a.size() && b[i] == '\0';
}

/*
 * Decides whether a rigid building mesh is safe for hardware backface culling (BGFX_STATE_CULL_CW).
 * Excludes meshes with waving cloth/flag nodes or garrison open-shell mount overlays, any
 * damaged/rubble mesh where > 0.5% of surface area has strongly inverted winding relative to its
 * vertex normals (dot(face_normal, avg_vertex_normal) < -0.25), and any that shows the back of a surface.
 */
bool Should_Cull_Building_Mesh(LoadedMesh const & mesh, std::vector<GpuMeshFormat::Vertex> const & verts, std::vector<uint32_t> const & indices)
{
	for (uint32_t n = 0; n < mesh.NodeCount; ++n) {
		if (Name_Equals_Ascii_CI(mesh.Names[n], "cloth")
			|| Name_Equals_Ascii_CI(mesh.Names[n], "flag")
			|| Name_Equals_Ascii_CI(mesh.Names[n], "mount")) {
			return false;
		}
	}
	double total_area = 0.0;
	double inverted_area = 0.0;
	for (size_t t = 0; t + 2 < indices.size(); t += 3) {
		GpuMeshFormat::Vertex const & a = verts[indices[t]];
		GpuMeshFormat::Vertex const & b = verts[indices[t + 1]];
		GpuMeshFormat::Vertex const & c = verts[indices[t + 2]];
		float const e1x = b.Pos[0] - a.Pos[0], e1y = b.Pos[1] - a.Pos[1], e1z = b.Pos[2] - a.Pos[2];
		float const e2x = c.Pos[0] - a.Pos[0], e2y = c.Pos[1] - a.Pos[1], e2z = c.Pos[2] - a.Pos[2];
		float const fx = e1y * e2z - e1z * e2y;
		float const fy = e1z * e2x - e1x * e2z;
		float const fz = e1x * e2y - e1y * e2x;
		float const fl = std::sqrt(fx * fx + fy * fy + fz * fz);
		if (fl < 1.0e-6f) {
			continue;
		}
		total_area += double(fl);
		float const anx = a.Normal[0] + b.Normal[0] + c.Normal[0];
		float const any = a.Normal[1] + b.Normal[1] + c.Normal[1];
		float const anz = a.Normal[2] + b.Normal[2] + c.Normal[2];
		float const al = std::sqrt(anx * anx + any * any + anz * anz);
		if (al > 1.0e-6f && (fx * anx + fy * any + fz * anz) < -0.25f * fl * al) {
			inverted_area += double(fl);
		}
	}
	if (total_area <= 0.0 || inverted_area > double(CULL_MAX_INVERTED_SHARE) * total_area) {
		return false;
	}
	std::vector<float> places;
	std::vector<uint32_t> nodes;
	places.reserve(verts.size() * 3u);
	nodes.reserve(verts.size());
	for (GpuMeshFormat::Vertex const & v : verts) {
		for (int c = 0; c < 3; ++c) places.push_back(mesh.RestPos[v.NodeIdx][c] + v.Pos[c]);
		nodes.push_back(mesh.BuildUp.Valid() ? uint32_t(mesh.BuildUp.Source[v.NodeIdx]) : v.NodeIdx);
	}
	return !GpuMeshBacks::Shows(places, nodes, indices);
}

bool Tri_Overlap_2D(
	float ax0, float ay0, float ax1, float ay1, float ax2, float ay2,
	float bx0, float by0, float bx1, float by1, float bx2, float by2)
{
	float const eps = COPLANAR_OVERLAP_EPS;
	float const aminx = std::min({ ax0, ax1, ax2 }), amaxx = std::max({ ax0, ax1, ax2 });
	float const bminx = std::min({ bx0, bx1, bx2 }), bmaxx = std::max({ bx0, bx1, bx2 });
	if (amaxx <= bminx + eps || bmaxx <= aminx + eps) {
		return false;
	}
	float const aminy = std::min({ ay0, ay1, ay2 }), amaxy = std::max({ ay0, ay1, ay2 });
	float const bminy = std::min({ by0, by1, by2 }), bmaxy = std::max({ by0, by1, by2 });
	if (amaxy <= bminy + eps || bmaxy <= aminy + eps) {
		return false;
	}
	float const px[6] = { ax0, ax1, ax2, bx0, bx1, bx2 };
	float const py[6] = { ay0, ay1, ay2, by0, by1, by2 };
	for (int tri = 0; tri < 2; ++tri) {
		int const o = tri * 3;
		for (int e = 0; e < 3; ++e) {
			int const i0 = o + e;
			int const i1 = o + ((e + 1) % 3);
			float nx = -(py[i1] - py[i0]);
			float ny = (px[i1] - px[i0]);
			float const len = std::sqrt(nx * nx + ny * ny);
			if (len < 1.0e-6f) {
				continue;
			}
			nx /= len;
			ny /= len;
			float const a0 = nx * ax0 + ny * ay0, a1 = nx * ax1 + ny * ay1, a2 = nx * ax2 + ny * ay2;
			float const b0 = nx * bx0 + ny * by0, b1 = nx * bx1 + ny * by1, b2 = nx * bx2 + ny * by2;
			float const alo = std::min({ a0, a1, a2 }), ahi = std::max({ a0, a1, a2 });
			float const blo = std::min({ b0, b1, b2 }), bhi = std::max({ b0, b1, b2 });
			if (ahi <= blo + eps || bhi <= alo + eps) {
				return false;
			}
		}
	}
	return true;
}

/*
 * Detects coplanar overlapping triangles within each rigid building node and assigns a deterministic
 * graph-colored depth-key tie-breaker bias (0 .. 0.018 key units) into GpuVertex::Way[3] (a_texcoord1.w), on
 * top of the whole number there. Way[0..2] stays zero for vs_gpumesh_shadow: buildings have no track belts.
 * Shared vertices referenced by conflicting tiers are split so every triangle carries a constant bias,
 * guaranteeing identical depth ordering across prepass, VIEW_WORLD, VIEW_MATERIAL, and VIEW_ZOOM.
 * body_node, where a build-up track has split nodes, is the exported node of each: its parts keep their tie-breakers.
 */
void Assign_Coplanar_Bias(std::vector<GpuVertex> & verts, std::vector<uint32_t> & indices, bool cull_backfaces, uint8_t const * body_node)
{
	size_t const tri_count = indices.size() / 3u;
	if (tri_count < 2u) {
		return;
	}
	struct TriPlane
	{
		uint32_t Tri = 0;
		uint64_t NormKey = 0;
		float Nx = 0.0f, Ny = 0.0f, Nz = 0.0f, D = 0.0f, Cd = 0.0f;
		uint8_t AxisU = 0, AxisV = 1;
		float U0 = 0.0f, V0 = 0.0f, U1 = 0.0f, V1 = 0.0f, U2 = 0.0f, V2 = 0.0f;
		float MinU = 0.0f, MaxU = 0.0f, MinV = 0.0f, MaxV = 0.0f;
	};
	std::vector<TriPlane> planes;
	planes.reserve(tri_count);
	for (size_t t = 0; t < tri_count; ++t) {
		GpuVertex const & a = verts[indices[t * 3u + 0u]];
		GpuVertex const & b = verts[indices[t * 3u + 1u]];
		GpuVertex const & c = verts[indices[t * 3u + 2u]];
		float const e1x = b.Pos[0] - a.Pos[0], e1y = b.Pos[1] - a.Pos[1], e1z = b.Pos[2] - a.Pos[2];
		float const e2x = c.Pos[0] - a.Pos[0], e2y = c.Pos[1] - a.Pos[1], e2z = c.Pos[2] - a.Pos[2];
		float fx = e1y * e2z - e1z * e2y;
		float fy = e1z * e2x - e1x * e2z;
		float fz = e1x * e2y - e1y * e2x;
		float const fl = std::sqrt(fx * fx + fy * fy + fz * fz);
		if (fl < 1.0e-6f) {
			continue;
		}
		fx /= fl;
		fy /= fl;
		fz /= fl;
		float const d = fx * a.Pos[0] + fy * a.Pos[1] + fz * a.Pos[2];
		float cnx = fx, cny = fy, cnz = fz, cd = d;
		if (!cull_backfaces) {
			bool const flip = (std::fabs(cnx) > 1.0e-3f) ? (cnx < 0.0f)
				: ((std::fabs(cny) > 1.0e-3f) ? (cny < 0.0f) : (cnz < 0.0f));
			if (flip) {
				cnx = -cnx;
				cny = -cny;
				cnz = -cnz;
				cd = -cd;
			}
		}
		int const held = std::max(0, int(std::floor(a.UvNode[2] + 0.5f)));
		uint64_t const node = uint64_t(body_node != nullptr ? int(body_node[held]) : held) & 0xFFu;
		uint64_t const qnx = uint64_t(std::clamp(int(std::floor(cnx * 16.0f + 0.5f)) + 32, 0, 64)) & 0xFFu;
		uint64_t const qny = uint64_t(std::clamp(int(std::floor(cny * 16.0f + 0.5f)) + 32, 0, 64)) & 0xFFu;
		uint64_t const qnz = uint64_t(std::clamp(int(std::floor(cnz * 16.0f + 0.5f)) + 32, 0, 64)) & 0xFFu;

		float const ax = std::fabs(fx), ay = std::fabs(fy), az = std::fabs(fz);
		uint8_t au = 0, av = 1;
		if (ax >= ay && ax >= az) {
			au = 1;
			av = 2;
		} else if (ay >= az) {
			au = 0;
			av = 2;
		}
		TriPlane tp;
		tp.Tri = uint32_t(t);
		tp.NormKey = (node << 24) | (qnx << 16) | (qny << 8) | qnz;
		tp.Nx = fx;
		tp.Ny = fy;
		tp.Nz = fz;
		tp.D = d;
		tp.Cd = cd;
		tp.AxisU = au;
		tp.AxisV = av;
		tp.U0 = a.Pos[au]; tp.V0 = a.Pos[av];
		tp.U1 = b.Pos[au]; tp.V1 = b.Pos[av];
		tp.U2 = c.Pos[au]; tp.V2 = c.Pos[av];
		tp.MinU = std::min({ tp.U0, tp.U1, tp.U2 });
		tp.MaxU = std::max({ tp.U0, tp.U1, tp.U2 });
		tp.MinV = std::min({ tp.V0, tp.V1, tp.V2 });
		tp.MaxV = std::max({ tp.V0, tp.V1, tp.V2 });
		planes.push_back(tp);
	}
	if (planes.size() < 2u) {
		return;
	}
	std::sort(planes.begin(), planes.end(), [](TriPlane const & a, TriPlane const & b) {
		if (a.NormKey != b.NormKey) return a.NormKey < b.NormKey;
		if (a.Cd != b.Cd) return a.Cd < b.Cd;
		return a.Tri < b.Tri;
	});

	std::vector<std::pair<uint32_t, uint32_t>> edges;
	int64_t budget = COPLANAR_PAIR_BUDGET;
	size_t const n = planes.size();
	size_t bi = 0;
	while (bi < n && budget > 0) {
		size_t bj = bi + 1;
		while (bj < n && planes[bj].NormKey == planes[bi].NormKey) {
			++bj;
		}
		if (bj - bi >= 2u) {
			for (size_t a = bi; a < bj && budget > 0; ++a) {
				TriPlane const & ta = planes[a];
				for (size_t b = a + 1; b < bj; ++b) {
					TriPlane const & tb = planes[b];
					if (tb.Cd - ta.Cd > COPLANAR_DIST_MAX) {
						break;
					}
					if (--budget <= 0) {
						break;
					}
					if (tb.MaxU <= ta.MinU + COPLANAR_OVERLAP_EPS || ta.MaxU <= tb.MinU + COPLANAR_OVERLAP_EPS) {
						continue;
					}
					if (tb.MaxV <= ta.MinV + COPLANAR_OVERLAP_EPS || ta.MaxV <= tb.MinV + COPLANAR_OVERLAP_EPS) {
						continue;
					}
					float const ndot = ta.Nx * tb.Nx + ta.Ny * tb.Ny + ta.Nz * tb.Nz;
					if (cull_backfaces ? (ndot < COPLANAR_NORMAL_DOT) : (std::fabs(ndot) < COPLANAR_NORMAL_DOT)) {
						continue;
					}
					float const dd = (ndot >= 0.0f) ? std::fabs(ta.D - tb.D) : std::fabs(ta.D + tb.D);
					if (dd > COPLANAR_DIST_MAX) {
						continue;
					}
					if (ta.AxisU != tb.AxisU || ta.AxisV != tb.AxisV) {
						continue;
					}
					if (Tri_Overlap_2D(ta.U0, ta.V0, ta.U1, ta.V1, ta.U2, ta.V2,
						tb.U0, tb.V0, tb.U1, tb.V1, tb.U2, tb.V2)) {
						uint32_t const lo = std::min(ta.Tri, tb.Tri);
						uint32_t const hi = std::max(ta.Tri, tb.Tri);
						edges.emplace_back(lo, hi);
					}
				}
			}
		}
		bi = bj;
	}
	if (edges.empty()) {
		return;
	}

	std::unordered_map<uint32_t, std::vector<uint32_t>> adj;
	std::vector<uint32_t> active;
	for (auto const & e : edges) {
		auto & la = adj[e.first];
		if (la.empty()) active.push_back(e.first);
		la.push_back(e.second);
		auto & lb = adj[e.second];
		if (lb.empty()) active.push_back(e.second);
		lb.push_back(e.first);
	}
	std::sort(active.begin(), active.end());

	std::vector<uint8_t> tier(tri_count, 0u);
	std::vector<uint8_t> colored(tri_count, 0u);
	bool any_nonzero = false;
	for (uint32_t const t : active) {
		uint32_t used_mask = 0u;
		for (uint32_t const nb : adj[t]) {
			if (colored[nb] != 0u && tier[nb] < 32u) {
				used_mask |= (1u << tier[nb]);
			}
		}
		int pick = 0;
		while (pick < 31 && ((used_mask >> pick) & 1u) != 0u) {
			++pick;
		}
		if (pick >= COPLANAR_TIERS) {
			pick %= COPLANAR_TIERS;
		}
		tier[t] = uint8_t(pick);
		colored[t] = 1u;
		if (pick > 0) {
			any_nonzero = true;
		}
	}
	if (!any_nonzero) {
		return;
	}

	std::vector<int8_t> vert_tier(verts.size(), -1);
	std::unordered_map<uint64_t, uint32_t> split_cache;
	for (size_t t = 0; t < tri_count; ++t) {
		uint8_t const tt = tier[t];
		float const bias = float(tt) * COPLANAR_BIAS_STEP;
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
					GpuVertex dup = verts[vi];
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

// A flame before each muzzle, along the gun as it is held in this picture.
void Add_Flames(DrawEntry const & e, GpuMeshPose::Mat34 const * world, int node_count)
{
	if (e.Inst.FlameAge < 0.0f || e.Inst.FlameAge >= 1.0f) {
		return;
	}
	for (int n = 0; n < node_count; ++n) {
		if ((e.Inst.PartsLeftOut >> n) & 1u) {
			continue;
		}
		bool const infantry = e.Mesh->Rig == GpuMeshPose::RIG_INFANTRY && n == e.Mesh->WeaponNode;
		if (!infantry && !GpuMeshPose::Is_Flash_Node(e.Mesh->Rig, n)) {
			continue;
		}
		GpuMeshPose::Mat34 const & gun = world[infantry ? n : e.Mesh->Parents[n]];
		float muzzle[3] = { world[n].M[3], world[n].M[7], world[n].M[11] };
		float const dir[3] = { gun.M[0], gun.M[4], gun.M[8] };
		GpuMuzzleFlash f;
		if (infantry) {
			if (!e.Mesh->HasWeaponTip) continue;
			auto const tip = e.Mesh->WeaponTip;
			gun.Transform_Point(tip[0], tip[1], tip[2], muzzle[0], muzzle[1], muzzle[2]);
		}
		f.Length = infantry ? 5.0f : FLAME_LENGTH;
		f.Radius = infantry ? 1.5f : FLAME_RADIUS;
		f.Age = e.Inst.FlameAge;
		f.Seed = e.Inst.FlameSeed + 0.37f * float(n);
		f.Seed -= std::floor(f.Seed);
		f.ClipX0 = e.Inst.ClipX0;
		f.ClipY0 = e.Inst.ClipY0;
		f.ClipX1 = e.Inst.ClipX1;
		f.ClipY1 = e.Inst.ClipY1;
		GpuMuzzle_Place(f, e.Inst.DrawX, e.Inst.DrawY, float(0x8000 + e.Inst.ZAdjust), muzzle, dir);
		GpuMuzzle_Add(f);
	}
}

// The pieces an instance's outline is measured by: an animal's own as it stands in this picture.
std::vector<ShadowPart> const & Shadow_Pieces(DrawEntry const & e)
{
	if (e.Inst.Broken) {
		return e.Mesh->WreckShadow;
	}
	return (e.Body >= 0) ? _FrameBodies[size_t(e.Body)].Shadow : e.Mesh->Shadow;
}

// What is kept of these pieces; null for those of an animal and of a wreck, which stand anew in every picture.
PartKept * Shadow_Kept(DrawEntry const & e)
{
	if (e.Inst.Broken || e.Body >= 0) {
		return nullptr;
	}
	if (e.Mesh->ShadowKept.size() != e.Mesh->Shadow.size()) {
		e.Mesh->ShadowKept.assign(e.Mesh->Shadow.size(), PartKept());
	}
	return e.Mesh->ShadowKept.data();
}

// How far a piece reaches as its node stands (rows: DrawEntry::Nodes).
PartReach & Reach_Of(PartKept * kept, ShadowPart const & part, float const (* row)[4], PartReach & spare)
{
	if (kept != nullptr) {
		for (int i = 0; i < kept->Reach.Count; ++i) {
			if (std::memcmp(kept->Reach.At[i].Rows, row, sizeof(PartReach::Rows)) == 0) {
				return kept->Reach.At[i];
			}
		}
	}
	PartReach & r = kept != nullptr ? kept->Reach.Take() : spare;
	std::memcpy(r.Rows, row, sizeof(r.Rows));
	r.Shift[0] = r.Shift[1] = std::numeric_limits<float>::quiet_NaN();
	std::fill(r.Lo, r.Lo + 3, 1.0e30f);
	std::fill(r.Hi, r.Hi + 3, -1.0e30f);
	for (float const (&s)[3] : part.Support) {
		float const x = row[0][0] * s[0] + row[0][1] * s[1] + row[0][2] * s[2] + row[0][3];
		float const y = row[1][0] * s[0] + row[1][1] * s[1] + row[1][2] * s[2] + row[1][3];
		float const at[3] = { GpuMeshPose::INV_SQRT2 * (x + y), GpuMeshPose::INV_SQRT2 * (x - y),
			row[2][0] * s[0] + row[2][1] * s[1] + row[2][2] * s[2] + row[2][3] };
		for (int k = 0; k < 3; ++k) {
			r.Lo[k] = std::min(r.Lo[k], at[k]);
			r.Hi[k] = std::max(r.Hi[k], at[k]);
		}
	}
	return r;
}

// The same with the shadow it throws on level ground.
void Quad_Of(PartReach & r, ShadowPart const & part, float shift_x, float shift_y)
{
	if (r.Shift[0] == shift_x && r.Shift[1] == shift_y) {
		return;
	}
	r.Shift[0] = shift_x;
	r.Shift[1] = shift_y;
	float lo[2] = { 1.0e9f, 1.0e9f };
	float hi[2] = { -1.0e9f, -1.0e9f };
	float const * const row = r.Rows;
	for (float const (&s)[3] : part.Support) {
		float const x = row[0] * s[0] + row[1] * s[1] + row[2] * s[2] + row[3];
		float const y = row[4] * s[0] + row[5] * s[1] + row[6] * s[2] + row[7];
		float const z = row[8] * s[0] + row[9] * s[1] + row[10] * s[2] + row[11];
		float const bx = GpuMeshPose::INV_SQRT2 * (x + y);
		float const by = 0.5f * GpuMeshPose::INV_SQRT2 * (x - y);
		float const zc = std::max(z, 0.0f);
		float const px = bx + zc * shift_x;
		float const py = by + zc * shift_y;
		lo[0] = std::min(std::min(lo[0], bx), px);
		lo[1] = std::min(std::min(lo[1], by), py);
		hi[0] = std::max(std::max(hi[0], bx), px);
		hi[1] = std::max(std::max(hi[1], by), py);
	}
	r.Quad[0] = lo[0];
	r.Quad[1] = lo[1];
	r.Quad[2] = hi[0];
	r.Quad[3] = hi[1];
}

// The shadow of a point: screen pixels per unit of its height, right and up, by the hour. The sprites' painted ones fall the same way (projshadowmath.h).
void Shadow_Fall(float & right, float & up)
{
	float dark = 0.5f, stretch = 1.0f, snow = 0.0f;
	GpuSprite_Get_Painted_Shadow(dark, stretch, snow);
	right = GpuMeshPose::SIN_60 * stretch * ProjShadowMath::DIR_X;
	up = -GpuMeshPose::SIN_60 * stretch * ProjShadowMath::DIR_Y;
}

// What of a part of a machine that digs is over the ground, from its measured points. Returns how many points outline it.
int Over_Ground(DrawEntry const & e, float const (* points)[3], float (* cut)[3])
{
	float const * const plane = e.Inst.Floor;
	float over[SUPPORT_POINTS];
	for (int k = 0; k < SUPPORT_POINTS; ++k) {
		float const * const at = points[k];
		over[k] = plane[0] * GpuMeshPose::INV_SQRT2 * (at[0] + at[1]) + plane[1] * (0.5f * GpuMeshPose::INV_SQRT2 * (at[0] - at[1]) - 0.8660254f * at[2])
			+ plane[2] * at[2] + plane[3];
	}
	return DigPose::Cut_At_Ground(points, over, SUPPORT_POINTS, cut);
}

// Where the measured points of a piece fall, four at a time and with the very steps of Cast_Shadow's own lay().
struct ShadowLay
{
	bool OnPlane = false;
	bool FromZero = false;
	float Ground[3] = {};
	float Lift = 0.0f;
	float Top = 0.0f;
	float Against = 1.0f;
	float Fall[2] = {};				// On the ground plane,
	float FallPx[2] = {};			// and right and up on the screen.

	void Points(float const (& support)[SUPPORT_POINTS][3], float const (& m)[12], float * px, float * py) const
	{
		auto const all = [](float v) { return _mm_set1_ps(v); };
		__m128 const zero = _mm_setzero_ps();
		__m128 const across = all(GpuMeshPose::INV_SQRT2);
		__m128 const along = all(0.5f * GpuMeshPose::INV_SQRT2);
		for (int k = 0; k < SUPPORT_POINTS; k += 4) {
			int const i = std::min(k, SUPPORT_POINTS - 4);
			float const (* const s)[3] = &support[i];
			__m128 const s0 = _mm_setr_ps(s[0][0], s[1][0], s[2][0], s[3][0]);
			__m128 const s1 = _mm_setr_ps(s[0][1], s[1][1], s[2][1], s[3][1]);
			__m128 const s2 = _mm_setr_ps(s[0][2], s[1][2], s[2][2], s[3][2]);
			auto const row = [&](float const * r) {
				return _mm_add_ps(_mm_add_ps(_mm_add_ps(_mm_mul_ps(all(r[0]), s0), _mm_mul_ps(all(r[1]), s1)), _mm_mul_ps(all(r[2]), s2)), all(r[3]));
			};
			__m128 x = row(&m[0]);
			__m128 y = row(&m[4]);
			__m128 z = row(&m[8]);
			__m128 right, down;
			if (OnPlane) {
				__m128 const up = all(std::max(Ground[2], 0.2f));
				z = _mm_add_ps(z, all(Lift));
				__m128 over = _mm_div_ps(_mm_add_ps(_mm_add_ps(_mm_mul_ps(all(Ground[0]), x), _mm_mul_ps(all(Ground[1]), y)), _mm_mul_ps(all(Ground[2]), z)), up);
				z = _mm_sub_ps(z, _mm_min_ps(over, zero));
				over = _mm_max_ps(over, zero);
				z = _mm_sub_ps(z, _mm_max_ps(_mm_sub_ps(over, all(Top)), zero));
				over = _mm_min_ps(over, all(Top));
				__m128 const way = _mm_div_ps(_mm_mul_ps(over, up), all(Against));
				x = _mm_add_ps(x, _mm_mul_ps(all(Fall[0]), way));
				y = _mm_add_ps(y, _mm_mul_ps(all(Fall[1]), way));
				z = _mm_sub_ps(z, way);
				right = _mm_mul_ps(across, _mm_add_ps(x, y));
				down = _mm_sub_ps(_mm_mul_ps(along, _mm_sub_ps(x, y)), _mm_mul_ps(all(0.8660254f), z));
			} else {
				z = _mm_min_ps(z, all(Top));
				if (FromZero) {
					z = _mm_max_ps(z, zero);
				}
				right = _mm_add_ps(_mm_mul_ps(across, _mm_add_ps(x, y)), _mm_mul_ps(all(FallPx[0]), z));
				down = _mm_sub_ps(_mm_mul_ps(along, _mm_sub_ps(x, y)), _mm_mul_ps(all(FallPx[1]), z));
			}
			_mm_storeu_ps(px + i, right);
			_mm_storeu_ps(py + i, down);
		}
	}
};

// The outline of each part's shadow on the ground, in screen pixels from the draw point (fs_gpumesh.sc Shadow_Distance).
void Cast_Shadow(DrawEntry & e, float fall_right, float fall_up)
{
	static_assert(sizeof(GpuMeshPose::Mat34) == sizeof(float) * 12);
	GpuMeshPose::Mat34 const * const world = reinterpret_cast<GpuMeshPose::Mat34 const *>(e.Nodes);
	// The same on the ground plane, in the mesh's world axes.
	float const fall_x = GpuMeshPose::INV_SQRT2 * (fall_right - 2.0f * fall_up);
	float const fall_y = GpuMeshPose::INV_SQRT2 * (fall_right + 2.0f * fall_up);
	std::memset(e.Shadow, 0, sizeof(e.Shadow));
	e.ShadowParts = 0;
	e.ShadowBox[0] = e.ShadowBox[1] = 1.0e9f;
	e.ShadowBox[2] = e.ShadowBox[3] = -1.0e9f;
	float const * const ground = e.Inst.Ground;
	float const against = std::max(ground[2] - ground[0] * fall_x - ground[1] * fall_y, 0.2f);
	float const top = e.Inst.CardDug ? FLT_MAX : e.ShadowTop;		// One that digs stands on end, as high as it is long: its points are kept below its top before.
	auto const lay = [&](float const (&at)[3], float & right, float & down) {
		float x = at[0];
		float y = at[1];
		float z = at[2];
		if (e.Inst.GroundShadow) {
			// Down the light to the ground plane, which may be a slope; what stands higher than the shadow's top casts from there.
			float const up = std::max(ground[2], 0.2f);
			z += e.Inst.ShadowLift;
			float over = (ground[0] * x + ground[1] * y + ground[2] * z) / up;
			if (over < 0.0f) {
				z -= over;		// What is under the ground, a wreck's part or a machine's at the edge of a slope, casts nothing beyond its own outline.
				over = 0.0f;
			}
			z -= std::max(over - top, 0.0f);
			over = std::min(over, top);
			float const way = over * up / against;
			x += fall_x * way;
			y += fall_y * way;
			z -= way;
			right = GpuMeshPose::INV_SQRT2 * (x + y);
			down = 0.5f * GpuMeshPose::INV_SQRT2 * (x - y) - 0.8660254f * z;
		} else {
			z = std::min(z, top);
			if (e.Inst.FaceCount == 0) {
				z = std::max(z, 0.0f);
			}
			right = GpuMeshPose::INV_SQRT2 * (x + y) + fall_right * z;
			down = 0.5f * GpuMeshPose::INV_SQRT2 * (x - y) - fall_up * z;
		}
	};
	ShadowLay all_points;
	all_points.OnPlane = e.Inst.GroundShadow;
	all_points.FromZero = e.Inst.FaceCount == 0;
	std::copy(ground, ground + 3, all_points.Ground);
	all_points.Lift = e.Inst.ShadowLift;
	all_points.Top = top;
	all_points.Against = against;
	all_points.Fall[0] = fall_x;
	all_points.Fall[1] = fall_y;
	all_points.FallPx[0] = fall_right;
	all_points.FallPx[1] = fall_up;
	std::vector<ShadowPart> const & pieces = Shadow_Pieces(e);
	PartKept * const all_kept = e.Inst.CardDug ? nullptr : Shadow_Kept(e);
	float key[21] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
		fall_right, fall_up, ground[0], ground[1], ground[2], top, e.Inst.ShadowLift, e.Inst.GroundShadow ? 1.0f : 0.0f, e.Inst.FaceCount == 0 ? 1.0f : 0.0f };
	auto const take = [&e](PartCast const & cast) {
		std::memcpy(&e.Shadow[e.ShadowParts * 3], cast.Outline, sizeof(cast.Outline));
		e.ShadowBox[0] = std::min(e.ShadowBox[0], cast.Box[0]);
		e.ShadowBox[1] = std::min(e.ShadowBox[1], cast.Box[1]);
		e.ShadowBox[2] = std::max(e.ShadowBox[2], cast.Box[2]);
		e.ShadowBox[3] = std::max(e.ShadowBox[3], cast.Box[3]);
		e.ShadowParts++;
	};
	for (size_t i = 0; i < pieces.size(); ++i) {
		ShadowPart const & part = pieces[i];
		if (e.ShadowParts >= SHADOW_PARTS_MAX) {
			break;
		}
		if ((e.Inst.PartsLeftOut >> part.Node) & 1u) {
			continue;
		}
		PartKept * const kept = all_kept != nullptr ? all_kept + i : nullptr;
		if (kept != nullptr) {
			std::memcpy(key, world[part.Node].M, sizeof(float) * 12);
			int at = 0;
			while (at < kept->Cast.Count && std::memcmp(kept->Cast.At[at].Key, key, sizeof(key)) != 0) {
				++at;
			}
			if (at < kept->Cast.Count) {
				take(kept->Cast.At[at]);
				continue;
			}
		}
		float highest = FLT_MAX;
		if (e.Inst.CardDug) {
			highest = e.ShadowTop;
			for (int n = part.Node; n >= 0; n = e.Mesh->Parents[n]) {
				highest -= e.Mesh->Pivots[n][2];
			}
		}
		float points[SUPPORT_POINTS][3];
		float px[OUTLINE_POINTS];
		float py[OUTLINE_POINTS];
		float mx = 0.0f;
		float my = 0.0f;
		if (!e.Inst.CardDug) {
			all_points.Points(part.Support, world[part.Node].M, px, py);
		}
		for (int k = 0; k < SUPPORT_POINTS; ++k) {
			if (e.Inst.CardDug) {
				float const * const s = part.Support[k];
				world[part.Node].Transform_Point(s[0], s[1], std::min(s[2], highest), points[k][0], points[k][1], points[k][2]);
				lay(points[k], px[k], py[k]);
			}
			mx += px[k] / float(SUPPORT_POINTS);
			my += py[k] / float(SUPPORT_POINTS);
		}
		float sxx = 0.0f, sxy = 0.0f, syy = 0.0f;
		for (int k = 0; k < SUPPORT_POINTS; ++k) {
			sxx += (px[k] - mx) * (px[k] - mx);
			sxy += (px[k] - mx) * (py[k] - my);
			syy += (py[k] - my) * (py[k] - my);
		}
		float const angle = 0.5f * std::atan2(2.0f * sxy, sxx - syy);
		float const c = std::cos(angle);
		float const s = std::sin(angle);
		int count = SUPPORT_POINTS;
		if (e.Inst.CardDug) {
			// The whole part has said how the outline lies, so that it does not turn about while the ground takes one point after the other.
			float cut[OUTLINE_POINTS][3];
			count = Over_Ground(e, points, cut);
			for (int k = 0; k < count; ++k) {
				lay(cut[k], px[k], py[k]);
			}
		}
		if (count == 0) {
			continue;
		}
		PartCast spare;
		PartCast & cast = kept != nullptr ? kept->Cast.Take() : spare;
		std::memcpy(cast.Key, key, sizeof(key));
		__m128 lows = _mm_set1_ps(1.0e9f);
		__m128 highs = _mm_set1_ps(-1.0e9f);
		__m128 box_lows = lows;
		__m128 box_highs = highs;
		for (int k = 0; k < count; ++k) {
			__m128 const at = _mm_setr_ps(px[k], py[k], px[k], py[k]);
			box_lows = _mm_min_ps(box_lows, at);
			box_highs = _mm_max_ps(box_highs, at);
			float const u = c * px[k] + s * py[k];
			float const v = -s * px[k] + c * py[k];
			__m128 const along = _mm_setr_ps(u, (u + v) * GpuMeshPose::INV_SQRT2, v, (v - u) * GpuMeshPose::INV_SQRT2);
			lows = _mm_min_ps(lows, along);
			highs = _mm_max_ps(highs, along);
		}
		_mm_storeu_ps(cast.Box, _mm_shuffle_ps(box_lows, box_highs, _MM_SHUFFLE(1, 0, 1, 0)));
		float lo[4];
		float hi[4];
		_mm_storeu_ps(lo, lows);
		_mm_storeu_ps(hi, highs);
		float (* const out)[4] = cast.Outline;
		out[0][0] = c;
		out[0][1] = s;
		out[0][2] = out[0][3] = 0.0f;
		for (int a = 0; a < 4; ++a) {
			out[1][a] = 0.5f * (lo[a] + hi[a]);
			out[2][a] = 0.5f * (hi[a] - lo[a]);
		}
		take(cast);
	}
}

// An animal's movements, from the .TSC beside its model. False without them.
bool Load_Creature(PreparedMesh & out)
{
	LoadedMesh & mesh = out.Mesh;
	std::vector<uint8_t> bytes;
	std::string const path = out.Path.substr(0, out.Path.size() - 4u) + ".TSC";
	if (!Read_File_Bytes(path.c_str(), bytes) || !CreatureClip::Parse(std::move(bytes), out.Verts.size(), mesh.Creature)) {
		return false;
	}
	CreatureClip::Set const & set = mesh.Creature;
	mesh.CreatureUv.reserve(out.Verts.size() * 2u);
	for (GpuVertex const & v : out.Verts) {
		mesh.CreatureUv.insert(mesh.CreatureUv.end(), v.UvNode, v.UvNode + 2);
	}

	// A face belongs to its first corner's piece, with all three corners: so the outlines of two neighbours leave no gap.
	std::vector<std::vector<uint32_t>> parts(CreatureClip::PARTS_MAX);
	for (size_t t = 0; t + 2 < out.Indices.size(); t += 3) {
		uint8_t const piece = set.PartOf[set.PointOf[out.Indices[t]]];
		if (piece == CreatureClip::NO_PART) {
			continue;
		}
		std::vector<uint32_t> & part = parts[piece];
		for (size_t c = 0; c < 3u; ++c) {
			part.push_back(set.PointOf[out.Indices[t + c]]);
		}
	}
	for (std::vector<uint32_t> & part : parts) {
		std::sort(part.begin(), part.end());
		part.erase(std::unique(part.begin(), part.end()), part.end());
		if (!part.empty()) {
			mesh.CreatureParts.push_back(std::move(part));
		}
	}

	float far_corner = 0.0f;
	for (int c = 0; c < 3; ++c) {
		float const side = std::max(std::fabs(set.Head.Lo[c]), std::fabs(set.Head.Lo[c] + set.Head.Span[c]));
		far_corner += side * side;
	}
	mesh.Reach = std::sqrt(far_corner) + REACH_SPARE;
	mesh.ShadowTop = std::max(set.Head.Lo[2] + set.Head.Span[2], 0.0f);
	return true;
}

std::vector<GpuMeshPose::NodeSpan> Find_Spans(std::vector<GpuVertex> const & verts)
{
	std::vector<GpuMeshPose::NodeSpan> spans(NODE_UNIFORM_VECS / 3);
	for (GpuVertex const & v : verts) {
		size_t const node = size_t(v.UvNode[2] + 0.5f);
		if (node < spans.size()) {
			spans[node].Take(v.Pos);
		}
	}
	return spans;
}

// The second body of a building, cut into the pieces it breaks into. The standing one stays as it is.
void Cut_Wreck(PreparedMesh & out)
{
	LoadedMesh & mesh = out.Mesh;
	auto const pieces = std::make_shared<GpuMeshWreck::Pieces>();
	out.WreckVerts = out.Verts;
	out.WreckIndices = out.Indices;
	GpuMeshWreck::Cut(out.WreckVerts, out.WreckIndices, mesh.RestPos, *pieces);
	if (pieces->Count == 0) {
		out.WreckVerts.clear();
		out.WreckIndices.clear();
		return;
	}
	static_assert(GpuMeshWreck::POINTS == SUPPORT_POINTS && GpuMeshWreck::PIECES_MAX == NODE_UNIFORM_VECS / 3);
	for (int i = 0; i < pieces->Count; ++i) {
		ShadowPart part;
		part.Node = i;
		std::copy(&pieces->List[i].Points[0][0], &pieces->List[i].Points[0][0] + 3 * SUPPORT_POINTS, &part.Support[0][0]);
		mesh.WreckShadow.push_back(part);
	}
	mesh.WreckIndexCount = uint32_t(out.WreckIndices.size());
	mesh.WreckSpans = Find_Spans(out.WreckVerts);
	mesh.Wreck = pieces;
}

// Keeps the faces of the ground that this outline falls on. What they cover of the screen takes the place of its box.
void Take_Faces(DrawEntry & e, ShadowGround::Face const * faces)
{
	float const outline[4] = { e.ShadowBox[0] - 1.0f, e.ShadowBox[1] - 1.0f, e.ShadowBox[2] + 1.0f, e.ShadowBox[3] + 1.0f };
	float const x = e.Inst.DrawX;
	float const y = e.Inst.DrawY + e.Inst.ShadowDrop;
	ShadowGround::Light light;
	Shadow_Fall(light.Right, light.Up);
	e.FirstCorner = _FrameFaces.size();
	e.ShadowBox[0] = e.ShadowBox[1] = 1.0e9f;
	e.ShadowBox[2] = e.ShadowBox[3] = -1.0e9f;
	for (int i = 0; i < e.Inst.FaceCount; ++i) {
		if (!ShadowGround::Falls_On(faces[i].At, 3, x, y, outline, light)) {
			continue;
		}
		for (ShadowGround::Corner const & at : faces[i].At) {
			_FrameFaces.push_back(at);
			e.ShadowBox[0] = std::min(e.ShadowBox[0], at.X - x);
			e.ShadowBox[1] = std::min(e.ShadowBox[1], at.Y - y);
			e.ShadowBox[2] = std::max(e.ShadowBox[2], at.X - x);
			e.ShadowBox[3] = std::max(e.ShadowBox[3], at.Y - y);
		}
	}
	e.CornerCount = uint32_t(_FrameFaces.size() - e.FirstCorner);
	if (e.CornerCount == 0u) {
		e.ShadowParts = 0;
	}
}

// On the loader's thread as well: it reads the whole picture.
GpuMeshPictures::Key Picture_Key(std::vector<uint8_t> const & data, int width, int height, GpuMeshFormat::TexFormat format)
{
	size_t const piece = size_t(64) << 10;		// What the processor keeps at hand for the second pass.
	bx::HashMurmur3_64 hash[2];
	hash[0].begin(0u);
	hash[1].begin(1u);
	for (size_t at = 0u; at < data.size(); at += piece) {
		for (bx::HashMurmur3_64 & h : hash) {
			h.add(data.data() + at, int32_t(std::min(piece, data.size() - at)));
		}
	}
	return { { hash[0].end(), hash[1].end() }, width, height, int(format) };
}


// On the loader's thread: the file read, checked, measured and its maps made smaller, everything but the graphics card's part.
void Prepare_Mesh(LoadRequest const & req, PreparedMesh & out, std::string const & data_dir)
{
	std::vector<uint8_t> bytes;
	if (req.IsBuilding || req.IsTree || req.IsAnimal || req.Expected != GpuMeshPose::RIG_NONE) {
		char const * roots[2] = { req.IsTree ? "HD\\Terrain\\" : "HD\\Buildings\\",
			req.IsTree ? "Data\\HD\\Terrain\\" : "Data\\HD\\Buildings\\" };
		if (req.IsAnimal) {
			roots[0] = "HD\\Animals\\";
			roots[1] = "Data\\HD\\Animals\\";
		} else if (req.Expected == GpuMeshPose::RIG_INFANTRY) {
			roots[0] = "HD\\Infantry\\";
			roots[1] = "Data\\HD\\Infantry\\";
		} else if (req.Expected == GpuMeshPose::RIG_TIBERIUM) {
			roots[0] = "HD\\Tiberium\\";
			roots[1] = "Data\\HD\\Tiberium\\";
		}
		if (req.IsBridge) {
			roots[0] = "HD\\Bridges\\";
			roots[1] = "Data\\HD\\Bridges\\";
		}
		for (char const * root : roots) {
			std::string const rel = std::string(root) + req.RelPath;
			if (TsmFile::Read_Tsm_File(rel.c_str(), bytes)) {
				out.Path = rel;
				break;
			}
			if (!data_dir.empty()) {
				std::string const full = data_dir + "\\" + rel;
				if (TsmFile::Read_Tsm_File(full.c_str(), bytes)) {
					out.Path = full;
					break;
				}
			}
		}
	} else {
		// Search order: HD\Vehicles\<NAME>.TSM, Data\HD\Vehicles\<NAME>.TSM, loose <NAME>.TSM.
		char const * const roots[3] = { "HD\\Vehicles\\", "Data\\HD\\Vehicles\\", "" };
		for (char const * root : roots) {
			std::string const rel = std::string(root) + out.Key + ".TSM";
			if (TsmFile::Read_Tsm_File(rel.c_str(), bytes)) {
				out.Path = rel;
				break;
			}
			if (!data_dir.empty()) {
				std::string const full = data_dir + "\\" + rel;
				if (TsmFile::Read_Tsm_File(full.c_str(), bytes)) {
					out.Path = full;
					break;
				}
			}
		}
	}
	if (bytes.empty()) {
		return;
	}

	GpuMeshFormat::Layout lay;
	if (!GpuMeshFormat::Validate_And_Parse(bytes.data(), bytes.size(), lay)) {
		out.Fault = "is no valid mesh";
		return;
	}
	if ((lay.Hdr.Flags & GpuMeshFormat::FLAG_NO_TEX) != 0u || lay.MapBytes == 0u) {
		out.Fault = "has no embedded textures";
		return;
	}

	LoadedMesh & mesh = out.Mesh;
	mesh.NodeCount = lay.Hdr.NodeCount;
	mesh.IndexCount = lay.Hdr.IndexCount;
	for (uint32_t i = 0; i < lay.Hdr.NodeCount; ++i) {
		GpuMeshFormat::NodeDesc nd;
		std::memcpy(&nd, bytes.data() + lay.NodesOffset + size_t(i) * GpuMeshFormat::NODE_BYTES, sizeof(nd));
		mesh.Parents[i] = nd.Parent;
		mesh.Pivots[i][0] = nd.Pivot[0];
		mesh.Pivots[i][1] = nd.Pivot[1];
		mesh.Pivots[i][2] = nd.Pivot[2];
		mesh.Names[i].assign(nd.Name, std::find(nd.Name, nd.Name + sizeof(nd.Name), '\0'));
	}
	auto const name_of = [&mesh](int n) { return mesh.Names[n].c_str(); };
	if (req.IsTree || req.IsAnimal) {
		if (mesh.NodeCount != 1 || mesh.Names[0] != "ROOT" || lay.SkinOffset != 0u) {
			out.Fault = req.IsTree ? "needs a single ROOT for foliage" : "needs a single ROOT for an animal";
			return;
		}
		mesh.IsTree = req.IsTree;
		mesh.Rig = GpuMeshPose::RIG_BUILDING;
	} else if (req.IsBuilding) {
		if (mesh.NodeCount == 0u || mesh.NodeCount > uint32_t(GpuMeshPose::RIG_NODES_MAX)) {
			out.Fault = "has an unsupported building node count";
			return;
		}
		mesh.Rig = GpuMeshPose::RIG_BUILDING;
	} else {
		mesh.Rig = GpuMeshPose::Find_Rig(int(mesh.NodeCount), mesh.Parents, name_of);
		if (mesh.Rig == GpuMeshPose::RIG_NONE || (req.Expected != GpuMeshPose::RIG_NONE
			? mesh.Rig != req.Expected || lay.TrackOffset != 0u
			: mesh.Rig == GpuMeshPose::RIG_INFANTRY || mesh.Rig == GpuMeshPose::RIG_TIBERIUM)) {
			out.Fault = "has an unexpected mesh rig";
			return;
		}
	}

	std::vector<GpuMeshFormat::Vertex> verts(lay.Hdr.VertexCount);
	std::memcpy(verts.data(), bytes.data() + lay.VertsOffset, verts.size() * sizeof(GpuMeshFormat::Vertex));
	out.Indices.resize(lay.Hdr.IndexCount);
	std::memcpy(out.Indices.data(), bytes.data() + lay.IndicesOffset, out.Indices.size() * sizeof(uint32_t));
	std::vector<uint8_t> lights(verts.size(), uint8_t(0));
	for (size_t i = 0; i < verts.size(); ++i) {
		lights[i] = uint8_t(verts[i].NodeIdx / GpuMeshFormat::NODE_LIGHT);
		verts[i].NodeIdx %= GpuMeshFormat::NODE_LIGHT;
	}
	std::vector<float> ways;
	if (lay.TrackOffset != 0u) {
		ways.resize(verts.size() * 3u);
		std::memcpy(ways.data(), bytes.data() + lay.TrackOffset, ways.size() * sizeof(float));
	}

	if (req.IsBuilding && out.Path.size() >= 4u) {
		std::string tsb_path = out.Path;
		tsb_path.replace(tsb_path.size() - 4u, 4u, ".TSB");
		std::vector<uint8_t> tbytes;
		if (Read_File_Bytes(tsb_path.c_str(), tbytes)) {
			GpuMeshBuildUp::Track & track = mesh.BuildUp;
			if (GpuMeshBuildUp::Validate_And_Parse(tbytes.data(), tbytes.size(), verts.data(), verts.size(), mesh.NodeCount,
				uint32_t(GpuMeshPose::RIG_NODES_MAX), track)) {
				// An added node hangs on the one it was split from, at its joint and without a name, so every pose carries it along.
				for (uint32_t n = mesh.NodeCount; n < track.NodeCount; ++n) {
					mesh.Parents[n] = int(track.Source[n]);
					std::fill(mesh.Pivots[n], mesh.Pivots[n] + 3, 0.0f);
				}
				mesh.NodeCount = track.NodeCount;
				for (size_t i = 0; i < verts.size(); ++i) {
					verts[i].NodeIdx = track.VertexNode[i];
				}
				track.VertexNode = std::vector<uint8_t>();
				out.BuildUpNote = ", build-up";
			} else {
				out.BuildUpNote = ", build-up of ANOTHER body left out";
			}
		}
	}

	if (mesh.Rig == GpuMeshPose::RIG_TITAN && mesh.NodeCount == uint32_t(GpuMeshPose::TN_COUNT)) {
		int count = int(mesh.NodeCount);
		if (GpuMeshPose::Split_Titan_Arm(mesh.Pivots, mesh.Parents, count, verts.data(), verts.size(), out.Indices.data(), out.Indices.size())) {
			mesh.NodeCount = uint32_t(count);
			mesh.Names[GpuMeshPose::TN_ARM] = "arm";
		}
	}

	mesh.IsSkinned = lay.SkinOffset != 0u;
	if (mesh.Rig == GpuMeshPose::RIG_INFANTRY) {
		mesh.WeaponNode = (mesh.NodeCount == uint32_t(GpuMeshPose::INS_COUNT))
			? int(GpuMeshPose::INS_WEAPON)
			: int(GpuMeshPose::IN_WEAPON);
	}
	float side[GpuMeshFormat::MAX_NODES] = {};		// Each node's place left of the middle.
	float rest_acc[GpuMeshFormat::MAX_NODES][3] = {};
	for (uint32_t n = 0; n < mesh.NodeCount; ++n) {
		side[n] = mesh.Pivots[n][1] + ((mesh.Parents[n] >= 0) ? side[mesh.Parents[n]] : 0.0f);
		for (int c = 0; c < 3; ++c) {
			rest_acc[n][c] = mesh.Pivots[n][c] + ((mesh.Parents[n] >= 0) ? rest_acc[mesh.Parents[n]][c] : 0.0f);
			mesh.RestPos[n][c] = rest_acc[n][c];
		}
	}
	float blo[3] = { 1.0e9f, 1.0e9f, 1.0e9f };
	float bhi[3] = { -1.0e9f, -1.0e9f, -1.0e9f };
	float best_tip_dx = 0.0f;
	out.Verts.resize(verts.size());
	for (size_t i = 0; i < verts.size(); ++i) {
		GpuMeshFormat::Vertex & src = verts[i];
		GpuVertex & dst = out.Verts[i];
		std::copy(src.Pos, src.Pos + 3, dst.Pos);
		std::copy(src.Normal, src.Normal + 3, dst.Normal);
		dst.UvNode[0] = src.Uv[0];
		dst.UvNode[1] = src.Uv[1];
		dst.UvNode[2] = float(src.NodeIdx);
		std::fill(dst.Way, dst.Way + 4, 0.0f);
		if (mesh.IsSkinned) {
			GpuMeshFormat::SkinWeights sw;
			std::memcpy(&sw, bytes.data() + lay.SkinOffset + i * GpuMeshFormat::SKIN_BYTES, sizeof(sw));
			int ord[4] = { 0, 1, 2, 3 };
			for (int a = 0; a < 3; ++a) {
				for (int b = a + 1; b < 4; ++b) {
					if (sw.Weights[ord[b]] > sw.Weights[ord[a]]) std::swap(ord[a], ord[b]);
				}
			}
			float const inv_sum = 1.0f / float(std::max(1, int(sw.Weights[0]) + int(sw.Weights[1]) + int(sw.Weights[2]) + int(sw.Weights[3])));
			uint8_t const b0 = sw.Bones[ord[0]];
			float const w0 = float(sw.Weights[ord[0]]) * inv_sum;
			float const w1 = std::min(float(sw.Weights[ord[1]]) * inv_sum, 0.99f);
			float const w2 = std::min(float(sw.Weights[ord[2]]) * inv_sum, 0.99f);
			float const w3 = std::min(float(sw.Weights[ord[3]]) * inv_sum, 0.99f);
			src.NodeIdx = uint32_t(b0);
			dst.UvNode[2] = float(b0);
			dst.Way[0] = float(sw.Bones[ord[1]]) + w1;
			dst.Way[1] = float(sw.Bones[ord[2]]) + w2;
			dst.Way[2] = float(sw.Bones[ord[3]]) + w3;
			dst.Way[3] = w0;
		} else if (!ways.empty() && req.IsTree) {
			// How far to the right and up on the screen a living plant's round takes the vertex, tactical px, and when, 0 .. 1. Below 0 it is
			// the quarter of what the vertex does besides, a whole number, and the same moment (vs_gpumesh.sc Plant_Shine).
			float const * const way = &ways[i * 3u];
			dst.Way[0] = dst.Way[1] = GpuMeshPose::INV_SQRT2 * way[0];
			dst.Way[2] = way[1] / 0.8660254f;
			dst.Way[3] = (way[2] < 0.0f) ? -4.0f * way[2] : way[2];
		} else if (!ways.empty()) {
			std::copy(&ways[i * 3u], &ways[i * 3u] + 3, dst.Way);
			dst.Way[3] = (side[src.NodeIdx] + src.Pos[1] > 0.0f) ? 1.0f : 0.0f;
		} else if (req.IsBuilding) {
			dst.Way[3] = float(lights[i]);
		}
		if (mesh.Rig == GpuMeshPose::RIG_INFANTRY && int(src.NodeIdx) == mesh.WeaponNode) {
			float const dx = src.Pos[0] - (mesh.IsSkinned ? rest_acc[mesh.WeaponNode][0] : 0.0f);
			if (dx > best_tip_dx) {
				best_tip_dx = dx;
				std::copy(src.Pos, src.Pos + 3, mesh.WeaponTip);
				mesh.HasWeaponTip = true;
			}
		}
		for (int c = 0; c < 3; ++c) {
			float const wp = (mesh.IsSkinned ? 0.0f : rest_acc[src.NodeIdx][c]) + src.Pos[c];
			blo[c] = std::min(blo[c], wp);
			bhi[c] = std::max(bhi[c], wp);
		}
	}
	if (blo[0] <= bhi[0]) {
		std::copy(blo, blo + 3, mesh.BoundsLo);
		std::copy(bhi, bhi + 3, mesh.BoundsHi);
	}

	// Compact solid-hull surface heightfield (excluding protruding barrels/flashes) for repair-arm contact.
	if (!req.IsBuilding && !req.IsTree && !req.IsAnimal && mesh.Rig != GpuMeshPose::RIG_BUILDING && mesh.Rig != GpuMeshPose::RIG_TIBERIUM) {
		auto const is_solid_node = [&](uint32_t n) -> bool {
			if (n >= mesh.NodeCount) {
				return false;
			}
			char const * const nm = mesh.Names[n].c_str();
			if (GpuMeshPose::Name_Starts(nm, "flash")) {
				return false;
			}
			if (mesh.Rig == GpuMeshPose::RIG_VEHICLE) {
				GpuMeshPose::NodeRole const r = GpuMeshPose::Node_Role(nm);
				if (r == GpuMeshPose::ROLE_BARREL || r == GpuMeshPose::ROLE_FLASH) {
					return false;
				}
			} else if (mesh.Rig == GpuMeshPose::RIG_TITAN && int(n) == GpuMeshPose::TN_BARREL) {
				return false;
			} else if (mesh.Rig == GpuMeshPose::RIG_JUGGERNAUT
				&& (int(n) == GpuMeshPose::JN_BARREL_L || int(n) == GpuMeshPose::JN_BARREL_M || int(n) == GpuMeshPose::JN_BARREL_R)) {
				return false;
			} else if (mesh.Rig == GpuMeshPose::RIG_WOLVERINE
				&& (int(n) == GpuMeshPose::WN_BARRELS_L || int(n) == GpuMeshPose::WN_BARRELS_R
					|| int(n) == GpuMeshPose::WN_FLASH_L || int(n) == GpuMeshPose::WN_FLASH_R)) {
				return false;
			} else if (mesh.Rig == GpuMeshPose::RIG_MAMMOTH
				&& (int(n) == GpuMeshPose::MN_RAIL_L || int(n) == GpuMeshPose::MN_RAIL_R)) {
				return false;
			}
			return true;
		};
		float slo[2] = { 1.0e9f, 1.0e9f };
		float shi[2] = { -1.0e9f, -1.0e9f };
		for (size_t i = 0; i < verts.size(); ++i) {
			uint32_t const n = verts[i].NodeIdx;
			if (!is_solid_node(n)) {
				continue;
			}
			float const wx = (mesh.IsSkinned ? 0.0f : rest_acc[n][0]) + verts[i].Pos[0];
			float const wy = (mesh.IsSkinned ? 0.0f : rest_acc[n][1]) + verts[i].Pos[1];
			slo[0] = std::min(slo[0], wx);
			shi[0] = std::max(shi[0], wx);
			slo[1] = std::min(slo[1], wy);
			shi[1] = std::max(shi[1], wy);
		}
		if (slo[0] < shi[0] && slo[1] < shi[1]) {
			constexpr int N = GpuMeshPose::RepairArm::SurfaceGrid::DIM;
			mesh.Surface.Valid = true;
			mesh.Surface.Lo[0] = slo[0];
			mesh.Surface.Lo[1] = slo[1];
			mesh.Surface.Hi[0] = shi[0];
			mesh.Surface.Hi[1] = shi[1];
			std::fill(mesh.Surface.Z, mesh.Surface.Z + N * N, -1.0f);
			float const inv_dx = float(N) / std::max(shi[0] - slo[0], 0.1f);
			float const inv_dy = float(N) / std::max(shi[1] - slo[1], 0.1f);
			auto const splat = [&](float x, float y, float z) {
				int const gx = std::clamp(int(std::floor((x - slo[0]) * inv_dx)), 0, N - 1);
				int const gy = std::clamp(int(std::floor((y - slo[1]) * inv_dy)), 0, N - 1);
				float & cell = mesh.Surface.Z[gy * N + gx];
				if (z > cell) {
					cell = z;
				}
			};
			auto const vert_pos = [&](uint32_t vi, float out_p[3]) {
				uint32_t const n = verts[vi].NodeIdx;
				for (int c = 0; c < 3; ++c) {
					out_p[c] = (mesh.IsSkinned ? 0.0f : rest_acc[n][c]) + verts[vi].Pos[c];
				}
			};
			for (size_t t = 0; t + 2 < out.Indices.size(); t += 3) {
				uint32_t const i0 = out.Indices[t], i1 = out.Indices[t + 1], i2 = out.Indices[t + 2];
				if (!is_solid_node(verts[i0].NodeIdx) || !is_solid_node(verts[i1].NodeIdx) || !is_solid_node(verts[i2].NodeIdx)) {
					continue;
				}
				float a[3], b[3], c[3];
				vert_pos(i0, a); vert_pos(i1, b); vert_pos(i2, c);
				splat(a[0], a[1], a[2]);
				splat(b[0], b[1], b[2]);
				splat(c[0], c[1], c[2]);
				splat((a[0] + b[0] + c[0]) / 3.0f, (a[1] + b[1] + c[1]) / 3.0f, (a[2] + b[2] + c[2]) / 3.0f);
				float const ax = (a[0] - slo[0]) * inv_dx, ay = (a[1] - slo[1]) * inv_dy;
				float const bx = (b[0] - slo[0]) * inv_dx, by = (b[1] - slo[1]) * inv_dy;
				float const cx = (c[0] - slo[0]) * inv_dx, cy = (c[1] - slo[1]) * inv_dy;
				float const denom = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
				if (std::fabs(denom) < 1.0e-5f) {
					continue;
				}
				int const x0 = std::clamp(int(std::floor(std::min({ ax, bx, cx }))), 0, N - 1);
				int const x1 = std::clamp(int(std::floor(std::max({ ax, bx, cx }))), 0, N - 1);
				int const y0 = std::clamp(int(std::floor(std::min({ ay, by, cy }))), 0, N - 1);
				int const y1 = std::clamp(int(std::floor(std::max({ ay, by, cy }))), 0, N - 1);
				float const inv_d = 1.0f / denom;
				for (int gy = y0; gy <= y1; ++gy) {
					float const py = float(gy) + 0.5f;
					for (int gx = x0; gx <= x1; ++gx) {
						float const px = float(gx) + 0.5f;
						float const u = ((px - ax) * (cy - ay) - (py - ay) * (cx - ax)) * inv_d;
						float const v = ((bx - ax) * (py - ay) - (by - ay) * (px - ax)) * inv_d;
						if (u >= -0.02f && v >= -0.02f && u + v <= 1.02f) {
							float const z = a[2] * (1.0f - u - v) + b[2] * u + c[2] * v;
							float & cell = mesh.Surface.Z[gy * N + gx];
							if (z > cell) {
								cell = z;
							}
						}
					}
				}
			}
		}
	}

	if (req.IsAnimal) {
		if (!Load_Creature(out)) {
			out.Fault = "has no .TSC beside it that fits";
			return;
		}
	} else {
		Find_Shadow_Parts(mesh, verts, out.Indices);
		Find_Size(mesh, verts, out.Indices);
	}
	if (req.IsBuilding) {
		mesh.CullBackfaces = Should_Cull_Building_Mesh(mesh, verts, out.Indices);
	}
	if (GpuMeshPose::Is_Walker(mesh.Rig)) {
		mesh.SoleToe = GpuMeshPose::RIG_TABLE[mesh.Rig].SoleToe;
		mesh.SoleHeel = GpuMeshPose::RIG_TABLE[mesh.Rig].SoleHeel;
		if (mesh.Rig != GpuMeshPose::RIG_TITAN) {
			GpuMeshPose::Measure_Sole(verts.data(), verts.size(), mesh.Pivots, mesh.SoleToe, mesh.SoleHeel);
		}
	} else if (mesh.Rig == GpuMeshPose::RIG_VEHICLE) {
		GpuMeshPose::Measure_Vehicle(int(mesh.NodeCount), mesh.Parents, mesh.Pivots, name_of, verts.data(), verts.size(),
			ways.empty() ? nullptr : ways.data(), lay.TrackPitch, mesh.Parts);
	}
	if (!req.IsBuilding && !req.IsTree && !req.IsAnimal && req.Expected == GpuMeshPose::RIG_NONE) {
		GpuMeshPose::DeployRow const * const deploy = GpuMeshPose::Find_Deploy(out.Key.c_str());
		if (deploy != nullptr && GpuMeshPose::Find_Deploy_Nodes(*deploy, mesh.Rig, int(mesh.NodeCount), name_of, mesh.DeployNode)) {
			mesh.Deploy = deploy;
		}
	}

	if (mesh.Rig == GpuMeshPose::RIG_INFANTRY && out.Path.size() >= 4u) {
		std::string tsa_path = out.Path;
		tsa_path.replace(tsa_path.size() - 4u, 4u, ".TSA");
		std::vector<uint8_t> abytes;
		if (Read_File_Bytes(tsa_path.c_str(), abytes)) {
			InfantryAnim3D::ClipSet parsed;
			if (InfantryAnim3D::Validate_And_Parse(abytes.data(), abytes.size(), parsed)
				&& parsed.NodeCount == mesh.NodeCount
				&& parsed.IsSkinned == mesh.IsSkinned) {
				for (uint32_t n = 0; n < mesh.NodeCount && n < InfantryAnim3D::MAX_NODES; ++n) {
					std::copy(mesh.RestPos[n], mesh.RestPos[n] + 3, parsed.BindPos[n]);
				}
				SoldierFeet::Measure(parsed, verts.size(), [&verts](size_t i, int & bone, float (&at)[3]) {
					bone = int(verts[i].NodeIdx);
					std::copy(verts[i].Pos, verts[i].Pos + 3, at);
				});
				SoldierAct::Measure(parsed, mesh.HasWeaponTip ? mesh.WeaponTip : nullptr);
				if (mesh.IsSkinned) {
					parsed.Pack = JumpjetPack::Measure(verts.size(), GpuMeshPose::INS_WEAPON_L, mesh.RestPos[GpuMeshPose::INS_WEAPON_L], mesh.RestPos[GpuMeshPose::INS_CHEST],
						[&verts](size_t i, int & bone, float (&at)[3]) {
							bone = int(verts[i].NodeIdx);
							std::copy(verts[i].Pos, verts[i].Pos + 3, at);
						});
				}
				mesh.InfantryClips = std::move(parsed);
			}
		}
	}

	// Measure per-model texel density on the finest pixel the game can ever draw (4x zoom, tile SS, 16x aniso, LOD bias).
	float const finest_scale = (req.IsTree || req.IsAnimal) ? 4.0f : 8.0f;
	float const finest_bias = (req.IsTree || req.IsAnimal)
		? AA3D::Combine_Mesh_Mip_Bias(ZOOM_MIP_BIAS, AA3D::AnisoMode::X16)
		: AA3D::Combine_Mesh_Mip_Bias(0.0f, AA3D::AnisoMode::X16);
	GpuMeshFormat::TexelDensity const density = GpuMeshFormat::Measure_Texel_Density(
		verts.data(), verts.size(), out.Indices.data(), out.Indices.size(),
		mesh.IsSkinned ? nullptr : mesh.RestPos, mesh.NodeCount,
		int(lay.Hdr.TexW), int(lay.Hdr.TexH), finest_scale, finest_bias, 16.0f, true, false);
	int const unseen_skip = density.SkipLevels;

	// Whole mip chains: TSM2/TSM3 ship pre-mipped (possibly BC-compressed) chains directly; TSM1 builds RGBA8 mips here.
	int const orig_w = int(lay.Hdr.TexW);
	int const orig_h = int(lay.Hdr.TexH);
	bool const half_aux = (lay.Hdr.Flags & GpuMeshFormat::FLAG_HALF_AUX) != 0u;
	int const aux_orig_w = int(lay.AuxW);
	int const aux_orig_h = int(lay.AuxH);
	out.TexFmt = lay.TexFmt;
	out.PreMipped = lay.PreMipped;
	// Keep the original dimensions for Mesh_Detail_Weight so detail-normal fade does not shift if mip 0 is skipped.
	mesh.TexSize[0] = float(orig_w);
	mesh.TexSize[1] = float(orig_h);
	mesh.HasDetail = lay.DetailOffset != 0u;
	int map_w[3] = {};
	int map_h[3] = {};
	int const map_count = mesh.HasDetail ? 3 : 2;
	std::vector<uint8_t> used;
	size_t const maps[3] = { lay.AlbedoOffset, lay.MaskOffset, lay.DetailOffset };
	if (lay.PreMipped) {
		for (int k = 0; k < map_count; ++k) {
			bool const is_aux = (k >= 1);
			int const src_w = is_aux ? aux_orig_w : orig_w;
			int const src_h = is_aux ? aux_orig_h : orig_h;
			size_t const src_bytes = is_aux ? lay.AuxMapBytes : lay.MapBytes;
			int want_skip = (is_aux && half_aux) ? std::max(0, unseen_skip - 1) : unseen_skip;
			if (req.CompactAux2048 && is_aux && !half_aux && std::max(orig_w, orig_h) >= 2048) {
				want_skip = std::max(want_skip, 1);
			}
			size_t skip_off = 0u, keep_bytes = 0u;
			int mw = src_w, mh = src_h;
			GpuMeshFormat::Drop_Mip_Levels(src_w, src_h, lay.TexFmt, want_skip, skip_off, mw, mh, keep_bytes);
			if (skip_off + keep_bytes <= src_bytes) {
				out.Maps[k].assign(bytes.data() + maps[k] + skip_off, bytes.data() + maps[k] + skip_off + keep_bytes);
				map_w[k] = mw;
				map_h[k] = mh;
			} else {
				out.Maps[k].assign(bytes.data() + maps[k], bytes.data() + maps[k] + src_bytes);
				map_w[k] = src_w;
				map_h[k] = src_h;
			}
		}
	} else {
		used = GpuMeshFormat::Used_Texels(verts.data(), out.Indices.data(), out.Indices.size(), orig_w, orig_h);
		for (int k = 0; k < map_count; ++k) {
			out.Maps[k].resize(size_t(GpuMeshFormat::Mip_Chain_Bytes(orig_w, orig_h)));
			GpuMeshFormat::Build_Mip_Chain(bytes.data() + maps[k], used, orig_w, orig_h, k == 0, out.Maps[k].data());
		}
		if (mesh.HasDetail) {
			GpuMeshFormat::Filter_Mip_Roughness(out.Maps[1].data(), bytes.data() + lay.DetailOffset, used, orig_w, orig_h);
		}
		for (int k = 0; k < map_count; ++k) {
			int want_skip = unseen_skip;
			if (req.CompactAux2048 && k >= 1 && std::max(orig_w, orig_h) >= 2048) {
				want_skip = std::max(want_skip, 1);
			}
			size_t skip_off = 0u, keep_bytes = 0u;
			int mw = orig_w, mh = orig_h;
			GpuMeshFormat::Drop_Mip_Levels(orig_w, orig_h, GpuMeshFormat::TEXFMT_RGBA8, want_skip, skip_off, mw, mh, keep_bytes);
			if (skip_off > 0u && skip_off + keep_bytes == out.Maps[k].size()) {
				out.Maps[k].erase(out.Maps[k].begin(), out.Maps[k].begin() + std::ptrdiff_t(skip_off));
				map_w[k] = mw;
				map_h[k] = mh;
			} else {
				map_w[k] = orig_w;
				map_h[k] = orig_h;
			}
		}
	}
	out.TexW = map_w[0];
	out.TexH = map_h[0];

	if (lay.NightOffset != 0u) {
		int want_skip = half_aux ? std::max(0, unseen_skip - 1) : unseen_skip;
		if (req.CompactAux2048 && !half_aux && std::max(orig_w, orig_h) >= 2048) {
			want_skip = std::max(want_skip, 1);
		}
		size_t skip_off = 0u, keep_bytes = 0u;
		int mw = aux_orig_w, mh = aux_orig_h;
		GpuMeshFormat::Drop_Mip_Levels(aux_orig_w, aux_orig_h, lay.TexFmt, want_skip, skip_off, mw, mh, keep_bytes);
		if (skip_off + keep_bytes <= lay.AuxMapBytes) {
			out.NightMap.assign(bytes.data() + lay.NightOffset + skip_off, bytes.data() + lay.NightOffset + skip_off + keep_bytes);
			out.NightW = mw;
			out.NightH = mh;
		} else {
			out.NightMap.assign(bytes.data() + lay.NightOffset, bytes.data() + lay.NightOffset + lay.AuxMapBytes);
			out.NightW = aux_orig_w;
			out.NightH = aux_orig_h;
		}
		out.NightTexFmt = lay.TexFmt;
		mesh.HasNight = true;
	} else if (req.IsBuilding && !req.NightPath.empty()) {
		std::vector<uint8_t> nbytes;
		char const * const roots[2] = { "HD\\Buildings\\", "Data\\HD\\Buildings\\" };
		for (char const * root : roots) {
			std::string const rel = std::string(root) + req.NightPath;
			if (Read_File_Bytes(rel.c_str(), nbytes)) {
				break;
			}
			if (!data_dir.empty()) {
				std::string const full = data_dir + "\\" + rel;
				if (Read_File_Bytes(full.c_str(), nbytes)) {
					break;
				}
			}
		}
		if (!nbytes.empty()) {
			int nw = 0, nh = 0, nc = 0;
			stbi_uc * const rgba = stbi_load_from_memory(nbytes.data(), int(nbytes.size()), &nw, &nh, &nc, 4);
			if (rgba != nullptr) {
				if (nw >= 1 && nh >= 1 && nw <= int(GpuMeshFormat::MAX_TEX_DIM) && nh <= int(GpuMeshFormat::MAX_TEX_DIM)) {
					out.NightMap.resize(size_t(GpuMeshFormat::Mip_Chain_Bytes(nw, nh)));
					// Only the texels the mesh wears count in the smaller levels, or the black between the islands dims the lit windows.
					if (used.empty() || nw != orig_w || nh != orig_h) {
						used = GpuMeshFormat::Used_Texels(verts.data(), out.Indices.data(), out.Indices.size(), nw, nh);
					}
					GpuMeshFormat::Build_Mip_Chain(rgba, used, nw, nh, true, out.NightMap.data());
					int want_skip = (nw == orig_w && nh == orig_h) ? unseen_skip
						: GpuMeshFormat::Measure_Texel_Density(verts.data(), verts.size(), out.Indices.data(), out.Indices.size(),
							mesh.IsSkinned ? nullptr : mesh.RestPos, mesh.NodeCount, nw, nh, finest_scale, finest_bias, 16.0f, true, false).SkipLevels;
					if (req.CompactAux2048 && std::max(nw, nh) >= 2048) {
						want_skip = std::max(want_skip, 1);
					}
					size_t skip_off = 0u, keep_bytes = 0u;
					int mw = nw, mh = nh;
					GpuMeshFormat::Drop_Mip_Levels(nw, nh, GpuMeshFormat::TEXFMT_RGBA8, want_skip, skip_off, mw, mh, keep_bytes);
					if (skip_off > 0u && skip_off + keep_bytes == out.NightMap.size()) {
						out.NightMap.erase(out.NightMap.begin(), out.NightMap.begin() + std::ptrdiff_t(skip_off));
						out.NightW = mw;
						out.NightH = mh;
					} else {
						out.NightW = nw;
						out.NightH = nh;
					}
					out.NightTexFmt = GpuMeshFormat::TEXFMT_RGBA8;
					mesh.HasNight = true;
				}
				stbi_image_free(rgba);
			}
		}
	}
	if (req.IsBuilding) {
		// Run after Used_Texels (which indexes original verts) so vertex splits never go out of bounds.
		Assign_Coplanar_Bias(out.Verts, out.Indices, mesh.CullBackfaces, mesh.BuildUp.Valid() ? mesh.BuildUp.Source : nullptr);
	}
	for (size_t i = 0; i < out.Indices.size(); i += 3u) {
		int const n = int(out.Verts[out.Indices[i]].UvNode[2] + 0.5f);
		if (n < 0 || n >= int(GpuMeshFormat::MAX_NODES)) continue;
		if (mesh.FacesTo[n] == 0u) mesh.FacesFrom[n] = uint32_t(i);
		mesh.FacesTo[n] = uint32_t(i + 3u);
	}
	mesh.Spans = Find_Spans(out.Verts);
	// Defer Cut_Wreck until the building is damaged or destroyed (GpuMesh_Want_Wreck).
	mesh.DiskPath = out.Path;
	mesh.CanWreck = req.IsBuilding && !req.IsBridge
		&& !out.Key.ends_with("_R")
		&& out.Key.find("WALL_D") == std::string::npos
		&& out.Key.find("GASAND_D") == std::string::npos
		&& mesh.NodeCount <= uint32_t(GpuMeshWreck::PIECES_MAX);

	out.PictureBytes = 0u;
	for (int k = 0; k < 3; ++k) {
		if (!out.Maps[k].empty()) {
			out.PictureBytes += GpuMeshFormat::Align_64K(out.Maps[k].size());
		}
		out.Keys[k] = Picture_Key(out.Maps[k], map_w[k], map_h[k], out.TexFmt);
	}
	if (!out.NightMap.empty()) {
		out.PictureBytes += GpuMeshFormat::Align_64K(out.NightMap.size());
	}
	out.Keys[3] = Picture_Key(out.NightMap, out.NightW, out.NightH, out.NightTexFmt);
	out.GeomBytes = GpuMeshFormat::Align_64K(out.Verts.size() * sizeof(GpuVertex))
		+ GpuMeshFormat::Align_64K(out.Indices.size() * sizeof(uint32_t));
	out.VramBytes = out.GeomBytes + out.PictureBytes;
}

// On the loader's thread: reads only the geometry prefix of a standing building and cuts its wreck pieces.
void Prepare_Wreck(LoadRequest const & req, PreparedMesh & out)
{
	out.IsWreckOnly = true;
	out.Path = req.DiskPath;
	if (req.DiskPath.empty()) {
		out.Fault = "has no path for wreck";
		return;
	}
	std::vector<uint8_t> bytes;
	GpuMeshFormat::Layout lay;
	if (!Read_Geometry_Prefix(req.DiskPath.c_str(), bytes, lay)) {
		out.Fault = "wreck geometry read failed";
		return;
	}
	if (lay.Hdr.NodeCount == 0u || lay.Hdr.NodeCount > uint32_t(GpuMeshPose::RIG_NODES_MAX)) {
		out.Fault = "wreck node count out of range";
		return;
	}
	LoadedMesh & mesh = out.Mesh;
	mesh.NodeCount = lay.Hdr.NodeCount;
	for (uint32_t i = 0; i < lay.Hdr.NodeCount; ++i) {
		GpuMeshFormat::NodeDesc nd;
		std::memcpy(&nd, bytes.data() + lay.NodesOffset + size_t(i) * GpuMeshFormat::NODE_BYTES, sizeof(nd));
		mesh.Parents[i] = nd.Parent;
		mesh.Pivots[i][0] = nd.Pivot[0];
		mesh.Pivots[i][1] = nd.Pivot[1];
		mesh.Pivots[i][2] = nd.Pivot[2];
	}
	std::vector<GpuMeshFormat::Vertex> verts(lay.Hdr.VertexCount);
	std::memcpy(verts.data(), bytes.data() + lay.VertsOffset, verts.size() * sizeof(GpuMeshFormat::Vertex));
	out.Indices.resize(lay.Hdr.IndexCount);
	std::memcpy(out.Indices.data(), bytes.data() + lay.IndicesOffset, out.Indices.size() * sizeof(uint32_t));
	std::vector<uint8_t> lights(verts.size(), uint8_t(0));
	for (size_t i = 0; i < verts.size(); ++i) {
		lights[i] = uint8_t(verts[i].NodeIdx / GpuMeshFormat::NODE_LIGHT);
		verts[i].NodeIdx %= GpuMeshFormat::NODE_LIGHT;
	}
	if (req.WreckHasBuildUp && out.Path.size() >= 4u) {
		std::string tsb_path = out.Path;
		tsb_path.replace(tsb_path.size() - 4u, 4u, ".TSB");
		std::vector<uint8_t> tbytes;
		if (Read_File_Bytes(tsb_path.c_str(), tbytes)) {
			GpuMeshBuildUp::Track & track = mesh.BuildUp;
			if (GpuMeshBuildUp::Validate_And_Parse(tbytes.data(), tbytes.size(), verts.data(), verts.size(), mesh.NodeCount,
				uint32_t(GpuMeshPose::RIG_NODES_MAX), track)) {
				for (uint32_t n = mesh.NodeCount; n < track.NodeCount; ++n) {
					mesh.Parents[n] = int(track.Source[n]);
					std::fill(mesh.Pivots[n], mesh.Pivots[n] + 3, 0.0f);
				}
				mesh.NodeCount = track.NodeCount;
				for (size_t i = 0; i < verts.size(); ++i) {
					verts[i].NodeIdx = track.VertexNode[i];
				}
				track.VertexNode = std::vector<uint8_t>();
			}
		}
	}
	for (uint32_t n = 0; n < mesh.NodeCount; ++n) {
		for (int c = 0; c < 3; ++c) {
			mesh.RestPos[n][c] = mesh.Pivots[n][c] + ((mesh.Parents[n] >= 0) ? mesh.RestPos[mesh.Parents[n]][c] : 0.0f);
		}
	}
	out.Verts.resize(verts.size());
	for (size_t i = 0; i < verts.size(); ++i) {
		GpuMeshFormat::Vertex const & src = verts[i];
		GpuVertex & dst = out.Verts[i];
		std::copy(src.Pos, src.Pos + 3, dst.Pos);
		std::copy(src.Normal, src.Normal + 3, dst.Normal);
		dst.UvNode[0] = src.Uv[0];
		dst.UvNode[1] = src.Uv[1];
		dst.UvNode[2] = float(src.NodeIdx);
		std::fill(dst.Way, dst.Way + 4, 0.0f);
		dst.Way[3] = float(lights[i]);
	}
	Assign_Coplanar_Bias(out.Verts, out.Indices, req.WreckCullBackfaces, mesh.BuildUp.Valid() ? mesh.BuildUp.Source : nullptr);
	Cut_Wreck(out);
	out.Verts.clear();
	out.Indices.clear();
	if (mesh.Wreck == nullptr) {
		out.Fault = "has no wreck pieces";
		return;
	}
	out.WreckBytes = GpuMeshFormat::Align_64K(out.WreckVerts.size() * sizeof(GpuVertex))
		+ GpuMeshFormat::Align_64K(out.WreckIndices.size() * sizeof(uint32_t));
}

// A vector given to the graphics card without another copy; the renderer frees it when it has taken it.
template<class T>
bgfx::Memory const * Hand_Over(std::vector<T> & data)
{
	std::vector<T> * const kept = new std::vector<T>(std::move(data));
	return bgfx::makeRef(kept->data(), uint32_t(kept->size() * sizeof(T)), [](void *, void * user) { delete static_cast<std::vector<T> *>(user); }, kept);
}

void Queue_Wreck(std::string const & key, LoadedMesh & mesh, bool urgent, bool pump_now);

size_t Free_Wreck(LoadedMesh & m)
{
	size_t const freed = m.WreckBytes;
	if (freed != 0u) {
		_TotalVramBytes -= freed;
		MemStats::Card[MemStats::WRECKS].fetch_sub(int64_t(freed), std::memory_order_relaxed);
		m.WreckBytes = 0u;
	}
	if (bgfx::isValid(m.WreckVb)) bgfx::destroy(m.WreckVb);
	if (bgfx::isValid(m.WreckIb)) bgfx::destroy(m.WreckIb);
	m.WreckVb = BGFX_INVALID_HANDLE;
	m.WreckIb = BGFX_INVALID_HANDLE;
	m.Wreck.reset();
	m.WreckShadow.clear();
	m.WreckSpans.clear();
	m.WreckIndexCount = 0u;
	if (m.WreckStatus == WRECK_READY) {
		m.WreckStatus = WRECK_NONE;
	}
	return freed;
}

void Free_Mesh(LoadedMesh & m)
{
	if (m.SpeculativeBytes != 0u) {
		_SpeculativeVramBytes -= m.SpeculativeBytes;
		m.SpeculativeBytes = 0u;
	}
	Free_Wreck(m);
	if (m.GeomBytes != 0u) {
		_TotalVramBytes -= m.GeomBytes;
		MemStats::Card[MemStats::MODELS].fetch_sub(int64_t(m.GeomBytes), std::memory_order_relaxed);
		m.GeomBytes = 0u;
	}
	for (bgfx::TextureHandle const texture : { m.Albedo, m.Mask, m.Detail, m.Night }) {
		size_t const freed = bgfx::isValid(texture) ? _Pictures.Give_Back(texture.idx) : 0u;
		if (freed != 0u) {
			bgfx::destroy(texture);
			_TotalVramBytes -= freed;
			MemStats::Card[MemStats::MODELS].fetch_sub(int64_t(freed), std::memory_order_relaxed);
		}
	}
	if (bgfx::isValid(m.Vb)) bgfx::destroy(m.Vb);
	if (bgfx::isValid(m.Ib)) bgfx::destroy(m.Ib);
	m = LoadedMesh();
}

void Mark_Drawn(LoadedMesh const * mesh)
{
	if (mesh == nullptr) return;
	LoadedMesh & m = const_cast<LoadedMesh &>(*mesh);
	if (!m.Drawn) {
		m.Drawn = true;
		m.IsSpeculative = false;
		m.IsSpare = false;
		if (m.SpeculativeBytes != 0u) {
			_SpeculativeVramBytes -= m.SpeculativeBytes;
			m.SpeculativeBytes = 0u;
		}
	}
}


// The model's k-th picture (PreparedMesh::Keys) from another that wears it too. True when it needs no upload any more.
bool Take_Held(PreparedMesh & p, int k)
{
	bgfx::TextureHandle * const handles[4] = { &p.Mesh.Albedo, &p.Mesh.Mask, &p.Mesh.Detail, &p.Mesh.Night };
	std::vector<uint8_t> & data = (k < 3) ? p.Maps[k] : p.NightMap;
	if (bgfx::isValid(*handles[k])) return true;
	int const held = data.empty() ? GpuMeshPictures::NONE : _Pictures.Take(p.Keys[k]);
	if (held == GpuMeshPictures::NONE) return false;
	handles[k]->idx = uint16_t(held);
	p.HeldBytes += GpuMeshFormat::Align_64K(data.size());
	std::vector<uint8_t>().swap(data);
	return true;
}

// One piece of the prepared model for the graphics card; the last one makes it ready to be drawn.
void Upload_Step(PreparedMesh & p)
{
	LoadedMesh & mesh = p.Mesh;
	uint64_t const tflags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC;
	// Whether there was something to do: a picture that is there already costs this step nothing.
	auto const upload = [&](int k, bgfx::TextureHandle & texture) {
		std::vector<uint8_t> & data = (k < 3) ? p.Maps[k] : p.NightMap;
		// Empty as well once the graphics card has refused it: the step that passes it again makes no texture of nothing.
		if (Take_Held(p, k) || data.empty()) return false;
		GpuMeshPictures::Key const & key = p.Keys[k];
		size_t const card_bytes = GpuMeshFormat::Align_64K(data.size());
		texture = bgfx::createTexture2D(uint16_t(key.Width), uint16_t(key.Height), true, 1, Tex_Format_To_Bgfx((k < 3) ? p.TexFmt : p.NightTexFmt),
			tflags, Hand_Over(data));
		if (bgfx::isValid(texture)) {
			_Pictures.Add(key, texture.idx, card_bytes);
			_TotalVramBytes += card_bytes;
			MemStats::Card[MemStats::MODELS].fetch_add(int64_t(card_bytes), std::memory_order_relaxed);
			p.NewPictureBytes += card_bytes;
		}
		return true;
	};
	bool const compressed = p.PreMipped && p.TexFmt != GpuMeshFormat::TEXFMT_RGBA8;
	switch (p.UploadStep++) {
		case 0: {
			size_t const vb_bytes = GpuMeshFormat::Align_64K(p.Verts.size() * sizeof(GpuVertex));
			size_t const ib_bytes = GpuMeshFormat::Align_64K(p.Indices.size() * sizeof(uint32_t));
			mesh.Vb = bgfx::createVertexBuffer(Hand_Over(p.Verts), _Layout);
			mesh.Ib = bgfx::createIndexBuffer(Hand_Over(p.Indices), BGFX_BUFFER_INDEX32);
			mesh.GeomBytes = (bgfx::isValid(mesh.Vb) ? vb_bytes : 0u) + (bgfx::isValid(mesh.Ib) ? ib_bytes : 0u);
			if (mesh.GeomBytes != 0u) {
				_TotalVramBytes += mesh.GeomBytes;
				MemStats::Card[MemStats::MODELS].fetch_add(int64_t(mesh.GeomBytes), std::memory_order_relaxed);
			}
			if (!compressed) return;
			[[fallthrough]];
		}
		case 1:
			if (upload(0, mesh.Albedo) && !compressed) return;
			[[fallthrough]];
		case 2:
			if (upload(1, mesh.Mask) && !compressed && (mesh.HasDetail || mesh.HasNight)) return;
			[[fallthrough]];
		case 3:
			if (mesh.HasDetail) {
				bool const is_new = upload(2, mesh.Detail);
				mesh.HasDetail = bgfx::isValid(mesh.Detail);
				if (is_new && !compressed && mesh.HasNight) return;
			}
			[[fallthrough]];
		case 4:
			if (mesh.HasNight) {
				upload(3, mesh.Night);
				mesh.HasNight = bgfx::isValid(mesh.Night);
			}
			break;
	}
	mesh.Valid = bgfx::isValid(mesh.Vb) && bgfx::isValid(mesh.Ib) && bgfx::isValid(mesh.Albedo) && bgfx::isValid(mesh.Mask) && (!mesh.HasNight || bgfx::isValid(mesh.Night));
	auto const it = _Meshes.find(p.Key);
	if (it == _Meshes.end()) {
		Free_Mesh(mesh);
		_ReadyQueue.pop_front();
		return;
	}
	LoadedMesh & cached = it->second;
	if (mesh.Valid) {
		bool const is_ahead = cached.IsAhead;
		bool const is_spare = cached.IsSpare;
		bool const is_spec = cached.IsSpeculative;
		bool const want_wreck = cached.WantWreck;
		bool const want_urgent = cached.WantWreckUrgent;
		mesh.IsAhead = is_ahead;
		mesh.IsSpare = is_spare;
		mesh.IsSpeculative = is_spec;
		mesh.Drawn = false;
		mesh.VramBytes = mesh.GeomBytes;
		mesh.LastUsedPicture = _Picture;
		if (mesh.IsSpeculative) {
			mesh.SpeculativeBytes = mesh.GeomBytes + p.NewPictureBytes;
			_SpeculativeVramBytes += mesh.SpeculativeBytes;
		}
		_FilesLoaded++;
		DebugString("[GPUMESH] loaded %s (%s, %u nodes, %u tris, %dx%d %s, %.1f MB (%.1f held already)%s%s%s%s%s%s, reach %d) in %.0f ms aside\n",
			p.Path.c_str(), GpuMeshPose::Rig_Name(mesh.Rig), mesh.NodeCount, mesh.IndexCount / 3u, p.TexW, p.TexH,
			Tex_Format_Name(p.TexFmt), double(p.VramBytes) / (1024.0 * 1024.0), double(p.HeldBytes) / (1024.0 * 1024.0),
			mesh.HasDetail ? ", detail" : "", mesh.HasNight ? ", night" : "", (mesh.Parts.BeltPitch > 0.0f) ? ", belts" : "",
			mesh.IsSkinned ? ", skin" : "", (mesh.InfantryClips.Valid || mesh.Creature.Valid()) ? ", anim" : "", p.BuildUpNote, int(mesh.Reach), p.Ms);
		cached = std::move(mesh);
		cached.Settled = true;
		if (want_wreck && cached.CanWreck) {
			Queue_Wreck(p.Key, cached, want_urgent, false);
		}
	} else {
		DebugString("[GPUMESH] no room on the graphics card for %s\n", p.Path.c_str());
		Free_Mesh(mesh);
		cached.Settled = true;
	}
	_ReadyQueue.pop_front();
}


int64_t Card_Budget_Bytes(void)
{
	bgfx::Stats const * const stats = bgfx::getStats();
	int64_t card_max = (stats != nullptr && stats->gpuMemoryMax > 0) ? stats->gpuMemoryMax : 0;
	int64_t const limit = MemStats::Card_Limit.load(std::memory_order_relaxed);
	if (limit > 0) {
		card_max = (card_max > 0) ? std::min(card_max, limit) : limit;
	}
	return card_max;
}


size_t Base_Vram_Budget(void)
{
	size_t budget = VRAM_BUDGET_BYTES;
	int64_t const card_max = Card_Budget_Bytes();
	if (card_max > 0) {
		budget = std::clamp(size_t(card_max / 2), size_t(128) << 20, VRAM_BUDGET_BYTES);
		// A card that can spare more keeps the models of a whole city: one thrown out is seen again as its sprite until it is loaded again.
		int64_t const most = int64_t(VRAM_BUDGET_BYTES) * (sizeof(void *) > 4 ? 3 : 1);
		budget = std::max(budget, size_t(std::min(card_max / 4, most)));
	}
	return budget;
}


size_t Vram_Budget(void)
{
	size_t const base = Base_Vram_Budget();
	return _Pressure.Active ? std::min(_Pressure.Limit, base) : base;
}


void Evict_Idle_Wrecks(unsigned min_idle = WRECK_IDLE_FRAMES, size_t target_total = 0u, LoadClock::time_point deadline = LoadClock::time_point::max())
{
	unsigned const safe_idle = std::max(min_idle, 2u);
	for (auto & kv : _Meshes) {
		if (target_total != 0u && _TotalVramBytes <= target_total) {
			break;
		}
		if (LoadClock::now() >= deadline) {
			break;
		}
		LoadedMesh & m = kv.second;
		if (!m.Valid || m.WreckStatus != WRECK_READY || m.WreckBytes == 0u) {
			continue;
		}
		if (_Picture < m.LastWreckPicture || _Picture - m.LastWreckPicture < safe_idle) {
			continue;
		}
		size_t const freed = Free_Wreck(m);
		GpuMeshCache::Note_Pressure_Release(_Pressure, _Picture, freed);
		DebugString("[GPUMESH] freed idle wreck %s (%.2f MB, total %.1f MB)\n",
			kv.first.c_str(), double(freed) / (1024.0 * 1024.0), double(_TotalVramBytes) / (1024.0 * 1024.0));
	}
}


bool Evict_Speculative_If_Needed(size_t incoming, LoadClock::time_point deadline, unsigned grace)
{
	size_t const cap = GpuMeshCache::SPECULATIVE_BUDGET_BYTES;
	if (incoming > cap) {
		return false;
	}
	while (_SpeculativeVramBytes > cap - incoming) {
		if (LoadClock::now() >= deadline) return false;
		std::vector<decltype(_Meshes)::iterator> entries;
		std::vector<GpuMeshCache::ResidentMeta> metas;
		entries.reserve(_Meshes.size());
		metas.reserve(_Meshes.size());
		for (auto it = _Meshes.begin(); it != _Meshes.end(); ++it) {
			if (!it->second.Valid || it->second.Drawn || !it->second.IsSpeculative) continue;
			entries.push_back(it);
			GpuMeshCache::ResidentMeta m;
			m.LastUsedPicture = it->second.LastUsedPicture;
			m.VramBytes = it->second.SpeculativeBytes;
			m.Valid = true;
			m.Pinned = (_Picture - m.LastUsedPicture <= 1u) || (it->second.WreckStatus == WRECK_QUEUED);
			m.NeverDrawn = true;
			m.Speculative = true;
			m.IsSpare = it->second.IsSpare;
			metas.push_back(m);
		}
		int const victim = GpuMeshCache::Pick_Speculative_Victim(metas.data(), metas.size(), _Picture, grace);
		if (victim < 0) {
			break;
		}
		auto it = entries[size_t(victim)];
		size_t const before = _TotalVramBytes;
		Free_Mesh(it->second);
		size_t const freed = before - _TotalVramBytes;
		GpuMeshCache::Note_Pressure_Release(_Pressure, _Picture, freed);
		DebugString("[GPUMESH] evicted speculative %s (%.1f MB, unseen %.1f MB)\n",
			it->first.c_str(), double(freed) / (1024.0 * 1024.0), double(_SpeculativeVramBytes) / (1024.0 * 1024.0));
		_Meshes.erase(it);
	}
	return _SpeculativeVramBytes <= cap - incoming;
}


void Evict_Aged_Speculative_Ahead(void)
{
	int evicted = 0;
	while (evicted < MAX_IDLE_EVICT_PER_FRAME
		&& _SpeculativeVramBytes + GpuMeshCache::SPECULATIVE_SPARE_MARGIN >= GpuMeshCache::SPECULATIVE_BUDGET_BYTES) {
		std::vector<decltype(_Meshes)::iterator> entries;
		std::vector<GpuMeshCache::ResidentMeta> metas;
		entries.reserve(_Meshes.size());
		metas.reserve(_Meshes.size());
		for (auto it = _Meshes.begin(); it != _Meshes.end(); ++it) {
			if (!it->second.Valid || it->second.Drawn || !it->second.IsSpeculative || it->second.IsSpare) continue;
			entries.push_back(it);
			GpuMeshCache::ResidentMeta m;
			m.LastUsedPicture = it->second.LastUsedPicture;
			m.VramBytes = it->second.SpeculativeBytes;
			m.Valid = true;
			m.Pinned = (_Picture - m.LastUsedPicture <= 1u) || (it->second.WreckStatus == WRECK_QUEUED);
			m.NeverDrawn = true;
			m.Speculative = true;
			m.IsSpare = false;
			metas.push_back(m);
		}
		int const victim = GpuMeshCache::Pick_Aged_Ahead_Victim(metas.data(), metas.size(), _Picture,
			_SpeculativeVramBytes, GpuMeshCache::SPECULATIVE_BUDGET_BYTES, GpuMeshCache::SPECULATIVE_SPARE_MARGIN);
		if (victim < 0) {
			break;
		}
		auto it = entries[size_t(victim)];
		size_t const before = _TotalVramBytes;
		Free_Mesh(it->second);
		size_t const freed = before - _TotalVramBytes;
		GpuMeshCache::Note_Pressure_Release(_Pressure, _Picture, freed);
		DebugString("[GPUMESH] aged speculative ahead %s (%.1f MB, unseen %.1f MB)\n",
			it->first.c_str(), double(freed) / (1024.0 * 1024.0), double(_SpeculativeVramBytes) / (1024.0 * 1024.0));
		_Meshes.erase(it);
		++evicted;
	}
}


bool Evict_Lru_If_Needed(size_t incoming = 0u, LoadClock::time_point deadline = LoadClock::time_point::max(), bool is_ahead = false, bool allow_base_budget = false)
{
	if (_TotalVramBytes == 0u && incoming == 0u) return true;
	size_t const budget = Vram_Budget();
	size_t const base_budget = Base_Vram_Budget();
	size_t const hard_budget = allow_base_budget ? std::max(budget, base_budget) : budget;
	if (incoming > hard_budget) return false;
	size_t const target = GpuMeshCache::Evict_Target_Bytes(budget, base_budget, incoming, allow_base_budget);
	if (_TotalVramBytes > target) {
		Evict_Idle_Wrecks(incoming ? 2u : 120u, target, deadline);
	}
	unsigned const drawn_grace = is_ahead ? AHEAD_IDLE_FRAMES
		: (incoming ? 2u : (_Pressure.Active ? PRESSURE_DRAWN_IDLE_FRAMES : EVICT_IDLE_FRAMES));
	unsigned const unseen_grace = is_ahead ? AHEAD_IDLE_FRAMES
		: (incoming ? 2u : (_Pressure.Active ? PRESSURE_UNSEEN_IDLE_FRAMES : EVICT_IDLE_FRAMES));
	unsigned const spec_grace = (incoming || _Pressure.Active) ? 2u : AHEAD_IDLE_FRAMES;
	int const max_evictions = (incoming == 0u) ? MAX_IDLE_EVICT_PER_FRAME : std::numeric_limits<int>::max();
	int evicted = 0;
	while (_TotalVramBytes > target && evicted < max_evictions) {
		if (LoadClock::now() >= deadline) return false;
		std::vector<decltype(_Meshes)::iterator> entries;
		std::vector<GpuMeshCache::ResidentMeta> metas;
		entries.reserve(_Meshes.size());
		metas.reserve(_Meshes.size());
		for (auto it = _Meshes.begin(); it != _Meshes.end(); ++it) {
			if (!it->second.Valid) continue;
			entries.push_back(it);
			GpuMeshCache::ResidentMeta m;
			m.LastUsedPicture = it->second.LastUsedPicture;
			m.VramBytes = it->second.GeomBytes;
			m.Valid = true;
			m.Pinned = (_Picture - m.LastUsedPicture <= 1u) || (it->second.WreckStatus == WRECK_QUEUED);
			m.NeverDrawn = !it->second.Drawn;
			m.Speculative = it->second.IsSpeculative;
			m.IsSpare = it->second.IsSpare;
			if (it->second.IsTree && !m.Pinned && !m.Speculative && _Picture - m.LastUsedPicture < PLANT_IDLE_FRAMES) {
				// Keep plants behind idle non-tree models (both on visible loads and under card pressure).
				m.NeverDrawn = false;
				m.LastUsedPicture = std::max(m.LastUsedPicture, _Picture - std::min(drawn_grace, _Picture));
			}
			metas.push_back(m);
		}
		int const victim = GpuMeshCache::Pick_Evict_Victim(metas.data(), metas.size(), _Picture, drawn_grace, unseen_grace, spec_grace);
		if (victim < 0) {
			break;
		}
		auto it = entries[size_t(victim)];
		size_t const before = _TotalVramBytes;
		Free_Mesh(it->second);
		size_t const freed = before - _TotalVramBytes;
		GpuMeshCache::Note_Pressure_Release(_Pressure, _Picture, freed);
		DebugString("[GPUMESH] evicted %s (%.1f MB, total %.1f MB)\n",
			it->first.c_str(), double(freed) / (1024.0 * 1024.0), double(_TotalVramBytes) / (1024.0 * 1024.0));
		_Meshes.erase(it);
		++evicted;
	}
	return _TotalVramBytes <= target || (allow_base_budget && _TotalVramBytes + incoming <= hard_budget);
}


std::unique_ptr<PreparedMesh> Load_Aside(LoadRequest req, std::string data_dir)
{
	std::unique_ptr<PreparedMesh> out = std::make_unique<PreparedMesh>();
	out->Key = req.Key;
	out->IsWreckOnly = req.IsWreckOnly;
	auto const start = LoadClock::now();
	try {
		if (req.IsWreckOnly) {
			Prepare_Wreck(req, *out);
		} else {
			Prepare_Mesh(req, *out, data_dir);
		}
	} catch (std::exception const & fault) {
		out->Fault = fault.what();
	}
	out->Ms = std::chrono::duration<double, std::milli>(LoadClock::now() - start).count();
	return out;
}


// Only the main thread owns the queues, the cache and the graphics handles.
LoadWorker * Pump_Workers(LoadClock::time_point deadline)
{
	LoadWorker * pending = nullptr;
	size_t active = 0;
	for (auto & worker : _Workers) {
		if (!worker.Result.valid()) continue;
		if (worker.Result.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
			pending = &worker;
			++active;
			continue;
		}
		try {
			std::unique_ptr<PreparedMesh> prepared = worker.Result.get();
			if (prepared->IsWreckOnly) {
				// Upload wrecks ahead of queued regular models without disturbing an active multi-step upload.
				auto pos = _ReadyQueue.begin();
				if (pos != _ReadyQueue.end() && (*pos)->UploadStep > 0) {
					++pos;
				}
				_ReadyQueue.insert(pos, std::move(prepared));
			} else {
				_ReadyQueue.push_back(std::move(prepared));
			}
		} catch (std::exception const & fault) {
			DebugString("[GPUMESH] %s: %s\n", worker.Key.c_str(), fault.what());
			auto const it = _Meshes.find(worker.Key);
			if (it != _Meshes.end()) {
				if (worker.IsWreckOnly) {
					if (it->second.WreckStatus == WRECK_QUEUED) it->second.WreckStatus = WRECK_FAILED;
				} else {
					it->second.Settled = true;
				}
			}
		}
	}

	// Bound decoded files too when uploads lag behind disk reads, while letting urgent wrecks start immediately.
	std::vector<GpuMeshCache::PendingMeta> metas;
	for (auto & worker : _Workers) {
		if (_LoadQueue.empty()) break;
		if (worker.Result.valid()) continue;
		if (LoadClock::now() >= deadline) break;
		if (metas.empty()) {
			metas.reserve(_LoadQueue.size());
			for (LoadRequest const & q : _LoadQueue) {
				metas.push_back(q.Meta);
			}
		}
		int const pick = GpuMeshCache::Pick_Next_Load(metas.data(), metas.size());
		if (pick < 0) break;
		LoadRequest const & req = _LoadQueue[size_t(pick)];
		size_t const backlog_cap = req.Meta.Urgent ? (4 * _Workers.size()) : (2 * _Workers.size());
		if (_ReadyQueue.size() + active >= backlog_cap) break;
		try {
			worker.Key = req.Key;
			worker.IsWreckOnly = req.IsWreckOnly;
			worker.Result = std::async(std::launch::async, Load_Aside, req, Data_Directory_Name());
		} catch (std::exception const &) {
			break;	// Leave the request queued for the next pump.
		}
		_LoadQueue.erase(_LoadQueue.begin() + pick);
		metas.erase(metas.begin() + pick);
		pending = &worker;
		++active;
	}
	return pending;
}


void Queue_Wreck(std::string const & key, LoadedMesh & mesh, bool urgent, bool pump_now)
{
	if (!mesh.Valid || !mesh.CanWreck || mesh.WreckStatus == WRECK_FAILED) {
		return;
	}
	mesh.LastWreckPicture = _Picture;
	if (urgent) {
		mesh.LastUsedPicture = _Picture;
	}
	if (mesh.WreckStatus == WRECK_READY) {
		return;
	}
	if (mesh.WreckStatus == WRECK_QUEUED) {
		if (urgent) {
			for (LoadRequest & q : _LoadQueue) {
				if (q.IsWreckOnly && q.Key == key) {
					q.Meta.Urgent = true;
					q.Meta.LastRequestedPicture = _Picture;
					q.Meta.RequestHits++;
					break;
				}
			}
		}
		if (pump_now && _Ready) {
			Pump_Workers(LoadClock::now() + std::chrono::milliseconds(1));
		}
		return;
	}
	LoadRequest req;
	req.IsWreckOnly = true;
	req.Key = key;
	req.DiskPath = mesh.DiskPath;
	req.WreckCullBackfaces = mesh.CullBackfaces;
	req.WreckHasBuildUp = mesh.BuildUp.Valid();
	req.Meta = { _Picture, urgent ? 2u : 1u, _NextEnqueueSeq++, urgent, false };
	mesh.WreckStatus = WRECK_QUEUED;
	_LoadQueue.push_back(std::move(req));
	if (pump_now && _Ready) {
		Pump_Workers(LoadClock::now() + std::chrono::milliseconds(1));
	}
}


void Upload_Wreck(PreparedMesh & p, LoadClock::time_point deadline)
{
	auto const it = _Meshes.find(p.Key);
	if (it == _Meshes.end() || !it->second.Valid || !it->second.CanWreck) {
		_ReadyQueue.pop_front();
		return;
	}
	LoadedMesh & cached = it->second;
	if (!p.Fault.empty() || p.Mesh.Wreck == nullptr) {
		if (!p.Fault.empty()) DebugString("[GPUMESH] wreck %s %s\n", p.Path.c_str(), p.Fault.c_str());
		cached.WreckStatus = WRECK_FAILED;
		_ReadyQueue.pop_front();
		return;
	}
	if (cached.WreckStatus == WRECK_READY && cached.Wreck != nullptr) {
		cached.LastWreckPicture = _Picture;
		_ReadyQueue.pop_front();
		return;
	}
	size_t const vb_bytes = GpuMeshFormat::Align_64K(p.WreckVerts.size() * sizeof(GpuVertex));
	size_t const ib_bytes = GpuMeshFormat::Align_64K(p.WreckIndices.size() * sizeof(uint32_t));
	size_t const incoming = vb_bytes + ib_bytes;
	if (!Evict_Lru_If_Needed(incoming, deadline, false, true)) {
		if (LoadClock::now() >= deadline) return;
		cached.WreckStatus = WRECK_NONE;
		_ReadyQueue.pop_front();
		return;
	}
	cached.WreckVb = bgfx::createVertexBuffer(Hand_Over(p.WreckVerts), _Layout);
	cached.WreckIb = bgfx::createIndexBuffer(Hand_Over(p.WreckIndices), BGFX_BUFFER_INDEX32);
	if (!bgfx::isValid(cached.WreckVb) || !bgfx::isValid(cached.WreckIb)) {
		if (bgfx::isValid(cached.WreckVb)) bgfx::destroy(cached.WreckVb);
		if (bgfx::isValid(cached.WreckIb)) bgfx::destroy(cached.WreckIb);
		cached.WreckVb = BGFX_INVALID_HANDLE;
		cached.WreckIb = BGFX_INVALID_HANDLE;
		cached.WreckStatus = WRECK_FAILED;
		_ReadyQueue.pop_front();
		return;
	}
	cached.Wreck = std::move(p.Mesh.Wreck);
	cached.WreckShadow = std::move(p.Mesh.WreckShadow);
	cached.WreckSpans = std::move(p.Mesh.WreckSpans);
	cached.WreckIndexCount = p.Mesh.WreckIndexCount;
	cached.WreckBytes = incoming;
	cached.WreckStatus = WRECK_READY;
	cached.LastWreckPicture = _Picture;
	_TotalVramBytes += incoming;
	MemStats::Card[MemStats::WRECKS].fetch_add(int64_t(incoming), std::memory_order_relaxed);
	DebugString("[GPUMESH] wreck %s (%d pieces, %.2f MB) in %.1f ms aside\n",
		p.Path.c_str(), cached.Wreck->Count, double(incoming) / (1024.0 * 1024.0), p.Ms);
	_ReadyQueue.pop_front();
}


void Load_On(int budget_ms, bool preload)
{
	if (!_Ready || budget_ms <= 0) return;
	FrameProf::Scope prof_load(FrameProf::S_Mesh_Load);
	auto const deadline = LoadClock::now() + std::chrono::milliseconds(budget_ms);
	while (LoadClock::now() < deadline) {
		LoadWorker * const pending = Pump_Workers(deadline);
		if (_ReadyQueue.empty()) {
			if (!preload || !pending || LoadClock::now() >= deadline) return;
			pending->Result.wait_until(std::min(deadline, LoadClock::now() + std::chrono::milliseconds(1)));
			continue;
		}

		PreparedMesh & p = *_ReadyQueue.front();
		if (p.IsWreckOnly) {
			Upload_Wreck(p, deadline);
			continue;
		}
		auto const it = _Meshes.find(p.Key);
		if (it == _Meshes.end()) {
			Free_Mesh(p.Mesh);
			_ReadyQueue.pop_front();
			continue;
		}
		if (p.Path.empty() || !p.Fault.empty()) {
			if (!p.Path.empty()) DebugString("[GPUMESH] %s %s\n", p.Path.c_str(), p.Fault.c_str());
			it->second.Settled = true;
			_ReadyQueue.pop_front();
			continue;
		}
		bool const is_ahead = it->second.IsAhead;
		bool const is_spare = it->second.IsSpare;
		bool const is_spec = it->second.IsSpeculative && !it->second.Drawn;
		if (p.UploadStep == 0) {
			// First of all, so that making room for the rest does not throw them out.
			for (int k = 0; k < 4; ++k) Take_Held(p, k);
			size_t const incoming = (p.VramBytes > p.HeldBytes) ? (p.VramBytes - p.HeldBytes) : 0u;
			// SPARE never churns out other SPARE models; higher-priority AHEAD loads displace stale SPARE first, then stale unseen AHEAD models.
			bool const spec_fits = !is_spec
				|| (is_spare
					? (_SpeculativeVramBytes + incoming <= GpuMeshCache::SPECULATIVE_BUDGET_BYTES)
					: Evict_Speculative_If_Needed(incoming, deadline, AHEAD_IDLE_FRAMES));
			if (!spec_fits) {
				if (LoadClock::now() >= deadline) return;
				it->second.RetryPicture = _Picture + AHEAD_RETRY;
				it->second.Settled = true;
				Free_Mesh(p.Mesh);
				_ReadyQueue.pop_front();
				continue;
			}
			if (!Evict_Lru_If_Needed(incoming, deadline, is_ahead, !is_ahead)) {
				if (LoadClock::now() >= deadline) return;
				if (incoming <= (is_ahead ? Vram_Budget() : Base_Vram_Budget())) {
					if (preload) return;
					// Retry after the pinned working set has had a chance to change.
					it->second.RetryPicture = _Picture + (is_ahead ? AHEAD_RETRY : 60u);
				}
				it->second.Settled = true;
				Free_Mesh(p.Mesh);
				_ReadyQueue.pop_front();
				continue;
			}
		}
		if (LoadClock::now() >= deadline) return;
		Upload_Step(p);
	}
}


// How many files are asked for and not on the graphics card yet.
size_t Waiting(void)
{
	size_t count = _LoadQueue.size() + _ReadyQueue.size();
	for (LoadWorker const & worker : _Workers) {
		count += worker.Result.valid() ? 1u : 0u;
	}
	return count;
}


LoadedMesh const * Find_Or_Load_Request(LoadRequest const & req)
{
	if (req.Key.empty()) {
		return nullptr;
	}
	auto it = _Meshes.find(req.Key);
	bool const is_now = _Asking == GpuMeshAsking::NOW;
	bool const is_spare = (_Asking == GpuMeshAsking::SPARE || _Asking == GpuMeshAsking::PRELOAD_SPARE);
	bool is_drawn_flat = false;
	if (it != _Meshes.end() && it->second.RetryPicture && (_Picture >= it->second.RetryPicture || (is_now && it->second.IsAhead))) {
		is_drawn_flat = !it->second.IsAhead;
		_Meshes.erase(it);
		it = _Meshes.end();
	}
	if (it != _Meshes.end()) {
		if (it->second.Valid) {
			if (!is_spare) it->second.LastUsedPicture = _Picture;
			return &it->second;
		}
		if (is_now && it->second.IsAhead) {
			it->second.IsAhead = false;
			it->second.IsSpare = false;
			it->second.IsSpeculative = false;
			it->second.Asked = LoadClock::now();
		} else if (!is_spare && it->second.IsSpare) {
			it->second.IsSpare = false;
		}
		if (!it->second.Settled && !is_spare) {
			for (LoadRequest & q : _LoadQueue) {
				if (!q.IsWreckOnly && q.Key == req.Key) {
					q.Meta.IsSpare = false;
					q.Meta.LastRequestedPicture = is_now ? _Picture : std::max(q.Meta.LastRequestedPicture, _Picture - std::min(_Picture, 1u));
					q.Meta.RequestHits++;
					break;
				}
			}
		}
		return nullptr;
	}
	if (!Ensure_Init()) {
		return nullptr;
	}
	if (_Asking == GpuMeshAsking::AHEAD && Waiting() >= AHEAD_WAITING) {
		_AheadLeftOut = true;
		return nullptr;
	}
	if (_Asking == GpuMeshAsking::SPARE && !GpuMeshAsking::Has_Spare()) {
		return nullptr;
	}
	if (_Asking == GpuMeshAsking::PRELOAD_SPARE) {
		if (_Pressure.Active || _SpeculativeVramBytes + GpuMeshCache::SPECULATIVE_SPARE_MARGIN >= GpuMeshCache::SPECULATIVE_BUDGET_BYTES) {
			return nullptr;
		}
		size_t queued_spare = 0u;
		for (LoadRequest const & q : _LoadQueue) {
			if (q.Meta.IsSpare) ++queued_spare;
		}
		if (queued_spare >= PRELOAD_SPARE_QUEUE_MAX) {
			return nullptr;
		}
	}
	// The placeholder reserves this key through queueing, preparation and upload.
	LoadedMesh & placeholder = _Meshes.emplace(req.Key, LoadedMesh()).first->second;
	placeholder.IsAhead = !is_now;
	placeholder.IsSpare = is_spare;
	placeholder.IsSpeculative = !is_now;
	if (is_drawn_flat) {
		placeholder.Asked = LoadClock::time_point();	// Nothing waits for this try: its flat picture stays until the model is there.
	}
	LoadRequest queued = req;
	queued.CompactAux2048 = GpuMeshCache::Compact_Aux_Maps_For_Budget(Card_Budget_Bytes());
	queued.Meta = { is_now ? _Picture : _Picture - std::min(_Picture, 1u), 1u, _NextEnqueueSeq++, false, is_spare };
	_LoadQueue.push_back(std::move(queued));
	return nullptr;
}

// One that is loaded, as Find_Or_Load_Request would answer it, before a request is made up for it.
LoadedMesh const * Find_Ready(MeshKey const & key)
{
	auto const it = _Meshes.find(key.View());
	if (it == _Meshes.end() || !it->second.Valid || it->second.RetryPicture != 0u) {
		return nullptr;
	}
	if (_Asking != GpuMeshAsking::SPARE && _Asking != GpuMeshAsking::PRELOAD_SPARE) it->second.LastUsedPicture = _Picture;
	return &it->second;
}

// One that is loaded, kept for this picture; asks for nothing.
LoadedMesh const * Find_Loaded(char const * name)
{
	auto const it = _Meshes.find(MeshKey(name).View());
	if (it == _Meshes.end() || !it->second.Valid) {
		return nullptr;
	}
	it->second.LastUsedPicture = _Picture;
	return &it->second;
}

LoadedMesh const * Find_Or_Load(char const * name)
{
	if (LoadedMesh const * const ready = Find_Ready(MeshKey(name))) {
		return ready;
	}
	LoadRequest req;
	req.Key = Upper_Name(name);
	return Find_Or_Load_Request(req);
}

/*
 * The sun the voxel vehicles and the sprites are lit by (gpusprite.h GpuSunState), in the mesh's world axes; without one,
 * the direction the painted shadow falls from.
 */
void Fill_Sun(float params[PARAM_UNIFORM_VECS][4])
{
	float const h = GpuMeshPose::INV_SQRT2;
	float right = 0.0f, rise = 0.0f;
	Shadow_Fall(right, rise);
	float dir[3] = { -h * (right - 2.0f * rise), -h * (right + 2.0f * rise), 1.0f };
	params[3][3] = 1.0f;
	params[9][0] = params[9][1] = params[9][2] = 1.0f;
	GpuSunState sun;
	if (GpuSprite_Get_Sun(sun)) {
		dir[0] = h * (sun.Ground[0] + sun.Ground[1]);
		dir[1] = h * (sun.Ground[0] - sun.Ground[1]);
		dir[2] = sun.Ground[2];
		params[3][3] = sun.VoxelKeep;
		std::copy(sun.Rgb, sun.Rgb + 3, params[9]);
	}
	float const len = std::max(std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]), 1.0e-4f);
	for (int i = 0; i < 3; ++i) {
		params[3][i] = dir[i] / len;
	}
}

// Do the light pass and the material pass run on this frame's world? Then a mesh's pixels are marked as vehicles lit per pixel.
bool Lit_Per_Pixel(void)
{
	return GpuSprite_Light_Frame() && GpuTerrain_Get_Material_Fb(nullptr);
}

// Where the shadow's outline has its middle (tactical px).
void Shadow_Point(DrawEntry const & e, float out[2])
{
	out[0] = e.Inst.GroundShadow ? e.Inst.ShadowX : e.Inst.DrawX;
	out[1] = e.Inst.GroundShadow ? e.Inst.ShadowY : e.Inst.DrawY + e.Inst.ShadowDrop;
}

// How high the ground is that a machine's shadow falls on (gpumesh.h, GroundLevel).
float Ground_Level(DrawEntry const & e)
{
	if (e.Inst.GroundLevel > GpuMeshInstance::BY_DEPTH) {
		return e.Inst.GroundLevel;
	}
	return -(e.Inst.GroundShadow ? float(e.Inst.ShadowZAdjust) : float(e.Inst.ZAdjust) + e.Inst.ShadowDrop);
}

// How high its draw point is over the ground of its shadow, tactical px. Below 0 for a machine on uneven ground whose plane lies over that point.
float Over_Shadow(DrawEntry const & e)
{
	float at[2];
	Shadow_Point(e, at);
	return std::max(at[1] - e.Inst.DrawY, std::min(e.Inst.ShadowLift, 0.0f) * GpuMeshPose::SIN_60);
}

// Overlay walls supply the ground separately from the depth key of their body.
bool Has_Wall_Ground(DrawEntry const & e)
{
	return e.Inst.IsBuilding && e.Inst.GroundLevel > GpuMeshInstance::BY_DEPTH;
}

// The height of its draw point over level 0, mesh units. A building lies one row nearer than its ground, the piece of a bridge two.
float Base_Elevation_Units(DrawEntry const & e)
{
	if (Has_Wall_Ground(e)) return Ground_Level(e) * HEIGHT_PER_PX;
	if (e.Inst.IsBuilding) {
		return float(-(e.Inst.ZAdjust + (e.Inst.Upright ? 2 : 1))) * HEIGHT_PER_PX;
	}
	return (e.Inst.CastShadow ? Ground_Level(e) + Over_Shadow(e) : float(-e.Inst.ZAdjust)) * HEIGHT_PER_PX;
}

/*
 * How far from its own place a machine stands in the shadow map, tactical px along the ground: there its shadow falls straight below it,
 * however high it is, as in 1999 and as its own outline does. What is thrown (ShadowLift) keeps its place.
 */
void Shadow_Move(DrawEntry const & e, float out[2])
{
	out[0] = out[1] = 0.0f;
	if (e.Inst.IsBuilding || !e.Inst.CastShadow) {
		return;
	}
	float at[2];
	Shadow_Point(e, at);
	float const over = Over_Shadow(e);
	float const beneath = over * HEIGHT_PER_PX - e.Inst.ShadowLift;
	out[0] = at[0] - e.Inst.DrawX - beneath * _ShadowBasis.ShadowShiftX;
	out[1] = at[1] - e.Inst.DrawY - over - beneath * _ShadowBasis.ShadowShiftY;
}

// The shadow map for the next draw, as this instance is laid into it and reads it; null for what stands where it is.
void Set_Shadow_Map(DrawEntry const * e, bool is_active)
{
	if (!is_active) {
		bgfx::setUniform(_UShadow, _ZeroShadowUniforms, 4);
		return;
	}
	float rows[4][4];
	std::memcpy(rows, _ShadowBasis.Uniforms, sizeof(rows));
	if (e != nullptr) {
		float move[2];
		Shadow_Move(*e, move);
		for (int i = 0; i < 3; ++i) {
			rows[i][3] += rows[i][0] * move[0] + rows[i][1] * 2.0f * move[1];
		}
	}
	bgfx::setUniform(_UShadow, rows, 4);
}

// How far a building reaches with its shadow on level ground, from its draw point: left, top, right, bottom.
bool Measure_Quad(DrawEntry const & e, float shift_x, float shift_y, float out[4])
{
	float lo[2] = { 1.0e9f, 1.0e9f };
	float hi[2] = { -1.0e9f, -1.0e9f };
	bool any = false;
	std::vector<ShadowPart> const & pieces = Shadow_Pieces(e);
	PartKept * const kept = Shadow_Kept(e);
	for (size_t i = 0; i < pieces.size(); ++i) {
		ShadowPart const & part = pieces[i];
		if ((e.Inst.PartsLeftOut >> part.Node) & 1u) {
			continue;
		}
		PartReach spare;
		PartReach & r = Reach_Of(kept != nullptr ? kept + i : nullptr, part, &e.Nodes[part.Node * 3], spare);
		Quad_Of(r, part, shift_x, shift_y);
		lo[0] = std::min(lo[0], r.Quad[0]);
		lo[1] = std::min(lo[1], r.Quad[1]);
		hi[0] = std::max(hi[0], r.Quad[2]);
		hi[1] = std::max(hi[1], r.Quad[3]);
		any = true;
	}
	out[0] = lo[0];
	out[1] = lo[1];
	out[2] = hi[0];
	out[3] = hi[1];
	return any;
}

// How far its pieces reach, but those that throw no shadow.
bool Measure_Reach(DrawEntry const & e, float lo[3], float hi[3])
{
	std::fill(lo, lo + 3, 1.0e30f);
	std::fill(hi, hi + 3, -1.0e30f);
	bool any = false;
	std::vector<ShadowPart> const & pieces = Shadow_Pieces(e);
	PartKept * const kept = Shadow_Kept(e);
	for (size_t i = 0; i < pieces.size(); ++i) {
		ShadowPart const & part = pieces[i];
		if (((e.Inst.PartsLeftOut | e.Inst.ShadowPartsLeftOut) >> part.Node) & 1u) {
			continue;
		}
		PartReach spare;
		PartReach const & r = Reach_Of(kept != nullptr ? kept + i : nullptr, part, &e.Nodes[part.Node * 3], spare);
		for (int k = 0; k < 3; ++k) {
			lo[k] = std::min(lo[k], r.Lo[k]);
			hi[k] = std::max(hi[k], r.Hi[k]);
		}
		any = true;
	}
	return any;
}

/*
 * The shadows of all models drawn since the last time, on the workers. Those of one model go together, since they share what is kept of it.
 */
void Settle_Casts(void)
{
	if (_WaitingCasts.empty()) {
		return;
	}
	std::sort(_WaitingCasts.begin(), _WaitingCasts.end(), [](uint32_t a, uint32_t b) {
		LoadedMesh const * const one = _FrameDraws[a].Mesh;
		LoadedMesh const * const two = _FrameDraws[b].Mesh;
		return one != two ? std::less<LoadedMesh const *>()(one, two) : a < b;
	});
	static std::vector<size_t> starts;
	starts.clear();
	for (size_t i = 0; i < _WaitingCasts.size(); ++i) {
		if (i == 0u || _FrameDraws[_WaitingCasts[i]].Mesh != _FrameDraws[_WaitingCasts[i - 1u]].Mesh) {
			starts.push_back(i);
		}
	}
	int const groups = int(starts.size());
	starts.push_back(_WaitingCasts.size());
	GpuMeshShadow::Basis basis;
	GpuMeshShadow::Build_Basis(-_WaitingFall[0], 2.0f * _WaitingFall[1], 1.0f, basis);

	RenderJobs::Scope jobs;
	RenderJobs::Run(groups, [&](int group) {
		for (size_t i = starts[size_t(group)]; i < starts[size_t(group) + 1u]; ++i) {
			DrawEntry & e = _FrameDraws[_WaitingCasts[i]];
			Cast_Shadow(e, _WaitingFall[0], _WaitingFall[1]);
			if (e.Inst.SensorOutline || e.Inst.RevealOnly || e.Inst.Card || e.Inst.Gone > 0.0f) {
				continue;
			}
			e.HasReach = Measure_Reach(e, e.ReachLo, e.ReachHi);
			e.IsMeasured = true;
			if (e.Inst.IsBuilding && Measure_Quad(e, basis.ShadowShiftX, basis.ShadowShiftY, e.Quad)) {
				e.HasQuad = true;
				e.QuadShift[0] = basis.ShadowShiftX;
				e.QuadShift[1] = basis.ShadowShiftY;
			}
		}
	});
	_WaitingCasts.clear();
}

bool Building_Shadow_Quad(DrawEntry const & e, GpuMeshShadow::Basis const & b, float out[4])
{
	float reach[4];
	if (e.HasQuad && e.QuadShift[0] == b.ShadowShiftX && e.QuadShift[1] == b.ShadowShiftY) {
		std::copy(e.Quad, e.Quad + 4, reach);
	} else if (!Measure_Quad(e, b.ShadowShiftX, b.ShadowShiftY, reach)) {
		return false;
	}
	float const * const lo = &reach[0];
	float const * const hi = &reach[2];
	float const pad = 4.0f;
	float const slope_drop = 28.0f;	// ~2 elevation levels of downhill shadow reach in mesh units.
	float const sx_ext = slope_drop * b.ShadowShiftX;
	float const sy_ext_lo = std::min(0.0f, slope_drop * b.ShadowShiftY);
	float const sy_ext_hi = std::max(0.0f, slope_drop * (b.ShadowShiftY + 0.86602540f));
	out[0] = e.Inst.DrawX + lo[0] + std::min(0.0f, sx_ext) - pad;
	out[1] = e.Inst.DrawY + lo[1] + sy_ext_lo - pad;
	out[2] = e.Inst.DrawX + hi[0] + std::max(0.0f, sx_ext) + pad;
	out[3] = e.Inst.DrawY + hi[1] + sy_ext_hi + pad;
	if (e.Inst.Upright) {
		out[1] -= GpuMeshPose::SIN_60 * e.Inst.UprightTo;		// At the end of a bridge the ground is as high as its road.
	}
	return true;
}

// What is left of a box without those that are laid already on ground at its level (their fifth number, a depth key) or up to so many keys from it.
void Left_Of_Shadow_Box(std::array<float, 5> const & box, std::vector<std::array<float, 5>> const & all,
	std::vector<size_t> const & ids, float level, std::vector<std::array<float, 4>> & left)
{
	left.assign(1, { box[0], box[1], box[2], box[3] });
	static std::vector<std::array<float, 4>> next;
	for (size_t id : ids) {
		auto const & laid = all[id];
		if (left.empty()) {
			return;
		}
		if (std::abs(laid[4] - box[4]) > level || laid[0] >= box[2] || laid[2] <= box[0] || laid[1] >= box[3] || laid[3] <= box[1]) {
			continue;
		}
		next.clear();
		for (std::array<float, 4> const & r : left) {
			float const x0 = std::max(r[0], laid[0]), y0 = std::max(r[1], laid[1]);
			float const x1 = std::min(r[2], laid[2]), y1 = std::min(r[3], laid[3]);
			if (x0 >= x1 || y0 >= y1) {
				next.push_back(r);
				continue;
			}
			// Above and below it over the whole width, and beside it.
			if (r[1] < y0) next.push_back({ r[0], r[1], r[2], y0 });
			if (y1 < r[3]) next.push_back({ r[0], y1, r[2], r[3] });
			if (r[0] < x0) next.push_back({ r[0], y0, x0, y1 });
			if (x1 < r[2]) next.push_back({ x1, y0, r[2], y1 });
		}
		left.swap(next);
	}
}

/*
 * Is this machine's shadow in the map the one it throws, so that its own outline is left out where a building has laid the map on the ground?
 * Not on a slope while the map does not know the terrain's depth; and a picture or a wreck that dissolves is not in the map.
 */
bool Throws_Mapped_Shadow(DrawEntry const & e)
{
	return _ShadowActive && e.Mapped && !e.Inst.IsBuilding && e.Inst.CastShadow && !e.Inst.GroundShadowOff && e.ShadowParts > 0 && e.Inst.ShadowPartsLeftOut == 0u
		&& !e.Inst.Card && e.Inst.Gone <= 0.0f && (!e.Inst.GroundShadow || _TerrainDepthReady || e.Inst.Ground[2] >= 0.9999f);
}

void Find_Shadow_Boxes(int tactw, int tacth)
{
	static std::vector<std::array<float, 5>> all;
	static std::vector<std::vector<size_t>> bins;
	static std::vector<size_t> ids;
	all.clear();
	int const cols = (tactw + 127) / 128;
	bins.resize(size_t(cols) * ((tacth + 127) / 128));
	for (auto & bin : bins) bin.clear();
	_ShadowBoxes.resize(_FrameDraws.size());
	for (auto & boxes : _ShadowBoxes) boxes.clear();
	auto cut = [&](size_t i, std::array<float, 5> const & b, float depth, bool add) {
		ids.clear();
		for (int y = int(b[1]) / 128; y <= (int(b[3]) - 1) / 128; ++y) {
			for (int x = int(b[0]) / 128; x <= (int(b[2]) - 1) / 128; ++x) {
				auto & bin = bins[size_t(y) * cols + x];
				ids.insert(ids.end(), bin.begin(), bin.end());
				if (add) bin.push_back(all.size());
			}
		}
		std::sort(ids.begin(), ids.end());
		ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
		Left_Of_Shadow_Box(b, all, ids, depth, _ShadowBoxes[i]);
		if (add) all.push_back(b);
	};
	// Whole pixels, so that two that meet share an edge and no pixel.
	auto const in_view = [tactw, tacth](float const (& b)[4], float key) {
		return std::array<float, 5>{ std::floor(std::max(b[0] - 1.0f, 0.0f)), std::floor(std::max(b[1] - 1.0f, 0.0f)),
			std::ceil(std::min(b[2] + 1.0f, float(tactw))), std::ceil(std::min(b[3] + 1.0f, float(tacth))), key };
	};
	auto const has_room = [](std::array<float, 5> const & box) {
		return box[0] < box[2] && box[1] < box[3];
	};
	/*
	 * Things on the same level differ by a few rows, never by a level. With the terrain's depth the map lies right on every level, and
	 * one box does for all; but not for what drives on the picture of a bridge, four levels over the ground the map is laid on.
	 */
	float const level = _TerrainDepthReady ? 1.0e6f : 6.0f;
	float const picture_level = _TerrainDepthReady ? 42.0f : 6.0f;		// Three and a half levels.
	/*
	 * In the order they are drawn and each with the floor it stands on, which nobody else can darken after it is drawn then. Those of roads
	 * and bridges before all others: the box of a building beside one would lay the road's shadow over the road.
	 */
	for (bool const is_road : { true, false }) {
		for (size_t i = 0; i < _FrameDraws.size(); ++i) {
			DrawEntry const & e = _FrameDraws[i];
			float b[4];
			if (!e.Inst.IsBuilding || !e.Inst.CastShadow || e.Inst.GroundShadowOff || e.Inst.Upright != is_road
				|| !Building_Shadow_Quad(e, _ShadowBasis, b)) {
				continue;
			}
			float foot[4] = { b[0] - e.Inst.DrawX, b[1] - e.Inst.DrawY, b[2] - e.Inst.DrawX, b[3] - e.Inst.DrawY };
			std::vector<GpuMeshPose::NodeSpan> const & spans = e.Inst.Broken ? e.Mesh->WreckSpans : e.Mesh->Spans;
			for (size_t n = 0; n < spans.size(); ++n) {
				if (((e.Inst.PartsLeftOut >> n) & 1u) == 0u) {
					spans[n].Add_Foot(foot, &e.Nodes[n * 3], SHADOW_FLOOR);
				}
			}
			for (int k = 0; k < 4; ++k) {
				b[k] = foot[k] + ((k & 1) ? e.Inst.DrawY : e.Inst.DrawX);
			}
			std::array<float, 5> const box = in_view(b, float(e.Inst.ZAdjust) + e.Inst.ShadowDrop);
			if (has_room(box)) {
				cut(i, box, level, true);
			}
		}
	}
	// The map holds the machines too: where a building has laid it, theirs are on the ground already.
	for (size_t i = 0; i < _FrameDraws.size(); ++i) {
		DrawEntry const & e = _FrameDraws[i];
		if (!Throws_Mapped_Shadow(e)) {
			continue;
		}
		float at[2];
		Shadow_Point(e, at);
		float const b[4] = { at[0] + e.ShadowBox[0], at[1] + e.ShadowBox[1], at[0] + e.ShadowBox[2], at[1] + e.ShadowBox[3] };
		std::array<float, 5> const box = in_view(b, -Ground_Level(e));
		if (has_room(box)) {
			cut(i, box, (e.Inst.OnModel || e.Inst.GroundLevel > GpuMeshInstance::BY_DEPTH) ? level : picture_level, false);
		}
	}
}

float Near_Bias(DrawEntry const & e, float pass_mode)
{
	if (pass_mode == MESH_PASS_SHADOW && Has_Wall_Ground(e)) {
		return 0.5f;		// Over the terrain, behind the adjoining wall's foot.
	}
	if (e.Inst.UprightRise > 0.0f && pass_mode == MESH_PASS_SHADOW) {
		return -0.5f;		// Over the ground but under the low road itself, which the next piece's shadow would darken.
	}
	return e.Inst.IsBuilding ? (pass_mode == MESH_PASS_SHADOW ? 4.0f : 0.0f) : NEAR_BIAS;
}

void Work_Out_Params(DrawEntry const & e, float pass_mode, int tactw, int tacth, float params[PARAM_UNIFORM_VECS][4])
{
	std::memset(params, 0, sizeof(float) * PARAM_UNIFORM_VECS * 4);
	params[0][0] = e.Inst.DrawX;
	params[0][1] = e.Inst.DrawY;
	params[0][2] = 1.0f;
	params[0][3] = 1.0f;

	params[1][0] = float(0x8000 + e.Inst.ZAdjust);
	params[1][1] = e.Inst.SteppedDepthKey;
	params[1][2] = pass_mode;
	params[1][3] = Near_Bias(e, pass_mode);

	std::copy(e.Inst.Light, e.Inst.Light + 3, params[2]);
	params[2][3] = e.Inst.IsBuilding ? ((e.Inst.Paved && GpuTerrain_Pave_Wet() > 0.0f) ? GpuSurfaceLook::PAVE_MARK : 0.0f) : (Lit_Per_Pixel() ? float(GpuLightLook::VOX_MARK) / 255.0f : 1.0f);
	Fill_Sun(params);
	if (e.Inst.GroundLit || e.Inst.Bridge) {
		params[3][3] = 1.0f;		// The moon's flat light would lift the road over the ground at its ends.
	}
	params[9][3] = AA3D::Mesh_Mip_Bias(_AnisoMode);

	params[5][0] = (tactw > 0) ? (1.0f / float(tactw)) : 0.0f;
	params[5][1] = (tacth > 0) ? (1.0f / float(tacth)) : 0.0f;

	params[7][0] = float(e.Inst.ClipX0);
	params[7][1] = float(e.Inst.ClipY0);
	params[7][2] = float(e.Inst.ClipX1);
	params[7][3] = float(e.Inst.ClipY1);

	params[8][0] = 1.0f;
	params[8][3] = 1.0f;

	params[10][0] = e.Inst.ShadowDark;
	params[10][1] = SHADOW_EDGE;
	params[10][2] = float(e.ShadowParts);
	params[10][3] = e.Inst.Round;

	params[11][0] = e.Worn->HasDetail ? 1.0f : 0.0f;
	params[11][1] = e.Worn->TexSize[0];
	params[11][2] = e.Worn->TexSize[1];
	params[11][3] = Base_Elevation_Units(e);

	std::copy(e.Belts, e.Belts + 2, params[12]);
	if (e.Mesh->IsTree) {
		params[15][3] = e.Inst.TreeStress;
		params[12][2] = 1.0f / std::max(1.0f, e.Mesh->BoundsHi[2]);
		params[12][3] = e.Belts[1] < 0.0f ? 0.0f : std::clamp(0.64f + std::abs(e.Belts[0]) * 0.23f, 0.64f, 1.35f);
	} else if (e.Mesh->IsSkinned) {
		params[12][2] = -1.0f;
	} else if (e.Inst.IsBuilding) {
		params[15][3] = e.Inst.OpenShade;
		params[12][3] = e.Inst.Upright ? 1.0f + e.Inst.UprightRise : 0.0f;
		if (e.Inst.Upright) {
			params[12][1] = e.Inst.UprightTo;
		}
	} else if (e.Body >= 0 && e.Mesh->Creature.FleshAt != 0u) {
		params[12][3] = (e.Mesh->Creature.Head.Flags & CreatureClip::FLAG_FLASH) ? -2.0f : -1.0f;	// gpumesh_common.sh Mesh_Shine.
	}
	std::copy(e.Horde, e.Horde + 4, params[13]);
	std::copy(e.Water, e.Water + 4, params[14]);
	params[16][0] = e.Inst.Burnt;
	params[16][1] = e.Inst.BurntSeed;
	params[16][2] = e.Inst.Gone;
	params[16][3] = e.Inst.LodDither;
	std::copy(e.Inst.Floor, e.Inst.Floor + 4, params[17]);
	params[18][0] = e.Inst.Stack.Weight;
	params[18][1] = e.Inst.Stack.Step;
	params[18][2] = GpuMeshPose::STACK_CLEAR - e.Inst.Stack.Height;
	params[18][3] = float(e.LampCount);
	params[23][0] = e.Worn->HasNight ? 1.0f : 0.0f;
	params[23][1] = e.Inst.NightWindow;
	params[23][2] = e.Inst.FixtureScale;
	params[23][3] = e.Inst.IsBuilding ? 1.0f : 0.0f;
	if (e.Mesh->Rig == GpuMeshPose::RIG_TIBERIUM) {
		GpuSpriteOverlay over;
		GpuSprite_Get_Overlay(over);
		params[23][3] = 2.0f + std::clamp(over.Night, 0.0f, 1.0f);
	}
	std::copy(e.Wx, e.Wx + 4, params[24]);
	std::copy(e.WxMeta, e.WxMeta + 4, params[25]);
	std::copy(e.WxTint, e.WxTint + 4, params[26]);
	std::copy(e.IonSheen, e.IonSheen + 4, params[27]);
	float grade[3];
	GpuPost_World_Grade(grade);
	for (int c = 0; c < 3; ++c) params[28][c] = 1.0f / grade[c];
}

void Fill_Base_Params(DrawEntry const & e, float pass_mode, int tactw, int tacth, float params[PARAM_UNIFORM_VECS][4])
{
	if (e.BaseSize[0] < 0) {
		Work_Out_Params(e, pass_mode, tactw, tacth, params);
		return;
	}
	if (e.BaseSize[0] != tactw || e.BaseSize[1] != tacth) {
		Work_Out_Params(e, MESH_PASS_COLOUR, tactw, tacth, e.BaseParams);
		e.BaseSize[0] = tactw;
		e.BaseSize[1] = tacth;
	}
	std::memcpy(params, e.BaseParams, sizeof(e.BaseParams));
	params[1][2] = pass_mode;
	params[1][3] = Near_Bias(e, pass_mode);
}

// What the picture's shaders read besides (gpumesh_common.sh).
void Fill_Card(DrawEntry const & e, float params[PARAM_UNIFORM_VECS][4])
{
	for (int k = 0; k < 2; ++k) {
		params[7][k] = std::max(params[7][k], float(e.Tile[k]));
		params[7][k + 2] = std::min(params[7][k + 2], float(e.Tile[k + 2]));
	}
	params[19][0] = e.Inst.Share;
	params[19][1] = e.Bottom;
	params[19][2] = e.Nearer + e.Inst.Stack.Weight * e.Inst.Stack.Step;
	params[19][3] = _TileTap;
	float const texel = _TileScale / float(std::max(_TileSide, 1));
	params[20][0] = texel;
	params[20][1] = float(e.TileX - e.Tile[0]) * texel;
	params[20][2] = float(e.TileY - e.Tile[1]) * texel;
	params[21][0] = e.Inst.Shimmer[0];
	params[21][1] = e.Inst.Shimmer[1];
	params[21][2] = std::clamp(e.Inst.Shimmer[1] * GpuCloakLook::BLEND_PER_STRENGTH, 0.0f, GpuCloakLook::BLEND_MAX);
	params[22][0] = GpuCloakLook::RIPPLE_PX;
	params[22][1] = GpuCloakLook::BEND_PX;
	params[22][2] = GpuCloakLook::RIPPLE_FREQ;
	params[22][3] = GpuCloakLook::RIPPLE_SPEED;
}

void Free_Terrain_Depth(void)
{
	if (bgfx::isValid(_TerrainDepthFb)) {
		bgfx::destroy(_TerrainDepthFb);
	}
	if (bgfx::isValid(_TerrainDepthTex)) {
		bgfx::destroy(_TerrainDepthTex);
	}
	_TerrainDepthFb = BGFX_INVALID_HANDLE;
	_TerrainDepthTex = BGFX_INVALID_HANDLE;
	_TerrainDepthW = 0;
	_TerrainDepthH = 0;
	_TerrainDepthReady = false;
}

bool Ensure_Terrain_Depth(int w, int h)
{
	if (w <= 0 || h <= 0) {
		return false;
	}
	if (bgfx::isValid(_TerrainDepthFb) && bgfx::isValid(_TerrainDepthTex) && _TerrainDepthW == w && _TerrainDepthH == h) {
		return true;
	}
	Free_Terrain_Depth();
	uint64_t const flags = BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	if (!bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::R32F, flags)) {
		return false;
	}
	bgfx::TextureHandle const tex = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, bgfx::TextureFormat::R32F, flags);
	if (!bgfx::isValid(tex)) {
		return false;
	}
	bgfx::FrameBufferHandle const fb = bgfx::createFrameBuffer(1, &tex, false);
	if (!bgfx::isValid(fb)) {
		bgfx::destroy(tex);
		return false;
	}
	_TerrainDepthTex = tex;
	_TerrainDepthFb = fb;
	_TerrainDepthW = w;
	_TerrainDepthH = h;
	return true;
}

void Free_Tiles(void)
{
	if (bgfx::isValid(_TileFb)) {
		for (uint8_t i = 0; i < _TileTexCount; ++i) {
			if (bgfx::isValid(_TileTex[i])) {
				g_bgfxHooks.Pre_Free_Texture(_TileTex[i].idx);
			}
		}
		bgfx::destroy(_TileFb);
	}
	_TileFb = BGFX_INVALID_HANDLE;
	for (uint8_t i = 0; i < 3; ++i) {
		_TileTex[i] = BGFX_INVALID_HANDLE;
	}
	_TileTexCount = 0;
	_TileSide = 0;
	_TileDepths = false;
	_TileSpare = 0;
}

/*
 * May the texture be of this kind and side? There has to be memory for it, with half a gigabyte or an eighth of the card's to spare. On a
 * card that does not tell it stays small.
 */
bool Has_Tile_Room(int kind, int side)
{
	if (side > TILE_KINDS[kind].Side || uint32_t(side) > bgfx::getCaps()->limits.maxTextureSize) {
		return false;
	}
	if (side <= TILE_SIDES[0] || (kind == _TileKind && side <= _TileSide)) {
		return true;
	}
	int64_t const need = int64_t(side) * side * TILE_KINDS[kind].Bytes;
	bgfx::Stats const * const stats = bgfx::getStats();
	if (stats == nullptr || stats->gpuMemoryMax <= 0 || stats->gpuMemoryUsed < 0) {
		return need <= (int64_t(256) << 20);
	}
	return stats->gpuMemoryMax - stats->gpuMemoryUsed > need + std::max(int64_t(512) << 20, int64_t(stats->gpuMemoryMax) / 8);
}

bool Ensure_Tiles(int kind, int side)
{
	if (_TileSide >= side && _TileKind == kind) {
		return true;
	}
	Free_Tiles();
	int const samples = TILE_KINDS[kind].Samples;
	uint64_t const clamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint64_t const target = (samples == 4) ? BGFX_TEXTURE_RT_MSAA_X4 : ((samples == 2) ? BGFX_TEXTURE_RT_MSAA_X2 : BGFX_TEXTURE_RT);
	bgfx::TextureFormat::Enum depth = bgfx::TextureFormat::Count;
	for (bgfx::TextureFormat::Enum const format : { bgfx::TextureFormat::D32F, bgfx::TextureFormat::D24S8, bgfx::TextureFormat::D16 }) {
		if (bgfx::isTextureValid(0, false, 1, format, target | BGFX_TEXTURE_RT_WRITE_ONLY)) {
			depth = format;
			break;
		}
	}
	if (depth == bgfx::TextureFormat::Count || !bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RGBA8, target | clamp)) {
		return false;
	}
	bool const nearness = kind < TILE_PLAIN && bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::R16F, target | clamp);
	uint16_t const size = uint16_t(side);
	bgfx::TextureHandle tex[3];
	uint8_t count = 0;
	tex[count++] = bgfx::createTexture2D(size, size, false, 1, bgfx::TextureFormat::RGBA8, target | clamp);
	if (nearness) {
		tex[count++] = bgfx::createTexture2D(size, size, false, 1, bgfx::TextureFormat::R16F, target | clamp);
	}
	tex[count++] = bgfx::createTexture2D(size, size, false, 1, depth, target | BGFX_TEXTURE_RT_WRITE_ONLY);
	if (std::all_of(tex, tex + count, [](bgfx::TextureHandle t) { return bgfx::isValid(t); })) {
		_TileFb = bgfx::createFrameBuffer(count, tex, true);
		if (bgfx::isValid(_TileFb)) {
			for (uint8_t i = 0; i < count; ++i) {
				_TileTex[i] = tex[i];
			}
			_TileTexCount = count;
			_TileSide = side;
			_TileKind = kind;
			_TileDepths = nearness;
			DebugString("[GPUMESH] pictures of the models: %d pixels a side, %d for one of the world, %d samples%s\n", side,
				TILE_KINDS[kind].Fine * TILE_KINDS[kind].Fine, samples, (nearness || kind == TILE_PLAIN) ? "" : ", hard outlines");
			return true;
		}
	}
	for (uint8_t i = 0; i < count; ++i) {
		if (bgfx::isValid(tex[i])) {
			bgfx::destroy(tex[i]);
		}
	}
	return false;
}

// The part of the view in a box (left, top, right, bottom from the draw point), a little more than that. False when none of it is in the view.
bool Set_Tile(DrawEntry & e, float const box[4], int margin, int tactw, int tacth)
{
	e.Tile[0] = std::max({ int(std::floor(e.Inst.DrawX + box[0])) - margin, e.Inst.ClipX0, 0 });
	e.Tile[1] = std::max({ int(std::floor(e.Inst.DrawY + box[1])) - margin, e.Inst.ClipY0, 0 });
	e.Tile[2] = std::min({ int(std::ceil(e.Inst.DrawX + box[2])) + margin, e.Inst.ClipX1, tactw });
	e.Tile[3] = std::min({ int(std::ceil(e.Inst.DrawY + box[3])) + margin, e.Inst.ClipY1, tacth });
	return e.Tile[2] > e.Tile[0] && e.Tile[3] > e.Tile[1];
}

// The part of the view the model covers, a little more than its measured points reach. False when none of it is in the view.
bool Find_Tile(DrawEntry & e, int tactw, int tacth)
{
	float lo[2] = { 1.0e9f, 1.0e9f };
	float hi[2] = { -1.0e9f, -1.0e9f };
	float front = -1.0e9f;		// How near the ground is behind it, keys against the draw point's row, at the place where that counts most.
	for (ShadowPart const & part : Shadow_Pieces(e)) {
		if ((e.Inst.PartsLeftOut >> part.Node) & 1u) {
			continue;
		}
		float const (* const row)[4] = &e.Nodes[part.Node * 3];
		float points[OUTLINE_POINTS][3];
		int count = 0;
		for (float const (&s)[3] : part.Support) {
			for (int k = 0; k < 3; ++k) {
				points[count][k] = row[k][0] * s[0] + row[k][1] * s[1] + row[k][2] * s[2] + row[k][3];
			}
			++count;
		}
		if (e.Inst.CardDug) {
			float whole[SUPPORT_POINTS][3];
			std::copy(&points[0][0], &points[0][0] + 3 * SUPPORT_POINTS, &whole[0][0]);
			count = Over_Ground(e, whole, points);
		}
		for (int k = 0; k < count; ++k) {
			float const * const at = points[k];
			float const px = GpuMeshPose::INV_SQRT2 * (at[0] + at[1]);
			float const py = 0.5f * GpuMeshPose::INV_SQRT2 * (at[0] - at[1]) - 0.8660254f * at[2];
			lo[0] = std::min(lo[0], px);
			lo[1] = std::min(lo[1], py);
			hi[0] = std::max(hi[0], px);
			hi[1] = std::max(hi[1], py);
			if (e.Inst.CardDug) {
				front = std::max(front, py * 4.0f / 3.0f + GpuMeshPose::Ground_Nearer(e.Inst.Ground, e.Inst.DrawX + px - e.Inst.ShadowX, e.Inst.DrawY + py - e.Inst.ShadowY));
			}
		}
	}
	if (lo[0] > hi[0]) {
		return false;
	}
	e.Bottom = (e.Inst.CardBottom != 0) ? e.Inst.DrawY + float(e.Inst.CardBottom) : std::ceil(e.Inst.DrawY + hi[1]) - 1.0f;
	if (e.Inst.CardDug) {
		// Its rows rise by a third (GpuMeshPose::Card_Key). It has to be nearer than the ground behind every one of them, also where that is a slope.
		e.Nearer = GpuMeshPose::CARD_NEARER + std::max(front - (e.Bottom - e.Inst.DrawY) * 4.0f / 3.0f + float(e.Inst.ZAdjust - e.Inst.ShadowZAdjust), 0.0f);
	} else {
		e.Nearer = (e.Inst.Share < 1.0f && e.Inst.CardBottom == 0) ? GpuMeshPose::CARD_NEARER : 0.0f;
	}
	float const box[4] = { lo[0], lo[1], hi[0], hi[1] };
	return Set_Tile(e, box, e.Inst.SensorOutline ? TILE_MARGIN + 4 : TILE_MARGIN, tactw, tacth);
}

/*
 * The same for a model that stands in the world as a body, from all of its corners: a floor or an apron counts, which casts no shadow.
 * Not for a plant, whose leaves are cut out of flat pictures, nor for an animal, which has no grooves and may be under water in part.
 */
bool Find_Sight(DrawEntry & e, int tactw, int tacth)
{
	if (e.Mesh->IsTree || e.Body >= 0 || e.FacesFrom >= e.FacesTo) {
		return false;
	}
	std::vector<GpuMeshPose::NodeSpan> const & spans = e.Inst.Broken ? e.Mesh->WreckSpans : e.Mesh->Spans;
	float box[4] = { 1.0e9f, 1.0e9f, -1.0e9f, -1.0e9f };
	for (size_t n = 0; n < spans.size(); ++n) {
		if (((e.Inst.PartsLeftOut >> n) & 1u) == 0u) {
			spans[n].Add_To(box, &e.Nodes[n * 3]);
		}
	}
	return box[0] < box[2] && Set_Tile(e, box, SIGHT_MARGIN, tactw, tacth);
}

// Are the colours of a body read from its picture?
bool Is_Smoothed(DrawEntry const & e)
{
	return e.TileX >= 0 && !e.Inst.Card;
}

void Fill_Smoothed(DrawEntry const & e, float params[PARAM_UNIFORM_VECS][4])
{
	if (!Is_Smoothed(e)) {
		return;
	}
	float const texel = _TileScale / float(_TileSide);
	params[20][0] = texel;
	params[20][1] = float(e.TileX - e.Tile[0]) * texel;
	params[20][2] = float(e.TileY - e.Tile[1]) * texel;
	params[20][3] = _TileStep / float(_TileSide);
}

/*
 * Does the object view draw the outline of a body from its picture, as much of each pixel as it covers? Not of one of which only a share
 * shows, nor of what a carrier holds, whose rows are not its own.
 */
bool Has_Soft_Outline(DrawEntry const & e)
{
	return _TileOutlines && Is_Smoothed(e) && e.Inst.Gone <= 0.0f && e.Inst.LodDither == 0.0f && e.Inst.Stack.Weight <= 0.0f;
}

// The shaders want a texture at every place, and the last draw's signs would stay without a word that there are none.
void Bind_No_Signs(void)
{
	float const none[4] = {};
	bgfx::setUniform(_USign, none, 1);
	for (int i = 0; i < GpuMeshInstance::SIGNS_MAX; ++i) {
		bgfx::setTexture(uint8_t(SIGN_STAGE + i), _SSign[i], _BlackTex);
	}
}

// What shines on the wall of a building, after its textures.
void Bind_Signs(GpuMeshInstance const & inst)
{
	int const count = std::clamp(inst.SignCount, 0, GpuMeshInstance::SIGNS_MAX);
	if (count == 0) {
		return;
	}
	float rows[1 + SIGN_ROWS * GpuMeshInstance::SIGNS_MAX][4] = {};
	rows[0][0] = float(count);
	rows[0][1] = inst.SignClock;
	rows[0][2] = inst.SignNight;
	for (int i = 0; i < count; ++i) {
		GpuMeshSign const & sign = inst.Signs[i];
		float (* const row)[4] = rows + 1 + SIGN_ROWS * i;
		std::copy_n(sign.Box, 4, row[0]);
		std::copy_n(sign.Colour, 4, row[1]);
		std::copy_n(sign.Light, 4, row[2]);
		std::copy_n(sign.Step, 4, row[3]);
		row[4][0] = sign.Mix;
		row[4][1] = sign.Level;
		row[4][2] = sign.Mode;
		row[4][3] = sign.Packed;
		row[5][0] = sign.Seed;
		row[5][1] = std::log2(std::max(sign.Scale, 1.0f));
		bgfx::TextureHandle const texture = { sign.Texture };
		bgfx::setTexture(uint8_t(SIGN_STAGE + i), _SSign[i], bgfx::isValid(texture) ? texture : _BlackTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	}
	bgfx::setUniform(_USign, rows, uint16_t(1 + SIGN_ROWS * count));
}

// A model's textures; one without a detail map binds its mask there, which the shaders then leave alone.
void Bind_Textures(LoadedMesh const & mesh, uint32_t flags = UINT32_MAX)
{
	uint32_t const effective_flags = (flags == UINT32_MAX) ? Mesh_Sampler_Flags() : flags;
	uint32_t const shadow_flags = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::setTexture(0, _SAlbedo, mesh.Albedo, effective_flags);
	bgfx::setTexture(1, _SMask, mesh.Mask, effective_flags);
	bgfx::setTexture(5, _SDetail, mesh.HasDetail ? mesh.Detail : mesh.Mask, effective_flags);
	bgfx::setTexture(7, _SNight, mesh.HasNight ? mesh.Night : _BlackTex, effective_flags);
	bgfx::setTexture(8, _SShadow, (_ShadowActive && bgfx::isValid(_ShadowDepthTex)) ? _ShadowDepthTex : _DummyDepthTex, shadow_flags);
	Bind_No_Signs();
}

// Hardware backface cull flag for rigid buildings in VIEW_WORLD, VIEW_MATERIAL, and VIEW_ZOOM.
// Never applied to VIEW_SHADOW (back walls must cast shadows from all sun angles), flat quads,
// cloaked/card tiles, vehicles, waving cloth/flag nodes, or open-shell/inverted-normal meshes; nor to a building
// that goes up, falls or has parts left out, which is open on the inside.
uint64_t Building_Cull_State(DrawEntry const & e)
{
	if (!e.Inst.IsBuilding || e.Mesh == nullptr || !e.Mesh->CullBackfaces || e.Inst.Unfinished || e.Inst.Broken || e.Inst.PartsLeftOut != 0u
		|| e.Inst.Card || e.Inst.Gone > 0.0f || e.Belts[0] != 0.0f) {
		return 0u;
	}
	return BGFX_STATE_CULL_CW;
}

// Its vertices as the next draw's; false when the graphics card has no room for this picture's animals.
bool Bind_Vertices(DrawEntry const & e)
{
	if (e.Body < 0) {
		bgfx::setVertexBuffer(0, e.Inst.Broken ? e.Mesh->WreckVb : e.Mesh->Vb);
		return true;
	}
	if (!_BodiesSent) {
		uint32_t const count = uint32_t(_BodyVerts.size());
		if (count > _BodyRoom || !bgfx::isValid(_BodyVb)) {
			if (_BodyVbBytes != 0u) {
				MemStats::Card[MemStats::MODELS].fetch_sub(int64_t(_BodyVbBytes), std::memory_order_relaxed);
				_BodyVbBytes = 0u;
			}
			if (bgfx::isValid(_BodyVb)) {
				bgfx::destroy(_BodyVb);
			}
			_BodyRoom = count + count / 2u;
			_BodyVb = bgfx::createDynamicVertexBuffer(_BodyRoom, _Layout);
			if (bgfx::isValid(_BodyVb)) {
				_BodyVbBytes = GpuMeshFormat::Align_64K(size_t(_BodyRoom) * sizeof(GpuVertex));
				MemStats::Card[MemStats::MODELS].fetch_add(int64_t(_BodyVbBytes), std::memory_order_relaxed);
			}
		}
		if (bgfx::isValid(_BodyVb)) {
			bgfx::update(_BodyVb, 0, bgfx::copy(_BodyVerts.data(), uint32_t(_BodyVerts.size() * sizeof(GpuVertex))));
		}
		_BodiesSent = true;
	}
	if (!bgfx::isValid(_BodyVb)) {
		return false;
	}
	bgfx::setVertexBuffer(0, _BodyVb, _FrameBodies[size_t(e.Body)].First, uint32_t(e.Mesh->Creature.PointOf.size()));
	return true;
}

// How many rows of Nodes the model reads. Sending the rest costs a third of a submit.
uint16_t Node_Rows(DrawEntry const & e)
{
	int const count = e.Inst.Broken ? e.Mesh->Wreck->Count : int(e.Mesh->NodeCount);
	return uint16_t(std::clamp(count * 3, 3, NODE_UNIFORM_VECS));
}

// The mesh with its uniforms and its textures; the caller has set the rest.
void Submit_Mesh(bgfx::ViewId view, bgfx::ProgramHandle program, DrawEntry const & e, float const params[PARAM_UNIFORM_VECS][4], uint64_t state, uint32_t factor = 0u)
{
	if (e.FacesFrom >= e.FacesTo || !Bind_Vertices(e)) {
		return;
	}
	uint32_t const smooth = Mesh_Sampler_Flags();
	float ramp[RAMP_UNIFORM_VECS][4] = {};
	for (int i = 0; i < RAMP_UNIFORM_VECS; ++i) {
		std::copy(e.Inst.HouseRamp[i], e.Inst.HouseRamp[i] + 3, ramp[i]);
	}
	bgfx::setUniform(_UNodes, e.Nodes, Node_Rows(e));
	bgfx::setUniform(_UParams, params, PARAM_UNIFORM_VECS);
	Set_Shadow_Map(&e, _ShadowActive);
	bgfx::setUniform(_URamp, ramp, RAMP_UNIFORM_VECS);
	if (e.LampCount > 0) {
		bgfx::setUniform(_ULamps, _FrameLamps[e.FirstLamp].data(), uint16_t(2 * e.LampCount));
	}
	if (e.Inst.IsBuilding) {
		bgfx::setUniform(_ULights, e.Lights, LIGHT_UNIFORM_VECS);
	}
	Bind_Textures(*e.Worn, smooth);
	Bind_Signs(e.Inst);
	if (Is_Smoothed(e) && (params[1][2] == MESH_PASS_COLOUR || params[1][2] == MESH_PASS_MATERIAL)) {
		bgfx::setTexture(7, _SNight, bgfx::getTexture(_TileFb), BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	}
	bgfx::setIndexBuffer(e.Inst.Broken ? e.Mesh->WreckIb : e.Mesh->Ib, e.FacesFrom, e.FacesTo - e.FacesFrom);
	bgfx::setState(state, factor);
	bgfx::submit(view, program);
}

// Flat triangles as the next draw's vertices; false when the frame's transient memory is used up.
bool Set_Flat(ShadowGround::Corner const * at, uint32_t count)
{
	if (bgfx::getAvailTransientVertexBuffer(count, _Layout) != count) {
		return false;		// More than was asked for is no answer either (transientbuf.h).
	}
	bgfx::TransientVertexBuffer tvb;
	bgfx::allocTransientVertexBuffer(&tvb, count, _Layout);
	GpuVertex * const v = reinterpret_cast<GpuVertex *>(tvb.data);
	std::memset(v, 0, sizeof(GpuVertex) * count);
	for (uint32_t i = 0; i < count; ++i) {
		v[i].Pos[0] = at[i].X;
		v[i].Pos[1] = at[i].Y;
		v[i].Pos[2] = at[i].Over;
		v[i].Normal[2] = 1.0f;
	}
	bgfx::setVertexBuffer(0, &tvb);
	return true;
}

bool Set_Quad(float x0, float y0, float x1, float y1)
{
	ShadowGround::Corner const at[6] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y0 }, { x1, y1 }, { x0, y1 } };
	return Set_Flat(at, 6u);
}

// The Tiberium field (tibmodels.h) goes through the passes as one more model: a building without a mesh that stands at 0, 0.
DrawEntry const & Field_Entry(int tactw, int tacth)
{
	static LoadedMesh blank;
	static DrawEntry entry;
	blank.Albedo = blank.Mask = _BlackTex;
	entry.Mesh = entry.Worn = &blank;
	entry.Inst.IsBuilding = true;
	entry.Inst.ClipX1 = tactw;
	entry.Inst.ClipY1 = tacth;
	return entry;
}

void Submit_Field(bgfx::ViewId view, TibModels::PassType pass, float params[PARAM_UNIFORM_VECS][4], uint64_t state)
{
	Set_Shadow_Map(nullptr, _ShadowActive);
	bgfx::setTexture(8, _SShadow, (_ShadowActive && bgfx::isValid(_ShadowDepthTex)) ? _ShadowDepthTex : _DummyDepthTex,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	TibModels::Submit(view, pass, params, state, Mesh_Sampler_Flags());
}

void Submit_Field_World(bgfx::ViewId view, int tactw, int tacth)
{
	float params[PARAM_UNIFORM_VECS][4];
	DrawEntry const & e = Field_Entry(tactw, tacth);
	// The shadows write their depth, a hair nearer than the ground: where two of them lie over each other the second one finds it taken.
	Fill_Base_Params(e, MESH_PASS_SHADOW, tactw, tacth, params);
	bgfx::setTexture(6, _SDrawn, _BlackTex);
	Submit_Field(view, TibModels::PASS_SHADOW, params, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS
		| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA));
	Fill_Base_Params(e, MESH_PASS_COLOUR, tactw, tacth, params);
	bgfx::setTexture(6, _SDrawn, _BlackTex);
	Submit_Field(view, TibModels::PASS_COLOUR, params, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
}

}	// namespace

GpuMeshAsking::GpuMeshAsking(KindType kind) :
	Before(_Asking)
{
	_Asking = kind;
}


GpuMeshAsking::~GpuMeshAsking()
{
	_Asking = Before;
}


bool GpuMeshAsking::Take_Left_Out(void)
{
	return std::exchange(_AheadLeftOut, false);
}


bool GpuMeshAsking::Has_Spare(void)
{
	return GpuMeshCache::Has_Spare_Room(Waiting(), SPARE_WAITING, _TotalVramBytes, SPARE_BYTES, Vram_Budget(),
		_SpeculativeVramBytes, GpuMeshCache::SPECULATIVE_BUDGET_BYTES, _Pressure.Active, GpuMeshCache::SPECULATIVE_SPARE_MARGIN);
}


bool GpuMesh_Has_Large_Budget(void)
{
	return GpuMeshCache::Has_Large_Card_Budget(Card_Budget_Bytes());
}


static unsigned _MatchPreloadMark = 0u;
static bool _MatchTheaterChanged = false;

void GpuMesh_Begin_Match_Preload(bool theater_changed)
{
	++_Picture;
	_MatchPreloadMark = _Picture;
	_MatchTheaterChanged = theater_changed;
	if (theater_changed) {
		TsmFile::Clear_Tsm_Prefix_Cache();
	}
	SignSheet::Begin_Match_Preload();
}


void GpuMesh_Clear_Speculative(void)
{
	size_t freed_count = 0u;
	size_t const before = _TotalVramBytes;
	for (auto it = _Meshes.begin(); it != _Meshes.end(); ) {
		LoadedMesh & m = it->second;
		if (m.Valid && !m.Drawn && m.IsSpeculative && m.WreckStatus != WRECK_QUEUED) {
			Free_Mesh(m);
			it = _Meshes.erase(it);
			++freed_count;
		} else {
			++it;
		}
	}
	if (freed_count != 0u) {
		size_t const freed = before - _TotalVramBytes;
		GpuMeshCache::Note_Pressure_Release(_Pressure, _Picture, freed);
		DebugString("[GPUMESH] cleared %zu unseen speculative models (%.1f MB freed, %.1f MB unseen left)\n",
			freed_count, double(freed) / (1024.0 * 1024.0), double(_SpeculativeVramBytes) / (1024.0 * 1024.0));
	}
}


bool GpuMesh_Available(void)
{
	return Ensure_Init();
}

void GpuMesh_Preload_Flush(int budget_ms)
{
	if (_MatchTheaterChanged) {
		_MatchTheaterChanged = false;
		// The lists of the last picture point to models that go now; a picture shown before the first of the new map must not read them.
		_FrameDraws.clear();
		_WaitingCasts.clear();
		_FrameBodies.clear();
		_BodyVerts.clear();
		size_t freed_count = 0u;
		size_t const before = _TotalVramBytes;
		for (auto it = _Meshes.begin(); it != _Meshes.end(); ) {
			LoadedMesh & m = it->second;
			if (tc32::ShouldReleaseModelOnTheaterChange(m.Valid, m.LastUsedPicture, _MatchPreloadMark, m.WreckStatus == WRECK_QUEUED)) {
				Free_Mesh(m);
				it = _Meshes.erase(it);
				++freed_count;
			} else {
				++it;
			}
		}
		if (freed_count != 0u) {
			size_t const freed = before - _TotalVramBytes;
			GpuMeshCache::Note_Pressure_Release(_Pressure, _Picture, freed);
			DebugString("[GPUMESH] theater change freed %zu unused models (%.1f MB freed, %.1f MB left)\n",
				freed_count, double(freed) / (1024.0 * 1024.0), double(_TotalVramBytes) / (1024.0 * 1024.0));
		}
		SignSheet::Release_Older_Than_Match();
	}
	Load_On(budget_ms, true);
}


unsigned GpuMesh_Files_Loaded(void)
{
	return(_FilesLoaded);
}


bool GpuMesh_Has_Model(char const * name)
{
	return Find_Or_Load(name) != nullptr;
}

bool GpuMesh_Settled(char const * name)
{
	auto const it = _Meshes.find(MeshKey(name).View());
	return it != _Meshes.end() && it->second.Settled;
}

bool GpuMesh_Has_Tiberium(char const * key, char const * rel_path)
{
	if (!key || !*key || !rel_path || !*rel_path) return false;
	if (LoadedMesh const * const ready = Find_Ready(MeshKey(key))) return ready->Rig == GpuMeshPose::RIG_TIBERIUM;
	LoadRequest req;
	req.Key = Upper_Name(key);
	req.RelPath = rel_path;
	req.Expected = GpuMeshPose::RIG_TIBERIUM;
	auto const mesh = Find_Or_Load_Request(req);
	return mesh && mesh->Rig == req.Expected;
}

bool GpuMesh_Has_Infantry(char const * name)
{
	if (!name || !*name) return false;
	if (LoadedMesh const * const ready = Find_Ready(MeshKey(name, "INF_"))) return ready->Rig == GpuMeshPose::RIG_INFANTRY;
	LoadRequest req;
	req.Key = "INF_" + Upper_Name(name);
	req.RelPath = Upper_Name(name) + ".TSM";
	req.Expected = GpuMeshPose::RIG_INFANTRY;
	auto const mesh = Find_Or_Load_Request(req);
	return mesh && mesh->Rig == req.Expected;
}

bool GpuMesh_Infantry_Resident(char const * name)
{
	if (!name || !*name) return false;
	auto const it = _Meshes.find(MeshKey(name, "INF_").View());
	return it != _Meshes.end() && it->second.Valid && it->second.Rig == GpuMeshPose::RIG_INFANTRY;
}

InfantryAnim3D::ClipSet const * GpuMesh_Infantry_Clips(char const * name)
{
	if (!name || !*name) return nullptr;
	auto const it = _Meshes.find(MeshKey(name, "INF_").View());
	if (it == _Meshes.end() || !it->second.Valid || it->second.Rig != GpuMeshPose::RIG_INFANTRY || !it->second.InfantryClips.Valid) {
		return nullptr;
	}
	return &it->second.InfantryClips;
}

bool GpuMesh_Has_Bridge(char const * key, char const * rel_path)
{
	if (!key || !*key || !rel_path || !*rel_path) return false;
	if (Find_Ready(MeshKey(key)) != nullptr) return true;
	LoadRequest req;
	req.Key = Upper_Name(key);
	req.RelPath = rel_path;
	req.IsBuilding = true;
	req.IsBridge = true;
	return Find_Or_Load_Request(req) != nullptr;
}

bool GpuMesh_Has_Animal(char const * name)
{
	if (!name || !*name) return false;
	if (LoadedMesh const * const ready = Find_Ready(MeshKey(name, "ANI_"))) return ready->Creature.Valid();
	LoadRequest req;
	req.Key = "ANI_" + Upper_Name(name);
	req.RelPath = Upper_Name(name) + ".TSM";
	req.IsAnimal = true;
	auto const mesh = Find_Or_Load_Request(req);
	return mesh && mesh->Creature.Valid();
}

CreatureClip::Set const * GpuMesh_Animal_Clips(char const * name)
{
	if (!name || !*name) return nullptr;
	auto const it = _Meshes.find(MeshKey(name, "ANI_").View());
	return (it != _Meshes.end() && it->second.Valid && it->second.Creature.Valid()) ? &it->second.Creature : nullptr;
}
bool GpuMesh_Has_Building(char const * key, char const * rel_path, char const * night_path)
{
	if (rel_path == nullptr || rel_path[0] == '\0') {
		return false;
	}
	if (Find_Ready(MeshKey(key)) != nullptr) {
		return true;
	}
	LoadRequest req;
	req.Key = Upper_Name(key);
	req.RelPath = rel_path;
	if (night_path != nullptr && night_path[0] != '\0') {
		req.NightPath = night_path;
	}
	req.IsBuilding = true;
	return Find_Or_Load_Request(req) != nullptr;
}

namespace {

std::string const & Tree_Key(TreeMesh::Model const & model, bool far_view)
{
	static thread_local std::string key;
	key.assign(model.Key);
	if (far_view) key += "_LO";
	return key;
}

LoadRequest Tree_Request(TreeMesh::Model const & model, bool far_view)
{
	LoadRequest req;
	req.IsTree = true;
	req.Key = Tree_Key(model, far_view);
	req.RelPath = std::string(model.Path) + (far_view ? "_LO.TSM" : ".TSM");
	return req;
}

}	// namespace

void TreeMesh::Request(Model const & model)
{
	Find_Or_Load_Request(Tree_Request(model, false));
	if (model.HasFar) {
		Find_Or_Load_Request(Tree_Request(model, true));
	}
}

bool TreeMesh::Is_Coming(Model const & model)
{
	return GpuMesh_Is_Coming(Tree_Key(model, false).c_str()) || (model.HasFar && GpuMesh_Is_Coming(Tree_Key(model, true).c_str()));
}

static bool Add_Mesh_Instance(GpuMeshInstance const & inst, GpuMeshShown * shown, LoadedMesh const * mesh);

bool TreeMesh::Draw(TerrainTypeClass const & type, Model const & model, int cx, int cy, GpuMeshInstance & inst)
{
	float const t = model.HasFar ? GpuMeshBuilding::Lod_Transition_Share(Camera_Zoom(), 1.50f, 1.85f) : 1.0f;
	bool const low = t < 0.5f;
	bool const transition = GpuMeshBuilding::Lod_Transition_Active(t) && GpuMesh_Remaining_Room() >= 2;
	auto tree = [&model](bool far_view, bool request) -> LoadedMesh const * {
		if (far_view && !model.HasFar) {
			return nullptr;
		}
		auto const it = _Meshes.find(Tree_Key(model, far_view));
		if (it != _Meshes.end() && it->second.Valid) {
			if (!it->second.IsTree) return nullptr;
			it->second.LastUsedPicture = _Picture;
			return &it->second;
		}
		if (request) {
			Find_Or_Load_Request(Tree_Request(model, far_view));
		}
		return nullptr;
	};

	// Queue the second level only once the first is resident or known to be spoilt, and keep a cached fallback while it loads.
	auto const preferred = tree(low, true);
	auto const other = (!preferred || transition) ? tree(!low, preferred != nullptr || GpuMesh_Settled_Key(Tree_Key(model, low).c_str())) : nullptr;
	auto const low_mesh = low ? preferred : other;
	auto const high_mesh = low ? other : preferred;
	if (!low_mesh && !high_mesh) return false;

	// Use the stationary object's depth, with both sides of leaves visible.
	inst.IsBuilding = true;
	// The red material channel is a leaf mask. Reuse the renderer's luminance ramp
	// to go from dusty sage through straw to sunburnt tips, keeping leaf detail.
	float const stress = inst.TreeStress;
	float const scorch = std::max(0.0f, stress - 0.76f) * 4.0f;
	for (int i = 0; i < 16; ++i) {
		float const value = float(i) / 15.0f;
		inst.HouseRamp[i][0] = value * (0.99f + 0.65f * stress - 0.18f * scorch);
		inst.HouseRamp[i][1] = value * (1.13f - 0.065f * stress - 0.20f * scorch);
		inst.HouseRamp[i][2] = value * (0.65f - 0.22f * stress + 0.035f * scorch);
	}
	// On an infested plant the channel marks its crystals instead, and they have the colour of their field.
	Field_Ramp(type, cx, cy, inst.HouseRamp);
	// The caller's place and size of it, and the breath of a fungus or a pod about its foot.
	GpuMeshPose::Mat34 root = inst.Parts ? inst.Parts[0] : GpuMeshPose::Mat34::Identity();
	float wider, taller;
	Breath(type, cx, cy, wider, taller);
	for (int row = 0; row < 3; ++row) {
		root.M[row * 4 + 0] *= wider;
		root.M[row * 4 + 1] *= wider;
		root.M[row * 4 + 2] *= taller;
	}
	inst.Parts = &root;
	auto submit = [&](bool far_view, float dither) {
		auto const mesh = far_view ? low_mesh : high_mesh;
		std::snprintf(inst.Name, sizeof(inst.Name), "%s", Tree_Key(model, far_view).c_str());
		Wind(type, cx, cy, mesh->BoundsHi[2], inst.PartBelts[0], inst.PartBelts[1]);
		inst.LodDither = dither;
		return Add_Mesh_Instance(inst, nullptr, mesh);
	};
	bool const added = low_mesh && high_mesh
		? submit(true, -t) && submit(false, t)
		: submit(low_mesh != nullptr, 0.0f);
	inst.LodDither = 0.0f;
	inst.Parts = nullptr;
	return added;
}

bool GpuMesh_Settled_Key(char const * key)
{
	auto const it = _Meshes.find(MeshKey(key).View());
	return it != _Meshes.end() && it->second.Settled;
}

bool GpuMesh_Is_Coming(char const * key)
{
	auto const it = _Meshes.find(MeshKey(key).View());
	return it != _Meshes.end() && !it->second.Valid && !it->second.Settled && LoadClock::now() - it->second.Asked < std::chrono::seconds(2);
}

bool GpuMesh_Node_List(char const * key, int & count, int (&parents)[GpuMeshPose::RIG_NODES_MAX],
	float (&pivots)[GpuMeshPose::RIG_NODES_MAX][3], char const * (&names)[GpuMeshPose::RIG_NODES_MAX])
{
	auto const it = _Meshes.find(MeshKey(key).View());
	if (it == _Meshes.end() || !it->second.Valid) {
		count = 0;
		return false;
	}
	LoadedMesh const & m = it->second;
	count = std::min(int(m.NodeCount), GpuMeshPose::RIG_NODES_MAX);
	for (int i = 0; i < count; ++i) {
		parents[i] = m.Parents[i];
		pivots[i][0] = m.Pivots[i][0];
		pivots[i][1] = m.Pivots[i][1];
		pivots[i][2] = m.Pivots[i][2];
		names[i] = m.Names[i].c_str();
	}
	return true;
}

GpuMeshBuildUp::Track const * GpuMesh_Build_Up(char const * key)
{
	auto const it = _Meshes.find(MeshKey(key).View());
	return (it != _Meshes.end() && it->second.Valid && it->second.BuildUp.Valid()) ? &it->second.BuildUp : nullptr;
}

GpuMeshWreck::Pieces const * GpuMesh_Wreck(char const * key)
{
	auto const it = _Meshes.find(MeshKey(key).View());
	if (it == _Meshes.end() || !it->second.Valid || it->second.WreckStatus != WRECK_READY
		|| !bgfx::isValid(it->second.WreckVb) || !bgfx::isValid(it->second.WreckIb)) {
		return nullptr;
	}
	return it->second.Wreck.get();
}

bool GpuMesh_Can_Wreck(char const * key)
{
	auto const it = _Meshes.find(MeshKey(key).View());
	return it != _Meshes.end() && it->second.Valid && it->second.CanWreck && it->second.WreckStatus != WRECK_FAILED;
}

void GpuMesh_Want_Wreck(char const * key, bool urgent)
{
	auto const it = _Meshes.find(MeshKey(key).View());
	if (it == _Meshes.end()) {
		return;
	}
	LoadedMesh & mesh = it->second;
	if (!mesh.Valid) {
		if (!mesh.Settled) {
			mesh.WantWreck = true;
			mesh.WantWreckUrgent = mesh.WantWreckUrgent || urgent;
		}
		return;
	}
	Queue_Wreck(it->first, mesh, urgent, urgent);
}

bool GpuMesh_Bounds(char const * key, float (&lo)[3], float (&hi)[3])
{
	auto const it = _Meshes.find(MeshKey(key).View());
	if (it == _Meshes.end() || !it->second.Valid) {
		return false;
	}
	std::copy(it->second.BoundsLo, it->second.BoundsLo + 3, lo);
	std::copy(it->second.BoundsHi, it->second.BoundsHi + 3, hi);
	return true;
}

GpuMeshPose::RepairArm::SurfaceGrid const * GpuMesh_Surface(char const * name)
{
	if (name == nullptr || name[0] == '\0') {
		return nullptr;
	}
	auto const it = _Meshes.find(MeshKey(name).View());
	if (it == _Meshes.end() || !it->second.Valid || !it->second.Surface.Valid) {
		return nullptr;
	}
	return &it->second.Surface;
}

GpuMeshPose::RigKind GpuMesh_Rig(char const * name)
{
	LoadedMesh const * mesh = Find_Or_Load(name);
	return (mesh != nullptr) ? mesh->Rig : GpuMeshPose::RIG_NONE;
}

GpuMeshPose::VehicleParts const * GpuMesh_Vehicle_Parts(char const * name)
{
	LoadedMesh const * mesh = Find_Or_Load(name);
	return (mesh != nullptr && mesh->Rig == GpuMeshPose::RIG_VEHICLE) ? &mesh->Parts : nullptr;
}

float const (*GpuMesh_Pivots(char const * name))[3]
{
	LoadedMesh const * mesh = Find_Or_Load(name);
	return (mesh != nullptr) ? mesh->Pivots : nullptr;
}

GpuMeshPose::DeployRow const * GpuMesh_Deploys(char const * name)
{
	LoadedMesh const * mesh = Find_Or_Load(name);
	return (mesh != nullptr) ? mesh->Deploy : nullptr;
}

int GpuMesh_Node(char const * name, char const * node)
{
	LoadedMesh const * mesh = Find_Or_Load(name);
	for (uint32_t n = 0; mesh != nullptr && n < mesh->NodeCount; ++n) {
		if (mesh->Names[n] == node) {
			return int(n);
		}
	}
	return -1;
}

unsigned GpuMesh_Nodes_Under(char const * name, int node)
{
	LoadedMesh const * mesh = Find_Or_Load(name);
	unsigned under = 0u;
	for (int n = 0; mesh != nullptr && node >= 0 && n < int(mesh->NodeCount); ++n) {
		// A node's parent stands before it.
		if (n == node || (mesh->Parents[n] >= 0 && ((under >> mesh->Parents[n]) & 1u))) {
			under |= 1u << n;
		}
	}
	return under;
}

float GpuMesh_Stride_Limit(char const * name, int gait_style)
{
	LoadedMesh const * mesh = Find_Or_Load(name);
	if (mesh == nullptr || !GpuMeshPose::Is_Walker(mesh->Rig)) {
		return 0.0f;
	}
	return GpuMeshPose::Titan_Stride_Limit(mesh->Pivots, gait_style);
}

bool GpuMesh_Has_Flames(char const * name)
{
	// Asked by the simulation's shots: only looks, so a model is never loaded outside a drawn frame.
	auto const it = _Meshes.find(MeshKey(name).View());
	return it != _Meshes.end() && it->second.Valid && it->second.Rig == GpuMeshPose::RIG_WOLVERINE;
}

void GpuMesh_Shadow_Fall(float & right, float & up)
{
	Shadow_Fall(right, up);
}

unsigned GpuMesh_Picture(void)
{
	return _Picture;
}

void GpuMesh_Begin_Frame(void)
{
	++_Picture;
	_EvictionPending = true;
	bgfx::Stats const * const stats = bgfx::getStats();
	int64_t const card_max = Card_Budget_Bytes();
	int64_t const card_used = (stats != nullptr && stats->gpuMemoryUsed >= 0) ? stats->gpuMemoryUsed : -1;
	bool const was_pressure = _Pressure.Active;
	GpuMeshCache::Update_Pressure_Budget(_Pressure, _Picture, card_max, card_used, Base_Vram_Budget(), _TotalVramBytes);
	if (_Pressure.Active != was_pressure) {
		DebugString("[GPUMESH] card pressure %s (free=%lldMB/%lldMB, model budget=%.0fMB, models=%.0fMB)\n",
			_Pressure.Active ? "on" : "off",
			static_cast<long long>(std::max<int64_t>(0, card_max - card_used) >> 20),
			static_cast<long long>(card_max >> 20),
			double(Vram_Budget()) / (1024.0 * 1024.0),
			double(_TotalVramBytes) / (1024.0 * 1024.0));
	}
	_FrameDraws.clear();
	_WaitingCasts.clear();
	_FrameLamps.clear();
	_FrameBodies.clear();
	_BodyVerts.clear();
	_BodiesSent = false;
	_FrameFaces.clear();
	_MaterialDrawn = false;
	_ShadowActive = false;
	_TerrainDepthReady = false;
	GpuMuzzle_Begin_Frame();
	TibModels::Begin_Picture();
	SignSheet::Begin_Picture();
	Load_On(3, false);
}


void GpuMesh_Evict_Idle(void)
{
	if (_EvictionPending) {
		_EvictionPending = false;
		Evict_Idle_Wrecks();
		Evict_Aged_Speculative_Ahead();
		Evict_Lru_If_Needed();
	}
}


namespace {

// Each measured point of these nodes, about the draw point.
template<class Each>
void For_Extent(char const * name, GpuMeshPose::Mat34 const * nodes, unsigned which, Each each)
{
	LoadedMesh const * mesh = Find_Or_Load(name);
	for (size_t p = 0; mesh != nullptr && p < mesh->Shadow.size(); ++p) {
		ShadowPart const & part = mesh->Shadow[p];
		if (((which >> part.Node) & 1u) == 0u) {
			continue;
		}
		for (float const (&s)[3] : part.Support) {
			float x = 0.0f, y = 0.0f, z = 0.0f;
			nodes[part.Node].Transform_Point(s[0], s[1], s[2], x, y, z);
			each(x, y, z);
		}
	}
}

}	// namespace

void GpuMesh_Extent(char const * name, GpuMeshPose::Mat34 const * nodes, unsigned which, float const up[3], float & low, float & high)
{
	low = 1.0e9f;
	high = -1.0e9f;
	For_Extent(name, nodes, which, [&](float x, float y, float z) {
		float const over = (up[0] * x + up[1] * y + up[2] * z) / std::max(up[2], 0.2f);
		low = std::min(low, over);
		high = std::max(high, over);
	});
	if (low > high) {
		low = high = 0.0f;
	}
}

float GpuMesh_Bar_Line(char const * name, GpuMeshPose::Mat34 const * nodes, float left, float right)
{
	float line = 1.0e9f;
	For_Extent(name, nodes, ~0u, [&](float x, float y, float z) {
		float const px = GpuMeshPose::INV_SQRT2 * (x + y);
		if (px >= left && px <= right) {
			line = std::min(line, 0.5f * px + 0.5f * GpuMeshPose::INV_SQRT2 * (x - y) - GpuMeshPose::SIN_60 * z);
		}
	});
	return line;
}

void GpuMesh_Outline(char const * name, std::function<void (int, float const (&)[3])> const & each)
{
	LoadedMesh const * mesh = Find_Or_Load(name);
	for (size_t p = 0; mesh != nullptr && p < mesh->Shadow.size(); ++p) {
		int const node = mesh->Shadow[p].Node;
		for (float const (&s)[3] : mesh->Shadow[p].Support) {
			// A skinned model's points are where they are at rest.
			float const point[3] = {
				s[0] - (mesh->IsSkinned ? mesh->RestPos[node][0] : 0.0f),
				s[1] - (mesh->IsSkinned ? mesh->RestPos[node][1] : 0.0f),
				s[2] - (mesh->IsSkinned ? mesh->RestPos[node][2] : 0.0f)
			};
			each(node, point);
		}
	}
}

float GpuMesh_Front(char const * name, GpuMeshPose::Mat34 const * nodes, unsigned which)
{
	float front = 0.0f;
	For_Extent(name, nodes, which, [&front](float x, float y, float z) {
		front = std::max(front, GpuMeshPose::Key_Front(x, y, z));
	});
	return front;
}

void GpuMesh_Front_Bands(char const * name, GpuMeshPose::Mat34 const * nodes, unsigned which, BuildingCover::BandProfile & out)
{
	out.Reset();
	LoadedMesh const * mesh = Find_Or_Load(name);
	if (mesh == nullptr) {
		return;
	}
	std::vector<ShadowPart> const & parts = !mesh->FrontParts.empty() ? mesh->FrontParts : mesh->Shadow;
	for (ShadowPart const & part : parts) {
		if (((which >> part.Node) & 1u) == 0u) {
			continue;
		}
		for (float const (&s)[3] : part.Support) {
			float x = 0.0f, y = 0.0f, z = 0.0f;
			nodes[part.Node].Transform_Point(s[0], s[1], s[2], x, y, z);
			out.Add_Vertex(x, y, z);
		}
	}
}

namespace {

// The place of every node about the draw point, and of the belts. Answers how much farther than the mesh's Reach that may bring a vertex.
float Pose_Nodes(LoadedMesh const & mesh, GpuMeshInstance const & inst, GpuMeshPose::Mat34 * world, float (&belts)[2])
{
	int const node_count = int(mesh.NodeCount);
	auto const joint = [&mesh](int n) { return GpuMeshPose::Mat34::Translation(mesh.Pivots[n][0], mesh.Pivots[n][1], mesh.Pivots[n][2]); };
	if (mesh.Rig == GpuMeshPose::RIG_INFANTRY) {
		if (mesh.IsSkinned) {
			GpuMeshPose::Mat34 const rot = GpuMeshPose::Mat34::RotZ(std::isfinite(inst.Infantry.Yaw) ? inst.Infantry.Yaw : 0.0f);
			for (int n = 0; n < node_count; ++n) {
				world[n] = rot;
			}
		} else {
			GpuMeshPose::Evaluate_Infantry_Nodes(mesh.Pivots, mesh.Parents, inst.Infantry, world);
		}
		return 0.0f;
	}
	if (mesh.Rig == GpuMeshPose::RIG_BUILDING || mesh.Rig == GpuMeshPose::RIG_TIBERIUM) {
		for (int n = 0; n < node_count; ++n) {
			world[n] = (mesh.Parents[n] >= 0 && mesh.Parents[n] < n) ? GpuMeshPose::Multiply(world[mesh.Parents[n]], joint(n)) : joint(n);
		}
		return 0.0f;
	}
	if (mesh.Rig == GpuMeshPose::RIG_CORE_DEFENDER) {
		if (inst.Deployed && mesh.Deploy != nullptr) {
			GpuMeshPose::CoreDefender::Evaluate_Fold(inst.Deploy.Share, inst.Vehicle.Hull, world);
		} else {
			GpuMeshPose::CoreDefender::Evaluate_Nodes(inst.Defender, world);
		}
		return 0.0f;
	}
	if (inst.Deployed && mesh.Deploy != nullptr) {
		GpuMeshPose::Mat34 base[GpuMeshPose::RIG_NODES_MAX];
		for (int n = 0; n < node_count; ++n) {
			base[n] = joint(n);
		}
		if (GpuMeshPose::Is_Walker(mesh.Rig)) {
			GpuMeshPose::Pose_Rig(mesh.Rig, mesh.Pivots, GpuMeshPose::Gait_Style(inst.Pose.GaitStyle), inst.Pose, base);
		} else {
			for (int n = 0; n < node_count; ++n) {
				if (mesh.Parents[n] < 0) {
					base[n] = GpuMeshPose::Multiply(inst.Vehicle.Hull, base[n]);
				} else if (mesh.Rig == GpuMeshPose::RIG_VEHICLE && mesh.Parts.Role[n] == GpuMeshPose::ROLE_WHEEL) {
					float const roll = 2.0f * GpuMeshPose::PI_F * GpuMeshPose::Share_Of(
						inst.Vehicle.Ground.At(mesh.Parts.Side[n]),
						2.0 * double(GpuMeshPose::PI_F) * double(std::max(mesh.Parts.Radius[n], 0.1f)));
					base[n] = GpuMeshPose::Multiply(base[n], GpuMeshPose::Mat34::RotY(roll));
				}
			}
			GpuMeshPose::GroundCovered ground = inst.Vehicle.Ground;
			if (mesh.Deploy->BeltWay != nullptr) {
				ground.Dist += double(mesh.Deploy->BeltWay(inst.Deploy.Share));
			}
			GpuMeshPose::Belt_Phases(mesh.Parts, ground, belts);
		}
		return GpuMeshPose::Evaluate_Deployed_Nodes(*mesh.Deploy, mesh.DeployNode, mesh.Pivots, mesh.Parents, node_count, inst.Deploy, base, world,
			(mesh.Rig == GpuMeshPose::RIG_VEHICLE) ? &mesh.Parts : nullptr);
	}
	if (mesh.Rig == GpuMeshPose::RIG_MAMMOTH) {
		GpuMeshPose::Evaluate_Mammoth_Nodes(mesh.Pivots, mesh.Parents, inst.Mammoth, world);
	} else if (mesh.Rig == GpuMeshPose::RIG_REAPER) {
		GpuMeshPose::Evaluate_Reaper_Nodes(mesh.Pivots, inst.Reaper, world);
	} else if (mesh.Rig == GpuMeshPose::RIG_VEHICLE) {
		GpuMeshPose::Evaluate_Vehicle_Nodes(mesh.Parts, mesh.Pivots, mesh.Parents, node_count, inst.Vehicle, world);
		GpuMeshPose::Vehicle_Belt_Phases(mesh.Parts, inst.Vehicle, belts);
	} else {
		GpuMeshPose::Evaluate_Rig_Nodes(mesh.Rig, mesh.Pivots, mesh.Parents, inst.Pose, world, node_count);
		int const posed = (mesh.Rig == GpuMeshPose::RIG_TITAN && node_count >= GpuMeshPose::TN_ARM_COUNT)
			? int(GpuMeshPose::TN_ARM_COUNT)
			: GpuMeshPose::RIG_TABLE[mesh.Rig].NodeCount;
		for (int n = posed; n < node_count; ++n) {
			world[n] = GpuMeshPose::Multiply(world[mesh.Parents[n]], joint(n));
		}
	}
	return 0.0f;
}

// An animal's skin as it stands, for as long as this picture lasts. Answers its place in _FrameBodies.
int Add_Body(LoadedMesh const & mesh, CreatureClip::Pose const & pose)
{
	FrameBody body;
	body.First = uint32_t(_BodyVerts.size());
	size_t const count = mesh.Creature.PointOf.size();
	_BodyVerts.resize(_BodyVerts.size() + count);
	GpuVertex * const verts = &_BodyVerts[body.First];
	for (size_t i = 0; i < count; ++i) {
		CreatureClip::Point const & point = pose.Points[mesh.Creature.PointOf[i]];
		GpuVertex & v = verts[i];
		v = GpuVertex();
		std::copy(point.Pos, point.Pos + 3, v.Pos);
		std::copy(point.Normal, point.Normal + 3, v.Normal);
		std::copy(&mesh.CreatureUv[i * 2u], &mesh.CreatureUv[i * 2u] + 2, v.UvNode);
		v.Way[3] = point.Flesh;
	}
	bool const swims = (mesh.Creature.Head.Flags & CreatureClip::FLAG_WATER) != 0u;
	std::vector<uint32_t> above;
	for (std::vector<uint32_t> const & part : mesh.CreatureParts) {
		if (swims) {
			above.clear();
			std::copy_if(part.begin(), part.end(), std::back_inserter(above), [&pose](uint32_t p) { return pose.Points[p].Pos[2] > 0.0f; });
			if (above.empty()) {
				continue;
			}
		}
		Find_Support(body.Shadow.emplace_back(), pose.Points, swims ? above : part);
	}
	_FrameBodies.push_back(std::move(body));
	return int(_FrameBodies.size()) - 1;
}

}	// namespace

bool GpuMesh_Pose(GpuMeshInstance const & inst, GpuMeshShown & shown)
{
	LoadedMesh const * mesh = Find_Or_Load(inst.Name);
	if (mesh == nullptr) {
		return false;
	}
	shown.NodeCount = int(mesh->NodeCount);
	Pose_Nodes(*mesh, inst, shown.Nodes, shown.Belts);
	return true;
}

int GpuMesh_Remaining_Room(void)
{
	return MAX_INSTANCES + PLANT_INSTANCES - int(_FrameDraws.size());
}

bool GpuMesh_Has_Room(void)
{
	// The meshes are drawn in true colour only; without it the sprite has to stay.
	return GpuMesh_Remaining_Room() > 0 && GpuTerrain_True_Colour_Frame();
}

bool GpuMesh_Add_Instance(GpuMeshInstance const & inst, GpuMeshShown * shown)
{
	return Add_Mesh_Instance(inst, shown, nullptr);
}

static bool Add_Mesh_Instance(GpuMeshInstance const & inst, GpuMeshShown * shown, LoadedMesh const * mesh)
{
	if (!GpuMesh_Has_Room()) {
		return false;
	}
	if (mesh == nullptr) mesh = Find_Or_Load(inst.Name);
	LoadedMesh const * const worn = inst.Wears != nullptr ? Find_Loaded(inst.Wears) : mesh;
	if (mesh == nullptr || worn == nullptr
		|| (inst.Broken && (mesh->Wreck == nullptr || !bgfx::isValid(mesh->WreckVb) || !bgfx::isValid(mesh->WreckIb) || inst.Parts == nullptr))
		|| mesh->Creature.Valid() != (inst.Body != nullptr)
		|| (inst.Body != nullptr && inst.Body->Points.size() != mesh->Creature.Head.Points)) {
		return false;
	}
	Mark_Drawn(mesh);
	if (worn != mesh) Mark_Drawn(worn);
	if (inst.Broken) {
		const_cast<LoadedMesh *>(mesh)->LastWreckPicture = _Picture;
	}
	int const node_count = inst.Broken ? mesh->Wreck->Count : std::min(int(mesh->NodeCount), GpuMeshPose::SKIN_NODES_MAX);
	if (inst.Parts != nullptr && inst.PartCount > 0 && node_count > inst.PartCount) {
		return false;
	}
	if (inst.SensorOutline) {
		for (DrawEntry const & existing : _FrameDraws) {
			if (HiddenOutlineLogic::Should_Skip_Sensor_Outline_Duplicate(
				existing.Inst.UndergroundReveal, existing.Reveal[3],
				_stricmp(existing.Inst.Name, inst.Name) == 0,
				existing.Inst.DrawX - inst.DrawX, existing.Inst.DrawY - inst.DrawY)) {
				return false;
			}
		}
	}

	DrawEntry & entry = _FrameDraws.emplace_back();
	entry.Mesh = mesh;
	entry.Worn = worn;
	entry.Inst = inst;
	entry.Inst.Wears = nullptr;		// Only good during this call.
	entry.Inst.Body = nullptr;
	if (inst.RevealOnly) {
		entry.Inst.CastShadow = false;
		entry.Inst.Card = false;
		entry.Inst.CardDug = false;
	}
	if (inst.Body != nullptr) {
		entry.Body = Add_Body(*mesh, *inst.Body);
	}
	entry.Inst.SelectPlace = (inst.SensorOutline || inst.RevealOnly) ? 0 : GpuSprite_Select_Outline(entry.Inst.SelectLine);
	std::memset(entry.Nodes, 0, sizeof(entry.Nodes));

	entry.Inst.Pose.SoleToe = mesh->SoleToe;
	entry.Inst.Pose.SoleHeel = mesh->SoleHeel;

	GpuMeshPose::Mat34 world[GpuMeshPose::SKIN_NODES_MAX];
	entry.Reach = mesh->Reach;
	entry.ShadowTop = mesh->ShadowTop;
	if (inst.Parts != nullptr) {
		entry.Inst.Parts = nullptr;		// Only good during this call.
		std::copy(inst.PartBelts, inst.PartBelts + 2, entry.Belts);
		for (int n = 0; n < node_count; ++n) {
			if (!mesh->IsSkinned && ((inst.PartsLeftOut >> n) & 1u)) {
				world[n] = GpuMeshPose::Mat34();		// All its corners in one place: nothing is drawn.
			} else {
				world[n] = inst.Parts[n];
				if (((inst.PartsLeftOut >> n) & 1u) == 0u) {
					if (mesh->IsSkinned) {
						float ox = 0.0f, oy = 0.0f, oz = 0.0f;
						world[n].Transform_Point(mesh->RestPos[n][0], mesh->RestPos[n][1], mesh->RestPos[n][2], ox, oy, oz);
						entry.Reach = std::max(entry.Reach, mesh->Reach + std::sqrt(ox * ox + oy * oy));
					} else {
						entry.Reach = std::max(entry.Reach, mesh->Reach + std::sqrt(world[n].M[3] * world[n].M[3] + world[n].M[7] * world[n].M[7] + world[n].M[11] * world[n].M[11]));
					}
				}
			}
		}
	} else {
		entry.Reach += Pose_Nodes(*mesh, entry.Inst, world, entry.Belts);
		if (inst.PartsLeftOut != 0u) {
			for (int n = 0; n < node_count; ++n) {
				if ((inst.PartsLeftOut >> n) & 1u) {
					world[n] = GpuMeshPose::Mat34();
				}
			}
		}
		if (inst.Deployed && mesh->Deploy != nullptr) {
			// The mesh was measured with its gun lying on it. Raised, the gun or mast casts its shadow up to the top.
			GpuMeshPose::DeployRow const & row = *mesh->Deploy;
			for (char const * barrel : row.Barrels) {
				for (int n = 0; barrel != nullptr && n < node_count; ++n) {
					if (mesh->Names[n] == barrel) {
						float x, y, z;
						world[n].Transform_Point(row.Muzzle[0], row.Muzzle[1], row.Muzzle[2], x, y, z);
						entry.ShadowTop = std::max(entry.ShadowTop, z);
					}
				}
			}
			if (row.TallNode != nullptr) {
				for (int n = 0; n < node_count; ++n) {
					if (mesh->Names[n] == row.TallNode) {
						float x, y, z;
						world[n].Transform_Point(row.TallPoint[0], row.TallPoint[1], row.TallPoint[2], x, y, z);
						entry.ShadowTop = std::max(entry.ShadowTop, z);
					}
				}
			}
		}
	}
	for (int n = 0; n < node_count; ++n) {
		for (int r = 0; r < 3; ++r) {
			entry.Nodes[n * 3 + r][0] = world[n].M[r * 4 + 0];
			entry.Nodes[n * 3 + r][1] = world[n].M[r * 4 + 1];
			entry.Nodes[n * 3 + r][2] = world[n].M[r * 4 + 2];
			entry.Nodes[n * 3 + r][3] = world[n].M[r * 4 + 3];
		}
	}

	entry.FacesTo = inst.Broken ? mesh->WreckIndexCount : mesh->IndexCount;
	if (inst.PartsLeftOut != 0u && !mesh->IsSkinned && !inst.Broken) {
		entry.FacesFrom = mesh->IndexCount;
		entry.FacesTo = 0u;
		for (int n = 0; n < node_count; ++n) {
			if (((inst.PartsLeftOut >> n) & 1u) == 0u && mesh->FacesTo[n] != 0u) {
				entry.FacesFrom = std::min(entry.FacesFrom, mesh->FacesFrom[n]);
				entry.FacesTo = std::max(entry.FacesTo, mesh->FacesTo[n]);
			}
		}
	}

	if (shown != nullptr) {
		int const shown_count = std::min(node_count, GpuMeshPose::RIG_NODES_MAX);
		shown->NodeCount = shown_count;
		std::copy(world, world + shown_count, shown->Nodes);
		std::copy(entry.Belts, entry.Belts + 2, shown->Belts);
	}

	entry.Inst.Faces = nullptr;		// Only good during this call.
	if (entry.Inst.CastShadow) {
		float fall[2] = {};
		Shadow_Fall(fall[0], fall[1]);
		if (inst.FaceCount > 0) {
			Cast_Shadow(entry, fall[0], fall[1]);
			Take_Faces(entry, inst.Faces);
		} else {
			if (!_WaitingCasts.empty() && (fall[0] != _WaitingFall[0] || fall[1] != _WaitingFall[1])) {
				Settle_Casts();
			}
			_WaitingFall[0] = fall[0];
			_WaitingFall[1] = fall[1];
			_WaitingCasts.push_back(uint32_t(_FrameDraws.size() - 1u));
		}
	}

	// What the records of its 1999 art would have been tagged with.
	GpuSpriteOverlay over;
	GpuSprite_Get_Overlay(over);
	if (over.HordeTint > 0.0f || over.HordeGlow > 0.0f) {
		float const seconds = over.Clock / 15.0f;
		float const pulse = 0.5f + 0.5f * std::sin(seconds * 2.2f + over.HordePhase);
		entry.Horde[0] = over.HordeTint;
		entry.Horde[1] = over.HordeGlow * (1.0f + 0.8f * over.Night) * (0.35f + 0.65f * pulse);
		entry.Horde[2] = over.HordePhase;
		entry.Horde[3] = seconds;
	}
	for (int i = 0; i < 4 * LIGHT_UNIFORM_VECS; ++i) {
		entry.Lights[i / 4][i % 4] = inst.Lights != nullptr ? std::clamp(inst.Lights[i], 0.0f, 1.0f) : 1.0f;
	}
	entry.Inst.Lights = nullptr;	// Only good during this call, as the lamps.
	entry.Inst.Lamps = nullptr;
	entry.FirstLamp = _FrameLamps.size();
	for (int i = 0; i < inst.LampCount && entry.LampCount < LAMPS_MAX; ++i) {
		GpuMeshLamp const & lamp = inst.Lamps[i];
		if (lamp.Node < 0 || lamp.Node >= node_count || ((inst.PartsLeftOut >> lamp.Node) & 1u)) {
			continue;
		}
		std::array<float, 8> v = {};
		world[lamp.Node].Transform_Point(lamp.At[0], lamp.At[1], lamp.At[2], v[0], v[1], v[2]);
		v[3] = 100.0f * float(lamp.Kind) + std::clamp(lamp.Radius, 0.1f, 99.0f);
		if (lamp.Kind == GpuMeshBuilding::BuildingLamp::GLASS) {
			v[4] = lamp.Colour[0];
			v[5] = lamp.Sag;
			v[6] = std::fmod(over.Clock / 15.0f, 512.0f);
			v[7] = lamp.Turn;
		} else {
			for (int c = 0; c < 3; ++c) {
				v[4 + c] = lamp.Colour[c] * lamp.Level;
			}
			v[7] = (lamp.Kind == GpuMeshBuilding::BuildingLamp::RING || lamp.Kind == GpuMeshBuilding::BuildingLamp::BEAM) ? lamp.Turn : lamp.Level;
		}
		_FrameLamps.push_back(v);
		++entry.LampCount;
	}
	entry.Water[0] = over.WaterLine;
	entry.Water[1] = over.WaterClipCode;
	if (entry.Body >= 0 && (mesh->Creature.Head.Flags & CreatureClip::FLAG_WATER) && entry.Water[1] < 10.0f) {
		entry.Water[1] = 10.0f;			// Mesh_Sunk; Submit_World draws what is under water by itself.
	}
	entry.Water[2] = over.WaterWet;
	entry.Water[3] = Waterline::FOAM_PX;
	for (int c = 0; c < 3; ++c) {
		entry.Inst.Light[c] *= over.SunRgb[c];
	}
	if (over.WxActive && !inst.Card && inst.Gone <= 0.0f && inst.Burnt <= 0.0f) {
		float const snow_heat = std::clamp(1.0f - over.WxHeat * 1.5f, 0.0f, 1.0f);
		float const t_dry = std::clamp((over.WxHeat - 0.45f) / (0.90f - 0.45f), 0.0f, 1.0f);
		float const wet_dry = 1.0f - t_dry * t_dry * (3.0f - 2.0f * t_dry);
		entry.Wx[0] = over.WxWet * wet_dry;
		entry.Wx[1] = over.WxRain;
		entry.Wx[2] = over.WxNoSnow ? 0.0f : (over.WxSnow * snow_heat);
		entry.Wx[3] = over.WxDust;
		entry.WxMeta[0] = over.WxAmbient;
		entry.WxMeta[1] = over.WxClock;
		entry.WxMeta[2] = over.IonArcLevel;
		entry.WxMeta[3] = over.IonSeed;
		entry.WxTint[0] = over.WxTint[0];
		entry.WxTint[1] = over.WxTint[1];
		entry.WxTint[2] = over.WxTint[2];
		entry.WxTint[3] = over.IonEdgeLevel;
		entry.IonSheen[0] = over.IonSheen[0];
		entry.IonSheen[1] = over.IonSheen[1];
		entry.IonSheen[2] = over.IonSheen[2];
		entry.IonSheen[3] = over.IonSeconds;
	}
	GpuSprite_Get_Object_Light(entry.Gain);

	if (!inst.SensorOutline && !inst.RevealOnly) {
		Add_Flames(entry, world, node_count);
	}

	entry.Order = GpuSprite_Record_Count();
	if (HiddenOutlineLogic::Takes_Mesh_Reveal(entry.Inst.IsBuilding, entry.Inst.Card, entry.Inst.CardDug, entry.Inst.SensorOutline, entry.Inst.Gone, GpuSprite_Hidden_Outline_Open())) {
		int const code = int(GpuSprite_Mesh_Outline()) - 1;
		entry.Reveal[0] = float((code >> 11) & 31) / 31.0f;
		entry.Reveal[1] = float((code >> 5) & 63) / 63.0f;
		entry.Reveal[2] = float(code & 31) / 31.0f;
		entry.Reveal[3] = float((code >> 16) & 63) / 63.0f;
		entry.RevealBuried = entry.Inst.CardDug && GpuSprite_Hidden_Outline_Buried();
		if (entry.Inst.UndergroundReveal && entry.Reveal[3] > 0.0f) {
			for (size_t i = 0; i + 1 < _FrameDraws.size(); ++i) {
				DrawEntry & existing = _FrameDraws[i];
				if (existing.Inst.SensorOutline && HiddenOutlineLogic::Should_Skip_Sensor_Outline_Duplicate(
					true, entry.Reveal[3],
					_stricmp(existing.Inst.Name, entry.Inst.Name) == 0,
					existing.Inst.DrawX - entry.Inst.DrawX, existing.Inst.DrawY - entry.Inst.DrawY)) {
					existing.Inst.SensorColor[3] = 0.0f;
				}
			}
		}
	}
	return true;
}

bool GpuMesh_Has_Draws(void)
{
	return (!_FrameDraws.empty() || TibModels::Has_Draws()) && _Ready;
}

int GpuMesh_Draw_Count(void)
{
	return _Ready ? int(_FrameDraws.size()) : 0;
}

int GpuMesh_Draw_Order(int index)
{
	return _FrameDraws[size_t(index)].Order;
}

void GpuMesh_Draw_Box(int index, int32_t box[4])
{
	Settle_Casts();
	DrawEntry const & e = _FrameDraws[size_t(index)];
	if (e.Inst.SensorOutline || e.Inst.RevealOnly) {
		box[0] = box[1] = box[2] = box[3] = 0;
		return;
	}
	float const reach = e.Reach + 1.0f;
	float b[4] = { e.Inst.DrawX - reach, e.Inst.DrawY - reach, e.Inst.DrawX + reach, e.Inst.DrawY + reach };
	if (e.Inst.CastShadow && !e.Inst.GroundShadowOff && e.ShadowParts > 0) {
		float at[2];
		Shadow_Point(e, at);
		b[0] = std::min(b[0], at[0] + e.ShadowBox[0] - 1.0f);
		b[1] = std::min(b[1], at[1] + e.ShadowBox[1] - 1.0f);
		b[2] = std::max(b[2], at[0] + e.ShadowBox[2] + 1.0f);
		b[3] = std::max(b[3], at[1] + e.ShadowBox[3] + 1.0f);
		float sb[4];
		if (e.Inst.IsBuilding && _ShadowActive && Building_Shadow_Quad(e, _ShadowBasis, sb)) {
			b[0] = std::min(b[0], sb[0]);
			b[1] = std::min(b[1], sb[1]);
			b[2] = std::max(b[2], sb[2]);
			b[3] = std::max(b[3], sb[3]);
		}
	}
	box[0] = int32_t(std::floor(b[0]));
	box[1] = int32_t(std::floor(b[1]));
	box[2] = int32_t(std::ceil(b[2]));
	box[3] = int32_t(std::ceil(b[3]));
}

void GpuMesh_Set_Terrain_Depth_View(uint16_t view_terrain_depth)
{
	_TerrainDepthView = view_terrain_depth;
}

void GpuMesh_Submit_Terrain_Depth(int tactw, int tacth, int world_ss)
{
	_TerrainDepthReady = false;
	if (!_Ready || _TerrainDepthView == 0 || !bgfx::isValid(_WorldProg) || _FrameDraws.empty()
		|| tactw <= 0 || tacth <= 0 || !GpuTerrain_World_Depth_Sampleable()) {
		return;
	}
	bool any_shadow = false;
	for (DrawEntry const & e : _FrameDraws) {
		if (e.Inst.CastShadow && e.Mesh != nullptr && e.Mesh->Valid) {
			any_shadow = true;
			break;
		}
	}
	if (!any_shadow) {
		return;
	}
	uint16_t const depth_idx = GpuTerrain_World_Depth_Index();
	bgfx::TextureHandle const world_depth = { depth_idx };
	if (!bgfx::isValid(world_depth)) {
		return;
	}
	int const ss = std::max(world_ss, 1);
	int const rt_w = tactw * ss;
	int const rt_h = tacth * ss;
	if (!Ensure_Terrain_Depth(rt_w, rt_h) || !Set_Quad(0.0f, 0.0f, float(tactw), float(tacth))) {
		return;
	}

	bgfx::ViewId const vid = bgfx::ViewId(_TerrainDepthView);
	float proj[16];
	bx::mtxOrtho(proj, 0.0f, float(tactw), float(tacth), 0.0f, 0.0f, 1.0f, 0.0f, bgfx::getCaps()->homogeneousDepth);
	bgfx::setViewFrameBuffer(vid, _TerrainDepthFb);
	bgfx::setViewRect(vid, 0, 0, uint16_t(rt_w), uint16_t(rt_h));
	bgfx::setViewClear(vid, BGFX_CLEAR_NONE);
	bgfx::setViewTransform(vid, nullptr, proj);
	bgfx::setViewMode(vid, bgfx::ViewMode::Sequential);

	float params[PARAM_UNIFORM_VECS][4] = {};
	params[0][2] = 1.0f;
	params[0][3] = 1.0f;
	params[1][2] = MESH_PASS_TERRAIN_DEPTH;
	params[5][0] = 1.0f / float(tactw);
	params[5][1] = 1.0f / float(tacth);
	params[5][2] = bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f;
	params[7][2] = float(tactw);
	params[7][3] = float(tacth);

	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::setUniform(_UParams, params, PARAM_UNIFORM_VECS);
	bgfx::setUniform(_UShadow, _ZeroShadowUniforms, 4);
	bgfx::setTexture(0, _SAlbedo, _BlackTex, point);
	bgfx::setTexture(1, _SMask, _BlackTex, point);
	bgfx::setTexture(5, _SDetail, _BlackTex, point);
	bgfx::setTexture(6, _SDrawn, world_depth, point);
	bgfx::setTexture(7, _SNight, _BlackTex, point);
	bgfx::setTexture(8, _SShadow, _DummyDepthTex, point);
	Bind_No_Signs();
	bgfx::setState(BGFX_STATE_WRITE_RGB);
	bgfx::submit(vid, _WorldProg);
	_TerrainDepthReady = true;
}

void GpuMesh_Set_Shadow_View(uint16_t view_shadow)
{
	_ShadowView = view_shadow;
}

void GpuMesh_Set_Map_Corner(int x, int y)
{
	_MapCorner[0] = double(x);
	_MapCorner[1] = 2.0 * double(y);
}

void GpuMesh_Submit_Shadow(int tactw, int tacth)
{
	Settle_Casts();
	_ShadowActive = false;
	for (DrawEntry & e : _FrameDraws) {
		e.Mapped = false;
		e.BaseSize[0] = 0;
	}
	if (!_Ready || !bgfx::isValid(_ShadowProg) || !bgfx::isValid(_ShadowFb) || _FrameDraws.empty() || tactw <= 0 || tacth <= 0) {
		return;
	}
	auto const near_view = [tactw, tacth](float x, float y, float reach) {
		return x + reach >= -128.0f && x - reach <= float(tactw) + 128.0f && y + reach >= -128.0f && y - reach <= float(tacth) + 128.0f;
	};
	std::vector<DrawEntry *> casters;
	casters.reserve(_FrameDraws.size());
	for (DrawEntry & e : _FrameDraws) {
		if (e.Inst.SensorOutline || e.Inst.RevealOnly || e.Inst.Card || e.Inst.Gone > 0.0f || !e.Inst.CastShadow || e.Mesh == nullptr || !e.Mesh->Valid) {
			continue;
		}
		float at[2];
		Shadow_Point(e, at);
		if (near_view(e.Inst.DrawX, e.Inst.DrawY, e.Reach) || near_view(at[0], at[1], e.Reach)) {
			casters.push_back(&e);
		}
	}
	if (casters.empty()) {
		return;
	}

	float right = 0.0f, rise = 0.0f;
	Shadow_Fall(right, rise);
	GpuMeshShadow::Build_Basis(-right, 2.0f * rise, 1.0f, _ShadowBasis);

	GpuMeshShadow::Bounds bounds;
	for (DrawEntry const * const ep : casters) {
		DrawEntry const & e = *ep;
		float const base_h = Base_Elevation_Units(e);
		float move[2];
		Shadow_Move(e, move);
		float const draw_x = e.Inst.DrawX + move[0];
		float const draw_y_base = 2.0f * (e.Inst.DrawY + move[1] + 0.86602540f * base_h);
		// Rounding keeps the order, so the ends of the pieces are the ends of their points where it stands.
		float lo[3];
		float hi[3];
		if (e.IsMeasured) {
			std::copy(e.ReachLo, e.ReachLo + 3, lo);
			std::copy(e.ReachHi, e.ReachHi + 3, hi);
		}
		if (e.IsMeasured ? e.HasReach : Measure_Reach(e, lo, hi)) {
			bounds.Expand_Point(draw_x + lo[0], draw_y_base + lo[1], lo[2] + base_h);
			bounds.Expand_Point(draw_x + hi[0], draw_y_base + hi[1], hi[2] + base_h);
		}
	}
	if (!bounds.Any) {
		return;
	}
	GpuMeshShadow::Finalize(_ShadowBasis, bounds, GpuMeshShadow::MAP_SIZE, bgfx::getCaps()->originBottomLeft, &_ShadowSpan, _MapCorner);

	bgfx::ViewId const vid = bgfx::ViewId(_ShadowView);
	float proj[16];
	bx::mtxOrtho(proj, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, bgfx::getCaps()->homogeneousDepth);
	bgfx::setViewFrameBuffer(vid, _ShadowFb);
	bgfx::setViewRect(vid, 0, 0, uint16_t(GpuMeshShadow::MAP_SIZE), uint16_t(GpuMeshShadow::MAP_SIZE));
	bgfx::setViewClear(vid, BGFX_CLEAR_DEPTH, 0, 1.0f, 0);
	bgfx::setViewTransform(vid, nullptr, proj);
	bgfx::setViewMode(vid, bgfx::ViewMode::Sequential);

	float params[PARAM_UNIFORM_VECS][4];
	for (DrawEntry * const ep : casters) {
		DrawEntry & e = *ep;
		if (e.FacesFrom >= e.FacesTo || !Bind_Vertices(e)) {
			continue;
		}
		e.Mapped = true;
		Fill_Base_Params(e, MESH_PASS_DEPTH, tactw, tacth, params);
		if (e.Inst.ShadowPartsLeftOut != 0u) {
			// All corners of such a node in one place: nothing of it is drawn.
			float nodes[NODE_UNIFORM_VECS][4];
			std::memcpy(nodes, e.Nodes, sizeof(nodes));
			for (int n = 0; n < std::min(NODE_UNIFORM_VECS / 3, 32); ++n) {
				if ((e.Inst.ShadowPartsLeftOut >> n) & 1u) {
					std::memset(nodes[n * 3], 0, sizeof(float) * 12);
				}
			}
			bgfx::setUniform(_UNodes, nodes, Node_Rows(e));
		} else {
			bgfx::setUniform(_UNodes, e.Nodes, Node_Rows(e));
		}
		bgfx::setUniform(_UParams, params, PARAM_UNIFORM_VECS);
		Set_Shadow_Map(&e, true);
		bgfx::setIndexBuffer(e.Inst.Broken ? e.Mesh->WreckIb : e.Mesh->Ib, e.FacesFrom, e.FacesTo - e.FacesFrom);
		bgfx::setState(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
		bgfx::submit(vid, _ShadowProg);
	}
	_ShadowActive = true;
	Find_Shadow_Boxes(tactw, tacth);
}

void GpuMesh_Set_Tile_View(uint16_t view_tiles, float zoom, int level)
{
	_TileView = view_tiles;
	_TileZoom = zoom;
	_TileLevel = level;
}

static int Best_Tile_Kind(void)
{
	int best = (_TileLevel <= 0 || bgfx::getCaps()->originBottomLeft) ? TILE_PLAIN : ((_TileLevel == 1) ? TILE_COARSE : 0);
	while (best < TILE_PLAIN && ((_TileRefused >> best) & 1u) != 0u) {
		++best;
	}
	return best;
}

void GpuMesh_Stock_Tiles(void)
{
	if (g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed) || _TileSide > 0) {
		return;
	}
	int const kind = Best_Tile_Kind();
	for (int const side : { TILE_SIDES[3], TILE_SIDES[4] }) {
		if (Has_Tile_Room(kind, side)) {
			Ensure_Tiles(kind, side);
		}
	}
	Free_Tiles();
}

void GpuMesh_Stock_Largest_Tiles(int width, int height)
{
	int const side = TILE_KINDS[TILE_LARGEST].Side;
	if (g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed)
		|| _TileSide > 0 || Best_Tile_Kind() > TILE_LARGEST || ((_TileRefused >> TILE_LARGEST) & 1u) != 0u
		|| !ZoomView::Can_Outgrow_Tiles(width, height, TILE_KINDS[0].Side) || !Has_Tile_Room(TILE_LARGEST, side)) {
		return;
	}
	Ensure_Tiles(TILE_LARGEST, side);
	Free_Tiles();
}

void GpuMesh_Submit_Tiles(int tactw, int tacth, int world_ss)
{
	_TileOutlines = false;
	int const best = Best_Tile_Kind();
	std::vector<DrawEntry *> cards;
	std::vector<DrawEntry *> bodies;
	if (_Ready && tactw > 0 && tacth > 0) {
		for (DrawEntry & e : _FrameDraws) {
			e.TileX = -1;
			if (e.Inst.RevealOnly) {
				continue;
			}
			if (e.Inst.Card) {
				if (Find_Tile(e, tactw, tacth)) {
					cards.push_back(&e);
				}
			} else if (best < TILE_PLAIN && Find_Sight(e, tactw, tacth)) {
				bodies.push_back(&e);
			}
		}
	}
	if (cards.empty()) {
		GpuPost_Set_Mesh_Cloaks(nullptr, 0, bgfx::kInvalidHandle, 0.0f);
		if (bodies.empty()) {
			if (_TileSide > 0 && ++_TileIdle > TILE_IDLE) {
				Free_Tiles();
			}
			return;
		}
	}
	_TileIdle = 0;

	auto const higher = [](DrawEntry const * a, DrawEntry const * b) { return a->Tile[3] - a->Tile[1] > b->Tile[3] - b->Tile[1]; };
	std::sort(cards.begin(), cards.end(), higher);
	std::sort(bodies.begin(), bodies.end(), higher);
	int pack_y = 0, pack_x = 0, pack_high = 0, pack_size = 0;
	auto const pack = [&](int side, float scale) {
		GpuMeshPose::CardShelf shelf;
		shelf.Size = int(float(side) / scale);
		_TileScale = scale;
		int left_over = 0;
		for (std::vector<DrawEntry *> const * const list : { &cards, &bodies }) {
			for (DrawEntry * const e : *list) {
				// One unit is left between two, so that no filter takes from the next one's.
				if (!shelf.Place(e->Tile[2] - e->Tile[0] + 1, e->Tile[3] - e->Tile[1] + 1, e->TileX, e->TileY)) {
					e->TileX = -1;
					++left_over;
				}
			}
		}
		pack_y = shelf.Y;
		pack_x = shelf.X;
		pack_high = shelf.High;
		pack_size = shelf.Size;
		return left_over == 0;
	};
	auto const scale_of = [world_ss](int kind) {
		// The pictures of machines alone have the screen's pixels while the camera zooms.
		return (kind < TILE_PLAIN) ? float(TILE_KINDS[kind].Fine * world_ss) : std::max(float(world_ss), std::max(_TileZoom, 1.0f));
	};
	// The smallest side of a kind that takes them all, 0 when there is none.
	auto const side_for = [&](int kind) {
		for (int const side : TILE_SIDES) {
			if (!Has_Tile_Room(kind, side)) {
				break;
			}
			if (pack(side, scale_of(kind))) {
				return side;
			}
		}
		return 0;
	};
	// The best kind that takes them all. One better than the present is taken only when that has held for a while.
	int kind = best;
	int side = 0;
	for (int k = best; k <= std::max(best, TILE_COARSE) && side == 0; ++k) {
		if (((_TileRefused >> k) & 1u) == 0u || k == TILE_PLAIN) {
			kind = k;
			side = side_for(k);
		}
	}
	if (side > 0 && _TileSide > 0 && kind < _TileKind && _TileKind < TILE_PLAIN && ++_TileBetter < TILE_BETTER) {
		int const kept = side_for(_TileKind);
		if (kept > 0) {
			kind = _TileKind;
			side = kept;
		}
	} else {
		_TileBetter = 0;
	}
	if (side == 0) {
		for (int const largest : TILE_SIDES) {
			if (Has_Tile_Room(kind, largest)) {
				side = largest;
			}
		}
	}
	// A body without a place goes without; if a card has none, the cards are packed alone and coarser.
	float const fine = scale_of(kind);
	pack(side, fine);
	if (std::any_of(cards.begin(), cards.end(), [](DrawEntry const * e) { return e->TileX < 0; })) {
		for (DrawEntry * const e : bodies) {
			e->TileX = -1;
		}
		bodies.clear();
		if (!pack(side, std::max(0.5f * fine, 1.0f))) {
			pack(side, 1.0f);
		}
	}
	// On Tier 1 (without placed target heaps), grow one step ahead when three quarters full so overflow does not stall.
	// Compute the grown side before the idle-shrink test so an intentionally enlarged tile never cycles every 900 presents.
	bool const use_heaps = g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed);
	bool const packed_nearly_full = TargetHeap::Tile_Three_Quarters_Full(pack_y, pack_x, pack_high, pack_size);
	if (!use_heaps && packed_nearly_full && kind == 0 && side < TILE_KINDS[0].Side) {
		int max_room = side;
		for (int const bigger : TILE_SIDES) {
			if (bigger > side && Has_Tile_Room(0, bigger)) {
				max_room = bigger;
				break;
			}
		}
		side = TargetHeap::Tier1_Grown_Tile_Side(side, kind, TILE_KINDS[0].Side, packed_nearly_full, TILE_SIDES, std::size(TILE_SIDES), max_room);
	}
	// One made for a closer view goes back when half of it has been enough for a while.
	if (kind != _TileKind || _TileSide <= TILE_SIDES[1] || 2 * side * side > _TileSide * _TileSide) {
		_TileSpare = 0;
	} else if (++_TileSpare > TILE_IDLE) {
		Free_Tiles();
	}
	bool const made = Ensure_Tiles(kind, side);
	if (!made && ((_TileRefused >> kind) & 1u) == 0u) {
		_TileRefused |= 1u << kind;
		DebugString("[GPUMESH] no texture with %d samples a pixel for the pictures of the models\n", TILE_KINDS[kind].Samples);
	}
	for (DrawEntry * const e : cards) {
		if (!made || e->TileX < 0) {
			e->TileX = -1;
			if (!e->Inst.SensorOutline) {
				e->Inst.Card = false;
				e->Inst.Gone = 1.0f - e->Inst.Share;
				e->BaseSize[0] = std::min(e->BaseSize[0], 0);
			}
		}
	}
	if (!made) {
		for (DrawEntry * const e : bodies) {
			e->TileX = -1;
		}
		GpuPost_Set_Mesh_Cloaks(nullptr, 0, bgfx::kInvalidHandle, 0.0f);
		return;
	}
	// With placed target heaps, prepare heap memory off the render thread for the next tile size once the active
	// tile reaches three quarters full, when 3072 is active (preparing normal heap room for 4096), or when a dense
	// city already needs 4096 at 1x on a screen that can outgrow 6144 when zoomed (preparing 2x512 MB large heaps).
	// 4096 2x (416 MB, max texture 128 MB) stays in normal heaps; only 6144 2x and 8192 1x use 512 MB large heaps.
	if (use_heaps) {
		bool const can_outgrow = ZoomView::Can_Outgrow_Tiles(tactw * world_ss, tacth * world_ss, TILE_KINDS[0].Side);
		bool const active_nearly_full = (kind == _TileKind && side == _TileSide) && packed_nearly_full;
		bool const growing_to_4096 = (_TileKind == 0 && _TileSide == TILE_SIDES[2]);
		bool const dense_city = (kind == 0 && side >= TILE_SIDES[3] && _TileSide < TILE_KINDS[0].Side && world_ss == 1 && can_outgrow);
		if (active_nearly_full || growing_to_4096 || dense_city) {
			int next_kind = -1;
			int next_side = 0;
			if (_TileKind == 0 && _TileSide < TILE_KINDS[0].Side) {
				for (int const bigger : TILE_SIDES) {
					if (bigger > _TileSide && Has_Tile_Room(0, bigger)) {
						next_kind = 0;
						next_side = bigger;
						break;
					}
				}
			}
			if (next_kind >= 0 && next_side > 0) {
				if (next_side >= TILE_SIDES[4]) {
					g_bgfxHooks.Raise_Async_Large_Reserve(2ll * int64_t(TargetHeap::LARGE_HEAP_BYTES));
				} else {
					int64_t const cur_bytes = int64_t(_TileSide) * _TileSide * TILE_KINDS[_TileKind].Bytes;
					int64_t const next_bytes = int64_t(next_side) * next_side * TILE_KINDS[next_kind].Bytes;
					if (next_bytes > cur_bytes) {
						int64_t const live_now = MemStats::Card[MemStats::TARGETS].load(std::memory_order_relaxed);
						int64_t const pad = (next_side == TILE_SIDES[3]) ? int64_t(TargetHeap::NORMAL_GROW_HEAP_BYTES) : 0ll;
						g_bgfxHooks.Raise_Async_Reserve(live_now + (next_bytes - cur_bytes) + pad);
					}
				}
			}
		}
	}
	_TileTap = (_TileScale > float(world_ss) + 0.01f) ? 0.25f / float(world_ss) : 0.0f;
	_TileStep = _TileScale / float(world_ss);
	// Where the world has fewer pixels than the screen the zoom pass draws the bodies once more, and finds them by the pixels they fill.
	_TileOutlines = _TileDepths && !(world_ss == 1 && _TileZoom > 1.0f);

	bgfx::ViewId const vid = bgfx::ViewId(_TileView);
	float proj[16];
	bx::mtxOrtho(proj, 0.0f, float(_TileSide), float(_TileSide), 0.0f, 0.0f, 1.0f, 0.0f, bgfx::getCaps()->homogeneousDepth);
	bgfx::setViewFrameBuffer(vid, _TileFb);
	bgfx::setViewRect(vid, 0, 0, uint16_t(_TileSide), uint16_t(_TileSide));
	bgfx::setViewClear(vid, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x00000000, 1.0f, 0);
	bgfx::setViewTransform(vid, nullptr, proj);
	bgfx::setViewMode(vid, bgfx::ViewMode::Sequential);

	auto const submit = [&](DrawEntry const & e, float params[PARAM_UNIFORM_VECS][4]) {
		params[0][2] = params[0][3] = _TileScale;
		params[4][0] = float(e.Tile[0]);
		params[4][1] = float(e.Tile[1]);
		params[4][2] = float(e.TileX) * _TileScale;
		params[4][3] = float(e.TileY) * _TileScale;
		params[15][0] = 0.0f;								// Its parts sort by their own depth alone.
		params[15][1] = 0.48f / (0.57735027f * e.Reach + 1.0f);
		std::fill(params[18], params[18] + 3, 0.0f);
		bgfx::setScissor(uint16_t(params[4][2]), uint16_t(params[4][3]),
			uint16_t(std::ceil(float(e.Tile[2] - e.Tile[0]) * _TileScale)), uint16_t(std::ceil(float(e.Tile[3] - e.Tile[1]) * _TileScale)));
		Submit_Mesh(vid, _TileProg, e, params, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS
			| BGFX_STATE_MSAA | Building_Cull_State(e));
	};

	std::vector<GpuMeshCloak> cloaks;
	for (DrawEntry const * const card : cards) {
		DrawEntry const & e = *card;
		if (e.TileX < 0) {
			continue;
		}
		float params[PARAM_UNIFORM_VECS][4];
		Fill_Base_Params(e, MESH_PASS_TILE, tactw, tacth, params);
		Fill_Card(e, params);
		params[9][3] = AA3D::Combine_Mesh_Mip_Bias((_TileScale > 1.01f) ? ZOOM_MIP_BIAS : 0.0f, _AnisoMode);
		for (int c = 0; c < 3; ++c) {
			params[2][c] *= 1.0f + e.Gain[c];
		}
		submit(e, params);

		if (e.Inst.Shimmer[1] > 0.0f) {
			GpuMeshCloak c = {};
			c.At.OX = e.Tile[0];
			c.At.OY = e.Tile[1];
			c.At.AX = e.TileX;
			c.At.AY = e.TileY;
			c.W = e.Tile[2] - e.Tile[0];
			c.H = e.Tile[3] - e.Tile[1];
			c.At.X0 = std::max(e.Tile[0] - GPU_CLOAK_HALO, 0);
			c.At.Y0 = std::max(e.Tile[1] - GPU_CLOAK_HALO, 0);
			c.At.X1 = std::min(e.Tile[2] + GPU_CLOAK_HALO, tactw);
			c.At.Y1 = std::min(e.Tile[3] + GPU_CLOAK_HALO, tacth);
			std::copy(e.Inst.Shimmer, e.Inst.Shimmer + 4, c.Params);
			cloaks.push_back(c);
		}
	}
	for (DrawEntry const * const body : bodies) {
		if (body->TileX >= 0) {
			float params[PARAM_UNIFORM_VECS][4];
			Fill_Base_Params(*body, MESH_PASS_TILE, tactw, tacth, params);
			// With one pixel for one of the world the samples' mean filters the textures once more.
			params[9][3] = AA3D::Combine_Mesh_Mip_Bias((_TileStep < 1.5f) ? ZOOM_MIP_BIAS : 0.0f, _AnisoMode);
			submit(*body, params);
		}
	}
	if (!cards.empty()) {
		GpuPost_Set_Mesh_Cloaks(cloaks.data(), int(cloaks.size()), bgfx::getTexture(_TileFb).idx, _TileScale / float(_TileSide));
	}
}

void GpuMesh_Submit_World(uint16_t view_objects, int index, int tactw, int tacth)
{
	if (_Ready && index == TibModels::WORLD_ITEM) {
		Submit_Field_World(bgfx::ViewId(view_objects), tactw, tacth);
		return;
	}
	if (!_Ready || index < 0 || size_t(index) >= _FrameDraws.size() || tactw <= 0 || tacth <= 0) {
		return;
	}
	bgfx::ViewId const vid = bgfx::ViewId(view_objects);
	DrawEntry const & e = _FrameDraws[size_t(index)];
	if (e.Inst.SensorOutline || e.Inst.RevealOnly) {
		return;
	}
	float params[PARAM_UNIFORM_VECS][4];

	// Only the material pass reads the battlefield, but its slot belongs to the program: every draw has to have a texture there.
	auto const fill_drawn = [&e]() {
		bgfx::setTexture(6, _SDrawn, e.Mesh->Mask);
	};
	auto const submit = [&](uint64_t state, uint32_t factor = 0u) {
		fill_drawn();
		Submit_Mesh(vid, _WorldProg, e, params, state, factor);
	};

	// 1. The shadow on the ground: one quad per unit, or the faces of the ground it lies on, so that parts lying over each other darken it once. Tested, never written.
	float at[2];
	Shadow_Point(e, at);
	std::array<float, 4> one;
	std::span<std::array<float, 4> const> boxes;
	if ((e.Inst.IsBuilding && _ShadowActive) || Throws_Mapped_Shadow(e)) {
		if (size_t(index) < _ShadowBoxes.size()) {
			boxes = _ShadowBoxes[size_t(index)];
		}
	} else if (e.Inst.CastShadow && !e.Inst.GroundShadowOff && e.ShadowParts > 0) {
		one = { at[0] + e.ShadowBox[0] - 1.0f, at[1] + e.ShadowBox[1] - 1.0f, at[0] + e.ShadowBox[2] + 1.0f, at[1] + e.ShadowBox[3] + 1.0f };
		boxes = { &one, 1 };
	}
	for (std::array<float, 4> const & box : boxes) {
		if (!(e.CornerCount > 0u ? Set_Flat(&_FrameFaces[e.FirstCorner], e.CornerCount) : Set_Quad(box[0], box[1], box[2], box[3]))) {
			break;
		}
		Fill_Base_Params(e, MESH_PASS_SHADOW, tactw, tacth, params);
		params[0][0] = at[0];
		params[0][1] = at[1];
		if (e.CornerCount > 0u) {
			// The faces reach over the whole outline: here they are drawn as far as this box does.
			params[7][0] = std::max(params[7][0], box[0]);
			params[7][1] = std::max(params[7][1], box[1]);
			params[7][2] = std::min(params[7][2], box[2]);
			params[7][3] = std::min(params[7][3], box[3]);
			params[1][0] = float(0x8000 + e.Inst.ShadowZAdjust);
			float right = 0.0f, up = 0.0f;
			Shadow_Fall(right, up);
			params[15][0] = right;
			params[15][1] = GpuMeshPose::SIN_60 - up;
		} else if (Has_Wall_Ground(e)) {
			params[1][0] = 32768.0f - Ground_Level(e);
		} else if (e.Inst.IsBuilding) {
			params[1][0] += e.Inst.ShadowDrop;
			params[11][3] = float(-(e.Inst.ZAdjust + 1)) * HEIGHT_PER_PX;		// The level its key counts from.
		} else {
			params[1][0] = 32768.0f - Ground_Level(e);		// The key of the ground row under it.
			if (e.Inst.GroundShadow && e.Inst.Ground[2] < 0.9999f) {
				std::copy(e.Inst.Ground, e.Inst.Ground + 3, params[15]);
			}
		}
		bool const have_td = (e.CornerCount == 0u) && _TerrainDepthReady && bgfx::isValid(_TerrainDepthTex);
		params[5][2] = bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f;
		params[5][3] = have_td ? 1.0f : 0.0f;
		if (have_td && e.Inst.Upright) {
			params[1][3] = 0.5f;	// Counted from the ground's own depth then, not from the road's rows. The road lies over it even where the ground is as high.
		} else if (have_td && !e.Inst.IsBuilding && e.Inst.OnModel) {
			params[1][3] = 0.5f;	// Under the road, which has the shadow from the map.
			params[5][3] = 2.0f;	// Bare ground alone.
		}
		params[15][3] = 0.86602540f * (e.ShadowTop + std::max(e.Inst.ShadowLift, 0.0f)) + 8.0f;
		bgfx::setUniform(_UNodes, e.Shadow, uint16_t(std::clamp(e.ShadowParts * 3, 3, NODE_UNIFORM_VECS)));
		bgfx::setUniform(_UParams, params, PARAM_UNIFORM_VECS);
		Set_Shadow_Map(&e, _ShadowActive);
		Bind_Textures(*e.Mesh);
		if (have_td) {
			bgfx::setTexture(6, _SDrawn, _TerrainDepthTex, BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		} else {
			fill_drawn();
		}
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA));
		bgfx::submit(vid, _WorldProg);
	}

	if (e.Inst.Card) {
		/*
		 * A picture, laid into the world as the voxel's would be: tested by its rows, and a faint one leaves no depth behind. Neither does
		 * one that digs: its rows are nearer than the machine itself, and would cut the dirt that is thrown up over it along one of them.
		 * A whole one marks its pixels as lit already, for the lamps are in its colours.
		 */
		if (e.TileX >= 0 && Set_Quad(float(e.Tile[0]), float(e.Tile[1]), float(e.Tile[2]), float(e.Tile[3]))) {
			Fill_Base_Params(e, MESH_PASS_CARD, tactw, tacth, params);
			Fill_Card(e, params);
			bgfx::setUniform(_UParams, params, PARAM_UNIFORM_VECS);
			Set_Shadow_Map(&e, _ShadowActive);
			Bind_Textures(*e.Mesh);
			bgfx::setTexture(6, _SDrawn, bgfx::getTexture(_TileFb));
			bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LESS | ((e.Inst.Share < 1.0f)
				? BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA) : (BGFX_STATE_WRITE_A | (e.Inst.CardDug ? 0 : BGFX_STATE_WRITE_Z))));
			bgfx::submit(vid, _WorldProg);
		}
		return;
	}

	if (e.Mesh->IsTree && e.Inst.Gone <= 0.0f) {
		// The colour draw cuts the leaves out and writes the same depth as the one below, which would cover nothing up for it.
		Fill_Base_Params(e, MESH_PASS_COLOUR, tactw, tacth, params);
		params[8][2] = 1.0f;
		submit(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
		return;
	}

	/*
	 * 2. The outline from the body's picture, over what lies behind it: the pixels it covers in part, blended. The colour draw leaves them
	 * out, so the prepass marks those whose middle the body covers. Where another model goes on the body fills them.
	 */
	bool outlined = false;
	if (Has_Soft_Outline(e) && Set_Quad(float(e.Tile[0]), float(e.Tile[1]), float(e.Tile[2]), float(e.Tile[3]))) {
		Fill_Base_Params(e, MESH_PASS_OUTLINE, tactw, tacth, params);
		Fill_Smoothed(e, params);
		params[19][0] = (e.Inst.Adjoins || e.Inst.Bridge) ? -0.02f : 0.5f;
		params[8][2] = e.Inst.IsBuilding ? 1.0f : 0.0f;
		bgfx::setUniform(_UParams, params, PARAM_UNIFORM_VECS);
		Set_Shadow_Map(&e, _ShadowActive);
		Bind_Textures(*e.Mesh);
		bgfx::setTexture(6, _SDrawn, bgfx::getTexture(_TileFb, 1));
		bgfx::setTexture(7, _SNight, bgfx::getTexture(_TileFb), BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
		bgfx::submit(vid, _WorldProg);
		outlined = true;
	}

	// 3. Depth-only prepass (exact VoxDepth DepthPass: writes each pixel's true 3D lift depth key).
	uint64_t const cull = Building_Cull_State(e);
	Fill_Base_Params(e, MESH_PASS_DEPTH, tactw, tacth, params);
	submit(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | cull | (outlined ? BGFX_STATE_WRITE_A : 0));

	/*
	 * 4. Colour, tested LEQUAL and without a depth write, twice. The first draw takes the nearer of the stepped and the
	 * pixel's own key, as GPU voxels do; every surface of the unit's far half passes it, whichever is in front. The
	 * second tests the own key alone, which only the front surface passes, and puts that on top.
	 */
	uint64_t const colour = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_LEQUAL | cull;
	if (e.Body >= 0 && (e.Mesh->Creature.Head.Flags & CreatureClip::FLAG_WATER)) {
		// First what a swimming animal has under water, only its front surface and blended with the water, whose pixels stay marked as they are.
		params[14][1] = 0.0f;
		params[12][3] = std::clamp(e.Inst.Gone, 0.0f, 1.0f) - 5.0f;		// fs_gpumesh.sc.
		submit(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
		Fill_Base_Params(e, MESH_PASS_COLOUR, tactw, tacth, params);
		params[14][1] = 0.0f;
		params[12][3] = std::clamp(e.Inst.Gone, 0.0f, 1.0f) - 5.0f;
		params[8][2] = 1.0f;
		submit(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA));
	}
	Fill_Base_Params(e, MESH_PASS_COLOUR, tactw, tacth, params);
	Fill_Smoothed(e, params);
	if (outlined && !e.Inst.Adjoins && !e.Inst.Bridge) {
		float const rim = RIM_REACH * _TileStep / _TileScale;
		for (int i = 0; i < 4; ++i) {
			params[19][i] = e.Inst.Ends[i] + ((i < 2) ? rim : -rim);
		}
	}
	if (e.Inst.Gone > 0.0f) {
		// A dissolving wreck: only the front surface, and the ground through it.
		uint32_t const whole = uint32_t(std::lround(255.0f * (1.0f - std::clamp(e.Inst.Gone, 0.0f, 1.0f))));
		params[8][2] = 1.0f;
		submit(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LEQUAL
			| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_FACTOR, BGFX_STATE_BLEND_INV_FACTOR), whole * 0x01010101u);
		return;
	}
	if (e.Inst.IsBuilding) {
		params[8][2] = 1.0f;
		submit(colour);
		return;
	}
	submit(colour);
	if (Is_Smoothed(e)) {
		return;		// Its picture holds the front surface alone, whichever of them was drawn there.
	}
	params[8][2] = 1.0f;
	submit(colour);
}

void GpuMesh_Submit_Openings(uint16_t view_objects, int tactw, int tacth)
{
	if (!_Ready || tactw <= 0 || tacth <= 0) {
		return;
	}
	float params[PARAM_UNIFORM_VECS][4];
	for (DrawEntry const & e : _FrameDraws) {
		if (!e.Inst.Opening || !e.Inst.IsBuilding || e.Inst.Card || e.Inst.Broken || e.Inst.Gone > 0.0f) {
			continue;
		}
		Fill_Base_Params(e, MESH_PASS_DEPTH, tactw, tacth, params);
		params[18][1] = 1.0f;
		bgfx::setTexture(6, _SDrawn, e.Mesh->Mask);
		Submit_Mesh(bgfx::ViewId(view_objects), _WorldProg, e, params, BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_ALWAYS);
	}
}

void GpuMesh_Submit_Air(uint16_t view_air, int tactw, int tacth)
{
	if (!_Ready || tactw <= 0 || tacth <= 0) {
		return;
	}
	float params[PARAM_UNIFORM_VECS][4];
	for (DrawEntry const & e : _FrameDraws) {
		if (e.Inst.SensorOutline || e.Inst.RevealOnly || !e.Inst.Flies || e.Inst.Gone > 0.0f || e.Inst.Card) {
			continue;		// What the battlefield shows through covers nothing, as a cloaked voxel's image does not.
		}
		Fill_Base_Params(e, MESH_PASS_DEPTH, tactw, tacth, params);
		bgfx::setTexture(6, _SDrawn, e.Mesh->Mask);
		Submit_Mesh(bgfx::ViewId(view_air), _WorldProg, e, params, BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
	}
}

namespace {

// Does this frame's water, a wet road or ice show this bridge?
bool Shows_In_Water(DrawEntry const & e, int tactw, int tacth)
{
	float const x0 = e.Inst.DrawX - e.Reach;
	float const y0 = e.Inst.DrawY - e.Reach;
	float const x1 = e.Inst.DrawX + e.Reach;
	float const y1 = e.Inst.DrawY + e.Reach;
	return e.Inst.Bridge && e.Inst.Gone < 0.99f && x1 > 0.0f && y1 > 0.0f && x0 < float(tactw) && y0 < float(tacth)
		&& GpuTerrain_Mirrors_Near(int(x0), int(y0), int(x1), int(y1));
}

}	// namespace


bool GpuMesh_Has_Mirror(int tactw, int tacth)
{
	return _Ready && std::any_of(_FrameDraws.begin(), _FrameDraws.end(), [=](DrawEntry const & e) { return Shows_In_Water(e, tactw, tacth); });
}


void GpuMesh_Submit_Mirror(uint16_t view_mirror, int tactw, int tacth)
{
	float const pass_mirror = 11.0f;		// u_meshParams[1].z.
	int const level_rows = 12;				// LEVEL_PIXEL_H_1.
	if (!_Ready || tactw <= 0 || tacth <= 0) {
		return;
	}
	float params[PARAM_UNIFORM_VECS][4];
	for (DrawEntry const & e : _FrameDraws) {
		if (!Shows_In_Water(e, tactw, tacth)) {
			continue;
		}
		Fill_Base_Params(e, pass_mirror, tactw, tacth, params);
		params[2][3] = float(std::clamp(-e.Inst.ZAdjust / level_rows, 0, 15));
		params[8][2] = 1.0f;
		params[12][1] = 0.0f;
		params[12][3] = 1.0f;			// A low road is as near as its ground here, for it stands over the water like any other.
		params[16][3] = (e.Inst.Gone > 0.0f) ? 1.0f - e.Inst.Gone : 0.0f;
		bgfx::setTexture(6, _SDrawn, e.Mesh->Mask);
		// A low road has no underside, and nobody sees that: its own side hides it. A mirrored triangle runs the other way round.
		Submit_Mesh(bgfx::ViewId(view_mirror), _WorldProg, e, params, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS
			| ((e.Inst.UprightRise > 0.0f) ? BGFX_STATE_CULL_CCW : 0));
	}
}


bool GpuMesh_Has_Reveal(void)
{
	return GpuMesh_Has_Draws() && bgfx::isValid(_SDrawn)
		&& std::any_of(_FrameDraws.begin(), _FrameDraws.end(), [](DrawEntry const & e) { return e.Reveal[3] > 0.0f; });
}


void GpuMesh_Submit_Reveal(uint16_t view, uint16_t depth, int tactw, int tacth, bool interface_alpha)
{
	bgfx::TextureHandle const world_depth = { depth };
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	// Resolve the nearest vehicle surface before blending so a hull cannot reveal its own rear faces. All of them: one behind another is in plain sight.
	for (bool colour : { false, true }) {
		for (DrawEntry const & e : _FrameDraws) {
			bool const covers = !e.Inst.IsBuilding && !e.Mesh->IsTree && (!e.Inst.Card || e.Inst.CardDug)
				&& !e.Inst.SensorOutline && !e.Inst.RevealOnly && e.Inst.Gone <= 0.0f;
			if (e.Reveal[3] <= 0.0f && (colour || !covers)) continue;
			float params[PARAM_UNIFORM_VECS][4];
			Fill_Base_Params(e, MESH_PASS_DEPTH, tactw, tacth, params);
			if (e.Inst.RevealZShift != 0.0f) {
				params[1][0] += e.Inst.RevealZShift;
				params[1][1] += e.Inst.RevealZShift;
			}
			params[5][2] = bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f;
			params[5][3] = colour ? 1.0f : 0.0f;
			std::copy(e.Reveal, e.Reveal + 4, params[19]);
			params[20][0] = GpuHiddenLook::DEPTH_MARGIN;
			params[20][1] = GpuHiddenLook::DEPTH_RAMP;
			params[20][2] = GpuHiddenLook::FILL;
			params[20][3] = GpuHiddenLook::OUTLINE;
			params[21][0] = e.Inst.RevealAlways ? 1.0f : 0.0f;
			params[21][1] = e.RevealBuried ? 1.0f : 0.0f;
			bgfx::setTexture(6, _SDrawn, world_depth, point);
			uint64_t const state = colour
				? BGFX_STATE_WRITE_RGB | (interface_alpha ? BGFX_STATE_WRITE_A : 0) | BGFX_STATE_DEPTH_TEST_EQUAL
					| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA)
				: BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS;
			Submit_Mesh(bgfx::ViewId(view), _WorldProg, e, params, state);
		}
	}
}


bool GpuMesh_Has_Select(void)
{
	return _Ready && std::any_of(_FrameDraws.begin(), _FrameDraws.end(), [](DrawEntry const & e) { return e.Inst.SelectPlace > 0; });
}

bool GpuMesh_Select_Box(int index, int32_t box[4])
{
	DrawEntry const & e = _FrameDraws[size_t(index)];
	if (e.Inst.SelectPlace <= 0) {
		return false;
	}
	box[0] = int32_t(std::floor(e.Inst.DrawX - e.Reach));
	box[1] = int32_t(std::floor(e.Inst.DrawY - e.Reach));
	box[2] = int32_t(std::ceil(e.Inst.DrawX + e.Reach));
	box[3] = int32_t(std::ceil(e.Inst.DrawY + e.Reach));
	return true;
}

void GpuMesh_Submit_Select(uint16_t view_select, int tactw, int tacth)
{
	if (!_Ready || tactw <= 0 || tacth <= 0) {
		return;
	}
	float params[PARAM_UNIFORM_VECS][4];
	for (DrawEntry const & e : _FrameDraws) {
		if (e.Inst.SelectPlace <= 0) {
			continue;
		}
		Fill_Base_Params(e, MESH_PASS_DEPTH, tactw, tacth, params);
		std::copy(e.Inst.SelectLine, e.Inst.SelectLine + 3, params[19]);
		params[19][3] = -100.0f - float(e.Inst.SelectPlace);
		bgfx::setTexture(6, _SDrawn, e.Mesh->Mask);
		Submit_Mesh(bgfx::ViewId(view_select), _WorldProg, e, params, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL);
	}
}

bool GpuMesh_Has_Sensor_Outlines(void)
{
	return _Ready && bgfx::isValid(_ZoomProg) && bgfx::isValid(_TileFb) && _TileSide > 0
		&& std::any_of(_FrameDraws.begin(), _FrameDraws.end(), [](DrawEntry const & e) {
			return e.Inst.SensorOutline && e.TileX >= 0 && e.Inst.SensorColor[3] > 0.0f;
		});
}


void GpuMesh_Submit_Sensor_Outlines(uint16_t view, int tactw, int tacth,
	float src_x, float src_y, float zoom_x, float zoom_y,
	int world_x, int world_y, int dst_x, int dst_y, int dst_w, int dst_h,
	bool write_alpha, float brightness, bool set_scissor)
{
	if (!GpuMesh_Has_Sensor_Outlines() || tactw <= 0 || tacth <= 0 || dst_w <= 0 || dst_h <= 0
		|| !(zoom_x > 0.01f) || !(zoom_y > 0.01f)) {
		return;
	}
	bgfx::ViewId const vid = bgfx::ViewId(view);
	bgfx::TextureHandle const tile_tex = bgfx::getTexture(_TileFb);
	if (!bgfx::isValid(tile_tex)) {
		return;
	}
	float const left = src_x - float(world_x);
	float const top = src_y - float(world_y);
	float const inv_side = 1.0f / float(std::max(_TileSide, 1));
	float const dim = std::clamp(brightness, 0.0f, 1.0f);
	uint16_t geom_idx = bgfx::kInvalidHandle;
	bool const has_geom = GpuTerrain_Get_World_Geom(&geom_idx);
	bgfx::TextureHandle const geom_hnd = { geom_idx };
	uint16_t depth_idx = bgfx::kInvalidHandle;
	bool const has_depth = GpuTerrain_Get_World_Depth(&depth_idx);
	bgfx::TextureHandle const depth_hnd = { depth_idx };
	uint32_t const bilinear_clamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint32_t const point_clamp = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint64_t const state = BGFX_STATE_WRITE_RGB | (write_alpha ? BGFX_STATE_WRITE_A : 0)
		| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);

	for (DrawEntry const & e : _FrameDraws) {
		if (!e.Inst.SensorOutline || e.TileX < 0 || e.Inst.SensorColor[3] <= 0.0f || e.Mesh == nullptr) {
			continue;
		}
		float const x0 = std::max(float(dst_x) + (float(e.Tile[0]) - left) * zoom_x, float(dst_x));
		float const y0 = std::max(float(dst_y) + (float(e.Tile[1]) - top) * zoom_y, float(dst_y));
		float const x1 = std::min(float(dst_x) + (float(e.Tile[2]) - left) * zoom_x, float(dst_x + dst_w));
		float const y1 = std::min(float(dst_y) + (float(e.Tile[3]) - top) * zoom_y, float(dst_y + dst_h));
		if (x1 <= x0 || y1 <= y0) {
			continue;
		}
		if (!Set_Quad(std::floor(x0), std::floor(y0), std::ceil(x1), std::ceil(y1))) {
			break;
		}
		float params[PARAM_UNIFORM_VECS][4];
		Fill_Base_Params(e, MESH_PASS_SENSOR_OUTLINE, tactw, tacth, params);
		Fill_Card(e, params);
		params[0][2] = zoom_x;
		params[0][3] = zoom_y;
		params[4][0] = left;
		params[4][1] = top;
		params[4][2] = float(dst_x);
		params[4][3] = float(dst_y);
		params[19][0] = e.Inst.SensorColor[0];
		params[19][1] = e.Inst.SensorColor[1];
		params[19][2] = e.Inst.SensorColor[2];
		params[19][3] = e.Inst.SensorColor[3];
		params[10][0] = has_geom ? 1.0f : 0.0f;
		params[10][1] = has_depth ? 1.0f : 0.0f;
		params[21][0] = e.Inst.SensorPulse;
		params[21][1] = dim;
		params[21][2] = _TileScale;
		params[21][3] = inv_side;
		// Strict tile UV clamp inside _TileFb so outer halo taps never touch an adjacent vehicle's tile.
		params[22][0] = (float(e.TileX) * _TileScale + 0.5f) * inv_side;
		params[22][1] = (float(e.TileY) * _TileScale + 0.5f) * inv_side;
		params[22][2] = (float(e.TileX + e.Tile[2] - e.Tile[0]) * _TileScale - 0.5f) * inv_side;
		params[22][3] = (float(e.TileY + e.Tile[3] - e.Tile[1]) * _TileScale - 0.5f) * inv_side;

		if (set_scissor) {
			bgfx::setScissor(uint16_t(std::max(0, dst_x)), uint16_t(std::max(0, dst_y)),
				uint16_t(std::max(0, dst_w)), uint16_t(std::max(0, dst_h)));
		}
		bgfx::setUniform(_UParams, params, PARAM_UNIFORM_VECS);
		Set_Shadow_Map(nullptr, _ShadowActive);
		Bind_Textures(*e.Mesh);
		bgfx::setTexture(0, _SAlbedo, tile_tex, bilinear_clamp);
		bgfx::setTexture(2, _SWorldDepth, has_depth ? depth_hnd : _BlackTex, point_clamp);
		bgfx::setTexture(3, _SScene, _BlackTex, point_clamp);
		bgfx::setTexture(4, _SGeom, has_geom ? geom_hnd : _BlackTex, point_clamp);
		bgfx::setTexture(6, _SDrawn, _BlackTex, point_clamp);
		bgfx::setState(state);
		bgfx::submit(vid, _ZoomProg);
	}
}

void GpuMesh_Submit_Material(uint16_t view_material, int tactw, int tacth)
{
	if (!GpuMesh_Has_Draws() || tactw <= 0 || tacth <= 0) {
		return;
	}
	uint64_t const state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_LEQUAL;
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint16_t drawn_idx = bgfx::kInvalidHandle;
	bool const later = GpuTerrain_Get_World_Texture(&drawn_idx, nullptr, nullptr);
	bgfx::TextureHandle const drawn_hnd = { drawn_idx };
	float params[PARAM_UNIFORM_VECS][4];
	for (DrawEntry const & e : _FrameDraws) {
		if (e.Inst.SensorOutline || e.Inst.RevealOnly || e.Inst.Gone > 0.0f || e.Inst.Card) {
			continue;		// The ground shows through it: its pixels are still the ground's. And a picture is lit already.
		}
		Fill_Base_Params(e, MESH_PASS_MATERIAL, tactw, tacth, params);
		Fill_Smoothed(e, params);
		params[10][0] = later ? 1.0f : 0.0f;
		params[19][3] = e.Inst.Bridge ? 1.0f : 0.0f;
		if (e.Inst.IsBuilding || e.Mesh->IsTree) {
			params[8][2] = 1.0f;
			bgfx::setTexture(6, _SDrawn, later ? drawn_hnd : e.Mesh->Mask, point);
			Submit_Mesh(bgfx::ViewId(view_material), _WorldProg, e, params, state | Building_Cull_State(e));
			continue;
		}
		bgfx::setTexture(6, _SDrawn, later ? drawn_hnd : e.Mesh->Mask, point);
		Submit_Mesh(bgfx::ViewId(view_material), _WorldProg, e, params, state);
		params[8][2] = 1.0f;
		bgfx::setTexture(6, _SDrawn, later ? drawn_hnd : e.Mesh->Mask, point);
		Submit_Mesh(bgfx::ViewId(view_material), _WorldProg, e, params, state);
	}
	if (TibModels::Has_Draws()) {
		Fill_Base_Params(Field_Entry(tactw, tacth), MESH_PASS_MATERIAL, tactw, tacth, params);
		params[10][0] = later ? 1.0f : 0.0f;
		bgfx::setTexture(6, _SDrawn, later ? drawn_hnd : _BlackTex, point);
		Submit_Field(bgfx::ViewId(view_material), TibModels::PASS_MATERIAL, params, state);
	}
	_MaterialDrawn = true;
}

void GpuMesh_Submit_Zoom(uint16_t view_zoom, uint16_t /*zoom_color_tex*/, uint16_t scene_tex,
	uint16_t world_depth_tex, int scene_w, int scene_h, int tact_w, int tact_h,
	float src_x, float src_y, float zoom_x, float zoom_y,
	int world_x, int world_y, int dst_x, int dst_y, int dst_w, int dst_h, bool moving)
{
	if (!GpuMesh_Has_Draws() || scene_w <= 0 || scene_h <= 0 || tact_w <= 0 || tact_h <= 0
		|| !(zoom_x > 1.0f) || !(zoom_y > 1.0f)) {
		return;
	}

	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::ViewId const vid = bgfx::ViewId(view_zoom);
	bgfx::TextureHandle const scene_hnd = { scene_tex };
	bgfx::TextureHandle const depth_hnd = { world_depth_tex };
	if (!bgfx::isValid(scene_hnd) || !bgfx::isValid(depth_hnd)) {
		return;
	}

	float const left = src_x - float(world_x);
	float const top = src_y - float(world_y);
	float const right = left + float(dst_w) / zoom_x;
	float const bottom = top + float(dst_h) / zoom_y;

	auto key_of = [](DrawEntry const & e) { return float(0x8000 + e.Inst.ZAdjust) - e.Inst.DrawY - (e.Inst.IsBuilding ? 0.0f : NEAR_BIAS); };

	std::vector<DrawEntry const *> shown;
	std::vector<DrawEntry const *> cards;
	float box[4] = { right, bottom, left, top };	// Around the meshes in view, tactical px.
	float keys[2] = { FLT_MAX, -FLT_MAX };			// Around their depth keys.
	for (DrawEntry const & e : _FrameDraws) {
		if (e.Inst.SensorOutline || e.Inst.RevealOnly) {
			continue;
		}
		float const reach = e.Reach;
		if (e.Inst.DrawX + reach < left || e.Inst.DrawX - reach > right
			|| e.Inst.DrawY + reach < top || e.Inst.DrawY - reach > bottom) {
			continue;
		}
		if (e.Inst.Card) {
			if (e.TileX >= 0) {
				cards.push_back(&e);
			}
			continue;
		}
		shown.push_back(&e);
		box[0] = std::min(box[0], e.Inst.DrawX - reach);
		box[1] = std::min(box[1], e.Inst.DrawY - reach);
		box[2] = std::max(box[2], e.Inst.DrawX + reach);
		box[3] = std::max(box[3], e.Inst.DrawY + reach);
		// A pixel toward the viewer is 0.577 of a key; the rest is room for a flame at a muzzle.
		float const room = 0.57735027f * reach + 16.0f + ((e.Inst.Stack.Weight > 0.0f) ? reach + std::fabs(e.Inst.Stack.Step) : 0.0f);
		keys[0] = std::min(keys[0], key_of(e) - room);
		keys[1] = std::max(keys[1], key_of(e) + room);
	}
	bool const field = TibModels::Has_Draws();
	if (field) {
		int32_t around[4];
		float low, high;
		TibModels::Draw_Box(around);
		TibModels::Key_Range(low, high);
		box[0] = std::min(box[0], std::max(float(around[0]), left));
		box[1] = std::min(box[1], std::max(float(around[1]), top));
		box[2] = std::max(box[2], std::min(float(around[2]), right));
		box[3] = std::max(box[3], std::min(float(around[3]), bottom));
		keys[0] = std::min(keys[0], low);
		keys[1] = std::max(keys[1], high);
	}
	bool const any = field || !shown.empty();
	if (!any && cards.empty()) {
		return;
	}
	if (!any) {
		keys[0] = key_of(*cards.front()) - 1000.0f;		// For the flames alone.
		keys[1] = keys[0] + 2000.0f;
	}
	float const key_middle = 0.5f * (keys[0] + keys[1]);
	float const key_scale = 0.96f / (keys[1] - keys[0]);
	uint16_t geom_idx = bgfx::kInvalidHandle;
	bool const heal = _MaterialDrawn && GpuTerrain_Get_World_Geom(&geom_idx);
	bgfx::TextureHandle const geom_hnd = { geom_idx };
	uint16_t drawn_idx = bgfx::kInvalidHandle;
	bool const later = GpuTerrain_Get_World_Texture(&drawn_idx, nullptr, nullptr);
	bgfx::TextureHandle const drawn_hnd = { drawn_idx };

	float const eff_zoom = std::max(zoom_x, zoom_y);
	float const mip_t = std::clamp((eff_zoom - 1.0f) / 1.0f, 0.0f, 1.0f);
	float const zoom_mip_bias = moving ? 0.0f : ZOOM_MIP_BIAS * (mip_t * mip_t * (3.0f - 2.0f * mip_t));

	auto fill = [&](DrawEntry const & e, float mode, float params[PARAM_UNIFORM_VECS][4]) {
		Fill_Base_Params(e, mode, tact_w, tact_h, params);
		params[0][2] = zoom_x;
		params[0][3] = zoom_y;
		params[4][0] = left;
		params[4][1] = top;
		params[4][2] = float(dst_x);
		params[4][3] = float(dst_y);
		params[5][2] = float(world_x) / float(scene_w);
		params[5][3] = float(world_y) / float(scene_h);
		params[6][0] = 1.0f / float(scene_w);
		params[6][1] = 1.0f / float(scene_h);
		params[7][0] = std::max(params[7][0], left);
		params[7][1] = std::max(params[7][1], top);
		params[7][2] = std::min(params[7][2], right);
		params[7][3] = std::min(params[7][3], bottom);
		params[9][3] = AA3D::Combine_Mesh_Mip_Bias(zoom_mip_bias, _AnisoMode);
		params[10][0] = later ? 1.0f : 0.0f;
		params[15][0] = key_of(e) - key_middle;
		params[15][1] = key_scale;
	};
	auto bind = [&]() {
		bgfx::setScissor(uint16_t(std::max(0, dst_x)), uint16_t(std::max(0, dst_y)),
			uint16_t(std::max(0, dst_w)), uint16_t(std::max(0, dst_h)));
		bgfx::setTexture(2, _SWorldDepth, depth_hnd, point);
		bgfx::setTexture(3, _SScene, scene_hnd, point);
		bgfx::setTexture(4, _SGeom, heal ? geom_hnd : scene_hnd, point);
		bgfx::setTexture(6, _SDrawn, later ? drawn_hnd : scene_hnd, point);
		bgfx::setTexture(9, _STile, (_TileSide > 0) ? bgfx::getTexture(_TileFb) : _BlackTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	};
	auto quad = [&](float mode, uint64_t state) {
		DrawEntry const & e = shown.empty() ? Field_Entry(tact_w, tact_h) : *shown.front();
		float params[PARAM_UNIFORM_VECS][4];
		fill(e, mode, params);
		float const x0 = std::max(float(dst_x) + (box[0] - left) * zoom_x, float(dst_x));
		float const y0 = std::max(float(dst_y) + (box[1] - top) * zoom_y, float(dst_y));
		float const x1 = std::min(float(dst_x) + (box[2] - left) * zoom_x, float(dst_x + dst_w));
		float const y1 = std::min(float(dst_y) + (box[3] - top) * zoom_y, float(dst_y + dst_h));
		if (!Set_Quad(std::floor(x0), std::floor(y0), std::ceil(x1), std::ceil(y1))) {
			return false;
		}
		bind();
		bgfx::setUniform(_UParams, params, PARAM_UNIFORM_VECS);
		Set_Shadow_Map(&e, _ShadowActive);
		Bind_Textures(*e.Mesh);
		bgfx::setState(state);
		bgfx::submit(vid, _ZoomProg);
		return true;
	};
	// The bodies' pictures serve as long as the screen has no more pixels than they have.
	float const pictured = std::clamp(3.0f - 2.0f * eff_zoom / _TileScale, 0.0f, 1.0f);
	auto fill_sample = [&](DrawEntry const & e, float mode, int sample, int samples, float scale, float offset, float params[PARAM_UNIFORM_VECS][4]) {
		fill(e, mode, params);
		if (mode == MESH_PASS_ZOOM && pictured > 0.0f && Is_Smoothed(e)) {
			Fill_Smoothed(e, params);
			params[20][3] = pictured;
		}
		float const * const at = (samples == 1) ? ZOOM_OFFSET_ALONE : ((samples == ZOOM_SAMPLES) ? ZOOM_OFFSETS[sample] : ZOOM_OFFSETS_CROWD[sample]);
		params[6][2] = at[0];
		params[6][3] = at[1];
		params[8][0] = scale;
		params[8][1] = offset;
		params[8][2] = float(sample);
		params[8][3] = float(samples);
	};
	auto draw = [&](DrawEntry const & e, float mode, int sample, int samples, float scale, float offset, uint64_t state) {
		float params[PARAM_UNIFORM_VECS][4];
		fill_sample(e, mode, sample, samples, scale, offset, params);
		bind();
		Submit_Mesh(vid, _ZoomProg, e, params, state);
	};
	auto draw_field = [&](float mode, int sample, int samples, float scale, float offset, uint64_t state) {
		if (field) {
			float params[PARAM_UNIFORM_VECS][4];
			fill_sample(Field_Entry(tact_w, tact_h), mode, sample, samples, scale, offset, params);
			bind();
			Submit_Field(vid, TibModels::PASS_ZOOM, params, state);
		}
	};

	/*
	 * Smooth edges without a target of their own: the mean of a few samples at sub-pixel offsets, gathered in this view.
	 * The meshes' cover is added in the target's alpha, the background loses that share, then each sample adds its part
	 * of the colour. Each step has its own slab of the depth range, nearer than the one before it, so nothing needs a
	 * depth clear in between. The alpha gets back what the magnified scene had there.
	 * Two samples from the start, for the world shows soft outlines at rest too, and four where the picture is much larger.
	 * One while the zoom moves: every sample draws all the models three times.
	 */
	int const samples = moving ? 1 : (eff_zoom < 2.25f || field || int(shown.size()) > ZOOM_CROWD) ? ZOOM_SAMPLES_CROWD : ZOOM_SAMPLES;
	if (bgfx::getAvailTransientVertexBuffer(24, _Layout) < 24) {
		return;		// The 1x picture stays.
	}
	if (heal && any) {
		quad(MESH_PASS_HEAL, BGFX_STATE_WRITE_RGB);
	}
	if (any) {
		quad(MESH_PASS_BLACK, BGFX_STATE_WRITE_A);
	}
	uint64_t const add = BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE);
	for (int j = 0; j < samples; ++j) {
		for (DrawEntry const * e : shown) {
			// One depth for the whole sample: a pixel counts once however many parts lie over each other.
			draw(*e, MESH_PASS_COVER, j, samples, 0.0f, 0.98f - 0.02f * float(j),
				BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | add | Building_Cull_State(*e));
		}
		draw_field(MESH_PASS_COVER, j, samples, 0.0f, 0.98f - 0.02f * float(j), BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | add);
	}
	if (any) {
		quad(MESH_PASS_BLACK, BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_INV_DST_ALPHA));
	}
	float const slab = 0.88f / float(samples);
	for (int j = 0; j < samples; ++j) {
		float const offset = 0.88f - slab * float(j + 1);
		for (DrawEntry const * e : shown) {
			draw(*e, MESH_PASS_ZOOM, j, samples, slab, offset,
				BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | Building_Cull_State(*e));
		}
		draw_field(MESH_PASS_ZOOM, j, samples, slab, offset, BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
		for (DrawEntry const * e : shown) {
			// A hair nearer than the depth just laid, which it moves up: the front surface adds once, also where two faces coincide.
			draw(*e, MESH_PASS_ZOOM, j, samples, slab, offset - 2.0f / 16777215.0f,
				BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | add | Building_Cull_State(*e));
		}
		draw_field(MESH_PASS_ZOOM, j, samples, slab, offset - 2.0f / 16777215.0f, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | add);
	}
	if (any) {
		quad(MESH_PASS_ALPHA_BACK, BGFX_STATE_WRITE_A);
	}

	/*
	 * The pictures of the cloaked and digging machines are in the magnified scene already, with everything the game drew over them, the
	 * bending of the cloak and the weather. What a pixel of the screen shows more of them than the scene's coarse one is added, and
	 * where it shows less is taken off: twice the same quad, once for either.
	 */
	for (DrawEntry const * const card : cards) {
		DrawEntry const & e = *card;
		float const x0 = std::max(float(dst_x) + (float(e.Tile[0]) - left) * zoom_x, float(dst_x));
		float const y0 = std::max(float(dst_y) + (float(e.Tile[1]) - top) * zoom_y, float(dst_y));
		float const x1 = std::min(float(dst_x) + (float(e.Tile[2]) - left) * zoom_x, float(dst_x + dst_w));
		float const y1 = std::min(float(dst_y) + (float(e.Tile[3]) - top) * zoom_y, float(dst_y + dst_h));
		if (!later || x1 <= x0 || y1 <= y0) {
			continue;
		}
		for (float const side : { 1.0f, -1.0f }) {
			if (!Set_Quad(std::floor(x0), std::floor(y0), std::ceil(x1), std::ceil(y1))) {
				break;
			}
			float params[PARAM_UNIFORM_VECS][4];
			fill(e, MESH_PASS_CARD, params);
			Fill_Card(e, params);
			params[21][3] = side;
			bind();
			bgfx::setUniform(_UParams, params, PARAM_UNIFORM_VECS);
			Set_Shadow_Map(&e, _ShadowActive);
			Bind_Textures(*e.Mesh);
			bgfx::setTexture(0, _SAlbedo, bgfx::getTexture(_TileFb));
			bgfx::setState(BGFX_STATE_WRITE_RGB | add | ((side > 0.0f) ? 0 : BGFX_STATE_BLEND_EQUATION(BGFX_STATE_BLEND_EQUATION_REVSUB)));
			bgfx::submit(vid, _ZoomProg);
		}
	}

	GpuMuzzleZoom flames = {};
	flames.SceneTex = scene_tex;
	flames.DepthTex = world_depth_tex;
	flames.GeomTex = heal ? geom_idx : uint16_t(bgfx::kInvalidHandle);
	flames.SceneW = scene_w;
	flames.SceneH = scene_h;
	flames.TactW = tact_w;
	flames.TactH = tact_h;
	flames.Left = left;
	flames.Top = top;
	flames.ZoomX = zoom_x;
	flames.ZoomY = zoom_y;
	flames.WorldX = world_x;
	flames.WorldY = world_y;
	flames.DstX = dst_x;
	flames.DstY = dst_y;
	flames.DstW = dst_w;
	flames.DstH = dst_h;
	flames.KeyMiddle = key_middle;
	flames.KeyScale = key_scale;
	flames.DepthScale = slab;		// The last sample's, the nearest.
	GpuMuzzle_Submit_Zoom(view_zoom, flames);
}

void GpuMesh_Log_Pictures(char const * when)
{
	int64_t const wrecks = MemStats::Card[MemStats::WRECKS].load(std::memory_order_relaxed);
	DebugString("[GPUMESH] pictures %s: %d for %d uses, %.1f MB, %.1f MB saved; %.1f MB with the models (%.1f MB wrecks, %.1f MB unseen)\n",
		when, int(_Pictures.Count()), int(_Pictures.Users()),
		double(_Pictures.Bytes()) / (1024.0 * 1024.0), double(_Pictures.Saved()) / (1024.0 * 1024.0),
		double(_TotalVramBytes) / (1024.0 * 1024.0), double(wrecks) / (1024.0 * 1024.0),
		double(_SpeculativeVramBytes) / (1024.0 * 1024.0));
}


void GpuMesh_Set_Aniso_Mode(int mode)
{
	_AnisoMode = AA3D::Clamp_Aniso(mode);
}

void GpuMesh_Shutdown(void)
{
	GpuMuzzle_Shutdown();
	TibModels::Shutdown();
	SignSheet::Shutdown();
	Free_Terrain_Depth();
	Free_Tiles();
	GpuPost_Set_Mesh_Cloaks(nullptr, 0, bgfx::kInvalidHandle, 0.0f);
	_FrameDraws.clear();
	_WaitingCasts.clear();
	_FrameBodies.clear();
	_BodyVerts.clear();
	if (_BodyVbBytes != 0u) {
		MemStats::Card[MemStats::MODELS].fetch_sub(int64_t(_BodyVbBytes), std::memory_order_relaxed);
		_BodyVbBytes = 0u;
	}
	if (bgfx::isValid(_BodyVb)) bgfx::destroy(_BodyVb);
	_BodyVb = BGFX_INVALID_HANDLE;
	_BodyRoom = 0u;
	_EvictionPending = false;
	_MatchPreloadMark = 0u;
	_MatchTheaterChanged = false;
	_Pressure = GpuMeshCache::PressureState();
	for (auto & worker : _Workers) {
		if (worker.Result.valid()) worker.Result.wait();
		worker = LoadWorker();
	}
	for (auto & prepared : _ReadyQueue) {
		Free_Mesh(prepared->Mesh);
	}
	_ReadyQueue.clear();
	_LoadQueue.clear();
	for (auto & kv : _Meshes) {
		Free_Mesh(kv.second);
	}
	_Meshes.clear();
	TsmFile::Clear_Tsm_Prefix_Cache();
	_SpeculativeVramBytes = 0u;
	GpuMesh_Log_Pictures("left at the end");
	_NextEnqueueSeq = 1u;
	if (_StaticTexBytes != 0u) {
		MemStats::Card[MemStats::MODELS].fetch_sub(int64_t(_StaticTexBytes), std::memory_order_relaxed);
		_StaticTexBytes = 0u;
	}

	if (bgfx::isValid(_WorldProg)) bgfx::destroy(_WorldProg);
	if (bgfx::isValid(_TileProg)) bgfx::destroy(_TileProg);
	if (bgfx::isValid(_ZoomProg)) bgfx::destroy(_ZoomProg);
	if (bgfx::isValid(_ShadowProg)) bgfx::destroy(_ShadowProg);
	if (bgfx::isValid(_ShadowFb)) bgfx::destroy(_ShadowFb);
	if (bgfx::isValid(_ShadowDepthTex)) bgfx::destroy(_ShadowDepthTex);
	if (bgfx::isValid(_DummyDepthTex)) bgfx::destroy(_DummyDepthTex);
	if (bgfx::isValid(_UNodes)) bgfx::destroy(_UNodes);
	if (bgfx::isValid(_UParams)) bgfx::destroy(_UParams);
	if (bgfx::isValid(_UShadow)) bgfx::destroy(_UShadow);
	if (bgfx::isValid(_URamp)) bgfx::destroy(_URamp);
	if (bgfx::isValid(_ULamps)) bgfx::destroy(_ULamps);
	if (bgfx::isValid(_ULights)) bgfx::destroy(_ULights);
	if (bgfx::isValid(_SGeom)) bgfx::destroy(_SGeom);
	if (bgfx::isValid(_SDrawn)) bgfx::destroy(_SDrawn);
	if (bgfx::isValid(_STile)) bgfx::destroy(_STile);
	if (bgfx::isValid(_USign)) bgfx::destroy(_USign);
	_USign = BGFX_INVALID_HANDLE;
	for (bgfx::UniformHandle & sampler : _SSign) {
		if (bgfx::isValid(sampler)) bgfx::destroy(sampler);
		sampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_SAlbedo)) bgfx::destroy(_SAlbedo);
	if (bgfx::isValid(_SMask)) bgfx::destroy(_SMask);
	if (bgfx::isValid(_SDetail)) bgfx::destroy(_SDetail);
	if (bgfx::isValid(_SNight)) bgfx::destroy(_SNight);
	if (bgfx::isValid(_SShadow)) bgfx::destroy(_SShadow);
	if (bgfx::isValid(_SWorldDepth)) bgfx::destroy(_SWorldDepth);
	if (bgfx::isValid(_SScene)) bgfx::destroy(_SScene);
	if (bgfx::isValid(_BlackTex)) bgfx::destroy(_BlackTex);
	_WorldProg = BGFX_INVALID_HANDLE;
	_ZoomProg = BGFX_INVALID_HANDLE;
	_TileProg = BGFX_INVALID_HANDLE;
	_TileRefused = 0u;
	_TileOutlines = false;
	_ShadowProg = BGFX_INVALID_HANDLE;
	_ShadowFb = BGFX_INVALID_HANDLE;
	_ShadowDepthTex = BGFX_INVALID_HANDLE;
	_DummyDepthTex = BGFX_INVALID_HANDLE;
	_ShadowActive = false;
	_UNodes = BGFX_INVALID_HANDLE;
	_UParams = BGFX_INVALID_HANDLE;
	_UShadow = BGFX_INVALID_HANDLE;
	_URamp = BGFX_INVALID_HANDLE;
	_ULamps = BGFX_INVALID_HANDLE;
	_ULights = BGFX_INVALID_HANDLE;
	_SGeom = BGFX_INVALID_HANDLE;
	_SDrawn = BGFX_INVALID_HANDLE;
	_STile = BGFX_INVALID_HANDLE;
	_SAlbedo = BGFX_INVALID_HANDLE;
	_SMask = BGFX_INVALID_HANDLE;
	_SDetail = BGFX_INVALID_HANDLE;
	_SNight = BGFX_INVALID_HANDLE;
	_SShadow = BGFX_INVALID_HANDLE;
	_SWorldDepth = BGFX_INVALID_HANDLE;
	_SScene = BGFX_INVALID_HANDLE;
	_BlackTex = BGFX_INVALID_HANDLE;
	_Ready = false;
	_InitFailed = false;
}
