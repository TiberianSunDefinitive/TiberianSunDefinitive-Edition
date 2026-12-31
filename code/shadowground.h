/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rampcorners.h"

#include <algorithm>
#include <cmath>
#include <vector>

/*
 * The shadow of a machine that stays upright, laid on the ground as it lies round it (gpumesh.h, GpuMeshInstance::Faces). The outline is measured on
 * a level plane through the machine's feet. Light that is stopped by higher ground would have come down on that plane farther along its way, so there
 * the outline is asked for that bit of ground, and the ground is drawn once more, face by face, for the shadow to be on. Pure maths for tests.
 */
namespace ShadowGround
{
	/*
	 * The shadow of a point: screen pixels per unit of its height, right and up. Measured on the Titan's own 1999 shadow
	 * frames (MMCH.SHP 152 .. 271: the hull's shadow reaches 36 .. 43 px right of the draw point and 3 px above it).
	 */
	inline constexpr float RIGHT = 1.0f;
	inline constexpr float UP = 0.10f;
	inline constexpr float DOWN = 0.8660254f - UP;			// What falls on ground a unit higher has its place in the outline so much lower, and RIGHT to the right.

	inline constexpr float CELL = 33.9411255f;				// A cell's side in mesh units,
	inline constexpr float LEVEL = CELL * 104.0f / 256.0f;	// and a height level.
	inline constexpr float HALF_WIDTH = 24.0f;				// Half a cell on the screen, pixels.
	inline constexpr float HALF_HEIGHT = 12.0f;				// A level is as high.

	inline constexpr float FARTHEST = 2.5f;					// On ground that falls away as steeply as ramps do a shadow is so many times as long.
	inline constexpr float SPARE = 5.0f;					// The smoothed ground lies up to 0.3 levels off its corners' heights, pixels in the outline.
	inline constexpr float ROUGH = 0.3f;					// The same in levels.
	inline constexpr int SQUARES = 4;						// A side, of a cell's ground (softterrain.h).
	inline constexpr int SPAN = 24;							// Cells looked at each way, at most.

	// How the light throws the shadow of a point, which changes with the hour: as RIGHT, UP and DOWN.
	struct Light
	{
		float Right = RIGHT;
		float Up = UP;

		float Down(void) const {return(0.8660254f - Up);}

		// While a ray goes back up by a level, it goes so far over the map, cells.
		float Back_X(void) const {return(-0.70710678f * (Right - 2.0f * Up) * LEVEL / CELL);}
		float Back_Y(void) const {return(0.70710678f * (Right + 2.0f * Up) * LEVEL / CELL);}
	};

	struct Corner
	{
		float X = 0.0f;				// Pixels of the view.
		float Y = 0.0f;
		float Over = 0.0f;			// Mesh units over the plane the outline was measured on.
	};

	struct Face
	{
		Corner At[3];
	};

	struct Cell
	{
		bool Known = false;			// It is on the map.
		bool Smooth = false;		// Drawn as smoothed ground.
		int Level = 0;
		int Ramp = 0;				// RampType.

		// Its corners' heights, levels, in the order of rampcorners.h.
		float High(int corner) const
		{
			return(float(Level + ((Ramp > 0 && Ramp < RampCorners::COUNT) ? RampCorners::Levels[Ramp][corner] : 0)));
		}

		// The height of its unsmoothed ground, four faces round its middle.
		float Surface(float u, float v) const
		{
			float const least = std::min({ High(0), High(1), High(2), High(3) });
			float const most = std::max({ High(0), High(1), High(2), High(3) });
			float const middle = 0.5f * (High(0) + High(1) + High(2) + High(3) - least - most);
			float const down = u + v - 1.0f;
			float const across = u - v;
			return(middle + std::fabs(down) * (High(down < 0.0f ? 0 : 2) - middle) + std::fabs(across) * (High(across > 0.0f ? 1 : 3) - middle));
		}
	};

	// The depth of the ground on this height, levels, as the machine standing there has it (TechnoClass::Get_Z_Adjust).
	inline int Depth(float level)
	{
		return(-int(std::ceil(level * HALF_HEIGHT)) - 1);
	}

	// Can any of the outline, measured about x, y and inside this box about it (left, top, right, bottom), fall between these corners?
	inline bool Falls_On(Corner const * at, int count, float x, float y, float const box[4], Light const & light = Light())
	{
		float low[2] = { 1.0e9f, 1.0e9f };
		float high[2] = { -1.0e9f, -1.0e9f };
		for (int k = 0; k < count; ++k) {
			float const place[2] = { at[k].X - x + light.Right * at[k].Over, at[k].Y - y + light.Down() * at[k].Over };
			for (int axis = 0; axis < 2; ++axis) {
				low[axis] = std::min(low[axis], place[axis]);
				high[axis] = std::max(high[axis], place[axis]);
			}
		}
		return(low[0] <= box[2] && high[0] >= box[0] && low[1] <= box[3] && high[1] >= box[1]);
	}

	/*
	 * Beside a cliff, can the shadow of the machine at from_x, from_y be on this place (cells, levels)? The light's way meets the ground more than once
	 * there. Behind the machine the shadow is where it does so first, before the machine only on the ground the machine stands on. No ramp is as steep
	 * as the light, so it is enough to look where cells meet. over(x, y, height) says how much higher than that the ground is.
	 */
	template <class F>
	bool Is_Reached(float x, float y, float level, float from_x, float from_y, Light const & light, F && over)
	{
		float const back_x = light.Back_X();
		float const back_y = light.Back_Y();
		// So many levels higher the light that falls here passes the machine.
		float const up = ((from_x - x) * back_x + (from_y - y) * back_y) / (back_x * back_x + back_y * back_y);
		bool const behind = up > 0.0f;
		float const at[2] = { x, y };
		float const way[2] = { behind ? up * back_x : from_x - x, behind ? up * back_y : from_y - y };
		float next[2];				// How much of the way is done at the next border, for each axis,
		float each[2];				// and from one to another.
		for (int axis = 0; axis < 2; ++axis) {
			each[axis] = 1.0f / std::max(std::fabs(way[axis]), 1.0e-6f);
			next[axis] = (way[axis] > 0.0f ? std::floor(at[axis]) + 1.0f - at[axis] : at[axis] - std::floor(at[axis])) * each[axis];
		}
		while (std::min(next[0], next[1]) < 1.0f) {
			int const axis = (next[0] < next[1]) ? 0 : 1;
			auto const beside = [&](float cells) {
				float const done = next[axis] + cells * each[axis];
				return(over(x + done * way[0], y + done * way[1], behind ? level + done * up : level));
			};
			if (behind ? beside(0.005f) > 0.02f : std::fabs(beside(0.005f) - beside(-0.005f)) > 0.5f) {
				return(false);
			}
			next[axis] += each[axis];
		}
		return(true);
	}

	/*
	 * Adds the faces of the ground that a shadow can fall on: of a machine that stands at x, y (cells) on this height (levels), reaches so far from its
	 * middle and so high (mesh units), in a view whose corner is at these pixels of the map. None where all that ground is level with it: the outline
	 * lies on it as it is. look(x, y, Cell &) says what a cell is, smooth(x, y, levels) the heights of a smoothed one's 5 x 5 corners.
	 */
	template <class L, class S>
	void Collect(double x, double y, float level, float wide, float high, int left, int top, L && look, S && smooth, std::vector<Face> & faces,
		Light const & light = Light())
	{
		int const x0 = int(std::floor(x - double(wide / CELL)));
		int const y1 = int(std::floor(y + double(wide / CELL)));
		int const x1 = std::min(int(std::floor(x + double(wide / CELL - FARTHEST * high / LEVEL * light.Back_X()))), x0 + SPAN - 1);
		int const y0 = std::max(int(std::floor(y - double(wide / CELL + FARTHEST * high / LEVEL * light.Back_Y()))), y1 - SPAN + 1);
		float const outline[4] = { -wide - SPARE, -0.5f * wide - light.Up * high - SPARE, wide + light.Right * high + SPARE, 0.5f * wide + SPARE };
		float const feet_x = float((x - y) * double(HALF_WIDTH) - double(left));
		float const feet_y = float((x + y - double(level)) * double(HALF_HEIGHT) - double(top));

		Cell cells[SPAN][SPAN];
		bool reached[SPAN][SPAN] = {};
		auto const corner = [&](int cx, int cy, float u, float v, float height) {
			Corner at;
			at.X = float((cx - cy) * int(HALF_WIDTH) - left) + (u - v) * HALF_WIDTH;
			at.Y = float((cx + cy) * int(HALF_HEIGHT) - top) + (u + v - height) * HALF_HEIGHT;
			at.Over = (height - level) * LEVEL;
			return(at);
		};
		bool uneven = false;
		bool broken = false;		// Somewhere two cells do not meet: a cliff.
		for (int cy = y0; cy <= y1; ++cy) {
			for (int cx = x0; cx <= x1; ++cx) {
				Cell & cell = cells[cy - y0][cx - x0];
				cell.Known = look(cx, cy, cell);
				if (!cell.Known) {
					continue;
				}
				if (cx > x0) {
					Cell const & other = cells[cy - y0][cx - x0 - 1];
					broken = broken || (other.Known && (other.High(1) != cell.High(0) || other.High(2) != cell.High(3)));
				}
				if (cy > y0) {
					Cell const & other = cells[cy - y0 - 1][cx - x0];
					broken = broken || (other.Known && (other.High(3) != cell.High(0) || other.High(2) != cell.High(1)));
				}
				auto const falls_on = [&](float h0, float h1, float h2, float h3) {
					Corner const all[4] = { corner(cx, cy, 0.0f, 0.0f, h0), corner(cx, cy, 1.0f, 0.0f, h1), corner(cx, cy, 1.0f, 1.0f, h2), corner(cx, cy, 0.0f, 1.0f, h3) };
					return(Falls_On(all, 4, feet_x, feet_y, outline, light));
				};
				reached[cy - y0][cx - x0] = falls_on(cell.High(0), cell.High(1), cell.High(2), cell.High(3));
				// Also where the outline would lie on level ground and there is none.
				uneven = uneven || ((cell.Smooth || cell.Ramp != 0 || float(cell.Level) != level) && (reached[cy - y0][cx - x0] || falls_on(level, level, level, level)));
			}
		}
		if (!uneven) {
			return;
		}

		auto const over = [&](float at_x, float at_y, float height) {
			int const cx = int(std::floor(at_x));
			int const cy = int(std::floor(at_y));
			if (cx < x0 || cx > x1 || cy < y0 || cy > y1 || !cells[cy - y0][cx - x0].Known) {
				return(0.0f);
			}
			Cell const & cell = cells[cy - y0][cx - x0];
			float const by = cell.Surface(at_x - float(cx), at_y - float(cy)) - height;
			return((cell.Smooth && std::fabs(by) < ROUGH) ? 0.0f : by);
		};
		for (int cy = y0; cy <= y1; ++cy) {
			for (int cx = x0; cx <= x1; ++cx) {
				if (!reached[cy - y0][cx - x0]) {
					continue;
				}
				Cell const & cell = cells[cy - y0][cx - x0];
				float heights[(SQUARES + 1) * (SQUARES + 1)];
				if (cell.Smooth) {
					smooth(cx, cy, heights);
				} else {
					for (int k = 0; k < (SQUARES + 1) * (SQUARES + 1); ++k) {
						heights[k] = cell.Surface(float(k % (SQUARES + 1)) / float(SQUARES), float(k / (SQUARES + 1)) / float(SQUARES));
					}
				}
				int const step = (broken || cell.Smooth || cell.Ramp != 0) ? 1 : SQUARES;
				for (int j = 0; j < SQUARES; j += step) {
					for (int i = 0; i < SQUARES; i += step) {
						auto const at = [&](int u, int v) {
							return(corner(cx, cy, float(u) / float(SQUARES), float(v) / float(SQUARES), heights[v * (SQUARES + 1) + u]));
						};
						Corner const square[4] = { at(i, j), at(i + step, j), at(i + step, j + step), at(i, j + step) };
						if (!Falls_On(square, 4, feet_x, feet_y, outline, light)) {
							continue;
						}
						if (broken) {
							float const px = float(cx) + (float(i) + 0.5f) / float(SQUARES);
							float const py = float(cy) + (float(j) + 0.5f) / float(SQUARES);
							float const middle = 0.5f * (heights[j * (SQUARES + 1) + i] + heights[(j + 1) * (SQUARES + 1) + i + 1]);
							if (!Is_Reached(px, py, middle, float(x), float(y), light, over)) {
								continue;
							}
						}
						// Parted as the terrain parts smoothed ground, and where a ramp is folded the other way along its fold.
						int const from = (!cell.Smooth && i + j == SQUARES - 1) ? 1 : 0;
						for (int half = 1; half <= 2; ++half) {
							Face face;
							face.At[0] = square[from];
							face.At[1] = square[(from + half) & 3];
							face.At[2] = square[(from + half + 1) & 3];
							float const turned = (face.At[1].X - face.At[0].X) * (face.At[2].Y - face.At[0].Y) - (face.At[2].X - face.At[0].X) * (face.At[1].Y - face.At[0].Y);
							if (turned > 0.0f) {
								faces.push_back(face);
							}
						}
					}
				}
			}
		}
	}
}
