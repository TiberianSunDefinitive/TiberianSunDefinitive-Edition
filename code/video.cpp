/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The engine's side of the presenter. The game draws its frame into the visible surface
// as it always has; this decides when that frame reaches the screen and where in the
// window it lands, and hands it to the renderer behind video.h.

#include "always.h"

#include "video.h"
#include "overlayhost.h"

#include "_bench.h"
#include "_rules.h"
#include "_surface.h"
#include "bench.h"
#include "bench.hh"
#include "bgfxbackend.h"
#include "ccini.h"
#include "cliprecorder.h"
#include "compositedirty.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "dsurface.h"
#include "globals.h"
#include "goptions.h"
#include "gpucompare.h"
#include "gpumovie.h"
#include "gpupost.h"
#include "gpushell.h"
#include "gpusprite.h"
#include "gscreen.h"
#include "gputerrain.h"
#include "liveplay.h"
#include "misc.h"
#include "movies.h"
#include "perfmon.h"
#include "presentpolicy.h"
#include "previewfilm.h"
#include "renderprep.h"
#include "shellscreen.h"
#include "spawner.h"
#include "surface.h"
#include "wincursor.h"
#include "win.h"
#include "windlg.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>


/*
 * The size of the frame the game renders into. It is not tied to the window, which may be
 * any size, nor to the desktop, whose mode the game no longer changes.
 */
int VideoModeWidth = 0;
int VideoModeHeight = 0;

/*
 * Is the game running in a framed, resizable window rather than in a borderless one
 * covering the whole screen? The display mode is never changed either way.
 */
bool WindowedMode = false;

static bool _Initialized = false;
static VideoScaleInfo _ScaleInfo;

// Set whenever the visible surface is written to, and cleared once that frame has been
// presented. A frame that is skipped for pacing stays marked, so the next present shows
// the newest content rather than a stale one.
static bool _FrameIsDirty = false;
static bool _PlayfieldPresent = false;
// The last present was the holotable's (Video_Present_Shell): a present that falls due repeats it, not the 16-bit surface.
static bool _ShellPresent = false;
// The last present was a full-screen GPU movie (Video_Present_Movie): keepalive and screenshot presents repeat it.
static bool _MoviePresent = false;
static unsigned int _LastPresentTime = 0;
static unsigned int _PresentInterval = 16;

// Presents can nest, because a dialog repainting itself presents from inside the paint
// that the engine's own present provoked.
static bool _Presenting = false;

static bool _GpuProfilerSetting = false;
static bool _ZoomDetailDebug = false;	// [Debug] ZoomDetailDebug: the full-detail structures of the camera zoom are painted magenta.
static bool _WorldFilterDebug = false;	// [Debug] WorldFilterDebug: the zoom's world filter paints what it writes magenta.
static bool _SpawnerProfilerChecked = false;
static bool _CompareCapturePending = false;
static int _CompareSimFrame = 0;
static int _CompareClipX = 0;
static int _CompareClipY = 0;
static int _CompareClipW = 0;
static int _CompareClipH = 0;
static VideoCompareCpuApplyFn _CompareApplyFn = nullptr;

static void Maybe_Enable_Benchmark_Profiler(void)
{
	if (!_SpawnerProfilerChecked) {
		_SpawnerProfilerChecked = true;
		Video_Refresh_Gpu_Profiler();
	}
}


/// <summary>
/// Works out the shortest sensible gap between presents from the display's refresh rate.
/// </summary>
static void Update_Present_Interval(int refreshrate)
{
	if (refreshrate <= 1) {
		refreshrate = 60;
	}

	_PresentInterval = (unsigned int)(1000 / refreshrate);
	if (_PresentInterval < 3) {
		_PresentInterval = 3;
	}
	if (_PresentInterval > 100) {
		_PresentInterval = 100;
	}
}


/// <summary>
/// Works out where the game's frame sits inside the window.
/// The frame keeps its shape, so it is grown by whichever of the two axes runs out first
/// and centered in what is left over.
/// </summary>
static void Update_Scale_Info(void)
{
	_ScaleInfo.GameWidth = VideoModeWidth;
	_ScaleInfo.GameHeight = VideoModeHeight;

	if (_ScaleInfo.GameWidth <= 0 || _ScaleInfo.GameHeight <= 0 || _ScaleInfo.DrawableWidth <= 0 || _ScaleInfo.DrawableHeight <= 0) {
		_ScaleInfo.DestX = 0;
		_ScaleInfo.DestY = 0;
		_ScaleInfo.DestWidth = _ScaleInfo.DrawableWidth;
		_ScaleInfo.DestHeight = _ScaleInfo.DrawableHeight;
		_ScaleInfo.ScaleX = 1.0f;
		_ScaleInfo.ScaleY = 1.0f;
		return;
	}

	double scalex = (double)_ScaleInfo.DrawableWidth / (double)_ScaleInfo.GameWidth;
	double scaley = (double)_ScaleInfo.DrawableHeight / (double)_ScaleInfo.GameHeight;
	double scale = (scalex < scaley) ? scalex : scaley;

	if (Options.IntegerScaling && scale >= 1.0) {
		scale = (double)(int)scale;
	}

	_ScaleInfo.DestWidth = (int)((double)_ScaleInfo.GameWidth * scale);
	_ScaleInfo.DestHeight = (int)((double)_ScaleInfo.GameHeight * scale);
	_ScaleInfo.DestX = (_ScaleInfo.DrawableWidth - _ScaleInfo.DestWidth) / 2;
	_ScaleInfo.DestY = (_ScaleInfo.DrawableHeight - _ScaleInfo.DestHeight) / 2;
	_ScaleInfo.ScaleX = (float)((double)_ScaleInfo.DestWidth / (double)_ScaleInfo.GameWidth);
	_ScaleInfo.ScaleY = (float)((double)_ScaleInfo.DestHeight / (double)_ScaleInfo.GameHeight);
}


/// <summary>
/// Converts the configured filter into the one the renderer names.
/// </summary>
static BackendScaleMode Backend_Scale_Mode(void)
{
	switch (Options.ScaleMode) {
		case VIDEO_SCALE_LINEAR:
			return(BACKEND_SCALE_LINEAR);

		case VIDEO_SCALE_NEAREST:
			return(BACKEND_SCALE_NEAREST);

		default:
			return(BACKEND_SCALE_PIXELART);
	}
}


static bool _GpuWorldStartFailed = false;


/// <summary>
/// Starts the presenter on the game's window.
/// </summary>
/// <param name="window">The native window whose drawable area receives the frame.</param>
/// <param name="drawablewidth">The drawable area's width in physical pixels.</param>
/// <param name="drawableheight">The drawable area's height in physical pixels.</param>
/// <param name="refreshrate">The display refresh rate in hertz, or zero when unknown.</param>
/// <returns>bool; Did the presenter start? A false return is fatal to the game.</returns>
bool Video_Init(NativeWindow const & window, int drawablewidth, int drawableheight, int refreshrate)
{
	if (_Initialized) {
		return(true);
	}

	if (window.Handle == nullptr || drawablewidth <= 0 || drawableheight <= 0) {
		return(false);
	}

	_ScaleInfo.DrawableWidth = drawablewidth;
	_ScaleInfo.DrawableHeight = drawableheight;

	_GpuProfilerSetting = ConfigINI.Get_Bool("Debug", "GpuProfiler", false);
	_WorldFilterDebug = ConfigINI.Get_Bool("Debug", "WorldFilterDebug", false);
	_ZoomDetailDebug = ConfigINI.Get_Bool("Debug", "ZoomDetailDebug", false);
	Backend_Set_Zoom_Detail_Debug(_ZoomDetailDebug, ConfigINI.Get_Int("Debug", "ZoomDetailAB", 0), ConfigINI.Get_Bool("Debug", "ZoomDetailSmallPage", false));
	(void)ConfigINI.Get_Int("Debug", "CompareInterval", 0);
	int const compare_interval = 0;

	Backend_Set_Gpu_Profiler(_GpuProfilerSetting || Spawner_Benchmark_Frames() > 0 || PerfMon::Wants_Gpu_Profiler());
	GpuPost_Set_Enabled(true);
	Backend_Set_Hdr(Options.HdrOutput, Options.HdrPaperWhite, Options.HdrPeakBrightness);
	Backend_Set_Hdr_Probe_Dump(ConfigINI.Get_Bool("Debug", "HdrProbeDump", false), ConfigINI.Get_Bool("Debug", "HdrFlashShowCopy", false));

	BackendRenderer renderer = (BackendRenderer)Options.Renderer;
	Backend_Set_Render_Thread(ConfigINI.Get_Bool("Debug", "RenderThread", true));
	RenderPrep::Configure();
	if (!Backend_Init(window, drawablewidth, drawableheight, renderer, Options.VSync)) {
		_GpuWorldStartFailed = true;
		return(false);
	}

	GpuCompare_Set_Interval(compare_interval);
	DebugString("Video: renderer is %s (GpuPost=%d GpuTerrain=%d CompareInterval=%d GpuWorld=%d)\n",
		Backend_Renderer_Name(), GpuPost_Is_Available() ? 1 : 0, GpuTerrain_Is_Available() ? 1 : 0, compare_interval,
		GpuTerrain_World_View_Active() ? 1 : 0);
	Overlay_Log_Startup(Backend_Renderer_Name(), Options.VSync, Backend_Render_Thread_Active());
	if (!GpuTerrain_World_View_Active() || !GpuPost_Is_Available()) {
		// The GPU world view is the only world renderer, so a failed start is fatal.
		_GpuWorldStartFailed = true;
		Backend_Shutdown();
		return(false);
	}

	_Initialized = true;

	if (!Backend_Set_Frame_Size(VideoModeWidth, VideoModeHeight)) {
		Backend_Shutdown();
		_Initialized = false;
		return(false);
	}

	Update_Scale_Info();
	Update_Present_Interval(refreshrate);
	return(true);
}


/// <summary>
/// Stops the presenter and releases the renderer.
/// </summary>
void Video_Shutdown(void)
{
	if (!_Initialized) {
		return;
	}

	Win_Cursor_Shutdown();
	PerfMon::Shutdown();
	Backend_Shutdown();
	RenderPrep::Shutdown();
	_Initialized = false;
	_FrameIsDirty = false;
	_PlayfieldPresent = false;
	_ShellPresent = false;
	_MoviePresent = false;
	_SpawnerProfilerChecked = false;
	_CompareCapturePending = false;
	_CompareApplyFn = nullptr;
	CompositeDirty_Reset();
}


/// <summary>
/// Moves the game to a different render resolution.
/// The caller replaces the surfaces afterwards; this only resizes what the frame is
/// presented from and leaves the previous mode untouched when it fails.
/// </summary>
/// <param name="width">The new frame width.</param>
/// <param name="height">The new frame height.</param>
/// <returns>bool; Was the mode changed?</returns>
bool Video_Set_Mode(int width, int height)
{
	if (!_Initialized || width <= 0 || height <= 0) {
		return(false);
	}

	if (!Backend_Set_Frame_Size(width, height)) {
		return(false);
	}

	VideoModeWidth = width;
	VideoModeHeight = height;

	Update_Scale_Info();
	Win_Cursor_Refresh();
	_FrameIsDirty = true;
	_PlayfieldPresent = false;
	CompositeDirty_Reset();
	return(true);
}


/// <summary>
/// Tells the presenter the drawable area changed size.
/// </summary>
void Video_On_Resize(int drawablewidth, int drawableheight)
{
	if (!_Initialized || drawablewidth <= 0 || drawableheight <= 0) {
		return;
	}

	_ScaleInfo.DrawableWidth = drawablewidth;
	_ScaleInfo.DrawableHeight = drawableheight;
	Backend_On_Resize(drawablewidth, drawableheight);
	Update_Scale_Info();
	Win_Cursor_Refresh();
	Video_Mark_Dirty();
}


/// <summary>
/// Sets the refresh rate used to pace presentation.
/// </summary>
void Video_Set_Refresh_Rate(int refreshrate)
{
	if (!_Initialized) {
		return;
	}

	Update_Present_Interval(refreshrate);
	Video_Mark_Dirty();
}


/// <summary>
/// Applies the live display options that do not need a new render resolution.
/// ScaleMode is read at present. Integer scaling rebuilds the letterbox. VSync is handed
/// to the renderer immediately.
/// </summary>
void Video_Apply_Display_Options(void)
{
	if (!_Initialized) {
		return;
	}

	Update_Scale_Info();
	Win_Cursor_Refresh();
	Backend_Set_VSync(Options.VSync);
	Backend_Set_Hdr(Options.HdrOutput, Options.HdrPaperWhite, Options.HdrPeakBrightness);
	Video_Mark_Dirty();
}


VideoHdrStatus Video_Hdr_Status(void)
{
	VideoHdrStatus result;
	if (!_Initialized) {
		return(result);
	}
	BackendHdrStatus status;
	Backend_Get_Hdr_Status(&status);
	result.Active = status.Active;
	result.Available = status.RendererOk;
	result.DisplayHdr = status.DisplayHdr;
	result.SystemWhite = status.SystemWhite;
	result.DisplayPeak = status.DisplayPeak;
	return(result);
}


/// <summary>
/// Reports whether the presenter uploads the game's 565 pixels without widening them.
/// </summary>
bool Video_Frame_Is_565(void)
{
	return(Backend_Frame_Is_565());
}


double Video_Gpu_Time_Ms(void)
{
	return(_Initialized ? Backend_Gpu_Time_Ms() : 0.0);
}


bool Video_Gpu_Post_Available(void)
{
	return(_Initialized && Backend_Gpu_Post_Available());
}


void Video_Set_Glows_And_Haze(
	int sim_frame,
	int clip_x,
	int clip_y,
	int clip_w,
	int clip_h,
	GpuGlow const * glows,
	int glow_count,
	GpuHazeParams const & haze_params,
	GpuHazeSource const * haze_sources,
	int haze_count,
	VideoCompareCpuApplyFn compare_apply_fn)
{
	if (!_Initialized) {
		return;
	}

	int mapx = 0;
	if (!Options.IsSidebarOnRight && !Debug_Map && SidebarSurface != NULL) {
		mapx = SidebarSurface->Get_Width();
	}

	GpuHazeParams shifted_haze = haze_params;
	shifted_haze.OriginX += mapx;

	std::vector<GpuGlow> shifted_glows;
	if (glows != nullptr && glow_count > 0) {
		shifted_glows.assign(glows, glows + glow_count);
		for (GpuGlow & g : shifted_glows) {
			g.X += mapx;
		}
	}

	GpuPost_Set_Data(
		mapx + clip_x,
		clip_y,
		clip_w,
		clip_h,
		shifted_glows.empty() ? nullptr : shifted_glows.data(),
		int(shifted_glows.size()),
		shifted_haze,
		haze_sources,
		haze_count);

	if (compare_apply_fn != nullptr && GpuCompare_Should_Capture(sim_frame)) {
		_CompareSimFrame = sim_frame;
		_CompareClipX = clip_x;
		_CompareClipY = clip_y;
		_CompareClipW = clip_w;
		_CompareClipH = clip_h;
		_CompareApplyFn = compare_apply_fn;
		_CompareCapturePending = true;
	} else {
		_CompareCapturePending = false;
		_CompareApplyFn = nullptr;
	}
}


bool Video_Gpu_Weather_Available(void)
{
	return(_Initialized && Backend_Gpu_Weather_Available());
}


/// <summary>
/// Hands the GPU weather layer (rain, snow, spores, flash) and the world grade over; the frame is
/// in composite surface pixels and is placed beside the sidebar exactly as the clouds are.
/// </summary>
void Video_Set_Weather(GpuWeatherFrame const & frame)
{
	if (!_Initialized) {
		return;
	}

	int mapx = 0;
	if (!Options.IsSidebarOnRight && !Debug_Map && SidebarSurface != NULL) {
		mapx = SidebarSurface->Get_Width();
	}
	GpuPost_Set_Weather(mapx, frame);
}


/*
 * ---------------------------------------------------------------------------------------------
 *  Interface scopes (video.h; weather_audit.md section 9). Render-only.
 *
 *  The composite is cut into 32 x 32 tiles. A tile a scope names gets a slot: Before (the
 *  composite as the scope opened), Ref (as the last scope that named it closed) and Mask (its
 *  interface pixels). Opening a scope on a tile first drops from Mask every pixel that changed
 *  since Ref (the world was drawn over it), then copies Before. Closing marks every pixel that
 *  changed since Before and takes Ref. The present drops the pixels changed since Ref once more
 *  and hands the rest to the presenter. So a pixel is interface exactly when the last write to it
 *  came from inside a scope, whatever was drawn in between, and draw order stays as it was.
 * ---------------------------------------------------------------------------------------------
 */
namespace {

static const int UI_TILE = 32;
static const int UI_TILE_PIXELS = UI_TILE * UI_TILE;
/*
 * Enough for the whole of a 4K view (120 x 68 tiles). Past it a name is ignored and that part
 * stays under the shroud and the weather. It was a quarter of a view, which the v2 HUD's command
 * bar, score card and transmission window could use up, so that whatever was named last (the
 * tooltip) lost its lower tiles and the shroud's edge was drawn across it. Slots are only
 * allocated as they are used.
 */
static const int UI_MAX_SLOTS = 8192;

struct UiSlot {
	int Tile;
	int X, Y, W, H;							// Composite pixels.
	uint32_t Scope;							// Serial of the scope that last named it.
	bool HasRef;
	uint16_t Before[UI_TILE_PIXELS];
	uint16_t Ref[UI_TILE_PIXELS];
	uint8_t Mask[UI_TILE_PIXELS];
	bool HasScreen;							// Observer zoom: screen interface pixels were lifted out of this tile.
	uint16_t ScreenPix[UI_TILE_PIXELS];
	uint8_t ScreenMask[UI_TILE_PIXELS];
};

static std::vector<UiSlot *> _UiPool;
static std::vector<int16_t> _UiTileSlot;
static std::vector<int> _UiScopeSlots;
static int _UiUsed = 0;
static int _UiDepth = 0;
static uint32_t _UiScopeSerial = 0;
static bool _UiOn = false;
static uint16_t * _UiBase = nullptr;
static int _UiPitch = 0;					// In pixels.
static int _UiW = 0;
static int _UiH = 0;
static int _UiCols = 0;
static int _UiRows = 0;
static uint32_t _UiFrameSerial = 0;
static uint32_t _UiSentSerial = 0xFFFFFFFFu;
static std::vector<int> _UiSendRects;
static std::vector<uint8_t> _UiSendMasks;

/*
 * Observer camera zoom (observerzoom.cpp): the tactical view the game draws into (View) and the
 * area it is magnified over (Full), composite pixels. While they differ, what is drawn in the
 * screen interface scope (Video_Ui_Screen_Layer) is lifted out of the composite into the slots'
 * screen layer and handed to the presenter separately, so it is not magnified with the map.
 */
static bool _ZoomOn = false;
static float _ZoomView[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
static int _ZoomFull[4] = { 0, 0, 0, 0 };
static bool _UiScreenLayer = false;
static bool _UiLiftOnly = false;				// Slots kept only to lift the screen interface (a zoom on a path with no interface mask).
static std::vector<int> _ScreenSendRects;
static std::vector<uint16_t> _ScreenSendPixels;
static std::vector<uint8_t> _ScreenSendMasks;

static void Ui_Touch_Tile(int tile)
{
	int slot = _UiTileSlot[(size_t)tile];
	if (slot < 0) {
		if (_UiUsed >= UI_MAX_SLOTS) {
			return;
		}
		if ((int)_UiPool.size() <= _UiUsed) {
			_UiPool.push_back(new UiSlot);
		}
		slot = _UiUsed++;
		UiSlot & s = *_UiPool[(size_t)slot];
		s.Tile = tile;
		s.X = (tile % _UiCols) * UI_TILE;
		s.Y = (tile / _UiCols) * UI_TILE;
		s.W = std::min(UI_TILE, _UiW - s.X);
		s.H = std::min(UI_TILE, _UiH - s.Y);
		s.Scope = 0;
		s.HasRef = false;
		s.HasScreen = false;
		memset(s.Mask, 0, sizeof(s.Mask));
		_UiTileSlot[(size_t)tile] = (int16_t)slot;
	}
	UiSlot & s = *_UiPool[(size_t)slot];
	if (s.Scope == _UiScopeSerial) {
		return;
	}
	for (int row = 0; row < s.H; row++) {
		uint16_t const * c = _UiBase + (size_t)(s.Y + row) * (size_t)_UiPitch + (size_t)s.X;
		uint16_t * before = s.Before + row * UI_TILE;
		if (s.HasRef) {
			uint16_t const * ref = s.Ref + row * UI_TILE;
			uint8_t * mask = s.Mask + row * UI_TILE;
			for (int col = 0; col < s.W; col++) {
				if (c[col] != ref[col]) {
					mask[col] = 0;
				}
			}
		}
		memcpy(before, c, (size_t)s.W * 2);
	}
	s.Scope = _UiScopeSerial;
	_UiScopeSlots.push_back(slot);
}

}	// namespace


/*
 * Pop-ups over a running game. The shroud, cloud, light, weather and world overlays are drawn by
 * the presenter only while the tactical view keeps refreshing them; a dialog or v2 screen that
 * runs its own loop over the paused battlefield does not, so after a few presents they lapsed
 * and the battlefield behind the pop-up stood there without its shroud. Only the in-game menu
 * held them (conquer.cpp Ingame_Menu_Dialog). Now every pop-up does: the first present with a
 * dialog up over a running scenario holds whatever is still live (Popup_Hold_Acquire, from
 * Update_Overlay_Exclusions), and the first tactical frame rendered once no dialog is up lets
 * go (Video_Ui_Begin_Frame, before that frame hands the presenter its fresh overlays). An
 * explicit release outside the in-game dialog loop still releases everything at once.
 */
static bool _PopupHold = false;
static bool _ZoomPopup = false;

static void Sync_Zoom_Popup(void)
{
	// Begin publishes the screen's backdrop before it increments the dialog count.
	// A present during that interval must keep the last undimmed battlefield.
	bool const shell = ScenarioActive && Shell_Screen_Is_Open();
	Backend_Set_Tactical_Zoom_Popup(_ZoomPopup || _dialog_count > 0 || shell, shell || (_ZoomPopup && _dialog_count <= 0));
}

static void Popup_Hold_Acquire(void)
{
	if (!_PopupHold && (_ZoomPopup || _dialog_count > 0)) {
		_PopupHold = true;
		Backend_Hold_Cloud_Overlay(true);
	}
}

static void Popup_Hold_Release(void)
{
	if (_PopupHold) {
		_PopupHold = false;
		Backend_Hold_Cloud_Overlay(false);
	}
}


bool Video_Ui_Lifts_Composite_Rect(int x, int y, int width, int height)
{
	if (!_UiOn || _UiDepth <= 0 || !_UiScreenLayer || !_ZoomOn || width <= 0 || height <= 0) {
		return false;
	}
	int const x1 = x + width;
	int const y1 = y + height;
	return x >= _ZoomFull[0] && y >= _ZoomFull[1]
		&& x1 <= _ZoomFull[0] + _ZoomFull[2]
		&& y1 <= _ZoomFull[1] + _ZoomFull[3];
}


void Video_Ui_Begin_Frame(Surface * composite)
{
	// A tactical frame with no pop-up left over it: stop holding the overlays (see above).
	if (!_ZoomPopup && _dialog_count <= 0) {
		Popup_Hold_Release();
	}

	for (int i = 0; i < _UiUsed; i++) {
		_UiTileSlot[(size_t)_UiPool[(size_t)i]->Tile] = -1;
	}
	_UiUsed = 0;
	_UiDepth = 0;
	GpuSprite_Ui_Depth = 0;
	_UiScopeSlots.clear();
	_UiFrameSerial++;
	_UiOn = false;
	_UiLiftOnly = false;
	_UiBase = nullptr;

	/*
	 * Only the normal display path needs the mask: the GPU world view keeps the interface in its
	 * own layers, and the CPU fallback (no GPU weather, or frame checksums on) draws its weather
	 * into the composite where nothing is graded afterwards. A zoomed observer view still needs the
	 * slots on those paths, to lift the screen interface out of what is magnified.
	 */
	if (!_Initialized || composite == NULL || composite != CompositeSurface || composite->Bytes_Per_Pixel() != 2) {
		return;
	}
	if (Spawner_Frame_Checksum()) {
		return;
	}
	if (GpuSprite_Skip_Cpu || !Backend_Gpu_Weather_Available() || !GpuPost_Ui_Restore_Available()) {
		if (!_ZoomOn) {
			return;
		}
		_UiLiftOnly = true;
	}
	DSurface * surface = (DSurface *)composite;
	_UiBase = (uint16_t *)surface->Get_Buffer();
	if (_UiBase == nullptr) {
		return;
	}
	_UiPitch = surface->Stride() / 2;
	int const w = surface->Get_Width();
	int const h = surface->Get_Height();
	if (w != _UiW || h != _UiH) {
		_UiW = w;
		_UiH = h;
		_UiCols = (w + UI_TILE - 1) / UI_TILE;
		_UiRows = (h + UI_TILE - 1) / UI_TILE;
		_UiTileSlot.assign((size_t)_UiCols * (size_t)_UiRows, -1);
	}
	_UiOn = _UiCols > 0 && _UiRows > 0;
}


void Video_Ui_Scope_Open(void)
{
	if (_UiDepth++ == 0) {
		_UiScopeSerial++;
		if (_UiScopeSerial == 0) {
			_UiScopeSerial = 1;
		}
		_UiScopeSlots.clear();
	}
	GpuSprite_Ui_Depth = _UiDepth;
}


void Video_Ui_Scope_Rect(int x, int y, int width, int height)
{
	if (!_UiOn || _UiDepth <= 0 || width <= 0 || height <= 0) {
		return;
	}
	int const x0 = std::max(x, 0);
	int const y0 = std::max(y, 0);
	int const x1 = std::min(x + width, _UiW);
	int const y1 = std::min(y + height, _UiH);
	if (x1 <= x0 || y1 <= y0) {
		return;
	}
	for (int ty = y0 / UI_TILE; ty <= (y1 - 1) / UI_TILE; ty++) {
		for (int tx = x0 / UI_TILE; tx <= (x1 - 1) / UI_TILE; tx++) {
			Ui_Touch_Tile(ty * _UiCols + tx);
		}
	}
}


void Video_Ui_Scope_Line(int x0, int y0, int x1, int y1, int pad)
{
	if (!_UiOn || _UiDepth <= 0) {
		return;
	}
	pad = std::max(pad, 0);
	int const dx = x1 - x0;
	int const dy = y1 - y0;
	int const steps = std::max(std::abs(dx), std::abs(dy)) / (UI_TILE / 2) + 1;
	for (int i = 0; i <= steps; i++) {
		int const px = x0 + (int)(((long long)dx * i) / steps);
		int const py = y0 + (int)(((long long)dy * i) / steps);
		Video_Ui_Scope_Rect(px - pad, py - pad, pad * 2 + 1, pad * 2 + 1);
	}
}


void Video_Ui_Scope_Close(void)
{
	if (_UiDepth <= 0) {
		return;
	}
	_UiDepth--;
	GpuSprite_Ui_Depth = _UiDepth;
	if (_UiDepth > 0 || !_UiOn) {
		return;
	}
	/*
	 * Observer camera zoom: what the screen interface scope drew inside the magnified area is moved
	 * into the slot's screen layer and the battlefield under it put back, so the magnified view
	 * holds no interface. Outside that area the scene reaches the screen unscaled, so those pixels
	 * stay in the composite as at 1x, and a slot is sent only when a pixel was lifted.
	 */
	bool const lift = _UiScreenLayer && _ZoomOn;
	int const fx0 = _ZoomFull[0];
	int const fy0 = _ZoomFull[1];
	int const fx1 = _ZoomFull[0] + _ZoomFull[2];
	int const fy1 = _ZoomFull[1] + _ZoomFull[3];
	for (int slot : _UiScopeSlots) {
		UiSlot & s = *_UiPool[(size_t)slot];
		for (int row = 0; row < s.H; row++) {
			uint16_t * c = _UiBase + (size_t)(s.Y + row) * (size_t)_UiPitch + (size_t)s.X;
			uint16_t const * before = s.Before + row * UI_TILE;
			uint8_t * mask = s.Mask + row * UI_TILE;
			bool const row_in = lift && s.Y + row >= fy0 && s.Y + row < fy1;
			for (int col = 0; col < s.W; col++) {
				if (c[col] != before[col]) {
					if (row_in && s.X + col >= fx0 && s.X + col < fx1) {
						if (!s.HasScreen) {
							memset(s.ScreenMask, 0, sizeof(s.ScreenMask));
							s.HasScreen = true;
						}
						s.ScreenPix[row * UI_TILE + col] = c[col];
						s.ScreenMask[row * UI_TILE + col] = 1;
						c[col] = before[col];
					} else {
						mask[col] = 1;
					}
				}
			}
			memcpy(s.Ref + row * UI_TILE, c, (size_t)s.W * 2);
		}
		s.HasRef = true;
	}
	_UiScopeSlots.clear();
}


/// <summary>
/// Hands the frame's interface mask to the presenter (normal display path). Pixels drawn over
/// since their scope closed are dropped first. Only done once per rendered frame; a present of
/// the same frame keeps the mask the presenter already holds.
/// </summary>
static void Ui_Send_Mask(int mapx, bool playfield)
{
	if (!playfield || _UiLiftOnly) {
		// The visible-surface path may shake or zoom the picture: the mask would not line up.
		Backend_Set_Ui_Mask(nullptr, nullptr, 0, UI_TILE);
		_UiSentSerial = 0xFFFFFFFFu;
		return;
	}
	if (_UiSentSerial == _UiFrameSerial) {
		return;
	}
	_UiSentSerial = _UiFrameSerial;
	_UiSendRects.clear();
	_UiSendMasks.clear();
	if (_UiOn && _UiDepth == 0 && _UiBase != nullptr) {
		for (int i = 0; i < _UiUsed; i++) {
			UiSlot & s = *_UiPool[(size_t)i];
			if (!s.HasRef) {
				continue;
			}
			bool any = false;
			for (int row = 0; row < s.H; row++) {
				uint16_t const * c = _UiBase + (size_t)(s.Y + row) * (size_t)_UiPitch + (size_t)s.X;
				uint16_t const * ref = s.Ref + row * UI_TILE;
				uint8_t * mask = s.Mask + row * UI_TILE;
				for (int col = 0; col < s.W; col++) {
					if (c[col] != ref[col]) {
						mask[col] = 0;
					}
					any = any || mask[col] != 0;
				}
			}
			if (!any) {
				continue;
			}
			_UiSendRects.push_back(mapx + s.X);
			_UiSendRects.push_back(s.Y);
			_UiSendRects.push_back(s.W);
			_UiSendRects.push_back(s.H);
			_UiSendMasks.insert(_UiSendMasks.end(), s.Mask, s.Mask + UI_TILE_PIXELS);
		}
	}
	int const count = (int)(_UiSendRects.size() / 4);
	Backend_Set_Ui_Mask(count > 0 ? _UiSendRects.data() : nullptr, count > 0 ? _UiSendMasks.data() : nullptr, count, UI_TILE);
}


/// <summary>
/// Observer camera zoom: hands the presenter where the tactical view sits in the frame and the
/// area it is magnified over, and the screen interface lifted out of the composite this frame.
/// </summary>
/// <param name="mapx">Where the composite starts in the frame (a sidebar on the left).</param>
static void Zoom_Send(int mapx)
{
	// A dialog or shell screen is up: the presenter keeps the last zoomed battlefield behind it.
	Sync_Zoom_Popup();
	Backend_Set_Tactical_Zoom(_ZoomOn,
		(float)mapx + _ZoomView[0], _ZoomView[1], _ZoomView[2], _ZoomView[3],
		mapx + _ZoomFull[0], _ZoomFull[1], _ZoomFull[2], _ZoomFull[3]);
	Backend_Set_World_Filter(Dev_World_Scaler(), Dev_World_Sharpen(), _WorldFilterDebug);	// Developer page only (devoptions.h).
	if (!_ZoomOn) {
		return;
	}

	_ScreenSendRects.clear();
	_ScreenSendPixels.clear();
	_ScreenSendMasks.clear();
	if (_UiDepth == 0 && _UiBase != nullptr) {
		for (int i = 0; i < _UiUsed; i++) {
			UiSlot const & s = *_UiPool[(size_t)i];
			if (!s.HasScreen) {
				continue;
			}
			_ScreenSendRects.push_back(mapx + s.X);
			_ScreenSendRects.push_back(s.Y);
			_ScreenSendRects.push_back(s.W);
			_ScreenSendRects.push_back(s.H);
			_ScreenSendPixels.insert(_ScreenSendPixels.end(), s.ScreenPix, s.ScreenPix + UI_TILE_PIXELS);
			_ScreenSendMasks.insert(_ScreenSendMasks.end(), s.ScreenMask, s.ScreenMask + UI_TILE_PIXELS);
		}
	}
	int const count = (int)(_ScreenSendRects.size() / 4);
	Backend_Set_Screen_Ui(count > 0 ? _ScreenSendRects.data() : nullptr, count > 0 ? _ScreenSendPixels.data() : nullptr,
		count > 0 ? _ScreenSendMasks.data() : nullptr, count, UI_TILE);
}


void Video_Set_Tactical_Zoom(float shownx, float showny, float shownwidth, float shownheight, int fullx, int fully, int fullwidth, int fullheight)
{
	_ZoomView[0] = shownx;
	_ZoomView[1] = showny;
	_ZoomView[2] = shownwidth;
	_ZoomView[3] = shownheight;
	_ZoomFull[0] = fullx;
	_ZoomFull[1] = fully;
	_ZoomFull[2] = fullwidth;
	_ZoomFull[3] = fullheight;
	// Lifted on every frame the shown part is smaller than the area, the animation included.
	_ZoomOn = shownwidth > 0.0f && shownheight > 0.0f && (shownwidth < (float)fullwidth - 0.001f || shownheight < (float)fullheight - 0.001f);
}


void Video_Set_Tactical_Zoom_Origin(double map_x, double map_y, bool gliding)
{
	if (_Initialized) {
		Backend_Set_World_Filter_Origin(map_x, map_y, gliding);
	}
}


/// <summary>
/// A new match or a loaded game: no zoom until the camera zoom publishes again, and the
/// presenter forgets the zoomed frame it keeps behind pop-ups.
/// </summary>
void Video_Reset_Tactical_Zoom(void)
{
	Video_Set_Tactical_Zoom(0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0);
	if (_Initialized) {
		Backend_Forget_Tactical_Zoom();
	}
}


void Video_Ui_Screen_Layer(bool on)
{
	_UiScreenLayer = on;
}


/// <summary>
/// Hands the GPU cloud shadow overlay a rectangle of the composite surface. The composite sits
/// in the presented frame beside the sidebar exactly as Video_Present_Playfield places it.
/// </summary>
void Video_Set_Cloud_Overlay(int x, int y, int width, int height, float const * cloud_uv, float cloud_strength, float const * dust_uv, float dust_strength)
{
	if (!_Initialized) {
		return;
	}

	int mapx = 0;
	if (!Options.IsSidebarOnRight && !Debug_Map && SidebarSurface != NULL) {
		mapx = SidebarSurface->Get_Width();
	}
	Backend_Set_Cloud_Overlay(mapx + x, y, width, height, cloud_uv, cloud_strength, dust_uv, dust_strength);
}


/// <summary>
/// Hands the GPU world view's sky cloud layer a rectangle of the composite surface, placed as the cloud overlay's is.
/// </summary>
void Video_Set_Sky_Clouds(int x, int y, int width, int height, float const * uv, float alpha, float const * rgb)
{
	if (!_Initialized) {
		return;
	}

	int mapx = 0;
	if (!Options.IsSidebarOnRight && !Debug_Map && SidebarSurface != NULL) {
		mapx = SidebarSurface->Get_Width();
	}
	Backend_Set_Sky_Clouds(mapx + x, y, width, height, uv, alpha, rgb);
}


/// <summary>
/// Hands the GPU light overlay its glows. The lights are in composite surface pixels, so they are
/// moved beside the sidebar exactly as the cloud overlay's rectangle is.
/// </summary>
void Video_Set_Light_Overlay(BackendLight const * lights, int count, int x, int y)
{
	if (!_Initialized) {
		return;
	}

	int mapx = 0;
	if (!Options.IsSidebarOnRight && !Debug_Map && SidebarSurface != NULL) {
		mapx = SidebarSurface->Get_Width();
	}

	BackendLight shifted[BACKEND_MAX_LIGHTS];
	if (count > BACKEND_MAX_LIGHTS) {
		count = BACKEND_MAX_LIGHTS;
	}
	for (int i = 0; i < count; i++) {
		shifted[i] = lights[i];
		shifted[i].X += (float)(mapx + x);
		shifted[i].Y += (float)y;
	}
	Backend_Set_Light_Overlay(count > 0 ? shifted : NULL, count);
}


/// <summary>
/// Keeps (or stops keeping) the last cloud overlay on screen without refreshes. Held while the
/// in-game menus are up so the paused battlefield behind them keeps its clouds.
/// </summary>
void Video_Hold_Cloud_Overlay(bool hold)
{
	if (!_Initialized) {
		return;
	}
	// After Resume_Scenario a keepalive present can precede the first fresh battlefield.
	if (!hold && _ZoomPopup && _PopupHold && ScenarioActive) return;
	Backend_Hold_Cloud_Overlay(hold);
}


/// <summary>
/// Holds popup zoom composition active across an entire in-game modal dialog loop.
/// </summary>
void Video_Set_Zoom_Popup(bool popup)
{
	_ZoomPopup = popup;
	if (!_Initialized) {
		return;
	}
	Sync_Zoom_Popup();
}


/// <summary>
/// Soft shroud (shroudfx.cpp): mask texture management and the per-frame overlay placement.
/// The region is a rectangle of the composite surface, placed beside the sidebar like the clouds.
/// </summary>
bool Video_Shroud_Overlay_Available(void)
{
	return(_Initialized && Backend_Shroud_Overlay_Available());
}


int Video_Set_Shroud_Mask_Size(int width, int height)
{
	if (!_Initialized) {
		return(0);
	}
	return(Backend_Set_Shroud_Mask_Size(width, height));
}


void Video_Update_Shroud_Mask(int x, int y, int width, int height, unsigned int const * texels, int pitch)
{
	if (!_Initialized) {
		return;
	}
	Backend_Update_Shroud_Mask(x, y, width, height, texels, pitch);
}


int Video_Set_Shroud_Wide_Size(int width, int height)
{
	if (!_Initialized) {
		return(0);
	}
	return(Backend_Set_Shroud_Wide_Size(width, height));
}


void Video_Update_Shroud_Wide(int x, int y, int width, int height, unsigned short const * texels, int pitch)
{
	if (!_Initialized) {
		return;
	}
	Backend_Update_Shroud_Wide(x, y, width, height, texels, pitch);
}


void Video_Set_Shroud_Params(float const * params)
{
	if (!_Initialized) {
		return;
	}
	Backend_Set_Shroud_Params(params);
}


void Video_Set_Shroud_Overlay(int x, int y, int width, int height, float const * uv, float hazer, float hazeg, float hazeb)
{
	if (!_Initialized) {
		return;
	}

	int mapx = 0;
	if (!Options.IsSidebarOnRight && !Debug_Map && SidebarSurface != NULL) {
		mapx = SidebarSurface->Get_Width();
	}
	Backend_Set_Shroud_Overlay(mapx + x, y, width, height, uv, hazer, hazeg, hazeb);
}


bool Video_Gpu_World_Start_Failed(void)
{
	return(_GpuWorldStartFailed);
}


bool Video_Gpu_World_Active(void)
{
	return(_Initialized && GpuTerrain_World_View_Active());
}


/// <summary>
/// Places the GPU world target over a rectangle of the composite surface (the tactical view),
/// moved beside the sidebar exactly as the cloud and shroud overlays are.
/// </summary>
void Video_Set_Gpu_World_Rect(int x, int y, int width, int height)
{
	if (!_Initialized) {
		return;
	}

	int mapx = 0;
	if (!Options.IsSidebarOnRight && !Debug_Map && SidebarSurface != NULL) {
		mapx = SidebarSurface->Get_Width();
	}
	Backend_Set_Gpu_World_Rect(mapx + x, y, width, height);
}


/// <summary>
/// Cuts the light, glow and particle passes of the GPU world view off outside a rectangle of the tactical view.
/// </summary>
void Video_Set_Map_Clip(bool on, int x, int y, int width, int height)
{
	if (!_Initialized) {
		return;
	}

	int mapx = 0;
	if (!Options.IsSidebarOnRight && !Debug_Map && SidebarSurface != NULL) {
		mapx = SidebarSurface->Get_Width();
	}
	Backend_Set_Map_Clip(on, mapx + x, y, width, height);
}


/// <summary>
/// Records that the visible surface has been drawn to since the last present.
/// </summary>
void Video_Mark_Dirty(void)
{
	_FrameIsDirty = true;
}


/// <summary>
/// Records whether dirty presents should upload the composite playfield instead of the
/// visible surface. Set while the view is not shaken or zoomed; cleared when a caller
/// writes the visible surface.
/// </summary>
void Video_Set_Playfield_Present(bool playfield)
{
	_PlayfieldPresent = playfield;
	if (!playfield) {
		CompositeDirty_Reset();
	}
}


/// <summary>
/// Reports whether dirty presents upload the composite playfield.
/// </summary>
bool Video_Get_Playfield_Present(void)
{
	return(_PlayfieldPresent);
}


/*
 * Weather/shroud overlays are applied by the GPU to the finished frame, so anything the CPU drew
 * over the battlefield afterwards would be tinted too. The owner-draw dialogs (in-game menu,
 * options, save/load, message boxes, drop-downs) are top-level windows of this thread painted
 * into the frame at their display rectangle, so their rectangles are handed to the backend,
 * which cuts them out of the overlays: the menus always sit above the weather.
 */
struct OverlayExclusionList {
	int Count;
	int Rects[BACKEND_MAX_OVERLAY_EXCLUSIONS * 4];
};

static BOOL CALLBACK Collect_Overlay_Exclusion(HWND window, LPARAM param)
{
	OverlayExclusionList * list = reinterpret_cast<OverlayExclusionList *>(param);
	if (window == MainWindow || !IsWindowVisible(window) || IsIconic(window)) {
		return(TRUE);
	}
	RECT rect;
	if (!Get_Display_Rect(window, &rect) || rect.right <= rect.left || rect.bottom <= rect.top) {
		return(TRUE);
	}
	if (list->Count < BACKEND_MAX_OVERLAY_EXCLUSIONS) {
		int * r = &list->Rects[list->Count * 4];
		r[0] = rect.left;
		r[1] = rect.top;
		r[2] = rect.right - rect.left;
		r[3] = rect.bottom - rect.top;
		list->Count++;
	}
	return(TRUE);
}

static void Update_Overlay_Exclusions(void)
{
	OverlayExclusionList list;
	list.Count = 0;
	if (!ScenarioActive) {
		if (VideoModeWidth > 0 && VideoModeHeight > 0) {
			list.Rects[0] = 0;
			list.Rects[1] = 0;
			list.Rects[2] = VideoModeWidth;
			list.Rects[3] = VideoModeHeight;
			list.Count = 1;
		}
		Backend_Set_Overlay_Brightness(0.0f);
		Backend_Set_Overlay_Exclusions(list.Rects, list.Count);
		Popup_Hold_Release();	// No battlefield left to keep the overlays over.
		return;
	}
	Popup_Hold_Acquire();	// A pop-up over the battlefield keeps its shroud and weather.

	if (MainWindow != NULL) {
		EnumThreadWindows(GetCurrentThreadId(), Collect_Overlay_Exclusion, reinterpret_cast<LPARAM>(&list));
		// Owner-draw dialogs are WS_CHILD windows, which EnumThreadWindows skips; zoomed, the presenter needs their rectangles (Submit_Tactical_Zoom_Popup).
		if (_ZoomOn && (_ZoomPopup || _dialog_count > 0)) {
			for (HWND child = GetWindow(MainWindow, GW_CHILD); child != NULL; child = GetWindow(child, GW_HWNDNEXT)) {
				Collect_Overlay_Exclusion(child, reinterpret_cast<LPARAM>(&list));
			}
		}
	}
	if (list.Count < BACKEND_MAX_OVERLAY_EXCLUSIONS) {
		list.Count += Shell_Get_Overlay_Exclusions(&list.Rects[list.Count * 4], BACKEND_MAX_OVERLAY_EXCLUSIONS - list.Count);
	}
	Backend_Set_Overlay_Brightness(Shell_Get_Backdrop_Brightness());
	Backend_Set_Overlay_Exclusions(list.Rects, list.Count);
}


/// <summary>
/// Sets the battlefield brightness the frame about to be rendered will be presented with. The presenter sets it at
/// each present; a frame rendered between a screen closing and the next present would otherwise be decided on the
/// brightness of the screen that has gone, and be drawn without the GPU world's ground and water treatment.
/// </summary>
void Video_Sync_Overlay_Brightness(void)
{
	Backend_Set_Overlay_Brightness(ScenarioActive ? Shell_Get_Backdrop_Brightness() : 0.0f);
}


/// <summary>
/// Puts the visible surface on the screen whatever its state.
/// </summary>
void Video_Present(void)
{
	if (!_Initialized || _Presenting || VisibleSurface == NULL) {
		return;
	}
	_ShellPresent = false;
	_MoviePresent = false;

	DSurface * surface = (DSurface *)VisibleSurface;
	void * pixels = surface->Get_Buffer();

	if (pixels == NULL) {
		return;
	}

	Maybe_Enable_Benchmark_Profiler();
	_Presenting = true;
	Update_Overlay_Exclusions();
	Ui_Send_Mask(0, false);
	bool const battlefield = ScenarioActive && !Movie_Is_Playing();
	{
		// The visible surface holds the composite where Update_Visible_Surface put it.
		int mapx = 0;
		if (!Options.IsSidebarOnRight && !Debug_Map && SidebarSurface != NULL) {
			mapx = SidebarSurface->Get_Width();
		}
		Zoom_Send(battlefield ? mapx : 0);
		if (!battlefield) {
			Backend_Set_Tactical_Zoom(false, 0, 0, 0, 0, 0, 0, 0, 0);
		}
	}
	BStart(BENCH_PRESENT_SUBMIT);
	Backend_Present(pixels, surface->Stride(), _ScaleInfo.DestX, _ScaleInfo.DestY, _ScaleInfo.DestWidth, _ScaleInfo.DestHeight,
		Backend_Scale_Mode(), battlefield && (_PopupHold || GpuShell_Ingame_Modal_Active()));
	BEnd(BENCH_PRESENT_SUBMIT);
	_Presenting = false;

	_PlayfieldPresent = false;
	_FrameIsDirty = false;
	CompositeDirty_Reset();
	if (Backend_Take_Device_Recovered()) {
		Video_Mark_Dirty();
	}
	_LastPresentTime = timeGetTime();
}


bool Video_Shell_Presenting(void)
{
	return(_ShellPresent);
}


void Video_Shell_Stop(void)
{
	_ShellPresent = false;
}


bool Video_Shell_Available(void)
{
	// The holotable pass draws into the scene target: without one the menu stays flat.
	return(_Initialized && GpuShell_Ready() && Backend_Scene_Target_Ready());
}


bool Video_Present_Shell(void)
{
	if (!_Initialized || _Presenting || !GpuShell_Ready() || !Backend_Scene_Target_Ready()) {
		return(false);
	}

	Maybe_Enable_Benchmark_Profiler();
	_Presenting = true;
	Update_Overlay_Exclusions();
	Ui_Send_Mask(0, false);
	Backend_Set_Tactical_Zoom(false, 0, 0, 0, 0, 0, 0, 0, 0);
	BStart(BENCH_PRESENT_SUBMIT);
	_MoviePresent = false;
	_ShellPresent = true;
	GpuShell_Arm(true);
	Backend_Submit_Present(_ScaleInfo.DestX, _ScaleInfo.DestY, _ScaleInfo.DestWidth, _ScaleInfo.DestHeight, Backend_Scale_Mode(), false);
	GpuShell_Arm(false);
	BEnd(BENCH_PRESENT_SUBMIT);
	_Presenting = false;

	_PlayfieldPresent = false;
	_FrameIsDirty = false;
	CompositeDirty_Reset();
	bool const recovered = Backend_Take_Device_Recovered();
	if (recovered) {
		Video_Mark_Dirty();
	}
	_LastPresentTime = timeGetTime();
	return(recovered);
}


bool Video_Movie_Available(void)
{
	return(_Initialized && GpuMovie_Available() && Backend_Scene_Target_Ready());
}


bool Video_Present_Movie(void)
{
	if (!_Initialized || _Presenting || !GpuMovie_Is_Active() || !Backend_Scene_Target_Ready()) {
		return(false);
	}

	Maybe_Enable_Benchmark_Profiler();
	_Presenting = true;
	Update_Overlay_Exclusions();
	Ui_Send_Mask(0, false);
	Backend_Set_Tactical_Zoom(false, 0, 0, 0, 0, 0, 0, 0, 0);
	BStart(BENCH_PRESENT_SUBMIT);
	_ShellPresent = false;
	_MoviePresent = true;
	GpuMovie_Arm(true);
	Backend_Submit_Present(_ScaleInfo.DestX, _ScaleInfo.DestY, _ScaleInfo.DestWidth, _ScaleInfo.DestHeight, Backend_Scale_Mode(), false);
	GpuMovie_Arm(false);
	BEnd(BENCH_PRESENT_SUBMIT);
	_Presenting = false;

	_PlayfieldPresent = false;
	_FrameIsDirty = false;
	CompositeDirty_Reset();
	bool const recovered = Backend_Take_Device_Recovered();
	if (recovered) {
		Video_Mark_Dirty();
	}
	_LastPresentTime = timeGetTime();
	return(recovered);
}


void Video_Movie_Stop(void)
{
	_MoviePresent = false;
}


/// <summary>
/// Puts the composite playfield and the sidebar on the screen without copying them into the
/// visible surface first. Used when the view is not shaken or zoomed.
/// </summary>
void Video_Present_Playfield(void)
{
	if (!_Initialized || _Presenting || CompositeSurface == NULL) {
		return;
	}
	_ShellPresent = false;
	_MoviePresent = false;

	/*
	 * GPU world view: a present that comes while a frame is being recorded (from a message pump
	 * inside the render) would show the world with only the sprites recorded so far over a
	 * half-redrawn overlay. It waits; the frame stays marked and the render's own present shows
	 * it. Only ever true with the view on.
	 */
	if (GpuSprite_Is_Recording()) {
		GpuSprite_Note_Mid_Frame_Present();
		return;
	}

	DSurface * map = (DSurface *)CompositeSurface;
	void * mappixels = map->Get_Buffer();
	if (mappixels == NULL) {
		return;
	}

	int mapwidth = map->Get_Width();
	int mapheight = map->Get_Height();
	if (mapheight != VideoModeHeight) {
		return;
	}

	int mapx = 0;
	if (!Options.IsSidebarOnRight && !Debug_Map && SidebarSurface != NULL) {
		mapx = SidebarSurface->Get_Width();
	}

	if (mapx + mapwidth > VideoModeWidth) {
		return;
	}

	Maybe_Enable_Benchmark_Profiler();
	_Presenting = true;
	if (_CompareCapturePending && _CompareApplyFn != nullptr) {
		int ref_pitch = 0;
		uint16_t * ref_pixels = GpuCompare_Begin_Cpu_Reference(
			_CompareSimFrame,
			mapx,
			mapwidth,
			mapheight,
			map->Stride(),
			mappixels,
			_CompareClipX,
			_CompareClipY,
			_CompareClipW,
			_CompareClipH,
			&ref_pitch);
		if (ref_pixels != nullptr) {
			_CompareApplyFn(ref_pixels, ref_pitch, _CompareClipX, _CompareClipY, _CompareClipW, _CompareClipH);
		}
		_CompareCapturePending = false;
	}

	BStart(BENCH_PRESENT_UPLOAD);
	// Where the playfield's frame pixels are, should the GPU world view need some of them again.
	Backend_Set_Frame_Source(mapx, 0, mapwidth, mapheight, mappixels, map->Stride());
	DSurface * side = nullptr;
	int sidex = 0;
	if (!Debug_Map && SidebarSurface != NULL && mapwidth < VideoModeWidth) {
		DSurface * candidate = (DSurface *)SidebarSurface;
		if (candidate->Get_Buffer() != NULL && candidate->Get_Height() == VideoModeHeight) {
			side = candidate;
			sidex = Options.IsSidebarOnRight ? mapwidth : 0;
		}
	}
	CompositeDirty_Upload_Playfield(mapx, map, side, sidex);
	Ui_Send_Mask(mapx, true);
	Zoom_Send(mapx);
	BEnd(BENCH_PRESENT_UPLOAD);

	Update_Overlay_Exclusions();
	BStart(BENCH_PRESENT_SUBMIT);
	Backend_Submit_Present(_ScaleInfo.DestX, _ScaleInfo.DestY, _ScaleInfo.DestWidth, _ScaleInfo.DestHeight, Backend_Scale_Mode(), true);
	BEnd(BENCH_PRESENT_SUBMIT);
	_Presenting = false;

	_PlayfieldPresent = true;
	_FrameIsDirty = false;
	if (Backend_Take_Device_Recovered()) {
		CompositeDirty_Reset();
		Video_Mark_Dirty();
	}
	_LastPresentTime = timeGetTime();
}


// A checksum benchmark shows every frame it draws: its frame images are taken by frame number, and a present
// skipped by the wall clock would leave the image of another frame on screen.
// The preview recorder steps the picture by hand, so each one it draws is shown too.
static bool Every_Frame_Presented(void)
{
	return(PreviewFilm::Running || (Spawner_Benchmark_Frames() > 0 && Spawner_Frame_Checksum()));
}


/// <summary>
/// Puts the visible surface on the screen if it has changed and the display is ready for
/// another frame.
/// A skipped present leaves the frame marked, so the next one shows the newest content.
/// This never waits: the game loop is not paced by presentation.
/// </summary>
static void Present_Current_If_Due(bool require_dirty, unsigned int interval_ms)
{
	// A message pump or an overlay asks in the middle of a load, and the surfaces are empty by then.
	if (LivePlay::Is_Between_Pictures()) {
		return;
	}

	bool const screenshot_pending = Backend_Has_Pending_Screenshots();
	bool const clip_active = ClipCapture_Is_Capture_Active();
	// The holotable's exit fade runs over the 16-bit screen after it: those frames are due as well.
	if (require_dirty && !_FrameIsDirty && !screenshot_pending && !clip_active && !GpuShell_Fading()) {
		return;
	}

	unsigned int const now = timeGetTime();
	if (Present_Should_Skip(now - _LastPresentTime, interval_ms, Every_Frame_Presented(), screenshot_pending)) {
		return;
	}

	if (_MoviePresent && GpuMovie_Is_Active()) {
		Video_Present_Movie();
	} else if (_ShellPresent) {
		Video_Present_Shell();
	} else if (_PlayfieldPresent && !_ZoomPopup && _dialog_count <= 0) {
		Video_Present_Playfield();
	} else {
		Video_Present();
	}
}


void Video_Present_If_Dirty(void)
{
	Present_Current_If_Due(true, _PresentInterval);
}


void Video_Present_Surface_Now(Surface * surface)
{
	if (!_Initialized || surface == NULL) {
		return;
	}
	Update_Visible_Surface(surface);
	Video_Present();
}


/// <summary>
/// Puts the composite playfield on the screen if it has changed and the display is ready for
/// another frame.
/// </summary>
void Video_Present_Playfield_If_Dirty(void)
{
	bool const screenshot_pending = Backend_Has_Pending_Screenshots();
	if (!_FrameIsDirty && !screenshot_pending) {
		return;
	}

	Video_Present_Playfield();
}


/// <summary>
/// Presents on a keepalive (~30 Hz) cadence when nothing else dirtied the frame so
/// hooked overlays (e.g. DiscordHook64.dll) keep receiving present calls while paused or idle.
/// </summary>
void Video_Present_Keepalive(void)
{
	if (!_Initialized || _Presenting || GpuSprite_Is_Recording()) {
		return;
	}

	Present_Current_If_Due(false, 33u);
}


/// <summary>
/// Reports where the game's frame is drawn inside the window.
/// </summary>
VideoScaleInfo const & Video_Get_Scale_Info(void)
{
	return(_ScaleInfo);
}


void Video_Refresh_Gpu_Profiler(void)
{
	Backend_Set_Gpu_Profiler(_GpuProfilerSetting || Spawner_Benchmark_Frames() > 0 || PerfMon::Wants_Gpu_Profiler());
}


/// <summary>
/// Compares two display modes by width and then height.
/// </summary>
static int __cdecl Compare_Modes(void const * left, void const * right)
{
	int const * lhs = (int const *)left;
	int const * rhs = (int const *)right;

	if (lhs[0] != rhs[0]) {
		return(lhs[0] - rhs[0]);
	}
	return(lhs[1] - rhs[1]);
}


/// <summary>
/// Collects the display resolutions that fall within the given bounds.
/// Only the sizes matter; the desktop decides the color depth, and duplicates that differ
/// only by refresh rate are reported once.
/// </summary>
/// <param name="minwidth">The narrowest mode to report.</param>
/// <param name="minheight">The shortest mode to report.</param>
/// <param name="maxwidth">The widest mode to report.</param>
/// <param name="maxheight">The tallest mode to report.</param>
/// <returns>A caller owned array of width and height pairs ending in a zero pair, or NULL
/// when nothing matched.</returns>
int * EnumDisplayModes(int minwidth, int minheight, int maxwidth, int maxheight)
{
	DEVMODE devmode;
	int count = 0;
	int capacity = 0;
	int * modes = NULL;

	for (int pass = 0; pass < 2; pass++) {

		count = 0;

		for (int index = 0; ; index++) {
			memset(&devmode, 0, sizeof(devmode));
			devmode.dmSize = sizeof(devmode);

			if (!EnumDisplaySettings(NULL, index, &devmode)) {
				break;
			}

			int width = (int)devmode.dmPelsWidth;
			int height = (int)devmode.dmPelsHeight;

			if (width < minwidth || width > maxwidth || height < minheight || height > maxheight) {
				continue;
			}

			if (modes != NULL) {
				// The list is being filled from a second enumeration; should it have
				// grown since the one that sized the array, the extra modes are dropped.
				if (count >= capacity) {
					break;
				}
				modes[count * 2] = width;
				modes[count * 2 + 1] = height;
			}
			count++;
		}

		if (modes != NULL) {
			break;
		}

		if (count == 0) {
			return(NULL);
		}

		capacity = count;
		modes = new int[(count + 1) * 2];
	}

	qsort(modes, count, sizeof(int) * 2, Compare_Modes);

	// The same size is listed once per refresh rate and color depth it supports.
	int unique = 0;
	for (int index = 0; index < count; index++) {
		if (unique == 0 || modes[unique * 2 - 2] != modes[index * 2] || modes[unique * 2 - 1] != modes[index * 2 + 1]) {
			modes[unique * 2] = modes[index * 2];
			modes[unique * 2 + 1] = modes[index * 2 + 1];
			unique++;
		}
	}

	modes[unique * 2] = 0;
	modes[unique * 2 + 1] = 0;
	return(modes);
}
