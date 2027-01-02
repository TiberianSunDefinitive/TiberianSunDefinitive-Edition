/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "tibmodels.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "bgpolicy.h"
#include "cell.h"
#include "coord.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "globals.h"
#include "goptions.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "inline.h"
#include "ion.h"
#include "map.h"
#include "memstats.h"
#include "meshbuilding.h"
#include "meshformat.h"
#include "observerzoom.h"
#include "overlay.h"
#include "projshadowmath.h"
#include "renderinterp.h"
#include "spritefx.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "tiberium3d.h"
#include "tibmodelsmath.h"
#include "tsmfile.h"
#include "veins3d.h"
#include "viewdiag.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdio>
#include <cstring>
#include <exception>
#include <future>
#include <memory>
#include <string>
#include <vector>

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE && __has_include(<dxil/vs_tibmodels.sc.bin.h>) && __has_include(<dxil/fs_tibmodels.sc.bin.h>) && __has_include(<dxil/fs_tibmodels_zoom.sc.bin.h>)
#include <dxbc/vs_tibmodels.sc.bin.h>
#include <dxil/vs_tibmodels.sc.bin.h>
#include <spirv/vs_tibmodels.sc.bin.h>
#include <dxbc/fs_tibmodels.sc.bin.h>
#include <dxil/fs_tibmodels.sc.bin.h>
#include <spirv/fs_tibmodels.sc.bin.h>
#include <dxbc/fs_tibmodels_zoom.sc.bin.h>
#include <dxil/fs_tibmodels_zoom.sc.bin.h>
#include <spirv/fs_tibmodels_zoom.sc.bin.h>
#define OPENTS_GPU_TIBMODELS_SHADERS 1
#if __has_include(<dxil/vs_fps_tib.sc.bin.h>) && __has_include(<dxil/fs_fps_tib.sc.bin.h>)
#include <dxbc/vs_fps_tib.sc.bin.h>
#include <dxil/vs_fps_tib.sc.bin.h>
#include <spirv/vs_fps_tib.sc.bin.h>
#include <dxbc/fs_fps_tib.sc.bin.h>
#include <dxil/fs_fps_tib.sc.bin.h>
#include <spirv/fs_fps_tib.sc.bin.h>
#define OPENTS_GPU_FPS_TIB_SHADERS 1
#else
#define OPENTS_GPU_FPS_TIB_SHADERS 0
#endif
#else
#define OPENTS_GPU_TIBMODELS_SHADERS 0
#define OPENTS_GPU_FPS_TIB_SHADERS 0
#endif

#if OPENTS_GPU_TERRAIN
extern bool GpuTerrain_Was_Open(int x, int y);
#endif

namespace TibModels
{
namespace
{
using namespace TibModelsMath;

int const PARAM_ROWS = 29;				// u_meshParams (gpumesh_common.sh).
int const NEWLY_GROWN = 2;				// A cell that was empty in the last picture grows out of the ground up to this stage; a higher one was hidden before.
int const REACH = 48;					// No point of a cell is drawn farther than this from its draw point, steep slopes and shadow included, px.
float const FOG_GLOW = 0.35f;			// As Evaluate_Tiberium_Cluster has them.
float const STORM_GLOW = 0.45f;
float const NIGHT_GLOW = 0.65f;
float const FAINT_SHADOW = 0.06f;		// A painted shadow is never set weaker than 0.05 (GpuSprite_Set_Painted_Shadow): that is none.
int const VEINS = COLOURS;
int const SETS = COLOURS + 1;
int const COLOUR_VARIANTS[SETS] = { 4, 4, 2, Veins3D::PATCHES };
char const * const COLOUR_NAMES[SETS] = { "GREEN", "BLUE", "RED", "VEINS" };
char const * const LEVEL_NAMES[LEVELS] = { "_FAR", "_LO", "" };

struct ModelVertex
{
	float Pos[3];
	float Normal[3];
	float Uv[2];
	float Stage;
	float Top;							// The highest point of all pieces of the stage: how deep they have to sink to be gone.
};

struct PreparedLevel
{
	std::vector<ModelVertex> Verts;
	std::vector<uint32_t> Indices;
	uint32_t Count[STAGES] = {};
};

struct PreparedColour
{
	PreparedLevel Models[Veins3D::PATCHES][LEVELS];
	std::vector<uint8_t> Maps[3];
	int TexW = 0;
	int TexH = 0;
	int AuxW = 0;
	int AuxH = 0;
	bool Mipped = false;
	GpuMeshFormat::TexFormat Format = GpuMeshFormat::TEXFMT_RGBA8;
	bool Whole = false;					// Every variant has a level at least.
	int Files = 0;
};

struct LevelModel
{
	bgfx::VertexBufferHandle Vb = BGFX_INVALID_HANDLE;
	bgfx::IndexBufferHandle Ib = BGFX_INVALID_HANDLE;
	size_t VbBytes = 0u;
	size_t IbBytes = 0u;
	uint32_t Count[STAGES] = {};
};

enum StateType { STATE_NONE, STATE_LOADING, STATE_READY, STATE_UNFIT };

struct ColourModels
{
	StateType State = STATE_NONE;
	LevelModel Models[Veins3D::PATCHES][LEVELS];
	unsigned Have[Veins3D::PATCHES] = {};
	bgfx::TextureHandle Maps[3] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	size_t MapBytes[3] = {};
	bool HasDetail = false;
	float TexSize[2] = {};
	std::future<std::unique_ptr<PreparedColour>> Coming;
};

// i_data0 to i_data3 of vs_tibmodels.sc.
struct CellInstance
{
	float X, Y;							// Tactical px.
	float Z;							// Depth offset of the draw.
	float Stage;						// The stage shown, between two of them on the way.
	float Corner[4];					// TibModelsMath::Corners.
	float Turn;							// Quarter turns.
	float Glow;							// Its own share of the light the crystals give: less under fog.
	float Place;						// Moves the weather's grain from cell to cell.
	float Unused;
	float Light[4] = { 1.0f, 1.0f, 1.0f, 0.0f };	// The ground's, as a share of noon. Only the veins read it.
};
static_assert(sizeof(CellInstance) == 64);

struct ShownCell
{
	uint32_t Key = 0;
	uint8_t Colour = 0;
	bool Seen = false;					// Drawn in the picture after this one as well.
	uint8_t Variant = 0;				// Look_Of and what moves the weather's grain: the same in every picture.
	uint8_t Turn = 0;
	uint8_t Place = 0;
	Growth Way;
};

// The cells of one file and lot of stages, side by side in the instance buffer.
struct Lot
{
	int Colour = 0;
	int Variant = 0;
	int Last = 0;						// The last stage any of them shows.
	uint32_t First = 0;
	uint32_t Count = 0;
};
int const FIRST_VEIN = COLOURS * VARIANTS_MAX * BUCKETS;
int const LOTS = FIRST_VEIN + Veins3D::PATCHES;
static_assert(LOTS <= 256);

ColourModels _Colours[SETS];
bgfx::ProgramHandle _WorldProgram = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _ZoomProgram = BGFX_INVALID_HANDLE;
bgfx::ProgramHandle _FpsProgram = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _Params = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _FpsUniform = BGFX_INVALID_HANDLE;
bgfx::UniformHandle _MapSamplers[3] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
uint8_t const MAP_SLOTS[3] = { 0, 1, 5 };	// Albedo, mask, detail: the slots the models have them in.
bgfx::VertexLayout _VertexLayout;
bgfx::VertexLayout _CellLayout;
bgfx::DynamicVertexBufferHandle _CellBuffer = BGFX_INVALID_HANDLE;
uint32_t _CellRoom = 0;
size_t _CellBufferBytes = 0u;
bool _Ready = false;
bool _Failed = false;

std::vector<CellInstance> _Cells;		// This picture's, in the order they came.
std::vector<uint8_t> _CellLots;
std::vector<ShownCell> _Shown;			// The same cells: what they show. The next picture finds them in _Before.
std::vector<ShownCell> _Before;
std::vector<uint32_t> _BeforeIndex;		// Open addressing over _Before, a place + 1; made in the first picture that needs it.
size_t _BeforeNext = 0;					// The cells come in the same order as long as the view stands still.
Lot _Lots[LOTS];
int _LotCount = 0;

// What holds for all cells of the picture, taken with the first one.
struct PictureState
{
	bool Open = false;
	bool Finished = false;
	double Now = 0.0;
	int ScrollX = 0;					// The view's place: a cell's draw point less Place_On_Map.
	int ScrollY = 0;
	Rect Clip;
	float Light[3] = { 1.0f, 1.0f, 1.0f };
	float Night = 0.0f;
	float Glow = 0.0f;
	GpuSpriteOverlay Over;
	int Order = 0;
	float Box[4] = {};
	float Keys[2] = {};
};
PictureState _Picture;
PictureState _Last;						// Open only when the picture before this one had a field.
int _ScrollOffset[2] = {};				// From the tactical map's own idea of the view's place to ours.


template<class T>
void Release(T & handle)
{
	if (bgfx::isValid(handle)) {
		bgfx::destroy(handle);
	}
	handle = BGFX_INVALID_HANDLE;
}


#if OPENTS_GPU_TIBMODELS_SHADERS
template<size_t A, size_t B, size_t C>
bgfx::ShaderHandle Shader(uint8_t const (&dxbc)[A], uint8_t const (&dxil)[B], uint8_t const (&spv)[C])
{
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D11: return(bgfx::createShader(bgfx::makeRef(dxbc, uint32_t(A))));
		case bgfx::RendererType::Direct3D12: return(bgfx::createShader(bgfx::makeRef(dxil, uint32_t(B))));
		case bgfx::RendererType::Vulkan: return(bgfx::createShader(bgfx::makeRef(spv, uint32_t(C))));
		default: break;
	}
	return BGFX_INVALID_HANDLE;
}


bgfx::ProgramHandle Link(bgfx::ShaderHandle vertex, bgfx::ShaderHandle fragment)
{
	if (bgfx::isValid(vertex) && bgfx::isValid(fragment)) {
		return(bgfx::createProgram(vertex, fragment, true));
	}
	Release(vertex);
	Release(fragment);
	return BGFX_INVALID_HANDLE;
}
#endif


bool Ensure_Ready(void)
{
	if (_Ready || _Failed) {
		return(_Ready);
	}
#if OPENTS_GPU_TIBMODELS_SHADERS
	if (!GpuMesh_Available()) {
		return(false);
	}
	if ((bgfx::getCaps()->supported & BGFX_CAPS_INSTANCING) != 0) {
		_WorldProgram = Link(Shader(vs_tibmodels_dxbc, vs_tibmodels_dxil, vs_tibmodels_spv), Shader(fs_tibmodels_dxbc, fs_tibmodels_dxil, fs_tibmodels_spv));
		_ZoomProgram = Link(Shader(vs_tibmodels_dxbc, vs_tibmodels_dxil, vs_tibmodels_spv), Shader(fs_tibmodels_zoom_dxbc, fs_tibmodels_zoom_dxil, fs_tibmodels_zoom_spv));
	}
	if (!bgfx::isValid(_WorldProgram) || !bgfx::isValid(_ZoomProgram)) {
		Release(_WorldProgram);
		Release(_ZoomProgram);
		_Failed = true;
		DebugString("[TIBMODELS] off: no instancing, or no shaders for this renderer\n");
		return(false);
	}
	_VertexLayout.begin()
		.add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Normal, 3, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 4, bgfx::AttribType::Float)
		.end();
	_CellLayout.begin()
		.add(bgfx::Attrib::TexCoord7, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord6, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord5, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord4, 4, bgfx::AttribType::Float)
		.end();
	_Params = bgfx::createUniform("u_meshParams", bgfx::UniformType::Vec4, PARAM_ROWS);
	_MapSamplers[0] = bgfx::createUniform("s_meshAlbedo", bgfx::UniformType::Sampler);
	_MapSamplers[1] = bgfx::createUniform("s_meshMask", bgfx::UniformType::Sampler);
	_MapSamplers[2] = bgfx::createUniform("s_meshDetail", bgfx::UniformType::Sampler);
#if OPENTS_GPU_FPS_TIB_SHADERS
	_FpsProgram = Link(Shader(vs_fps_tib_dxbc, vs_fps_tib_dxil, vs_fps_tib_spv), Shader(fs_fps_tib_dxbc, fs_fps_tib_dxil, fs_fps_tib_spv));
	if (bgfx::isValid(_FpsProgram)) {
		_FpsUniform = bgfx::createUniform("u_fpsMesh", bgfx::UniformType::Vec4, 4);
	}
#endif
	_Ready = true;
#else
	_Failed = true;
#endif
	return(_Ready);
}


// Where gpumesh.cpp looks for the same files.
bool Read_Model(std::string const & name, std::string const & data_dir, std::vector<uint8_t> & out)
{
	for (char const * root : { "HD\\Tiberium\\", "Data\\HD\\Tiberium\\" }) {
		std::string const path = root + name + ".TSM";
		if (TsmFile::Read_Tsm_File(path.c_str(), out)
			|| (!data_dir.empty() && TsmFile::Read_Tsm_File((data_dir + "\\" + path).c_str(), out))) {
			return(true);
		}
	}
	return(false);
}


// A colour's files read, checked and laid out for the graphics card, away from the main thread. A file without stages counts as missing.
std::unique_ptr<PreparedColour> Prepare(int colour, std::string data_dir)
{
	auto out = std::make_unique<PreparedColour>();
	std::vector<uint8_t> bytes;
	out->Whole = true;
	for (int variant = 0; variant < COLOUR_VARIANTS[colour]; ++variant) {
		bool any = false;
		for (int level = 0; level < LEVELS; ++level) {
			char name[32];
			if (colour == VEINS) {
				if (level == LEVEL_LOW) {
					continue;
				}
				std::snprintf(name, sizeof(name), "VEINS_%02d%s", variant, LEVEL_NAMES[level]);
			} else {
				std::snprintf(name, sizeof(name), "TIB_%s_%02d%s", COLOUR_NAMES[colour], variant + 1, LEVEL_NAMES[level]);
			}
			GpuMeshFormat::Layout lay;
			if (!Read_Model(name, data_dir, bytes) || !GpuMeshFormat::Validate_And_Parse(bytes.data(), bytes.size(), lay)) {
				continue;
			}
			uint32_t const vertex_count = lay.Hdr.VertexCount;
			uint32_t const index_count = lay.Hdr.IndexCount;
			std::vector<GpuMeshFormat::Vertex> raw(vertex_count);
			PreparedLevel & model = out->Models[variant][level];
			model.Indices.resize(index_count);
			std::memcpy(raw.data(), bytes.data() + lay.VertsOffset, size_t(vertex_count) * sizeof(raw[0]));
			std::memcpy(model.Indices.data(), bytes.data() + lay.IndicesOffset, size_t(index_count) * sizeof(uint32_t));
			auto const stage_of = [&](uint32_t i) { return(int(raw[model.Indices[i]].NodeIdx / GpuMeshFormat::NODE_LIGHT)); };
			if (colour == VEINS) {
				// A cord grows along its length, not in groups of triangles.
				model.Count[STAGES - 1] = index_count;
			} else if (!Count_Stages(index_count, stage_of, model.Count)) {
				model = PreparedLevel();
				continue;
			}
			float top[STAGES] = {};
			for (GpuMeshFormat::Vertex const & v : raw) {
				int const stage = std::min(int(v.NodeIdx / GpuMeshFormat::NODE_LIGHT), STAGES - 1);
				top[stage] = std::max(top[stage], v.Pos[2]);
			}
			model.Verts.resize(vertex_count);
			for (uint32_t i = 0; i < vertex_count; ++i) {
				GpuMeshFormat::Vertex const & v = raw[i];
				int const stage = std::min(int(v.NodeIdx / GpuMeshFormat::NODE_LIGHT), STAGES - 1);
				ModelVertex & vertex = model.Verts[i];
				vertex = { { v.Pos[0], v.Pos[1], v.Pos[2] }, { v.Normal[0], v.Normal[1], v.Normal[2] }, { v.Uv[0], v.Uv[1] }, float(stage), top[stage] };
				if (colour == VEINS) {
					// The light byte numbers the vertices across a strand, from one contact edge to the other.
					// The slope shader draws a growing section from its centre, keeping the same instance layout.
					uint32_t const width = (level == LEVEL_FAR) ? 5u : 9u;
					uint32_t const middle = i - i % width + width / 2;
					if (v.NodeIdx / GpuMeshFormat::NODE_LIGHT != i % width || middle >= vertex_count || vertex_count % width != 0) {
						out->Whole = false;
						return(out);
					}
					vertex.Stage = raw[middle].Pos[0];
					vertex.Top = raw[middle].Pos[1];
					// Half the width of the section in the view goes along in the length of the normal.
					GpuMeshFormat::Vertex const & first = raw[i - i % width];
					GpuMeshFormat::Vertex const & last = raw[i - i % width + width - 1];
					float const dx = last.Pos[0] - first.Pos[0];
					float const dy = last.Pos[1] - first.Pos[1];
					float const seen = 0.5f * std::hypot(0.70710678f * (dx + dy), 0.35355339f * (dx - dy));
					float const scale = (1.0f + seen) / std::max(std::hypot(v.Normal[0], v.Normal[1], v.Normal[2]), 0.001f);
					for (float & part : vertex.Normal) {
						part *= scale;
					}
				}
			}
			// All files of a colour wear the same maps: the largest are taken; FLAG_NO_TEX files skip this copy.
			if (lay.MapBytes != 0u && int(lay.Hdr.TexW) > out->TexW) {
				out->TexW = lay.Hdr.TexW;
				out->TexH = lay.Hdr.TexH;
				out->AuxW = lay.AuxW;
				out->AuxH = lay.AuxH;
				out->Mipped = lay.PreMipped;
				out->Format = lay.TexFmt;
				size_t const offsets[3] = { lay.AlbedoOffset, lay.MaskOffset, lay.DetailOffset };
				size_t const sizes[3] = { lay.MapBytes, lay.AuxMapBytes, lay.AuxMapBytes };
				for (int k = 0; k < 3; ++k) {
					uint8_t const * const map = bytes.data() + offsets[k];
					out->Maps[k].assign(map, map + (offsets[k] != 0 ? sizes[k] : 0));
				}
			}
			any = true;
			++out->Files;
		}
		out->Whole = out->Whole && any;
		if (colour == VEINS && (out->Models[variant][LEVEL_FAR].Indices.empty() || out->Models[variant][LEVEL_NEAR].Indices.empty())) {
			out->Whole = false;
		}
	}
	return(out);
}


template<class T>
bgfx::Memory const * Hand_Over(std::vector<T> & data)
{
	std::vector<T> * const kept = new std::vector<T>(std::move(data));
	return(bgfx::makeRef(kept->data(), uint32_t(kept->size() * sizeof(T)), [](void *, void * user) { delete static_cast<std::vector<T> *>(user); }, kept));
}


void Free_Colour(ColourModels & models)
{
	size_t freed = 0u;
	for (auto & variant : models.Models) {
		for (LevelModel & level : variant) {
			freed += level.VbBytes + level.IbBytes;
			level.VbBytes = 0u;
			level.IbBytes = 0u;
			Release(level.Vb);
			Release(level.Ib);
		}
	}
	for (int k = 0; k < 3; ++k) {
		freed += models.MapBytes[k];
		models.MapBytes[k] = 0u;
		Release(models.Maps[k]);
	}
	if (freed != 0u) {
		MemStats::Card[MemStats::MODELS].fetch_sub(int64_t(freed), std::memory_order_relaxed);
	}
	models = ColourModels();
}


void Upload(int colour, PreparedColour & prepared)
{
	ColourModels & models = _Colours[colour];
	bool ok = prepared.Whole;
	size_t bytes = 0;
	for (int variant = 0; ok && variant < COLOUR_VARIANTS[colour]; ++variant) {
		for (int level = 0; level < LEVELS; ++level) {
			PreparedLevel & from = prepared.Models[variant][level];
			if (from.Indices.empty()) {
				continue;
			}
			LevelModel & to = models.Models[variant][level];
			size_t const vb_raw = from.Verts.size() * sizeof(ModelVertex);
			size_t const ib_raw = from.Indices.size() * sizeof(uint32_t);
			std::copy(from.Count, from.Count + STAGES, to.Count);
			to.Vb = bgfx::createVertexBuffer(Hand_Over(from.Verts), _VertexLayout);
			if (bgfx::isValid(to.Vb)) {
				to.VbBytes = GpuMeshFormat::Align_64K(vb_raw);
				MemStats::Card[MemStats::MODELS].fetch_add(int64_t(to.VbBytes), std::memory_order_relaxed);
				bytes += to.VbBytes;
			}
			to.Ib = bgfx::createIndexBuffer(Hand_Over(from.Indices), BGFX_BUFFER_INDEX32);
			if (bgfx::isValid(to.Ib)) {
				to.IbBytes = GpuMeshFormat::Align_64K(ib_raw);
				MemStats::Card[MemStats::MODELS].fetch_add(int64_t(to.IbBytes), std::memory_order_relaxed);
				bytes += to.IbBytes;
			}
			ok = ok && bgfx::isValid(to.Vb) && bgfx::isValid(to.Ib);
			models.Have[variant] |= 1u << level;
		}
	}
	if (ok) {
		static bgfx::TextureFormat::Enum const formats[] = { bgfx::TextureFormat::RGBA8, bgfx::TextureFormat::BC7, bgfx::TextureFormat::BC3, bgfx::TextureFormat::BC1 };
		uint64_t const flags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC;
		for (int k = 0; k < 3; ++k) {
			if (!prepared.Maps[k].empty()) {
				int const mw = (k == 0) ? prepared.TexW : prepared.AuxW;
				int const mh = (k == 0) ? prepared.TexH : prepared.AuxH;
				size_t const raw = prepared.Maps[k].size();
				models.Maps[k] = bgfx::createTexture2D(uint16_t(mw), uint16_t(mh), prepared.Mipped, 1, formats[prepared.Format & 3u], flags, Hand_Over(prepared.Maps[k]));
				if (bgfx::isValid(models.Maps[k])) {
					models.MapBytes[k] = GpuMeshFormat::Align_64K(raw);
					MemStats::Card[MemStats::MODELS].fetch_add(int64_t(models.MapBytes[k]), std::memory_order_relaxed);
					bytes += models.MapBytes[k];
				}
			}
		}
		models.HasDetail = bgfx::isValid(models.Maps[2]);
		models.TexSize[0] = float(prepared.TexW);
		models.TexSize[1] = float(prepared.TexH);
		ok = bgfx::isValid(models.Maps[0]) && bgfx::isValid(models.Maps[1]);
	}
	if (!ok) {
		Free_Colour(models);
		models.State = STATE_UNFIT;
		DebugString("[TIBMODELS] %s: no models with growth stages (%d files have them), drawn as before\n", COLOUR_NAMES[colour], prepared.Files);
		return;
	}
	models.State = STATE_READY;
	DebugString("[TIBMODELS] %s: %d models, maps %dx%d, %.1f MB\n", COLOUR_NAMES[colour], prepared.Files, prepared.TexW, prepared.TexH, double(bytes) / (1024.0 * 1024.0));
}


void Request(int colour)
{
	ColourModels & models = _Colours[colour];
	if (models.State == STATE_NONE) {
		try {
			models.Coming = AsyncDecode::Submit_Future(AsyncDecode::Priority::Normal, Prepare, colour, Data_Directory_Name());
			models.State = STATE_LOADING;
		} catch (std::exception const & fault) {
			DebugString("[TIBMODELS] %s: loading could not start (%s)\n", COLOUR_NAMES[colour], fault.what());
			models.State = STATE_UNFIT;
		}
	}
}


void Take_Loaded(bool wait)
{
	for (int colour = 0; colour < SETS; ++colour) {
		ColourModels & models = _Colours[colour];
		if (models.State != STATE_LOADING || !models.Coming.valid()
			|| (!wait && models.Coming.wait_for(std::chrono::seconds(0)) != std::future_status::ready)) {
			continue;
		}
		try {
			std::unique_ptr<PreparedColour> const prepared = models.Coming.get();
			Upload(colour, *prepared);
		} catch (std::exception const & fault) {
			DebugString("[TIBMODELS] %s: loading failed (%s)\n", COLOUR_NAMES[colour], fault.what());
			Free_Colour(models);
			models.State = STATE_UNFIT;
		}
	}
}


uint32_t Key_Of(Cell const & cell)
{
	return((uint32_t(uint16_t(cell.X)) << 16) | uint16_t(cell.Y));
}


// A cell's draw point in a view whose top left is 0, 0.
Point2D Place_On_Map(CellClass const & cell)
{
	return(Point2D((cell.CellID.X - cell.CellID.Y) * (ISO_TILE_PIXEL_W / 2),
		(cell.CellID.X + cell.CellID.Y) * (ISO_TILE_PIXEL_H / 2) - LEVEL_PIXEL_H_1 * cell.Height));
}


Point2D Tactical_Scroll(CellClass const & cell)
{
	Point2D pixel;
	TacticalMap->Coord_To_Pixel(Coord_Whole(cell.CellID), pixel);
	return(Point2D(pixel.X - (cell.CellID.X - cell.CellID.Y) * (ISO_TILE_PIXEL_W / 2), pixel.Y - (cell.CellID.X + cell.CellID.Y) * (ISO_TILE_PIXEL_H / 2)));
}


void Open_Picture(void)
{
	float const light = std::clamp(IonStormClass::Render_Tiberium_Share(false), 0.0f, 2.0f);
	_Picture.Open = true;
	_Picture.Now = RenderInterp::Game_Seconds();
	GpuSprite_Get_Overlay(_Picture.Over);
	_Picture.Night = std::clamp(_Picture.Over.Night, 0.0f, 1.0f);
	for (int c = 0; c < 3; ++c) {
		_Picture.Light[c] = light * _Picture.Over.SunRgb[c];
	}
	float const night = std::clamp(float(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	_Picture.Glow = (Viewdiag_Effects_Off() & VIEWDIAG_OFF_TIBERIUM_GLOW) ? 0.0f
		: (1.0f + NIGHT_GLOW * night) * (IonStormClass::Is_Ion_Storm_Active() ? STORM_GLOW : 1.0f);
	_Picture.Box[0] = _Picture.Box[1] = _Picture.Keys[0] = 1.0e9f;
	_Picture.Box[2] = _Picture.Box[3] = _Picture.Keys[1] = -1.0e9f;
}


ShownCell * Find_Before(uint32_t key)
{
	if (_BeforeNext < _Before.size() && _Before[_BeforeNext].Key == key) {
		return(&_Before[_BeforeNext++]);
	}
	if (_Before.empty()) {
		return(nullptr);
	}
	if (_BeforeIndex.empty()) {
		size_t room = 64;
		while (room < _Before.size() * 2) {
			room *= 2;
		}
		_BeforeIndex.assign(room, 0u);
		for (size_t i = 0; i < _Before.size(); ++i) {
			size_t at = Mix(_Before[i].Key) & (room - 1);
			while (_BeforeIndex[at] != 0u) {
				at = (at + 1) & (room - 1);
			}
			_BeforeIndex[at] = uint32_t(i + 1);
		}
	}
	size_t const mask = _BeforeIndex.size() - 1;
	for (size_t at = Mix(key) & mask; _BeforeIndex[at] != 0u; at = (at + 1) & mask) {
		size_t const i = _BeforeIndex[at] - 1;
		if (_Before[i].Key == key) {
			_BeforeNext = i + 1;
			return(&_Before[i]);
		}
	}
	return(nullptr);
}


// Did the picture before this one show the ground there, well inside its edges?
bool Was_In_View(Point2D const & place)
{
	if (!_Last.Open) {
		return(false);
	}
	int const x = place.X + _Last.ScrollX;
	int const y = place.Y + _Last.ScrollY;
	return(x >= _Last.Clip.X + ISO_TILE_PIXEL_W && x < _Last.Clip.X + _Last.Clip.Width - ISO_TILE_PIXEL_W
		&& y >= _Last.Clip.Y + ISO_TILE_PIXEL_W && y < _Last.Clip.Y + _Last.Clip.Height - ISO_TILE_PIXEL_W);
}


void Include_Cell(CellInstance const & one)
{
	_Picture.Box[0] = std::min(_Picture.Box[0], one.X);
	_Picture.Box[1] = std::min(_Picture.Box[1], one.Y);
	_Picture.Box[2] = std::max(_Picture.Box[2], one.X);
	_Picture.Box[3] = std::max(_Picture.Box[3], one.Y);
	_Picture.Keys[0] = std::min(_Picture.Keys[0], one.Z - one.Y);
	_Picture.Keys[1] = std::max(_Picture.Keys[1], one.Z - one.Y);
}


void Append(CellClass const & cell, ShownCell const & shows, int x, int y, int z)
{
	_Shown.push_back(shows);
	ShownCell & now = _Shown.back();
	now.Seen = false;
	float const shown = now.Way.At(_Picture.Now);
	int const last = Last_Stage(shown);
	if (last < 0) {
		return;
	}
	CellInstance one;
	one.X = float(x);
	one.Y = float(y);
	one.Z = float(z);
	one.Stage = shown;
	Corners(cell.Ramp, one.Corner);
	one.Turn = float(now.Turn);
	one.Glow = cell.IsFogged ? FOG_GLOW : 1.0f;
	one.Place = float(now.Place);
	one.Unused = 0.0f;
	_Cells.push_back(one);
	_CellLots.push_back(uint8_t((now.Colour * VARIANTS_MAX + now.Variant) * BUCKETS + last / STAGES_PER_BUCKET));
	Include_Cell(one);
}


// The cells side by side by lot, straight into the memory the graphics card takes them from.
void Arrange(void)
{
	uint32_t const count = uint32_t(_Cells.size());
	if (count > _CellRoom) {
		if (_CellBufferBytes != 0u) {
			MemStats::Card[MemStats::MODELS].fetch_sub(int64_t(_CellBufferBytes), std::memory_order_relaxed);
			_CellBufferBytes = 0u;
		}
		Release(_CellBuffer);
		_CellRoom = count + count / 2 + 256;
		_CellBuffer = bgfx::createDynamicVertexBuffer(_CellRoom, _CellLayout);
		if (!bgfx::isValid(_CellBuffer)) {
			_CellRoom = 0;
			return;
		}
		_CellBufferBytes = GpuMeshFormat::Align_64K(size_t(_CellRoom) * sizeof(CellInstance));
		MemStats::Card[MemStats::MODELS].fetch_add(int64_t(_CellBufferBytes), std::memory_order_relaxed);
	}
	uint32_t next[LOTS + 1] = {};
	for (uint8_t const lot : _CellLots) {
		++next[lot + 1];
	}
	for (int i = 0; i < LOTS; ++i) {
		if (next[i + 1] != 0u && i >= FIRST_VEIN) {
			_Lots[_LotCount++] = { VEINS, i - FIRST_VEIN, STAGES - 1, next[i], next[i + 1] };
		} else if (next[i + 1] != 0u) {
			int const file = i / BUCKETS;
			_Lots[_LotCount++] = { file / VARIANTS_MAX, file % VARIANTS_MAX, (i % BUCKETS + 1) * STAGES_PER_BUCKET - 1, next[i], next[i + 1] };
		}
		next[i + 1] += next[i];
	}
	bgfx::Memory const * const memory = bgfx::alloc(count * uint32_t(sizeof(CellInstance)));
	CellInstance * const to = reinterpret_cast<CellInstance *>(memory->data);
	for (uint32_t i = 0; i < count; ++i) {
		to[next[_CellLots[i]]++] = _Cells[i];
	}
	bgfx::update(_CellBuffer, 0, memory);
}


// The rows of u_meshParams that are the field's own (tibmodels_look.sh has the list).
void Fill_Params(ColourModels const & models, PassType pass, float (*params)[4])
{
	GpuSpriteOverlay const & over = _Picture.Over;
	std::copy(_Picture.Light, _Picture.Light + 3, params[2]);
	params[2][3] = _Picture.Night;
	params[7][0] = std::max(params[7][0], float(_Picture.Clip.X));
	params[7][1] = std::max(params[7][1], float(_Picture.Clip.Y));
	params[7][2] = std::min(params[7][2], float(_Picture.Clip.X + _Picture.Clip.Width));
	params[7][3] = std::min(params[7][3], float(_Picture.Clip.Y + _Picture.Clip.Height));
	params[11][0] = models.HasDetail ? 1.0f : 0.0f;
	params[11][1] = models.TexSize[0];
	params[11][2] = models.TexSize[1];
	params[11][3] = 0.0f;
	params[14][3] = 0.0f;
	if (&models == &_Colours[VEINS]) {
		std::copy(over.SunRgb, over.SunRgb + 3, params[2]);	// Each cell brings the ground's light. An ion storm is in it.
		params[3][3] = 1.0f;		// The moon flattens a machine's relief, not the ground's.
		params[13][0] = float(_Picture.ScrollX);
		params[13][1] = float(_Picture.ScrollY);
		params[13][2] = float(_Picture.Now);
		params[13][3] = GpuVeinLook::THROB_SPEED;
		params[14][0] = GpuVeinLook::FLOW_SPEED;
		params[14][1] = GpuVeinLook::PULSE_DEPTH;
		params[14][2] = GpuVeinLook::WITHER_DARKEN;
		params[14][3] = float(std::max(GpuTerrain_Get_World_Supersample(), 1));		// Also the mark of a vein.
	}
	std::fill(params[17], params[17] + 4, 0.0f);
	params[23][2] = _Picture.Glow;
	if (pass == PASS_SHADOW) {
		float dark = 0.0f, stretch = 1.0f, snow_day = 0.0f, way[2];
		GpuSprite_Get_Painted_Shadow(dark, stretch, snow_day);
		Shadow_Way(stretch, ProjShadowMath::DIR_X, ProjShadowMath::DIR_Y, way);
		params[10][0] = dark;
		params[15][0] = way[0];
		params[15][1] = way[1];
	}
	if (over.WxActive) {
		// As GpuMesh_Add_Instance does it: heat dries, and melts the snow.
		float const dry = GpuMeshBuilding::Smoothstep(0.45f, 0.90f, over.WxHeat);
		float const rows[4][4] = {
			{ over.WxWet * (1.0f - dry), over.WxRain, over.WxNoSnow ? 0.0f : over.WxSnow * std::clamp(1.0f - over.WxHeat * 1.5f, 0.0f, 1.0f), over.WxDust },
			{ over.WxAmbient, over.WxClock, over.IonArcLevel, over.IonSeed },
			{ over.WxTint[0], over.WxTint[1], over.WxTint[2], over.IonEdgeLevel },
			{ over.IonSheen[0], over.IonSheen[1], over.IonSheen[2], over.IonSeconds }
		};
		std::memcpy(params[24], rows, sizeof(rows));
	}
}


void Forget_Cells(void)
{
	_Shown.clear();
	_Before.clear();
	_BeforeIndex.clear();
	_BeforeNext = 0;
	_Picture = PictureState();
	_Last = PictureState();
}
}


void Preload(bool const (&colours)[COLOURS])
{
	Forget_Cells();
	if (!Ensure_Ready()) {
		return;
	}
	for (int colour = 0; colour < COLOURS; ++colour) {
		if (colours[colour]) {
			Request(colour);
		}
	}
}


void Flush_Preload(void)
{
	Take_Loaded(true);
}


bool Is_Field(int colour)
{
	return(_Ready && (_Colours[colour].State == STATE_READY || _Colours[colour].State == STATE_LOADING));
}


bool Is_Drawn(int colour)
{
	return(_Picture.Open && _Colours[colour].State == STATE_READY);
}


static void Start_Field(CellClass const & cell, Point2D const & place, int x, int y, Rect const & clip)
{
	if (!_Picture.Open) {
		Open_Picture();
		_Picture.Clip = clip;
		_Picture.ScrollX = x - place.X;
		_Picture.ScrollY = y - place.Y;
		Point2D const scroll = Tactical_Scroll(cell);
		_ScrollOffset[0] = _Picture.ScrollX - scroll.X;
		_ScrollOffset[1] = _Picture.ScrollY - scroll.Y;
	}
}


void Preload_Veins(void)
{
	if (Ensure_Ready()) {
		Request(VEINS);
	}
}


bool Veins_Ready(void)
{
	if (!_Ready && !Ensure_Ready()) {
		return false;
	}
	if (_Colours[VEINS].State == STATE_NONE) {
		Request(VEINS);
	}
	return _Colours[VEINS].State == STATE_READY;
}


void Add_Vein(CellClass const & cell, Point2D point, Rect const & clip, int z, int ramp, int frame, Veins3D::Motion const & motion, float const (&light)[3])
{
	if (!_Picture.Open) {
		Start_Field(cell, Place_On_Map(cell), point.X, point.Y, clip);
	}
	CellInstance one = { float(point.X), float(point.Y), float(z), motion.Growth };
	Corners(ramp, one.Corner);
	// Signed integer part is the lip (0..9) or feeding side (-1..-4).
	// Half the wither fits in the fraction even at full wither.
	float const fraction = 0.5f * motion.Wither;
	one.Turn = motion.Growth < 1.0f ? -float(1 + motion.Feed) - fraction : float(motion.Rim) + fraction;
	one.Glow = motion.Extra;
	one.Place = motion.Flow;
	one.Unused = motion.Agitation;
	std::copy(light, light + 3, one.Light);
	_Cells.push_back(one);
	_CellLots.push_back(uint8_t(FIRST_VEIN + frame));
	Include_Cell(one);
	_Picture.Order = GpuSprite_Record_Count();
}


AnswerType Add(CellClass const & cell, int colour, int x, int y, Rect const & clip, int z)
{
	if (!Ensure_Ready()) {
		return(ANSWER_ABSENT);
	}
	StateType const state = _Colours[colour].State;
	if (state != STATE_READY) {
		if (state == STATE_UNFIT) {
			return(ANSWER_ABSENT);
		}
		Request(colour);
		return(_Colours[colour].State == STATE_UNFIT ? ANSWER_ABSENT : ANSWER_WAITS);
	}
	Point2D const place = Place_On_Map(cell);
	Start_Field(cell, place, x, y, clip);
	int const stage = std::clamp(int(cell.OverlayData), 0, STAGES - 1);
	ShownCell shows;
	ShownCell * const before = Find_Before(Key_Of(cell.CellID));
	if (before != nullptr) {
		before->Seen = true;
		shows = *before;
	} else {
		shows.Key = Key_Of(cell.CellID);
		bool sprout = stage <= NEWLY_GROWN && Was_In_View(place);
#if OPENTS_GPU_TERRAIN
		sprout = sprout && GpuTerrain_Was_Open(cell.CellID.X, cell.CellID.Y);
#endif
		if (!sprout) {
			shows.Way.Set(float(stage));
		}
	}
	if (before == nullptr || before->Colour != colour) {
		Look const look = Look_Of(cell.CellID.X, cell.CellID.Y, COLOUR_VARIANTS[colour]);
		shows.Colour = uint8_t(colour);
		shows.Variant = uint8_t(look.Variant);
		shows.Turn = uint8_t(look.Turn);
		shows.Place = uint8_t(Place_Hash(cell.CellID.Y, cell.CellID.X) & 255u);
	}
	shows.Way.Aim(float(stage), _Picture.Now);
	Append(cell, shows, x, y, z);
	_Picture.Order = GpuSprite_Record_Count();
	return(ANSWER_TAKEN);
}


void Begin_Picture(void)
{
	Take_Loaded(false);
	_Before.swap(_Shown);
	_Shown.clear();
	_BeforeIndex.clear();
	_BeforeNext = 0;
	_Cells.clear();
	_CellLots.clear();
	_LotCount = 0;
	_Last = _Picture;
	_Picture = PictureState();
}


void Finish(void)
{
	if (!_Ready || _Picture.Finished) {
		return;
	}
	_Picture.Finished = true;
	// A cell of the last picture that is missing now has left the view, or it has been emptied and goes under.
	if (_Last.Open && Options.HdArtwork && Tc32_Is_Shown() && GpuTerrain_True_Colour_Frame()) {
		for (ShownCell const & gone : _Before) {
			Cell const at(int(int16_t(gone.Key >> 16)), int(int16_t(gone.Key & 0xffffu)));
			if (gone.Seen || _Colours[gone.Colour].State != STATE_READY || !Map.Is_Valid(at)) {
				continue;
			}
			CellClass const & cell = Map[at];
			if (!Tiberium3D::Is_Cell_Visible(cell) || (cell.Overlay != OVERLAY_NONE && Which_Tiberium_Type(cell.Overlay) >= 0)) {
				continue;
			}
			if (!_Picture.Open) {
				Open_Picture();
				_Picture.Clip = Rect(0, 0, TacticalRect.Width, TacticalRect.Height);
				Point2D const scroll = Tactical_Scroll(cell);
				_Picture.ScrollX = scroll.X + _ScrollOffset[0];
				_Picture.ScrollY = scroll.Y + _ScrollOffset[1];
				_Picture.Order = INT_MAX;
			}
			Point2D const place = Place_On_Map(cell) + Point2D(_Picture.ScrollX, _Picture.ScrollY);
			if (place.X < -REACH || place.Y < -REACH || place.X > TacticalRect.Width + REACH || place.Y > TacticalRect.Height + REACH) {
				continue;
			}
			ShownCell shows = gone;
			shows.Way.Aim(NOTHING, _Picture.Now);
			if (shows.Way.At(_Picture.Now) > NOTHING) {
				Append(cell, shows, place.X, place.Y, -2 - LEVEL_PIXEL_H_1 * cell.Height);
			}
		}
	}
	if (!_Cells.empty()) {
		Arrange();
	}
}


bool Has_Draws(void)
{
	return(_Ready && !_Cells.empty());
}


int Draw_Order(void)
{
	return(_Picture.Order);
}


void Draw_Box(int32_t (&box)[4])
{
	box[0] = int32_t(_Picture.Box[0]) - REACH;
	box[1] = int32_t(_Picture.Box[1]) - REACH;
	box[2] = int32_t(_Picture.Box[2]) + REACH;
	box[3] = int32_t(_Picture.Box[3]) + REACH;
}


void Key_Range(float & low, float & high)
{
	low = float(0x8000) + _Picture.Keys[0] - float(REACH);
	high = float(0x8000) + _Picture.Keys[1] + float(REACH);
}


void Submit(uint16_t view, PassType pass, float (*params)[4], uint64_t state, uint32_t sampling)
{
	if (!Has_Draws()) {
		return;
	}
	if (pass == PASS_SHADOW) {
		float dark = 0.0f, stretch = 1.0f, snow_day = 0.0f;
		GpuSprite_Get_Painted_Shadow(dark, stretch, snow_day);
		if (dark < FAINT_SHADOW) {
			bgfx::discard();
			return;
		}
	}
	/*
	 * The battlefield of one pixel for each of its own shows the far models however near the camera is: the sharp ones are drawn over it.
	 * With more pixels it is the picture itself.
	 */
	bool const coarse = pass == PASS_SHADOW || (pass != PASS_ZOOM && GpuTerrain_Get_World_Supersample() <= 1);
	float const zoom = coarse ? CAMERA_ZOOM_MIN : Camera_Zoom();
	bgfx::ProgramHandle const program = (pass == PASS_ZOOM) ? _ZoomProgram : _WorldProgram;
	uint8_t const keep = BGFX_DISCARD_INDEX_BUFFER | BGFX_DISCARD_VERTEX_STREAMS | BGFX_DISCARD_INSTANCE_DATA;
	bgfx::setState(state);
	int colour = -1;
	float dither = 2.0f;
	for (int half = 0; half < 2; ++half) {
		for (int i = 0; i < _LotCount; ++i) {
			Lot const & lot = _Lots[i];
			ColourModels const & models = _Colours[lot.Colour];
			if (lot.Colour == VEINS && pass == PASS_SHADOW) {
				continue;	// The embedded half of a cord shades its own soil.
			}
			LevelShare shares[2];
			if (half >= Levels_At(zoom, models.Have[lot.Variant], shares)) {
				continue;
			}
			LevelModel const & model = models.Models[lot.Variant][shares[half].Level];
			if (model.Count[lot.Last] == 0u) {
				continue;
			}
			if (colour != lot.Colour || dither != shares[half].Dither) {
				if (colour != lot.Colour) {
					Fill_Params(models, pass, params);
					for (int k = 0; k < 3; ++k) {
						bgfx::setTexture(MAP_SLOTS[k], _MapSamplers[k], bgfx::isValid(models.Maps[k]) ? models.Maps[k] : models.Maps[1], sampling);
					}
				}
				if (pass == PASS_COLOUR && (lot.Colour == VEINS) != (colour == VEINS)) {
					// Strands lie over the ground by the share of a pixel they cover, colour already multiplied. The alpha of the world stays 0, the second target is written as before.
					bgfx::setState(lot.Colour == VEINS ? (state | BGFX_STATE_BLEND_INDEPENDENT
						| BGFX_STATE_BLEND_FUNC_SEPARATE(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA, BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ZERO)) : state,
						BGFX_STATE_BLEND_FUNC_RT_1(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ZERO));
				}
				colour = lot.Colour;
				dither = shares[half].Dither;
				params[16][3] = dither;
				bgfx::setUniform(_Params, params, PARAM_ROWS);
			}
			bgfx::setVertexBuffer(0, model.Vb);
			bgfx::setIndexBuffer(model.Ib, 0, model.Count[lot.Last]);
			bgfx::setInstanceDataBuffer(_CellBuffer, lot.First, lot.Count);
			bgfx::submit(view, program, 0, keep);
		}
	}
	bgfx::discard();
}


void Submit_Fps(uint16_t view, float (*params)[4], float const fps_mesh_u[16], uint32_t sampling)
{
	if (!Has_Draws() || params == nullptr || fps_mesh_u == nullptr
		|| !bgfx::isValid(_FpsProgram) || !bgfx::isValid(_FpsUniform) || !bgfx::isValid(_CellBuffer)) {
		return;
	}
	uint64_t const solid_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS;
	uint64_t const vein_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_DEPTH_TEST_LESS
		| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
	uint8_t const keep = BGFX_DISCARD_INDEX_BUFFER | BGFX_DISCARD_VERTEX_STREAMS | BGFX_DISCARD_INSTANCE_DATA;

	int colour = -1;
	for (int i = 0; i < _LotCount; ++i) {
		Lot const & lot = _Lots[i];
		ColourModels const & models = _Colours[lot.Colour];
		int best_level = -1;
		for (int lv = LEVELS - 1; lv >= 0; --lv) {
			if ((models.Have[lot.Variant] & (1u << lv)) != 0u && models.Models[lot.Variant][lv].Count[lot.Last] != 0u) {
				best_level = lv;
				break;
			}
		}
		if (best_level < 0) {
			continue;
		}
		LevelModel const & model = models.Models[lot.Variant][best_level];
		if (colour != lot.Colour) {
			Fill_Params(models, PASS_COLOUR, params);
			params[16][3] = 0.0f;
			for (int k = 0; k < 3; ++k) {
				bgfx::setTexture(MAP_SLOTS[k], _MapSamplers[k], bgfx::isValid(models.Maps[k]) ? models.Maps[k] : models.Maps[1], sampling);
			}
			bgfx::setUniform(_Params, params, PARAM_ROWS);
			bgfx::setUniform(_FpsUniform, fps_mesh_u, 4);
			bgfx::setState((lot.Colour == VEINS) ? vein_state : solid_state);
			colour = lot.Colour;
		}
		bgfx::setVertexBuffer(0, model.Vb);
		bgfx::setIndexBuffer(model.Ib, 0, model.Count[lot.Last]);
		bgfx::setInstanceDataBuffer(_CellBuffer, lot.First, lot.Count);
		bgfx::submit(view, _FpsProgram, 0, keep);
	}
	bgfx::discard();
}


void Shutdown(void)
{
	Forget_Cells();
	_Cells.clear();
	_CellLots.clear();
	_LotCount = 0;
	_Picture = PictureState();
	for (ColourModels & models : _Colours) {
		if (models.Coming.valid()) {
			models.Coming.wait();
		}
		Free_Colour(models);
	}
	Release(_WorldProgram);
	Release(_ZoomProgram);
	Release(_FpsProgram);
	Release(_Params);
	Release(_FpsUniform);
	for (bgfx::UniformHandle & sampler : _MapSamplers) {
		Release(sampler);
	}
	if (_CellBufferBytes != 0u) {
		MemStats::Card[MemStats::MODELS].fetch_sub(int64_t(_CellBufferBytes), std::memory_order_relaxed);
		_CellBufferBytes = 0u;
	}
	Release(_CellBuffer);
	_CellRoom = 0;
	_Ready = _Failed = false;
}
}
