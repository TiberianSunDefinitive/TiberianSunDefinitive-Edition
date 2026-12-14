/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class AnimClass;
class ConvertClass;
class Point2D;
class ShapeSet;

/*
 * Tunnel roofs on the GPU world view (tunnelroof.h, fs_gpusprite.sc "Tunnel roofs"). Presentation only: the roof
 * keeps its place in the sprite pass, its depth and its saved state. Its records are drawn through the terrain's one
 * colour table and take, per pixel, the cell light of the plateau it lies on, the sun shadow there and, on its ground
 * band (the pixels over plateau cells), the ground terms the terrain gives the plateau beside it. The concrete slab
 * and the back block, which lie over the tunnel's own cells, keep the art.
 * Debug bits (SPAWN.INI [Benchmark] TunRoof): 1 draws every roof as before, 2 paints the band weight, 4 gives the
 * slab and block the ground terms too, 8 paints roof pixels outside their sun grid.
 */
void TunnelRoofGpu_Set_Debug(int bits);
int TunnelRoofGpu_Debug(void);
// True when this frame lights roofs per pixel: the whole-roof sun shade (tactical.cpp) is then not applied to them.
bool TunnelRoofGpu_Per_Pixel(void);

// The shader's mode from the debug bits: 0 normal, 1 band weight, 2 ground terms on every roof pixel, 3 sun grid check.
int TunnelRoofGpu_Shader_Mode(int bits);

/*
 * Tags the records a cell-attached animation draws while it lives, when the animation is a tunnel roof and the frame
 * draws its terrain through the cell light field; convert is then the terrain's colour table.
 */
struct TunnelRoofGpuScope
{
	bool Applied = false;
	void Begin(AnimClass const & anim, Point2D const & point, ShapeSet const * shapes, int frame, ConvertClass * & convert);
	~TunnelRoofGpuScope();
};
