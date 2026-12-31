/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Structures at their art's own detail while the camera zoom magnifies the battlefield (zoomdetail.cpp). Render-only.
// No bgfx type appears here; textures, framebuffers and views pass as their indices.

#include <cstdint>

namespace tc32 { struct TcFrameRT; }

// One true-colour sprite as the sprite pass drew it (gpusprite.cpp, Emit_Tc_Record).
struct ZoomDetailSprite
{
	tc32::TcFrameRT const * Frame = nullptr;
	int PageX = 0, PageY = 0;				// Its reduced image in the TC32 page.
	int X = 0, Y = 0;						// Its top left in the tactical view.
	int ClipX0 = 0, ClipY0 = 0, ClipX1 = 0, ClipY1 = 0;
	float Lit = 0.0f, ShadeRow = 0.0f, BandTable = 0.0f, UnlitLevel = 0.0f;
	float LightRow = 0.0f;					// First row in the TC32 light table.
	bool DarkLamps = false;
	bool BuildingAnim = false;				// A structure's animation or lights.
	float Glow[4] = { 0.0f, 0.0f, 0.0f, 0.0f };	// GpuSprite_Set_Glow, as the sprite pass has it.
	tc32::TcFrameRT const * Next = nullptr;	// The frame it turns into, of the same crop, and how far it has (GpuSprite_Set_Frame_Mix).
	int NextPageX = 0, NextPageY = 0;
	float Share = 0.0f;
};

// What the sprite pass shares with the detail pass each time it draws.
struct ZoomDetailSource
{
	uint16_t TcAtlas, TcAux, TcLight, Band, Light;
	float TcAtlasTexel = 0.0f, TcLightTexel = 0.0f, BandTexel = 0.0f;
	bool LightPass = false;
	int TactW = 0, TactH = 0;
};

// The camera zoom of the coming frames and the part of the tactical view it shows (tactical pixels); on false: not magnified.
void ZoomDetail_Set_View(bool on, float zoom, float x, float y, float w, float h);

// True while an animated camera zoom gesture is gliding or settling; skips mask, uploads, and draws until at rest.
void ZoomDetail_Set_Gliding(bool gliding);

// Starts a frame's list.
void ZoomDetail_Begin(void);

/// <summary>
/// Adds a sprite to the frame's list and returns its number for the mask, or 0 when it keeps the 1x look: the option off,
/// the view not magnified, the art no larger than 1x, out of the shown part, or its art not on the page yet. A structure's
/// animation or lights are an overlay: ZoomDetailMath::OVERLAY is added to the number, and the structure is drawn with them.
/// </summary>
int ZoomDetail_Add(ZoomDetailSprite const & sprite);

// The framebuffer the world's sprites are drawn into when the frame has full-detail sprites: the world's colour, the mask
// and the world's depth. False when the frame has none.
bool ZoomDetail_World_Target(uint16_t world_color, uint16_t world_depth, int width, int height, uint16_t * fb);

// Empties the mask, as the view's first draw after the ground effects.
void ZoomDetail_Clear_Mask(uint16_t view, int width, int height);

// True from the sprite pass that wrote the mask to the next one: draws of other passes into the same view keep the mask.
bool ZoomDetail_Mask_Bound(void);

void ZoomDetail_Set_Source(ZoomDetailSource const * source);	// Null: this present drew no sprites.

// Is there anything for Submit? The caller then marks the interface's coverage in the scene's alpha.
bool ZoomDetail_Ready(void);

// Which of the list Submit draws. The models are drawn anew over the magnified battlefield as well, and then the animations of the
// buildings that are models lie over those: they have no picture of a structure under them.
enum ZoomDetailPart { ZOOM_DETAIL_UNDER_MODELS, ZOOM_DETAIL_OVER_MODELS };

/// <summary>
/// Draws that part of the list over the magnified battlefield. src is the top left of the shown part in scene pixels, world the tactical
/// view's top left there, dst the magnified area in screen pixels.
/// </summary>
void ZoomDetail_Submit(uint16_t view, ZoomDetailPart part, uint16_t scene, int scene_w, int scene_h, float src_x, float src_y, float zoom_x, float zoom_y,
	int world_x, int world_y, int dst_x, int dst_y, int dst_w, int dst_h);

// [Debug] ZoomDetailDebug paints the pixels the pass writes magenta; ZoomDetailAB (game frames, 0 off) turns the pass off and
// on by turns, so a profiled run times both under the same GPU load. ZoomDetailSmallPage makes the art page one block.
void ZoomDetail_Set_Debug(bool paint, int every, bool small_page);
void ZoomDetail_Release(void);				// Gives every texture and program back.
void ZoomDetail_Forget_Target(void);		// The world's colour or depth target is about to go.
void ZoomDetail_Forget_Art(void);			// Frames of true-colour art are gone, which the page knows by their address.
