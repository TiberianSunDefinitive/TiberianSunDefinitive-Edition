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

#include "bgfxbackend.h"
#include "frameprof.h"
#include "frameticket.h"
#include "mainthread.h"
#include "renderthread.h"

#include "cloudnoise.h"
#include "shroudnoise.h"
#include "dbgprint.h"
#include "transientbuf.h"
#include "except.h"
#include "imagefile.h"
#include "gpucompare.h"
#include "gpumovie.h"
#include "gpulight.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "gputerrain.h"

#include "opents/subsystems/rhi_framegraph.hpp"

#include <bx/allocator.h>
#include <bgfx/bgfx.h>
#include <bgfx/embedded_shader.h>

#include <vs_ocornut_imgui.bin.h>
#include <fs_ocornut_imgui.bin.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include <mutex>
#include <vector>


static const bgfx::EmbeddedShader _EmbeddedShaders[] = {
	BGFX_EMBEDDED_SHADER(vs_ocornut_imgui),
	BGFX_EMBEDDED_SHADER(fs_ocornut_imgui),
	BGFX_EMBEDDED_SHADER_END()
};


// Views render in ascending order: upload CPU frame into 32-bit RT_SCENE, run GPU post and
// weather/shroud overlays on RT_SCENE, then prescale and present to the backbuffer.
// RT_SCENE order (weather_audit.md section 9): world, then every weather operation (grade,
// ground lights, clouds and dust, rain/snow/spores/sand, flash) in VIEW_WORLD_SHOW, then the
// haze and the transient glows, then the interface (restored CPU pixels on the normal path; the
// interface sprite layer, overlay lines and keyed CPU overlay in the GPU world view), then the
// soft shroud. So no weather grade reaches the interface, the tracers or the glows.
static const bgfx::ViewId VIEW_SCENE_UPLOAD  = 0;
static const bgfx::ViewId VIEW_LIGHT         = 1;
static const bgfx::ViewId VIEW_WORLD         = 2;
static const bgfx::ViewId VIEW_OBJECTS       = 3;	// Shadow-mode sprites over the GPU terrain (gpusprite.cpp).
// GPU world view: sprites' baked material maps into the partial G-buffer, after the object view
// (gpusprite.cpp; docs/gpu_material_maps.md section 4). Views 4 and up moved by one (2026-11-15).
static const bgfx::ViewId VIEW_MATERIAL      = 4;
static const bgfx::ViewId VIEW_UI_SPRITES    = 5;	// GPU world view: the interface sprite layer (gpusprite.cpp).
static const bgfx::ViewId VIEW_WORLD_SHOW    = 6;	// GPU world view: the world target drawn into RT_SCENE; then the weather.
static const bgfx::ViewId VIEW_POST_HAZE     = 7;
static const bgfx::ViewId VIEW_POST          = 8;
// GPU world view, simulated HDR (gpulight.h GpuLight_Submit_Hdr): the FLASH lights' energy into
// a float target, then the bloom chain (four levels down, three up). Read by the resolve in
// VIEW_POST_OVERLAYS. Nothing is submitted to them without a flash in view.
static const bgfx::ViewId VIEW_HDR_ENERGY    = 9;
static const bgfx::ViewId VIEW_HDR_BLOOM0    = 10;	// ... to 16 (GPU_LIGHT_BLOOM_VIEWS).
static const bgfx::ViewId VIEW_POST_OVERLAYS = 17;
static const bgfx::ViewId VIEW_ZOOM          = 18;	// Observer camera zoom: the finished scene magnified (Submit_Tactical_Zoom).
static const bgfx::ViewId VIEW_PRESCALE      = 19;
static const bgfx::ViewId VIEW_PRESENT       = 20;
// Movie frame reconstruction (gpumovie.cpp) and its read-back copy. The views keep their natural
// order: bgfx::setViewOrder shifts every blit relative to the draws, so a blit would run after
// its own view's draws (or, in a movie frame, before every draw). The read-back takes the last
// view id so it runs after the movie draw.
static const bgfx::ViewId VIEW_MOVIE         = 21;
static const bgfx::ViewId VIEW_MOVIE_READ    = 255;


static bool _Initialized = false;

// The renderer's side of bgfx::frame() runs on its own thread (renderthread.h) unless
// [Debug] RenderThread=no. Chosen at start-up; the game thread stays bgfx's API thread.
static bool _RenderThreadWanted = true;
static bool _RenderThreadOn = false;
static bool _DeviceLostReported = false;

static opents::subsystems::RhiFrameGraph _FrameGraph;
static VisualMode _VisualMode = VISUAL_MODE_MODERN_HD;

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
static bool _GpuProfilerEnabled = false;
static bool _StatsOverlay = false;			// bgfx's own frame stats overlay (Developer page).

static int _FrameWidth = 0;
static int _FrameHeight = 0;
static int _PrescaleWidth = 0;
static int _PrescaleHeight = 0;
static int _DrawableWidth = 0;
static int _DrawableHeight = 0;
static unsigned int _ResetFlags = BGFX_RESET_FLIP_AFTER_RENDER;

// Transient vertex space for one frame. The weather may take 5.5 MiB of it (atmosphere.h ATMO_QUAD_BUDGET); the 6 MiB default left the rest of the frame too little.
static constexpr uint32_t TRANSIENT_VERTEX_BUFFER_BYTES = 16u << 20;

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
static float _CloudFairCore = 0.14f;
static float _CloudFairEdge = 0.30f;
static float _DustUV[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static float _DustUV2[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
static bool _DustLayer2Valid = false;
static float _DustStrength = 0.0f;
static bool _DustBlizzard = false;		// The storm haze is a blizzard white-out (snow theater).
static int _CloudFreshPresents = 0;
static bool _CloudHeld = false;
static bgfx::TextureHandle _DustTexture = BGFX_INVALID_HANDLE;
static bool _DustTextureFailed = false;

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
static float _ShroudParams[20] = {};				// fs_shroud.sc: u_shMask, u_shEdge, u_shBorder, u_shRamp, u_shApron (Backend_Set_Shroud_Params).
static bgfx::UniformHandle _SharpUniform = BGFX_INVALID_HANDLE;	// fs_present_sharp.sc: u_sharp.
static bgfx::UniformHandle _SharpClampUniform = BGFX_INVALID_HANDLE;	// fs_present_sharp.sc: u_sharpClamp.
static bgfx::UniformHandle _ShroudUniforms[6] = { BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE };	// Five vec4 and the mask sampler (s_mask, stage 1).
static int _ShroudFreshPresents = 0;
static bool _ShroudHeld = false;

// GPU world view (Stage 5, first slice): where the world target goes in the frame.
static int _WorldX = 0;
static int _WorldY = 0;
static int _WorldW = 0;
static int _WorldH = 0;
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
// Camera zoom under a pop-up (Backend_Set_Tactical_Zoom_Popup): the battlefield behind a dialog
// or shell screen is the last zoomed frame presented without one, kept in _ZoomTarget, and the
// pop-up present is drawn into its own target so that picture survives.
static bool _ZoomPopup = false;
static bool _ZoomHeldValid = false;		// _ZoomTarget holds a finished zoomed frame with no pop-up in it.
static bool _ZoomPopupLogged = false;
static bool _ZoomPopupFailed = false;
static bgfx::FrameBufferHandle _ZoomPopupTarget = BGFX_INVALID_HANDLE;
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

// The playable area's edge box in frame pixels (Backend_Set_Map_Clip). The light, glow and particle passes
// of the GPU world view are drawn inside it only.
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


// The whole edge box in frame pixels, not cut to the view (Backend_Set_Map_Edge): the map mask fades the world to black towards its sides.
static bool _MapEdgeOn = false;
static int _MapEdge[4] = { 0, 0, 0, 0 };


void Backend_Set_Map_Edge(bool on, int x, int y, int width, int height)
{
	_MapEdgeOn = on;
	_MapEdge[0] = x;
	_MapEdge[1] = y;
	_MapEdge[2] = x + std::max(width, 0);
	_MapEdge[3] = y + std::max(height, 0);
}


// Cuts the pieces to the map clip in place and returns how many remain (0 when none is left).
template<class Piece>
static int Clip_Pieces_To_Map(Piece * pieces, int count)
{
	if (!_MapClipOn) {
		return(count);
	}
	int kept = 0;
	for (int i = 0; i < count; i++) {
		Piece p = pieces[i];
		p.X0 = std::max(p.X0, _MapClip[0]);
		p.Y0 = std::max(p.Y0, _MapClip[1]);
		p.X1 = std::min(p.X1, _MapClip[2]);
		p.Y1 = std::min(p.Y1, _MapClip[3]);
		if (p.X1 > p.X0 && p.Y1 > p.Y0) {
			pieces[kept++] = p;
		}
	}
	return(kept);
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
			if (code == bgfx::Fatal::DebugCheck) {
				DebugString("Renderer check failed at %s(%u): %s\n",
							filepath != NULL ? filepath : "", (unsigned)line, str != NULL ? str : "");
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
		virtual uint32_t cacheReadSize(uint64_t) override { return(0); }
		virtual bool cacheRead(uint64_t, void *, uint32_t) override { return(false); }
		virtual void cacheWrite(uint64_t, const void *, uint32_t) override {}
		virtual void screenShot(const char * filepath, uint32_t width, uint32_t height, uint32_t pitch, bgfx::TextureFormat::Enum format, const void * data, uint32_t size, bool yflip) override;
		virtual void captureBegin(uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum, bool) override {}
		virtual void captureEnd(void) override {}
		virtual void captureFrame(const void *, uint32_t) override {}
};

static BackendCallback _Callback;


struct ScreenshotCropType
{
	int X;
	int Y;
	int Width;
	int Height;
	int FrameWidth;
	int FrameHeight;
};

// Bench only: screenshots are written at the backbuffer's full size instead of halved.
static bool _ShotFull = false;

void Backend_Set_Screenshot_Full(bool full)
{
	_ShotFull = full;
}

// Requests wait here in order for the callback, which runs on the render thread when there is one.
static FrameTicket::RequestQueue<ScreenshotCropType> _Screenshots;


void BackendCallback::screenShot(const char * filepath, uint32_t width, uint32_t height, uint32_t pitch, bgfx::TextureFormat::Enum format, const void * data, uint32_t, bool yflip)
{
	// Every request is answered, however the callback ends, so Backend_Wait_Screenshots is released.
	ScreenshotCropType crop = {};
	_Screenshots.Take(crop);
	struct Done { ~Done(void) { _Screenshots.Finish(); } } done;

	if (filepath == NULL || data == NULL || width == 0 || height == 0) {
		return;
	}

	bool bgra = (format == bgfx::TextureFormat::BGRA8);
	if (!bgra && format != bgfx::TextureFormat::RGBA8) {
		DebugString("Screenshot skipped: unsupported backbuffer format %d\n", (int)format);
		return;
	}

	if (crop.FrameWidth <= 0 || crop.FrameHeight <= 0 || crop.Width <= 0 || crop.Height <= 0) {
		crop = {0, 0, (int)width, (int)height, (int)width, (int)height};
	}

	float scalex = (float)width / crop.FrameWidth;
	float scaley = (float)height / crop.FrameHeight;
	int left = std::clamp((int)(crop.X * scalex), 0, (int)width - 2);
	int top = std::clamp((int)(crop.Y * scaley), 0, (int)height - 2);
	int cropwidth = std::clamp((int)(crop.Width * scalex), 2, (int)width - left);
	int cropheight = std::clamp((int)(crop.Height * scaley), 2, (int)height - top);

	int const step = _ShotFull ? 1 : 2;
	int outwidth = cropwidth / step;
	int outheight = cropheight / step;
	int outpitch = (outwidth * 3 + 3) & ~3;

	// A .JPG request is compressed; any other name keeps the plain bitmap.
	size_t const length = strlen(filepath);
	bool const jpeg = length > 4 && _stricmp(filepath + length - 4, ".JPG") == 0;

	// Rows are 24-bit BGR, top-down, with each row padded to four bytes.
	std::vector<uint8_t> image((size_t)outpitch * outheight, 0);

	uint8_t const * pixels = (uint8_t const *)data;
	int red = bgra ? 2 : 0;
	int blue = bgra ? 0 : 2;

	for (int y = 0; y < outheight; y++) {
		uint8_t * row = image.data() + (size_t)y * outpitch;
		for (int x = 0; x < outwidth; x++) {
			int sum[3] = {0, 0, 0};
			for (int sy = 0; sy < step; sy++) {
				int sourcey = top + y * step + sy;
				if (yflip) sourcey = (int)height - 1 - sourcey;
				uint8_t const * source = pixels + (size_t)sourcey * pitch + (size_t)(left + x * step) * 4;
				for (int sx = 0; sx < step; sx++) {
					sum[0] += source[sx * 4 + blue];
					sum[1] += source[sx * 4 + 1];
					sum[2] += source[sx * 4 + red];
				}
			}
			row[x * 3 + 0] = (uint8_t)(sum[0] / (step * step));
			row[x * 3 + 1] = (uint8_t)(sum[1] / (step * step));
			row[x * 3 + 2] = (uint8_t)(sum[2] / (step * step));
		}
	}

	if (jpeg) {
		Image_Write_Jpeg(filepath, outwidth, outheight, image.data(), outpitch, 88);
	} else if (FILE * file = fopen(filepath, "wb")) {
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
		fwrite(header, sizeof(header), 1, file);
		fwrite(image.data(), image.size(), 1, file);
		fclose(file);
	}
}


void Backend_Request_Screenshot(char const * path, int x, int y, int width, int height, int framewidth, int frameheight)
{
	if (path == NULL) {
		return;
	}

	API_THREAD_ASSERT("Backend_Request_Screenshot");
	_Screenshots.Push({x, y, width, height, framewidth, frameheight});
	bgfx::requestScreenShot(BGFX_INVALID_HANDLE, path);
}


bool Backend_Wait_Screenshots(int timeout_ms)
{
	return(_Screenshots.Wait_Idle(std::chrono::milliseconds(timeout_ms)));
}


// bgfx contains cache-line-aligned render records but requests their backing arrays with
// the allocator's default alignment. The Win32 CRT only guarantees eight-byte alignment,
// which is insufficient when clang-cl copies those records with aligned SSE instructions.
class BackendAllocator : public bx::AllocatorI
{
	public:
		virtual ~BackendAllocator(void) override {}

		virtual void * realloc(void * ptr, size_t size, size_t alignment, const char *, uint32_t) override
		{
			if (size == 0) {
				_aligned_free(ptr);
				return(NULL);
			}

			const size_t cachelinealignment = BX_CACHE_LINE_SIZE;
			alignment = std::max(alignment, cachelinealignment);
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
static bool Submit_Sharp(bgfx::ViewId view, float const * sharpparams, float const * clamp)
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
	float const none[4] = { 0.0f, 0.0f, 0.0f, 0.0f };	// z <= x: no clamp.
	bgfx::setUniform(_SharpUniform, sharpparams);
	bgfx::setUniform(_SharpClampUniform, clamp != nullptr ? clamp : none);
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

	// Soft contrast: a wide ramp and a floor of 20% transmission, so even the densest cloud is a
	// gentle shading once the (already low) strength is applied.
	const bgfx::Memory * mem = bgfx::alloc(CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE * 4);
	for (int i = 0; i < CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE; i++) {
		float n = (float)CloudNoise256[i] / 255.0f;
		float t = (n - 0.30f) / (0.90f - 0.30f);
		t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
		t = t * t * (3.0f - 2.0f * t);
		unsigned int v = (unsigned int)((1.0f - 0.80f * t) * 255.0f + 0.5f);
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
/// transmission from the same tileable noise, cut at a coverage so most of the ground is open
/// and separate soft-edged patches remain. The thresholds are taken from the noise's own
/// distribution: the brightest _CloudFairCore share of texels is fully under a patch, the
/// brightest _CloudFairEdge share is touched by its soft edge (smoothstep between the two).
/// White = open sky; the strength (vertex alpha) sets how dark a patch's core is.
/// </summary>
static bool Ensure_Fair_Cloud_Texture(void)
{
	if (bgfx::isValid(_CloudFairTexture)) {
		return(true);
	}
	if (_CloudFairTextureFailed) {
		return(false);
	}
	int histogram[256] = {};
	int const total = CLOUD_NOISE_SIZE * CLOUD_NOISE_SIZE;
	for (int i = 0; i < total; i++) {
		histogram[CloudNoise256[i]]++;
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
		float const n = (float)CloudNoise256[i] / 255.0f;
		float t = (n - lo) / (hi - lo);
		t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
		t = t * t * (3.0f - 2.0f * t);
		unsigned int v = (unsigned int)((1.0f - t) * 255.0f + 0.5f);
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

	bgfx::setScissor((uint16_t)piece.X0, (uint16_t)piece.Y0, (uint16_t)(piece.X1 - piece.X0), (uint16_t)(piece.Y1 - piece.Y0));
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
			if (_DustBlizzard) {
				// White-out: two incommensurate drifting banks of blown snow to avoid visible tiling.
				const uint64_t whiteout = BGFX_STATE_WRITE_RGB
					| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);
				Submit_Overlay_Quad(view, _DustTexture, _DustUV,
					Pack_Colour(0.88f * _OverlayBrightness, 0.92f * _OverlayBrightness, 0.98f * _OverlayBrightness, (_DustLayer2Valid ? 0.20f : 0.34f) * d), whiteout, x0, y0, x1, y1, veil_piece);
				if (_DustLayer2Valid) {
					Submit_Overlay_Quad(view, _DustTexture, _DustUV2,
						Pack_Colour(0.90f * _OverlayBrightness, 0.94f * _OverlayBrightness, 0.99f * _OverlayBrightness, 0.17f * d), whiteout, x0, y0, x1, y1, veil_piece);
				}
				continue;
			}

			// Drifting sandy banks: two incommensurate layers lerp toward a dusty ochre without
			// repeating patterns, keeping total veil opacity capped so units stay readable.
			const uint64_t veil = BGFX_STATE_WRITE_RGB
				| BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);
			Submit_Overlay_Quad(view, _DustTexture, _DustUV,
				Pack_Colour(0.80f * _OverlayBrightness, 0.66f * _OverlayBrightness, 0.46f * _OverlayBrightness, (_DustLayer2Valid ? 0.16f : 0.28f) * d), veil, x0, y0, x1, y1, veil_piece);
			if (_DustLayer2Valid) {
				Submit_Overlay_Quad(view, _DustTexture, _DustUV2,
					Pack_Colour(0.83f * _OverlayBrightness, 0.69f * _OverlayBrightness, 0.49f * _OverlayBrightness, 0.14f * d), veil, x0, y0, x1, y1, veil_piece);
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
		bgfx::setScissor((uint16_t)piece.X0, (uint16_t)piece.Y0, (uint16_t)(piece.X1 - piece.X0), (uint16_t)(piece.Y1 - piece.Y0));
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


void Backend_Set_Shroud_Params(float const * params)
{
	for (int i = 0; i < 20; i++) {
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

static void Submit_Shroud_Overlay(bgfx::ViewId view, int destx, int desty, int destwidth, int destheight)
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
	static char const * const names[5] = { "u_shMask", "u_shEdge", "u_shBorder", "u_shRamp", "u_shApron" };
	for (int i = 0; i < 5; i++) {
		if (!bgfx::isValid(_ShroudUniforms[i])) {
			_ShroudUniforms[i] = bgfx::createUniform(names[i], bgfx::UniformType::Vec4);
		}
	}
	if (!bgfx::isValid(_ShroudUniforms[5])) {
		_ShroudUniforms[5] = bgfx::createUniform("s_mask", bgfx::UniformType::Sampler);
	}
	auto Set_Shroud_Uniforms = [&]() {
		for (int i = 0; i < 5; i++) {
			bgfx::setUniform(_ShroudUniforms[i], &_ShroudParams[i * 4]);
		}
		// The real mask again on stage 1: the far apron reads the coverage at the nearest edge cell from it.
		bgfx::setTexture(1, _ShroudUniforms[5], _ShroudTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	};

	const float sx = (float)destwidth / (float)_FrameWidth;
	const float sy = (float)destheight / (float)_FrameHeight;
	const float x0 = (float)destx + (float)_ShroudX * sx;
	const float y0 = (float)desty + (float)_ShroudY * sy;
	const float x1 = (float)destx + (float)(_ShroudX + _ShroudW) * sx;
	const float y1 = (float)desty + (float)(_ShroudY + _ShroudH) * sy;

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
	OverlayPiece pieces[MAX_OVERLAY_PIECES];
	const int piece_count = Overlay_Pieces(x0, y0, x1, y1, destx, desty, sx, sy, pieces);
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
			bgfx::setScissor((uint16_t)piece.X0, (uint16_t)piece.Y0, (uint16_t)(piece.X1 - piece.X0), (uint16_t)(piece.Y1 - piece.Y0));
			bgfx::setVertexBuffer(0, &buffer);
			bgfx::setTexture(0, _TextureSampler, _ShroudTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);	// Bilinear; fs_shroud.sc reconstructs it as a cubic B-spline.
			bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_SRC_ALPHA));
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
				bgfx::setScissor((uint16_t)piece.X0, (uint16_t)piece.Y0, (uint16_t)(piece.X1 - piece.X0), (uint16_t)(piece.Y1 - piece.Y0));
				bgfx::setVertexBuffer(0, &buffer);
				bgfx::setTexture(0, _TextureSampler, _ShroudTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
				bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_SRC_ALPHA));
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
			float outer_params[20];
			memcpy(outer_params, _ShroudParams, sizeof(outer_params));
			outer_params[0] = (float)(CLOUD_NOISE_SIZE * sub);
			outer_params[1] = (float)CLOUD_NOISE_SIZE;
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
					bgfx::setScissor((uint16_t)piece.X0, (uint16_t)piece.Y0, (uint16_t)(piece.X1 - piece.X0), (uint16_t)(piece.Y1 - piece.Y0));
					bgfx::setVertexBuffer(0, &buffer);
					bgfx::setTexture(0, _TextureSampler, _ShroudNoiseTexture, BGFX_SAMPLER_NONE);	// Wraps.
					bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_SRC_ALPHA));
					for (int i = 0; i < 5; i++) {
						bgfx::setUniform(_ShroudUniforms[i], &outer_params[i * 4]);
					}
					bgfx::setTexture(1, _ShroudUniforms[5], _ShroudTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
					bgfx::submit(view, mask_program);
				}
			}
		}
	}
}


static void Set_View_Transform(bgfx::ViewId view, int width, int height);


void Backend_Set_Gpu_World_Rect(int x, int y, int width, int height)
{
	_WorldX = x;
	_WorldY = y;
	_WorldW = width;
	_WorldH = height;
	_WorldFreshPresents = 3;
}


void Backend_Set_World_Overlay(bool keyed, unsigned int key565)
{
	_WorldOverlayKeyed = keyed;
	_WorldOverlayKey = key565;
}


/// <summary>
/// GPU world view (Stage 5, first slice): draws the GPU world target 1:1 into RT_SCENE over the
/// tactical rectangle, replacing the CPU composite there. Its own view runs after the scene
/// upload and the world passes and before the post, light, cloud and shroud views, so those
/// still land on top. The sidebar, the tab strip and everything else outside the rectangle stay
/// the CPU frame, and the overlay exclusions (dialogs, shell screens) are cut out of it, so no
/// menu is covered. Nothing is drawn, and the frame is exactly the CPU one, when the view is off,
/// the world target holds no finished frame of the rectangle's size, the rectangle lapsed (the
/// tactical view is no longer being drawn) or a shell backdrop dims the battlefield.
/// World_View_Pieces decides that once per present (it counts the rectangle's freshness down)
/// and returns the frame pieces the world target will cover, 0 when it is not drawn; the
/// submit uses the same pieces to leave those parts out of the frame upload.
/// </summary>
static int World_View_Pieces(OverlayPiece * pieces)
{
#if OPENTS_GPU_TERRAIN
	if (!_WorldHeld) {
		if (_WorldFreshPresents <= 0) {
			return(0);
		}
		_WorldFreshPresents--;
	}
	/*
	 * A keyed composite (slice 2) has no CPU picture of the battlefield to fall back on, so while
	 * a shell backdrop dims it the world is still drawn, scaled by the brightness.
	 */
	if ((_OverlayBrightness < 0.999f && !_WorldOverlayKeyed) || _OverlayBrightness <= 0.001f || !bgfx::isValid(_SceneTarget)) {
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
	return(0);
#endif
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

	bgfx::setViewFrameBuffer(view, _SceneTarget);
	bgfx::setViewClear(view, BGFX_CLEAR_NONE);
	Set_View_Transform(view, _FrameWidth, _FrameHeight);
	bgfx::setViewMode(view, bgfx::ViewMode::Sequential);

	bgfx::TextureHandle const world = { tex_idx };
	bool const flipv = bgfx::getCaps()->originBottomLeft;
	bool const dimmed = _OverlayBrightness < 0.999f;	// Only reached keyed (World_View_Pieces).
	uint32_t const level = uint32_t(std::clamp(_OverlayBrightness, 0.0f, 1.0f) * 255.0f + 0.5f);
	uint32_t const factor = (level << 24) | (level << 16) | (level << 8) | 0xFFu;
	uint64_t const state = dimmed
		? (BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_FACTOR, BGFX_STATE_BLEND_ZERO))
		: BGFX_STATE_WRITE_RGB;
	for (int pi = 0; pi < piece_count; pi++) {
		OverlayPiece const & piece = pieces[pi];
		bgfx::setScissor((uint16_t)piece.X0, (uint16_t)piece.Y0, (uint16_t)(piece.X1 - piece.X0), (uint16_t)(piece.Y1 - piece.Y0));
		Submit_Quad(view, world, (float)_WorldX, (float)_WorldY, (float)_WorldW, (float)_WorldH,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT, flipv, state, dimmed ? factor : 0);
	}

	// The interface goes on later, after the weather (Submit_World_Interface).
#else
	(void)view;
	(void)pieces;
	(void)piece_count;
#endif
}


/// <summary>
/// GPU world view: the lights, the soft shroud and then the interface over the world, after
/// every weather operation and the glows (weather_audit.md section 9). The interface sprite layer
/// (health bars, pips, selection brackets, talk bubbles, insignia, waypoint cursors: gpusprite's
/// records made inside interface scopes, premultiplied over), then, while the composite holds
/// only the overlay set (slice 2), the GPU overlay primitives (order lines, laser beams,
/// translucent fills) and the composite without its key pixels (text, markers, rubber band,
/// pip fills). Same pieces as the world.
/// </summary>
/// <summary>
/// The map ends on the straight edge box (Backend_Set_Map_Clip): whatever any world pass drew past it is painted black,
/// objects lit per object excepted (fs_mapmask.sc). Pieces are the world view's pieces.
/// </summary>
static void Submit_Map_Mask(bgfx::ViewId view, OverlayPiece const * pieces, int piece_count)
{
#if OPENTS_GPU_TERRAIN
	if (!_MapClipOn || piece_count <= 0 || _WorldW <= 0 || _WorldH <= 0 || !GpuPost_Map_Mask_Available()) {
		return;
	}
	uint16_t world_idx = bgfx::kInvalidHandle;
	int tex_w = 0;
	int tex_h = 0;
	if (!GpuTerrain_Get_World_Texture(&world_idx, &tex_w, &tex_h) || tex_w != _WorldW || tex_h != _WorldH) {
		return;
	}
	int const wx0 = _WorldX;
	int const wy0 = _WorldY;
	int const wx1 = _WorldX + _WorldW;
	int const wy1 = _WorldY + _WorldH;
	int const bx0 = std::clamp(_MapClip[0], wx0, wx1);
	int const bx1 = std::clamp(std::max(_MapClip[2], bx0), wx0, wx1);
	int const by0 = std::clamp(_MapClip[1], wy0, wy1);
	int const by1 = std::clamp(std::max(_MapClip[3], by0), wy0, wy1);
	GpuPostRect slabs[4];
	int count = 0;
	if (bx1 <= bx0 || by1 <= by0) {
		slabs[count++] = { wx0, wy0, wx1, wy1 };
	} else {
		slabs[count++] = { wx0, wy0, bx0, wy1 };
		slabs[count++] = { bx1, wy0, wx1, wy1 };
		slabs[count++] = { bx0, wy0, bx1, by0 };
		slabs[count++] = { bx0, by1, bx1, wy1 };
	}
	GpuPostRect mask_pieces[MAX_OVERLAY_PIECES];
	for (int pi = 0; pi < piece_count; pi++) {
		mask_pieces[pi] = { pieces[pi].X0, pieces[pi].Y0, pieces[pi].X1, pieces[pi].Y1 };
	}
	GpuPostRect const inside = { bx0, by0, bx1, by1 };
	GpuPostRect const edge = { _MapEdge[0], _MapEdge[1], _MapEdge[2], _MapEdge[3] };
	bool const fade = _MapEdgeOn && bx1 > bx0 && by1 > by0 && edge.X1 > edge.X0 && edge.Y1 > edge.Y0;
	GpuPost_Submit_Map_Mask(view, world_idx, _WorldX, _WorldY, _WorldW, _WorldH, bgfx::getCaps()->originBottomLeft, slabs, count, mask_pieces, piece_count, fade ? &inside : nullptr, fade ? &edge : nullptr);
#else
	(void)view;
	(void)pieces;
	(void)piece_count;
#endif
}


static void Submit_World_Interface(bgfx::ViewId view, OverlayPiece const * pieces, int piece_count)
{
#if OPENTS_GPU_TERRAIN
	if (piece_count <= 0) {
		return;
	}
	bool const dimmed = _OverlayBrightness < 0.999f;

	// Tracers and projectile glows: light, so after every weather operation and under the
	// interface sprite layer (no grade, cloud, dust or flash reaches them).
	{
		GpuPostRect light_pieces[MAX_OVERLAY_PIECES];
		for (int pi = 0; pi < piece_count; pi++) {
			light_pieces[pi] = { pieces[pi].X0, pieces[pi].Y0, pieces[pi].X1, pieces[pi].Y1 };
		}
		int const light_count = Clip_Pieces_To_Map(light_pieces, piece_count);
		// The light pass's FLASH list (gpulight.h: muzzle flashes, explosions, laser ends, sonic
		// waves, firestorm and laser fence glows), where the transient glows were drawn: after the
		// weather and the haze, ungraded, under the tracers, the shroud and the interface. With
		// the simulated HDR (energy and bloom submitted this present) its resolve goes here; else
		// the screen blend as before. Under a dimming shell backdrop both are dimmed with the world.
		float const brightness = std::clamp(_OverlayBrightness, 0.0f, 1.0f);
		uint16_t depth_idx = bgfx::kInvalidHandle;
		uint16_t world_idx = bgfx::kInvalidHandle;
		bool const resolved = light_count > 0 && bgfx::isValid(_SceneTarget)
			&& GpuLight_Submit_Hdr_Resolve(view, bgfx::getTexture(_SceneTarget).idx, _WorldX, _WorldY, light_pieces, light_count, brightness);
		if (light_count > 0 && !resolved && GpuTerrain_Get_World_Depth(&depth_idx) && GpuTerrain_Get_World_Texture(&world_idx, nullptr, nullptr)) {
			GpuLight_Submit(GPU_LIGHT_FLASH, view, _WorldX, _WorldY, depth_idx, world_idx, light_pieces, light_count, brightness);
		}
		if (light_count > 0) {
			GpuPost_Submit_Light_Fx(view, _WorldX, _WorldY, light_pieces, light_count);
		}
	}

	/*
	 * The soft shroud goes on here: over the world, its weather and its lights, and under every
	 * interface layer below, so the shroud never covers the interface (the placement grid, health
	 * bars, order lines, messages, the HUD's readouts). Drawn once per present; the caller does
	 * not draw it again on this path.
	 */
	Submit_Shroud_Overlay(view, 0, 0, _FrameWidth, _FrameHeight);
	Submit_Map_Mask(view, pieces, piece_count);

	uint16_t ui_idx = bgfx::kInvalidHandle;
	int ui_w = 0;
	int ui_h = 0;
	if (GpuSprite_Get_Ui_Texture(&ui_idx, &ui_w, &ui_h) && ui_w == _WorldW && ui_h == _WorldH) {
		bgfx::TextureHandle const ui = { ui_idx };
		bool const flipv = bgfx::getCaps()->originBottomLeft;
		uint32_t const level = uint32_t(std::clamp(_OverlayBrightness, 0.0f, 1.0f) * 255.0f + 0.5f);
		uint32_t const factor = (level << 24) | (level << 16) | (level << 8) | 0xFFu;
		uint64_t const state = dimmed
			? (BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_FACTOR, BGFX_STATE_BLEND_INV_SRC_ALPHA))
			: (BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
		for (int pi = 0; pi < piece_count; pi++) {
			OverlayPiece const & piece = pieces[pi];
			bgfx::setScissor((uint16_t)piece.X0, (uint16_t)piece.Y0, (uint16_t)(piece.X1 - piece.X0), (uint16_t)(piece.Y1 - piece.Y0));
			Submit_Quad(view, ui, (float)_WorldX, (float)_WorldY, (float)_WorldW, (float)_WorldH,
				BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT, flipv, state, dimmed ? factor : 0);
		}
	}

	if (_WorldOverlayKeyed) {
		GpuPostRect post_pieces[MAX_OVERLAY_PIECES];
		for (int pi = 0; pi < piece_count; pi++) {
			post_pieces[pi] = { pieces[pi].X0, pieces[pi].Y0, pieces[pi].X1, pieces[pi].Y1 };
		}
		GpuPost_Submit_Overlay(view, _WorldX, _WorldY, _FrameTexture.idx, _FrameWidth, _FrameHeight,
			_WorldX, _WorldY, _WorldW, _WorldH, _WorldOverlayKey, dimmed, post_pieces, piece_count);
	}
#else
	(void)view;
	(void)pieces;
	(void)piece_count;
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
			int const * r = &rects[order[(size_t)j] * 4];
			/*
			 * Later tile rows join this update while it stays under UI_MASK_MERGE_PIXELS: every
			 * texture update costs a new upload buffer and two transitions in bgfx's D3D12 backend
			 * (about 0.2 ms of submit each, dx12_gpu_plan.md section 12), far more than the zeros
			 * sent between the rows. Restores are drawn per tile (_UiMaskRects), so the zeros are
			 * never read.
			 */
			if (r[1] != band_y) {
				int64_t const grown = int64_t(std::max(x1, r[0] + r[2]) - std::min(x0, r[0])) * int64_t(std::max(band_bottom, r[1] + r[3]) - band_y);
				if (grown > UI_MASK_MERGE_PIXELS) {
					break;
				}
			}
			x0 = std::min(x0, r[0]);
			x1 = std::max(x1, r[0] + r[2]);
			band_bottom = std::max(band_bottom, r[1] + r[3]);
			j++;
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
}


void Backend_Set_Tactical_Zoom_Popup(bool popup)
{
	_ZoomPopup = popup;
}


void Backend_Forget_Tactical_Zoom(void)
{
	_ZoomHeldValid = false;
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
	int i = 0;
	while (i < count) {
		int const band_y = rects[order[(size_t)i] * 4 + 1];
		int j = i;
		int x0 = 0x7FFFFFFF;
		int x1 = -1;
		int band_bottom = band_y;
		while (j < count) {
			int const * r = &rects[order[(size_t)j] * 4];
			if (r[1] != band_y) {
				int64_t const grown = int64_t(std::max(x1, r[0] + r[2]) - std::min(x0, r[0])) * int64_t(std::max(band_bottom, r[1] + r[3]) - band_y);
				if (grown > SCREEN_UI_MERGE_PIXELS) {
					break;
				}
			}
			x0 = std::min(x0, r[0]);
			x1 = std::max(x1, r[0] + r[2]);
			band_bottom = std::max(band_bottom, r[1] + r[3]);
			j++;
		}
		x0 = std::max(x0, 0);
		x1 = std::min(x1, _FrameWidth);
		int const y0 = std::max(band_y, 0);
		int const y1 = std::min(band_bottom, _FrameHeight);
		if (x1 > x0 && y1 > y0) {
			int const w = x1 - x0;
			int const h = y1 - y0;
			size_t const bytes = (size_t)w * (size_t)h * 4u;
			staging.assign(bytes, 0);
			for (int k = i; k < j; k++) {
				int const t = order[(size_t)k];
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
			 * Updates within one call never overlap (each band holds its own tile rows), so a region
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
		i = j;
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


static void Destroy_Zoom_Target(void)
{
	if (bgfx::isValid(_ZoomTarget)) {
		bgfx::destroy(_ZoomTarget);
		_ZoomTarget = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_ZoomPopupTarget)) {
		bgfx::destroy(_ZoomPopupTarget);
		_ZoomPopupTarget = BGFX_INVALID_HANDLE;
	}
	_ZoomTargetW = 0;
	_ZoomTargetH = 0;
	_ZoomHeldValid = false;
	_ZoomPopupFailed = false;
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
	_ZoomTarget = bgfx::createFrameBuffer((uint16_t)width, (uint16_t)height, bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
	if (!bgfx::isValid(_ZoomTarget)) {
		DebugString("Zoom target creation failed for %dx%d BGRA8\n", width, height);
		return(false);
	}
	_ZoomTargetW = width;
	_ZoomTargetH = height;
	return(true);
}


static bool Ensure_Zoom_Popup_Target(void)
{
	if (bgfx::isValid(_ZoomPopupTarget)) {
		return(true);
	}
	if (_ZoomPopupFailed) {
		return(false);
	}
	_ZoomPopupTarget = bgfx::createFrameBuffer((uint16_t)_ZoomTargetW, (uint16_t)_ZoomTargetH, bgfx::TextureFormat::BGRA8,
		BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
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
	float const * sharpparams = nullptr, float const * sharpclamp = nullptr)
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
	if (sharpparams != nullptr && Submit_Sharp(view, sharpparams, sharpclamp)) {
		return;
	}
	bgfx::submit(view, _Program);
}


/// <summary>
/// Camera zoom: puts the frame's own pixels back over the pop-up rectangles (the overlay
/// exclusions), at native size, as the last draw of the zoom view.
/// </summary>
static void Submit_Zoom_Exclusions(float fw, float fh)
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
		Submit_Region_Quad(VIEW_ZOOM, _FrameTexture, (float)x0, (float)y0, (float)x1, (float)y1,
			(float)x0 / fw, (float)y0 / fh, (float)x1 / fw, (float)y1 / fh, point, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
	}
}


/// <summary>
/// Camera zoom with a dialog or shell screen up. The scene still holds the pop-up, and part of it
/// lies in the shown part of the view, so magnifying the scene would show it a second time,
/// enlarged. Instead the battlefield is the last zoomed frame presented without a pop-up
/// (_ZoomTarget), dimmed as the pop-up's backdrop dims it, and the pop-up rectangles go back on
/// from the frame at native size. Outside the tactical area the scene is copied unchanged. With
/// no held frame the battlefield is black.
/// </summary>
/// <returns>The pop-up target's texture, or an invalid handle to present the scene unzoomed.</returns>
static bgfx::TextureHandle Submit_Tactical_Zoom_Popup(bgfx::TextureHandle scene)
{
	bgfx::TextureHandle const none = BGFX_INVALID_HANDLE;
	// A pop-up with no rectangle known is shown as drawn, unzoomed, so it can never be hidden.
	if (_ExclusionCount <= 0 || !Ensure_Zoom_Popup_Target()) {
		return(none);
	}
	if (!_ZoomPopupLogged) {
		_ZoomPopupLogged = true;
		DebugString("Zoom: pop-up over the zoomed view, %d rectangles, battlefield %s\n", _ExclusionCount, _ZoomHeldValid ? "held" : "black");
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
		float const brightness = _ZoomHeldValid ? std::clamp(_OverlayBrightness, 0.0f, 1.0f) : 0.0f;
		uint32_t const level = uint32_t(brightness * 255.0f + 0.5f);
		uint32_t const factor = (level << 24) | (level << 16) | (level << 8) | 0xFFu;
		bool const plain = level >= 255u;
		uint64_t const state = plain
			? (BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A)
			: (BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_FACTOR, BGFX_STATE_BLEND_ZERO));
		bgfx::TextureHandle const held = _ZoomHeldValid ? bgfx::getTexture(_ZoomTarget) : scene;
		bgfx::setScissor((uint16_t)x0, (uint16_t)y0, (uint16_t)(x1 - x0), (uint16_t)(y1 - y0));
		Submit_Quad(VIEW_ZOOM, held, 0.0f, 0.0f, fw, fh, point, flipv, state, plain ? 0u : factor);
	}

	Submit_Zoom_Exclusions(fw, fh);
	return(bgfx::getTexture(_ZoomPopupTarget));
}


/// <summary>
/// Camera zoom, the last step of the scene: the scene is copied into the zoom target, the shown
/// part of the tactical view the game drew is magnified over the whole
/// tactical area (point sampled at a whole factor, sharp bilinear between), and then the screen
/// interface and any dialog over the battlefield go back on at native size. Every weather, light
/// and shroud pass has already landed in the scene inside the source rectangle, so they magnify
/// with the battlefield they belong to. With a pop-up up, see Submit_Tactical_Zoom_Popup.
/// </summary>
/// <returns>The zoom target's texture, or an invalid handle when nothing was zoomed.</returns>
static bgfx::TextureHandle Submit_Tactical_Zoom(bgfx::TextureHandle scene)
{
	bgfx::TextureHandle const none = BGFX_INVALID_HANDLE;
	if (!_ZoomOn) {
		// A present with no pop-up and no zoom: the held zoomed frame is no longer what the player saw last.
		if (!_ZoomPopup) {
			_ZoomHeldValid = false;
		}
		return(none);
	}
	if (!Ensure_Zoom_Target(_FrameWidth, _FrameHeight)) {
		return(none);
	}
	if (_ZoomPopup) {
		return(Submit_Tactical_Zoom_Popup(scene));
	}
	_ZoomPopupLogged = false;
	float const fw = (float)_FrameWidth;
	float const fh = (float)_FrameHeight;
	unsigned int const point = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT;
	bool const flipv = bgfx::getCaps()->originBottomLeft;	// The scene is a render target.

	bgfx::setViewFrameBuffer(VIEW_ZOOM, _ZoomTarget);
	bgfx::setViewRect(VIEW_ZOOM, 0, 0, uint16_t(_FrameWidth), uint16_t(_FrameHeight));
	bgfx::setViewClear(VIEW_ZOOM, BGFX_CLEAR_NONE);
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
	 * A whole factor on whole source pixels stays point sampled, square pixels as before. Any other
	 * step of the camera zoom goes through the sharp bilinear filter: each source pixel stays flat
	 * with a blend band one screen pixel wide, and the taps are kept to the source pixels the shown
	 * part touches, so nothing beside the view bleeds in at its edges.
	 */
	float const zx = (float)_ZoomDst[2] / _ZoomSrc[2];
	float const zy = (float)_ZoomDst[3] / _ZoomSrc[3];
	auto const whole = [](float value) { return(std::fabs(value - std::round(value)) < 0.001f); };
	bool const exact = whole(zx) && whole(zy) && whole(_ZoomSrc[0]) && whole(_ZoomSrc[1]);
	bool const sharp = !exact && GpuPost_Get_Present_Sharp_Program(nullptr);
	float const sharp_params[4] = { fw, fh, zx, zy };
	float const left = std::floor(_ZoomSrc[0]) + 0.5f;
	float const right = std::ceil(_ZoomSrc[0] + _ZoomSrc[2] - 0.001f) - 0.5f;
	float const top = std::floor(_ZoomSrc[1]) + 0.5f;
	float const bottom = std::ceil(_ZoomSrc[1] + _ZoomSrc[3] - 0.001f) - 0.5f;
	float const vtop = flipv ? 1.0f - top / fh : top / fh;
	float const vbottom = flipv ? 1.0f - bottom / fh : bottom / fh;
	float const sharp_clamp[4] = { left / fw, std::min(vtop, vbottom), std::max(left / fw, right / fw), std::max(vtop, vbottom) };
	unsigned int const bilinear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
	Submit_Region_Quad(VIEW_ZOOM, scene,
		(float)_ZoomDst[0], (float)_ZoomDst[1], (float)(_ZoomDst[0] + _ZoomDst[2]), (float)(_ZoomDst[1] + _ZoomDst[3]),
		u0, v0, u1, v1, sharp ? bilinear : point, BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A,
		sharp ? sharp_params : nullptr, sharp ? sharp_clamp : nullptr);

	if (bgfx::isValid(_ScreenUiTexture)) {
		for (GpuPostRect const & r : _ScreenUiRects) {
			Submit_Region_Quad(VIEW_ZOOM, _ScreenUiTexture, (float)r.X0, (float)r.Y0, (float)r.X1, (float)r.Y1,
				(float)r.X0 / fw, (float)r.Y0 / fh, (float)r.X1 / fw, (float)r.Y1 / fh,
				point, BGFX_STATE_WRITE_RGB | BGFX_STATE_BLEND_ALPHA);
		}
	}

	// Menus and dialogs painted over the battlefield are not part of it: they stay as drawn.
	Submit_Zoom_Exclusions(fw, fh);
	_ZoomHeldValid = true;

	return(bgfx::getTexture(_ZoomTarget));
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


static void Destroy_Scene_Target(void)
{
	if (bgfx::isValid(_SceneTarget)) {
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
bool Backend_Init(NativeWindow const & window, int drawablewidth, int drawableheight, BackendRenderer renderer, bool vsync)
{
	if (_Initialized) {
		return(true);
	}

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
	_ResetFlags = BGFX_RESET_FLIP_AFTER_RENDER | (vsync ? BGFX_RESET_VSYNC : BGFX_RESET_NONE);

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

	if (!bgfx::init(init)) {
		Stop_Render_Thread();
		return(false);
	}

	_VertexLayout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
		.end();

	bgfx::RendererType::Enum type = bgfx::getRendererType();
	bgfx::ShaderHandle vertexshader = bgfx::createEmbeddedShader(_EmbeddedShaders, type, "vs_ocornut_imgui");
	bgfx::ShaderHandle fragmentshader = bgfx::createEmbeddedShader(_EmbeddedShaders, type, "fs_ocornut_imgui");

	if (!bgfx::isValid(vertexshader) || !bgfx::isValid(fragmentshader)) {
		bgfx::shutdown();
		Stop_Render_Thread();
		return(false);
	}

	_Program = bgfx::createProgram(vertexshader, fragmentshader, true);
	_TextureSampler = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler);

	if (!bgfx::isValid(_Program) || !bgfx::isValid(_TextureSampler)) {
		bgfx::shutdown();
		Stop_Render_Thread();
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
	_FrameGraph.SetVisualMode(_VisualMode == VISUAL_MODE_MODERN_HD
		? opents::gfx::RenderVisualMode::ModernizedHdPbr
		: opents::gfx::RenderVisualMode::Classic1999Indexed);

#if OPENTS_GPU_TERRAIN
	// A pass that fails to start leaves the CPU terrain on screen as before.
	GpuTerrain_Init();
#endif

	GpuPost_Init();
	GpuLight_Init();
	GpuCompare_Init();

	if (bgfx::getCaps()->limits.maxViews > VIEW_MOVIE_READ && GpuMovie_Init()) {
		GpuMovie_Set_Views(VIEW_MOVIE, VIEW_MOVIE_READ);
	}

	_Initialized = true;
	_DeviceLostReported = false;
	DebugString("Renderer: %s thread\n", _RenderThreadOn ? "separate render" : "single (game)");
	if (_GpuProfilerEnabled || _StatsOverlay) {
		bgfx::setDebug((_GpuProfilerEnabled ? BGFX_DEBUG_PROFILER : BGFX_DEBUG_NONE) | (_StatsOverlay ? BGFX_DEBUG_STATS : BGFX_DEBUG_NONE));
	}
	return(true);
}


/// <summary>
/// Shuts the renderer down and releases everything it created.
/// </summary>
void Backend_Shutdown(void)
{
	if (!_Initialized) {
		return;
	}
	API_THREAD_ASSERT("Backend_Shutdown");

	Destroy_Prescale_Target();
	Destroy_Scene_Target();
	Destroy_Zoom_Target();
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

	GpuMovie_Shutdown();
	GpuCompare_Shutdown();
	GpuLight_Shutdown();
	GpuPost_Shutdown();
	_LastGpuTimeMs = 0.0;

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
	_CloudFreshPresents = 0;
	_CloudHeld = false;
	if (bgfx::isValid(_LightTexture)) {
		bgfx::destroy(_LightTexture);
		_LightTexture = BGFX_INVALID_HANDLE;
	}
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
	for (bgfx::UniformHandle & uniform : _ShroudUniforms) {
		if (bgfx::isValid(uniform)) {
			bgfx::destroy(uniform);
			uniform = BGFX_INVALID_HANDLE;
		}
	}
	if (bgfx::isValid(_SharpUniform)) {
		bgfx::destroy(_SharpUniform);
		_SharpUniform = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_SharpClampUniform)) {
		bgfx::destroy(_SharpClampUniform);
		_SharpClampUniform = BGFX_INVALID_HANDLE;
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

	// Runs the frames still in flight; a request still unanswered after it will never be answered.
	bgfx::shutdown();
	Stop_Render_Thread();
	if (_Screenshots.Pending() > 0) {
		DebugString("Renderer: %u screenshot request(s) never completed\n", _Screenshots.Pending());
	}
	_Screenshots.Clear();

	_FrameWidth = 0;
	_FrameHeight = 0;
	_Initialized = false;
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

	_FrameWidth = width;
	_FrameHeight = height;
	_LightHeld = false;
	_CloudHeld = false;
	_ShroudHeld = false;
	_LightFreshPresents = 0;
	_CloudFreshPresents = 0;
	_ShroudFreshPresents = 0;
	_WorldHeld = false;
	_WorldFreshPresents = 0;
	_WorldStale = false;	// A new texture: the caller uploads all of it.
	_PendingUploads.clear();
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

	unsigned int flags = BGFX_RESET_FLIP_AFTER_RENDER | (vsync ? BGFX_RESET_VSYNC : BGFX_RESET_NONE);
	if (flags == _ResetFlags) {
		return;
	}

	_ResetFlags = flags;
	if (_DrawableWidth > 0 && _DrawableHeight > 0) {
		bgfx::reset((uint32_t)_DrawableWidth, (uint32_t)_DrawableHeight, _ResetFlags);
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
	if (covered_count > 0 && (skipped || was_stale)) {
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


void Backend_Present(void const * pixels, int pitch, int destx, int desty, int destwidth, int destheight, BackendScaleMode mode)
{
	API_THREAD_ASSERT("Backend_Present");
	FrameProf::Scope prof_present(FrameProf::S_Present);
	if (!_Initialized || pixels == NULL || !bgfx::isValid(_FrameTexture)) {
		return;
	}

	Backend_Set_Frame_Source(0, 0, _FrameWidth, _FrameHeight, pixels, pitch);
	Backend_Update_Rect(0, 0, _FrameWidth, _FrameHeight, pixels, pitch);
	Backend_Submit_Present(destx, desty, destwidth, destheight, mode);
}


void Backend_Set_Visual_Mode(VisualMode mode)
{
	_VisualMode = mode;
	if (_FrameGraph.IsInitialized()) {
		_FrameGraph.SetVisualMode(mode == VISUAL_MODE_MODERN_HD
			? opents::gfx::RenderVisualMode::ModernizedHdPbr
			: opents::gfx::RenderVisualMode::Classic1999Indexed);
	}
}


VisualMode Backend_Get_Visual_Mode(void)
{
	return(_VisualMode);
}


void Backend_Toggle_Visual_Mode(void)
{
	Backend_Set_Visual_Mode(_VisualMode == VISUAL_MODE_CLASSIC_1999 ? VISUAL_MODE_MODERN_HD : VISUAL_MODE_CLASSIC_1999);
}


void Backend_Submit_Present(int destx, int desty, int destwidth, int destheight, BackendScaleMode mode)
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

	bool const use_scene = bgfx::isValid(_SceneTarget) || Ensure_Scene_Target(_FrameWidth, _FrameHeight);
	bgfx::TextureHandle source = _FrameTexture;
	bool source_is_rt = false;
	unsigned int samplerflags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;

#if OPENTS_GPU_TERRAIN
	/*
	 * The world passes are submitted first so the GPU world view below knows whether this
	 * present has a finished world frame. Views run in id order whatever the submit order, so
	 * this changes nothing for the shadow passes or their compare read-back.
	 */
	if (GpuTerrain_Is_Available()) {
		GpuSprite_Set_Ui_View(VIEW_UI_SPRITES);
		GpuSprite_Set_Material_View(VIEW_MATERIAL);
		GpuTerrain_Submit_Shadow(VIEW_LIGHT, VIEW_WORLD, VIEW_OBJECTS, VIEW_PRESENT);
		// GPU world view effects drawn over the sprites into the world target (smoke, dust,
		// sparks, flashes, rings, glow lines): nothing unless the sprite pass drew this present.
		GpuPost_Submit_World_Fx();
	}
#endif

	/*
	 * Whether the world target is drawn on this present, and over which pieces, is decided once
	 * here; the frame upload then leaves those pieces out (they are drawn over with RGB writes
	 * and no blending, so the CPU pixels under them are never seen). View off: no pieces, no
	 * held-back uploads, nothing stale, so this changes nothing.
	 */
	OverlayPiece world_pieces[MAX_OVERLAY_PIECES];
	int const world_piece_count = use_scene ? World_View_Pieces(world_pieces) : 0;
	// A keyed composite is drawn over the world, so nothing under the pieces may be left out.
	Flush_Frame_Uploads(world_pieces, _WorldOverlayKeyed ? 0 : world_piece_count);

	if (use_scene) {
		bgfx::setViewFrameBuffer(VIEW_SCENE_UPLOAD, _SceneTarget);
		bgfx::setViewRect(VIEW_SCENE_UPLOAD, 0, 0, uint16_t(_FrameWidth), uint16_t(_FrameHeight));
		bgfx::setViewClear(VIEW_SCENE_UPLOAD, BGFX_CLEAR_COLOR, 0x000000FF);
		Set_View_Transform(VIEW_SCENE_UPLOAD, _FrameWidth, _FrameHeight);
		Submit_Quad(VIEW_SCENE_UPLOAD, _FrameTexture, 0.0f, 0.0f, (float)_FrameWidth, (float)_FrameHeight,
			BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);

		// GPU world view: the world target replaces the CPU composite inside the tactical view.
		bgfx::setViewFrameBuffer(VIEW_WORLD_SHOW, _SceneTarget);
		bgfx::setViewClear(VIEW_WORLD_SHOW, BGFX_CLEAR_NONE);
		Set_View_Transform(VIEW_WORLD_SHOW, _FrameWidth, _FrameHeight);
		bgfx::setViewMode(VIEW_WORLD_SHOW, bgfx::ViewMode::Sequential);
		Submit_World_View(VIEW_WORLD_SHOW, world_pieces, world_piece_count);
#if OPENTS_GPU_TERRAIN
		{
			// GPU world view: sonic and laser waves and the optical camouflage, which read the
			// picture after the sprites, over the world and before the grade. Nothing without one.
			uint16_t depth_idx = bgfx::kInvalidHandle;
			GpuPostRect scene_pieces[MAX_OVERLAY_PIECES];
			int scene_piece_count = 0;
			if (world_piece_count > 0 && _OverlayBrightness >= 0.999f && GpuTerrain_Get_World_Depth(&depth_idx)) {
				for (int pi = 0; pi < world_piece_count; ++pi) {
					scene_pieces[pi] = { world_pieces[pi].X0, world_pieces[pi].Y0, world_pieces[pi].X1, world_pieces[pi].Y1 };
				}
				scene_piece_count = world_piece_count;
			}
			GpuPost_Fx_Scene_Map_Clip(_MapClipOn, _MapClip[0], _MapClip[1], _MapClip[2], _MapClip[3]);
			GpuPost_Submit_Scene_Fx(VIEW_WORLD_SHOW, _WorldX, _WorldY, depth_idx, scene_pieces, scene_piece_count);

			// The light pass's WORLD list (gpulight.h: structure lights and lamps, light tower pools,
			// head- and taillights, Tiberium) over the world, before the grade, so the grade, clouds
			// and dust shade it as they shaded the ground glows. Nothing without lights in view.
			// A shell backdrop dimming a keyed world (World_View_Pieces) keeps its lights, dimmed
			// with it (GpuLight_Submit's blend factor): dst + lit (b - dst).
			uint16_t world_idx = bgfx::kInvalidHandle;
			uint16_t light_depth_idx = bgfx::kInvalidHandle;
			if (world_piece_count > 0 && GpuTerrain_Get_World_Depth(&light_depth_idx) && GpuTerrain_Get_World_Texture(&world_idx, nullptr, nullptr)) {
				GpuPostRect light_pieces[MAX_OVERLAY_PIECES];
				for (int pi = 0; pi < world_piece_count; ++pi) {
					light_pieces[pi] = { world_pieces[pi].X0, world_pieces[pi].Y0, world_pieces[pi].X1, world_pieces[pi].Y1 };
				}
				int const lit_count = Clip_Pieces_To_Map(light_pieces, world_piece_count);
				// Rain puddles in craters (docs/gpu_water_stealth.md 3.7), under the lights that
				// reflect in them; nothing unless it is wet with a crater in view.
				if (lit_count > 0 && _OverlayBrightness >= 0.999f) {
					GpuTerrain_Submit_Water_Fx(0, VIEW_WORLD_SHOW, _WorldX, _WorldY, light_pieces, lit_count);
				}
				if (lit_count > 0) {
					GpuLight_Submit(GPU_LIGHT_WORLD, VIEW_WORLD_SHOW, _WorldX, _WorldY, light_depth_idx, world_idx, light_pieces, lit_count,
						std::clamp(_OverlayBrightness, 0.0f, 1.0f));
				}
				// Mist near water and waterfall plumes (3.8, 3.6), over the lit world, under the
				// grade, the soft shroud and the interface; nothing when there is none.
				if (lit_count > 0 && _OverlayBrightness >= 0.999f) {
					GpuTerrain_Submit_Water_Fx(1, VIEW_WORLD_SHOW, _WorldX, _WorldY, light_pieces, lit_count);
				}
			}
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
				GpuPost_Submit_Grade(VIEW_WORLD_SHOW, weather_pieces, weather_piece_count);
			}
		}
		Submit_Light_Overlay(VIEW_WORLD_SHOW, 0, 0, _FrameWidth, _FrameHeight);
		Submit_Cloud_Overlay(VIEW_WORLD_SHOW, 0, 0, _FrameWidth, _FrameHeight);
#if OPENTS_GPU_TERRAIN
		{
			// GPU world view shown: particles are tested per pixel against the world depth.
			uint16_t depth_idx = bgfx::kInvalidHandle;
			if (world_piece_count > 0 && GpuTerrain_Get_World_Depth(&depth_idx)) {
				GpuPost_Set_Weather_Depth(depth_idx, _WorldX, _WorldY, _WorldW, _WorldH);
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
			GpuPost_Submit_Weather(VIEW_WORLD_SHOW, particle_pieces, particle_count);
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
			GpuPost_Submit(VIEW_POST_HAZE, VIEW_POST, _SceneTarget.idx, _FrameWidth, _FrameHeight, post_count > 0 ? post_pieces : nullptr, post_count);
		} else {
			GpuPost_Submit(VIEW_POST_HAZE, VIEW_POST, _SceneTarget.idx, _FrameWidth, _FrameHeight, nullptr, 0);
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
				GpuLight_Submit_Hdr(VIEW_HDR_ENERGY, bloom_views, _WorldW, _WorldH, depth_idx, world_idx, hdr_pieces, hdr_count, _WorldX, _WorldY);
			} else {
				GpuLight_Submit_Hdr(VIEW_HDR_ENERGY, nullptr, 0, 0, bgfx::kInvalidHandle, bgfx::kInvalidHandle, nullptr, 0, 0, 0);	// Idle count only.
			}
		}
#endif

		bgfx::setViewFrameBuffer(VIEW_POST_OVERLAYS, _SceneTarget);
		bgfx::setViewRect(VIEW_POST_OVERLAYS, 0, 0, uint16_t(_FrameWidth), uint16_t(_FrameHeight));
		bgfx::setViewClear(VIEW_POST_OVERLAYS, BGFX_CLEAR_NONE);
		Set_View_Transform(VIEW_POST_OVERLAYS, _FrameWidth, _FrameHeight);
		bgfx::setViewMode(VIEW_POST_OVERLAYS, bgfx::ViewMode::Sequential);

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
		if (world_piece_count > 0) {
			Submit_World_Interface(VIEW_POST_OVERLAYS, world_pieces, world_piece_count);
		} else {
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

		source = bgfx::getTexture(_SceneTarget);
		source_is_rt = true;

		// Observer camera zoom: the finished scene, magnified, with the interface kept native.
		bgfx::TextureHandle const zoomed = Submit_Tactical_Zoom(source);
		if (bgfx::isValid(zoomed)) {
			source = zoomed;
		}
	}

	// PixelArt at a non-integer upscale: the frame goes straight to the window through the sharp
	// bilinear shader. Whole multiples stay point sampled, and nothing changes at 1:1.
	bool const upscaling = destwidth > _FrameWidth && destheight > _FrameHeight;
	bool const whole_multiple = upscaling && (destwidth % _FrameWidth) == 0 && (destheight % _FrameHeight) == 0;
	float sharp_params[4] = { (float)_FrameWidth, (float)_FrameHeight, (float)destwidth / (float)_FrameWidth, (float)destheight / (float)_FrameHeight };
	bool const use_sharp = mode == BACKEND_SCALE_PIXELART && upscaling && !whole_multiple && GpuPost_Get_Present_Sharp_Program(nullptr);

	if (_VisualMode == VISUAL_MODE_MODERN_HD) {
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
	} else {
		// VISUAL_MODE_CLASSIC_1999: Run standard retro pixel blit with exact 1999 palette/lighting response
		if (_FrameGraph.IsInitialized()) {
			_FrameGraph.BeginFrame();
			_FrameGraph.ExecutePass(opents::subsystems::FrameGraphPassId::GBuffer_Terrain);
			_FrameGraph.ExecutePass(opents::subsystems::FrameGraphPassId::GBuffer_Voxels);
			_FrameGraph.ExecutePass(opents::subsystems::FrameGraphPassId::GBuffer_Sprites);
			_FrameGraph.ExecutePass(opents::subsystems::FrameGraphPassId::Deferred_Lighting_Resolve);
			_FrameGraph.ExecutePass(opents::subsystems::FrameGraphPassId::HUD_Composite);
			_FrameGraph.EndFrame();
		}

		if (mode == BACKEND_SCALE_NEAREST) {
			samplerflags |= BGFX_SAMPLER_POINT;
		}

		// The pixel art filter keeps whole pixels whole. An exact multiple needs nothing but
		// point sampling; anything else is magnified to the next whole multiple with point
		// sampling and then shrunk to the window smoothly, which keeps edges sharp without
		// the uneven pixel sizes that point sampling alone would give.
		if (mode == BACKEND_SCALE_PIXELART && upscaling && !use_sharp) {
			if ((destwidth % _FrameWidth) == 0 && (destheight % _FrameHeight) == 0) {
				samplerflags |= BGFX_SAMPLER_POINT;
			} else {
				int scale = (destwidth + _FrameWidth - 1) / _FrameWidth;
				int scaley = (destheight + _FrameHeight - 1) / _FrameHeight;
				if (scaley > scale) {
					scale = scaley;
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
		}
	}

	// Clearing the whole window is what paints the bars beside a frame that does not
	// share the window's shape.
	bgfx::setViewFrameBuffer(VIEW_PRESENT, BGFX_INVALID_HANDLE);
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

	if (!use_scene) {
		Submit_Light_Overlay(VIEW_PRESENT, destx, desty, destwidth, destheight);	// Before the clouds, so they shade the glow too.
		Submit_Cloud_Overlay(VIEW_PRESENT, destx, desty, destwidth, destheight);
		Submit_Shroud_Overlay(VIEW_PRESENT, destx, desty, destwidth, destheight);	// After the clouds: the haze is not cloud-shaded.
	}

	prof_quads.Stop(FrameProf::S_Quad_Submit);
	// Logging only (gpu_frametime_investigation.md question 1): time spent in bgfx::frame().
	auto const frame_call_start = std::chrono::steady_clock::now();
	uint32_t const completed_frame = bgfx::frame();
	_FrameCallMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - frame_call_start).count();
	FrameProf::Add_Since(FrameProf::S_Bgfx_Frame, frame_call_start);
	if (_RenderThreadOn) {
		FrameProf::Add_Since(FrameProf::S_Api_Wait, frame_call_start);
		double cycle_ms = 0.0;
		unsigned cycles = 0;
		RenderThread::Take_Stats(&cycle_ms, &cycles);
		FrameProf::Add(FrameProf::S_Rt_Cycle, cycle_ms);
	}
	_FrameCallCount++;
	if (!_DeviceLostReported && bgfx::getRendererType() == bgfx::RendererType::Noop) {
		// bgfx swaps a removed device for its null renderer from inside the render thread's flip.
		_DeviceLostReported = true;
		DebugString("Renderer: the graphics device was lost; nothing more will be drawn\n");
	}
	GpuCompare_On_Frame_End(completed_frame);
	GpuMovie_On_Frame_End(completed_frame);
#if OPENTS_GPU_TERRAIN
	GpuTerrain_On_Frame_End(completed_frame);
#endif
	bgfx::Stats const * stats = bgfx::getStats();
	if (stats != nullptr && stats->gpuTimerFreq > 0 && stats->gpuTimeEnd >= stats->gpuTimeBegin) {
		_LastGpuTimeMs = static_cast<double>(stats->gpuTimeEnd - stats->gpuTimeBegin) * 1000.0 / static_cast<double>(stats->gpuTimerFreq);
	} else {
		_LastGpuTimeMs = 0.0;
	}
	if (stats != nullptr && stats->cpuTimerFreq > 0) {
		double const to_ms = 1000.0 / static_cast<double>(stats->cpuTimerFreq);
		FrameProf::Add(FrameProf::S_Bgfx_WaitRender, static_cast<double>(stats->waitRender) * to_ms);
		FrameProf::Add(FrameProf::S_Bgfx_WaitSubmit, static_cast<double>(stats->waitSubmit) * to_ms);
		FrameProf::Add(FrameProf::S_Bgfx_CpuFrame, static_cast<double>(stats->cpuTimeEnd - stats->cpuTimeBegin) * to_ms);
		if (_RenderThreadOn) {
			FrameProf::Add(FrameProf::S_Rt_Busy, static_cast<double>(stats->cpuTimeEnd - stats->cpuTimeBegin) * to_ms);
		}
	}
	FrameProf::Add(FrameProf::S_Gpu, _LastGpuTimeMs);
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
