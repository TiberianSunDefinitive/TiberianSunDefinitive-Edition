/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>

class Surface;
template<class T> class TRect;
typedef TRect<int> Rect;

/*
 * True-colour voxel images for the GPU world view (modernization/docs/true_32bit_colour.md,
 * section 2). Render-only, and off unless the GPU world view draws true-colour frames: with
 * Enabled false nothing here runs and the CPU voxel images are byte for byte what they were.
 *
 * While enabled, every lit voxel section the CPU draws into its 8-bit buffer also writes a
 * companion plane at exactly the same pixels, in the same order: the voxel's own colour index
 * (before the VPL), a continuous shade code (the lighting row before rounding, in eighths of a
 * VPL row) and the integer row the CPU used. A pixel is taken from the plane only where the
 * CPU's own 8-bit pixel equals VPL[row][colour], so coverage, overdraw, pinhole fill and any
 * pixel the plane did not see stay exactly the CPU's; anything else keeps its 8-bit index at
 * unit shade (the CPU's own colour).
 *
 * An image pixel handed on is 16 bits: colour index | shade code << 8, 0 = transparent. Shade
 * code SHADE_UNITY means "this index as it is" (scale 1).
 */
namespace VoxelTc
{
	int const SHADE_STEPS = 8;		// Shade codes per VPL row.
	int const SHADE_UNITY = 255;	// Scale exactly 1: the colour index is drawn as it is.
	int const SHADE_ONE = 8192;		// Fixed point of a shade scale (3.13) in Scale_Table.

	// Defined in voxlib.cpp, so the standalone voxel tests link without voxdrsys.cpp.
	extern bool Enabled;						// Write the companion plane during renders.
	extern bool Spoiled;						// A section of the current render was drawn without the plane.
	extern bool Valid;							// The voxel surface holds a render whose plane can be used.
	extern unsigned int Plane[];				// Per buffer pixel: colour | code << 8 | (row + 1) << 16 | normal << 24; 0 = not written.
	extern unsigned char NormalShadeCode[256];	// Per normal: continuous lighting row x SHADE_STEPS.
	/*
	 * Direction-aware light of the GPU light pass (docs/gpu_lighting.md section 17). Per normal
	 * index of the section being drawn: its direction in the voxel view's screen frame (x right,
	 * y up, z toward the viewer), as Normal_Code encodes it (0 = none). Written into the plane's
	 * top byte, so every image pixel can carry the normal of the voxel it shows. Only filled
	 * while Enabled; the 8-bit render and its shading never read it.
	 */
	extern unsigned char NormalViewCode[256];
	int const NORMAL_GRID = 15;					// Octahedral grid per axis: codes 1 .. 225.
	unsigned char Normal_Code(float x, float y, float z);
	// The voxel view's world "up" in that frame (y = cos, z = sin of the camera's elevation).
	void View_Up(float & y, float & z);
	extern unsigned int DirtyLow;				// Plane indices written since the last clear (low > high: clean).
	extern unsigned int DirtyHigh;
	extern unsigned int PaletteSerial;			// Bumped whenever the VPL or voxel palette is replaced.

	// voxdrsys.cpp
	void Set_Wanted(bool planes, bool keep_caches);	// Once a frame, from the GPU sprite pass.
	inline bool Wanted(void) { return Enabled; }
	void Clear_Plane(void);

	/*
	 * Builds the 16-bit image of rect (absolute in source) for a surface that has true-colour
	 * data: the voxel draw surface after a render with a valid plane, or a surface voxels were
	 * composed on through Composite_*. Returns false when the surface has none.
	 */
	// normals (optional, w x h bytes): each pixel's NormalViewCode, 0 where none is known.
	bool Build_Image(Surface const & source, Rect const & rect, uint16_t * out, uint8_t * normals = nullptr);

	/*
	 * Keeps the true-colour pixels of a voxel image blitted onto an 8-bit compose surface (the
	 * unit turret compositor), placed as Bit_Blit / RLE_Blit place them: drect relative to
	 * window, clipped to the window's size and to the source. xlat is the 8-bit drawer's
	 * translation (or NULL) so the check against the composed pixel holds.
	 */
	void Begin_Compose(void);	// A new composition starts on the compose surface (what was kept before is stale).
	void Composite_Plane(Surface const & dest, unsigned char const * xlat, Rect const & window, Rect const & drect, Rect const & srect);
	void Composite_Image(Surface const & dest, unsigned char const * xlat, Rect const & window, Rect const & drect, uint16_t const * tc, unsigned char const * pixels8, int w, int h, uint8_t const * normals = nullptr);

	// Shade code -> scale (3.13 fixed point), fitted from the VPL rows (256 entries).
	uint16_t const * Scale_Table(void);

	// Decodes a voxel cache entry (StaticBufferClass RLE rows) into w x h 8-bit pixels.
	void Decode_Rle(unsigned char const * data, int w, int h, unsigned char * out);

	// Key of a cached image: the CPU cache's own (index table, key, entry, arena generation).
	uint64_t Key(void const * cache, int key, void const * entry, unsigned int generation);
}
