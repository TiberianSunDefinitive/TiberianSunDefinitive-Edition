/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "gpupost.h"
#include "aa3d.h"
#include "bgfxbackend.h"
#include "bgfxhooks.h"
#include "observerzoom.h"
#include "unitind.h"
#include "zoomdetail.h"
#include "gpurectclamp.h"
#include "sceneview.h"
#include "tibglow.h"
#include "frameprof.h"

#include "gpucfx.h"
#include "dbgprint.h"
#include "transientbuf.h"
#include "devoptions.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "atmosphere.h"
#include "colorlut.h"
#include "ion.h"
#include "skyclouds.h"
#include "renderinterp.h"
#include "ionaurora.h"
#include "stormlight.h"
#include "_rect.h"
#include "_zbuffer.h"
#include "zbuffer.h"

#include <bgfx/bgfx.h>
#include <bx/math.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#pragma warning(push, 0)
#include "../thirdparty/bgfx.cmake/bimg/3rdparty/stb/stb_image.h"
#pragma warning(pop)

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
#include "dxbc/vs_shroud.sc.bin.h"
#include "dxil/vs_shroud.sc.bin.h"
#include "spirv/vs_shroud.sc.bin.h"
#include "dxbc/fs_shroud.sc.bin.h"
#include "dxil/fs_shroud.sc.bin.h"
#include "spirv/fs_shroud.sc.bin.h"
#include "dxbc/fs_wscale.sc.bin.h"
#include "dxil/fs_wscale.sc.bin.h"
#include "spirv/fs_wscale.sc.bin.h"
#include "dxbc/fs_ws_xbr.sc.bin.h"
#include "dxil/fs_ws_xbr.sc.bin.h"
#include "spirv/fs_ws_xbr.sc.bin.h"
#include "dxbc/fs_ws_xbrz.sc.bin.h"
#include "dxil/fs_ws_xbrz.sc.bin.h"
#include "spirv/fs_ws_xbrz.sc.bin.h"
#include "dxbc/fs_ws_hqx.sc.bin.h"
#include "dxil/fs_ws_hqx.sc.bin.h"
#include "spirv/fs_ws_hqx.sc.bin.h"
#include "dxbc/fs_present_sharp.sc.bin.h"
#include "dxil/fs_present_sharp.sc.bin.h"
#include "spirv/fs_present_sharp.sc.bin.h"
#include "dxbc/fs_unitoutline.sc.bin.h"
#include "dxil/fs_unitoutline.sc.bin.h"
#include "spirv/fs_unitoutline.sc.bin.h"
#include "dxbc/fs_present_hdr10.sc.bin.h"
#include "dxil/fs_present_hdr10.sc.bin.h"
#include "spirv/fs_present_hdr10.sc.bin.h"
#include "dxbc/fs_clip_nv12.sc.bin.h"
#include "dxil/fs_clip_nv12.sc.bin.h"
#include "spirv/fs_clip_nv12.sc.bin.h"
#include "dxbc/vs_glow.sc.bin.h"
#include "dxbc/fs_glow.sc.bin.h"
#include "dxbc/vs_haze.sc.bin.h"
#include "dxbc/fs_haze_splat.sc.bin.h"
#include "dxbc/fs_haze_resolve.sc.bin.h"
#include "dxil/vs_glow.sc.bin.h"
#include "dxil/fs_glow.sc.bin.h"
#include "dxil/vs_haze.sc.bin.h"
#include "dxil/fs_haze_splat.sc.bin.h"
#include "dxil/fs_haze_resolve.sc.bin.h"
#include "spirv/vs_glow.sc.bin.h"
#include "spirv/fs_glow.sc.bin.h"
#include "spirv/vs_haze.sc.bin.h"
#include "spirv/fs_haze_splat.sc.bin.h"
#include "spirv/fs_haze_resolve.sc.bin.h"
#include "dxbc/fs_weather.sc.bin.h"
#include "dxil/fs_weather.sc.bin.h"
#include "spirv/fs_weather.sc.bin.h"
#if __has_include(<dxbc/fs_weather_bank.sc.bin.h>)
#include "dxbc/fs_weather_bank.sc.bin.h"
#include "dxil/fs_weather_bank.sc.bin.h"
#include "spirv/fs_weather_bank.sc.bin.h"
#define OPENTS_GPU_WEATHER_BANK_SHADER 1
#else
#define OPENTS_GPU_WEATHER_BANK_SHADER 0
#endif
#include "dxbc/fs_overlaykey.sc.bin.h"
#include "dxil/fs_overlaykey.sc.bin.h"
#include "spirv/fs_overlaykey.sc.bin.h"
#include "dxbc/fs_uirestore.sc.bin.h"
#include "dxil/fs_uirestore.sc.bin.h"
#include "spirv/fs_uirestore.sc.bin.h"
#include "dxbc/vs_worldfx.sc.bin.h"
#include "dxil/vs_worldfx.sc.bin.h"
#include "spirv/vs_worldfx.sc.bin.h"
#include "dxbc/fs_worldfx.sc.bin.h"
#include "dxil/fs_worldfx.sc.bin.h"
#include "spirv/fs_worldfx.sc.bin.h"
#include "dxbc/fs_worldfx_map.sc.bin.h"
#include "dxil/fs_worldfx_map.sc.bin.h"
#include "spirv/fs_worldfx_map.sc.bin.h"
#include "dxbc/fs_worldfx_scene.sc.bin.h"
#include "dxil/fs_worldfx_scene.sc.bin.h"
#include "spirv/fs_worldfx_scene.sc.bin.h"
#if __has_include(<dxbc/fs_worldfx_mutant.sc.bin.h>) && __has_include(<dxbc/fs_worldfx_mutant_field.sc.bin.h>)
#include "dxbc/fs_worldfx_mutant.sc.bin.h"
#include "dxil/fs_worldfx_mutant.sc.bin.h"
#include "spirv/fs_worldfx_mutant.sc.bin.h"
#include "dxbc/fs_worldfx_mutant_field.sc.bin.h"
#include "dxil/fs_worldfx_mutant_field.sc.bin.h"
#include "spirv/fs_worldfx_mutant_field.sc.bin.h"
#define OPENTS_GPU_WORLDFX_MUTANT_SHADER 1
#else
#define OPENTS_GPU_WORLDFX_MUTANT_SHADER 0
#endif
#if __has_include(<dxbc/fs_aa_fxaa.sc.bin.h>) \
	&& __has_include(<dxil/fs_aa_fxaa.sc.bin.h>) \
	&& __has_include(<spirv/fs_aa_fxaa.sc.bin.h>)
#include "dxbc/fs_aa_fxaa.sc.bin.h"
#include "dxil/fs_aa_fxaa.sc.bin.h"
#include "spirv/fs_aa_fxaa.sc.bin.h"
#define OPENTS_GPU_AA_FXAA_SHADER 1
#else
#define OPENTS_GPU_AA_FXAA_SHADER 0
#endif
#if __has_include(<dxbc/fs_aa_smaa_edge.sc.bin.h>) \
	&& __has_include(<dxil/fs_aa_smaa_edge.sc.bin.h>) \
	&& __has_include(<spirv/fs_aa_smaa_edge.sc.bin.h>) \
	&& __has_include(<dxbc/fs_aa_smaa_blend.sc.bin.h>) \
	&& __has_include(<dxil/fs_aa_smaa_blend.sc.bin.h>) \
	&& __has_include(<spirv/fs_aa_smaa_blend.sc.bin.h>)
#include "dxbc/fs_aa_smaa_edge.sc.bin.h"
#include "dxil/fs_aa_smaa_edge.sc.bin.h"
#include "spirv/fs_aa_smaa_edge.sc.bin.h"
#include "dxbc/fs_aa_smaa_blend.sc.bin.h"
#include "dxil/fs_aa_smaa_blend.sc.bin.h"
#include "spirv/fs_aa_smaa_blend.sc.bin.h"
#define OPENTS_GPU_AA_SMAA_SHADER 1
#else
#define OPENTS_GPU_AA_SMAA_SHADER 0
#endif
#else
#define OPENTS_GPU_WEATHER_BANK_SHADER 0
#define OPENTS_GPU_WORLDFX_MUTANT_SHADER 0
#define OPENTS_GPU_AA_FXAA_SHADER 0
#define OPENTS_GPU_AA_SMAA_SHADER 0
#endif
#include "worldfilter.h"
#include "wshqxlut.h"

namespace {

struct PostVertex {
	float X, Y;
	float U0, V0;
	float T0, T1, T2, T3;
	float R, G, B, A;
};

static bgfx::VertexLayout _Layout;
static bgfx::ProgramHandle _GlowProg = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _HazeSplatProg = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _HazeResolveProg = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HazeSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HazeParams0 = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HazeParams1 = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HazeParams2 = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HazeParams3 = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HazeParams4 = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HazeParams5 = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HazeParams6 = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HazeWorld = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HazeGeomSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HazeDepthSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _HazeDepthParams = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _HazeDepthDummy = BGFX_INVALID_HANDLE;
static uint16_t _HazeGeom = bgfx::kInvalidHandle;	// The world's G-buffer (GpuPost_Set_Haze_World), whose crystals the haze spares,
static uint16_t _HazeDepth = bgfx::kInvalidHandle;	// the world depth target for 2.5D foreground skyscraper occlusion,
static float _HazeDepthBias = 0.0f;
static float _HazeWorldRect[4] = {};				// and the frame's part it covers: x, y, 1 / w, 1 / h.
static bgfx::FrameBufferHandle _HazeTarget = BGFX_INVALID_HANDLE;

static int _HazeTexW = 0;
static int _HazeTexH = 0;
static bool _Initialized = false;
static bool _ProgramsReady = false;
static bool _Enabled = true;

static int _ClipX = 0;
static int _ClipY = 0;
static int _ClipW = 0;
static int _ClipH = 0;
static int _FreshPresents = 0;
static bool _Held = false;
static float _Brightness = 1.0f;

static std::vector<GpuGlow> _Glows;
static GpuHazeParams _HazeParams = {};
static std::vector<GpuHazeSource> _HazeSources;

/*
 * Weather layer state (GpuPost_Set_Weather). Lapses after a few presents unless refreshed,
 * held with the other overlays while the in-game menus are up.
 */
static bgfx::ProgramHandle _WeatherProg = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _WeatherBankProg = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _UnitOutlineProg = BGFX_INVALID_HANDLE;	// The line round selected units (bgfxbackend.cpp Submit_Unit_Outline).
static bgfx::ProgramHandle _PresentSharpProg = BGFX_INVALID_HANDLE;	// Sharp bilinear present (bgfxbackend.cpp draws with it).
static bgfx::ProgramHandle _PresentHdr10Prog = BGFX_INVALID_HANDLE;	// HDR10 encode of the finished frame (bgfxbackend.cpp draws with it).
static bgfx::ProgramHandle _ClipNv12Prog = BGFX_INVALID_HANDLE;		// Packed NV12 downscale for video clip recording (bgfxbackend.cpp).

// 3D Anti-Aliasing & FidelityFX CAS world pass (aa3d.h, fs_aa_fxaa.sc, fs_aa_smaa_edge.sc, fs_aa_smaa_blend.sc).
struct AaVertex {
	float X, Y;
	float U, V;
	uint32_t Color;
};
static bgfx::VertexLayout _AaLayout;
static bgfx::ProgramHandle _AaFxaaProg = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _AaSmaaEdgeProg = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _AaSmaaBlendProg = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _AaTexSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _AaEdgeSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _AaParams0 = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _AaParams1 = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _AaInputTex = BGFX_INVALID_HANDLE;
static bgfx::FrameBufferHandle _AaInputFb = BGFX_INVALID_HANDLE;
static bgfx::FrameBufferHandle _AaEdgeFb = BGFX_INVALID_HANDLE;
static int _AaInputW = 0;
static int _AaInputH = 0;
static int _AaEdgeW = 0;
static int _AaEdgeH = 0;
static bool _InterfaceAlpha = false;	// HDR10 output: the CPU overlay also writes its coverage into the scene's alpha.
// HDR10 with highlights raised: the lightning flashes (the storm's multiplying quad, the sky flash quads of an atmosphere
// event) are held back by GpuPost_Submit_Weather and drawn by GpuPost_Submit_Flash after the backend has copied the scene.
static bool _FlashDeferred = false;
static std::vector<PostVertex> _FlashSky;		// Sky flash quads (additive), scaled as drawn.
static std::vector<PostVertex> _FlashStorm;		// The storm flash quad (dst * (1 + gain)).
static std::vector<PostVertex> _FlashKeep;		// The rest of the additive layer, drawn in place.
static std::vector<GpuPostRect> _FlashPieces;
static bgfx::ProgramHandle _ShroudProg = BGFX_INVALID_HANDLE;	// Soft shroud overlay (bgfxbackend.cpp draws with it).
static bool _WeatherReady = false;
static bgfx::ProgramHandle _WorldScaleProg = BGFX_INVALID_HANDLE;	// The camera zoom's world filter (bgfxbackend.cpp Submit_World_Filter).
static bgfx::ProgramHandle _WorldScaleFamilyProg[WorldFilter::FAMILY_COUNT] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };	// Its experimental scalers by family (index 0 unused: _WorldScaleProg).
static bgfx::TextureHandle _WorldScaleHqxLut[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };	// HQ2x, HQ4x look-up tables (wshqxlut.h).
static bool _OverlayCoverage = false;	// A world filter runs: the interface overlay writes its coverage into the scene's alpha.
static std::vector<PostVertex> _WxVerts[GPU_WEATHER_LAYERS];
static GpuWeatherFrame _Wx = {};
static int _WxFresh = 0;
static bool _WxHeld = false;
// GPU world view weather occlusion (GpuPost_Set_Weather_Depth): the world depth texture, or a
// 1 x 1 white R8 stand-in with the test off.
static bgfx::UniformHandle _WxDepthSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _WxDepthParams = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _WxDepthDummy = BGFX_INVALID_HANDLE;
static uint16_t _WxDepthIdx = bgfx::kInvalidHandle;
static float _WxDepthUniform[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

/*
 * GPU world view, CPU overlay layer (Stage 5 slice 2). The keyed frame program draws the CPU
 * composite over the world target without its key pixels; the overlay primitives (lines and
 * translucent fills the CPU would have blended into the composite) and the ground glows are
 * collected per rendered frame in tactical-view pixels and drawn again on every present until
 * the next frame replaces them, like the composite they belong to.
 */
static bgfx::ProgramHandle _KeyProg = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _KeySampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _KeyParams = BGFX_INVALID_HANDLE;
static std::vector<PostVertex> _OvVerts[GPU_WEATHER_LAYERS];
static std::vector<PostVertex> _ZoneVerts;
static std::vector<GpuGlow> _GroundGlows;

/*
 * Interface protection on the normal display path (GpuPost_Submit_Ui_Restore): puts the frame
 * texture's own pixels back where the interface mask is set, after every weather operation.
 */
static bgfx::ProgramHandle _RestoreProg = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _RestoreFrameSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _RestoreMaskSampler = BGFX_INVALID_HANDLE;

/*
 * GPU world view effects (GpuPost_Fx_*): one ordered quad list per destination, with a state
 * code per quad (blend in the low two bits, GPU_FX_CODE_DEPTH when tested). The ground and world
 * lists are drawn once per sprite pass (into the world target, in the sprite view), the light
 * list on every present like the overlay.
 */
static bgfx::ProgramHandle _FxProg = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _FxLightDepthSampler = BGFX_INVALID_HANDLE;	// LIGHT list: shader depth test (fs_worldfx).
static bgfx::UniformHandle _FxLightParams = BGFX_INVALID_HANDLE;
static uint16_t _FxLightDepthIdx = bgfx::kInvalidHandle;
static float _FxLightUniform[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
static std::vector<PostVertex> _FxVerts[GPU_FX_LISTS];
static std::vector<uint8_t> _FxCodes[GPU_FX_LISTS];
static bool _FxWorldPending = false;
static uint16_t _FxWorldView = 0;
static unsigned _FxSerial = 1;
static const uint8_t GPU_FX_CODE_DEPTH = 4;
static const uint8_t GPU_FX_CODE_MAP = 8;			// Drawn by the map program (fs_worldfx_map).
static const uint8_t GPU_FX_CODE_DISPLACE = 16;		// Map kind 1: replaces the pixel from the scene copy.
static const uint8_t GPU_FX_CODE_MAP_BLAST = 32;	// Map atlas: the ion blast maps (else the spot light ramps).

/*
 * The CPU's own 8-bit effect maps (spot light ramps, ion blast displacement), uploaded once as
 * R8 atlases when first used, and the scene copy the displacement reads: a copy of the world
 * target's terrain, made by a blit at the start of the sprite view (so before any sprite), only
 * on frames that draw a displacement, released after a while without one.
 */
static bgfx::ProgramHandle _FxMapProg = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _FxMapSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _FxSceneSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _FxMapParams = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _FxMapTex[GPU_FX_MAPS] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
static int _FxMapW[GPU_FX_MAPS] = { 0, 0 };
static int _FxMapH[GPU_FX_MAPS] = { 0, 0 };
static bgfx::TextureHandle _FxCopy = BGFX_INVALID_HANDLE;
static int _FxCopyW = 0;
static int _FxCopyH = 0;
static int _FxCopySs = 1;	// Its texels per world pixel, each way (HD art under the camera zoom).
static bool _FxCopyReady = false;
static int _FxCopyIdle = 0;

/*
 * Scene list (GpuPost_Fx_Scene_*): effects that read the picture after the sprites (sonic and
 * laser waves, optical camouflage). Drawn on the scene target in the backend's world view, right
 * after the world target and before the grade, from a copy of the world target taken there by a
 * blit (bgfx runs a view's blits before its draws, after every earlier view: so after the sprites
 * and the world list). Depth is tested in the shader against the world depth target. Only on
 * frames with such an effect; the copy is released after a while without one. The wave lookup
 * tables are uploaded once as an R16 texture.
 */
static bgfx::ProgramHandle _FxSceneProg = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _FxSceneMutantProg = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _FxSceneMutantFieldProg = BGFX_INVALID_HANDLE;
static bgfx::FrameBufferHandle _FxMutantFb = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _FxMutantTex = BGFX_INVALID_HANDLE;
static int _FxMutantW = 0;
static int _FxMutantH = 0;
static bgfx::UniformHandle _FxDepthSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _FxTableSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _FxViewParams = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _FxCopyParams = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _FxTableParams = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _FxAtlasSampler = BGFX_INVALID_HANDLE;	// Stealth: the 8-bit sprite atlas (silhouettes).
static bgfx::UniformHandle _FxWorldSampler = BGFX_INVALID_HANDLE;	// World alpha: unit coverage for grading and building cloaks.
static bgfx::UniformHandle _FxGeomSampler = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _FxGeomDummy = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _FxCloakParams = BGFX_INVALID_HANDLE;	// GpuCloakLook, two vec4.
static bgfx::UniformHandle _FxGroupParams = BGFX_INVALID_HANDLE;	// Building silhouette: u_fxGroup, 33 vec4.
static constexpr int GPU_FX_GROUP_VEC4 = 1 + 2 * GPU_CLOAK_GROUP_MEMBERS;
/// A building's silhouette refraction (GpuPost_Fx_Scene_Cloak_Group), drawn by its own submit.
struct FxCloakGroup
{
	float X0, Y0, X1, Y1;					// Quad (the members' drawn parts plus the halo), view pixels.
	float Params[4];						// Phase, strength, sweep, edge (0..1).
	float Uniforms[GPU_FX_GROUP_VEC4 * 4];	// [0] top row, image height, member count; then two vec4 a member.
};
static std::vector<FxCloakGroup> _FxCloakGroups;
static constexpr int FX_ATMOS_VEC4 = 24;						// As fs_worldfx_scene.sc declares u_fxAtmos.
static bgfx::UniformHandle _FxAtmosParams = BGFX_INVALID_HANDLE;	// GpuAtmosphere: u_fxAtmos, FX_ATMOS_VEC4 of them.
static GpuAtmosphere _FxAtmos;
static bool _FxAtmosOn = false;
static bgfx::UniformHandle _FxLutSampler = BGFX_INVALID_HANDLE;	// 256x16 RGBA8 3D colour-grading LUT strip (s_fxLut).
static bgfx::TextureHandle _FxLutTex = BGFX_INVALID_HANDLE;
static int _FxLutKey = 0;
static bgfx::UniformHandle _FxMutantParams = BGFX_INVALID_HANDLE;	// The Mutated light (mutatedlook.h): u_fxMutant, twelve vec4.
static bgfx::UniformHandle _FxAirSampler = BGFX_INVALID_HANDLE;		// The fliers' depth (s_fxAir).
static bool _FxSceneWantsAir = false;								// A shimmer of this frame's list is a flier's.
static bgfx::UniformHandle _FxMutantSampler = BGFX_INVALID_HANDLE;	// Quarter-res Mutated light field (s_fxMutant).
static float _FxMutant[GPU_MUTANT_VEC4 * 4] = {};
static bool _FxMutantOn = false;
static bgfx::UniformHandle _FxGroundParams = BGFX_INVALID_HANDLE;	// Ground light of Temperate and Desert (atmosdemo.h): u_fxGround.
static float _FxGround[GPU_GROUND_VEC4 * 4] = {};
static bool _FxGroundOn = false;
static bool _FxMapClipOn = false;
static int _FxMapClip[4] = { 0, 0, 0, 0 };
static std::vector<PostVertex> _FxSceneVerts;
static std::vector<uint8_t> _FxSceneCodes;		// 0 replace, 1 gain, 2 replace by the silhouettes of 3D vehicles (GpuPost_Set_Mesh_Cloaks).
static std::vector<GpuMeshCloak> _FxMeshCloaks;	// Of the recorded frame, set as its pictures are drawn; a present that shows the same world again takes them once more.
static uint16_t _FxMeshCloakTex = bgfx::kInvalidHandle;
static float _FxMeshCloakShare = 0.0f;
static bgfx::TextureHandle _FxPostCopy = BGFX_INVALID_HANDLE;
static int _FxPostCopyW = 0;
static int _FxPostCopyH = 0;
static int _FxPostCopyIdle = 0;
static uint16_t _FxSceneSourceIdx = bgfx::kInvalidHandle;
static int _FxSceneSourceW = 0;
static int _FxSceneSourceH = 0;
static bgfx::TextureHandle _FxWaveTable = BGFX_INVALID_HANDLE;
static int _FxWaveTableW = 0;
static int _FxWaveTableH = 0;

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
static bgfx::ShaderHandle Load_Embedded_Shader(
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
	bgfx::ShaderHandle sh = bgfx::createShader(bgfx::makeRef(data, size));
	return sh;
}
#endif

static void Destroy_Haze_Target(void)
{
	if (bgfx::isValid(_HazeTarget)) {
		bgfx::TextureHandle const tex = bgfx::getTexture(_HazeTarget);
		if (bgfx::isValid(tex)) {
			g_bgfxHooks.Pre_Free_Texture(tex.idx);
		}
		bgfx::destroy(_HazeTarget);
		_HazeTarget = BGFX_INVALID_HANDLE;
	}
	_HazeTexW = 0;
	_HazeTexH = 0;
}

static void Destroy_Aa_Edge_Target(void)
{
	if (bgfx::isValid(_AaEdgeFb)) {
		bgfx::TextureHandle const tex = bgfx::getTexture(_AaEdgeFb);
		if (bgfx::isValid(tex)) {
			g_bgfxHooks.Pre_Free_Texture(tex.idx);
		}
		bgfx::destroy(_AaEdgeFb);
		_AaEdgeFb = BGFX_INVALID_HANDLE;
	}
	_AaEdgeW = 0;
	_AaEdgeH = 0;
}

static void Destroy_Aa_Input_Target(void)
{
	if (bgfx::isValid(_AaInputFb)) {
		bgfx::destroy(_AaInputFb);
		_AaInputFb = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_AaInputTex)) {
		g_bgfxHooks.Pre_Free_Texture(_AaInputTex.idx);
		bgfx::destroy(_AaInputTex);
		_AaInputTex = BGFX_INVALID_HANDLE;
	}
	_AaInputW = 0;
	_AaInputH = 0;
}

static void Destroy_Aa_Targets(void)
{
	Destroy_Aa_Edge_Target();
	Destroy_Aa_Input_Target();
}

static bool Ensure_Aa_Input_Tex(int w, int h)
{
	if (w <= 0 || h <= 0) {
		return false;
	}
	int const limit = int(bgfx::getCaps()->limits.maxTextureSize);
	if (w > limit || h > limit) {
		return false;
	}
	if (bgfx::isValid(_AaInputFb) && bgfx::isValid(_AaInputTex) && _AaInputW == w && _AaInputH == h) {
		return true;
	}
	Destroy_Aa_Input_Target();
	_AaInputTex = bgfx::createTexture2D(
		uint16_t(w), uint16_t(h), false, 1, bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!bgfx::isValid(_AaInputTex)) {
		DebugString("GpuPost AA3D: failed to create %dx%d input copy texture\n", w, h);
		return false;
	}
	_AaInputFb = bgfx::createFrameBuffer(1, &_AaInputTex, false);
	if (!bgfx::isValid(_AaInputFb)) {
		bgfx::destroy(_AaInputTex);
		_AaInputTex = BGFX_INVALID_HANDLE;
		DebugString("GpuPost AA3D: failed to create %dx%d input copy framebuffer\n", w, h);
		return false;
	}
	_AaInputW = w;
	_AaInputH = h;
	return true;
}

static bool Ensure_Aa_Edge_Target(int w, int h)
{
	if (w <= 0 || h <= 0) {
		return false;
	}
	int const limit = int(bgfx::getCaps()->limits.maxTextureSize);
	if (w > limit || h > limit) {
		return false;
	}
	if (bgfx::isValid(_AaEdgeFb) && _AaEdgeW == w && _AaEdgeH == h) {
		return true;
	}
	Destroy_Aa_Edge_Target();
	uint64_t const flags = BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	bgfx::TextureFormat::Enum const fmt = bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT)
		? bgfx::TextureFormat::RGBA8
		: bgfx::TextureFormat::BGRA8;
	_AaEdgeFb = bgfx::createFrameBuffer(uint16_t(w), uint16_t(h), fmt, flags);
	if (!bgfx::isValid(_AaEdgeFb)) {
		DebugString("GpuPost AA3D: failed to create %dx%d SMAA edge RT\n", w, h);
		return false;
	}
	_AaEdgeW = w;
	_AaEdgeH = h;
	return true;
}

static bool Ensure_Haze_Target(int w, int h)
{
	if (w <= 0 || h <= 0) {
		return false;
	}
	int const limit = int(bgfx::getCaps()->limits.maxTextureSize);
	if (w > limit || h > limit) return false;
	w = std::min(limit, (w + 63) & ~63);
	h = std::min(limit, (h + 63) & ~63);
	bool const shrink = 3 * w <= 2 * _HazeTexW || 3 * h <= 2 * _HazeTexH;
	if (!shrink && bgfx::isValid(_HazeTarget) && _HazeTexW >= w && _HazeTexH >= h) {
		return true;
	}
	if (!shrink) {
		w = std::max(_HazeTexW, w);
		h = std::max(_HazeTexH, h);
	}
	Destroy_Haze_Target();
	if (!bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RGBA16F, BGFX_TEXTURE_RT)) {
		return false;
	}
	uint64_t const flags = BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;	// Filtered: the resolve reads it at each step of its march.
	_HazeTarget = bgfx::createFrameBuffer(uint16_t(w), uint16_t(h), bgfx::TextureFormat::RGBA16F, flags);
	if (!bgfx::isValid(_HazeTarget)) {
		return false;
	}
	_HazeTexW = w;
	_HazeTexH = h;
	return true;
}

static void Set_View_Ortho(bgfx::ViewId view_id, int width, int height, SceneGrid const * grid = nullptr)
{
	float view[16];
	float proj[16];
	Grid_View_Matrix(grid != nullptr ? *grid : SceneGrid(), view);
	bx::mtxOrtho(proj, 0.0f, float(width), float(height), 0.0f, 0.0f, 1.0f, 0.0f, bgfx::getCaps()->homogeneousDepth);
	bgfx::setViewTransform(view_id, view, proj);
}

static void Submit_Quad_Batch(
	bgfx::ViewId view_id,
	bgfx::ProgramHandle prog,
	uint64_t state,
	PostVertex const * verts,
	int quad_count,
	bool bind_haze_texture)
{
	int offset = 0;
	while (offset < quad_count) {
		int const want = std::min(quad_count - offset, TransientBuf::MAX_QUADS_PER_BATCH);
		uint32_t const max_v = TransientBuf::Avail_Vertices(uint32_t(want) * 4u, _Layout);
		uint32_t const max_i = TransientBuf::Avail_Indices(uint32_t(want) * 6u);
		int const batch = int(std::min<uint32_t>(max_v / 4u, max_i / 6u));
		if (batch <= 0) {
			break;
		}

		bgfx::TransientVertexBuffer tvb;
		bgfx::TransientIndexBuffer tib;
		bgfx::allocTransientVertexBuffer(&tvb, uint32_t(batch) * 4u, _Layout);
		bgfx::allocTransientIndexBuffer(&tib, uint32_t(batch) * 6u);

		std::memcpy(tvb.data, verts + size_t(offset) * 4u, size_t(batch) * 4u * sizeof(PostVertex));
		uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
		for (int i = 0; i < batch; ++i) {
			uint16_t const base = uint16_t(i * 4);
			idx[i * 6 + 0] = uint16_t(base + 0);
			idx[i * 6 + 1] = uint16_t(base + 1);
			idx[i * 6 + 2] = uint16_t(base + 2);
			idx[i * 6 + 3] = uint16_t(base + 0);
			idx[i * 6 + 4] = uint16_t(base + 2);
			idx[i * 6 + 5] = uint16_t(base + 3);
		}

		if (bind_haze_texture) {
			bgfx::TextureHandle tex = bgfx::getTexture(_HazeTarget);
			bgfx::setTexture(0, _HazeSampler, tex);
			uint32_t const point_clamp = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
			bgfx::TextureHandle const dummy = bgfx::isValid(_HazeDepthDummy) ? _HazeDepthDummy : tex;
			if (bgfx::isValid(_HazeGeomSampler)) {
				bgfx::TextureHandle const geom = { _HazeGeom };
				bgfx::setTexture(1, _HazeGeomSampler, bgfx::isValid(geom) ? geom : dummy, point_clamp);
			}
			if (bgfx::isValid(_HazeDepthSampler)) {
				bgfx::TextureHandle const depth = { _HazeDepth };
				bgfx::setTexture(2, _HazeDepthSampler, bgfx::isValid(depth) ? depth : dummy, point_clamp);
			}
		}
		bgfx::setVertexBuffer(0, &tvb);
		bgfx::setIndexBuffer(&tib);
		bgfx::setState(state);
		bgfx::submit(view_id, prog);

		offset += batch;
	}
}

static void Append_Quad(
	std::vector<PostVertex> & out,
	float x0, float y0, float x1, float y1,
	float u0, float v0, float u1, float v1,
	float t0, float t1, float t2, float t3,
	float r, float g, float b, float a)
{
	out.push_back(PostVertex{ x0, y0, u0, v0, t0, t1, t2, t3, r, g, b, a });
	out.push_back(PostVertex{ x1, y0, u1, v0, t0, t1, t2, t3, r, g, b, a });
	out.push_back(PostVertex{ x1, y1, u1, v1, t0, t1, t2, t3, r, g, b, a });
	out.push_back(PostVertex{ x0, y1, u0, v1, t0, t1, t2, t3, r, g, b, a });
}

/*
 * The experimental scalers of the camera zoom (worldfilter.h Family): xBR, xBRZ and HQx programs on
 * vs_shroud, and the HQ2x / HQ4x look-up tables decoded from wshqxlut.h. A program or table that
 * cannot be made leaves its filter drawing as Off (GpuPost_Get_World_Scale_Program says no).
 */
#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
static void Init_World_Scale_Families(void)
{
	struct FamilyShader { uint8_t const * Dxbc; uint32_t DxbcSize; uint8_t const * Dxil; uint32_t DxilSize; uint8_t const * Spv; uint32_t SpvSize; };
	FamilyShader const shaders[WorldFilter::FAMILY_COUNT] = {
		{ nullptr, 0, nullptr, 0, nullptr, 0 },
		{ fs_ws_xbr_dxbc, sizeof(fs_ws_xbr_dxbc), fs_ws_xbr_dxil, sizeof(fs_ws_xbr_dxil), fs_ws_xbr_spv, sizeof(fs_ws_xbr_spv) },
		{ fs_ws_xbrz_dxbc, sizeof(fs_ws_xbrz_dxbc), fs_ws_xbrz_dxil, sizeof(fs_ws_xbrz_dxil), fs_ws_xbrz_spv, sizeof(fs_ws_xbrz_spv) },
		{ fs_ws_hqx_dxbc, sizeof(fs_ws_hqx_dxbc), fs_ws_hqx_dxil, sizeof(fs_ws_hqx_dxil), fs_ws_hqx_spv, sizeof(fs_ws_hqx_spv) },
	};
	for (int family = 1; family < WorldFilter::FAMILY_COUNT; family++) {
		FamilyShader const & f = shaders[family];
		bgfx::ShaderHandle vs = Load_Embedded_Shader(vs_shroud_dxbc, sizeof(vs_shroud_dxbc), vs_shroud_dxil, sizeof(vs_shroud_dxil), vs_shroud_spv, sizeof(vs_shroud_spv));
		bgfx::ShaderHandle fs = Load_Embedded_Shader(f.Dxbc, f.DxbcSize, f.Dxil, f.DxilSize, f.Spv, f.SpvSize);
		if (bgfx::isValid(vs) && bgfx::isValid(fs)) {
			_WorldScaleFamilyProg[family] = bgfx::createProgram(vs, fs, true);
		} else {
			if (bgfx::isValid(vs)) bgfx::destroy(vs);
			if (bgfx::isValid(fs)) bgfx::destroy(fs);
		}
	}

	unsigned char const * const pngs[2] = { WsHqxLut_hq2x_png, WsHqxLut_hq4x_png };
	int const png_sizes[2] = { (int)sizeof(WsHqxLut_hq2x_png), (int)sizeof(WsHqxLut_hq4x_png) };
	for (int i = 0; i < 2; i++) {
		int w = 0;
		int h = 0;
		int channels = 0;
		stbi_uc * rgba = stbi_load_from_memory(pngs[i], png_sizes[i], &w, &h, &channels, 4);
		// HQ2x: 256 x 64 (16 flags x 4 sub-pixels), HQ4x: 256 x 256 (16 x 16).
		int const want_h = i == 0 ? 64 : 256;
		if (rgba != nullptr && w == 256 && h == want_h) {
			_WorldScaleHqxLut[i] = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, bgfx::TextureFormat::RGBA8,
				BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(rgba, uint32_t(w * h * 4)));
		} else {
			DebugString("World filter: HQx look-up table %d not decoded (%d x %d)\n", i, w, h);
		}
		if (rgba != nullptr) {
			stbi_image_free(rgba);
		}
	}
	// Both tables or neither: HQ2x and HQ4x share the availability test.
	if (!bgfx::isValid(_WorldScaleHqxLut[0]) || !bgfx::isValid(_WorldScaleHqxLut[1])) {
		for (bgfx::TextureHandle & lut : _WorldScaleHqxLut) {
			if (bgfx::isValid(lut)) {
				bgfx::destroy(lut);
			}
			lut = BGFX_INVALID_HANDLE;
		}
	}
}
#endif

} // namespace

bool GpuPost_Init(void)
{
	if (_Initialized) {
		return true;
	}

	_Layout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float)
		.end();

	_AaLayout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
		.end();

#if defined(OPENTS_GPU_SHADERS_AVAILABLE) && OPENTS_GPU_SHADERS_AVAILABLE
	bgfx::ShaderHandle vglow = Load_Embedded_Shader(
		vs_glow_dxbc, sizeof(vs_glow_dxbc),
		vs_glow_dxil, sizeof(vs_glow_dxil),
		vs_glow_spv, sizeof(vs_glow_spv));
	bgfx::ShaderHandle fglow = Load_Embedded_Shader(
		fs_glow_dxbc, sizeof(fs_glow_dxbc),
		fs_glow_dxil, sizeof(fs_glow_dxil),
		fs_glow_spv, sizeof(fs_glow_spv));
	if (bgfx::isValid(vglow) && bgfx::isValid(fglow)) {
		_GlowProg = bgfx::createProgram(vglow, fglow, true);
	} else {
		if (bgfx::isValid(vglow)) bgfx::destroy(vglow);
		if (bgfx::isValid(fglow)) bgfx::destroy(fglow);
	}

	bgfx::ShaderHandle vhaze1 = Load_Embedded_Shader(
		vs_haze_dxbc, sizeof(vs_haze_dxbc),
		vs_haze_dxil, sizeof(vs_haze_dxil),
		vs_haze_spv, sizeof(vs_haze_spv));
	bgfx::ShaderHandle fsplat = Load_Embedded_Shader(
		fs_haze_splat_dxbc, sizeof(fs_haze_splat_dxbc),
		fs_haze_splat_dxil, sizeof(fs_haze_splat_dxil),
		fs_haze_splat_spv, sizeof(fs_haze_splat_spv));
	if (bgfx::isValid(vhaze1) && bgfx::isValid(fsplat)) {
		_HazeSplatProg = bgfx::createProgram(vhaze1, fsplat, true);
	} else {
		if (bgfx::isValid(vhaze1)) bgfx::destroy(vhaze1);
		if (bgfx::isValid(fsplat)) bgfx::destroy(fsplat);
	}

	bgfx::ShaderHandle vhaze2 = Load_Embedded_Shader(
		vs_haze_dxbc, sizeof(vs_haze_dxbc),
		vs_haze_dxil, sizeof(vs_haze_dxil),
		vs_haze_spv, sizeof(vs_haze_spv));
	bgfx::ShaderHandle fresolve = Load_Embedded_Shader(
		fs_haze_resolve_dxbc, sizeof(fs_haze_resolve_dxbc),
		fs_haze_resolve_dxil, sizeof(fs_haze_resolve_dxil),
		fs_haze_resolve_spv, sizeof(fs_haze_resolve_spv));
	if (bgfx::isValid(vhaze2) && bgfx::isValid(fresolve)) {
		_HazeResolveProg = bgfx::createProgram(vhaze2, fresolve, true);
	} else {
		if (bgfx::isValid(vhaze2)) bgfx::destroy(vhaze2);
		if (bgfx::isValid(fresolve)) bgfx::destroy(fresolve);
	}

	bgfx::ShaderHandle vweather = Load_Embedded_Shader(
		vs_glow_dxbc, sizeof(vs_glow_dxbc),
		vs_glow_dxil, sizeof(vs_glow_dxil),
		vs_glow_spv, sizeof(vs_glow_spv));
	bgfx::ShaderHandle fweather = Load_Embedded_Shader(
		fs_weather_dxbc, sizeof(fs_weather_dxbc),
		fs_weather_dxil, sizeof(fs_weather_dxil),
		fs_weather_spv, sizeof(fs_weather_spv));
	if (bgfx::isValid(vweather) && bgfx::isValid(fweather)) {
		_WeatherProg = bgfx::createProgram(vweather, fweather, true);
	} else {
		if (bgfx::isValid(vweather)) bgfx::destroy(vweather);
		if (bgfx::isValid(fweather)) bgfx::destroy(fweather);
	}
#if OPENTS_GPU_WEATHER_BANK_SHADER
	{
		bgfx::ShaderHandle vbank = Load_Embedded_Shader(
			vs_glow_dxbc, sizeof(vs_glow_dxbc),
			vs_glow_dxil, sizeof(vs_glow_dxil),
			vs_glow_spv, sizeof(vs_glow_spv));
		bgfx::ShaderHandle fbank = Load_Embedded_Shader(
			fs_weather_bank_dxbc, sizeof(fs_weather_bank_dxbc),
			fs_weather_bank_dxil, sizeof(fs_weather_bank_dxil),
			fs_weather_bank_spv, sizeof(fs_weather_bank_spv));
		if (bgfx::isValid(vbank) && bgfx::isValid(fbank)) {
			_WeatherBankProg = bgfx::createProgram(vbank, fbank, true);
		} else {
			if (bgfx::isValid(vbank)) bgfx::destroy(vbank);
			if (bgfx::isValid(fbank)) bgfx::destroy(fbank);
		}
	}
#endif

	bgfx::ShaderHandle vshroud = Load_Embedded_Shader(
		vs_shroud_dxbc, sizeof(vs_shroud_dxbc),
		vs_shroud_dxil, sizeof(vs_shroud_dxil),
		vs_shroud_spv, sizeof(vs_shroud_spv));
	bgfx::ShaderHandle fshroud = Load_Embedded_Shader(
		fs_shroud_dxbc, sizeof(fs_shroud_dxbc),
		fs_shroud_dxil, sizeof(fs_shroud_dxil),
		fs_shroud_spv, sizeof(fs_shroud_spv));
	if (bgfx::isValid(vshroud) && bgfx::isValid(fshroud)) {
		_ShroudProg = bgfx::createProgram(vshroud, fshroud, true);
	} else {
		if (bgfx::isValid(vshroud)) bgfx::destroy(vshroud);
		if (bgfx::isValid(fshroud)) bgfx::destroy(fshroud);
	}

	bgfx::ShaderHandle vws = Load_Embedded_Shader(
		vs_shroud_dxbc, sizeof(vs_shroud_dxbc),
		vs_shroud_dxil, sizeof(vs_shroud_dxil),
		vs_shroud_spv, sizeof(vs_shroud_spv));
	bgfx::ShaderHandle fws = Load_Embedded_Shader(
		fs_wscale_dxbc, sizeof(fs_wscale_dxbc),
		fs_wscale_dxil, sizeof(fs_wscale_dxil),
		fs_wscale_spv, sizeof(fs_wscale_spv));
	if (bgfx::isValid(vws) && bgfx::isValid(fws)) {
		_WorldScaleProg = bgfx::createProgram(vws, fws, true);
	} else {
		if (bgfx::isValid(vws)) bgfx::destroy(vws);
		if (bgfx::isValid(fws)) bgfx::destroy(fws);
	}
	Init_World_Scale_Families();

	bgfx::ShaderHandle vsharp = Load_Embedded_Shader(
		vs_shroud_dxbc, sizeof(vs_shroud_dxbc),
		vs_shroud_dxil, sizeof(vs_shroud_dxil),
		vs_shroud_spv, sizeof(vs_shroud_spv));
	bgfx::ShaderHandle fsharp = Load_Embedded_Shader(
		fs_present_sharp_dxbc, sizeof(fs_present_sharp_dxbc),
		fs_present_sharp_dxil, sizeof(fs_present_sharp_dxil),
		fs_present_sharp_spv, sizeof(fs_present_sharp_spv));
	if (bgfx::isValid(vsharp) && bgfx::isValid(fsharp)) {
		_PresentSharpProg = bgfx::createProgram(vsharp, fsharp, true);
	} else {
		if (bgfx::isValid(vsharp)) bgfx::destroy(vsharp);
		if (bgfx::isValid(fsharp)) bgfx::destroy(fsharp);
	}

	bgfx::ShaderHandle vline = Load_Embedded_Shader(
		vs_shroud_dxbc, sizeof(vs_shroud_dxbc),
		vs_shroud_dxil, sizeof(vs_shroud_dxil),
		vs_shroud_spv, sizeof(vs_shroud_spv));
	bgfx::ShaderHandle fline = Load_Embedded_Shader(
		fs_unitoutline_dxbc, sizeof(fs_unitoutline_dxbc),
		fs_unitoutline_dxil, sizeof(fs_unitoutline_dxil),
		fs_unitoutline_spv, sizeof(fs_unitoutline_spv));
	if (bgfx::isValid(vline) && bgfx::isValid(fline)) {
		_UnitOutlineProg = bgfx::createProgram(vline, fline, true);
	} else {
		if (bgfx::isValid(vline)) bgfx::destroy(vline);
		if (bgfx::isValid(fline)) bgfx::destroy(fline);
	}

	bgfx::ShaderHandle vhdr = Load_Embedded_Shader(
		vs_shroud_dxbc, sizeof(vs_shroud_dxbc),
		vs_shroud_dxil, sizeof(vs_shroud_dxil),
		vs_shroud_spv, sizeof(vs_shroud_spv));
	bgfx::ShaderHandle fhdr = Load_Embedded_Shader(
		fs_present_hdr10_dxbc, sizeof(fs_present_hdr10_dxbc),
		fs_present_hdr10_dxil, sizeof(fs_present_hdr10_dxil),
		fs_present_hdr10_spv, sizeof(fs_present_hdr10_spv));
	if (bgfx::isValid(vhdr) && bgfx::isValid(fhdr)) {
		_PresentHdr10Prog = bgfx::createProgram(vhdr, fhdr, true);
	} else {
		if (bgfx::isValid(vhdr)) bgfx::destroy(vhdr);
		if (bgfx::isValid(fhdr)) bgfx::destroy(fhdr);
	}

	bgfx::ShaderHandle vclip = Load_Embedded_Shader(
		vs_shroud_dxbc, sizeof(vs_shroud_dxbc),
		vs_shroud_dxil, sizeof(vs_shroud_dxil),
		vs_shroud_spv, sizeof(vs_shroud_spv));
	bgfx::ShaderHandle fclip = Load_Embedded_Shader(
		fs_clip_nv12_dxbc, sizeof(fs_clip_nv12_dxbc),
		fs_clip_nv12_dxil, sizeof(fs_clip_nv12_dxil),
		fs_clip_nv12_spv, sizeof(fs_clip_nv12_spv));
	if (bgfx::isValid(vclip) && bgfx::isValid(fclip)) {
		_ClipNv12Prog = bgfx::createProgram(vclip, fclip, true);
	} else {
		if (bgfx::isValid(vclip)) bgfx::destroy(vclip);
		if (bgfx::isValid(fclip)) bgfx::destroy(fclip);
	}

#if OPENTS_GPU_AA_FXAA_SHADER
	{
		bgfx::ShaderHandle vaa = Load_Embedded_Shader(
			vs_shroud_dxbc, sizeof(vs_shroud_dxbc),
			vs_shroud_dxil, sizeof(vs_shroud_dxil),
			vs_shroud_spv, sizeof(vs_shroud_spv));
		bgfx::ShaderHandle faa = Load_Embedded_Shader(
			fs_aa_fxaa_dxbc, sizeof(fs_aa_fxaa_dxbc),
			fs_aa_fxaa_dxil, sizeof(fs_aa_fxaa_dxil),
			fs_aa_fxaa_spv, sizeof(fs_aa_fxaa_spv));
		if (bgfx::isValid(vaa) && bgfx::isValid(faa)) {
			_AaFxaaProg = bgfx::createProgram(vaa, faa, true);
		} else {
			if (bgfx::isValid(vaa)) bgfx::destroy(vaa);
			if (bgfx::isValid(faa)) bgfx::destroy(faa);
		}
	}
#endif
#if OPENTS_GPU_AA_SMAA_SHADER
	{
		bgfx::ShaderHandle vedge = Load_Embedded_Shader(
			vs_shroud_dxbc, sizeof(vs_shroud_dxbc),
			vs_shroud_dxil, sizeof(vs_shroud_dxil),
			vs_shroud_spv, sizeof(vs_shroud_spv));
		bgfx::ShaderHandle fedge = Load_Embedded_Shader(
			fs_aa_smaa_edge_dxbc, sizeof(fs_aa_smaa_edge_dxbc),
			fs_aa_smaa_edge_dxil, sizeof(fs_aa_smaa_edge_dxil),
			fs_aa_smaa_edge_spv, sizeof(fs_aa_smaa_edge_spv));
		if (bgfx::isValid(vedge) && bgfx::isValid(fedge)) {
			_AaSmaaEdgeProg = bgfx::createProgram(vedge, fedge, true);
		} else {
			if (bgfx::isValid(vedge)) bgfx::destroy(vedge);
			if (bgfx::isValid(fedge)) bgfx::destroy(fedge);
		}

		bgfx::ShaderHandle vblend = Load_Embedded_Shader(
			vs_shroud_dxbc, sizeof(vs_shroud_dxbc),
			vs_shroud_dxil, sizeof(vs_shroud_dxil),
			vs_shroud_spv, sizeof(vs_shroud_spv));
		bgfx::ShaderHandle fblend = Load_Embedded_Shader(
			fs_aa_smaa_blend_dxbc, sizeof(fs_aa_smaa_blend_dxbc),
			fs_aa_smaa_blend_dxil, sizeof(fs_aa_smaa_blend_dxil),
			fs_aa_smaa_blend_spv, sizeof(fs_aa_smaa_blend_spv));
		if (bgfx::isValid(vblend) && bgfx::isValid(fblend)) {
			_AaSmaaBlendProg = bgfx::createProgram(vblend, fblend, true);
		} else {
			if (bgfx::isValid(vblend)) bgfx::destroy(vblend);
			if (bgfx::isValid(fblend)) bgfx::destroy(fblend);
		}
	}
#endif
	if (bgfx::isValid(_AaFxaaProg) || (bgfx::isValid(_AaSmaaEdgeProg) && bgfx::isValid(_AaSmaaBlendProg))) {
		_AaTexSampler = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler);
		_AaEdgeSampler = bgfx::createUniform("s_edges", bgfx::UniformType::Sampler);
		_AaParams0 = bgfx::createUniform("u_aaParams0", bgfx::UniformType::Vec4);
		_AaParams1 = bgfx::createUniform("u_aaParams1", bgfx::UniformType::Vec4);
		if (!bgfx::isValid(_AaTexSampler) || !bgfx::isValid(_AaEdgeSampler)
			|| !bgfx::isValid(_AaParams0) || !bgfx::isValid(_AaParams1)) {
			if (bgfx::isValid(_AaFxaaProg)) { bgfx::destroy(_AaFxaaProg); _AaFxaaProg = BGFX_INVALID_HANDLE; }
			if (bgfx::isValid(_AaSmaaEdgeProg)) { bgfx::destroy(_AaSmaaEdgeProg); _AaSmaaEdgeProg = BGFX_INVALID_HANDLE; }
			if (bgfx::isValid(_AaSmaaBlendProg)) { bgfx::destroy(_AaSmaaBlendProg); _AaSmaaBlendProg = BGFX_INVALID_HANDLE; }
		}
	}

	if (bgfx::isValid(_WeatherProg)) {
		_WxDepthSampler = bgfx::createUniform("s_wxDepth", bgfx::UniformType::Sampler);
		_WxDepthParams = bgfx::createUniform("u_wxDepth", bgfx::UniformType::Vec4);
		uint8_t const white = 255;
		_WxDepthDummy = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::R8,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(&white, 1));
		if (!bgfx::isValid(_WxDepthDummy) || !bgfx::isValid(_WxDepthSampler) || !bgfx::isValid(_WxDepthParams)) {
			bgfx::destroy(_WeatherProg);
			_WeatherProg = BGFX_INVALID_HANDLE;
		}
	}

	bgfx::ShaderHandle vkey = Load_Embedded_Shader(
		vs_glow_dxbc, sizeof(vs_glow_dxbc),
		vs_glow_dxil, sizeof(vs_glow_dxil),
		vs_glow_spv, sizeof(vs_glow_spv));
	bgfx::ShaderHandle fkey = Load_Embedded_Shader(
		fs_overlaykey_dxbc, sizeof(fs_overlaykey_dxbc),
		fs_overlaykey_dxil, sizeof(fs_overlaykey_dxil),
		fs_overlaykey_spv, sizeof(fs_overlaykey_spv));
	if (bgfx::isValid(vkey) && bgfx::isValid(fkey)) {
		_KeyProg = bgfx::createProgram(vkey, fkey, true);
	} else {
		if (bgfx::isValid(vkey)) bgfx::destroy(vkey);
		if (bgfx::isValid(fkey)) bgfx::destroy(fkey);
	}
	if (bgfx::isValid(_KeyProg)) {
		_KeySampler = bgfx::createUniform("s_overlayFrame", bgfx::UniformType::Sampler);
		_KeyParams = bgfx::createUniform("u_overlayKey", bgfx::UniformType::Vec4);
	}

	bgfx::ShaderHandle vrestore = Load_Embedded_Shader(
		vs_glow_dxbc, sizeof(vs_glow_dxbc),
		vs_glow_dxil, sizeof(vs_glow_dxil),
		vs_glow_spv, sizeof(vs_glow_spv));
	bgfx::ShaderHandle frestore = Load_Embedded_Shader(
		fs_uirestore_dxbc, sizeof(fs_uirestore_dxbc),
		fs_uirestore_dxil, sizeof(fs_uirestore_dxil),
		fs_uirestore_spv, sizeof(fs_uirestore_spv));
	if (bgfx::isValid(vrestore) && bgfx::isValid(frestore)) {
		_RestoreProg = bgfx::createProgram(vrestore, frestore, true);
	} else {
		if (bgfx::isValid(vrestore)) bgfx::destroy(vrestore);
		if (bgfx::isValid(frestore)) bgfx::destroy(frestore);
	}
	if (bgfx::isValid(_RestoreProg)) {
		_RestoreFrameSampler = bgfx::createUniform("s_uiFrame", bgfx::UniformType::Sampler);
		_RestoreMaskSampler = bgfx::createUniform("s_uiMask", bgfx::UniformType::Sampler);
	}

	bgfx::ShaderHandle vfx = Load_Embedded_Shader(
		vs_worldfx_dxbc, sizeof(vs_worldfx_dxbc),
		vs_worldfx_dxil, sizeof(vs_worldfx_dxil),
		vs_worldfx_spv, sizeof(vs_worldfx_spv));
	bgfx::ShaderHandle ffx = Load_Embedded_Shader(
		fs_worldfx_dxbc, sizeof(fs_worldfx_dxbc),
		fs_worldfx_dxil, sizeof(fs_worldfx_dxil),
		fs_worldfx_spv, sizeof(fs_worldfx_spv));
	if (bgfx::isValid(vfx) && bgfx::isValid(ffx)) {
		_FxProg = bgfx::createProgram(vfx, ffx, true);
	} else {
		if (bgfx::isValid(vfx)) bgfx::destroy(vfx);
		if (bgfx::isValid(ffx)) bgfx::destroy(ffx);
	}
	if (bgfx::isValid(_FxProg)) {
		_FxLightDepthSampler = bgfx::createUniform("s_fxLightDepth", bgfx::UniformType::Sampler);
		_FxLightParams = bgfx::createUniform("u_fxLight", bgfx::UniformType::Vec4);
	}

	bgfx::ShaderHandle vfxmap = Load_Embedded_Shader(
		vs_worldfx_dxbc, sizeof(vs_worldfx_dxbc),
		vs_worldfx_dxil, sizeof(vs_worldfx_dxil),
		vs_worldfx_spv, sizeof(vs_worldfx_spv));
	bgfx::ShaderHandle ffxmap = Load_Embedded_Shader(
		fs_worldfx_map_dxbc, sizeof(fs_worldfx_map_dxbc),
		fs_worldfx_map_dxil, sizeof(fs_worldfx_map_dxil),
		fs_worldfx_map_spv, sizeof(fs_worldfx_map_spv));
	if (bgfx::isValid(vfxmap) && bgfx::isValid(ffxmap)) {
		_FxMapProg = bgfx::createProgram(vfxmap, ffxmap, true);
	} else {
		if (bgfx::isValid(vfxmap)) bgfx::destroy(vfxmap);
		if (bgfx::isValid(ffxmap)) bgfx::destroy(ffxmap);
	}
	if (bgfx::isValid(_FxMapProg)) {
		_FxMapSampler = bgfx::createUniform("s_fxMap", bgfx::UniformType::Sampler);
		_FxSceneSampler = bgfx::createUniform("s_fxScene", bgfx::UniformType::Sampler);
		_FxMapParams = bgfx::createUniform("u_fxMap", bgfx::UniformType::Vec4);
	}

	bgfx::ShaderHandle vfxscene = Load_Embedded_Shader(
		vs_glow_dxbc, sizeof(vs_glow_dxbc),
		vs_glow_dxil, sizeof(vs_glow_dxil),
		vs_glow_spv, sizeof(vs_glow_spv));
	bgfx::ShaderHandle ffxscene = Load_Embedded_Shader(
		fs_worldfx_scene_dxbc, sizeof(fs_worldfx_scene_dxbc),
		fs_worldfx_scene_dxil, sizeof(fs_worldfx_scene_dxil),
		fs_worldfx_scene_spv, sizeof(fs_worldfx_scene_spv));
	if (bgfx::isValid(vfxscene) && bgfx::isValid(ffxscene)) {
		_FxSceneProg = bgfx::createProgram(vfxscene, ffxscene, true);
	} else {
		if (bgfx::isValid(vfxscene)) bgfx::destroy(vfxscene);
		if (bgfx::isValid(ffxscene)) bgfx::destroy(ffxscene);
	}
#if OPENTS_GPU_WORLDFX_MUTANT_SHADER
	bgfx::ShaderHandle vfxmutant = Load_Embedded_Shader(
		vs_glow_dxbc, sizeof(vs_glow_dxbc),
		vs_glow_dxil, sizeof(vs_glow_dxil),
		vs_glow_spv, sizeof(vs_glow_spv));
	bgfx::ShaderHandle ffxmutant = Load_Embedded_Shader(
		fs_worldfx_mutant_dxbc, sizeof(fs_worldfx_mutant_dxbc),
		fs_worldfx_mutant_dxil, sizeof(fs_worldfx_mutant_dxil),
		fs_worldfx_mutant_spv, sizeof(fs_worldfx_mutant_spv));
	if (bgfx::isValid(vfxmutant) && bgfx::isValid(ffxmutant)) {
		_FxSceneMutantProg = bgfx::createProgram(vfxmutant, ffxmutant, true);
	} else {
		if (bgfx::isValid(vfxmutant)) bgfx::destroy(vfxmutant);
		if (bgfx::isValid(ffxmutant)) bgfx::destroy(ffxmutant);
	}
	bgfx::ShaderHandle vfxmfield = Load_Embedded_Shader(
		vs_glow_dxbc, sizeof(vs_glow_dxbc),
		vs_glow_dxil, sizeof(vs_glow_dxil),
		vs_glow_spv, sizeof(vs_glow_spv));
	bgfx::ShaderHandle ffxmfield = Load_Embedded_Shader(
		fs_worldfx_mutant_field_dxbc, sizeof(fs_worldfx_mutant_field_dxbc),
		fs_worldfx_mutant_field_dxil, sizeof(fs_worldfx_mutant_field_dxil),
		fs_worldfx_mutant_field_spv, sizeof(fs_worldfx_mutant_field_spv));
	if (bgfx::isValid(vfxmfield) && bgfx::isValid(ffxmfield)) {
		_FxSceneMutantFieldProg = bgfx::createProgram(vfxmfield, ffxmfield, true);
	} else {
		if (bgfx::isValid(vfxmfield)) bgfx::destroy(vfxmfield);
		if (bgfx::isValid(ffxmfield)) bgfx::destroy(ffxmfield);
	}
#endif
	if (bgfx::isValid(_FxSceneProg) || bgfx::isValid(_FxSceneMutantProg)) {
		if (!bgfx::isValid(_FxSceneSampler)) {
			_FxSceneSampler = bgfx::createUniform("s_fxScene", bgfx::UniformType::Sampler);
		}
		_FxDepthSampler = bgfx::createUniform("s_fxDepth", bgfx::UniformType::Sampler);
		_FxTableSampler = bgfx::createUniform("s_fxTable", bgfx::UniformType::Sampler);
		_FxViewParams = bgfx::createUniform("u_fxView", bgfx::UniformType::Vec4);
		_FxCopyParams = bgfx::createUniform("u_fxCopy", bgfx::UniformType::Vec4);
		_FxTableParams = bgfx::createUniform("u_fxTable", bgfx::UniformType::Vec4);
		_FxAtlasSampler = bgfx::createUniform("s_fxAtlas", bgfx::UniformType::Sampler);
		_FxWorldSampler = bgfx::createUniform("s_fxWorld", bgfx::UniformType::Sampler);
		_FxGeomSampler = bgfx::createUniform("s_fxGeom", bgfx::UniformType::Sampler);
		uint32_t const empty_geom = 0;
		_FxGeomDummy = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(&empty_geom, sizeof(empty_geom)));
		_FxCloakParams = bgfx::createUniform("u_fxCloak", bgfx::UniformType::Vec4, 3);
		_FxGroupParams = bgfx::createUniform("u_fxGroup", bgfx::UniformType::Vec4, GPU_FX_GROUP_VEC4);
		_FxAtmosParams = bgfx::createUniform("u_fxAtmos", bgfx::UniformType::Vec4, FX_ATMOS_VEC4);
		_FxMutantParams = bgfx::createUniform("u_fxMutant", bgfx::UniformType::Vec4, GPU_MUTANT_VEC4);
		_FxMutantSampler = bgfx::createUniform("s_fxMutant", bgfx::UniformType::Sampler);
		_FxAirSampler = bgfx::createUniform("s_fxAir", bgfx::UniformType::Sampler);
		_FxGroundParams = bgfx::createUniform("u_fxGround", bgfx::UniformType::Vec4, GPU_GROUND_VEC4);
		_FxLutSampler = bgfx::createUniform("s_fxLut", bgfx::UniformType::Sampler);
		uint8_t identity_lut[ColorLut::STRIP_BYTES];
		ColorLut::Pack_Strip_Rgba8(ColorLut::Identity_Cube(), identity_lut);
		_FxLutTex = bgfx::createTexture2D(
			uint16_t(ColorLut::STRIP_W), uint16_t(ColorLut::STRIP_H), false, 1,
			bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
			bgfx::copy(identity_lut, sizeof(identity_lut)));
		_FxLutKey = 0;
	}
#endif
	_WeatherReady = bgfx::isValid(_WeatherProg);

	_HazeSampler = bgfx::createUniform("s_haze", bgfx::UniformType::Sampler);
	_HazeParams0 = bgfx::createUniform("u_hazeParams0", bgfx::UniformType::Vec4);
	_HazeParams1 = bgfx::createUniform("u_hazeParams1", bgfx::UniformType::Vec4);
	_HazeParams2 = bgfx::createUniform("u_hazeParams2", bgfx::UniformType::Vec4);
	_HazeParams3 = bgfx::createUniform("u_hazeParams3", bgfx::UniformType::Vec4);
	_HazeParams4 = bgfx::createUniform("u_hazeParams4", bgfx::UniformType::Vec4);
	_HazeParams5 = bgfx::createUniform("u_hazeParams5", bgfx::UniformType::Vec4);
	_HazeParams6 = bgfx::createUniform("u_hazeParams6", bgfx::UniformType::Vec4);
	_HazeWorld = bgfx::createUniform("u_hazeWorld", bgfx::UniformType::Vec4);
	_HazeGeomSampler = bgfx::createUniform("s_hazeGeom", bgfx::UniformType::Sampler);
	_HazeDepthSampler = bgfx::createUniform("s_hazeDepth", bgfx::UniformType::Sampler);
	_HazeDepthParams = bgfx::createUniform("u_hazeDepth", bgfx::UniformType::Vec4);
	{
		uint8_t const white = 255;
		_HazeDepthDummy = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::R8,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, bgfx::copy(&white, 1));
	}

	bool const haze_uniforms_ready =
		bgfx::isValid(_HazeSampler) &&
		bgfx::isValid(_HazeParams0) &&
		bgfx::isValid(_HazeParams1) &&
		bgfx::isValid(_HazeParams2) &&
		bgfx::isValid(_HazeParams3) &&
		bgfx::isValid(_HazeParams4) &&
		bgfx::isValid(_HazeParams5) &&
		bgfx::isValid(_HazeParams6) &&
		bgfx::isValid(_HazeWorld) &&
		bgfx::isValid(_HazeGeomSampler) &&
		bgfx::isValid(_HazeDepthSampler) &&
		bgfx::isValid(_HazeDepthParams) &&
		bgfx::isValid(_HazeDepthDummy);

	_ProgramsReady =
		bgfx::isValid(_GlowProg) &&
		bgfx::isValid(_HazeSplatProg) &&
		bgfx::isValid(_HazeResolveProg) &&
		haze_uniforms_ready &&
		bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RGBA16F, BGFX_TEXTURE_RT);

	_Initialized = true;
	DebugString("GpuPost: initialized (available=%d, enabled=%d)\n", _ProgramsReady ? 1 : 0, _Enabled ? 1 : 0);
	return _ProgramsReady;
}

bool GpuPost_Get_Shroud_Program(uint16_t * program_idx)
{
	if (!_Initialized || !bgfx::isValid(_ShroudProg)) {
		return false;
	}
	if (program_idx != nullptr) {
		*program_idx = _ShroudProg.idx;
	}
	return true;
}

bool GpuPost_Get_World_Scale_Program(uint16_t * program_idx, int family)
{
	bgfx::ProgramHandle const program = (family > 0 && family < WorldFilter::FAMILY_COUNT) ? _WorldScaleFamilyProg[family] : _WorldScaleProg;
	if (!_Initialized || !bgfx::isValid(program)) {
		return false;
	}
	if (family == WorldFilter::FAMILY_HQX && !bgfx::isValid(_WorldScaleHqxLut[0])) {
		return false;
	}
	if (program_idx != nullptr) {
		*program_idx = program.idx;
	}
	return true;
}

bool GpuPost_Get_World_Scale_Hqx_Lut(int factor, uint16_t * texture_idx)
{
	bgfx::TextureHandle const lut = _WorldScaleHqxLut[factor >= 4 ? 1 : 0];
	if (!_Initialized || !bgfx::isValid(lut)) {
		return false;
	}
	if (texture_idx != nullptr) {
		*texture_idx = lut.idx;
	}
	return true;
}

void GpuPost_Set_Overlay_Coverage(bool on)
{
	_OverlayCoverage = on;
}

bool GpuPost_Get_Present_Sharp_Program(uint16_t * program_idx)
{
	if (!_Initialized || !bgfx::isValid(_PresentSharpProg)) {
		return false;
	}
	if (program_idx != nullptr) {
		*program_idx = _PresentSharpProg.idx;
	}
	return true;
}

bool GpuPost_Get_Unit_Outline_Program(uint16_t * program_idx)
{
	if (!_Initialized || !bgfx::isValid(_UnitOutlineProg)) {
		return false;
	}
	if (program_idx != nullptr) {
		*program_idx = _UnitOutlineProg.idx;
	}
	return true;
}

bool GpuPost_Get_Present_Hdr10_Program(uint16_t * program_idx)
{
	if (!_Initialized || !bgfx::isValid(_PresentHdr10Prog)) {
		return false;
	}
	if (program_idx != nullptr) {
		*program_idx = _PresentHdr10Prog.idx;
	}
	return true;
}

bool GpuPost_Get_Clip_Nv12_Program(uint16_t * program_idx)
{
	if (!_Initialized || !bgfx::isValid(_ClipNv12Prog)) {
		return false;
	}
	if (program_idx != nullptr) {
		*program_idx = _ClipNv12Prog.idx;
	}
	return true;
}

void GpuPost_Set_Interface_Alpha(bool on)
{
	_InterfaceAlpha = on;
}

void GpuPost_Shutdown(void)
{
	if (!_Initialized) {
		return;
	}

	GpuCfx_Shutdown();
	Destroy_Haze_Target();
	Destroy_Aa_Targets();
	if (bgfx::isValid(_AaFxaaProg)) {
		bgfx::destroy(_AaFxaaProg);
		_AaFxaaProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_AaSmaaEdgeProg)) {
		bgfx::destroy(_AaSmaaEdgeProg);
		_AaSmaaEdgeProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_AaSmaaBlendProg)) {
		bgfx::destroy(_AaSmaaBlendProg);
		_AaSmaaBlendProg = BGFX_INVALID_HANDLE;
	}
	for (bgfx::UniformHandle * u : { &_AaTexSampler, &_AaEdgeSampler, &_AaParams0, &_AaParams1 }) {
		if (bgfx::isValid(*u)) {
			bgfx::destroy(*u);
			*u = BGFX_INVALID_HANDLE;
		}
	}
	if (bgfx::isValid(_WorldScaleProg)) {
		bgfx::destroy(_WorldScaleProg);
		_WorldScaleProg = BGFX_INVALID_HANDLE;
	}
	for (bgfx::ProgramHandle & program : _WorldScaleFamilyProg) {
		if (bgfx::isValid(program)) {
			bgfx::destroy(program);
		}
		program = BGFX_INVALID_HANDLE;
	}
	for (bgfx::TextureHandle & lut : _WorldScaleHqxLut) {
		if (bgfx::isValid(lut)) {
			bgfx::destroy(lut);
		}
		lut = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_UnitOutlineProg)) {
		bgfx::destroy(_UnitOutlineProg);
		_UnitOutlineProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_PresentSharpProg)) {
		bgfx::destroy(_PresentSharpProg);
		_PresentSharpProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_PresentHdr10Prog)) {
		bgfx::destroy(_PresentHdr10Prog);
		_PresentHdr10Prog = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_ClipNv12Prog)) {
		bgfx::destroy(_ClipNv12Prog);
		_ClipNv12Prog = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_ShroudProg)) {
		bgfx::destroy(_ShroudProg);
		_ShroudProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_GlowProg)) {
		bgfx::destroy(_GlowProg);
		_GlowProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeSplatProg)) {
		bgfx::destroy(_HazeSplatProg);
		_HazeSplatProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeResolveProg)) {
		bgfx::destroy(_HazeResolveProg);
		_HazeResolveProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_WeatherProg)) {
		bgfx::destroy(_WeatherProg);
		_WeatherProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_WeatherBankProg)) {
		bgfx::destroy(_WeatherBankProg);
		_WeatherBankProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_WxDepthSampler)) {
		bgfx::destroy(_WxDepthSampler);
		_WxDepthSampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_WxDepthParams)) {
		bgfx::destroy(_WxDepthParams);
		_WxDepthParams = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_WxDepthDummy)) {
		bgfx::destroy(_WxDepthDummy);
		_WxDepthDummy = BGFX_INVALID_HANDLE;
	}
	_WxDepthIdx = bgfx::kInvalidHandle;
	_WeatherReady = false;
	if (bgfx::isValid(_KeyProg)) {
		bgfx::destroy(_KeyProg);
		_KeyProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_KeySampler)) {
		bgfx::destroy(_KeySampler);
		_KeySampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_KeyParams)) {
		bgfx::destroy(_KeyParams);
		_KeyParams = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_RestoreProg)) {
		bgfx::destroy(_RestoreProg);
		_RestoreProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_RestoreFrameSampler)) {
		bgfx::destroy(_RestoreFrameSampler);
		_RestoreFrameSampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_RestoreMaskSampler)) {
		bgfx::destroy(_RestoreMaskSampler);
		_RestoreMaskSampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_FxProg)) {
		bgfx::destroy(_FxProg);
		_FxProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_FxMapProg)) {
		bgfx::destroy(_FxMapProg);
		_FxMapProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_FxSceneProg)) {
		bgfx::destroy(_FxSceneProg);
		_FxSceneProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_FxSceneMutantProg)) {
		bgfx::destroy(_FxSceneMutantProg);
		_FxSceneMutantProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_FxSceneMutantFieldProg)) {
		bgfx::destroy(_FxSceneMutantFieldProg);
		_FxSceneMutantFieldProg = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_FxMutantFb)) {
		if (bgfx::isValid(_FxMutantTex)) {
			g_bgfxHooks.Pre_Free_Texture(_FxMutantTex.idx);
		}
		bgfx::destroy(_FxMutantFb);
		_FxMutantFb = BGFX_INVALID_HANDLE;
	}
	_FxMutantTex = BGFX_INVALID_HANDLE;
	_FxMutantW = 0;
	_FxMutantH = 0;
	bgfx::TextureHandle * scene_textures[2] = { &_FxPostCopy, &_FxWaveTable };
	for (bgfx::TextureHandle * t : scene_textures) {
		if (bgfx::isValid(*t)) {
			bgfx::destroy(*t);
			*t = BGFX_INVALID_HANDLE;
		}
	}
	_FxPostCopyW = 0;
	_FxPostCopyH = 0;
	_FxPostCopyIdle = 0;
	_FxSceneSourceIdx = bgfx::kInvalidHandle;
	_FxSceneSourceW = 0;
	_FxSceneSourceH = 0;
	_FxWaveTableW = 0;
	_FxWaveTableH = 0;
	std::vector<PostVertex>().swap(_FxSceneVerts);
	std::vector<uint8_t>().swap(_FxSceneCodes);
	_FxLightDepthIdx = bgfx::kInvalidHandle;
	std::vector<FxCloakGroup>().swap(_FxCloakGroups);
	bgfx::UniformHandle * scene_uniforms[] = { &_FxGeomSampler, &_FxDepthSampler, &_FxTableSampler, &_FxViewParams, &_FxCopyParams, &_FxTableParams, &_FxLightDepthSampler, &_FxLightParams, &_FxAtlasSampler, &_FxWorldSampler, &_FxCloakParams, &_FxGroupParams, &_FxAtmosParams, &_FxMutantParams, &_FxMutantSampler, &_FxGroundParams, &_FxLutSampler, &_FxAirSampler };
	for (bgfx::UniformHandle * u : scene_uniforms) {
		if (bgfx::isValid(*u)) {
			bgfx::destroy(*u);
			*u = BGFX_INVALID_HANDLE;
		}
	}
	if (bgfx::isValid(_FxGeomDummy)) {
		bgfx::destroy(_FxGeomDummy);
		_FxGeomDummy = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_FxLutTex)) {
		bgfx::destroy(_FxLutTex);
		_FxLutTex = BGFX_INVALID_HANDLE;
	}
	_FxLutKey = 0;
	bgfx::UniformHandle * fx_uniforms[3] = { &_FxMapSampler, &_FxSceneSampler, &_FxMapParams };
	for (bgfx::UniformHandle * u : fx_uniforms) {
		if (bgfx::isValid(*u)) {
			bgfx::destroy(*u);
			*u = BGFX_INVALID_HANDLE;
		}
	}
	for (int map = 0; map < GPU_FX_MAPS; ++map) {
		if (bgfx::isValid(_FxMapTex[map])) {
			bgfx::destroy(_FxMapTex[map]);
			_FxMapTex[map] = BGFX_INVALID_HANDLE;
		}
		_FxMapW[map] = 0;
		_FxMapH[map] = 0;
	}
	if (bgfx::isValid(_FxCopy)) {
		bgfx::destroy(_FxCopy);
		_FxCopy = BGFX_INVALID_HANDLE;
	}
	_FxCopyW = 0;
	_FxCopyH = 0;
	_FxCopyReady = false;
	for (int list = 0; list < GPU_FX_LISTS; ++list) {
		std::vector<PostVertex>().swap(_FxVerts[list]);
		std::vector<uint8_t>().swap(_FxCodes[list]);
	}
	_FxWorldPending = false;
	_GroundGlows.clear();
	_ZoneVerts.clear();
	for (int layer = 0; layer < GPU_WEATHER_LAYERS; ++layer) {
		_WxVerts[layer].clear();
		_OvVerts[layer].clear();
	}
	_Wx = {};
	_WxFresh = 0;
	_WxHeld = false;
	if (bgfx::isValid(_HazeSampler)) {
		bgfx::destroy(_HazeSampler);
		_HazeSampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeParams0)) {
		bgfx::destroy(_HazeParams0);
		_HazeParams0 = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeParams1)) {
		bgfx::destroy(_HazeParams1);
		_HazeParams1 = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeParams2)) {
		bgfx::destroy(_HazeParams2);
		_HazeParams2 = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeParams3)) {
		bgfx::destroy(_HazeParams3);
		_HazeParams3 = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeWorld)) {
		bgfx::destroy(_HazeWorld);
		_HazeWorld = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeGeomSampler)) {
		bgfx::destroy(_HazeGeomSampler);
		_HazeGeomSampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeDepthSampler)) {
		bgfx::destroy(_HazeDepthSampler);
		_HazeDepthSampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeDepthParams)) {
		bgfx::destroy(_HazeDepthParams);
		_HazeDepthParams = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeDepthDummy)) {
		bgfx::destroy(_HazeDepthDummy);
		_HazeDepthDummy = BGFX_INVALID_HANDLE;
	}
	_HazeGeom = bgfx::kInvalidHandle;
	_HazeDepth = bgfx::kInvalidHandle;
	_HazeDepthBias = 0.0f;
	if (bgfx::isValid(_HazeParams4)) {
		bgfx::destroy(_HazeParams4);
		_HazeParams4 = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeParams5)) {
		bgfx::destroy(_HazeParams5);
		_HazeParams5 = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HazeParams6)) {
		bgfx::destroy(_HazeParams6);
		_HazeParams6 = BGFX_INVALID_HANDLE;
	}

	_Glows.clear();
	_HazeSources.clear();
	_HazeParams = {};
	_FreshPresents = 0;
	_Held = false;
	_Brightness = 1.0f;
	_ProgramsReady = false;
	_Initialized = false;
}

bool GpuPost_Is_Available(void)
{
	return _Initialized && _ProgramsReady && _Enabled;
}

void GpuPost_Set_Enabled(bool enabled)
{
	_Enabled = enabled;
}

bool GpuPost_Is_Enabled(void)
{
	return _Enabled;
}

void GpuPost_Set_Data(
	int clip_x,
	int clip_y,
	int clip_w,
	int clip_h,
	GpuGlow const * glows,
	int glow_count,
	GpuHazeParams const & haze_params,
	GpuHazeSource const * haze_sources,
	int haze_count)
{
	_ClipX = clip_x;
	_ClipY = clip_y;
	_ClipW = clip_w;
	_ClipH = clip_h;

	if (glows != nullptr && glow_count > 0) {
		_Glows.assign(glows, glows + glow_count);
	} else {
		_Glows.clear();
	}

	_HazeParams = haze_params;
	if (haze_params.Active && haze_sources != nullptr && haze_count > 0) {
		_HazeSources.assign(haze_sources, haze_sources + haze_count);
	} else {
		_HazeSources.clear();
	}

	if (!_Glows.empty() || !_HazeSources.empty()) {
		_FreshPresents = 2;
	} else {
		_FreshPresents = 0;
	}
}

void GpuPost_Hold(bool hold)
{
	if (!hold) {
		_Held = false;
		_FreshPresents = 0;
		_WxHeld = false;
		_WxFresh = 0;
		return;
	}
	_Held = _FreshPresents > 0;
	_WxHeld = _WxFresh > 0;
}

void GpuPost_Set_Brightness(float brightness)
{
	_Brightness = std::clamp(brightness, 0.0f, 1.0f);
}

bool GpuPost_Get_Clip_Rect(int * x, int * y, int * w, int * h)
{
	if (!_Initialized || !_ProgramsReady || !_Enabled || _Brightness <= 0.001f) {
		return false;
	}
	if (_FreshPresents <= 0 && !_Held) {
		return false;
	}
	if (_ClipW <= 0 || _ClipH <= 0) {
		return false;
	}
	if (_Glows.empty() && _HazeSources.empty()) {
		return false;
	}
	if (x != nullptr) *x = _ClipX;
	if (y != nullptr) *y = _ClipY;
	if (w != nullptr) *w = _ClipW;
	if (h != nullptr) *h = _ClipH;
	return true;
}

static int _HazeShakeX = 0;
static int _HazeShakeY = 0;


void GpuPost_Set_Haze_Shake(int x, int y)
{
	_HazeShakeX = x;
	_HazeShakeY = y;
}


void GpuPost_Set_Haze_World(uint16_t geom_tex_idx, int x, int y, int w, int h, uint16_t depth_tex_idx, float depth_bias)
{
	bool const has_rect = w > 0 && h > 0;
	bool const geom_on = has_rect && geom_tex_idx != bgfx::kInvalidHandle;
	bool const depth_on = has_rect && depth_tex_idx != bgfx::kInvalidHandle;
	bool const any_on = geom_on || depth_on;
	_HazeGeom = geom_on ? geom_tex_idx : uint16_t(bgfx::kInvalidHandle);
	_HazeDepth = depth_on ? depth_tex_idx : uint16_t(bgfx::kInvalidHandle);
	_HazeDepthBias = depth_on ? depth_bias : 0.0f;
	_HazeWorldRect[0] = float(x);
	_HazeWorldRect[1] = float(y);
	_HazeWorldRect[2] = any_on ? 1.0f / float(w) : 0.0f;
	_HazeWorldRect[3] = any_on ? 1.0f / float(h) : 0.0f;
}

void GpuPost_Submit(
	uint16_t haze_view_id,
	uint16_t post_view_id,
	uint16_t scene_fb_idx,
	int frame_w,
	int frame_h,
	GpuPostRect const * pieces,
	int piece_count)
{
	FrameProf::Scope prof(FrameProf::S_Post_Sub);
	if (!_Initialized || !_ProgramsReady || !_Enabled || scene_fb_idx == bgfx::kInvalidHandle) {
		return;
	}
	if (_Brightness <= 0.001f || (_FreshPresents <= 0 && !_Held) || piece_count <= 0 || pieces == nullptr || frame_w <= 0 || frame_h <= 0) {
		if (!_Held && _FreshPresents > 0) {
			--_FreshPresents;
		}
		return;
	}

	bool const has_haze =
		_HazeParams.Active &&
		!_HazeSources.empty() &&
		_HazeParams.GridW > 1 &&
		_HazeParams.GridH > 1 &&
		bgfx::isValid(_HazeDepthSampler) &&
		bgfx::isValid(_HazeDepthParams);
	bool const has_glows = !_Glows.empty();

	if (!has_haze && !has_glows) {
		if (!_Held && _FreshPresents > 0) {
			--_FreshPresents;
		}
		return;
	}

	static std::vector<PostVertex> s_verts;
	bool haze_ready = false;

	if (has_haze && Ensure_Haze_Target(_HazeParams.GridW, _HazeParams.GridH)) {
		s_verts.clear();
		s_verts.reserve(_HazeSources.size() * 4);
		int const gw = _HazeParams.GridW;
		int const gh = _HazeParams.GridH;
		namespace HL = TibGlowLook;
		float const inv = 1.0f / float(HL::SCALE);
		float const rx = float(HL::RX) * _HazeParams.Reach;
		float const ry = float(HL::RY) * _HazeParams.Reach;
		for (GpuHazeSource const & src : _HazeSources) {
			if (src.Weight <= 0 || src.Species < 0 || src.Species > 2) {
				continue;
			}
			// The source's place in samples, unrounded, so the bell sits where the cell is and moves smoothly with the view.
			float const ci = float(src.AbsX) * inv - float(_HazeParams.BaseX);
			float const cj = float(src.AbsY) * inv - float(_HazeParams.BaseY);
			float const x0 = std::floor(ci) - std::ceil(rx);
			float const y0 = std::floor(cj) - std::ceil(ry);
			float const x1 = std::floor(ci) + std::ceil(rx) + 2.0f;
			float const y1 = std::floor(cj) + std::ceil(ry) + 2.0f;
			if (x1 < 0.0f || x0 >= float(gw) || y1 < 0.0f || y0 >= float(gh)) {
				continue;
			}
			float const c0 = (src.Species == 0) ? 1.0f : 0.0f;
			float const c1 = (src.Species == 1) ? 1.0f : 0.0f;
			float const c2 = (src.Species == 2) ? 1.0f : 0.0f;
			float const lift_norm = std::clamp(float(src.LiftPx) / 256.0f, 0.0f, 1.0f);
			Append_Quad(
				s_verts,
				x0, y0, x1, y1,
				x0 - 0.5f - ci, y0 - 0.5f - cj, x1 - 0.5f - ci, y1 - 0.5f - cj,
				float(src.Weight) * _Brightness, rx, ry, lift_norm,
				c0, c1, c2, 0.0f);
		}

		if (!s_verts.empty()) {
			bgfx::setViewFrameBuffer(haze_view_id, _HazeTarget);
			bgfx::setViewRect(haze_view_id, 0, 0, uint16_t(gw), uint16_t(gh));
			bgfx::setViewClear(haze_view_id, BGFX_CLEAR_COLOR, 0x00000000);
			Set_View_Ortho(haze_view_id, gw, gh);
			bgfx::touch(haze_view_id);

			uint64_t const add_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_ADD;
			Submit_Quad_Batch(haze_view_id, _HazeSplatProg, add_state, s_verts.data(), int(s_verts.size() / 4), false);
			haze_ready = true;
		}
	}

	bgfx::FrameBufferHandle const scene_fb{ scene_fb_idx };
	SceneGrid const & grid = Scene_Grid();
	int const scene_w = grid.Density > 1 ? grid.Width * grid.Density : frame_w;
	int const scene_h = grid.Density > 1 ? grid.Height * grid.Density : frame_h;
	bgfx::setViewFrameBuffer(post_view_id, scene_fb);
	bgfx::setViewRect(post_view_id, 0, 0, uint16_t(scene_w), uint16_t(scene_h));
	bgfx::setViewClear(post_view_id, BGFX_CLEAR_NONE);
	Set_View_Ortho(post_view_id, scene_w, scene_h, &grid);

	uint64_t const screen_state =
		BGFX_STATE_WRITE_RGB |
		BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_COLOR);

	if (haze_ready) {
		float const params0[4] = {
			float(_HazeParams.OriginX + _HazeShakeX),
			float(_HazeParams.OriginY + _HazeShakeY),
			float(_HazeParams.GridW),
			float(_HazeParams.GridH)
		};
		float const params1[4] = {
			1.0f / float(_HazeTexW),
			1.0f / float(_HazeTexH),
			float(_HazeParams.Peak) * Dev_Look(DEVLOOK_TIBERIUM),
			bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f
		};
		namespace HL = TibGlowLook;
		float const params2[4] = {
			float(HL::SCALE),
			HL::FULL * _HazeParams.Reach * _HazeParams.Reach,
			float(_HazeParams.BaseX),
			float(_HazeParams.BaseY)
		};
		// Isometric cell steps per sample (48 x 24 px per cell), night level and game seconds for drifting haze layers.
		float const cell_step_x = float(HL::SCALE) / 48.0f;
		float const cell_step_y = float(HL::SCALE) / 24.0f;
		float const night = std::clamp(_HazeParams.Night, 0.0f, 1.0f);
		static SkyClouds::DriftState haze;
		SkyClouds::Step_Drift(haze, _HazeParams.Seconds, _HazeParams.WindX, -_HazeParams.WindY, 1.0);
		float const wx = float(haze.OffA);
		float const wy = float(haze.OffB);
		float const params3[4] = {
			float(std::fmod(double(_HazeParams.Seconds) * double(HL::BREATH_RATE), 1000.0)),
			HL::BREATH,
			HL::WHITEN,
			HL::CURVE
		};
		float const params4[4] = { cell_step_x, cell_step_y, night, _HazeParams.Seconds };
		float const params5[4] = { wx, wy, HL::HAZE_WARP_SAMPLES * _HazeParams.Reach, 0.0f };
		float lean[2];
		TibGlow::Haze_Lean(_HazeParams.WindX, _HazeParams.WindY, lean);
		float const params6[4] = { lean[0] / float(HL::SCALE), lean[1] / float(HL::SCALE), HL::HAZE_MIST_HEIGHT, HL::HAZE_PLUME_HEIGHT };
		bgfx::setUniform(_HazeParams0, params0);
		bgfx::setUniform(_HazeParams1, params1);
		bgfx::setUniform(_HazeParams2, params2);
		bgfx::setUniform(_HazeParams3, params3);
		bgfx::setUniform(_HazeParams4, params4);
		bgfx::setUniform(_HazeParams5, params5);
		bgfx::setUniform(_HazeParams6, params6);
		bgfx::setUniform(_HazeWorld, _HazeWorldRect);
		float const eff_bias = (std::abs(_HazeDepthBias) > 1.0e-4f) ? _HazeDepthBias : _HazeParams.DepthBias;
		bgfx::TextureHandle const depth_h = { _HazeDepth };
		bgfx::TextureHandle const geom_h = { _HazeGeom };
		float const depth_params[4] = {
			eff_bias,
			(bgfx::isValid(depth_h) && _HazeWorldRect[2] > 0.0f) ? 1.0f : 0.0f,
			(bgfx::isValid(geom_h) && _HazeWorldRect[2] > 0.0f) ? 1.0f : 0.0f,
			1.0f + (HL::HAZE_FLOOR - 1.0f) * night
		};
		if (bgfx::isValid(_HazeDepthParams)) {
			bgfx::setUniform(_HazeDepthParams, depth_params);
		}

		s_verts.clear();
		s_verts.reserve(size_t(piece_count) * 4u);
		for (int i = 0; i < piece_count; ++i) {
			GpuPostRect const & p = pieces[i];
			if (p.X0 >= p.X1 || p.Y0 >= p.Y1) {
				continue;
			}
			Append_Quad(
				s_verts,
				float(p.X0), float(p.Y0), float(p.X1), float(p.Y1),
				float(p.X0), float(p.Y0), float(p.X1), float(p.Y1),
				0.0f, 0.0f, 0.0f, 0.0f,
				0.0f, 0.0f, 0.0f, 1.0f);
		}
		if (!s_verts.empty()) {
			Submit_Quad_Batch(post_view_id, _HazeResolveProg, screen_state, s_verts.data(), int(s_verts.size() / 4), true);
		}
	}

	if (has_glows) {
		s_verts.clear();
		s_verts.reserve(_Glows.size() * 4u);
		for (GpuGlow const & glow : _Glows) {
			int const rx = std::clamp(glow.Radius, 0, 96);
			if (rx < 2) {
				continue;
			}
			int const ry = std::max(1, rx / 2);
			long long const one = 256LL << 16;
			float const kx = float(one / (static_cast<long long>(rx) * rx));
			float const ky = float(one / (static_cast<long long>(ry) * ry));

			int const gx0 = glow.X - rx;
			int const gy0 = glow.Y - ry;
			int const gx1 = glow.X + rx + 1;
			int const gy1 = glow.Y + ry + 1;

			for (int i = 0; i < piece_count; ++i) {
				GpuPostRect const & p = pieces[i];
				int const x0 = std::max(gx0, p.X0);
				int const y0 = std::max(gy0, p.Y0);
				int const x1 = std::min(gx1, p.X1);
				int const y1 = std::min(gy1, p.Y1);
				if (x0 >= x1 || y0 >= y1) {
					continue;
				}
				Append_Quad(
					s_verts,
					float(x0), float(y0), float(x1), float(y1),
					float(x0 - glow.X), float(y0 - glow.Y), float(x1 - glow.X), float(y1 - glow.Y),
					kx, ky, float(rx), float(ry),
					float(glow.Red) * _Brightness, float(glow.Green) * _Brightness, float(glow.Blue) * _Brightness, 255.0f);
			}
		}
		if (!s_verts.empty()) {
			Submit_Quad_Batch(post_view_id, _GlowProg, screen_state, s_verts.data(), int(s_verts.size() / 4), false);
		}
	}

	if (!_Held && _FreshPresents > 0) {
		--_FreshPresents;
	}
}


/*
 * ============================================================================================
 *  Weather layer (ion.cpp Weather_Render, GPU path). Render-only.
 * ============================================================================================
 */

namespace {

/// Submits quads once per scissor piece from one transient allocation per batch.
static void Submit_Weather_Quads(bgfx::ViewId view_id, uint64_t state, PostVertex const * verts, int quad_count, GpuPostRect const * pieces, int piece_count)
{
	int offset = 0;
	while (offset < quad_count) {
		int const want = std::min(quad_count - offset, TransientBuf::MAX_QUADS_PER_BATCH);
		uint32_t const max_v = TransientBuf::Avail_Vertices(uint32_t(want) * 4u, _Layout);
		uint32_t const max_i = TransientBuf::Avail_Indices(uint32_t(want) * 6u);
		int const batch = int(std::min<uint32_t>(max_v / 4u, max_i / 6u));
		if (batch <= 0) {
			break;
		}

		bgfx::TransientVertexBuffer tvb;
		bgfx::TransientIndexBuffer tib;
		bgfx::allocTransientVertexBuffer(&tvb, uint32_t(batch) * 4u, _Layout);
		bgfx::allocTransientIndexBuffer(&tib, uint32_t(batch) * 6u);
		if (!TransientBuf::Granted(tvb, tib, batch, 4u, 6u, _Layout.getStride())) {
			break;
		}
		std::memcpy(tvb.data, verts + size_t(offset) * 4u, size_t(batch) * 4u * sizeof(PostVertex));
		uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
		for (int i = 0; i < batch; ++i) {
			uint16_t const base = uint16_t(i * 4);
			idx[i * 6 + 0] = uint16_t(base + 0);
			idx[i * 6 + 1] = uint16_t(base + 1);
			idx[i * 6 + 2] = uint16_t(base + 2);
			idx[i * 6 + 3] = uint16_t(base + 0);
			idx[i * 6 + 4] = uint16_t(base + 2);
			idx[i * 6 + 5] = uint16_t(base + 3);
		}

		bool need_bank = false;
		if (bgfx::isValid(_WeatherBankProg)) {
			for (int qi = 0; qi < batch; ++qi) {
				float const t0 = verts[size_t(offset + qi) * 4u].T0;
				float const code = std::floor((t0 + 0.5f) / 16.0f);
				if (t0 - code * 16.0f > 8.5f && t0 - code * 16.0f < 9.5f) {
					need_bank = true;
					break;
				}
			}
		}
		bgfx::ProgramHandle const wprog = need_bank ? _WeatherBankProg : _WeatherProg;

		for (int pi = 0; pi < piece_count; ++pi) {
			GpuPostRect const & p = pieces[pi];
			int sx = 0, sy = 0, sw = 0, sh = 0;
			if (!Scene_Scissor(p.X0, p.Y0, p.X1, p.Y1, sx, sy, sw, sh)) {
				continue;
			}
			bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
			bgfx::setVertexBuffer(0, &tvb);
			bgfx::setIndexBuffer(&tib);
			bgfx::TextureHandle const depth = { _WxDepthIdx };
			bgfx::setTexture(0, _WxDepthSampler, bgfx::isValid(depth) ? depth : _WxDepthDummy, BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			bgfx::setUniform(_WxDepthParams, _WxDepthUniform);
			bgfx::setState(state);
			bgfx::submit(view_id, wprog);
		}
		offset += batch;
	}
}

static bool Weather_Live(void)
{
	if (!_Initialized || !_WeatherReady || !_Enabled || _Brightness <= 0.001f) {
		return false;
	}
	if (_WxFresh <= 0 && !_WxHeld) {
		return false;
	}
	return _Wx.ClipW > 0 && _Wx.ClipH > 0;
}

/// One flat quad over the clip rectangle with the given kind-3 colour.
static void Flat_Quad(PostVertex * out, float r, float g, float b, float a)
{
	float const x0 = float(_Wx.ClipX);
	float const y0 = float(_Wx.ClipY);
	float const x1 = float(_Wx.ClipX + _Wx.ClipW);
	float const y1 = float(_Wx.ClipY + _Wx.ClipH);
	out[0] = PostVertex{ x0, y0, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a };
	out[1] = PostVertex{ x1, y0, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a };
	out[2] = PostVertex{ x1, y1, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a };
	out[3] = PostVertex{ x0, y1, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a };
}

} // namespace

bool GpuPost_Weather_Available(void)
{
	return _Initialized && _WeatherReady && _Enabled;
}

void GpuPost_Set_Weather(int offset_x, GpuWeatherFrame const & frame)
{
	_Wx = frame;
	_Wx.ClipX += offset_x;
	_Wx.FlashX += float(offset_x);
	float const dx = float(offset_x);
	for (int layer = 0; layer < GPU_WEATHER_LAYERS; ++layer) {
		std::vector<PostVertex> & dst = _WxVerts[layer];
		dst.clear();
		int const quads = std::max(frame.QuadCount[layer], 0);
		if (frame.Verts[layer] != nullptr && quads > 0) {
			static_assert(sizeof(GpuWeatherVertex) == sizeof(PostVertex), "weather vertex layout");
			dst.resize(size_t(quads) * 4u);
			std::memcpy(dst.data(), frame.Verts[layer], size_t(quads) * 4u * sizeof(PostVertex));
			for (PostVertex & v : dst) {
				v.X += dx;
			}
		}
		_Wx.Verts[layer] = nullptr;
		_Wx.QuadCount[layer] = quads;
	}
	_WxFresh = 3;
}

bool GpuPost_Get_Weather_Rect(int * x, int * y, int * w, int * h)
{
	if (!Weather_Live()) {
		return false;
	}
	if (x != nullptr) *x = _Wx.ClipX;
	if (y != nullptr) *y = _Wx.ClipY;
	if (w != nullptr) *w = _Wx.ClipW;
	if (h != nullptr) *h = _Wx.ClipH;
	return true;
}

void GpuPost_Set_Weather_Depth(uint16_t depth_tex_idx, int origin_x, int origin_y, int width, int height)
{
	bgfx::TextureHandle const depth = { depth_tex_idx };
	if (!bgfx::isValid(depth) || width <= 0 || height <= 0) {
		_WxDepthIdx = bgfx::kInvalidHandle;
		_WxDepthUniform[0] = 0.0f;
		_WxDepthUniform[1] = 0.0f;
		_WxDepthUniform[2] = 0.0f;
		_WxDepthUniform[3] = 0.0f;
		return;
	}
	_WxDepthIdx = depth_tex_idx;
	_WxDepthUniform[0] = float(origin_x);
	_WxDepthUniform[1] = float(origin_y);
	_WxDepthUniform[2] = 1.0f / float(width);
	_WxDepthUniform[3] = 1.0f / float(height);
}

// How strongly each channel is taken at this brightness of the picture.
static void Weather_Grade(float brightness, float (&grade)[3])
{
	float const share = brightness * Dev_Look(DEVLOOK_WEATHER);
	for (int c = 0; c < 3; ++c) {
		grade[c] = std::max(1.0f + (std::clamp(_Wx.Grade[c], 0.0f, 2.0f) - 1.0f) * share, 0.0f);
	}
}

void GpuPost_World_Grade(float (&grade)[3])
{
	std::fill(std::begin(grade), std::end(grade), 1.0f);
	if (Weather_Live()) {
		Weather_Grade(1.0f, grade);
	}
	for (float & channel : grade) {
		channel = std::clamp(channel, 0.4f, 1.9f);
	}
}

/// <summary>
/// The world grade: a per-channel multiply of everything drawn so far (the CPU composite or the
/// GPU world target), before the glows, lights, clouds and weather. Channels above 1 are raised
/// first (dst + dst * (g - 1)), then channels below 1 are lowered (dst * g), so each channel
/// ends at dst * g whatever the mix.
/// </summary>
void GpuPost_Submit_Grade(uint16_t view_id, GpuPostRect const * pieces, int piece_count)
{
	if (!Weather_Live() || pieces == nullptr || piece_count <= 0) {
		return;
	}
	float g[3];
	Weather_Grade(_Brightness, g);
	PostVertex quad[4];
	if (g[0] > 1.002f || g[1] > 1.002f || g[2] > 1.002f) {
		Flat_Quad(quad, std::max(g[0] - 1.0f, 0.0f), std::max(g[1] - 1.0f, 0.0f), std::max(g[2] - 1.0f, 0.0f), 1.0f);
		uint64_t const raise = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_ONE);
		Submit_Weather_Quads(view_id, raise, quad, 1, pieces, piece_count);
	}
	if (g[0] < 0.998f || g[1] < 0.998f || g[2] < 0.998f) {
		Flat_Quad(quad, std::min(g[0], 1.0f), std::min(g[1], 1.0f), std::min(g[2], 1.0f), 1.0f);
		uint64_t const lower = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_ZERO);
		Submit_Weather_Quads(view_id, lower, quad, 1, pieces, piece_count);
	}
}

/// <summary>
/// HDR10 flash hold-back: splits the additive layer into the sky flash quads (flat quads marked with
/// GPU_WEATHER_SKY_FLASH_MARK, kept in _FlashSky) and the rest (_FlashKeep). False when there is no sky flash.
/// </summary>
static bool Defer_Sky_Flash(PostVertex const * verts, int quads)
{
	_FlashKeep.clear();
	bool found = false;
	for (int qi = 0; qi < quads; ++qi) {
		PostVertex const & v = verts[size_t(qi) * 4u];
		float const code = std::floor((v.T0 + 0.5f) / 16.0f);
		bool const sky = std::fabs(v.T0 - code * 16.0f - 3.0f) < 0.25f && v.T3 == GPU_WEATHER_SKY_FLASH_MARK;
		std::vector<PostVertex> & to = sky ? _FlashSky : _FlashKeep;
		to.insert(to.end(), verts + size_t(qi) * 4u, verts + size_t(qi) * 4u + 4u);
		found = found || sky;
	}
	return(found);
}

void GpuPost_Set_Flash_Deferred(bool on)
{
	_FlashDeferred = on;
}

bool GpuPost_Flash_Pending(void)
{
	return(_FlashDeferred && !_FlashPieces.empty() && (!_FlashSky.empty() || !_FlashStorm.empty()));
}

/// <summary>
/// Draws the lightning flashes GpuPost_Submit_Weather held back, as it would have drawn them: the sky flash
/// (additive, scaled by the world's dimming, which it would otherwise have gone under), then the storm flash
/// (multiplying, so the dimming commutes with it). Clears them.
/// </summary>
void GpuPost_Submit_Flash(uint16_t view_id, float brightness)
{
	if (GpuPost_Flash_Pending() && _WeatherReady) {
		GpuPostRect const * pieces = _FlashPieces.data();
		int const piece_count = int(_FlashPieces.size());
		if (!_FlashSky.empty()) {
			float const k = std::clamp(brightness, 0.0f, 1.0f);
			if (k < 0.999f) {
				for (PostVertex & v : _FlashSky) {
					v.R *= k;
					v.G *= k;
					v.B *= k;
				}
			}
			Submit_Weather_Quads(view_id, BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE),
				_FlashSky.data(), int(_FlashSky.size() / 4u), pieces, piece_count);
		}
		if (!_FlashStorm.empty()) {
			Submit_Weather_Quads(view_id, BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_ONE),
				_FlashStorm.data(), 1, pieces, piece_count);
		}
	}
	_FlashSky.clear();
	_FlashStorm.clear();
	_FlashPieces.clear();
}

/// <summary>
/// Precipitation, splashes and sand (premultiplied alpha), spores and glints (additive), then
/// the lightning flash (dst * (1 + gain), black stays black). Drawn before the soft shroud, so the
/// shroud's own transmission clips all of it per pixel at the explored edge and the map border.
/// </summary>
void GpuPost_Submit_Weather(uint16_t view_id, GpuPostRect const * pieces, int piece_count)
{
	_FlashSky.clear();
	_FlashStorm.clear();
	_FlashPieces.clear();
	if (Weather_Live() && pieces != nullptr && piece_count > 0) {
		uint64_t const alpha_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
		uint64_t const add_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE);
		static std::vector<PostVertex> s_scaled;
		float const weather_k = Dev_Look(DEVLOOK_WEATHER);
		float const fade = _Brightness * weather_k;
		for (int layer = 0; layer < GPU_WEATHER_LAYERS; ++layer) {
			std::vector<PostVertex> const & src = _WxVerts[layer];
			int const quads = int(src.size() / 4u);
			if (quads <= 0) {
				continue;
			}
			PostVertex const * verts = src.data();
			if (_Brightness < 0.999f || weather_k != 1.0f) {
				s_scaled.assign(src.begin(), src.end());
				for (PostVertex & v : s_scaled) {
					// Premultiplied: colour and alpha scale together, the alpha held to 1.
					float const k = v.A > 0.0f ? std::min(fade, 1.0f / v.A) : fade;
					v.A *= layer == GPU_WEATHER_ADD ? fade : k;
					if (layer == GPU_WEATHER_ADD) {
						v.R *= fade;
						v.G *= fade;
						v.B *= fade;
					} else if (weather_k != 1.0f) {
						v.R *= k;
						v.G *= k;
						v.B *= k;
					}
				}
				verts = s_scaled.data();
			}
			if (_FlashDeferred && layer == GPU_WEATHER_ADD && Defer_Sky_Flash(verts, quads)) {
				if (!_FlashKeep.empty()) {
					Submit_Weather_Quads(view_id, add_state, _FlashKeep.data(), int(_FlashKeep.size() / 4u), pieces, piece_count);
				}
				continue;
			}
			Submit_Weather_Quads(view_id, layer == GPU_WEATHER_ADD ? add_state : alpha_state, verts, quads, pieces, piece_count);
		}

		float const far_gain = std::max(_Wx.FlashFar, 0.0f) * fade;
		float const near_gain = std::max(_Wx.FlashNear, _Wx.FlashFar) * fade;
		if (near_gain > 0.002f) {
			PostVertex quad[4];
			float const x0 = float(_Wx.ClipX);
			float const y0 = float(_Wx.ClipY);
			float const x1 = float(_Wx.ClipX + _Wx.ClipW);
			float const y1 = float(_Wx.ClipY + _Wx.ClipH);
			float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
			float near_k = far_gain;
			if (_Wx.FlashRadius > 1.0f) {
				// Strike-centred iso ellipse: twice as wide as tall, like the ground plane.
				u0 = (x0 - _Wx.FlashX) / _Wx.FlashRadius;
				u1 = (x1 - _Wx.FlashX) / _Wx.FlashRadius;
				v0 = (y0 - _Wx.FlashY) * 2.0f / _Wx.FlashRadius;
				v1 = (y1 - _Wx.FlashY) * 2.0f / _Wx.FlashRadius;
				near_k = near_gain;
			}
			float const r = _Wx.FlashColor[0];
			float const g = _Wx.FlashColor[1];
			float const b = _Wx.FlashColor[2];
			quad[0] = PostVertex{ x0, y0, u0, v0, 4.0f, far_gain, near_k, 0.0f, r, g, b, 0.0f };
			quad[1] = PostVertex{ x1, y0, u1, v0, 4.0f, far_gain, near_k, 0.0f, r, g, b, 0.0f };
			quad[2] = PostVertex{ x1, y1, u1, v1, 4.0f, far_gain, near_k, 0.0f, r, g, b, 0.0f };
			quad[3] = PostVertex{ x0, y1, u0, v1, 4.0f, far_gain, near_k, 0.0f, r, g, b, 0.0f };
			uint64_t const brighten = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_ONE);
			if (_FlashDeferred) {
				_FlashStorm.assign(quad, quad + 4);
			} else {
				Submit_Weather_Quads(view_id, brighten, quad, 1, pieces, piece_count);
			}
		}
		if (_FlashDeferred && (!_FlashSky.empty() || !_FlashStorm.empty())) {
			_FlashPieces.assign(pieces, pieces + piece_count);
		}
	}

	if (!_WxHeld && _WxFresh > 0) {
		--_WxFresh;
	}
}


/*
 * ============================================================================================
 *  GPU world view: CPU overlay layer (Stage 5, slice 2). Render-only.
 * ============================================================================================
 */

bool GpuPost_Overlay_Available(void)
{
	// The post layer must be on too: otherwise the glows, haze and weather fall back to CPU pixel
	// passes into the composite, which then holds no world to blend them over.
	return _Initialized && _ProgramsReady && _Enabled && bgfx::isValid(_KeyProg) && _WeatherReady && bgfx::isValid(_GlowProg) && _Brightness >= 0.999f;
}

void GpuPost_Begin_Overlay_Frame(void)
{
	extern bool Backend_Zoom_Indicators_Eligible(void);
	bool zoom_pass = false;
	if (GpuSprite_Skip_Cpu && GpuPost_Overlay_Available() && Backend_Zoom_Indicators_Eligible()) {
		float sx = 0.0f, sy = 0.0f, sw = 0.0f, sh = 0.0f;
		Camera_Zoom_Shown(sx, sy, sw, sh);
		Rect const & full = Tactical_Screen_Rect();
		zoom_pass = sw > 0.0f && sh > 0.0f && full.Width > 0 && full.Height > 0
			&& (sw < (float)full.Width - 0.001f || sh < (float)full.Height - 0.001f);
	}
	UnitInd_Begin_Zoomed(zoom_pass);
	for (int layer = 0; layer < GPU_WEATHER_LAYERS; ++layer) {
		_OvVerts[layer].clear();
	}
	_ZoneVerts.clear();
	_GroundGlows.clear();
	for (int list = 0; list < GPU_FX_LISTS; ++list) {
		_FxVerts[list].clear();
		_FxCodes[list].clear();
	}
	_FxSceneVerts.clear();
	_FxSceneCodes.clear();
	_FxMeshCloaks.clear();
	_FxSceneWantsAir = false;
	_FxCloakGroups.clear();
	_FxAtmosOn = false;
	_FxMutantOn = false;
	_FxGroundOn = false;
	GpuCfx_Begin_Frame();	// Combat effects layer (gpucfx.h): same lifetime as these lists.
	++_FxSerial;
	if (_FxSerial == 0) {
		_FxSerial = 1;
	}
}

void GpuPost_Add_Overlay_Line(float x0, float y0, float x1, float y1, float half_width, float r, float g, float b, float a, int layer, float z0, float z1)
{
	if (layer < 0 || layer >= GPU_WEATHER_LAYERS || a <= 0.0f || half_width <= 0.0f) {
		return;
	}
	float const dx = x1 - x0;
	float const dy = y1 - y0;
	float const len = std::sqrt(dx * dx + dy * dy);
	if (len < 0.001f) {
		return;
	}
	float const ux = dx / len;
	float const uy = dy / len;
	float const nx = -uy;
	float const ny = ux;

	/*
	 * A streak (fs_weather kind 0, or kind 5 when depth-tested) from half a pixel before the
	 * start to 1.5 pixels past the end: its head ramp is full from the start point on and its
	 * 2 px tail ramp is full up to half a pixel before the end point, so the ends fade over
	 * about one pixel as the CPU's coverage does. Across, coverage is half_width + 0.5 - distance.
	 */
	float const slen = len + 2.0f;
	float const sx = x0 - ux * 0.5f;
	float const sy = y0 - uy * 0.5f;
	float const ex = x1 + ux * 1.5f;
	float const ey = y1 + uy * 1.5f;
	float const ax = sx - ux;
	float const ay = sy - uy;
	float const pa = -1.0f / slen;
	float const across = half_width + 1.0f;
	bool const depth = z0 > 0.0f && z1 > 0.0f;
	float const dz = depth ? (z1 - z0) / len : 0.0f;
	float const d0 = depth ? std::clamp((z0 - dz * 1.5f + 0.25f) / 65535.0f, 1.0f / 65535.0f, 1.0f) : 1.0f;
	float const d1 = depth ? std::clamp((z1 + dz * 1.5f + 0.25f) / 65535.0f, 1.0f / 65535.0f, 1.0f) : 1.0f;
	float const kind = depth ? 5.0f : 0.0f;
	std::vector<PostVertex> & out = _OvVerts[layer];
	out.push_back(PostVertex{ ax + nx * across, ay + ny * across, across, pa, kind, half_width, slen, d0, r, g, b, a });
	out.push_back(PostVertex{ ax - nx * across, ay - ny * across, -across, pa, kind, half_width, slen, d0, r, g, b, a });
	out.push_back(PostVertex{ ex - nx * across, ey - ny * across, -across, 1.0f, kind, half_width, slen, d1, r, g, b, a });
	out.push_back(PostVertex{ ex + nx * across, ey + ny * across, across, 1.0f, kind, half_width, slen, d1, r, g, b, a });
}

void GpuPost_Add_Overlay_Rect(float x0, float y0, float x1, float y1, float r, float g, float b, float a)
{
	if (x1 <= x0 || y1 <= y0 || a <= 0.0f) {
		return;
	}
	std::vector<PostVertex> & out = _OvVerts[GPU_WEATHER_ALPHA];
	out.push_back(PostVertex{ x0, y0, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a });
	out.push_back(PostVertex{ x1, y0, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a });
	out.push_back(PostVertex{ x1, y1, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a });
	out.push_back(PostVertex{ x0, y1, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a });
}

void GpuPost_Add_Overlay_Quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, float r, float g, float b, float a)
{
	if (a <= 0.0f) {
		return;
	}
	std::vector<PostVertex> & out = _OvVerts[GPU_WEATHER_ALPHA];
	out.push_back(PostVertex{ x0, y0, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a });
	out.push_back(PostVertex{ x1, y1, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a });
	out.push_back(PostVertex{ x2, y2, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a });
	out.push_back(PostVertex{ x3, y3, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a });
}

// One quad of fs_weather kind 10: a five-pointed star, tip up, whose edge fades over one pixel. pad > 0 draws its
// border instead (the star grown by 1.15 pad joined with a band of half width pad along its outline).
void GpuPost_Add_Overlay_Star(float cx, float cy, float r_out, float r_in, float pad, float r, float g, float b, float a)
{
	if (a <= 0.0f || r_out <= 0.0f) {
		return;
	}
	float const h = r_out + 1.15f * pad + 1.5f;
	std::vector<PostVertex> & out = _OvVerts[GPU_WEATHER_ALPHA];
	out.push_back(PostVertex{ cx - h, cy - h, -h, -h, 10.0f, r_out, r_in, pad, r, g, b, a });
	out.push_back(PostVertex{ cx + h, cy - h,  h, -h, 10.0f, r_out, r_in, pad, r, g, b, a });
	out.push_back(PostVertex{ cx + h, cy + h,  h,  h, 10.0f, r_out, r_in, pad, r, g, b, a });
	out.push_back(PostVertex{ cx - h, cy + h, -h,  h, 10.0f, r_out, r_in, pad, r, g, b, a });
}

void GpuPost_Add_Zone_Rect(float x0, float y0, float x1, float y1, float r, float g, float b, float a)
{
	if (x1 <= x0 || y1 <= y0 || a <= 0.0f) {
		return;
	}
	_ZoneVerts.push_back(PostVertex{ x0, y0, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a });
	_ZoneVerts.push_back(PostVertex{ x1, y0, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a });
	_ZoneVerts.push_back(PostVertex{ x1, y1, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a });
	_ZoneVerts.push_back(PostVertex{ x0, y1, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, 0.0f, r, g, b, a });
}

void GpuPost_Submit_Zone_Tint(uint16_t view_id, int origin_x, int origin_y, GpuPostRect const * pieces, int piece_count, float brightness)
{
	if (!_Initialized || !_WeatherReady || _ZoneVerts.empty() || pieces == nullptr || piece_count <= 0) {
		return;
	}
	float const dim = std::clamp(brightness, 0.0f, 1.0f);
	static std::vector<PostVertex> s_moved;
	s_moved = _ZoneVerts;
	for (PostVertex & v : s_moved) {
		v.X += float(origin_x);
		v.Y += float(origin_y);
		v.R *= dim;
		v.G *= dim;
		v.B *= dim;
	}
	uint64_t const alpha_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
	Submit_Weather_Quads(view_id, alpha_state, s_moved.data(), int(s_moved.size() / 4u), pieces, piece_count);
}

void GpuPost_Set_Ground_Glows(GpuGlow const * glows, int count)
{
	if (glows != nullptr && count > 0) {
		_GroundGlows.assign(glows, glows + count);
	} else {
		_GroundGlows.clear();
	}
}

static void Submit_Fx_List(int list, bgfx::ViewId view_id, float dx, float dy, GpuPostRect const * pieces, int piece_count, float brightness = 1.0f);
static void Prepare_Fx_Copy(bgfx::ViewId view_id);

void GpuPost_Submit_Ground_Glows(uint16_t view_id, int width, int height)
{
	Prepare_Fx_Copy(view_id);
	/*
	 * The sprite pass calls this once per drawn frame, before its sprites, in the view of the
	 * world target: the world effects drawn after the sprites go into the same view
	 * (GpuPost_Submit_World_Fx), and the ground effects go in now, after the ground glows (the
	 * CPU draws its ground marks after Glow_Draw and before the objects).
	 */
	_FxWorldPending = true;
	_FxWorldView = view_id;
	struct GroundFx {
		uint16_t View;
		~GroundFx() {
			Submit_Fx_List(GPU_FX_GROUND, View, 0.0f, 0.0f, nullptr, 0);
			uint16_t const gtex = _FxCopyReady ? _FxCopy.idx : bgfx::kInvalidHandle;
			GpuCfx_Submit(GPU_CFX_GROUND, View, 0.0f, 0.0f, nullptr, 0, bgfx::kInvalidHandle, 0, 0, 1.0f, gtex, _FxCopyW / _FxCopySs, _FxCopyH / _FxCopySs, _FxCopySs);	// Stains, scorch, burrow crust (gpucfx.h).
		}
	} ground_fx = { view_id };

	if (_GroundGlows.empty() || !bgfx::isValid(_GlowProg) || width <= 0 || height <= 0) {
		return;
	}

	/*
	 * The same quads and screen blend as the post glows (and so as the CPU's Glow_Draw), drawn
	 * into the world target before the sprites, so structures and vehicles stand above the light
	 * as they do on the CPU. Not dimmed by the backdrop brightness: that applies to the scene.
	 */
	static std::vector<PostVertex> s_verts;
	s_verts.clear();
	s_verts.reserve(_GroundGlows.size() * 4u);
	for (GpuGlow const & glow : _GroundGlows) {
		int const rx = std::clamp(glow.Radius, 0, 96);
		if (rx < 2) {
			continue;
		}
		int const ry = std::max(1, rx / 2);
		long long const one = 256LL << 16;
		float const kx = float(one / (static_cast<long long>(rx) * rx));
		float const ky = float(one / (static_cast<long long>(ry) * ry));
		int const x0 = std::max(glow.X - rx, 0);
		int const y0 = std::max(glow.Y - ry, 0);
		int const x1 = std::min(glow.X + rx + 1, width);
		int const y1 = std::min(glow.Y + ry + 1, height);
		if (x0 >= x1 || y0 >= y1) {
			continue;
		}
		Append_Quad(
			s_verts,
			float(x0), float(y0), float(x1), float(y1),
			float(x0 - glow.X), float(y0 - glow.Y), float(x1 - glow.X), float(y1 - glow.Y),
			kx, ky, float(rx), float(ry),
			float(glow.Red), float(glow.Green), float(glow.Blue), 255.0f);
	}
	if (!s_verts.empty()) {
		uint64_t const screen_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_COLOR);
		Submit_Quad_Batch(view_id, _GlowProg, screen_state, s_verts.data(), int(s_verts.size() / 4), false);
	}
}

static GpuPostRect const * _KeyClips = nullptr;
static int _KeyClipCount = -1;


void GpuPost_Set_Key_Clips(GpuPostRect const * clips, int count)
{
	_KeyClips = clips;
	_KeyClipCount = count;
}


void GpuPost_Submit_Overlay(uint16_t view_id, int origin_x, int origin_y, uint16_t frame_tex_idx, int frame_w, int frame_h, int rect_x, int rect_y, int rect_w, int rect_h, unsigned int key565, bool dimmed, GpuPostRect const * pieces, int piece_count)
{
	(void)dimmed;
	if (!_Initialized || pieces == nullptr || piece_count <= 0) {
		return;
	}

	/*
	 * Lines and translucent fills first, so the CPU overlay (end markers, text over a tooltip's
	 * box) lands on top of them as it did when everything was drawn into the composite.
	 */
	if (_WeatherReady) {
		static std::vector<PostVertex> s_moved;
		// When recording into the separated zoomed UI target (_OverlayCoverage), additive weapon/zone glows stay alpha 0 so they composite purely additively under (ONE, INV_SRC_ALPHA).
		uint64_t const alpha_a = (_InterfaceAlpha || _OverlayCoverage) ? BGFX_STATE_WRITE_A : 0;
		uint64_t const add_a = (_InterfaceAlpha && !_OverlayCoverage) ? BGFX_STATE_WRITE_A : 0;
		uint64_t const states[GPU_WEATHER_LAYERS] = {
			alpha_a | BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA),
			add_a | BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE)
		};
		for (int layer = 0; layer < GPU_WEATHER_LAYERS; ++layer) {
			if (_OvVerts[layer].empty()) {
				continue;
			}
			s_moved = _OvVerts[layer];
			for (PostVertex & v : s_moved) {
				v.X += float(origin_x);
				v.Y += float(origin_y);
			}
			// The translucent layer is interface (order lines, grids, rings, fills); the additive one is weapon light (laser beams), world.
			Submit_Weather_Quads(view_id, states[layer], s_moved.data(), int(s_moved.size() / 4), pieces, piece_count);
		}
	}

	if (_KeyClipCount >= 0) {
		pieces = _KeyClips;
		piece_count = _KeyClipCount;
	}
	if (!bgfx::isValid(_KeyProg) || frame_w <= 0 || frame_h <= 0 || rect_w <= 0 || rect_h <= 0) {
		return;
	}
	float const x0 = float(rect_x);
	float const y0 = float(rect_y);
	float const x1 = float(rect_x + rect_w);
	float const y1 = float(rect_y + rect_h);
	float const u0 = x0 / float(frame_w);
	float const v0 = y0 / float(frame_h);
	float const u1 = x1 / float(frame_w);
	float const v1 = y1 / float(frame_h);
	PostVertex quad[4] = {
		PostVertex{ x0, y0, u0, v0, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f },
		PostVertex{ x1, y0, u1, v0, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f },
		PostVertex{ x1, y1, u1, v1, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f },
		PostVertex{ x0, y1, u0, v1, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f }
	};

	/*
	 * The key as the frame texture samples it: 5/6/5 bits over their maximum (a widened 8-bit
	 * frame differs by under 0.001). The tolerance is under half of one 6-bit step, so only the
	 * key itself is left out.
	 */
	float const key[4] = {
		float((key565 >> 11) & 0x1Fu) / 31.0f,
		float((key565 >> 5) & 0x3Fu) / 63.0f,
		float(key565 & 0x1Fu) / 31.0f,
		0.4f / 63.0f
	};
	bgfx::TextureHandle const frame = { frame_tex_idx };
	for (int pi = 0; pi < piece_count; ++pi) {
		GpuPostRect const & p = pieces[pi];
		if (p.X0 >= p.X1 || p.Y0 >= p.Y1 || TransientBuf::Avail_Vertices(4, _Layout) < 4 || TransientBuf::Avail_Indices(6) < 6) {
			continue;
		}
		bgfx::TransientVertexBuffer tvb;
		bgfx::TransientIndexBuffer tib;
		bgfx::allocTransientVertexBuffer(&tvb, 4, _Layout);
		bgfx::allocTransientIndexBuffer(&tib, 6);
		std::memcpy(tvb.data, quad, sizeof(quad));
		uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
		idx[0] = 0;
		idx[1] = 1;
		idx[2] = 2;
		idx[3] = 0;
		idx[4] = 2;
		idx[5] = 3;
		int sx = 0, sy = 0, sw = 0, sh = 0;
		if (!Scene_Scissor(p.X0, p.Y0, p.X1, p.Y1, sx, sy, sw, sh)) {
			continue;
		}
		bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
		bgfx::setVertexBuffer(0, &tvb);
		bgfx::setIndexBuffer(&tib);
		bgfx::setTexture(0, _KeySampler, frame, BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		bgfx::setUniform(_KeyParams, key);
		bgfx::setState((_InterfaceAlpha || _OverlayCoverage) ? (BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A) : BGFX_STATE_WRITE_RGB);
		bgfx::submit(view_id, _KeyProg);
	}
}


/*
 * ============================================================================================
 *  GPU world view effects (GpuPost_Fx_*). Render-only.
 * ============================================================================================
 */

bool GpuPost_Fx_Recording(void)
{
	return GpuSprite_Skip_Cpu && _Initialized && bgfx::isValid(_FxProg);
}

unsigned GpuPost_Fx_Serial(void)
{
	return _FxSerial;
}

float GpuPost_Fx_Depth_From_Cpu(int cpu_z)
{
	// The CPU value is ScrollOffset - (row - bounds) based; the terrain pass uses
	// 0x8000 - tactical row (gpusprite.cpp GPU_SCROLL). Same row term, only the constant moves.
	int scroll = 0x8000;
	int bounds_y = TacticalRect.Y;
	if (DepthBuffer != nullptr) {
		scroll = DepthBuffer->Get_Scroll();
		bounds_y = DepthBuffer->Get_Bounds().Y;
	}
	return float(cpu_z - scroll + 0x8000 - bounds_y + TacticalRect.Y);
}

namespace {

/// The clip-space depth vs_worldfx writes for a depth in the terrain pass's domain. A quarter
/// step above the integer, as fs_gpusprite.sc, so a tie with the buffer fails "z < buffer".
static float Fx_Clip_Depth(float z)
{
	if (z <= GPU_FX_NO_DEPTH * 0.5f) {
		return 0.0f;
	}
	float d = std::clamp((z + 0.25f) / 65535.0f, 0.0f, 1.0f);
	if (bgfx::getCaps()->homogeneousDepth) {
		d = d * 2.0f - 1.0f;
	}
	return d;
}

static bool Fx_Accept(int list, int blend, float a)
{
	return list >= 0 && list < GPU_FX_LISTS && blend >= GPU_FX_ALPHA && blend <= GPU_FX_GAIN && a > 0.002f && bgfx::isValid(_FxProg);
}

static uint8_t Fx_Code(int list, int blend, float z)
{
	bool const depth = list != GPU_FX_LIGHT && z > GPU_FX_NO_DEPTH * 0.5f;
	return uint8_t(blend | (depth ? GPU_FX_CODE_DEPTH : 0));
}

/// An axis-aligned quad round (cx, cy), half extents ex, ey, with local coordinates lx, ly at
/// the right/bottom edge (negated at the left/top).
static void Fx_Box(int list, uint8_t code, float cx, float cy, float ex, float ey, float lx, float ly, float kind, float p1, float p2, float z, float r, float g, float b, float a)
{
	std::vector<PostVertex> & out = _FxVerts[list];
	float const d = Fx_Clip_Depth(z);
	out.push_back(PostVertex{ cx - ex, cy - ey, -lx, -ly, kind, p1, p2, d, r, g, b, a });
	out.push_back(PostVertex{ cx + ex, cy - ey, lx, -ly, kind, p1, p2, d, r, g, b, a });
	out.push_back(PostVertex{ cx + ex, cy + ey, lx, ly, kind, p1, p2, d, r, g, b, a });
	out.push_back(PostVertex{ cx - ex, cy + ey, -lx, ly, kind, p1, p2, d, r, g, b, a });
	_FxCodes[list].push_back(code);
}

static uint64_t Fx_State(uint8_t code, bool dim = false)
{
	uint64_t state = BGFX_STATE_WRITE_RGB;
	if ((code & GPU_FX_CODE_DISPLACE) != 0) {
		return state | BGFX_STATE_DEPTH_TEST_LESS;	// Replaces the pixel, as the CPU's fetch does.
	}
	uint64_t const one_src = dim ? BGFX_STATE_BLEND_FACTOR : BGFX_STATE_BLEND_ONE;
	switch (code & 3) {
		case GPU_FX_ALPHA:
			state |= BGFX_STATE_BLEND_FUNC(one_src, BGFX_STATE_BLEND_INV_SRC_ALPHA);
			break;
		case GPU_FX_SCREEN:
			state |= BGFX_STATE_BLEND_FUNC(one_src, BGFX_STATE_BLEND_INV_SRC_COLOR);
			break;
		case GPU_FX_ADD:
			state |= BGFX_STATE_BLEND_FUNC(one_src, BGFX_STATE_BLEND_ONE);
			break;
		default:
			state |= BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_ONE);
			break;
	}
	if ((code & GPU_FX_CODE_DEPTH) != 0) {
		state |= BGFX_STATE_DEPTH_TEST_LESS;
	}
	return state;
}

} // namespace

void GpuPost_Fx_Ellipse(int list, int blend, float cx, float cy, float rx, float ry, float power, float r, float g, float b, float a, float z)
{
	if (!Fx_Accept(list, blend, a) || rx <= 0.0f || ry <= 0.0f) {
		return;
	}
	Fx_Box(list, Fx_Code(list, blend, z), cx, cy, rx, ry, 1.0f, 1.0f, 0.0f, power, 0.0f, z, r, g, b, a);
}

void GpuPost_Fx_Ring(int list, int blend, float cx, float cy, float rx, float ry, float mid, float half, bool on_radius, float r, float g, float b, float a, float z)
{
	if (!Fx_Accept(list, blend, a) || rx <= 0.0f || ry <= 0.0f) {
		return;
	}
	Fx_Box(list, Fx_Code(list, blend, z), cx, cy, rx, ry, 1.0f, 1.0f, on_radius ? 2.0f : 1.0f, mid, half, z, r, g, b, a);
}

void GpuPost_Fx_Outline(int list, int blend, float cx, float cy, float rx, float ry, float r, float g, float b, float a, float z)
{
	if (!Fx_Accept(list, blend, a) || rx <= 0.0f || ry <= 0.0f) {
		return;
	}
	Fx_Box(list, Fx_Code(list, blend, z), cx, cy, rx + 1.5f, ry + 1.5f, rx + 1.5f, ry + 1.5f, 5.0f, rx, ry, z, r, g, b, a);
}

void GpuPost_Fx_Line(int list, int blend, float x0, float y0, float x1, float y1, float half_width, float r, float g, float b, float a0, float a1, float z0, float z1)
{
	if (!Fx_Accept(list, blend, std::max(a0, a1)) || half_width <= 0.0f) {
		return;
	}
	float dx = x1 - x0;
	float dy = y1 - y0;
	float len = std::sqrt(dx * dx + dy * dy);
	float ux = 1.0f;
	float uy = 0.0f;
	if (len >= 0.001f) {
		ux = dx / len;
		uy = dy / len;
	} else {
		len = 0.0f;
	}
	float const nx = -uy;
	float const ny = ux;
	float const across = half_width + 1.0f;

	// One pixel past each end (the shader fades the ends over it); depth extrapolated to there.
	bool const depth = z0 > GPU_FX_NO_DEPTH * 0.5f;
	if (depth && z1 <= GPU_FX_NO_DEPTH * 0.5f) {
		z1 = z0;
	}
	float const dz = (depth && len > 0.0f) ? (z1 - z0) / len : 0.0f;
	float const za = depth ? Fx_Clip_Depth(z0 - dz) : 0.0f;
	float const zb = depth ? Fx_Clip_Depth(z1 + dz) : 0.0f;
	float const sx = x0 - ux;
	float const sy = y0 - uy;
	float const ex = x1 + ux;
	float const ey = y1 + uy;
	float const kind = 4.0f;
	uint8_t const code = Fx_Code(list, blend, depth ? z0 : GPU_FX_NO_DEPTH);
	std::vector<PostVertex> & out = _FxVerts[list];
	out.push_back(PostVertex{ sx + nx * across, sy + ny * across, across, -1.0f, kind, half_width, len, za, r, g, b, a0 });
	out.push_back(PostVertex{ sx - nx * across, sy - ny * across, -across, -1.0f, kind, half_width, len, za, r, g, b, a0 });
	out.push_back(PostVertex{ ex - nx * across, ey - ny * across, -across, len + 1.0f, kind, half_width, len, zb, r, g, b, a1 });
	out.push_back(PostVertex{ ex + nx * across, ey + ny * across, across, len + 1.0f, kind, half_width, len, zb, r, g, b, a1 });
	_FxCodes[list].push_back(code);
}

static void Fx_Cone(float kind, int list, int blend, float ax, float ay, float lx, float ly, float rx, float ry, float r, float g, float b, float a, float clock, float za, float zl, float zr);

void GpuPost_Fx_Cone(int list, int blend, float ax, float ay, float lx, float ly, float rx, float ry, float r, float g, float b, float a, float clock, float za, float zl, float zr)
{
	Fx_Cone(6.0f, list, blend, ax, ay, lx, ly, rx, ry, r, g, b, a, clock, za, zl, zr);
}

void GpuPost_Fx_Soft_Cone(int list, int blend, float ax, float ay, float lx, float ly, float rx, float ry, float r, float g, float b, float a, float lamp, float za, float zl, float zr)
{
	Fx_Cone(7.0f, list, blend, ax, ay, lx, ly, rx, ry, r, g, b, a, std::clamp(lamp, 0.0f, 0.9f), za, zl, zr);
}

static void Fx_Cone(float kind, int list, int blend, float ax, float ay, float lx, float ly, float rx, float ry, float r, float g, float b, float a, float clock, float za, float zl, float zr)
{
	if (!Fx_Accept(list, blend, a)) {
		return;
	}
	float const dx = 0.5f * (lx + rx) - ax;
	float const dy = 0.5f * (ly + ry) - ay;
	float const len = std::sqrt(dx * dx + dy * dy);
	if (len < 2.0f) {
		return;
	}
	bool const depth = za > GPU_FX_NO_DEPTH * 0.5f && zl > GPU_FX_NO_DEPTH * 0.5f && zr > GPU_FX_NO_DEPTH * 0.5f;
	float const d0 = depth ? Fx_Clip_Depth(za) : 0.0f;
	float const d1 = depth ? Fx_Clip_Depth(zl) : 0.0f;
	float const d2 = depth ? Fx_Clip_Depth(zr) : 0.0f;
	float u = clock, v = len;
	if (kind == 6.0f) {
		static SkyClouds::DriftState drift;
		double const seconds = clock < 0.0f ? RenderInterp::Game_Seconds() : double(clock);
		if (!drift.Init || drift.LastSec != seconds) {
			float east = 1.0f, north = 0.0f;
			IonStormClass::Render_Wind(east, north);
			SkyClouds::Step_Drift(drift, seconds, east, north, 8.0 * SkyClouds::Wind_Scale(IonStormClass::Sim_Wind_Speed()));
			// Each axis projects to 8000 horizontal and 4000 vertical pixels per wrap.
			drift.OffA = std::remainder(drift.OffA, 8000.0);
			drift.OffB = std::remainder(drift.OffB, 8000.0);
		}
		u = -ax - float(drift.OffA - drift.OffB);
		v = -ay - float(0.5 * (drift.OffA + drift.OffB));
	}
	std::vector<PostVertex> & out = _FxVerts[list];
	// The apex twice: the quad's first triangle is empty, the second is apex, right, left.
	out.push_back(PostVertex{ ax, ay, 0.0f, 0.0f, kind, u, v, d0, r, g, b, a });
	out.push_back(PostVertex{ ax, ay, 0.0f, 0.0f, kind, u, v, d0, r, g, b, a });
	out.push_back(PostVertex{ rx, ry, 1.0f, 1.0f, kind, u, v, d2, r, g, b, a });
	out.push_back(PostVertex{ lx, ly, -1.0f, 1.0f, kind, u, v, d1, r, g, b, a });
	_FxCodes[list].push_back(Fx_Code(list, blend, depth ? za : GPU_FX_NO_DEPTH));
}

void GpuPost_Fx_Pixel(int list, int blend, int x, int y, float r, float g, float b, float a, float z)
{
	if (!Fx_Accept(list, blend, a)) {
		return;
	}
	Fx_Box(list, Fx_Code(list, blend, z), float(x) + 0.5f, float(y) + 0.5f, 0.5f, 0.5f, 1.0f, 1.0f, 3.0f, 0.0f, 0.0f, z, r, g, b, a);
}

void GpuPost_Fx_Span(int list, int blend, int x0, int x1, int y, float r, float g, float b, float a, float z)
{
	if (!Fx_Accept(list, blend, a) || x1 <= x0) {
		return;
	}
	float const half = 0.5f * float(x1 - x0);
	Fx_Box(list, Fx_Code(list, blend, z), float(x0) + half, float(y) + 0.5f, half, 0.5f, 1.0f, 1.0f, 3.0f, 0.0f, 0.0f, z, r, g, b, a);
}

void GpuPost_Fx_Quad(GpuPostFxList list, GpuPostFxBlend blend, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, float r, float g, float b, float a, float z)
{
	if (!Fx_Accept(int(list), int(blend), a)) {
		return;
	}
	float const d = Fx_Clip_Depth(z);
	std::vector<PostVertex> & out = _FxVerts[int(list)];
	out.push_back(PostVertex{ x0, y0, 0.0f, 0.0f, 3.0f, 0.0f, 0.0f, d, r, g, b, a });
	out.push_back(PostVertex{ x1, y1, 1.0f, 0.0f, 3.0f, 0.0f, 0.0f, d, r, g, b, a });
	out.push_back(PostVertex{ x2, y2, 1.0f, 1.0f, 3.0f, 0.0f, 0.0f, d, r, g, b, a });
	out.push_back(PostVertex{ x3, y3, 0.0f, 1.0f, 3.0f, 0.0f, 0.0f, d, r, g, b, a });
	_FxCodes[int(list)].push_back(Fx_Code(int(list), int(blend), z));
}

void GpuPost_Fx_Ribbon(int list, int blend, float const (&x)[4], float const (&y)[4], float const (&u)[4], float const (&v)[4], float flags, float const (&sun_ac)[4], float const (&z)[4], float r, float g, float b, float a)
{
	if (!Fx_Accept(list, blend, a)) {
		return;
	}
	bool const depth = z[0] > GPU_FX_NO_DEPTH * 0.5f;
	std::vector<PostVertex> & out = _FxVerts[list];
	for (int k = 0; k < 4; ++k) {
		float const d = depth ? Fx_Clip_Depth(z[k]) : 0.0f;
		out.push_back(PostVertex{ x[k], y[k], u[k], v[k], 8.0f, flags, sun_ac[k], d, r, g, b, a });
	}
	_FxCodes[list].push_back(Fx_Code(list, blend, depth ? z[0] : GPU_FX_NO_DEPTH));
}

bool GpuPost_Fx_Has_Map(int map)
{
	return map >= 0 && map < GPU_FX_MAPS && bgfx::isValid(_FxMapTex[map]);
}

void GpuPost_Fx_Set_Map(int map, int width, int height, unsigned char const * pixels)
{
	if (map < 0 || map >= GPU_FX_MAPS || bgfx::isValid(_FxMapTex[map]) || !_Initialized || !bgfx::isValid(_FxMapProg)) {
		return;
	}
	if (width <= 0 || height <= 0 || pixels == nullptr || width > int(bgfx::getCaps()->limits.maxTextureSize) || height > int(bgfx::getCaps()->limits.maxTextureSize)) {
		return;
	}
	_FxMapTex[map] = bgfx::createTexture2D(uint16_t(width), uint16_t(height), false, 1, bgfx::TextureFormat::R8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
		bgfx::copy(pixels, uint32_t(width) * uint32_t(height)));
	if (bgfx::isValid(_FxMapTex[map])) {
		_FxMapW[map] = width;
		_FxMapH[map] = height;
	}
}

namespace {

static void Fx_Map_Quad(int list, uint8_t code, float kind, float x, float y, float w, float h, float u0, float v0, float z_top, float z_bottom)
{
	std::vector<PostVertex> & out = _FxVerts[list];
	float const dt = Fx_Clip_Depth(z_top);
	float const db = Fx_Clip_Depth(z_bottom);
	out.push_back(PostVertex{ x, y, u0, v0, kind, 0.0f, 0.0f, dt, 1.0f, 1.0f, 1.0f, 1.0f });
	out.push_back(PostVertex{ x + w, y, u0 + w, v0, kind, 0.0f, 0.0f, dt, 1.0f, 1.0f, 1.0f, 1.0f });
	out.push_back(PostVertex{ x + w, y + h, u0 + w, v0 + h, kind, 0.0f, 0.0f, db, 1.0f, 1.0f, 1.0f, 1.0f });
	out.push_back(PostVertex{ x, y + h, u0, v0 + h, kind, 0.0f, 0.0f, db, 1.0f, 1.0f, 1.0f, 1.0f });
	_FxCodes[list].push_back(code);
}

} // namespace

void GpuPost_Fx_Map_Gain(int list, int map, float x, float y, float w, float h, float u0, float v0)
{
	if (list < 0 || list >= GPU_FX_LISTS || !GpuPost_Fx_Has_Map(map) || !bgfx::isValid(_FxMapProg) || w <= 0.0f || h <= 0.0f) {
		return;
	}
	uint8_t const code = uint8_t(GPU_FX_GAIN | GPU_FX_CODE_MAP | (map == GPU_FX_MAP_BLAST ? GPU_FX_CODE_MAP_BLAST : 0));
	Fx_Map_Quad(list, code, 0.0f, x, y, w, h, u0, v0, GPU_FX_NO_DEPTH, GPU_FX_NO_DEPTH);
}

void GpuPost_Fx_Map_Displace(int map, float x, float y, float w, float h, float u0, float v0, float z_top, float z_bottom)
{
	if (!GpuPost_Fx_Has_Map(map) || !bgfx::isValid(_FxMapProg) || w <= 0.0f || h <= 0.0f) {
		return;
	}
	uint8_t const code = uint8_t(GPU_FX_CODE_MAP | GPU_FX_CODE_DISPLACE | GPU_FX_CODE_DEPTH | (map == GPU_FX_MAP_BLAST ? GPU_FX_CODE_MAP_BLAST : 0));
	Fx_Map_Quad(GPU_FX_GROUND, code, 1.0f, x, y, w, h, u0, v0, z_top, z_bottom);
}

/// <summary>
/// The scene copy for this frame's displacements (ground list): the bounding box of the displace
/// quads copied from the world target by a blit in the sprite view, which bgfx runs before any
/// draw of that view, so the copy holds the terrain (as the CPU's ion blast, drawn before the
/// objects, sees it). Nothing when no displacement is drawn; the copy is released after about
/// four seconds of frames without one.
/// </summary>
static void Prepare_Fx_Copy(bgfx::ViewId view_id)
{
	std::vector<uint8_t> const & codes = _FxCodes[GPU_FX_GROUND];
	std::vector<PostVertex> const & verts = _FxVerts[GPU_FX_GROUND];
	float x0 = 1.0e9f, y0 = 1.0e9f, x1 = -1.0e9f, y1 = -1.0e9f;
	for (size_t i = 0; i < codes.size(); ++i) {
		if ((codes[i] & GPU_FX_CODE_DISPLACE) == 0) {
			continue;
		}
		for (int k = 0; k < 4; ++k) {
			PostVertex const & v = verts[i * 4u + size_t(k)];
			x0 = std::min(x0, v.X);
			y0 = std::min(y0, v.Y);
			x1 = std::max(x1, v.X);
			y1 = std::max(y1, v.Y);
		}
	}
	float cx0 = 0.0f, cy0 = 0.0f, cx1 = 0.0f, cy1 = 0.0f;
	if (GpuCfx_Terrain_Copy_Bounds(cx0, cy0, cx1, cy1)) {
		x0 = std::min(x0, cx0);
		y0 = std::min(y0, cy0);
		x1 = std::max(x1, cx1);
		y1 = std::max(y1, cy1);
	}
	_FxCopyReady = false;
	if (x1 < x0) {
		if (g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed) && bgfx::isValid(_FxCopy) && ++_FxCopyIdle > 4) {
			g_bgfxHooks.Pre_Free_Texture(_FxCopy.idx);
			bgfx::destroy(_FxCopy);
			_FxCopy = BGFX_INVALID_HANDLE;
			_FxCopyW = 0;
			_FxCopyH = 0;
			_FxCopyIdle = 0;
		}
		return;
	}
	_FxCopyIdle = 0;
	_FxCopySs = 1;

	uint16_t world_idx = bgfx::kInvalidHandle;
	int w = 0;
	int h = 0;
	if (!GpuTerrain_Get_World_Texture(&world_idx, &w, &h) || w <= 0 || h <= 0) {
		return;
	}
	int const ss = std::max(GpuTerrain_Get_World_Supersample(), 1);
	int const sw = w * ss;
	int const sh = h * ss;
	if (!bgfx::isValid(_FxCopy) || _FxCopyW != sw || _FxCopyH != sh) {
		if (bgfx::isValid(_FxCopy)) {
			g_bgfxHooks.Pre_Free_Texture(_FxCopy.idx);
			bgfx::destroy(_FxCopy);
		}
		_FxCopy = bgfx::createTexture2D(uint16_t(sw), uint16_t(sh), false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_FxCopyW = bgfx::isValid(_FxCopy) ? sw : 0;
		_FxCopyH = bgfx::isValid(_FxCopy) ? sh : 0;
		if (!bgfx::isValid(_FxCopy)) {
			return;
		}
	}
	// The displaced fetch reaches a few rows past the quads (ion blast spiral + burrow vertical heave).
	int const bx0 = std::clamp(int(std::floor(x0)) - 32, 0, w) * ss;
	int const by0 = std::clamp(int(std::floor(y0)) - 32, 0, h) * ss;
	int const bx1 = std::clamp(int(std::ceil(x1)) + 32, 0, w) * ss;
	int const by1 = std::clamp(int(std::ceil(y1)) + 32, 0, h) * ss;
	if (bx0 >= bx1 || by0 >= by1) {
		return;
	}
	bgfx::TextureHandle const world = { world_idx };
	bgfx::blit(view_id, _FxCopy, uint16_t(bx0), uint16_t(by0), world, uint16_t(bx0), uint16_t(by0), uint16_t(bx1 - bx0), uint16_t(by1 - by0));
	_FxCopySs = ss;
	_FxCopyReady = true;
}

/// Draws one list in order, one submit per run of quads with the same state (and per scissor
/// piece when pieces are given), moved by (dx, dy).
static void Submit_Fx_List(int list, bgfx::ViewId view_id, float dx, float dy, GpuPostRect const * pieces, int piece_count, float brightness)
{
	std::vector<PostVertex> const & verts = _FxVerts[list];
	std::vector<uint8_t> const & codes = _FxCodes[list];
	int const quads = int(codes.size());
	if (quads <= 0 || !bgfx::isValid(_FxProg) || verts.size() < size_t(quads) * 4u) {
		return;
	}
	int run = 0;
	while (run < quads) {
		uint8_t const code = codes[size_t(run)];
		int end = run + 1;
		while (end < quads && end - run < 16000 && codes[size_t(end)] == code) {
			++end;
		}
		int const want = end - run;
		uint32_t const max_v = TransientBuf::Avail_Vertices(uint32_t(want) * 4u, _Layout);
		uint32_t const max_i = TransientBuf::Avail_Indices(uint32_t(want) * 6u);
		int const count = int(std::min<uint32_t>(max_v / 4u, max_i / 6u));
		if (count <= 0) {
			break;
		}
		end = run + count;
		bgfx::TransientVertexBuffer tvb;
		bgfx::TransientIndexBuffer tib;
		bgfx::allocTransientVertexBuffer(&tvb, uint32_t(count) * 4u, _Layout);
		bgfx::allocTransientIndexBuffer(&tib, uint32_t(count) * 6u);
		if (!TransientBuf::Granted(tvb, tib, count, 4u, 6u, sizeof(PostVertex))) {
			break;
		}
		PostVertex * dst = reinterpret_cast<PostVertex *>(tvb.data);
		std::memcpy(dst, verts.data() + size_t(run) * 4u, size_t(count) * 4u * sizeof(PostVertex));
		if (dx != 0.0f || dy != 0.0f) {
			for (int i = 0; i < count * 4; ++i) {
				dst[i].X += dx;
				dst[i].Y += dy;
			}
		}
		if ((code & GPU_FX_CODE_DISPLACE) != 0) {
			for (int i = 0; i < count * 4; ++i) {
				dst[i].T1 = float(_FxCopySs);
			}
		}
		uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
		for (int i = 0; i < count; ++i) {
			uint16_t const base = uint16_t(i * 4);
			idx[i * 6 + 0] = uint16_t(base + 0);
			idx[i * 6 + 1] = uint16_t(base + 1);
			idx[i * 6 + 2] = uint16_t(base + 2);
			idx[i * 6 + 3] = uint16_t(base + 0);
			idx[i * 6 + 4] = uint16_t(base + 2);
			idx[i * 6 + 5] = uint16_t(base + 3);
		}
		bool const dim = list == GPU_FX_LIGHT && brightness < 0.999f;
		uint64_t const state = Fx_State(code, dim);
		uint32_t rgba = 0u;
		if (dim && (code & GPU_FX_CODE_DISPLACE) == 0 && (code & 3) != GPU_FX_GAIN) {
			uint32_t const level = uint32_t(std::clamp(brightness, 0.0f, 1.0f) * 255.0f + 0.5f);
			rgba = (level << 24) | (level << 16) | (level << 8) | 0xFFu;
		}
		bool const mapped = (code & GPU_FX_CODE_MAP) != 0;
		int const map = (code & GPU_FX_CODE_MAP_BLAST) != 0 ? GPU_FX_MAP_BLAST : GPU_FX_MAP_SPOT;
		bool const displace = (code & GPU_FX_CODE_DISPLACE) != 0;
		if (mapped && (!bgfx::isValid(_FxMapProg) || !bgfx::isValid(_FxMapTex[map]) || (displace && !_FxCopyReady))) {
			run = end;
			continue;
		}
		bgfx::ProgramHandle const prog = mapped ? _FxMapProg : _FxProg;
		float map_params[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
		if (mapped) {
			map_params[0] = 1.0f / float(std::max(_FxMapW[map], 1));
			map_params[1] = 1.0f / float(std::max(_FxMapH[map], 1));
			map_params[2] = 1.0f / float(std::max(_FxCopyW, 1));
			map_params[3] = 1.0f / float(std::max(_FxCopyH, 1));
		}
		auto const bind = [&]() {
			if (mapped) {
				uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
				bgfx::setTexture(0, _FxMapSampler, _FxMapTex[map], point);
				bgfx::setTexture(1, _FxSceneSampler, displace ? _FxCopy : _FxMapTex[map], point);
				bgfx::setUniform(_FxMapParams, map_params);
			} else if (bgfx::isValid(_FxLightParams)) {
				// The LIGHT list's shader depth test (off for the other lists: they use the hardware test).
				bool const light_test = list == GPU_FX_LIGHT && _FxLightDepthIdx != bgfx::kInvalidHandle;
				bgfx::TextureHandle const light_depth = { light_test ? _FxLightDepthIdx : _WxDepthDummy.idx };
				float const off[4] = { _FxLightUniform[0], _FxLightUniform[1], 0.0f, 0.0f };
				if (bgfx::isValid(light_depth)) {
					bgfx::setTexture(0, _FxLightDepthSampler, light_depth, BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
				}
				bgfx::setUniform(_FxLightParams, light_test ? _FxLightUniform : off);
			}
			bgfx::setVertexBuffer(0, &tvb);
			bgfx::setIndexBuffer(&tib);
			if (list == GPU_FX_WORLD && ZoomDetail_Mask_Bound()) {
				// Drawn into the sprites' view, whose second colour target is the full-detail mask: that stays as it is.
				bgfx::setState(state | BGFX_STATE_BLEND_INDEPENDENT, BGFX_STATE_BLEND_FUNC_RT_1(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ONE));
			} else {
				bgfx::setState(state, rgba);
			}
		};
		if (pieces == nullptr) {
			bind();
			bgfx::submit(view_id, prog);
		} else {
			for (int pi = 0; pi < piece_count; ++pi) {
				GpuPostRect const & p = pieces[pi];
				int sx = 0, sy = 0, sw = 0, sh = 0;
				if (!Scene_Scissor(p.X0, p.Y0, p.X1, p.Y1, sx, sy, sw, sh)) {
					continue;
				}
				bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
				bind();
				bgfx::submit(view_id, prog);
			}
		}
		run = end;
	}
}


void GpuPost_Submit_World_Fx(uint16_t effects_view)
{
	if (!_FxWorldPending) {
		return;
	}
	_FxWorldPending = false;
	Submit_Fx_List(GPU_FX_WORLD, bgfx::ViewId(_FxWorldView), 0.0f, 0.0f, nullptr, 0);
	// Combat effects layer (gpucfx.h): smoke, sparks, gas, blood, burrow front lips & shards over the sprites, graded with the world.
	uint16_t const gtex = _FxCopyReady ? _FxCopy.idx : bgfx::kInvalidHandle;
	uint16_t depth = bgfx::kInvalidHandle;
	int w = 0, h = 0;
	bool const sample = GpuCfx_Count(GPU_CFX_WORLD) > 0 && GpuTerrain_Get_World_Depth(&depth)
		&& GpuTerrain_Get_World_Texture(nullptr, &w, &h) && GpuTerrain_Bind_Effects(effects_view);
	GpuCfx_Submit(GPU_CFX_WORLD, sample ? effects_view : _FxWorldView, 0.0f, 0.0f, nullptr, 0,
		sample ? depth : bgfx::kInvalidHandle, w, h, 1.0f, gtex, _FxCopyW / _FxCopySs, _FxCopyH / _FxCopySs, GpuTerrain_Get_World_Supersample());
}

void GpuPost_Submit_Light_Fx(uint16_t view_id, int origin_x, int origin_y, GpuPostRect const * pieces, int piece_count, float brightness)
{
	if (!_Initialized || pieces == nullptr || piece_count <= 0) {
		return;
	}
	// Shapes recorded with a depth (spark pixels and depth-shaded lines) are tested against the
	// world depth target in the shader: the scene target this list is drawn on has no depth.
	_FxLightDepthIdx = bgfx::kInvalidHandle;
	_FxLightUniform[0] = float(origin_x);
	_FxLightUniform[1] = float(origin_y);
	uint16_t depth_idx = bgfx::kInvalidHandle;
	int w = 0;
	int h = 0;
	if (!_FxCodes[GPU_FX_LIGHT].empty() && GpuTerrain_Get_World_Depth(&depth_idx) && GpuTerrain_Get_World_Texture(nullptr, &w, &h) && w > 0 && h > 0) {
		_FxLightDepthIdx = depth_idx;
		_FxLightUniform[2] = 1.0f / float(w);
		_FxLightUniform[3] = 1.0f / float(h);
	}
	Submit_Fx_List(GPU_FX_LIGHT, bgfx::ViewId(view_id), float(origin_x), float(origin_y), pieces, piece_count, brightness);
	_FxLightDepthIdx = bgfx::kInvalidHandle;
	// Combat effects layer (gpucfx.h): beams, muzzle flashes, tracers, heat glows; ungraded, under
	// the shroud and the interface, tested in its shader against the world depth.
	if (GpuCfx_Count(GPU_CFX_LIGHT) > 0) {
		uint16_t cfx_depth = bgfx::kInvalidHandle;
		int cw = 0;
		int ch = 0;
		if (!GpuTerrain_Get_World_Depth(&cfx_depth) || !GpuTerrain_Get_World_Texture(nullptr, &cw, &ch)) {
			cfx_depth = bgfx::kInvalidHandle;
		}
		GpuCfx_Submit(GPU_CFX_LIGHT, view_id, float(origin_x), float(origin_y), pieces, piece_count, cfx_depth, cw, ch, brightness);
	}
}


/*
 * ============================================================================================
 *  GPU world view: effects that read the picture after the sprites (the scene list).
 * ============================================================================================
 */

bool GpuPost_Fx_Scene_Recording(void)
{
	return GpuPost_Fx_Recording() && bgfx::isValid(_FxSceneProg);
}

bool GpuPost_Fx_Has_Wave_Tables(void)
{
	return bgfx::isValid(_FxWaveTable);
}

void GpuPost_Fx_Set_Wave_Tables(unsigned short const * radius_300x300, short const * sine_500)
{
	if (bgfx::isValid(_FxWaveTable) || !_Initialized || !bgfx::isValid(_FxSceneProg) || radius_300x300 == nullptr || sine_500 == nullptr) {
		return;
	}
	int const w = 300;
	int const h = 302;
	bgfx::Memory const * mem = bgfx::alloc(uint32_t(w * h) * 2u);
	uint16_t * dst = reinterpret_cast<uint16_t *>(mem->data);
	std::memcpy(dst, radius_300x300, size_t(300 * 300) * 2u);
	for (int i = 0; i < 2 * w; ++i) {
		dst[300 * w + i] = (i < 500) ? uint16_t(std::abs(int(sine_500[i]))) : 0;
	}
	_FxWaveTable = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, bgfx::TextureFormat::R16,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, mem);
	_FxWaveTableW = bgfx::isValid(_FxWaveTable) ? w : 0;
	_FxWaveTableH = bgfx::isValid(_FxWaveTable) ? h : 0;
}

namespace {

static void Fx_Scene_Quad(uint8_t code, float x0, float y0, float x1, float y1, float u, float v, float kind, float p1, float p2, float z, float r, float g, float b, float a)
{
	_FxSceneVerts.push_back(PostVertex{ x0, y0, u, v, kind, p1, p2, z, r, g, b, a });
	_FxSceneVerts.push_back(PostVertex{ x1, y0, u, v, kind, p1, p2, z, r, g, b, a });
	_FxSceneVerts.push_back(PostVertex{ x1, y1, u, v, kind, p1, p2, z, r, g, b, a });
	_FxSceneVerts.push_back(PostVertex{ x0, y1, u, v, kind, p1, p2, z, r, g, b, a });
	_FxSceneCodes.push_back(code);
}

} // namespace

void GpuPost_Fx_Scene_Gain_Span(float x0, float x1, float y, float r, float g, float b, float z)
{
	if (!bgfx::isValid(_FxSceneProg) || x1 <= x0 || (r <= 0.0f && g <= 0.0f && b <= 0.0f)) {
		return;
	}
	Fx_Scene_Quad(1, x0, y, x1, y + 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, z, r, g, b, 1.0f);
}

void GpuPost_Fx_Scene_Sonic_Span(float x0, float x1, float y, float ax, float ay, int wave_ec, int col_step, int row_step, float z)
{
	if (!bgfx::isValid(_FxSceneProg) || !bgfx::isValid(_FxWaveTable) || x1 <= x0) {
		return;
	}
	float const dir = float((col_step + 1) + 3 * (row_step + 1));
	Fx_Scene_Quad(0, x0, y, x1, y + 1.0f, ax, ay, 1.0f, float(wave_ec), dir, z, 0.0f, 0.0f, 0.0f, 0.0f);
}

bool GpuPost_Fx_Scene_Wants_Air(void)
{
	return _FxSceneWantsAir;
}

void GpuPost_Fx_Scene_Heat(float cx, float cy, float rx, float ry, float strength_px, float rise, float clock, float seed, float z, bool ground_slope, float air_z)
{
	if (!bgfx::isValid(_FxSceneProg) || rx <= 0.5f || ry <= 0.5f || strength_px <= 0.05f) {
		return;
	}
	// Kind 5 (fs_worldfx_scene.sc): local coordinates in radii at the corners. At most 3 pixels.
	float const s = std::min(strength_px, 3.0f);
	float const z_top = (ground_slope && z >= 0.0f) ? z + ry : z;
	float const z_bottom = (ground_slope && z >= 0.0f) ? std::max(0.0f, z - ry) : z;
	float const flies = (air_z >= 0.0f) ? 1.0f : 0.0f;
	_FxSceneWantsAir = _FxSceneWantsAir || flies > 0.0f;
	_FxSceneVerts.push_back(PostVertex{ cx - rx, cy - ry, -1.0f, -1.0f, 5.0f, s, rise, z_top, clock, seed, air_z, flies });
	_FxSceneVerts.push_back(PostVertex{ cx + rx, cy - ry, 1.0f, -1.0f, 5.0f, s, rise, z_top, clock, seed, air_z, flies });
	_FxSceneVerts.push_back(PostVertex{ cx + rx, cy + ry, 1.0f, 1.0f, 5.0f, s, rise, z_bottom, clock, seed, air_z, flies });
	_FxSceneVerts.push_back(PostVertex{ cx - rx, cy + ry, -1.0f, 1.0f, 5.0f, s, rise, z_bottom, clock, seed, air_z, flies });
	_FxSceneCodes.push_back(0);
}

void GpuPost_Fx_Scene_Ring(float cx, float cy, float rx, float centre, float half_width, float strength_px, float seed, float z)
{
	if (!bgfx::isValid(_FxSceneProg) || rx <= 1.0f || strength_px <= 0.05f || half_width <= 0.0f) {
		return;
	}
	// Kind 6 (fs_worldfx_scene.sc): local coordinates in radii at the corners. The ground's depth key falls by one per row down the screen.
	float const ry = rx * 0.5f;
	float const s = std::min(strength_px, 6.0f);
	float const z_top = (z >= 0.0f) ? z + ry : z;
	float const z_bottom = (z >= 0.0f) ? z - ry : z;
	_FxSceneVerts.push_back(PostVertex{ cx - rx, cy - ry, -1.0f, -1.0f, 6.0f, s, centre, z_top, half_width, seed, 0.0f, 0.0f });
	_FxSceneVerts.push_back(PostVertex{ cx + rx, cy - ry, 1.0f, -1.0f, 6.0f, s, centre, z_top, half_width, seed, 0.0f, 0.0f });
	_FxSceneVerts.push_back(PostVertex{ cx + rx, cy + ry, 1.0f, 1.0f, 6.0f, s, centre, z_bottom, half_width, seed, 0.0f, 0.0f });
	_FxSceneVerts.push_back(PostVertex{ cx - rx, cy + ry, -1.0f, 1.0f, 6.0f, s, centre, z_bottom, half_width, seed, 0.0f, 0.0f });
	_FxSceneCodes.push_back(0);
}

void GpuPost_Fx_Scene_Bend_Quad(float const (&x)[4], float const (&y)[4], float const (&dx)[4], float const (&dy)[4], float strength_px, float seed, float const (&key)[4])
{
	if (!bgfx::isValid(_FxSceneProg) || strength_px <= 0.05f) {
		return;
	}
	// Kind 8 (fs_worldfx_scene.sc): texcoord0 = (unused, height 0 at the base .. 1 at the top).
	float const s = std::min(strength_px, 6.0f);
	float const up[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
	for (int k = 0; k < 4; ++k) {
		_FxSceneVerts.push_back(PostVertex{ x[k], y[k], 0.0f, up[k], 8.0f, s, seed, key[k], dx[k], dy[k], 0.0f, 0.0f });
	}
	_FxSceneCodes.push_back(0);
}

void GpuPost_Fx_Scene_Cloak(int x0, int y0, int x1, int y1, int ox, int oy, int ax, int ay, int w, int h, float phase, float strength, float edge, float sweep)
{
	if (!bgfx::isValid(_FxSceneProg) || !bgfx::isValid(_FxAtlasSampler) || x1 <= x0 || y1 <= y0 || w <= 0 || h <= 0 || strength <= 0.0f) {
		return;
	}
	/*
	 * Packed so every value stays an exact small float through the interpolation (the four
	 * corners carry the same values): texcoord0 = atlas minus view position (per pixel: atlas
	 * texel = view pixel + this), p1 = w + 1024 h, p2 = ay + 4096 x edge level (0..15),
	 * colour = (phase, strength, sweep, ax).
	 */
	float const edge_level = std::round(std::clamp(edge, 0.0f, 1.0f) * 15.0f);
	Fx_Scene_Quad(0, float(x0), float(y0), float(x1), float(y1), float(ax - ox), float(ay - oy), 3.0f,
		float(std::min(w, 1023) + 1024 * std::min(h, 1023)), float(ay) + 4096.0f * edge_level, GPU_FX_NO_DEPTH,
		phase, strength, std::clamp(sweep, 0.0f, 1.0f), float(ax));
}

void GpuPost_Set_Mesh_Cloaks(GpuMeshCloak const * cloaks, int count, uint16_t tex_idx, float pixel_share)
{
	_FxMeshCloaks.assign(cloaks, cloaks + std::max(count, 0));
	_FxMeshCloakTex = tex_idx;
	_FxMeshCloakShare = pixel_share;
}

void GpuPost_Fx_Scene_Cloak_Group(GpuCloakMember const * members, int count, float phase, float strength, float edge, float sweep)
{
	if (!bgfx::isValid(_FxSceneProg) || !bgfx::isValid(_FxAtlasSampler) || !bgfx::isValid(_FxGroupParams) || members == nullptr || count <= 0 || strength <= 0.0005f) {
		return;
	}
	count = std::min(count, GPU_CLOAK_GROUP_MEMBERS);
	FxCloakGroup g{};
	float x0 = 1.0e9f, y0 = 1.0e9f, x1 = -1.0e9f, y1 = -1.0e9f;
	float top = 1.0e9f, bottom = -1.0e9f;
	for (int i = 0; i < count; ++i) {
		GpuCloakMember const & m = members[i];
		x0 = std::min(x0, float(m.X0));
		y0 = std::min(y0, float(m.Y0));
		x1 = std::max(x1, float(m.X1));
		y1 = std::max(y1, float(m.Y1));
		top = std::min(top, float(m.Y0));
		bottom = std::max(bottom, float(m.Y1));
		float * u = g.Uniforms + size_t(4 + i * 8);
		u[0] = float(m.OX);
		u[1] = float(m.OY);
		u[2] = float(m.AX);
		u[3] = float(m.AY);
		u[4] = float(m.X0);
		u[5] = float(m.Y0);
		u[6] = float(m.X1);
		u[7] = float(m.Y1);
	}
	if (x1 <= x0 || y1 <= y0) {
		return;
	}
	float const halo = float(GPU_CLOAK_HALO);
	g.X0 = std::max(x0 - halo, 0.0f);
	g.Y0 = std::max(y0 - halo, 0.0f);
	g.X1 = x1 + halo;
	g.Y1 = y1 + halo;
	g.Params[0] = phase;
	g.Params[1] = strength;
	g.Params[2] = std::clamp(sweep, 0.0f, 1.0f);
	g.Params[3] = std::clamp(edge, 0.0f, 1.0f);
	g.Uniforms[0] = top;
	g.Uniforms[1] = std::max(bottom - top, 1.0f);
	g.Uniforms[2] = float(count);
	g.Uniforms[3] = 0.0f;
	_FxCloakGroups.push_back(g);
}

void GpuPost_Fx_Scene_Atmosphere(GpuAtmosphere const & atmosphere)
{
	if (!bgfx::isValid(_FxSceneProg) || !bgfx::isValid(_FxAtmosParams)) {
		return;
	}
	// A ramp whose colours equal noon's changes nothing: no full-view pass from 09:00 to 15:00 in clear weather.
	float sky = 0.0f;
	float sun = 0.0f;
	for (int c = 0; c < 3; ++c) {
		sky = std::max(sky, std::fabs(atmosphere.SkyRel[c] - 1.0f));
		sun = std::max(sun, std::fabs(atmosphere.SunRel[c] - 1.0f));
	}
	_FxAtmosOn = atmosphere.ShadowMix * sky > 0.001f || atmosphere.HighMix * sun > 0.001f || atmosphere.Desaturate > 0.002f
		|| atmosphere.Fog > 0.002f || atmosphere.Interference > 0.002f || atmosphere.IonStorm > 0.002f || atmosphere.MoonLift[1] > 0.002f
		|| atmosphere.LutStrength > 0.002f;
	_FxAtmos = atmosphere;
}

void GpuPost_Fx_Scene_Color_Lut(uint8_t const * rgba256x16, int cache_key)
{
	if (!_Initialized || rgba256x16 == nullptr || !bgfx::isValid(_FxLutTex)) {
		return;
	}
	if (cache_key != 0 && cache_key == _FxLutKey) {
		return;
	}
	bgfx::updateTexture2D(
		_FxLutTex, 0, 0, 0, 0,
		uint16_t(ColorLut::STRIP_W), uint16_t(ColorLut::STRIP_H),
		bgfx::copy(rgba256x16, ColorLut::STRIP_BYTES));
	_FxLutKey = cache_key;
}

void GpuPost_Fx_Scene_Mutated(float const (&params)[GPU_MUTANT_VEC4 * 4])
{
	if (!bgfx::isValid(_FxSceneProg) || !bgfx::isValid(_FxMutantParams) || !bgfx::isValid(_FxAtmosParams) || !(params[0] > 0.0f)) {
		_FxMutantOn = false;
		return;
	}
	std::memcpy(_FxMutant, params, sizeof(_FxMutant));
	_FxMutantOn = true;
	_FxAtmosOn = true;
}

void GpuPost_Fx_Scene_Ground(float const (&params)[GPU_GROUND_VEC4 * 4])
{
	if (!bgfx::isValid(_FxSceneProg) || !bgfx::isValid(_FxGroundParams) || !(params[0] > 0.0f || params[3] > 0.0f)) {
		_FxGroundOn = false;
		return;
	}
	std::memcpy(_FxGround, params, sizeof(_FxGround));
	_FxGroundOn = true;
	_FxAtmosOn = true;
}

void GpuPost_Fx_Scene_Map_Clip(bool on, int x0, int y0, int x1, int y1)
{
	_FxMapClipOn = on;
	_FxMapClip[0] = x0;
	_FxMapClip[1] = y0;
	_FxMapClip[2] = x1;
	_FxMapClip[3] = y1;
}

void GpuPost_Fx_Scene_Camouflage(float x, float y, float w, float h, float bx, float by, float bw, float bh, float phase, float distortion, float aberration, float sweep)
{
	if (!bgfx::isValid(_FxSceneProg) || w <= 0.0f || h <= 0.0f) {
		return;
	}
	Fx_Scene_Quad(0, x, y, x + w, y + h, bx, by, 2.0f, bw, bh, GPU_FX_NO_DEPTH, phase, distortion, aberration, sweep);
}

/// <summary>
/// Draws the scene list onto the scene target (frame pixels; the world target lies at origin):
/// first a copy of the world target's affected area (a blit, run by bgfx before this view's
/// draws, so after the sprites and the world list), then one submit per run of equal state, the
/// depth tested in the shader. Nothing at all without such an effect; the copy is released after
/// about four seconds of presents without one.
/// </summary>
static bool Ensure_Mutant_Target(int w, int h)
{
	int const mw = std::max(1, (w + 3) / 4);
	int const mh = std::max(1, (h + 3) / 4);
	if (bgfx::isValid(_FxMutantFb) && _FxMutantW == mw && _FxMutantH == mh) {
		return bgfx::isValid(_FxMutantTex);
	}
	if (bgfx::isValid(_FxMutantFb)) {
		if (bgfx::isValid(_FxMutantTex)) {
			g_bgfxHooks.Pre_Free_Texture(_FxMutantTex.idx);
		}
		bgfx::destroy(_FxMutantFb);
		_FxMutantFb = BGFX_INVALID_HANDLE;
	}
	_FxMutantTex = BGFX_INVALID_HANDLE;
	_FxMutantW = 0;
	_FxMutantH = 0;
	if (!bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT)) {
		return false;
	}
	uint64_t const flags = BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	_FxMutantFb = bgfx::createFrameBuffer(uint16_t(mw), uint16_t(mh), bgfx::TextureFormat::RGBA8, flags);
	if (!bgfx::isValid(_FxMutantFb)) {
		return false;
	}
	_FxMutantTex = bgfx::getTexture(_FxMutantFb);
	if (!bgfx::isValid(_FxMutantTex)) {
		bgfx::destroy(_FxMutantFb);
		_FxMutantFb = BGFX_INVALID_HANDLE;
		return false;
	}
	_FxMutantW = mw;
	_FxMutantH = mh;
	return true;
}

void GpuPost_Set_Scene_Source(uint16_t tex_idx, int width, int height)
{
	_FxSceneSourceIdx = tex_idx;
	_FxSceneSourceW = width;
	_FxSceneSourceH = height;
}

void GpuPost_Submit_Scene_Fx(uint16_t mutant_view_id, uint16_t view_id, int origin_x, int origin_y, uint16_t depth_tex_idx, GpuPostRect const * pieces, int piece_count)
{
	uint16_t const scene_src_idx = _FxSceneSourceIdx;
	int const scene_w = _FxSceneSourceW;
	int const scene_h = _FxSceneSourceH;
	_FxSceneSourceIdx = bgfx::kInvalidHandle;
	_FxSceneSourceW = 0;
	_FxSceneSourceH = 0;
	// The 3D vehicles' silhouettes have their own list, for they are known only once their pictures are drawn. Their quads leave the recorded one again.
	struct ListEnd
	{
		size_t Verts = _FxSceneVerts.size();
		size_t Codes = _FxSceneCodes.size();
		~ListEnd(void) { _FxSceneVerts.resize(Verts); _FxSceneCodes.resize(Codes); }
	} const list_end;
	for (GpuMeshCloak const & c : _FxMeshCloaks) {
		size_t const before = _FxSceneCodes.size();
		GpuPost_Fx_Scene_Cloak(c.At.X0, c.At.Y0, c.At.X1, c.At.Y1, c.At.OX, c.At.OY, c.At.AX, c.At.AY, c.W, c.H, c.Params[0], c.Params[1], c.Params[2], c.Params[3]);
		if (_FxSceneCodes.size() > before) {
			_FxSceneCodes.back() = 2;
		}
	}
	int const quads = int(_FxSceneCodes.size());
	if ((quads <= 0 && _FxCloakGroups.empty() && !_FxAtmosOn) || !_Initialized || !bgfx::isValid(_FxSceneProg) || pieces == nullptr || piece_count <= 0) {
		if (quads <= 0 && _FxCloakGroups.empty() && !_FxAtmosOn && g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed) && bgfx::isValid(_FxPostCopy) && ++_FxPostCopyIdle > 4) {
			g_bgfxHooks.Pre_Free_Texture(_FxPostCopy.idx);
			bgfx::destroy(_FxPostCopy);
			_FxPostCopy = BGFX_INVALID_HANDLE;
			_FxPostCopyW = 0;
			_FxPostCopyH = 0;
			_FxPostCopyIdle = 0;
		}
		return;
	}
	_FxPostCopyIdle = 0;
	bgfx::TextureHandle const depth = { depth_tex_idx };
	uint16_t world_idx = bgfx::kInvalidHandle;
	int w = 0;
	int h = 0;
	if (!bgfx::isValid(depth) || !GpuTerrain_Get_World_Texture(&world_idx, &w, &h) || w <= 0 || h <= 0) {
		return;
	}
	// Haze is optional and its world binding happens later. Get this frame's material target directly.
	bgfx::TextureHandle geom = BGFX_INVALID_HANDLE;
	bool const have_geom = GpuTerrain_Get_World_Geom(&geom.idx) && bgfx::isValid(geom);
	if (!have_geom) geom = _FxGeomDummy;
	if (!bgfx::isValid(geom) || !bgfx::isValid(_FxGeomSampler) || !bgfx::isValid(_FxWorldSampler)
		|| !bgfx::isValid(_FxAirSampler) || !bgfx::isValid(_FxLutSampler)) {
		return;
	}
	// The copy has the scene's own pixels (sceneview.h); w and h stay map pixels, which the shaders count in.
	SceneGrid const & grid = Scene_Grid();
	int const n = grid.Density;
	if (!bgfx::isValid(_FxPostCopy) || _FxPostCopyW != w * n || _FxPostCopyH != h * n) {
		if (bgfx::isValid(_FxPostCopy)) {
			g_bgfxHooks.Pre_Free_Texture(_FxPostCopy.idx);
			bgfx::destroy(_FxPostCopy);
		}
		_FxPostCopy = bgfx::createTexture2D(uint16_t(w * n), uint16_t(h * n), false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		_FxPostCopyW = bgfx::isValid(_FxPostCopy) ? w * n : 0;
		_FxPostCopyH = bgfx::isValid(_FxPostCopy) ? h * n : 0;
		if (!bgfx::isValid(_FxPostCopy)) {
			return;
		}
	}

	// The copy: the quads' bounding box plus the farthest any of them fetches (sonic: three
	// strides; camouflage: its displacement and colour fringe, at most about 10 pixels).
	float x0 = 1.0e9f, y0 = 1.0e9f, x1 = -1.0e9f, y1 = -1.0e9f;
	for (PostVertex const & v : _FxSceneVerts) {
		x0 = std::min(x0, v.X);
		y0 = std::min(y0, v.Y);
		x1 = std::max(x1, v.X);
		y1 = std::max(y1, v.Y);
	}
	for (FxCloakGroup const & g : _FxCloakGroups) {
		x0 = std::min(x0, g.X0);
		y0 = std::min(y0, g.Y0);
		x1 = std::max(x1, g.X1);
		y1 = std::max(y1, g.Y1);
	}
	if (_FxAtmosOn) {
		x0 = 0.0f;
		y0 = 0.0f;
		x1 = float(w);
		y1 = float(h);
	}
	int const bx0 = std::clamp(int(std::floor(x0)) - 16, 0, w);
	int const by0 = std::clamp(int(std::floor(y0)) - 16, 0, h);
	int const bx1 = std::clamp(int(std::ceil(x1)) + 16, 0, w);
	int const by1 = std::clamp(int(std::ceil(y1)) + 16, 0, h);
	if (bx0 >= bx1 || by0 >= by1) {
		return;
	}
	bgfx::TextureHandle const scene_src = { scene_src_idx };
	bool const use_scene_src = bgfx::isValid(scene_src) && scene_w > 0 && scene_h > 0;
	if (use_scene_src) {
		ClampedBlitRect copy_rect{};
		int const from_w = n > 1 ? grid.Width * n : scene_w;
		int const from_h = n > 1 ? grid.Height * n : scene_h;
		if (!Compute_Shake_Blit_Rect(bx0 * n, by0 * n, bx1 * n, by1 * n, w * n, h * n, (origin_x - grid.X) * n, (origin_y - grid.Y) * n, from_w, from_h, copy_rect)) {
			return;
		}
		bgfx::blit(view_id, _FxPostCopy,
			uint16_t(copy_rect.DstX0), uint16_t(copy_rect.DstY0),
			scene_src,
			uint16_t(copy_rect.SrcX0), uint16_t(copy_rect.SrcY0),
			uint16_t(copy_rect.Width), uint16_t(copy_rect.Height));
	} else if (GpuTerrain_Get_World_Supersample() > 1) {
		return;
	} else {
		bgfx::blit(view_id, _FxPostCopy,
			uint16_t(bx0), uint16_t(by0),
			bgfx::TextureHandle{ world_idx },
			uint16_t(bx0), uint16_t(by0),
			uint16_t(bx1 - bx0), uint16_t(by1 - by0));
	}

	float const view_params[4] = { float(origin_x), float(origin_y), float(TacticalRect.X), float(TacticalRect.Y) };
	float const copy_params[4] = { 1.0f / float(w), 1.0f / float(h), float(w), float(h) };
	// Stealth: the sprite atlas the silhouettes are read from; table z = 1 / its size.
	uint16_t atlas_idx = bgfx::kInvalidHandle;
	int atlas_size = 0;
	bool const have_atlas = GpuSprite_Get_Atlas(&atlas_idx, &atlas_size) && atlas_size > 0;
	float const table_params[4] = { 1.0f / float(std::max(_FxWaveTableW, 1)), 1.0f / float(std::max(_FxWaveTableH, 1)), have_atlas ? 1.0f / float(atlas_size) : 0.0f, bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f };
	float const cloak_params[12] = {
		GpuCloakLook::RIPPLE_PX, GpuCloakLook::BEND_PX, GpuCloakLook::RIPPLE_FREQ, GpuCloakLook::RIPPLE_SPEED,
		GpuCloakLook::HIGHLIGHT, GpuCloakLook::HIGHLIGHT_PER_STRENGTH, GpuCloakLook::BLEND_PER_STRENGTH, GpuCloakLook::BLEND_MAX,
		GpuCloakLook::SWEEP_BAND_PX, GpuCloakLook::SWEEP_GLOW, float(GPU_CLOAK_HALO), GpuCloakLook::BUILDING_BLEND_MAX
	};
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	// bgfx discards texture bindings after each submit, including each scissored piece.
	bgfx::TextureHandle const air = { GpuCfx_Get_Air_Depth() };
	bool const have_lut = bgfx::isValid(_FxLutTex);
	auto const bind_world_inputs = [&]() {
		bgfx::setTexture(5, _FxWorldSampler, bgfx::TextureHandle{ world_idx }, point);
		bgfx::setTexture(6, _FxAirSampler, bgfx::isValid(air) ? air : depth, point);
		bgfx::setTexture(7, _FxLutSampler, have_lut ? _FxLutTex : _FxPostCopy, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		bgfx::setTexture(8, _FxGeomSampler, geom, point);
	};
	// All zero when off: Scene_At then returns the copy unchanged.
	float atmos_params[FX_ATMOS_VEC4 * 4] = {};
	if (_FxAtmosOn) {
		GpuAtmosphere const & a = _FxAtmos;
		float box[4] = { -1.0e6f, -1.0e6f, 1.0e6f, 1.0e6f };
		if (_FxMapClipOn) {
			box[0] = float(_FxMapClip[0] - origin_x);
			box[1] = float(_FxMapClip[1] - origin_y);
			box[2] = float(_FxMapClip[2] - origin_x);
			box[3] = float(_FxMapClip[3] - origin_y);
		}
		typedef Atmosphere::MoonLiftLook Moon;
		typedef StormLight::SplitLook Split;
		float east = 1.0f, north = 0.0f;
		IonStormClass::Render_Wind(east, north);
		static SkyClouds::DriftState fog;
		SkyClouds::Step_Drift(fog, a.Clock, east, north, 15.0 * SkyClouds::Wind_Scale(IonStormClass::Sim_Wind_Speed()));
		float const p[FX_ATMOS_VEC4 * 4] = {
			a.SkyRel[0], a.SkyRel[1], a.SkyRel[2], a.ShadowMix,
			a.SunRel[0], a.SunRel[1], a.SunRel[2], a.HighMix,
			a.Desaturate, a.Fog, a.Interference, a.Clock,
			a.FogRgb[0], a.FogRgb[1], a.FogRgb[2], a.Static,
			a.JitterPx, a.ChromaPx, a.Seed, 1.0f,
			a.IonStorm, a.IonExposure, a.IonGlow, a.IonGrade,
			a.IonGlowX, a.IonGlowY, a.MapX, a.MapY,
			a.IonGlowRgb[0], a.IonGlowRgb[1], a.IonGlowRgb[2], a.IonAuroraGain,
			a.IonAuroraClock, a.IonSurge, IonStormClass::Render_Storm_Darkness(), a.IonNeutral,
			a.IonDrift[0], a.IonDrift[1], a.IonDrift[2], a.IonNight,
			box[0], box[1], box[2], box[3],
			IonAurora::LIGHT_MUL, IonAurora::LIGHT_ADD, a.IonSurgeX, a.IonSurgeY,
			a.IonGradeGreen[0], a.IonGradeGreen[1], a.IonGradeGreen[2], a.IonLightSoften,
			a.IonGradeAmber[0], a.IonGradeAmber[1], a.IonGradeAmber[2], a.IonGradeLean,
			a.FogHeightMix, a.DepthBias, a.ZPixPerLepton, a.FogHeightSpan,
			a.MoonLift[0], a.MoonLift[1], a.MoonLift[2], 1.0f / Split::MOST,
			Moon::HELD_FROM, Moon::NONE_FROM, Moon::COLOUR_FROM, Moon::COLOUR_NONE,
			a.IonSplitLight[0], a.IonSplitLight[1], a.IonSplitLight[2], a.IonSplit,
			a.IonSplitShade[0], a.IonSplitShade[1], a.IonSplitShade[2], Split::FADE,
			a.IonSplitFrom, a.IonSplitTo, Split::LIGHT_GAIN, Split::STRONG_GAIN,
			a.RichFog, a.Vibrance, a.OliveShift, a.FogHeightLo,
			a.FogSunRgb[0], a.FogSunRgb[1], a.FogSunRgb[2], a.FogHeightHi,
			have_lut ? a.LutStrength : 0.0f, float(ColorLut::SIZE), a.NeonProtect, have_geom ? 1.0f : 0.0f,
			float(fog.OffA - fog.OffB), float(fog.OffA + fog.OffB), 0.0f, 0.0f
		};
		std::memcpy(atmos_params, p, sizeof(p));
	}
	// All zero unless the Mutated light is on this frame: Mutant_Light is then skipped.
	float mutant_params[GPU_MUTANT_VEC4 * 4] = {};
	if (_FxAtmosOn && _FxMutantOn) {
		std::memcpy(mutant_params, _FxMutant, sizeof(mutant_params));
	}
	// All zero unless a ground option of Temperate or Desert is on: the default program then grades as before.
	float ground_params[GPU_GROUND_VEC4 * 4] = {};
	if (_FxAtmosOn && _FxGroundOn) {
		std::memcpy(ground_params, _FxGround, sizeof(ground_params));
	}

	// The atmosphere first, over the whole view; every effect below reads it through Scene_At.
	bool use_mutant = false;
	if (_FxAtmosOn && _FxMutantOn && bgfx::isValid(_FxSceneMutantProg) && bgfx::isValid(_FxSceneMutantFieldProg)
		&& bgfx::isValid(_FxMutantSampler) && Ensure_Mutant_Target(w, h)
		&& TransientBuf::Avail_Vertices(4u, _Layout) >= 4u && TransientBuf::Avail_Indices(6u) >= 6u) {
		bgfx::TransientVertexBuffer mtvb;
		bgfx::TransientIndexBuffer mtib;
		bgfx::allocTransientVertexBuffer(&mtvb, 4u, _Layout);
		bgfx::allocTransientIndexBuffer(&mtib, 6u);
		PostVertex * mdst = reinterpret_cast<PostVertex *>(mtvb.data);
		float const mw = float(_FxMutantW);
		float const mh = float(_FxMutantH);
		float const fw = float(w);
		float const fh = float(h);
		mdst[0] = PostVertex{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		mdst[1] = PostVertex{ mw,   0.0f, fw,   0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		mdst[2] = PostVertex{ mw,   mh,   fw,   fh,   0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		mdst[3] = PostVertex{ 0.0f, mh,   0.0f, fh,   0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
		uint16_t * midx = reinterpret_cast<uint16_t *>(mtib.data);
		midx[0] = 0; midx[1] = 1; midx[2] = 2; midx[3] = 0; midx[4] = 2; midx[5] = 3;
		bgfx::setViewFrameBuffer(mutant_view_id, _FxMutantFb);
		bgfx::setViewRect(mutant_view_id, 0, 0, uint16_t(_FxMutantW), uint16_t(_FxMutantH));
		bgfx::setViewClear(mutant_view_id, BGFX_CLEAR_NONE);
		Set_View_Ortho(mutant_view_id, _FxMutantW, _FxMutantH);
		bgfx::setUniform(_FxAtmosParams, atmos_params, FX_ATMOS_VEC4);
		bgfx::setUniform(_FxMutantParams, mutant_params, GPU_MUTANT_VEC4);
		bgfx::setVertexBuffer(0, &mtvb);
		bgfx::setIndexBuffer(&mtib);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
		bgfx::submit(mutant_view_id, _FxSceneMutantFieldProg);
		use_mutant = true;
	}
	bgfx::ProgramHandle const scene_prog = use_mutant ? _FxSceneMutantProg : _FxSceneProg;
	if (_FxAtmosOn && TransientBuf::Avail_Vertices(4u, _Layout) >= 4u && TransientBuf::Avail_Indices(6u) >= 6u) {
		bgfx::TransientVertexBuffer tvb;
		bgfx::TransientIndexBuffer tib;
		bgfx::allocTransientVertexBuffer(&tvb, 4u, _Layout);
		bgfx::allocTransientIndexBuffer(&tib, 6u);
		PostVertex * dst = reinterpret_cast<PostVertex *>(tvb.data);
		float const ox = float(origin_x);
		float const oy = float(origin_y);
		dst[0] = PostVertex{ ox, oy, 0.0f, 0.0f, 7.0f, 0.0f, 0.0f, GPU_FX_NO_DEPTH, 0.0f, 0.0f, 0.0f, 0.0f };
		dst[1] = PostVertex{ ox + float(w), oy, 0.0f, 0.0f, 7.0f, 0.0f, 0.0f, GPU_FX_NO_DEPTH, 0.0f, 0.0f, 0.0f, 0.0f };
		dst[2] = PostVertex{ ox + float(w), oy + float(h), 0.0f, 0.0f, 7.0f, 0.0f, 0.0f, GPU_FX_NO_DEPTH, 0.0f, 0.0f, 0.0f, 0.0f };
		dst[3] = PostVertex{ ox, oy + float(h), 0.0f, 0.0f, 7.0f, 0.0f, 0.0f, GPU_FX_NO_DEPTH, 0.0f, 0.0f, 0.0f, 0.0f };
		uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
		idx[0] = 0; idx[1] = 1; idx[2] = 2; idx[3] = 0; idx[4] = 2; idx[5] = 3;
		for (int pi = 0; pi < piece_count; ++pi) {
			GpuPostRect const & p = pieces[pi];
			int sx = 0, sy = 0, sw = 0, sh = 0;
			if (!Scene_Scissor(p.X0, p.Y0, p.X1, p.Y1, sx, sy, sw, sh)) {
				continue;
			}
			bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
			bind_world_inputs();
			bgfx::setTexture(0, _FxSceneSampler, _FxPostCopy, point);
			bgfx::setTexture(1, _FxDepthSampler, depth, point);
			bgfx::setTexture(2, _FxTableSampler, bgfx::isValid(_FxWaveTable) ? _FxWaveTable : _FxPostCopy, point);
			if (bgfx::isValid(_FxAtlasSampler)) {
				bgfx::setTexture(3, _FxAtlasSampler, _FxPostCopy, point);
			}
			bgfx::setUniform(_FxViewParams, view_params);
			bgfx::setUniform(_FxCopyParams, copy_params);
			bgfx::setUniform(_FxTableParams, table_params);
			bgfx::setUniform(_FxAtmosParams, atmos_params, FX_ATMOS_VEC4);
			bgfx::setUniform(_FxGroundParams, ground_params, GPU_GROUND_VEC4);
			if (use_mutant) {
				bgfx::setTexture(4, _FxMutantSampler, _FxMutantTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
				bgfx::setUniform(_FxMutantParams, mutant_params, GPU_MUTANT_VEC4);
			}
			bgfx::setVertexBuffer(0, &tvb);
			bgfx::setIndexBuffer(&tib);
			bgfx::setState(BGFX_STATE_WRITE_RGB);
			bgfx::submit(view_id, scene_prog);
		}
	}

	int run = 0;
	while (run < quads) {
		uint8_t const code = _FxSceneCodes[size_t(run)];
		int end = run + 1;
		while (end < quads && end - run < 16000 && _FxSceneCodes[size_t(end)] == code) {
			++end;
		}
		int const want = end - run;
		uint32_t const max_v = TransientBuf::Avail_Vertices(uint32_t(want) * 4u, _Layout);
		uint32_t const max_i = TransientBuf::Avail_Indices(uint32_t(want) * 6u);
		int const count = int(std::min<uint32_t>(max_v / 4u, max_i / 6u));
		if (count <= 0) {
			break;
		}
		end = run + count;
		bgfx::TransientVertexBuffer tvb;
		bgfx::TransientIndexBuffer tib;
		bgfx::allocTransientVertexBuffer(&tvb, uint32_t(count) * 4u, _Layout);
		bgfx::allocTransientIndexBuffer(&tib, uint32_t(count) * 6u);
		if (!TransientBuf::Granted(tvb, tib, count, 4u, 6u, sizeof(PostVertex))) {
			break;
		}
		PostVertex * dst = reinterpret_cast<PostVertex *>(tvb.data);
		std::memcpy(dst, _FxSceneVerts.data() + size_t(run) * 4u, size_t(count) * 4u * sizeof(PostVertex));
		for (int i = 0; i < count * 4; ++i) {
			dst[i].X += float(origin_x);
			dst[i].Y += float(origin_y);
		}
		uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
		for (int i = 0; i < count; ++i) {
			uint16_t const base = uint16_t(i * 4);
			idx[i * 6 + 0] = uint16_t(base + 0);
			idx[i * 6 + 1] = uint16_t(base + 1);
			idx[i * 6 + 2] = uint16_t(base + 2);
			idx[i * 6 + 3] = uint16_t(base + 0);
			idx[i * 6 + 4] = uint16_t(base + 2);
			idx[i * 6 + 5] = uint16_t(base + 3);
		}
		uint64_t const state = (code == 1)
			? (BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_ONE))
			: BGFX_STATE_WRITE_RGB;
		bgfx::ProgramHandle const vert_prog = (code != 1) ? scene_prog : _FxSceneProg;
		// Silhouettes in the 3D vehicles' own picture, which may be finer than the 1x one.
		bgfx::TextureHandle const mesh_tex = { _FxMeshCloakTex };
		bool const by_mesh = code == 2 && bgfx::isValid(mesh_tex);
		float run_table[4];
		std::memcpy(run_table, table_params, sizeof(run_table));
		run_table[2] = by_mesh ? _FxMeshCloakShare : run_table[2];
		for (int pi = 0; pi < piece_count; ++pi) {
			GpuPostRect const & p = pieces[pi];
			int sx = 0, sy = 0, sw = 0, sh = 0;
			if (!Scene_Scissor(p.X0, p.Y0, p.X1, p.Y1, sx, sy, sw, sh)) {
				continue;
			}
			bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
			bind_world_inputs();
			bgfx::setTexture(0, _FxSceneSampler, _FxPostCopy, point);
			bgfx::setTexture(1, _FxDepthSampler, depth, point);
			bgfx::setTexture(2, _FxTableSampler, bgfx::isValid(_FxWaveTable) ? _FxWaveTable : _FxPostCopy, point);
			bgfx::setUniform(_FxViewParams, view_params);
			bgfx::setUniform(_FxCopyParams, copy_params);
			bgfx::setUniform(_FxTableParams, run_table);
			bgfx::setUniform(_FxAtmosParams, atmos_params, FX_ATMOS_VEC4);
			bgfx::setUniform(_FxGroundParams, ground_params, GPU_GROUND_VEC4);
			if (bgfx::isValid(_FxAtlasSampler)) {
				bgfx::TextureHandle const atlas = { atlas_idx };
				bgfx::setTexture(3, _FxAtlasSampler, by_mesh ? mesh_tex : (have_atlas ? atlas : _FxPostCopy), point);
				bgfx::setUniform(_FxCloakParams, cloak_params, 3);
			}
			if (use_mutant && code != 1) {
				bgfx::setTexture(4, _FxMutantSampler, _FxMutantTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
				bgfx::setUniform(_FxMutantParams, mutant_params, GPU_MUTANT_VEC4);
			}
			bgfx::setVertexBuffer(0, &tvb);
			bgfx::setIndexBuffer(&tib);
			bgfx::setState(state);
			bgfx::submit(view_id, vert_prog);
		}
		run = end;
	}

	/*
	 * Buildings under a cloak (docs/gpu_water_stealth.md section 2.1): one quad and one submit
	 * per building, its members' places in u_fxGroup, so the whole building is one silhouette.
	 * Read from the same copy as the list above. Nothing without a cloaked building in view.
	 */
	if (have_atlas && bgfx::isValid(_FxGroupParams)) {
		bgfx::TextureHandle const atlas = { atlas_idx };
		for (FxCloakGroup const & g : _FxCloakGroups) {
			for (int pi = 0; pi < piece_count; ++pi) {
				GpuPostRect const & p = pieces[pi];
				int sx = 0, sy = 0, sw = 0, sh = 0;
				if (!Scene_Scissor(p.X0, p.Y0, p.X1, p.Y1, sx, sy, sw, sh)) {
					continue;
				}
				if (TransientBuf::Avail_Vertices(4u, _Layout) < 4u || TransientBuf::Avail_Indices(6u) < 6u) {
					return;
				}
				bgfx::TransientVertexBuffer tvb;
				bgfx::TransientIndexBuffer tib;
				bgfx::allocTransientVertexBuffer(&tvb, 4u, _Layout);
				bgfx::allocTransientIndexBuffer(&tib, 6u);
				PostVertex * dst = reinterpret_cast<PostVertex *>(tvb.data);
				float const ox = float(origin_x);
				float const oy = float(origin_y);
				dst[0] = PostVertex{ g.X0 + ox, g.Y0 + oy, 0.0f, 0.0f, 4.0f, 0.0f, 0.0f, GPU_FX_NO_DEPTH, g.Params[0], g.Params[1], g.Params[2], g.Params[3] };
				dst[1] = PostVertex{ g.X1 + ox, g.Y0 + oy, 0.0f, 0.0f, 4.0f, 0.0f, 0.0f, GPU_FX_NO_DEPTH, g.Params[0], g.Params[1], g.Params[2], g.Params[3] };
				dst[2] = PostVertex{ g.X1 + ox, g.Y1 + oy, 0.0f, 0.0f, 4.0f, 0.0f, 0.0f, GPU_FX_NO_DEPTH, g.Params[0], g.Params[1], g.Params[2], g.Params[3] };
				dst[3] = PostVertex{ g.X0 + ox, g.Y1 + oy, 0.0f, 0.0f, 4.0f, 0.0f, 0.0f, GPU_FX_NO_DEPTH, g.Params[0], g.Params[1], g.Params[2], g.Params[3] };
				uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
				idx[0] = 0; idx[1] = 1; idx[2] = 2; idx[3] = 0; idx[4] = 2; idx[5] = 3;
				bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
				bgfx::setTexture(0, _FxSceneSampler, _FxPostCopy, point);
				bgfx::setTexture(1, _FxDepthSampler, depth, point);
				bgfx::setTexture(2, _FxTableSampler, bgfx::isValid(_FxWaveTable) ? _FxWaveTable : _FxPostCopy, point);
				bgfx::setTexture(3, _FxAtlasSampler, atlas, point);
				bind_world_inputs();
				bgfx::setUniform(_FxViewParams, view_params);
				bgfx::setUniform(_FxCopyParams, copy_params);
				bgfx::setUniform(_FxTableParams, table_params);
				bgfx::setUniform(_FxCloakParams, cloak_params, 3);
				bgfx::setUniform(_FxGroupParams, g.Uniforms, GPU_FX_GROUP_VEC4);
				bgfx::setUniform(_FxAtmosParams, atmos_params, FX_ATMOS_VEC4);
				bgfx::setUniform(_FxGroundParams, ground_params, GPU_GROUND_VEC4);
				if (use_mutant) {
					bgfx::setTexture(4, _FxMutantSampler, _FxMutantTex, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
					bgfx::setUniform(_FxMutantParams, mutant_params, GPU_MUTANT_VEC4);
				}
				bgfx::setVertexBuffer(0, &tvb);
				bgfx::setIndexBuffer(&tib);
				bgfx::setState(BGFX_STATE_WRITE_RGB);
				bgfx::submit(view_id, scene_prog);
			}
		}
	}
}


/*
 * ============================================================================================
 *  Interface protection, normal display path (weather_audit.md section 9). Render-only.
 * ============================================================================================
 */

bool GpuPost_Ui_Restore_Available(void)
{
	return _Initialized && _Enabled && bgfx::isValid(_RestoreProg);
}

/// <summary>
/// Puts the frame texture's own pixel back wherever the interface mask is set, inside the given
/// rectangles (frame pixels) and cut by the pieces. Drawn after the grade, lights, clouds, dust,
/// weather, flash, glows and haze, before the soft shroud: the interface the CPU drew into the
/// composite then reaches the screen exactly as drawn, whatever the weather did to the world
/// around it. Pixels whose mask is clear are discarded, so the world keeps every weather effect.
/// </summary>
void GpuPost_Submit_Ui_Restore(uint16_t view_id, uint16_t frame_tex_idx, uint16_t mask_tex_idx, int frame_w, int frame_h, GpuPostRect const * rects, int rect_count, GpuPostRect const * pieces, int piece_count)
{
	if (!GpuPost_Ui_Restore_Available() || rects == nullptr || rect_count <= 0 || pieces == nullptr || piece_count <= 0 || frame_w <= 0 || frame_h <= 0) {
		return;
	}
	if (frame_tex_idx == bgfx::kInvalidHandle || mask_tex_idx == bgfx::kInvalidHandle) {
		return;
	}

	static std::vector<PostVertex> s_verts;
	s_verts.clear();
	s_verts.reserve(size_t(rect_count) * 4u);
	float const iw = 1.0f / float(frame_w);
	float const ih = 1.0f / float(frame_h);
	for (int i = 0; i < rect_count; ++i) {
		GpuPostRect const & r = rects[i];
		if (r.X0 >= r.X1 || r.Y0 >= r.Y1) {
			continue;
		}
		Append_Quad(
			s_verts,
			float(r.X0), float(r.Y0), float(r.X1), float(r.Y1),
			float(r.X0) * iw, float(r.Y0) * ih, float(r.X1) * iw, float(r.Y1) * ih,
			0.0f, 0.0f, 0.0f, 0.0f,
			1.0f, 1.0f, 1.0f, 1.0f);
	}
	int const quads = int(s_verts.size() / 4u);
	if (quads <= 0) {
		return;
	}

	bgfx::TextureHandle const frame = { frame_tex_idx };
	bgfx::TextureHandle const mask = { mask_tex_idx };
	uint32_t const point = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	int offset = 0;
	while (offset < quads) {
		int const want = std::min(quads - offset, TransientBuf::MAX_QUADS_PER_BATCH);
		uint32_t const max_v = TransientBuf::Avail_Vertices(uint32_t(want) * 4u, _Layout);
		uint32_t const max_i = TransientBuf::Avail_Indices(uint32_t(want) * 6u);
		int const batch = int(std::min<uint32_t>(max_v / 4u, max_i / 6u));
		if (batch <= 0) {
			break;
		}
		bgfx::TransientVertexBuffer tvb;
		bgfx::TransientIndexBuffer tib;
		bgfx::allocTransientVertexBuffer(&tvb, uint32_t(batch) * 4u, _Layout);
		bgfx::allocTransientIndexBuffer(&tib, uint32_t(batch) * 6u);
		std::memcpy(tvb.data, s_verts.data() + size_t(offset) * 4u, size_t(batch) * 4u * sizeof(PostVertex));
		uint16_t * idx = reinterpret_cast<uint16_t *>(tib.data);
		for (int i = 0; i < batch; ++i) {
			uint16_t const base = uint16_t(i * 4);
			idx[i * 6 + 0] = uint16_t(base + 0);
			idx[i * 6 + 1] = uint16_t(base + 1);
			idx[i * 6 + 2] = uint16_t(base + 2);
			idx[i * 6 + 3] = uint16_t(base + 0);
			idx[i * 6 + 4] = uint16_t(base + 2);
			idx[i * 6 + 5] = uint16_t(base + 3);
		}
		for (int pi = 0; pi < piece_count; ++pi) {
			GpuPostRect const & p = pieces[pi];
			int sx = 0, sy = 0, sw = 0, sh = 0;
			if (!Scene_Scissor(p.X0, p.Y0, p.X1, p.Y1, sx, sy, sw, sh)) {
				continue;
			}
			bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
			bgfx::setVertexBuffer(0, &tvb);
			bgfx::setIndexBuffer(&tib);
			bgfx::setTexture(0, _RestoreFrameSampler, frame, point);
			bgfx::setTexture(1, _RestoreMaskSampler, mask, point);
			bgfx::setState(BGFX_STATE_WRITE_RGB);
			bgfx::submit(view_id, _RestoreProg);
		}
		offset += batch;
	}
}

bool GpuPost_AA3D_Available(int aa_mode, int sharpen_3d)
{
	if (!_Initialized) {
		return false;
	}
	AA3D::AntiAliasMode const mode = AA3D::Clamp_AntiAlias(aa_mode);
	int const sharpen = AA3D::Clamp_Sharpen(sharpen_3d);
	if (!AA3D::Post_Pass_Active(mode, sharpen)) {
		return false;
	}
	bool const has_fxaa = bgfx::isValid(_AaFxaaProg);
	bool const has_smaa = bgfx::isValid(_AaSmaaEdgeProg) && bgfx::isValid(_AaSmaaBlendProg);
	if (mode == AA3D::AntiAliasMode::SMAA) {
		return has_smaa || has_fxaa;
	}
	return has_fxaa;
}

void GpuPost_AA3D_Release_Targets(void)
{
	Destroy_Aa_Targets();
}

bool GpuPost_Submit_AA3D(
	uint16_t copy_view_id,
	uint16_t edge_view_id,
	uint16_t resolve_view_id,
	uint16_t copy_prog_idx,
	uint16_t target_fb_idx,
	uint16_t target_tex_idx,
	int target_w,
	int target_h,
	int aa_mode,
	int sharpen_3d,
	GpuPostRect const * pieces,
	int piece_count)
{
	if (!_Initialized || pieces == nullptr || piece_count <= 0 || target_w <= 0 || target_h <= 0) {
		Destroy_Aa_Targets();
		return false;
	}
	AA3D::AntiAliasMode const mode = AA3D::Clamp_AntiAlias(aa_mode);
	int const sharpen = AA3D::Clamp_Sharpen(sharpen_3d);
	if (!AA3D::Post_Pass_Active(mode, sharpen)) {
		Destroy_Aa_Targets();
		return false;
	}

	bool const has_fxaa = bgfx::isValid(_AaFxaaProg);
	bool const has_smaa = bgfx::isValid(_AaSmaaEdgeProg) && bgfx::isValid(_AaSmaaBlendProg);
	bool use_smaa = (mode == AA3D::AntiAliasMode::SMAA) && has_smaa;
	if (!use_smaa && !has_fxaa) {
		Destroy_Aa_Targets();
		return false;
	}

	bgfx::ProgramHandle const copy_prog = { copy_prog_idx };
	bgfx::FrameBufferHandle const target_fb = { target_fb_idx };
	bgfx::TextureHandle const target_tex = { target_tex_idx };
	if (!bgfx::isValid(copy_prog) || !bgfx::isValid(target_fb) || !bgfx::isValid(target_tex)) {
		return false;
	}

	if (!Ensure_Aa_Input_Tex(target_w, target_h)) {
		return false;
	}
	if (use_smaa) {
		if (!Ensure_Aa_Edge_Target(target_w, target_h)) {
			if (has_fxaa) {
				use_smaa = false;
			} else {
				return false;
			}
		}
	} else {
		Destroy_Aa_Edge_Target();
	}

	// Compute clamped bounding box of all pieces so UV taps never sample past the world rect.
	int bx0 = target_w;
	int by0 = target_h;
	int bx1 = 0;
	int by1 = 0;
	for (int pi = 0; pi < piece_count; ++pi) {
		int const x0 = std::clamp(pieces[pi].X0, 0, target_w);
		int const y0 = std::clamp(pieces[pi].Y0, 0, target_h);
		int const x1 = std::clamp(pieces[pi].X1, 0, target_w);
		int const y1 = std::clamp(pieces[pi].Y1, 0, target_h);
		if (x1 > x0 && y1 > y0) {
			bx0 = std::min(bx0, x0);
			by0 = std::min(by0, y0);
			bx1 = std::max(bx1, x1);
			by1 = std::max(by1, y1);
		}
	}
	if (bx1 <= bx0 || by1 <= by0) {
		return false;
	}

	bool const flipv = bgfx::getCaps()->originBottomLeft;
	float const vtop = flipv ? 1.0f : 0.0f;
	float const vbot = flipv ? 0.0f : 1.0f;
	float const fw = float(target_w);
	float const fh = float(target_h);
	float const umin = (float(bx0) + 0.5f) / fw;
	float const umax = std::max(umin, (float(bx1) - 0.5f) / fw);
	float const vy0 = (float(by0) + 0.5f) / fh;
	float const vy1 = std::max(vy0, (float(by1) - 0.5f) / fh);
	float const vmin = flipv ? (1.0f - vy1) : vy0;
	float const vmax = flipv ? (1.0f - vy0) : vy1;
	float const clamp_uv[4] = { umin, vmin, umax, vmax };

	auto submit_pieces = [&](bgfx::ViewId vid, bgfx::ProgramHandle prog, uint64_t state,
		float const params0[4], uint32_t tex0_flags, bgfx::TextureHandle tex1) {
		if (TransientBuf::Avail_Vertices(6u, _AaLayout) < 6u) {
			return;
		}
		bgfx::TransientVertexBuffer tvb;
		bgfx::allocTransientVertexBuffer(&tvb, 6u, _AaLayout);
		AaVertex * v = reinterpret_cast<AaVertex *>(tvb.data);
		uint32_t const white = 0xFFFFFFFFu;
		v[0] = { 0.0f, 0.0f, 0.0f, vtop, white };
		v[1] = { fw,   0.0f, 1.0f, vtop, white };
		v[2] = { fw,   fh,   1.0f, vbot, white };
		v[3] = { 0.0f, 0.0f, 0.0f, vtop, white };
		v[4] = { fw,   fh,   1.0f, vbot, white };
		v[5] = { 0.0f, fh,   0.0f, vbot, white };

		for (int pi = 0; pi < piece_count; ++pi) {
			GpuPostRect const & p = pieces[pi];
			int sx = 0, sy = 0, sw = 0, sh = 0;
			if (!Clamp_NonNegative_Scissor(p.X0, p.Y0, p.X1, p.Y1, sx, sy, sw, sh)) {
				continue;
			}
			bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
			bgfx::setVertexBuffer(0, &tvb);
			bgfx::setUniform(_AaParams0, params0);
			bgfx::setUniform(_AaParams1, clamp_uv);
			bgfx::setTexture(0, _AaTexSampler, _AaInputTex, tex0_flags);
			if (bgfx::isValid(tex1)) {
				bgfx::setTexture(1, _AaEdgeSampler, tex1, BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			}
			bgfx::setState(state);
			bgfx::submit(vid, prog);
		}
	};

	uint32_t const point_clamp = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint32_t const linear_clamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	float const sharp_str = AA3D::Sharpen_Fraction(sharpen);

	// Copy target_tex into _AaInputFb via a fullscreen render pass (never bgfx::blit) so
	// D3D12/D3D11/Vulkan track clean RENDER_TARGET <-> PIXEL_SHADER_RESOURCE transitions.
	if (TransientBuf::Avail_Vertices(6u, _AaLayout) < 6u) {
		return false;
	}
	{
		bgfx::ViewId const v_copy = bgfx::ViewId(copy_view_id);
		bgfx::setViewFrameBuffer(v_copy, _AaInputFb);
		bgfx::setViewRect(v_copy, 0, 0, uint16_t(target_w), uint16_t(target_h));
		bgfx::setViewClear(v_copy, BGFX_CLEAR_NONE);
		Set_View_Ortho(v_copy, target_w, target_h);
		bgfx::setViewMode(v_copy, bgfx::ViewMode::Sequential);

		bgfx::TransientVertexBuffer tvb;
		bgfx::allocTransientVertexBuffer(&tvb, 6u, _AaLayout);
		AaVertex * v = reinterpret_cast<AaVertex *>(tvb.data);
		uint32_t const white = 0xFFFFFFFFu;
		v[0] = { 0.0f, 0.0f, 0.0f, vtop, white };
		v[1] = { fw,   0.0f, 1.0f, vtop, white };
		v[2] = { fw,   fh,   1.0f, vbot, white };
		v[3] = { 0.0f, 0.0f, 0.0f, vtop, white };
		v[4] = { fw,   fh,   1.0f, vbot, white };
		v[5] = { 0.0f, fh,   0.0f, vbot, white };

		bgfx::setVertexBuffer(0, &tvb);
		bgfx::setTexture(0, _AaTexSampler, target_tex, point_clamp);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
		bgfx::submit(v_copy, copy_prog);
	}

	if (use_smaa) {
		bgfx::ViewId const v_edge = bgfx::ViewId(edge_view_id);
		bgfx::ViewId const v_res = bgfx::ViewId(resolve_view_id);

		bgfx::setViewFrameBuffer(v_edge, _AaEdgeFb);
		bgfx::setViewRect(v_edge, 0, 0, uint16_t(target_w), uint16_t(target_h));
		bgfx::setViewClear(v_edge, BGFX_CLEAR_COLOR, 0x000000FFu);
		Set_View_Ortho(v_edge, target_w, target_h);
		bgfx::setViewMode(v_edge, bgfx::ViewMode::Sequential);

		float const edge_params[4] = { 1.0f / fw, 1.0f / fh, 0.08f, 0.0f };
		submit_pieces(v_edge, _AaSmaaEdgeProg, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A,
			edge_params, point_clamp, BGFX_INVALID_HANDLE);

		bgfx::setViewFrameBuffer(v_res, target_fb);
		bgfx::setViewRect(v_res, 0, 0, uint16_t(target_w), uint16_t(target_h));
		bgfx::setViewClear(v_res, BGFX_CLEAR_NONE);
		Set_View_Ortho(v_res, target_w, target_h);
		bgfx::setViewMode(v_res, bgfx::ViewMode::Sequential);

		float const blend_params[4] = { 1.0f / fw, 1.0f / fh, sharp_str, 1.0f };
		submit_pieces(v_res, _AaSmaaBlendProg, BGFX_STATE_WRITE_RGB,
			blend_params, point_clamp, bgfx::getTexture(_AaEdgeFb));
		return true;
	}

	// FXAA 3.11 (or CAS-only when mode == Off and sharpen > 0).
	bgfx::ViewId const v_res = bgfx::ViewId(resolve_view_id);
	bgfx::setViewFrameBuffer(v_res, target_fb);
	bgfx::setViewRect(v_res, 0, 0, uint16_t(target_w), uint16_t(target_h));
	bgfx::setViewClear(v_res, BGFX_CLEAR_NONE);
	Set_View_Ortho(v_res, target_w, target_h);
	bgfx::setViewMode(v_res, bgfx::ViewMode::Sequential);

	bool const run_fxaa = (mode != AA3D::AntiAliasMode::Off);
	float const fxaa_params[4] = { 1.0f / fw, 1.0f / fh, sharp_str, run_fxaa ? 1.0f : 0.0f };
	submit_pieces(v_res, _AaFxaaProg, BGFX_STATE_WRITE_RGB,
		fxaa_params, run_fxaa ? linear_clamp : point_clamp, BGFX_INVALID_HANDLE);
	return true;
}
