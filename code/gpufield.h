/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cmath>
#include <cstddef>
#include <vector>

/*
 * The per-cell fields of the GPU passes (gputerrain.cpp, gpulight.cpp, gpugrass.cpp) are squares of one side, taken from
 * the map in play and not from the grid, so a map costs what its own size needs. The shaders read the side from u_field
 * (field_common.sh). Presentation only.
 */
namespace GpuField {

int const SIDE_SMALL = 512;
int const SIDE_LARGE = 1024;

// The side that holds every cell of a width x height map and one beyond (the largest cell X or Y is width + height - 1).
constexpr int Side_For(int width, int height)
{
	return (width + height + 1 <= SIDE_SMALL) ? SIDE_SMALL : SIDE_LARGE;
}

// The side in use. Only GpuField_Follow_Map changes it, with every field of the old side dropped.
inline int Side = SIDE_SMALL;

// A field of one value a cell, empty and made anew when it is not of the side in use.
template<class T> T * Fitted(std::vector<T> & cells)
{
	std::size_t const count = std::size_t(Side) * std::size_t(Side);
	if (cells.size() != count) {
		std::vector<T>(count, T(0)).swap(cells);
	}
	return cells.data();
}

/*
 * A terrain instance's surface code: a kind (0 .. 63) and the cell it stands for, in one double while the cell walk
 * works on it. The instance's floats hold whole numbers exactly up to 2^24 only, so it carries the code and what else it
 * says of its picture in two words, each filled to its last bit. terrain_code.sh undoes them.
 *   shade word: shade row (0 .. 255), + ROCK_FACE, + MOUNTAIN, + KIND_SCALE x kind (0 .. 63), + LIGHT_SCALE x light (0 .. 255)
 *   cell word:  x + CELL_STRIDE x y, + MOTION_SCALE x motion (0 .. 15)
 */
int const KINDS = 64;
int const LIGHTS = 256;				// 0 no light map, else 1 and the places where the light ends (growthlight.h).
int const MOTIONS = 16;				// The picture's motion (motionmap.h Instance_Code).
int const CELL_STRIDE = 1024;		// Cell number = x + CELL_STRIDE * y, whatever the side.
float const ROCK_FACE = 256.0f;
float const MOUNTAIN = 512.0f;
float const LAMPS = ROCK_FACE + MOUNTAIN;		// Both at once: neither, but the light map holds the light of lamps (growth_light.sh).
float const KIND_SCALE = 1024.0f;
float const LIGHT_SCALE = KIND_SCALE * float(KINDS);
float const MOTION_SCALE = float(CELL_STRIDE) * float(CELL_STRIDE);
static_assert(LIGHT_SCALE * float(LIGHTS) == 16777216.0f && MOTION_SCALE * float(MOTIONS) == 16777216.0f, "a word's largest value is a whole number a float holds");

constexpr double Cell_Code(int x, int y)
{
	return double(KINDS) * double(x + y * CELL_STRIDE);
}

inline float Code_Cell(double code, int motion = 0)
{
	return float(std::floor(code / double(KINDS))) + MOTION_SCALE * float(motion);
}

// shade: the row, with ROCK_FACE, MOUNTAIN or LAMPS where they hold.
inline float Code_Shade(double code, float shade, int light = 0)
{
	return shade + KIND_SCALE * float(code - std::floor(code / double(KINDS)) * double(KINDS)) + LIGHT_SCALE * float(light);
}

// The same for a reader of the instance.
inline int Instance_Kind(float shade_word)
{
	return int(shade_word / KIND_SCALE) % KINDS;
}

inline void Instance_Cell(float cell_word, int & x, int & y)
{
	int const cell = int(cell_word) % (CELL_STRIDE * CELL_STRIDE);
	y = cell / CELL_STRIDE;
	x = cell - y * CELL_STRIDE;
}

}	// namespace GpuField


// Takes the side the map in play needs and drops every field of another side. Called on the game thread before a frame's
// fields are brought up to date.
void GpuField_Follow_Map(void);
// Sets u_field for the next submit.
void GpuField_Bind(void);
void GpuField_Shutdown(void);
