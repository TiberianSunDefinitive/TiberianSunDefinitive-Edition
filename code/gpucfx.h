/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "gpupost.h"

#include <cstdint>
#include <vector>

/*
 * GPU world view combat effects: the shared shader effects layer (docs/gpu_combat_effects.md).
 * Procedural shapes (fs_cfx.sc kinds) recorded once per rendered frame in tactical-view pixels
 * by shaderfx.cpp, which decides what to draw from the simulation's own objects and events.
 * Render-only: no game data is read here; everything a shader needs is in the vertices when the
 * frame finishes recording. Lists are cleared by GpuPost_Begin_Overlay_Frame (GpuCfx_Begin_Frame)
 * and drawn by every present until then, at the same points as gpupost.h's effect lists:
 *   GROUND: into the world target before the sprites (stains, scorch).
 *   WORLD:  into the world target after the sprites (smoke, sparks, gas, blood); graded with
 *           the world, sampling world depth when available.
 *   LIGHT:  onto the scene after the weather, under the shroud and the interface (beams,
 *           flashes, tracers, heat glows): never graded, tested in the shader against the
 *           world depth.
 * Nothing is recorded unless the GPU draws the world (GpuPost_Fx_Recording) and the program
 * exists; the view-off path never reaches any of it.
 */

enum {
	GPU_CFX_GROUND = 0,
	GPU_CFX_WORLD = 1,
	GPU_CFX_LIGHT = 2,
	GPU_CFX_LISTS = 3
};

enum {
	GPU_CFX_ALPHA = 0,		// dst (1 - a) + c a
	GPU_CFX_SCREEN = 1,		// dst + c a (1 - dst)
	GPU_CFX_LIFT = 2		// dst (1 + c a): the light multiplies the colour under it, as the light tower's pool does
};

// fs_cfx.sc kinds.
enum {
	GPU_CFX_BEAM = 0,
	GPU_CFX_RAIL = 1,
	GPU_CFX_SONIC = 2,
	GPU_CFX_CURTAIN = 3,
	GPU_CFX_MUZZLE = 4,
	GPU_CFX_TRACER = 5,
	GPU_CFX_PUFF = 6,
	GPU_CFX_GLOW = 7,
	GPU_CFX_GAS = 8,
	GPU_CFX_STAIN = 9,
	GPU_CFX_PLASMA = 10,
	GPU_CFX_HEAT = 11,
	GPU_CFX_SPRAY = 12,
	GPU_CFX_MOTE = 13,
	GPU_CFX_RING = 14,
	GPU_CFX_JET = 15,
	GPU_CFX_CUSHION = 16,
	GPU_CFX_HOVER_TRAIL = 17,
	GPU_CFX_GOO = 18,
	GPU_CFX_SOIL = 19,
	GPU_CFX_FLAME = 20,
	GPU_CFX_GAS_HD = 21,
	GPU_CFX_DECAY = 22,
	GPU_CFX_CHEM_SPRAY = 23,
	GPU_CFX_SHARD = 24,
	GPU_CFX_GLINT = 25,
	GPU_CFX_SPLASH = 26,
	GPU_CFX_LIGHTNING = 27,
	GPU_CFX_CRATE_FX = 28,
	GPU_CFX_BLAST = 29,
	GPU_CFX_SHOCK_FRONT = 30,
	GPU_CFX_TENDRIL = 31,
	GPU_CFX_BURROW = 32,
	GPU_CFX_CRUST_SHARD = 33,
	GPU_CFX_BOW_WAVE = 34,
	GPU_CFX_CONTRAIL = 35,
	GPU_CFX_TORRENT = 36,
	GPU_CFX_GAS_RAG = 37,
	GPU_CFX_LAMP_DUST = 38,
	GPU_CFX_BIRD = 39,
	GPU_CFX_EMP_PULSE = 40,
	GPU_CFX_NUKE = 41,
	GPU_CFX_LIQTIB = 42,
	GPU_CFX_CROWD = 43,
	GPU_CFX_BURROW_RIDGE = 44,
	GPU_CFX_TRACK = 45,
	GPU_CFX_BOOT = 46
};

// A depth offset below this draws without a depth test.
static constexpr float GPU_CFX_NO_DEPTH = -100000.0f;

/*
 * A shape that comes out of a flier (its jet, its engine's light, its vapour trail) is covered by what is nearer among the fliers
 * alone (gpusprite.h GpuSprite_Set_Air_Cover) as well as by the world. A JET says so with P[2], the radius of the mouth it leaves
 * by; a GLOW, a HEAT and a CONTRAIL with P[4] = GPU_CFX_FLIER. Among the fliers it stands at its own depth plus Age (JET) or P[3].
 */
static constexpr float GPU_CFX_FLIER = 64.0f;

// Quads per frame, all lists together; past it effects are dropped (counted).
static constexpr int GPU_CFX_MAX_QUADS = 96000;

struct GpuCfxShape
{
	int List = GPU_CFX_LIGHT;
	int Blend = GPU_CFX_SCREEN;
	int Kind = GPU_CFX_GLOW;
	float Seed = 0.0f;		// 0..1, from a render-side hash of a stable id.
	float Age = 0.0f;		// 0..1 of the effect's life.
	float Time = 0.0f;		// Seconds of game time, smoothed between game frames.
	float R = 1.0f, G = 1.0f, B = 1.0f, A = 1.0f;
	float P[5] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };	// p0 .. p4 of the kind (fs_cfx.sc).
	// Box and line quads: true for a shape standing up in the air (a glow round a lamp, a beam over a fence). Its depth then
	// follows an upright surface through its anchor (an upright sprite's slope, a third of a row nearer per row up) instead
	// of the ground's, so the part of the quad below the anchor is not taken for ground further south and drawn over the
	// sprites standing there. The anchor is the box's centre or the line's centre line.
	bool Upright = false;
};

bool GpuCfx_Init(void);
void GpuCfx_Shutdown(void);
// True while effects of this frame should be recorded (GPU world view frame, program ready).
bool GpuCfx_Recording(void);
// True: the spotlight style is the only one; ground glows use GPU_CFX_LIFT instead of GPU_CFX_SCREEN.
bool GpuCfx_Lift_Wanted(void);
void GpuCfx_Begin_Frame(void);

/*
 * An oriented quad: local frame at (ox, oy) with unit direction (ux, uy) along, local
 * x = across (pixels, signed, right of the direction), y = along (pixels). The quad spans
 * along0 .. along1 and -across .. across. Depth offsets z0 at along0 and z1 at along1
 * (vs_cfx.sc); GPU_CFX_NO_DEPTH for none.
 */
void GpuCfx_Oriented(GpuCfxShape const & s, float ox, float oy, float ux, float uy, float along0, float along1, float across, float z0, float z1);
// A linear shape from (x0, y0) to (x1, y1): local y 0 at the start .. length at the end, padded
// by pad pixels past each end; p0 is set to the length.
void GpuCfx_Line(GpuCfxShape s, float x0, float y0, float x1, float y1, float across, float pad, float z0, float z1);
// An axis-aligned quad round (cx, cy) with local coordinates in radii (-1 .. 1).
void GpuCfx_Box(GpuCfxShape const & s, float cx, float cy, float rx, float ry, float z);
// The same quad with its own depth offsets along its top and bottom edges (Upright is not applied).
void GpuCfx_Box_Depths(GpuCfxShape const & s, float cx, float cy, float rx, float ry, float z_top, float z_bottom);
// An upright quad standing on the row base_y: local x -1 .. 1 across, y 0 (base) .. 1 (top).
void GpuCfx_Upright(GpuCfxShape const & s, float cx, float base_y, float half_w, float height, float z);
// Any quad: corners (x, y) in view pixels, local coordinates (lx, ly) and depth offsets z per corner (vs_cfx.sc).
void GpuCfx_Quad(GpuCfxShape const & s, float const (&x)[4], float const (&y)[4], float const (&lx)[4], float const (&ly)[4], float const (&z)[4]);

bool GpuCfx_Has_Zoomed_Prints(void);
void GpuCfx_Submit_Zoomed_Prints(uint16_t view, float ox, float oy, float zx, float zy, int w, int h,
	GpuPostRect const & clip, uint16_t depth_idx, uint16_t scene_idx, int scene_w, int scene_h,
	int world_x, int world_y, float brightness);

// The centre follows the infantry path in view pixels, with a ground heading in radians and a vs_cfx depth offset.
void GpuCfx_Boot_Print(float cx, float cy, float depth, float heading, bool left, bool snow,
	float const (&shade)[3], float alpha, float sun_x, float sun_y);

// A quad whose corners each carry their own values, for a shape that changes along its length: t0, t1 and t2 are v_texcoord0,
// v_texcoord1.yzw and v_texcoord2.yzw of fs_cfx.sc, with the colour and strength in rgba.
struct GpuCfxCorner
{
	float X, Y, Z;
	float T0[4], T1[3], T2[3];
	float Rgba[4];
};
void GpuCfx_Corners(int list, int blend, int kind, GpuCfxCorner const (&corners)[4]);

// The frames GPU_CFX_GAS_RAG is drawn from (fs_cfx.sc): four puffs of 48 frames, each puff 8 x 6 frames of 128 pixels, the puffs 2 x 2 in one
// picture. Set takes that picture and its smaller sizes, each half of the one before, as RGBA rows from the top; empty ones take the frames away.
static constexpr int GPU_CFX_GAS_PUFFS = 4;
static constexpr int GPU_CFX_GAS_FRAMES = 48;
static constexpr int GPU_CFX_GAS_FRAME_SIZE = 128;
static constexpr int GPU_CFX_GAS_WIDTH = 2 * 8 * GPU_CFX_GAS_FRAME_SIZE;
static constexpr int GPU_CFX_GAS_HEIGHT = 2 * 6 * GPU_CFX_GAS_FRAME_SIZE;
static constexpr int GPU_CFX_GAS_SIZES = 4;
void GpuCfx_Set_Gas_Frames(std::vector<uint8_t> const (&sizes)[GPU_CFX_GAS_SIZES]);
bool GpuCfx_Has_Gas_Frames(void);

// Has this frame such shapes, so that the fliers' depth has to be drawn? The depth texture of this frame and its size, or an invalid one for none.
bool GpuCfx_Wants_Air(void);
void GpuCfx_Set_Air_Depth(uint16_t tex_idx, int w, int h);
uint16_t GpuCfx_Get_Air_Depth(void);

int GpuCfx_Count(int list);
int GpuCfx_Remaining_Quads(void);
bool GpuCfx_Can_Record(int needed = 1);
// Bench only ([Benchmark] CfxBudget, viewdiag.h): the quads a frame may record; below 0 the full budget.
void GpuCfx_Bench_Budget(int quads);
int GpuCfx_Take_Dropped(void);

// Bounding box in tactical-view pixels of any recorded CFX shapes (GROUND or WORLD) that sample the
// terrain colour copy (_FxCopy: burrow crust collars and crust shards). False when none need it.
bool GpuCfx_Terrain_Copy_Bounds(float & x0, float & y0, float & x1, float & y1);

// Only called by bgfx renderer translation units (gpupost.cpp): draws one list into view_id,
// vertices moved by (dx, dy). GROUND / WORLD: into the world target (hardware depth test unless WORLD has depth_tex_idx),
// optionally binding the pre-sprite terrain colour copy (ground_tex_idx; ground_w x ground_h world pixels of ground_ss texels each way).
// LIGHT: onto the scene, pieces as scissors, tested in the shader against depth_tex_idx with the
// world target at (dx, dy) in frame pixels and of size (w, h).
void GpuCfx_Submit(int list, uint16_t view_id, float dx, float dy, GpuPostRect const * pieces, int piece_count, uint16_t depth_tex_idx, int w, int h, float brightness = 1.0f, uint16_t ground_tex_idx = 0xFFFFu, int ground_w = 0, int ground_h = 0, int ground_ss = 1);
