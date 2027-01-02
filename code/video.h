/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "nativewindow.hh"


// How the presented frame is filtered when the window is larger than it.
enum VideoScaleMode {
	VIDEO_SCALE_NEAREST,
	VIDEO_SCALE_LINEAR,
	VIDEO_SCALE_PIXELART,
};


// Where the game's frame lands inside the window. The frame keeps its aspect ratio, so
// the destination is centered and the window may show bars on two of its sides.
// Drawable dimensions and the destination rectangle are measured in physical pixels.
struct VideoScaleInfo
{
	int GameWidth;
	int GameHeight;
	int DrawableWidth;
	int DrawableHeight;
	int DestX;
	int DestY;
	int DestWidth;
	int DestHeight;
	float ScaleX;
	float ScaleY;
};


bool Video_Init(NativeWindow const & window, int drawablewidth, int drawableheight, int refreshrate);
void Video_Shutdown(void);

bool Video_Set_Mode(int width, int height);
void Video_On_Resize(int drawablewidth, int drawableheight);
void Video_Set_Refresh_Rate(int refreshrate);

void Video_Mark_Dirty(void);
void Video_Set_Playfield_Present(bool playfield);
bool Video_Get_Playfield_Present(void);
void Video_Present(void);
void Video_Present_If_Dirty(void);
class Surface;
void Video_Present_Surface_Now(Surface * surface);
void Video_Present_Playfield(void);
void Video_Present_Playfield_If_Dirty(void);
void Video_Present_Keepalive(void);
// The holotable shell (gpushell.h): whether it can draw, and a present of its frame alone, with no
// surface upload. Returns true when the device was recreated and every shell layer must be sent again.
bool Video_Shell_Available(void);
bool Video_Present_Shell(void);
// The last present was the holotable's (Video_Present_Shell), not a 16-bit frame.
bool Video_Shell_Presenting(void);
// The holotable has handed its frame over to the 16-bit surface (or is gone): a present that falls due now
// shows the 16-bit surface, not the holotable frame again.
void Video_Shell_Stop(void);
// Full-screen GPU movie presentation (gpumovie.h): draws into the scene target with no 16-bit
// surface upload. Returns true when the device was recreated during the present.
bool Video_Movie_Available(void);
bool Video_Present_Movie(void);
void Video_Movie_Stop(void);
void Video_Apply_Display_Options(void);
// HDR10 output as the options screen shows it (bgfxbackend.cpp follows the display and the settings).
struct VideoHdrStatus
{
	bool Active = false;		// The game is sending HDR10 now.
	bool Available = false;		// The renderer can (Direct3D 11 or 12).
	bool DisplayHdr = false;	// Windows runs the game's display in HDR.
	float SystemWhite = 0.0f;	// Windows' SDR content brightness in nits, 0 when unknown.
	float DisplayPeak = 0.0f;	// The display's reported peak in nits, 0 when unknown.
};
VideoHdrStatus Video_Hdr_Status(void);
bool Video_Frame_Is_565(void);
double Video_Gpu_Time_Ms(void);
bool Video_Gpu_Post_Available(void);

struct GpuGlow;
struct GpuHazeParams;
struct GpuHazeSource;
using VideoCompareCpuApplyFn = void (*)(unsigned short * buffer, int pitch, int clip_x, int clip_y, int clip_w, int clip_h);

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
	VideoCompareCpuApplyFn compare_apply_fn);

// GPU weather layer and world grade (gpupost.h); the frame is in composite surface pixels and is
// moved beside the sidebar like the other overlays. Render-only.
struct GpuWeatherFrame;
bool Video_Gpu_Weather_Available(void);
void Video_Set_Weather(GpuWeatherFrame const & frame);

/*
 * Interface scopes (weather_audit.md section 9): the weather grade, clouds, dust veil and
 * lightning flash never touch the interface. Wrap every interface or tracer draw into the
 * composite in a scope, and before drawing name the composite pixels it may touch (a generous
 * rectangle or a line with padding). Scopes nest; the outermost one counts.
 *
 * Normal display path: the pixels a scope changes become interface pixels, unless something
 * outside a scope (the world) is drawn over them later; at present the presenter puts those
 * pixels back as drawn, after every weather operation. Pixels a scope draws outside what it
 * named stay graded (never the reverse: the world is never left ungraded). GPU world view: the
 * interface sprites recorded inside a scope go to a layer drawn after the weather (gpusprite.h).
 *
 * Video_Ui_Begin_Frame starts a rendered frame (after the foreground restore, before the first
 * scope). Coordinates are composite surface pixels. Render-only; costs nothing when no scope
 * names anything, and a copy and a compare of the named 32 x 32 tiles otherwise.
 */
class Surface;
void Video_Ui_Begin_Frame(Surface * composite);
// Call before a frame is rendered: the battlefield brightness of any screen open over it, as the next present will have it.
void Video_Sync_Overlay_Brightness(void);
void Video_Ui_Scope_Open(void);
void Video_Ui_Scope_Rect(int x, int y, int width, int height);
void Video_Ui_Scope_Line(int x0, int y0, int x1, int y1, int pad);
void Video_Ui_Scope_Close(void);

// Camera zoom (observerzoom.cpp). The shown rectangle is the part of the composite, in fractional
// pixels inside the drawn view, that is magnified over the full one; equal sizes turn it off.
void Video_Set_Tactical_Zoom(float shownx, float showny, float shownwidth, float shownheight, int fullx, int fully, int fullwidth, int fullheight);
// The shown part's top left in absolute map pixels, for the world filter's still scroll (worldfilter.h).
void Video_Set_Tactical_Zoom_Origin(double map_x, double map_y, bool gliding);
// A new match or load: the zoom is off until published again, and the held zoomed frame is forgotten.
void Video_Reset_Tactical_Zoom(void);
// A map is loaded: the targets of every stop of the zoom are made with its first picture.
void Video_Match_Begins(void);
// Marks the interface scope drawn over the finished battlefield (buttons, messages, tooltip):
// while the view is zoomed, what it draws is kept at native size instead of being magnified.
void Video_Ui_Screen_Layer(bool on);
bool Video_Ui_Lifts_Composite_Rect(int x, int y, int width, int height);

struct VideoUiScope
{
	VideoUiScope(void) { Video_Ui_Scope_Open(); }
	~VideoUiScope(void) { Video_Ui_Scope_Close(); }
	VideoUiScope(VideoUiScope const &) = delete;
	VideoUiScope & operator=(VideoUiScope const &) = delete;
};

// GPU cloud shadows over a rectangle of the composite (playfield) surface; see bgfxbackend.h.
void Video_Set_Cloud_Overlay(int x, int y, int width, int height, float const * cloud_uv, float cloud_strength, float const * dust_uv, float dust_strength);
void Video_Hold_Cloud_Overlay(bool hold);
void Video_Set_Sky_Clouds(int x, int y, int width, int height, float const * uv, float alpha, float const * rgb);
void Video_Set_Zoom_Popup(bool popup);
void Video_Set_Light_Overlay(struct BackendLight const * lights, int count, int x, int y);

// GPU soft shroud mask and overlay (shroudfx.cpp); see bgfxbackend.h.
bool Video_Shroud_Overlay_Available(void);
int Video_Set_Shroud_Mask_Size(int width, int height);
void Video_Update_Shroud_Mask(int x, int y, int width, int height, unsigned int const * texels, int pitch);
int Video_Set_Shroud_Wide_Size(int width, int height);	// The soft shroud's wide tail (bgfxbackend.h).
void Video_Update_Shroud_Wide(int x, int y, int width, int height, unsigned short const * texels, int pitch);
void Video_Set_Shroud_Params(float const * params);	// 36 floats for fs_shroud.sc (bgfxbackend.h).
void Video_Set_Shroud_Overlay(int x, int y, int width, int height, float const * uv, float hazer, float hazeg, float hazeb);

// GPU world view (gputerrain.h): the only world renderer. Video_Init fails when it cannot start and
// Video_Gpu_World_Start_Failed then says so. The rectangle is the tactical view in composite surface pixels.
bool Video_Gpu_World_Start_Failed(void);
bool Video_Gpu_World_Active(void);
void Video_Set_Gpu_World_Rect(int x, int y, int width, int height);
void Video_Set_Map_Clip(bool on, int x, int y, int width, int height);

VideoScaleInfo const & Video_Get_Scale_Info(void);
void Video_Refresh_Gpu_Profiler(void);

int * EnumDisplayModes(int minwidth, int minheight, int maxwidth, int maxheight);
