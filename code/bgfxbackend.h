/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The renderer's private interface. Only bgfxbackend.cpp includes bgfx, so no bgfx type
// appears here and no other translation unit needs the library's headers or its build
// settings. video.cpp is the only caller.

#pragma once

#include <string>

#include "nativewindow.hh"


enum BackendRenderer {
	BACKEND_RENDERER_AUTO,
	BACKEND_RENDERER_D3D11,
	BACKEND_RENDERER_D3D12,
	BACKEND_RENDERER_VULKAN,
	BACKEND_RENDERER_OPENGL,
};


enum BackendScaleMode {
	BACKEND_SCALE_NEAREST,
	BACKEND_SCALE_LINEAR,
	BACKEND_SCALE_PIXELART,
};


enum VisualMode {
	VISUAL_MODE_MODERN_HD = 0,
	VISUAL_MODE_CLASSIC_1999 = 1,
};


// Drawable sizes are physical pixel dimensions supplied by the application shell.
bool Backend_Init(NativeWindow const & window, int drawablewidth, int drawableheight, BackendRenderer renderer, bool vsync);
void Backend_Shutdown(void);

bool Backend_Set_Frame_Size(int width, int height);
void Backend_On_Resize(int drawablewidth, int drawableheight);
void Backend_Set_VSync(bool vsync);
// 3D Anti-Aliasing & Filtering Suite (aa3d.h):
// aa_mode (0 Off, 1 FXAA, 2 SMAA), aniso_mode (0 Off, 1 16x Soft, 2 16x Sharp, 3 16x Crisp), sharpen_3d (0..100 step 10).
// Safe to call before Backend_Init; updates BGFX_RESET_MAXANISOTROPY and GpuMesh anisotropy live.
void Backend_Set_AA3D(int aa_mode, int aniso_mode, int sharpen_3d);

// AA3D::SceneDensity: whether the zoomed scene is drawn with the world target's pixels (sceneview.h).
void Backend_Set_Scene_Density(int mode);
// HDR10 output (hdrencode.h): mode is HdrEncode::Mode, paper_white and peak the [Video] HdrPaperWhite and
// HdrPeakBrightness settings in nits (0 = what Windows or the display reports, peak -1 = no highlight
// expansion). Followed from the next present on; the display is re-read about once a second.
void Backend_Set_Hdr(int mode, int paper_white, int peak);
// [Debug] HdrProbeDump: the one-time back-buffer probe after a switch to HDR10 also writes HDRPROBE.BIN.
// [Debug] HdrFlashShowCopy (evidence tooling): on a present with a lightning flash the encode shows the
// pre-flash copy where the map puts it, at paper white, in place of the frame.
void Backend_Set_Hdr_Probe_Dump(bool dump, bool show_flash_copy = false);
struct BackendHdrStatus
{
	bool Active = false;		// The back buffer is HDR10 now.
	bool RendererOk = false;	// The renderer can give HDR10 (Direct3D 11 or 12).
	bool DisplayHdr = false;	// The window's display is in HDR mode.
	float PaperWhite = 0.0f;	// In use, nits.
	float Peak = 0.0f;
	float SystemWhite = 0.0f;	// Windows' SDR content brightness, 0 when unknown.
	float DisplayPeak = 0.0f;	// The display's reported peak, 0 when unknown.
};
void Backend_Get_Hdr_Status(BackendHdrStatus * status);

inline VisualMode Backend_Set_Visual_Mode(VisualMode) { return VISUAL_MODE_MODERN_HD; }
inline VisualMode Backend_Get_Visual_Mode(void) { return VISUAL_MODE_MODERN_HD; }
inline VisualMode Backend_Toggle_Visual_Mode(void) { return VISUAL_MODE_MODERN_HD; }

// Uploads the frame and presents it. The pixels are 16 bit 565 and stay owned by the
// caller; they are consumed before this returns.
void Backend_Present(void const * pixels, int pitch, int destx, int desty, int destwidth, int destheight, BackendScaleMode mode, bool battlefield);
void Backend_Update_Rect(int x, int y, int width, int height, void const * pixels, int pitch);
void Backend_Submit_Present(int destx, int desty, int destwidth, int destheight, BackendScaleMode mode, bool battlefield);
bool Backend_Frame_Is_565(void);
void Backend_Set_Gpu_Profiler(bool enabled);
// bgfx's frame stats overlay (CPU and GPU frame time, draw calls), drawn over everything.
void Backend_Set_Stats_Overlay(bool enabled);
double Backend_Gpu_Time_Ms(void);
// Logging only: total time spent in bgfx::frame() and how many calls since the last take (then reset).
void Backend_Take_Frame_Call_Stats(double * total_ms, unsigned int * count);
// Logging only: zoomed presents' screen interface since the last take (then reset): tiles handed in, texture
// updates made, joined updates skipped as unchanged, and calls (one per zoomed present).
void Backend_Take_Screen_Ui_Stats(unsigned int * tiles, unsigned int * updates, unsigned int * skipped, unsigned int * calls);
bool Backend_Gpu_Post_Available(void);
bool Backend_Gpu_Weather_Available(void);	// GPU weather layer and grade (gpupost.cpp) can be drawn.

// Cloud shadows (and dust storm haze) are drawn by the GPU at present time over a region of the
// frame (frame-texture pixels). Each layer's texture coordinates are an affine map of the
// region's pixel offset (x, y): uv[0..5] = { u0, du/dx, du/dy, v0, dv/dx, dv/dy }, which lets
// the caller lay the tileable noise on the isometric ground plane and anchor it to the world.
// cloud_strength is 0 (no effect) .. 1 (texture fully applied) of a multiply; dust_strength is
// 0 .. 1 of a warm sandy haze. The overlay is drawn only while it keeps being refreshed (it
// lapses after a few presents) unless it is held (see Backend_Hold_Cloud_Overlay).
void Backend_Set_Cloud_Overlay(int x, int y, int width, int height, float const * cloud_uv, float cloud_strength, float const * dust_uv, float dust_strength);
void Backend_Set_Dust_Layer2(float const * dust_uv2);
// Fair-weather cloud patches (weather_audit.md section 11), drawn with the cloud overlay (same
// region, freshness and hold) just before the overcast layer: uv as above, strength 0 .. 1 of the
// same multiply, core / edge the shares of the ground under a patch's dark core / its soft edge.
// uv NULL turns them off.
void Backend_Set_Fair_Clouds(float const * uv, float strength, float core, float edge);
// The storm haze draws as a blizzard white-out (snow theater) instead of a dust storm.
void Backend_Set_Storm_Blizzard(bool blizzard);
// Daylight scale (0 night .. 1 day) for the dust storm and blizzard veils.
void Backend_Set_Storm_Daylight(float scale);
// True while rendering a snow theatre tactical view so HDR10 uses the snow knee and peak cap.
void Backend_Set_Hdr_Snow(bool snow);
// GPU world view: the sky cloud layer (skyclouds.h) over a region of the frame, uv as above, alpha the opacity of a
// wisp's core (0 draws nothing) and rgb its colour. Drawn over the world's weather, glows and flashes and under the
// soft shroud and the interface; it lapses and is held with the cloud overlay. uv NULL turns it off.
void Backend_Set_Sky_Clouds(int x, int y, int width, int height, float const * uv, float alpha, float const * rgb);

// While held, the last overlay keeps being drawn on every present without being refreshed:
// used while the in-game menus are up, so the paused tactical view behind them keeps its
// clouds (frozen, since nothing advances them). Releasing it lets the overlay lapse again.
void Backend_Hold_Cloud_Overlay(bool hold);

// GPU light overlay: soft additive glows (structure lamps and the like) drawn at present time at the
// presented resolution, so they are smooth rather than cell sized. Positions and radii are frame
// pixels; the glow is an ellipse RadiusX by RadiusY (2:1 on the isometric ground plane) with a
// smooth falloff, and Red/Green/Blue are the 0..1 peak added to the frame. Render-only. The overlay
// lapses after a few presents unless refreshed, and is held together with the clouds.
#define BACKEND_MAX_LIGHTS 8192
struct BackendLight
{
	float X;
	float Y;
	float RadiusX;
	float RadiusY;
	float Red;
	float Green;
	float Blue;
};
void Backend_Set_Light_Overlay(BackendLight const * lights, int count);

// Frame rectangles (x, y, w, h per entry; UI such as dialogs and menus painted over the
// battlefield) that the cloud/dust and shroud overlays must leave untouched. Replaced each call.
#define BACKEND_MAX_OVERLAY_EXCLUSIONS 16
void Backend_Set_Overlay_Exclusions(int const * rects, int count);
void Backend_Set_Overlay_Brightness(float brightness);

// Soft shroud (shroudfx.cpp): a BGRA8 mask laid on the iso ground plane through the same affine
// uv map as the clouds, drawn as dst = rgb * haze + dst * alpha over a region of the frame.
// Set_Shroud_Mask_Size returns 0 when unavailable, 1 when the texture already had that size,
// 2 when it was (re)created and the caller must upload the whole mask. The overlay lapses
// after a few presents unless refreshed, and is held together with the clouds.
bool Backend_Shroud_Overlay_Available(void);
int Backend_Set_Shroud_Mask_Size(int width, int height);
void Backend_Update_Shroud_Mask(int x, int y, int width, int height, unsigned int const * texels, int pitch);
// The soft shroud's wide tail: RG8 coverage (r shroud, g fog), same size and texel grid as the mask, on
// fs_shroud.sc stage 2. Size 0 destroys it. Returns as Set_Shroud_Mask_Size.
int Backend_Set_Shroud_Wide_Size(int width, int height);
void Backend_Update_Shroud_Wide(int x, int y, int width, int height, unsigned short const * texels, int pitch);
// Constants for fs_shroud.sc (36 floats: u_shMask, u_shEdge, u_shBorder, u_shRamp, u_shApron, u_shInner, u_shOuter, u_shOpen, u_shHaze), see shroudfx.cpp.
void Backend_Set_Shroud_Params(float const * params);
void Backend_Set_Shroud_Overlay(int x, int y, int width, int height, float const * uv, float hazer, float hazeg, float hazeb);

// GPU world view (Stage 5, first slice; gputerrain.h): the frame rectangle the world target is
// drawn over, in place of the CPU composite, after the scene upload and before the post and
// light/cloud/shroud overlay views, cut around the overlay exclusions. It lapses after a few
// presents unless refreshed, is held together with the clouds, and is skipped (the CPU frame is
// shown as before) whenever the world target has no finished frame of the same size.
void Backend_Set_Gpu_World_Rect(int x, int y, int width, int height);
void Backend_Set_World_Shake(int shake_x, int shake_y);
void Backend_Set_Map_Clip(bool on, int x, int y, int width, int height);
// GPU world view, slice 2: whether the CPU composite inside the world rectangle holds only the
// overlay set over the given 565 key (then it is drawn keyed over the world target and uploaded
// in full where it changed). Set once per rendered frame by GScreenClass::Render.
void Backend_Set_World_Overlay(bool keyed, unsigned int key565);

// Interface protection on the normal display path (weather_audit.md section 9; video.cpp builds
// it). count tiles, each tile_size x tile_size frame pixels at most: rects holds x, y, w, h per
// tile (frame pixels), masks tile_size * tile_size bytes per tile (row pitch tile_size, nonzero =
// interface pixel). Replaces the previous set; count 0 clears it. Kept for later presents until
// replaced. Where set, the presenter puts the frame's own pixel back after every weather operation.
void Backend_Set_Ui_Mask(int const * rects, unsigned char const * masks, int count, int tile_size);

// Camera zoom (observerzoom.cpp). While on, the part of the tactical view in the source rectangle
// (sx, sy, sw, sh, fractional frame pixels) is magnified over the destination rectangle (the whole
// tactical area) as the last step of the scene, point sampled at a whole factor on whole pixels and
// sharp bilinear otherwise, and the screen interface set by Backend_Set_Screen_Ui goes back on over
// it at native size. Off: nothing changes.
void Backend_Set_Tactical_Zoom(bool on, float sx, float sy, float sw, float sh, int dx, int dy, int dw, int dh);

// Camera zoom under a pop-up (a dialog or shell screen up, _dialog_count > 0). While set, the zoom
// does not magnify the frame, which holds the pop-up: the battlefield is the last zoomed frame
// presented without a pop-up, dimmed by the overlay brightness, and only the overlay exclusion
// rectangles go over it, unscaled. With no exclusion the frame is presented unzoomed.
void Backend_Set_Tactical_Zoom_Popup(bool popup, bool allow_empty_exclusions = false);

// The world filter of the camera zoom (worldfilter.h): the experimental filter ([Developer] WorldScaler), the
// sharpening in percent ([Developer] WorldSharpen, 0 off; both act only in Developer mode, devoptions.h) and the debug paint ([Debug] WorldFilterDebug). With
// no filter and no sharpening the zoom draws exactly as before.
void Backend_Set_World_Filter(int scaler, int sharpen_percent, bool debug);
void Backend_Set_Zoom_Detail_Debug(bool paint, int every, bool small_page);	// Full-detail structures (zoomdetail.h, ZoomDetail_Set_Debug).

// The shown part's top left in absolute map pixels (observerzoom.cpp), for Pixel AA's still scroll.
void Backend_Set_World_Filter_Origin(double map_x, double map_y, bool gliding);

// Forgets the held zoomed frame (a new match or a loaded game).
void Backend_Forget_Tactical_Zoom(void);

// The screen interface of the frame (messages, tooltips, buttons over the battlefield) while the
// tactical view is zoomed: count tiles laid out as in Backend_Set_Ui_Mask, with the tile's 565
// pixels beside its mask. The game takes these pixels out of the frame, so only this layer shows
// them, unmagnified. count 0 clears it.
void Backend_Set_Screen_Ui(int const * rects, unsigned short const * pixels, unsigned char const * masks, int count, int tile_size);

// The frame pixels of the present being prepared (16 bit 565, owned by the caller and unchanged
// until Backend_Submit_Present returns): where (x, y, width, height) of the frame texture comes
// from. While the GPU world view is active, Backend_Update_Rect defers its uploads to the submit
// and leaves out the parts the world target covers on that present; when a later present does
// not cover them, they are uploaded again from this source. Cleared by every submit.
void Backend_Set_Frame_Source(int x, int y, int width, int height, void const * pixels, int pitch);

// Chooses before Backend_Init whether the renderer runs on its own thread (the default; the hidden
// [Debug] RenderThread key). Ignored for backends other than Direct3D. Backend_Render_Thread_Active
// tells what was chosen. The game thread stays bgfx's API thread: every Backend_ and Gpu*_ call
// belongs to it.
void Backend_Set_Render_Thread(bool wanted);
bool Backend_Render_Thread_Active(void);

char const * Backend_Renderer_Name(void);

// Saves part of the next presented frame as a half-size 24-bit BMP. The crop is given in
// frame coordinates and scaled to the drawable if the two differ.
void Backend_Set_Screenshot_Full(bool full);
void Backend_Request_Screenshot(char const * path, int x, int y, int width, int height, int framewidth, int frameheight);
bool Backend_Request_Screenshot_Report(char const * path, char const * display_name);
bool Backend_Request_Screenshot_Report(char const * path, char const * display_name, int x, int y, int width, int height, int framewidth, int frameheight, bool copy_clipboard = false, bool trim_letterbox = false, bool map_from_game_frame = false);
// Captures the pre-UI battlefield target (RT_SCENE before VIEW_WORLD_UI, or _ZoomTarget before VIEW_ZOOM_UI)
// cropped to the tactical viewport in frame pixels, with zero flicker and identical SDR/HDR output.
bool Backend_Request_Clean_Screenshot_Report(char const * path, char const * display_name, int x, int y, int width, int height, int framewidth, int frameheight, bool copy_clipboard = false);
// Presentation-only overlay drawn in VIEW_PRESENT for area-selection screenshot drags (never modifies simulation).
void Backend_Set_Area_Select_Overlay(bool active, bool dragging, int x0, int y0, int x1, int y1, int framewidth, int frameheight);
// Presentation-only GPU NV12 downscale + 3-slot async read-back for video clips (reads finished SDR+UI frame).
void Backend_Set_Clip_Capture(bool active, int width, int height, int fps);
void Backend_Set_Clip_Rec_Badge(bool active, bool paused, int elapsed_ms);
void Backend_Clip_Discard_In_Flight(void);
bool Backend_Is_Screenshot_Path_Pending(char const * path);
bool Backend_Take_Screenshot_Status(bool & ok, std::string & display_name);
// With a render thread the file is written a frame or so after the present that carried the request.
// Waits up to timeout_ms for every request so far to be written; false if some still are not.
bool Backend_Wait_Screenshots(int timeout_ms);
// The scene target the GPU passes draw into (the holotable among them) exists or can be made; false when
// it cannot (out of video memory at a large frame), where only a direct present is possible.
bool Backend_Scene_Target_Ready(void);
bool Backend_Has_Pending_Screenshots(void);
// True while at least one player-reported screenshot has not yet been read back from the GPU.
bool Backend_Has_Uncaptured_Player_Screenshot(void);
bool Backend_Take_Device_Recovered(void);
