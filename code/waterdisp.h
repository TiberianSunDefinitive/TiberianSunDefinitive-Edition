/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Water that moves out of the way ([Video] WaterDisplacement; docs/gpu_water_displacement.md): hulls leave wakes, blasts send
// rings out that the shore throws back, a broken dam sends a wave down the river. waterdisp.cpp keeps the waves in textures; the
// terrain, reflection and light passes add their slope to the water's own. Render-only: nothing here is saved, and nothing the
// game decides reads it.
// Positions are map cells (leptons / 256), directions map axes. No bgfx type appears here; textures and views pass as their indices.

#include <cstdint>

namespace WaterDisp {

int const VIEWS = 6;		// Views Submit() uses, from the one it is given on.

// What an event is, so that two kinds with the same number do not share a key.
enum Event : uint32_t { FIREBALL = 1, SPLASH, WRECK, FALLEN, TOUCHDOWN, DAM };

inline uint64_t Key(Event kind, uint32_t id)
{
	return (uint64_t(kind) << 32) | id;
}

// Does the picture being drawn show displaced water? Every call below does nothing when it does not.
bool On(void);

/// <summary>
/// A hull moving through the water: called once a drawn picture. key tells hulls apart (nonzero); dir is the way it moves (unit
/// length), speed its share of a normal pace 0 .. 1; lengths are cells.
/// </summary>
void Hull(uint32_t key, float x, float y, float dir_x, float dir_y, float speed, float half_length, float half_width);

// Air pressed down on the water (a hover craft's cushion, a rotor's or a dropship's wash): called once a drawn picture.
void Press(uint32_t key, float x, float y, float radius, float strength);

/// <summary>
/// Something strikes the water: rings run out from it. The same key counts once in some seconds, so a caller may repeat the call
/// in every picture that draws the event. strength is about the first ring's height in ground pixels, foam 0 .. 1.
/// </summary>
void Impact(uint64_t key, float x, float y, float radius, float strength, float foam);

/// <summary>
/// A dam gives way: a wall of water runs down from its lower edge (down_x, down_y) and the water behind its upper edge drops,
/// then a torrent pours for some seconds. dir points downstream; half_width is half the breach's width. Counts once a key.
/// </summary>
void Breach(uint64_t key, float up_x, float up_y, float down_x, float down_y, float dir_x, float dir_y, float half_width);

/// <summary>
/// The shore the waves run against, from the fine water depth (waterdepthfield.h): depth and water are side * side texels, 4 a cell,
/// kind the cells' kinds (0 off the map), side / 4 square. Only texel rows row0 .. row1 changed.
/// </summary>
void Set_Shore(uint8_t const * depth, uint8_t const * water, uint8_t const * kind, int side, int row0, int row1);

struct Frame
{
	bool On = false;				// The picture draws the water treatment and the option is on.
	double Clock = 0.0;				// Game frames; stands still while the game is paused.
	int TactW = 0, TactH = 0;
	int WideW = 0, WideH = 0;		// The view's size when nothing is zoomed.
	float CornerX = 0.0f, CornerY = 0.0f;	// The view's top left from the map's cell (0, 0) corner, world pixels.
	uint16_t View = 0;				// First of VIEWS views, before every view that draws water.
};

// Steps the waves up to the picture's time and draws what the water passes read. Once a prepared picture.
void Submit(Frame const & frame);

// The texture the water passes read (xy slope over the ground, z height, w foam) and what they need to read it: params x the
// strength (0 off), y texture sides a cell, z the slope's shading, w the foam's strength. False: the water lies as it is.
bool Get(uint16_t * texture, float params[4]);

void Shutdown(void);

}	// namespace WaterDisp
