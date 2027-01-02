/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The holotable shell's GPU pass: the backdrop, viewport ground, deck, dome, pulses and corona
// in one full-frame shader, then the shell's 2D layers (premultiplied textures, fills and the
// viewport scanlines) in the order the shell lists them. Drawn into the scene target at the end
// of VIEW_POST_OVERLAYS, only for a present made by Video_Present_Shell. Presentation only: it
// never reads or writes game state. No bgfx type appears here.

#pragma once

#include "holoanim.h"

#include <cstdint>

// Design units (3840 x 2160) unless a field says css (the preview's 1920 x 1080 stage).
struct HoloRectType {
	float X = 0.0f, Y = 0.0f, W = 0.0f, H = 0.0f;
};

enum HoloLayerType {
	HOLO_PAGE_A,
	HOLO_PAGE_B,
	HOLO_HUD,
	HOLO_GLOBE_LABELS,
	HOLO_ORDER_LABEL,
	HOLO_ARCHIVE_LABELS,
	HOLO_MODAL,
	HOLO_EXIT,
	HOLO_FEED_0,
	HOLO_FEED_1,
	HOLO_FEED_2,
	HOLO_CHIP_BOARD,
	HOLO_CHIP_OVERLAY,
	HOLO_ARCHIVE_LAYER,
	HOLO_ARCHIVE_THUMB_0,
	HOLO_ARCHIVE_THUMB_1,
	HOLO_ARCHIVE_THUMB_2,
	HOLO_ARCHIVE_THUMB_3,
	HOLO_ARCHIVE_LOOP,
	HOLO_ARCHIVE_MAP,
	HOLO_WORDMARK,
	HOLO_STARTUP,
	HOLO_CAMPAIGN_STAGE,
	HOLO_HUD_SUPER,
	HOLO_INGAME_MODAL,
	HOLO_INGAME_PREVIOUS,
	HOLO_SPIN_GDI,
	HOLO_SPIN_NOD,
	HOLO_SPIN_EVA,
	HOLO_SPIN_CABAL,
	HOLO_SPIN_GDI_FS,
	HOLO_SPIN_NOD_FS,
	HOLO_SPRITE_0,
	HOLO_SPRITE_COUNT = 24,
	HOLO_LAYER_COUNT = HOLO_SPRITE_0 + HOLO_SPRITE_COUNT
};

enum HoloDrawKind {
	HOLO_DRAW_TEXTURE,	// a premultiplied layer, 1:1
	HOLO_DRAW_FILL,		// a straight ARGB colour
	HOLO_DRAW_SCAN,		// the viewport scanlines
	HOLO_DRAW_FEED,		// an opaque layer, scaled
	HOLO_DRAW_CROSSFADE,	// single-pass mix from Layer (0) to AltLayer (1) by Opacity
	HOLO_DRAW_ARCHIVE_CARD,	// GPU B&W silver-monochrome thumbnail with Ken Burns UVs & optional scanlines
	HOLO_DRAW_RADIAL		// GPU smooth elliptical radial gradient with sub-LSB IGN dither
};

struct HoloDrawType {
	int Kind = HOLO_DRAW_TEXTURE;
	int Layer = 0;
	int AltLayer = -1;
	HoloRectType Rect;			// where it goes
	float U0 = 0.0f, V0 = 0.0f, U1 = 1.0f, V1 = 1.0f;
	float Opacity = 1.0f;
	uint32_t Argb = 0;
};

int const HOLO_MAX_PULSES = 8;
int const HOLO_MAX_DRAWS = 96;

// Design-space bounds of controls that move independently of the live backdrop.
struct HoloLayoutType {
	HoloAnim::Panels Parts;
	uint32_t ModalFill = 0;
	HoloRectType Deck;
	static constexpr int MaxItems = 16;
	HoloRectType Items[MaxItems];
	int Count = 0;
	HoloRectType Sidebar;
	HoloRectType Popup;
	HoloRectType PopupOrigin;
	HoloRectType Lifted;                    // Control that moves from this page into its popup.
	HoloRectType Preview;
	bool Expanded = false;
	float Shade = 0.0f;
	static constexpr int Rows = 6;
	HoloRectType Groups[2][Rows];
};


struct HoloFrameType {
	bool Active = false;
	bool DrawBackdrop = true;			// A full-screen opaque movie covers the globe and page.
	float Time = 0.0f;
	float Scale = 1.0f, OffX = 0.0f, OffY = 0.0f;	// design units to device pixels

	uint32_t Page = 0x050708;			// 0xRRGGBB
	uint32_t Lattice = 0x4D223A2E;		// 0xAARRGGBB, straight
	bool LatticeOn = true;
	int PulseCount = 0;
	float Pulses[HOLO_MAX_PULSES][5] = {};	// css: head x, head y, tail x, tail y, alpha
	uint32_t PulseRgb = 0x74BC94;
	float Drift[2] = {};				// css: Gemini's lattice driftX, driftY, each wrapped on its pitch
	bool Streaks = false;				// Gemini's four travelling lattice streaks
	float Streak[4] = {};				// css: where each streak's lattice line crosses x = 0 (HoloDome::Streak_Intercept)
	HoloRectType Blur;					// css: a backdrop-filter box over the backdrop (the W3N box); W <= 0: none
	float BlurSigma = 0.0f;				// its blur(), css px

	HoloRectType Ground;				// css, the #vpbg box with its border; W <= 0: none
	uint32_t GroundIn = 0x091315, GroundOut = 0x040607, Rule = 0x232B32;

	bool DomeOn = false;
	bool CoronaOn = true;
	HoloRectType Clip;					// css
	float CX = 0.0f, CY = 0.0f, R = 1.0f;	// css
	float M[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
	float Apex[3] = {0, 0, 1};
	float Mono = 1.0f, Nod = 0.0f, Azimuth = 0.0f;
	float Neutral = 0.0f;		// 3-way theme weight: GDI = 1-Nod-Neutral, Nod = Nod, Unassigned = Neutral
	float Tiberium = 0.20f;		// MenuStudio constant mineral survey exposure
	float RotorAngle = 0.0f;	// Divided projector disc angle (radians)
	float DimGlobe = 1.0f;		// Multiplier applied to dome/rotor/corona behind subpages
	float ScanAlpha = 1.0f;		// 0/1 scanline overlay toggle
	float MapNod = 0.0f;		// Globe surface theme independent of UI chrome (campaign preview)
	float MapNeutral = 0.0f;
	float CampBox[4] = {};		// lonCenterDeg, latCenterDeg, invLonSpanDeg (0 = off), invLatSpanDeg
	float CampParams[4] = {};	// selSlot, hovSlot, showAll (0/1), opacity * (campNod ? -1 : 1)

	// The fade in (brief item 11): the last 16-bit frame, drawn over everything at this opacity.
	float Entry = 0.0f;
	float Cover = 0.0f;		// Time remaining as a fraction of the navigation duration.
	HoloAnim::Navigation Motion = HoloAnim::Navigation::Forward;
	HoloRectType Origin;
	HoloLayoutType Layout;
	HoloLayoutType PreviousLayout;
	HoloAnim::Panel Destination;
	float Dim = 0.0f;
	int PageStart = -1;		// Draws before the page are the live backdrop.

	int DrawCount = 0;
	HoloDrawType Draws[HOLO_MAX_DRAWS];
};

bool GpuShell_Init(void);
void GpuShell_Shutdown(void);
bool GpuShell_Ready(void);

struct GpuWeatherVertex;
bool GpuShell_Indicators_Ready(void);
void GpuShell_Submit_Indicators(uint16_t view, GpuWeatherVertex const * vertices, int quads,
	int x, int y, int width, int height, uint16_t depth, float const * depth_transform);

// Bumped by every Init: a shell that uploaded its layers under another generation uploads them again.
unsigned GpuShell_Generation(void);

void GpuShell_Set_Frame(HoloFrameType const & frame);
// Only a present made while armed draws the shell; a plain 16-bit present never shows a holo layer.
void GpuShell_Arm(bool armed);
// Draw the live scene in view, compose moving panels in navview, then take snapshots in blitview.
// scene and frametex are bgfx texture indices: the scene target and the 16-bit frame texture.
void GpuShell_Submit(uint16_t view, uint16_t pageview, uint16_t navview, uint16_t blitview, uint16_t scene, uint16_t frametex, int framewidth, int frameheight);
// Called after every bgfx::frame with the frame number it completed.
void GpuShell_On_Frame_End(uint32_t completed_frame);

// The hand-over to a 16-bit screen (brief 2.10). The next armed submit copies its finished frame
// twice: to a read-back (for the 16-bit surface the next screen darkens as its backdrop) and to the
// exit layer, which is drawn over the 16-bit presents that follow while it fades out.
void GpuShell_Request_Capture(void);
// True once the read-back of the requested capture has landed: 0xAARRGGBB, rows from the top.
bool GpuShell_Take_Capture(uint32_t const ** pixels, int * width, int * height);
void GpuShell_Start_Exit_Fade(double seconds);
// Snapshot the finished scene for the next navigation animation.
void GpuShell_Request_Cover(void);
bool GpuShell_Reverse_Cover(void);
// The exit fade is still running: a present is due even when nothing else changed.
bool GpuShell_Fading(void);

// Premultiplied 0xAARRGGBB pixels, tightly packed. A size change recreates the layer's texture.
void GpuShell_Upload(int layer, uint32_t const * pixels, int width, int height);
// Same, generating a full mip chain when width and height are powers of two (sampled anisotropically).
void GpuShell_Upload_Mipped(int layer, uint32_t const * pixels, int width, int height);
// A video frame as decoded: 16-bit pixels, pitch pixels apart (RGB565, or RGB555 when rgb555). Uploaded as a
// B5G6R5 texture where the renderer has one (no conversion on the CPU), else converted to BGRA8 here.
void GpuShell_Upload_16(int layer, uint16_t const * pixels, int pitch, int width, int height, bool rgb555);
// A video frame as the decoder gives it, NV12 (ShellVideoClass::Fetch_Nv12): width * height luma bytes, then
// width * height / 2 bytes of Cb Cr pairs. Uploaded as an R8 and an RG8 texture; the layer shader converts it
// (BT.709 or BT.601, full or limited range). A layer drawn as HOLO_DRAW_FEED.
void GpuShell_Upload_Nv12(int layer, uint8_t const * planes, int width, int height, bool bt709, bool fullrange);
// The size of a layer's texture (false: none).
bool GpuShell_Layer_Size(int layer, int * width, int * height);
// Re-uploads part of a layer whose size has not changed.
void GpuShell_Upload_Rect(int layer, uint32_t const * pixels, int stride, int x, int y, int width, int height);
bool GpuShell_Has_Layer(int layer);
void GpuShell_Drop_Layer(int layer);

// True 32-bit BGRA8 premultiplied overlay for in-game ShellScreen modals (bypasses RGB565 Frame16).
struct ModalLayoutType {
	uint32_t Fill = 0;
	HoloAnim::Panel Window;
	HoloAnim::Panel Region;
	HoloAnim::Panel Origin{0, 0, 0, 0};
	HoloAnim::Panel Popup{0, 0, 0, 0};
	HoloAnim::Panel PopupOrigin{0, 0, 0, 0};
	HoloAnim::Panel Preview{0, 0, 0, 0};
	HoloAnim::Panel Lifted{0, 0, 0, 0};
	HoloAnim::Panels Parts;
	bool Expanded = false;
	bool Root = false;
};

void GpuShell_Set_Ingame_Modal(uint32_t const * pixels, int width, int height, ModalLayoutType & layout,
	HoloAnim::Navigation motion, bool animate);
void GpuShell_Dismiss_Ingame_Modal(HoloAnim::Panel next, bool animate);
void GpuShell_Clear_Ingame_Modal(void);
bool GpuShell_Ingame_Modal_Active(void);
void GpuShell_Submit_Ingame_Modal(uint16_t view, int framewidth, int frameheight);

// True alpha-blended 32-bit BGRA8 overlay for the left-edge support power strip.
void GpuShell_Set_Hud_Super(uint32_t const * pixels, int stride, int x, int y, int width, int height);
void GpuShell_Clear_Hud_Super(void);
bool GpuShell_Hud_Super_Active(void);
void GpuShell_Submit_Hud_Super(uint16_t view, int framewidth, int frameheight);

// GPU-compressed (BC7 / BC1) DDS animated HUD cameo sprite-sheet pool & active slot renderer.
// Each active slot draws its compressed DDS atlas frame (zero CPU decode, zero per-frame upload)
// followed by an optional cached premultiplied BGRA8 badge overlay (scrim, progress, rank, count).
int const GPUSHELL_HUD_CAMEO_SLOTS = 80;
bool GpuShell_Upload_Cameo_Dds(char const * stem, uint8_t const * dds_bytes, size_t dds_size);
bool GpuShell_Has_Cameo_Dds(char const * stem);
void GpuShell_Set_Hud_Cameo_Slot(int slot, char const * stem, int x, int y, int width, int height,
	bool animate, uint32_t const * overlay_pixels, int overlay_stride, int overlay_w, int overlay_h, HoloAnim::Panel crop = {});
void GpuShell_Clear_Hud_Cameo_Slot(int slot);
void GpuShell_Clear_Hud_Cameos(void);
void GpuShell_Set_Hud_Cameos_Visible(bool visible);
void GpuShell_Submit_Hud_Cameos(uint16_t view, int framewidth, int frameheight);

// The globe's textures: base (R land, G coast and lines, B territory edges; row 0 south), the id
// raster (slot + 1, 16 bits: RG8 low byte first), the state row of GPUSHELL_STATE_TEXELS (texel
// slot + 1: r = owner code x 40, g = highlight), the corona energies. Base and ids are kept on the
// CPU too, and restored after a device reset.
int const GPUSHELL_STATE_TEXELS = 512;
void GpuShell_Set_Base(uint32_t const * rgba, int width, int height);
void GpuShell_Set_Ids(uint16_t const * ids, int width, int height);
bool GpuShell_Has_Base(void);
void GpuShell_Set_State(uint8_t const rgba[GPUSHELL_STATE_TEXELS * 4]);
void GpuShell_Set_Corona(float const energy[180]);
// Satellite + Tiberium atlas (RGB = Blue Marble NG, A = Tiberium density 0..255; row 0 south).
void GpuShell_Set_Sat(uint32_t const * rgba, int width, int height);
bool GpuShell_Has_Sat(void);
// Campaign stage overlay textures: BGRA8 masks/edges (linear) + RG8 target slot IDs (point).
void GpuShell_Set_Campaign(uint32_t const * rgba, uint16_t const * ids, int width, int height);
void GpuShell_Clear_Campaign(void);
bool GpuShell_Has_Campaign(void);

// Frees every texture and CPU copy; programs stay.
void GpuShell_Release(void);
