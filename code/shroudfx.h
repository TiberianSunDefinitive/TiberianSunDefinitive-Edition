/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Soft shroud: a render-only presentation layer over the classic shroud.
//
// When the GPU shroud overlay is active (ShroudFX_Replaces_Edges), the CPU skips stepped edge
// frames, solid unexplored tiles, and CPU fog shapes so terrain isn't clipped at Z=0 on cliffs; the
// GPU mask draws the height-projected shroud black (alpha 0), fog dim, border vignette, and haze.
// Frame-checksum runs and software/no-overlay paths fall back automatically to CPU.
//
// Nothing here reads or writes simulation state other than reading IsMapped/IsVisible.

#pragma once

#include "coord.h"
#include "mapbounds.h"
#include "rect.h"

// Marks a cell whose explored/fog state changed so the GPU mask rebuilds its neighborhood.
void ShroudFX_Note_Cell(Cell const & cell, bool snap = false);

// Forces a full resync of the GPU shroud/fog mask (e.g. Reveal_The_Map, Shroud_The_Map, load).
void ShroudFX_Resync(void);

// Applies tunable presentation parameters from [Video] options.
void ShroudFX_Configure(float feather_cells, float border_cells, float haze_scale);

// [Benchmark] key ShroudCost: log the mask rebuild cost. Bench only; the game never calls it.
void ShroudFX_Set_Bench(bool cost_log);

// Toggles/queries the debug bounds wireframe overlay (PlayRect, PlayArea, vignette inner box).
void ShroudFX_Toggle_Debug_Overlay(void);
bool ShroudFX_Debug_Overlay_Enabled(void);
void ShroudFX_Set_Debug_Overlay(bool enabled);

// True when the soft shroud/fog overlay is active this frame, so the CPU pass skips
// stepped edge frames and CPU fog dimming (keeping only solid black unexplored shroud).
bool ShroudFX_Replaces_Edges(void);

// Brackets a shroud pass (retained for compatibility with tactical render phases).
void ShroudFX_Begin_Shroud_Pass(bool fullredraw);
void ShroudFX_End_Shroud_Pass(void);

// Advances the reveal/fog fades, rebuilds and uploads the changed mask cells, and hands the
// overlay to the presenter. Called once per tactical render.
void ShroudFX_Update(Rect const & tacticalrect, int tacpixelx, int tacpixely);

class CellClass;
// The apron: one ring of cells around the playable area, never mapped, selectable or targetable. The shroud
// mask gives its cells the state of the playable cell beside them, so a revealed edge stays revealed up to
// the soft edge's own shroud.
bool ShroudFX_Is_Apron(Cell const & cell);
// A cell on the playable map that the height-aware test drops from the top rows (raised ground
// whose lifted position crosses the top edge line).
bool ShroudFX_Raised_Top_Cell(Cell const & cell);
// The soft edge (mapbounds.h): the GPU world view draws the map outside the playable area and this layer
// covers it with shroud from edge.Inner to edge.Outer. On an open side (edgescenery.h) the land shows up to
// edge.Outer and fades into haze up to edge.Haze; that also holds in the 8-bit view. False, with nothing written,
// when the overlay or the world view is off; the map then ends on the playable cells.
bool ShroudFX_Soft_Edge(MapBounds::SoftEdge & edge);
// The box the GPU world view clips its ground to (fs_gputerrain.sc u_edgeBox, u_edgeFade) in absolute world
// pixels (left, right, top, bottom), then 1 and three unused: the soft edge's Haze box, past which the
// shroud or the haze hides everything, or without the soft edge the line through the centres of the outermost playable
// cells. False when the world view is not drawing this frame.
bool ShroudFX_Map_Clip_Params(float * out);
// Width of the soft border in pixels (horizontal, vertical); the scroll limits extend by it.
void ShroudFX_Border_Pixels(int & x, int & y);
