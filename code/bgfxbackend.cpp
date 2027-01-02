/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The bgfx side of the presenter. This and the GPU terrain pass (gputerrain.cpp, compiled
// against bgfx only when OPENTS_GPU_TERRAIN is set) are the only translation units that
// include bgfx, which keeps the library's headers and build settings away from the rest
// of the engine.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d12.h>

#include "bgfxbackend.h"
#include "_rect.h"
#include "aa3d.h"
#include "autodetail.h"
#include "bgfxdevicelost.h"
#include "bgfxhooks.h"
#include "frameprof.h"
#include "frameticket.h"
#include "gamedirs.h"
#include "mainthread.h"
#include "memstats.h"
#include "opents_build.h"
#include "perfmon.h"
#include "perfmonoverlay.h"
#include "psoahead.h"
#include "psocache.h"
#include "renderprep.h"
#include "renderthread.h"
#include "sceneview.h"
#include "targetheap.h"

#include "cloudnoise.h"
#include "shroudnoise.h"
#include "skyclouds.h"
#include "dbgprint.h"
#include "transientbuf.h"
#include "except.h"
#include "imagefile.h"
#include "bandboxstyle.h"
#include "clippacing.h"
#include "cliprecorder.h"
#include "screencaplogic.h"
#include "gpucompare.h"
#include "gpumovie.h"
#include "gpushell.h"
#include "gpulight.h"
#include "gpucfx.h"
#include "gpupost.h"
#include "gpurectclamp.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "fpscamera.h"
#include "gpufps.h"
#include "hdrdisplay.h"
#include "hdrencode.h"
#include "observerzoom.h"
#include "zoomview.h"
#include "renderjobs.h"
#include "waterdisp.h"
#include "worldfilter.h"
#include "gpumesh.h"
#include "gpumuzzle.h"
#include "unitind.h"
#include "zoomdetail.h"

#include "opents/subsystems/rhi_framegraph.hpp"

#include <bx/allocator.h>
#include <bx/math.h>
#include <bgfx/bgfx.h>
#include <bgfx/embedded_shader.h>

#include <vs_ocornut_imgui.bin.h>
#include <fs_ocornut_imgui.bin.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <malloc.h>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

static const bgfx::EmbeddedShader _EmbeddedShaders[] = {
	BGFX_EMBEDDED_SHADER(vs_ocornut_imgui),
	BGFX_EMBEDDED_SHADER(fs_ocornut_imgui),
	BGFX_EMBEDDED_SHADER_END()
};


// Views render in ascending order: upload CPU frame into 32-bit RT_SCENE, run GPU post and
// weather/shroud overlays on RT_SCENE, then prescale and present to the backbuffer.
// RT_SCENE order (weather_audit.md section 9): world, then every weather operation (grade,
// ground lights, clouds and dust, rain/snow/spores/sand, flash) in VIEW_WORLD_WEATHER, then the
// haze and the transient glows, then the interface (restored CPU pixels on the normal path; the
// interface sprite layer, overlay lines and keyed CPU overlay in the GPU world view), then the
// soft shroud. So no weather grade reaches the interface, the tracers or the glows.
static const bgfx::ViewId VIEW_SCENE_UPLOAD  = 0;
// Displaced water (waterdisp.h): its fixed steps and the resolve, WaterDisp::VIEWS views, before all that draws water.
static const bgfx::ViewId VIEW_WAVES         = 1;	// ... to 6.
static const bgfx::ViewId VIEW_LIGHT         = 7;
static const bgfx::ViewId VIEW_WORLD         = 8;
// Read-only terrain-only depth snapshot (R32F, 1:1 with _RtWorldDepth) taken after VIEW_WORLD
// and before VIEW_OBJECTS so 3D ground shadows drape per-pixel across slopes without cliff/bridge hazards.
static const bgfx::ViewId VIEW_TERRAIN_DEPTH = 9;
// Directional orthographic shadow map for 3D buildings and vehicles (gpumesh.h).
static const bgfx::ViewId VIEW_MESH_SHADOW   = 10;
// Pictures of the 3D vehicles that are laid into the object view as pictures: cloaked and digging ones (gpumesh.h).
static const bgfx::ViewId VIEW_MESH_TILES    = 11;
// GPU world view: the depth of what flies, alone, for its own jets, lights and trails (gpusprite.h GpuSprite_Set_Air_Cover); first of the
// sprites' views, so it makes the voxels' images the later ones draw.
static const bgfx::ViewId VIEW_AIR           = 12;
static const bgfx::ViewId VIEW_OBJECTS       = 13;	// Shadow-mode sprites over the GPU terrain (gpusprite.cpp).
// Sample the finished scene depth before the material pass measures the cover over a mesh.
static const bgfx::ViewId VIEW_EFFECTS       = 14;
// GPU world view: sprites' baked material maps into the partial G-buffer, after the object view
// (gpusprite.cpp; docs/gpu_material_maps.md section 4).
static const bgfx::ViewId VIEW_MATERIAL      = 15;
// GPU world view: units, infantry and aircraft upside down for the reflection pass (gpusprite.h GpuSprite_Set_Mirror;
// drawn before the world view shows, which reads them).
static const bgfx::ViewId VIEW_MIRROR        = 16;
// GPU world view: the selected units as flat shapes, for the line round them (gpusprite.h GpuSprite_Set_Select_Outline).
static const bgfx::ViewId VIEW_SELECT        = 17;
static const bgfx::ViewId VIEW_REVEAL       = 18;
static const bgfx::ViewId VIEW_UI_SPRITES    = 19;	// GPU world view: the interface sprite layer (gpusprite.cpp).
static const bgfx::ViewId VIEW_WORLD_1X      = 20;	// Native HD zoom: box-downsample supersampled _RtWorldColor into 1x _ZoomBaseTarget.
static const bgfx::ViewId VIEW_WORLD_BASE    = 21;	// GPU world view: the world target and water reflections into RT_SCENE, before VIEW_MUTANT_FX/VIEW_WORLD_SHOW.
static const bgfx::ViewId VIEW_MUTANT_FX     = 22;	// Quarter-res Mutated light field prepass, before VIEW_WORLD_SHOW.
static const bgfx::ViewId VIEW_GODRAYS       = 23;	// Half-res volumetric god-ray march (Method A), before VIEW_WORLD_SHOW.
static const bgfx::ViewId VIEW_WORLD_SHOW     = 24;	// GPU world view: scene FX, world lights, and god rays into RT_SCENE.
static const bgfx::ViewId VIEW_WATER_SIM0     = 25;	// ... to 31 (7 fragment ping-pong passes: adv, div, 4x pres, proj).
static const bgfx::ViewId VIEW_WATER_SIM6     = 31;
static const bgfx::ViewId WATER_SIM_VIEWS     = 7;
static const bgfx::ViewId VIEW_VFX_WATER_COPY = 32;	// Fullscreen RT-to-SRV copy of scene_target for dynamically lit water reflections.
static const bgfx::ViewId VIEW_VFX_WATER_DRAW = 33;	// Physical water surface, rapids, caustics, reflections, waterfalls, spray, and mist.
static const bgfx::ViewId VIEW_WORLD_WEATHER  = 34;	// Water mist fx, grade, light/cloud overlays, weather particles, and rain.
static const bgfx::ViewId VIEW_POST_HAZE      = 35;
static const bgfx::ViewId VIEW_POST           = 36;
// GPU world view, simulated HDR (gpulight.h GpuLight_Submit_Hdr): the FLASH lights' energy into
// a float target, then the bloom chain (four levels down, three up). Read by the resolve in
// VIEW_POST_OVERLAYS. Nothing is submitted to them without a flash in view.
static const bgfx::ViewId VIEW_HDR_ENERGY     = 37;
static const bgfx::ViewId VIEW_HDR_BLOOM0     = 38;	// ... to 44 (GPU_LIGHT_BLOOM_VIEWS).
// Dim the finished scene before VIEW_POST_OVERLAYS so blits in VIEW_POST_OVERLAYS (such as
// GpuLight_Submit_Hdr_Resolve's _BaseCopy) read the already-dimmed scene instead of the full-bright copy.
static const bgfx::ViewId VIEW_WORLD_DIM      = 45;
static const bgfx::ViewId VIEW_VFX_COVER      = 46;	// F2 relief sampled by the weather pass.
static const bgfx::ViewId VIEW_CHEM_FLUID0    = 47;	// ... to 78 (2 steps x 16 ping-pong passes).
static const bgfx::ViewId CHEM_FLUID_VIEWS    = 32;
static const bgfx::ViewId VIEW_POST_OVERLAYS  = 79;
// 3D Anti-Aliasing & FidelityFX CAS (unzoomed): strictly after shroud/world lights and BEFORE 2D HUD composition.
static const bgfx::ViewId VIEW_AA_COPY        = 80;
static const bgfx::ViewId VIEW_AA_EDGE        = 81;
static const bgfx::ViewId VIEW_AA_RESOLVE     = 82;
// 2D HUD & overlays over RT_SCENE: UI sprites, keyed CPU overlay, 1:1 unit indicators, HUD cameos/super/modal.
static const bgfx::ViewId VIEW_WORLD_UI       = 83;
static const bgfx::ViewId VIEW_SHELL_PAGE     = 84;
static const bgfx::ViewId VIEW_SHELL_NAV      = 85;
static const bgfx::ViewId VIEW_ZOOM           = 86;	// Observer camera zoom: the finished scene magnified (Submit_Tactical_Zoom).
// 3D Anti-Aliasing & FidelityFX CAS (zoomed): strictly after zoomed world/3D meshes and BEFORE zoomed 2D HUD.
static const bgfx::ViewId VIEW_ZOOM_AA_COPY   = 87;
static const bgfx::ViewId VIEW_ZOOM_AA_EDGE   = 88;
static const bgfx::ViewId VIEW_ZOOM_AA_RESOLVE = 89;
static const bgfx::ViewId VIEW_ZOOM_UI        = 90;	// Zoomed 2D HUD: UnitInd_Submit_Zoomed, _ScreenUiTexture, exclusions, HUD cameos/super/modal.
// Movie frame reconstruction, restoration, CAS, and scene present (gpumovie.cpp). The views
// keep their natural ascending order strictly before VIEW_PRESCALE / VIEW_PRESENT so each pass
// reads the previous target without bgfx::setViewOrder; the parity read-back takes view 255.
static const bgfx::ViewId VIEW_MOVIE_DECODE   = 91;
static const bgfx::ViewId VIEW_MOVIE_RESTORE  = 92;
static const bgfx::ViewId VIEW_MOVIE_CAS      = 93;
static const bgfx::ViewId VIEW_MOVIE_SHOW     = 94;
// Video clip NV12 downscale and blit strictly after all UI/zoom/movie passes and before VIEW_PRESENT,
// so SDR and HDR10 clips capture the exact same finished picture (with interface, without REC badge).
static const bgfx::ViewId VIEW_CLIP_ENCODE    = 95;
static const bgfx::ViewId VIEW_CLIP_BLIT      = 96;
static const bgfx::ViewId VIEW_PRESCALE       = 97;
static const bgfx::ViewId VIEW_PRESENT        = 98;
// HDR10 output: VIEW_PRESENT draws the SDR frame into _SdrTarget and this view encodes it into the
// back buffer (its blit, which runs before its draw, copies a screenshot out of _SdrTarget).
static const bgfx::ViewId VIEW_HDR_ENCODE     = 99;
static const bgfx::ViewId VIEW_MOVIE_READ     = 255;
static_assert(VIEW_WATER_SIM0 + WATER_SIM_VIEWS == VIEW_VFX_WATER_COPY, "water sim views end where water copy begins");
static_assert(VIEW_WATER_SIM6 + 1 == VIEW_VFX_WATER_COPY, "VIEW_WATER_SIM6 is immediately before VIEW_VFX_WATER_COPY");
static_assert(VIEW_VFX_COVER + 1 == VIEW_CHEM_FLUID0, "chem fluid views start right after VFX cover");
static_assert(VIEW_CHEM_FLUID0 + CHEM_FLUID_VIEWS == VIEW_POST_OVERLAYS, "chem fluid views end where post overlays begin");
static_assert(VIEW_HDR_ENCODE < VIEW_MOVIE_READ, "render views must stay strictly below VIEW_MOVIE_READ");
static_assert(VIEW_REVEAL + 1 == VIEW_UI_SPRITES);
static_assert(VIEW_WAVES + WaterDisp::VIEWS == VIEW_LIGHT, "the water steps' views end where the light view begins");

/*
 * HDR10 output (hdrencode.h, docs: modernization/docs/hdr_output.md). Off, or on a renderer without
 * it, nothing here runs: the back buffer stays BGRA8 and every pass is as before.
 */
static int _HdrMode = HdrEncode::MODE_AUTO;
static int _HdrPaperSetting = 0;
static int _HdrPeakSetting = HdrEncode::DEFAULT_PEAK_SETTING;
static bool _HdrActive = false;				// The back buffer is R10G10B10A2 (bgfx sets ST 2084 / BT.2020).
static bool _HdrLogged = false;
static float _HdrPaper = HdrEncode::DEFAULT_PAPER_WHITE;
static float _HdrPeak = HdrEncode::DEFAULT_PAPER_WHITE;
static HdrDisplayInfo _HdrDisplay;
static bool _HdrDisplayRead = false;
static uint32_t _HdrDisplayChangeSeen = 0;
static std::chrono::steady_clock::time_point _HdrNextPoll;
static bgfx::FrameBufferHandle _SdrTarget = BGFX_INVALID_HANDLE;
static int _SdrTargetW = 0;
static int _SdrTargetH = 0;
static bgfx::UniformHandle _HdrUniform = BGFX_INVALID_HANDLE;	// fs_present_hdr10.sc: u_hdr.
static bgfx::TextureHandle _HdrShotTexture = BGFX_INVALID_HANDLE;	// Read-back copy of _SdrTarget for a screenshot.
static int _HdrShotW = 0;
static int _HdrShotH = 0;
static std::vector<uint8_t> _HdrShotPixels;
static uint32_t _HdrShotReady = 0;			// bgfx frame the read-back lands in; 0 while none is in flight.
static int _HdrProbeCountdown = -1;			// Presents until the next back-buffer probe (after a switch to HDR10; with the dump, at each screenshot).
static int _HdrProbeCount = 0;				// Probes logged since start; numbers the dump files.
static std::atomic<bool> _HdrProbeQueued(false);	// The next bgfx screenshot callback is the probe.
static bool _HdrFlashShowCopy = false;		// [Debug] HdrFlashShowCopy: the encode shows the pre-flash copy (map check).
static bool _HdrProbeDump = false;			// [Debug] HdrProbeDump: probe the back buffer and write the raw buffers.
static float _HdrProbePaper = HdrEncode::DEFAULT_PAPER_WHITE;	// Paper white of the queued probe (read on the render thread).
static bool _HdrEncodeFailed = false;		// The encode pass could not run: SDR until the settings, size or renderer change.
static std::vector<float> _HdrEncodeGpuMs;	// GPU time of VIEW_HDR_ENCODE per frame (bgfx view profiler), until logged.
static bool _HdrEncodeCostLogged = false;
static int _HdrMaskCount = 0;				// [Debug] HdrProbeDump: SDR-frame alpha dumps written (HDRMASK_<n>.BIN).
/*
 * Lightning flashes with highlights raised (hdrencode.h Expand_Flashed): the scene just before the flashes are drawn
 * (a copy made in the interface step, where gpupost draws the flashes it held back), and the map from a window pixel
 * to that copy, so the encode lifts a pixel by its lift before the flash. Only on presents with a flash.
 */
static bgfx::TextureHandle _HdrPreFlash = BGFX_INVALID_HANDLE;
static int _HdrPreFlashW = 0;
static int _HdrPreFlashH = 0;
static int _HdrPreFlashFailW = 0;			// Size at which the copy could not be made (not retried at that size).
static int _HdrPreFlashFailH = 0;
static bool _HdrFlashCopied = false;		// This present's scene has a pre-flash copy.
static bool _HdrFlashOn = false;			// The encode reads the copy (set per present; kept for encode-only frames).
static float _HdrFlashMap[4] = {};			// copy uv = window pixel * xy + zw.
static bgfx::UniformHandle _HdrFlashUniform = BGFX_INVALID_HANDLE;	// fs_present_hdr10.sc: u_hdrFlash.
static bgfx::UniformHandle _HdrMapUniform = BGFX_INVALID_HANDLE;	// fs_present_hdr10.sc: u_hdrMap.
static bgfx::UniformHandle _HdrPreSampler = BGFX_INVALID_HANDLE;	// fs_present_hdr10.sc: s_pre.


static void Destroy_Sdr_Target(void);
static bool Ensure_Pre_Flash(int width, int height);
static void Submit_Hdr10_Encode(void);
static void Hdr_Take_Screenshot(uint32_t completed_frame);


static bool Hdr_Raises_Highlights(void)
{
	return(_HdrActive && _HdrPeak > _HdrPaper + 0.5f);
}


static bool _Initialized = false;

// The renderer's side of bgfx::frame() runs on its own thread (renderthread.h) unless
// [Debug] RenderThread=no. Chosen at start-up; the game thread stays bgfx's API thread.
static bool _RenderThreadWanted = true;
static bool _RenderThreadOn = false;

static std::mutex _DeviceLostLock;
static bool _DeviceLostPending = false;
static std::string _DeviceLostMessage;
static bool _DeviceRecovered = false;
static BgfxDeviceLostPolicy _DeviceLostPolicy;

static bool _HasInitParams = false;
static NativeWindow _InitWindow = {};
static BackendRenderer _InitRenderer = BACKEND_RENDERER_AUTO;
static bool _InitVSync = false;

static opents::subsystems::RhiFrameGraph _FrameGraph;

static bgfx::TextureHandle _FrameTexture = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _Program = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _TextureSampler = BGFX_INVALID_HANDLE;
static bgfx::FrameBufferHandle _SceneTarget = BGFX_INVALID_HANDLE;
static bgfx::FrameBufferHandle _PrescaleTarget = BGFX_INVALID_HANDLE;
static bgfx::VertexLayout _VertexLayout;

static int _SceneWidth = 0;
static int _SceneHeight = 0;
static double _LastGpuTimeMs = 0.0;
static double _FrameCallMs = 0.0;			// Logging only: time in bgfx::frame() since the last take.
static unsigned int _FrameCallCount = 0;
static uint64_t _LastD3D12TexCreates = 0;
static bool _GpuProfilerEnabled = false;
static bool _StatsOverlay = false;			// bgfx's own frame stats overlay (Developer page).

static int _FrameWidth = 0;
static int _FrameHeight = 0;
static int _PrescaleWidth = 0;
static int _PrescaleHeight = 0;
static int _DrawableWidth = 0;
static int _DrawableHeight = 0;
static unsigned int _ResetFlags = BGFX_RESET_FLIP_AFTER_RENDER;

// 3D Anti-Aliasing & Filtering Suite state (aa3d.h, Backend_Set_AA3D).
static AA3D::AntiAliasMode _AaMode = AA3D::DEFAULT_AA_MODE;
static AA3D::AnisoMode _AnisoMode = AA3D::DEFAULT_ANISO_MODE;
static int _Sharpen3D = AA3D::DEFAULT_SHARPEN_3D;

static unsigned int Build_Reset_Flags(bool vsync)
{
	return BGFX_RESET_FLIP_AFTER_RENDER
		| (vsync ? BGFX_RESET_VSYNC : BGFX_RESET_NONE)
		| (AA3D::Hardware_Aniso_Enabled(_AnisoMode) ? BGFX_RESET_MAXANISOTROPY : BGFX_RESET_NONE);
}

// Transient vertex space for one frame (two copies: submit + render, CPU + GPU).
// Worst-case 4K storm (ATMO_QUAD_LIMIT 24.7 MiB + director weather 8.3 MiB) plus max sprites (9.0 MiB)
// fits in 64 MiB with >1.5x headroom (down from 128 MiB).
static constexpr uint32_t TRANSIENT_VERTEX_BUFFER_BYTES = 64u * 1024u * 1024u;
// Transient index space for one frame. Sum of all index caps (weather 2.1 MiB + 32-bit sprites 4.5 MiB
// + CFX 1.1 MiB + glows/other 1.3 MiB = 9.0 MiB) fits in 16 MiB with >1.75x headroom (down from 32 MiB).
static constexpr uint32_t TRANSIENT_INDEX_BUFFER_BYTES = 16u * 1024u * 1024u;

// True while the frame texture holds the game's own 565 layout. When the hardware cannot
// sample that format the frame is widened to 32 bits on the way in instead.
static bool _FrameIs565 = false;
static unsigned int * _ConvertBuffer = NULL;
static unsigned int _ConvertTable[65536];

// GPU cloud shadow overlay (see Backend_Set_Cloud_Overlay).
static bgfx::TextureHandle _CloudTexture = BGFX_INVALID_HANDLE;
static bool _CloudTextureFailed = false;
static int _CloudX = 0;
static int _CloudY = 0;
static int _CloudW = 0;
static int _CloudH = 0;
static float _CloudUV[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };	// u0, du/dx, du/dy, v0, dv/dx, dv/dy.
static float _CloudStrength = 0.0f;
// Fair-weather cloud patches (Backend_Set_Fair_Clouds): the same noise thresholded to a coverage.
static bgfx::TextureHandle _CloudFairTexture = BGFX_INVALID_HANDLE;
static bool _CloudFairTextureFailed = false;
static float _CloudFairUV[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static float _CloudFairStrength = 0.0f;
static float _CloudFairCore = 0.03f;
static float _CloudFairEdge = 0.62f;
static float _DustUV[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static float _DustUV2[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static bool _DustLayer2Valid = false;
static float _DustStrength = 0.0f;
static bool _DustBlizzard = false;		// The storm haze is a blizzard white-out (snow theater).
static float _DustDaylight = 1.0f;		// 0 night .. 1 day, so veils stay lit by the scene.
static bool _HdrSnow = false;			// True during snow theatre tactical frames (softer HDR expansion).
static int _CloudFreshPresents = 0;
static bool _CloudHeld = false;
static bgfx::TextureHandle _DustTexture = BGFX_INVALID_HANDLE;
static bool _DustTextureFailed = false;

// GPU world view: the sky cloud layer (see Backend_Set_Sky_Clouds), held and lapsing with the cloud overlay.
static bgfx::TextureHandle _SkyTexture = BGFX_INVALID_HANDLE;
static bool _SkyTextureFailed = false;
static int _SkyX = 0;
static int _SkyY = 0;
static int _SkyW = 0;
static int _SkyH = 0;
static float _SkyUV[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static float _SkyAlpha = 0.0f;
static float _SkyRgb[3] = { 1.0f, 1.0f, 1.0f };
static int _SkyFreshPresents = 0;

// GPU light overlay (see Backend_Set_Light_Overlay): additive soft glows from one radial texture.
static bgfx::TextureHandle _LightTexture = BGFX_INVALID_HANDLE;
static bool _LightTextureFailed = false;
static BackendLight _Lights[BACKEND_MAX_LIGHTS];
static int _LightCount = 0;
static int _LightFreshPresents = 0;
static bool _LightHeld = false;

// GPU soft shroud overlay (see Backend_Set_Shroud_Overlay and shroudfx.cpp).
static bgfx::TextureHandle _ShroudTexture = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _ShroudNoiseTexture = BGFX_INVALID_HANDLE;
static bool _ShroudTextureFailed = false;
static int _ShroudTexW = 0;
static int _ShroudTexH = 0;
static int _ShroudX = 0;
static int _ShroudY = 0;
static int _ShroudW = 0;
static int _ShroudH = 0;
static float _ShroudUV[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static unsigned int _ShroudHaze = 0xFFFFFFFF;
static float _ShroudParams[9 * 4] = {};				// fs_shroud.sc: u_shMask, u_shEdge, u_shBorder, u_shRamp, u_shApron, u_shInner, u_shOuter, u_shOpen, u_shHaze (Backend_Set_Shroud_Params).
// The line round selected units: its width and the dark edge outside it, screen pixels at 1080 lines.
static float const UNIT_LINE_PX = 1.5f;
static float const UNIT_LINE_EDGE_PX = 1.0f;
static float const UNIT_LINE_EDGE_ALPHA = 0.70f;
static bgfx::UniformHandle _UnitOutlineUniform = BGFX_INVALID_HANDLE;	// fs_unitoutline.sc: u_unitOutline.
static bgfx::UniformHandle _UiCoverSampler = BGFX_INVALID_HANDLE;		// fs_unitoutline.sc: s_uiCover.
static bgfx::UniformHandle _SharpUniform = BGFX_INVALID_HANDLE;	// fs_present_sharp.sc: u_sharp.
static bgfx::UniformHandle _SharpClampUniform = BGFX_INVALID_HANDLE;	// fs_present_sharp.sc: u_sharpClamp.
static bgfx::UniformHandle _ZoomHdUniform = BGFX_INVALID_HANDLE;	// fs_present_sharp.sc: u_zoomHd.
static bgfx::UniformHandle _ZoomHdScaleUniform = BGFX_INVALID_HANDLE;	// fs_present_sharp.sc: u_zoomHdScale.
static bgfx::UniformHandle _ZoomWorldHdSampler = BGFX_INVALID_HANDLE;	// fs_present_sharp.sc: s_zoomWorldHd (slot 1).
static bgfx::UniformHandle _ZoomWorld1xSampler = BGFX_INVALID_HANDLE;	// fs_present_sharp.sc: s_zoomWorld1x (slot 2).
static int const SHROUD_VEC4 = 9;
static bgfx::UniformHandle _ShroudUniforms[SHROUD_VEC4 + 1] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };	// Nine vec4 and the mask sampler (s_mask, stage 1).
static int _ShroudFreshPresents = 0;
static bool _ShroudHeld = false;
// The soft shroud's wide tail (Soft edge width past 1.2): RG8 coverage on the mask's texel grid, fs_shroud.sc s_wide, stage 2.
static bgfx::TextureHandle _ShroudWideTexture = BGFX_INVALID_HANDLE;
static int _ShroudWideW = 0;
static int _ShroudWideH = 0;
static bgfx::UniformHandle _ShroudWideSampler = BGFX_INVALID_HANDLE;

// GPU world view (Stage 5, first slice): where the world target goes in the frame.
static int _WorldX = 0;
static int _WorldY = 0;
static int _WorldW = 0;
static int _WorldH = 0;
static int _WorldShakeX = 0;
static int _WorldShakeY = 0;
static int _WorldFreshPresents = 0;
static bool _WorldHeld = false;

// GPU world view, slice 2: the CPU composite inside the world rectangle holds only the overlay
// set over this key (see Backend_Set_World_Overlay); it is drawn keyed over the world target.
static bool _WorldOverlayKeyed = false;
static unsigned int _WorldOverlayKey = 0;

// Interface protection on the normal display path (Backend_Set_Ui_Mask): an R8 mask of the
// frame's size, and the rectangles (frame pixels, half open) whose mask was uploaded last.
static bgfx::TextureHandle _UiMaskTexture = BGFX_INVALID_HANDLE;
static int _UiMaskW = 0;
static int _UiMaskH = 0;
static bool _UiMaskFailed = false;
static std::vector<GpuPostRect> _UiMaskRects;

// Frame texture uploads held back to the submit while the world view is active (see
// Backend_Set_Frame_Source), the pixels of the present being prepared, and the part of the frame
// texture (half open, frame pixels) left stale because the world target covered it.
struct PendingUpload
{
	int X;
	int Y;
	int W;
	int H;
	void const * Pixels;
	int Pitch;
};
static std::vector<PendingUpload> _PendingUploads;
static PendingUpload _FrameSource = { 0, 0, 0, 0, NULL, 0 };
static bool _WorldStale = false;
static int _WorldStaleRect[4] = { 0, 0, 0, 0 };

// Observer camera zoom (Backend_Set_Tactical_Zoom): source and destination in frame pixels, the
// target the magnified scene is drawn into, and the screen interface layer drawn over it at
// native size (Backend_Set_Screen_Ui; BGRA8, alpha 0 off the interface).
static bool _ZoomOn = false;
static float _ZoomSrc[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
static int _ZoomDst[4] = { 0, 0, 0, 0 };
static bgfx::FrameBufferHandle _ZoomTarget = BGFX_INVALID_HANDLE;
static int _ZoomTargetW = 0;
static int _ZoomTargetH = 0;
static bgfx::FrameBufferHandle _ZoomUiTarget = BGFX_INVALID_HANDLE;
static int _ZoomUiW = 0;
static int _ZoomUiH = 0;
static bgfx::FrameBufferHandle _ZoomBaseTarget = BGFX_INVALID_HANDLE;
static int _ZoomBaseW = 0;
static int _ZoomBaseH = 0;
static bool _ZoomBaseReady = false;
static int _ZoomWorldSs = 1;
static bool _HdZoomActive = false;
// [Video] SceneDensity=Full (sceneview.h): the zoomed battlefield's scene passes draw into this target, with the world
// target's pixels. Kept larger than the picture, so the end of a zoom glide does not make a new one.
static AA3D::SceneDensity _SceneDensity = AA3D::DEFAULT_SCENE_DENSITY;
static bgfx::FrameBufferHandle _DenseScene = BGFX_INVALID_HANDLE;
static int _DenseW = 0;
static int _DenseH = 0;
static int64_t _DenseRefused = 0;		// Pixels of the smallest one that could not be made, until the setting or the frame size changes; 0 for none.
static int64_t _DenseShort = 0;			// Pixels of the one there was no memory for last, for the log.
static int _DenseWait = 0;				// Presents until the memory is looked at again. The scene keeps one pixel per map pixel meanwhile.
static int _DenseIdle = 0;				// Presents since it was drawn last.
// Camera zoom under a pop-up (Backend_Set_Tactical_Zoom_Popup): the battlefield behind a dialog
// or shell screen is the last zoomed frame presented without one, kept in _ZoomTarget, and the
// pop-up present is drawn into its own target so that picture survives.
static bool _ZoomPopup = false;
static bool _ZoomPopupAllowEmpty = false;
static bool _ZoomHeldValid = false;		// _ZoomTarget holds a finished zoomed frame with no pop-up in it.
static bool _ZoomPopupLogged = false;
static bool _ZoomPopupFailed = false;
static bool _ZoomTargetHasDepth = false;
static bool _ZoomPopupTargetHasDepth = false;
static bgfx::FrameBufferHandle _ZoomPopupTarget = BGFX_INVALID_HANDLE;
// The world filter of the camera zoom (Backend_Set_World_Filter, Submit_World_Filter, worldfilter.h): the chosen
// experimental filter and sharpening, the shown part's origin in absolute map pixels (Pixel AA's still scroll),
// the debug paint ([Debug] WorldFilterDebug) and the shaders' uniforms: u_wsGeom0, u_wsGeom1, u_wsClamp, u_wsParam,
// u_wsSize, u_wsVeh, and the samplers s_geom (vehicles only) and s_lut (HQx).
static int _WfScaler = 0;
static int _WfSharpen = 0;
static bool _WfDebug = false;
static bool _WfGliding = false;
static double _WfOriginX = 0.0;
static double _WfOriginY = 0.0;
static bool _WfMarked = false;	// Submit_World_Interface marked the interface in the scene's alpha this present.
static bgfx::UniformHandle _WfUniform[8] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE,
	BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
static bool World_Filter_On(void);
static bool Zoom_Detail_On(void);
static bgfx::TextureHandle _ScreenUiTexture = BGFX_INVALID_HANDLE;
static int _ScreenUiW = 0;
static int _ScreenUiH = 0;
static bool _ScreenUiFailed = false;
static std::vector<GpuPostRect> _ScreenUiRects;
struct ScreenUiUpload
{
	int X;
	int Y;
	int W;
	int H;
	uint64_t Hash;
};
static std::vector<ScreenUiUpload> _ScreenUiSent;		// Joined updates of the last call; the texture still holds them.
static unsigned int _ScreenUiTiles = 0;
static unsigned int _ScreenUiUpdates = 0;
static unsigned int _ScreenUiSkipped = 0;
static unsigned int _ScreenUiCalls = 0;

// UI rectangles (frame pixels) cut out of the weather/shroud overlays, see Backend_Set_Overlay_Exclusions.
static int _ExclusionCount = 0;
static int _Exclusions[BACKEND_MAX_OVERLAY_EXCLUSIONS * 4];
static float _OverlayBrightness = 1.0f;

// One scissor rectangle (window pixels, half open) of an overlay region minus the exclusions.
struct OverlayPiece
{
	int X0;
	int Y0;
	int X1;
	int Y1;
};
static const int MAX_OVERLAY_PIECES = 64;
static constexpr size_t KEYED_MAX_DIRTY_RECTS = 64;
static std::vector<GpuPostRect> _KeyedPieces;
static bool _KeyedSparse = false;
static bool _KeyedFullScanNeeded = true;
static std::vector<GpuPostRect> _KeyedDirtyRects;
static std::vector<GpuPostRect> _PrevKeyedRects;
static PendingUpload _KeyedLastSource = { 0, 0, 0, 0, NULL, 0 };
static OverlayPiece _KeyedLastWorldPieces[MAX_OVERLAY_PIECES];
static int _KeyedLastWorldPieceCount = 0;

static void Reset_Keyed_Scan_Tracking(void)
{
	_KeyedFullScanNeeded = true;
	_KeyedDirtyRects.clear();
	_PrevKeyedRects.clear();
	_KeyedLastSource = { 0, 0, 0, 0, NULL, 0 };
	_KeyedLastWorldPieceCount = 0;
}

static void Record_Keyed_Dirty_Rect(int x, int y, int width, int height)
{
	if (_KeyedFullScanNeeded || width <= 0 || height <= 0) {
		return;
	}
	if (_FrameWidth > 0 && _FrameHeight > 0 && x <= 0 && y <= 0 && x + width >= _FrameWidth && y + height >= _FrameHeight) {
		_KeyedFullScanNeeded = true;
		_KeyedDirtyRects.clear();
		return;
	}
	if (_KeyedDirtyRects.size() >= KEYED_MAX_DIRTY_RECTS) {
		_KeyedFullScanNeeded = true;
		_KeyedDirtyRects.clear();
		return;
	}
	_KeyedDirtyRects.push_back({ x, y, x + width, y + height });
}

// The map clip in frame pixels (Backend_Set_Map_Clip): the line the soft edge's shroud is complete on. The light,
// glow and particle passes of the GPU world view are drawn inside it only.
static bool _MapClipOn = false;
static int _MapClip[4] = { 0, 0, 0, 0 };


void Backend_Set_Map_Clip(bool on, int x, int y, int width, int height)
{
	_MapClipOn = on;
	_MapClip[0] = x;
	_MapClip[1] = y;
	_MapClip[2] = x + std::max(width, 0);
	_MapClip[3] = y + std::max(height, 0);
}


// Cuts the pieces to the map clip in place and returns how many remain (0 when none is left).
template<class Piece>
static int Clip_Pieces_To_Map(Piece * pieces, int count)
{
	if (!_MapClipOn) {
		return(count);
	}
	int kept = 0;
	int const min_x = std::max(0, _MapClip[0]);
	int const min_y = std::max(0, _MapClip[1]);
	for (int i = 0; i < count; i++) {
		Piece p = pieces[i];
		p.X0 = std::max(p.X0, min_x);
		p.Y0 = std::max(p.Y0, min_y);
		p.X1 = std::min(p.X1, _MapClip[2]);
		p.Y1 = std::min(p.Y1, _MapClip[3]);
		if (p.X1 > p.X0 && p.Y1 > p.Y0) {
			pieces[kept++] = p;
		}
	}
	return(kept);
}


static bool Set_Scissor_Safe(int x0, int y0, int x1, int y1)
{
	int sx = 0, sy = 0, sw = 0, sh = 0;
	if (!Scene_Scissor(x0, y0, x1, y1, sx, sy, sw, sh)) {
		return(false);
	}
	bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
	return(true);
}


void Backend_Set_Overlay_Exclusions(int const * rects, int count)
{
	_ExclusionCount = 0;
	if (rects == NULL || count <= 0) {
		return;
	}
	count = std::min(count, BACKEND_MAX_OVERLAY_EXCLUSIONS);
	for (int i = 0; i < count * 4; i++) {
		_Exclusions[i] = rects[i];
	}
	_ExclusionCount = count;
}


void Backend_Set_Overlay_Brightness(float brightness)
{
	_OverlayBrightness = std::clamp(brightness, 0.0f, 1.0f);
	GpuPost_Set_Brightness(_OverlayBrightness);
}


/// <summary>
/// Splits the window region [x0,x1)x[y0,y1) into scissor pieces that avoid every exclusion
/// rectangle (mapped from frame pixels into the presented destination). If the pieces would
/// overflow, the extras are dropped: leaving the weather off a sliver beats tinting a menu.
/// </summary>
static int Overlay_Pieces(float x0, float y0, float x1, float y1, int destx, int desty, float sx, float sy, OverlayPiece * out)
{
	OverlayPiece whole;
	whole.X0 = std::max(0, (int)x0);
	whole.Y0 = std::max(0, (int)y0);
	whole.X1 = std::max(0, (int)std::ceil(x1));
	whole.Y1 = std::max(0, (int)std::ceil(y1));
	if (whole.X1 <= whole.X0 || whole.Y1 <= whole.Y0) {
		return(0);
	}
	int count = 0;
	out[count++] = whole;

	for (int e = 0; e < _ExclusionCount && count > 0; e++) {
		int const * r = &_Exclusions[e * 4];
		int const ex0 = (int)std::floor((float)destx + (float)r[0] * sx);
		int const ey0 = (int)std::floor((float)desty + (float)r[1] * sy);
		int const ex1 = (int)std::ceil((float)destx + (float)(r[0] + r[2]) * sx);
		int const ey1 = (int)std::ceil((float)desty + (float)(r[1] + r[3]) * sy);

		OverlayPiece next[MAX_OVERLAY_PIECES];
		int n = 0;
		auto add = [&](int a0, int b0, int a1, int b1) {
			if (a1 > a0 && b1 > b0 && n < MAX_OVERLAY_PIECES) {
				next[n++] = { a0, b0, a1, b1 };
			}
		};
		for (int i = 0; i < count; i++) {
			OverlayPiece const & p = out[i];
			if (ex1 <= p.X0 || ex0 >= p.X1 || ey1 <= p.Y0 || ey0 >= p.Y1) {
				add(p.X0, p.Y0, p.X1, p.Y1);
				continue;
			}
			int const my0 = std::max(p.Y0, ey0);
			int const my1 = std::min(p.Y1, ey1);
			add(p.X0, p.Y0, p.X1, my0);			// Above.
			add(p.X0, my1, p.X1, p.Y1);			// Below.
			add(p.X0, my0, std::max(p.X0, ex0), my1);	// Left.
			add(std::min(p.X1, ex1), my0, p.X1, my1);	// Right.
		}
		for (int i = 0; i < n; i++) {
			out[i] = next[i];
		}
		count = n;
	}
	return(count);
}


struct BackendVertex
{
	float X;
	float Y;
	float U;
	float V;
	unsigned int Color;
};


static PsoDiskCache _PsoCache;

// The pipelines made since the last present and the time they took, for the profiler. The render thread counts, the present takes.
static std::chrono::steady_clock::time_point _PsoBegan;
static bool _PsoIsNew = false;
static std::atomic<unsigned> _PsoMicros{0};
static std::atomic<unsigned> _PsosMade{0};
static std::atomic<unsigned> _PsosNew{0};

static void Init_Pso_Cache(void)
{
	std::string root = User_Directory_Name();
	if (!root.empty()) {
		root += "Cache\\pso";
	} else {
		char local_app_data[MAX_PATH] = {};
		DWORD const len = GetEnvironmentVariableA("LOCALAPPDATA", local_app_data, sizeof(local_app_data));
		if (len == 0 || len >= sizeof(local_app_data)) {
			return;
		}
		root = std::string(local_app_data) + "\\OpenTS\\Cache\\pso";
	}

	bgfx::RendererType::Enum const rtype = bgfx::getRendererType();
	if (rtype != bgfx::RendererType::Direct3D12 && rtype != bgfx::RendererType::Vulkan) {
		return;
	}
	bgfx::Caps const * caps = bgfx::getCaps();
	uint16_t const vendor_id = caps != nullptr ? caps->vendorId : 0;
	uint16_t const device_id = caps != nullptr ? caps->deviceId : 0;
	char const * renderer_name = bgfx::getRendererName(rtype);
	char const * arch_name = (sizeof(void *) == 8) ? "x64" : "x86";
#ifdef OPENTS_TREE_DIGEST
	char const * tree_digest = OPENTS_TREE_DIGEST;
#else
	char const * tree_digest = "00000000";
#endif
	char scope[192];
	std::snprintf(
		scope,
		sizeof(scope),
		"%s_%s_%04x_%04x_%s_%s_%s",
		renderer_name != nullptr ? renderer_name : "unknown",
		arch_name,
		static_cast<unsigned>(vendor_id),
		static_cast<unsigned>(device_id),
		OPENTS_VERSION,
		OPENTS_COMMIT,
		tree_digest);

	if (_PsoCache.Initialize(root, scope)) {
		DebugString("Renderer: PSO disk cache %s (%u cached)\n",
			_PsoCache.Cache_Directory().c_str(),
			_PsoCache.Entry_Count());
		if (rtype == bgfx::RendererType::Direct3D12) {
			PsoAhead::Start(_PsoCache, root);
		}
	}
}

static void Shutdown_Pso_Cache(void)
{
	if (_PsoCache.Is_Initialized()) {
		DebugString("Renderer: PSO cache stats (entries=%u, hits=%llu, misses=%llu, writes=%llu)\n",
			_PsoCache.Entry_Count(),
			static_cast<unsigned long long>(_PsoCache.Hit_Count()),
			static_cast<unsigned long long>(_PsoCache.Miss_Count()),
			static_cast<unsigned long long>(_PsoCache.Write_Count()));
	}
	_PsoCache.Shutdown();
}


// bgfx reports lost devices and shader failures through this rather than a return code,
// so the engine would otherwise present to a black window with no explanation.
class BackendCallback : public bgfx::CallbackI
{
	public:
		virtual ~BackendCallback(void) override {}

		virtual void fatal(const char * filepath, uint16_t line, bgfx::Fatal::Enum code, const char * str) override
		{
			// A debug check is the library's own assertion, not a renderer failure. The ones it
			// runs while shutting down compare reference counts on interfaces that an overlay
			// or the Direct3D debug layer is free to hold, so ending the process over one would
			// report somebody else's reference as a crash.
			BgfxFatalDisposition const disposition = Classify_Bgfx_Fatal(
				code == bgfx::Fatal::DebugCheck,
				code == bgfx::Fatal::DeviceLost);
			if (disposition == BgfxFatalDisposition::Ignore) {
				DebugString("Renderer check failed at %s(%u): %s\n",
							filepath != NULL ? filepath : "", (unsigned)line, str != NULL ? str : "");
				return;
			}

			if (disposition == BgfxFatalDisposition::RecordDeviceLost) {
				bool has_reason = false;
				uint32_t reason_hr = 0;
				if (bgfx::getRendererType() == bgfx::RendererType::Direct3D12) {
					bgfx::InternalData const * internal = bgfx::getInternalData();
					if (internal != nullptr && internal->context != nullptr) {
						ID3D12Device * device = static_cast<ID3D12Device *>(internal->context);
						reason_hr = static_cast<uint32_t>(device->GetDeviceRemovedReason());
						has_reason = true;
					}
				}
				std::string const diagnostic = Format_Bgfx_Device_Lost_Message(str, has_reason, reason_hr);
				DebugString("Renderer fatal %d at %s(%u): %s (render thread %d)\n", (int)code,
							filepath != NULL ? filepath : "", (unsigned)line, diagnostic.c_str(), RenderThread::On_Render_Thread() ? 1 : 0);
				{
					std::lock_guard<std::mutex> lock(_DeviceLostLock);
					_DeviceLostPending = true;
					_DeviceLostMessage = diagnostic;
				}
				// Returning lets bgfx::Context::flip() tear down the removed context and switch to Noop
				// so the game thread can attempt bounded recovery instead of dying on the render thread.
				return;
			}

			// Logged first: on the render thread the report names that thread's stack, not the game's.
			DebugString("Renderer fatal %d at %s(%u): %s (render thread %d)\n", (int)code,
						filepath != NULL ? filepath : "", (unsigned)line, str != NULL ? str : "", RenderThread::On_Render_Thread() ? 1 : 0);
			Fatal("Renderer error %d at %s(%u): %s", (int)code,
						filepath != NULL ? filepath : "", (unsigned)line, str != NULL ? str : "");
		}

		virtual void traceVargs(const char * filepath, uint16_t line, const char * format, va_list argList) override
		{
			char message[1024];
			vsnprintf(message, sizeof(message), format, argList);
			OutputDebugString(message);
		}

		virtual void profilerBegin(const char *, uint32_t, const char *, uint16_t) override {}
		virtual void profilerBeginLiteral(const char *, uint32_t, const char *, uint16_t) override {}
		virtual void profilerEnd(void) override {}
		// bgfx asks for the size before it makes a pipeline and offers the finished one for writing, so the two enclose its making.
		virtual uint32_t cacheReadSize(uint64_t id) override
		{
			_PsoBegan = std::chrono::steady_clock::now();
			uint32_t const size = _PsoCache.Read_Size(id);
			_PsoIsNew = size == 0;
			return(size);
		}
		virtual bool cacheRead(uint64_t id, void * data, uint32_t size) override { return(_PsoCache.Read(id, data, size)); }
		virtual void cacheWrite(uint64_t id, const void * data, uint32_t size) override
		{
			_PsoCache.Write(id, data, size);
			_PsoMicros += static_cast<unsigned>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - _PsoBegan).count());
			_PsosMade++;
			_PsosNew += _PsoIsNew ? 1u : 0u;
		}
		virtual void screenShot(const char * filepath, uint32_t width, uint32_t height, uint32_t pitch, bgfx::TextureFormat::Enum format, const void * data, uint32_t size, bool yflip) override;
		virtual void captureBegin(uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum, bool) override {}
		virtual void captureEnd(void) override {}
		virtual void captureFrame(const void *, uint32_t) override {}
};

static BackendCallback _Callback;


struct ScreenshotCropType
{
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
	int FrameWidth = 0;
	int FrameHeight = 0;
	bool ReportHud = false;
	bool CopyClipboard = false;
	bool TrimLetterbox = false;
	bool MapFromGameFrame = false;
	int GameX = 0;
	int GameY = 0;
	int GameW = 0;
	int GameH = 0;
	int GameFrameW = 0;
	int GameFrameH = 0;
	std::string DisplayName;
	std::string FullPath;
};

static void Refresh_Crop_For_Present(ScreenshotCropType & crop, int destx, int desty, int destwidth, int destheight, int draw_w, int draw_h)
{
	if (destwidth <= 0 || destheight <= 0 || draw_w <= 0 || draw_h <= 0) {
		return;
	}
	if (crop.TrimLetterbox) {
		crop.X = destx;
		crop.Y = desty;
		crop.Width = destwidth;
		crop.Height = destheight;
		crop.FrameWidth = draw_w;
		crop.FrameHeight = draw_h;
	} else if (crop.MapFromGameFrame) {
		ScreenCapLogic::CropRect const mapped = ScreenCapLogic::Map_Frame_Rect_To_Drawable(
			crop.GameX, crop.GameY, crop.GameW, crop.GameH,
			crop.GameFrameW, crop.GameFrameH,
			destx, desty, destwidth, destheight,
			draw_w, draw_h);
		if (mapped.Width > 0 && mapped.Height > 0) {
			crop.X = mapped.X;
			crop.Y = mapped.Y;
			crop.Width = mapped.Width;
			crop.Height = mapped.Height;
			crop.FrameWidth = draw_w;
			crop.FrameHeight = draw_h;
		}
	}
}

struct CompletedScreenshotResult
{
	bool Ok;
	std::string DisplayName;
};

// Requests wait here in order for the callback, which runs on the render thread when there is one.
static ScreenCapLogic::TicketQueue<ScreenshotCropType> _Screenshots;
static std::mutex _ScreenshotStatusLock;
static std::vector<std::string> _PendingScreenshotPaths;
static std::deque<CompletedScreenshotResult> _CompletedScreenshots;
// Guarded by _ScreenshotStatusLock: written on the API thread, read in BackendCallback::screenShot.
static bool _ShotFull = false;
// API-thread only: bgfx::requestScreenShot silently drops a second request on the same framebuffer
// within one submit frame, so extra same-frame requests wait here and submit on following presents.
static bool _ScreenshotQueuedInSubmit = false;
static std::deque<ScreenshotCropType> _DeferredSdrShots;
static std::deque<ScreenshotCropType> _DeferredHdrShots;
static std::deque<ScreenshotCropType> _DeferredCleanShots;
static bgfx::TextureHandle _CleanShotTexture = BGFX_INVALID_HANDLE;
static int _CleanShotW = 0;
static int _CleanShotH = 0;
static uint32_t _CleanShotReady = 0;
static bool _CleanShotYFlip = false;
static std::vector<uint8_t> _CleanShotPixels;
static bool _AreaOverlayActive = false;
static bool _AreaOverlayDragging = false;
static int _AreaOverlayX0 = 0;
static int _AreaOverlayY0 = 0;
static int _AreaOverlayX1 = 0;
static int _AreaOverlayY1 = 0;
static int _AreaOverlayFrameW = 0;
static int _AreaOverlayFrameH = 0;
// Video clip GPU NV12 downscale + 3-slot zero-stall async read-back ring.
static bool _ClipCaptureActive = false;
static int _ClipTargetW = 0;
static int _ClipTargetH = 0;
static int _ClipAllocW = 0;
static int _ClipAllocH = 0;
static bgfx::FrameBufferHandle _ClipNv12Target = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _ClipSlotTex[ClipPacing::READBACK_SLOT_COUNT] = {
	BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE
};
static std::vector<uint8_t> _ClipSlotBuf[ClipPacing::READBACK_SLOT_COUNT];
static bgfx::UniformHandle _ClipDstUniform = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _ClipFitUniform = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _ClipSrcUniform = BGFX_INVALID_HANDLE;
static ClipPacing::ReadbackSlotRing _ClipRing;
static std::atomic<bool> _ClipDiscardPending{false};
static bool _ClipBadgeActive = false;
static bool _ClipBadgePaused = false;
static int _ClipBadgeElapsedMs = 0;
static uint64_t _PresentSeq = 0;
static int _LastPresentDestX = 0;
static int _LastPresentDestY = 0;
static int _LastPresentDestW = 0;
static int _LastPresentDestH = 0;

void Backend_Set_Screenshot_Full(bool full)
{
	std::lock_guard<std::mutex> lock(_ScreenshotStatusLock);
	_ShotFull = full;
}

struct ScreenshotWriteJob
{
	ScreenshotCropType Crop;
	std::string FilePath;
	int Width = 0;
	int Height = 0;
	bool Bgra = true;
	bool Png = false;
	bool Jpeg = false;
	int Step = 1;
	HWND ClipboardOwner = nullptr;
	std::vector<uint8_t> Pixels;
};

static std::mutex _ScreenshotWriterLock;
static std::condition_variable _ScreenshotWriterCv;
static std::deque<ScreenshotWriteJob> _ScreenshotWriteQueue;
static bool _ScreenshotWriterRunning = false;
static bool _ScreenshotWriterStop = false;
static bool _ScreenshotWriterBusy = false;
static std::thread _ScreenshotWriterThread;

static void Report_Screenshot_Done(ScreenshotCropType const & crop, bool ok, bool report_completed)
{
	std::lock_guard<std::mutex> lock(_ScreenshotStatusLock);
	if (!crop.FullPath.empty()) {
		auto it = std::find(_PendingScreenshotPaths.begin(), _PendingScreenshotPaths.end(), crop.FullPath);
		if (it != _PendingScreenshotPaths.end()) {
			_PendingScreenshotPaths.erase(it);
		}
	}
	if (report_completed && crop.ReportHud) {
		_CompletedScreenshots.push_back({ok, crop.DisplayName});
	}
}

static void Complete_Screenshot_Status(ScreenshotCropType const & crop, bool ok)
{
	Report_Screenshot_Done(crop, ok, true);
	_Screenshots.Finish();
}

// Non-fatal, bounded clipboard copy executed on the writer thread after the PNG file is written.
static void Copy_Dib24_To_Clipboard(int width, int height, uint8_t const * top_down_bgr, int stride, HWND owner_hwnd)
{
	std::vector<uint8_t> dib;
	if (!Image_Build_Dib24(width, height, top_down_bgr, stride, dib) || dib.empty()) {
		return;
	}
	HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, dib.size());
	if (mem == nullptr) {
		return;
	}
	void * dst = GlobalLock(mem);
	if (dst == nullptr) {
		GlobalFree(mem);
		return;
	}
	std::memcpy(dst, dib.data(), dib.size());
	GlobalUnlock(mem);

	HWND const owner = (owner_hwnd != nullptr && IsWindow(owner_hwnd)) ? owner_hwnd : nullptr;
	bool opened = false;
	for (int attempt = 0; attempt < 3; ++attempt) {
		if (OpenClipboard(owner) != FALSE) {
			opened = true;
			break;
		}
		if (attempt + 1 < 3) {
			Sleep(5);
		}
	}
	if (!opened) {
		GlobalFree(mem);
		DebugString("Screenshot: clipboard busy or unavailable; file kept\n");
		return;
	}
	bool copied = false;
	if (EmptyClipboard() != FALSE && SetClipboardData(CF_DIB, mem) != nullptr) {
		copied = true;
		mem = nullptr;	// System owns mem after a successful SetClipboardData.
	}
	CloseClipboard();
	if (mem != nullptr) {
		GlobalFree(mem);
	}
	if (!copied) {
		DebugString("Screenshot: clipboard write failed; file kept\n");
	}
}

static bool Write_Screenshot_Job(ScreenshotWriteJob const & job)
{
	int const outwidth = job.Width / job.Step;
	int const outheight = job.Height / job.Step;
	if (outwidth <= 0 || outheight <= 0 || job.FilePath.empty() || job.Pixels.empty()) {
		return(false);
	}
	int const outpitch = (outwidth * 3 + 3) & ~3;

	// Rows are 24-bit BGR, top-down, with each row padded to four bytes.
	std::vector<uint8_t> image((size_t)outpitch * outheight, 0);

	if (job.Step == 1) {
		ScreenCapLogic::Convert_Rgba_To_Bgr24_Step1(job.Pixels.data(), outwidth, outheight, job.Bgra, image.data(), outpitch);
	} else {
		uint8_t const * pixels = job.Pixels.data();
		size_t const src_pitch = (size_t)job.Width * 4u;
		int const red = job.Bgra ? 2 : 0;
		int const blue = job.Bgra ? 0 : 2;
		int const area = job.Step * job.Step;

		for (int y = 0; y < outheight; y++) {
			uint8_t * row = image.data() + (size_t)y * outpitch;
			for (int x = 0; x < outwidth; x++) {
				int sum[3] = {0, 0, 0};
				for (int sy = 0; sy < job.Step; sy++) {
					uint8_t const * source = pixels + (size_t)(y * job.Step + sy) * src_pitch + (size_t)(x * job.Step) * 4u;
					for (int sx = 0; sx < job.Step; sx++) {
						sum[0] += source[sx * 4 + blue];
						sum[1] += source[sx * 4 + 1];
						sum[2] += source[sx * 4 + red];
					}
				}
				row[x * 3 + 0] = (uint8_t)(sum[0] / area);
				row[x * 3 + 1] = (uint8_t)(sum[1] / area);
				row[x * 3 + 2] = (uint8_t)(sum[2] / area);
			}
		}
	}

	bool ok = false;
	if (job.Png) {
		ok = Image_Write_Png(job.FilePath.c_str(), outwidth, outheight, image.data(), outpitch);
	} else if (job.Jpeg) {
		ok = Image_Write_Jpeg(job.FilePath.c_str(), outwidth, outheight, image.data(), outpitch, 88);
	} else if (FILE * file = fopen(job.FilePath.c_str(), "wb")) {
		// A 14-byte file header and a 40-byte BITMAPINFOHEADER, little-endian, top-down rows.
		uint8_t header[54] = {};
		auto put = [&header](int offset, uint32_t value, int bytes) {
			for (int index = 0; index < bytes; index++) {
				header[offset + index] = (uint8_t)(value >> (index * 8));
			}
		};
		put(0, 0x4D42, 2);
		put(2, 54 + outpitch * outheight, 4);
		put(10, 54, 4);
		put(14, 40, 4);
		put(18, (uint32_t)outwidth, 4);
		put(22, (uint32_t)-outheight, 4);
		put(26, 1, 2);
		put(28, 24, 2);
		bool wrote = fwrite(header, sizeof(header), 1, file) == 1 && fwrite(image.data(), image.size(), 1, file) == 1;
		if (fclose(file) != 0) {
			wrote = false;
		}
		if (!wrote) {
			DeleteFileA(job.FilePath.c_str());
		}
		ok = wrote;
	}
	if (ok && job.Crop.CopyClipboard) {
		Copy_Dib24_To_Clipboard(outwidth, outheight, image.data(), outpitch, job.ClipboardOwner);
	}
	return(ok);
}

static void Screenshot_Writer_Main(void)
{
	for (;;) {
		ScreenshotWriteJob job;
		{
			std::unique_lock<std::mutex> lock(_ScreenshotWriterLock);
			_ScreenshotWriterCv.wait(lock, [] {
				return(!_ScreenshotWriteQueue.empty() || _ScreenshotWriterStop);
			});
			if (_ScreenshotWriteQueue.empty() && _ScreenshotWriterStop) {
				break;
			}
			job = std::move(_ScreenshotWriteQueue.front());
			_ScreenshotWriteQueue.pop_front();
			_ScreenshotWriterBusy = true;
		}
		bool const write_ok = Write_Screenshot_Job(job);
		Complete_Screenshot_Status(job.Crop, write_ok);
		{
			std::lock_guard<std::mutex> lock(_ScreenshotWriterLock);
			_ScreenshotWriterBusy = false;
		}
		_ScreenshotWriterCv.notify_all();
	}
	Image_Shutdown_Thread();
}

static void Enqueue_Screenshot_Job(ScreenshotWriteJob && job)
{
	std::lock_guard<std::mutex> lock(_ScreenshotWriterLock);
	if (!_ScreenshotWriterRunning) {
		_ScreenshotWriterStop = false;
		_ScreenshotWriterThread = std::thread(Screenshot_Writer_Main);
		_ScreenshotWriterRunning = true;
	}
	_ScreenshotWriteQueue.push_back(std::move(job));
	_ScreenshotWriterCv.notify_one();
}

static void Drain_Screenshot_Writer(void)
{
	std::unique_lock<std::mutex> lock(_ScreenshotWriterLock);
	if (!_ScreenshotWriterRunning) {
		return;
	}
	_ScreenshotWriterCv.wait(lock, [] {
		return(_ScreenshotWriteQueue.empty() && !_ScreenshotWriterBusy);
	});
}

static void Stop_Screenshot_Writer(void)
{
	std::thread thread_to_join;
	{
		std::lock_guard<std::mutex> lock(_ScreenshotWriterLock);
		if (!_ScreenshotWriterRunning) {
			return;
		}
		_ScreenshotWriterStop = true;
		thread_to_join = std::move(_ScreenshotWriterThread);
		_ScreenshotWriterRunning = false;
	}
	_ScreenshotWriterCv.notify_all();
	if (thread_to_join.joinable()) {
		thread_to_join.join();
	}
	{
		std::lock_guard<std::mutex> lock(_ScreenshotWriterLock);
		_ScreenshotWriterStop = false;
		_ScreenshotWriterBusy = false;
	}
}


/// <summary>
/// HDR10 output, [Debug] HdrProbeDump=yes only (evidence tooling; a capture of the back buffer costs a GPU
/// sync): logs what the swap chain really holds, read back a while after a switch to HDR10: its format, the
/// PQ code of the centre pixel and the brightest pixel in nits. Every screenshot is also probed, in the frame
/// the screenshot is taken from, and the raw buffer is written to HDRPROBE_<n>.BIN in the user folder
/// (16-byte header: width, height, pitch, bgfx format).
/// </summary>
static void Hdr_Probe(uint32_t width, uint32_t height, uint32_t pitch, bgfx::TextureFormat::Enum format, void const * data)
{
	int const probe = ++_HdrProbeCount;
	if (format != bgfx::TextureFormat::RGB10A2 || data == NULL || width == 0 || height == 0 || pitch < width * 4) {
		DebugString("HDR: back-buffer probe read format %d (%s), not RGB10A2\n", (int)format,
			format == bgfx::TextureFormat::BGRA8 ? "BGRA8" : format == bgfx::TextureFormat::RGBA8 ? "RGBA8" : "other");
		return;
	}
	auto code = [](uint32_t texel, int shift) { return(float((texel >> shift) & 0x3FFu) / 1023.0f); };
	uint8_t const * bytes = static_cast<uint8_t const *>(data);
	uint32_t centre = 0;
	memcpy(&centre, bytes + (size_t)(height / 2) * pitch + (size_t)(width / 2) * 4u, 4);
	uint32_t brightest = 0;
	uint64_t above_paper = 0;
	float const paper = _HdrProbePaper;	// Set on the API thread before _HdrProbeQueued, which this thread read.
	uint32_t const paper_code = (uint32_t)std::lround(HdrEncode::Pq_Encode(paper) * 1023.0f);
	for (uint32_t y = 0; y < height; y++) {
		uint32_t const * row = reinterpret_cast<uint32_t const *>(bytes + (size_t)y * pitch);
		for (uint32_t x = 0; x < width; x++) {
			uint32_t const t = row[x];
			uint32_t const top = std::max(t & 0x3FFu, std::max((t >> 10) & 0x3FFu, (t >> 20) & 0x3FFu));
			brightest = std::max(brightest, top);
			above_paper += top > paper_code + 1 ? 1 : 0;
		}
	}
	DebugString("HDR: back-buffer probe %d: format RGB10A2 (DXGI R10G10B10A2_UNORM) %ux%u; centre pixel PQ %.3f %.3f %.3f = %.1f %.1f %.1f nits; brightest PQ %.3f = %.0f nits; %.2f%% of pixels above paper white (%.0f nits)\n",
		probe, width, height, code(centre, 0), code(centre, 10), code(centre, 20),
		HdrEncode::Pq_Decode(code(centre, 0)), HdrEncode::Pq_Decode(code(centre, 10)), HdrEncode::Pq_Decode(code(centre, 20)),
		brightest / 1023.0f, HdrEncode::Pq_Decode(brightest / 1023.0f), 100.0 * (double)above_paper / ((double)width * height), paper);
	if (_HdrProbeDump) {
		char name[32];
		snprintf(name, sizeof(name), "HDRPROBE_%d.BIN", probe);
		std::string const path = User_File_Write_Name(name);
		if (FILE * file = fopen(path.c_str(), "wb")) {
			uint32_t const header[4] = { width, height, pitch, (uint32_t)format };
			fwrite(header, sizeof(header), 1, file);
			fwrite(data, (size_t)pitch * height, 1, file);
			fclose(file);
			DebugString("HDR: back-buffer probe written to %s\n", path.c_str());
		}
	}
}


/// <summary>
/// Crops a captured frame and hands it to the writer thread. Answers the request whatever happens.
/// </summary>
static void Screenshot_From_Pixels(ScreenshotCropType && crop, const char * filepath, uint32_t width, uint32_t height, uint32_t pitch, bgfx::TextureFormat::Enum format, const void * data, bool yflip)
{
	if (filepath == NULL || filepath[0] == '\0' || data == NULL || width < 2 || height < 2 || pitch < width * 4) {
		Complete_Screenshot_Status(crop, false);
		return;
	}

	bool const bgra = (format == bgfx::TextureFormat::BGRA8);
	if (!bgra && format != bgfx::TextureFormat::RGBA8) {
		DebugString("Screenshot skipped: unsupported backbuffer format %d\n", (int)format);
		Complete_Screenshot_Status(crop, false);
		return;
	}

	ScreenCapLogic::CropRect const rect = ScreenCapLogic::Compute_Crop_Rect(
		crop.X, crop.Y, crop.Width, crop.Height, crop.FrameWidth, crop.FrameHeight, (int)width, (int)height);
	int const left = rect.X;
	int const top = rect.Y;
	int const cropwidth = rect.Width;
	int const cropheight = rect.Height;
	if (cropwidth <= 0 || cropheight <= 0) {
		Complete_Screenshot_Status(crop, false);
		return;
	}

	// .PNG requests always capture at full native backbuffer resolution; .JPG/.BMP follow _ShotFull.
	size_t const length = strlen(filepath);
	bool const png = length > 4 && _stricmp(filepath + length - 4, ".PNG") == 0;
	bool const jpeg = !png && length > 4 && _stricmp(filepath + length - 4, ".JPG") == 0;
	int step = 2;
	{
		std::lock_guard<std::mutex> lock(_ScreenshotStatusLock);
		step = (_ShotFull || png) ? 1 : 2;
	}
	if ((cropwidth / step) <= 0 || (cropheight / step) <= 0) {
		Complete_Screenshot_Status(crop, false);
		return;
	}

	// Copy only the raw cropped pixels off the mapped GPU readback buffer so the render thread
	// unmaps and returns from bgfx::frame() immediately while encoding/disk I/O run asynchronously.
	ScreenshotWriteJob job;
	job.Crop = std::move(crop);
	job.FilePath = filepath;
	job.Width = cropwidth;
	job.Height = cropheight;
	job.Bgra = bgra;
	job.Png = png;
	job.Jpeg = jpeg;
	job.Step = step;
	job.ClipboardOwner = static_cast<HWND>(_InitWindow.Handle);

	size_t const row_bytes = (size_t)cropwidth * 4u;
	job.Pixels.resize(row_bytes * (size_t)cropheight);
	uint8_t const * src_pixels = static_cast<uint8_t const *>(data);
	for (int y = 0; y < cropheight; ++y) {
		int sourcey = top + y;
		if (yflip) {
			sourcey = (int)height - 1 - sourcey;
		}
		std::memcpy(
			job.Pixels.data() + (size_t)y * row_bytes,
			src_pixels + (size_t)sourcey * pitch + (size_t)left * 4u,
			row_bytes);
	}

	Enqueue_Screenshot_Job(std::move(job));
}


void BackendCallback::screenShot(const char * filepath, uint32_t width, uint32_t height, uint32_t pitch, bgfx::TextureFormat::Enum format, const void * data, uint32_t, bool yflip)
{
	// While HDR10 is on, screenshots come from the SDR frame (Hdr_Take_Screenshot), so a bgfx capture is the probe.
	if (_HdrProbeQueued.exchange(false)) {
		Hdr_Probe(width, height, pitch, format, data);
		return;
	}

	// Every request is answered, however the callback ends, so Backend_Wait_Screenshots is released.
	ScreenshotCropType crop = {};
	if (filepath != NULL && strcmp(filepath, "hdr-fallback") == 0) {
		if (!_Screenshots.Take_Oldest_Hdr(crop)) {
			return;
		}
		// A request made in HDR10 and taken from the 8-bit back buffer after a fall-back: its own path.
		std::string const path = crop.FullPath;
		Screenshot_From_Pixels(std::move(crop), path.c_str(), width, height, pitch, format, data, yflip);
		return;
	}
	std::vector<ScreenshotCropType> dropped;
	if (!_Screenshots.Take_Matching_Sdr(filepath, crop, dropped)) {
		return;
	}
	for (ScreenshotCropType const & lost : dropped) {
		DebugString("Renderer: screenshot callback skipped by backend (%s)\n", lost.FullPath.c_str());
		Complete_Screenshot_Status(lost, false);
	}
	Screenshot_From_Pixels(std::move(crop), filepath, width, height, pitch, format, data, yflip);
}


static void Fail_Pending_Hdr_Screenshots(char const * reason)
{
	std::vector<ScreenshotCropType> armed_hdr;
	_Screenshots.Take_All_Hdr(armed_hdr);
	if (!armed_hdr.empty() || !_DeferredHdrShots.empty()) {
		DebugString("HDR: %s; failing %zu screenshot request(s)\n", reason != NULL ? reason : "read-back failed",
			armed_hdr.size() + _DeferredHdrShots.size());
	}
	for (ScreenshotCropType const & crop : armed_hdr) {
		Complete_Screenshot_Status(crop, false);
	}
	while (!_DeferredHdrShots.empty()) {
		ScreenshotCropType crop = std::move(_DeferredHdrShots.front());
		_DeferredHdrShots.pop_front();
		Report_Screenshot_Done(crop, false, true);
	}
	_HdrShotReady = 0;
}


static void Fail_Pending_Clean_Screenshots(char const * reason)
{
	std::vector<ScreenshotCropType> armed_clean;
	_Screenshots.Take_All_Clean(armed_clean);
	if (!armed_clean.empty() || !_DeferredCleanShots.empty()) {
		DebugString("Clean screenshot: %s; failing %zu screenshot request(s)\n", reason != NULL ? reason : "read-back failed",
			armed_clean.size() + _DeferredCleanShots.size());
	}
	for (ScreenshotCropType const & crop : armed_clean) {
		Complete_Screenshot_Status(crop, false);
	}
	while (!_DeferredCleanShots.empty()) {
		ScreenshotCropType crop = std::move(_DeferredCleanShots.front());
		_DeferredCleanShots.pop_front();
		Report_Screenshot_Done(crop, false, true);
	}
	_CleanShotReady = 0;
}


static void Destroy_Clean_Shot_Texture(void)
{
	if (bgfx::isValid(_CleanShotTexture)) {
		bgfx::destroy(_CleanShotTexture);
		_CleanShotTexture = BGFX_INVALID_HANDLE;
	}
	_CleanShotW = 0;
	_CleanShotH = 0;
	_CleanShotReady = 0;
	_CleanShotYFlip = false;
	_CleanShotPixels.clear();
}


static bool Submit_Clean_Readback(bgfx::ViewId view, bgfx::TextureHandle source_rt, bool zoomed)
{
	if (_DeferredCleanShots.empty() || _CleanShotReady != 0) {
		return(false);
	}
	if (!bgfx::isValid(source_rt) || _FrameWidth < 2 || _FrameHeight < 2) {
		Fail_Pending_Clean_Screenshots("scene render target unavailable");
		return(false);
	}
	if (!bgfx::isValid(_CleanShotTexture) || _CleanShotW != _FrameWidth || _CleanShotH != _FrameHeight) {
		if (bgfx::isValid(_CleanShotTexture)) {
			bgfx::destroy(_CleanShotTexture);
		}
		_CleanShotTexture = bgfx::createTexture2D((uint16_t)_FrameWidth, (uint16_t)_FrameHeight, false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_TEXTURE_READ_BACK | BGFX_TEXTURE_BLIT_DST);
		if (bgfx::isValid(_CleanShotTexture)) {
			_CleanShotW = _FrameWidth;
			_CleanShotH = _FrameHeight;
		} else {
			_CleanShotW = 0;
			_CleanShotH = 0;
		}
	}
	if (!bgfx::isValid(_CleanShotTexture)) {
		Fail_Pending_Clean_Screenshots("clean read-back texture allocation failed");
		return(false);
	}
	_CleanShotPixels.resize((size_t)_CleanShotW * (size_t)_CleanShotH * 4u);
	bgfx::blit(view, _CleanShotTexture, 0, 0, source_rt, 0, 0, (uint16_t)_CleanShotW, (uint16_t)_CleanShotH);
	uint32_t const ready = bgfx::readTexture(_CleanShotTexture, _CleanShotPixels.data());
	if (ready == 0) {
		Fail_Pending_Clean_Screenshots("clean readTexture returned 0");
		return(false);
	}
	ScreenshotCropType crop = std::move(_DeferredCleanShots.front());
	_DeferredCleanShots.pop_front();
	ScreenCapLogic::CropRect const clean_rect = ScreenCapLogic::Compute_Clean_Tactical_Crop(
		crop.X, crop.Y, crop.Width, crop.Height,
		_CleanShotW, _CleanShotH,
		zoomed, _ZoomDst[0], _ZoomDst[1], _ZoomDst[2], _ZoomDst[3]);
	if (clean_rect.Width > 0 && clean_rect.Height > 0) {
		crop.X = clean_rect.X;
		crop.Y = clean_rect.Y;
		crop.Width = clean_rect.Width;
		crop.Height = clean_rect.Height;
		crop.FrameWidth = _CleanShotW;
		crop.FrameHeight = _CleanShotH;
	} else {
		crop.X = 0;
		crop.Y = 0;
		crop.Width = _CleanShotW;
		crop.Height = _CleanShotH;
		crop.FrameWidth = _CleanShotW;
		crop.FrameHeight = _CleanShotH;
	}
	std::string const path = crop.FullPath;
	bool const is_player = crop.ReportHud;
	_CleanShotReady = ready;
	_CleanShotYFlip = bgfx::getCaps()->originBottomLeft;
	_Screenshots.Push({std::move(crop), _PresentSeq, false, is_player, path, true});
	return(true);
}


static void Clean_Take_Screenshot(uint32_t completed_frame)
{
	if (_CleanShotReady == 0 || !FrameTicket::Reached(completed_frame, _CleanShotReady)) {
		return;
	}
	_CleanShotReady = 0;
	ScreenshotCropType crop = {};
	if (!_Screenshots.Take_Oldest_Clean(crop)) {
		return;
	}
	std::string const path = crop.FullPath;
	Screenshot_From_Pixels(std::move(crop), path.c_str(), (uint32_t)_CleanShotW, (uint32_t)_CleanShotH, (uint32_t)_CleanShotW * 4u,
		bgfx::TextureFormat::BGRA8, _CleanShotPixels.data(), _CleanShotYFlip);
}


static void Check_Screenshot_Watchdog(void)
{
	std::vector<ScreenshotCropType> expired;
	int expired_hdr = 0;
	int expired_clean = 0;
	_Screenshots.Expire_Older_Than(_PresentSeq, ScreenCapLogic::WATCHDOG_FRAMES, expired, expired_hdr, expired_clean);
	if (expired_hdr > 0) {
		_HdrShotReady = 0;
	}
	if (expired_clean > 0) {
		_CleanShotReady = 0;
	}
	for (ScreenshotCropType const & crop : expired) {
		DebugString("Renderer: screenshot request timed out after %llu frame(s) (%s)\n",
			(unsigned long long)ScreenCapLogic::WATCHDOG_FRAMES, crop.FullPath.c_str());
		Complete_Screenshot_Status(crop, false);
	}
}


static void Abandon_Pending_Screenshots(bool report_completed, bool clear_completed)
{
	while (!_DeferredSdrShots.empty()) {
		ScreenshotCropType crop = std::move(_DeferredSdrShots.front());
		_DeferredSdrShots.pop_front();
		Report_Screenshot_Done(crop, false, report_completed);
	}
	while (!_DeferredHdrShots.empty()) {
		ScreenshotCropType crop = std::move(_DeferredHdrShots.front());
		_DeferredHdrShots.pop_front();
		Report_Screenshot_Done(crop, false, report_completed);
	}
	while (!_DeferredCleanShots.empty()) {
		ScreenshotCropType crop = std::move(_DeferredCleanShots.front());
		_DeferredCleanShots.pop_front();
		Report_Screenshot_Done(crop, false, report_completed);
	}
	ScreenshotCropType crop = {};
	while (_Screenshots.Take_Front(crop)) {
		Report_Screenshot_Done(crop, false, report_completed);
		_Screenshots.Finish();
	}
	if (_Screenshots.Pending() > 0) {
		DebugString("Renderer: %u screenshot request(s) never completed\n", _Screenshots.Pending());
	}
	_Screenshots.Clear();
	_HdrShotReady = 0;
	_CleanShotReady = 0;
	std::lock_guard<std::mutex> lock(_ScreenshotStatusLock);
	_PendingScreenshotPaths.clear();
	if (clear_completed) {
		_CompletedScreenshots.clear();
	}
}


static bool Queue_Screenshot_Request(ScreenshotCropType crop)
{
	if (crop.ReportHud) {
		std::lock_guard<std::mutex> lock(_ScreenshotStatusLock);
		_PendingScreenshotPaths.push_back(crop.FullPath);
	}
	if (_HdrActive || !_DeferredHdrShots.empty() || _HdrShotReady != 0) {
		if (_DeferredHdrShots.size() >= ScreenCapLogic::MAX_DEFERRED_SHOTS) {
			Report_Screenshot_Done(crop, false, false);
			return(false);
		}
		// HDR10: read back from the SDR frame, one per read-back cycle. After a fall-back to SDR,
		// Backend_Submit_Present hands remaining entries to bgfx in order.
		_DeferredHdrShots.push_back(std::move(crop));
		if (_HdrActive && _HdrProbeDump) {
			_HdrProbeCountdown = 0;	// Probe the back buffer of the frame the screenshot is read from.
		}
		return(true);
	}
	if (_ScreenshotQueuedInSubmit || !_DeferredSdrShots.empty()) {
		if (_DeferredSdrShots.size() >= ScreenCapLogic::MAX_DEFERRED_SHOTS) {
			Report_Screenshot_Done(crop, false, false);
			return(false);
		}
		_DeferredSdrShots.push_back(std::move(crop));
		return(true);
	}
	_ScreenshotQueuedInSubmit = true;
	std::string const path = crop.FullPath;
	bool const is_player = crop.ReportHud;
	_Screenshots.Push({std::move(crop), _PresentSeq, false, is_player, path});
	bgfx::requestScreenShot(BGFX_INVALID_HANDLE, path.c_str());
	return(true);
}


void Backend_Request_Screenshot(char const * path, int x, int y, int width, int height, int framewidth, int frameheight)
{
	if (!_Initialized || path == NULL || path[0] == '\0' || bgfx::getRendererType() == bgfx::RendererType::Noop) {
		return;
	}

	API_THREAD_ASSERT("Backend_Request_Screenshot");
	if (_DrawableWidth <= 0 || _DrawableHeight <= 0) {
		return;
	}
	ScreenshotCropType crop;
	crop.X = x;
	crop.Y = y;
	crop.Width = width;
	crop.Height = height;
	crop.FrameWidth = framewidth;
	crop.FrameHeight = frameheight;
	crop.FullPath = path;
	Queue_Screenshot_Request(std::move(crop));
}


bool Backend_Request_Screenshot_Report(char const * path, char const * display_name, int x, int y, int width, int height, int framewidth, int frameheight, bool copy_clipboard, bool trim_letterbox, bool map_from_game_frame)
{
	if (!_Initialized || path == NULL || path[0] == '\0' || bgfx::getRendererType() == bgfx::RendererType::Noop) {
		return(false);
	}

	API_THREAD_ASSERT("Backend_Request_Screenshot_Report");
	if (_DrawableWidth <= 0 || _DrawableHeight <= 0) {
		return(false);
	}
	ScreenshotCropType crop;
	crop.X = x;
	crop.Y = y;
	crop.Width = width;
	crop.Height = height;
	crop.FrameWidth = framewidth;
	crop.FrameHeight = frameheight;
	crop.ReportHud = true;
	crop.CopyClipboard = copy_clipboard;
	crop.TrimLetterbox = trim_letterbox;
	crop.MapFromGameFrame = map_from_game_frame;
	if (map_from_game_frame) {
		crop.GameX = x;
		crop.GameY = y;
		crop.GameW = width;
		crop.GameH = height;
		crop.GameFrameW = framewidth;
		crop.GameFrameH = frameheight;
		Refresh_Crop_For_Present(crop, _LastPresentDestX, _LastPresentDestY, _LastPresentDestW, _LastPresentDestH, _DrawableWidth, _DrawableHeight);
	}
	crop.DisplayName = display_name != NULL ? display_name : "";
	crop.FullPath = path;
	return(Queue_Screenshot_Request(std::move(crop)));
}


bool Backend_Request_Screenshot_Report(char const * path, char const * display_name)
{
	return(Backend_Request_Screenshot_Report(path, display_name, 0, 0, 0, 0, 0, 0, false, false, false));
}


bool Backend_Request_Clean_Screenshot_Report(char const * path, char const * display_name, int x, int y, int width, int height, int framewidth, int frameheight, bool copy_clipboard)
{
	if (!_Initialized || path == NULL || path[0] == '\0' || bgfx::getRendererType() == bgfx::RendererType::Noop) {
		return(false);
	}

	API_THREAD_ASSERT("Backend_Request_Clean_Screenshot_Report");
	if (_DrawableWidth <= 0 || _DrawableHeight <= 0 || _FrameWidth < 2 || _FrameHeight < 2) {
		return(false);
	}
	if (_DeferredCleanShots.size() >= ScreenCapLogic::MAX_DEFERRED_SHOTS) {
		return(false);
	}
	ScreenshotCropType crop;
	crop.X = x;
	crop.Y = y;
	crop.Width = width;
	crop.Height = height;
	crop.FrameWidth = framewidth > 0 ? framewidth : _FrameWidth;
	crop.FrameHeight = frameheight > 0 ? frameheight : _FrameHeight;
	crop.ReportHud = true;
	crop.CopyClipboard = copy_clipboard;
	crop.DisplayName = display_name != NULL ? display_name : "";
	crop.FullPath = path;
	{
		std::lock_guard<std::mutex> lock(_ScreenshotStatusLock);
		_PendingScreenshotPaths.push_back(crop.FullPath);
	}
	_DeferredCleanShots.push_back(std::move(crop));
	return(true);
}


void Backend_Set_Area_Select_Overlay(bool active, bool dragging, int x0, int y0, int x1, int y1, int framewidth, int frameheight)
{
	_AreaOverlayActive = active;
	_AreaOverlayDragging = active && dragging;
	_AreaOverlayX0 = x0;
	_AreaOverlayY0 = y0;
	_AreaOverlayX1 = x1;
	_AreaOverlayY1 = y1;
	_AreaOverlayFrameW = framewidth;
	_AreaOverlayFrameH = frameheight;
}


static void Destroy_Clip_Capture_Targets(void)
{
	if (bgfx::isValid(_ClipNv12Target)) {
		bgfx::destroy(_ClipNv12Target);
		_ClipNv12Target = BGFX_INVALID_HANDLE;
	}
	for (int i = 0; i < ClipPacing::READBACK_SLOT_COUNT; ++i) {
		if (bgfx::isValid(_ClipSlotTex[i])) {
			bgfx::destroy(_ClipSlotTex[i]);
			_ClipSlotTex[i] = BGFX_INVALID_HANDLE;
		}
		_ClipSlotBuf[i].clear();
		_ClipSlotBuf[i].shrink_to_fit();
	}
	_ClipAllocW = 0;
	_ClipAllocH = 0;
	_ClipRing.Reset();
}


static bool Ensure_Clip_Capture_Targets(int width, int height)
{
	if (width < 64 || height < 64 || (width & 3) != 0 || (height & 1) != 0) {
		return(false);
	}
	if (bgfx::isValid(_ClipNv12Target) && _ClipAllocW == width && _ClipAllocH == height) {
		return(true);
	}
	Destroy_Clip_Capture_Targets();

	int const rt_w = width / 4;
	int const rt_h = (height * 3) / 2;
	bgfx::Caps const * caps = bgfx::getCaps();
	if (rt_w <= 0 || rt_h <= 0 || rt_w > caps->limits.maxTextureSize || rt_h > caps->limits.maxTextureSize) {
		return(false);
	}
	_ClipNv12Target = bgfx::createFrameBuffer((uint16_t)rt_w, (uint16_t)rt_h, bgfx::TextureFormat::RGBA8,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
	if (!bgfx::isValid(_ClipNv12Target)) {
		return(false);
	}
	size_t const nv12_bytes = (size_t)width * (size_t)height * 3u / 2u;
	for (int i = 0; i < ClipPacing::READBACK_SLOT_COUNT; ++i) {
		_ClipSlotTex[i] = bgfx::createTexture2D((uint16_t)rt_w, (uint16_t)rt_h, false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_TEXTURE_READ_BACK | BGFX_TEXTURE_BLIT_DST);
		if (!bgfx::isValid(_ClipSlotTex[i])) {
			Destroy_Clip_Capture_Targets();
			return(false);
		}
		_ClipSlotBuf[i].resize(nv12_bytes);
	}
	_ClipAllocW = width;
	_ClipAllocH = height;
	return(true);
}


void Backend_Set_Clip_Capture(bool active, int width, int height, int)
{
	_ClipCaptureActive = active && width >= 64 && height >= 64;
	_ClipTargetW = _ClipCaptureActive ? width : 0;
	_ClipTargetH = _ClipCaptureActive ? height : 0;
	if (!_ClipCaptureActive) {
		_ClipDiscardPending.store(true, std::memory_order_release);
	}
}


void Backend_Set_Clip_Rec_Badge(bool active, bool paused, int elapsed_ms)
{
	_ClipBadgeActive = active;
	_ClipBadgePaused = active && paused;
	_ClipBadgeElapsedMs = active ? std::max(0, elapsed_ms) : 0;
}


void Backend_Clip_Discard_In_Flight(void)
{
	_ClipDiscardPending.store(true, std::memory_order_release);
}


bool Backend_Is_Screenshot_Path_Pending(char const * path)
{
	if (path == NULL || path[0] == '\0') {
		return(false);
	}
	std::lock_guard<std::mutex> lock(_ScreenshotStatusLock);
	for (std::string const & entry : _PendingScreenshotPaths) {
		if (_stricmp(entry.c_str(), path) == 0) {
			return(true);
		}
	}
	return(false);
}


bool Backend_Take_Screenshot_Status(bool & ok, std::string & display_name)
{
	std::lock_guard<std::mutex> lock(_ScreenshotStatusLock);
	if (_CompletedScreenshots.empty()) {
		return(false);
	}
	ok = _CompletedScreenshots.front().Ok;
	display_name = std::move(_CompletedScreenshots.front().DisplayName);
	_CompletedScreenshots.pop_front();
	return(true);
}


bool Backend_Wait_Screenshots(int timeout_ms)
{
	/*
	 * HDR10: a screenshot is read back from the SDR frame by the encode pass of a present and written once
	 * the read-back lands, a frame or two later; with the API thread waiting here no present comes. So the
	 * encode pass alone runs again over the frame already in _SdrTarget (the same picture is shown again)
	 * until every waiting request is answered (the end-of-skirmish still, lastgame.cpp).
	 */
	if (_Initialized && _HdrActive && bgfx::isValid(_SdrTarget) && bgfx::getRendererType() != bgfx::RendererType::Noop) {
		API_THREAD_ASSERT("Backend_Wait_Screenshots");
		int const max_frames = std::max(8, (int)(_DeferredHdrShots.size() + 1) * 8);
		int frames = 0;
		for (; frames < max_frames && (!_DeferredHdrShots.empty() || _HdrShotReady != 0); frames++) {
			Submit_Hdr10_Encode();
			uint32_t const completed = bgfx::frame();
			g_bgfxHooks.Submit_Frame_Num.store(completed + 1u, std::memory_order_release);
			_PresentSeq++;
			_ScreenshotQueuedInSubmit = false;
			Hdr_Take_Screenshot(completed);
			Check_Screenshot_Watchdog();
		}
		if (!_DeferredHdrShots.empty() || _HdrShotReady != 0) {
			DebugString("HDR: %zu screenshot(s) still waiting for the SDR read-back after %d encode-only frames\n", _DeferredHdrShots.size(), frames);
		} else if (frames > 0) {
			DebugString("HDR: waiting screenshots answered from the SDR frame after %d encode-only frame(s)\n", frames);
		}
	}
	if (_Initialized && _CleanShotReady != 0 && bgfx::getRendererType() != bgfx::RendererType::Noop) {
		API_THREAD_ASSERT("Backend_Wait_Screenshots");
		for (int frames = 0; frames < 12 && _CleanShotReady != 0; frames++) {
			uint32_t const completed = bgfx::frame();
			g_bgfxHooks.Submit_Frame_Num.store(completed + 1u, std::memory_order_release);
			_PresentSeq++;
			_ScreenshotQueuedInSubmit = false;
			Clean_Take_Screenshot(completed);
			Check_Screenshot_Watchdog();
		}
	}
	return(_Screenshots.Wait_Idle(std::chrono::milliseconds(timeout_ms)));
}


bool Backend_Has_Pending_Screenshots(void)
{
	return(_Screenshots.Pending() > 0 || !_DeferredSdrShots.empty() || !_DeferredHdrShots.empty() || !_DeferredCleanShots.empty() || _CleanShotReady != 0);
}


bool Backend_Has_Uncaptured_Player_Screenshot(void)
{
	if (_Screenshots.Uncaptured_Player_Count() > 0) {
		return(true);
	}
	for (ScreenshotCropType const & crop : _DeferredSdrShots) {
		if (crop.ReportHud) return(true);
	}
	for (ScreenshotCropType const & crop : _DeferredHdrShots) {
		if (crop.ReportHud) return(true);
	}
	for (ScreenshotCropType const & crop : _DeferredCleanShots) {
		if (crop.ReportHud) return(true);
	}
	return(false);
}


bool Backend_Take_Device_Recovered(void)
{
	bool const recovered = _DeviceRecovered;
	_DeviceRecovered = false;
	return(recovered);
}


// bgfx contains cache-line-aligned render records but requests their backing arrays with
// the allocator's default alignment. The Win32 CRT only guarantees eight-byte alignment,
// which is insufficient when clang-cl copies those records with aligned SSE instructions.
//
// Large blocks given back are kept for the next one of about their size: the pixels of every upload are a
// block of their own, up to a whole screen, and fresh memory costs several milliseconds of page faults there.
class BackendAllocator : public bx::AllocatorI
{
	public:
		virtual ~BackendAllocator(void) override {}

	private:
		static constexpr size_t LARGE = 64u << 10;
		static constexpr size_t KEEP_MOST = 80u << 20;

		struct Spare
		{
			void * Block;
			size_t Size;
		};
		std::mutex Lock;
		std::vector<Spare> Spares;		// The oldest first.
		size_t Held = 0;

		void * Take(size_t size)
		{
			std::lock_guard<std::mutex> const guard(Lock);
			size_t best = Spares.size();
			for (size_t i = 0; i < Spares.size(); i++) {
				if (Spares[i].Size >= size && Spares[i].Size / 2 <= size && (best == Spares.size() || Spares[i].Size < Spares[best].Size)) {
					best = i;
				}
			}
			if (best == Spares.size()) {
				return(NULL);
			}
			void * const block = Spares[best].Block;
			Held -= Spares[best].Size;
			Spares.erase(Spares.begin() + best);
			return(block);
		}

		void Keep(void * block, size_t size)
		{
			std::vector<void *> gone;
			{
				std::lock_guard<std::mutex> const guard(Lock);
				Spares.push_back({ block, size });
				Held += size;
				size_t count = 0;
				while (Held > KEEP_MOST) {
					Held -= Spares[count].Size;
					gone.push_back(Spares[count++].Block);
				}
				Spares.erase(Spares.begin(), Spares.begin() + count);
			}
			for (void * old : gone) {
				_aligned_free(old);
			}
		}

	public:

		virtual void * realloc(void * ptr, size_t size, size_t alignment, const char *, uint32_t) override
		{
			const size_t cachelinealignment = BX_CACHE_LINE_SIZE;
			alignment = std::max(alignment, cachelinealignment);
			bool const is_plain = alignment == cachelinealignment;
			if (size == 0) {
				size_t const held = (ptr != NULL && is_plain) ? _aligned_msize(ptr, alignment, 0) : 0;
				if (held >= LARGE && held <= KEEP_MOST) {
					Keep(ptr, held);
				} else {
					_aligned_free(ptr);
				}
				return(NULL);
			}
			if (ptr == NULL && is_plain && size >= LARGE) {
				if (void * const block = Take(size)) {
					return(block);
				}
			}
			return(_aligned_realloc(ptr, size, alignment));
		}
};

static BackendAllocator _Allocator;


/// <summary>
/// Builds the table that widens a 565 pixel to the 32 bit color the fallback path uploads.
/// </summary>
static void Build_Convert_Table(void)
{
	for (int pixel = 0; pixel < 65536; pixel++) {
		unsigned int red = (unsigned int)(((pixel >> 11) & 0x1F) * 255 / 31);
		unsigned int green = (unsigned int)(((pixel >> 5) & 0x3F) * 255 / 63);
		unsigned int blue = (unsigned int)((pixel & 0x1F) * 255 / 31);

		_ConvertTable[pixel] = 0xFF000000 | (red << 16) | (green << 8) | blue;
	}
}


/// <summary>
/// Submits the draw already set up through the sharp bilinear program (fs_present_sharp.sc).
/// clamp is the min and max texture coordinate the taps may reach, or null for the whole texture.
/// </summary>
/// <returns>False, with nothing submitted, when the program is not available.</returns>
static bool Submit_Sharp(bgfx::ViewId view, float const * sharpparams, float const * clamp,
	float const * zoomhd = nullptr, float const * zoomhd_scale = nullptr,
	bgfx::TextureHandle tex_hd = BGFX_INVALID_HANDLE, uint32_t flags_hd = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
	bgfx::TextureHandle tex_1x = BGFX_INVALID_HANDLE, uint32_t flags_1x = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP)
{
	uint16_t sharp_idx = bgfx::kInvalidHandle;
	if (!GpuPost_Get_Present_Sharp_Program(&sharp_idx)) {
		return(false);
	}
	if (!bgfx::isValid(_SharpUniform)) {
		_SharpUniform = bgfx::createUniform("u_sharp", bgfx::UniformType::Vec4);
	}
	if (!bgfx::isValid(_SharpClampUniform)) {
		_SharpClampUniform = bgfx::createUniform("u_sharpClamp", bgfx::UniformType::Vec4);
	}
	if (!bgfx::isValid(_ZoomHdUniform)) {
		_ZoomHdUniform = bgfx::createUniform("u_zoomHd", bgfx::UniformType::Vec4);
	}
	if (!bgfx::isValid(_ZoomHdScaleUniform)) {
		_ZoomHdScaleUniform = bgfx::createUniform("u_zoomHdScale", bgfx::UniformType::Vec4);
	}
	if (!bgfx::isValid(_ZoomWorldHdSampler)) {
		_ZoomWorldHdSampler = bgfx::createUniform("s_zoomWorldHd", bgfx::UniformType::Sampler);
	}
	if (!bgfx::isValid(_ZoomWorld1xSampler)) {
		_ZoomWorld1xSampler = bgfx::createUniform("s_zoomWorld1x", bgfx::UniformType::Sampler);
	}
	float const none[4] = { 0.0f, 0.0f, 0.0f, 0.0f };	// z <= x: no clamp; u_zoomHd.x == 0: normal sharp bilinear.
	bgfx::setUniform(_SharpUniform, sharpparams);
	bgfx::setUniform(_SharpClampUniform, clamp != nullptr ? clamp : none);
	bgfx::setUniform(_ZoomHdUniform, zoomhd != nullptr ? zoomhd : none);
	bgfx::setUniform(_ZoomHdScaleUniform, zoomhd_scale != nullptr ? zoomhd_scale : none);
	bgfx::TextureHandle const fallback = bgfx::isValid(_FrameTexture) ? _FrameTexture : tex_hd;
	bgfx::setTexture(1, _ZoomWorldHdSampler, bgfx::isValid(tex_hd) ? tex_hd : fallback, flags_hd);
	bgfx::setTexture(2, _ZoomWorld1xSampler, bgfx::isValid(tex_1x) ? tex_1x : fallback, flags_1x);
	bgfx::ProgramHandle const sharp_program = { sharp_idx };
	bgfx::submit(view, sharp_program);
	return(true);
}


/// <summary>
/// Submits one textured rectangle covering the given destination.
/// </summary>
static void Submit_Quad(bgfx::ViewId view, bgfx::TextureHandle texture, float x, float y, float width, float height, unsigned int samplerflags, bool flipv = false,
	uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A, uint32_t blendfactor = 0, float const * sharpparams = nullptr)
{
	bgfx::TransientVertexBuffer buffer;

	if (TransientBuf::Avail_Vertices(6, _VertexLayout) < 6) {
		return;
	}

	bgfx::allocTransientVertexBuffer(&buffer, 6, _VertexLayout);

	BackendVertex * vertex = (BackendVertex *)buffer.data;
	const unsigned int white = 0xFFFFFFFF;

	const float vtop = flipv ? 1.0f : 0.0f;
	const float vbottom = flipv ? 0.0f : 1.0f;

	vertex[0] = { x, y, 0.0f, vtop, white };
	vertex[1] = { x + width, y, 1.0f, vtop, white };
	vertex[2] = { x + width, y + height, 1.0f, vbottom, white };
	vertex[3] = { x, y, 0.0f, vtop, white };
	vertex[4] = { x + width, y + height, 1.0f, vbottom, white };
	vertex[5] = { x, y + height, 0.0f, vbottom, white };

	bgfx::setVertexBuffer(0, &buffer);
	bgfx::setTexture(0, _TextureSampler, texture, samplerflags);
	bgfx::setState(state, blendfactor);

	if (sharpparams != nullptr && Submit_Sharp(view, sharpparams, nullptr)) {
		return;
	}
	bgfx::submit(view, _Program);
}


/// <summary>
/// Builds a seamless multi-octave Gaussian-blurred cloud density field in [0, 1] across CLOUD_NOISE_SIZE.
/// </summary>
static void Build_Soft_Cloud_Field(std::vector<float> & out, int blur_passes = 2)
{
	int const size = CLOUD_NOISE_SIZE;
	int const mask = size - 1;
	int const total = size * size;
	std::vector<float> tmp((size_t)total);
	out.resize((size_t)total);

	for (int y = 0; y < size; y++) {
		for (int x = 0; x < size; x++) {
			float const n0 = (float)CloudNoise256[y * size + x] / 255.0f;
			int const x1 = (x * 2 + 73) & mask;
			int const y1 = (y * 2 + 137) & mask;
			float const n1 = (float)CloudNoise256[x1 * size + y1] / 255.0f;
			int const x2 = (x + 113) & mask;
			int const y2 = ((size - 1 - y) + 59) & mask;
			float const n2 = (float)CloudNoise256[y2 * size + x2] / 255.0f;
			out[(size_t)(y * size + x)] = 0.62f * n0 + 0.26f * n1 + 0.12f * n2;
		}
	}

	static float const kernel[9] = { 0.016f, 0.044f, 0.097f, 0.165f, 0.196f, 0.165f, 0.097f, 0.044f, 0.016f };
	int const passes = std::max(1, blur_passes);
	for (int pass = 0; pass < passes; pass++) {
		for (int y = 0; y < size; y++) {
			int const row = y * size;
			for (int x = 0; x < size; x++) {
				float sum = 0.0f;
				for (int k = -4; k <= 4; k++) {
					sum += out[(size_t)(row + ((x + k) & mask))] * kernel[k + 4];
				}
				tmp[(size_t)(row + x)] = sum;
			}
		}
		for (int y = 0; y < size; y++) {
			for (int x = 0; x < size; x++) {
				float sum = 0.0f;
				for (int k = -4; k <= 4; k++) {
					sum += tmp[(size_t)(((y + k) & mask) * size + x)] * kernel[k + 4];
				}
				out[(size_t)(y * size + x)] = sum;
			}
		}
	}
}


/// <summary>
/// Creates the tileable cloud texture on first use. The embedded noise is "white = cloud";
/// the texture stores light transmission (white = clear sky), shaped so that roughly half of
/// the map is under cloud with soft edges. Alpha is opaque: the shader multiplies it by the
/// vertex colour, whose alpha carries the overlay strength.
/// </summary>
static bool Ensure_Cloud_Texture(void)
{
	if (bgfx::isValid(_CloudTexture)) {
		return(true);
	}
	if (_CloudTextureFailed) {
		return(false);
	}

	std::vector<float> field;
	Build_Soft_Cloud_Field(field, 8);
	const bgfx::Memory * mem = bgfx::alloc(CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE * 4);
	for (int i = 0; i < CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE; i++) {
		float const u = std::clamp((field[(size_t)i] - 0.20f) / (0.92f - 0.20f), 0.0f, 1.0f);
		float const s = u * u * (3.0f - 2.0f * u);
		float const t = std::pow(s, 1.35f);
		unsigned int const v = (unsigned int)((1.0f - 0.72f * t) * 255.0f + 0.5f);
		mem->data[i * 4 + 0] = (uint8_t)v;
		mem->data[i * 4 + 1] = (uint8_t)v;
		mem->data[i * 4 + 2] = (uint8_t)v;
		mem->data[i * 4 + 3] = 255;
	}

	_CloudTexture = bgfx::createTexture2D(CLOUD_NOISE_SIZE, CLOUD_NOISE_SIZE, false, 1, bgfx::TextureFormat::BGRA8, BGFX_SAMPLER_NONE, mem);
	if (!bgfx::isValid(_CloudTexture)) {
		_CloudTextureFailed = true;
		DebugString("Cloud overlay: texture creation failed, cloud shadows disabled\n");
		return(false);
	}
	return(true);
}


/// <summary>
/// Creates the fair-weather cloud texture on first use (weather_audit.md section 11): light
/// transmission from the same soft multi-octave blurred field, cut at a coverage so most of the
/// ground is open and separate soft-edged patches remain.
/// </summary>
static bool Ensure_Fair_Cloud_Texture(void)
{
	if (bgfx::isValid(_CloudFairTexture)) {
		return(true);
	}
	if (_CloudFairTextureFailed) {
		return(false);
	}
	std::vector<float> field;
	Build_Soft_Cloud_Field(field, 6);
	int histogram[256] = {};
	int const total = CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE;
	for (int i = 0; i < total; i++) {
		int const bin = std::clamp((int)(field[(size_t)i] * 255.0f + 0.5f), 0, 255);
		histogram[bin]++;
	}
	// The noise value above which the given share of texels lies.
	auto above_share = [&](float share) -> float {
		int const want = (int)(share * (float)total);
		int count = 0;
		for (int v = 255; v >= 0; v--) {
			count += histogram[v];
			if (count >= want) {
				return (float)v / 255.0f;
			}
		}
		return 0.0f;
	};
	float const lo = above_share(_CloudFairEdge);
	float hi = above_share(_CloudFairCore);
	if (hi <= lo) {
		hi = lo + 1.0f / 255.0f;
	}
	const bgfx::Memory * mem = bgfx::alloc(CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE * 4);
	for (int i = 0; i < total; i++) {
		// Soft cubic-tail feathering across all environments so cloud shadow rims melt out gradually.
		float const u = std::clamp((field[(size_t)i] - lo) / (hi - lo), 0.0f, 1.0f);
		float const s = u * u * (3.0f - 2.0f * u);
		float const t = std::pow(s, 1.45f);
		unsigned int const v = (unsigned int)((1.0f - t) * 255.0f + 0.5f);
		mem->data[i * 4 + 0] = (uint8_t)v;
		mem->data[i * 4 + 1] = (uint8_t)v;
		mem->data[i * 4 + 2] = (uint8_t)v;
		mem->data[i * 4 + 3] = 255;
	}
	_CloudFairTexture = bgfx::createTexture2D(CLOUD_NOISE_SIZE, CLOUD_NOISE_SIZE, false, 1, bgfx::TextureFormat::BGRA8, BGFX_SAMPLER_NONE, mem);
	if (!bgfx::isValid(_CloudFairTexture)) {
		_CloudFairTextureFailed = true;
		DebugString("Cloud overlay: fair-weather texture creation failed, fair-weather clouds disabled\n");
		return(false);
	}
	return(true);
}


/// <summary>
/// Creates the dust storm texture on first use: white, with the alpha carrying the dust density
/// (a thin base veil everywhere plus denser drifting banks), from the same tileable noise.
/// </summary>
static bool Ensure_Dust_Texture(void)
{
	if (bgfx::isValid(_DustTexture)) {
		return(true);
	}
	if (_DustTextureFailed) {
		return(false);
	}

	const bgfx::Memory * mem = bgfx::alloc(CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE * 4);
	for (int i = 0; i < CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE; i++) {
		// Blend two transposed/shifted octaves of the tileable noise so individual blobs don't repeat cleanly.
		int const tx = i % CLOUD_NOISE_SIZE;
		int const ty = i / CLOUD_NOISE_SIZE;
		int const sx2 = (tx * 2 + 97) & (CLOUD_NOISE_SIZE - 1);
		int const sy2 = (ty * 2 + 151) & (CLOUD_NOISE_SIZE - 1);
		float n1 = (float)CloudNoise256[tx * CLOUD_NOISE_SIZE + ty] / 255.0f;
		float n2 = (float)CloudNoise256[sy2 * CLOUD_NOISE_SIZE + sx2] / 255.0f;
		float n = n1 * 0.65f + n2 * 0.35f;
		float t = (n - 0.22f) / (0.86f - 0.22f);
		t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
		t = t * t * (3.0f - 2.0f * t);
		float a = 0.18f + 0.82f * t;
		mem->data[i * 4 + 0] = 255;
		mem->data[i * 4 + 1] = 255;
		mem->data[i * 4 + 2] = 255;
		mem->data[i * 4 + 3] = (uint8_t)(a * 255.0f + 0.5f);
	}

	_DustTexture = bgfx::createTexture2D(CLOUD_NOISE_SIZE, CLOUD_NOISE_SIZE, false, 1, bgfx::TextureFormat::BGRA8, BGFX_SAMPLER_NONE, mem);
	if (!bgfx::isValid(_DustTexture)) {
		_DustTextureFailed = true;
		DebugString("Cloud overlay: dust texture creation failed, dust haze disabled\n");
		return(false);
	}
	return(true);
}


/// <summary>
/// Submits one overlay quad over the region [x0,x1]x[y0,y1] of the window, whose texture
/// coordinates follow the affine map uv (per frame pixel of the region, see bgfxbackend.h).
/// </summary>
static void Submit_Overlay_Quad(bgfx::ViewId view, bgfx::TextureHandle texture, float const * uv, unsigned int colour, uint64_t state,
	float x0, float y0, float x1, float y1, OverlayPiece const & piece)
{
	if (TransientBuf::Avail_Vertices(6, _VertexLayout) < 6) {
		return;
	}

	const float w = (float)_CloudW;
	const float h = (float)_CloudH;
	const float u00 = uv[0];
	const float v00 = uv[3];
	const float u10 = uv[0] + uv[1] * w;
	const float v10 = uv[3] + uv[4] * w;
	const float u11 = uv[0] + uv[1] * w + uv[2] * h;
	const float v11 = uv[3] + uv[4] * w + uv[5] * h;
	const float u01 = uv[0] + uv[2] * h;
	const float v01 = uv[3] + uv[5] * h;

	bgfx::TransientVertexBuffer buffer;
	bgfx::allocTransientVertexBuffer(&buffer, 6, _VertexLayout);
	BackendVertex * vertex = (BackendVertex *)buffer.data;
	vertex[0] = { x0, y0, u00, v00, colour };
	vertex[1] = { x1, y0, u10, v10, colour };
	vertex[2] = { x1, y1, u11, v11, colour };
	vertex[3] = { x0, y0, u00, v00, colour };
	vertex[4] = { x1, y1, u11, v11, colour };
	vertex[5] = { x0, y1, u01, v01, colour };

	if (!Set_Scissor_Safe(piece.X0, piece.Y0, piece.X1, piece.Y1)) {
		return;
	}
	bgfx::setVertexBuffer(0, &buffer);
	bgfx::setTexture(0, _TextureSampler, texture, BGFX_SAMPLER_NONE);	// Wrap + bilinear.
	bgfx::setState(state);
	bgfx::submit(view, _Program);
}


static unsigned int Pack_Colour(float r, float g, float b, float a)
{
	auto c = [](float v) -> unsigned int {
		v = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
		return (unsigned int)(v * 255.0f + 0.5f);
	};
	// Vertex colour is RGBA8 normalised, read as bytes R, G, B, A in memory order.
	return (c(a) << 24) | (c(b) << 16) | (c(g) << 8) | c(r);
}


/// <summary>
/// Draws the cloud shadow quad (and the dust storm haze) over its frame region, mapped into the
/// presented destination.
/// Clouds blend: dst * (tex * k) + dst * (1 - k) = dst * (1 - k * (1 - tex)), i.e. a multiply that
/// fades to no effect as the strength k goes to zero. Black stays black (shroud, margins).
/// Dust: a uniform warm multiply, then a sandy veil alpha-blended by the drifting density.
/// </summary>
static void Submit_Cloud_Overlay(bgfx::ViewId view, int destx, int desty, int destwidth, int destheight)
{
	if (!_CloudHeld) {
		if (_CloudFreshPresents <= 0) {
			return;
		}
		_CloudFreshPresents--;
	}
	if (_OverlayBrightness <= 0.001f) {
		return;
	}

	if (_CloudW <= 0 || _CloudH <= 0 || _FrameWidth <= 0 || _FrameHeight <= 0) {
		return;
	}

	const float sx = (float)destwidth / (float)_FrameWidth;
	const float sy = (float)destheight / (float)_FrameHeight;
	const float x0 = (float)destx + (float)_CloudX * sx;
	const float y0 = (float)desty + (float)_CloudY * sy;
	const float x1 = (float)destx + (float)(_CloudX + _CloudW) * sx;
	const float y1 = (float)desty + (float)(_CloudY + _CloudH) * sy;

	// Dialogs and menus over the battlefield are cut out: the UI always sits above the weather.
	OverlayPiece pieces[MAX_OVERLAY_PIECES];
	const int piece_count = Overlay_Pieces(x0, y0, x1, y1, destx, desty, sx, sy, pieces);
	// The map clip is in frame pixels: it applies on the scene target, not on a scaled present.
	bool const frame_space = destx == 0 && desty == 0 && destwidth == _FrameWidth && destheight == _FrameHeight;

	for (int pi = 0; pi < piece_count; pi++) {
		OverlayPiece const & piece = pieces[pi];

		// Fair-weather patches (same multiply as the overcast layer; they give way as it comes in).
		if (_CloudFairStrength > 0.004f && Ensure_Fair_Cloud_Texture()) {
			float k = _CloudFairStrength > 1.0f ? 1.0f : _CloudFairStrength;
			const uint64_t state = BGFX_STATE_WRITE_RGB
				| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_INV_SRC_ALPHA);
			Submit_Overlay_Quad(view, _CloudFairTexture, _CloudFairUV, Pack_Colour(k, k, k, k), state, x0, y0, x1, y1, piece);
		}

		if (_CloudStrength > 0.004f && Ensure_Cloud_Texture()) {
			float k = _CloudStrength > 1.0f ? 1.0f : _CloudStrength;
			const uint64_t state = BGFX_STATE_WRITE_RGB
				| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_INV_SRC_ALPHA);
			Submit_Overlay_Quad(view, _CloudTexture, _CloudUV, Pack_Colour(k, k, k, k), state, x0, y0, x1, y1, piece);
		}

		if (_DustStrength > 0.004f && Ensure_Dust_Texture()) {
			float d = _DustStrength > 1.0f ? 1.0f : _DustStrength;
			// The veils paint colour, so they stop at the playable edge; the cast below only multiplies.
			OverlayPiece veil_piece = piece;
			bool const veil_shown = !frame_space || Clip_Pieces_To_Map(&veil_piece, 1) > 0;

			// Cast over everything (black stays black): dst * colour. Warm for dust; for a blizzard a
			// cold, desaturating one (red and green pulled toward blue).
			const float m = 0.75f * d;
			const uint64_t tint = BGFX_STATE_WRITE_RGB
				| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_DST_COLOR, BGFX_STATE_BLEND_ZERO);
			Submit_Overlay_Quad(view, _DustTexture, _DustUV,
				_DustBlizzard
					? Pack_Colour(1.0f - m * 0.14f, 1.0f - m * 0.08f, 1.0f, 1.0f)
					: Pack_Colour(1.0f - m * 0.02f, 1.0f - m * 0.16f, 1.0f - m * 0.40f, 1.0f), tint, x0, y0, x1, y1, piece);

			if (!veil_shown) {
				continue;
			}
			float const veil_day = std::clamp(0.18f + 0.82f * _DustDaylight, 0.18f, 1.0f);
			float const vb = _OverlayBrightness * veil_day;
			if (_DustBlizzard) {
				// White-out: two incommensurate drifting banks of blown snow to avoid visible tiling.
				const uint64_t whiteout = BGFX_STATE_WRITE_RGB
					| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);
				Submit_Overlay_Quad(view, _DustTexture, _DustUV,
					Pack_Colour(0.76f * vb, 0.80f * vb, 0.86f * vb, (_DustLayer2Valid ? 0.20f : 0.34f) * d), whiteout, x0, y0, x1, y1, veil_piece);
				if (_DustLayer2Valid) {
					Submit_Overlay_Quad(view, _DustTexture, _DustUV2,
						Pack_Colour(0.76f * vb, 0.80f * vb, 0.86f * vb, 0.17f * d), whiteout, x0, y0, x1, y1, veil_piece);
				}
				continue;
			}

			// Drifting sandy banks: two incommensurate layers lerp toward a dusty ochre without
			// repeating patterns, keeping total veil opacity capped so units stay readable.
			const uint64_t veil = BGFX_STATE_WRITE_RGB
				| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);
			Submit_Overlay_Quad(view, _DustTexture, _DustUV,
				Pack_Colour(0.80f * vb, 0.66f * vb, 0.46f * vb, (_DustLayer2Valid ? 0.16f : 0.28f) * d), veil, x0, y0, x1, y1, veil_piece);
			if (_DustLayer2Valid) {
				Submit_Overlay_Quad(view, _DustTexture, _DustUV2,
					Pack_Colour(0.83f * vb, 0.69f * vb, 0.49f * vb, 0.14f * d), veil, x0, y0, x1, y1, veil_piece);
			}
		}
	}
}


void Backend_Set_Cloud_Overlay(int x, int y, int width, int height, float const * cloud_uv, float cloud_strength, float const * dust_uv, float dust_strength)
{
	_CloudX = x;
	_CloudY = y;
	_CloudW = width;
	_CloudH = height;
	for (int i = 0; i < 6; i++) {
		_CloudUV[i] = cloud_uv != NULL ? cloud_uv[i] : 0.0f;
		_DustUV[i] = dust_uv != NULL ? dust_uv[i] : 0.0f;
	}
	_CloudStrength = cloud_strength;
	_DustStrength = dust_uv != NULL ? dust_strength : 0.0f;
	_CloudFreshPresents = 3;
}


void Backend_Set_Fair_Clouds(float const * uv, float strength, float core, float edge)
{
	for (int i = 0; i < 6; i++) {
		_CloudFairUV[i] = uv != NULL ? uv[i] : 0.0f;
	}
	_CloudFairStrength = uv != NULL ? strength : 0.0f;
	if ((core != _CloudFairCore || edge != _CloudFairEdge) && core > 0.0f && edge > core && edge < 1.0f) {
		_CloudFairCore = core;
		_CloudFairEdge = edge;
		if (bgfx::isValid(_CloudFairTexture)) {
			bgfx::destroy(_CloudFairTexture);
			_CloudFairTexture = BGFX_INVALID_HANDLE;
		}
		_CloudFairTextureFailed = false;
	}
}


void Backend_Set_Storm_Blizzard(bool blizzard)
{
	_DustBlizzard = blizzard;
}


void Backend_Set_Storm_Daylight(float scale)
{
	_DustDaylight = std::clamp(scale, 0.0f, 1.0f);
}


void Backend_Set_Hdr_Snow(bool snow)
{
	_HdrSnow = snow;
}


void Backend_Set_Sky_Clouds(int x, int y, int width, int height, float const * uv, float alpha, float const * rgb)
{
	_SkyX = x;
	_SkyY = y;
	_SkyW = width;
	_SkyH = height;
	for (int i = 0; i < 6; i++) {
		_SkyUV[i] = uv != NULL ? uv[i] : 0.0f;
	}
	for (int i = 0; i < 3; i++) {
		_SkyRgb[i] = rgb != NULL ? rgb[i] : 1.0f;
	}
	_SkyAlpha = uv != NULL ? alpha : 0.0f;
	_SkyFreshPresents = 3;
}


void Backend_Set_Dust_Layer2(float const * dust_uv2)
{
	if (dust_uv2 != NULL) {
		for (int i = 0; i < 6; i++) {
			_DustUV2[i] = dust_uv2[i];
		}
		_DustLayer2Valid = true;
	} else {
		_DustLayer2Valid = false;
	}
}


/// <summary>
/// Creates the radial glow texture on first use. It spans -1..1 in both axes with the light at
/// the centre; the value is the same windowed inverse-square curve the cell lighting uses, so a
/// glow matches the light it stands for, and it reaches exactly zero at the edge of the quad.
/// The colour channels carry the falloff and alpha is opaque; the vertex colour sets the tint.
/// </summary>
static bool Ensure_Light_Texture(void)
{
	if (bgfx::isValid(_LightTexture)) {
		return(true);
	}
	if (_LightTextureFailed) {
		return(false);
	}

	const int size = 128;
	const bgfx::Memory * mem = bgfx::alloc(size * size * 4);
	for (int y = 0; y < size; y++) {
		for (int x = 0; x < size; x++) {
			float const dx = ((float)x + 0.5f) / (float)size * 2.0f - 1.0f;
			float const dy = ((float)y + 0.5f) / (float)size * 2.0f - 1.0f;
			float const d2 = dx * dx + dy * dy;
			float v = 0.0f;
			if (d2 < 1.0f) {
				float const window = 1.0f - d2 * d2;
				v = (window * window) / (1.0f + 2.0f * d2);
			}
			unsigned int const b = (unsigned int)(v * 255.0f + 0.5f);
			uint8_t * texel = mem->data + (y * size + x) * 4;
			texel[0] = (uint8_t)b;
			texel[1] = (uint8_t)b;
			texel[2] = (uint8_t)b;
			texel[3] = 255;
		}
	}

	_LightTexture = bgfx::createTexture2D(size, size, false, 1, bgfx::TextureFormat::BGRA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, mem);
	if (!bgfx::isValid(_LightTexture)) {
		_LightTextureFailed = true;
		DebugString("Light overlay: texture creation failed, light glows disabled\n");
		return(false);
	}
	return(true);
}


/// <summary>
/// Draws every light as one additive quad (dst + glow), in a single draw per scissor piece. The
/// lights are in frame pixels and are mapped into the presented destination like the overlays.
/// </summary>
static void Submit_Light_Overlay(bgfx::ViewId view, int destx, int desty, int destwidth, int destheight)
{
	if (!_LightHeld) {
		if (_LightFreshPresents <= 0) {
			return;
		}
		_LightFreshPresents--;
	}
	if (_OverlayBrightness <= 0.001f) {
		return;
	}

	if (_LightCount <= 0 || _CloudW <= 0 || _CloudH <= 0 || _FrameWidth <= 0 || _FrameHeight <= 0) {
		return;
	}
	if (!Ensure_Light_Texture()) {
		return;
	}

	const uint32_t vertex_count = (uint32_t)_LightCount * 6;
	if (TransientBuf::Avail_Vertices(vertex_count, _VertexLayout) < vertex_count) {
		return;
	}

	const float sx = (float)destwidth / (float)_FrameWidth;
	const float sy = (float)destheight / (float)_FrameHeight;

	bgfx::TransientVertexBuffer buffer;
	bgfx::allocTransientVertexBuffer(&buffer, vertex_count, _VertexLayout);
	BackendVertex * vertex = (BackendVertex *)buffer.data;
	for (int i = 0; i < _LightCount; i++) {
		BackendLight const & light = _Lights[i];
		const float x0 = (float)destx + (light.X - light.RadiusX) * sx;
		const float x1 = (float)destx + (light.X + light.RadiusX) * sx;
		const float y0 = (float)desty + (light.Y - light.RadiusY) * sy;
		const float y1 = (float)desty + (light.Y + light.RadiusY) * sy;
		const unsigned int colour = Pack_Colour(
			light.Red * _OverlayBrightness,
			light.Green * _OverlayBrightness,
			light.Blue * _OverlayBrightness,
			1.0f);
		BackendVertex * v = vertex + i * 6;
		v[0] = { x0, y0, 0.0f, 0.0f, colour };
		v[1] = { x1, y0, 1.0f, 0.0f, colour };
		v[2] = { x1, y1, 1.0f, 1.0f, colour };
		v[3] = { x0, y0, 0.0f, 0.0f, colour };
		v[4] = { x1, y1, 1.0f, 1.0f, colour };
		v[5] = { x0, y1, 0.0f, 1.0f, colour };
	}

	// The playfield region (the same one the clouds cover), minus any dialogs painted over it.
	const float rx0 = (float)destx + (float)_CloudX * sx;
	const float ry0 = (float)desty + (float)_CloudY * sy;
	const float rx1 = (float)destx + (float)(_CloudX + _CloudW) * sx;
	const float ry1 = (float)desty + (float)(_CloudY + _CloudH) * sy;
	OverlayPiece pieces[MAX_OVERLAY_PIECES];
	int piece_count = Overlay_Pieces(rx0, ry0, rx1, ry1, destx, desty, sx, sy, pieces);
	// The map clip is in frame pixels: it applies on the scene target, not on a scaled present.
	if (destx == 0 && desty == 0 && destwidth == _FrameWidth && destheight == _FrameHeight) {
		piece_count = Clip_Pieces_To_Map(pieces, piece_count);
	}

	// Source * 1 + dest * 1: the glow adds light, it never darkens, and black stays lit only by the glow.
	const uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE);
	for (int pi = 0; pi < piece_count; pi++) {
		OverlayPiece const & piece = pieces[pi];
		if (!Set_Scissor_Safe(piece.X0, piece.Y0, piece.X1, piece.Y1)) {
			continue;
		}
		bgfx::setVertexBuffer(0, &buffer, 0, vertex_count);
		bgfx::setTexture(0, _TextureSampler, _LightTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		bgfx::setState(state);
		bgfx::submit(view, _Program);
	}
}


void Backend_Set_Light_Overlay(BackendLight const * lights, int count)
{
	if (lights == NULL || count <= 0) {
		_LightCount = 0;
		return;
	}
	if (count > BACKEND_MAX_LIGHTS) {
		count = BACKEND_MAX_LIGHTS;
	}
	for (int i = 0; i < count; i++) {
		_Lights[i] = lights[i];
	}
	_LightCount = count;
	_LightFreshPresents = 3;
}


void Backend_Hold_Cloud_Overlay(bool hold)
{
	if (!hold) {
		_LightHeld = false;
		_CloudHeld = false;
		_ShroudHeld = false;
		_LightFreshPresents = 0;
		_CloudFreshPresents = 0;
		_SkyFreshPresents = 0;
		_ShroudFreshPresents = 0;
		_WorldHeld = false;
		_WorldFreshPresents = 0;
		GpuPost_Hold(false);
		return;
	}

	// Only an overlay that is still live may be held; a lapsed one (the tactical view is no
	// longer what is on screen) must not be brought back.
	_LightHeld = _LightFreshPresents > 0;
	_CloudHeld = _CloudFreshPresents > 0;
	_ShroudHeld = _ShroudFreshPresents > 0;
	_WorldHeld = _WorldFreshPresents > 0;
	GpuPost_Hold(true);
}


bool Backend_Shroud_Overlay_Available(void)
{
	// The mask is drawn by fs_shroud.sc (gpupost.cpp owns the program); without it the CPU
	// shroud stays in charge.
	return(_Initialized && !_ShroudTextureFailed && GpuPost_Get_Shroud_Program(nullptr));
}


int Backend_Set_Shroud_Mask_Size(int width, int height)
{
	if (!_Initialized || _ShroudTextureFailed || width <= 0 || height <= 0) {
		return(0);
	}
	if (bgfx::isValid(_ShroudTexture) && _ShroudTexW == width && _ShroudTexH == height) {
		return(1);
	}
	if (bgfx::isValid(_ShroudTexture)) {
		bgfx::destroy(_ShroudTexture);
		_ShroudTexture = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_ShroudNoiseTexture)) {
		bgfx::destroy(_ShroudNoiseTexture);
		_ShroudNoiseTexture = BGFX_INVALID_HANDLE;
	}

	const bgfx::Caps * caps = bgfx::getCaps();
	if (width > (int)caps->limits.maxTextureSize || height > (int)caps->limits.maxTextureSize) {
		_ShroudTextureFailed = true;
		DebugString("Soft shroud: %dx%d mask exceeds the texture limit, soft shroud disabled\n", width, height);
		return(0);
	}

	// Mutable (no initial memory), clamped and bilinear: the caller uploads the whole mask next.
	_ShroudTexture = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, false, 1, bgfx::TextureFormat::BGRA8,
		BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL);
	if (!bgfx::isValid(_ShroudTexture)) {
		_ShroudTextureFailed = true;
		DebugString("Soft shroud: mask texture creation failed, soft shroud disabled\n");
		return(0);
	}
	_ShroudTexW = width;
	_ShroudTexH = height;
	return(2);
}


void Backend_Update_Shroud_Mask(int x, int y, int width, int height, unsigned int const * texels, int pitch)
{
	if (!bgfx::isValid(_ShroudTexture) || texels == NULL || width <= 0 || height <= 0) {
		return;
	}
	if (x < 0 || y < 0 || x + width > _ShroudTexW || y + height > _ShroudTexH) {
		return;
	}

	// Packed into its own block: the source rows are a window of a wider buffer.
	const bgfx::Memory * mem = bgfx::alloc((uint32_t)(width * height * 4));
	for (int row = 0; row < height; row++) {
		memcpy(mem->data + row * width * 4, texels + (y + row) * pitch + x, (size_t)width * 4);
	}
	bgfx::updateTexture2D(_ShroudTexture, 0, 0, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height, mem);
}


int Backend_Set_Shroud_Wide_Size(int width, int height)
{
	if (width <= 0 || height <= 0 || !_Initialized || _ShroudTextureFailed) {
		if (bgfx::isValid(_ShroudWideTexture)) {
			bgfx::destroy(_ShroudWideTexture);
			_ShroudWideTexture = BGFX_INVALID_HANDLE;
		}
		_ShroudWideW = 0;
		_ShroudWideH = 0;
		return(0);
	}
	if (bgfx::isValid(_ShroudWideTexture) && _ShroudWideW == width && _ShroudWideH == height) {
		return(1);
	}
	if (bgfx::isValid(_ShroudWideTexture)) {
		bgfx::destroy(_ShroudWideTexture);
		_ShroudWideTexture = BGFX_INVALID_HANDLE;
	}
	const bgfx::Caps * caps = bgfx::getCaps();
	if (width > (int)caps->limits.maxTextureSize || height > (int)caps->limits.maxTextureSize) {
		return(0);
	}
	_ShroudWideTexture = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, false, 1, bgfx::TextureFormat::RG8,
		BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL);
	if (!bgfx::isValid(_ShroudWideTexture)) {
		return(0);
	}
	_ShroudWideW = width;
	_ShroudWideH = height;
	return(2);
}


void Backend_Update_Shroud_Wide(int x, int y, int width, int height, unsigned short const * texels, int pitch)
{
	if (!bgfx::isValid(_ShroudWideTexture) || texels == NULL || width <= 0 || height <= 0) {
		return;
	}
	if (x < 0 || y < 0 || x + width > _ShroudWideW || y + height > _ShroudWideH) {
		return;
	}
	const bgfx::Memory * mem = bgfx::alloc((uint32_t)(width * height * 2));
	for (int row = 0; row < height; row++) {
		memcpy(mem->data + row * width * 2, texels + (y + row) * pitch + x, (size_t)width * 2);
	}
	bgfx::updateTexture2D(_ShroudWideTexture, 0, 0, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height, mem);
}


void Backend_Set_Shroud_Params(float const * params)
{
	for (int i = 0; i < SHROUD_VEC4 * 4; i++) {
		_ShroudParams[i] = params != NULL ? params[i] : 0.0f;
	}
}


void Backend_Set_Shroud_Overlay(int x, int y, int width, int height, float const * uv, float hazer, float hazeg, float hazeb)
{
	_ShroudX = x;
	_ShroudY = y;
	_ShroudW = width;
	_ShroudH = height;
	for (int i = 0; i < 6; i++) {
		_ShroudUV[i] = uv != NULL ? uv[i] : 0.0f;
	}
	_ShroudHaze = Pack_Colour(hazer, hazeg, hazeb, 1.0f);
	_ShroudFreshPresents = 3;
}


/// <summary>
/// Draws the soft shroud quad over its frame region. The mask texel carries the haze (rgb,
/// already weighted by how deep in the shroud it lies) and the transmission of what is beneath
/// (alpha): dst = haze * tint + dst * alpha. Over unexplored cells the CPU has already drawn
/// black, so there it simply adds the dark haze; on the revealed ring it is a smooth lerp from
/// the battlefield into the haze, replacing the stepped SHROUD.SHP edge frames.
/// </summary>
struct ShroudPolyPt
{
	float X;
	float Y;
	float U;
	float V;
};

static int Clip_Shroud_Poly(ShroudPolyPt const * in, int in_count, ShroudPolyPt * out, float a, float b, float c)
{
	int out_count = 0;
	for (int i = 0; i < in_count; i++) {
		ShroudPolyPt const & p0 = in[i];
		ShroudPolyPt const & p1 = in[(i + 1) % in_count];
		float const d0 = a * p0.U + b * p0.V + c;
		float const d1 = a * p1.U + b * p1.V + c;
		bool const in0 = (d0 >= 0.0f);
		bool const in1 = (d1 >= 0.0f);
		if (in0 && in1) {
			out[out_count++] = p1;
		} else if (in0 && !in1) {
			float const t = d0 / (d0 - d1);
			out[out_count++] = { p0.X + t * (p1.X - p0.X), p0.Y + t * (p1.Y - p0.Y), p0.U + t * (p1.U - p0.U), p0.V + t * (p1.V - p0.V) };
		} else if (!in0 && in1) {
			float const t = d0 / (d0 - d1);
			out[out_count++] = { p0.X + t * (p1.X - p0.X), p0.Y + t * (p1.Y - p0.Y), p0.U + t * (p1.U - p0.U), p0.V + t * (p1.V - p0.V) };
			out[out_count++] = p1;
		}
	}
	return(out_count);
}

// Mask texels for the ground past the mask, wrapping every CLOUD_NOISE_SIZE cells at `sub` texels
// per cell: the haze noise shroudfx.cpp bakes (so the cloud has no step at the boundary), no fog,
// full shroud.
static void Ensure_Shroud_Noise_Texture(int sub)
{
	static int tile_sub = 0;
	if (bgfx::isValid(_ShroudNoiseTexture) && tile_sub == sub) {
		return;
	}
	if (bgfx::isValid(_ShroudNoiseTexture)) {
		bgfx::destroy(_ShroudNoiseTexture);
		_ShroudNoiseTexture = BGFX_INVALID_HANDLE;
	}
	if (sub < 1 || CLOUD_NOISE_SIZE * sub > (int)bgfx::getCaps()->limits.maxTextureSize) {
		return;
	}
	int const side = CLOUD_NOISE_SIZE * sub;
	bgfx::Memory const * mem = bgfx::alloc((uint32_t)side * (uint32_t)side * 4u);
	unsigned int * texels = (unsigned int *)mem->data;
	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			unsigned int const c = (unsigned int)(Shroud_Haze_Noise(x, y, sub) * 255.0f + 0.5f);
			texels[y * side + x] = 0xFF000000u | (c << 16) | 0xFFu;
		}
	}
	_ShroudNoiseTexture = bgfx::createTexture2D((uint16_t)side, (uint16_t)side, false, 1, bgfx::TextureFormat::BGRA8, BGFX_SAMPLER_NONE, mem);
	tile_sub = sub;
}

static void Submit_Shroud_Overlay_Mapped(bgfx::ViewId view, float x0, float y0, float x1, float y1,
	float clip_x0, float clip_y0, float clip_x1, float clip_y1, int excl_dx, int excl_dy, float excl_sx, float excl_sy)
{
	if (!_ShroudHeld) {
		if (_ShroudFreshPresents <= 0) {
			return;
		}
		_ShroudFreshPresents--;
	}
	if (_OverlayBrightness <= 0.001f) {
		return;
	}

	if (!bgfx::isValid(_ShroudTexture) || _ShroudW <= 0 || _ShroudH <= 0 || _FrameWidth <= 0 || _FrameHeight <= 0) {
		return;
	}

	// The mask is drawn with fs_shroud.sc (gpupost.cpp owns the program; the uniforms are ours).
	uint16_t program_idx = bgfx::kInvalidHandle;
	if (!GpuPost_Get_Shroud_Program(&program_idx)) {
		return;
	}
	bgfx::ProgramHandle const mask_program = { program_idx };
	static char const * const names[SHROUD_VEC4] = { "u_shMask", "u_shEdge", "u_shBorder", "u_shRamp", "u_shApron", "u_shInner", "u_shOuter", "u_shOpen", "u_shHaze" };
	for (int i = 0; i < SHROUD_VEC4; i++) {
		if (!bgfx::isValid(_ShroudUniforms[i])) {
			_ShroudUniforms[i] = bgfx::createUniform(names[i], bgfx::UniformType::Vec4);
		}
	}
	if (!bgfx::isValid(_ShroudUniforms[SHROUD_VEC4])) {
		_ShroudUniforms[SHROUD_VEC4] = bgfx::createUniform("s_mask", bgfx::UniformType::Sampler);
	}
	if (!bgfx::isValid(_ShroudWideSampler)) {
		_ShroudWideSampler = bgfx::createUniform("s_wide", bgfx::UniformType::Sampler);
	}
	// u_shRamp.w turns the wide tail on (1); without its texture it stays off.
	// RGB-only (ONE, SRC_ALPHA): never overload the UI alpha mask channel with shroud or Fog of War.
	uint64_t const state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_SRC_ALPHA);
	bool const wide_on = _ShroudParams[15] > 0.5f && bgfx::isValid(_ShroudWideTexture) && _ShroudWideW == _ShroudTexW && _ShroudWideH == _ShroudTexH;
	float main_params[SHROUD_VEC4 * 4];
	memcpy(main_params, _ShroudParams, sizeof(main_params));
	main_params[15] = wide_on ? _ShroudParams[15] : 0.0f;
	auto Set_Shroud_Uniforms = [&]() {
		for (int i = 0; i < SHROUD_VEC4; i++) {
			bgfx::setUniform(_ShroudUniforms[i], &main_params[i * 4]);
		}
		// The real mask again on stage 1: past the playable area the coverage is read on the line through the outermost cells' centres.
		bgfx::setTexture(1, _ShroudUniforms[SHROUD_VEC4], _ShroudTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		// Stage 2 always holds a texture (the mask when the tail is off; the shader does not read it then).
		bgfx::setTexture(2, _ShroudWideSampler, wide_on ? _ShroudWideTexture : _ShroudTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	};

	const float w = (float)_ShroudW;
	const float h = (float)_ShroudH;
	const float * uv = _ShroudUV;
	const float u00 = uv[0];
	const float v00 = uv[3];
	const float u10 = uv[0] + uv[1] * w;
	const float v10 = uv[3] + uv[4] * w;
	const float u11 = uv[0] + uv[1] * w + uv[2] * h;
	const float v11 = uv[3] + uv[4] * w + uv[5] * h;
	const float u01 = uv[0] + uv[2] * h;
	const float v01 = uv[3] + uv[5] * h;

	unsigned int haze_color = _ShroudHaze;
	if (_OverlayBrightness < 0.999f) {
		float const r = (float)(_ShroudHaze & 0xFFu) / 255.0f * _OverlayBrightness;
		float const g = (float)((_ShroudHaze >> 8) & 0xFFu) / 255.0f * _OverlayBrightness;
		float const b = (float)((_ShroudHaze >> 16) & 0xFFu) / 255.0f * _OverlayBrightness;
		float const a = (float)((_ShroudHaze >> 24) & 0xFFu) / 255.0f;
		haze_color = Pack_Colour(r, g, b, a);
	}

	// The scissor keeps the sidebar (and its radar) untouched whatever the mask holds, and the
	// pieces leave any dialog or menu over the battlefield untouched too.
	float const cx0 = std::max(x0, clip_x0);
	float const cy0 = std::max(y0, clip_y0);
	float const cx1 = std::min(x1, clip_x1);
	float const cy1 = std::min(y1, clip_y1);
	if (cx1 <= cx0 || cy1 <= cy0) {
		return;
	}
	OverlayPiece pieces[MAX_OVERLAY_PIECES];
	const int piece_count = Overlay_Pieces(cx0, cy0, cx1, cy1, excl_dx, excl_dy, excl_sx, excl_sy, pieces);
	if (piece_count <= 0) {
		return;
	}

	auto inside01 = [](float u, float v) {
		return u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f;
	};
	if (inside01(u00, v00) && inside01(u10, v10) && inside01(u11, v11) && inside01(u01, v01)) {
		if (TransientBuf::Avail_Vertices(6, _VertexLayout) < 6) {
			return;
		}
		bgfx::TransientVertexBuffer buffer;
		bgfx::allocTransientVertexBuffer(&buffer, 6, _VertexLayout);
		BackendVertex * vertex = (BackendVertex *)buffer.data;
		vertex[0] = { x0, y0, u00, v00, haze_color };
		vertex[1] = { x1, y0, u10, v10, haze_color };
		vertex[2] = { x1, y1, u11, v11, haze_color };
		vertex[3] = { x0, y0, u00, v00, haze_color };
		vertex[4] = { x1, y1, u11, v11, haze_color };
		vertex[5] = { x0, y1, u01, v01, haze_color };

		for (int pi = 0; pi < piece_count; pi++) {
			OverlayPiece const & piece = pieces[pi];
			if (!Set_Scissor_Safe(piece.X0, piece.Y0, piece.X1, piece.Y1)) {
				continue;
			}
			bgfx::setVertexBuffer(0, &buffer);
			bgfx::setTexture(0, _TextureSampler, _ShroudTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);	// Bilinear; fs_shroud.sc reconstructs it as a cubic B-spline.
			bgfx::setState(state);
			Set_Shroud_Uniforms();
			bgfx::submit(view, mask_program);
		}
		return;
	}

	// Small map or extreme corner: part of the view lies outside the [0, 1]^2 mask diamond.
	// Draw the mask inside [0, 1]^2 and the same cloud from a wrapped tile across the four outer regions.
	ShroudPolyPt const base[4] = {
		{ x0, y0, u00, v00 },
		{ x1, y0, u10, v10 },
		{ x1, y1, u11, v11 },
		{ x0, y1, u01, v01 }
	};

	ShroudPolyPt bufA[16], bufB[16];
	int n = Clip_Shroud_Poly(base, 4, bufA, 1.0f, 0.0f, 0.0f);
	n = Clip_Shroud_Poly(bufA, n, bufB, -1.0f, 0.0f, 1.0f);
	n = Clip_Shroud_Poly(bufB, n, bufA, 0.0f, 1.0f, 0.0f);
	n = Clip_Shroud_Poly(bufA, n, bufB, 0.0f, -1.0f, 1.0f);
	if (n >= 3) {
		int const vcount = (n - 2) * 3;
		if (TransientBuf::Avail_Vertices(vcount, _VertexLayout) >= (uint32_t)vcount) {
			bgfx::TransientVertexBuffer buffer;
			bgfx::allocTransientVertexBuffer(&buffer, vcount, _VertexLayout);
			BackendVertex * vertex = (BackendVertex *)buffer.data;
			for (int k = 0; k < n - 2; k++) {
				vertex[k * 3 + 0] = { bufB[0].X, bufB[0].Y, bufB[0].U, bufB[0].V, haze_color };
				vertex[k * 3 + 1] = { bufB[k + 1].X, bufB[k + 1].Y, bufB[k + 1].U, bufB[k + 1].V, haze_color };
				vertex[k * 3 + 2] = { bufB[k + 2].X, bufB[k + 2].Y, bufB[k + 2].U, bufB[k + 2].V, haze_color };
			}
			for (int pi = 0; pi < piece_count; pi++) {
				OverlayPiece const & piece = pieces[pi];
				if (!Set_Scissor_Safe(piece.X0, piece.Y0, piece.X1, piece.Y1)) {
					continue;
				}
				bgfx::setVertexBuffer(0, &buffer);
				bgfx::setTexture(0, _TextureSampler, _ShroudTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
				bgfx::setState(state);
				Set_Shroud_Uniforms();
				bgfx::submit(view, mask_program);
			}
		}
	}

	// Past the diamond the same shader draws the same cloud: the tile holds the mask's noise, all
	// shroud, wrapped every CLOUD_NOISE_SIZE cells, so the map border fade and any later change to
	// the shader apply on both sides of the boundary alike.
	float const map_cells = _ShroudParams[1];
	int const sub = map_cells > 0.0f ? (int)((float)_ShroudTexW / map_cells + 0.5f) : 0;
	if (sub > 0) {
		Ensure_Shroud_Noise_Texture(sub);
		if (bgfx::isValid(_ShroudNoiseTexture)) {
			float const tile_scale = map_cells / (float)CLOUD_NOISE_SIZE;
			float outer_params[SHROUD_VEC4 * 4];
			memcpy(outer_params, _ShroudParams, sizeof(outer_params));
			outer_params[0] = (float)(CLOUD_NOISE_SIZE * sub);
			outer_params[1] = (float)CLOUD_NOISE_SIZE;
			outer_params[19] = 0.0f;
			outer_params[15] = 0.0f;	// Past the mask everything is shroud: no wide tail.
			BackendVertex outer_verts[64 * 3];
			int outer_vcount = 0;
			auto emit_outer = [&](ShroudPolyPt const * poly, int count) {
				if (count < 3) {
					return;
				}
				for (int k = 0; k < count - 2; k++) {
					if (outer_vcount + 3 > 64 * 3) {
						return;
					}
					outer_verts[outer_vcount++] = { poly[0].X, poly[0].Y, poly[0].U * tile_scale, poly[0].V * tile_scale, haze_color };
					outer_verts[outer_vcount++] = { poly[k + 1].X, poly[k + 1].Y, poly[k + 1].U * tile_scale, poly[k + 1].V * tile_scale, haze_color };
					outer_verts[outer_vcount++] = { poly[k + 2].X, poly[k + 2].Y, poly[k + 2].U * tile_scale, poly[k + 2].V * tile_scale, haze_color };
				}
			};
			// 1: u <= 0
			emit_outer(bufA, Clip_Shroud_Poly(base, 4, bufA, -1.0f, 0.0f, 0.0f));
			// 2: u >= 1
			emit_outer(bufA, Clip_Shroud_Poly(base, 4, bufA, 1.0f, 0.0f, -1.0f));
			// 3: 0 <= u <= 1, v <= 0
			n = Clip_Shroud_Poly(base, 4, bufA, 1.0f, 0.0f, 0.0f);
			n = Clip_Shroud_Poly(bufA, n, bufB, -1.0f, 0.0f, 1.0f);
			n = Clip_Shroud_Poly(bufB, n, bufA, 0.0f, -1.0f, 0.0f);
			emit_outer(bufA, n);
			// 4: 0 <= u <= 1, v >= 1
			n = Clip_Shroud_Poly(base, 4, bufA, 1.0f, 0.0f, 0.0f);
			n = Clip_Shroud_Poly(bufA, n, bufB, -1.0f, 0.0f, 1.0f);
			n = Clip_Shroud_Poly(bufB, n, bufA, 0.0f, 1.0f, -1.0f);
			emit_outer(bufA, n);

			if (outer_vcount >= 3 && TransientBuf::Avail_Vertices(outer_vcount, _VertexLayout) >= (uint32_t)outer_vcount) {
				bgfx::TransientVertexBuffer buffer;
				bgfx::allocTransientVertexBuffer(&buffer, outer_vcount, _VertexLayout);
				memcpy(buffer.data, outer_verts, (size_t)outer_vcount * sizeof(BackendVertex));
				for (int pi = 0; pi < piece_count; pi++) {
					OverlayPiece const & piece = pieces[pi];
					if (!Set_Scissor_Safe(piece.X0, piece.Y0, piece.X1, piece.Y1)) {
						continue;
					}
					bgfx::setVertexBuffer(0, &buffer);
					bgfx::setTexture(0, _TextureSampler, _ShroudNoiseTexture, BGFX_SAMPLER_NONE);	// Wraps.
					bgfx::setState(state);
					for (int i = 0; i < SHROUD_VEC4; i++) {
						bgfx::setUniform(_ShroudUniforms[i], &outer_params[i * 4]);
					}
					bgfx::setTexture(1, _ShroudUniforms[SHROUD_VEC4], _ShroudTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
					bgfx::setTexture(2, _ShroudWideSampler, _ShroudTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);	// Unread (wide tail off).
					bgfx::submit(view, mask_program);
				}
			}
		}
	}
}

static void Submit_Shroud_Overlay(bgfx::ViewId view, int destx, int desty, int destwidth, int destheight)
{
	if (_FrameWidth <= 0 || _FrameHeight <= 0) {
		return;
	}
	float const sx = (float)destwidth / (float)_FrameWidth;
	float const sy = (float)destheight / (float)_FrameHeight;
	float const x0 = (float)destx + (float)_ShroudX * sx;
	float const y0 = (float)desty + (float)_ShroudY * sy;
	float const x1 = (float)destx + (float)(_ShroudX + _ShroudW) * sx;
	float const y1 = (float)desty + (float)(_ShroudY + _ShroudH) * sy;
	Submit_Shroud_Overlay_Mapped(view, x0, y0, x1, y1, x0, y0, x1, y1, destx, desty, sx, sy);
}

static void Submit_Shroud_Overlay_Zoomed(bgfx::ViewId view, float src_x, float src_y, float zx, float zy, int dst_x, int dst_y, int dst_w, int dst_h)
{
	float const x0 = (float)dst_x + ((float)_ShroudX - src_x) * zx;
	float const y0 = (float)dst_y + ((float)_ShroudY - src_y) * zy;
	float const x1 = (float)dst_x + ((float)(_ShroudX + _ShroudW) - src_x) * zx;
	float const y1 = (float)dst_y + ((float)(_ShroudY + _ShroudH) - src_y) * zy;
	Submit_Shroud_Overlay_Mapped(view, x0, y0, x1, y1, (float)dst_x, (float)dst_y, (float)(dst_x + dst_w), (float)(dst_y + dst_h), 0, 0, 1.0f, 1.0f);
}


static void Set_View_Transform(bgfx::ViewId view, int width, int height);
static void Set_Scene_View(bgfx::ViewId view);


void Backend_Set_Gpu_World_Rect(int x, int y, int width, int height)
{
	_WorldX = x;
	_WorldY = y;
	_WorldW = width;
	_WorldH = height;
	_WorldFreshPresents = 3;
}


void Backend_Set_World_Shake(int shake_x, int shake_y)
{
	_WorldShakeX = shake_x;
	_WorldShakeY = shake_y;
}


void Backend_Set_World_Overlay(bool keyed, unsigned int key565)
{
	if (_WorldOverlayKeyed != keyed || _WorldOverlayKey != key565 || !keyed) {
		Reset_Keyed_Scan_Tracking();
	}
	_WorldOverlayKeyed = keyed;
	_WorldOverlayKey = key565;
}


/// <summary>
/// GPU world view (Stage 5, first slice): draws the GPU world target 1:1 into RT_SCENE over the
/// tactical rectangle, replacing the CPU composite there. Its own view runs after the scene
/// upload and the world passes and before the post, light, cloud and shroud views, so those
/// still land on top. The sidebar, the tab strip and everything else outside the rectangle stay
/// the CPU frame, and the overlay exclusions (dialogs, shell screens) are cut out of it, so no
/// menu is covered. The target must hold a finished frame of the rectangle's size. Repeated
/// keyed battlefield presents still need that frame behind the interface.
/// World_View_Pieces decides that once per present (it counts the rectangle's freshness down)
/// and returns the frame pieces the world target will cover, 0 when it is not drawn; the
/// submit uses the same pieces to leave those parts out of the frame upload.
/// </summary>
static int World_View_Pieces(OverlayPiece * pieces, bool battlefield)
{
#if OPENTS_GPU_TERRAIN
	if (!_WorldHeld) {
		// A repeated keyed frame has no CPU terrain to show when the freshness counter expires.
		if (_WorldFreshPresents > 0) {
			_WorldFreshPresents--;
		} else if (!battlefield || !_WorldOverlayKeyed) {
			return(0);
		}
	}
	/*
	 * A keyed composite (slice 2) has no CPU picture of the battlefield to fall back on, so while
	 * a shell backdrop dims it the world is still drawn, scaled by the brightness.
	 */
	if (_OverlayBrightness <= 0.001f || !bgfx::isValid(_SceneTarget)) {
		return(0);
	}

	uint16_t tex_idx = bgfx::kInvalidHandle;
	int tex_w = 0;
	int tex_h = 0;
	if (!GpuTerrain_Get_World_Texture(&tex_idx, &tex_w, &tex_h)) {
		return(0);
	}
	if (_WorldW <= 0 || _WorldH <= 0 || tex_w != _WorldW || tex_h != _WorldH) {
		return(0);
	}
	if (_WorldX < 0 || _WorldY < 0 || _WorldX + _WorldW > _FrameWidth || _WorldY + _WorldH > _FrameHeight) {
		return(0);
	}

	int const piece_count = Overlay_Pieces(
		(float)_WorldX,
		(float)_WorldY,
		(float)(_WorldX + _WorldW),
		(float)(_WorldY + _WorldH),
		0,
		0,
		1.0f,
		1.0f,
		pieces);
	return(std::max(piece_count, 0));
#else
	(void)pieces;
	(void)battlefield;
	return(0);
#endif
}


static bgfx::TextureHandle _DimTexture = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _PerfMonTexture = BGFX_INVALID_HANDLE;
static int _PerfMonTexW = 0;
static int _PerfMonTexH = 0;

static bool Ensure_Dim_Texture(void)
{
	if (bgfx::isValid(_DimTexture)) {
		return(true);
	}
	uint32_t const white = 0xFFFFFFFFu;
	bgfx::Memory const * mem = bgfx::copy(&white, sizeof(white));
	_DimTexture = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::BGRA8,
		BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, mem);
	return(bgfx::isValid(_DimTexture));
}

static void Submit_Color_Rect(bgfx::ViewId view, float x, float y, float w, float h, unsigned int abgr)
{
	if (w <= 0.0f || h <= 0.0f || !Ensure_Dim_Texture() || TransientBuf::Avail_Vertices(6, _VertexLayout) < 6) {
		return;
	}
	bgfx::TransientVertexBuffer buffer;
	bgfx::allocTransientVertexBuffer(&buffer, 6, _VertexLayout);
	BackendVertex * vertex = (BackendVertex *)buffer.data;
	vertex[0] = { x, y, 0.0f, 0.0f, abgr };
	vertex[1] = { x + w, y, 1.0f, 0.0f, abgr };
	vertex[2] = { x + w, y + h, 1.0f, 1.0f, abgr };
	vertex[3] = { x, y, 0.0f, 0.0f, abgr };
	vertex[4] = { x + w, y + h, 1.0f, 1.0f, abgr };
	vertex[5] = { x, y + h, 0.0f, 1.0f, abgr };
	bgfx::setVertexBuffer(0, &buffer);
	bgfx::setTexture(0, _TextureSampler, _DimTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC_SEPARATE(
		BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA,
		BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE));
	bgfx::submit(view, _Program);
}

static void Submit_Area_Select_Overlay(bgfx::ViewId view, int destx, int desty, int destwidth, int destheight)
{
	if (!_AreaOverlayActive || Backend_Has_Uncaptured_Player_Screenshot()) {
		return;
	}
	if (destwidth <= 0 || destheight <= 0 || _AreaOverlayFrameW <= 0 || _AreaOverlayFrameH <= 0) {
		return;
	}
	float const sx = (float)destwidth / (float)_AreaOverlayFrameW;
	float const sy = (float)destheight / (float)_AreaOverlayFrameH;
	float const dx0 = (float)destx;
	float const dy0 = (float)desty;
	float const dx1 = (float)(destx + destwidth);
	float const dy1 = (float)(desty + destheight);

	if (!_AreaOverlayDragging) {
		unsigned int const scrim = Pack_Colour(0.0f, 0.0f, 0.0f, 0.18f);
		unsigned int const guide = Pack_Colour(0.92f, 0.96f, 1.0f, 0.55f);
		unsigned int const border = Pack_Colour(0.95f, 0.98f, 1.0f, 0.85f);
		Submit_Color_Rect(view, dx0, dy0, (float)destwidth, (float)destheight, scrim);
		float const cx = std::clamp(dx0 + (float)_AreaOverlayX1 * sx, dx0, dx1);
		float const cy = std::clamp(dy0 + (float)_AreaOverlayY1 * sy, dy0, dy1);
		Submit_Color_Rect(view, dx0, cy, (float)destwidth, 1.0f, guide);
		Submit_Color_Rect(view, cx, dy0, 1.0f, (float)destheight, guide);
		Submit_Color_Rect(view, dx0, dy0, (float)destwidth, 2.0f, border);
		Submit_Color_Rect(view, dx0, dy1 - 2.0f, (float)destwidth, 2.0f, border);
		Submit_Color_Rect(view, dx0, dy0, 2.0f, (float)destheight, border);
		Submit_Color_Rect(view, dx1 - 2.0f, dy0, 2.0f, (float)destheight, border);
		return;
	}

	float const ax0 = std::clamp(dx0 + (float)std::min(_AreaOverlayX0, _AreaOverlayX1) * sx, dx0, dx1);
	float const ay0 = std::clamp(dy0 + (float)std::min(_AreaOverlayY0, _AreaOverlayY1) * sy, dy0, dy1);
	float const ax1 = std::clamp(dx0 + (float)std::max(_AreaOverlayX0, _AreaOverlayX1) * sx, dx0, dx1);
	float const ay1 = std::clamp(dy0 + (float)std::max(_AreaOverlayY0, _AreaOverlayY1) * sy, dy0, dy1);

	unsigned int const scrim = Pack_Colour(0.0f, 0.0f, 0.0f, 0.45f);
	if (ay0 > dy0) Submit_Color_Rect(view, dx0, dy0, dx1 - dx0, ay0 - dy0, scrim);
	if (ay1 < dy1) Submit_Color_Rect(view, dx0, ay1, dx1 - dx0, dy1 - ay1, scrim);
	if (ax0 > dx0) Submit_Color_Rect(view, dx0, ay0, ax0 - dx0, ay1 - ay0, scrim);
	if (ax1 < dx1) Submit_Color_Rect(view, ax1, ay0, dx1 - ax1, ay1 - ay0, scrim);

	int const bw = std::max(1, (int)std::lround(ax1 - ax0));
	int const bh = std::max(1, (int)std::lround(ay1 - ay0));
	BandBoxStyle::Geometry const geo = BandBoxStyle::Build_Geometry((int)std::lround(ax0), (int)std::lround(ay0), bw, bh, true, true);
	auto emit_box = [view](BandBoxStyle::Geometry::Box const & box, unsigned int color) {
		float const bx0 = (float)box.X;
		float const by0 = (float)box.Y;
		float const bw_f = (float)box.W;
		float const bh_f = (float)box.H;
		Submit_Color_Rect(view, bx0, by0, bw_f, 1.0f, color);
		Submit_Color_Rect(view, bx0, by0 + bh_f - 1.0f, bw_f, 1.0f, color);
		Submit_Color_Rect(view, bx0, by0, 1.0f, bh_f, color);
		Submit_Color_Rect(view, bx0 + bw_f - 1.0f, by0, 1.0f, bh_f, color);
	};
	unsigned int const shadow = Pack_Colour(0.0f, 0.0f, 0.0f, 0.85f);
	unsigned int const line = Pack_Colour(1.0f, 1.0f, 1.0f, 1.0f);
	for (int i = 0; i < geo.ShadowCount; ++i) {
		emit_box(geo.Shadows[i], shadow);
	}
	for (int i = 0; i < geo.BorderCount; ++i) {
		emit_box(geo.Borders[i], line);
	}
}


static void Submit_Clip_Encode(bgfx::TextureHandle source, bool source_is_rt)
{
	if (_ClipDiscardPending.exchange(false, std::memory_order_acq_rel)) {
		_ClipRing.Discard_In_Flight();
	}
	if (!_ClipCaptureActive) {
		if (bgfx::isValid(_ClipNv12Target) && _ClipRing.Pending_Count() == 0) {
			Destroy_Clip_Capture_Targets();
		}
		return;
	}
	if (!bgfx::isValid(source) || _FrameWidth < 2 || _FrameHeight < 2) {
		return;
	}
	uint16_t prog_idx = bgfx::kInvalidHandle;
	if (!GpuPost_Get_Clip_Nv12_Program(&prog_idx)) {
		return;
	}

	int64_t pts_hns = 0;
	if (!ClipCapture_Poll_Frame_Due(pts_hns)) {
		return;
	}
	if (!Ensure_Clip_Capture_Targets(_ClipTargetW, _ClipTargetH)) {
		return;
	}
	int const slot = _ClipRing.Acquire_Free();
	if (slot < 0) {
		ClipCapture_Note_Gpu_Slot_Dropped();
		return;
	}
	if (TransientBuf::Avail_Vertices(6, _VertexLayout) < 6) {
		ClipCapture_Note_Gpu_Slot_Dropped();
		return;
	}

	if (!bgfx::isValid(_ClipDstUniform)) {
		_ClipDstUniform = bgfx::createUniform("u_clipDst", bgfx::UniformType::Vec4);
		_ClipFitUniform = bgfx::createUniform("u_clipFit", bgfx::UniformType::Vec4);
		_ClipSrcUniform = bgfx::createUniform("u_clipSrc", bgfx::UniformType::Vec4);
	}

	int const rt_w = _ClipAllocW / 4;
	int const rt_h = (_ClipAllocH * 3) / 2;
	ClipPacing::FitRect const fit = ClipPacing::Compute_Aspect_Fit(_FrameWidth, _FrameHeight, _ClipAllocW, _ClipAllocH);
	bool const origin_bl = bgfx::getCaps()->originBottomLeft;
	float const dst_u[4] = { (float)_ClipAllocW, (float)_ClipAllocH, (float)rt_h, origin_bl ? 1.0f : 0.0f };
	float const fit_u[4] = { (float)fit.X, (float)fit.Y, fit.Width > 0 ? (1.0f / (float)fit.Width) : 1.0f, fit.Height > 0 ? (1.0f / (float)fit.Height) : 1.0f };
	float const src_u[4] = { (source_is_rt && origin_bl) ? 1.0f : 0.0f, 1.0f / (float)_FrameWidth, 1.0f / (float)_FrameHeight, 0.0f };

	bgfx::setViewFrameBuffer(VIEW_CLIP_ENCODE, _ClipNv12Target);
	bgfx::setViewRect(VIEW_CLIP_ENCODE, 0, 0, (uint16_t)rt_w, (uint16_t)rt_h);
	bgfx::setViewClear(VIEW_CLIP_ENCODE, BGFX_CLEAR_NONE);
	Set_View_Transform(VIEW_CLIP_ENCODE, rt_w, rt_h);
	bgfx::setViewMode(VIEW_CLIP_ENCODE, bgfx::ViewMode::Sequential);

	bgfx::TransientVertexBuffer vb;
	bgfx::allocTransientVertexBuffer(&vb, 6, _VertexLayout);
	BackendVertex * v = (BackendVertex *)vb.data;
	unsigned int const white = 0xFFFFFFFFu;
	float const rw = (float)rt_w;
	float const rh = (float)rt_h;
	v[0] = { 0.0f, 0.0f, 0.0f, 0.0f, white };
	v[1] = { rw,   0.0f, rw,   0.0f, white };
	v[2] = { rw,   rh,   rw,   rh,   white };
	v[3] = { 0.0f, 0.0f, 0.0f, 0.0f, white };
	v[4] = { rw,   rh,   rw,   rh,   white };
	v[5] = { 0.0f, rh,   0.0f, rh,   white };

	bgfx::setVertexBuffer(0, &vb);
	bgfx::setUniform(_ClipDstUniform, dst_u);
	bgfx::setUniform(_ClipFitUniform, fit_u);
	bgfx::setUniform(_ClipSrcUniform, src_u);
	bgfx::setTexture(0, _TextureSampler, source, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
	bgfx::submit(VIEW_CLIP_ENCODE, bgfx::ProgramHandle{ prog_idx });

	// Blit into the rotating staging texture in VIEW_CLIP_BLIT so it runs strictly after VIEW_CLIP_ENCODE.
	bgfx::blit(VIEW_CLIP_BLIT, _ClipSlotTex[slot], 0, 0, bgfx::getTexture(_ClipNv12Target), 0, 0, (uint16_t)rt_w, (uint16_t)rt_h);
	uint32_t const ready = bgfx::readTexture(_ClipSlotTex[slot], _ClipSlotBuf[slot].data());
	if (ready != 0) {
		_ClipRing.Mark_Pending(slot, ready, pts_hns);
	} else {
		ClipCapture_Note_Gpu_Slot_Dropped();
	}
}


static void Poll_Clip_Readbacks(uint32_t completed_frame)
{
	if (_ClipDiscardPending.exchange(false, std::memory_order_acq_rel)) {
		_ClipRing.Discard_In_Flight();
		return;
	}
	_ClipRing.Poll_Completed(completed_frame, [](int slot, int64_t pts_hns) {
		if (_ClipCaptureActive && slot >= 0 && slot < ClipPacing::READBACK_SLOT_COUNT && !_ClipSlotBuf[slot].empty()) {
			ClipCapture_Submit_Video_Frame(_ClipSlotBuf[slot].data(), _ClipSlotBuf[slot].size(), pts_hns);
		}
	});
}


// Draws a compact, pixel-crisp 3x5 glyph (0-9, R, E, C, :) for the non-captured REC 00:00 badge.
static void Submit_Rec_Glyph(bgfx::ViewId view, char ch, float x, float y, float px, unsigned int color)
{
	static uint8_t const glyphs[][5] = {
		{ 7, 5, 5, 5, 7 }, // 0
		{ 2, 6, 2, 2, 7 }, // 1
		{ 7, 1, 7, 4, 7 }, // 2
		{ 7, 1, 7, 1, 7 }, // 3
		{ 5, 5, 7, 1, 1 }, // 4
		{ 7, 4, 7, 1, 7 }, // 5
		{ 7, 4, 7, 5, 7 }, // 6
		{ 7, 1, 1, 2, 2 }, // 7
		{ 7, 5, 7, 5, 7 }, // 8
		{ 7, 5, 7, 1, 7 }, // 9
		{ 6, 5, 6, 5, 5 }, // R (10)
		{ 7, 4, 6, 4, 7 }, // E (11)
		{ 7, 4, 4, 4, 7 }, // C (12)
		{ 0, 2, 0, 2, 0 }, // : (13)
	};
	int idx = -1;
	if (ch >= '0' && ch <= '9') idx = ch - '0';
	else if (ch == 'R') idx = 10;
	else if (ch == 'E') idx = 11;
	else if (ch == 'C') idx = 12;
	else if (ch == ':') idx = 13;
	if (idx < 0) return;

	for (int row = 0; row < 5; ++row) {
		uint8_t const bits = glyphs[idx][row];
		for (int col = 0; col < 3; ++col) {
			if ((bits & (1u << (2 - col))) != 0) {
				Submit_Color_Rect(view, x + (float)col * px, y + (float)row * px, px, px, color);
			}
		}
	}
}


// Drawn in VIEW_PRESENT (strictly after VIEW_CLIP_ENCODE) so it is visible to the player in both
// SDR and HDR10 at paper white, and never appears inside recorded clips or player screenshots.
static void Submit_Clip_Rec_Badge(bgfx::ViewId view, int destx, int desty, int destwidth, int destheight)
{
	if (!_ClipBadgeActive || Backend_Has_Uncaptured_Player_Screenshot() || destwidth < 200 || destheight < 120) {
		return;
	}
	float const px = std::clamp(std::floor((float)destheight / 360.0f), 2.0f, 6.0f);
	float const margin = px * 5.0f;
	float const pad_x = px * 3.0f;
	float const pad_y = px * 2.5f;
	float const dot_sz = px * 3.5f;
	std::string const text = "REC " + ClipPacing::Format_Recording_Clock(_ClipBadgeElapsedMs);
	float const glyph_step = px * 4.0f;
	float const text_w = (float)text.size() * glyph_step - px;
	float const pill_w = pad_x + dot_sz + px * 2.5f + text_w + pad_x;
	float const pill_h = pad_y * 2.0f + px * 5.0f;
	float const x0 = (float)destx + margin;
	float const y0 = (float)desty + margin;

	unsigned int const bg = Pack_Colour(0.05f, 0.06f, 0.08f, 0.80f);
	unsigned int const border = _ClipBadgePaused
		? Pack_Colour(0.92f, 0.72f, 0.22f, 0.90f)
		: Pack_Colour(0.88f, 0.22f, 0.22f, 0.90f);
	Submit_Color_Rect(view, x0, y0, pill_w, pill_h, bg);
	Submit_Color_Rect(view, x0, y0, pill_w, 1.0f, border);
	Submit_Color_Rect(view, x0, y0 + pill_h - 1.0f, pill_w, 1.0f, border);
	Submit_Color_Rect(view, x0, y0, 1.0f, pill_h, border);
	Submit_Color_Rect(view, x0 + pill_w - 1.0f, y0, 1.0f, pill_h, border);

	bool const pulse_on = !_ClipBadgePaused && ((_ClipBadgeElapsedMs / 500) % 2 == 0);
	unsigned int const dot_col = _ClipBadgePaused
		? Pack_Colour(0.95f, 0.75f, 0.22f, 1.0f)
		: (pulse_on ? Pack_Colour(0.96f, 0.18f, 0.18f, 1.0f) : Pack_Colour(0.55f, 0.12f, 0.12f, 1.0f));
	float const dot_x = x0 + pad_x;
	float const dot_y = y0 + (pill_h - dot_sz) * 0.5f;
	Submit_Color_Rect(view, dot_x, dot_y, dot_sz, dot_sz, dot_col);

	unsigned int const fg = Pack_Colour(0.96f, 0.97f, 0.99f, 1.0f);
	float gx = dot_x + dot_sz + px * 2.5f;
	float const gy = y0 + pad_y;
	for (char ch : text) {
		if (ch != ' ') {
			Submit_Rec_Glyph(view, ch, gx, gy, px, fg);
		}
		gx += glyph_step;
	}
}

static void Submit_Perf_Monitor(bgfx::ViewId view, int destx, int desty, int destwidth, int destheight)
{
	if (destwidth < 160 || destheight < 120) {
		return;
	}
	PerfMonOverlay::FrameBuffer const fb = PerfMonOverlay::Update_If_Due(destwidth, destheight, _ClipBadgeActive);
	if (!fb.Active || fb.Pixels == nullptr || fb.Width <= 0 || fb.Height <= 0) {
		return;
	}
	if (!bgfx::isValid(_PerfMonTexture) || _PerfMonTexW != fb.Width || _PerfMonTexH != fb.Height) {
		if (bgfx::isValid(_PerfMonTexture)) {
			bgfx::destroy(_PerfMonTexture);
			_PerfMonTexture = BGFX_INVALID_HANDLE;
		}
		_PerfMonTexture = bgfx::createTexture2D(
			static_cast<uint16_t>(fb.Width), static_cast<uint16_t>(fb.Height), false, 1,
			bgfx::TextureFormat::BGRA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
		_PerfMonTexW = fb.Width;
		_PerfMonTexH = fb.Height;
		if (!bgfx::isValid(_PerfMonTexture)) {
			_PerfMonTexW = 0;
			_PerfMonTexH = 0;
			return;
		}
		bgfx::updateTexture2D(_PerfMonTexture, 0, 0, 0, 0,
			static_cast<uint16_t>(fb.Width), static_cast<uint16_t>(fb.Height),
			bgfx::copy(fb.Pixels, static_cast<uint32_t>(fb.Width * fb.Height * 4)));
	} else if (fb.Dirty) {
		bgfx::updateTexture2D(_PerfMonTexture, 0, 0, 0, 0,
			static_cast<uint16_t>(fb.Width), static_cast<uint16_t>(fb.Height),
			bgfx::copy(fb.Pixels, static_cast<uint32_t>(fb.Width * fb.Height * 4)));
	}
	uint64_t const state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC_SEPARATE(
		BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA,
		BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE);
	Submit_Quad(view, _PerfMonTexture, static_cast<float>(destx + fb.X), static_cast<float>(desty + fb.Y),
		static_cast<float>(fb.Width), static_cast<float>(fb.Height),
		BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT, false, state);
}

// Compact 3x5 bitmap font for the minimal FPS HUD status pill.
static void Submit_Fps_Glyph(bgfx::ViewId view, char ch, float x, float y, float px, unsigned int color)
{
	if (ch >= 'a' && ch <= 'z') {
		ch = char(ch - 'a' + 'A');
	}
	uint8_t rows[5] = {};
	switch (ch) {
		case '0': rows[0]=7; rows[1]=5; rows[2]=5; rows[3]=5; rows[4]=7; break;
		case '1': rows[0]=2; rows[1]=6; rows[2]=2; rows[3]=2; rows[4]=7; break;
		case '2': rows[0]=7; rows[1]=1; rows[2]=7; rows[3]=4; rows[4]=7; break;
		case '3': rows[0]=7; rows[1]=1; rows[2]=7; rows[3]=1; rows[4]=7; break;
		case '4': rows[0]=5; rows[1]=5; rows[2]=7; rows[3]=1; rows[4]=1; break;
		case '5': rows[0]=7; rows[1]=4; rows[2]=7; rows[3]=1; rows[4]=7; break;
		case '6': rows[0]=7; rows[1]=4; rows[2]=7; rows[3]=5; rows[4]=7; break;
		case '7': rows[0]=7; rows[1]=1; rows[2]=1; rows[3]=2; rows[4]=2; break;
		case '8': rows[0]=7; rows[1]=5; rows[2]=7; rows[3]=5; rows[4]=7; break;
		case '9': rows[0]=7; rows[1]=5; rows[2]=7; rows[3]=1; rows[4]=7; break;
		case 'A': rows[0]=2; rows[1]=5; rows[2]=7; rows[3]=5; rows[4]=5; break;
		case 'B': rows[0]=6; rows[1]=5; rows[2]=6; rows[3]=5; rows[4]=6; break;
		case 'C': rows[0]=7; rows[1]=4; rows[2]=4; rows[3]=4; rows[4]=7; break;
		case 'D': rows[0]=6; rows[1]=5; rows[2]=5; rows[3]=5; rows[4]=6; break;
		case 'E': rows[0]=7; rows[1]=4; rows[2]=6; rows[3]=4; rows[4]=7; break;
		case 'F': rows[0]=7; rows[1]=4; rows[2]=6; rows[3]=4; rows[4]=4; break;
		case 'G': rows[0]=7; rows[1]=4; rows[2]=5; rows[3]=5; rows[4]=7; break;
		case 'H': rows[0]=5; rows[1]=5; rows[2]=7; rows[3]=5; rows[4]=5; break;
		case 'I': rows[0]=7; rows[1]=2; rows[2]=2; rows[3]=2; rows[4]=7; break;
		case 'J': rows[0]=1; rows[1]=1; rows[2]=1; rows[3]=5; rows[4]=7; break;
		case 'K': rows[0]=5; rows[1]=5; rows[2]=6; rows[3]=5; rows[4]=5; break;
		case 'L': rows[0]=4; rows[1]=4; rows[2]=4; rows[3]=4; rows[4]=7; break;
		case 'M': rows[0]=5; rows[1]=7; rows[2]=7; rows[3]=5; rows[4]=5; break;
		case 'N': rows[0]=5; rows[1]=7; rows[2]=7; rows[3]=7; rows[4]=5; break;
		case 'O': rows[0]=7; rows[1]=5; rows[2]=5; rows[3]=5; rows[4]=7; break;
		case 'P': rows[0]=7; rows[1]=5; rows[2]=7; rows[3]=4; rows[4]=4; break;
		case 'Q': rows[0]=7; rows[1]=5; rows[2]=5; rows[3]=6; rows[4]=3; break;
		case 'R': rows[0]=6; rows[1]=5; rows[2]=6; rows[3]=5; rows[4]=5; break;
		case 'S': rows[0]=7; rows[1]=4; rows[2]=7; rows[3]=1; rows[4]=7; break;
		case 'T': rows[0]=7; rows[1]=2; rows[2]=2; rows[3]=2; rows[4]=2; break;
		case 'U': rows[0]=5; rows[1]=5; rows[2]=5; rows[3]=5; rows[4]=7; break;
		case 'V': rows[0]=5; rows[1]=5; rows[2]=5; rows[3]=5; rows[4]=2; break;
		case 'W': rows[0]=5; rows[1]=5; rows[2]=7; rows[3]=7; rows[4]=5; break;
		case 'X': rows[0]=5; rows[1]=5; rows[2]=2; rows[3]=5; rows[4]=5; break;
		case 'Y': rows[0]=5; rows[1]=5; rows[2]=2; rows[3]=2; rows[4]=2; break;
		case 'Z': rows[0]=7; rows[1]=1; rows[2]=2; rows[3]=4; rows[4]=7; break;
		case ':': rows[0]=0; rows[1]=2; rows[2]=0; rows[3]=2; rows[4]=0; break;
		case '-': rows[0]=0; rows[1]=0; rows[2]=7; rows[3]=0; rows[4]=0; break;
		case '+': rows[0]=0; rows[1]=2; rows[2]=7; rows[3]=2; rows[4]=0; break;
		case '.': rows[0]=0; rows[1]=0; rows[2]=0; rows[3]=0; rows[4]=2; break;
		case '/': rows[0]=1; rows[1]=1; rows[2]=2; rows[3]=4; rows[4]=4; break;
		case '\\': rows[0]=4; rows[1]=4; rows[2]=2; rows[3]=1; rows[4]=1; break;
		case '[': rows[0]=6; rows[1]=4; rows[2]=4; rows[3]=4; rows[4]=6; break;
		case ']': rows[0]=3; rows[1]=1; rows[2]=1; rows[3]=1; rows[4]=3; break;
		case '|': rows[0]=2; rows[1]=2; rows[2]=2; rows[3]=2; rows[4]=2; break;
		case '(': rows[0]=2; rows[1]=4; rows[2]=4; rows[3]=4; rows[4]=2; break;
		case ')': rows[0]=2; rows[1]=1; rows[2]=1; rows[3]=1; rows[4]=2; break;
		case '%': rows[0]=5; rows[1]=1; rows[2]=2; rows[3]=4; rows[4]=5; break;
		default: return;
	}
	for (int r = 0; r < 5; ++r) {
		uint8_t const bits = rows[r];
		for (int c = 0; c < 3; ++c) {
			if ((bits & (1u << (2 - c))) != 0u) {
				Submit_Color_Rect(view, x + (float)c * px, y + (float)r * px, px, px, color);
			}
		}
	}
}


// Minimal translucent FPS HUD: subtle center crosshair + compact top-left status pill.
static void Submit_Fps_Hud(bgfx::ViewId view, int frame_w, int frame_h)
{
	if (frame_w < 160 || frame_h < 120) {
		return;
	}
	FpsViewState const & state = FpsCamera::State();
	if (state.ShowReticle) {
		float const cx = std::floor((float)frame_w * 0.5f);
		float const cy = std::floor((float)frame_h * 0.5f);
		float const gap = 5.0f;
		float const arm = 8.0f;
		unsigned int const shadow = Pack_Colour(0.0f, 0.0f, 0.0f, 0.45f);
		unsigned int const ink = Pack_Colour(0.92f, 0.96f, 1.0f, 0.72f);
		Submit_Color_Rect(view, cx - gap - arm - 1.0f, cy - 1.0f, arm + 2.0f, 3.0f, shadow);
		Submit_Color_Rect(view, cx + gap - 1.0f,       cy - 1.0f, arm + 2.0f, 3.0f, shadow);
		Submit_Color_Rect(view, cx - 1.0f, cy - gap - arm - 1.0f, 3.0f, arm + 2.0f, shadow);
		Submit_Color_Rect(view, cx - 1.0f, cy + gap - 1.0f,       3.0f, arm + 2.0f, shadow);
		Submit_Color_Rect(view, cx - gap - arm, cy, arm, 1.0f, ink);
		Submit_Color_Rect(view, cx + gap,       cy, arm, 1.0f, ink);
		Submit_Color_Rect(view, cx, cy - gap - arm, 1.0f, arm, ink);
		Submit_Color_Rect(view, cx, cy + gap,       1.0f, arm, ink);
	}
	if (state.StatusText[0] != '\0') {
		float const px = std::clamp(std::floor((float)frame_h / 420.0f), 2.0f, 4.0f);
		float const step = px * 4.0f;
		float const pad_x = px * 3.0f;
		float const pad_y = px * 2.5f;
		int const len = (int)std::strlen(state.StatusText);
		float const text_w = (float)len * step - px;
		float const pill_w = std::min(pad_x * 2.0f + text_w, (float)frame_w - 24.0f);
		float const pill_h = pad_y * 2.0f + px * 5.0f;
		float const x0 = 14.0f;
		float const y0 = 14.0f;
		unsigned int const bg = Pack_Colour(0.04f, 0.06f, 0.09f, 0.68f);
		unsigned int const border = (state.Mode == FpsCameraMode::UnitPov)
			? Pack_Colour(0.92f, 0.70f, 0.24f, 0.85f)
			: Pack_Colour(0.32f, 0.76f, 0.84f, 0.82f);
		unsigned int const fg = Pack_Colour(0.94f, 0.96f, 0.99f, 0.95f);

		Submit_Color_Rect(view, x0, y0, pill_w, pill_h, bg);
		Submit_Color_Rect(view, x0, y0, pill_w, 1.0f, border);
		Submit_Color_Rect(view, x0, y0 + pill_h - 1.0f, pill_w, 1.0f, border);
		Submit_Color_Rect(view, x0, y0, 1.0f, pill_h, border);
		Submit_Color_Rect(view, x0 + pill_w - 1.0f, y0, 1.0f, pill_h, border);

		float gx = x0 + pad_x;
		float const gy = y0 + pad_y;
		float const gx_max = x0 + pill_w - pad_x - px * 3.0f;
		for (int i = 0; i < len && gx <= gx_max; ++i) {
			if (state.StatusText[i] != ' ') {
				Submit_Fps_Glyph(view, state.StatusText[i], gx, gy, px, fg);
			}
			gx += step;
		}
	}
}


static void Submit_World_View(bgfx::ViewId view, OverlayPiece const * pieces, int piece_count)
{
#if OPENTS_GPU_TERRAIN
	if (piece_count <= 0) {
		return;
	}

	uint16_t tex_idx = bgfx::kInvalidHandle;
	if (!GpuTerrain_Get_World_Texture(&tex_idx, nullptr, nullptr)) {
		return;
	}

	bgfx::TextureHandle const world = (_ZoomBaseReady && bgfx::isValid(_ZoomBaseTarget))
		? bgfx::getTexture(_ZoomBaseTarget)
		: bgfx::TextureHandle{ tex_idx };
	bool const flipv = bgfx::getCaps()->originBottomLeft;
	uint64_t const state = BGFX_STATE_WRITE_RGB;
	bool const shaken = (_WorldShakeX != 0 || _WorldShakeY != 0);
	bool const clear_black = shaken && Ensure_Dim_Texture();
	uint64_t const black_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_FACTOR);
	for (int pi = 0; pi < piece_count; pi++) {
		OverlayPiece const & piece = pieces[pi];
		if (!Set_Scissor_Safe(piece.X0, piece.Y0, piece.X1, piece.Y1)) {
			continue;
		}
		if (clear_black) {
			// Fill exposed shake margins inside the unshaken tactical viewport with solid black so no magenta key leaks.
			Submit_Quad(view, _DimTexture, (float)_WorldX, (float)_WorldY, (float)_WorldW, (float)_WorldH,
				BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT, false, black_state, 0x000000FFu);
			Set_Scissor_Safe(piece.X0, piece.Y0, piece.X1, piece.Y1);
		}
		Submit_Quad(view, world, (float)(_WorldX + _WorldShakeX), (float)(_WorldY + _WorldShakeY), (float)_WorldW, (float)_WorldH,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT, flipv, state, 0);
	}

	// The interface goes on later, after the weather (Submit_World_Interface).
#else
	(void)view;
	(void)pieces;
	(void)piece_count;
#endif
}

static void Submit_Dim_Quad(bgfx::ViewId view, OverlayPiece const * pieces, int piece_count, float brightness)
{
#if OPENTS_GPU_TERRAIN
	if (piece_count <= 0 || brightness >= 0.999f || !Ensure_Dim_Texture()) {
		return;
	}
	uint32_t const level = uint32_t(std::clamp(brightness, 0.0f, 1.0f) * 255.0f + 0.5f);
	uint32_t const factor = (level << 24) | (level << 16) | (level << 8) | 0xFFu;
	uint64_t const state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_FACTOR);
	for (int pi = 0; pi < piece_count; pi++) {
		OverlayPiece const & piece = pieces[pi];
		if (!Set_Scissor_Safe(piece.X0, piece.Y0, piece.X1, piece.Y1)) {
			continue;
		}
		Submit_Quad(view, _DimTexture, (float)_WorldX, (float)_WorldY, (float)_WorldW, (float)_WorldH,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT, false, state, factor);
	}
#else
	(void)view;
	(void)pieces;
	(void)piece_count;
	(void)brightness;
#endif
}


/// <summary>
/// Creates the sky cloud texture on first use: white, with the alpha carrying the wisps (skyclouds.h Build_Wisps).
/// </summary>
static bool Ensure_Sky_Texture(void)
{
	if (bgfx::isValid(_SkyTexture)) {
		return(true);
	}
	if (_SkyTextureFailed) {
		return(false);
	}
	std::vector<unsigned char> alpha((size_t)CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE);
	SkyClouds::Build_Wisps(CloudNoise256, CLOUD_NOISE_SIZE, alpha.data());
	const bgfx::Memory * mem = bgfx::alloc(CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE * 4);
	for (int i = 0; i < CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE; i++) {
		mem->data[i * 4 + 0] = 255;
		mem->data[i * 4 + 1] = 255;
		mem->data[i * 4 + 2] = 255;
		mem->data[i * 4 + 3] = alpha[(size_t)i];
	}
	_SkyTexture = bgfx::createTexture2D(CLOUD_NOISE_SIZE, CLOUD_NOISE_SIZE, false, 1, bgfx::TextureFormat::BGRA8, BGFX_SAMPLER_NONE, mem);
	if (!bgfx::isValid(_SkyTexture)) {
		_SkyTextureFailed = true;
		DebugString("Sky clouds: texture creation failed, sky clouds disabled\n");
		return(false);
	}
	return(true);
}


/// <summary>
/// GPU world view: the sky cloud layer (skyclouds.h), one alpha-blended quad of the wisp texture over the view's
/// region, inside the map clip and the world pieces (dialogs cut out). Called by Submit_World_Interface after the
/// world's weather, glows and flashes and before the soft shroud, so the shroud covers it and every interface layer
/// (health bars, selection marks, text, markers) is drawn over it.
/// </summary>
static void Submit_Sky_Clouds(bgfx::ViewId view, OverlayPiece const * pieces, int piece_count)
{
	if (!_CloudHeld) {
		if (_SkyFreshPresents <= 0) {
			return;
		}
		_SkyFreshPresents--;
	}
	if (_SkyAlpha <= 0.002f || _SkyW <= 0 || _SkyH <= 0 || piece_count <= 0 || _OverlayBrightness <= 0.001f || !Ensure_Sky_Texture()) {
		return;
	}
	OverlayPiece sky_pieces[MAX_OVERLAY_PIECES];
	for (int pi = 0; pi < piece_count; pi++) {
		sky_pieces[pi] = pieces[pi];
	}
	int const sky_count = Clip_Pieces_To_Map(sky_pieces, piece_count);
	if (sky_count <= 0 || TransientBuf::Avail_Vertices(6, _VertexLayout) < 6) {
		return;
	}

	float const x0 = (float)_SkyX;
	float const y0 = (float)_SkyY;
	float const x1 = (float)(_SkyX + _SkyW);
	float const y1 = (float)(_SkyY + _SkyH);
	float const w = (float)_SkyW;
	float const h = (float)_SkyH;
	float const * uv = _SkyUV;
	float const u10 = uv[0] + uv[1] * w;
	float const v10 = uv[3] + uv[4] * w;
	float const u11 = uv[0] + uv[1] * w + uv[2] * h;
	float const v11 = uv[3] + uv[4] * w + uv[5] * h;
	float const u01 = uv[0] + uv[2] * h;
	float const v01 = uv[3] + uv[5] * h;
	float const b = std::clamp(_OverlayBrightness, 0.0f, 1.0f);
	unsigned int const colour = Pack_Colour(_SkyRgb[0] * b, _SkyRgb[1] * b, _SkyRgb[2] * b, std::min(_SkyAlpha, 1.0f));

	bgfx::TransientVertexBuffer buffer;
	bgfx::allocTransientVertexBuffer(&buffer, 6, _VertexLayout);
	BackendVertex * vertex = (BackendVertex *)buffer.data;
	vertex[0] = { x0, y0, uv[0], uv[3], colour };
	vertex[1] = { x1, y0, u10, v10, colour };
	vertex[2] = { x1, y1, u11, v11, colour };
	vertex[3] = { x0, y0, uv[0], uv[3], colour };
	vertex[4] = { x1, y1, u11, v11, colour };
	vertex[5] = { x0, y1, u01, v01, colour };

	uint64_t const state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);
	for (int pi = 0; pi < sky_count; pi++) {
		OverlayPiece const & piece = sky_pieces[pi];
		if (!Set_Scissor_Safe(piece.X0, piece.Y0, piece.X1, piece.Y1)) {
			continue;
		}
		bgfx::setVertexBuffer(0, &buffer);
		bgfx::setTexture(0, _TextureSampler, _SkyTexture, BGFX_SAMPLER_NONE);	// Wrap + bilinear.
		bgfx::setState(state);
		bgfx::submit(view, _Program);
	}
}


/// <summary>
/// The line round selected units (shaders/fs_unitoutline.sc) from this frame's mask: tactical pixel (tx, ty) falls on
/// (x + tx * zx, y + ty * zy) of the view, cut to the clip rectangle. The line is as wide on the screen at every zoom.
/// marked_scene: the scene with the interface's cover in its alpha, which the line then keeps off: the 1x scene, or the
/// dense one of this grid.
/// </summary>
static void Submit_Unit_Outline(bgfx::ViewId view, float x, float y, float zx, float zy, int const clip[4], uint64_t alpha_state,
	bgfx::TextureHandle marked_scene = BGFX_INVALID_HANDLE, SceneGrid const * dense_grid = nullptr)
{
	GpuSelectMask mask;
	uint16_t program_idx = bgfx::kInvalidHandle;
	if (!GpuSprite_Get_Select_Mask(mask) || !GpuPost_Get_Unit_Outline_Program(&program_idx) || !(zx > 0.0f) || !(zy > 0.0f)) {
		return;
	}
	uint32_t const count = uint32_t(mask.TileCount) * 6u;
	int sx = 0, sy = 0, sw = 0, sh = 0;
	if (TransientBuf::Avail_Vertices(count, _VertexLayout) < count || !Clamp_NonNegative_Scissor(clip[0], clip[1], clip[2], clip[3], sx, sy, sw, sh)) {
		return;
	}
	if (!bgfx::isValid(_UnitOutlineUniform)) {
		_UnitOutlineUniform = bgfx::createUniform("u_unitOutline", bgfx::UniformType::Vec4, 4);
		_UiCoverSampler = bgfx::createUniform("s_uiCover", bgfx::UniformType::Sampler);
	}
	bgfx::TransientVertexBuffer buffer;
	bgfx::allocTransientVertexBuffer(&buffer, count, _VertexLayout);
	BackendVertex * v = (BackendVertex *)buffer.data;
	bool const flipv = bgfx::getCaps()->originBottomLeft;
	for (int i = 0; i < mask.TileCount; ++i) {
		int32_t const * t = mask.Tiles[i].Box;
		auto const corner = [&](int32_t tx, int32_t ty) {
			float const tv = float(ty) / float(mask.TactH);
			return BackendVertex{ x + float(tx) * zx, y + float(ty) * zy, float(tx) / float(mask.TactW), flipv ? 1.0f - tv : tv, 0xFFFFFFFFu };
		};
		*v++ = corner(t[0], t[1]);
		*v++ = corner(t[2], t[1]);
		*v++ = corner(t[2], t[3]);
		*v++ = corner(t[0], t[1]);
		*v++ = corner(t[2], t[3]);
		*v++ = corner(t[0], t[3]);
	}
	// Six mask texels is as far as the shader looks.
	float const texels = float(mask.Scale) / zx;
	float const size = std::clamp(float(_FrameHeight) / 1080.0f, 1.0f, 2.0f);
	float const fit = std::min(1.0f, 5.5f / ((UNIT_LINE_PX + UNIT_LINE_EDGE_PX) * size * texels + 0.5f * texels));
	bool const keep_off = bgfx::isValid(marked_scene);
	float const fw = float(_FrameWidth), fh = float(_FrameHeight);
	float const scene_x = float(_WorldX + _WorldShakeX) / fw, scene_y = float(_WorldY + _WorldShakeY) / fh, scene_h = float(mask.TactH) / fh;
	float cover[4] = { float(mask.TactW) / fw, scene_h, scene_x, flipv ? 1.0f - scene_y - scene_h : scene_y };
	if (dense_grid != nullptr) {
		float const across = float(dense_grid->Density) / float(_DenseW), down = float(dense_grid->Density) / float(_DenseH);
		cover[0] = float(mask.TactW) * across;
		cover[1] = float(mask.TactH) * down;
		cover[2] = float(_WorldX + _WorldShakeX - dense_grid->X) * across;
		cover[3] = float(_WorldY + _WorldShakeY - dense_grid->Y) * down;
	}
	float const params[16] = {
		float(mask.TactW * mask.Scale), float(mask.TactH * mask.Scale), UNIT_LINE_PX * size * texels * fit, UNIT_LINE_EDGE_PX * size * texels * fit,
		texels, UNIT_LINE_EDGE_ALPHA, 1.0f, keep_off ? 1.0f : 0.0f,
		float(mask.Scale), 0.0f, 0.0f, 0.0f,
		cover[0], cover[1], cover[2], cover[3]
	};
	bgfx::setUniform(_UnitOutlineUniform, params, 4);
	bgfx::setVertexBuffer(0, &buffer);
	uint32_t const point = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT;
	bgfx::setTexture(0, _TextureSampler, bgfx::TextureHandle{ mask.Texture }, point);
	bgfx::setTexture(1, _UiCoverSampler, keep_off ? marked_scene : bgfx::TextureHandle{ mask.Texture }, point);
	bgfx::setScissor(uint16_t(sx), uint16_t(sy), uint16_t(sw), uint16_t(sh));
	bgfx::setState(BGFX_STATE_WRITE_RGB | alpha_state | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
	bgfx::submit(view, bgfx::ProgramHandle{ program_idx });
}


#if OPENTS_GPU_TERRAIN && __has_include("shaders/generated/dxil/fs_vfxwall.sc.bin.h")
#define OPENTS_VFX_DEMO 1
extern bgfx::FrameBufferHandle GpuTerrain_Create_Reveal_Target(bgfx::TextureHandle colour, int w, int h);
#include "vfxdemo.h"
#include "shaders/generated/dxbc/vs_glow.sc.bin.h"
#include "shaders/generated/dxil/vs_glow.sc.bin.h"
#include "shaders/generated/spirv/vs_glow.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxdemo.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxdemo.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxdemo.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxplume.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxplume.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxplume.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxjets.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxjets.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxjets.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxwall.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxwall.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxwall.sc.bin.h"

#if __has_include("shaders/generated/dxil/fs_vfxchem_vel.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxchem_curldiv.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxchem_pres.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxchem_proj.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxchem_den.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxchem_light.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxchem_draw.sc.bin.h")
#define OPENTS_VFX_CHEM 1
#include "shaders/generated/dxbc/fs_vfxchem_vel.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxchem_vel.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxchem_vel.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxchem_curldiv.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxchem_curldiv.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxchem_curldiv.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxchem_pres.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxchem_pres.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxchem_pres.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxchem_proj.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxchem_proj.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxchem_proj.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxchem_den.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxchem_den.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxchem_den.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxchem_light.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxchem_light.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxchem_light.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxchem_draw.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxchem_draw.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxchem_draw.sc.bin.h"
#endif

#if __has_include("shaders/generated/dxil/fs_vfxrain_sheets.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxrain_drops.sc.bin.h")
#define OPENTS_VFX_RAIN 1
#include "shaders/generated/dxbc/fs_vfxrain_sheets.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxrain_sheets.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxrain_sheets.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxrain_drops.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxrain_drops.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxrain_drops.sc.bin.h"
#endif

#if __has_include("shaders/generated/dxil/fs_vfxwater_copy.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxwater_surf.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxwater_falls.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxwater_sim_adv.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxwater_sim_div.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxwater_sim_pres.sc.bin.h") \
	&& __has_include("shaders/generated/dxil/fs_vfxwater_sim_proj.sc.bin.h")
#define OPENTS_VFX_WATER 1
#include "shaders/generated/dxbc/fs_vfxwater_copy.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxwater_copy.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxwater_copy.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxwater_surf.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxwater_surf.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxwater_surf.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxwater_falls.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxwater_falls.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxwater_falls.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxwater_sim_adv.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxwater_sim_adv.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxwater_sim_adv.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxwater_sim_div.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxwater_sim_div.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxwater_sim_div.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxwater_sim_pres.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxwater_sim_pres.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxwater_sim_pres.sc.bin.h"
#include "shaders/generated/dxbc/fs_vfxwater_sim_proj.sc.bin.h"
#include "shaders/generated/dxil/fs_vfxwater_sim_proj.sc.bin.h"
#include "shaders/generated/spirv/fs_vfxwater_sim_proj.sc.bin.h"
#endif

namespace VfxDemo {

struct Vertex {
	float X, Y, U, V;
	Sample Event;
	float Seed, Material, Spare, Alpha;
};

struct Resources {
	bgfx::FrameBufferHandle Relief = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle Empty = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle CoverSampler = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle CoverView = BGFX_INVALID_HANDLE;
	int W=0, H=0;
	bool Fresh=false;
	bgfx::ProgramHandle Programs[4] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	bgfx::TextureHandle Field = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle Depth = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle Surface = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle Sampler = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle Clock = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle Hits = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle Strike = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle Sky = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle Low = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle Mid = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle High = BGFX_INVALID_HANDLE;
	bgfx::VertexLayout Layout;
	bool Attempted = false;
	bool Ready = false;
};
static Resources Gpu;

static bool Supported_Renderer(bgfx::RendererType::Enum rt)
{
	return rt == bgfx::RendererType::Direct3D11
		|| rt == bgfx::RendererType::Direct3D12
		|| rt == bgfx::RendererType::Vulkan;
}

template <size_t NIl, size_t NBc, size_t NSpv>
static bgfx::ShaderHandle Load_Shader(uint8_t const (&dxil)[NIl], uint8_t const (&dxbc)[NBc], uint8_t const (&spv)[NSpv])
{
	switch (bgfx::getRendererType()) {
		case bgfx::RendererType::Direct3D12: return bgfx::createShader(bgfx::makeRef(dxil, uint32_t(NIl)));
		case bgfx::RendererType::Direct3D11: return bgfx::createShader(bgfx::makeRef(dxbc, uint32_t(NBc)));
		case bgfx::RendererType::Vulkan:     return bgfx::createShader(bgfx::makeRef(spv, uint32_t(NSpv)));
		default:                             return bgfx::ShaderHandle{ bgfx::kInvalidHandle };
	}
}

template <size_t NIl, size_t NBc, size_t NSpv>
static bgfx::ProgramHandle Create_Program(uint8_t const (&dxil)[NIl], uint8_t const (&dxbc)[NBc], uint8_t const (&spv)[NSpv])
{
	auto vs = Load_Shader(vs_glow_dxil, vs_glow_dxbc, vs_glow_spv);
	auto fs = Load_Shader(dxil, dxbc, spv);
	if (bgfx::isValid(vs) && bgfx::isValid(fs)) return bgfx::createProgram(vs, fs, true);
	if (bgfx::isValid(vs)) bgfx::destroy(vs);
	if (bgfx::isValid(fs)) bgfx::destroy(fs);
	return bgfx::ProgramHandle{ bgfx::kInvalidHandle };
}

#if defined(OPENTS_VFX_CHEM)
static_assert(ChemFluid::VIEWS_PER_STEP == 16, "ChemFluid expects 16 views per step");
static_assert(ChemFluid::TOTAL_VIEWS == CHEM_FLUID_VIEWS, "ChemFluid view count must match CHEM_FLUID_VIEWS");
static_assert(ChemFluid::MAX_STEPS_FRAME * ChemFluid::VIEWS_PER_STEP <= CHEM_FLUID_VIEWS, "max chem steps must fit in CHEM_FLUID_VIEWS");
static_assert(ChemFluid::MAX_DOMAINS * ChemFluid::DOM_W == ChemFluid::ATLAS_W, "chem domain widths must fill ATLAS_W");
static_assert(ChemFluid::DOM_H == ChemFluid::ATLAS_H, "chem domain height must match ATLAS_H");
static_assert(ChemFluid::MAX_SOURCES == 16, "u_chemSrc* uniforms hold 16 sources");

struct ChemResources {
	bgfx::ProgramHandle Programs[7] = {
		BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE,
		BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE
	};
	bgfx::UniformHandle UGrid = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UAtlas = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UStep = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UShift = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UWind = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle USun = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UColor = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UShade = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UCam = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UCam2 = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle USrcPos = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle USrcVel = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle USrcMeta = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle Samplers[6] = {
		BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE,
		BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE
	};
	bgfx::TextureHandle VelTex[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	bgfx::FrameBufferHandle VelFb[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	bgfx::TextureHandle DenTex[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	bgfx::FrameBufferHandle DenFb[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	bgfx::TextureHandle DenTmpTex = BGFX_INVALID_HANDLE;
	bgfx::FrameBufferHandle DenTmpFb = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle DivCurlTex = BGFX_INVALID_HANDLE;
	bgfx::FrameBufferHandle DivCurlFb = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle PresTex[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	bgfx::FrameBufferHandle PresFb[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	bgfx::TextureHandle LightTex = BGFX_INVALID_HANDLE;
	bgfx::FrameBufferHandle LightFb = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle SolidTex = BGFX_INVALID_HANDLE;
	int VelIdx = 0;
	int DenIdx = 0;
	int IdleFrames = 0;
	double LastTime = -1.0;
	double Accumulator = 0.0;
	uint32_t UploadedSolidVersion[ChemFluid::MAX_DOMAINS] = {};
	bool UploadedSolidValid[ChemFluid::MAX_DOMAINS] = {};
	bool Attempted = false;
	bool Ready = false;
	bool TargetsReady = false;
	bool NeedsClear = false;
	bool HasStepped = false;
};
static ChemResources Chem;

static constexpr uint32_t CHEM_SAMPLER_LIN = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
static constexpr uint32_t CHEM_SAMPLER_PT  = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
static constexpr int CHEM_IDLE_RELEASE_FRAMES = 900;

static void Destroy_Chem_Rt(bgfx::TextureHandle & tex, bgfx::FrameBufferHandle & fb)
{
	if (bgfx::isValid(fb)) {
		bgfx::destroy(fb);
		fb = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(tex)) {
		bgfx::destroy(tex);
		tex = BGFX_INVALID_HANDLE;
	}
}

static bool Create_Chem_Rt(bgfx::TextureHandle & tex, bgfx::FrameBufferHandle & fb, bgfx::TextureFormat::Enum fmt)
{
	tex = bgfx::createTexture2D(
		uint16_t(ChemFluid::ATLAS_W), uint16_t(ChemFluid::ATLAS_H),
		false, 1, fmt, BGFX_TEXTURE_RT | CHEM_SAMPLER_LIN);
	if (!bgfx::isValid(tex)) return false;
	fb = bgfx::createFrameBuffer(1, &tex, false);
	if (!bgfx::isValid(fb)) {
		bgfx::destroy(tex);
		tex = BGFX_INVALID_HANDLE;
		return false;
	}
	return true;
}

static void Release_Chem_Targets()
{
	Destroy_Chem_Rt(Chem.VelTex[0], Chem.VelFb[0]);
	Destroy_Chem_Rt(Chem.VelTex[1], Chem.VelFb[1]);
	Destroy_Chem_Rt(Chem.DenTex[0], Chem.DenFb[0]);
	Destroy_Chem_Rt(Chem.DenTex[1], Chem.DenFb[1]);
	Destroy_Chem_Rt(Chem.DenTmpTex, Chem.DenTmpFb);
	Destroy_Chem_Rt(Chem.DivCurlTex, Chem.DivCurlFb);
	Destroy_Chem_Rt(Chem.PresTex[0], Chem.PresFb[0]);
	Destroy_Chem_Rt(Chem.PresTex[1], Chem.PresFb[1]);
	Destroy_Chem_Rt(Chem.LightTex, Chem.LightFb);
	if (bgfx::isValid(Chem.SolidTex)) {
		bgfx::destroy(Chem.SolidTex);
		Chem.SolidTex = BGFX_INVALID_HANDLE;
	}
	Chem.VelIdx = 0;
	Chem.DenIdx = 0;
	Chem.IdleFrames = 0;
	Chem.LastTime = -1.0;
	Chem.Accumulator = 0.0;
	for (int i = 0; i < ChemFluid::MAX_DOMAINS; ++i) {
		Chem.UploadedSolidVersion[i] = 0;
		Chem.UploadedSolidValid[i] = false;
	}
	Chem.TargetsReady = false;
	Chem.NeedsClear = false;
	Chem.HasStepped = false;
}

static void Release_Chem()
{
	Release_Chem_Targets();
	if (!Chem.Attempted) return;
	for (auto program : Chem.Programs) if (bgfx::isValid(program)) bgfx::destroy(program);
	for (auto handle : {
		Chem.UGrid, Chem.UAtlas, Chem.UStep, Chem.UShift, Chem.UWind, Chem.USun,
		Chem.UColor, Chem.UShade, Chem.UCam, Chem.UCam2, Chem.USrcPos, Chem.USrcVel, Chem.USrcMeta
	}) {
		if (bgfx::isValid(handle)) bgfx::destroy(handle);
	}
	for (auto sampler : Chem.Samplers) if (bgfx::isValid(sampler)) bgfx::destroy(sampler);
	Chem = {};
}

static bool Ensure_Chem_Programs()
{
	if (Chem.Attempted) return Chem.Ready;
	Chem.Attempted = true;
	if (!Supported_Renderer(bgfx::getRendererType())) return false;
	auto const * formats = bgfx::getCaps()->formats;
	if ((formats[bgfx::TextureFormat::RGBA16F] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) == 0) return false;
	Chem.Programs[0] = Create_Program(fs_vfxchem_vel_dxil, fs_vfxchem_vel_dxbc, fs_vfxchem_vel_spv);
	Chem.Programs[1] = Create_Program(fs_vfxchem_curldiv_dxil, fs_vfxchem_curldiv_dxbc, fs_vfxchem_curldiv_spv);
	Chem.Programs[2] = Create_Program(fs_vfxchem_pres_dxil, fs_vfxchem_pres_dxbc, fs_vfxchem_pres_spv);
	Chem.Programs[3] = Create_Program(fs_vfxchem_proj_dxil, fs_vfxchem_proj_dxbc, fs_vfxchem_proj_spv);
	Chem.Programs[4] = Create_Program(fs_vfxchem_den_dxil, fs_vfxchem_den_dxbc, fs_vfxchem_den_spv);
	Chem.Programs[5] = Create_Program(fs_vfxchem_light_dxil, fs_vfxchem_light_dxbc, fs_vfxchem_light_spv);
	Chem.Programs[6] = Create_Program(fs_vfxchem_draw_dxil, fs_vfxchem_draw_dxbc, fs_vfxchem_draw_spv);
	for (auto p : Chem.Programs) if (!bgfx::isValid(p)) return false;
	Chem.UGrid = bgfx::createUniform("u_chemGrid", bgfx::UniformType::Vec4);
	Chem.UAtlas = bgfx::createUniform("u_chemAtlas", bgfx::UniformType::Vec4);
	Chem.UStep = bgfx::createUniform("u_chemStep", bgfx::UniformType::Vec4);
	Chem.UShift = bgfx::createUniform("u_chemShift", bgfx::UniformType::Vec4);
	Chem.UWind = bgfx::createUniform("u_chemWind", bgfx::UniformType::Vec4);
	Chem.USun = bgfx::createUniform("u_chemSun", bgfx::UniformType::Vec4);
	Chem.UColor = bgfx::createUniform("u_chemColor", bgfx::UniformType::Vec4);
	Chem.UShade = bgfx::createUniform("u_chemShade", bgfx::UniformType::Vec4);
	Chem.UCam = bgfx::createUniform("u_chemCam", bgfx::UniformType::Vec4);
	Chem.UCam2 = bgfx::createUniform("u_chemCam2", bgfx::UniformType::Vec4);
	Chem.USrcPos = bgfx::createUniform("u_chemSrcPos", bgfx::UniformType::Vec4, ChemFluid::MAX_SOURCES);
	Chem.USrcVel = bgfx::createUniform("u_chemSrcVel", bgfx::UniformType::Vec4, ChemFluid::MAX_SOURCES);
	Chem.USrcMeta = bgfx::createUniform("u_chemSrcMeta", bgfx::UniformType::Vec4, ChemFluid::MAX_SOURCES);
	Chem.Samplers[0] = bgfx::createUniform("s_chemTex0", bgfx::UniformType::Sampler);
	Chem.Samplers[1] = bgfx::createUniform("s_chemTex1", bgfx::UniformType::Sampler);
	Chem.Samplers[2] = bgfx::createUniform("s_chemTex2", bgfx::UniformType::Sampler);
	Chem.Samplers[3] = bgfx::createUniform("s_chemTex3", bgfx::UniformType::Sampler);
	Chem.Samplers[4] = bgfx::createUniform("s_chemTex4", bgfx::UniformType::Sampler);
	Chem.Samplers[5] = bgfx::createUniform("s_chemTex5", bgfx::UniformType::Sampler);
	for (auto u : {
		Chem.UGrid, Chem.UAtlas, Chem.UStep, Chem.UShift, Chem.UWind, Chem.USun,
		Chem.UColor, Chem.UShade, Chem.UCam, Chem.UCam2, Chem.USrcPos, Chem.USrcVel, Chem.USrcMeta
	}) {
		if (!bgfx::isValid(u)) return false;
	}
	for (auto s : Chem.Samplers) if (!bgfx::isValid(s)) return false;
	Chem.Ready = true;
	DebugString("[VFX22] ChemFluid programs ready (%dx%d atlas)\n", ChemFluid::ATLAS_W, ChemFluid::ATLAS_H);
	return true;
}

static bool Ensure_Chem_Targets()
{
	if (Chem.TargetsReady) return true;
	if (!Ensure_Chem_Programs()) return false;
	auto const * formats = bgfx::getCaps()->formats;
	if ((formats[bgfx::TextureFormat::RGBA16F] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) == 0) return false;
	bgfx::TextureFormat::Enum const pres_fmt =
		(formats[bgfx::TextureFormat::R16F] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER)
			? bgfx::TextureFormat::R16F
			: bgfx::TextureFormat::RGBA16F;
	bgfx::TextureFormat::Enum const light_fmt =
		(formats[bgfx::TextureFormat::RG8] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER)
			? bgfx::TextureFormat::RG8
			: bgfx::TextureFormat::RGBA8;
	uint32_t const solid_bytes = uint32_t(ChemFluid::ATLAS_W) * uint32_t(ChemFluid::ATLAS_H) * 4u;
	auto const * solid_init = bgfx::alloc(solid_bytes);
	std::memset(solid_init->data, 0, solid_bytes);
	Chem.SolidTex = bgfx::createTexture2D(
		uint16_t(ChemFluid::ATLAS_W), uint16_t(ChemFluid::ATLAS_H),
		false, 1, bgfx::TextureFormat::RGBA8, CHEM_SAMPLER_PT, solid_init);
	bool const ok = bgfx::isValid(Chem.SolidTex)
		&& Create_Chem_Rt(Chem.VelTex[0], Chem.VelFb[0], bgfx::TextureFormat::RGBA16F)
		&& Create_Chem_Rt(Chem.VelTex[1], Chem.VelFb[1], bgfx::TextureFormat::RGBA16F)
		&& Create_Chem_Rt(Chem.DenTex[0], Chem.DenFb[0], bgfx::TextureFormat::RGBA16F)
		&& Create_Chem_Rt(Chem.DenTex[1], Chem.DenFb[1], bgfx::TextureFormat::RGBA16F)
		&& Create_Chem_Rt(Chem.DenTmpTex, Chem.DenTmpFb, bgfx::TextureFormat::RGBA16F)
		&& Create_Chem_Rt(Chem.DivCurlTex, Chem.DivCurlFb, bgfx::TextureFormat::RGBA16F)
		&& Create_Chem_Rt(Chem.PresTex[0], Chem.PresFb[0], pres_fmt)
		&& Create_Chem_Rt(Chem.PresTex[1], Chem.PresFb[1], pres_fmt)
		&& Create_Chem_Rt(Chem.LightTex, Chem.LightFb, light_fmt);
	if (!ok) {
		Release_Chem_Targets();
		return false;
	}
	Chem.TargetsReady = true;
	Chem.NeedsClear = true;
	Chem.HasStepped = false;
	DebugString("[VFX22] ChemFluid targets allocated (%dx%d, pres=%s, light=%s)\n",
		ChemFluid::ATLAS_W, ChemFluid::ATLAS_H,
		pres_fmt == bgfx::TextureFormat::R16F ? "R16F" : "RGBA16F",
		light_fmt == bgfx::TextureFormat::RG8 ? "RG8" : "RGBA8");
	return true;
}

static void Tick_Chem_Idle()
{
	if (!Chem.TargetsReady) return;
	if (++Chem.IdleFrames > CHEM_IDLE_RELEASE_FRAMES) {
		DebugString("[VFX22] ChemFluid idle release after %d frames\n", Chem.IdleFrames);
		Release_Chem_Targets();
	}
}

static float Submit_Chem_Sim(ChemFrame & frame)
{
	Chem.IdleFrames = 0;
	if (!Ensure_Chem_Targets()) return 0.0f;

	constexpr size_t DOM_SOLID_BYTES = size_t(ChemFluid::DOM_W) * size_t(ChemFluid::DOM_H) * 4u;
	bool any_reset = false;
	for (int slot = 0; slot < ChemFluid::MAX_DOMAINS; ++slot) {
		ChemDomain const & dom = frame.Domains[slot];
		if (!dom.Active) continue;
		if (dom.ResetFluid) any_reset = true;
		if ((!Chem.UploadedSolidValid[slot] || dom.SolidVersion != Chem.UploadedSolidVersion[slot])
			&& dom.SolidRGBA.size() == DOM_SOLID_BYTES) {
			bgfx::updateTexture2D(
				Chem.SolidTex, 0, 0,
				uint16_t(slot * ChemFluid::DOM_W), 0,
				uint16_t(ChemFluid::DOM_W), uint16_t(ChemFluid::DOM_H),
				bgfx::copy(dom.SolidRGBA.data(), uint32_t(DOM_SOLID_BYTES)));
			Chem.UploadedSolidVersion[slot] = dom.SolidVersion;
			Chem.UploadedSolidValid[slot] = true;
		}
	}

	double const dt_d = 1.0 / double(ChemFluid::STEPS_PER_SEC);
	float const dt = float(dt_d);
	if (Chem.LastTime < 0.0 || frame.GameSeconds < Chem.LastTime || frame.GameSeconds - Chem.LastTime > 2.0) {
		Chem.LastTime = frame.GameSeconds;
		Chem.Accumulator = dt_d;
	} else {
		Chem.Accumulator += (frame.GameSeconds - Chem.LastTime);
		Chem.LastTime = frame.GameSeconds;
	}
	if (any_reset && Chem.Accumulator < dt_d) {
		Chem.Accumulator = dt_d;
	}
	int steps = 0;
	while (Chem.Accumulator >= dt_d && steps < ChemFluid::MAX_STEPS_FRAME) {
		Chem.Accumulator -= dt_d;
		++steps;
	}
	if (Chem.Accumulator > dt_d * 2.0) {
		Chem.Accumulator = dt_d * 2.0;
	}
	float const frac = float(std::clamp(Chem.Accumulator / dt_d, 0.0, 1.0));
	if (steps == 0) return frac;

	bgfx::TransientVertexBuffer slot_vb[ChemFluid::MAX_DOMAINS];
	bool slot_ready[ChemFluid::MAX_DOMAINS] = {};
	for (int slot = 0; slot < ChemFluid::MAX_DOMAINS; ++slot) {
		if (!frame.Domains[slot].Active) continue;
		if (TransientBuf::Avail_Vertices(6u, Gpu.Layout) < 6u) return frac;
		bgfx::allocTransientVertexBuffer(&slot_vb[slot], 6u, Gpu.Layout);
		auto * v = reinterpret_cast<Vertex *>(slot_vb[slot].data);
		float const x0 = float(slot * ChemFluid::DOM_W);
		float const x1 = float((slot + 1) * ChemFluid::DOM_W);
		float const y0 = 0.0f;
		float const y1 = float(ChemFluid::DOM_H);
		Sample const tag = { float(slot), 0.0f, 0.0f, 0.0f };
		v[0] = { x0, y0, x0, y0, tag, 0.0f, 0.0f, 0.0f, 1.0f };
		v[1] = { x1, y0, x1, y0, tag, 0.0f, 0.0f, 0.0f, 1.0f };
		v[2] = { x1, y1, x1, y1, tag, 0.0f, 0.0f, 0.0f, 1.0f };
		v[3] = v[0];
		v[4] = v[2];
		v[5] = { x0, y1, x0, y1, tag, 0.0f, 0.0f, 0.0f, 1.0f };
		slot_ready[slot] = true;
	}

	int view_offset = 0;
	if (Chem.NeedsClear) {
		bgfx::FrameBufferHandle const clear_fbs[9] = {
			Chem.VelFb[0], Chem.VelFb[1],
			Chem.DenFb[0], Chem.DenFb[1],
			Chem.DenTmpFb, Chem.DivCurlFb,
			Chem.PresFb[0], Chem.PresFb[1],
			Chem.LightFb
		};
		for (int i = 0; i < 9; ++i) {
			bgfx::ViewId const cv = bgfx::ViewId(VIEW_CHEM_FLUID0 + i);
			bgfx::setViewFrameBuffer(cv, clear_fbs[i]);
			bgfx::setViewRect(cv, 0, 0, uint16_t(ChemFluid::ATLAS_W), uint16_t(ChemFluid::ATLAS_H));
			bgfx::setViewClear(cv, BGFX_CLEAR_COLOR, 0x00000000u);
			bgfx::setViewMode(cv, bgfx::ViewMode::Sequential);
			bgfx::touch(cv);
		}
		Chem.NeedsClear = false;
		view_offset = 9;
		steps = 1;
	}

	float sim_proj[16];
	bx::mtxOrtho(sim_proj, 0.0f, float(ChemFluid::ATLAS_W), float(ChemFluid::ATLAS_H), 0.0f, -1.0f, 1.0f, 0.0f, bgfx::getCaps()->homogeneousDepth);

	float const u_grid[4] = { float(ChemFluid::NX), float(ChemFluid::NY), float(ChemFluid::NZ), 1.0f / float(ChemFluid::ATLAS_W) };
	float const u_wind[4] = { frame.WindX, frame.WindY, frame.WindSpeed, frame.WindStorm };
	float const u_sun[4] = { frame.SunX, frame.SunY, frame.SunZ, frame.NightDarkness };
	float const shade_luma = 0.299f * frame.ShadeR + 0.587f * frame.ShadeG + 0.114f * frame.ShadeB;
	float const u_color[4] = { frame.BaseR, frame.BaseG, frame.BaseB, shade_luma };
	uint64_t const sim_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A;

	float src_pos[ChemFluid::MAX_DOMAINS][ChemFluid::MAX_SOURCES][4] = {};
	float src_vel[ChemFluid::MAX_DOMAINS][ChemFluid::MAX_SOURCES][4] = {};
	float src_meta[ChemFluid::MAX_DOMAINS][ChemFluid::MAX_SOURCES][4] = {};
	int src_count[ChemFluid::MAX_DOMAINS] = {};
	for (int slot = 0; slot < ChemFluid::MAX_DOMAINS; ++slot) {
		if (!slot_ready[slot]) continue;
		ChemDomain const & dom = frame.Domains[slot];
		int const count = std::clamp(dom.SourceCount, 0, ChemFluid::MAX_SOURCES);
		src_count[slot] = count;
		for (int i = 0; i < count; ++i) {
			ChemSource const & src = dom.Sources[i];
			src_pos[slot][i][0] = src.Vx;
			src_pos[slot][i][1] = src.Vy;
			src_pos[slot][i][2] = src.Vz;
			src_pos[slot][i][3] = src.Active ? src.Strength : 0.0f;
			src_vel[slot][i][0] = src.VelX;
			src_vel[slot][i][1] = src.VelY;
			src_vel[slot][i][2] = src.VelZ;
			src_vel[slot][i][3] = src.Heat;
			src_meta[slot][i][0] = src.AgeSec;
			src_meta[slot][i][1] = src.LifeLeft;
			src_meta[slot][i][2] = src.Updraft;
			src_meta[slot][i][3] = src.Seed;
		}
	}

	auto bind_view = [&](bgfx::ViewId v, bgfx::FrameBufferHandle fb) {
		bgfx::setViewFrameBuffer(v, fb);
		bgfx::setViewRect(v, 0, 0, uint16_t(ChemFluid::ATLAS_W), uint16_t(ChemFluid::ATLAS_H));
		bgfx::setViewClear(v, BGFX_CLEAR_NONE);
		bgfx::setViewTransform(v, nullptr, sim_proj);
		bgfx::setViewMode(v, bgfx::ViewMode::Sequential);
	};

	auto submit_slot = [&](bgfx::ViewId v, int prog_idx, int s, int slot, float mode_flag,
		bgfx::TextureHandle tex0, uint32_t fl0,
		bgfx::TextureHandle tex1, uint32_t fl1,
		bgfx::TextureHandle tex2, uint32_t fl2,
		bgfx::TextureHandle tex3, uint32_t fl3) {
		ChemDomain const & dom = frame.Domains[slot];
		float const u_atlas[4] = { float(ChemFluid::TILES_X), float(ChemFluid::TILES_Y), 1.0f / float(ChemFluid::ATLAS_H), float(slot) };
		float const u_step[4] = { dt, frac, float(frame.GameSeconds), mode_flag };
		float const u_shift[4] = {
			float(s == 0 ? dom.ShiftVx : 0),
			float(s == 0 ? dom.ShiftVy : 0),
			float(s == 0 ? dom.ShiftVz : 0),
			(s == 0 && dom.ResetFluid) ? 1.0f : 0.0f
		};
		float const u_shade[4] = { frame.ShadeR, frame.ShadeG, frame.ShadeB, float(src_count[slot]) };
		bgfx::setScissor(uint16_t(slot * ChemFluid::DOM_W), 0, uint16_t(ChemFluid::DOM_W), uint16_t(ChemFluid::DOM_H));
		bgfx::setVertexBuffer(0, &slot_vb[slot]);
		bgfx::setUniform(Chem.UGrid, u_grid);
		bgfx::setUniform(Chem.UAtlas, u_atlas);
		bgfx::setUniform(Chem.UStep, u_step);
		bgfx::setUniform(Chem.UShift, u_shift);
		bgfx::setUniform(Chem.UWind, u_wind);
		bgfx::setUniform(Chem.USun, u_sun);
		bgfx::setUniform(Chem.UColor, u_color);
		bgfx::setUniform(Chem.UShade, u_shade);
		bgfx::setUniform(Chem.USrcPos, src_pos[slot], ChemFluid::MAX_SOURCES);
		bgfx::setUniform(Chem.USrcVel, src_vel[slot], ChemFluid::MAX_SOURCES);
		bgfx::setUniform(Chem.USrcMeta, src_meta[slot], ChemFluid::MAX_SOURCES);
		if (bgfx::isValid(tex0)) bgfx::setTexture(0, Chem.Samplers[0], tex0, fl0);
		if (bgfx::isValid(tex1)) bgfx::setTexture(1, Chem.Samplers[1], tex1, fl1);
		if (bgfx::isValid(tex2)) bgfx::setTexture(2, Chem.Samplers[2], tex2, fl2);
		if (bgfx::isValid(tex3)) bgfx::setTexture(3, Chem.Samplers[3], tex3, fl3);
		bgfx::setState(sim_state);
		bgfx::submit(v, Chem.Programs[prog_idx]);
	};

	int curV = Chem.VelIdx;
	int curD = Chem.DenIdx;
	for (int s = 0; s < steps; ++s) {
		int const nextV = curV ^ 1;
		int const nextD = curD ^ 1;
		bgfx::ViewId const base_view = bgfx::ViewId(VIEW_CHEM_FLUID0 + view_offset + s * ChemFluid::VIEWS_PER_STEP);

		// Pass 0: Vel advection + buoyancy/wind/vorticity/injection.
		bgfx::ViewId v = base_view;
		bind_view(v, Chem.VelFb[nextV]);
		for (int slot = 0; slot < ChemFluid::MAX_DOMAINS; ++slot) {
			if (!slot_ready[slot]) continue;
			submit_slot(v, 0, s, slot, 0.0f,
				Chem.VelTex[curV], CHEM_SAMPLER_LIN,
				Chem.DenTex[curD], CHEM_SAMPLER_LIN,
				Chem.DivCurlTex, CHEM_SAMPLER_PT,
				Chem.SolidTex, CHEM_SAMPLER_PT);
		}

		// Pass 1: Curl + divergence.
		v = bgfx::ViewId(base_view + 1);
		bind_view(v, Chem.DivCurlFb);
		for (int slot = 0; slot < ChemFluid::MAX_DOMAINS; ++slot) {
			if (!slot_ready[slot]) continue;
			submit_slot(v, 1, s, slot, 0.0f,
				Chem.VelTex[nextV], CHEM_SAMPLER_PT,
				BGFX_INVALID_HANDLE, 0,
				BGFX_INVALID_HANDLE, 0,
				Chem.SolidTex, CHEM_SAMPLER_PT);
		}

		// Passes 2..11: 10 Jacobi pressure iterations (result lands in PresTex[0]).
		int presCur = 0;
		int presNext = 1;
		for (int iter = 0; iter < 10; ++iter) {
			v = bgfx::ViewId(base_view + 2 + iter);
			bind_view(v, Chem.PresFb[presNext]);
			float const warm = iter == 0 ? 0.85f : 1.0f;
			for (int slot = 0; slot < ChemFluid::MAX_DOMAINS; ++slot) {
				if (!slot_ready[slot]) continue;
				submit_slot(v, 2, s, slot, warm,
					Chem.PresTex[presCur], CHEM_SAMPLER_PT,
					Chem.DivCurlTex, CHEM_SAMPLER_PT,
					BGFX_INVALID_HANDLE, 0,
					Chem.SolidTex, CHEM_SAMPLER_PT);
			}
			std::swap(presCur, presNext);
		}

		// Pass 12: Pressure gradient projection back into VelFb[curV].
		v = bgfx::ViewId(base_view + 12);
		bind_view(v, Chem.VelFb[curV]);
		for (int slot = 0; slot < ChemFluid::MAX_DOMAINS; ++slot) {
			if (!slot_ready[slot]) continue;
			submit_slot(v, 3, s, slot, 0.0f,
				Chem.VelTex[nextV], CHEM_SAMPLER_PT,
				Chem.PresTex[0], CHEM_SAMPLER_PT,
				BGFX_INVALID_HANDLE, 0,
				Chem.SolidTex, CHEM_SAMPLER_PT);
		}

		// Pass 13: Density forward BFECC advection into DenTmpFb.
		v = bgfx::ViewId(base_view + 13);
		bind_view(v, Chem.DenTmpFb);
		for (int slot = 0; slot < ChemFluid::MAX_DOMAINS; ++slot) {
			if (!slot_ready[slot]) continue;
			submit_slot(v, 4, s, slot, 0.0f,
				Chem.DenTex[curD], CHEM_SAMPLER_LIN,
				Chem.DenTex[curD], CHEM_SAMPLER_LIN,
				Chem.VelTex[curV], CHEM_SAMPLER_LIN,
				Chem.SolidTex, CHEM_SAMPLER_PT);
		}

		// Pass 14: Density MacCormack/BFECC correction + source injection into DenFb[nextD].
		v = bgfx::ViewId(base_view + 14);
		bind_view(v, Chem.DenFb[nextD]);
		for (int slot = 0; slot < ChemFluid::MAX_DOMAINS; ++slot) {
			if (!slot_ready[slot]) continue;
			submit_slot(v, 4, s, slot, 1.0f,
				Chem.DenTex[curD], CHEM_SAMPLER_LIN,
				Chem.DenTmpTex, CHEM_SAMPLER_LIN,
				Chem.VelTex[curV], CHEM_SAMPLER_LIN,
				Chem.SolidTex, CHEM_SAMPLER_PT);
		}

		// Pass 15: Volumetric directional light accumulation into LightFb.
		v = bgfx::ViewId(base_view + 15);
		bind_view(v, Chem.LightFb);
		for (int slot = 0; slot < ChemFluid::MAX_DOMAINS; ++slot) {
			if (!slot_ready[slot]) continue;
			submit_slot(v, 5, s, slot, 0.0f,
				Chem.DenTex[nextD], CHEM_SAMPLER_LIN,
				BGFX_INVALID_HANDLE, 0,
				BGFX_INVALID_HANDLE, 0,
				Chem.SolidTex, CHEM_SAMPLER_PT);
		}

		if (s == 0) {
			for (int slot = 0; slot < ChemFluid::MAX_DOMAINS; ++slot) {
				if (!slot_ready[slot]) continue;
				ChemDomain & dom = frame.Domains[slot];
				dom.ShiftVx = 0;
				dom.ShiftVy = 0;
				dom.ShiftVz = 0;
				dom.ResetFluid = false;
			}
		}
		curD = nextD;
	}

	Chem.VelIdx = curV;
	Chem.DenIdx = curD;
	Chem.HasStepped = true;
	return frac;
}

static void Submit_Chem_Draw(bgfx::ViewId view, int world_x, int world_y, GpuPostRect const * pieces, int piece_count,
	ChemFrame const & frame, uint16_t depth, float frac)
{
	if (!Chem.Ready || !Chem.TargetsReady || !Chem.HasStepped) return;
	if (_WorldW <= 0 || _WorldH <= 0) return;

	float const dt = 1.0f / float(ChemFluid::STEPS_PER_SEC);
	float const u_grid[4] = { float(ChemFluid::NX), float(ChemFluid::NY), float(ChemFluid::NZ), 1.0f / float(ChemFluid::ATLAS_W) };
	float const u_step[4] = { dt, frac, float(frame.GameSeconds), 0.0f };
	float const u_wind[4] = { frame.WindX, frame.WindY, frame.WindSpeed, frame.WindStorm };
	float const u_sun[4] = { frame.SunX, frame.SunY, frame.SunZ, frame.NightDarkness };
	float const shade_luma = 0.299f * frame.ShadeR + 0.587f * frame.ShadeG + 0.114f * frame.ShadeB;
	float const u_color[4] = { frame.BaseR, frame.BaseG, frame.BaseB, shade_luma };
	float const u_cam2[4] = { frame.TacPixelY, float(_WorldW), float(_WorldH), bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f };
	bool const cover_on = Gpu.Fresh && Picture.Cover && Gpu.W == _WorldW && Gpu.H == _WorldH;
	float const u_cover[4] = {
		Picture.OriginX,
		Picture.OriginY,
		cover_on ? 1.0f / (SCALE * float(Gpu.W)) : 0.0f,
		cover_on ? 1.0f / (SCALE * float(Gpu.H)) : 0.0f
	};
	bgfx::TextureHandle const relief_tex = cover_on ? bgfx::getTexture(Gpu.Relief) : Gpu.Empty;
	uint64_t const draw_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);

	for (int slot = 0; slot < ChemFluid::MAX_DOMAINS; ++slot) {
		ChemDomain const & dom = frame.Domains[slot];
		if (!dom.Active) continue;
		float const vx0 = std::clamp(dom.MinVx - 2.0f, 0.0f, float(ChemFluid::NX));
		float const vx1 = std::clamp(dom.MaxVx + 2.0f, 0.0f, float(ChemFluid::NX));
		float const vy0 = std::clamp(dom.MinVy - 2.0f, 0.0f, float(ChemFluid::NY));
		float const vy1 = std::clamp(dom.MaxVy + 2.0f, 0.0f, float(ChemFluid::NY));
		float const vz0 = std::clamp(dom.MinVz - 2.0f, 0.0f, float(ChemFluid::NZ));
		float const vz1 = std::clamp(dom.MaxVz + 2.0f, 0.0f, float(ChemFluid::NZ));
		if (vx0 >= vx1 || vy0 >= vy1 || vz0 >= vz1) continue;

		float const ox = float(dom.OriginCellX) * ChemFluid::CELL_LEP;
		float const oy = float(dom.OriginCellY) * ChemFluid::CELL_LEP;
		float const oz = float(dom.OriginLevelZ) * ChemFluid::LEVEL_LEP;
		float min_px = float(_WorldW), max_px = 0.0f;
		float min_py = float(_WorldH), max_py = 0.0f;
		for (int cz = 0; cz < 2; ++cz) {
			for (int cy = 0; cy < 2; ++cy) {
				for (int cx = 0; cx < 2; ++cx) {
					float px_abs = 0.0f, py_abs = 0.0f;
					ChemFluid::Iso_Project(
						ox + (cx ? vx1 : vx0) * ChemFluid::VOX_XY_LEP,
						oy + (cy ? vy1 : vy0) * ChemFluid::VOX_XY_LEP,
						oz + (cz ? vz1 : vz0) * ChemFluid::VOX_Z_LEP,
						px_abs, py_abs);
					float const rx = px_abs - frame.TacPixelX;
					float const ry = py_abs - frame.TacPixelY;
					min_px = std::min(min_px, rx);
					max_px = std::max(max_px, rx);
					min_py = std::min(min_py, ry);
					max_py = std::max(max_py, ry);
				}
			}
		}
		float const left = std::max(0.0f, min_px);
		float const top = std::max(0.0f, min_py);
		float const right = std::min(float(_WorldW), max_px);
		float const bottom = std::min(float(_WorldH), max_py);
		if (left >= right || top >= bottom) continue;
		if (TransientBuf::Avail_Vertices(6u, Gpu.Layout) < 6u) return;

		bgfx::TransientVertexBuffer buffer;
		bgfx::allocTransientVertexBuffer(&buffer, 6u, Gpu.Layout);
		auto * v = reinterpret_cast<Vertex *>(buffer.data);
		auto make_v = [&](float wx, float wy) {
			return Vertex{
				float(world_x) + wx, float(world_y) + wy, wx, wy,
				{ wx / float(_WorldW), wy / float(_WorldH), float(slot), frac },
				0.0f, 0.0f, 0.0f, 1.0f
			};
		};
		v[0] = make_v(left, top);
		v[1] = make_v(right, top);
		v[2] = make_v(right, bottom);
		v[3] = v[0];
		v[4] = v[2];
		v[5] = make_v(left, bottom);

		float const u_atlas[4] = { float(ChemFluid::TILES_X), float(ChemFluid::TILES_Y), 1.0f / float(ChemFluid::ATLAS_H), float(slot) };
		float const u_shade[4] = { frame.ShadeR, frame.ShadeG, frame.ShadeB, float(std::clamp(dom.SourceCount, 0, ChemFluid::MAX_SOURCES)) };
		float const u_cam[4] = { float(dom.OriginCellX), float(dom.OriginCellY), float(dom.OriginLevelZ), frame.TacPixelX };

		for (int i = 0; i < piece_count; ++i) {
			auto const & p = pieces[i];
			if (!Set_Scissor_Safe(p.X0, p.Y0, p.X1, p.Y1)) continue;
			bgfx::setVertexBuffer(0, &buffer);
			bgfx::setTexture(0, Gpu.Sampler, Gpu.Field);
			bgfx::setTexture(1, Gpu.Depth, bgfx::TextureHandle{ depth }, CHEM_SAMPLER_PT);
			bgfx::setTexture(2, Chem.Samplers[2], Chem.DenTex[Chem.DenIdx], CHEM_SAMPLER_LIN);
			bgfx::setTexture(3, Gpu.CoverSampler, relief_tex, CHEM_SAMPLER_LIN);
			bgfx::setTexture(4, Chem.Samplers[4], Chem.LightTex, CHEM_SAMPLER_LIN);
			bgfx::setTexture(5, Chem.Samplers[5], Chem.VelTex[Chem.VelIdx], CHEM_SAMPLER_LIN);
			bgfx::setUniform(Chem.UGrid, u_grid);
			bgfx::setUniform(Chem.UAtlas, u_atlas);
			bgfx::setUniform(Chem.UStep, u_step);
			bgfx::setUniform(Chem.UWind, u_wind);
			bgfx::setUniform(Chem.USun, u_sun);
			bgfx::setUniform(Chem.UColor, u_color);
			bgfx::setUniform(Chem.UShade, u_shade);
			bgfx::setUniform(Chem.UCam, u_cam);
			bgfx::setUniform(Chem.UCam2, u_cam2);
			bgfx::setUniform(Gpu.CoverView, u_cover);
			bgfx::setState(draw_state);
			bgfx::submit(view, Chem.Programs[6]);
		}
	}
}
#endif


// Red holds four octaves of value noise and green holds distance to a periodic set of billow centres.
static bgfx::TextureHandle Make_Field()
{
	constexpr int N = 128;
	constexpr int SIZE = N * N * N;
	uint32_t state = 411;
	auto random = [&state]() {
		state = state * 1664525u + 1013904223u;
		return float(state >> 8) / 16777216.0f;
	};
	std::vector<float> volume(SIZE, 0.0f);
	for (int side = 16; side <= N; side *= 2) {
		int const stride = N / side;
		float const gain = 0.63f * std::pow(stride / 8.0f, 0.82f);
		std::vector<float> field(side * side * side);
		for (float & v : field) v = random() * 2.0f - 1.0f;
		auto fade = [stride](int i) {
			float const f = float(i % stride) / stride;
			return f * f * (3.0f - 2.0f * f);
		};
		for (int z = 0; z < N; ++z) {
			for (int y = 0; y < N; ++y) {
				int const a = (z / stride * side + y / stride) * side;
				int const b = (z / stride * side + (y / stride + 1) % side) * side;
				int const c = (a + side * side) % int(field.size());
				int const d = (b + side * side) % int(field.size());
				for (int x = 0; x < N; ++x) {
					int const i = x / stride, j = (i + 1) % side;
					auto along = [&](int k) { return std::lerp(field[k + i], field[k + j], fade(x)); };
					float const u = std::lerp(along(a), along(b), fade(y));
					float const v = std::lerp(along(c), along(d), fade(y));
					volume[(z * N + y) * N + x] += gain * std::lerp(u, v, fade(z));
				}
			}
		}
	}
	auto const * memory = bgfx::alloc(2 * SIZE);
	uint8_t * data = memory->data;
	for (int i = 0; i < SIZE; ++i) {
		data[i * 2] = uint8_t(255 * std::clamp(0.5f + 0.55f * volume[i], 0.0f, 1.0f));
		data[i * 2 + 1] = 0;
	}
	for (int s = 0; s < 512; ++s) {
		float const x = float(s % 8 * 16 + 2) + random() * 12;
		float const y = float(s / 8 % 8 * 16 + 2) + random() * 12;
		float const z = float(s / 64 * 16 + 2) + random() * 12;
		for (int k = int(z) - 16; k <= int(z) + 16; ++k) {
			for (int j = int(y) - 16; j <= int(y) + 16; ++j) {
				for (int i = int(x) - 16; i <= int(x) + 16; ++i) {
					float const dd = (x-i)*(x-i) + (y-j)*(y-j) + (z-k)*(z-k);
					if (dd >= 256) continue;
					int const index = (((k & 127) * N + (j & 127)) * N + (i & 127)) * 2 + 1;
					data[index] = std::max(data[index], uint8_t(255 * (1 - std::sqrt(dd) / 16)));
				}
			}
		}
	}
	return bgfx::createTexture3D(N, N, N, false, bgfx::TextureFormat::RG8, BGFX_TEXTURE_NONE, memory);
}


#if defined(OPENTS_VFX_RAIN) || defined(OPENTS_VFX_WATER)
static uint16_t Float_To_Half(float v)
{
	uint32_t f = 0;
	std::memcpy(&f, &v, sizeof(f));
	uint32_t const sign = (f >> 16) & 0x8000u;
	int32_t const exp = int32_t((f >> 23) & 0xFFu) - 127 + 15;
	uint32_t mant = f & 0x007FFFFFu;
	if (exp <= 0) {
		if (exp < -10) return uint16_t(sign);
		mant = (mant | 0x00800000u) >> (1 - exp);
		return uint16_t(sign | ((mant + 0x1000u) >> 13));
	}
	if (exp >= 31) {
		if (((f >> 23) & 0xFFu) == 0xFFu && mant != 0) return uint16_t(sign | 0x7E00u);
		return uint16_t(sign | 0x7C00u);
	}
	uint32_t const rounded = (uint32_t(exp) << 10) + ((mant + 0x1000u) >> 13);
	return uint16_t(sign | (rounded > 0x7BFFu ? 0x7BFFu : rounded));
}
#endif

#if defined(OPENTS_VFX_RAIN)
static_assert(sizeof(RainVert) == sizeof(Vertex), "RainVert must match VfxDemo::Vertex");
static_assert(sizeof(RainVert) == 48u, "RainVert layout must be 48 bytes");
static_assert(RainPhysics::MAX_SHEET_IMPULSES == 8, "u_rainImp holds 8 impulses");

struct RainResources {
	bgfx::ProgramHandle Programs[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	bgfx::UniformHandle UParams = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UWind = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UView = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UCam = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UOcc = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UGrid = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle USeed = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UColor = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UFlash = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UFlashCol = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UImp = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SOcc = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SLight = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle LightTex = BGFX_INVALID_HANDLE;
	bgfx::IndexBufferHandle QuadIB = BGFX_INVALID_HANDLE;
	bool LightIsFloat = false;
	bool Attempted = false;
	bool Ready = false;
};
static RainResources Rain;

static constexpr int RAIN_BATCH_QUADS = 4096;
static constexpr uint32_t RAIN_SAMPLER_LIN = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
static constexpr uint32_t RAIN_SAMPLER_PT  = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

static void Release_Rain()
{
	if (!Rain.Attempted) return;
	for (auto program : Rain.Programs) if (bgfx::isValid(program)) bgfx::destroy(program);
	for (auto handle : {
		Rain.UParams, Rain.UWind, Rain.UView, Rain.UCam, Rain.UOcc, Rain.UGrid,
		Rain.USeed, Rain.UColor, Rain.UFlash, Rain.UFlashCol, Rain.UImp,
		Rain.SOcc, Rain.SLight
	}) {
		if (bgfx::isValid(handle)) bgfx::destroy(handle);
	}
	if (bgfx::isValid(Rain.LightTex)) bgfx::destroy(Rain.LightTex);
	if (bgfx::isValid(Rain.QuadIB)) bgfx::destroy(Rain.QuadIB);
	Rain = {};
}

static bool Ensure_Rain()
{
	if (Rain.Attempted) return Rain.Ready;
	Rain.Attempted = true;
	if (!Supported_Renderer(bgfx::getRendererType())) return false;
	Rain.Programs[0] = Create_Program(fs_vfxrain_sheets_dxil, fs_vfxrain_sheets_dxbc, fs_vfxrain_sheets_spv);
	Rain.Programs[1] = Create_Program(fs_vfxrain_drops_dxil, fs_vfxrain_drops_dxbc, fs_vfxrain_drops_spv);
	for (auto p : Rain.Programs) if (!bgfx::isValid(p)) return false;

	Rain.UParams = bgfx::createUniform("u_rainParams", bgfx::UniformType::Vec4);
	Rain.UWind = bgfx::createUniform("u_rainWind", bgfx::UniformType::Vec4);
	Rain.UView = bgfx::createUniform("u_rainView", bgfx::UniformType::Vec4);
	Rain.UCam = bgfx::createUniform("u_rainCam", bgfx::UniformType::Vec4);
	Rain.UOcc = bgfx::createUniform("u_rainOcc", bgfx::UniformType::Vec4);
	Rain.UGrid = bgfx::createUniform("u_rainGrid", bgfx::UniformType::Vec4);
	Rain.USeed = bgfx::createUniform("u_rainSeed", bgfx::UniformType::Vec4);
	Rain.UColor = bgfx::createUniform("u_rainColor", bgfx::UniformType::Vec4);
	Rain.UFlash = bgfx::createUniform("u_rainFlash", bgfx::UniformType::Vec4);
	Rain.UFlashCol = bgfx::createUniform("u_rainFlashCol", bgfx::UniformType::Vec4);
	Rain.UImp = bgfx::createUniform("u_rainImp", bgfx::UniformType::Vec4, RainPhysics::MAX_SHEET_IMPULSES);
	Rain.SOcc = bgfx::createUniform("s_rainOcc", bgfx::UniformType::Sampler);
	Rain.SLight = bgfx::createUniform("s_rainLight", bgfx::UniformType::Sampler);
	for (auto handle : {
		Rain.UParams, Rain.UWind, Rain.UView, Rain.UCam, Rain.UOcc, Rain.UGrid,
		Rain.USeed, Rain.UColor, Rain.UFlash, Rain.UFlashCol, Rain.UImp,
		Rain.SOcc, Rain.SLight
	}) {
		if (!bgfx::isValid(handle)) return false;
	}

	auto const * formats = bgfx::getCaps()->formats;
	Rain.LightIsFloat = (formats[bgfx::TextureFormat::RGBA16F] & BGFX_CAPS_FORMAT_TEXTURE_2D) != 0;
	bgfx::TextureFormat::Enum const light_fmt = Rain.LightIsFloat ? bgfx::TextureFormat::RGBA16F : bgfx::TextureFormat::RGBA8;
	uint32_t const light_bytes = uint32_t(RainPhysics::LIGHT_GRID_W) * uint32_t(RainPhysics::LIGHT_GRID_H) * (Rain.LightIsFloat ? 8u : 4u);
	auto const * light_init = bgfx::alloc(light_bytes);
	std::memset(light_init->data, 0, light_bytes);
	Rain.LightTex = bgfx::createTexture2D(
		uint16_t(RainPhysics::LIGHT_GRID_W), uint16_t(RainPhysics::LIGHT_GRID_H),
		false, 1, light_fmt, RAIN_SAMPLER_LIN, light_init);
	if (!bgfx::isValid(Rain.LightTex)) return false;

	auto const * ib_mem = bgfx::alloc(uint32_t(RAIN_BATCH_QUADS) * 6u * uint32_t(sizeof(uint16_t)));
	auto * idx = reinterpret_cast<uint16_t *>(ib_mem->data);
	for (int i = 0; i < RAIN_BATCH_QUADS; ++i) {
		uint16_t const base = uint16_t(i * 4);
		idx[i * 6 + 0] = uint16_t(base + 0);
		idx[i * 6 + 1] = uint16_t(base + 1);
		idx[i * 6 + 2] = uint16_t(base + 2);
		idx[i * 6 + 3] = uint16_t(base + 0);
		idx[i * 6 + 4] = uint16_t(base + 2);
		idx[i * 6 + 5] = uint16_t(base + 3);
	}
	Rain.QuadIB = bgfx::createIndexBuffer(ib_mem);
	if (!bgfx::isValid(Rain.QuadIB)) return false;

	Rain.Ready = true;
	DebugString("[VFX22] Rain shaders ready (light=%s)\n", Rain.LightIsFloat ? "RGBA16F" : "RGBA8");
	return true;
}
#endif

#if defined(OPENTS_VFX_WATER)
static_assert(sizeof(WaterVert) == sizeof(Vertex), "WaterVert must match VfxDemo::Vertex");
static_assert(sizeof(WaterVert) == 48u, "WaterVert layout must be 48 bytes");
static_assert(WaterPhysics::MAX_WATER_LIGHTS == 12, "u_waterLightPos/Col hold 12 lights");
static_assert(WaterPhysics::MAX_SHADER_IMPACTS == 16, "u_waterImpPos/Meta/Kin hold 16 impacts");
static_assert(VIEW_WATER_SIM0 + WaterPhysics::SIM_VIEWS == VIEW_VFX_WATER_COPY, "WaterPhysics::SIM_VIEWS must match view reservation");

struct WaterResources {
	bgfx::ProgramHandle Programs[3] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	bgfx::ProgramHandle SimPrograms[4] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	bgfx::UniformHandle UTime = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UEnv = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UWx = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UView = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UCam = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle USceneMap = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UGrid = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UOcc = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UDisp = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle USky = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle USun = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle USunCol = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UMoon = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UTint0 = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UTint1 = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UTint2 = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UStorm = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UWsimOrigin = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UWsimStep = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle ULightPos = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle ULightCol = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UImpPos = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UImpMeta = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle UImpKin = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SSrc = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SScene = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SField = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SHydro = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SGeom = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SOcc = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SMirror = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle STier = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SVort = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SFineDepth = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SDisp = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SLight = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SWsim0 = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SWsim1 = BGFX_INVALID_HANDLE;
	bgfx::UniformHandle SWaterSim = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle SceneCopyTex = BGFX_INVALID_HANDLE;
	bgfx::FrameBufferHandle SceneCopyFb = BGFX_INVALID_HANDLE;
	bgfx::FrameBufferHandle SimVelFoamFb[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	bgfx::FrameBufferHandle SimVortPresFb[2] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };
	bgfx::TextureHandle HydroTex = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle TierTex = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle FineDepthTex = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle LightTex = BGFX_INVALID_HANDLE;
	bgfx::IndexBufferHandle QuadIB = BGFX_INVALID_HANDLE;
	int SimCur = 0;
	int SimPresCur = 0;
	int SimOriginX = 0;
	int SimOriginY = 0;
	bool SimIsFloat = false;
	bool SimReady = false;
	bool SimInitialized = false;
	int CopyW = 0;
	int CopyH = 0;
	int HydroSide = 0;
	uint32_t HydroVersionUploaded = 0;
	bool HydroUploaded = false;
	int TierSide = 0;
	uint32_t TierVersionUploaded = 0;
	bool TierUploaded = false;
	uint32_t FineDepthVersionUploaded = 0;
	bool FineDepthUploaded = false;
	bool LightIsFloat = false;
	bool LightUploaded = false;
	double LastLightSec = -1.0;
	float LastLightTacX = -1.0e9f;
	float LastLightTacY = -1.0e9f;
	bool Attempted = false;
	bool Ready = false;
};
static WaterResources Water;

static constexpr int WATER_BATCH_QUADS = 4096;
static constexpr uint32_t WATER_SAMPLER_LIN = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
static constexpr uint32_t WATER_SAMPLER_PT  = BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

static void Release_Water_Copy()
{
	if (bgfx::isValid(Water.SceneCopyFb)) {
		bgfx::destroy(Water.SceneCopyFb);
		Water.SceneCopyFb = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(Water.SceneCopyTex)) {
		bgfx::destroy(Water.SceneCopyTex);
		Water.SceneCopyTex = BGFX_INVALID_HANDLE;
	}
	Water.CopyW = 0;
	Water.CopyH = 0;
}

static void Release_Water()
{
	Release_Water_Copy();
	if (!Water.Attempted) return;
	for (auto program : Water.Programs) if (bgfx::isValid(program)) bgfx::destroy(program);
	for (auto program : Water.SimPrograms) if (bgfx::isValid(program)) bgfx::destroy(program);
	for (auto fb : Water.SimVelFoamFb) if (bgfx::isValid(fb)) bgfx::destroy(fb);
	for (auto fb : Water.SimVortPresFb) if (bgfx::isValid(fb)) bgfx::destroy(fb);
	for (auto handle : {
		Water.UTime, Water.UEnv, Water.UWx, Water.UView, Water.UCam, Water.USceneMap,
		Water.UGrid, Water.UOcc, Water.UDisp, Water.USky, Water.USun, Water.USunCol,
		Water.UMoon, Water.UTint0, Water.UTint1, Water.UTint2, Water.UStorm,
		Water.UWsimOrigin, Water.UWsimStep,
		Water.ULightPos, Water.ULightCol, Water.UImpPos, Water.UImpMeta, Water.UImpKin,
		Water.SSrc, Water.SScene, Water.SField, Water.SHydro, Water.SGeom,
		Water.SOcc, Water.SMirror, Water.STier, Water.SVort, Water.SFineDepth, Water.SDisp, Water.SLight,
		Water.SWsim0, Water.SWsim1, Water.SWaterSim
	}) {
		if (bgfx::isValid(handle)) bgfx::destroy(handle);
	}
	if (bgfx::isValid(Water.HydroTex)) bgfx::destroy(Water.HydroTex);
	if (bgfx::isValid(Water.TierTex)) bgfx::destroy(Water.TierTex);
	if (bgfx::isValid(Water.FineDepthTex)) bgfx::destroy(Water.FineDepthTex);
	if (bgfx::isValid(Water.LightTex)) bgfx::destroy(Water.LightTex);
	if (bgfx::isValid(Water.QuadIB)) bgfx::destroy(Water.QuadIB);
	Water = {};
}

static bool Ensure_Water()
{
	if (Water.Attempted) return Water.Ready;
	Water.Attempted = true;
	if (!Supported_Renderer(bgfx::getRendererType())) return false;
	Water.Programs[0] = Create_Program(fs_vfxwater_copy_dxil, fs_vfxwater_copy_dxbc, fs_vfxwater_copy_spv);
	Water.Programs[1] = Create_Program(fs_vfxwater_surf_dxil, fs_vfxwater_surf_dxbc, fs_vfxwater_surf_spv);
	Water.Programs[2] = Create_Program(fs_vfxwater_falls_dxil, fs_vfxwater_falls_dxbc, fs_vfxwater_falls_spv);
	Water.SimPrograms[0] = Create_Program(fs_vfxwater_sim_adv_dxil, fs_vfxwater_sim_adv_dxbc, fs_vfxwater_sim_adv_spv);
	Water.SimPrograms[1] = Create_Program(fs_vfxwater_sim_div_dxil, fs_vfxwater_sim_div_dxbc, fs_vfxwater_sim_div_spv);
	Water.SimPrograms[2] = Create_Program(fs_vfxwater_sim_pres_dxil, fs_vfxwater_sim_pres_dxbc, fs_vfxwater_sim_pres_spv);
	Water.SimPrograms[3] = Create_Program(fs_vfxwater_sim_proj_dxil, fs_vfxwater_sim_proj_dxbc, fs_vfxwater_sim_proj_spv);
	for (auto p : Water.Programs) if (!bgfx::isValid(p)) return false;
	for (auto p : Water.SimPrograms) if (!bgfx::isValid(p)) return false;

	Water.UTime = bgfx::createUniform("u_waterTime", bgfx::UniformType::Vec4);
	Water.UEnv = bgfx::createUniform("u_waterEnv", bgfx::UniformType::Vec4);
	Water.UWx = bgfx::createUniform("u_waterWx", bgfx::UniformType::Vec4);
	Water.UView = bgfx::createUniform("u_waterView", bgfx::UniformType::Vec4);
	Water.UCam = bgfx::createUniform("u_waterCam", bgfx::UniformType::Vec4);
	Water.USceneMap = bgfx::createUniform("u_waterSceneMap", bgfx::UniformType::Vec4);
	Water.UGrid = bgfx::createUniform("u_waterGrid", bgfx::UniformType::Vec4);
	Water.UOcc = bgfx::createUniform("u_waterOcc", bgfx::UniformType::Vec4);
	Water.UDisp = bgfx::createUniform("u_waterDisp", bgfx::UniformType::Vec4);
	Water.USky = bgfx::createUniform("u_waterSky", bgfx::UniformType::Vec4);
	Water.USun = bgfx::createUniform("u_waterSun", bgfx::UniformType::Vec4);
	Water.USunCol = bgfx::createUniform("u_waterSunCol", bgfx::UniformType::Vec4);
	Water.UMoon = bgfx::createUniform("u_waterMoon", bgfx::UniformType::Vec4);
	Water.UTint0 = bgfx::createUniform("u_waterTint0", bgfx::UniformType::Vec4);
	Water.UTint1 = bgfx::createUniform("u_waterTint1", bgfx::UniformType::Vec4);
	Water.UTint2 = bgfx::createUniform("u_waterTint2", bgfx::UniformType::Vec4);
	Water.UStorm = bgfx::createUniform("u_waterStorm", bgfx::UniformType::Vec4);
	Water.UWsimOrigin = bgfx::createUniform("u_wsimOrigin", bgfx::UniformType::Vec4);
	Water.UWsimStep = bgfx::createUniform("u_wsimStep", bgfx::UniformType::Vec4);
	Water.ULightPos = bgfx::createUniform("u_waterLightPos", bgfx::UniformType::Vec4, WaterPhysics::MAX_WATER_LIGHTS);
	Water.ULightCol = bgfx::createUniform("u_waterLightCol", bgfx::UniformType::Vec4, WaterPhysics::MAX_WATER_LIGHTS);
	Water.UImpPos = bgfx::createUniform("u_waterImpPos", bgfx::UniformType::Vec4, WaterPhysics::MAX_SHADER_IMPACTS);
	Water.UImpMeta = bgfx::createUniform("u_waterImpMeta", bgfx::UniformType::Vec4, WaterPhysics::MAX_SHADER_IMPACTS);
	Water.UImpKin = bgfx::createUniform("u_waterImpKin", bgfx::UniformType::Vec4, WaterPhysics::MAX_SHADER_IMPACTS);
	Water.SSrc = bgfx::createUniform("s_waterSrc", bgfx::UniformType::Sampler);
	Water.SScene = bgfx::createUniform("s_waterScene", bgfx::UniformType::Sampler);
	Water.SField = bgfx::createUniform("s_waterField", bgfx::UniformType::Sampler);
	Water.SHydro = bgfx::createUniform("s_waterHydro", bgfx::UniformType::Sampler);
	Water.SGeom = bgfx::createUniform("s_waterGeom", bgfx::UniformType::Sampler);
	Water.SOcc = bgfx::createUniform("s_waterOcc", bgfx::UniformType::Sampler);
	Water.SMirror = bgfx::createUniform("s_waterMirror", bgfx::UniformType::Sampler);
	Water.STier = bgfx::createUniform("s_waterTier", bgfx::UniformType::Sampler);
	Water.SVort = bgfx::createUniform("s_waterVort", bgfx::UniformType::Sampler);
	Water.SFineDepth = bgfx::createUniform("s_waterFineDepth", bgfx::UniformType::Sampler);
	Water.SDisp = bgfx::createUniform("s_waterDisp", bgfx::UniformType::Sampler);
	Water.SLight = bgfx::createUniform("s_waterLight", bgfx::UniformType::Sampler);
	Water.SWsim0 = bgfx::createUniform("s_wsim0", bgfx::UniformType::Sampler);
	Water.SWsim1 = bgfx::createUniform("s_wsim1", bgfx::UniformType::Sampler);
	Water.SWaterSim = bgfx::createUniform("s_waterSim", bgfx::UniformType::Sampler);
	for (auto handle : {
		Water.UTime, Water.UEnv, Water.UWx, Water.UView, Water.UCam, Water.USceneMap,
		Water.UGrid, Water.UOcc, Water.UDisp, Water.USky, Water.USun, Water.USunCol,
		Water.UMoon, Water.UTint0, Water.UTint1, Water.UTint2, Water.UStorm,
		Water.UWsimOrigin, Water.UWsimStep,
		Water.ULightPos, Water.ULightCol, Water.UImpPos, Water.UImpMeta, Water.UImpKin,
		Water.SSrc, Water.SScene, Water.SField, Water.SHydro, Water.SGeom,
		Water.SOcc, Water.SMirror, Water.STier, Water.SVort, Water.SFineDepth, Water.SDisp, Water.SLight,
		Water.SWsim0, Water.SWsim1, Water.SWaterSim
	}) {
		if (!bgfx::isValid(handle)) return false;
	}

	auto const * formats = bgfx::getCaps()->formats;
	Water.SimIsFloat = (formats[bgfx::TextureFormat::RGBA16F] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) != 0;
	bgfx::TextureFormat::Enum const sim_fmt = Water.SimIsFloat ? bgfx::TextureFormat::RGBA16F : bgfx::TextureFormat::RGBA8;
	uint16_t const sim_n = uint16_t(WaterPhysics::SIM_N);
	bool sim_ok = true;
	for (int i = 0; i < 2; ++i) {
		Water.SimVelFoamFb[i] = bgfx::createFrameBuffer(sim_n, sim_n, sim_fmt, WATER_SAMPLER_PT);
		Water.SimVortPresFb[i] = bgfx::createFrameBuffer(sim_n, sim_n, sim_fmt, WATER_SAMPLER_PT);
		if (!bgfx::isValid(Water.SimVelFoamFb[i]) || !bgfx::isValid(Water.SimVortPresFb[i])) {
			sim_ok = false;
		}
	}
	if (!sim_ok) {
		for (int i = 0; i < 2; ++i) {
			if (bgfx::isValid(Water.SimVelFoamFb[i])) { bgfx::destroy(Water.SimVelFoamFb[i]); Water.SimVelFoamFb[i] = BGFX_INVALID_HANDLE; }
			if (bgfx::isValid(Water.SimVortPresFb[i])) { bgfx::destroy(Water.SimVortPresFb[i]); Water.SimVortPresFb[i] = BGFX_INVALID_HANDLE; }
		}
	}
	Water.SimReady = sim_ok;
	Water.SimCur = 0;
	Water.SimPresCur = 0;
	Water.SimInitialized = false;

	Water.LightIsFloat = (formats[bgfx::TextureFormat::RGBA16F] & BGFX_CAPS_FORMAT_TEXTURE_2D) != 0;
	bgfx::TextureFormat::Enum const light_fmt = Water.LightIsFloat ? bgfx::TextureFormat::RGBA16F : bgfx::TextureFormat::RGBA8;
	uint32_t const light_bytes = uint32_t(RainPhysics::LIGHT_GRID_W) * uint32_t(RainPhysics::LIGHT_GRID_H) * (Water.LightIsFloat ? 8u : 4u);
	auto const * light_init = bgfx::alloc(light_bytes);
	std::memset(light_init->data, 0, light_bytes);
	Water.LightTex = bgfx::createTexture2D(
		uint16_t(RainPhysics::LIGHT_GRID_W), uint16_t(RainPhysics::LIGHT_GRID_H),
		false, 1, light_fmt, WATER_SAMPLER_LIN, light_init);
	if (!bgfx::isValid(Water.LightTex)) return false;

	auto const * ib_mem = bgfx::alloc(uint32_t(WATER_BATCH_QUADS) * 6u * uint32_t(sizeof(uint16_t)));
	auto * idx = reinterpret_cast<uint16_t *>(ib_mem->data);
	for (int i = 0; i < WATER_BATCH_QUADS; ++i) {
		uint16_t const base = uint16_t(i * 4);
		idx[i * 6 + 0] = uint16_t(base + 0);
		idx[i * 6 + 1] = uint16_t(base + 1);
		idx[i * 6 + 2] = uint16_t(base + 2);
		idx[i * 6 + 3] = uint16_t(base + 0);
		idx[i * 6 + 4] = uint16_t(base + 2);
		idx[i * 6 + 5] = uint16_t(base + 3);
	}
	Water.QuadIB = bgfx::createIndexBuffer(ib_mem);
	if (!bgfx::isValid(Water.QuadIB)) return false;

	Water.Ready = true;
	DebugString("[VFX22] Water shaders ready (light=%s, sim=%s)\n",
		Water.LightIsFloat ? "RGBA16F" : "RGBA8",
		!Water.SimReady ? "off" : (Water.SimIsFloat ? "RGBA16F" : "RGBA8"));
	return true;
}
#endif

static void Release()
{
#if defined(OPENTS_VFX_WATER)
	Release_Water();
#endif
#if defined(OPENTS_VFX_RAIN)
	Release_Rain();
#endif
#if defined(OPENTS_VFX_CHEM)
	Release_Chem();
#endif
	if (!Gpu.Attempted) return;
	for (auto program : Gpu.Programs) if (bgfx::isValid(program)) bgfx::destroy(program);
	for (auto handle : { Gpu.CoverSampler, Gpu.CoverView, Gpu.Depth, Gpu.Surface, Gpu.Sampler, Gpu.Clock, Gpu.Hits, Gpu.Strike, Gpu.Sky, Gpu.Low, Gpu.Mid, Gpu.High }) {
		if (bgfx::isValid(handle)) bgfx::destroy(handle);
	}
	if (bgfx::isValid(Gpu.Field)) bgfx::destroy(Gpu.Field);
	if (bgfx::isValid(Gpu.Relief)) bgfx::destroy(Gpu.Relief);
	if (bgfx::isValid(Gpu.Empty)) bgfx::destroy(Gpu.Empty);
	Gpu = {};
}


static bool Prepare()
{
	if (Gpu.Attempted) return Gpu.Ready;
	Gpu.Attempted = true;
	bgfx::RendererType::Enum const rt = bgfx::getRendererType();
	if (!Supported_Renderer(rt)) return false;
	if (!(bgfx::getCaps()->formats[bgfx::TextureFormat::RG8] & BGFX_CAPS_FORMAT_TEXTURE_3D)) return false;
	Gpu.Layout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Float).end();
	Gpu.Programs[0] = Create_Program(fs_vfxdemo_dxil, fs_vfxdemo_dxbc, fs_vfxdemo_spv);
	Gpu.Programs[1] = Create_Program(fs_vfxplume_dxil, fs_vfxplume_dxbc, fs_vfxplume_spv);
	Gpu.Programs[2] = Create_Program(fs_vfxjets_dxil, fs_vfxjets_dxbc, fs_vfxjets_spv);
	Gpu.Programs[3] = Create_Program(fs_vfxwall_dxil, fs_vfxwall_dxbc, fs_vfxwall_spv);
	for (auto p : Gpu.Programs) if (!bgfx::isValid(p)) return false;
	Gpu.Field = Make_Field();
	if (!bgfx::isValid(Gpu.Field)) return false;
	uint32_t const zero = 0;
	Gpu.Empty = bgfx::createTexture2D(1,1,false,1,bgfx::TextureFormat::BGRA8,BGFX_TEXTURE_NONE,bgfx::copy(&zero,sizeof(zero)));
	if (!bgfx::isValid(Gpu.Empty)) return false;
	Gpu.CoverSampler = bgfx::createUniform("s_vfxRelief",bgfx::UniformType::Sampler);
	Gpu.CoverView = bgfx::createUniform("u_vfxCover",bgfx::UniformType::Vec4);
	Gpu.Depth = bgfx::createUniform("s_vfxDepth", bgfx::UniformType::Sampler);
	Gpu.Surface = bgfx::createUniform("s_vfxSurface", bgfx::UniformType::Sampler);
	Gpu.Sampler = bgfx::createUniform("s_vfxField", bgfx::UniformType::Sampler);
	Gpu.Clock = bgfx::createUniform("u_vfxFrame", bgfx::UniformType::Vec4);
	Gpu.Strike = bgfx::createUniform("u_vfxStrike", bgfx::UniformType::Vec4);
	Gpu.Sky = bgfx::createUniform("u_vfxSky", bgfx::UniformType::Vec4, 4);
	Gpu.Hits = bgfx::createUniform("u_vfxHits", bgfx::UniformType::Vec4, LIGHTS);
	Gpu.Low = bgfx::createUniform("u_vfxLow", bgfx::UniformType::Vec4);
	Gpu.Mid = bgfx::createUniform("u_vfxMid", bgfx::UniformType::Vec4);
	Gpu.High = bgfx::createUniform("u_vfxHigh", bgfx::UniformType::Vec4);
	for (auto u : { Gpu.CoverSampler, Gpu.CoverView, Gpu.Depth, Gpu.Surface, Gpu.Sampler, Gpu.Clock, Gpu.Hits, Gpu.Strike, Gpu.Sky, Gpu.Low, Gpu.Mid, Gpu.High }) if (!bgfx::isValid(u)) return false;
	Gpu.Ready = true;
	DebugString("[VFX22] %s ready, world %dx%d, frame %dx%d\n",
		rt == bgfx::RendererType::Direct3D12 ? "DX12" : (rt == bgfx::RendererType::Vulkan ? "Vulkan" : "DX11"),
		_WorldW, _WorldH, _FrameWidth, _FrameHeight);
	return true;
}


// Draw the native F2 relief once per frame. A constant near plane produces
// its full shape. The smoke shaders then decide how much of that shape to show.
void Reset_Cover() { Gpu.Fresh=false; }

bool Begin_Cover(int width, int height, float const * proj, uint16_t & view, uint16_t & depth)
{
	if (width <= 0 || height <= 0 || !Prepare()) return false;
	if (!bgfx::isValid(Gpu.Relief) || width!=Gpu.W || height!=Gpu.H) {
		if (bgfx::isValid(Gpu.Relief)) bgfx::destroy(Gpu.Relief);
		Gpu.Relief = BGFX_INVALID_HANDLE;
		auto const colour = bgfx::createTexture2D(uint16_t(width),uint16_t(height),false,1,bgfx::TextureFormat::BGRA8,
			BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
		if (!bgfx::isValid(colour)) return false;
		Gpu.Relief = GpuTerrain_Create_Reveal_Target(colour,width,height);
		bgfx::destroy(colour);
		if (!bgfx::isValid(Gpu.Relief)) return false;
		Gpu.W=width;
		Gpu.H=height;
		DebugString("[VFX22] F2 weather relief %dx%d\n",width,height);
	}
	view=VIEW_VFX_COVER;
	depth=Gpu.Empty.idx;
	bgfx::setViewFrameBuffer(view,Gpu.Relief);
	bgfx::setViewRect(view,0,0,uint16_t(width),uint16_t(height));
	bgfx::setViewTransform(view,nullptr,proj);
	bgfx::setViewClear(view,BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH,0,1.0f);
	bgfx::setViewMode(view,bgfx::ViewMode::Sequential);
	bgfx::touch(view);
	Gpu.Fresh=true;
	return true;
}

static void Submit(bgfx::ViewId view, int world_x, int world_y, GpuPostRect const * pieces, int piece_count)
{
#if defined(OPENTS_VFX_CHEM)
	Prepare_Chem_Frame();
	ChemFrame & chem = Get_Chem_Frame();
	if (chem.Enabled && chem.ActiveDomains > 0) {
		if (Prepare()) {
			float const frac = Submit_Chem_Sim(chem);
			uint16_t chem_depth = bgfx::kInvalidHandle;
			if (Chem.HasStepped && _WorldW > 0 && _WorldH > 0 && GpuTerrain_Get_World_Depth(&chem_depth)) {
				Submit_Chem_Draw(view, world_x, world_y, pieces, piece_count, chem, chem_depth, frac);
			}
		}
	} else {
		Tick_Chem_Idle();
	}
#endif
	if (Picture.Time < 0) { Prepare(); return; }
	if (!Picture.Biome || !Prepare() || !Picture.Mask) return;
	static constexpr float LOOKS[4][3][4] = {
		{ { .28f,.19f,.12f }, { .73f,.53f,.33f }, { 1,.89f,.67f } },
		{ { .22f,.12f,.09f }, { .67f,.34f,.20f }, { 1,.83f,.60f } },
		{ { .23f,.31f,.42f }, { .68f,.76f,.83f }, { 1,1,1 } },
		{ { .13f,.11f,.15f }, { .44f,.40f,.40f }, { .88f,.83f,.71f } }
	};
	auto const & look = LOOKS[Picture.Biome > 4 ? 0 : Picture.Biome - 1];
	float const low[] = { look[0][0], look[0][1], look[0][2], float(std::min(Picture.Count, LIGHTS)) };
	bool const storm = Picture.Biome != 6 && (Picture.Biome != 5 || Picture.Strike.Size > .01f);
	float const clock[] = { Picture.Time, storm ? (Picture.Time - 5.08f) * 218 : -8000.0f, float(Picture.Biome - 1), Picture.Flash };
	uint16_t depth = bgfx::kInvalidHandle, surface = bgfx::kInvalidHandle;
	int depthW=0, depthH=0;
	bool const hasGround = GpuTerrain_Get_World_Depth(&depth) && GpuTerrain_Get_World_Texture(&surface,&depthW,&depthH)
		&& depthW > 0 && depthH > 0;
	auto draw = [&](int pass, int index = -1, Trace const * trail = nullptr, bool wave = false) {
		if ((Picture.Mask & (1 << pass)) == 0) return;
		uint32_t const vertices = wave ? uint32_t(Wave[index].size()) : 6u;
		if (!vertices || TransientBuf::Avail_Vertices(vertices,Gpu.Layout) < vertices) return;
		Sample const hit = trail ? trail->Path : index < 0 ? Sample{} : Picture.Hits[index];
		float const seed = trail ? trail->Age : index < 0 ? 0 : Picture.Seeds[index];
		float const material = trail ? trail->Kind + 10 : index < 0 ? 0 : float(Picture.Materials[index]);
		float left = 0, top = 0, right = float(_WorldW), bottom = float(_WorldH);
		if (trail) {
			left = std::max(left,(std::min(hit.X,hit.Age)-Picture.OriginX-70)/SCALE);
			right = std::min(right,(std::max(hit.X,hit.Age)-Picture.OriginX+70)/SCALE);
			top = std::max(top,(std::min(hit.Y,hit.Size)-Picture.OriginY-70)/SCALE);
			bottom = std::min(bottom,(std::max(hit.Y,hit.Size)-Picture.OriginY+70)/SCALE);
		} else if (index >= 0) {
			float const cx = (hit.X - Picture.OriginX) / SCALE, cy = (hit.Y - Picture.OriginY) / SCALE;
			float const range = pass == 0 ? (hit.Age < 1.8f ? 560.0f : 290.0f+hit.Age*23.0f) :
				pass == 2 ? 430.0f : 265.0f + hit.Age * 14.0f;
			float const extent = range * hit.Size / SCALE;
			left = std::max(left, cx - extent);
			top = std::max(top, cy - extent - hit.Age * 29.0f);
			right = std::min(right, cx + extent + hit.Age * 45.0f);
			bottom = std::min(bottom, cy + extent);
		}
		if (left >= right || top >= bottom) return;
		bgfx::TransientVertexBuffer buffer;
		bgfx::allocTransientVertexBuffer(&buffer, vertices, Gpu.Layout);
		auto * v = reinterpret_cast<Vertex *>(buffer.data);
		auto vertex = [&](float x, float y) {
			return Vertex{ world_x+x, world_y+y, Picture.OriginX+x*SCALE, Picture.OriginY+y*SCALE, hit, seed, material,
				index >= 0 ? Picture.Radius[index] : 0, index >= 0 ? Picture.Pressure[index] : 0 };
		};
		if (wave) {
			auto const & mesh = Wave[index];
			for (uint32_t j=0; j<vertices; ++j) {
				auto const & pt = mesh[j];
				v[j] = Vertex{world_x+pt.X,world_y+pt.Y,pt.U,pt.V,
					{pt.X/depthW,pt.Y/depthH,hit.Age,-hit.Size},pt.Depth,material,Picture.Radius[index],Picture.Pressure[index]};
			}
		} else {
			v[0] = vertex(left, top);
			v[1] = vertex(right, top);
			v[2] = vertex(right, bottom);
			v[3] = v[0];
			v[4] = v[2];
			v[5] = vertex(left, bottom);
		}
		for (int i = 0; i < piece_count; ++i) {
			auto const & p = pieces[i];
			if (!Set_Scissor_Safe(p.X0, p.Y0, p.X1, p.Y1)) continue;
			bgfx::setVertexBuffer(0, &buffer);
			bgfx::setTexture(0, Gpu.Sampler, Gpu.Field);
			if (pass == 1 || pass == 3) {
				bool const on = Gpu.Fresh && Picture.Cover && Gpu.W == _WorldW && Gpu.H == _WorldH;
				if (pass==3 && Picture.Time==8.f) DebugString("[VFX22] cover enabled=%d fresh=%d size=%dx%d world=%dx%d\n",int(on),int(Gpu.Fresh),Gpu.W,Gpu.H,_WorldW,_WorldH);
				float const uv[] = {Picture.OriginX,Picture.OriginY,on ? 1.0f/(SCALE*Gpu.W) : 0.0f,on ? 1.0f/(SCALE*Gpu.H) : 0.0f};
				bgfx::setUniform(Gpu.CoverView,uv);
				bgfx::setTexture(3,Gpu.CoverSampler,on ? bgfx::getTexture(Gpu.Relief) : Gpu.Empty,BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
			}
			if (pass == 0 && hasGround) {
				bgfx::setTexture(1, Gpu.Depth, bgfx::TextureHandle{depth}, BGFX_SAMPLER_POINT);
				bgfx::setTexture(2, Gpu.Surface, bgfx::TextureHandle{surface}, BGFX_SAMPLER_POINT);
			}
			bgfx::setUniform(Gpu.Clock, clock);
			if (pass == 3) bgfx::setUniform(Gpu.Hits, Picture.Hits + std::max(0,Picture.Count-LIGHTS), LIGHTS);
			bgfx::setUniform(Gpu.Sky, Picture.Palette, 4);
			bgfx::setUniform(Gpu.Strike, &Picture.Strike);
			bgfx::setUniform(Gpu.Low, low);
			bgfx::setUniform(Gpu.Mid, look[1]);
			bgfx::setUniform(Gpu.High, look[2]);
			bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
			bgfx::submit(view, Gpu.Programs[pass]);
		}
	};
	if (hasGround && (Picture.Mask & 1)) {
		if (storm) draw(0);
		for (int i = 0; i < Picture.Count; ++i) {
			draw(0, i);
			draw(0, i, nullptr, true);
		}
	}
	for (int i = 0; i < Picture.Count; ++i) {
		if (Picture.Hits[i].Age < (Picture.Materials[i] == 0 || Picture.Materials[i] == 3 ? 7 : 12)) draw(1, i);
		if (Picture.Hits[i].Age < 2.25f) draw(2, i);
	}
	for (int i = 0; i < Picture.TraceCount; ++i) draw(2, -1, &Picture.Traces[i]);
	if (storm && (Picture.Biome == 5 || (clock[1] > -625 && clock[1] < 2750))) draw(3);
}

#if defined(OPENTS_VFX_RAIN)
static void Submit_Rain(bgfx::ViewId view, int world_x, int world_y, GpuPostRect const * pieces, int piece_count)
{
	RainFrame & rf = Get_Rain_Frame();
	if (!rf.Enabled || piece_count <= 0 || _WorldW <= 0 || _WorldH <= 0) return;
	if (!Prepare() || !Ensure_Rain()) return;

	constexpr size_t LIGHT_FLOATS = size_t(RainPhysics::LIGHT_GRID_W) * size_t(RainPhysics::LIGHT_GRID_H) * 4u;
	if (rf.LightGridDirty && rf.LightGrid.size() == LIGHT_FLOATS) {
		if (Rain.LightIsFloat) {
			auto const * mem = bgfx::alloc(uint32_t(LIGHT_FLOATS * sizeof(uint16_t)));
			auto * dst = reinterpret_cast<uint16_t *>(mem->data);
			for (size_t i = 0; i < LIGHT_FLOATS; ++i) {
				dst[i] = Float_To_Half(std::max(0.0f, rf.LightGrid[i]));
			}
			bgfx::updateTexture2D(Rain.LightTex, 0, 0, 0, 0,
				uint16_t(RainPhysics::LIGHT_GRID_W), uint16_t(RainPhysics::LIGHT_GRID_H), mem);
		} else {
			auto const * mem = bgfx::alloc(uint32_t(LIGHT_FLOATS));
			uint8_t * dst = mem->data;
			for (size_t i = 0; i < LIGHT_FLOATS; ++i) {
				dst[i] = uint8_t(std::clamp(rf.LightGrid[i], 0.0f, 1.0f) * 255.0f + 0.5f);
			}
			bgfx::updateTexture2D(Rain.LightTex, 0, 0, 0, 0,
				uint16_t(RainPhysics::LIGHT_GRID_W), uint16_t(RainPhysics::LIGHT_GRID_H), mem);
		}
		rf.LightGridDirty = false;
	}

	uint16_t depth_idx = bgfx::kInvalidHandle;
	uint16_t surface_idx = bgfx::kInvalidHandle;
	uint16_t occ_idx = bgfx::kInvalidHandle;
	bool const has_depth = GpuTerrain_Get_World_Depth(&depth_idx);
	bool const has_surface = GpuTerrain_Get_World_Texture(&surface_idx, nullptr, nullptr);
	bool const has_occ = rf.OccReady && rf.OccSide > 0 && GpuLight_Get_Occluder_Texture(&occ_idx);

	SceneGrid const & grid = Scene_Grid();
	float const inv_density = 1.0f / float(std::max(grid.Density, 1));
	float const scene_h = float(grid.Density > 1 ? grid.Height : _FrameHeight);
	float const s0 = float(rf.Seed & 1023u) * 0.006135923f;
	float const s1 = float((rf.Seed >> 10) & 1023u) * 0.006135923f;
	float const s2 = float((rf.Seed >> 20) & 1023u) * 0.006135923f;
	float const inv_occ = has_occ ? (1.0f / (256.0f * float(rf.OccSide))) : 0.0f;
	float const zpix = (rf.ZPixPerLep > 0.0001f) ? rf.ZPixPerLep : ChemFluid::Z_PX_PER_LEP;

	float const u_params[4] = { rf.Precip, rf.WindSpeed, rf.WindStorm, float(rf.GameSeconds) };
	float const u_wind[4] = { rf.WindE, rf.WindN, rf.DriftAlong, rf.DriftAcross };
	float const u_view[4] = { float(world_x), float(world_y), 1.0f / float(_WorldW), 1.0f / float(_WorldH) };
	float const u_cam[4] = { rf.TacPixelX, rf.TacPixelY, zpix, rf.DepthBias };
	float const u_occ[4] = { inv_occ, inv_occ, 65535.0f / GPU_LIGHT_OCC_SCALE, has_occ ? 1.0f : 0.0f };
	float const u_grid[4] = { inv_density, bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f, float(rf.Seed & 1023u), rf.NightDark };
	float const u_seed[4] = { s0, s1, s2, scene_h };
	float const u_color[4] = { rf.BaseR, rf.BaseG, rf.BaseB, rf.SheetAlphaMax };
	float const u_flash[4] = { rf.FlashX, rf.FlashY, rf.FlashEnv, rf.FlashRadius };
	float const u_flash_col[4] = { rf.FlashR, rf.FlashG, rf.FlashB, rf.UnitProtect };
	float u_imp[RainPhysics::MAX_SHEET_IMPULSES][4] = {};
	int const imp_n = std::clamp(rf.ImpulseCount, 0, RainPhysics::MAX_SHEET_IMPULSES);
	for (int i = 0; i < imp_n; ++i) {
		u_imp[i][0] = rf.ImpPos[i][0];
		u_imp[i][1] = rf.ImpPos[i][1];
		u_imp[i][2] = rf.ImpPos[i][2];
		u_imp[i][3] = rf.ImpPos[i][3];
	}

	auto bind_rain_state = [&](bool sheet_pass) {
		bgfx::setUniform(Rain.UParams, u_params);
		bgfx::setUniform(Rain.UWind, u_wind);
		bgfx::setUniform(Rain.UView, u_view);
		bgfx::setUniform(Rain.UCam, u_cam);
		bgfx::setUniform(Rain.UOcc, u_occ);
		bgfx::setUniform(Rain.UGrid, u_grid);
		bgfx::setUniform(Rain.USeed, u_seed);
		bgfx::setUniform(Rain.UColor, u_color);
		bgfx::setUniform(Rain.UFlash, u_flash);
		bgfx::setUniform(Rain.UFlashCol, u_flash_col);
		bgfx::setUniform(Rain.UImp, u_imp, RainPhysics::MAX_SHEET_IMPULSES);
		bgfx::setTexture(1, Gpu.Depth, has_depth ? bgfx::TextureHandle{ depth_idx } : Gpu.Empty, RAIN_SAMPLER_PT);
		bgfx::setTexture(4, Rain.SLight, Rain.LightTex, RAIN_SAMPLER_LIN);
		if (sheet_pass) {
			bgfx::setTexture(0, Gpu.Sampler, Gpu.Field);
			bgfx::setTexture(2, Gpu.Surface, has_surface ? bgfx::TextureHandle{ surface_idx } : Gpu.Empty, RAIN_SAMPLER_PT);
			bgfx::setTexture(3, Rain.SOcc, has_occ ? bgfx::TextureHandle{ occ_idx } : Gpu.Empty, RAIN_SAMPLER_LIN);
		}
	};

	uint64_t const alpha_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
	uint64_t const add_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_ONE);

	// Pass 1: volumetric slanted rain sheets, rain shadow, cliff spindrift, ground spray, blast vapor.
	if (has_depth && has_surface && rf.Precip > 0.005f && rf.SheetAlphaMax > 0.001f
		&& TransientBuf::Avail_Vertices(6u, Gpu.Layout) >= 6u) {
		bgfx::TransientVertexBuffer tvb;
		bgfx::allocTransientVertexBuffer(&tvb, 6u, Gpu.Layout);
		auto * v = reinterpret_cast<Vertex *>(tvb.data);
		auto make_v = [&](float wx, float wy) {
			return Vertex{ float(world_x) + wx, float(world_y) + wy, wx, wy, {}, 0.0f, 0.0f, 0.0f, 1.0f };
		};
		v[0] = make_v(0.0f, 0.0f);
		v[1] = make_v(float(_WorldW), 0.0f);
		v[2] = make_v(float(_WorldW), float(_WorldH));
		v[3] = v[0];
		v[4] = v[2];
		v[5] = make_v(0.0f, float(_WorldH));
		for (int i = 0; i < piece_count; ++i) {
			auto const & p = pieces[i];
			if (!Set_Scissor_Safe(p.X0, p.Y0, p.X1, p.Y1)) continue;
			bgfx::setVertexBuffer(0, &tvb);
			bind_rain_state(true);
			bgfx::setState(alpha_state);
			bgfx::submit(view, Rain.Programs[0]);
		}
	}

	// Pass 2: depth-tested ballistic raindrops, splash streaks, puddle rings, mist puffs, and specular glints.
	auto submit_quads = [&](std::vector<RainVert> const & verts, uint64_t state) {
		int const total_quads = int(std::min<size_t>(verts.size() / 4u, size_t(RainPhysics::MAX_RAIN_VERTS / 4)));
		int offset = 0;
		while (offset < total_quads) {
			int const want_quads = std::min(total_quads - offset, RAIN_BATCH_QUADS);
			uint32_t const avail = TransientBuf::Avail_Vertices(uint32_t(want_quads * 4), Gpu.Layout);
			int const batch_quads = std::min(want_quads, int(avail / 4u));
			if (batch_quads <= 0) break;
			uint32_t const batch_verts = uint32_t(batch_quads * 4);
			bgfx::TransientVertexBuffer tvb;
			bgfx::allocTransientVertexBuffer(&tvb, batch_verts, Gpu.Layout);
			std::memcpy(tvb.data, verts.data() + size_t(offset) * 4u, size_t(batch_verts) * sizeof(RainVert));
			for (int i = 0; i < piece_count; ++i) {
				auto const & p = pieces[i];
				if (!Set_Scissor_Safe(p.X0, p.Y0, p.X1, p.Y1)) continue;
				bgfx::setVertexBuffer(0, &tvb);
				bgfx::setIndexBuffer(Rain.QuadIB, 0, uint32_t(batch_quads * 6));
				bind_rain_state(false);
				bgfx::setState(state);
				bgfx::submit(view, Rain.Programs[1]);
			}
			offset += batch_quads;
		}
	};

	if (has_depth) {
		submit_quads(Rain_Alpha_Verts(), alpha_state);
		submit_quads(Rain_Add_Verts(), add_state);
	}
}
#endif

#if defined(OPENTS_VFX_WATER)
static bool Ensure_Water_Copy(int w, int h)
{
	if (bgfx::isValid(Water.SceneCopyFb) && Water.CopyW == w && Water.CopyH == h) {
		return true;
	}
	Release_Water_Copy();
	int const limit = int(bgfx::getCaps()->limits.maxTextureSize);
	if (w <= 0 || h <= 0 || w > limit || h > limit) return false;
	Water.SceneCopyTex = bgfx::createTexture2D(
		uint16_t(w), uint16_t(h), false, 1, bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_RT | WATER_SAMPLER_LIN);
	if (!bgfx::isValid(Water.SceneCopyTex)) return false;
	Water.SceneCopyFb = bgfx::createFrameBuffer(1, &Water.SceneCopyTex, false);
	if (!bgfx::isValid(Water.SceneCopyFb)) {
		Release_Water_Copy();
		return false;
	}
	Water.CopyW = w;
	Water.CopyH = h;
	return true;
}

static bool Submit_Water_Copy(bgfx::ViewId view, bgfx::TextureHandle src_tex, int src_w, int src_h, int copy_w, int copy_h)
{
	if (!bgfx::isValid(src_tex) || src_w <= 0 || src_h <= 0 || copy_w <= 0 || copy_h <= 0) return false;
	if (!Prepare() || !Ensure_Water() || !Ensure_Water_Copy(copy_w, copy_h)) return false;
	if (TransientBuf::Avail_Vertices(6u, Gpu.Layout) < 6u) return false;

	bgfx::setViewFrameBuffer(view, Water.SceneCopyFb);
	bgfx::setViewRect(view, 0, 0, uint16_t(copy_w), uint16_t(copy_h));
	bgfx::setViewClear(view, BGFX_CLEAR_NONE);
	bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
	Set_View_Transform(view, copy_w, copy_h);

	bool const flipv = bgfx::getCaps()->originBottomLeft;
	float const u1 = std::min(1.0f, float(copy_w) / float(src_w));
	float const v1 = std::min(1.0f, float(copy_h) / float(src_h));
	float const vt = flipv ? 1.0f : 0.0f;
	float const vb = flipv ? (1.0f - v1) : v1;
	float const cw = float(copy_w);
	float const ch = float(copy_h);

	bgfx::TransientVertexBuffer tvb;
	bgfx::allocTransientVertexBuffer(&tvb, 6u, Gpu.Layout);
	auto * v = reinterpret_cast<Vertex *>(tvb.data);
	v[0] = { 0.0f, 0.0f, 0.0f, vt, {}, 0.0f, 0.0f, 0.0f, 1.0f };
	v[1] = { cw,   0.0f, u1,   vt, {}, 0.0f, 0.0f, 0.0f, 1.0f };
	v[2] = { cw,   ch,   u1,   vb, {}, 0.0f, 0.0f, 0.0f, 1.0f };
	v[3] = v[0];
	v[4] = v[2];
	v[5] = { 0.0f, ch,   0.0f, vb, {}, 0.0f, 0.0f, 0.0f, 1.0f };

	bgfx::setVertexBuffer(0, &tvb);
	bgfx::setTexture(1, Water.SSrc, src_tex, WATER_SAMPLER_PT);
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
	bgfx::submit(view, Water.Programs[0]);
	return true;
}

static void Upload_Water_Hydro(WaterFrame const & wf)
{
	// Upload dual-band HydroRGBA (N x 2N x 4) only when dimensions or version change.
	size_t const hydro_bytes = (wf.HydroSide > 0) ? (size_t(wf.HydroSide) * size_t(wf.HydroSide) * 2u * 4u) : 0u;
	if (wf.HydroSide > 0 && wf.HydroRGBA.size() == hydro_bytes) {
		if (!bgfx::isValid(Water.HydroTex) || Water.HydroSide != wf.HydroSide) {
			if (bgfx::isValid(Water.HydroTex)) bgfx::destroy(Water.HydroTex);
			Water.HydroTex = bgfx::createTexture2D(
				uint16_t(wf.HydroSide), uint16_t(wf.HydroSide * 2),
				false, 1, bgfx::TextureFormat::RGBA8, WATER_SAMPLER_LIN);
			Water.HydroSide = wf.HydroSide;
			Water.HydroUploaded = false;
		}
		if (bgfx::isValid(Water.HydroTex) && (!Water.HydroUploaded || Water.HydroVersionUploaded != wf.HydroVersion)) {
			bgfx::updateTexture2D(Water.HydroTex, 0, 0, 0, 0,
				uint16_t(wf.HydroSide), uint16_t(wf.HydroSide * 2),
				bgfx::copy(wf.HydroRGBA.data(), uint32_t(hydro_bytes)));
			Water.HydroVersionUploaded = wf.HydroVersion;
			Water.HydroUploaded = true;
		}
	}

	// Upload POINT-sampled TierRGBA (N x N x 4: tierByte, 4x4 subcell mask, plungeJetAngle).
	size_t const tier_bytes = (wf.HydroSide > 0) ? (size_t(wf.HydroSide) * size_t(wf.HydroSide) * 4u) : 0u;
	if (wf.HydroSide > 0 && wf.TierRGBA.size() == tier_bytes) {
		if (!bgfx::isValid(Water.TierTex) || Water.TierSide != wf.HydroSide) {
			if (bgfx::isValid(Water.TierTex)) bgfx::destroy(Water.TierTex);
			Water.TierTex = bgfx::createTexture2D(
				uint16_t(wf.HydroSide), uint16_t(wf.HydroSide),
				false, 1, bgfx::TextureFormat::RGBA8, WATER_SAMPLER_PT);
			Water.TierSide = wf.HydroSide;
			Water.TierUploaded = false;
		}
		if (bgfx::isValid(Water.TierTex) && (!Water.TierUploaded || Water.TierVersionUploaded != wf.HydroVersion)) {
			bgfx::updateTexture2D(Water.TierTex, 0, 0, 0, 0,
				uint16_t(wf.HydroSide), uint16_t(wf.HydroSide),
				bgfx::copy(wf.TierRGBA.data(), uint32_t(tier_bytes)));
			Water.TierVersionUploaded = wf.HydroVersion;
			Water.TierUploaded = true;
		}
	}

	// Upload camera-centered 4x FineDepthRG (SIM_N x SIM_N x 2 RG8).
	constexpr size_t FINE_BYTES = size_t(WaterPhysics::SIM_N) * size_t(WaterPhysics::SIM_N) * 2u;
	if (wf.FineDepthRG.size() == FINE_BYTES) {
		if (!bgfx::isValid(Water.FineDepthTex)) {
			Water.FineDepthTex = bgfx::createTexture2D(
				uint16_t(WaterPhysics::SIM_N), uint16_t(WaterPhysics::SIM_N),
				false, 1, bgfx::TextureFormat::RG8, WATER_SAMPLER_LIN);
			Water.FineDepthUploaded = false;
		}
		if (bgfx::isValid(Water.FineDepthTex) && (!Water.FineDepthUploaded || Water.FineDepthVersionUploaded != wf.FineDepthVersion)) {
			bgfx::updateTexture2D(Water.FineDepthTex, 0, 0, 0, 0,
				uint16_t(WaterPhysics::SIM_N), uint16_t(WaterPhysics::SIM_N),
				bgfx::copy(wf.FineDepthRG.data(), uint32_t(FINE_BYTES)));
			Water.FineDepthVersionUploaded = wf.FineDepthVersion;
			Water.FineDepthUploaded = true;
		}
	}
}

static int Pack_Water_Impacts(WaterFrame const & wf,
	float (&u_ipos)[WaterPhysics::MAX_SHADER_IMPACTS][4],
	float (&u_imeta)[WaterPhysics::MAX_SHADER_IMPACTS][4],
	float (&u_ikin)[WaterPhysics::MAX_SHADER_IMPACTS][4])
{
	int const imp_count = std::clamp(wf.ImpactCount, 0, WaterPhysics::MAX_SHADER_IMPACTS);
	for (int i = 0; i < imp_count; ++i) {
		WaterImpact const & wi = wf.Impacts[i];
		u_ipos[i][0] = wi.WX;
		u_ipos[i][1] = wi.WY;
		u_ipos[i][2] = wi.WaveSpeedLepS;
		u_ipos[i][3] = wi.Age;
		u_imeta[i][0] = wi.Strength;
		u_imeta[i][1] = wi.MaxAge;
		u_imeta[i][2] = wi.TCollapse;
		u_imeta[i][3] = wi.FootprintLep;
		u_ikin[i][0] = wi.SkewCellX;
		u_ikin[i][1] = wi.SkewCellY;
		u_ikin[i][2] = wi.SiltK;
		u_ikin[i][3] = WaterPhysics::Impact_Effective_Height(
			wi.Age, wi.CrownDur, wi.CrownMaxH, wi.TCollapse, wi.JetDur, wi.JetMaxH);
	}
	return imp_count;
}

static void Submit_Water_Sim(bgfx::ViewId base_view)
{
	WaterFrame const & wf = Get_Water_Frame();
	if (!wf.Enabled || !Prepare() || !Ensure_Water() || !Water.SimReady) return;
	Upload_Water_Hydro(wf);

	int const dx = wf.SimOriginCellX - Water.SimOriginX;
	int const dy = wf.SimOriginCellY - Water.SimOriginY;
	bool const do_reset = wf.SimReset || !Water.SimInitialized || std::abs(dx) > 48 || std::abs(dy) > 48;
	float const sim_dt = do_reset ? 0.0f : std::clamp(wf.SimDt, 0.0f, 0.05f);
	if (sim_dt <= 1.0e-5f && !do_reset) return;
	if (TransientBuf::Avail_Vertices(6u, Gpu.Layout) < 6u) return;

	uint16_t field_idx = bgfx::kInvalidHandle;
	uint16_t disp_idx = bgfx::kInvalidHandle;
	float disp_params[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	bool const has_field = wf.FieldSide > 0 && GpuTerrain_Get_Water_Field(&field_idx);
	bool const has_hydro = bgfx::isValid(Water.HydroTex) && Water.HydroUploaded;
	bool const has_tier = bgfx::isValid(Water.TierTex) && Water.TierUploaded;
	bool const has_disp = WaterDisp::Get(&disp_idx, disp_params);
	if (!has_disp) {
		disp_params[0] = disp_params[1] = disp_params[2] = disp_params[3] = 0.0f;
	}

	float const shift_x = do_reset ? 0.0f : float(dx * int(WaterPhysics::SIM_TEXELS_PER_CELL));
	float const shift_y = do_reset ? 0.0f : float(dy * int(WaterPhysics::SIM_TEXELS_PER_CELL));
	float const inv_field = has_field ? (1.0f / float(wf.FieldSide)) : 0.0f;
	float const u_origin_shifted[4] = { float(wf.SimOriginCellX), float(wf.SimOriginCellY), shift_x, shift_y };
	float const u_origin_local[4] = { float(wf.SimOriginCellX), float(wf.SimOriginCellY), 0.0f, 0.0f };
	float const u_step[4] = { sim_dt, do_reset ? 1.0f : 0.0f, wf.Wet, wf.SeaState };
	float const u_time[4] = { float(wf.GameSeconds), wf.WaterClock, wf.FlowClock, wf.SeaOffset };
	float const u_grid[4] = { 1.0f, bgfx::getCaps()->originBottomLeft ? 1.0f : 0.0f, has_field ? float(wf.FieldSide) : 0.0f, inv_field };
	float u_ipos[WaterPhysics::MAX_SHADER_IMPACTS][4] = {};
	float u_imeta[WaterPhysics::MAX_SHADER_IMPACTS][4] = {};
	float u_ikin[WaterPhysics::MAX_SHADER_IMPACTS][4] = {};
	int const imp_count = Pack_Water_Impacts(wf, u_ipos, u_imeta, u_ikin);
	float const u_storm[4] = { wf.StormTint[0], wf.StormTint[1], wf.StormTint[2], float(imp_count) };

	int const sim_n = WaterPhysics::SIM_N;
	float const sn = float(sim_n);
	bgfx::TransientVertexBuffer tvb;
	bgfx::allocTransientVertexBuffer(&tvb, 6u, Gpu.Layout);
	auto * v = reinterpret_cast<Vertex *>(tvb.data);
	v[0] = { 0.0f, 0.0f, 0.0f, 0.0f, {}, 0.0f, 0.0f, 0.0f, 1.0f };
	v[1] = { sn,   0.0f, 1.0f, 0.0f, {}, 0.0f, 0.0f, 0.0f, 1.0f };
	v[2] = { sn,   sn,   1.0f, 1.0f, {}, 0.0f, 0.0f, 0.0f, 1.0f };
	v[3] = v[0];
	v[4] = v[2];
	v[5] = { 0.0f, sn,   0.0f, 1.0f, {}, 0.0f, 0.0f, 0.0f, 1.0f };

	uint64_t const sim_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A;
	auto run_pass = [&](bgfx::ViewId view, bgfx::FrameBufferHandle dst_fb, int prog_idx,
		float const * u_origin, bgfx::TextureHandle tex0, bgfx::TextureHandle tex1) {
		bgfx::setViewFrameBuffer(view, dst_fb);
		bgfx::setViewClear(view, BGFX_CLEAR_NONE);
		bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
		Set_View_Transform(view, sim_n, sim_n);
		bgfx::setVertexBuffer(0, &tvb);
		bgfx::setUniform(Water.UWsimOrigin, u_origin);
		bgfx::setUniform(Water.UWsimStep, u_step);
		bgfx::setUniform(Water.UTime, u_time);
		bgfx::setUniform(Water.UGrid, u_grid);
		bgfx::setUniform(Water.UDisp, disp_params);
		bgfx::setUniform(Water.UStorm, u_storm);
		if (prog_idx == 0) {
			bgfx::setUniform(Water.UImpPos, u_ipos, WaterPhysics::MAX_SHADER_IMPACTS);
			bgfx::setUniform(Water.UImpMeta, u_imeta, WaterPhysics::MAX_SHADER_IMPACTS);
			bgfx::setUniform(Water.UImpKin, u_ikin, WaterPhysics::MAX_SHADER_IMPACTS);
		}
		bgfx::setTexture(1, Water.SWsim0, bgfx::isValid(tex0) ? tex0 : Gpu.Empty, WATER_SAMPLER_PT);
		bgfx::setTexture(2, Water.SWsim1, bgfx::isValid(tex1) ? tex1 : Gpu.Empty, WATER_SAMPLER_PT);
		bgfx::setTexture(4, Water.SField, has_field ? bgfx::TextureHandle{ field_idx } : Gpu.Empty, WATER_SAMPLER_LIN);
		bgfx::setTexture(5, Water.SHydro, has_hydro ? Water.HydroTex : Gpu.Empty, WATER_SAMPLER_LIN);
		bgfx::setTexture(6, Water.STier, has_tier ? Water.TierTex : Gpu.Empty, WATER_SAMPLER_PT);
		bgfx::setTexture(9, Water.SDisp, has_disp ? bgfx::TextureHandle{ disp_idx } : Gpu.Empty, has_disp ? BGFX_SAMPLER_NONE : WATER_SAMPLER_LIN);
		bgfx::setState(sim_state);
		bgfx::submit(view, Water.SimPrograms[prog_idx]);
	};

	int const curVel = Water.SimCur;
	int const dstVel = 1 - curVel;
	int const p0 = Water.SimPresCur;
	int const p1 = 1 - p0;

	// Pass 0 (adv): vel[curVel], vp[p0] -> vel[dstVel] (shifted from previous origin).
	run_pass(bgfx::ViewId(base_view + 0), Water.SimVelFoamFb[dstVel], 0, u_origin_shifted,
		bgfx::getTexture(Water.SimVelFoamFb[curVel]), bgfx::getTexture(Water.SimVortPresFb[p0]));
	// Pass 1 (div): vel[dstVel] (local), vp[p0] (shifted warm-start) -> vp[p1].
	run_pass(bgfx::ViewId(base_view + 1), Water.SimVortPresFb[p1], 1, u_origin_shifted,
		bgfx::getTexture(Water.SimVelFoamFb[dstVel]), bgfx::getTexture(Water.SimVortPresFb[p0]));
	// Passes 2..5 (4x Jacobi pres): p1 -> p0 -> p1 -> p0 -> p1.
	run_pass(bgfx::ViewId(base_view + 2), Water.SimVortPresFb[p0], 2, u_origin_local,
		BGFX_INVALID_HANDLE, bgfx::getTexture(Water.SimVortPresFb[p1]));
	run_pass(bgfx::ViewId(base_view + 3), Water.SimVortPresFb[p1], 2, u_origin_local,
		BGFX_INVALID_HANDLE, bgfx::getTexture(Water.SimVortPresFb[p0]));
	run_pass(bgfx::ViewId(base_view + 4), Water.SimVortPresFb[p0], 2, u_origin_local,
		BGFX_INVALID_HANDLE, bgfx::getTexture(Water.SimVortPresFb[p1]));
	run_pass(bgfx::ViewId(base_view + 5), Water.SimVortPresFb[p1], 2, u_origin_local,
		BGFX_INVALID_HANDLE, bgfx::getTexture(Water.SimVortPresFb[p0]));
	// Pass 6 (proj): vel[dstVel], vp[p1] -> vel[curVel] (latest projected output).
	run_pass(bgfx::ViewId(base_view + 6), Water.SimVelFoamFb[curVel], 3, u_origin_local,
		bgfx::getTexture(Water.SimVelFoamFb[dstVel]), bgfx::getTexture(Water.SimVortPresFb[p1]));

	Water.SimPresCur = p1;
	Water.SimOriginX = wf.SimOriginCellX;
	Water.SimOriginY = wf.SimOriginCellY;
	Water.SimInitialized = true;
}

static void Submit_Water(bgfx::ViewId view, int world_x, int world_y, GpuPostRect const * pieces, int piece_count,
	int copy_w, int copy_h, bool dense, int grid_x, int grid_y, int grid_density)
{
	WaterFrame const & wf = Get_Water_Frame();
	if (!wf.Enabled || piece_count <= 0 || _WorldW <= 0 || _WorldH <= 0 || copy_w <= 0 || copy_h <= 0) return;
	if (!Prepare() || !Ensure_Water() || !bgfx::isValid(Water.SceneCopyTex)) return;

	Upload_Water_Hydro(wf);

	// Copy Rain.LightGrid into Water.LightTex without ever clearing rf.LightGridDirty.
	RainFrame const & rf = Get_Rain_Frame();
	constexpr size_t LIGHT_FLOATS = size_t(RainPhysics::LIGHT_GRID_W) * size_t(RainPhysics::LIGHT_GRID_H) * 4u;
	if (rf.LightGrid.size() == LIGHT_FLOATS
		&& (!Water.LightUploaded || Water.LastLightSec != wf.GameSeconds
			|| Water.LastLightTacX != wf.TacPixelX || Water.LastLightTacY != wf.TacPixelY)) {
		if (Water.LightIsFloat) {
			auto const * mem = bgfx::alloc(uint32_t(LIGHT_FLOATS * sizeof(uint16_t)));
			auto * dst = reinterpret_cast<uint16_t *>(mem->data);
			for (size_t i = 0; i < LIGHT_FLOATS; ++i) {
				dst[i] = Float_To_Half(std::max(0.0f, rf.LightGrid[i]));
			}
			bgfx::updateTexture2D(Water.LightTex, 0, 0, 0, 0,
				uint16_t(RainPhysics::LIGHT_GRID_W), uint16_t(RainPhysics::LIGHT_GRID_H), mem);
		} else {
			auto const * mem = bgfx::alloc(uint32_t(LIGHT_FLOATS));
			uint8_t * dst = mem->data;
			for (size_t i = 0; i < LIGHT_FLOATS; ++i) {
				dst[i] = uint8_t(std::clamp(rf.LightGrid[i], 0.0f, 1.0f) * 255.0f + 0.5f);
			}
			bgfx::updateTexture2D(Water.LightTex, 0, 0, 0, 0,
				uint16_t(RainPhysics::LIGHT_GRID_W), uint16_t(RainPhysics::LIGHT_GRID_H), mem);
		}
		Water.LightUploaded = true;
		Water.LastLightSec = wf.GameSeconds;
		Water.LastLightTacX = wf.TacPixelX;
		Water.LastLightTacY = wf.TacPixelY;
	}

	uint16_t depth_idx = bgfx::kInvalidHandle;
	uint16_t surface_idx = bgfx::kInvalidHandle;
	uint16_t field_idx = bgfx::kInvalidHandle;
	uint16_t geom_idx = bgfx::kInvalidHandle;
	uint16_t occ_idx = bgfx::kInvalidHandle;
	uint16_t disp_idx = bgfx::kInvalidHandle;
	float disp_params[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

	bool const has_depth = GpuTerrain_Get_World_Depth(&depth_idx);
	bool const has_surface = GpuTerrain_Get_World_Texture(&surface_idx, nullptr, nullptr);
	bool const has_field = wf.FieldSide > 0 && GpuTerrain_Get_Water_Field(&field_idx);
	bool const has_hydro = bgfx::isValid(Water.HydroTex) && Water.HydroUploaded;
	bool const has_tier = bgfx::isValid(Water.TierTex) && Water.TierUploaded;
	bool const has_fine = bgfx::isValid(Water.FineDepthTex) && Water.FineDepthUploaded;
	bool const has_geom = GpuTerrain_Get_World_Geom(&geom_idx);
	bool const has_occ = wf.OccReady && wf.FieldSide > 0 && GpuLight_Get_Occluder_Texture(&occ_idx);
	bool const has_disp = WaterDisp::Get(&disp_idx, disp_params);
	if (!has_disp) {
		disp_params[0] = disp_params[1] = disp_params[2] = disp_params[3] = 0.0f;
	}

	SceneGrid const & grid = Scene_Grid();
	float const inv_density = 1.0f / float(std::max(grid.Density, 1));
	bool const origin_bl = bgfx::getCaps()->originBottomLeft;
	float const scene_h = float(dense ? grid.Height : _FrameHeight);
	float const inv_cw = 1.0f / float(copy_w);
	float const inv_ch = 1.0f / float(copy_h);
	float map_sx = dense ? (float(grid_density) * inv_cw) : inv_cw;
	float map_sy = dense ? (float(grid_density) * inv_ch) : inv_ch;
	float map_ox = dense ? (float(world_x - grid_x) * float(grid_density) * inv_cw) : (float(world_x) * inv_cw);
	float map_oy = dense ? (float(world_y - grid_y) * float(grid_density) * inv_ch) : (float(world_y) * inv_ch);
	if (origin_bl) {
		map_oy = 1.0f - map_oy;
		map_sy = -map_sy;
	}

	float const inv_field = has_field ? (1.0f / float(wf.FieldSide)) : ((wf.HydroSide > 0) ? (1.0f / float(wf.HydroSide)) : 0.0f);
	float const inv_occ = has_occ ? (1.0f / (256.0f * float(wf.FieldSide))) : 0.0f;
	float const zpix = (wf.ZPixPerLep > 0.0001f) ? wf.ZPixPerLep : ChemFluid::Z_PX_PER_LEP;

	int const light_count = std::clamp(wf.LightCount, 0, WaterPhysics::MAX_WATER_LIGHTS);
	float u_lpos[WaterPhysics::MAX_WATER_LIGHTS][4] = {};
	float u_lcol[WaterPhysics::MAX_WATER_LIGHTS][4] = {};
	for (int i = 0; i < light_count; ++i) {
		WaterLight const & wl = wf.Lights[i];
		float const ground_row = (wl.WX + wl.WY) * (12.0f / 256.0f) - 0.5f - wf.TacPixelY;
		float const screen_x = (wl.WX - wl.WY) * (24.0f / 256.0f) - 0.5f - wf.TacPixelX;
		float const lift_px = wl.WZ * zpix;
		float const reach_px = std::max(wl.Reach * (24.0f / 256.0f), 16.0f);
		u_lpos[i][0] = screen_x;
		u_lpos[i][1] = ground_row - lift_px;
		u_lpos[i][2] = lift_px;
		u_lpos[i][3] = reach_px;
		u_lcol[i][0] = wl.R;
		u_lcol[i][1] = wl.G;
		u_lcol[i][2] = wl.B;
		u_lcol[i][3] = wl.Strength;
	}

	float u_ipos[WaterPhysics::MAX_SHADER_IMPACTS][4] = {};
	float u_imeta[WaterPhysics::MAX_SHADER_IMPACTS][4] = {};
	float u_ikin[WaterPhysics::MAX_SHADER_IMPACTS][4] = {};
	int const imp_count = Pack_Water_Impacts(wf, u_ipos, u_imeta, u_ikin);

	float const u_time[4] = { float(wf.GameSeconds), wf.WaterClock, wf.FlowClock, wf.SeaOffset };
	float const u_env[4] = { wf.WindX, wf.WindY, wf.Wind, wf.SeaState };
	float const u_wx[4] = { wf.Wet, wf.Rain, wf.Night, wf.Ion };
	float const u_view[4] = { float(world_x), float(world_y), 1.0f / float(_WorldW), 1.0f / float(_WorldH) };
	float const u_cam[4] = { wf.TacPixelX, wf.TacPixelY, zpix, wf.DepthBias };
	float const u_smap[4] = { map_sx, map_sy, map_ox, map_oy };
	float const u_grid[4] = { inv_density, origin_bl ? 1.0f : 0.0f, has_field ? float(wf.FieldSide) : 0.0f, inv_field };
	float const u_occ[4] = { inv_occ, inv_occ, 65535.0f / GPU_LIGHT_OCC_SCALE, has_occ ? 1.0f : 0.0f };
	float const u_sky[4] = { wf.SkyRel[0], wf.SkyRel[1], wf.SkyRel[2], wf.Flash };
	float const u_sun[4] = { wf.SunDir[0], wf.SunDir[1], wf.SunDir[2], wf.SunUp };
	float const u_suncol[4] = { wf.SunRel[0], wf.SunRel[1], wf.SunRel[2], wf.LowSun };
	float const u_moon[4] = { wf.MoonDir[0], wf.MoonDir[1], wf.MoonDir[2], wf.MoonStrength };
	float const u_tint0[4] = { wf.ShallowTint[0], wf.ShallowTint[1], wf.ShallowTint[2], wf.SnowTheatre ? 1.0f : 0.0f };
	float const u_tint1[4] = { wf.DeepTint[0], wf.DeepTint[1], wf.DeepTint[2], scene_h };
	float const u_tint2[4] = { wf.BedTint[0], wf.BedTint[1], wf.BedTint[2], float(light_count) };
	float const u_storm[4] = { wf.StormTint[0], wf.StormTint[1], wf.StormTint[2], float(imp_count) };
	bool const sim_active = Water.SimReady && Water.SimInitialized && Water.SimIsFloat;
	float const u_wsim_origin[4] = { float(Water.SimOriginX), float(Water.SimOriginY), sim_active ? 1.0f : 0.0f, 0.0f };
	float const u_wsim_step[4] = { wf.SimDt, 0.0f, wf.Wet, wf.SeaState };

	auto bind_water_state = [&](bool surf_pass) {
		bgfx::setUniform(Water.UTime, u_time);
		bgfx::setUniform(Water.UEnv, u_env);
		bgfx::setUniform(Water.UWx, u_wx);
		bgfx::setUniform(Water.UView, u_view);
		bgfx::setUniform(Water.UCam, u_cam);
		bgfx::setUniform(Water.USceneMap, u_smap);
		bgfx::setUniform(Water.UGrid, u_grid);
		bgfx::setUniform(Water.UOcc, u_occ);
		bgfx::setUniform(Water.UDisp, disp_params);
		bgfx::setUniform(Water.USky, u_sky);
		bgfx::setUniform(Water.USun, u_sun);
		bgfx::setUniform(Water.USunCol, u_suncol);
		bgfx::setUniform(Water.UMoon, u_moon);
		bgfx::setUniform(Water.UTint0, u_tint0);
		bgfx::setUniform(Water.UTint1, u_tint1);
		bgfx::setUniform(Water.UTint2, u_tint2);
		bgfx::setUniform(Water.UStorm, u_storm);
		bgfx::setUniform(Water.UWsimOrigin, u_wsim_origin);
		bgfx::setUniform(Water.UWsimStep, u_wsim_step);
		bgfx::setUniform(Water.ULightPos, u_lpos, WaterPhysics::MAX_WATER_LIGHTS);
		bgfx::setUniform(Water.ULightCol, u_lcol, WaterPhysics::MAX_WATER_LIGHTS);
		if (surf_pass) {
			bgfx::setUniform(Water.UImpPos, u_ipos, WaterPhysics::MAX_SHADER_IMPACTS);
			bgfx::setUniform(Water.UImpMeta, u_imeta, WaterPhysics::MAX_SHADER_IMPACTS);
			bgfx::setUniform(Water.UImpKin, u_ikin, WaterPhysics::MAX_SHADER_IMPACTS);
		}

		bgfx::setTexture(0, Gpu.Sampler, Gpu.Field);
		bgfx::setTexture(1, Gpu.Depth, has_depth ? bgfx::TextureHandle{ depth_idx } : Gpu.Empty, WATER_SAMPLER_PT);
		bgfx::setTexture(2, Gpu.Surface, has_surface ? bgfx::TextureHandle{ surface_idx } : Gpu.Empty, WATER_SAMPLER_PT);
		if (surf_pass) {
			bgfx::setTexture(3, Water.SScene, Water.SceneCopyTex, WATER_SAMPLER_LIN);
			bgfx::setTexture(4, Water.SField, has_field ? bgfx::TextureHandle{ field_idx } : Gpu.Empty, WATER_SAMPLER_LIN);
			bgfx::setTexture(5, Water.SHydro, has_hydro ? Water.HydroTex : Gpu.Empty, WATER_SAMPLER_LIN);
			bgfx::setTexture(6, Water.SGeom, has_geom ? bgfx::TextureHandle{ geom_idx } : Gpu.Empty, WATER_SAMPLER_PT);
			bgfx::setTexture(7, Water.SOcc, has_occ ? bgfx::TextureHandle{ occ_idx } : Gpu.Empty, WATER_SAMPLER_LIN);
			bgfx::setTexture(8, Water.STier, has_tier ? Water.TierTex : Gpu.Empty, WATER_SAMPLER_PT);
			bgfx::setTexture(9, Water.SDisp, has_disp ? bgfx::TextureHandle{ disp_idx } : Gpu.Empty, has_disp ? BGFX_SAMPLER_NONE : WATER_SAMPLER_LIN);
			bgfx::setTexture(10, Water.SLight, Water.LightTex, WATER_SAMPLER_LIN);
			bgfx::setTexture(11, Water.SWaterSim, sim_active ? bgfx::getTexture(Water.SimVelFoamFb[Water.SimCur]) : Gpu.Empty, WATER_SAMPLER_PT);
			bgfx::setTexture(12, Water.SVort, sim_active ? bgfx::getTexture(Water.SimVortPresFb[Water.SimPresCur]) : Gpu.Empty, WATER_SAMPLER_PT);
			bgfx::setTexture(13, Water.SFineDepth, has_fine ? Water.FineDepthTex : Gpu.Empty, WATER_SAMPLER_LIN);
		} else {
			bgfx::setTexture(3, Water.SScene, Water.SceneCopyTex, WATER_SAMPLER_LIN);
			bgfx::setTexture(4, Water.SLight, Water.LightTex, WATER_SAMPLER_LIN);
			bgfx::setTexture(5, Water.SHydro, has_hydro ? Water.HydroTex : Gpu.Empty, WATER_SAMPLER_LIN);
			bgfx::setTexture(11, Water.SWaterSim, sim_active ? bgfx::getTexture(Water.SimVelFoamFb[Water.SimCur]) : Gpu.Empty, WATER_SAMPLER_PT);
		}
	};

	uint64_t const alpha_state = BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);

	// Pass 2: physical water surface, rapids, caustics, SSS, dynamically lit reflections, light pillars, whitewater.
	if (has_depth && has_surface && TransientBuf::Avail_Vertices(6u, Gpu.Layout) >= 6u) {
		bgfx::TransientVertexBuffer tvb;
		bgfx::allocTransientVertexBuffer(&tvb, 6u, Gpu.Layout);
		auto * v = reinterpret_cast<Vertex *>(tvb.data);
		auto make_v = [&](float wx, float wy) {
			return Vertex{ float(world_x) + wx, float(world_y) + wy, wx, wy, {}, 0.0f, 0.0f, 0.0f, 1.0f };
		};
		v[0] = make_v(0.0f, 0.0f);
		v[1] = make_v(float(_WorldW), 0.0f);
		v[2] = make_v(float(_WorldW), float(_WorldH));
		v[3] = v[0];
		v[4] = v[2];
		v[5] = make_v(0.0f, float(_WorldH));
		for (int i = 0; i < piece_count; ++i) {
			auto const & p = pieces[i];
			if (!Set_Scissor_Safe(p.X0, p.Y0, p.X1, p.Y1)) continue;
			bgfx::setVertexBuffer(0, &tvb);
			bind_water_state(true);
			bgfx::setState(alpha_state);
			bgfx::submit(view, Water.Programs[1]);
		}
	}

	// Pass 3: depth-tested waterfall curtains, plunge boil crowns, leaping spray droplets, and mist plumes.
	auto submit_water_quads = [&](std::vector<WaterVert> const & verts) {
		int const total_quads = int(std::min<size_t>(verts.size() / 4u, size_t(WaterPhysics::MAX_WATER_VERTS / 4)));
		int offset = 0;
		while (offset < total_quads) {
			int const want_quads = std::min(total_quads - offset, WATER_BATCH_QUADS);
			uint32_t const avail = TransientBuf::Avail_Vertices(uint32_t(want_quads * 4), Gpu.Layout);
			int const batch_quads = std::min(want_quads, int(avail / 4u));
			if (batch_quads <= 0) break;
			uint32_t const batch_verts = uint32_t(batch_quads * 4);
			bgfx::TransientVertexBuffer tvb;
			bgfx::allocTransientVertexBuffer(&tvb, batch_verts, Gpu.Layout);
			std::memcpy(tvb.data, verts.data() + size_t(offset) * 4u, size_t(batch_verts) * sizeof(WaterVert));
			for (int i = 0; i < piece_count; ++i) {
				auto const & p = pieces[i];
				if (!Set_Scissor_Safe(p.X0, p.Y0, p.X1, p.Y1)) continue;
				bgfx::setVertexBuffer(0, &tvb);
				bgfx::setIndexBuffer(Water.QuadIB, 0, uint32_t(batch_quads * 6));
				bind_water_state(false);
				bgfx::setState(alpha_state);
				bgfx::submit(view, Water.Programs[2]);
			}
			offset += batch_quads;
		}
	};

	if (has_depth) {
		submit_water_quads(Water_Fall_Verts());
		submit_water_quads(Water_Spray_Verts());
	}
}
#endif

}
#endif



/// <summary>
/// GPU world view, pre-UI stage: FLASH lights / HDR resolve, tracers, muzzle flames, zone tint,
/// sky clouds, and soft shroud. Drawn before the 3D AA + CAS pass and before any 2D HUD layers.
/// </summary>
static void Submit_World_Pre_Ui(bgfx::ViewId view, OverlayPiece const * pieces, int piece_count, bool clear_alpha, bool draw_shroud = false)
{
#if OPENTS_GPU_TERRAIN
	if (piece_count <= 0) {
		return;
	}
	int const world_x = _WorldX + _WorldShakeX;
	int const world_y = _WorldY + _WorldShakeY;
	// HDR10 output with highlights raised: alpha 0 marks the world, and every interface layer below writes
	// its coverage back into alpha, so the encode pass raises world pixels only.
	bool const mark_world = Hdr_Raises_Highlights();

	// Tracers and projectile glows: light, so after every weather operation and under the
	// interface sprite layer (no grade, cloud, dust or flash reaches them).
	{
		GpuPostRect light_pieces[MAX_OVERLAY_PIECES];
		for (int pi = 0; pi < piece_count; pi++) {
			light_pieces[pi] = { pieces[pi].X0, pieces[pi].Y0, pieces[pi].X1, pieces[pi].Y1 };
		}
		int const light_count = Clip_Pieces_To_Map(light_pieces, piece_count);
		if (mark_world) {
			for (int pi = 0; pi < light_count; pi++) {
				GpuPostRect const & p = light_pieces[pi];
				if (Set_Scissor_Safe(p.X0, p.Y0, p.X1, p.Y1)) {
					Submit_Quad(view, _FrameTexture, 0.0f, 0.0f, (float)_FrameWidth, (float)_FrameHeight, BGFX_SAMPLER_POINT,
						false, BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ZERO));
				}
			}
		}
		// The light pass's FLASH list (gpulight.h: muzzle flashes, explosions, laser ends, sonic
		// waves, firestorm and laser fence glows), where the transient glows were drawn: after the
		// weather and the haze, ungraded, under the tracers, the shroud and the interface. With
		// the simulated HDR (energy and bloom submitted this present) its resolve goes here; else
		// the screen blend as before. Under a dimming shell backdrop both are dimmed with the world.
		float const brightness = std::clamp(_OverlayBrightness, 0.0f, 1.0f);
		uint16_t depth_idx = bgfx::kInvalidHandle;
		uint16_t world_idx = bgfx::kInvalidHandle;
		bool const dense = Scene_Grid().Density > 1;
		bool const resolved = light_count > 0 && bgfx::isValid(_SceneTarget)
			&& GpuLight_Submit_Hdr_Resolve(view, bgfx::getTexture(dense ? _DenseScene : _SceneTarget).idx, _FrameWidth, _FrameHeight, world_x, world_y, light_pieces, light_count, brightness);
		if (light_count > 0 && !resolved && GpuTerrain_Get_World_Depth(&depth_idx) && GpuTerrain_Get_World_Texture(&world_idx, nullptr, nullptr)) {
			GpuLight_Submit(GPU_LIGHT_FLASH, view, world_x, world_y, depth_idx, world_idx, light_pieces, light_count, brightness);
		}
		if (light_count > 0) {
			GpuPost_Submit_Light_Fx(view, world_x, world_y, light_pieces, light_count, brightness);
			// The 3D vehicles' muzzle flames; those over the magnified 1x scene are drawn with their guns (GpuMesh_Submit_Zoom).
			if (GpuMuzzle_Has_Draws() && (_HdZoomActive || dense || !Zoom_Detail_On())) {
				uint16_t flame_depth = bgfx::kInvalidHandle;
				if (!GpuTerrain_Get_World_Depth(&flame_depth)) {
					flame_depth = bgfx::kInvalidHandle;
				}
				GpuMuzzle_Submit_World(view, world_x, world_y, light_pieces, light_count, flame_depth, _WorldW, _WorldH, brightness);
			}
			GpuPost_Submit_Zone_Tint(view, world_x, world_y, light_pieces, light_count, brightness);
#if defined(OPENTS_VFX_DEMO)
			VfxDemo::Submit(view, world_x, world_y, light_pieces, light_count);
#endif
		}
	}

	// The sky cloud layer: over the world, its weather, glows and flashes; under the shroud and the interface.
	Submit_Sky_Clouds(view, pieces, piece_count);

	// Clear world alpha to 0 inside world_pieces so AA/CAS, zoom filters, and HDR10
	// distinguish world pixels (alpha 0) from interface/sidebar/dialog pixels (alpha > 0).
	if (clear_alpha && Ensure_Dim_Texture()) {
		for (int pi = 0; pi < piece_count; pi++) {
			OverlayPiece const & piece = pieces[pi];
			if (Set_Scissor_Safe(piece.X0, piece.Y0, piece.X1, piece.Y1)) {
				Submit_Quad(view, _DimTexture, (float)_WorldX, (float)_WorldY, (float)_WorldW, (float)_WorldH,
					BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT, false,
					BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ZERO));
			}
		}
	}

	// Only fallback paths that cannot defer shroud past AA/zoom draw shroud here; normal GPU world paths
	// draw shroud strictly after AA/CAS (and after zoom + zoomed AA on zoomed views) and strictly before UI.
	if (draw_shroud) {
		Submit_Shroud_Overlay(view, 0, 0, _FrameWidth, _FrameHeight);
	}
#else
	(void)view;
	(void)pieces;
	(void)piece_count;
	(void)clear_alpha;
	(void)draw_shroud;
#endif
}


/// <summary>
/// GPU world view, 2D HUD / interface stage: drawn strictly AFTER the unzoomed 3D AA + CAS pass
/// so health bars, pips, selection brackets, order lines, and text are never blurred or sharpened.
/// </summary>
static void Submit_World_Ui(bgfx::ViewId view, OverlayPiece const * pieces, int piece_count, bool mark_interface)
{
#if OPENTS_GPU_TERRAIN
	if (piece_count <= 0) {
		return;
	}
	bool const dimmed = _OverlayBrightness < 0.999f;
	int const world_x = _WorldX + _WorldShakeX;
	int const world_y = _WorldY + _WorldShakeY;
	bool const mark_world = Hdr_Raises_Highlights();
	uint64_t const interface_alpha = (mark_world || mark_interface) ? BGFX_STATE_WRITE_A : 0;
	_WfMarked = mark_interface;

	// The line round selected units goes under the bars and the rest of the interface; a magnified view draws it at the screen's own size.
	if (!_ZoomOn) {
		for (int pi = 0; pi < piece_count; pi++) {
			int const clip[4] = { pieces[pi].X0, pieces[pi].Y0, pieces[pi].X1, pieces[pi].Y1 };
			Submit_Unit_Outline(view, (float)world_x, (float)world_y, 1.0f, 1.0f, clip, interface_alpha);
		}
	}

	uint16_t ui_idx = bgfx::kInvalidHandle;
	int ui_w = 0;
	int ui_h = 0;
	if (GpuSprite_Get_Ui_Texture(&ui_idx, &ui_w, &ui_h) && ui_w == _WorldW && ui_h == _WorldH) {
		bgfx::TextureHandle const ui = { ui_idx };
		bool const flipv = bgfx::getCaps()->originBottomLeft;
		uint32_t const level = uint32_t(std::clamp(_OverlayBrightness, 0.0f, 1.0f) * 255.0f + 0.5f);
		uint32_t const factor = (level << 24) | (level << 16) | (level << 8) | 0xFFu;
		uint64_t const state = interface_alpha | (dimmed
			? (BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_FACTOR, BGFX_STATE_BLEND_INV_SRC_ALPHA))
			: (BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA)));
		for (int pi = 0; pi < piece_count; pi++) {
			OverlayPiece const & piece = pieces[pi];
			if (!Set_Scissor_Safe(piece.X0, piece.Y0, piece.X1, piece.Y1)) {
				continue;
			}
			Submit_Quad(view, ui, (float)world_x, (float)world_y, (float)_WorldW, (float)_WorldH,
				BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT, flipv, state, dimmed ? factor : 0);
		}
	}

	GpuPost_Set_Overlay_Coverage(mark_interface);
	if (_WorldOverlayKeyed) {
		GpuPostRect post_pieces[MAX_OVERLAY_PIECES];
		for (int pi = 0; pi < piece_count; pi++) {
			post_pieces[pi] = { pieces[pi].X0, pieces[pi].Y0, pieces[pi].X1, pieces[pi].Y1 };
		}
		uint16_t depth_idx = bgfx::kInvalidHandle;
		if (GpuTerrain_Get_World_Depth(&depth_idx)) {
			GpuPost_Set_Weather_Depth(depth_idx, world_x, world_y, _WorldW, _WorldH);
		}
		extern void GpuPost_Set_Key_Clips(GpuPostRect const *, int);
		GpuPost_Set_Key_Clips(_KeyedPieces.data(), _KeyedSparse ? int(_KeyedPieces.size()) : -1);
		GpuPost_Submit_Overlay(view, world_x, world_y, _FrameTexture.idx, _FrameWidth, _FrameHeight,
			_WorldX, _WorldY, _WorldW, _WorldH, _WorldOverlayKey, dimmed, post_pieces, piece_count);
		GpuPost_Set_Key_Clips(nullptr, -1);
	}
	GpuPost_Set_Overlay_Coverage(false);
	GpuPost_Set_Weather_Depth(bgfx::kInvalidHandle, 0, 0, 0, 0);
#else
	(void)view;
	(void)pieces;
	(void)piece_count;
	(void)mark_interface;
#endif
}


static int64_t const UI_MASK_MERGE_PIXELS = 1024 * 1024;	// Largest joined mask update (R8: 1 MB).

/// <summary>
/// Normal display path: the interface mask built by video.cpp for the frame being presented.
/// Uploads one rectangle per run of tile rows (the tiles' bounding span over those rows), joining
/// rows while the rectangle stays under UI_MASK_MERGE_PIXELS, so a typical frame costs one or two
/// texture updates.
/// </summary>
void Backend_Set_Ui_Mask(int const * rects, unsigned char const * masks, int count, int tile_size)
{
	_UiMaskRects.clear();
	if (!_Initialized || rects == NULL || masks == NULL || count <= 0 || tile_size <= 0 || _FrameWidth <= 0 || _FrameHeight <= 0 || _UiMaskFailed) {
		return;
	}
	if (!bgfx::isValid(_UiMaskTexture) || _UiMaskW != _FrameWidth || _UiMaskH != _FrameHeight) {
		if (bgfx::isValid(_UiMaskTexture)) {
			bgfx::destroy(_UiMaskTexture);
			_UiMaskTexture = BGFX_INVALID_HANDLE;
		}
		_UiMaskTexture = bgfx::createTexture2D((uint16_t)_FrameWidth, (uint16_t)_FrameHeight, false, 1, bgfx::TextureFormat::R8,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL);
		if (!bgfx::isValid(_UiMaskTexture)) {
			_UiMaskFailed = true;
			DebugString("Interface mask texture creation failed; the weather grade will reach the interface\n");
			return;
		}
		_UiMaskW = _FrameWidth;
		_UiMaskH = _FrameHeight;
	}

	/*
	 * Tiles arrive in any order; band them by their top row (the tile grid is regular, so tiles
	 * of one band share Y and height) and upload each band's span in one update.
	 */
	static std::vector<int> order;
	order.resize((size_t)count);
	for (int i = 0; i < count; i++) {
		order[(size_t)i] = i;
	}
	std::sort(order.begin(), order.end(), [rects](int a, int b) {
		return rects[a * 4 + 1] != rects[b * 4 + 1] ? rects[a * 4 + 1] < rects[b * 4 + 1] : rects[a * 4] < rects[b * 4];
	});
	size_t const tile_bytes = (size_t)tile_size * (size_t)tile_size;
	int i = 0;
	while (i < count) {
		int const band_y = rects[order[(size_t)i] * 4 + 1];
		int j = i;
		int x0 = 0x7FFFFFFF;
		int x1 = -1;
		int band_bottom = band_y;
		while (j < count) {
			/*
			 * Group complete tile rows atomically so consecutive band uploads never share a row
			 * and overwrite tiles from the previous band with zeros.
			 */
			int const row_y = rects[order[(size_t)j] * 4 + 1];
			int row_end = j;
			int row_x0 = 0x7FFFFFFF;
			int row_x1 = -1;
			int row_bottom = row_y;
			while (row_end < count && rects[order[(size_t)row_end] * 4 + 1] == row_y) {
				int const * r = &rects[order[(size_t)row_end] * 4];
				row_x0 = std::min(row_x0, r[0]);
				row_x1 = std::max(row_x1, r[0] + r[2]);
				row_bottom = std::max(row_bottom, r[1] + r[3]);
				row_end++;
			}
			if (j > i) {
				int const nx0 = std::min(x0, row_x0);
				int const nx1 = std::max(x1, row_x1);
				int const nbot = std::max(band_bottom, row_bottom);
				int64_t const grown = int64_t(nx1 - nx0) * int64_t(nbot - band_y);
				if (grown > UI_MASK_MERGE_PIXELS) {
					break;
				}
			}
			x0 = std::min(x0, row_x0);
			x1 = std::max(x1, row_x1);
			band_bottom = std::max(band_bottom, row_bottom);
			j = row_end;
		}
		x0 = std::max(x0, 0);
		x1 = std::min(x1, _FrameWidth);
		int const y0 = std::max(band_y, 0);
		int const y1 = std::min(band_bottom, _FrameHeight);
		if (x1 > x0 && y1 > y0) {
			int const w = x1 - x0;
			int const h = y1 - y0;
			bgfx::Memory const * mem = bgfx::alloc((uint32_t)(w * h));
			memset(mem->data, 0, (size_t)(w * h));
			for (int k = i; k < j; k++) {
				int const t = order[(size_t)k];
				int const * r = &rects[t * 4];
				unsigned char const * src = masks + (size_t)t * tile_bytes;
				for (int row = 0; row < r[3]; row++) {
					int const fy = r[1] + row;
					if (fy < y0 || fy >= y1) {
						continue;
					}
					for (int col = 0; col < r[2]; col++) {
						int const fx = r[0] + col;
						if (fx < x0 || fx >= x1) {
							continue;
						}
						mem->data[(size_t)(fy - y0) * (size_t)w + (size_t)(fx - x0)] = src[(size_t)row * (size_t)tile_size + (size_t)col] ? 255 : 0;
					}
				}
				int const rx0 = std::max(r[0], x0);
				int const ry0 = std::max(r[1], y0);
				int const rx1 = std::min(r[0] + r[2], x1);
				int const ry1 = std::min(r[1] + r[3], y1);
				if (rx1 > rx0 && ry1 > ry0) {
					_UiMaskRects.push_back({ rx0, ry0, rx1, ry1 });
				}
			}
			bgfx::updateTexture2D(_UiMaskTexture, 0, 0, (uint16_t)x0, (uint16_t)y0, (uint16_t)w, (uint16_t)h, mem);
		}
		i = j;
	}
}


void Backend_Set_Tactical_Zoom(bool on, float sx, float sy, float sw, float sh, int dx, int dy, int dw, int dh)
{
	_ZoomOn = on && sw > 0.0f && sh > 0.0f && dw > 0 && dh > 0 && (sw < (float)dw - 0.001f || sh < (float)dh - 0.001f);
	_ZoomSrc[0] = sx;
	_ZoomSrc[1] = sy;
	_ZoomSrc[2] = sw;
	_ZoomSrc[3] = sh;
	_ZoomDst[0] = dx;
	_ZoomDst[1] = dy;
	_ZoomDst[2] = dw;
	_ZoomDst[3] = dh;
	if (!_ZoomOn) {
		_ScreenUiRects.clear();
	}
	ZoomDetail_Set_View(_ZoomOn, _ZoomOn ? (float)dw / sw : 1.0f, sx - (float)_WorldX, sy - (float)_WorldY, sw, sh);
}


void Backend_Set_Zoom_Detail_Debug(bool paint, int every, bool small_page)
{
	ZoomDetail_Set_Debug(paint, every, small_page);
}


void Backend_Set_Tactical_Zoom_Popup(bool popup, bool allow_empty_exclusions)
{
	_ZoomPopup = popup;
	_ZoomPopupAllowEmpty = popup && allow_empty_exclusions;
}


bool Backend_Zoom_Popup_Held(void)
{
	return _ZoomPopup;
}


static bool Ensure_Zoom_Target(int width, int height);

static bool Tactical_Zoom_Live_Eligible(void)
{
	return _Initialized && _ZoomOn && !_ZoomPopup
		&& _FrameWidth > 0 && _FrameHeight > 0
		&& Ensure_Zoom_Target(_FrameWidth, _FrameHeight);
}


bool Backend_Zoom_Indicators_Eligible(void)
{
	extern int _dialog_count;
	return _dialog_count <= 0 && Backend_Scene_Target_Ready() && Tactical_Zoom_Live_Eligible();
}


void Backend_Set_World_Filter(int scaler, int sharpen_percent, bool debug)
{
	_WfScaler = (scaler > 0 && scaler < WorldFilter::SCALER_COUNT) ? scaler : 0;
	_WfSharpen = WorldFilter::Clamp_Sharpen(sharpen_percent);
	_WfDebug = debug;
}


void Backend_Set_World_Filter_Origin(double map_x, double map_y, bool gliding)
{
	_WfGliding = gliding;
	_WfOriginX = map_x;
	_WfOriginY = map_y;
	ZoomDetail_Set_Gliding(gliding);
}


/// <summary>
/// Does the world filter run this present? Only while the camera zoom magnifies the battlefield with no pop-up
/// up (the pop-up shows the held frame, already filtered) and a filter or the sharpening is chosen. The pass
/// reads the scene with a top-left origin (gl_FragCoord), so a bottom-left renderer keeps today's zoom.
/// </summary>
static bool World_Filter_On(void)
{
	return(WorldFilter::Active(_WfScaler, _WfSharpen) && _ZoomOn && !_ZoomPopup && !bgfx::getCaps()->originBottomLeft);
}


/// Is the battlefield magnified enough to draw its structures and models once more at the screen's own detail? Below this nobody can tell
/// the two apart, and the second drawing of every model is the dearest pass of a zoom that begins or ends at 1x.
static bool Zoom_Detail_Due(void)
{
	return(_ZoomOn && !_ZoomPopup && (float)_ZoomDst[2] >= 1.03f * _ZoomSrc[2]);
}


/// Does this present's magnified battlefield get its full-detail structures or 3D meshes? They read the scene's interface mark too.
/// Kept active during smooth zoom glides (_WfGliding) so 3D meshes and cached ZoomDetail pages stay crisp without popping;
/// zoomdetail.cpp suppresses new atlas uploads while gliding via ZoomDetail_Set_Gliding.
static bool Zoom_Detail_On(void)
{
	return(Zoom_Detail_Due() && (ZoomDetail_Ready() || GpuMesh_Has_Draws() || GpuCfx_Has_Zoomed_Prints()));
}


bool Backend_Zoom_Detail_Due(void)
{
	return(Zoom_Detail_Due() && Backend_Scene_Target_Ready() && Tactical_Zoom_Live_Eligible());
}


void Backend_Forget_Tactical_Zoom(void)
{
	_ZoomHeldValid = false;
	_WfGliding = false;
	ZoomDetail_Set_Gliding(false);
}


static int64_t const SCREEN_UI_MERGE_PIXELS = 1024 * 1024;	// Largest joined update (BGRA8: 4 MB).

/// <summary>
/// Observer camera zoom: takes the screen interface the game lifted out of the frame. The tiles
/// are banded and uploaded as in Backend_Set_Ui_Mask, each pixel widened to BGRA8 with an alpha
/// of 255 on the interface and 0 off it, so the layer can simply be blended over the zoom. A
/// joined update whose pixels match the last call's is not uploaded again.
/// </summary>
void Backend_Set_Screen_Ui(int const * rects, unsigned short const * pixels, unsigned char const * masks, int count, int tile_size)
{
	_ScreenUiRects.clear();
	_ScreenUiCalls++;
	if (!_Initialized || rects == NULL || pixels == NULL || masks == NULL || count <= 0 || tile_size <= 0 || _FrameWidth <= 0 || _FrameHeight <= 0 || _ScreenUiFailed) {
		return;
	}
	if (!bgfx::isValid(_ScreenUiTexture) || _ScreenUiW != _FrameWidth || _ScreenUiH != _FrameHeight) {
		if (bgfx::isValid(_ScreenUiTexture)) {
			bgfx::destroy(_ScreenUiTexture);
			_ScreenUiTexture = BGFX_INVALID_HANDLE;
		}
		_ScreenUiTexture = bgfx::createTexture2D((uint16_t)_FrameWidth, (uint16_t)_FrameHeight, false, 1, bgfx::TextureFormat::BGRA8,
			BGFX_SAMPLER_POINT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP, NULL);
		if (!bgfx::isValid(_ScreenUiTexture)) {
			_ScreenUiFailed = true;
			DebugString("Screen interface texture creation failed; a zoomed observer view magnifies the interface\n");
			return;
		}
		_ScreenUiW = _FrameWidth;
		_ScreenUiH = _FrameHeight;
		_ScreenUiSent.clear();
	}

	// Banded and joined as in Backend_Set_Ui_Mask, for the same per-update cost.
	static std::vector<int> order;
	static std::vector<uint8_t> staging;
	static std::vector<ScreenUiUpload> sent;
	sent.clear();
	order.resize((size_t)count);
	for (int i = 0; i < count; i++) {
		order[(size_t)i] = i;
	}
	std::sort(order.begin(), order.end(), [rects](int a, int b) {
		return rects[a * 4 + 1] != rects[b * 4 + 1] ? rects[a * 4 + 1] < rects[b * 4 + 1] : rects[a * 4] < rects[b * 4];
	});
	size_t const tile_pixels = (size_t)tile_size * (size_t)tile_size;
	struct UiCluster {
		int x0, y0, x1, y1;
		std::vector<int> tiles;
	};
	static std::vector<UiCluster> clusters;
	clusters.clear();
	auto boxes_overlap = [](int ax0, int ay0, int ax1, int ay1, int bx0, int by0, int bx1, int by1) {
		return ax0 < bx1 && ax1 > bx0 && ay0 < by1 && ay1 > by0;
	};
	/*
	 * Split each tile row into horizontally contiguous runs (gap <= 256 px), then merge runs
	 * vertically into non-overlapping 2D X-clusters so simultaneous HUD updates on opposite
	 * sides of the screen stay separate instead of forcing a full-width sparse upload.
	 */
	int i = 0;
	while (i < count) {
		int const row_y = rects[order[(size_t)i] * 4 + 1];
		int run_end = i;
		int const first_x = rects[order[(size_t)i] * 4];
		int run_x0 = first_x;
		int run_x1 = first_x + rects[order[(size_t)i] * 4 + 2];
		int run_bottom = row_y + rects[order[(size_t)i] * 4 + 3];
		run_end++;
		while (run_end < count && rects[order[(size_t)run_end] * 4 + 1] == row_y) {
			int const * r = &rects[order[(size_t)run_end] * 4];
			if (r[0] - run_x1 > 256) {
				break;
			}
			run_x0 = std::min(run_x0, r[0]);
			run_x1 = std::max(run_x1, r[0] + r[2]);
			run_bottom = std::max(run_bottom, r[1] + r[3]);
			run_end++;
		}
		int target = -1;
		for (int c = 0; c < (int)clusters.size(); c++) {
			UiCluster const & cl = clusters[(size_t)c];
			if (boxes_overlap(run_x0, row_y, run_x1, run_bottom, cl.x0, cl.y0, cl.x1, cl.y1)) {
				target = c;
				break;
			}
		}
		if (target < 0) {
			int64_t best_area = SCREEN_UI_MERGE_PIXELS + 1;
			for (int c = 0; c < (int)clusters.size(); c++) {
				UiCluster const & cl = clusters[(size_t)c];
				if (run_x0 > cl.x1 + 256 || run_x1 < cl.x0 - 256) {
					continue;
				}
				int const nx0 = std::min(cl.x0, run_x0);
				int const ny0 = std::min(cl.y0, row_y);
				int const nx1 = std::max(cl.x1, run_x1);
				int const ny1 = std::max(cl.y1, run_bottom);
				int64_t const grown = int64_t(nx1 - nx0) * int64_t(ny1 - ny0);
				if (grown > SCREEN_UI_MERGE_PIXELS || grown >= best_area) {
					continue;
				}
				bool blocked = false;
				for (int o = 0; o < (int)clusters.size(); o++) {
					if (o == c) {
						continue;
					}
					UiCluster const & oc = clusters[(size_t)o];
					if (boxes_overlap(nx0, ny0, nx1, ny1, oc.x0, oc.y0, oc.x1, oc.y1)) {
						blocked = true;
						break;
					}
				}
				if (!blocked) {
					best_area = grown;
					target = c;
				}
			}
		}
		if (target < 0) {
			UiCluster cl;
			cl.x0 = run_x0;
			cl.y0 = row_y;
			cl.x1 = run_x1;
			cl.y1 = run_bottom;
			cl.tiles.reserve((size_t)(run_end - i));
			for (int k = i; k < run_end; k++) {
				cl.tiles.push_back(order[(size_t)k]);
			}
			clusters.push_back(std::move(cl));
		} else {
			UiCluster & cl = clusters[(size_t)target];
			cl.x0 = std::min(cl.x0, run_x0);
			cl.y0 = std::min(cl.y0, row_y);
			cl.x1 = std::max(cl.x1, run_x1);
			cl.y1 = std::max(cl.y1, run_bottom);
			for (int k = i; k < run_end; k++) {
				cl.tiles.push_back(order[(size_t)k]);
			}
		}
		i = run_end;
	}
	for (UiCluster const & cl : clusters) {
		int const x0 = std::max(cl.x0, 0);
		int const x1 = std::min(cl.x1, _FrameWidth);
		int const y0 = std::max(cl.y0, 0);
		int const y1 = std::min(cl.y1, _FrameHeight);
		if (x1 > x0 && y1 > y0) {
			int const w = x1 - x0;
			int const h = y1 - y0;
			size_t const bytes = (size_t)w * (size_t)h * 4u;
			staging.assign(bytes, 0);
			for (int t : cl.tiles) {
				int const * r = &rects[t * 4];
				unsigned short const * src = pixels + (size_t)t * tile_pixels;
				unsigned char const * msk = masks + (size_t)t * tile_pixels;
				int const rx0 = std::max(r[0], x0);
				int const ry0 = std::max(r[1], y0);
				int const rx1 = std::min(r[0] + r[2], x1);
				int const ry1 = std::min(r[1] + r[3], y1);
				if (rx1 <= rx0 || ry1 <= ry0) {
					continue;
				}
				for (int fy = ry0; fy < ry1; fy++) {
					uint8_t * out = staging.data() + ((size_t)(fy - y0) * (size_t)w + (size_t)(rx0 - x0)) * 4u;
					size_t const at0 = (size_t)(fy - r[1]) * (size_t)tile_size + (size_t)(rx0 - r[0]);
					for (int col = 0; col < rx1 - rx0; col++) {
						// Pixels off the interface stay zero, so an unchanged layer hashes the same.
						if (msk[at0 + (size_t)col] == 0) {
							continue;
						}
						unsigned const p = src[at0 + (size_t)col];
						unsigned const r5 = (p >> 11) & 0x1Fu;
						unsigned const g6 = (p >> 5) & 0x3Fu;
						unsigned const b5 = p & 0x1Fu;
						out[col * 4 + 0] = (uint8_t)((b5 << 3) | (b5 >> 2));
						out[col * 4 + 1] = (uint8_t)((g6 << 2) | (g6 >> 4));
						out[col * 4 + 2] = (uint8_t)((r5 << 3) | (r5 >> 2));
						out[col * 4 + 3] = 255;
					}
				}
				_ScreenUiRects.push_back({ rx0, ry0, rx1, ry1 });
			}

			uint64_t hash = 0x9E3779B97F4A7C15ull ^ (uint64_t)bytes;
			size_t at = 0;
			for (; at + 8 <= bytes; at += 8) {
				uint64_t word;
				memcpy(&word, staging.data() + at, 8);
				hash = (hash ^ word) * 0xFF51AFD7ED558CCDull;
				hash ^= hash >> 32;
			}
			for (; at < bytes; at++) {
				hash = (hash ^ staging[at]) * 0x100000001B3ull;
			}

			/*
			 * Updates within one call never overlap (clusters remain pairwise disjoint), so a region
			 * the last call uploaded with the same hash is still in the texture as it is now.
			 */
			bool same = false;
			for (ScreenUiUpload const & u : _ScreenUiSent) {
				if (u.X == x0 && u.Y == y0 && u.W == w && u.H == h && u.Hash == hash) {
					same = true;
					break;
				}
			}
			if (same) {
				_ScreenUiSkipped++;
			} else {
				bgfx::updateTexture2D(_ScreenUiTexture, 0, 0, (uint16_t)x0, (uint16_t)y0, (uint16_t)w, (uint16_t)h, bgfx::copy(staging.data(), (uint32_t)bytes));
				_ScreenUiUpdates++;
			}
			sent.push_back({ x0, y0, w, h, hash });
		}
	}
	_ScreenUiSent.swap(sent);
	_ScreenUiTiles += (unsigned int)count;
}


void Backend_Take_Screen_Ui_Stats(unsigned int * tiles, unsigned int * updates, unsigned int * skipped, unsigned int * calls)
{
	*tiles = _ScreenUiTiles;
	*updates = _ScreenUiUpdates;
	*skipped = _ScreenUiSkipped;
	*calls = _ScreenUiCalls;
	_ScreenUiTiles = 0;
	_ScreenUiUpdates = 0;
	_ScreenUiSkipped = 0;
	_ScreenUiCalls = 0;
}


static void Pre_Free_FrameBuffer(bgfx::FrameBufferHandle fb, int attachments)
{
	if (!bgfx::isValid(fb)) {
		return;
	}
	for (int i = 0; i < attachments; ++i) {
		bgfx::TextureHandle const tex = bgfx::getTexture(fb, uint8_t(i));
		if (bgfx::isValid(tex)) {
			g_bgfxHooks.Pre_Free_Texture(tex.idx);
		}
	}
}


static void Destroy_Zoom_Base_Target(void)
{
	if (bgfx::isValid(_ZoomBaseTarget)) {
		Pre_Free_FrameBuffer(_ZoomBaseTarget, 1);
		bgfx::destroy(_ZoomBaseTarget);
		_ZoomBaseTarget = BGFX_INVALID_HANDLE;
	}
	_ZoomBaseW = 0;
	_ZoomBaseH = 0;
	_ZoomBaseReady = false;
	_ZoomWorldSs = 1;
}


static bool Ensure_Zoom_Base_Target(int width, int height)
{
	if (bgfx::isValid(_ZoomBaseTarget) && _ZoomBaseW == width && _ZoomBaseH == height) {
		return(true);
	}
	Destroy_Zoom_Base_Target();
	const bgfx::Caps * caps = bgfx::getCaps();
	if (width <= 0 || height <= 0 || width > caps->limits.maxTextureSize || height > caps->limits.maxTextureSize) {
		return(false);
	}
	_ZoomBaseTarget = bgfx::createFrameBuffer((uint16_t)width, (uint16_t)height, bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!bgfx::isValid(_ZoomBaseTarget)) {
		return(false);
	}
	_ZoomBaseW = width;
	_ZoomBaseH = height;
	return(true);
}


static void Destroy_Dense_Scene(void)
{
	if (bgfx::isValid(_DenseScene)) {
		Pre_Free_FrameBuffer(_DenseScene, 1);
		bgfx::destroy(_DenseScene);
		_DenseScene = BGFX_INVALID_HANDLE;
	}
	_DenseW = 0;
	_DenseH = 0;
	_DenseIdle = 0;
}


static void Retry_Dense_Scene(void)
{
	_DenseRefused = 0;
	_DenseShort = 0;
	_DenseWait = 0;
}


/// <summary>
/// The dense scene target, at least the given size. False, once logged, when the card has no room for it and the
/// copies the light, effects and flash passes make at the same size. The one there is stays until a larger one is made.
/// </summary>
static bool Ensure_Dense_Scene(int width, int height)
{
	if (bgfx::isValid(_DenseScene) && _DenseW >= width && _DenseH >= height) {
		return(true);
	}
	if (_DenseWait > 0) {
		--_DenseWait;
		return(false);
	}
	int const limit = int(bgfx::getCaps()->limits.maxTextureSize);
	int const want_w = std::min(limit, (std::max(width, _DenseW) + 255) & ~255);
	int const want_h = std::min(limit, (std::max(height, _DenseH) + 255) & ~255);
	int64_t const pixels = int64_t(want_w) * want_h;
	if (_DenseRefused > 0 && pixels >= _DenseRefused) {
		return(false);
	}
	auto const without = [&](char const * why) {
		DebugString("Zoomed scene %dx%d does not fit (%s); one pixel per map pixel instead\n", want_w, want_h, why);
		return(false);
	};
	if (width > limit || height > limit || pixels > AA3D::MAX_WORLD_RT_PIXELS) {
		_DenseRefused = pixels;
		return(without("too large"));
	}
	// This, the effects' copy, the resolve's copy (4 bytes each), the flash energy (8) and its flash copy (4), less what the present one has.
	int64_t const more = (pixels - int64_t(_DenseW) * _DenseH) * 24;
	bgfx::Stats const * stats = bgfx::getStats();
	int64_t const eff_max = (stats != nullptr) ? MemStats::Effective_Card_Budget_Signed(stats->gpuMemoryMax) : 0;
	bool const known = stats != nullptr && eff_max > 0 && stats->gpuMemoryUsed >= 0;
	int64_t const partial_free = g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed)
		? g_bgfxHooks.Target_Normal_Partial_Free.load(std::memory_order_relaxed)
		: 0;
	bool const room = known
		? TargetHeap::Has_Dense_Scene_Room(eff_max, stats->gpuMemoryUsed, partial_free, more)
		: pixels <= int64_t(12000000);
	if (!room) {
		_DenseWait = 300;
		if (_DenseShort != pixels) {
			_DenseShort = pixels;
			without("memory short");
		}
		return(false);
	}
	// On placed target heaps, release the old dense scene before making the larger one so they do not overlap.
	if (g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed)) {
		Destroy_Dense_Scene();
	}
	bgfx::FrameBufferHandle const made = bgfx::createFrameBuffer((uint16_t)want_w, (uint16_t)want_h, bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!bgfx::isValid(made)) {
		_DenseRefused = pixels;
		return(without("target refused"));
	}
	Destroy_Dense_Scene();
	_DenseScene = made;
	_DenseW = want_w;
	_DenseH = want_h;
	DebugString("Zoomed scene target is %dx%d BGRA8\n", want_w, want_h);
	return(true);
}


/// <summary>
/// Chooses the scene's pixel grid for this present (sceneview.h): the world target's own while the camera zoom magnifies
/// it and SceneDensity is Full, else one pixel per map pixel. World supersampling = Auto may have given it up (autodetail.h).
/// </summary>
static void Begin_Scene_Grid(int world_piece_count)
{
	Scene_Grid_End();
#if OPENTS_GPU_TERRAIN
	int const density = GpuTerrain_Get_World_Supersample();
	if (_SceneDensity == AA3D::SceneDensity::Full && !WorldDetail.Is_Scene_Plain() && world_piece_count > 0 && density > 1 && _WorldW > 0 && _WorldH > 0
		&& _ZoomOn && !_ZoomPopup && !bgfx::getCaps()->originBottomLeft && GpuPost_Get_Present_Sharp_Program(nullptr)
		&& Ensure_Zoom_Target(_FrameWidth, _FrameHeight) && Ensure_Dense_Scene(_WorldW * density, _WorldH * density)) {
		_DenseIdle = 0;
		Scene_Grid_Begin({ density, _WorldX, _WorldY, _WorldW, _WorldH });
		return;
	}
#else
	(void)world_piece_count;
#endif
	int const idle_limit = g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed) ? 0 : 1200;
	if (bgfx::isValid(_DenseScene) && ++_DenseIdle > idle_limit) {
		Destroy_Dense_Scene();
	}
}


static void Submit_World_1x_Downsample(int world_piece_count)
{
	_ZoomBaseReady = false;
	_ZoomWorldSs = 1;
#if OPENTS_GPU_TERRAIN
	if (world_piece_count <= 0 || _WorldW <= 0 || _WorldH <= 0 || Scene_Grid().Density > 1) {
		if (bgfx::isValid(_ZoomBaseTarget)) {
			Destroy_Zoom_Base_Target();
		}
		return;
	}
	int const ss = GpuTerrain_Get_World_Supersample();
	if (ss <= 1) {
		if (bgfx::isValid(_ZoomBaseTarget)) {
			Destroy_Zoom_Base_Target();
		}
		return;
	}
	uint16_t world_idx = bgfx::kInvalidHandle;
	if (!GpuTerrain_Get_World_Texture(&world_idx, nullptr, nullptr) || !Ensure_Zoom_Base_Target(_WorldW, _WorldH)) {
		return;
	}
	bgfx::setViewFrameBuffer(VIEW_WORLD_1X, _ZoomBaseTarget);
	bgfx::setViewRect(VIEW_WORLD_1X, 0, 0, uint16_t(_WorldW), uint16_t(_WorldH));
	bgfx::setViewClear(VIEW_WORLD_1X, BGFX_CLEAR_NONE);
	Set_View_Transform(VIEW_WORLD_1X, _WorldW, _WorldH);
	bgfx::setViewMode(VIEW_WORLD_1X, bgfx::ViewMode::Sequential);

	bgfx::TextureHandle const world_rt = { world_idx };
	bool const flipv = bgfx::getCaps()->originBottomLeft;
	unsigned int const bilinear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	uint64_t const state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A;
	float const vtop = flipv ? 1.0f : 0.0f;
	float const vbot = flipv ? 0.0f : 1.0f;
	if (ss >= 3 && GpuPost_Get_Present_Sharp_Program(nullptr) && TransientBuf::Avail_Vertices(6, _VertexLayout) >= 6) {
		bgfx::TransientVertexBuffer buffer;
		bgfx::allocTransientVertexBuffer(&buffer, 6, _VertexLayout);
		BackendVertex * v = (BackendVertex *)buffer.data;
		unsigned int const white = 0xFFFFFFFFu;
		float const w = (float)_WorldW;
		float const h = (float)_WorldH;
		v[0] = { 0.0f, 0.0f, 0.0f, vtop, white };
		v[1] = { w,    0.0f, 1.0f, vtop, white };
		v[2] = { w,    h,    1.0f, vbot, white };
		v[3] = { 0.0f, 0.0f, 0.0f, vtop, white };
		v[4] = { w,    h,    1.0f, vbot, white };
		v[5] = { 0.0f, h,    0.0f, vbot, white };
		bgfx::setVertexBuffer(0, &buffer);
		bgfx::setTexture(0, _TextureSampler, world_rt, bilinear);
		bgfx::setState(state);
		float const ds_sharp[4] = { float(_WorldW * ss), float(_WorldH * ss), 1.0f, 1.0f };
		float const ds_mode[4] = { -1.0f, (ss == 3) ? (2.0f / 3.0f) : 1.0f, 0.0f, 0.0f };
		if (Submit_Sharp(VIEW_WORLD_1X, ds_sharp, nullptr, ds_mode)) {
			_ZoomBaseReady = true;
			_ZoomWorldSs = ss;
			return;
		}
	}
	Submit_Quad(VIEW_WORLD_1X, world_rt, 0.0f, 0.0f, (float)_WorldW, (float)_WorldH, bilinear, flipv, state);
	_ZoomBaseReady = true;
	_ZoomWorldSs = ss;
#else
	(void)world_piece_count;
#endif
}


static void Destroy_Zoom_Target(void)
{
	if (bgfx::isValid(_ZoomTarget)) {
		Pre_Free_FrameBuffer(_ZoomTarget, _ZoomTargetHasDepth ? 2 : 1);
		bgfx::destroy(_ZoomTarget);
		_ZoomTarget = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_ZoomPopupTarget)) {
		Pre_Free_FrameBuffer(_ZoomPopupTarget, _ZoomPopupTargetHasDepth ? 2 : 1);
		bgfx::destroy(_ZoomPopupTarget);
		_ZoomPopupTarget = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_ZoomUiTarget)) {
		Pre_Free_FrameBuffer(_ZoomUiTarget, 1);
		bgfx::destroy(_ZoomUiTarget);
		_ZoomUiTarget = BGFX_INVALID_HANDLE;
	}
	_ZoomTargetW = 0;
	_ZoomTargetH = 0;
	_ZoomUiW = 0;
	_ZoomUiH = 0;
	_ZoomTargetHasDepth = false;
	_ZoomPopupTargetHasDepth = false;
	_ZoomHeldValid = false;
	_ZoomPopupFailed = false;
}


static bool _MatchBegins = false;
static bool _ResetReservePending = false;
static uint32_t _ResizeReserveDelay = 0;


void Video_Match_Begins(void)
{
	_MatchBegins = true;
	_ResetReservePending = false;
	_ResizeReserveDelay = 0;
}


/*
 * With the first picture of a match, reserve target heap memory for the largest zoom change this screen comes to
 * (Heap Tier 2 placed heaps; thirdparty/CMakeLists.txt, target_*). On Heap Tier 1 (fallback), warm the zoom-stop
 * committed-resource pool as before without stocking unused giant model tiles.
 */
static void Stock_Zoom_Targets(void)
{
	Rect const & full = Tactical_Screen_Rect();
	bgfx::Stats const * const stats = bgfx::getStats();
	int64_t const eff_max = (stats != nullptr) ? MemStats::Effective_Card_Budget_Signed(stats->gpuMemoryMax) : 0;
	if (!GpuTerrain_World_View_Active() || full.Width <= 0 || full.Height <= 0 || stats == nullptr || eff_max <= 0 || stats->gpuMemoryUsed < 0) {
		return;
	}
	struct Target { int Width; int Height; bgfx::TextureFormat::Enum Format; uint64_t Flags; };
	std::vector<Target> list;
	std::vector<std::pair<int, int>> sizes;
	int64_t bytes = 0;
	int64_t largest_stop = 0;
	int64_t second_stop = 0;
	float const present = float(full.Width) / float(std::max(TacticalRect.Width, 1));
	for (float const stop : { 1.0f, 1.5f, 2.0f, 3.0f, 4.0f }) {
		for (float const view : { stop, stop * ZoomView::ARRIVE_VIEW }) {
			if (view < 1.5f && view != 1.0f) {
				continue;
			}
			int const density = ZoomView::Density(view);
			int const map_w = int(std::ceil(full.Width / view - 0.001f));
			int const map_h = int(std::ceil(full.Height / view - 0.001f));
			int const w = map_w * density;
			int const h = map_h * density;
			if (std::find(sizes.begin(), sizes.end(), std::pair(w, h)) != sizes.end()) {
				continue;
			}
			sizes.emplace_back(w, h);
			auto const up = [](int value, int step) { return (value + step - 1) / step * step; };
			int const pad = std::max(128 / density, 16) & ~15;		// gpulight.cpp Ensure_Hdr_Targets.
			int const lit_w = up(map_w, pad) * density;
			int const lit_h = up(map_h, pad) * density;
			Target const wanted[] = {
				{ w, h, bgfx::TextureFormat::R32F, BGFX_TEXTURE_RT }, { w, h, bgfx::TextureFormat::R32F, BGFX_TEXTURE_RT },
				{ w, h, bgfx::TextureFormat::D32F, BGFX_TEXTURE_RT }, { w, h, bgfx::TextureFormat::D32F, BGFX_TEXTURE_RT },
				{ w, h, bgfx::TextureFormat::BGRA8, BGFX_TEXTURE_RT }, { w, h, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT },
				{ up(w, 256), up(h, 256), bgfx::TextureFormat::BGRA8, BGFX_TEXTURE_RT }, { lit_w, lit_h, bgfx::TextureFormat::RGBA16F, BGFX_TEXTURE_RT },
				{ w, h, bgfx::TextureFormat::BGRA8, BGFX_TEXTURE_BLIT_DST }, { w, h, bgfx::TextureFormat::BGRA8, BGFX_TEXTURE_BLIT_DST },
				{ lit_w, lit_h, bgfx::TextureFormat::BGRA8, BGFX_TEXTURE_BLIT_DST },
			};
			int64_t stop_bytes = 0;
			bool const is_present = std::fabs(view - present) < 0.01f;
			for (Target const & target : wanted) {
				bgfx::TextureInfo info;
				bgfx::calcTextureSize(info, uint16_t(target.Width), uint16_t(target.Height), 1, false, false, 1, target.Format);
				stop_bytes += info.storageSize;
				if (!is_present) {
					bytes += info.storageSize;
					list.push_back(target);
				}
			}
			if (stop_bytes >= largest_stop) {
				second_stop = largest_stop;
				largest_stop = stop_bytes;
			} else if (stop_bytes > second_stop) {
				second_stop = stop_bytes;
			}
		}
	}
	if (g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed)) {
		// One pool of placed heaps serves every zoom stop without spare world buckets or cross-size
		// overlap: size it for screen + water/shadow targets, the largest zoom stop, and a 2048 2x
		// base tile set (1,152 MB at 4K HDR, 1,024 MB SDR), plus 256 MB for the first zoom. Crowded cities grow 128 MB
		// normal or 512 MB large tile heaps off the render thread.
		int64_t const screen_px = int64_t(_FrameWidth > 0 ? _FrameWidth : full.Width) * int64_t(_FrameHeight > 0 ? _FrameHeight : full.Height);
		int64_t const screen_targets = screen_px * (_HdrActive ? 36 : 32) + (int64_t(80) << 20);
		int64_t const base_tiles = int64_t(104) << 20;
		// The first zoom of a match holds two stops' targets for a moment. Growing the pool right then
		// made the card stand still for 70 to 90 ms (measured 2026-12-31), so that room is there from the start.
		int64_t const first_zoom = int64_t(2 * TargetHeap::NORMAL_GROW_HEAP_BYTES);
		int64_t const want_raw = screen_targets + largest_stop + base_tiles + first_zoom;
		uint64_t const want_bytes = TargetHeap::Align_Up(uint64_t(want_raw), TargetHeap::NORMAL_GROW_HEAP_BYTES);
		g_bgfxHooks.Target_Reserve.store(int64_t(want_bytes), std::memory_order_relaxed);
		DebugString("[BGFX] target heap reserve: %lld MB (largest stop %lld MB across %d zoom sizes, screen %dx%d)\n",
			static_cast<long long>(want_bytes >> 20), static_cast<long long>(largest_stop >> 20), int(sizes.size()), full.Width, full.Height);
		return;
	}
	// Twice their size and a gigabyte has to be free: a small card makes them as they come.
	if (eff_max - stats->gpuMemoryUsed < 2 * bytes + (int64_t(1) << 30)) {
		return;
	}
	for (Target const & target : list) {
		if (bgfx::isTextureValid(0, false, 1, target.Format, target.Flags)) {
			bgfx::TextureHandle const made = bgfx::createTexture2D(uint16_t(target.Width), uint16_t(target.Height), false, 1, target.Format, target.Flags);
			if (bgfx::isValid(made)) {
				bgfx::destroy(made);
			}
		}
	}
	DebugString("[BGFX] targets of the zoom's stops: %d of %d sizes, %d MB\n", int(list.size()), int(sizes.size()), int(bytes >> 20));
}


static bgfx::FrameBufferHandle Create_Zoom_FrameBuffer(int width, int height, bool & out_has_depth)
{
	out_has_depth = false;
	bgfx::TextureHandle const z_color = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, false, 1, bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	bgfx::TextureHandle const z_depth = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, false, 1, bgfx::TextureFormat::D24S8,
		BGFX_TEXTURE_RT_WRITE_ONLY);
	if (bgfx::isValid(z_color) && bgfx::isValid(z_depth)) {
		bgfx::TextureHandle const atts[2] = { z_color, z_depth };
		bgfx::FrameBufferHandle const fb = bgfx::createFrameBuffer(2, atts, true);
		if (bgfx::isValid(fb)) {
			out_has_depth = true;
			return(fb);
		}
		bgfx::destroy(z_color);
		bgfx::destroy(z_depth);
	} else {
		if (bgfx::isValid(z_color)) bgfx::destroy(z_color);
		if (bgfx::isValid(z_depth)) bgfx::destroy(z_depth);
	}
	return(bgfx::createFrameBuffer((uint16_t)width, (uint16_t)height, bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP));
}


static bool Ensure_Zoom_Target(int width, int height)
{
	if (bgfx::isValid(_ZoomTarget) && _ZoomTargetW == width && _ZoomTargetH == height) {
		return(true);
	}
	Destroy_Zoom_Target();
	const bgfx::Caps * caps = bgfx::getCaps();
	if (width <= 0 || height <= 0 || width > caps->limits.maxTextureSize || height > caps->limits.maxTextureSize) {
		return(false);
	}
	_ZoomTarget = Create_Zoom_FrameBuffer(width, height, _ZoomTargetHasDepth);
	if (!bgfx::isValid(_ZoomTarget)) {
		DebugString("Zoom target creation failed for %dx%d BGRA8\n", width, height);
		return(false);
	}
	_ZoomTargetW = width;
	_ZoomTargetH = height;
	return(true);
}


static bool Ensure_Zoom_Ui_Target(int width, int height)
{
	if (bgfx::isValid(_ZoomUiTarget) && _ZoomUiW == width && _ZoomUiH == height) {
		return(true);
	}
	if (bgfx::isValid(_ZoomUiTarget)) {
		Pre_Free_FrameBuffer(_ZoomUiTarget, 1);
		bgfx::destroy(_ZoomUiTarget);
		_ZoomUiTarget = BGFX_INVALID_HANDLE;
	}
	_ZoomUiW = 0;
	_ZoomUiH = 0;
	const bgfx::Caps * caps = bgfx::getCaps();
	if (width <= 0 || height <= 0 || width > caps->limits.maxTextureSize || height > caps->limits.maxTextureSize) {
		return(false);
	}
	_ZoomUiTarget = bgfx::createFrameBuffer((uint16_t)width, (uint16_t)height, bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!bgfx::isValid(_ZoomUiTarget)) {
		DebugString("Zoom UI target creation failed for %dx%d BGRA8\n", width, height);
		return(false);
	}
	_ZoomUiW = width;
	_ZoomUiH = height;
	return(true);
}


static bool Ensure_Zoom_Popup_Target(void)
{
	if (bgfx::isValid(_ZoomPopupTarget)) {
		return(true);
	}
	if (_ZoomPopupFailed || _ZoomTargetW <= 0 || _ZoomTargetH <= 0) {
		return(false);
	}
	_ZoomPopupTarget = Create_Zoom_FrameBuffer(_ZoomTargetW, _ZoomTargetH, _ZoomPopupTargetHasDepth);
	if (!bgfx::isValid(_ZoomPopupTarget)) {
		DebugString("Zoom pop-up target creation failed for %dx%d BGRA8\n", _ZoomTargetW, _ZoomTargetH);
		_ZoomPopupFailed = true;
		return(false);
	}
	return(true);
}


/// <summary>
/// Submits one textured rectangle [x0,x1)x[y0,y1) sampling the texture region [u0,u1]x[v0,v1],
/// through the sharp bilinear program when sharpparams is given (Submit_Sharp).
/// </summary>
static void Submit_Region_Quad(bgfx::ViewId view, bgfx::TextureHandle texture, float x0, float y0, float x1, float y1,
	float u0, float v0, float u1, float v1, unsigned int samplerflags, uint64_t state,
	float const * sharpparams = nullptr, float const * sharpclamp = nullptr,
	float const * zoomhd = nullptr, float const * zoomhd_scale = nullptr,
	bgfx::TextureHandle tex_hd = BGFX_INVALID_HANDLE, uint32_t flags_hd = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
	bgfx::TextureHandle tex_1x = BGFX_INVALID_HANDLE, uint32_t flags_1x = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP)
{
	if (TransientBuf::Avail_Vertices(6, _VertexLayout) < 6) {
		return;
	}
	bgfx::TransientVertexBuffer buffer;
	bgfx::allocTransientVertexBuffer(&buffer, 6, _VertexLayout);
	BackendVertex * vertex = (BackendVertex *)buffer.data;
	const unsigned int white = 0xFFFFFFFF;
	vertex[0] = { x0, y0, u0, v0, white };
	vertex[1] = { x1, y0, u1, v0, white };
	vertex[2] = { x1, y1, u1, v1, white };
	vertex[3] = { x0, y0, u0, v0, white };
	vertex[4] = { x1, y1, u1, v1, white };
	vertex[5] = { x0, y1, u0, v1, white };
	bgfx::setVertexBuffer(0, &buffer);
	bgfx::setTexture(0, _TextureSampler, texture, samplerflags);
	bgfx::setState(state);
	if (sharpparams != nullptr && Submit_Sharp(view, sharpparams, sharpclamp, zoomhd, zoomhd_scale, tex_hd, flags_hd, tex_1x, flags_1x)) {
		return;
	}
	bgfx::submit(view, _Program);
}


/// <summary>
/// Camera zoom: puts the frame's own pixels back over the pop-up rectangles (the overlay
/// exclusions), at native size, as the last draw of the zoom view.
/// </summary>
static void Submit_Zoom_Exclusions(bgfx::ViewId view, float fw, float fh)
{
	unsigned int const point = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT;
	for (int i = 0; i < _ExclusionCount; i++) {
		int const * e = &_Exclusions[i * 4];
		int const x0 = std::max(e[0], 0);
		int const y0 = std::max(e[1], 0);
		int const x1 = std::min(e[0] + e[2], _FrameWidth);
		int const y1 = std::min(e[1] + e[3], _FrameHeight);
		if (x1 <= x0 || y1 <= y0) {
			continue;
		}
		Submit_Region_Quad(view, _FrameTexture, (float)x0, (float)y0, (float)x1, (float)y1,
			(float)x0 / fw, (float)y0 / fh, (float)x1 / fw, (float)y1 / fh, point, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
	}
}


/// <summary>
/// Camera zoom with a dialog or shell screen up. The scene still holds the pop-up, and part of it
/// lies in the shown part of the view, so magnifying the scene would show it a second time,
/// enlarged. Instead the battlefield is the last zoomed frame presented without a pop-up
/// (_ZoomTarget), dimmed as the pop-up's backdrop dims it, and the pop-up rectangles go back on
/// from the frame at native size. Without a held frame the caller uses the current scene.
/// </summary>
/// <returns>The pop-up target's texture, or an invalid handle to present the scene unzoomed.</returns>
static bgfx::TextureHandle Submit_Tactical_Zoom_Popup(bgfx::TextureHandle scene)
{
	bgfx::TextureHandle const none = BGFX_INVALID_HANDLE;
	// A pop-up with no rectangle known is shown unzoomed unless explicitly held for a v2 shell transition or GPU modal.
	if (!_ZoomHeldValid || (_ExclusionCount <= 0 && !GpuShell_Ingame_Modal_Active() && !_ZoomPopupAllowEmpty) || !Ensure_Zoom_Popup_Target()) {
		return(none);
	}
	if (!_ZoomPopupLogged) {
		_ZoomPopupLogged = true;
		DebugString("Zoom: pop-up over the zoomed view, %d rectangles, battlefield held\n", _ExclusionCount);
	}
	float const fw = (float)_FrameWidth;
	float const fh = (float)_FrameHeight;
	unsigned int const point = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT;
	bool const flipv = bgfx::getCaps()->originBottomLeft;	// Both sources are render targets.

	bgfx::setViewFrameBuffer(VIEW_ZOOM, _ZoomPopupTarget);
	bgfx::setViewRect(VIEW_ZOOM, 0, 0, uint16_t(_FrameWidth), uint16_t(_FrameHeight));
	bgfx::setViewClear(VIEW_ZOOM, BGFX_CLEAR_NONE);
	Set_View_Transform(VIEW_ZOOM, _FrameWidth, _FrameHeight);
	bgfx::setViewMode(VIEW_ZOOM, bgfx::ViewMode::Sequential);

	Submit_Quad(VIEW_ZOOM, scene, 0.0f, 0.0f, fw, fh, point, flipv);

	int const x0 = std::max(_ZoomDst[0], 0);
	int const y0 = std::max(_ZoomDst[1], 0);
	int const x1 = std::min(_ZoomDst[0] + _ZoomDst[2], _FrameWidth);
	int const y1 = std::min(_ZoomDst[1] + _ZoomDst[3], _FrameHeight);
	if (x1 > x0 && y1 > y0) {
		// The backdrop's dimming (Shell_Get_Backdrop_Brightness; 1 for owner-draw dialogs), as the world is dimmed at 1x.
		float const brightness = std::clamp(_OverlayBrightness, 0.0f, 1.0f);
		uint32_t const level = uint32_t(brightness * 255.0f + 0.5f);
		uint32_t const factor = (level << 24) | (level << 16) | (level << 8) | 0xFFu;
		bool const plain = level >= 255u;
		uint64_t const state = plain
			? (BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A)
			: (BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_FACTOR, BGFX_STATE_BLEND_ZERO));
		bgfx::TextureHandle const held = bgfx::getTexture(_ZoomTarget);
		if (Set_Scissor_Safe(x0, y0, x1, y1)) {
			Submit_Quad(VIEW_ZOOM, held, 0.0f, 0.0f, fw, fh, point, flipv, state, plain ? 0u : factor);
		}
	}

	Submit_Zoom_Exclusions(VIEW_ZOOM, fw, fh);
	GpuShell_Submit_Ingame_Modal(VIEW_ZOOM, _FrameWidth, _FrameHeight);
	return(bgfx::getTexture(_ZoomPopupTarget));
}


/// <summary>
/// The world filter of the camera zoom (worldfilter.h, shaders/fs_wscale.sc): one more quad over the
/// battlefield right after the standard magnification, from the same 1x scene. The interface drawn
/// over the world at 1x marked its coverage in the scene's alpha (Submit_World_Interface), so the
/// shader leaves every pixel that touches it to the standard pixel already there, and writes the
/// filtered world everywhere else (colour only). Nothing runs when no filter is chosen.
/// </summary>
static bool Submit_World_Filter(bgfx::TextureHandle scene, float zx, float zy, bool exact, bool marked, float shift_x, float shift_y)
{
	int const family = WorldFilter::Family_Of(_WfScaler);
	uint16_t program_idx = bgfx::kInvalidHandle;
	if (!marked || !World_Filter_On() || !GpuPost_Get_World_Scale_Program(&program_idx, family)) {
		return false;
	}
	// Vehicles only reads the world G-buffer; without it the filter draws nothing (the standard pixel stays).
	bool const vehicles = WorldFilter::Vehicles_Only(_WfScaler);
	uint16_t geom_idx = bgfx::kInvalidHandle;
	if (vehicles && !GpuTerrain_Get_World_Geom(&geom_idx)) {
		return false;
	}
	int const mode = WorldFilter::Mode(_WfScaler);
	uint16_t lut_idx = bgfx::kInvalidHandle;
	if (family == WorldFilter::FAMILY_HQX && !GpuPost_Get_World_Scale_Hqx_Lut(mode, &lut_idx)) {
		return false;
	}
	char const * const names[6] = { "u_wsGeom0", "u_wsGeom1", "u_wsClamp", "u_wsParam", "u_wsSize", "u_wsVeh" };
	for (int i = 0; i < 6; i++) {
		if (!bgfx::isValid(_WfUniform[i])) {
			_WfUniform[i] = bgfx::createUniform(names[i], bgfx::UniformType::Vec4);
		}
	}
	if (!bgfx::isValid(_WfUniform[6])) {
		_WfUniform[6] = bgfx::createUniform("s_geom", bgfx::UniformType::Sampler);
	}
	if (!bgfx::isValid(_WfUniform[7])) {
		_WfUniform[7] = bgfx::createUniform("s_lut", bgfx::UniformType::Sampler);
	}
	// Every experimental filter samples from the shared snapped origin computed by Submit_Tactical_Zoom
	// (worldfilter.h Snap_Shift) so scrolling moves the filtered picture, detail meshes, and indicators together.
	float const geom0[4] = { _ZoomSrc[0], _ZoomSrc[1], zx, zy };
	float const geom1[4] = { (float)_ZoomDst[0], (float)_ZoomDst[1], shift_x, shift_y };
	float const clamp[4] = { std::floor(_ZoomSrc[0]), std::floor(_ZoomSrc[1]),
		std::ceil(_ZoomSrc[0] + _ZoomSrc[2] - 0.001f) - 1.0f, std::ceil(_ZoomSrc[1] + _ZoomSrc[3] - 0.001f) - 1.0f };
	// The sharpening is fused only into fs_wscale's texel reads (WorldFilter::Takes_Sharpening).
	float const sharpen = WorldFilter::Takes_Sharpening(_WfScaler) ? (float)_WfSharpen / 100.0f : 0.0f;
	float const param[4] = { (float)mode, exact && _WfScaler == WorldFilter::SCALER_NONE ? 1.0f : 0.0f, sharpen, _WfDebug ? 1.0f : 0.0f };
	float const size[4] = { (float)_FrameWidth, (float)_FrameHeight, 0.0f, 0.0f };
	float const veh[4] = { (float)(_WorldX + _WorldShakeX), (float)(_WorldY + _WorldShakeY), vehicles ? (float)_WorldW : 0.0f, (float)_WorldH };
	bgfx::setUniform(_WfUniform[0], geom0);
	bgfx::setUniform(_WfUniform[1], geom1);
	bgfx::setUniform(_WfUniform[2], clamp);
	bgfx::setUniform(_WfUniform[3], param);
	bgfx::setUniform(_WfUniform[4], size);
	bgfx::setUniform(_WfUniform[5], veh);
	if (vehicles) {
		bgfx::TextureHandle const geom = { geom_idx };
		bgfx::setTexture(2, _WfUniform[6], geom, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
	}
	if (family == WorldFilter::FAMILY_HQX) {
		bgfx::TextureHandle const lut = { lut_idx };
		bgfx::setTexture(1, _WfUniform[7], lut, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
	}

	if (TransientBuf::Avail_Vertices(6, _VertexLayout) < 6) {
		return false;
	}
	float const x0 = (float)_ZoomDst[0];
	float const y0 = (float)_ZoomDst[1];
	float const x1 = (float)(_ZoomDst[0] + _ZoomDst[2]);
	float const y1 = (float)(_ZoomDst[1] + _ZoomDst[3]);
	bgfx::TransientVertexBuffer buffer;
	bgfx::allocTransientVertexBuffer(&buffer, 6, _VertexLayout);
	BackendVertex * vertex = (BackendVertex *)buffer.data;
	unsigned int const white = 0xFFFFFFFF;
	vertex[0] = { x0, y0, 0.0f, 0.0f, white };
	vertex[1] = { x1, y0, 1.0f, 0.0f, white };
	vertex[2] = { x1, y1, 1.0f, 1.0f, white };
	vertex[3] = { x0, y0, 0.0f, 0.0f, white };
	vertex[4] = { x1, y1, 1.0f, 1.0f, white };
	vertex[5] = { x0, y1, 0.0f, 1.0f, white };
	bgfx::setVertexBuffer(0, &buffer);
	bgfx::setTexture(0, _TextureSampler, scene, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
	bgfx::setState(BGFX_STATE_WRITE_RGB);
	bgfx::ProgramHandle const program = { program_idx };
	bgfx::submit(VIEW_ZOOM, program);
	return true;
}


/// <summary>
/// Camera zoom, the last step of the scene: the scene is copied into the zoom target, the shown
/// part of the tactical view the game drew is magnified over the whole
/// tactical area, and then the screen
/// interface and any dialog over the battlefield go back on at native size. Every weather, light
/// and shroud pass has already landed in the scene inside the source rectangle, so they magnify
/// with the battlefield they belong to. With a pop-up up, see Submit_Tactical_Zoom_Popup.
/// </summary>
/// <returns>The zoom target's texture, or an invalid handle when nothing was zoomed.</returns>
static bgfx::TextureHandle Submit_Tactical_Zoom(bgfx::TextureHandle scene, bool keyed_world, bool aa_zoomed, SceneGrid const & grid, bool zoom_ui_separate = false)
{
	bgfx::TextureHandle const none = BGFX_INVALID_HANDLE;
	bool const world_marked = _WfMarked;	// The world filter runs only over a scene whose interface was marked this present.
	_WfMarked = false;
	if (!_ZoomOn) {
		// A present with no pop-up and no zoom: the held zoomed frame is no longer what the player saw last.
		if (!_ZoomPopup) {
			_ZoomHeldValid = false;
			if (g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed) && bgfx::isValid(_ZoomTarget)) {
				Destroy_Zoom_Target();
			}
		}
		return(none);
	}
	if (!Ensure_Zoom_Target(_FrameWidth, _FrameHeight)) {
		return(none);
	}
	if (_ZoomPopup) {
		auto const popup = Submit_Tactical_Zoom_Popup(scene);
		if (bgfx::isValid(popup) || !keyed_world || _ExclusionCount > 0) return(popup);
		// A GPU dialog is separate, so the current terrain can safely fill the zoomed viewport.
	}
	_ZoomPopupLogged = false;
	float const fw = (float)_FrameWidth;
	float const fh = (float)_FrameHeight;
	unsigned int const point = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT;
	bool const flipv = bgfx::getCaps()->originBottomLeft;	// The scene is a render target.

	// Keep a clean battlefield for a quick reopen, including the last frames of a closing panel.
	bool const modal = GpuShell_Ingame_Modal_Active();
	bool const separate = (modal || _ZoomPopup) && Ensure_Zoom_Popup_Target();
	auto const target = separate ? _ZoomPopupTarget : _ZoomTarget;
	bool const target_has_depth = separate ? _ZoomPopupTargetHasDepth : _ZoomTargetHasDepth;
	bgfx::setViewFrameBuffer(VIEW_ZOOM, target);
	bgfx::setViewRect(VIEW_ZOOM, 0, 0, uint16_t(_FrameWidth), uint16_t(_FrameHeight));
	bgfx::setViewClear(VIEW_ZOOM, target_has_depth ? BGFX_CLEAR_DEPTH : BGFX_CLEAR_NONE, 0, 1.0f, 0);
	Set_View_Transform(VIEW_ZOOM, _FrameWidth, _FrameHeight);
	bgfx::setViewMode(VIEW_ZOOM, bgfx::ViewMode::Sequential);

	Submit_Quad(VIEW_ZOOM, scene, 0.0f, 0.0f, fw, fh, point, flipv);

	float const u0 = _ZoomSrc[0] / fw;
	float const u1 = (_ZoomSrc[0] + _ZoomSrc[2]) / fw;
	float v0 = _ZoomSrc[1] / fh;
	float v1 = (_ZoomSrc[1] + _ZoomSrc[3]) / fh;
	if (flipv) {
		v0 = 1.0f - v0;
		v1 = 1.0f - v1;
	}

	/*
	 * During motion filter the live picture in the same draw that places it. A second pass with the
	 * selected pixel scaler would replace the smooth ground. At rest keep the chosen scaler and phase.
	 */
	float const zx = (float)_ZoomDst[2] / _ZoomSrc[2];
	float const zy = (float)_ZoomDst[3] / _ZoomSrc[3];
	auto const whole = [](float value) { return(std::fabs(value - std::round(value)) < 0.001f); };
	// Keep bilinear/sharp sampling steady during zoom glides so passing an integer multiple never flashes point sampling.
	bool const exact = !_WfGliding && whole(zx) && whole(zy) && whole(_ZoomSrc[0]) && whole(_ZoomSrc[1]);
	bool const mark_world = Hdr_Raises_Highlights();
	uint16_t world_hd_idx = bgfx::kInvalidHandle;
#if OPENTS_GPU_TERRAIN
	bool const has_hd_tex = _HdZoomActive && _ZoomBaseReady && bgfx::isValid(_ZoomBaseTarget)
		&& _WorldW > 0 && _WorldH > 0 && GpuTerrain_Get_World_Texture(&world_hd_idx, nullptr, nullptr);
#else
	bool const has_hd_tex = false;
#endif
	bool const hd_zoom = has_hd_tex && GpuPost_Get_Present_Sharp_Program(nullptr);
	// SceneDensity=Full: the finished scene has the world target's own pixels and is shown as it is.
	bool const dense = grid.Density > 1 && bgfx::isValid(_DenseScene);
	float const dn = (float)std::max(grid.Density, 1);
	bool const exact_dense = !_WfGliding && whole(zx / dn) && whole(zy / dn)
		&& whole((_ZoomSrc[0] - (float)grid.X) * dn) && whole((_ZoomSrc[1] - (float)grid.Y) * dn);
	bool const sharp = hd_zoom || (!(dense ? exact_dense : exact) && GpuPost_Get_Present_Sharp_Program(nullptr));
	float const sharp_params[4] = { fw, fh, zx, zy };
	float const left = std::floor(_ZoomSrc[0]) + 0.5f;
	float const right = std::ceil(_ZoomSrc[0] + _ZoomSrc[2] - 0.001f) - 0.5f;
	float const top = std::floor(_ZoomSrc[1]) + 0.5f;
	float const bottom = std::ceil(_ZoomSrc[1] + _ZoomSrc[3] - 0.001f) - 0.5f;
	float const vtop = flipv ? 1.0f - top / fh : top / fh;
	float const vbottom = flipv ? 1.0f - bottom / fh : bottom / fh;
	float const sharp_clamp[4] = { left / fw, std::min(vtop, vbottom), std::max(left / fw, right / fw), std::max(vtop, vbottom) };
	unsigned int const bilinear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

	bool const glide = _WfGliding && sharp && world_marked && !hd_zoom && !_ZoomPopup;
	// If Auto left the stop at map density, ease the square pixels back as it settles.
	float const goal = Camera_Zoom_Target();
	bool const square = !dense && goal > 1.0f && (_WfScaler == WorldFilter::SCALER_NONE || _WfScaler == WorldFilter::SCALER_PIXEL_AA);
	float const amount = square ? std::min(1.0f, std::fabs(zx / goal - 1.0f) / 0.065f) : 1.0f;
	float const glide_params[4] = { 0.0f, -amount, 0.0f, 0.0f };
	float zoom_hd_params[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	float zoom_hd_scale[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	bgfx::TextureHandle tex_hd = BGFX_INVALID_HANDLE;
	bgfx::TextureHandle tex_1x = BGFX_INVALID_HANDLE;
	uint32_t flags_hd = bilinear;
	if (hd_zoom) {
		float const wx = float(_WorldX + _WorldShakeX);
		float const wy = float(_WorldY + _WorldShakeY);
		float const ww = float(_WorldW);
		float const wh = float(_WorldH);
		float const ss = float(std::max(_ZoomWorldSs, 1));
		bool const exact_hd = !_WfGliding && whole(zx / ss) && whole(zy / ss)
			&& whole((_ZoomSrc[0] - wx) * ss) && whole((_ZoomSrc[1] - wy) * ss);
		zoom_hd_params[0] = 1.0f;
		zoom_hd_params[1] = world_marked ? 1.0f : 0.0f;
		zoom_hd_params[2] = fw / ww;
		zoom_hd_params[3] = fh / wh;
		zoom_hd_scale[0] = -wx / ww;
		zoom_hd_scale[1] = flipv ? (1.0f - (fh - wy) / wh) : (-wy / wh);
		zoom_hd_scale[2] = (mark_world || aa_zoomed) ? 1.0f : 0.0f;
		zoom_hd_scale[3] = 0.0f;
		tex_hd = bgfx::TextureHandle{ world_hd_idx };
		tex_1x = bgfx::getTexture(_ZoomBaseTarget);
		flags_hd = exact_hd ? point : bilinear;
	}

	bool const preserve_sharp_alpha = !hd_zoom && sharp && (mark_world || aa_zoomed);
	if (preserve_sharp_alpha) {
		zoom_hd_scale[3] = 1.0f;
	}

	if (dense) {
		float const cw = (float)_DenseW;
		float const ch = (float)_DenseH;
		float const px0 = std::max((_ZoomSrc[0] - (float)grid.X) * dn, 0.0f);
		float const py0 = std::max((_ZoomSrc[1] - (float)grid.Y) * dn, 0.0f);
		float const px1 = std::min(px0 + _ZoomSrc[2] * dn, (float)grid.Width * dn);
		float const py1 = std::min(py0 + _ZoomSrc[3] * dn, (float)grid.Height * dn);
		float const dense_params[4] = { cw, ch, zx / dn, zy / dn };
		float const dense_clamp[4] = { (std::floor(px0) + 0.5f) / cw, (std::floor(py0) + 0.5f) / ch,
			(std::ceil(px1 - 0.001f) - 0.5f) / cw, (std::ceil(py1 - 0.001f) - 0.5f) / ch };
		Submit_Region_Quad(VIEW_ZOOM, bgfx::getTexture(_DenseScene),
			(float)_ZoomDst[0], (float)_ZoomDst[1], (float)(_ZoomDst[0] + _ZoomDst[2]), (float)(_ZoomDst[1] + _ZoomDst[3]),
			px0 / cw, py0 / ch, px1 / cw, py1 / ch, sharp ? bilinear : point, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A,
			sharp ? dense_params : nullptr, sharp ? dense_clamp : nullptr,
			glide ? glide_params : nullptr, preserve_sharp_alpha ? zoom_hd_scale : nullptr);
	} else Submit_Region_Quad(VIEW_ZOOM, scene,
		(float)_ZoomDst[0], (float)_ZoomDst[1], (float)(_ZoomDst[0] + _ZoomDst[2]), (float)(_ZoomDst[1] + _ZoomDst[3]),
		u0, v0, u1, v1, sharp ? bilinear : point, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A,
		sharp ? sharp_params : nullptr, sharp ? sharp_clamp : nullptr,
		hd_zoom ? zoom_hd_params : (glide ? glide_params : nullptr),
		(hd_zoom || preserve_sharp_alpha) ? zoom_hd_scale : nullptr,
		tex_hd, flags_hd, tex_1x, bilinear);
	// Compute the snapped zoom source origin once across world filter, zoom detail/mesh, and
	// UnitInd_Submit_Zoomed so fractional glide and filter snap stay locked to the same phase.
	bool const world_shown = hd_zoom || dense;	// At its own detail; the passes below draw from the 1x scene and would cover it.
	bool const want_snap = !world_shown && world_marked && World_Filter_On() && WorldFilter::Snaps_Origin(_WfScaler, _WfGliding);
	float const snap_shift_x = want_snap ? (float)WorldFilter::Snap_Shift(_WfOriginX, zx) : 0.0f;
	float const snap_shift_y = want_snap ? (float)WorldFilter::Snap_Shift(_WfOriginY, zy) : 0.0f;
	bool world_filter_ran = false;
	if (!world_shown && !glide) {
		world_filter_ran = Submit_World_Filter(scene, zx, zy, exact, world_marked, snap_shift_x, snap_shift_y);
	}
	float const zoomed_src_x = _ZoomSrc[0] + (world_filter_ran ? snap_shift_x : 0.0f);
	float const zoomed_src_y = _ZoomSrc[1] + (world_filter_ran ? snap_shift_y : 0.0f);
	bool gpu_mesh_ran = false;
	if (!world_shown && world_marked && Zoom_Detail_Due()) {
		auto const detail = [&](ZoomDetailPart part) {
			if (ZoomDetail_Ready()) {
				ZoomDetail_Submit(VIEW_ZOOM, part, scene.idx, _FrameWidth, _FrameHeight,
					zoomed_src_x, zoomed_src_y, zx, zy,
					_WorldX + _WorldShakeX, _WorldY + _WorldShakeY, _ZoomDst[0], _ZoomDst[1], _ZoomDst[2], _ZoomDst[3]);
			}
		};
		detail(ZOOM_DETAIL_UNDER_MODELS);
		if (GpuCfx_Has_Zoomed_Prints() && _WorldW > 0 && _WorldH > 0 && _ZoomDst[2] > 0 && _ZoomDst[3] > 0) {
			uint16_t wdepth_idx = bgfx::kInvalidHandle;
			if (GpuTerrain_Get_World_Depth(&wdepth_idx)) {
				int const wx = _WorldX + _WorldShakeX;
				int const wy = _WorldY + _WorldShakeY;
				float const ox = (float)_ZoomDst[0] + ((float)wx - zoomed_src_x) * zx;
				float const oy = (float)_ZoomDst[1] + ((float)wy - zoomed_src_y) * zy;
				GpuPostRect const clip = { std::max(0, _ZoomDst[0]), std::max(0, _ZoomDst[1]), _ZoomDst[0] + _ZoomDst[2], _ZoomDst[1] + _ZoomDst[3] };
				GpuCfx_Submit_Zoomed_Prints(VIEW_ZOOM, ox, oy, zx, zy, _WorldW, _WorldH, clip, wdepth_idx,
					scene.idx, _FrameWidth, _FrameHeight, wx, wy, _OverlayBrightness);
			}
		}
		if (target_has_depth && GpuMesh_Has_Draws()) {
			uint16_t wdepth_idx = bgfx::kInvalidHandle;
			if (GpuTerrain_Get_World_Depth(&wdepth_idx)) {
				GpuMesh_Submit_Zoom(VIEW_ZOOM, bgfx::getTexture(target).idx, scene.idx, wdepth_idx,
					_FrameWidth, _FrameHeight, _WorldW, _WorldH,
					zoomed_src_x, zoomed_src_y, zx, zy,
					_WorldX + _WorldShakeX, _WorldY + _WorldShakeY, _ZoomDst[0], _ZoomDst[1], _ZoomDst[2], _ZoomDst[3], _WfGliding);
				gpu_mesh_ran = true;
			}
		}
		detail(ZOOM_DETAIL_OVER_MODELS);
	}

	/*
	 * HDR10 with highlights raised / zoomed AA: fs_present_sharp already wrote conservative 2x2 UI alpha
	 * coverage directly when preserve_sharp_alpha is set. Only when GpuMesh_Submit_Zoom ran (which uses
	 * the zoom target's alpha channel as scratch and resets it to 1 via MESH_PASS_ALPHA_BACK) do we
	 * restore the UI alpha mask afterward, using the same conservative sharp-alpha path when sharp ran.
	 */
	if ((mark_world || aa_zoomed) && gpu_mesh_ran && !hd_zoom) {
		Submit_Region_Quad(VIEW_ZOOM, scene,
			(float)_ZoomDst[0], (float)_ZoomDst[1], (float)(_ZoomDst[0] + _ZoomDst[2]), (float)(_ZoomDst[1] + _ZoomDst[3]),
			u0, v0, u1, v1, sharp ? bilinear : point, BGFX_STATE_WRITE_A,
			sharp ? sharp_params : nullptr, sharp ? sharp_clamp : nullptr,
			preserve_sharp_alpha ? zoom_hd_params : nullptr,
			preserve_sharp_alpha ? zoom_hd_scale : nullptr);
	}

	// 3D Anti-Aliasing & FidelityFX CAS on zoomed world + 3D meshes, strictly before zoomed 2D HUD.
	if (aa_zoomed && _ZoomDst[2] > 0 && _ZoomDst[3] > 0) {
		OverlayPiece z_pieces[MAX_OVERLAY_PIECES];
		int const z_count = Overlay_Pieces(
			(float)_ZoomDst[0], (float)_ZoomDst[1],
			(float)(_ZoomDst[0] + _ZoomDst[2]), (float)(_ZoomDst[1] + _ZoomDst[3]),
			0, 0, 1.0f, 1.0f, z_pieces);
		if (z_count > 0) {
			GpuPostRect aa_pieces[MAX_OVERLAY_PIECES];
			for (int pi = 0; pi < z_count; ++pi) {
				aa_pieces[pi] = { z_pieces[pi].X0, z_pieces[pi].Y0, z_pieces[pi].X1, z_pieces[pi].Y1 };
			}
			GpuPost_Submit_AA3D(VIEW_ZOOM_AA_COPY, VIEW_ZOOM_AA_EDGE, VIEW_ZOOM_AA_RESOLVE, _Program.idx,
				target.idx, bgfx::getTexture(target).idx,
				_FrameWidth, _FrameHeight, static_cast<int>(_AaMode), _Sharpen3D, aa_pieces, z_count);
		}
	}

	bgfx::setViewFrameBuffer(VIEW_ZOOM_UI, target);
	bgfx::setViewRect(VIEW_ZOOM_UI, 0, 0, uint16_t(_FrameWidth), uint16_t(_FrameHeight));
	bgfx::setViewClear(VIEW_ZOOM_UI, BGFX_CLEAR_NONE);
	Set_View_Transform(VIEW_ZOOM_UI, _FrameWidth, _FrameHeight);
	bgfx::setViewMode(VIEW_ZOOM_UI, bgfx::ViewMode::Sequential);
	// Draw native screen-resolution soft shroud and Fog of War strictly after zoom/HD reconstruction and AA/CAS,
	// and strictly before clean readback and all 2D/zoomed UI layers.
	if (zoom_ui_separate) {
		Submit_Shroud_Overlay_Zoomed(VIEW_ZOOM_UI, zoomed_src_x, zoomed_src_y, zx, zy, _ZoomDst[0], _ZoomDst[1], _ZoomDst[2], _ZoomDst[3]);
	}
	if (!_DeferredCleanShots.empty() && _CleanShotReady == 0) {
		Submit_Clean_Readback(VIEW_ZOOM_UI, bgfx::getTexture(target), true);
	}

	{
		uint16_t ind_depth = bgfx::kInvalidHandle;
#if OPENTS_GPU_TERRAIN
		if (GpuMesh_Has_Sensor_Outlines() && _WorldW > 0 && _WorldH > 0 && _ZoomDst[2] > 0 && _ZoomDst[3] > 0) {
			GpuMesh_Submit_Sensor_Outlines(VIEW_ZOOM_UI, _WorldW, _WorldH,
				zoomed_src_x, zoomed_src_y, zx, zy,
				_WorldX + _WorldShakeX, _WorldY + _WorldShakeY,
				_ZoomDst[0], _ZoomDst[1], _ZoomDst[2], _ZoomDst[3],
				mark_world, _OverlayBrightness, true);
		}
		if (!GpuTerrain_Get_World_Depth(&ind_depth)) {
			ind_depth = bgfx::kInvalidHandle;
		}
		int const clip[4] = { _ZoomDst[0], _ZoomDst[1], _ZoomDst[0] + _ZoomDst[2], _ZoomDst[1] + _ZoomDst[3] };
		Submit_Unit_Outline(VIEW_ZOOM_UI, (float)_ZoomDst[0] + ((float)(_WorldX + _WorldShakeX) - zoomed_src_x) * zx,
			(float)_ZoomDst[1] + ((float)(_WorldY + _WorldShakeY) - zoomed_src_y) * zy, zx, zy, clip, mark_world ? BGFX_STATE_WRITE_A : 0,
			(!zoom_ui_separate && world_marked) ? (dense ? bgfx::getTexture(_DenseScene) : scene) : bgfx::TextureHandle(BGFX_INVALID_HANDLE), dense ? &grid : nullptr);
#endif
		if (zoom_ui_separate && bgfx::isValid(_ZoomUiTarget)) {
			float const ui_u0 = zoomed_src_x / fw;
			float const ui_u1 = (zoomed_src_x + _ZoomSrc[2]) / fw;
			float ui_v0 = zoomed_src_y / fh;
			float ui_v1 = (zoomed_src_y + _ZoomSrc[3]) / fh;
			if (flipv) {
				ui_v0 = 1.0f - ui_v0;
				ui_v1 = 1.0f - ui_v1;
			}
			bool const ui_sharp = !exact && GpuPost_Get_Present_Sharp_Program(nullptr);
			float const ui_hd[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
			float const ui_scale[4] = { 0.0f, 0.0f, 0.0f, -1.0f };
			uint64_t const ui_blend = BGFX_STATE_WRITE_RGB | (mark_world ? BGFX_STATE_WRITE_A : 0)
				| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
			Submit_Region_Quad(VIEW_ZOOM_UI, bgfx::getTexture(_ZoomUiTarget),
				(float)_ZoomDst[0], (float)_ZoomDst[1], (float)(_ZoomDst[0] + _ZoomDst[2]), (float)(_ZoomDst[1] + _ZoomDst[3]),
				ui_u0, ui_v0, ui_u1, ui_v1, ui_sharp ? bilinear : point, ui_blend,
				ui_sharp ? sharp_params : nullptr, ui_sharp ? sharp_clamp : nullptr,
				ui_sharp ? ui_hd : nullptr, ui_sharp ? ui_scale : nullptr);
		}
		UnitInd_Submit_Zoomed(VIEW_ZOOM_UI, zoomed_src_x, zoomed_src_y, zx, zy,
			_WorldX + _WorldShakeX, _WorldY + _WorldShakeY, _WorldW, _WorldH,
			_ZoomDst[0], _ZoomDst[1], _ZoomDst[2], _ZoomDst[3], ind_depth);
	}

	if (bgfx::isValid(_ScreenUiTexture)) {
		uint64_t const ui_alpha = mark_world ? BGFX_STATE_WRITE_A : 0;	// The layer's alpha is 1 on the interface, 0 off it.
		for (GpuPostRect const & r : _ScreenUiRects) {
			Submit_Region_Quad(VIEW_ZOOM_UI, _ScreenUiTexture, (float)r.X0, (float)r.Y0, (float)r.X1, (float)r.Y1,
				(float)r.X0 / fw, (float)r.Y0 / fh, (float)r.X1 / fw, (float)r.Y1 / fh,
				point, BGFX_STATE_WRITE_RGB | ui_alpha | BGFX_STATE_BLEND_ALPHA);
		}
	}

	// Menus and dialogs painted over the battlefield are not part of it: they stay as drawn.
	Submit_Zoom_Exclusions(VIEW_ZOOM_UI, fw, fh);
	GpuShell_Submit_Hud_Cameos(VIEW_ZOOM_UI, _FrameWidth, _FrameHeight);
	GpuShell_Submit_Hud_Super(VIEW_ZOOM_UI, _FrameWidth, _FrameHeight);
	if (modal) GpuShell_Submit_Ingame_Modal(VIEW_ZOOM_UI, _FrameWidth, _FrameHeight);
	// The popup pass applies its own dimming when it samples this target.
	if (!separate) _ZoomHeldValid = !modal && !_ZoomPopup && _OverlayBrightness >= 0.999f;

	return(bgfx::getTexture(target));
}


/// <summary>
/// Builds an orthographic projection over a target measured in pixels, with the origin in
/// its top left corner.
/// </summary>
static void Build_Ortho_Projection(float * result, int width, int height)
{
	const float depthnear = 0.0f;
	const float depthfar = 1000.0f;
	const bool homogeneous = bgfx::getCaps()->homogeneousDepth;

	memset(result, 0, sizeof(float) * 16);

	result[0] = 2.0f / (float)width;
	result[5] = -2.0f / (float)height;
	result[10] = homogeneous ? 2.0f / (depthfar - depthnear) : 1.0f / (depthfar - depthnear);
	result[12] = -1.0f;
	result[13] = 1.0f;
	result[14] = homogeneous ? -(depthfar + depthnear) / (depthfar - depthnear) : -depthnear / (depthfar - depthnear);
	result[15] = 1.0f;
}


/// <summary>
/// Sets a view to draw into a target of the given size using pixel coordinates.
/// </summary>
static void Set_View_Transform(bgfx::ViewId view, int width, int height)
{
	float projection[16];
	bgfx::setViewRect(view, 0, 0, (uint16_t)width, (uint16_t)height);
	Build_Ortho_Projection(projection, width, height);
	bgfx::setViewTransform(view, NULL, projection);
}


/// <summary>
/// Discards the intermediate target the pixel art filter magnifies through.
/// </summary>
static void Destroy_Prescale_Target(void)
{
	if (bgfx::isValid(_PrescaleTarget)) {
		Pre_Free_FrameBuffer(_PrescaleTarget, 1);
		bgfx::destroy(_PrescaleTarget);
		_PrescaleTarget = BGFX_INVALID_HANDLE;
	}
	_PrescaleWidth = 0;
	_PrescaleHeight = 0;
}


/// <summary>
/// Makes sure the pixel art filter has an intermediate target of the requested size.
/// </summary>
/// <returns>bool; Is a target of that size ready to render into?</returns>
static bool Ensure_Prescale_Target(int width, int height)
{
	if (bgfx::isValid(_PrescaleTarget) && _PrescaleWidth == width && _PrescaleHeight == height) {
		return(true);
	}

	Destroy_Prescale_Target();

	const bgfx::Caps * caps = bgfx::getCaps();
	if (width <= 0 || height <= 0 || width > caps->limits.maxTextureSize || height > caps->limits.maxTextureSize) {
		return(false);
	}

	_PrescaleTarget = bgfx::createFrameBuffer((uint16_t)width, (uint16_t)height, bgfx::TextureFormat::BGRA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!bgfx::isValid(_PrescaleTarget)) {
		return(false);
	}

	_PrescaleWidth = width;
	_PrescaleHeight = height;
	return(true);
}


/// <summary>
/// Points a view at the scene the present's grid stands for, in frame pixels: RT_SCENE, or the dense target through the
/// grid's view matrix.
/// </summary>
static void Set_Scene_View(bgfx::ViewId view)
{
	SceneGrid const & grid = Scene_Grid();
	bgfx::setViewClear(view, BGFX_CLEAR_NONE);
	bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
	if (grid.Density <= 1) {
		bgfx::setViewFrameBuffer(view, _SceneTarget);
		Set_View_Transform(view, _FrameWidth, _FrameHeight);
		return;
	}
	int const width = grid.Width * grid.Density;
	int const height = grid.Height * grid.Density;
	float matrix[16];
	float projection[16];
	Grid_View_Matrix(grid, matrix);
	Build_Ortho_Projection(projection, width, height);
	bgfx::setViewFrameBuffer(view, _DenseScene);
	bgfx::setViewRect(view, 0, 0, (uint16_t)width, (uint16_t)height);
	bgfx::setViewTransform(view, matrix, projection);
}


static void Destroy_Scene_Target(void)
{
	if (bgfx::isValid(_SceneTarget)) {
		Pre_Free_FrameBuffer(_SceneTarget, 1);
		bgfx::destroy(_SceneTarget);
		_SceneTarget = BGFX_INVALID_HANDLE;
	}
	_SceneWidth = 0;
	_SceneHeight = 0;
}


static bool Ensure_Scene_Target(int width, int height)
{
	if (bgfx::isValid(_SceneTarget) && _SceneWidth == width && _SceneHeight == height) {
		return(true);
	}

	Destroy_Scene_Target();

	const bgfx::Caps * caps = bgfx::getCaps();
	if (width <= 0 || height <= 0 || width > caps->limits.maxTextureSize || height > caps->limits.maxTextureSize) {
		return(false);
	}

	_SceneTarget = bgfx::createFrameBuffer(
		(uint16_t)width,
		(uint16_t)height,
		bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!bgfx::isValid(_SceneTarget)) {
		DebugString("Scene target creation failed for %dx%d BGRA8; falling back to direct present\n", width, height);
		return(false);
	}

	_SceneWidth = width;
	_SceneHeight = height;
	DebugString("Scene target is %dx%d BGRA8\n", width, height);
	return(true);
}


bool Backend_Scene_Target_Ready(void)
{
	if (!_Initialized) return(false);
	// Before the first present the frame size is not known; that present makes the target.
	if (_FrameWidth <= 0 || _FrameHeight <= 0) return(true);
	return(bgfx::isValid(_SceneTarget) || Ensure_Scene_Target(_FrameWidth, _FrameHeight));
}


void Backend_Set_Render_Thread(bool wanted)
{
	if (!_Initialized) {
		_RenderThreadWanted = wanted;
	}
}


bool Backend_Render_Thread_Active(void)
{
	return(_RenderThreadOn);
}


// Only the Direct3D backends run threaded for now; AUTO resolves to one of them on Windows.
static bool Render_Thread_Eligible(BackendRenderer renderer)
{
	return(renderer == BACKEND_RENDERER_AUTO || renderer == BACKEND_RENDERER_D3D11 || renderer == BACKEND_RENDERER_D3D12);
}


static RenderThread::StepResult Render_Step(void)
{
	// A short wait so that Stop is never held up for long; bgfx answers Timeout when no frame arrives.
	switch (bgfx::renderFrame(100)) {
		case bgfx::RenderFrame::Render:
		case bgfx::RenderFrame::Exiting:
			return(RenderThread::STEP_RENDERED);

		case bgfx::RenderFrame::Timeout:
			return(RenderThread::STEP_WAITED);

		default:
			return(RenderThread::STEP_IDLE);
	}
}


static void Render_Thread_Start_Up(void)
{
	// Naming is optional (Windows 10 and later); the stack guarantee lets the exception report run
	// after a stack overflow on this thread.
	typedef HRESULT (WINAPI * SetThreadDescriptionFn)(HANDLE, PCWSTR);
	HMODULE const kernel = GetModuleHandleA("kernel32.dll");
	SetThreadDescriptionFn const set_name = kernel != NULL ? (SetThreadDescriptionFn)GetProcAddress(kernel, "SetThreadDescription") : NULL;
	if (set_name != NULL) {
		set_name(GetCurrentThread(), L"OpenTS render thread");
	}
	ULONG guarantee = 64 * 1024;
	SetThreadStackGuarantee(&guarantee);
	Exception_Register_Render_Thread(GetCurrentThreadId());
	PerfMon::Register_Render_Thread();
	RenderPrep::Prefer_Primary_Cores();
}


static bool Start_Render_Thread(void)
{
	RenderThread::Config config;
	config.Step = Render_Step;
	config.On_Start = Render_Thread_Start_Up;
	_RenderThreadOn = RenderThread::Start(config);
	return(_RenderThreadOn);
}


static void Stop_Render_Thread(void)
{
	if (_RenderThreadOn) {
		RenderThread::Stop();
		Exception_Register_Render_Thread(0);
		_RenderThreadOn = false;
	}
}


/// <summary>
/// Starts the renderer on an existing window.
/// </summary>
/// <param name="window">The window the frame is presented into.</param>
/// <param name="drawablewidth">The drawable area's width in physical pixels.</param>
/// <param name="drawableheight">The drawable area's height in physical pixels.</param>
/// <param name="renderer">Which graphics API to ask for, or auto to let bgfx decide.</param>
/// <param name="vsync">Should presents wait for the display's refresh?</param>
/// <returns>bool; Did the renderer start?</returns>
static bool Backend_Init_Internal(NativeWindow const & window, int drawablewidth, int drawableheight, BackendRenderer renderer, bool vsync, bool reset_policy)
{
	if (_Initialized) {
		return(true);
	}

	if (reset_policy) {
		_DeviceLostPolicy.Reset();
		_DeviceRecovered = false;
	}
	{
		std::lock_guard<std::mutex> lock(_DeviceLostLock);
		_DeviceLostPending = false;
		_DeviceLostMessage.clear();
	}
	_HasInitParams = true;
	_InitWindow = window;
	_InitRenderer = renderer;
	_InitVSync = vsync;
	_ScreenshotQueuedInSubmit = false;

	g_bgfxHooks.Flip_Before_Post.store(RenderPrep::Flip_Before_Post(), std::memory_order_relaxed);
	bool const batch_kicks = RenderPrep::D3D12_Batch_Kicks();
	g_bgfxHooks.Batch_Kicks.store(batch_kicks, std::memory_order_relaxed);
	g_bgfxHooks.Kick_After_View_Mask.store(
		batch_kicks ? ((uint64_t(1) << VIEW_WORLD) | (uint64_t(1) << VIEW_UI_SPRITES)) : uint64_t(0),
		std::memory_order_relaxed);
	g_bgfxHooks.Set_Tiled_Streaming_Enabled(RenderPrep::D3D12_Tiled_Streaming());
	g_bgfxHooks.Set_Async_Copy_Enabled(RenderPrep::D3D12_Async_Copy());
	_LastD3D12TexCreates = 0;

	// Either way bgfx is told before init that the application drives renderFrame, which stops it
	// making a thread of its own. With the render thread the first call is made on that thread; without
	// it, here, which keeps the renderer on the game thread (a present from inside a dialog's paint
	// handler then renders at once).
	API_THREAD_REGISTER();
	bool const threaded = _RenderThreadWanted && Render_Thread_Eligible(renderer) && Start_Render_Thread();
	if (!threaded) {
		bgfx::renderFrame();
	}

	_DrawableWidth = drawablewidth;
	_DrawableHeight = drawableheight;
	_ResetFlags = Build_Reset_Flags(vsync);
	GpuMesh_Set_Aniso_Mode(static_cast<int>(_AnisoMode));

	bgfx::Init init;
	init.platformData.ndt = window.Display;
	init.platformData.nwh = window.Handle;
	init.platformData.type = window.Type == NATIVE_WINDOW_WAYLAND
		? bgfx::NativeWindowHandleType::Wayland
		: bgfx::NativeWindowHandleType::Default;
	init.resolution.width = (uint32_t)drawablewidth;
	init.resolution.height = (uint32_t)drawableheight;
	init.resolution.reset = _ResetFlags;
	init.callback = &_Callback;
	init.allocator = &_Allocator;
	init.limits.maxTransientVbSize = TRANSIENT_VERTEX_BUFFER_BYTES;
	init.limits.maxTransientIbSize = TRANSIENT_INDEX_BUFFER_BYTES;
	// A draw list that grows by itself drops what goes beyond it for a frame, and every plant and machine in view is a draw of its own.
	init.limits.numDrawCalls = 32768;
	init.limits.numDrawCallPeakFrames = 0;

	switch (renderer) {
		case BACKEND_RENDERER_D3D11:
			init.type = bgfx::RendererType::Direct3D11;
			break;

		case BACKEND_RENDERER_D3D12:
			init.type = bgfx::RendererType::Direct3D12;
			break;

		case BACKEND_RENDERER_VULKAN:
			init.type = bgfx::RendererType::Vulkan;
			break;

		case BACKEND_RENDERER_OPENGL:
			init.type = bgfx::RendererType::OpenGL;
			break;

		default:
			init.type = bgfx::RendererType::Count;
			break;
	}

	g_bgfxHooks.Log_Line = [](char const * line) { DebugString("%s\n", line); };
	g_bgfxHooks.Submit_Frame_Num.store(0u, std::memory_order_relaxed);
	g_bgfxHooks.Zoom_Active.store(false, std::memory_order_relaxed);
	PsoAhead::Attach();
	if (!bgfx::init(init)) {
		g_bgfxHooks.Log_Line = nullptr;
		Stop_Render_Thread();
		return(false);
	}

	Init_Pso_Cache();

	_VertexLayout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
		.end();

	bgfx::RendererType::Enum type = bgfx::getRendererType();
	bgfx::ShaderHandle vertexshader = bgfx::createEmbeddedShader(_EmbeddedShaders, type, "vs_ocornut_imgui");
	bgfx::ShaderHandle fragmentshader = bgfx::createEmbeddedShader(_EmbeddedShaders, type, "fs_ocornut_imgui");

	if (!bgfx::isValid(vertexshader) || !bgfx::isValid(fragmentshader)) {
		PsoAhead::Stop();
		bgfx::shutdown();
		Stop_Render_Thread();
		Shutdown_Pso_Cache();
		return(false);
	}

	_Program = bgfx::createProgram(vertexshader, fragmentshader, true);
	_TextureSampler = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler);

	if (!bgfx::isValid(_Program) || !bgfx::isValid(_TextureSampler)) {
		PsoAhead::Stop();
		bgfx::shutdown();
		Stop_Render_Thread();
		Shutdown_Pso_Cache();
		return(false);
	}

	opents::subsystems::RenderBackendType backend_type = opents::subsystems::RenderBackendType::SoftwareFallback;
	switch (type) {
		case bgfx::RendererType::Direct3D12:
			backend_type = opents::subsystems::RenderBackendType::Direct3D12;
			break;
		case bgfx::RendererType::Vulkan:
			backend_type = opents::subsystems::RenderBackendType::Vulkan;
			break;
		case bgfx::RendererType::Metal:
			backend_type = opents::subsystems::RenderBackendType::Metal;
			break;
		default:
			backend_type = opents::subsystems::RenderBackendType::Direct3D12;
			break;
	}

	opents::subsystems::GBufferDimensions dims;
	dims.width = (uint32_t)(drawablewidth > 0 ? drawablewidth : 1920);
	dims.height = (uint32_t)(drawableheight > 0 ? drawableheight : 1080);
	dims.aspect_ratio = (dims.height > 0) ? (float)dims.width / (float)dims.height : (16.0f / 9.0f);
	_FrameGraph.Initialize(backend_type, dims);
	_FrameGraph.SetVisualMode(opents::gfx::RenderVisualMode::ModernizedHdPbr);

#if OPENTS_GPU_TERRAIN
	// A pass that fails to start leaves the CPU terrain on screen as before.
	GpuTerrain_Init();
#endif

	GpuPost_Init();
	GpuLight_Init();
	GpuCompare_Init();

	GpuShell_Init();
	if (bgfx::getCaps()->limits.maxViews > VIEW_MOVIE_READ && GpuMovie_Init()) {
		GpuMovie_Set_Views(VIEW_MOVIE_DECODE, VIEW_MOVIE_RESTORE, VIEW_MOVIE_CAS, VIEW_MOVIE_SHOW, VIEW_MOVIE_READ);
	}

	_Initialized = true;
	DebugString("Renderer: %s thread\n", _RenderThreadOn ? "separate render" : "single (game)");
	if (_GpuProfilerEnabled || _StatsOverlay) {
		bgfx::setDebug((_GpuProfilerEnabled ? BGFX_DEBUG_PROFILER : BGFX_DEBUG_NONE) | (_StatsOverlay ? BGFX_DEBUG_STATS : BGFX_DEBUG_NONE));
	}
	return(true);
}


bool Backend_Init(NativeWindow const & window, int drawablewidth, int drawableheight, BackendRenderer renderer, bool vsync)
{
	return(Backend_Init_Internal(window, drawablewidth, drawableheight, renderer, vsync, true));
}


/// <summary>
/// Shuts the renderer down and releases everything it created.
/// </summary>
static void Backend_Shutdown_Internal(bool clear_completed_screenshots)
{
	if (!_Initialized) {
		return;
	}
	API_THREAD_ASSERT("Backend_Shutdown");
	DebugString("[BGFX] targets high-water mark: %lld MB (heaps=%s) d3d12_tex_creates=%llu tiled_pool=%llu/%llu MB small_pool=%llu/%llu MB\n",
		static_cast<long long>(g_bgfxHooks.Target_Peak_Bytes.load(std::memory_order_relaxed) >> 20),
		g_bgfxHooks.Target_Heaps.load(std::memory_order_relaxed) ? "placed" : "committed",
		static_cast<unsigned long long>(g_bgfxHooks.D3D12_Texture_Creates()),
		static_cast<unsigned long long>(g_bgfxHooks.Tiled_Pool_Mapped_Bytes() >> 20),
		static_cast<unsigned long long>(g_bgfxHooks.Tiled_Pool_Reserved_Bytes() >> 20),
		static_cast<unsigned long long>(g_bgfxHooks.Small_Pool_Used_Bytes() >> 20),
		static_cast<unsigned long long>(g_bgfxHooks.Small_Pool_Capacity_Bytes() >> 20));

	Destroy_Prescale_Target();
	Destroy_Scene_Target();
	Destroy_Dense_Scene();
	Destroy_Zoom_Base_Target();
	Destroy_Zoom_Target();
	Destroy_Sdr_Target();
	Destroy_Clean_Shot_Texture();
	Destroy_Clip_Capture_Targets();
	_ResetReservePending = false;
	_ResizeReserveDelay = 0;
	for (bgfx::UniformHandle * u : { &_ClipDstUniform, &_ClipFitUniform, &_ClipSrcUniform }) {
		if (bgfx::isValid(*u)) {
			bgfx::destroy(*u);
			*u = BGFX_INVALID_HANDLE;
		}
	}
	_ClipCaptureActive = false;
	_ClipBadgeActive = false;
	_ClipBadgePaused = false;
	_AreaOverlayActive = false;
	_AreaOverlayDragging = false;
	if (bgfx::isValid(_HdrUniform)) {
		bgfx::destroy(_HdrUniform);
		_HdrUniform = BGFX_INVALID_HANDLE;
	}
	for (bgfx::UniformHandle * u : { &_HdrFlashUniform, &_HdrMapUniform, &_HdrPreSampler }) {
		if (bgfx::isValid(*u)) {
			bgfx::destroy(*u);
			*u = BGFX_INVALID_HANDLE;
		}
	}
	_HdrActive = false;			// bgfx starts again with the 8-bit back buffer.
	_HdrDisplayRead = false;
	_HdrLogged = false;
	_HdrProbeCountdown = -1;
	_HdrProbeQueued = false;
	_HdrEncodeFailed = false;
	_HdrEncodeGpuMs.clear();
	_HdrEncodeCostLogged = false;
	if (bgfx::isValid(_ScreenUiTexture)) {
		bgfx::destroy(_ScreenUiTexture);
		_ScreenUiTexture = BGFX_INVALID_HANDLE;
	}
	_ScreenUiW = 0;
	_ScreenUiH = 0;
	_ScreenUiFailed = false;
	_ScreenUiRects.clear();
	_ScreenUiSent.clear();
	_ZoomOn = false;
	_ZoomPopup = false;
	_ZoomPopupAllowEmpty = false;
	_ZoomHeldValid = false;
	_ZoomPopupLogged = false;
	_ZoomPopupFailed = false;
	_WfGliding = false;
	ZoomDetail_Set_Gliding(false);
	_KeyedPieces.clear();
	_KeyedSparse = false;
	Reset_Keyed_Scan_Tracking();

	GpuShell_Shutdown();
	GpuMovie_Shutdown();
	GpuCompare_Shutdown();
#if defined(OPENTS_VFX_DEMO)
	VfxDemo::Release();
#endif
	GpuLight_Shutdown();
	GpuPost_Shutdown();
	_LastGpuTimeMs = 0.0;

	GpuFps_Shutdown();

#if OPENTS_GPU_TERRAIN
	GpuTerrain_Shutdown();
#endif

	if (bgfx::isValid(_FrameTexture)) {
		bgfx::destroy(_FrameTexture);
		_FrameTexture = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_CloudTexture)) {
		bgfx::destroy(_CloudTexture);
		_CloudTexture = BGFX_INVALID_HANDLE;
	}
	_CloudTextureFailed = false;
	if (bgfx::isValid(_CloudFairTexture)) {
		bgfx::destroy(_CloudFairTexture);
		_CloudFairTexture = BGFX_INVALID_HANDLE;
	}
	_CloudFairTextureFailed = false;
	_CloudFairStrength = 0.0f;
	if (bgfx::isValid(_DustTexture)) {
		bgfx::destroy(_DustTexture);
		_DustTexture = BGFX_INVALID_HANDLE;
	}
	_DustTextureFailed = false;
	if (bgfx::isValid(_SkyTexture)) {
		bgfx::destroy(_SkyTexture);
		_SkyTexture = BGFX_INVALID_HANDLE;
	}
	_SkyTextureFailed = false;
	_SkyFreshPresents = 0;
	_CloudFreshPresents = 0;
	_CloudHeld = false;
	if (bgfx::isValid(_LightTexture)) {
		bgfx::destroy(_LightTexture);
		_LightTexture = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_DimTexture)) {
		bgfx::destroy(_DimTexture);
		_DimTexture = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_PerfMonTexture)) {
		bgfx::destroy(_PerfMonTexture);
		_PerfMonTexture = BGFX_INVALID_HANDLE;
	}
	_PerfMonTexW = 0;
	_PerfMonTexH = 0;
	PerfMonOverlay::Release();
	_LightTextureFailed = false;
	_LightCount = 0;
	_LightFreshPresents = 0;
	_LightHeld = false;
	if (bgfx::isValid(_ShroudTexture)) {
		bgfx::destroy(_ShroudTexture);
		_ShroudTexture = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_ShroudNoiseTexture)) {
		bgfx::destroy(_ShroudNoiseTexture);
		_ShroudNoiseTexture = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_ShroudWideTexture)) {
		bgfx::destroy(_ShroudWideTexture);
		_ShroudWideTexture = BGFX_INVALID_HANDLE;
	}
	_ShroudWideW = 0;
	_ShroudWideH = 0;
	if (bgfx::isValid(_ShroudWideSampler)) {
		bgfx::destroy(_ShroudWideSampler);
		_ShroudWideSampler = BGFX_INVALID_HANDLE;
	}
	for (bgfx::UniformHandle & uniform : _ShroudUniforms) {
		if (bgfx::isValid(uniform)) {
			bgfx::destroy(uniform);
			uniform = BGFX_INVALID_HANDLE;
		}
	}
	for (bgfx::UniformHandle * u : { &_SharpUniform, &_SharpClampUniform, &_ZoomHdUniform, &_ZoomHdScaleUniform, &_ZoomWorldHdSampler, &_ZoomWorld1xSampler, &_UnitOutlineUniform, &_UiCoverSampler }) {
		if (bgfx::isValid(*u)) {
			bgfx::destroy(*u);
			*u = BGFX_INVALID_HANDLE;
		}
	}
	for (bgfx::UniformHandle & uniform : _WfUniform) {
		if (bgfx::isValid(uniform)) {
			bgfx::destroy(uniform);
			uniform = BGFX_INVALID_HANDLE;
		}
	}
	_ShroudTextureFailed = false;
	_ShroudTexW = 0;
	_ShroudTexH = 0;
	_ShroudFreshPresents = 0;
	_ShroudHeld = false;
	_WorldFreshPresents = 0;
	_WorldHeld = false;
	_OverlayBrightness = 1.0f;
	if (bgfx::isValid(_UiMaskTexture)) {
		bgfx::destroy(_UiMaskTexture);
		_UiMaskTexture = BGFX_INVALID_HANDLE;
	}
	_UiMaskW = 0;
	_UiMaskH = 0;
	_UiMaskFailed = false;
	_UiMaskRects.clear();
	if (bgfx::isValid(_TextureSampler)) {
		bgfx::destroy(_TextureSampler);
		_TextureSampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_Program)) {
		bgfx::destroy(_Program);
		_Program = BGFX_INVALID_HANDLE;
	}

	delete [] _ConvertBuffer;
	_ConvertBuffer = NULL;

	_FrameGraph.Shutdown();

	PsoAhead::Stop();
	// Runs the frames still in flight; a request still unanswered after it will never be answered.
	bgfx::shutdown();
	g_bgfxHooks.Log_Line = nullptr;
	g_bgfxHooks.Submit_Frame_Num.store(0u, std::memory_order_relaxed);
	g_bgfxHooks.Zoom_Active.store(false, std::memory_order_relaxed);
	g_bgfxHooks.Batch_Kicks.store(false, std::memory_order_relaxed);
	g_bgfxHooks.Kick_After_View_Mask.store(0u, std::memory_order_relaxed);
	g_bgfxHooks.Reset_Tiled_State();
	_LastD3D12TexCreates = 0;
	Stop_Render_Thread();
	Stop_Screenshot_Writer();
	Abandon_Pending_Screenshots(false, clear_completed_screenshots);
	_ScreenshotQueuedInSubmit = false;
	Shutdown_Pso_Cache();
	HdrDisplay_Shutdown();

	_FrameWidth = 0;
	_FrameHeight = 0;
	_Initialized = false;
}


void Backend_Shutdown(void)
{
	Backend_Shutdown_Internal(true);
}


/// <summary>
/// Points the renderer at a frame of the given size, replacing any earlier one.
/// </summary>
/// <returns>bool; Is a texture of that size ready to receive frames?</returns>
bool Backend_Set_Frame_Size(int width, int height)
{
	API_THREAD_ASSERT("Backend_Set_Frame_Size");
	if (!_Initialized || width <= 0 || height <= 0) {
		return(false);
	}

	if (bgfx::isValid(_FrameTexture) && _FrameWidth == width && _FrameHeight == height) {
		return(true);
	}

	if (bgfx::isValid(_FrameTexture)) {
		bgfx::destroy(_FrameTexture);
		_FrameTexture = BGFX_INVALID_HANDLE;
	}

	// bgfx names packed formats from their low bits up, so its B5G6R5 is the layout the
	// game already draws in. Emulated support would convert every upload on the way
	// through, which is what the fallback below does more cheaply.
	const bgfx::Caps * caps = bgfx::getCaps();
	_FrameIs565 = (caps->formats[bgfx::TextureFormat::B5G6R5] & BGFX_CAPS_FORMAT_TEXTURE_2D) != 0;

	_FrameTexture = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, false, 1, _FrameIs565 ? bgfx::TextureFormat::B5G6R5 : bgfx::TextureFormat::BGRA8);
	if (!bgfx::isValid(_FrameTexture)) {
		return(false);
	}

	delete [] _ConvertBuffer;
	_ConvertBuffer = NULL;

	if (!_FrameIs565) {
		if (_ConvertTable[0xFFFF] == 0) {
			Build_Convert_Table();
		}
		_ConvertBuffer = new unsigned int[width * height];
	}

	if (_FrameWidth != width || _FrameHeight != height) {
		Destroy_Zoom_Base_Target();
		Destroy_Dense_Scene();
		Retry_Dense_Scene();
		GpuPost_AA3D_Release_Targets();
		_ResetReservePending = true;
	}
	_FrameWidth = width;
	_FrameHeight = height;
	_LightHeld = false;
	_CloudHeld = false;
	_ShroudHeld = false;
	_LightFreshPresents = 0;
	_CloudFreshPresents = 0;
	_SkyFreshPresents = 0;
	_ShroudFreshPresents = 0;
	_WorldHeld = false;
	_WorldFreshPresents = 0;
	_WorldStale = false;	// A new texture: the caller uploads all of it.
	_PendingUploads.clear();
	Reset_Keyed_Scan_Tracking();
	_UiMaskRects.clear();	// The mask is remade at the new size with the next set.
	GpuPost_Hold(false);
	Ensure_Scene_Target(width, height);
	DebugString("Present texture is %dx%d %s\n", width, height, _FrameIs565 ? "B5G6R5" : "BGRA8");
	return(true);
}


void Backend_Set_Gpu_Profiler(bool enabled)
{
	_GpuProfilerEnabled = enabled;
	if (_Initialized) {
		bgfx::setDebug((enabled ? BGFX_DEBUG_PROFILER : BGFX_DEBUG_NONE) | (_StatsOverlay ? BGFX_DEBUG_STATS : BGFX_DEBUG_NONE));
	}
}


void Backend_Set_Stats_Overlay(bool enabled)
{
	_StatsOverlay = enabled;
	if (_Initialized) {
		bgfx::setDebug((_GpuProfilerEnabled ? BGFX_DEBUG_PROFILER : BGFX_DEBUG_NONE) | (enabled ? BGFX_DEBUG_STATS : BGFX_DEBUG_NONE));
	}
}


double Backend_Gpu_Time_Ms(void)
{
	return(_LastGpuTimeMs);
}

void Backend_Take_Frame_Call_Stats(double * total_ms, unsigned int * count)
{
	if (total_ms != nullptr) {
		*total_ms = _FrameCallMs;
	}
	if (count != nullptr) {
		*count = _FrameCallCount;
	}
	_FrameCallMs = 0.0;
	_FrameCallCount = 0;
}


bool Backend_Gpu_Post_Available(void)
{
	return(_Initialized && bgfx::isValid(_SceneTarget) && GpuPost_Is_Available());
}


bool Backend_Gpu_Weather_Available(void)
{
	return(_Initialized && bgfx::isValid(_SceneTarget) && GpuPost_Weather_Available());
}


/// <summary>
/// Turns waiting for the display's refresh on or off for later presents.
/// </summary>
void Backend_Set_VSync(bool vsync)
{
	API_THREAD_ASSERT("Backend_Set_VSync");
	if (!_Initialized) {
		return;
	}

	unsigned int flags = Build_Reset_Flags(vsync);
	_InitVSync = vsync;
	if (flags == _ResetFlags) {
		return;
	}

	_ResetFlags = flags;
	if (_DrawableWidth > 0 && _DrawableHeight > 0) {
		bgfx::reset((uint32_t)_DrawableWidth, (uint32_t)_DrawableHeight, _ResetFlags,
			_HdrActive ? bgfx::TextureFormat::RGB10A2 : bgfx::TextureFormat::BGRA8);
		_ResetReservePending = true;
	}
}


void Backend_Set_Scene_Density(int mode)
{
	AA3D::SceneDensity const density = AA3D::Clamp_SceneDensity(mode);
	if (density != _SceneDensity) {
		_SceneDensity = density;
		Retry_Dense_Scene();
	}
}


void Backend_Set_AA3D(int aa_mode, int aniso_mode, int sharpen_3d)
{
	_AaMode = AA3D::Clamp_AntiAlias(aa_mode);
	_AnisoMode = AA3D::Clamp_Aniso(aniso_mode);
	_Sharpen3D = AA3D::Clamp_Sharpen(sharpen_3d);
	GpuMesh_Set_Aniso_Mode(static_cast<int>(_AnisoMode));
	if (!_Initialized) {
		return;
	}
	if (!AA3D::Post_Pass_Active(_AaMode, _Sharpen3D)) {
		GpuPost_AA3D_Release_Targets();
	}
	unsigned int const flags = Build_Reset_Flags(_InitVSync);
	if (flags != _ResetFlags) {
		_ResetFlags = flags;
		if (_DrawableWidth > 0 && _DrawableHeight > 0) {
			bgfx::reset((uint32_t)_DrawableWidth, (uint32_t)_DrawableHeight, _ResetFlags,
				_HdrActive ? bgfx::TextureFormat::RGB10A2 : bgfx::TextureFormat::BGRA8);
			_ResetReservePending = true;
		}
	}
}


/// <summary>
/// Reports whether the GPU texture holds the game's 565 pixels without a CPU widen.
/// </summary>
bool Backend_Frame_Is_565(void)
{
	return(_FrameIs565);
}


/// <summary>
/// Tells the renderer the drawable area changed size.
/// </summary>
void Backend_On_Resize(int drawablewidth, int drawableheight)
{
	API_THREAD_ASSERT("Backend_On_Resize");
	if (!_Initialized || drawablewidth <= 0 || drawableheight <= 0) {
		return;
	}

	if (_DrawableWidth == drawablewidth && _DrawableHeight == drawableheight) {
		return;
	}

	_DrawableWidth = drawablewidth;
	_DrawableHeight = drawableheight;
	_FrameGraph.Resize((uint32_t)drawablewidth, (uint32_t)drawableheight);
	bgfx::reset((uint32_t)drawablewidth, (uint32_t)drawableheight, _ResetFlags);
	_ResizeReserveDelay = TargetHeap::RESIZE_SETTLE_FRAMES;	// Rebuild reserve once window dragging settles.
	_HdrEncodeFailed = false;	// A new size may get the HDR10 encode target that failed before.
}


/// <summary>
/// Writes a rectangle of 565 pixels into the present texture.
/// </summary>
static void Upload_Frame_Rect(int x, int y, int width, int height, void const * pixels, int pitch)
{
	FrameProf::Scope prof_upload(FrameProf::S_Upload);
	if (!_Initialized || pixels == NULL || !bgfx::isValid(_FrameTexture) || width <= 0 || height <= 0) {
		return;
	}

	if (x < 0 || y < 0 || x + width > _FrameWidth || y + height > _FrameHeight) {
		return;
	}

	if (_FrameIs565) {
		if (pitch == width * 2) {
			/*
			 * Phase 1 (C): reference the caller's pixels instead of copying 16 MB at 4K. With the
			 * renderer on the game thread, Context::frame -> swap -> renderFrame consumes the update
			 * inline, and every caller (Backend_Present, video.cpp) calls Backend_Submit_Present
			 * straight after without touching the pixels, which ends in bgfx::frame() whenever the
			 * drawable is non-empty. A minimised window skips that frame(), so the update keeps its
			 * own copy then. With a render thread the pixels are read after frame() returns, while the
			 * game draws the next frame into them, so they are always copied.
			 */
			extern bool Phase1_Optimisations;
			bool frame_follows = Phase1_Optimisations && !_RenderThreadOn && _DrawableWidth > 0 && _DrawableHeight > 0;
			bgfx::Memory const * mem = frame_follows
				? bgfx::makeRef(pixels, (uint32_t)(height * pitch))
				: bgfx::copy(pixels, (uint32_t)(height * pitch));
			bgfx::updateTexture2D(_FrameTexture, 0, 0, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height, mem, (uint16_t)pitch);
		} else {
			uint32_t const row_bytes = (uint32_t)(width * 2);
			bgfx::Memory const * mem = bgfx::alloc(row_bytes * (uint32_t)height);
			char const * src = static_cast<char const *>(pixels);
			char * dst = reinterpret_cast<char *>(mem->data);
			for (int row = 0; row < height; ++row) {
				std::memcpy(dst + static_cast<size_t>(row) * row_bytes, src + static_cast<size_t>(row) * static_cast<size_t>(pitch), row_bytes);
			}
			bgfx::updateTexture2D(_FrameTexture, 0, 0, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height, mem, (uint16_t)row_bytes);
		}
	} else if (_ConvertBuffer != NULL) {
		for (int row = 0; row < height; row++) {
			unsigned short const * source = (unsigned short const *)((char const *)pixels + row * pitch);
			unsigned int * dest = _ConvertBuffer + row * width;
			for (int col = 0; col < width; col++) {
				dest[col] = _ConvertTable[source[col]];
			}
		}
		bgfx::updateTexture2D(_FrameTexture, 0, 0, (uint16_t)x, (uint16_t)y, (uint16_t)width, (uint16_t)height, bgfx::copy(_ConvertBuffer, (uint32_t)(width * height * 4)), (uint16_t)(width * 4));
	}
}


/// <summary>
/// Writes a rectangle of 565 pixels into the present texture. While the GPU world view is
/// active the write is held back to Backend_Submit_Present, which knows whether the world target
/// covers part of it on this present (see Flush_Frame_Uploads). Otherwise it is written now,
/// exactly as before.
/// </summary>
void Backend_Update_Rect(int x, int y, int width, int height, void const * pixels, int pitch)
{
	API_THREAD_ASSERT("Backend_Update_Rect");
	if (pixels != NULL && width > 0 && height > 0) {
		Record_Keyed_Dirty_Rect(x, y, width, height);
	}
#if OPENTS_GPU_TERRAIN
	if (_Initialized && pixels != NULL && width > 0 && height > 0 && GpuTerrain_World_View_Active()) {
		_PendingUploads.push_back({ x, y, width, height, pixels, pitch });
		return;
	}
#endif
	Upload_Frame_Rect(x, y, width, height, pixels, pitch);
}


void Backend_Set_Frame_Source(int x, int y, int width, int height, void const * pixels, int pitch)
{
	_FrameSource = { x, y, width, height, pixels, pitch };
}


/// <summary>
/// Cuts the half-open rectangle r by the pieces and writes what is left to out (at most
/// max_out rectangles). Returns the count, or -1 if it would not fit (the caller then keeps
/// the whole rectangle, which is always correct, only not smaller).
/// </summary>
static int Subtract_Pieces(OverlayPiece const & r, OverlayPiece const * cut, int cut_count, OverlayPiece * out, int max_out)
{
	if (r.X1 <= r.X0 || r.Y1 <= r.Y0) {
		return(0);
	}
	int count = 0;
	out[count++] = r;
	for (int c = 0; c < cut_count && count > 0; c++) {
		OverlayPiece const & e = cut[c];
		OverlayPiece next[MAX_OVERLAY_PIECES];
		int n = 0;
		bool overflow = false;
		auto add = [&](int a0, int b0, int a1, int b1) {
			if (a1 > a0 && b1 > b0) {
				if (n < MAX_OVERLAY_PIECES && n < max_out) {
					next[n++] = { a0, b0, a1, b1 };
				} else {
					overflow = true;
				}
			}
		};
		for (int i = 0; i < count; i++) {
			OverlayPiece const & p = out[i];
			if (e.X1 <= p.X0 || e.X0 >= p.X1 || e.Y1 <= p.Y0 || e.Y0 >= p.Y1) {
				add(p.X0, p.Y0, p.X1, p.Y1);
				continue;
			}
			int const my0 = std::max(p.Y0, e.Y0);
			int const my1 = std::min(p.Y1, e.Y1);
			add(p.X0, p.Y0, p.X1, my0);						// Above.
			add(p.X0, my1, p.X1, p.Y1);						// Below.
			add(p.X0, my0, std::max(p.X0, e.X0), my1);		// Left.
			add(std::min(p.X1, e.X1), my0, p.X1, my1);		// Right.
		}
		if (overflow) {
			return(-1);
		}
		for (int i = 0; i < n; i++) {
			out[i] = next[i];
		}
		count = n;
	}
	return(count);
}


/// <summary>
/// Writes the part of the pending (or source) rectangle u that lies in the frame rectangle p.
/// </summary>
static void Upload_Part(PendingUpload const & u, OverlayPiece const & p)
{
	char const * base = static_cast<char const *>(u.Pixels)
		+ static_cast<ptrdiff_t>(p.Y0 - u.Y) * u.Pitch
		+ static_cast<ptrdiff_t>(p.X0 - u.X) * 2;
	Upload_Frame_Rect(p.X0, p.Y0, p.X1 - p.X0, p.Y1 - p.Y0, base, u.Pitch);
}


static bool Cell_Has_Non_Key(char const * base, int pitch, int w, int h, uint16_t key16, uint64_t key64)
{
	for (int row = 0; row < h; ++row) {
		char const * p = base + ptrdiff_t(row) * pitch;
		int col = 0;
		for (; col + 16 <= w; col += 16) {
			uint64_t w0, w1, w2, w3;
			std::memcpy(&w0, p + ptrdiff_t(col) * 2, 8);
			std::memcpy(&w1, p + ptrdiff_t(col + 4) * 2, 8);
			std::memcpy(&w2, p + ptrdiff_t(col + 8) * 2, 8);
			std::memcpy(&w3, p + ptrdiff_t(col + 12) * 2, 8);
			if (((w0 ^ key64) | (w1 ^ key64) | (w2 ^ key64) | (w3 ^ key64)) != 0) {
				return true;
			}
		}
		for (; col + 4 <= w; col += 4) {
			uint64_t w0;
			std::memcpy(&w0, p + ptrdiff_t(col) * 2, 8);
			if (w0 != key64) {
				return true;
			}
		}
		for (; col < w; ++col) {
			uint16_t px;
			std::memcpy(&px, p + ptrdiff_t(col) * 2, 2);
			if (px != key16) {
				return true;
			}
		}
	}
	return false;
}


// Only tiles containing CPU artwork need an upload and a keyed draw. HUD exclusions stay in the normal upload.
static bool Upload_Keyed_Pieces(OverlayPiece const * pieces, int count)
{
	_KeyedPieces.clear();
	auto fail = [&]() -> bool {
		_KeyedPieces.clear();
		Reset_Keyed_Scan_Tracking();
		return false;
	};
	PendingUpload const & src = _FrameSource;
	if (!_WorldOverlayKeyed || count <= 0 || count > MAX_OVERLAY_PIECES || !src.Pixels || src.Pitch < src.W * 2) {
		return fail();
	}
	int wx0 = pieces[0].X0, wy0 = pieces[0].Y0, wx1 = pieces[0].X1, wy1 = pieces[0].Y1;
	for (int i = 0; i < count; ++i) {
		OverlayPiece const & p = pieces[i];
		if (p.X0 < src.X || p.Y0 < src.Y || p.X1 > src.X + src.W || p.Y1 > src.Y + src.H) {
			return fail();
		}
		wx0 = std::min(wx0, p.X0);
		wy0 = std::min(wy0, p.Y0);
		wx1 = std::max(wx1, p.X1);
		wy1 = std::max(wy1, p.Y1);
		for (PendingUpload const & u : _PendingUploads) {
			int const x = std::max(p.X0, u.X);
			int const y = std::max(p.Y0, u.Y);
			if (x >= std::min(p.X1, u.X + u.W) || y >= std::min(p.Y1, u.Y + u.H)) continue;
			if (u.Pitch != src.Pitch || !u.Pixels) return fail();
			char const * pending = static_cast<char const *>(u.Pixels) + ptrdiff_t(y - u.Y) * u.Pitch + (x - u.X) * 2;
			char const * frame = static_cast<char const *>(src.Pixels) + ptrdiff_t(y - src.Y) * src.Pitch + (x - src.X) * 2;
			if (pending != frame) return fail();
		}
	}

	bool full_scan = _KeyedFullScanNeeded
		|| _KeyedLastSource.Pixels != src.Pixels
		|| _KeyedLastSource.X != src.X
		|| _KeyedLastSource.Y != src.Y
		|| _KeyedLastSource.W != src.W
		|| _KeyedLastSource.H != src.H
		|| _KeyedLastSource.Pitch != src.Pitch
		|| count != _KeyedLastWorldPieceCount;
	for (int i = 0; !full_scan && i < count; ++i) {
		if (pieces[i].X0 != _KeyedLastWorldPieces[i].X0
			|| pieces[i].Y0 != _KeyedLastWorldPieces[i].Y0
			|| pieces[i].X1 != _KeyedLastWorldPieces[i].X1
			|| pieces[i].Y1 != _KeyedLastWorldPieces[i].Y1) {
			full_scan = true;
		}
	}

	static std::vector<GpuPostRect> scan_rects;
	scan_rects.clear();
	int sx0 = wx1, sy0 = wy1, sx1 = wx0, sy1 = wy0;
	if (!full_scan) {
		auto add_scan_rect = [&](GpuPostRect const & r) {
			int const cx0 = std::max(r.X0, wx0);
			int const cy0 = std::max(r.Y0, wy0);
			int const cx1 = std::min(r.X1, wx1);
			int const cy1 = std::min(r.Y1, wy1);
			if (cx1 <= cx0 || cy1 <= cy0) {
				return;
			}
			if (cx0 <= wx0 && cy0 <= wy0 && cx1 >= wx1 && cy1 >= wy1) {
				full_scan = true;
				return;
			}
			if (scan_rects.size() >= KEYED_MAX_DIRTY_RECTS + MAX_OVERLAY_PIECES) {
				full_scan = true;
				return;
			}
			scan_rects.push_back({ cx0, cy0, cx1, cy1 });
			sx0 = std::min(sx0, cx0);
			sy0 = std::min(sy0, cy0);
			sx1 = std::max(sx1, cx1);
			sy1 = std::max(sy1, cy1);
		};
		for (GpuPostRect const & r : _KeyedDirtyRects) {
			add_scan_rect(r);
			if (full_scan) break;
		}
		for (size_t i = 0; !full_scan && i < _PrevKeyedRects.size(); ++i) {
			add_scan_rect(_PrevKeyedRects[i]);
		}
	}

	uint16_t const key16 = uint16_t(_WorldOverlayKey);
	uint64_t const key64 = uint64_t(key16) | (uint64_t(key16) << 16) | (uint64_t(key16) << 32) | (uint64_t(key16) << 48);
	// A look at all of it is some 16 MB at 3840x2160: rows of tiles, each by itself.
	static std::vector<uint8_t> tile_filled;
	size_t tile_at = 0;
	if (full_scan) {
		struct TileRow { int Piece; int Y; size_t First; };
		static std::vector<TileRow> tile_rows;
		tile_rows.clear();
		size_t tiles = 0;
		for (int i = 0; i < count; ++i) {
			for (int y = pieces[i].Y0; y < pieces[i].Y1; y += 32) {
				tile_rows.push_back({ i, y, tiles });
				tiles += size_t(std::max(pieces[i].X1 - pieces[i].X0 + 127, 0) / 128);
			}
		}
		tile_filled.assign(tiles, 0);
		RenderJobs::Scope jobs;
		int const rows = int(tile_rows.size());
		int const parts = RenderJobs::Parts_For(rows, 6);
		RenderJobs::Run(parts, [&](int part) {
			int const end = RenderJobs::Band_Begin(rows, parts, part + 1);
			for (int k = RenderJobs::Band_Begin(rows, parts, part); k < end; ++k) {
				TileRow const & row = tile_rows[size_t(k)];
				OverlayPiece const & p = pieces[row.Piece];
				size_t at = row.First;
				for (int x = p.X0; x < p.X1; x += 128, ++at) {
					char const * base = static_cast<char const *>(src.Pixels) + ptrdiff_t(row.Y - src.Y) * src.Pitch + ptrdiff_t(x - src.X) * 2;
					tile_filled[at] = Cell_Has_Non_Key(base, src.Pitch, std::min(x + 128, p.X1) - x, std::min(row.Y + 32, p.Y1) - row.Y, key16, key64) ? 1 : 0;
				}
			}
		});
	}
	if (full_scan || !scan_rects.empty()) {
		static std::vector<GpuPostRect> row_rects;
		for (int i = 0; i < count; ++i) {
			OverlayPiece const & p = pieces[i];
			if (!full_scan && (p.X1 <= sx0 || p.X0 >= sx1 || p.Y1 <= sy0 || p.Y0 >= sy1)) {
				continue;
			}
			for (int y = p.Y0; y < p.Y1; y += 32) {
				int const bottom = std::min(y + 32, p.Y1);
				int row_sx0 = p.X0;
				int row_sx1 = p.X1;
				if (!full_scan) {
					if (bottom <= sy0 || y >= sy1) {
						continue;
					}
					row_rects.clear();
					int rx0 = p.X1;
					int rx1 = p.X0;
					for (GpuPostRect const & r : scan_rects) {
						if (r.Y0 < bottom && r.Y1 > y && r.X0 < p.X1 && r.X1 > p.X0) {
							row_rects.push_back(r);
							rx0 = std::min(rx0, r.X0);
							rx1 = std::max(rx1, r.X1);
						}
					}
					if (row_rects.empty()) {
						continue;
					}
					row_sx0 = rx0;
					row_sx1 = rx1;
				}
				for (int x = p.X0; x < p.X1; x += 128) {
					int const right = std::min(x + 128, p.X1);
					if (!full_scan) {
						if (right <= row_sx0 || x >= row_sx1) {
							continue;
						}
						bool touches = false;
						for (GpuPostRect const & r : row_rects) {
							if (r.X0 < right && r.X1 > x) {
								touches = true;
								break;
							}
						}
						if (!touches) {
							continue;
						}
					}
					char const * base = static_cast<char const *>(src.Pixels) + ptrdiff_t(y - src.Y) * src.Pitch + ptrdiff_t(x - src.X) * 2;
					if (full_scan ? tile_filled[tile_at++] == 0 : !Cell_Has_Non_Key(base, src.Pitch, right - x, bottom - y, key16, key64)) {
						continue;
					}
					if (!_KeyedPieces.empty() && _KeyedPieces.back().Y0 == y && _KeyedPieces.back().Y1 == bottom && _KeyedPieces.back().X1 == x) {
						_KeyedPieces.back().X1 = right;
					} else {
						_KeyedPieces.push_back({ x, y, right, bottom });
					}
				}
			}
		}
	}
	// Merge matching horizontal runs vertically, including full-height strips beside the HUD.
	size_t runs = 0;
	for (GpuPostRect const & p : _KeyedPieces) {
		bool merged = false;
		for (size_t i = runs; i > 0; --i) {
			GpuPostRect & prev = _KeyedPieces[i - 1];
			if (prev.Y1 == p.Y0 && prev.X0 == p.X0 && prev.X1 == p.X1) {
				prev.Y1 = p.Y1;
				merged = true;
				break;
			}
		}
		if (!merged) {
			if (runs >= MAX_OVERLAY_PIECES) {
				return fail();
			}
			_KeyedPieces[runs++] = p;
		}
	}
	_KeyedPieces.resize(runs);
	for (GpuPostRect const & p : _KeyedPieces) {
		Upload_Part(src, { p.X0, p.Y0, p.X1, p.Y1 });
	}
	_PrevKeyedRects = _KeyedPieces;
	_KeyedLastSource = src;
	_KeyedLastWorldPieceCount = count;
	for (int i = 0; i < count; ++i) {
		_KeyedLastWorldPieces[i] = pieces[i];
	}
	_KeyedDirtyRects.clear();
	_KeyedFullScanNeeded = false;
	return true;
}


/// <summary>
/// Writes the held-back frame uploads, leaving out what the world target covers on this present
/// (covered: the pieces Submit_World_View draws, frame pixels; none when it draws nothing). What
/// is left out is remembered as stale; a later present that does not cover it writes it again
/// from the frame source, so the frame texture never shows old CPU pixels anywhere the world
/// target is not drawn. With the view off and nothing stale this does nothing.
/// </summary>
static void Flush_Frame_Uploads(OverlayPiece const * covered, int covered_count)
{
	bool still_stale = false;
	int stale0[4] = { 0, 0, 0, 0 };

	if (_WorldStale) {
		OverlayPiece const stale = { _WorldStaleRect[0], _WorldStaleRect[1], _WorldStaleRect[2], _WorldStaleRect[3] };
		OverlayPiece parts[MAX_OVERLAY_PIECES];
		int count = Subtract_Pieces(stale, covered, covered_count, parts, MAX_OVERLAY_PIECES);
		if (count < 0) {
			parts[0] = stale;
			count = 1;
		}
		PendingUpload const & src = _FrameSource;
		for (int i = 0; i < count; i++) {
			OverlayPiece const & p = parts[i];
			bool const inside = src.Pixels != NULL
				&& p.X0 >= src.X && p.Y0 >= src.Y && p.X1 <= src.X + src.W && p.Y1 <= src.Y + src.H;
			if (inside) {
				Upload_Part(src, p);
			} else {
				still_stale = true;	// No pixels for it on this present: keep it for the next one.
			}
		}
		if (still_stale) {
			stale0[0] = stale.X0;
			stale0[1] = stale.Y0;
			stale0[2] = stale.X1;
			stale0[3] = stale.Y1;
		}
	}

	bool skipped = false;
	for (PendingUpload const & u : _PendingUploads) {
		OverlayPiece const whole = { u.X, u.Y, u.X + u.W, u.Y + u.H };
		if (covered_count <= 0) {
			Upload_Frame_Rect(u.X, u.Y, u.W, u.H, u.Pixels, u.Pitch);
			continue;
		}
		OverlayPiece parts[MAX_OVERLAY_PIECES];
		int const count = Subtract_Pieces(whole, covered, covered_count, parts, MAX_OVERLAY_PIECES);
		if (count < 0) {
			Upload_Frame_Rect(u.X, u.Y, u.W, u.H, u.Pixels, u.Pitch);
			continue;
		}
		int64_t kept = 0;
		for (int i = 0; i < count; i++) {
			Upload_Part(u, parts[i]);
			kept += int64_t(parts[i].X1 - parts[i].X0) * int64_t(parts[i].Y1 - parts[i].Y0);
		}
		if (kept < int64_t(u.W) * int64_t(u.H)) {
			skipped = true;
		}
	}
	_PendingUploads.clear();

	/*
	 * What is stale now lies inside the pieces drawn on this present (old stale parts outside
	 * them were just written), so their bounding box covers it; plus anything that could not be
	 * written for want of source pixels.
	 */
	bool const was_stale = _WorldStale;
	_WorldStale = false;
	if (covered_count > 0 && (skipped || was_stale || (_KeyedSparse && !_KeyedPieces.empty()))) {
		int x0 = covered[0].X0, y0 = covered[0].Y0, x1 = covered[0].X1, y1 = covered[0].Y1;
		for (int i = 1; i < covered_count; i++) {
			x0 = std::min(x0, covered[i].X0);
			y0 = std::min(y0, covered[i].Y0);
			x1 = std::max(x1, covered[i].X1);
			y1 = std::max(y1, covered[i].Y1);
		}
		_WorldStaleRect[0] = x0;
		_WorldStaleRect[1] = y0;
		_WorldStaleRect[2] = x1;
		_WorldStaleRect[3] = y1;
		_WorldStale = true;
	}
	if (still_stale) {
		if (_WorldStale) {
			_WorldStaleRect[0] = std::min(_WorldStaleRect[0], stale0[0]);
			_WorldStaleRect[1] = std::min(_WorldStaleRect[1], stale0[1]);
			_WorldStaleRect[2] = std::max(_WorldStaleRect[2], stale0[2]);
			_WorldStaleRect[3] = std::max(_WorldStaleRect[3], stale0[3]);
		} else {
			for (int i = 0; i < 4; i++) {
				_WorldStaleRect[i] = stale0[i];
			}
		}
		_WorldStale = true;
	}
	_FrameSource = { 0, 0, 0, 0, NULL, 0 };
}


void Backend_Present(void const * pixels, int pitch, int destx, int desty, int destwidth, int destheight, BackendScaleMode mode, bool battlefield)
{
	API_THREAD_ASSERT("Backend_Present");
	FrameProf::Scope prof_present(FrameProf::S_Present);
	if (!_Initialized || pixels == NULL || !bgfx::isValid(_FrameTexture)) {
		return;
	}

	Backend_Set_Frame_Source(0, 0, _FrameWidth, _FrameHeight, pixels, pitch);
	Backend_Update_Rect(0, 0, _FrameWidth, _FrameHeight, pixels, pitch);
	Backend_Submit_Present(destx, desty, destwidth, destheight, mode, battlefield);
}


static bool Backend_Recover_Device(void)
{
	int const frame_w = _FrameWidth;
	int const frame_h = _FrameHeight;
	int const draw_w = _DrawableWidth;
	int const draw_h = _DrawableHeight;
	NativeWindow const window = _InitWindow;
	BackendRenderer const renderer = _InitRenderer;
	bool const vsync = _InitVSync;
	float const saved_brightness = _OverlayBrightness;
	bool const saved_map_clip_on = _MapClipOn;
	int const saved_map_clip[4] = { _MapClip[0], _MapClip[1], _MapClip[2], _MapClip[3] };

	Backend_Shutdown_Internal(false);
	if (!Backend_Init_Internal(window, draw_w, draw_h, renderer, vsync, false)) {
		return(false);
	}
	if (frame_w > 0 && frame_h > 0 && !Backend_Set_Frame_Size(frame_w, frame_h)) {
		Backend_Shutdown_Internal(false);
		return(false);
	}

	_OverlayBrightness = std::clamp(saved_brightness, 0.0f, 1.0f);
	GpuPost_Set_Brightness(_OverlayBrightness);
	_MapClipOn = saved_map_clip_on;
	for (int i = 0; i < 4; i++) {
		_MapClip[i] = saved_map_clip[i];
	}
	_DeviceRecovered = true;
	_ResetReservePending = true;
	DebugString("Renderer: recovered graphics device (%dx%d, frame %dx%d)\n", draw_w, draw_h, frame_w, frame_h);
	return(true);
}


/// <summary>
/// HDR10 needs a DXGI swap chain whose colour space bgfx sets from the back-buffer format.
/// </summary>
static bool Hdr_Renderer_Ok(void)
{
	bgfx::RendererType::Enum const type = bgfx::getRendererType();
	return((type == bgfx::RendererType::Direct3D11 || type == bgfx::RendererType::Direct3D12)
		&& (bgfx::getCaps()->formats[bgfx::TextureFormat::RGB10A2] & BGFX_CAPS_FORMAT_TEXTURE_BACKBUFFER) != 0);
}


static void Destroy_Sdr_Target(void)
{
	if (bgfx::isValid(_SdrTarget)) {
		Pre_Free_FrameBuffer(_SdrTarget, 1);
		bgfx::destroy(_SdrTarget);
		_SdrTarget = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HdrShotTexture)) {
		bgfx::destroy(_HdrShotTexture);
		_HdrShotTexture = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_HdrPreFlash)) {
		g_bgfxHooks.Pre_Free_Texture(_HdrPreFlash.idx);
		bgfx::destroy(_HdrPreFlash);
		_HdrPreFlash = BGFX_INVALID_HANDLE;
	}
	_HdrPreFlashW = 0;
	_HdrPreFlashH = 0;
	_HdrPreFlashFailW = 0;
	_HdrPreFlashFailH = 0;
	_HdrFlashCopied = false;
	_HdrFlashOn = false;
	_SdrTargetW = 0;
	_SdrTargetH = 0;
	_HdrShotW = 0;
	_HdrShotH = 0;
}


/// <summary>
/// HDR10 output: the 8-bit window-sized target the present pass draws into, exactly as it draws into
/// the back buffer without HDR10.
/// </summary>
static bool Ensure_Sdr_Target(int width, int height)
{
	if (bgfx::isValid(_SdrTarget) && _SdrTargetW == width && _SdrTargetH == height) {
		return(true);
	}
	if (bgfx::isValid(_SdrTarget)) {
		Pre_Free_FrameBuffer(_SdrTarget, 1);
		bgfx::destroy(_SdrTarget);
		_SdrTarget = BGFX_INVALID_HANDLE;
	}
	const bgfx::Caps * caps = bgfx::getCaps();
	if (width <= 0 || height <= 0 || width > caps->limits.maxTextureSize || height > caps->limits.maxTextureSize) {
		return(false);
	}
	_SdrTarget = bgfx::createFrameBuffer((uint16_t)width, (uint16_t)height, bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
	if (!bgfx::isValid(_SdrTarget)) {
		DebugString("HDR: SDR frame target %dx%d could not be made; output stays SDR this present\n", width, height);
		return(false);
	}
	_SdrTargetW = width;
	_SdrTargetH = height;
	return(true);
}


/// <summary>
/// HDR10 with highlights raised: the frame-sized copy of the scene taken before the lightning flashes are drawn
/// (same format as the scene target, BGRA8). Made when HDR10 with raised highlights becomes active (a frame-sized
/// allocation in the middle of a match could hitch) and kept while HDR10 lasts.
/// </summary>
static bool Ensure_Pre_Flash(int width, int height)
{
	if (bgfx::isValid(_HdrPreFlash) && _HdrPreFlashW >= width && _HdrPreFlashH >= height) {
		return(true);
	}
	// One texture for the frame and for the zoomed scene (sceneview.h), whose height can be larger.
	width = std::max(width, _HdrPreFlashW);
	height = std::max(height, _HdrPreFlashH);
	if (bgfx::isValid(_HdrPreFlash)) {
		g_bgfxHooks.Pre_Free_Texture(_HdrPreFlash.idx);
		bgfx::destroy(_HdrPreFlash);
		_HdrPreFlash = BGFX_INVALID_HANDLE;
	}
	_HdrPreFlashW = 0;
	_HdrPreFlashH = 0;
	if (width == _HdrPreFlashFailW && height == _HdrPreFlashFailH) {
		return(false);
	}
	const bgfx::Caps * caps = bgfx::getCaps();
	if (!bgfx::isValid(_SceneTarget) || width <= 0 || height <= 0 || width > caps->limits.maxTextureSize || height > caps->limits.maxTextureSize) {
		return(false);
	}
	_HdrPreFlash = bgfx::createTexture2D((uint16_t)width, (uint16_t)height, false, 1, bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
	if (!bgfx::isValid(_HdrPreFlash)) {
		DebugString("HDR: pre-flash copy %dx%d could not be made; flashes are encoded without it\n", width, height);
		_HdrPreFlashFailW = width;
		_HdrPreFlashFailH = height;
		return(false);
	}
	_HdrPreFlashW = width;
	_HdrPreFlashH = height;
	DebugString("HDR: pre-flash copy %dx%d BGRA8 made (%.1f MB)\n", width, height, double(width) * height * 4.0 / (1024.0 * 1024.0));
	return(true);
}


/// <summary>
/// Follows the display and the settings: re-reads DXGI and DisplayConfig on display/monitor/focus
/// events (with a cheap IsCurrent()/MonitorFromWindow check about once a second) and switches
/// the back buffer between BGRA8 and R10G10B10A2 when HDR10 is wanted or no longer wanted. A switch
/// waits while a screenshot is in flight, since a request is answered by the path it was made on.
/// </summary>
static void Hdr_Update(void)
{
	auto const now = std::chrono::steady_clock::now();
	bool const renderer_ok = Hdr_Renderer_Ok();
	uint32_t const change_gen = g_bgfxHooks.Display_Change_Gen.load(std::memory_order_acquire);
	bool const display_event = change_gen != _HdrDisplayChangeSeen;
	// With HDR10 set to Off the display is read once, for the log, and then left alone.
	// Outside display/monitor/focus events, HdrDisplay_Query(..., false) checks only MonitorFromWindow
	// and IDXGIFactory1::IsCurrent() without enumerating adapters or calling QueryDisplayConfig.
	bool const want_check = !_HdrDisplayRead || (_HdrMode != HdrEncode::MODE_OFF && (display_event || now >= _HdrNextPoll));
	if (renderer_ok && _InitWindow.Handle != nullptr && want_check) {
		bool const force = !_HdrDisplayRead || display_event;
		_HdrDisplayChangeSeen = change_gen;
		HdrDisplayInfo info;
		if (HdrDisplay_Query(_InitWindow.Handle, info, force)) {
			bool const changed = !_HdrDisplayRead || info.Valid != _HdrDisplay.Valid || info.HdrOn != _HdrDisplay.HdrOn
				|| strcmp(info.Name, _HdrDisplay.Name) != 0 || std::fabs(info.SdrWhiteNits - _HdrDisplay.SdrWhiteNits) > 0.5f
				|| std::fabs(info.PeakNits - _HdrDisplay.PeakNits) > 0.5f;
			if (changed) {
				if (info.Valid) {
					DebugString("HDR: display %s colour space %s, %d bits per colour, peak %.0f nits, full frame %.0f nits, SDR white %.0f nits\n",
						info.Name, HdrDisplay_Color_Space_Name(info.ColorSpace), info.BitsPerColor, info.PeakNits, info.FullFrameNits, info.SdrWhiteNits);
				} else {
					DebugString("HDR: the window's display was not found among the DXGI outputs; treated as SDR\n");
				}
				_HdrLogged = false;
			}
			_HdrDisplay = info;
			_HdrDisplayRead = true;
		}
		_HdrNextPoll = now + std::chrono::seconds(1);
	}

	float const paper = HdrEncode::Paper_White(_HdrPaperSetting, _HdrDisplay.Valid ? _HdrDisplay.SdrWhiteNits : 0.0f);
	float const peak = HdrEncode::Peak(_HdrPeakSetting, _HdrDisplay.Valid ? _HdrDisplay.PeakNits : 0.0f, paper);
	// HDR10 only with the encode pass able to run: its program, and (checked below) its SDR target.
	bool const encode_ok = GpuPost_Get_Present_Hdr10_Program(nullptr) && !_HdrEncodeFailed;
	bool want = HdrEncode::Wanted(_HdrMode, _HdrDisplay.Valid && _HdrDisplay.HdrOn, renderer_ok && encode_ok);
	static char const * const mode_names[] = { "Auto", "On", "Off" };
	char const * const mode_name = mode_names[std::clamp(_HdrMode, 0, 2)];

	if (!_HdrActive && _HdrShotReady == 0 && (bgfx::isValid(_SdrTarget) || bgfx::isValid(_HdrShotTexture))) {
		Destroy_Sdr_Target();	// Left by a fall-back while a read-back was in flight.
	}
	if (want != _HdrActive) {
		if (_Screenshots.Pending() > 0 || !_DeferredSdrShots.empty() || !_DeferredHdrShots.empty() || _HdrShotReady != 0 || _HdrProbeQueued) {
			return;
		}
		if (want && !Ensure_Sdr_Target(_DrawableWidth, _DrawableHeight)) {
			_HdrEncodeFailed = true;
			want = false;
			_HdrLogged = false;
		}
	}
	if (want != _HdrActive) {
		bgfx::reset((uint32_t)_DrawableWidth, (uint32_t)_DrawableHeight, _ResetFlags, want ? bgfx::TextureFormat::RGB10A2 : bgfx::TextureFormat::BGRA8);
		_ResetReservePending = true;
		_HdrActive = want;
		_HdrProbeCountdown = want && _HdrProbeDump ? 120 : -1;	// The back-buffer probe is evidence tooling only.
		if (!want) {
			Destroy_Sdr_Target();
		}
		_HdrEncodeGpuMs.clear();
		_HdrEncodeCostLogged = false;
		_HdrLogged = false;
	} else if (_HdrActive && (std::fabs(paper - _HdrPaper) > 0.5f || std::fabs(peak - _HdrPeak) > 0.5f)) {
		_HdrLogged = false;
	}
	_HdrPaper = paper;
	_HdrPeak = peak;

	if (!_HdrLogged) {
		_HdrLogged = true;
		if (_HdrActive) {
			DebugString("HDR: output HDR10 (setting %s): swap chain R10G10B10A2_UNORM, colour space RGB_FULL_G2084_NONE_P2020 (set by bgfx for this format), paper white %.0f nits, peak %.0f nits%s\n",
				mode_name, _HdrPaper, _HdrPeak, Hdr_Raises_Highlights() ? "" : " (no highlight expansion)");
		} else {
			DebugString("HDR: output SDR (setting %s, display %s, renderer %s): swap chain B8G8R8A8_UNORM, colour space RGB_FULL_G22_NONE_P709\n",
				mode_name, !_HdrDisplay.Valid ? "unknown" : _HdrDisplay.HdrOn ? "HDR" : "SDR",
				!renderer_ok ? "without HDR10" : !GpuPost_Get_Present_Hdr10_Program(nullptr) ? "without the HDR10 encode program"
				: _HdrEncodeFailed ? "able, but the HDR10 encode target failed" : "able");
		}
	}
	GpuPost_Set_Interface_Alpha(Hdr_Raises_Highlights());
}


/// <summary>
/// HDR10 output: the encode pass cannot run this present (no program, or no SDR target of the window's
/// size). Back to the 8-bit back buffer before anything is drawn, so SDR values never reach the ST 2084
/// buffer; HDR10 is tried again when the settings, the window size or the renderer change. Screenshot
/// requests no read-back took yet are handed to bgfx by Backend_Submit_Present.
/// </summary>
static void Hdr_Fall_Back(void)
{
	DebugString("HDR: the HDR10 encode pass cannot run (program %s, SDR target %dx%d %s); output back to SDR: swap chain B8G8R8A8_UNORM, colour space RGB_FULL_G22_NONE_P709\n",
		GpuPost_Get_Present_Hdr10_Program(nullptr) ? "ok" : "missing", _DrawableWidth, _DrawableHeight, bgfx::isValid(_SdrTarget) ? "ok" : "failed");
	bgfx::reset((uint32_t)_DrawableWidth, (uint32_t)_DrawableHeight, _ResetFlags, bgfx::TextureFormat::BGRA8);
	_ResetReservePending = true;
	_HdrActive = false;
	_HdrEncodeFailed = true;
	_HdrProbeCountdown = -1;
	_HdrLogged = true;	// The line above is the log of this switch.
	GpuPost_Set_Interface_Alpha(false);
}


/// <summary>
/// HDR10 output: the SDR frame in _SdrTarget, texel for pixel, PQ-encoded into the back buffer. A pending
/// screenshot first copies _SdrTarget out (the view's blit runs before its draw).
/// </summary>
static void Submit_Hdr10_Encode(void)
{
	uint16_t program_idx = bgfx::kInvalidHandle;
	if (!GpuPost_Get_Present_Hdr10_Program(&program_idx)) {
		if (!_DeferredHdrShots.empty() && _HdrShotReady == 0) {
			Fail_Pending_Hdr_Screenshots("HDR10 encode program unavailable");
		}
		return;
	}
	if (TransientBuf::Avail_Vertices(6, _VertexLayout) < 6) {
		return;
	}
	bgfx::setViewFrameBuffer(VIEW_HDR_ENCODE, BGFX_INVALID_HANDLE);
	bgfx::setViewClear(VIEW_HDR_ENCODE, BGFX_CLEAR_NONE);
	Set_View_Transform(VIEW_HDR_ENCODE, _DrawableWidth, _DrawableHeight);
	bgfx::setViewMode(VIEW_HDR_ENCODE, bgfx::ViewMode::Sequential);

	bgfx::TextureHandle const sdr = bgfx::getTexture(_SdrTarget);
	if (!_DeferredHdrShots.empty() && _HdrShotReady == 0) {
		if (!bgfx::isValid(_SdrTarget) || _SdrTargetW <= 0 || _SdrTargetH <= 0) {
			Fail_Pending_Hdr_Screenshots("HDR10 SDR target unavailable");
		} else {
			if (!bgfx::isValid(_HdrShotTexture) || _HdrShotW != _SdrTargetW || _HdrShotH != _SdrTargetH) {
				if (bgfx::isValid(_HdrShotTexture)) {
					bgfx::destroy(_HdrShotTexture);
				}
				_HdrShotTexture = bgfx::createTexture2D((uint16_t)_SdrTargetW, (uint16_t)_SdrTargetH, false, 1, bgfx::TextureFormat::BGRA8,
					BGFX_TEXTURE_READ_BACK | BGFX_TEXTURE_BLIT_DST);
				if (bgfx::isValid(_HdrShotTexture)) {
					_HdrShotW = _SdrTargetW;
					_HdrShotH = _SdrTargetH;
				} else {
					_HdrShotW = 0;
					_HdrShotH = 0;
				}
			}
			if (!bgfx::isValid(_HdrShotTexture)) {
				Fail_Pending_Hdr_Screenshots("HDR10 read-back texture allocation failed");
			} else {
				_HdrShotPixels.resize((size_t)_HdrShotW * (size_t)_HdrShotH * 4u);
				bgfx::blit(VIEW_HDR_ENCODE, _HdrShotTexture, 0, 0, sdr, 0, 0, (uint16_t)_HdrShotW, (uint16_t)_HdrShotH);
				uint32_t const ready = bgfx::readTexture(_HdrShotTexture, _HdrShotPixels.data());
				if (ready == 0) {
					Fail_Pending_Hdr_Screenshots("HDR10 readTexture returned 0");
				} else {
					ScreenshotCropType crop = std::move(_DeferredHdrShots.front());
					_DeferredHdrShots.pop_front();
					Refresh_Crop_For_Present(crop, _LastPresentDestX, _LastPresentDestY, _LastPresentDestW, _LastPresentDestH, _DrawableWidth, _DrawableHeight);
					std::string const path = crop.FullPath;
					bool const is_player = crop.ReportHud;
					_HdrShotReady = ready;
					_Screenshots.Push({std::move(crop), _PresentSeq, true, is_player, path});
				}
			}
		}
	}

	if (!bgfx::isValid(_HdrUniform)) {
		_HdrUniform = bgfx::createUniform("u_hdr", bgfx::UniformType::Vec4);
	}
	float const eff_peak = HdrEncode::Effective_Peak(_HdrPaper, _HdrPeak, _HdrSnow);
	float const eff_knee = HdrEncode::Effective_Knee(_HdrSnow);
	float const params[4] = { _HdrPaper / HdrEncode::PQ_MAX_NITS, eff_peak / _HdrPaper, eff_knee, 0.0f };
	bgfx::setUniform(_HdrUniform, params);
	// Lightning flashes (hdrencode.h Expand_Flashed): the pre-flash copy and the map to it, on presents with a flash.
	if (!bgfx::isValid(_HdrFlashUniform)) {
		_HdrFlashUniform = bgfx::createUniform("u_hdrFlash", bgfx::UniformType::Vec4);
		_HdrMapUniform = bgfx::createUniform("u_hdrMap", bgfx::UniformType::Vec4);
		_HdrPreSampler = bgfx::createUniform("s_pre", bgfx::UniformType::Sampler);
	}
	bool const flash = _HdrFlashOn && bgfx::isValid(_HdrPreFlash) && Hdr_Raises_Highlights();
	float const flash_params[4] = { flash ? 1.0f : 0.0f, flash && _HdrFlashShowCopy ? 1.0f : 0.0f, 0.0f, 0.0f };
	bgfx::setUniform(_HdrFlashUniform, flash_params);
	bgfx::setUniform(_HdrMapUniform, _HdrFlashMap);
	bgfx::setTexture(1, _HdrPreSampler, flash ? _HdrPreFlash : sdr, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);

	bgfx::TransientVertexBuffer buffer;
	bgfx::allocTransientVertexBuffer(&buffer, 6, _VertexLayout);
	BackendVertex * vertex = (BackendVertex *)buffer.data;
	unsigned int const white = 0xFFFFFFFF;
	bool const flipv = bgfx::getCaps()->originBottomLeft;
	float const vtop = flipv ? 1.0f : 0.0f;
	float const vbottom = flipv ? 0.0f : 1.0f;
	float const w = (float)_DrawableWidth;
	float const h = (float)_DrawableHeight;
	vertex[0] = { 0.0f, 0.0f, 0.0f, vtop, white };
	vertex[1] = { w, 0.0f, 1.0f, vtop, white };
	vertex[2] = { w, h, 1.0f, vbottom, white };
	vertex[3] = { 0.0f, 0.0f, 0.0f, vtop, white };
	vertex[4] = { w, h, 1.0f, vbottom, white };
	vertex[5] = { 0.0f, h, 0.0f, vbottom, white };
	bgfx::setVertexBuffer(0, &buffer);
	bgfx::setTexture(0, _TextureSampler, sdr, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
	bgfx::submit(VIEW_HDR_ENCODE, bgfx::ProgramHandle{ program_idx });
}


/// <summary>
/// HDR10 output: answers the oldest screenshot request from the read-back of the SDR frame once it has
/// landed, through the same crop and writer as a back-buffer capture.
/// </summary>
static void Hdr_Take_Screenshot(uint32_t completed_frame)
{
	if (_HdrShotReady == 0 || !FrameTicket::Reached(completed_frame, _HdrShotReady)) {
		return;
	}
	_HdrShotReady = 0;
	if (_HdrProbeDump && _HdrShotW > 0 && _HdrShotH > 0) {
		// Evidence tooling: the SDR frame's alpha, which the encode pass reads as interface coverage
		// (255 interface, never raised; below 255 world), to HDRMASK_<n>.BIN (8-byte header: width, height).
		char name[32];
		snprintf(name, sizeof(name), "HDRMASK_%d.BIN", ++_HdrMaskCount);
		std::string const mask_path = User_File_Write_Name(name);
		if (FILE * file = fopen(mask_path.c_str(), "wb")) {
			uint32_t const header[2] = { (uint32_t)_HdrShotW, (uint32_t)_HdrShotH };
			fwrite(header, sizeof(header), 1, file);
			std::vector<uint8_t> alpha((size_t)_HdrShotW * (size_t)_HdrShotH);
			for (size_t i = 0; i < alpha.size(); i++) {
				alpha[i] = _HdrShotPixels[i * 4u + 3u];
			}
			fwrite(alpha.data(), alpha.size(), 1, file);
			fclose(file);
			DebugString("HDR: SDR frame alpha written to %s\n", mask_path.c_str());
		}
	}
	ScreenshotCropType crop = {};
	if (!_Screenshots.Take_Oldest_Hdr(crop)) {
		return;
	}
	std::string const path = crop.FullPath;
	Screenshot_From_Pixels(std::move(crop), path.c_str(), (uint32_t)_HdrShotW, (uint32_t)_HdrShotH, (uint32_t)_HdrShotW * 4u,
		bgfx::TextureFormat::BGRA8, _HdrShotPixels.data(), false);
}


void Backend_Set_Hdr(int mode, int paper_white, int peak)
{
	_HdrMode = mode;
	_HdrPaperSetting = paper_white;
	_HdrPeakSetting = peak;
	_HdrEncodeFailed = false;	// A changed setting tries HDR10 again.
	_HdrLogged = false;
	g_bgfxHooks.Note_Display_Change();
}


void Backend_Set_Hdr_Probe_Dump(bool dump, bool show_flash_copy)
{
	_HdrProbeDump = dump;
	_HdrFlashShowCopy = show_flash_copy;
}


void Backend_Get_Hdr_Status(BackendHdrStatus * status)
{
	if (status == nullptr) {
		return;
	}
	status->Active = _HdrActive;
	status->RendererOk = _Initialized && Hdr_Renderer_Ok() && GpuPost_Get_Present_Hdr10_Program(nullptr);
	status->DisplayHdr = _HdrDisplay.Valid && _HdrDisplay.HdrOn;
	status->PaperWhite = _HdrPaper;
	status->Peak = _HdrPeak;
	status->SystemWhite = _HdrDisplay.Valid ? _HdrDisplay.SdrWhiteNits : 0.0f;
	status->DisplayPeak = _HdrDisplay.Valid ? _HdrDisplay.PeakNits : 0.0f;
}


void Backend_Submit_Present(int destx, int desty, int destwidth, int destheight, BackendScaleMode mode, bool battlefield)
{
	API_THREAD_ASSERT("Backend_Submit_Present");
	FrameProf::Mark prof_quads;
	if (!_Initialized || !bgfx::isValid(_FrameTexture)) {
		_PendingUploads.clear();
		_FrameSource = { 0, 0, 0, 0, NULL, 0 };
		return;
	}

	// A minimized window has no client area to present into.
	if (_DrawableWidth <= 0 || _DrawableHeight <= 0) {
		Flush_Frame_Uploads(NULL, 0);	// Nothing is drawn over the frame: write it all, as before.
		return;
	}
	Hdr_Update();
	_HdrFlashCopied = false;	// Set in VIEW_WORLD_DIM when this present's scene has a pre-flash copy.

	bool const use_scene = bgfx::isValid(_SceneTarget) || Ensure_Scene_Target(_FrameWidth, _FrameHeight);
	if (use_scene && Hdr_Raises_Highlights()) {
		Ensure_Pre_Flash(_FrameWidth, _FrameHeight);	// Made when the raise becomes active, not at a match's first flash.
	}
	bool flash_zoomed = false;	// The camera zoom magnified the scene this present (HDR10 flash map).
	bgfx::TextureHandle source = _FrameTexture;
	bool source_is_rt = false;
	unsigned int samplerflags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

	bool const movie_present = use_scene && GpuMovie_Armed();
	if (movie_present) {
		_KeyedSparse = false;
		Flush_Frame_Uploads(NULL, 0);
		if (GpuMovie_Submit_Present(_SceneTarget.idx, _FrameWidth, _FrameHeight)) {
			source = bgfx::getTexture(_SceneTarget);
			source_is_rt = true;
		}
	}

	// Presentation-only FPS perspective view path: renders full-frame 3D scene -> AA/CAS -> minimal FPS HUD,
	// bypassing isometric world/shroud/zoom passes while preserving clip capture, HDR10, and native PNG screenshots.
	bool fps_presented = false;
	if (!movie_present && use_scene && FpsCamera::Active()) {
		_KeyedSparse = false;
		Flush_Frame_Uploads(NULL, 0);
		if (GpuFps_Submit(VIEW_WORLD_BASE, VIEW_WORLD_SHOW, _SceneTarget.idx, _FrameWidth, _FrameHeight, _Program.idx, _TextureSampler.idx)) {
			bool const aa_wanted = GpuPost_AA3D_Available(static_cast<int>(_AaMode), _Sharpen3D);
			if (aa_wanted) {
				GpuPostRect full_piece = { 0, 0, _FrameWidth, _FrameHeight };
				GpuPost_Submit_AA3D(VIEW_AA_COPY, VIEW_AA_EDGE, VIEW_AA_RESOLVE, _Program.idx,
					_SceneTarget.idx, bgfx::getTexture(_SceneTarget).idx,
					_FrameWidth, _FrameHeight, static_cast<int>(_AaMode), _Sharpen3D, &full_piece, 1);
			} else {
				GpuPost_AA3D_Release_Targets();
			}
			bgfx::setViewFrameBuffer(VIEW_WORLD_UI, _SceneTarget);
			bgfx::setViewRect(VIEW_WORLD_UI, 0, 0, uint16_t(_FrameWidth), uint16_t(_FrameHeight));
			bgfx::setViewClear(VIEW_WORLD_UI, BGFX_CLEAR_NONE);
			Set_View_Transform(VIEW_WORLD_UI, _FrameWidth, _FrameHeight);
			bgfx::setViewMode(VIEW_WORLD_UI, bgfx::ViewMode::Sequential);
			if (!_DeferredCleanShots.empty() && _CleanShotReady == 0) {
				Submit_Clean_Readback(VIEW_WORLD_UI, bgfx::getTexture(_SceneTarget), false);
			}
			Submit_Fps_Hud(VIEW_WORLD_UI, _FrameWidth, _FrameHeight);
			GpuShell_Submit_Ingame_Modal(VIEW_WORLD_UI, _FrameWidth, _FrameHeight);
			source = bgfx::getTexture(_SceneTarget);
			source_is_rt = true;
			fps_presented = true;
		}
	}

	OverlayPiece world_pieces[MAX_OVERLAY_PIECES];
	int world_piece_count = 0;
	if (!movie_present && !fps_presented) {
#if OPENTS_GPU_TERRAIN
		/*
		 * The world passes are submitted first so the GPU world view below knows whether this
		 * present has a finished world frame. Views run in id order whatever the submit order, so
		 * this changes nothing for the shadow passes or their compare read-back.
		 */
		if (GpuTerrain_Is_Available()) {
			GpuSprite_Set_Ui_View(VIEW_UI_SPRITES);
			GpuSprite_Set_Material_View(VIEW_MATERIAL);
			GpuSprite_Set_Mirror_View(VIEW_MIRROR);
			GpuSprite_Set_Select_View(VIEW_SELECT);
			GpuMesh_Set_Terrain_Depth_View(VIEW_TERRAIN_DEPTH);
			GpuMesh_Set_Shadow_View(VIEW_MESH_SHADOW);
			GpuMesh_Set_Tile_View(VIEW_MESH_TILES, Zoom_Detail_Due() ? (float)_ZoomDst[2] / _ZoomSrc[2] : 1.0f,
				(_AaMode == AA3D::AntiAliasMode::Off) ? 0 : (WorldDetail.Is_Scene_Plain() ? 1 : 2));
			if (battlefield) {
				if (_ResizeReserveDelay > 0 && --_ResizeReserveDelay == 0) {
					_ResetReservePending = true;
				}
				if (_ResetReservePending) {
					_ResetReservePending = false;
					_MatchBegins = true;
				}
			}
			if (_MatchBegins) {
				_MatchBegins = false;
				Stock_Zoom_Targets();
			}
			GpuSprite_Set_Air_View(VIEW_AIR);
			GpuTerrain_Submit_Shadow(VIEW_WAVES, VIEW_LIGHT, VIEW_WORLD, VIEW_OBJECTS, VIEW_PRESENT);
			// GPU world view effects drawn over the sprites into the world target (smoke, dust,
			// sparks, flashes, rings, glow lines): nothing unless the sprite pass drew this present.
			GpuPost_Submit_World_Fx(VIEW_EFFECTS);
		}
#endif

		/*
		 * Whether the world target is drawn on this present, and over which pieces, is decided once
		 * here; the frame upload then leaves those pieces out (they are drawn over with RGB writes
		 * and no blending, so the CPU pixels under them are never seen). View off: no pieces, no
		 * held-back uploads, nothing stale, so this changes nothing. Never before the passes above:
		 * a zoom that changes the world target's size has no finished world until they are submitted.
		 */
		world_piece_count = use_scene ? World_View_Pieces(world_pieces, battlefield) : 0;
		_KeyedSparse = Upload_Keyed_Pieces(world_pieces, world_piece_count);
		Flush_Frame_Uploads(world_pieces, _WorldOverlayKeyed && !_KeyedSparse ? 0 : world_piece_count);
	}

	SceneGrid grid;		// This present's scene grid, for the passes after the scene's own.
	if (use_scene && !movie_present && !fps_presented) {
		Begin_Scene_Grid(world_piece_count);
		grid = Scene_Grid();
		bool const dense = grid.Density > 1;
		bgfx::FrameBufferHandle const scene_target = dense ? _DenseScene : _SceneTarget;
		Submit_World_1x_Downsample(world_piece_count);
		_HdZoomActive = _ZoomBaseReady && _ZoomOn && !_ZoomPopup && GpuPost_Get_Present_Sharp_Program(nullptr);

		bgfx::setViewFrameBuffer(VIEW_SCENE_UPLOAD, _SceneTarget);
		bgfx::setViewRect(VIEW_SCENE_UPLOAD, 0, 0, uint16_t(_FrameWidth), uint16_t(_FrameHeight));
		bgfx::setViewClear(VIEW_SCENE_UPLOAD, BGFX_CLEAR_COLOR, 0x000000FF);
		Set_View_Transform(VIEW_SCENE_UPLOAD, _FrameWidth, _FrameHeight);
		Submit_Quad(VIEW_SCENE_UPLOAD, _FrameTexture, 0.0f, 0.0f, (float)_FrameWidth, (float)_FrameHeight,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);

		float const saved_brightness = std::clamp(_OverlayBrightness, 0.0f, 1.0f);
		bool const world_dimmed = world_piece_count > 0 && saved_brightness < 0.999f;

		// GPU world view: base world target and water reflections go into RT_SCENE first so scene FX
		// (atmosphere, Mutated field, sonic/stealth) and GPU_LIGHT_WORLD compose over reflected water.
		Set_Scene_View(VIEW_WORLD_BASE);
		if (dense) {
			// Black under the shake margins; the frame's own pixels under a dialog, which the passes leave out.
			bgfx::setViewClear(VIEW_WORLD_BASE, BGFX_CLEAR_COLOR, 0x000000FF);
			if (_ExclusionCount > 0) {
				Submit_Quad(VIEW_WORLD_BASE, _FrameTexture, 0.0f, 0.0f, (float)_FrameWidth, (float)_FrameHeight,
					BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
			}
		}
		Submit_World_View(VIEW_WORLD_BASE, world_pieces, world_piece_count);

		Set_Scene_View(VIEW_WORLD_SHOW);
		int const world_x = _WorldX + _WorldShakeX;
		int const world_y = _WorldY + _WorldShakeY;
		uint16_t world_idx = bgfx::kInvalidHandle;
		uint16_t depth_idx = bgfx::kInvalidHandle;
		bool has_world_targets = false;
		GpuPostRect light_pieces[MAX_OVERLAY_PIECES];
		int lit_count = 0;
#if OPENTS_GPU_TERRAIN
		has_world_targets = world_piece_count > 0 && GpuTerrain_Get_World_Depth(&depth_idx) && GpuTerrain_Get_World_Texture(&world_idx, nullptr, nullptr);
		if (has_world_targets) {
			for (int pi = 0; pi < world_piece_count; ++pi) {
				light_pieces[pi] = { world_pieces[pi].X0, world_pieces[pi].Y0, world_pieces[pi].X1, world_pieces[pi].Y1 };
			}
			lit_count = Clip_Pieces_To_Map(light_pieces, world_piece_count);
		}
		// Rain puddles and water reflections (stage 0) before scene FX & GPU_LIGHT_WORLD.
		if (lit_count > 0) {
			GpuTerrain_Submit_Water_Fx(0, VIEW_WORLD_BASE, world_x, world_y, light_pieces, lit_count);
		}

		// GPU world view: sonic and laser waves, optical camouflage, atmosphere and Mutated field.
		GpuPostRect scene_pieces[MAX_OVERLAY_PIECES];
		int scene_piece_count = 0;
		if (has_world_targets) {
			for (int pi = 0; pi < world_piece_count; ++pi) {
				scene_pieces[pi] = { world_pieces[pi].X0, world_pieces[pi].Y0, world_pieces[pi].X1, world_pieces[pi].Y1 };
			}
			scene_piece_count = world_piece_count;
		}
		GpuPost_Set_Scene_Source(
			scene_piece_count > 0 ? bgfx::getTexture(scene_target).idx : bgfx::kInvalidHandle,
			scene_piece_count > 0 ? _FrameWidth : 0,
			scene_piece_count > 0 ? _FrameHeight : 0);
		GpuPost_Fx_Scene_Map_Clip(_MapClipOn, _MapClip[0], _MapClip[1], _MapClip[2], _MapClip[3]);
		GpuPost_Submit_Scene_Fx(VIEW_MUTANT_FX, VIEW_WORLD_SHOW, world_x, world_y, depth_idx, scene_pieces, scene_piece_count);

		// World lights and volumetric god rays (Method A) at full brightness; one dim quad scales the world before Submit_World_Interface.
		if (lit_count > 0) {
			GpuLight_Submit(GPU_LIGHT_WORLD, VIEW_WORLD_SHOW, world_x, world_y, depth_idx, world_idx, light_pieces, lit_count, 1.0f);
			// Sunbeams after rain and in misty twilight: wanted in the Pacific Northwest alone (tactical.cpp Gpu_GodRays_Enabled).
			if (GpuLight_God_Rays_Wanted() && GpuLight_Submit_God_Rays_March(VIEW_GODRAYS, _WorldW, _WorldH, depth_idx)) {
				GpuLight_Submit_God_Rays_Composite(VIEW_WORLD_SHOW, world_x, world_y, depth_idx, light_pieces, lit_count, 1.0f);
			}
		}
#endif
#if defined(OPENTS_VFX_WATER)
		if (VfxDemo::WaterSim && lit_count > 0 && has_world_targets && VfxDemo::Get_Water_Frame().Enabled) {
			VfxDemo::Submit_Water_Sim(VIEW_WATER_SIM0);
			int const copy_w = dense ? grid.Width * grid.Density : _FrameWidth;
			int const copy_h = dense ? grid.Height * grid.Density : _FrameHeight;
			int const src_w = dense ? _DenseW : _FrameWidth;
			int const src_h = dense ? _DenseH : _FrameHeight;
			if (VfxDemo::Submit_Water_Copy(VIEW_VFX_WATER_COPY, bgfx::getTexture(scene_target), src_w, src_h, copy_w, copy_h)) {
				Set_Scene_View(VIEW_VFX_WATER_DRAW);
				VfxDemo::Submit_Water(VIEW_VFX_WATER_DRAW, world_x, world_y, light_pieces, lit_count, copy_w, copy_h, dense, grid.X, grid.Y, grid.Density);
			}
		}
#endif
		if (world_dimmed) {
			_OverlayBrightness = 1.0f;
			GpuPost_Set_Brightness(1.0f);
		}

		Set_Scene_View(VIEW_WORLD_WEATHER);
#if OPENTS_GPU_TERRAIN
		if (lit_count > 0) {
			GpuTerrain_Submit_Water_Fx(1, VIEW_WORLD_WEATHER, world_x, world_y, light_pieces, lit_count);
		}
#endif

		/*
		 * Every weather operation over the world, in this view, before the haze, the glows and the
		 * interface (weather_audit.md section 9): the grade (day-night residual, ion storm, wet
		 * ground), the ground lights (before the clouds, so the clouds shade them), the cloud
		 * shadows and the dust storm (warm cast and veil), then rain, snow, spores, sand and the
		 * lightning flash. The soft shroud still comes last and clips all of it per pixel.
		 */
		GpuPostRect weather_pieces[MAX_OVERLAY_PIECES];
		int weather_piece_count = 0;
		{
			int wx = 0, wy = 0, ww = 0, wh = 0;
			if (GpuPost_Get_Weather_Rect(&wx, &wy, &ww, &wh)) {
				OverlayPiece pieces[MAX_OVERLAY_PIECES];
				weather_piece_count = Overlay_Pieces((float)wx, (float)wy, (float)(wx + ww), (float)(wy + wh), 0, 0, 1.0f, 1.0f, pieces);
				for (int pi = 0; pi < weather_piece_count; ++pi) {
					weather_pieces[pi] = { pieces[pi].X0, pieces[pi].Y0, pieces[pi].X1, pieces[pi].Y1 };
				}
				GpuPost_Submit_Grade(VIEW_WORLD_WEATHER, weather_pieces, weather_piece_count);
			}
		}
		Submit_Light_Overlay(VIEW_WORLD_WEATHER, 0, 0, _FrameWidth, _FrameHeight);
		Submit_Cloud_Overlay(VIEW_WORLD_WEATHER, 0, 0, _FrameWidth, _FrameHeight);
#if OPENTS_GPU_TERRAIN
		{
			// GPU world view shown: particles are tested per pixel against the world depth.
			uint16_t wdepth_idx = bgfx::kInvalidHandle;
			if (world_piece_count > 0 && GpuTerrain_Get_World_Depth(&wdepth_idx)) {
				GpuPost_Set_Weather_Depth(wdepth_idx, world_x, world_y, _WorldW, _WorldH);
			}
		}
#endif
		{
			// Rain, snow, spores and sand stop at the playable edge.
			GpuPostRect particle_pieces[MAX_OVERLAY_PIECES];
			for (int pi = 0; pi < weather_piece_count; ++pi) {
				particle_pieces[pi] = weather_pieces[pi];
			}
			int const particle_count = Clip_Pieces_To_Map(particle_pieces, weather_piece_count);
			// HDR10 with highlights raised: the lightning flashes wait for VIEW_WORLD_DIM (after the haze and the glows).
			GpuPost_Set_Flash_Deferred(world_piece_count > 0 && Hdr_Raises_Highlights());
			GpuPost_Submit_Weather(VIEW_WORLD_WEATHER, particle_pieces, particle_count);
#if defined(OPENTS_VFX_RAIN)
			VfxDemo::Submit_Rain(VIEW_WORLD_WEATHER, world_x, world_y, particle_pieces, particle_count);
#endif
		}

		int post_x = 0, post_y = 0, post_w = 0, post_h = 0;
		if (GpuPost_Get_Clip_Rect(&post_x, &post_y, &post_w, &post_h)) {
			OverlayPiece pieces[MAX_OVERLAY_PIECES];
			int const piece_count = Overlay_Pieces(
				(float)post_x,
				(float)post_y,
				(float)(post_x + post_w),
				(float)(post_y + post_h),
				0,
				0,
				1.0f,
				1.0f,
				pieces);
			GpuPostRect post_pieces[MAX_OVERLAY_PIECES];
			for (int pi = 0; pi < piece_count; ++pi) {
				post_pieces[pi] = { pieces[pi].X0, pieces[pi].Y0, pieces[pi].X1, pieces[pi].Y1 };
			}
			// The Tiberium haze and the glows are cut at the map edge here as well as where they are made, so no source
			// whatever its reach can show them in the black beyond it.
			int const post_count = Clip_Pieces_To_Map(post_pieces, piece_count);
			uint16_t geom_idx = bgfx::kInvalidHandle;
			uint16_t haze_depth_idx = bgfx::kInvalidHandle;
			float haze_depth_bias = 0.0f;
#if OPENTS_GPU_TERRAIN
			if (world_piece_count <= 0 || !GpuTerrain_Get_World_Geom(&geom_idx)) {
				geom_idx = bgfx::kInvalidHandle;
			}
			if (world_piece_count > 0 && GpuTerrain_Get_World_Depth(&haze_depth_idx)) {
				haze_depth_bias = GpuLight_Get_Depth_Bias();
			} else {
				haze_depth_idx = bgfx::kInvalidHandle;
			}
#endif
			extern void GpuPost_Set_Haze_Shake(int x, int y);
			GpuPost_Set_Haze_Shake(world_piece_count > 0 ? _WorldShakeX : 0, world_piece_count > 0 ? _WorldShakeY : 0);
			GpuPost_Set_Haze_World(geom_idx, _WorldX + _WorldShakeX, _WorldY + _WorldShakeY, _WorldW, _WorldH, haze_depth_idx, haze_depth_bias);
			GpuPost_Submit(VIEW_POST_HAZE, VIEW_POST, scene_target.idx, _FrameWidth, _FrameHeight, post_count > 0 ? post_pieces : nullptr, post_count);
		} else {
			GpuPost_Submit(VIEW_POST_HAZE, VIEW_POST, scene_target.idx, _FrameWidth, _FrameHeight, nullptr, 0);
		}
		if (world_dimmed) {
			_OverlayBrightness = saved_brightness;
			GpuPost_Set_Brightness(saved_brightness);
		}

#if OPENTS_GPU_TERRAIN
		/*
		 * GPU world view, simulated HDR: the FLASH lights' energy and the bloom chain, in their own
		 * views (they read only the world depth and colour, not the scene). The resolve that shows
		 * them is drawn in Submit_World_Interface where the FLASH list was. Nothing without a flash.
		 */
		{
			uint16_t depth_idx = bgfx::kInvalidHandle;
			uint16_t world_idx = bgfx::kInvalidHandle;
			if (world_piece_count > 0 && GpuLight_Hdr_Wanted() && GpuTerrain_Get_World_Depth(&depth_idx) && GpuTerrain_Get_World_Texture(&world_idx, nullptr, nullptr)) {
				GpuPostRect hdr_pieces[MAX_OVERLAY_PIECES];
				for (int pi = 0; pi < world_piece_count; ++pi) {
					hdr_pieces[pi] = { world_pieces[pi].X0, world_pieces[pi].Y0, world_pieces[pi].X1, world_pieces[pi].Y1 };
				}
				uint16_t bloom_views[GPU_LIGHT_BLOOM_VIEWS];
				for (int i = 0; i < GPU_LIGHT_BLOOM_VIEWS; ++i) {
					bloom_views[i] = uint16_t(VIEW_HDR_BLOOM0 + i);
				}
				int const hdr_count = Clip_Pieces_To_Map(hdr_pieces, world_piece_count);
				GpuLight_Submit_Hdr(VIEW_HDR_ENERGY, bloom_views, _WorldW, _WorldH, depth_idx, world_idx, hdr_pieces, hdr_count, _WorldX + _WorldShakeX, _WorldY + _WorldShakeY);
			} else {
				GpuLight_Submit_Hdr(VIEW_HDR_ENERGY, nullptr, 0, 0, bgfx::kInvalidHandle, bgfx::kInvalidHandle, nullptr, 0, 0, 0);	// Idle count only.
			}
		}
#endif

		/*
		 * HDR10 with highlights raised: the lightning flashes gpupost held back (GpuPost_Set_Flash_Deferred) go
		 * on here, after the haze and the glows and before VIEW_POST_OVERLAYS, whose light resolve copies the
		 * scene at its start and would draw over a flash put on later. The blit runs before this
		 * view's draws: the encode reads each pixel's level before the flash from it (hdrencode.h Expand_Flashed).
		 */
		bool const flash_view = world_piece_count > 0 && Hdr_Raises_Highlights() && GpuPost_Flash_Pending();
		if (world_piece_count > 0 && (world_dimmed || flash_view)) {
			Set_Scene_View(VIEW_WORLD_DIM);
			int const copy_w = dense ? grid.Width * grid.Density : _FrameWidth;
			int const copy_h = dense ? grid.Height * grid.Density : _FrameHeight;
			if (flash_view && Ensure_Pre_Flash(copy_w, copy_h)) {
				bgfx::blit(VIEW_WORLD_DIM, _HdrPreFlash, 0, 0, bgfx::getTexture(scene_target), 0, 0, uint16_t(copy_w), uint16_t(copy_h));
				_HdrFlashCopied = true;
			}
			if (world_dimmed) {
				Submit_Dim_Quad(VIEW_WORLD_DIM, world_pieces, world_piece_count, saved_brightness);
			}
			if (flash_view) {
				GpuPost_Submit_Flash(VIEW_WORLD_DIM, world_dimmed ? std::clamp(saved_brightness, 0.0f, 1.0f) : 1.0f);
			}
		}

		Set_Scene_View(VIEW_POST_OVERLAYS);

		/*
		 * Capture RT_SCENE right after Stage 1 (the blit runs before this view's draws). Since the
		 * interface change the weather is already in it (it was only the grade before); compare
		 * frames are a debug tool and are meant to be run in clear weather.
		 */
		GpuCompare_On_Post_Scene(VIEW_POST_OVERLAYS, bgfx::getTexture(_SceneTarget).idx, _FrameWidth, _FrameHeight);

		/*
		 * The interface, after every weather operation and the glows. GPU world view: its own
		 * layers over the world. Normal path: the frame's own pixels where the interface mask is
		 * set (the CPU drew the interface into the composite, so the world target cannot hold it).
		 *
		 * The soft shroud is drawn before the interface on both paths (its transmission still
		 * clips the weather per pixel at the explored edge and the map border), so it never covers
		 * the interface. GPU world view: Submit_World_Interface draws it between the lights and
		 * the interface layers. Normal path: here, before the interface pixels are put back.
		 */
		bool const aa_wanted = world_piece_count > 0
			&& GpuPost_AA3D_Available(static_cast<int>(_AaMode), _Sharpen3D);
		bool const zoom_will_run = _ZoomOn && !_ZoomPopup && Ensure_Zoom_Target(_FrameWidth, _FrameHeight);
		bool const aa_unzoomed = aa_wanted && !zoom_will_run;
		bool const aa_zoomed = aa_wanted && zoom_will_run;
		bool const zoom_ui_separate = world_piece_count > 0 && zoom_will_run && Ensure_Zoom_Ui_Target(_FrameWidth, _FrameHeight);
		bool const mark_interface = (zoom_will_run && _WfGliding) || World_Filter_On() || Zoom_Detail_On() || _HdZoomActive || dense || aa_zoomed;

		bool sensor_outlines_drawn = false;
		if (world_piece_count > 0) {
			Submit_World_Pre_Ui(VIEW_POST_OVERLAYS, world_pieces, world_piece_count, aa_unzoomed || mark_interface || zoom_ui_separate, zoom_will_run && !zoom_ui_separate);
			if (dense && !zoom_ui_separate) {
				Submit_World_Ui(VIEW_POST_OVERLAYS, world_pieces, world_piece_count, mark_interface);	// OOM fallback when separate UI target unavailable.
			}
		} else {
			GpuPost_Set_Weather_Depth(bgfx::kInvalidHandle, 0, 0, 0, 0);
			Submit_Shroud_Overlay(VIEW_POST_OVERLAYS, 0, 0, _FrameWidth, _FrameHeight);
			if (!_UiMaskRects.empty() && bgfx::isValid(_UiMaskTexture)) {
				OverlayPiece pieces[MAX_OVERLAY_PIECES];
				int const piece_count = Overlay_Pieces(0.0f, 0.0f, (float)_FrameWidth, (float)_FrameHeight, 0, 0, 1.0f, 1.0f, pieces);
				GpuPostRect ui_pieces[MAX_OVERLAY_PIECES];
				for (int pi = 0; pi < piece_count; ++pi) {
					ui_pieces[pi] = { pieces[pi].X0, pieces[pi].Y0, pieces[pi].X1, pieces[pi].Y1 };
				}
				GpuPost_Submit_Ui_Restore(VIEW_POST_OVERLAYS, _FrameTexture.idx, _UiMaskTexture.idx, _FrameWidth, _FrameHeight,
					_UiMaskRects.data(), (int)_UiMaskRects.size(), ui_pieces, piece_count);
			}
		}

		// 3D Anti-Aliasing & FidelityFX CAS (unzoomed): runs strictly before shroud and 2D HUD composition in VIEW_WORLD_UI.
		if (aa_unzoomed) {
			GpuPostRect aa_pieces[MAX_OVERLAY_PIECES];
			for (int pi = 0; pi < world_piece_count; ++pi) {
				aa_pieces[pi] = { world_pieces[pi].X0, world_pieces[pi].Y0, world_pieces[pi].X1, world_pieces[pi].Y1 };
			}
			GpuPost_Submit_AA3D(VIEW_AA_COPY, VIEW_AA_EDGE, VIEW_AA_RESOLVE, _Program.idx,
				_SceneTarget.idx, bgfx::getTexture(_SceneTarget).idx,
				_FrameWidth, _FrameHeight, static_cast<int>(_AaMode), _Sharpen3D, aa_pieces, world_piece_count);
		} else if (!aa_wanted) {
			GpuPost_AA3D_Release_Targets();
		}

		Scene_Grid_End();

		// When zoomed, record the 1x UI layer into a separate premultiplied target (reusing the idle VIEW_AA_COPY)
		// so VIEW_ZOOM + VIEW_ZOOM_AA run on pure unshrouded world and VIEW_ZOOM_UI composites native-res shroud below UI.
		if (zoom_ui_separate) {
			bgfx::setViewFrameBuffer(VIEW_AA_COPY, _ZoomUiTarget);
			bgfx::setViewRect(VIEW_AA_COPY, 0, 0, uint16_t(_FrameWidth), uint16_t(_FrameHeight));
			bgfx::setViewClear(VIEW_AA_COPY, BGFX_CLEAR_COLOR, 0x00000000u);
			Set_View_Transform(VIEW_AA_COPY, _FrameWidth, _FrameHeight);
			bgfx::setViewMode(VIEW_AA_COPY, bgfx::ViewMode::Sequential);
			Submit_World_Ui(VIEW_AA_COPY, world_pieces, world_piece_count, true);
		}

		// 2D HUD & overlays on RT_SCENE (strictly after unzoomed 3D AA + CAS).
		bgfx::setViewFrameBuffer(VIEW_WORLD_UI, _SceneTarget);
		bgfx::setViewRect(VIEW_WORLD_UI, 0, 0, uint16_t(_FrameWidth), uint16_t(_FrameHeight));
		bgfx::setViewClear(VIEW_WORLD_UI, BGFX_CLEAR_NONE);
		Set_View_Transform(VIEW_WORLD_UI, _FrameWidth, _FrameHeight);
		bgfx::setViewMode(VIEW_WORLD_UI, bgfx::ViewMode::Sequential);
		if (world_piece_count > 0 && !zoom_will_run && !dense) {
			// Unzoomed GPU world view: shroud runs strictly after AA/CAS and strictly before clean readback and UI.
			Submit_Shroud_Overlay(VIEW_WORLD_UI, 0, 0, _FrameWidth, _FrameHeight);
		}
		if (!_DeferredCleanShots.empty() && _CleanShotReady == 0 && world_piece_count > 0 && !zoom_will_run) {
			Submit_Clean_Readback(VIEW_WORLD_UI, bgfx::getTexture(_SceneTarget), false);
		}
		if (world_piece_count > 0 && !dense && !zoom_ui_separate) {
#if OPENTS_GPU_TERRAIN
			if (!zoom_will_run && GpuMesh_Has_Sensor_Outlines() && _WorldW > 0 && _WorldH > 0) {
				int const world_x = _WorldX + _WorldShakeX;
				int const world_y = _WorldY + _WorldShakeY;
				for (int pi = 0; pi < world_piece_count; ++pi) {
					OverlayPiece const & p = world_pieces[pi];
					int const pw = p.X1 - p.X0;
					int const ph = p.Y1 - p.Y0;
					if (pw > 0 && ph > 0) {
						GpuMesh_Submit_Sensor_Outlines(VIEW_WORLD_UI, _WorldW, _WorldH,
							(float)p.X0, (float)p.Y0, 1.0f, 1.0f,
							world_x, world_y, p.X0, p.Y0, pw, ph,
							mark_interface || Hdr_Raises_Highlights(), _OverlayBrightness, true);
					}
				}
				sensor_outlines_drawn = true;
			}
#endif
			Submit_World_Ui(VIEW_WORLD_UI, world_pieces, world_piece_count, mark_interface);
		}

		// The holotable shell covers the frame; it draws only for a present Video_Present_Shell made.
		for (bgfx::ViewId const view : {VIEW_SHELL_PAGE, VIEW_SHELL_NAV}) {
			bgfx::setViewFrameBuffer(view, _SceneTarget);
			bgfx::setViewRect(view, 0, 0, uint16_t(_FrameWidth), uint16_t(_FrameHeight));
			bgfx::setViewClear(view, BGFX_CLEAR_NONE);
			Set_View_Transform(view, _FrameWidth, _FrameHeight);
			bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
		}
		GpuShell_Submit(VIEW_WORLD_UI, VIEW_SHELL_PAGE, VIEW_SHELL_NAV, VIEW_PRESENT,
			bgfx::getTexture(_SceneTarget).idx, _FrameTexture.idx, _FrameWidth, _FrameHeight);

		source = bgfx::getTexture(_SceneTarget);
		source_is_rt = true;

		// Observer camera zoom: the finished scene, magnified, with the interface kept native.
		bgfx::TextureHandle const zoomed = Submit_Tactical_Zoom(source, battlefield && _WorldOverlayKeyed && world_piece_count > 0, aa_zoomed, grid, zoom_ui_separate);
		if (bgfx::isValid(zoomed)) {
			source = zoomed;
		} else {
			// If zoomed indicators were recorded before zoom was skipped (e.g. zoom turned off,
			// target allocation failed, or popup fell back to unzoomed), flush them at 1:1 into
			// VIEW_WORLD_UI over the un-occluded world pieces so indicators are never lost.
			if (world_piece_count > 0 && _WorldW > 0 && _WorldH > 0) {
				uint16_t ind_depth = bgfx::kInvalidHandle;
#if OPENTS_GPU_TERRAIN
				if (!GpuTerrain_Get_World_Depth(&ind_depth)) {
					ind_depth = bgfx::kInvalidHandle;
				}
#endif
				int const world_x = _WorldX + _WorldShakeX;
				int const world_y = _WorldY + _WorldShakeY;
				for (int pi = 0; pi < world_piece_count; ++pi) {
					OverlayPiece const & p = world_pieces[pi];
					int const pw = p.X1 - p.X0;
					int const ph = p.Y1 - p.Y0;
					if (pw > 0 && ph > 0) {
#if OPENTS_GPU_TERRAIN
						if (!sensor_outlines_drawn && GpuMesh_Has_Sensor_Outlines()) {
							GpuMesh_Submit_Sensor_Outlines(VIEW_WORLD_UI, _WorldW, _WorldH,
								(float)p.X0, (float)p.Y0, 1.0f, 1.0f,
								world_x, world_y, p.X0, p.Y0, pw, ph,
								mark_interface || Hdr_Raises_Highlights(), _OverlayBrightness, true);
						}
						if (_ZoomOn) {
							int const clip[4] = { p.X0, p.Y0, p.X1, p.Y1 };
							Submit_Unit_Outline(VIEW_WORLD_UI, (float)world_x, (float)world_y, 1.0f, 1.0f, clip, 0);
						}
#endif
						UnitInd_Submit_Zoomed(VIEW_WORLD_UI, (float)p.X0, (float)p.Y0, 1.0f, 1.0f,
							world_x, world_y, _WorldW, _WorldH, p.X0, p.Y0, pw, ph, ind_depth);
					}
				}
			}
			GpuShell_Submit_Hud_Cameos(VIEW_WORLD_UI, _FrameWidth, _FrameHeight);
			GpuShell_Submit_Hud_Super(VIEW_WORLD_UI, _FrameWidth, _FrameHeight);
			GpuShell_Submit_Ingame_Modal(VIEW_WORLD_UI, _FrameWidth, _FrameHeight);
		}
		flash_zoomed = bgfx::isValid(zoomed);
	}
	if (!_DeferredCleanShots.empty() && _CleanShotReady == 0 && (!use_scene || movie_present || (!fps_presented && world_piece_count <= 0))) {
		Fail_Pending_Clean_Screenshots("clean tactical scene unavailable");
	}
	// Video clip NV12 capture reads the finished SDR+interface source here, identically in SDR and HDR10.
	Submit_Clip_Encode(source, source_is_rt);

	// PixelArt at a non-integer upscale: the frame goes straight to the window through the sharp
	// bilinear shader. Whole multiples stay point sampled, and nothing changes at 1:1.
	bool const upscaling = destwidth > _FrameWidth && destheight > _FrameHeight;
	bool const whole_multiple = upscaling && (destwidth % _FrameWidth) == 0 && (destheight % _FrameHeight) == 0;
	float sharp_params[4] = { (float)_FrameWidth, (float)_FrameHeight, (float)destwidth / (float)_FrameWidth, (float)destheight / (float)_FrameHeight };
	bool const use_sharp = mode == BACKEND_SCALE_PIXELART && upscaling && !whole_multiple && GpuPost_Get_Present_Sharp_Program(nullptr);

	// Modern presentation pipeline: execute framegraph resolve pass and post-process enhancements
	if (_FrameGraph.IsInitialized()) {
		_FrameGraph.BeginFrame();
		_FrameGraph.ExecutePass(opents::subsystems::FrameGraphPassId::GBuffer_Terrain);
		_FrameGraph.ExecutePass(opents::subsystems::FrameGraphPassId::GBuffer_Voxels);
		_FrameGraph.ExecutePass(opents::subsystems::FrameGraphPassId::GBuffer_Sprites);
		_FrameGraph.ExecutePass(opents::subsystems::FrameGraphPassId::Cluster_Light_Cull);
		_FrameGraph.ExecutePass(opents::subsystems::FrameGraphPassId::Deferred_Lighting_Resolve);
		_FrameGraph.ExecutePass(opents::subsystems::FrameGraphPassId::Ion_Storm_PostProcess);
		_FrameGraph.ExecutePass(opents::subsystems::FrameGraphPassId::HUD_Composite);
		_FrameGraph.EndFrame();
	}

	// Keep 2.5D isometric view crisp, high-contrast, with smooth VSync/high-refresh presentation
	bool const modern_prescale = upscaling && !use_sharp && mode != BACKEND_SCALE_NEAREST && !(mode == BACKEND_SCALE_PIXELART && whole_multiple);
	if (modern_prescale) {
		int scalex = (destwidth + _FrameWidth - 1) / _FrameWidth;
		int scaley = (destheight + _FrameHeight - 1) / _FrameHeight;
		int scale = std::max(scalex, scaley);
		if (scale < 2) {
			scale = 2;
		}

		if (Ensure_Prescale_Target(_FrameWidth * scale, _FrameHeight * scale)) {
			bgfx::setViewFrameBuffer(VIEW_PRESCALE, _PrescaleTarget);
			bgfx::setViewClear(VIEW_PRESCALE, BGFX_CLEAR_COLOR, 0x000000FF);
			Set_View_Transform(VIEW_PRESCALE, _PrescaleWidth, _PrescaleHeight);
			Submit_Quad(VIEW_PRESCALE, source, 0.0f, 0.0f, (float)_PrescaleWidth, (float)_PrescaleHeight,
				BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT,
				source_is_rt && bgfx::getCaps()->originBottomLeft);
			source = bgfx::getTexture(_PrescaleTarget);
			source_is_rt = true;
		}
	}

	// Smooth filtering when scaling down from crisp integer prescale
	samplerflags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	if (upscaling && !use_sharp && (mode == BACKEND_SCALE_NEAREST || (mode == BACKEND_SCALE_PIXELART && whole_multiple))) {
		samplerflags |= BGFX_SAMPLER_POINT;
	}

	_LastPresentDestX = destx;
	_LastPresentDestY = desty;
	_LastPresentDestW = destwidth;
	_LastPresentDestH = destheight;
	if (destwidth > 0 && destheight > 0) {
		_Screenshots.Visit_Pending([&](ScreenshotCropType & crop) {
			Refresh_Crop_For_Present(crop, destx, desty, destwidth, destheight, _DrawableWidth, _DrawableHeight);
		});
	}

	// Clearing the whole window is what paints the bars beside a frame that does not
	// share the window's shape. HDR10 output: the same drawing goes into _SdrTarget and is encoded after.
	bool hdr_encode = false;
	if (_HdrActive) {
		hdr_encode = GpuPost_Get_Present_Hdr10_Program(nullptr) && Ensure_Sdr_Target(_DrawableWidth, _DrawableHeight);
		if (!hdr_encode) {
			// Never draw SDR values into the ST 2084 back buffer: this frame already goes out as SDR.
			Hdr_Fall_Back();
		}
	}
	if (!_HdrActive && !_DeferredHdrShots.empty() && _HdrShotReady == 0 && !_ScreenshotQueuedInSubmit && !_HdrProbeQueued) {
		// Requests made in HDR10 that no read-back took before a fall-back: from the 8-bit back buffer, in order.
		ScreenshotCropType crop = std::move(_DeferredHdrShots.front());
		_DeferredHdrShots.pop_front();
		Refresh_Crop_For_Present(crop, destx, desty, destwidth, destheight, _DrawableWidth, _DrawableHeight);
		bool const is_player = crop.ReportHud;
		_ScreenshotQueuedInSubmit = true;
		_Screenshots.Push({std::move(crop), _PresentSeq, true, is_player, "hdr-fallback"});
		bgfx::requestScreenShot(BGFX_INVALID_HANDLE, "hdr-fallback");
	} else if (!_HdrActive && _DeferredHdrShots.empty() && _HdrShotReady == 0 && !_DeferredSdrShots.empty() && !_ScreenshotQueuedInSubmit && !_HdrProbeQueued) {
		// Extra same-frame SDR screenshots deferred from an earlier submit frame run one per present.
		ScreenshotCropType crop = std::move(_DeferredSdrShots.front());
		_DeferredSdrShots.pop_front();
		Refresh_Crop_For_Present(crop, destx, desty, destwidth, destheight, _DrawableWidth, _DrawableHeight);
		std::string const path = crop.FullPath;
		bool const is_player = crop.ReportHud;
		_ScreenshotQueuedInSubmit = true;
		_Screenshots.Push({std::move(crop), _PresentSeq, false, is_player, path});
		bgfx::requestScreenShot(BGFX_INVALID_HANDLE, path.c_str());
	}
	bgfx::FrameBufferHandle const back_buffer = BGFX_INVALID_HANDLE;
	bgfx::setViewFrameBuffer(VIEW_PRESENT, hdr_encode ? _SdrTarget : back_buffer);
	bgfx::setViewClear(VIEW_PRESENT, BGFX_CLEAR_COLOR, 0x000000FF);
	Set_View_Transform(VIEW_PRESENT, _DrawableWidth, _DrawableHeight);

	bool flipv = source_is_rt && bgfx::getCaps()->originBottomLeft;

	// A 1:1 present (native 4K: the window is the frame's size, no prescale) samples whole
	// texels: point, so the picture is exact even if the quad lands off the pixel grid
	// (docs/gpu_combat_effects.md section F). Bilinear stays for downscaling and after a prescale.
	// GPU world view frames only; the view-off path presents exactly as before.
	if (world_piece_count > 0 && destwidth == _FrameWidth && destheight == _FrameHeight) {
		samplerflags |= BGFX_SAMPLER_POINT;
	}

	bgfx::setViewMode(VIEW_PRESENT, bgfx::ViewMode::Sequential);
	Submit_Quad(VIEW_PRESENT, source, (float)destx, (float)desty, (float)destwidth, (float)destheight, samplerflags, flipv,
		BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A, 0, use_sharp ? sharp_params : nullptr);
	if (hdr_encode && use_sharp && Hdr_Raises_Highlights()) {
		// The sharp program writes alpha 1: the world mask is carried over once more, alpha only.
		Submit_Quad(VIEW_PRESENT, source, (float)destx, (float)desty, (float)destwidth, (float)destheight, samplerflags, flipv,
			BGFX_STATE_WRITE_A);
	}

	if (!use_scene) {
		Submit_Light_Overlay(VIEW_PRESENT, destx, desty, destwidth, destheight);	// Before the clouds, so they shade the glow too.
		Submit_Cloud_Overlay(VIEW_PRESENT, destx, desty, destwidth, destheight);
		Submit_Shroud_Overlay(VIEW_PRESENT, destx, desty, destwidth, destheight);	// After the clouds: the haze is not cloud-shaded.
	}
	Submit_Area_Select_Overlay(VIEW_PRESENT, destx, desty, destwidth, destheight);
	Submit_Clip_Rec_Badge(VIEW_PRESENT, destx, desty, destwidth, destheight);
	Submit_Perf_Monitor(VIEW_PRESENT, destx, desty, destwidth, destheight);

	if (hdr_encode) {
		/*
		 * A present with a pre-flash copy: the map from a window pixel to the copy. The present puts the frame
		 * (or its zoomed copy) at dest; the camera zoom puts _ZoomSrc of the scene at _ZoomDst. A held pop-up
		 * frame is not this present's scene, so it is encoded without the copy.
		 */
		_HdrFlashOn = _HdrFlashCopied && destwidth > 0 && destheight > 0 && _FrameWidth > 0 && _FrameHeight > 0
			&& !(flash_zoomed && (_ZoomPopup || _ZoomDst[2] <= 0 || _ZoomDst[3] <= 0));
		if (_HdrFlashOn) {
			float const fw = (float)_FrameWidth;
			float const fh = (float)_FrameHeight;
			float sx = 1.0f, ox = 0.0f, sy = 1.0f, oy = 0.0f;	// scene pixel = frame pixel * s + o.
			if (flash_zoomed) {
				sx = _ZoomSrc[2] / (float)_ZoomDst[2];
				sy = _ZoomSrc[3] / (float)_ZoomDst[3];
				ox = _ZoomSrc[0] - (float)_ZoomDst[0] * sx;
				oy = _ZoomSrc[1] - (float)_ZoomDst[1] * sy;
			}
			// frame pixel = (window pixel - dest) * frame size / dest size.
			float const kx = fw / (float)destwidth;
			float const ky = fh / (float)destheight;
			// copy pixel = (scene pixel - the grid's corner) * its density.
			float const dn = (float)std::max(grid.Density, 1);
			float const cw = (float)_HdrPreFlashW;
			float const ch = (float)_HdrPreFlashH;
			_HdrFlashMap[0] = kx * sx * dn / cw;
			_HdrFlashMap[1] = (ox - (float)destx * kx * sx - (float)grid.X) * dn / cw;
			_HdrFlashMap[2] = ky * sy * dn / ch;
			_HdrFlashMap[3] = (oy - (float)desty * ky * sy - (float)grid.Y) * dn / ch;
		}
		Submit_Hdr10_Encode();
		if (_HdrProbeCountdown > 0) {
			_HdrProbeCountdown--;
		} else if (_HdrProbeCountdown == 0 && !_HdrProbeQueued) {
			// A look at the real swap-chain buffer. In HDR10 mode bgfx captures serve only probes (screenshots
			// come from _SdrTarget), so one in flight at a time keeps the callback unambiguous.
			_HdrProbeCountdown = -1;
			_ScreenshotQueuedInSubmit = true;
			_HdrProbePaper = _HdrPaper;	// Published to the render thread by the atomic store below.
			_HdrProbeQueued = true;
			bgfx::requestScreenShot(BGFX_INVALID_HANDLE, "hdr-probe");
		}
	}

	prof_quads.Stop(FrameProf::S_Quad_Submit);
	g_bgfxHooks.Zoom_Active.store(_ZoomOn || _WfGliding, std::memory_order_relaxed);
	// Logging only (gpu_frametime_investigation.md question 1): time spent in bgfx::frame().
	auto const frame_call_start = std::chrono::steady_clock::now();
	uint32_t const completed_frame = bgfx::frame();
	g_bgfxHooks.Submit_Frame_Num.store(completed_frame + 1u, std::memory_order_release);
	_PresentSeq++;
	_ScreenshotQueuedInSubmit = false;
	double const bgfx_frame_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - frame_call_start).count();
	_FrameCallMs += bgfx_frame_ms;
	FrameProf::Add(FrameProf::S_Bgfx_Frame, bgfx_frame_ms);
	double pm_api_wait_ms = 0.0;
	double pm_rt_cycle_ms = 0.0;
	if (_RenderThreadOn) {
		pm_api_wait_ms = bgfx_frame_ms;
		FrameProf::Add(FrameProf::S_Api_Wait, bgfx_frame_ms);
		unsigned cycles = 0;
		RenderThread::Take_Stats(&pm_rt_cycle_ms, &cycles);
		FrameProf::Add(FrameProf::S_Rt_Cycle, pm_rt_cycle_ms);
	}
	_FrameCallCount++;
	bool device_lost = (bgfx::getRendererType() == bgfx::RendererType::Noop);
	std::string lost_message;
	{
		std::lock_guard<std::mutex> lock(_DeviceLostLock);
		if (_DeviceLostPending) {
			device_lost = true;
			lost_message = _DeviceLostMessage;
			_DeviceLostPending = false;
			_DeviceLostMessage.clear();
		}
	}
	if (device_lost) {
		if (lost_message.empty()) {
			lost_message = "Renderer device lost; bgfx switched to Noop";
		}
		DebugString("%s\n", lost_message.c_str());
		ClipCapture_On_Device_Lost();
		Drain_Screenshot_Writer();
		Abandon_Pending_Screenshots(true, false);
		uint64_t const now_ms = static_cast<uint64_t>(
			std::chrono::duration_cast<std::chrono::milliseconds>(frame_call_start.time_since_epoch()).count());
		bool const can_recover = _HasInitParams && _DrawableWidth > 0 && _DrawableHeight > 0;
		if (!can_recover || !_DeviceLostPolicy.Begin_Recovery_Attempt(now_ms) || !Backend_Recover_Device()) {
			Fatal("%s", lost_message.c_str());
		}
		return;
	}
	GpuCompare_On_Frame_End(completed_frame);
	GpuMovie_On_Frame_End(completed_frame);
	GpuShell_On_Frame_End(completed_frame);
	Hdr_Take_Screenshot(completed_frame);
	Clean_Take_Screenshot(completed_frame);
	Poll_Clip_Readbacks(completed_frame);
	Check_Screenshot_Watchdog();
#if OPENTS_GPU_TERRAIN
	GpuTerrain_On_Frame_End(completed_frame);
#endif
	bgfx::Stats const * stats = bgfx::getStats();
	if (stats != nullptr) {
		MemStats::Note_Peak(MemStats::Vertices_Peak, stats->transientVbUsed);
		MemStats::Note_Peak(MemStats::Indices_Peak, stats->transientIbUsed);
		int64_t const transient_bytes = 2 * (int64_t(bgfx::getCaps()->limits.maxTransientVbSize) + bgfx::getCaps()->limits.maxTransientIbSize);
		MemStats::Card[MemStats::TRANSIENT] = transient_bytes;
		MemStats::Ram[MemStats::TRANSIENT] = transient_bytes;
	}
	if (stats != nullptr && stats->gpuTimerFreq > 0 && stats->gpuTimeEnd >= stats->gpuTimeBegin) {
		_LastGpuTimeMs = static_cast<double>(stats->gpuTimeEnd - stats->gpuTimeBegin) * 1000.0 / static_cast<double>(stats->gpuTimerFreq);
	} else {
		_LastGpuTimeMs = 0.0;
	}
	double const pm_pso_ms = _PsoMicros.exchange(0) / 1000.0;
	int const pm_psos_made = static_cast<int>(_PsosMade.exchange(0));
	int const pm_psos_new = static_cast<int>(_PsosNew.exchange(0));
	FrameProf::Add(FrameProf::S_Rt_Pso, pm_pso_ms);
	FrameProf::Add(FrameProf::S_V_Psos, pm_psos_made);
	FrameProf::Add(FrameProf::S_V_Psos_New, pm_psos_new);
	{
		uint64_t const cur_creates = g_bgfxHooks.D3D12_Texture_Creates();
		uint64_t const delta_creates = (cur_creates >= _LastD3D12TexCreates) ? (cur_creates - _LastD3D12TexCreates) : cur_creates;
		_LastD3D12TexCreates = cur_creates;
		if (delta_creates > 0u) {
			FrameProf::Add(FrameProf::S_V_D3D12_Tex_Creates, static_cast<double>(delta_creates));
		}
		uint32_t live_tex = g_bgfxHooks.Live_Texture_Handles();
		if (live_tex == 0u && stats != nullptr && stats->numTextures > 0u) {
			live_tex = stats->numTextures;
		}
		FrameProf::Set(FrameProf::S_V_Tex_Handles_Live, static_cast<double>(live_tex));
	}
	if (stats != nullptr) {
		static int64_t _targets = 0;
		static int64_t _textures = 0;
		FrameProf::Add(FrameProf::S_V_Rt_Mb, static_cast<double>(stats->rtMemoryUsed - _targets) / (1024.0 * 1024.0));
		FrameProf::Add(FrameProf::S_V_Tex_Mb, static_cast<double>(stats->textureMemoryUsed - _textures) / (1024.0 * 1024.0));
		_targets = stats->rtMemoryUsed;
		_textures = stats->textureMemoryUsed;
	}
	double pm_wait_render_ms = 0.0;
	double pm_wait_submit_ms = 0.0;
	double pm_rt_busy_ms = 0.0;
	if (stats != nullptr && stats->cpuTimerFreq > 0) {
		double const to_ms = 1000.0 / static_cast<double>(stats->cpuTimerFreq);
		pm_wait_render_ms = static_cast<double>(stats->waitRender) * to_ms;
		pm_wait_submit_ms = static_cast<double>(stats->waitSubmit) * to_ms;
		double const cpu_frame_ms = static_cast<double>(stats->cpuTimeEnd - stats->cpuTimeBegin) * to_ms;
		FrameProf::Add(FrameProf::S_Bgfx_WaitRender, pm_wait_render_ms);
		FrameProf::Add(FrameProf::S_Bgfx_WaitSubmit, pm_wait_submit_ms);
		FrameProf::Add(FrameProf::S_Bgfx_CpuFrame, cpu_frame_ms);
		if (_RenderThreadOn) {
			pm_rt_busy_ms = cpu_frame_ms;
			FrameProf::Add(FrameProf::S_Rt_Busy, cpu_frame_ms);
		}
	}
	FrameProf::Add(FrameProf::S_Gpu, _LastGpuTimeMs);
	double pm_gv[13] = {};
	if (stats != nullptr && stats->gpuTimerFreq > 0 && stats->viewStats != nullptr) {
		double const to_ms = 1000.0 / static_cast<double>(stats->gpuTimerFreq);
		for (uint16_t i = 0; i < stats->numViews; ++i) {
			bgfx::ViewStats const & vs = stats->viewStats[i];
			if (vs.gpuTimeEnd < vs.gpuTimeBegin) {
				continue;
			}
			FrameProf::Stage s = FrameProf::S_Gv_Other;
			int gv_idx = 10;
			switch (vs.view) {
				case VIEW_LIGHT: s = FrameProf::S_Gv_Light; gv_idx = 2; break;
				case VIEW_WORLD: s = FrameProf::S_Gv_World; gv_idx = 0; break;
				case VIEW_TERRAIN_DEPTH:
				case VIEW_MESH_SHADOW:
				case VIEW_MESH_TILES:
				case VIEW_AIR:
				case VIEW_OBJECTS:
				case VIEW_EFFECTS: s = FrameProf::S_Gv_Objects; gv_idx = 1; break;
				case VIEW_MATERIAL: s = FrameProf::S_Gv_Material; gv_idx = 3; break;
				case VIEW_MIRROR: s = FrameProf::S_Gv_Mirror; gv_idx = 10; break;
				case VIEW_REVEAL:
				case VIEW_UI_SPRITES: s = FrameProf::S_Gv_Ui; gv_idx = 9; break;
				case VIEW_WORLD_1X: s = FrameProf::S_Gv_Show; gv_idx = 5; break;
				case VIEW_WORLD_BASE: s = FrameProf::S_Gv_Show; gv_idx = 5; break;
				case VIEW_MUTANT_FX: s = FrameProf::S_Gv_Show; gv_idx = 5; break;
				case VIEW_GODRAYS: s = FrameProf::S_Gv_Show; gv_idx = 5; break;
				case VIEW_WORLD_SHOW:
				case VIEW_VFX_WATER_COPY:
				case VIEW_VFX_WATER_DRAW:
				case VIEW_WORLD_WEATHER: s = FrameProf::S_Gv_Show; gv_idx = 5; break;
				case VIEW_POST_HAZE: s = FrameProf::S_Gv_Haze; gv_idx = 6; break;
				case VIEW_POST:
				case VIEW_AA_COPY:
				case VIEW_AA_EDGE:
				case VIEW_AA_RESOLVE:
				case VIEW_ZOOM_AA_COPY:
				case VIEW_ZOOM_AA_EDGE:
				case VIEW_ZOOM_AA_RESOLVE: s = FrameProf::S_Gv_Post; gv_idx = 7; break;
				case VIEW_WORLD_DIM: s = FrameProf::S_Gv_Other; gv_idx = 10; break;
				case VIEW_POST_OVERLAYS:
				case VIEW_WORLD_UI:
				case VIEW_ZOOM_UI:
				case VIEW_SHELL_PAGE:
				case VIEW_SHELL_NAV: s = FrameProf::S_Gv_Overlays; gv_idx = 9; break;
				default:
					if (vs.view >= VIEW_WAVES && vs.view < VIEW_LIGHT) {
						s = FrameProf::S_Gv_Waves;
						gv_idx = 4;
					}
					if (vs.view >= VIEW_WATER_SIM0 && vs.view < VIEW_VFX_WATER_COPY) {
						s = FrameProf::S_Gv_Waves;
					}
					if (vs.view >= VIEW_HDR_ENERGY && vs.view < VIEW_WORLD_DIM) {
						s = FrameProf::S_Gv_Hdr;
						gv_idx = 8;
					}
					break;
			}
			double const view_ms = static_cast<double>(vs.gpuTimeEnd - vs.gpuTimeBegin) * to_ms;
			FrameProf::Add(s, view_ms);
			pm_gv[gv_idx] += view_ms;
			if (vs.view == VIEW_HDR_ENCODE && _HdrActive && !_HdrEncodeCostLogged && vs.gpuTimeEnd > vs.gpuTimeBegin) {
				_HdrEncodeGpuMs.push_back(static_cast<float>(view_ms));
			}
		}
	}
	if (PerfMon::Is_Active()) {
		PerfMon::PresentInput pm;
		pm.ViewportW = destwidth;
		pm.ViewportH = destheight;
		pm.FrameW = _FrameWidth;
		pm.FrameH = _FrameHeight;
		pm.RendererName = bgfx::getRendererName(bgfx::getRendererType());
		pm.VSync = _InitVSync;
		pm.HdrActive = _HdrActive;
		pm.RenderThreadOn = _RenderThreadOn;
		pm.TargetRenderFps = -1;
		pm.Zoom = (_ZoomOn && _ZoomSrc[2] > 0.0f && _ZoomDst[2] > 0) ? (static_cast<float>(_ZoomDst[2]) / _ZoomSrc[2]) : 1.0f;
		pm.ApiWaitMs = pm_api_wait_ms;
		pm.RtBusyMs = pm_rt_busy_ms;
		pm.RtCycleMs = pm_rt_cycle_ms;
		pm.GpuMs = _LastGpuTimeMs;
		pm.GvWorldMs = pm_gv[0];
		pm.GvObjectsMs = pm_gv[1];
		pm.GvLightMs = pm_gv[2];
		pm.GvMaterialMs = pm_gv[3];
		pm.GvWavesMs = pm_gv[4];
		pm.GvShowMs = pm_gv[5];
		pm.GvHazeMs = pm_gv[6];
		pm.GvPostMs = pm_gv[7];
		pm.GvHdrMs = pm_gv[8];
		pm.GvOverlaysMs = pm_gv[9];
		pm.GvOtherMs = pm_gv[10];
		pm.WaitRenderMs = pm_wait_render_ms;
		pm.WaitSubmitMs = pm_wait_submit_ms;
		pm.PsoMs = pm_pso_ms;
		pm.PsosMade = pm_psos_made;
		pm.PsosNew = pm_psos_new;
		if (stats != nullptr) {
			pm.DrawCalls = stats->numDraw;
			pm.ComputeCalls = stats->numCompute;
			pm.BlitCalls = stats->numBlit;
			pm.Triangles = stats->numPrims[bgfx::Topology::TriList] + stats->numPrims[bgfx::Topology::TriStrip];
			pm.TransientVbKb = static_cast<float>(stats->transientVbUsed) / 1024.0f;
			pm.TransientIbKb = static_cast<float>(stats->transientIbUsed) / 1024.0f;
			pm.MaxGpuLatency = stats->maxGpuLatency;
			pm.GpuMemoryUsedBytes = stats->gpuMemoryUsed;
			pm.GpuMemoryMaxBytes = stats->gpuMemoryMax;
		}
		PerfMon::On_Present_Frame(pm);
	}
	/*
	 * HDR10 cost, logged once per switch when the view profiler measures (benchmark runs): the GPU time of
	 * the encode pass and the memory of the SDR target it reads (the present pass draws into that target
	 * instead of the back buffer, at the same cost).
	 */
	if (!_HdrEncodeCostLogged && _HdrEncodeGpuMs.size() >= 600) {
		_HdrEncodeCostLogged = true;
		std::vector<float> sorted = _HdrEncodeGpuMs;
		std::sort(sorted.begin(), sorted.end());
		double sum = 0.0;
		for (float v : sorted) {
			sum += v;
		}
		DebugString("HDR: encode pass (view %d) GPU time over %u frames at %dx%d: median %.3f ms, mean %.3f ms, p95 %.3f ms, max %.3f ms; SDR target %dx%d BGRA8 = %.1f MB\n",
			(int)VIEW_HDR_ENCODE, (unsigned)sorted.size(), _DrawableWidth, _DrawableHeight, sorted[sorted.size() / 2], sum / (double)sorted.size(),
			sorted[(sorted.size() * 95) / 100], sorted.back(), _SdrTargetW, _SdrTargetH, (double)_SdrTargetW * _SdrTargetH * 4.0 / (1024.0 * 1024.0));
		_HdrEncodeGpuMs.clear();
		_HdrEncodeGpuMs.shrink_to_fit();
	}
}


/// <summary>
/// Names the graphics API the renderer settled on.
/// </summary>
char const * Backend_Renderer_Name(void)
{
	if (!_Initialized) {
		return("none");
	}
	return(bgfx::getRendererName(bgfx::getRendererType()));
}
