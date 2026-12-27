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

#include "bgfxbackend.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "gpulight.h"
#include "gpumuzzle.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "meshcache.h"
#include "meshformat.h"
#include "meshshadow.h"
#include "projshadowmath.h"
#include "waterline.h"

#include <bgfx/bgfx.h>
#include <bx/math.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <exception>
#include <future>
#include <memory>
#include <string>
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

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE && __has_include(<dxil/vs_gpumesh.sc.bin.h>) && __has_include(<dxil/fs_gpumesh.sc.bin.h>) && __has_include(<dxil/fs_gpumesh_zoom.sc.bin.h>)
#include <dxbc/vs_gpumesh.sc.bin.h>
#include <dxil/vs_gpumesh.sc.bin.h>
#include <spirv/vs_gpumesh.sc.bin.h>
#include <dxbc/fs_gpumesh.sc.bin.h>
#include <dxil/fs_gpumesh.sc.bin.h>
#include <spirv/fs_gpumesh.sc.bin.h>
#include <dxbc/fs_gpumesh_zoom.sc.bin.h>
#include <dxil/fs_gpumesh_zoom.sc.bin.h>
#include <spirv/fs_gpumesh_zoom.sc.bin.h>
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

namespace {

int const MAX_INSTANCES = 2048;
int const NODE_UNIFORM_VECS = 72;	// 16 nodes x 3 vec4 rows; the shadow's parts, which share the array, are up to 24.
int const SHADOW_PARTS_MAX = NODE_UNIFORM_VECS / 3;
int const PARAM_UNIFORM_VECS = 28;
int const RAMP_UNIFORM_VECS = 16;
size_t const VRAM_BUDGET_BYTES = 512u * 1024u * 1024u;
unsigned const EVICT_IDLE_FRAMES = 600u;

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

/*
 * The shadow of a point: screen pixels per unit of its height, right and up. Measured on the Titan's own 1999 shadow
 * frames (MMCH.SHP 152 .. 271: the hull's shadow reaches 36 .. 43 px right of the draw point and 3 px above it).
 */
float const SHADOW_RIGHT = 1.0f;
float const SHADOW_UP = 0.10f;
float const SHADOW_TOP_SHARE = 30.0f / 17.6f;	// The Titan's: of the turret joint's height; what is higher (whip antennas) casts no longer shadow.
float const SHADOW_TOP_AREA = 0.99f;	// The other rigs': as high as this share of the model's surface reaches.
float const FLAME_LENGTH = 14.0f;		// The Wolverine's muzzle flames, 1x px (GpuMuzzleFlash).
float const FLAME_RADIUS = 2.2f;

float const SHADOW_EDGE = 1.2f;		// Width of the shadow's edge, px.

float const REACH_SPARE = 6.0f;		// Added to a mesh's own reach: what the pose moves besides turning the joints, px.

float const NEAR_BIAS = 2.0f;		// GPU_VOXEL_DEPTH_NEAR (gpu_voxels.md section 10).
float const ZOOM_MIP_BIAS = -0.5f;	// The samples' mean filters the picture once more.
int const ZOOM_SAMPLES = 4;
int const ZOOM_SAMPLES_CROWD = 2;	// With more than ZOOM_CROWD meshes in view.
int const ZOOM_CROWD = 48;
float const ZOOM_OFFSETS[ZOOM_SAMPLES][2] = { { -0.125f, -0.375f }, { 0.375f, -0.125f }, { -0.375f, 0.125f }, { 0.125f, 0.375f } };
float const ZOOM_OFFSETS_CROWD[ZOOM_SAMPLES_CROWD][2] = { { -0.25f, -0.25f }, { 0.25f, 0.25f } };

// The ground plane's shift for a unit of height is the walkers' shadow (SHADOW_RIGHT, SHADOW_UP) in the mesh's world axes.
float const SHADOW_X = GpuMeshPose::INV_SQRT2 * (SHADOW_RIGHT - 2.0f * SHADOW_UP);
float const SHADOW_Y = GpuMeshPose::INV_SQRT2 * (SHADOW_RIGHT + 2.0f * SHADOW_UP);

/*
 * The cloaked and digging machines' pictures (GpuMesh_Submit_Tiles): the sides of the texture that holds them, the smallest first,
 * and after how many presents without one it is given back.
 */
int const TILE_SIDES[2] = { 1024, 2048 };
int const TILE_IDLE = 900;
int const TILE_MARGIN = 3;			// Pixels round what the measured points reach.

int const SUPPORT_POINTS = 26;		// Per part: its farthest vertices in as many directions, for the shadow's outline.

struct GpuVertex
{
	float Pos[3];
	float Normal[3];
	float UvNode[3];	// u, v, float(node_idx).
	float Way[4];		// To this belt link's next place; 1 on the left belt, 0 on the right one.
};

// A piece of the model whose shadow has one outline: a node, or a share of a big one such as a hull with a gun on it.
struct ShadowPart
{
	int Node = 0;
	float Support[SUPPORT_POINTS][3] = {};
};

struct LoadedMesh
{
	bool Valid = false;
	bool Settled = false;			// Its loading has ended, one way or the other.
	GpuMeshPose::RigKind Rig = GpuMeshPose::RIG_NONE;
	float SoleToe = 0.0f;			// TitanPoseInput::SoleToe and SoleHeel.
	float SoleHeel = 0.0f;
	uint32_t NodeCount = 0;
	uint32_t IndexCount = 0;
	int Parents[GpuMeshFormat::MAX_NODES];
	float Pivots[GpuMeshFormat::MAX_NODES][3];
	std::string Names[GpuMeshFormat::MAX_NODES];
	GpuMeshPose::VehicleParts Parts;	// Only a RIG_VEHICLE model's.
	GpuMeshPose::DeployRow const * Deploy = nullptr;	// Only of a machine that deploys, and where the nodes it asks for are.
	int DeployNode[GpuMeshPose::RIG_NODES_MAX] = {};
	std::vector<ShadowPart> Shadow;
	float ShadowTop = 0.0f;			// Mesh units.
	float Reach = 0.0f;				// No pose brings a vertex farther than this from the draw point, tactical px.
	bool HasDetail = false;
	bool HasNight = false;
	size_t VramBytes = 0u;
	unsigned LastUsedPicture = 0u;
	float BoundsLo[3] = {};
	float BoundsHi[3] = {};
	float TexSize[2] = {};
	bgfx::VertexBufferHandle Vb = BGFX_INVALID_HANDLE;
	bgfx::IndexBufferHandle Ib = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle Albedo = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle Mask = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle Detail = BGFX_INVALID_HANDLE;	// Only with HasDetail.
	bgfx::TextureHandle Night = BGFX_INVALID_HANDLE;	// Only with HasNight.
};

struct DrawEntry
{
	LoadedMesh const * Mesh = nullptr;
	GpuMeshInstance Inst;
	float Nodes[NODE_UNIFORM_VECS][4];
	float Shadow[NODE_UNIFORM_VECS][4];		// fs_gpumesh.sc Shadow_Distance.
	int ShadowParts = 0;
	float ShadowBox[4] = {};				// Left, top, right, bottom from the point it is laid at.
	float Belts[2] = {};					// u_meshParams[12], [13] and [14].
	float Horde[4] = {};
	float Water[4] = {};
	float Reach = 0.0f;						// The mesh's, and more where a wreck's parts lie scattered.
	float ShadowTop = 0.0f;					// The mesh's, and more under a deployed gun that is raised.
	int Order = 0;							// Sprite records made before it.
	/*
	 * A picture (GpuMeshInstance::Card): the part of the world it shows, tactical pixels with the ends left out, its place in the
	 * texture in the same units, and its lowest row. One that finds no room there becomes a body again, drawn faint as a wreck that goes.
	 */
	int Tile[4] = {};
	int TileX = -1;
	int TileY = -1;
	float Bottom = 0.0f;
	float Gain[3] = {};						// The lamps on it, as a sprite takes them (GpuSprite_Set_Object_Light).
	float Wx[4] = {};						// u_meshParams[24]: wet (after heat dry), rain, snow (after heat melt/no_snow), dust.
	float WxMeta[4] = {};					// u_meshParams[25]: ambient, clock (frames), ion_arc_level, ion_seed.
	float WxTint[4] = {};					// u_meshParams[26]: tint rgb, ion_edge_level.
	float IonSheen[4] = {};					// u_meshParams[27]: ion sheen rgb, ion_seconds.
};

struct LoadRequest
{
	std::string Key;
	std::string RelPath;
	std::string NightPath;
	bool IsBuilding = false;
	GpuMeshCache::PendingMeta Meta;
};

// A model's file read and made ready on the loader's thread, which touches nothing else.
struct PreparedMesh
{
	std::string Key;
	std::string Path;				// Empty: there is no such file.
	std::string Fault;
	LoadedMesh Mesh;
	std::vector<GpuVertex> Verts;
	std::vector<uint32_t> Indices;
	std::vector<uint8_t> Maps[3];	// Albedo, mask and detail with all their smaller levels.
	std::vector<uint8_t> NightMap;	// Optional night emission mip chain (embedded TSM2 or PNG fallback).
	GpuMeshFormat::TexFormat TexFmt = GpuMeshFormat::TEXFMT_RGBA8;
	GpuMeshFormat::TexFormat NightTexFmt = GpuMeshFormat::TEXFMT_RGBA8;
	bool PreMipped = false;
	size_t VramBytes = 0u;
	int TexW = 0;
	int TexH = 0;
	int NightW = 0;
	int NightH = 0;
	double Ms = 0.0;
};

bgfx::ProgramHandle _WorldProg = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ZoomProg = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ShadowProg = BGFX_INVALID_HANDLE;
bgfx::VertexLayout _Layout;
bgfx::UniformHandle _UNodes = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _UParams = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _UShadow = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _URamp = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SAlbedo = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SMask = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SDetail = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SNight = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SShadow = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SWorldDepth = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SScene = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SGeom = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _SDrawn = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _BlackTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _DummyDepthTex = BGFX_INVALID_HANDLE;
bgfx::TextureHandle _ShadowDepthTex = BGFX_INVALID_HANDLE;
bgfx::FrameBufferHandle _ShadowFb = BGFX_INVALID_HANDLE;
uint16_t _ShadowView = 0;
bool _ShadowActive = false;
GpuMeshShadow::Basis _ShadowBasis;
float _ZeroShadowUniforms[4][4] = {};
bool _MaterialDrawn = false;		// This frame's G-buffer holds the meshes' marks.
uint16_t _TileView = 0;
float _TileZoom = 1.0f;
bgfx::FrameBufferHandle _TileFb = BGFX_INVALID_HANDLE;
int _TileSide = 0;
int _TileIdle = 0;
float _TileScale = 1.0f;			// Texels a tactical pixel has in it in this present.
float _TileTap = 0.0f;				// The object view reads each of its pixels as the mean of four places this far from its middle.
bool _InitFailed = false;
bool _Ready = false;

std::unordered_map<std::string, LoadedMesh> _Meshes;
std::vector<DrawEntry> _FrameDraws;

// One file at a time: those waiting, the one being read, and the one whose pieces go to the graphics card, one a frame.
std::deque<LoadRequest> _LoadQueue;
std::future<std::unique_ptr<PreparedMesh>> _Loading;
std::unique_ptr<PreparedMesh> _Prepared;
int _UploadStep = 0;
size_t _TotalVramBytes = 0u;
uint64_t _NextEnqueueSeq = 1u;
unsigned _Picture = 0u;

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

std::string Upper_Name(char const * name)
{
	std::string s;
	if (name == nullptr) {
		return s;
	}
	for (char const * p = name; *p != '\0' && s.size() < 63u; ++p) {
		unsigned char const c = static_cast<unsigned char>(*p);
		if (std::isalnum(c) || c == '_') {
			s.push_back(static_cast<char>(std::toupper(c)));
		} else {
			break;
		}
	}
	return s;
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
	if (!GpuSprite_Skip_Cpu) {
		return false;
	}
	_WorldProg = Link_Program(
		Load_Shader(vs_gpumesh_dxbc, vs_gpumesh_dxil, vs_gpumesh_spv),
		Load_Shader(fs_gpumesh_dxbc, fs_gpumesh_dxil, fs_gpumesh_spv));
	_ZoomProg = Link_Program(
		Load_Shader(vs_gpumesh_dxbc, vs_gpumesh_dxil, vs_gpumesh_spv),
		Load_Shader(fs_gpumesh_zoom_dxbc, fs_gpumesh_zoom_dxil, fs_gpumesh_zoom_spv));
	if (!bgfx::isValid(_WorldProg) || !bgfx::isValid(_ZoomProg)) {
		if (bgfx::isValid(_WorldProg)) bgfx::destroy(_WorldProg);
		if (bgfx::isValid(_ZoomProg)) bgfx::destroy(_ZoomProg);
		_WorldProg = BGFX_INVALID_HANDLE;
		_ZoomProg = BGFX_INVALID_HANDLE;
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
	_SAlbedo = bgfx::createUniform("s_meshAlbedo", bgfx::UniformType::Sampler);
	_SMask = bgfx::createUniform("s_meshMask", bgfx::UniformType::Sampler);
	_SDetail = bgfx::createUniform("s_meshDetail", bgfx::UniformType::Sampler);
	_SNight = bgfx::createUniform("s_meshNight", bgfx::UniformType::Sampler);
	_SShadow = bgfx::createUniform("s_meshShadow", bgfx::UniformType::Sampler);
	_SWorldDepth = bgfx::createUniform("s_meshWorldDepth", bgfx::UniformType::Sampler);
	_SScene = bgfx::createUniform("s_meshScene", bgfx::UniformType::Sampler);
	_SGeom = bgfx::createUniform("s_meshGeom", bgfx::UniformType::Sampler);
	_SDrawn = bgfx::createUniform("s_meshDrawn", bgfx::UniformType::Sampler);
	static uint8_t const kBlack[4] = { 0, 0, 0, 255 };
	static uint8_t const kWhite[4] = { 255, 255, 255, 255 };
	_BlackTex = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(kBlack, sizeof(kBlack)));
	_DummyDepthTex = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(kWhite, sizeof(kWhite)));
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

// The farthest of these vertices in 26 directions: enough to outline the shadow of the part.
void Find_Support(ShadowPart & part, std::vector<GpuMeshFormat::Vertex> const & verts, std::vector<uint32_t> const & which)
{
	float best[SUPPORT_POINTS];
	std::fill(best, best + SUPPORT_POINTS, -1.0e30f);
	for (uint32_t const i : which) {
		GpuMeshFormat::Vertex const & v = verts[i];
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
void Find_Shadow_Parts(LoadedMesh & mesh, std::vector<GpuMeshFormat::Vertex> const & verts, std::vector<uint32_t> const & indices)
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
		if (mesh.Rig == GpuMeshPose::RIG_BUILDING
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

	mesh.Shadow.clear();
	for (Piece const & piece : pieces) {
		ShadowPart part;
		part.Node = piece.Node;
		Find_Support(part, verts, piece.Corners);
		mesh.Shadow.push_back(part);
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
		for (uint32_t n = 0; n < mesh.NodeCount; ++n) {
			base[n] = mesh.Pivots[n][2] + ((mesh.Parents[n] >= 0) ? base[mesh.Parents[n]] : 0.0f);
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
	float chain[GpuMeshFormat::MAX_NODES] = {};		// Joint to joint, as if the limbs were stretched out.
	for (uint32_t n = 0; n < mesh.NodeCount; ++n) {
		chain[n] = length(mesh.Pivots[n]) + ((mesh.Parents[n] >= 0) ? chain[mesh.Parents[n]] : 0.0f);
	}
	mesh.Reach = 0.0f;
	for (GpuMeshFormat::Vertex const & v : verts) {
		mesh.Reach = std::max(mesh.Reach, chain[v.NodeIdx] + length(v.Pos));
	}
	mesh.Reach += REACH_SPARE;
}

// A flame before each muzzle, along the gun as it is held in this picture.
void Add_Flames(DrawEntry const & e, GpuMeshPose::Mat34 const * world, int node_count)
{
	if (e.Inst.FlameAge < 0.0f || e.Inst.FlameAge >= 1.0f) {
		return;
	}
	for (int n = 0; n < node_count; ++n) {
		if (!GpuMeshPose::Is_Flash_Node(e.Mesh->Rig, n)) {
			continue;
		}
		GpuMeshPose::Mat34 const & gun = world[e.Mesh->Parents[n]];
		float const muzzle[3] = { world[n].M[3], world[n].M[7], world[n].M[11] };
		float const dir[3] = { gun.M[0], gun.M[4], gun.M[8] };
		GpuMuzzleFlash f;
		f.Length = FLAME_LENGTH;
		f.Radius = FLAME_RADIUS;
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

// The outline of each part's shadow on the ground, in screen pixels from the draw point (fs_gpumesh.sc Shadow_Distance).
void Cast_Shadow(DrawEntry & e, GpuMeshPose::Mat34 const * world)
{
	std::memset(e.Shadow, 0, sizeof(e.Shadow));
	e.ShadowParts = 0;
	e.ShadowBox[0] = e.ShadowBox[1] = 1.0e9f;
	e.ShadowBox[2] = e.ShadowBox[3] = -1.0e9f;
	float const * const ground = e.Inst.Ground;
	float const against = std::max(ground[2] - ground[0] * SHADOW_X - ground[1] * SHADOW_Y, 0.2f);
	for (ShadowPart const & part : e.Mesh->Shadow) {
		if (e.ShadowParts >= SHADOW_PARTS_MAX) {
			break;
		}
		if ((e.Inst.PartsLeftOut >> part.Node) & 1u) {
			continue;
		}
		float px[SUPPORT_POINTS];
		float py[SUPPORT_POINTS];
		float mx = 0.0f;
		float my = 0.0f;
		for (int k = 0; k < SUPPORT_POINTS; ++k) {
			float const * const s = part.Support[k];
			float x = 0.0f, y = 0.0f, z = 0.0f;
			world[part.Node].Transform_Point(s[0], s[1], s[2], x, y, z);
			if (e.Inst.GroundShadow) {
				// Down the light to the ground plane, which may be a slope; what stands higher than the shadow's top casts from there.
				float const up = std::max(ground[2], 0.2f);
				z += e.Inst.ShadowLift;
				float over = (ground[0] * x + ground[1] * y + ground[2] * z) / up;
				if (over < 0.0f) {
					z -= over;		// What is under the ground, a wreck's part or a machine's at the edge of a slope, casts nothing beyond its own outline.
					over = 0.0f;
				}
				z -= std::max(over - e.ShadowTop, 0.0f);
				over = std::min(over, e.ShadowTop);
				float const down = over * up / against;
				x += SHADOW_X * down;
				y += SHADOW_Y * down;
				z -= down;
				px[k] = GpuMeshPose::INV_SQRT2 * (x + y);
				py[k] = 0.5f * GpuMeshPose::INV_SQRT2 * (x - y) - 0.8660254f * z;
			} else {
				z = std::clamp(z, 0.0f, e.ShadowTop);
				px[k] = GpuMeshPose::INV_SQRT2 * (x + y) + SHADOW_RIGHT * z;
				py[k] = 0.5f * GpuMeshPose::INV_SQRT2 * (x - y) - SHADOW_UP * z;
			}
			mx += px[k] / float(SUPPORT_POINTS);
			my += py[k] / float(SUPPORT_POINTS);
			e.ShadowBox[0] = std::min(e.ShadowBox[0], px[k]);
			e.ShadowBox[1] = std::min(e.ShadowBox[1], py[k]);
			e.ShadowBox[2] = std::max(e.ShadowBox[2], px[k]);
			e.ShadowBox[3] = std::max(e.ShadowBox[3], py[k]);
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
		float lo[4] = { 1.0e9f, 1.0e9f, 1.0e9f, 1.0e9f };
		float hi[4] = { -1.0e9f, -1.0e9f, -1.0e9f, -1.0e9f };
		for (int k = 0; k < SUPPORT_POINTS; ++k) {
			float const u = c * px[k] + s * py[k];
			float const v = -s * px[k] + c * py[k];
			float const along[4] = { u, (u + v) * GpuMeshPose::INV_SQRT2, v, (v - u) * GpuMeshPose::INV_SQRT2 };
			for (int a = 0; a < 4; ++a) {
				lo[a] = std::min(lo[a], along[a]);
				hi[a] = std::max(hi[a], along[a]);
			}
		}
		float (* const out)[4] = &e.Shadow[e.ShadowParts * 3];
		out[0][0] = c;
		out[0][1] = s;
		for (int a = 0; a < 4; ++a) {
			out[1][a] = 0.5f * (lo[a] + hi[a]);
			out[2][a] = 0.5f * (hi[a] - lo[a]);
		}
		e.ShadowParts++;
	}
}

// On the loader's thread: the file read, checked, measured and its maps made smaller, everything but the graphics card's part.
void Prepare_Mesh(LoadRequest const & req, PreparedMesh & out, std::string const & data_dir)
{
	std::vector<uint8_t> bytes;
	if (req.IsBuilding) {
		char const * const roots[2] = { "HD\\Buildings\\", "Data\\HD\\Buildings\\" };
		for (char const * root : roots) {
			std::string const rel = std::string(root) + req.RelPath;
			if (Read_File_Bytes(rel.c_str(), bytes)) {
				out.Path = rel;
				break;
			}
			if (!data_dir.empty()) {
				std::string const full = data_dir + "\\" + rel;
				if (Read_File_Bytes(full.c_str(), bytes)) {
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
			if (Read_File_Bytes(rel.c_str(), bytes)) {
				out.Path = rel;
				break;
			}
			if (!data_dir.empty()) {
				std::string const full = data_dir + "\\" + rel;
				if (Read_File_Bytes(full.c_str(), bytes)) {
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
	if (req.IsBuilding) {
		if (mesh.NodeCount == 0u || mesh.NodeCount > uint32_t(GpuMeshPose::RIG_NODES_MAX)) {
			out.Fault = "has an unsupported building node count";
			return;
		}
		mesh.Rig = GpuMeshPose::RIG_BUILDING;
	} else {
		mesh.Rig = GpuMeshPose::Find_Rig(int(mesh.NodeCount), mesh.Parents, name_of);
		if (mesh.Rig == GpuMeshPose::RIG_NONE) {
			out.Fault = "has the nodes of no known vehicle";
			return;
		}
	}

	std::vector<GpuMeshFormat::Vertex> verts(lay.Hdr.VertexCount);
	std::memcpy(verts.data(), bytes.data() + lay.VertsOffset, verts.size() * sizeof(GpuMeshFormat::Vertex));
	out.Indices.resize(lay.Hdr.IndexCount);
	std::memcpy(out.Indices.data(), bytes.data() + lay.IndicesOffset, out.Indices.size() * sizeof(uint32_t));
	std::vector<float> ways;
	if (lay.TrackOffset != 0u) {
		ways.resize(verts.size() * 3u);
		std::memcpy(ways.data(), bytes.data() + lay.TrackOffset, ways.size() * sizeof(float));
	}

	float side[GpuMeshFormat::MAX_NODES] = {};		// Each node's place left of the middle.
	float rest_acc[GpuMeshFormat::MAX_NODES][3] = {};
	for (uint32_t n = 0; n < mesh.NodeCount; ++n) {
		side[n] = mesh.Pivots[n][1] + ((mesh.Parents[n] >= 0) ? side[mesh.Parents[n]] : 0.0f);
		for (int c = 0; c < 3; ++c) {
			rest_acc[n][c] = mesh.Pivots[n][c] + ((mesh.Parents[n] >= 0) ? rest_acc[mesh.Parents[n]][c] : 0.0f);
		}
	}
	float blo[3] = { 1.0e9f, 1.0e9f, 1.0e9f };
	float bhi[3] = { -1.0e9f, -1.0e9f, -1.0e9f };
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
		if (!ways.empty()) {
			std::copy(&ways[i * 3u], &ways[i * 3u] + 3, dst.Way);
			dst.Way[3] = (side[src.NodeIdx] + src.Pos[1] > 0.0f) ? 1.0f : 0.0f;
		}
		for (int c = 0; c < 3; ++c) {
			float const wp = rest_acc[src.NodeIdx][c] + src.Pos[c];
			blo[c] = std::min(blo[c], wp);
			bhi[c] = std::max(bhi[c], wp);
		}
	}
	if (blo[0] <= bhi[0]) {
		std::copy(blo, blo + 3, mesh.BoundsLo);
		std::copy(bhi, bhi + 3, mesh.BoundsHi);
	}

	Find_Shadow_Parts(mesh, verts, out.Indices);
	Find_Size(mesh, verts, out.Indices);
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
	if (!req.IsBuilding) {
		GpuMeshPose::DeployRow const * const deploy = GpuMeshPose::Find_Deploy(out.Key.c_str());
		if (deploy != nullptr && GpuMeshPose::Find_Deploy_Nodes(*deploy, mesh.Rig, int(mesh.NodeCount), name_of, mesh.DeployNode)) {
			mesh.Deploy = deploy;
		}
	}

	// Whole mip chains: TSM2 ships pre-mipped (possibly BC-compressed) chains directly; TSM1 builds RGBA8 mips here.
	out.TexW = lay.Hdr.TexW;
	out.TexH = lay.Hdr.TexH;
	out.TexFmt = lay.TexFmt;
	out.PreMipped = lay.PreMipped;
	mesh.TexSize[0] = float(out.TexW);
	mesh.TexSize[1] = float(out.TexH);
	mesh.HasDetail = lay.DetailOffset != 0u;
	std::vector<uint8_t> used;
	size_t const maps[3] = { lay.AlbedoOffset, lay.MaskOffset, lay.DetailOffset };
	if (lay.PreMipped) {
		for (int k = 0; k < (mesh.HasDetail ? 3 : 2); ++k) {
			out.Maps[k].assign(bytes.data() + maps[k], bytes.data() + maps[k] + lay.MapBytes);
		}
	} else {
		used = GpuMeshFormat::Used_Texels(verts.data(), out.Indices.data(), out.Indices.size(), out.TexW, out.TexH);
		for (int k = 0; k < (mesh.HasDetail ? 3 : 2); ++k) {
			out.Maps[k].resize(size_t(GpuMeshFormat::Mip_Chain_Bytes(out.TexW, out.TexH)));
			GpuMeshFormat::Build_Mip_Chain(bytes.data() + maps[k], used, out.TexW, out.TexH, k == 0, out.Maps[k].data());
		}
		if (mesh.HasDetail) {
			GpuMeshFormat::Filter_Mip_Roughness(out.Maps[1].data(), bytes.data() + lay.DetailOffset, used, out.TexW, out.TexH);
		}
	}

	if (lay.NightOffset != 0u) {
		out.NightMap.assign(bytes.data() + lay.NightOffset, bytes.data() + lay.NightOffset + lay.MapBytes);
		out.NightW = out.TexW;
		out.NightH = out.TexH;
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
					if (!lay.PreMipped && nw == out.TexW && nh == out.TexH) {
						GpuMeshFormat::Build_Mip_Chain(rgba, used, nw, nh, true, out.NightMap.data());
					} else {
						std::vector<uint8_t> const empty_used;
						GpuMeshFormat::Build_Mip_Chain(rgba, empty_used, nw, nh, true, out.NightMap.data());
					}
					out.NightW = nw;
					out.NightH = nh;
					out.NightTexFmt = GpuMeshFormat::TEXFMT_RGBA8;
					mesh.HasNight = true;
				}
				stbi_image_free(rgba);
			}
		}
	}
	out.VramBytes = out.Verts.size() * sizeof(GpuVertex) + out.Indices.size() * sizeof(uint32_t)
		+ out.Maps[0].size() + out.Maps[1].size() + out.Maps[2].size() + out.NightMap.size();
}

// A vector given to the graphics card without another copy; the renderer frees it when it has taken it.
template<class T>
bgfx::Memory const * Hand_Over(std::vector<T> & data)
{
	std::vector<T> * const kept = new std::vector<T>(std::move(data));
	return bgfx::makeRef(kept->data(), uint32_t(kept->size() * sizeof(T)), [](void *, void * user) { delete static_cast<std::vector<T> *>(user); }, kept);
}

void Free_Mesh(LoadedMesh & m)
{
	if (bgfx::isValid(m.Vb)) bgfx::destroy(m.Vb);
	if (bgfx::isValid(m.Ib)) bgfx::destroy(m.Ib);
	if (bgfx::isValid(m.Albedo)) bgfx::destroy(m.Albedo);
	if (bgfx::isValid(m.Mask)) bgfx::destroy(m.Mask);
	if (bgfx::isValid(m.Detail)) bgfx::destroy(m.Detail);
	if (bgfx::isValid(m.Night)) bgfx::destroy(m.Night);
	m = LoadedMesh();
}

// One piece of the prepared model for the graphics card; the last one makes it ready to be drawn.
void Upload_Step(void)
{
	PreparedMesh & p = *_Prepared;
	LoadedMesh & mesh = p.Mesh;
	uint64_t const tflags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC;
	bgfx::TextureFormat::Enum const tex_fmt = Tex_Format_To_Bgfx(p.TexFmt);
	auto const texture = [&](int k) {
		return bgfx::createTexture2D(uint16_t(p.TexW), uint16_t(p.TexH), true, 1, tex_fmt, tflags, Hand_Over(p.Maps[k]));
	};
	bool const fast_bc = (p.TexFmt != GpuMeshFormat::TEXFMT_RGBA8);
	if (fast_bc) {
		// Compressed TSM2 uploads finish in 2 frames instead of 5.
		if (_UploadStep++ == 0) {
			mesh.Vb = bgfx::createVertexBuffer(Hand_Over(p.Verts), _Layout);
			mesh.Ib = bgfx::createIndexBuffer(Hand_Over(p.Indices), BGFX_BUFFER_INDEX32);
			mesh.Albedo = texture(0);
			return;
		}
		mesh.Mask = texture(1);
		if (mesh.HasDetail) {
			mesh.Detail = texture(2);
			mesh.HasDetail = bgfx::isValid(mesh.Detail);
		}
		if (mesh.HasNight) {
			mesh.Night = bgfx::createTexture2D(uint16_t(p.NightW), uint16_t(p.NightH), true, 1, Tex_Format_To_Bgfx(p.NightTexFmt), tflags, Hand_Over(p.NightMap));
			mesh.HasNight = bgfx::isValid(mesh.Night);
		}
	} else {
		switch (_UploadStep++) {
			case 0:
				mesh.Vb = bgfx::createVertexBuffer(Hand_Over(p.Verts), _Layout);
				mesh.Ib = bgfx::createIndexBuffer(Hand_Over(p.Indices), BGFX_BUFFER_INDEX32);
				return;
			case 1:
				mesh.Albedo = texture(0);
				return;
			case 2:
				mesh.Mask = texture(1);
				return;
			case 3:
				if (mesh.HasDetail) {
					mesh.Detail = texture(2);
					mesh.HasDetail = bgfx::isValid(mesh.Detail);
					return;
				}
				break;
			case 4:
				if (mesh.HasNight) {
					mesh.Night = bgfx::createTexture2D(uint16_t(p.NightW), uint16_t(p.NightH), true, 1, Tex_Format_To_Bgfx(p.NightTexFmt), tflags, Hand_Over(p.NightMap));
					mesh.HasNight = bgfx::isValid(mesh.Night);
					return;
				}
				break;
			default:
				break;
		}
		if (_UploadStep == 4 && mesh.HasNight) {
			return;
		}
	}
	mesh.Valid = bgfx::isValid(mesh.Vb) && bgfx::isValid(mesh.Ib) && bgfx::isValid(mesh.Albedo) && bgfx::isValid(mesh.Mask) && (!mesh.HasNight || bgfx::isValid(mesh.Night));
	if (mesh.Valid) {
		mesh.VramBytes = p.VramBytes;
		mesh.LastUsedPicture = _Picture;
		_TotalVramBytes += mesh.VramBytes;
		DebugString("[GPUMESH] loaded %s (%s, %u nodes, %u tris, %dx%d %s, %.1f MB%s%s%s, reach %d) in %.0f ms aside\n",
			p.Path.c_str(), GpuMeshPose::Rig_Name(mesh.Rig), mesh.NodeCount, mesh.IndexCount / 3u, p.TexW, p.TexH,
			Tex_Format_Name(p.TexFmt), double(mesh.VramBytes) / (1024.0 * 1024.0),
			mesh.HasDetail ? ", detail" : "", mesh.HasNight ? ", night" : "", (mesh.Parts.BeltPitch > 0.0f) ? ", belts" : "", int(mesh.Reach), p.Ms);
		_Meshes[p.Key] = std::move(mesh);
	} else {
		DebugString("[GPUMESH] no room on the graphics card for %s\n", p.Path.c_str());
		Free_Mesh(mesh);
	}
	_Meshes[p.Key].Settled = true;
	_Prepared.reset();
}

void Evict_Lru_If_Needed(void)
{
	while (_TotalVramBytes > VRAM_BUDGET_BYTES && !_Meshes.empty()) {
		std::vector<std::string> keys;
		std::vector<GpuMeshCache::ResidentMeta> metas;
		keys.reserve(_Meshes.size());
		metas.reserve(_Meshes.size());
		for (auto const & kv : _Meshes) {
			keys.push_back(kv.first);
			GpuMeshCache::ResidentMeta m;
			m.LastUsedPicture = kv.second.LastUsedPicture;
			m.VramBytes = kv.second.VramBytes;
			m.Valid = kv.second.Valid;
			m.Pinned = (_Prepared != nullptr && _Prepared->Key == kv.first);
			metas.push_back(m);
		}
		int const victim = GpuMeshCache::Pick_Lru_Victim(metas.data(), metas.size(), _Picture, EVICT_IDLE_FRAMES);
		if (victim < 0) {
			break;
		}
		auto it = _Meshes.find(keys[size_t(victim)]);
		if (it == _Meshes.end()) {
			break;
		}
		size_t const freed = it->second.VramBytes;
		_TotalVramBytes = (_TotalVramBytes >= freed) ? (_TotalVramBytes - freed) : 0u;
		DebugString("[GPUMESH] evicted %s (%.1f MB, total %.1f MB)\n",
			it->first.c_str(), double(freed) / (1024.0 * 1024.0), double(_TotalVramBytes) / (1024.0 * 1024.0));
		Free_Mesh(it->second);
		_Meshes.erase(it);
	}
}

// The file is missing or no model: what asked for it keeps the 1999 art.
void Give_Up(void)
{
	if (!_Prepared->Path.empty()) {
		DebugString("[GPUMESH] %s %s\n", _Prepared->Path.c_str(), _Prepared->Fault.c_str());
	}
	_Meshes[_Prepared->Key].Settled = true;
	_Prepared.reset();
}

std::unique_ptr<PreparedMesh> Load_Aside(LoadRequest req, std::string data_dir)
{
	std::unique_ptr<PreparedMesh> out = std::make_unique<PreparedMesh>();
	out->Key = req.Key;
	auto const start = std::chrono::steady_clock::now();
	try {
		Prepare_Mesh(req, *out, data_dir);
	} catch (std::exception const & fault) {
		out->Fault = fault.what();
	}
	out->Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
	return out;
}

// Once a frame: what is prepared goes on to the graphics card, and the next file is begun.
void Load_On(void)
{
	if (!_Ready) {
		return;
	}
	if (_Prepared != nullptr) {
		Upload_Step();
		return;
	}
	if (_Loading.valid()) {
		if (_Loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
			return;
		}
		_Prepared = _Loading.get();
		_UploadStep = 0;
		if (_Prepared->Path.empty() || !_Prepared->Fault.empty()) {
			Give_Up();
		}
	}
	if (_Prepared == nullptr && !_LoadQueue.empty()) {
		std::vector<GpuMeshCache::PendingMeta> metas;
		metas.reserve(_LoadQueue.size());
		for (LoadRequest const & q : _LoadQueue) {
			metas.push_back(q.Meta);
		}
		int const pick = GpuMeshCache::Pick_Next_Load(metas.data(), metas.size());
		if (pick < 0) {
			return;
		}
		LoadRequest const req = _LoadQueue[size_t(pick)];
		_LoadQueue.erase(_LoadQueue.begin() + std::ptrdiff_t(pick));
		try {
			_Loading = std::async(std::launch::async, Load_Aside, req, Data_Directory_Name());
		} catch (std::exception const &) {
			_Prepared = Load_Aside(req, Data_Directory_Name());		// No thread to be had: read here.
			_UploadStep = 0;
			if (_Prepared->Path.empty() || !_Prepared->Fault.empty()) {
				Give_Up();
			}
		}
	}
}

LoadedMesh const * Find_Or_Load_Request(LoadRequest const & req)
{
	if (req.Key.empty()) {
		return nullptr;
	}
	auto const it = _Meshes.find(req.Key);
	if (it != _Meshes.end()) {
		if (it->second.Valid) {
			it->second.LastUsedPicture = _Picture;
			return &it->second;
		}
		if (!it->second.Settled) {
			for (LoadRequest & q : _LoadQueue) {
				if (q.Key == req.Key) {
					q.Meta.LastRequestedPicture = _Picture;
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
	_Meshes.emplace(req.Key, LoadedMesh());
	LoadRequest queued = req;
	queued.Meta = { _Picture, 1u, _NextEnqueueSeq++ };
	_LoadQueue.push_back(std::move(queued));
	return nullptr;
}

LoadedMesh const * Find_Or_Load(char const * name)
{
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
	float dir[3] = { -h * (SHADOW_RIGHT - 2.0f * SHADOW_UP), -h * (SHADOW_RIGHT + 2.0f * SHADOW_UP), 1.0f };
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

float Base_Elevation_Units(DrawEntry const & e)
{
	int const z = e.Inst.IsBuilding ? (e.Inst.ZAdjust + 1) : e.Inst.ZAdjust;
	return float(-z) * 1.15470054f;
}

void const * Shadow_Uniforms(void)
{
	return _ShadowActive ? static_cast<void const *>(_ShadowBasis.Uniforms) : static_cast<void const *>(_ZeroShadowUniforms);
}

bool Building_Shadow_Quad(DrawEntry const & e, GpuMeshShadow::Basis const & b, float out[4])
{
	float lo[2] = { 1.0e9f, 1.0e9f };
	float hi[2] = { -1.0e9f, -1.0e9f };
	bool any = false;
	for (ShadowPart const & part : e.Mesh->Shadow) {
		if ((e.Inst.PartsLeftOut >> part.Node) & 1u) {
			continue;
		}
		float const (* const row)[4] = &e.Nodes[part.Node * 3];
		for (float const (&s)[3] : part.Support) {
			float x = 0.0f, y = 0.0f, z = 0.0f;
			x = row[0][0] * s[0] + row[0][1] * s[1] + row[0][2] * s[2] + row[0][3];
			y = row[1][0] * s[0] + row[1][1] * s[1] + row[1][2] * s[2] + row[1][3];
			z = row[2][0] * s[0] + row[2][1] * s[1] + row[2][2] * s[2] + row[2][3];
			float const bx = GpuMeshPose::INV_SQRT2 * (x + y);
			float const by = 0.5f * GpuMeshPose::INV_SQRT2 * (x - y);
			float const zc = std::max(z, 0.0f);
			float const px = bx + zc * b.ShadowShiftX;
			float const py = by + zc * b.ShadowShiftY;
			lo[0] = std::min({ lo[0], bx, px });
			lo[1] = std::min({ lo[1], by, py });
			hi[0] = std::max({ hi[0], bx, px });
			hi[1] = std::max({ hi[1], by, py });
			any = true;
		}
	}
	if (!any) {
		return false;
	}
	float const pad = 3.0f;
	out[0] = e.Inst.DrawX + lo[0] - pad;
	out[1] = e.Inst.DrawY + lo[1] - pad;
	out[2] = e.Inst.DrawX + hi[0] + pad;
	out[3] = e.Inst.DrawY + hi[1] + pad;
	return true;
}

void Fill_Base_Params(DrawEntry const & e, float pass_mode, int tactw, int tacth, float params[PARAM_UNIFORM_VECS][4])
{
	std::memset(params, 0, sizeof(float) * PARAM_UNIFORM_VECS * 4);
	params[0][0] = e.Inst.DrawX;
	params[0][1] = e.Inst.DrawY;
	params[0][2] = 1.0f;
	params[0][3] = 1.0f;

	params[1][0] = float(0x8000 + e.Inst.ZAdjust);
	params[1][1] = e.Inst.SteppedDepthKey;
	params[1][2] = pass_mode;
	params[1][3] = e.Inst.IsBuilding ? 0.0f : NEAR_BIAS;

	std::copy(e.Inst.Light, e.Inst.Light + 3, params[2]);
	params[2][3] = e.Inst.IsBuilding ? 0.0f : (Lit_Per_Pixel() ? float(GpuLightLook::VOX_MARK) / 255.0f : 1.0f);
	Fill_Sun(params);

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

	params[11][0] = e.Mesh->HasDetail ? 1.0f : 0.0f;
	params[11][1] = e.Mesh->TexSize[0];
	params[11][2] = e.Mesh->TexSize[1];
	params[11][3] = Base_Elevation_Units(e);

	std::copy(e.Belts, e.Belts + 2, params[12]);
	std::copy(e.Horde, e.Horde + 4, params[13]);
	std::copy(e.Water, e.Water + 4, params[14]);
	params[16][0] = e.Inst.Burnt;
	params[16][1] = e.Inst.BurntSeed;
	params[16][2] = e.Inst.Gone;
	std::copy(e.Inst.Floor, e.Inst.Floor + 4, params[17]);
	params[18][0] = e.Inst.Stack.Weight;
	params[18][1] = e.Inst.Stack.Step;
	params[18][2] = GpuMeshPose::STACK_CLEAR - e.Inst.Stack.Height;
	params[23][0] = e.Mesh->HasNight ? 1.0f : 0.0f;
	params[23][1] = e.Inst.NightWindow;
	params[23][2] = e.Inst.FixtureScale;
	params[23][3] = e.Inst.IsBuilding ? 1.0f : 0.0f;
	std::copy(e.Wx, e.Wx + 4, params[24]);
	std::copy(e.WxMeta, e.WxMeta + 4, params[25]);
	std::copy(e.WxTint, e.WxTint + 4, params[26]);
	std::copy(e.IonSheen, e.IonSheen + 4, params[27]);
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
	params[19][2] = ((e.Inst.Share < 1.0f && e.Inst.CardBottom == 0) ? GpuMeshPose::CARD_NEARER : 0.0f) + e.Inst.Stack.Weight * e.Inst.Stack.Step;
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

void Free_Tiles(void)
{
	if (bgfx::isValid(_TileFb)) {
		bgfx::destroy(_TileFb);
	}
	_TileFb = BGFX_INVALID_HANDLE;
	_TileSide = 0;
}

bool Ensure_Tiles(int side)
{
	if (bgfx::isValid(_TileFb) && _TileSide >= side) {
		return true;
	}
	Free_Tiles();
	uint64_t const clamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	for (uint64_t const kind : { uint64_t(BGFX_TEXTURE_RT_MSAA_X4), uint64_t(BGFX_TEXTURE_RT) }) {
		bgfx::TextureFormat::Enum depth = bgfx::TextureFormat::Count;
		for (bgfx::TextureFormat::Enum const format : { bgfx::TextureFormat::D32F, bgfx::TextureFormat::D24S8, bgfx::TextureFormat::D16 }) {
			if (bgfx::isTextureValid(0, false, 1, format, kind | BGFX_TEXTURE_RT_WRITE_ONLY)) {
				depth = format;
				break;
			}
		}
		if (depth == bgfx::TextureFormat::Count || !bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RGBA8, kind | clamp)) {
			continue;
		}
		bgfx::TextureHandle tex[2] = {
			bgfx::createTexture2D(uint16_t(side), uint16_t(side), false, 1, bgfx::TextureFormat::RGBA8, kind | clamp),
			bgfx::createTexture2D(uint16_t(side), uint16_t(side), false, 1, depth, kind | BGFX_TEXTURE_RT_WRITE_ONLY)
		};
		if (bgfx::isValid(tex[0]) && bgfx::isValid(tex[1])) {
			_TileFb = bgfx::createFrameBuffer(2, tex, true);
			if (bgfx::isValid(_TileFb)) {
				_TileSide = side;
				return true;
			}
		}
		for (bgfx::TextureHandle const t : tex) {
			if (bgfx::isValid(t)) {
				bgfx::destroy(t);
			}
		}
	}
	return false;
}

// The part of the view the model covers, a little more than its measured points reach. False when none of it is in the view.
bool Find_Tile(DrawEntry & e, int tactw, int tacth)
{
	float lo[2] = { 1.0e9f, 1.0e9f };
	float hi[2] = { -1.0e9f, -1.0e9f };
	for (ShadowPart const & part : e.Mesh->Shadow) {
		float const (* const row)[4] = &e.Nodes[part.Node * 3];
		for (float const (&s)[3] : part.Support) {
			float at[3];
			for (int k = 0; k < 3; ++k) {
				at[k] = row[k][0] * s[0] + row[k][1] * s[1] + row[k][2] * s[2] + row[k][3];
			}
			float const px = GpuMeshPose::INV_SQRT2 * (at[0] + at[1]);
			float const py = 0.5f * GpuMeshPose::INV_SQRT2 * (at[0] - at[1]) - 0.8660254f * at[2];
			lo[0] = std::min(lo[0], px);
			lo[1] = std::min(lo[1], py);
			hi[0] = std::max(hi[0], px);
			hi[1] = std::max(hi[1], py);
		}
	}
	if (lo[0] > hi[0]) {
		return false;
	}
	e.Bottom = (e.Inst.CardBottom != 0) ? e.Inst.DrawY + float(e.Inst.CardBottom) : std::ceil(e.Inst.DrawY + hi[1]) - 1.0f;
	e.Tile[0] = std::max({ int(std::floor(e.Inst.DrawX + lo[0])) - TILE_MARGIN, e.Inst.ClipX0, 0 });
	e.Tile[1] = std::max({ int(std::floor(e.Inst.DrawY + lo[1])) - TILE_MARGIN, e.Inst.ClipY0, 0 });
	e.Tile[2] = std::min({ int(std::ceil(e.Inst.DrawX + hi[0])) + TILE_MARGIN, e.Inst.ClipX1, tactw });
	e.Tile[3] = std::min({ int(std::ceil(e.Inst.DrawY + hi[1])) + TILE_MARGIN, e.Inst.ClipY1, tacth });
	return e.Tile[2] > e.Tile[0] && e.Tile[3] > e.Tile[1];
}

// A model's textures; one without a detail map binds its mask there, which the shaders then leave alone.
void Bind_Textures(LoadedMesh const & mesh, uint32_t flags = UINT32_MAX)
{
	uint32_t const shadow_flags = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::setTexture(0, _SAlbedo, mesh.Albedo, flags);
	bgfx::setTexture(1, _SMask, mesh.Mask, flags);
	bgfx::setTexture(5, _SDetail, mesh.HasDetail ? mesh.Detail : mesh.Mask, flags);
	bgfx::setTexture(7, _SNight, mesh.HasNight ? mesh.Night : _BlackTex, flags);
	bgfx::setTexture(8, _SShadow, (_ShadowActive && bgfx::isValid(_ShadowDepthTex)) ? _ShadowDepthTex : _DummyDepthTex, shadow_flags);
}

// The mesh with its uniforms and its textures; the caller has set the rest.
void Submit_Mesh(bgfx::ViewId view, bgfx::ProgramHandle program, DrawEntry const & e, float const params[PARAM_UNIFORM_VECS][4], uint64_t state, uint32_t factor = 0u)
{
	uint32_t const smooth = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC;
	float ramp[RAMP_UNIFORM_VECS][4] = {};
	for (int i = 0; i < RAMP_UNIFORM_VECS; ++i) {
		std::copy(e.Inst.HouseRamp[i], e.Inst.HouseRamp[i] + 3, ramp[i]);
	}
	bgfx::setUniform(_UNodes, e.Nodes, NODE_UNIFORM_VECS);
	bgfx::setUniform(_UParams, params, PARAM_UNIFORM_VECS);
	bgfx::setUniform(_UShadow, Shadow_Uniforms(), 4);
	bgfx::setUniform(_URamp, ramp, RAMP_UNIFORM_VECS);
	Bind_Textures(*e.Mesh, smooth);
	bgfx::setVertexBuffer(0, e.Mesh->Vb);
	bgfx::setIndexBuffer(e.Mesh->Ib);
	bgfx::setState(state, factor);
	bgfx::submit(view, program);
}

// Where the shadow's outline has its middle (tactical px).
void Shadow_Point(DrawEntry const & e, float out[2])
{
	out[0] = e.Inst.GroundShadow ? e.Inst.ShadowX : e.Inst.DrawX;
	out[1] = e.Inst.GroundShadow ? e.Inst.ShadowY : e.Inst.DrawY + e.Inst.ShadowDrop;
}

// A flat rectangle as the next draw's vertices; false when the frame's transient memory is used up.
bool Set_Quad(float x0, float y0, float x1, float y1)
{
	if (bgfx::getAvailTransientVertexBuffer(6, _Layout) < 6) {
		return false;
	}
	bgfx::TransientVertexBuffer tvb;
	bgfx::allocTransientVertexBuffer(&tvb, 6, _Layout);
	GpuVertex * const v = reinterpret_cast<GpuVertex *>(tvb.data);
	float const xy[6][2] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y0 }, { x1, y1 }, { x0, y1 } };
	std::memset(v, 0, sizeof(GpuVertex) * 6);
	for (int i = 0; i < 6; ++i) {
		v[i].Pos[0] = xy[i][0];
		v[i].Pos[1] = xy[i][1];
		v[i].Normal[2] = 1.0f;
	}
	bgfx::setVertexBuffer(0, &tvb);
	return true;
}

}	// namespace

bool GpuMesh_Available(void)
{
	return Ensure_Init();
}

bool GpuMesh_Has_Model(char const * name)
{
	return Find_Or_Load(name) != nullptr;
}

bool GpuMesh_Settled(char const * name)
{
	auto const it = _Meshes.find(Upper_Name(name));
	return it != _Meshes.end() && it->second.Settled;
}

bool GpuMesh_Has_Building(char const * key, char const * rel_path, char const * night_path)
{
	if (rel_path == nullptr || rel_path[0] == '\0') {
		return false;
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

bool GpuMesh_Settled_Key(char const * key)
{
	auto const it = _Meshes.find(Upper_Name(key));
	return it != _Meshes.end() && it->second.Settled;
}

bool GpuMesh_Node_List(char const * key, int & count, int (&parents)[GpuMeshPose::RIG_NODES_MAX],
	float (&pivots)[GpuMeshPose::RIG_NODES_MAX][3], char const * (&names)[GpuMeshPose::RIG_NODES_MAX])
{
	auto const it = _Meshes.find(Upper_Name(key));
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

bool GpuMesh_Bounds(char const * key, float (&lo)[3], float (&hi)[3])
{
	auto const it = _Meshes.find(Upper_Name(key));
	if (it == _Meshes.end() || !it->second.Valid) {
		return false;
	}
	std::copy(it->second.BoundsLo, it->second.BoundsLo + 3, lo);
	std::copy(it->second.BoundsHi, it->second.BoundsHi + 3, hi);
	return true;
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
	auto const it = _Meshes.find(Upper_Name(name));
	return it != _Meshes.end() && it->second.Valid && it->second.Rig == GpuMeshPose::RIG_WOLVERINE;
}

unsigned GpuMesh_Picture(void)
{
	return _Picture;
}

void GpuMesh_Begin_Frame(void)
{
	++_Picture;
	_FrameDraws.clear();
	Evict_Lru_If_Needed();
	_MaterialDrawn = false;
	_ShadowActive = false;
	GpuMuzzle_Begin_Frame();
	Load_On();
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

float GpuMesh_Front(char const * name, GpuMeshPose::Mat34 const * nodes, unsigned which)
{
	float front = 0.0f;
	For_Extent(name, nodes, which, [&front](float x, float y, float z) {
		front = std::max(front, GpuMeshPose::Key_Front(x, y, z));
	});
	return front;
}

namespace {

// The place of every node about the draw point, and of the belts. Answers how much farther than the mesh's Reach that may bring a vertex.
float Pose_Nodes(LoadedMesh const & mesh, GpuMeshInstance const & inst, GpuMeshPose::Mat34 * world, float (&belts)[2])
{
	int const node_count = int(mesh.NodeCount);
	auto const joint = [&mesh](int n) { return GpuMeshPose::Mat34::Translation(mesh.Pivots[n][0], mesh.Pivots[n][1], mesh.Pivots[n][2]); };
	if (mesh.Rig == GpuMeshPose::RIG_BUILDING) {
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
		GpuMeshPose::Evaluate_Rig_Nodes(mesh.Rig, mesh.Pivots, mesh.Parents, inst.Pose, world);
		for (int n = GpuMeshPose::RIG_TABLE[mesh.Rig].NodeCount; n < node_count; ++n) {
			world[n] = GpuMeshPose::Multiply(world[mesh.Parents[n]], joint(n));
		}
	}
	return 0.0f;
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

bool GpuMesh_Has_Room(void)
{
	// The meshes are drawn in true colour only; without it the sprite has to stay.
	return int(_FrameDraws.size()) < MAX_INSTANCES && GpuTerrain_True_Colour_Frame();
}

bool GpuMesh_Add_Instance(GpuMeshInstance const & inst, GpuMeshShown * shown)
{
	if (!GpuMesh_Has_Room()) {
		return false;
	}
	LoadedMesh const * mesh = Find_Or_Load(inst.Name);
	if (mesh == nullptr) {
		return false;
	}

	DrawEntry entry;
	entry.Mesh = mesh;
	entry.Inst = inst;
	std::memset(entry.Nodes, 0, sizeof(entry.Nodes));

	entry.Inst.Pose.SoleToe = mesh->SoleToe;
	entry.Inst.Pose.SoleHeel = mesh->SoleHeel;

	int const node_count = int(mesh->NodeCount);
	GpuMeshPose::Mat34 world[GpuMeshPose::RIG_NODES_MAX];
	entry.Reach = mesh->Reach;
	entry.ShadowTop = mesh->ShadowTop;
	if (inst.Parts != nullptr) {
		entry.Inst.Parts = nullptr;		// Only good during this call.
		std::copy(inst.PartBelts, inst.PartBelts + 2, entry.Belts);
		for (int n = 0; n < node_count; ++n) {
			if ((inst.PartsLeftOut >> n) & 1u) {
				world[n] = GpuMeshPose::Mat34();		// All its corners in one place: nothing is drawn.
			} else {
				world[n] = inst.Parts[n];
				entry.Reach = std::max(entry.Reach, mesh->Reach + std::sqrt(world[n].M[3] * world[n].M[3] + world[n].M[7] * world[n].M[7] + world[n].M[11] * world[n].M[11]));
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

	if (shown != nullptr) {
		shown->NodeCount = node_count;
		std::copy(world, world + node_count, shown->Nodes);
		std::copy(entry.Belts, entry.Belts + 2, shown->Belts);
	}

	if (inst.CastShadow) {
		Cast_Shadow(entry, world);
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
	entry.Water[0] = over.WaterLine;
	entry.Water[1] = over.WaterClipCode;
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

	Add_Flames(entry, world, node_count);

	entry.Order = GpuSprite_Record_Count();
	_FrameDraws.push_back(entry);
	return true;
}

bool GpuMesh_Has_Draws(void)
{
	return !_FrameDraws.empty() && _Ready;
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
	DrawEntry const & e = _FrameDraws[size_t(index)];
	float const reach = e.Reach + 1.0f;
	float b[4] = { e.Inst.DrawX - reach, e.Inst.DrawY - reach, e.Inst.DrawX + reach, e.Inst.DrawY + reach };
	if (e.Inst.CastShadow && e.ShadowParts > 0) {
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

void GpuMesh_Set_Shadow_View(uint16_t view_shadow)
{
	_ShadowView = view_shadow;
}

void GpuMesh_Submit_Shadow(int tactw, int tacth)
{
	_ShadowActive = false;
	if (!_Ready || !bgfx::isValid(_ShadowProg) || !bgfx::isValid(_ShadowFb) || _FrameDraws.empty() || tactw <= 0 || tacth <= 0) {
		return;
	}
	std::vector<DrawEntry const *> casters;
	casters.reserve(_FrameDraws.size());
	for (DrawEntry const & e : _FrameDraws) {
		if (e.Inst.Card || e.Inst.Gone > 0.0f || !e.Inst.CastShadow || e.Mesh == nullptr || !e.Mesh->Valid) {
			continue;
		}
		if (e.Inst.DrawX + e.Reach < -128.0f || e.Inst.DrawX - e.Reach > float(tactw) + 128.0f
			|| e.Inst.DrawY + e.Reach < -128.0f || e.Inst.DrawY - e.Reach > float(tacth) + 128.0f) {
			continue;
		}
		casters.push_back(&e);
	}
	if (casters.empty()) {
		return;
	}

	float shadow_dark = 0.5f, shadow_stretch = 1.0f, shadow_snow = 0.0f;
	GpuSprite_Get_Painted_Shadow(shadow_dark, shadow_stretch, shadow_snow);
	float const h_scale = 0.86602540f * shadow_stretch;
	float const sun_gx = -h_scale * ProjShadowMath::DIR_X;
	float const sun_gy = -2.0f * h_scale * ProjShadowMath::DIR_Y;
	float const sun_gz = 1.0f;
	GpuMeshShadow::Build_Basis(sun_gx, sun_gy, sun_gz, _ShadowBasis);

	GpuMeshShadow::Bounds bounds;
	for (DrawEntry const * const ep : casters) {
		DrawEntry const & e = *ep;
		float const base_h = Base_Elevation_Units(e);
		float const draw_x = e.Inst.DrawX;
		float const draw_y_base = 2.0f * (e.Inst.DrawY + 0.86602540f * base_h);
		for (ShadowPart const & part : e.Mesh->Shadow) {
			if ((e.Inst.PartsLeftOut >> part.Node) & 1u) {
				continue;
			}
			float const (* const row)[4] = &e.Nodes[part.Node * 3];
			for (float const (&s)[3] : part.Support) {
				float const lx = row[0][0] * s[0] + row[0][1] * s[1] + row[0][2] * s[2] + row[0][3];
				float const ly = row[1][0] * s[0] + row[1][1] * s[1] + row[1][2] * s[2] + row[1][3];
				float const lz = row[2][0] * s[0] + row[2][1] * s[1] + row[2][2] * s[2] + row[2][3];
				float const wx = draw_x + GpuMeshPose::INV_SQRT2 * (lx + ly);
				float const wy = draw_y_base + GpuMeshPose::INV_SQRT2 * (lx - ly);
				float const wz = lz + base_h;
				bounds.Expand_Point(wx, wy, wz);
			}
		}
	}
	if (!bounds.Any) {
		return;
	}
	GpuMeshShadow::Finalize(_ShadowBasis, bounds, GpuMeshShadow::MAP_SIZE, bgfx::getCaps()->originBottomLeft);

	bgfx::ViewId const vid = bgfx::ViewId(_ShadowView);
	float proj[16];
	bx::mtxOrtho(proj, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, bgfx::getCaps()->homogeneousDepth);
	bgfx::setViewFrameBuffer(vid, _ShadowFb);
	bgfx::setViewRect(vid, 0, 0, uint16_t(GpuMeshShadow::MAP_SIZE), uint16_t(GpuMeshShadow::MAP_SIZE));
	bgfx::setViewClear(vid, BGFX_CLEAR_DEPTH, 0, 1.0f, 0);
	bgfx::setViewTransform(vid, nullptr, proj);
	bgfx::setViewMode(vid, bgfx::ViewMode::Sequential);

	float params[PARAM_UNIFORM_VECS][4];
	for (DrawEntry const * const ep : casters) {
		DrawEntry const & e = *ep;
		Fill_Base_Params(e, MESH_PASS_DEPTH, tactw, tacth, params);
		bgfx::setUniform(_UNodes, e.Nodes, NODE_UNIFORM_VECS);
		bgfx::setUniform(_UParams, params, PARAM_UNIFORM_VECS);
		bgfx::setUniform(_UShadow, _ShadowBasis.Uniforms, 4);
		bgfx::setVertexBuffer(0, e.Mesh->Vb);
		bgfx::setIndexBuffer(e.Mesh->Ib);
		bgfx::setState(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
		bgfx::submit(vid, _ShadowProg);
	}
	_ShadowActive = true;
}

void GpuMesh_Set_Tile_View(uint16_t view_tiles, float zoom)
{
	_TileView = view_tiles;
	_TileZoom = zoom;
}

void GpuMesh_Submit_Tiles(int tactw, int tacth, int world_ss)
{
	std::vector<DrawEntry *> cards;
	if (_Ready && tactw > 0 && tacth > 0) {
		for (DrawEntry & e : _FrameDraws) {
			e.TileX = -1;
			if (e.Inst.Card && Find_Tile(e, tactw, tacth)) {
				cards.push_back(&e);
			}
		}
	}
	if (cards.empty()) {
		GpuPost_Set_Mesh_Cloaks(nullptr, 0, bgfx::kInvalidHandle, 0.0f);
		if (_TileSide > 0 && ++_TileIdle > TILE_IDLE) {
			Free_Tiles();
		}
		return;
	}
	_TileIdle = 0;

	// As fine as the picture it goes into; the magnified view takes it as fine as the screen (GpuMesh_Submit_Zoom).
	std::sort(cards.begin(), cards.end(), [](DrawEntry const * a, DrawEntry const * b) { return a->Tile[3] - a->Tile[1] > b->Tile[3] - b->Tile[1]; });
	float const fine = (world_ss > 1) ? float(world_ss) : std::max(_TileZoom, 1.0f);
	struct { int Side; float Scale; } const tries[4] = {
		{ TILE_SIDES[0], fine }, { TILE_SIDES[1], fine }, { TILE_SIDES[1], std::max(0.5f * fine, 1.0f) }, { TILE_SIDES[1], 1.0f }
	};
	auto const pack = [&](int side, float scale) {
		GpuMeshPose::CardShelf shelf;
		shelf.Size = int(float(side) / scale);
		bool all = true;
		for (DrawEntry * e : cards) {
			// One unit is left between two, so that no filter takes from the next one's.
			if (!shelf.Place(e->Tile[2] - e->Tile[0] + 1, e->Tile[3] - e->Tile[1] + 1, e->TileX, e->TileY)) {
				e->TileX = -1;
				all = false;
			}
		}
		return all;
	};
	int side = 0;
	for (auto const & attempt : tries) {
		side = attempt.Side;
		_TileScale = attempt.Scale;
		if (pack(side, _TileScale)) {
			break;
		}
	}
	bool const made = Ensure_Tiles(side);
	for (DrawEntry * e : cards) {
		if (!made || e->TileX < 0) {
			e->TileX = -1;
			e->Inst.Card = false;
			e->Inst.Gone = 1.0f - e->Inst.Share;
		}
	}
	if (!made) {
		GpuPost_Set_Mesh_Cloaks(nullptr, 0, bgfx::kInvalidHandle, 0.0f);
		return;
	}
	_TileTap = (_TileScale > float(world_ss) + 0.01f) ? 0.25f / float(world_ss) : 0.0f;

	bgfx::ViewId const vid = bgfx::ViewId(_TileView);
	float proj[16];
	bx::mtxOrtho(proj, 0.0f, float(_TileSide), float(_TileSide), 0.0f, 0.0f, 1.0f, 0.0f, bgfx::getCaps()->homogeneousDepth);
	bgfx::setViewFrameBuffer(vid, _TileFb);
	bgfx::setViewRect(vid, 0, 0, uint16_t(_TileSide), uint16_t(_TileSide));
	bgfx::setViewClear(vid, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x00000000, 1.0f, 0);
	bgfx::setViewTransform(vid, nullptr, proj);
	bgfx::setViewMode(vid, bgfx::ViewMode::Sequential);

	std::vector<GpuMeshCloak> cloaks;
	for (DrawEntry const * const card : cards) {
		DrawEntry const & e = *card;
		if (e.TileX < 0) {
			continue;
		}
		float params[PARAM_UNIFORM_VECS][4];
		Fill_Base_Params(e, MESH_PASS_TILE, tactw, tacth, params);
		Fill_Card(e, params);
		params[0][2] = params[0][3] = _TileScale;
		params[4][0] = float(e.Tile[0]);
		params[4][1] = float(e.Tile[1]);
		params[4][2] = float(e.TileX) * _TileScale;
		params[4][3] = float(e.TileY) * _TileScale;
		params[9][3] = (_TileScale > 1.01f) ? ZOOM_MIP_BIAS : 0.0f;
		params[15][0] = 0.0f;								// Its parts sort by their own depth alone.
		params[15][1] = 0.48f / (0.57735027f * e.Reach + 1.0f);
		std::fill(params[18], params[18] + 4, 0.0f);
		for (int c = 0; c < 3; ++c) {
			params[2][c] *= 1.0f + e.Gain[c];
		}
		bgfx::setScissor(uint16_t(params[4][2]), uint16_t(params[4][3]),
			uint16_t(std::ceil(float(e.Tile[2] - e.Tile[0]) * _TileScale)), uint16_t(std::ceil(float(e.Tile[3] - e.Tile[1]) * _TileScale)));
		bgfx::setTexture(6, _SDrawn, e.Mesh->Mask);
		Submit_Mesh(vid, _WorldProg, e, params, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | BGFX_STATE_MSAA);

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
	GpuPost_Set_Mesh_Cloaks(cloaks.data(), int(cloaks.size()), bgfx::getTexture(_TileFb).idx, _TileScale / float(_TileSide));
}

void GpuMesh_Submit_World(uint16_t view_objects, int index, int tactw, int tacth)
{
	if (!_Ready || index < 0 || size_t(index) >= _FrameDraws.size() || tactw <= 0 || tacth <= 0) {
		return;
	}
	bgfx::ViewId const vid = bgfx::ViewId(view_objects);
	DrawEntry const & e = _FrameDraws[size_t(index)];
	float params[PARAM_UNIFORM_VECS][4];

	// Only the material pass reads the battlefield, but its slot belongs to the program: every draw has to have a texture there.
	auto const fill_drawn = [&e]() {
		bgfx::setTexture(6, _SDrawn, e.Mesh->Mask);
	};
	auto const submit = [&](uint64_t state, uint32_t factor = 0u) {
		fill_drawn();
		Submit_Mesh(vid, _WorldProg, e, params, state, factor);
	};

	// 1. The shadow on the ground: one quad per unit, so that parts lying over each other darken it once. Tested, never written.
	float at[2];
	Shadow_Point(e, at);
	float sb[4] = { at[0] + e.ShadowBox[0] - 1.0f, at[1] + e.ShadowBox[1] - 1.0f, at[0] + e.ShadowBox[2] + 1.0f, at[1] + e.ShadowBox[3] + 1.0f };
	bool const have_dir_shadow = e.Inst.IsBuilding && _ShadowActive && Building_Shadow_Quad(e, _ShadowBasis, sb);
	if (e.Inst.CastShadow && (e.ShadowParts > 0 || have_dir_shadow)
		&& Set_Quad(sb[0], sb[1], sb[2], sb[3])) {
		Fill_Base_Params(e, MESH_PASS_SHADOW, tactw, tacth, params);
		params[0][0] = at[0];
		params[0][1] = at[1];
		if (e.Inst.GroundShadow) {
			params[1][0] = float(0x8000 + e.Inst.ShadowZAdjust);
			if (e.Inst.Ground[2] < 0.9999f) {
				std::copy(e.Inst.Ground, e.Inst.Ground + 3, params[15]);
			}
		} else {
			params[1][0] += e.Inst.ShadowDrop;		// The key of the ground row under it.
		}
		bgfx::setUniform(_UNodes, e.Shadow, NODE_UNIFORM_VECS);
		bgfx::setUniform(_UParams, params, PARAM_UNIFORM_VECS);
		bgfx::setUniform(_UShadow, Shadow_Uniforms(), 4);
		Bind_Textures(*e.Mesh);
		fill_drawn();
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
			bgfx::setUniform(_UShadow, Shadow_Uniforms(), 4);
			Bind_Textures(*e.Mesh);
			bgfx::setTexture(6, _SDrawn, bgfx::getTexture(_TileFb));
			bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LESS | ((e.Inst.Share < 1.0f)
				? BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA) : (BGFX_STATE_WRITE_A | (e.Inst.CardDug ? 0 : BGFX_STATE_WRITE_Z))));
			bgfx::submit(vid, _WorldProg);
		}
		return;
	}

	// 2. Depth-only prepass (exact VoxDepth DepthPass: writes each pixel's true 3D lift depth key).
	Fill_Base_Params(e, MESH_PASS_DEPTH, tactw, tacth, params);
	submit(BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);

	/*
	 * 3. Colour, tested LEQUAL and without a depth write, twice. The first draw takes the nearer of the stepped and the
	 * pixel's own key, as GPU voxels do; every surface of the unit's far half passes it, whichever is in front. The
	 * second tests the own key alone, which only the front surface passes, and puts that on top.
	 */
	uint64_t const colour = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_LEQUAL;
	Fill_Base_Params(e, MESH_PASS_COLOUR, tactw, tacth, params);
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
	params[8][2] = 1.0f;
	submit(colour);
}

void GpuMesh_Submit_Air(uint16_t view_air, int tactw, int tacth)
{
	if (!_Ready || tactw <= 0 || tacth <= 0) {
		return;
	}
	float params[PARAM_UNIFORM_VECS][4];
	for (DrawEntry const & e : _FrameDraws) {
		if (!e.Inst.Flies || e.Inst.Gone > 0.0f || e.Inst.Card) {
			continue;		// What the battlefield shows through covers nothing, as a cloaked voxel's image does not.
		}
		Fill_Base_Params(e, MESH_PASS_DEPTH, tactw, tacth, params);
		bgfx::setTexture(6, _SDrawn, e.Mesh->Mask);
		Submit_Mesh(bgfx::ViewId(view_air), _WorldProg, e, params, BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
	}
}

void GpuMesh_Submit_Material(uint16_t view_material, int tactw, int tacth)
{
	if (!_Ready || _FrameDraws.empty() || tactw <= 0 || tacth <= 0) {
		return;
	}
	uint64_t const state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_DEPTH_TEST_LEQUAL;
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint16_t drawn_idx = bgfx::kInvalidHandle;
	bool const later = GpuTerrain_Get_World_Texture(&drawn_idx, nullptr, nullptr);
	bgfx::TextureHandle const drawn_hnd = { drawn_idx };
	float params[PARAM_UNIFORM_VECS][4];
	for (DrawEntry const & e : _FrameDraws) {
		if (e.Inst.Gone > 0.0f || e.Inst.Card) {
			continue;		// The ground shows through it: its pixels are still the ground's. And a picture is lit already.
		}
		Fill_Base_Params(e, MESH_PASS_MATERIAL, tactw, tacth, params);
		params[10][0] = later ? 1.0f : 0.0f;
		if (e.Inst.IsBuilding) {
			params[8][2] = 1.0f;
			bgfx::setTexture(6, _SDrawn, later ? drawn_hnd : e.Mesh->Mask, point);
			Submit_Mesh(bgfx::ViewId(view_material), _WorldProg, e, params, state);
			continue;
		}
		bgfx::setTexture(6, _SDrawn, later ? drawn_hnd : e.Mesh->Mask, point);
		Submit_Mesh(bgfx::ViewId(view_material), _WorldProg, e, params, state);
		params[8][2] = 1.0f;
		bgfx::setTexture(6, _SDrawn, later ? drawn_hnd : e.Mesh->Mask, point);
		Submit_Mesh(bgfx::ViewId(view_material), _WorldProg, e, params, state);
	}
	_MaterialDrawn = true;
}

void GpuMesh_Submit_Zoom(uint16_t view_zoom, uint16_t /*zoom_color_tex*/, uint16_t scene_tex,
	uint16_t world_depth_tex, int scene_w, int scene_h, int tact_w, int tact_h,
	float src_x, float src_y, float zoom_x, float zoom_y,
	int world_x, int world_y, int dst_x, int dst_y, int dst_w, int dst_h)
{
	if (!_Ready || _FrameDraws.empty() || scene_w <= 0 || scene_h <= 0 || tact_w <= 0 || tact_h <= 0
		|| !(zoom_x > 1.01f) || !(zoom_y > 1.01f)) {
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
	if (shown.empty() && cards.empty()) {
		return;
	}
	if (shown.empty()) {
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
		params[9][3] = ZOOM_MIP_BIAS;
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
	};
	auto quad = [&](float mode, uint64_t state) {
		DrawEntry const & e = *shown.front();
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
		bgfx::setUniform(_UShadow, Shadow_Uniforms(), 4);
		Bind_Textures(*e.Mesh);
		bgfx::setState(state);
		bgfx::submit(vid, _ZoomProg);
		return true;
	};
	auto draw = [&](DrawEntry const & e, float mode, int sample, int samples, float scale, float offset, uint64_t state) {
		float params[PARAM_UNIFORM_VECS][4];
		fill(e, mode, params);
		float const * const at = (samples == ZOOM_SAMPLES) ? ZOOM_OFFSETS[sample] : ZOOM_OFFSETS_CROWD[sample];
		params[6][2] = at[0];
		params[6][3] = at[1];
		params[8][0] = scale;
		params[8][1] = offset;
		params[8][2] = float(sample);
		params[8][3] = float(samples);
		bind();
		Submit_Mesh(vid, _ZoomProg, e, params, state);
	};

	/*
	 * Smooth edges without a target of their own: the mean of a few samples at sub-pixel offsets, gathered in this view.
	 * The meshes' cover is added in the target's alpha, the background loses that share, then each sample adds its part
	 * of the colour. Each step has its own slab of the depth range, nearer than the one before it, so nothing needs a
	 * depth clear in between. The alpha gets back what the magnified scene had there.
	 */
	int const samples = (int(shown.size()) > ZOOM_CROWD) ? ZOOM_SAMPLES_CROWD : ZOOM_SAMPLES;
	if (bgfx::getAvailTransientVertexBuffer(24, _Layout) < 24) {
		return;		// The 1x picture stays.
	}
	if (heal && !shown.empty()) {
		quad(MESH_PASS_HEAL, BGFX_STATE_WRITE_RGB);
	}
	if (!shown.empty()) {
		quad(MESH_PASS_BLACK, BGFX_STATE_WRITE_A);
	}
	uint64_t const add = BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE);
	for (int j = 0; j < samples; ++j) {
		for (DrawEntry const * e : shown) {
			// One depth for the whole sample: a pixel counts once however many parts lie over each other.
			draw(*e, MESH_PASS_COVER, j, samples, 0.0f, 0.98f - 0.02f * float(j), BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | add);
		}
	}
	if (!shown.empty()) {
		quad(MESH_PASS_BLACK, BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_INV_DST_ALPHA));
	}
	float const slab = 0.88f / float(samples);
	for (int j = 0; j < samples; ++j) {
		float const offset = 0.88f - slab * float(j + 1);
		for (DrawEntry const * e : shown) {
			draw(*e, MESH_PASS_ZOOM, j, samples, slab, offset, BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
		}
		for (DrawEntry const * e : shown) {
			// A hair nearer than the depth just laid, which it moves up: the front surface adds once, also where two faces coincide.
			draw(*e, MESH_PASS_ZOOM, j, samples, slab, offset - 4.0e-7f, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS | add);
		}
	}
	if (!shown.empty()) {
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
			bgfx::setUniform(_UShadow, Shadow_Uniforms(), 4);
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

void GpuMesh_Shutdown(void)
{
	GpuMuzzle_Shutdown();
	Free_Tiles();
	GpuPost_Set_Mesh_Cloaks(nullptr, 0, bgfx::kInvalidHandle, 0.0f);
	_FrameDraws.clear();
	_LoadQueue.clear();
	if (_Loading.valid()) {
		_Loading.get();
	}
	if (_Prepared != nullptr) {
		Free_Mesh(_Prepared->Mesh);
		_Prepared.reset();
	}
	for (auto & kv : _Meshes) {
		Free_Mesh(kv.second);
	}
	_Meshes.clear();
	_TotalVramBytes = 0u;
	_NextEnqueueSeq = 1u;

	if (bgfx::isValid(_WorldProg)) bgfx::destroy(_WorldProg);
	if (bgfx::isValid(_ZoomProg)) bgfx::destroy(_ZoomProg);
	if (bgfx::isValid(_ShadowProg)) bgfx::destroy(_ShadowProg);
	if (bgfx::isValid(_ShadowFb)) bgfx::destroy(_ShadowFb);
	if (bgfx::isValid(_ShadowDepthTex)) bgfx::destroy(_ShadowDepthTex);
	if (bgfx::isValid(_DummyDepthTex)) bgfx::destroy(_DummyDepthTex);
	if (bgfx::isValid(_UNodes)) bgfx::destroy(_UNodes);
	if (bgfx::isValid(_UParams)) bgfx::destroy(_UParams);
	if (bgfx::isValid(_UShadow)) bgfx::destroy(_UShadow);
	if (bgfx::isValid(_URamp)) bgfx::destroy(_URamp);
	if (bgfx::isValid(_SGeom)) bgfx::destroy(_SGeom);
	if (bgfx::isValid(_SDrawn)) bgfx::destroy(_SDrawn);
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
	_ShadowProg = BGFX_INVALID_HANDLE;
	_ShadowFb = BGFX_INVALID_HANDLE;
	_ShadowDepthTex = BGFX_INVALID_HANDLE;
	_DummyDepthTex = BGFX_INVALID_HANDLE;
	_ShadowActive = false;
	_UNodes = BGFX_INVALID_HANDLE;
	_UParams = BGFX_INVALID_HANDLE;
	_UShadow = BGFX_INVALID_HANDLE;
	_URamp = BGFX_INVALID_HANDLE;
	_SGeom = BGFX_INVALID_HANDLE;
	_SDrawn = BGFX_INVALID_HANDLE;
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
