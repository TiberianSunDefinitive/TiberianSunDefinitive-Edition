/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "gpumaterial.h"
#include "structlightrules.h"

#include <cstdint>
#include <vector>

class ShapeSet;

/*
 * One lamp found in a structure's art: a small cluster of lit pixels (a window, a lamp, a beacon).
 * DX/DY are screen pixels relative to the shape's centre (the point a SHAPE_CENTER draw is placed
 * on). Red/Green/Blue are 0..1 with the brightest channel at 1; Weight is 0..1, the lamp's share of
 * the brightest lamp in that frame. Pixels is how many lit pixels it holds. Render-only.
 */
struct StructureLamp
{
	short DX;
	short DY;
	float Red;
	float Green;
	float Blue;
	float Weight;
	int Pixels;
	float House;		// 0..1, the share of its lit pixels drawn in the owner's colour ramp: the light takes the owner's colour by that much.
};

/*
 * What a building animation's lamps are over its loop (Structure_Anim_Lamps).
 *   PULSE: a status dot of 2 lit pixels or fewer, or of 8 or fewer whose size changes frame to frame; it throws no light.
 *   BLINK: lit in some frames, dark in others, standing still (a beacon).
 *   CHASE: lit lamps that move more than 4 px over the loop (running or chase lights), or lit steadily.
 */
enum StructureAnimLampKind {
	STRUCTURE_ANIM_NONE = 0,
	STRUCTURE_ANIM_PULSE,
	STRUCTURE_ANIM_BLINK,
	STRUCTURE_ANIM_CHASE
};

/*
 * One animation loop's lamps summed: DX/DY their mean place (frame of Structure_Lamps), Red/Green/Blue
 * their mean colour (brightest channel 1), Weight their mean lit pixels per lit frame / 12 (0.15 .. 1),
 * MaxPixels the most lit pixels in one frame. MinPixels, LitFrames, DarkFrames and Move (the lit centre's
 * travel in pixels) are what the kind was decided on.
 */
struct StructureAnimLamps
{
	StructureAnimLampKind Kind;
	float DX;
	float DY;
	float Red;
	float Green;
	float Blue;
	float Weight;
	int MaxPixels;
	int MinPixels;
	int LitFrames;
	int DarkFrames;
	float Move;
	float House;		// The loop's mean StructureLamp::House.
};

/*
 * Fetches the lamps of one frame of a building (or building overlay) shape, scanning it on first
 * use and caching the result. House colour pixels and large bright surfaces are not lamps. On an
 * overlay a single lit pixel counts (blinking lights are often one pixel); on a body it does not. An overlay also
 * counts the lamp block of the palette (240..255) and, when glow is a house ramp index 16..31 (see
 * Structure_Overlay_Glow_Index in structlightrules.h), the ramp steps up to it: lights drawn in the owner's colour.
 * first .. last - 1 is the animation's loop: with it, house colour pixels that flash over the loop count too
 * (Flash_Masks in structlightrules.h). A glow of STRUCTURE_NO_FLASH, or no loop, turns that test off.
 */
std::vector<StructureLamp> const & Structure_Lamps(ShapeSet const * shape, int frame, bool overlay, int glow = 0, int first = -1, int last = -1, LampPalette palette = LampPalette::UNIT);

/*
 * Extra lamps for the GPU world view from the baked emissive maps (gpumaterial.h, docs/gpu_material_maps.md
 * section 13): clusters of glowing window or sign pixels of one body frame that the lamps above did not find
 * (none within the merge distance of one), at most a few, with a low Weight. Empty without a map for the
 * frame. Cached like Structure_Lamps; same DX/DY frame.
 */
std::vector<StructureLamp> const & Structure_Glow_Lamps(ShapeSet const * shape, int frame, LampPalette palette = LampPalette::UNIT);

/*
 * Classifies one emissive texel of a true-colour FF_PANES / FF_NEON frame into its spill-lamp colour
 * and weight. Achromatic dark glass stays pure GpuWindowLook::RGB (PNW/Temperate parity); chromatic
 * neon texels (or any texel when force_neon is true) preserve their true RGB hue with boosted weight.
 * Returns the neon share in [0..1].
 */
inline float Structure_Pane_Classify_Texel(uint8_t r, uint8_t g, uint8_t b, uint8_t emissive, bool force_neon,
	float & out_r, float & out_g, float & out_b, float & out_weight)
{
	float const rf = float(r) / 255.0f;
	float const gf = float(g) / 255.0f;
	float const bf = float(b) / 255.0f;
	float const neon_share = force_neon ? 1.0f : GpuWindowLook::Neon_Share(rf, gf, bf);
	float const hi = std::max(rf, std::max(gf, bf));
	float const nr = (hi > 0.001f) ? (rf / hi) : 1.0f;
	float const ng = (hi > 0.001f) ? (gf / hi) : 1.0f;
	float const nb = (hi > 0.001f) ? (bf / hi) : 1.0f;
	out_r = GpuWindowLook::RGB[0] * (1.0f - neon_share) + nr * neon_share;
	out_g = GpuWindowLook::RGB[1] * (1.0f - neon_share) + ng * neon_share;
	out_b = GpuWindowLook::RGB[2] * (1.0f - neon_share) + nb * neon_share;
	out_weight = (float(emissive) / 255.0f) * (1.0f + 0.85f * neon_share);
	return(neon_share);
}

/*
 * The lamps of a body frame that is drawn in true colour now and whose glow marks lit window panes (tc32/tc32.hpp FF_PANES) or neon (FF_NEON):
 * its brightest groups of panes/signs, preserving saturated neon colour and using warm window light for achromatic dark glass.
 */
std::vector<StructureLamp> const * Structure_Pane_Lamps(ShapeSet const * shape, int frame, bool is_house = false);

/*
 * True when any frame of an overlay shape (of the loop first .. last - 1 when given) has a lamp, so the overlay is a
 * blinking light and not machinery. Cached per shape and loop.
 */
bool Structure_Overlay_Is_Light(ShapeSet const * shape, int glow = 0, int first = -1, int last = -1);

/*
 * The overlay lamps of frames first .. last - 1 of a shape (an animation's loop) summed and classified.
 * Cached per shape and range.
 */
StructureAnimLamps const & Structure_Anim_Lamps(ShapeSet const * shape, int first, int last, int glow = 0);

/*
 * Fixed flare places for an animation loop (GPU view): the lamps of the most lit frame of first .. last - 1, DX/DY
 * in the Structure_Lamps frame. Lit holds, per frame of the loop and per site, how many lit pixels of that frame lie
 * nearest it within the merge distance (frame-major, Frames x Sites.size()). Fixed is false when a lamp of some
 * frame lies away from every site lit in that frame (a light that travels over the art); the caller then keeps
 * the per-frame lamps. Cached per shape and range.
 */
struct StructureAnimSite
{
	short DX;
	short DY;
	float Red;
	float Green;
	float Blue;
	float House;
};
struct StructureAnimSites
{
	bool Fixed;
	int First;
	int Frames;
	std::vector<StructureAnimSite> Sites;
	std::vector<unsigned short> Lit;
};
StructureAnimSites const & Structure_Anim_Lamp_Sites(ShapeSet const * shape, int first, int last, int glow = 0);

/*
 * Writes one "[GPULIGHT_ANIMLAMP]" debug log line with how an animation of a building type was classed,
 * the first time that type, animation and result are seen in the session; later calls do nothing. sites (may be
 * NULL) adds whether its flares stand at fixed sites.
 */
void Structure_Anim_Lamps_Log(char const * building, char const * anim, int first, int last, StructureAnimLamps const & lamps, StructureAnimSites const * sites);

/*
 * True when one frame of a shape has 400 opaque pixels or fewer, the size below which the material bake
 * keeps a building animation's emissive pixels whole as a lamp sprite. Cached per frame.
 */
bool Structure_Frame_Is_Lamp_Sprite(ShapeSet const * shape, int frame);

/*
 * The opaque pixels of one frame of a shape (1 = opaque), cached. X/Y place the frame's top left
 * relative to the shape's centre. Returns NULL for a missing or empty frame.
 */
struct StructureMask
{
	int X;
	int Y;
	int Width;
	int Height;
	std::vector<unsigned char> Opaque;
};
StructureMask const * Structure_Frame_Mask(ShapeSet const * shape, int frame);

/*
 * One frame of a shape as palette indices (0 = transparent), Width x Height in the frame's own rectangle;
 * origin_x/origin_y place its top left relative to the shape's centre. Not cached: callers keep what they derive.
 */
bool Structure_Frame_Indices(ShapeSet const * shape, int frame, std::vector<unsigned char> & out, int & w, int & h, int & origin_x, int & origin_y);
